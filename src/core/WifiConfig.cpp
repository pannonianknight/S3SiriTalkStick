#include "WifiConfig.h"
#include <Preferences.h>
#if __has_include("../../secrets.h")
#include "../../secrets.h"
#endif

namespace wificonfig {

void plainQuotes(String& text) {
  text.replace("\xE2\x80\x9C", "\"");
  text.replace("\xE2\x80\x9D", "\"");
  text.replace("\xE2\x80\x9E", "\"");
  text.replace("\xE2\x80\x98", "'");
  text.replace("\xE2\x80\x99", "'");
}

Details load() {
  Preferences store;
  store.begin("wifi-cfg");
  Details d{store.getString("ssid", ""), store.getString("password", "")};
  store.end();
  plainQuotes(d.password);  // also repairs details saved by an earlier version
#ifdef WIFI_SSID
  if (!d.ssid.length()) d = {WIFI_SSID, WIFI_PASSWORD};
#endif
  return d;
}

void save(const Details& d) {
  Preferences store;
  store.begin("wifi-cfg");
  store.putString("ssid", d.ssid);
  store.putString("password", d.password);
  store.end();
}

const char* report() {
  Preferences store;
  store.begin("wifi-cfg");
  const bool fromDrive = store.getString("ssid", "").length();
  store.end();
  const Details now = load();
  bool special = false;  // characters outside plain keyboard text
  for (size_t i = 0; i < now.password.length(); i++)
    if (uint8_t(now.password[i]) < 32 || uint8_t(now.password[i]) > 126) special = true;
  int sameAsBuiltIn = -1;
#ifdef WIFI_SSID
  sameAsBuiltIn = now.ssid == WIFI_SSID && now.password == WIFI_PASSWORD;
#endif
  static char text[96];
  snprintf(text, sizeof(text), "source=%s same_as_built_in=%d unusual_characters=%d",
           fromDrive ? "usb-file" : "built-in", sameAsBuiltIn, special);
  return text;
}

}  // namespace wificonfig
