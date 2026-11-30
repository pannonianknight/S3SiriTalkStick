#pragma once
#include "../../core/App.h"

// Push-to-talk straight to the Apple TV: hold A, speak, release. No Mac involved.
class SiriDirect : public App {
 public:
  const char* name() const override { return "Siri"; }
  bool holdWakes() const override { return true; }
  void enter() override;
  void draw() override;
  void onInput(Input input) override;
  void background() override;
  void sleep() override;
  void wake() override;
  void exit() override { active_ = false; }

 private:
  bool active_ = false;
  void talk();
  void show(const char* title, const char* detail, int color);
};
