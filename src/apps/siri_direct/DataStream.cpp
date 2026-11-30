#include "../../../config.h"
#if ENABLE_SIRI_DIRECT

#include "DataStream.h"
#include <HomeSpan.h>
#include <WiFi.h>
#include <Preferences.h>
#include <sodium.h>
#include <mbedtls/hkdf.h>
#include <mbedtls/md.h>
#include <mbedtls/base64.h>
#include <map>
#include <vector>
#include "../../core/WifiConfig.h"

// Needs the patched HomeSpan: run tools/setup-homespan.sh, then tools/build.sh.

namespace {

using Bytes = std::vector<uint8_t>;
constexpr uint16_t PORT = 8480;
constexpr const char* SETUP_ID = "S3ST";  // ties the QR code to this accessory
constexpr uint8_t OP_ADD = 2, OP_REMOVE = 3, OP_RESET = 4, OP_UPDATE = 5;
constexpr int MAX_LINKS = 4, FRAMES_PER_MESSAGE = 5;

void (*onChange)() = nullptr;
void changed() { if (onChange) onChange(); }

// ---------------- TLV8 ----------------
void setBytes(SpanCharacteristic* c, const uint8_t* data, size_t len) {
  TLV8 tlv;
  if (len) tlv.unpack(const_cast<uint8_t*>(data), len);
  c->setTLV(tlv, false);
}

void setBase64(SpanCharacteristic* c, const char* text) {
  uint8_t out[256];
  size_t len = 0;
  mbedtls_base64_decode(out, sizeof(out), &len, (const uint8_t*)text, strlen(text));
  setBytes(c, out, len);
}

Bytes newBytes(SpanCharacteristic* c) {
  TLV8 tlv;
  c->getNewTLV(tlv);
  Bytes out(tlv.pack_size());
  if (out.size()) tlv.pack(out.data());
  return out;
}

void addTlv(Bytes& out, uint8_t type, const uint8_t* data, size_t len) {
  do {
    size_t n = len > 255 ? 255 : len;
    out.push_back(type);
    out.push_back(n);
    out.insert(out.end(), data, data + n);
    data += n;
    len -= n;
  } while (len);
}

Bytes getTlv(const Bytes& in, uint8_t type) {
  Bytes out;
  bool found = false;
  for (size_t i = 0; i + 2 <= in.size() && i + 2 + in[i + 1] <= in.size(); i += 2 + in[i + 1]) {
    if (in[i] == type) {
      found = true;
      out.insert(out.end(), in.begin() + i + 2, in.begin() + i + 2 + in[i + 1]);
    } else if (found) break;
  }
  return out;
}

// ---------------- Data stream value encoding ----------------
// Writing (no back-references, which are optional).
void wDict(Bytes& b, int n) { b.push_back(0xE0 + n); }
void wArray(Bytes& b, int n) { b.push_back(0xD0 + n); }
void wBool(Bytes& b, bool v) { b.push_back(v ? 1 : 2); }
void wRaw(Bytes& b, const void* p, size_t n) { b.insert(b.end(), (const uint8_t*)p, (const uint8_t*)p + n); }
void wString(Bytes& b, const char* s) {  // all our strings are at most 32 bytes
  const size_t n = strlen(s);
  b.push_back(0x40 + n);
  wRaw(b, s, n);
}
void wInt(Bytes& b, int64_t v) {
  b.push_back(0x33);
  wRaw(b, &v, 8);
}
void wFloat(Bytes& b, float v) {
  b.push_back(0x35);
  wRaw(b, &v, 4);
}
void wData(Bytes& b, const uint8_t* p, size_t n) {
  if (n <= 32) {
    b.push_back(0x70 + n);
  } else if (n <= 255) {
    b.push_back(0x91);
    b.push_back(n);
  } else {
    b.push_back(0x92);
    b.push_back(n & 0xFF);
    b.push_back(n >> 8);
  }
  wRaw(b, p, n);
}

// Reading: only flat dictionaries of strings, numbers and booleans are needed.
struct Value {
  bool isString = false;
  String text;
  int64_t number = 0;
};
using Dict = std::map<String, Value>;

struct Reader {
  const uint8_t* p;
  const uint8_t* end;
  bool ok = true;
  std::vector<Value> seen;  // targets of back-references

