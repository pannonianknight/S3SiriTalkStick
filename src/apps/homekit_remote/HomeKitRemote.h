#pragma once
#include "../../core/App.h"

class HomeKitRemote : public App {
 public:
  const char* name() const override { return "HomeKit"; }
  void enter() override;
  void draw() override;
  void onInput(Input input) override;
  void background() override;

 private:
  bool started_ = false;  // HomeSpan cannot be stopped, so it starts once and keeps running
  int slot_ = 0;
};
