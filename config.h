#pragma once
#include <stdint.h>

// Choose which apps are built into the firmware: 1 = included, 0 = left out.
#define ENABLE_SIRI_DIRECT 1     // stick talks to the Apple TV itself (build with tools/build.sh)
#define ENABLE_WIFI_DRIVE 1      // "Wi-Fi setup": edit WIFI.TXT on a USB drive
#define ENABLE_HOMEKIT_REMOTE 0  // needs the HomeSpan library

// Open the first app in the list right after power-on.
constexpr bool AUTO_OPEN_FIRST_APP = true;

// Stick chirps: 0 = silent, 255 = loudest.
constexpr uint8_t SOUND_VOLUME = 248;

// Screen backlight: 1 = dimmest, 255 = brightest. Lower saves battery while the screen is on.
constexpr uint8_t SCREEN_BRIGHTNESS = 50;

// Power saving (milliseconds without a button press).
constexpr uint32_t SCREEN_OFF_MS = 20000;
// Processor speed in MHz with the screen on and off. Wi-Fi needs at least 80.
constexpr uint32_t CPU_ACTIVE_MHZ = 240;
constexpr uint32_t CPU_IDLE_MHZ = 80;

// Idle mode starts after this long without a button press (0 = never): Wi-Fi and speaker off, and
// on battery the processor sleeps too. The next press only wakes the stick; wait for the
// microphone screen before speaking.
constexpr uint32_t IDLE_SLEEP_MS = 2 * 60 * 1000;
constexpr uint32_t AUTO_POWER_OFF_MS = 0;  // 0 = never. A powered-off stick must reboot and rejoin Wi-Fi.
