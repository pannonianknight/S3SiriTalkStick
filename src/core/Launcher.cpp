#include "Launcher.h"
#include <M5Unified.h>
#include <WiFi.h>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include "../../config.h"
#include "Ui.h"
#include <esp_system.h>

Launcher::Launcher(App** apps) : apps_(apps) {
  while (apps_[appCount_]) appCount_++;
}

void Launcher::begin() {
  M5.Display.setRotation(0);
  M5.Display.setBrightness(SCREEN_BRIGHTNESS);
  M5.BtnA.setHoldThresh(400);
  M5.BtnB.setHoldThresh(1000);
  lastInput_ = millis();
  if (AUTO_OPEN_FIRST_APP && appCount_) {
    active_ = apps_[0];
    active_->enter();
  } else {
    drawMenu();
  }
}

// One diagnostic line every 5 s, for judging heat and idle behaviour.
void Launcher::telemetry() {
  static uint32_t last = 0;
  if (millis() - last < 5000) return;
  last = millis();
  Serial.printf("tele up=%lu temp=%.1f cpu=%lu wifi=%d screen=%d idle=%d since_input=%lu vbus=%d vbat=%d batt=%d charging=%d reset=%d\n",
                (unsigned long)(millis() / 1000), temperatureRead(), (unsigned long)getCpuFrequencyMhz(),
                WiFi.getMode() != WIFI_OFF, screenOn_, asleep_, (unsigned long)((millis() - lastInput_) / 1000),
                (int)M5.Power.getVBUSVoltage(), (int)M5.Power.getBatteryVoltage(), (int)M5.Power.getBatteryLevel(),
                (int)M5.Power.isCharging(), (int)esp_reset_reason());
}

void Launcher::update() {
  telemetry();
  for (int i = 0; i < appCount_; i++) apps_[i]->background();

  const bool pressed = M5.BtnA.wasPressed() || M5.BtnB.wasPressed();
  if (pressed) {
    lastInput_ = millis();
    const bool slept = asleep_;
    if (asleep_) wake();
    if (!screenOn_) {  // the first press only wakes the screen
      setScreen(true);
      swallow_ = slept || !(M5.BtnA.wasPressed() && active_ && active_->holdWakes());
    }
  }

  if (swallow_) {
    // Ignore everything until the wake-up gesture has completely finished.
    if (!M5.BtnA.isPressed() && !M5.BtnB.isPressed() && millis() - lastInput_ > 600) swallow_ = false;
    return;
  }

  if (M5.BtnB.wasHold()) {
    goHome();
  } else if (M5.BtnB.wasClicked()) {
    handle(Input::BClick);
  } else if (M5.BtnA.wasHold()) {
    handle(Input::AHold);
  } else if (M5.BtnA.wasDecideClickCount()) {
    handle(M5.BtnA.getClickCount() >= 2 ? Input::ADouble : Input::AClick);
  }

  const uint32_t idle = millis() - lastInput_;
  if (screenOn_ && idle > SCREEN_OFF_MS) setScreen(false);
  if (IDLE_SLEEP_MS && !asleep_ && idle > IDLE_SLEEP_MS) {
    asleep_ = true;
    for (int i = 0; i < appCount_; i++) apps_[i]->sleep();
    M5.Speaker.end();
  }
  // Light sleep only on battery (it would drop the USB connection) and only once Wi-Fi is off.
  if (asleep_ && WiFi.getMode() == WIFI_OFF && M5.Power.getVBUSVoltage() < 4000) lightSleep();
  if (AUTO_POWER_OFF_MS && idle > AUTO_POWER_OFF_MS) powerOff();
}

// The menu lists every app, followed by a "Power off" entry.
void Launcher::handle(Input input) {
  if (active_) {
    active_->onInput(input);
    return;
  }
  if (input == Input::BClick) {
    selected_ = (selected_ + 1) % (appCount_ + 1);
    drawMenu();
  } else if (input == Input::AClick) {
    if (selected_ == appCount_) {
      powerOff();
    } else {
      active_ = apps_[selected_];
      active_->enter();
    }
  }
}

void Launcher::goHome() {
  if (!active_) return;
  active_->exit();
  active_ = nullptr;
  drawMenu();
}

void Launcher::drawMenu() {
  M5.Display.fillScreen(TFT_BLACK);
  ui::line("Menu", 10, 2, TFT_DARKGREY);
  for (int i = 0; i <= appCount_; i++) {
    const char* label = i == appCount_ ? "Power off" : apps_[i]->name();
    ui::line(label, 48 + i * 30, 2, i == selected_ ? TFT_YELLOW : TFT_WHITE);
    if (i == selected_) M5.Display.drawRoundRect(2, 42 + i * 30, 131, 28, 5, TFT_YELLOW);
  }
  char battery[20];
  snprintf(battery, sizeof(battery), "Battery %d%%", (int)M5.Power.getBatteryLevel());
  ui::line(battery, 196, 1, TFT_DARKGREY);
  ui::footer("side: next", "front: open");
}

void Launcher::powerOff() {
  M5.Display.fillScreen(TFT_BLACK);
  M5.Display.setCursor(0, 4);
  M5.Display.setTextSize(2);
  M5.Display.println("Bye");
  delay(500);
  M5.Power.powerOff();
}

void Launcher::wake() {
  asleep_ = false;
  M5.Speaker.begin();
  for (int i = 0; i < appCount_; i++) apps_[i]->wake();
}

// Stops the processor until either button (both read low when pressed) is down.
void Launcher::lightSleep() {
  const gpio_num_t buttons[] = {GPIO_NUM_11, GPIO_NUM_12};  // StickS3 front and side
  for (gpio_num_t pin : buttons) gpio_wakeup_enable(pin, GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
  const bool slept = esp_light_sleep_start() == ESP_OK;
  for (gpio_num_t pin : buttons) gpio_wakeup_disable(pin);
  if (!slept) return;
  // That press only wakes the stick.
  lastInput_ = millis();
  swallow_ = true;
  setScreen(true);
  wake();
}

void Launcher::setScreen(bool on) {
  screenOn_ = on;
  if (on) {
    setCpuFrequencyMhz(CPU_ACTIVE_MHZ);  // speed up first, so the wake-up is quick
    M5.Display.wakeup();
    M5.Display.setBrightness(SCREEN_BRIGHTNESS);
  } else {
    M5.Display.setBrightness(0);
    M5.Display.sleep();
    setCpuFrequencyMhz(CPU_IDLE_MHZ);
  }
}