  const uint8_t* take(size_t n) {
    if (size_t(end - p) < n) { ok = false; p = end; return nullptr; }
    const uint8_t* at = p;
    p += n;
    return at;
  }
  uint64_t le(size_t n) {
    uint64_t v = 0;
    if (const uint8_t* at = take(n)) for (size_t i = 0; i < n; i++) v |= uint64_t(at[i]) << (8 * i);
    return v;
  }
  Value text(size_t n, bool track) {
    Value v;
    v.isString = true;
    if (const uint8_t* at = take(n)) v.text.concat((const char*)at, n);
    if (track) seen.push_back(v);
    return v;
  }
  Value number(int64_t n, bool track) {
    Value v;
    v.number = n;
    if (track) seen.push_back(v);
    return v;
  }
  Value read(int depth = 0) {
    const uint8_t* at = take(1);
    if (!at || depth > 4) { ok = false; return {}; }
    const uint8_t tag = *at;
    if (tag == 1 || tag == 2) return number(tag == 1, false);
    if (tag == 4) return {};
    if (tag == 7) return number(-1, false);
    if (tag >= 8 && tag <= 46) return number(tag - 8, false);
    if (tag == 0x30) return number(int8_t(le(1)), true);
    if (tag == 0x31) return number(int16_t(le(2)), true);
    if (tag == 0x32) return number(int32_t(le(4)), true);
    if (tag == 0x33) return number(int64_t(le(8)), true);
    if (tag == 0x35) return number(le(4), true);
    if (tag == 0x36 || tag == 6) return number(le(8), true);
    if (tag == 5) { take(16); return number(0, true); }
    if (tag >= 0x40 && tag <= 0x60) return text(tag - 0x40, tag != 0x40);
    if (tag >= 0x61 && tag <= 0x64) return text(le(1 << (tag - 0x61)), true);
    if (tag >= 0x70 && tag <= 0x90) { take(tag - 0x70); return tag == 0x70 ? Value() : number(0, true); }
    if (tag >= 0x91 && tag <= 0x94) { take(le(1 << (tag - 0x91))); return number(0, true); }
    if (tag >= 0xA0 && tag <= 0xCF) {
      if (size_t(tag - 0xA0) >= seen.size()) { ok = false; return {}; }
      return seen[tag - 0xA0];
    }
    if (tag >= 0xD0 && tag <= 0xDE) { for (int i = 0; i < tag - 0xD0 && ok; i++) read(depth + 1); return {}; }
    if (tag >= 0xE0 && tag <= 0xEE) { for (int i = 0; i < 2 * (tag - 0xE0) && ok; i++) read(depth + 1); return {}; }
    ok = false;
    return {};
  }
  Dict dict() {
    Dict out;
    const uint8_t* at = take(1);
    if (!at || (*at < 0xE0)) { ok = false; return out; }
    const bool open = *at == 0xEF;
    for (int i = 0; ok && (open || i < *at - 0xE0); i++) {
      if (open && p < end && *p == 3) { p++; break; }
      Value key = read();
      out[key.text] = read();
    }
    return out;
  }
};

// ---------------- Connections ----------------
struct Session {  // keys prepared by a setup request, waiting for the TV to connect
  uint8_t readKey[32], writeKey[32];
  uint32_t created = 0;
  bool used = false;
};
struct Link {
  NetworkClient client;
  Bytes in;
  uint8_t readKey[32], writeKey[32];  // readKey: we encrypt with it; writeKey: TV's messages
  uint64_t sendCount = 0, receiveCount = 0;
  bool keyed = false, helloDone = false, open = false;
  uint32_t target = 0, since = 0;
  void close() {
    client.stop();
    Bytes().swap(in);
    open = false;
  }
};

NetworkServer server(PORT);
Session sessions[MAX_LINKS];
int nextSession = 0;
Link links[MAX_LINKS];
uint32_t activeTarget = 0;
bool sleeping = false;

// The current voice command.
struct Frame { Bytes data; float rms; };
struct Voice {
  Link* link = nullptr;
  int64_t requestId = 0, streamId = -1, sequence = 0;
  bool released = false, finalSent = false;
  hds::Result result = hds::Result::Failed;
  std::vector<Frame> queue;
  const char* error = "";
} voice;

void failVoice(const char* why) {
  if (voice.result != hds::Result::Pending) return;
  voice.result = hds::Result::Failed;
  voice.error = why;
  Serial.printf("siri failed: %s\n", why);
}

void counterNonce(uint8_t nonce[12], uint64_t counter) {
  memset(nonce, 0, 4);
  memcpy(nonce + 4, &counter, 8);
}

bool send(Link& link, const Bytes& header, const Bytes& message) {
  if (!link.open) return false;
  Bytes plain;
  plain.reserve(1 + header.size() + message.size());
  plain.push_back(header.size());
  plain.insert(plain.end(), header.begin(), header.end());
  plain.insert(plain.end(), message.begin(), message.end());
  Bytes out(4 + plain.size() + 16);
  out[0] = 1;
  out[1] = plain.size() >> 16;
  out[2] = plain.size() >> 8;
  out[3] = plain.size();
  uint8_t nonce[12];
  counterNonce(nonce, link.sendCount++);
  unsigned long long length = 0;
  crypto_aead_chacha20poly1305_ietf_encrypt(out.data() + 4, &length, plain.data(), plain.size(), out.data(), 4,
                                            nullptr, nonce, link.readKey);
  if (link.client.write(out.data(), out.size()) == out.size()) return true;
  link.close();
  return false;
}

Bytes eventHeader(const char* protocol, const char* event) {
  Bytes h;
  wDict(h, 2);
  wString(h, "protocol"); wString(h, protocol);
  wString(h, "event"); wString(h, event);
  return h;
}

void sendClose(int reason) {
  Bytes m;
  wDict(m, 2);
  wString(m, "streamId"); wInt(m, voice.streamId);
  wString(m, "reason"); wInt(m, reason);
  send(*voice.link, eventHeader("dataSend", "close"), m);
}

// Sends queued audio once the TV has accepted the stream.
void flushAudio() {
  if (voice.result != hds::Result::Pending || voice.streamId < 0 || voice.finalSent) return;
  while (int(voice.queue.size()) >= FRAMES_PER_MESSAGE || voice.released) {
    const int count = min(int(voice.queue.size()), FRAMES_PER_MESSAGE);
    const bool last = voice.released && count == int(voice.queue.size());
    Bytes m;
    wDict(m, 3);
    wString(m, "packets");
    wArray(m, count);
    for (int i = 0; i < count; i++) {
      wDict(m, 2);
      wString(m, "data"); wData(m, voice.queue[i].data.data(), voice.queue[i].data.size());
      wString(m, "metadata");
      wDict(m, 2);
      wString(m, "rms"); wFloat(m, voice.queue[i].rms);
      wString(m, "sequenceNumber"); wInt(m, voice.sequence++);
    }
    wString(m, "streamId"); wInt(m, voice.streamId);
    wString(m, "endOfStream"); wBool(m, last);
    voice.queue.erase(voice.queue.begin(), voice.queue.begin() + count);
    if (!send(*voice.link, eventHeader("dataSend", "data"), m)) return failVoice("Connection lost");
    if (last) {
      voice.finalSent = true;
      return;
    }
  }
}

void handle(Link& link, const uint8_t* plain, size_t length) {
  if (!length || size_t(plain[0]) + 1 > length) return;
  Reader headerReader{plain + 1, plain + 1 + plain[0]};
  Reader bodyReader{plain + 1 + plain[0], plain + length};
  Dict header = headerReader.dict(), body = bodyReader.dict();
  if (!headerReader.ok) return;
  const String protocol = header["protocol"].text;
  const String event = header["event"].text, request = header["request"].text, response = header["response"].text;
  Serial.printf("hds < %s %s%s%s\n", protocol.c_str(), event.c_str(), request.c_str(), response.c_str());

  if (request.length()) {
    const bool hello = protocol == "control" && request == "hello";
    Bytes h, empty;
    wDict(h, 4);
    wString(h, "protocol"); wString(h, protocol.c_str());
    wString(h, "response"); wString(h, request.c_str());
    wString(h, "id"); wInt(h, header["id"].number);
    wString(h, "status"); wInt(h, hello ? 0 : 5);  // 5: we don't handle that protocol
    wDict(empty, 0);
    send(link, h, empty);
    if (hello) {
      link.helloDone = true;
      changed();
    }
  } else if (protocol == "targetControl" && event == "whoami") {
    link.target = body["identifier"].number;
    for (Link& other : links)
      if (&other != &link && other.open && other.target == link.target) other.close();
    changed();
  } else if (&link != voice.link || voice.result != hds::Result::Pending) {
    return;
  } else if (response == "open" && header["id"].number == voice.requestId) {
    if (header["status"].number != 0 || !body.count("streamId")) return failVoice("Apple TV refused");
    voice.streamId = body["streamId"].number;
    flushAudio();
  } else if (protocol == "dataSend" && event == "ack" && body["streamId"].number == voice.streamId) {
    sendClose(0);
    voice.result = hds::Result::Sent;
  } else if (protocol == "dataSend" && event == "close" && body["streamId"].number == voice.streamId) {
    // The TV may close early once Siri has heard enough: that counts as delivered.
    if (body["reason"].number == 0) voice.result = hds::Result::Sent;
    else failVoice("Apple TV closed");
  }
}

// Decrypts the next complete frame in the link's buffer. Returns false when none is left.
bool nextFrame(Link& link) {
  if (link.in.size() < 4) return false;
  const size_t length = (size_t(link.in[1]) << 16) | (link.in[2] << 8) | link.in[3];
  if (link.in[0] != 1 || length > 4096) { link.close(); return false; }
  const size_t total = 4 + length + 16;
  if (link.in.size() < total) return false;
  Bytes plain(length + 1);
  uint8_t nonce[12];
  counterNonce(nonce, link.receiveCount);
  unsigned long long size = 0;
  auto decrypt = [&](const uint8_t* key) {
    return crypto_aead_chacha20poly1305_ietf_decrypt(plain.data(), &size, nullptr, link.in.data() + 4, length + 16,
                                                     link.in.data(), 4, nonce, key) == 0;
  };
  bool good = false;
  if (link.keyed) {
    good = decrypt(link.writeKey);
  } else {  // the first frame tells us which prepared session this connection belongs to
    for (Session& s : sessions) {
      if (s.used && decrypt(s.writeKey)) {
        memcpy(link.readKey, s.readKey, 32);
        memcpy(link.writeKey, s.writeKey, 32);
        s.used = false;
        link.keyed = good = true;
        break;
      }
    }
  }
  if (!good) {
    Serial.println("hds decrypt failed");
    link.close();
    return false;
  }
  link.receiveCount++;
  link.in.erase(link.in.begin(), link.in.begin() + total);
  handle(link, plain.data(), size);
  return link.open;
}

void acceptLinks() {
  NetworkClient incoming = server.accept();
  if (!incoming) return;
  Link* slot = nullptr;
  for (Link& l : links)
    if (!l.open) { slot = &l; break; }
  if (!slot) {  // replace the oldest
    slot = &links[0];
    for (Link& l : links)
      if (l.since < slot->since) slot = &l;
    slot->close();
  }
  slot->client = incoming;
  slot->client.setNoDelay(true);
  slot->in.clear();
  slot->sendCount = slot->receiveCount = 0;
  slot->keyed = slot->helloDone = false;
  slot->target = 0;
  slot->since = millis();
  slot->open = true;
}

Link* activeLink() {
  for (Link& l : links)
    if (l.open && l.helloDone && l.target && l.target == activeTarget) return &l;
  return nullptr;
}

// ---------------- HomeKit services (UUIDs from hap-nodejs) ----------------
}  // namespace

