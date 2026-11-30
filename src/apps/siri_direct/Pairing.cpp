#include "../../../config.h"
#if ENABLE_SIRI_DIRECT

#include "Pairing.h"
#include "DataStream.h"
#include <M5Unified.h>
#include "../../core/Ui.h"

namespace {
int state() { return (hds::wifiUp() ? 1 : 0) | (hds::paired() ? 2 : 0) | (hds::ready() ? 4 : 0); }
}

void drawPairingCode() {
  M5.Display.fillScreen(TFT_BLACK);
  ui::line("Pair me", 6, 2, TFT_YELLOW);
  // QR code with the white border scanners need.
  M5.Display.fillRect(3, 30, 129, 129, TFT_WHITE);
  M5.Display.qrcode(hds::pairingUri(), 11, 38, 113, 3);
  const String code = hds::pairingCode();
  const String spaced = code.substring(0, 4) + " " + code.substring(4);
  ui::line(spaced.c_str(), 170, 2, TFT_WHITE);
  ui::line("Scan in the Home app", 196, 1, TFT_WHITE);
  ui::footer("hold side: menu");
}

// HomeSpan is started and polled by the Siri app, which is always built together with this one.
void Pairing::enter() {
  active_ = true;
  confirming_ = false;
  hds::begin(nullptr);
  draw();
}

void Pairing::draw() {
  shown_ = state();
  M5.Display.fillScreen(TFT_BLACK);
  if (confirming_) {
    ui::line("Reset", 60, 3, TFT_RED);
    ui::line("pairing?", 94, 2, TFT_RED);
    ui::line("front: yes", 150, 2, TFT_WHITE);
    ui::line("side: no", 176, 2, TFT_WHITE);
    return;
  }
  if (hds::wifiUp() && !hds::paired()) return drawPairingCode();
  ui::line("Pairing", 10, 2, TFT_DARKGREY);
  if (!hds::wifiUp()) {
    ui::line("No Wi-Fi", 90, 2, TFT_YELLOW);
    ui::footer("hold side: menu");
    return;
  }
  ui::line("Paired", 80, 3, TFT_GREEN);
  ui::line(hds::ready() ? "TV connected" : "Waiting for TV", 126, 1, TFT_WHITE);
  ui::footer("front: reset", "hold side: menu");
}

void Pairing::onInput(Input input) {
  if (confirming_) {
    if (input == Input::AClick) hds::unpair();
    if (input == Input::AClick || input == Input::BClick) confirming_ = false;
  } else if (input == Input::AClick && hds::paired()) {
    confirming_ = true;
  }
  draw();
}

void Pairing::background() {
  if (active_ && !confirming_ && state() != shown_ && M5.Display.getBrightness()) draw();
}

#endif
