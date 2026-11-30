#include "../../../config.h"
#if ENABLE_WIFI_DRIVE

#include "WifiSetup.h"
#include <M5Unified.h>
#include "../../core/WifiConfig.h"
#include "../../core/Ui.h"

#if ARDUINO_USB_MODE
#error "The Wi-Fi USB drive needs USB mode 'USB-OTG (TinyUSB)': build with tools/build.sh"
#endif
#include <USB.h>
#include <USBMSC.h>

namespace {

// A tiny FAT12 disk kept in memory: boot sector, one FAT, four root folder sectors, data.
constexpr uint32_t SECTOR = 512, SECTORS = 128;
constexpr uint32_t FAT_AT = 1, ROOT_AT = 2, ROOT_SECTORS = 4, DATA_AT = ROOT_AT + ROOT_SECTORS;
constexpr size_t DISK_BYTES = SECTORS * SECTOR;
uint8_t* disk = nullptr;  // in PSRAM
USBMSC msc;  // must be global so the drive is part of the USB device from the start
volatile bool ejected = false;
volatile uint32_t lastWrite = 0;

int32_t readDisk(uint32_t lba, uint32_t offset, void* buffer, uint32_t size) {
  const uint32_t at = lba * SECTOR + offset;
  if (!disk || at + size > DISK_BYTES) return -1;
  memcpy(buffer, disk + at, size);
  return size;
}

int32_t writeDisk(uint32_t lba, uint32_t offset, uint8_t* buffer, uint32_t size) {
  const uint32_t at = lba * SECTOR + offset;
  if (!disk || at + size > DISK_BYTES) return -1;
  memcpy(disk + at, buffer, size);
  lastWrite = millis();
  return size;
}

bool startStop(uint8_t, bool start, bool loadEject) {
  if (loadEject && !start) ejected = true;
  return true;
}

void put16(uint8_t* p, uint16_t v) { p[0] = v; p[1] = v >> 8; }
uint16_t get16(const uint8_t* p) { return p[0] | (p[1] << 8); }

// Builds a fresh disk. The saved password is never written to it.
void makeDisk() {
  memset(disk, 0, DISK_BYTES);
  uint8_t* boot = disk;
  memcpy(boot, "\xEB\x3C\x90MSDOS5.0", 11);
  put16(boot + 11, SECTOR);
  boot[13] = 1;                               // sectors per cluster
  put16(boot + 14, 1);                        // reserved sectors
  boot[16] = 1;                               // number of FATs
  put16(boot + 17, ROOT_SECTORS * SECTOR / 32);
  put16(boot + 19, SECTORS);
  boot[21] = 0xF8;
  put16(boot + 22, 1);                        // sectors per FAT
  put16(boot + 24, 1);
  put16(boot + 26, 1);
  boot[36] = 0x80;
  boot[38] = 0x29;
  memcpy(boot + 39, "S3WF", 4);
  memcpy(boot + 43, "S3STICK    FAT12   ", 19);
  put16(boot + 510, 0xAA55);

  const String text = "# Type your Wi-Fi after the = signs, save, then eject this drive.\r\n"
                      "# No quotes needed. The stick works with 2.4 GHz Wi-Fi only.\r\n"
                      "# Leave password empty to keep the current one (same network only).\r\n"
                      "ssid=" + wificonfig::load().ssid + "\r\n"
                      "password=\r\n";
  const uint8_t fat[] = {0xF8, 0xFF, 0xFF, 0xFF, 0x0F};  // the file is one cluster (number 2)
  memcpy(disk + FAT_AT * SECTOR, fat, sizeof(fat));
  uint8_t* root = disk + ROOT_AT * SECTOR;
  memcpy(root, "S3STICK    ", 11);
  root[11] = 0x08;                            // volume label
  uint8_t* file = root + 32;
  memcpy(file, "WIFI    TXT", 11);
  file[11] = 0x20;
  put16(file + 26, 2);
  put16(file + 28, text.length());
  memcpy(disk + DATA_AT * SECTOR, text.c_str(), text.length());
}

// Reads WIFI.TXT wherever the computer's editor put it.
String readFile() {
  const uint8_t* root = disk + ROOT_AT * SECTOR;
  for (uint32_t i = 0; i < ROOT_SECTORS * SECTOR / 32; i++) {
    const uint8_t* entry = root + i * 32;
    if (entry[0] == 0) break;
    if (entry[0] == 0xE5 || entry[11] == 0x0F || (entry[11] & 0x18) || memcmp(entry, "WIFI    TXT", 11)) continue;
    uint32_t cluster = get16(entry + 26), left = get16(entry + 28);
    if (left > 2048) return "";
    String out;
    while (left && cluster >= 2 && DATA_AT + cluster - 2 < SECTORS) {
      const uint32_t n = min(left, SECTOR);
      out.concat((const char*)disk + (DATA_AT + cluster - 2) * SECTOR, n);
      left -= n;
      const uint16_t pair = get16(disk + FAT_AT * SECTOR + cluster * 3 / 2);
      cluster = (cluster & 1) ? pair >> 4 : pair & 0xFFF;
    }
    return out;
  }
  return "";
}

// The text after "key=" on its own line. Spaces and symbols inside it are kept.
String valueOf(const String& text, const char* key) {
  const String prefix = String(key) + "=";
  for (int from = 0; from < int(text.length());) {
    int to = text.indexOf('\n', from);
    if (to < 0) to = text.length();
    String line = text.substring(from, to);
    from = to + 1;
    if (line.endsWith("\r")) line.remove(line.length() - 1);
    if (line.startsWith("\xEF\xBB\xBF")) line.remove(0, 3);
    if (line.startsWith(prefix)) {
      // Everything after "=" is the value, taken as typed (apart from curly quotes).
      String value = line.substring(prefix.length());
      wificonfig::plainQuotes(value);
      return value;
    }
  }
  return "";
}

}  // namespace

