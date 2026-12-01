#include "../../../config.h"
#if ENABLE_SIRI_DIRECT

#include "SiriDirect.h"
#include "DataStream.h"
#include "Pairing.h"
#include "../../core/Ui.h"
#include <M5Unified.h>
#include <opus.h>
#include "../../core/WifiConfig.h"
#include "../../core/Sounds.h"

namespace {

constexpr uint32_t SAMPLE_RATE = 16000;
constexpr size_t SAMPLES = 320;  // 20 ms
constexpr uint32_t MAX_TALK_MS = 15000;
constexpr int TAIL_FRAMES = 15;  // 300 ms of silence so the last word is not cut off

// The mic fills buffers in the background (up to two queued), so we rotate three.
int16_t buffers[3][SAMPLES];
OpusEncoder* encoder = nullptr;
volatile bool dirty = false;
uint32_t encodeMax = 0;

void encode(const int16_t* pcm) {
  uint8_t packet[400];
  float sum = 0;
  for (size_t i = 0; i < SAMPLES; i++) sum += float(pcm[i]) * pcm[i];
  const uint32_t before = micros();
  const int n = opus_encode(encoder, pcm, SAMPLES, packet, sizeof(packet));
  encodeMax = max(encodeMax, uint32_t(micros() - before));
  if (n > 0) hds::frame(packet, n, sqrtf(sum / SAMPLES) / 32768.0f);
}

// Idle screen: microphone, a blue bar pointing at the front button, and the hint.
void drawHome() {
  auto& d = M5.Display;
  d.fillScreen(TFT_BLACK);
  const int x = d.width() / 2;
  d.fillRoundRect(x - 11, 30, 23, 47, 11, TFT_WHITE);    // microphone head
  d.fillArc(x, 66, 19, 24, 0, 180, TFT_WHITE);           // holder
  d.fillRoundRect(x - 24, 56, 6, 13, 2, TFT_WHITE);
  d.fillRoundRect(x + 19, 56, 6, 13, 2, TFT_WHITE);
  d.fillRect(x - 2, 89, 5, 11, TFT_WHITE);               // stem
  d.fillRoundRect(x - 17, 98, 35, 6, 3, TFT_WHITE);      // base
  d.fillRoundRect(x - 50, 122, 101, 13, 6, d.color565(20, 135, 250));

  char battery[20];
  snprintf(battery, sizeof(battery), "Battery %d%%", (int)M5.Power.getBatteryLevel());
  d.setFont(&fonts::FreeSansBold9pt7b);
  ui::line("hold to speak", 148, 1, TFT_WHITE);
  ui::line(battery, 190, 1, TFT_WHITE);
  d.setFont(&fonts::Font0);
  ui::line("hold side for menu", 220, 1, TFT_DARKGREY);
}

}  // namespace

void SiriDirect::enter() {
  active_ = true;
  hds::begin([]() { dirty = true; });
  if (!encoder) {
    int error = 0;
    encoder = opus_encoder_create(SAMPLE_RATE, 1, OPUS_APPLICATION_VOIP, &error);
    if (encoder) {
      opus_encoder_ctl(encoder, OPUS_SET_COMPLEXITY(1));
      opus_encoder_ctl(encoder, OPUS_SET_BITRATE(24000));
      opus_encoder_ctl(encoder, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
    }
  }
  draw();
}

void SiriDirect::draw() {
  if (!hds::wifiUp()) show("Wi-Fi...", "Connecting", TFT_DARKGREY);
  else if (!hds::paired()) drawPairingCode();
  else if (hds::ready()) drawHome();
  else show("No TV yet", "Waiting for Apple TV", TFT_DARKGREY);
}

void SiriDirect::background() {
  hds::poll();
  static bool wasReady = false, wasUp = false;
  static uint32_t checked = 0, reported = 0;
  if (millis() - checked > 500) {
    checked = millis();
    if (wasReady != hds::ready() || wasUp != hds::wifiUp()) dirty = true;
    wasReady = hds::ready();
    wasUp = hds::wifiUp();
  }
  if (millis() - reported > 5000) {
    reported = millis();
    if (!hds::wifiUp()) Serial.printf("siri wificheck reason=%u %s\n", hds::wifiError(), wificonfig::report());
    Serial.printf("siri wifi=%d paired=%d tv=%d heap=%u\n", hds::wifiUp(), hds::paired(), hds::ready(), ESP.getFreeHeap());
  }
  static uint32_t drawn = 0;
  // Keep the request while the screen is off, so the screen is correct when it wakes.
  if (active_ && dirty && M5.Display.getBrightness() && millis() - drawn > 500) {
    dirty = false;
    drawn = millis();
    draw();
  }
}

void SiriDirect::sleep() { hds::sleep(); }

void SiriDirect::wake() {
  hds::wake();
  if (active_) dirty = true;
}

void SiriDirect::onInput(Input input) {
  if (input == Input::AHold) talk();
}

void SiriDirect::show(const char* title, const char* detail, int color) {
  M5.Display.fillScreen(TFT_BLACK);
  ui::line(title, 80, strlen(title) <= 7 ? 3 : 2, color);
  ui::line(detail, 130, 1, color);
  char battery[20];
  snprintf(battery, sizeof(battery), "Battery %d%%", (int)M5.Power.getBatteryLevel());
  ui::footer("hold side: menu", battery);
}

void SiriDirect::talk() {
  if (!encoder || !hds::ready()) {
    show("Not ready", hds::wifiUp() ? "TV not connected" : "No Wi-Fi", TFT_RED);
    playSound(Sound::Failed);
    delay(1500);
    draw();
    return;
  }
  // Chirp first: the mic and speaker share the audio hardware, so only one can run.
  show("Wait", "", TFT_DARKGREY);
  playSound(Sound::Ready);
  M5.Speaker.end();
  M5.Mic.begin();

  opus_encoder_ctl(encoder, OPUS_RESET_STATE);
  encodeMax = 0;
  const bool opened = hds::open();
  if (opened) show("Speak", "Release to send", TFT_GREEN);

  int next = 0;
  uint32_t recorded = 0;
  const uint32_t start = millis();
  while (opened && hds::result() == hds::Result::Pending && M5.BtnA.isPressed() && millis() - start < MAX_TALK_MS) {
    if (M5.Mic.record(buffers[next], SAMPLES, SAMPLE_RATE)) {
      next = (next + 1) % 3;
      // After two newer requests, the oldest buffer is full.
      if (++recorded > 2) encode(buffers[next]);
    }
    hds::pollStream();
    M5.update();
    delay(1);
  }
  while (M5.Mic.isRecording()) delay(1);
  M5.Mic.end();
  M5.Speaker.begin();

  if (opened) {
    memset(buffers[0], 0, sizeof(buffers[0]));
    for (int i = 0; i < TAIL_FRAMES; i++) encode(buffers[0]);
    hds::finish();
    show("Sending", "", TFT_YELLOW);
    const uint32_t released = millis();
    while (hds::result() == hds::Result::Pending && millis() - released < 8000) {
      hds::poll();
      hds::finish();
      delay(2);
    }
    if (hds::result() == hds::Result::Pending) hds::abort();
  }
  const bool sent = hds::result() == hds::Result::Sent;
  Serial.printf("siri result=%d frames=%u encode_max_us=%u %s\n", sent, (unsigned)recorded, (unsigned)encodeMax, hds::error());
  if (sent) show("Sent", "Check Siri on the TV", TFT_GREEN);
  else show("Failed", hds::error(), TFT_RED);
  playSound(sent ? Sound::Sent : Sound::Failed);
  delay(1500);
  M5.update();
  draw();
}

#endif
