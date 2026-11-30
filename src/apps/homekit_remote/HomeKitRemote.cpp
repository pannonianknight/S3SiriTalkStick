#include "../../../config.h"
#if ENABLE_HOMEKIT_REMOTE

#include "HomeKitRemote.h"
#include <HomeSpan.h>
#include <M5Unified.h>

namespace {

// Names shown on the stick. Each one is a separate button in the Home app,
// numbered in this order. Edit the list to suit your home.
const char* SLOTS[] = {"Lights", "TV", "Scene 1", "Scene 2"};
constexpr int SLOT_COUNT = sizeof(SLOTS) / sizeof(SLOTS[0]);

SpanCharacteristic* events[SLOT_COUNT];

}  // namespace

void HomeKitRemote::enter() {
  if (!started_) {
    homeSpan.begin(Category::ProgrammableSwitches, "S3 Remote");

    new SpanAccessory();
      new Service::AccessoryInformation();
        new Characteristic::Identify();
      new Service::ServiceLabel();
        new Characteristic::ServiceLabelNamespace(1);  // numbered buttons
      for (int i = 0; i < SLOT_COUNT; i++) {
        new Service::StatelessProgrammableSwitch();
          events[i] = new Characteristic::ProgrammableSwitchEvent();
          new Characteristic::ServiceLabelIndex(i + 1);
      }
    started_ = true;
  }
  draw();
}

void HomeKitRemote::draw() {
  M5.Display.fillScreen(TFT_BLACK);
  M5.Display.setTextColor(TFT_DARKGREY, TFT_BLACK);
  M5.Display.setTextSize(1);
  M5.Display.setCursor(0, 4);
  M5.Display.printf(" Button %d of %d\n\n", slot_ + 1, SLOT_COUNT);
  M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
  M5.Display.setTextSize(3);
  M5.Display.printf(" %s\n\n", SLOTS[slot_]);
  M5.Display.setTextColor(TFT_DARKGREY, TFT_BLACK);
  M5.Display.setTextSize(1);
  M5.Display.println(" A: click / double / hold");
  M5.Display.println(" B: next   hold B: menu");
}

void HomeKitRemote::onInput(Input input) {
  if (input == Input::BClick) {
    slot_ = (slot_ + 1) % SLOT_COUNT;
    draw();
    return;
  }
  // HomeKit event values: 0 = single press, 1 = double press, 2 = long press.
  const int value = input == Input::AClick ? 0 : input == Input::ADouble ? 1 : 2;
  events[slot_]->setVal(value);
  M5.Display.fillCircle(M5.Display.width() - 12, 12, 6, TFT_GREEN);
  delay(200);
  draw();
}

void HomeKitRemote::background() {
  if (started_) homeSpan.poll();
}

#endif
