#pragma once
#include <Arduino.h>

// Wi-Fi details: whatever was set through the USB drive wins; secrets.h (optional) is the fallback.
namespace wificonfig {
struct Details {
  String ssid, password;
};
// Mac editors turn typed quotes into curly ones; this turns them back into plain quotes.
void plainQuotes(String& text);
Details load();  // ssid is empty if nothing is configured
void save(const Details& details);
const char* report();  // safe diagnosis for the serial log: never contains the password
}