void WifiSetup::begin() {
  disk = static_cast<uint8_t*>(ps_malloc(DISK_BYTES));
  msc.vendorID("M5Stack");
  msc.productID("S3 Stick");
  msc.productRevision("1.0");
  msc.onRead(readDisk);
  msc.onWrite(writeDisk);
  msc.onStartStop(startStop);
  msc.mediaPresent(false);  // the drive stays empty until this screen is open
  msc.begin(SECTORS, SECTOR);
}

void WifiSetup::enter() {
  active_ = true;
  message_ = disk ? nullptr : "Out of memory";
  if (!disk) return draw();
  ejected = false;
  lastWrite = 0;
  makeDisk();
  msc.mediaPresent(true);
  draw();
}

void WifiSetup::exit() {
  active_ = false;
  msc.mediaPresent(false);
}

void WifiSetup::draw() {
  M5.Display.fillScreen(TFT_BLACK);
  ui::line("Wi-Fi setup", 8, 2, TFT_WHITE);
  if (message_) {
    ui::line(message_, 110, 1, TFT_YELLOW);
    ui::footer("hold side: menu");
    return;
  }
  const char* steps[] = {"1. Connect USB", "to a computer", "", "2. Open the drive", "S3STICK", "",
                         "3. Edit WIFI.TXT", "and save", "", "4. Eject the drive"};
  for (int i = 0; i < 10; i++) ui::line(steps[i], 48 + i * 14, 1, TFT_WHITE);
  ui::footer("front: apply", "hold side: menu");
}

void WifiSetup::apply() {
  const String text = readFile();
  const wificonfig::Details current = wificonfig::load();
  wificonfig::Details next{valueOf(text, "ssid"), valueOf(text, "password")};
  if (!next.password.length() && next.ssid == current.ssid) next.password = current.password;
  if (!next.ssid.length()) message_ = "No ssid= line in WIFI.TXT";
  else if (next.ssid.length() > 32 || next.password.length() > 63) message_ = "Name or password too long";
  else if (!next.password.length()) message_ = "Password is missing";
  else if (next.ssid == current.ssid && next.password == current.password) message_ = "Nothing changed";
  else {
    wificonfig::save(next);
    message_ = "Saved. Restarting...";
    draw();
    msc.mediaPresent(false);
    delay(1500);
    ESP.restart();
  }
  // To try again: leave this screen (hold B) and open it again.
  draw();
}

void WifiSetup::onInput(Input input) {
  if (input == Input::AClick && !message_) apply();
}

void WifiSetup::background() {
  if (active_ && ejected) {
    ejected = false;
    apply();
  }
}

#endif