CUSTOM_SERV(TargetControlManagement, 00000122-0000-1000-8000-0026BB765291)
CUSTOM_SERV(TargetControl, 00000125-0000-1000-8000-0026BB765291)
CUSTOM_SERV(SiriService, 00000133-0000-1000-8000-0026BB765291)
CUSTOM_SERV(AudioStreamManagement, 00000127-0000-1000-8000-0026BB765291)
CUSTOM_SERV(DataStreamTransportManagement, 00000129-0000-1000-8000-0026BB765291)
CUSTOM_CHAR_TLV8(SupportedRemoteConfig, 00000123-0000-1000-8000-0026BB765291, PR);
CUSTOM_CHAR_TLV8(TargetList, 00000124-0000-1000-8000-0026BB765291, PR + PW + WR);
CUSTOM_CHAR(TargetId, 000000E7-0000-1000-8000-0026BB765291, PR + PW + EV, UINT32, 0, 0, 0xFFFFFFFF, true);
CUSTOM_CHAR_TLV8(ButtonEvent, 00000126-0000-1000-8000-0026BB765291, PR + EV);
CUSTOM_CHAR(SiriInputType, 00000132-0000-1000-8000-0026BB765291, PR, UINT8, 0, 0, 1, true);
CUSTOM_CHAR_TLV8(SupportedAudioConfig, 00000115-0000-1000-8000-0026BB765291, PR);
CUSTOM_CHAR_TLV8(SelectedAudioConfig, 00000128-0000-1000-8000-0026BB765291, PR + PW);
CUSTOM_CHAR_TLV8(SetupDataStream, 00000131-0000-1000-8000-0026BB765291, PR + PW + WR);
CUSTOM_CHAR_TLV8(SupportedDataStreamConfig, 00000130-0000-1000-8000-0026BB765291, PR);
CUSTOM_CHAR_STRING(StreamVersion, 00000037-0000-1000-8000-0026BB765291, PR, "1.0");

