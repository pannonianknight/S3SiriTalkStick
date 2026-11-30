#include <M5Unified.h>
#include "config.h"
#include "src/core/Launcher.h"

#if ENABLE_SIRI_DIRECT
#include "src/apps/siri_direct/SiriDirect.h"
SiriDirect siriDirect;
#include "src/apps/siri_direct/Pairing.h"
Pairing pairing;
SET_LOOP_TASK_STACK_SIZE(48 * 1024);  // the Opus encoder needs a deep stack
#endif

#if ENABLE_WIFI_DRIVE
#include "src/apps/wifi_setup/WifiSetup.h"
WifiSetup wifiSetup;
#endif

#if ENABLE_HOMEKIT_REMOTE
#include "src/apps/homekit_remote/HomeKitRemote.h"
HomeKitRemote homeKitRemote;
#endif

App* apps[] = {
#if ENABLE_SIRI_DIRECT
  &siriDirect,
  &pairing,
#endif
#if ENABLE_WIFI_DRIVE
  &wifiSetup,
#endif
#if ENABLE_HOMEKIT_REMOTE
  &homeKitRemote,
#endif
  nullptr  // end marker, keeps the list valid when every app is disabled
};

Launcher launcher(apps);

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  Serial.begin(115200);
#if ENABLE_WIFI_DRIVE
  wifiSetup.begin();
#endif
  launcher.begin();
}

void loop() {
  M5.update();
  launcher.update();
  delay(5);
}
