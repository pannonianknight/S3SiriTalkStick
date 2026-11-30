#pragma once
#include "../../core/App.h"

// Pairing number and QR code, filling the whole screen.
void drawPairingCode();

// Shows the Home app pairing code and lets you reset the pairing.
class Pairing : public App {
 public:
  const char* name() const override { return "Pairing"; }
  void enter() override;
  void draw() override;
  void onInput(Input input) override;
  void background() override;
  void exit() override { active_ = false; }

 private:
  bool active_ = false;
  bool confirming_ = false;
  int shown_ = -1;
};