namespace {

Preferences store;  // Apple TV list and selection survive restarts

struct Management : Service::TargetControlManagement {
  SpanCharacteristic* list;
  SpanCharacteristic* targetId = nullptr;
  std::map<uint32_t, Bytes> targets;  // raw configuration per Apple TV

  Management() {
    setBase64(new Characteristic::SupportedRemoteConfig(), "AQEKAgLoAwNbAQFlAgIBAAEBZgICAgABAWcCAgMAAQFoAgIEAAEBaQICBQABAWoCAgYAAQFrAgIHAAEBbAICCAABAW0CAgkAAQFuAgIKAAEBcAICDAABAXECAg0AAQFvAgILAAQBAQ==");
    list = new Characteristic::TargetList();
    load();
  }
  Bytes serialized() {
    Bytes out;
    for (auto& t : targets) {
      if (!out.empty()) { out.push_back(0); out.push_back(0); }
      addTlv(out, 2, t.second.data(), t.second.size());
    }
    return out;
  }
  static uint32_t idOf(const Bytes& config) {
    const Bytes raw = getTlv(config, 1);
    uint32_t id = 0;
    for (size_t i = 0; i < raw.size() && i < 4; i++) id |= uint32_t(raw[i]) << (8 * i);
    return id;
  }
  // Stored as repeated [2-byte length][configuration].
  void load() {
    Bytes blob(store.getBytesLength("targets"));
    if (blob.size()) store.getBytes("targets", blob.data(), blob.size());
    for (size_t i = 0; i + 2 <= blob.size();) {
      const size_t n = blob[i] | (blob[i + 1] << 8);
      if (i + 2 + n > blob.size()) break;
      Bytes config(blob.begin() + i + 2, blob.begin() + i + 2 + n);
      targets[idOf(config)] = config;
      i += 2 + n;
    }
    const Bytes now = serialized();
    setBytes(list, now.data(), now.size());
  }
  void save() {
    Bytes blob;
    for (auto& t : targets) {
      blob.push_back(t.second.size() & 0xFF);
      blob.push_back(t.second.size() >> 8);
      blob.insert(blob.end(), t.second.begin(), t.second.end());
    }
    if (blob.size()) store.putBytes("targets", blob.data(), blob.size());
    else store.remove("targets");
  }
  void select(uint32_t id) {
    activeTarget = id;
    store.putUInt("active", id);
  }
  boolean update() override {
    const Bytes request = newBytes(list);
    const Bytes op = getTlv(request, 1), config = getTlv(request, 2);
    if (op.size() != 1) return false;
    const uint32_t id = idOf(config);
    // An update may carry only the changed fields, so keep a stored configuration as it is.
    if (op[0] == OP_ADD || (op[0] == OP_UPDATE && !targets.count(id))) targets[id] = config;
    else if (op[0] == OP_REMOVE && getTlv(config, 4).empty()) targets.erase(id);
    else if (op[0] == OP_RESET) targets.clear();
    if (op[0] == OP_ADD || op[0] == OP_REMOVE || op[0] == OP_RESET) save();
    const Bytes response = serialized();
    setBytes(list, response.data(), response.size());
    if (!targets.count(activeTarget)) {
      const uint32_t next = targets.empty() ? 0 : targets.begin()->first;
      select(next);
      targetId->setVal(next);
    }
    changed();
    return true;
  }
};

struct Control : Service::TargetControl {
  SpanCharacteristic *active, *id;
  Management* management;
  Control(Management* m) : management(m) {
    active = new Characteristic::Active(0);
    id = new Characteristic::TargetId(activeTarget);
    new Characteristic::ButtonEvent();
  }
  boolean update() override {
    if (id->updated()) management->select(id->getNewVal<uint32_t>());
    changed();
    return true;
  }
};

struct Transport : Service::DataStreamTransportManagement {
  SpanCharacteristic* setup;
  Transport() {
    setup = new Characteristic::SetupDataStream();
    setBase64(new Characteristic::SupportedDataStreamConfig(), "AQMBAQA=");
    new Characteristic::StreamVersion();
  }
  boolean update() override {
    const Bytes controllerSalt = getTlv(newBytes(setup), 3);
    if (controllerSalt.size() != 32) return false;
    uint8_t salt[64], accessorySalt[32];
    esp_fill_random(accessorySalt, 32);
    memcpy(salt, controllerSalt.data(), 32);
    memcpy(salt + 32, accessorySalt, 32);
    const uint8_t* secret = homeSpan.currentSharedSecret();
    const mbedtls_md_info_t* sha = mbedtls_md_info_from_type(MBEDTLS_MD_SHA512);
    auto derive = [&](const char* info, uint8_t* key) {
      return mbedtls_hkdf(sha, salt, 64, secret, 32, (const uint8_t*)info, strlen(info), key, 32) == 0;
    };
    Session& s = sessions[nextSession++ % MAX_LINKS];
    if (!derive("HDS-Read-Encryption-Key", s.readKey) || !derive("HDS-Write-Encryption-Key", s.writeKey)) return false;
    s.used = true;
    const uint8_t status = 0, port[] = {1, 2, uint8_t(PORT & 0xFF), uint8_t(PORT >> 8)};
    Bytes response;
    addTlv(response, 1, &status, 1);
    addTlv(response, 2, port, sizeof(port));
    addTlv(response, 3, accessorySalt, 32);
    setBytes(setup, response.data(), response.size());
    return true;
  }
};

char code[9];
volatile uint8_t wifiReason = 0;
Management* remoteSetup = nullptr;

}  // namespace

