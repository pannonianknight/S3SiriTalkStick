#pragma once
#include <stdint.h>
#include "App.h"

class Launcher {
 public:
  explicit Launcher(App** apps);
  void begin();
  void update();

 private:
  App** apps_;
  int appCount_ = 0;
  int selected_ = 0;
  App* active_ = nullptr;
  bool asleep_ = false;
  void telemetry();
  void wake();
  void lightSleep();
  bool screenOn_ = true;
  bool swallow_ = false;
  uint32_t lastInput_ = 0;

  void drawMenu();
  void handle(Input input);
  void goHome();
  void powerOff();
  void setScreen(bool on);
};
