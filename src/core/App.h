#pragma once

// A = KEY1 (front button), B = KEY2 (side button).
enum class Input { AClick, ADouble, AHold, BClick };

// Every app is one module that implements this. Holding B always returns to the
// launcher, so apps never receive that gesture.
class App {
 public:
  virtual const char* name() const = 0;
  virtual void enter() = 0;            // app was selected: start (once) and draw
  virtual void exit() {}               // user went back to the launcher
  virtual void draw() = 0;             // redraw the whole screen
  virtual void onInput(Input input) = 0;
  // True if holding A should work even while the screen is off.
  virtual bool holdWakes() const { return false; }
  virtual void sleep() {}  // long idle: turn off radios
  virtual void wake() {}
  virtual void background() {}         // runs every loop, even when not selected
};