namespace hds {

void begin(void (*onStateChange)()) {
  static bool started = false;
  if (onStateChange) onChange = onStateChange;
  if (started) return;
  started = true;

  store.begin("probe");  // same namespace as the test firmware, so the pairing code stays
  String saved = store.getString("code", "");
  if (saved.length() != 8) {
    saved = String(10000000 + esp_random() % 89999999);
    store.putString("code", saved);
  }
  strlcpy(code, saved.c_str(), sizeof(code));
  activeTarget = store.getUInt("active", 0);

  homeSpan.setLogLevel(0);
  const wificonfig::Details wifi = wificonfig::load();
  if (wifi.ssid.length()) homeSpan.setWifiCredentials(wifi.ssid.c_str(), wifi.password.c_str());
  homeSpan.setPairingCode(code, false);
  homeSpan.setQRID(SETUP_ID);
  homeSpan.setControllerCallback([]() { changed(); });
  WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info) { wifiReason = info.wifi_sta_disconnected.reason; },
               ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  homeSpan.begin(static_cast<Category>(32), "S3 Stick Remote", "s3stick", "StickS3 Siri Voice Remote");  // 32 = Target Controller

  new SpanAccessory();
  new Service::AccessoryInformation();
  new Characteristic::Identify();
  new Characteristic::Name("S3 Stick Remote");
  new Characteristic::Manufacturer("DIY on M5Stack");
  new Characteristic::Model("StickS3 Siri Voice Remote");
  static char serial[16];  // from the chip's own hardware address, so every stick differs
  snprintf(serial, sizeof(serial), "S3-%012llX", ESP.getEfuseMac());
  new Characteristic::SerialNumber(serial);
  new Characteristic::FirmwareRevision("1.0.0");

