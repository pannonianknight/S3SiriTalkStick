#pragma once
#include "../../core/App.h"

// While open, the stick shows up as a small USB drive holding WIFI.TXT. Edit it, then eject.
class WifiSetup : public App {
 public:
  const char* name() const override { return "Wi-Fi"; }
  void begin();  // call once from setup()
  void enter() override;
  void exit() override;
  void draw() override;
  void onInput(Input input) override;
  void background() override;

 private:
  bool active_ = false;
  const char* message_ = nullptr;
  void apply();
};