  Management* management = remoteSetup = new Management();
  management->setPrimary();
  management->targetId = (new Control(management))->id;
  Transport* transport = new Transport();
  auto* audio = new Service::AudioStreamManagement();
  setBase64(new Characteristic::SupportedAudioConfig(), "AQ4BAQMCCQEBAQIBAAMBAQ==");
  setBase64(new Characteristic::SelectedAudioConfig(), "AREBAQMCDAEBAQIBAAMBAQQBFA==");
  auto* siri = new Service::SiriService();
  new Characteristic::SiriInputType(0);
  siri->addLink(transport)->addLink(audio);
}

void sleep() {
  if (sleeping || !wifiUp() || !paired()) return;
  sleeping = true;
  for (Link& link : links)
    if (link.open) link.close();
  WiFi.disconnect(true);  // true: radio off
  Serial.println("siri sleep: wifi off");
}

// HomeSpan reconnects by itself once it is polled again.
void wake() {
  if (!sleeping) return;
  sleeping = false;
  WiFi.mode(WIFI_STA);
  Serial.println("siri wake: wifi on");
}

void pollStream() {
  if (sleeping) return;  // polling HomeSpan or the server would be pointless or reconnect Wi-Fi
  static bool serving = false;
  if (!serving) {
    if (!wifiUp()) return;
    server.begin();
    serving = true;
  }
  acceptLinks();
  for (Link& link : links) {
    if (!link.open) continue;
    uint8_t chunk[256];
    int n;
    while ((n = link.client.available()) > 0 && link.in.size() < 8192) {
      n = link.client.read(chunk, min(n, int(sizeof(chunk))));
      if (n <= 0) break;
      link.in.insert(link.in.end(), chunk, chunk + n);
    }
    while (link.open && nextFrame(link)) {}
    if (link.open && !link.client.connected()) {
      link.close();
      if (&link == voice.link) failVoice("Connection lost");
      changed();
    }
  }
}

void poll() {
  if (sleeping) return;
  homeSpan.poll();
  pollStream();
}

// Asked each time: HomeSpan loads saved pairings only after its first poll.
bool paired() { return homeSpan.controllerListBegin() != homeSpan.controllerListEnd(); }
const char* pairingCode() { return code; }
void unpair() {
  if (!remoteSetup) return;
  for (Link& link : links)
    if (link.open) link.close();
  remoteSetup->targets.clear();
  remoteSetup->save();
  remoteSetup->select(0);
  remoteSetup->targetId->setVal(0);
  setBytes(remoteSetup->list, nullptr, 0);
  homeSpan.processSerialCommand("U");  // HomeSpan's own unpair command
  changed();
}

const char* pairingUri() {
  static HapQR qr;
  return qr.get(strtoul(code, nullptr, 10), SETUP_ID, 32);
}

uint8_t wifiError() { return wifiReason; }

bool wifiUp() { return WiFi.status() == WL_CONNECTED; }
bool ready() { return wifiUp() && activeLink(); }

bool open() {
  voice = Voice();
  voice.link = activeLink();
  if (!voice.link) {
    voice.error = "TV not connected";
    return false;
  }
  voice.result = Result::Pending;
  voice.requestId = esp_random() & 0x7FFFFFFF;
  Bytes h, m;
  wDict(h, 3);
  wString(h, "protocol"); wString(h, "dataSend");
  wString(h, "request"); wString(h, "open");
  wString(h, "id"); wInt(h, voice.requestId);
  wDict(m, 2);
  wString(m, "target"); wString(m, "controller");
  wString(m, "type"); wString(m, "audio.siri");
  if (!send(*voice.link, h, m)) failVoice("Connection lost");
  return voice.result == Result::Pending;
}

void frame(const uint8_t* data, size_t length, float rms) {
  if (voice.result != Result::Pending || voice.released || voice.queue.size() >= 400) return;
  voice.queue.push_back({Bytes(data, data + length), rms});
  flushAudio();
}

void finish() {
  voice.released = true;
  flushAudio();
}

Result result() { return voice.result; }

void abort() {
  if (voice.result == Result::Pending && voice.streamId >= 0) sendClose(3);  // 3 = cancelled
  failVoice(voice.streamId < 0 ? "No answer from TV" : "No confirmation");
}

const char* error() { return voice.error; }

}  // namespace hds

#endif
