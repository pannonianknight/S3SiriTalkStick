#pragma once
#include <stdint.h>
#include <stddef.h>

// HomeKit side of the stick-only Siri remote: poses as an Apple TV voice remote (Target Controller)
// and keeps the encrypted HomeKit Data Stream the Apple TV opens to us.
// Protocol follows @homebridge/hap-nodejs (RemoteController, DataStream*).
namespace hds {

void begin(void (*changed)());  // starts HomeSpan; changed() fires when state() may differ
void poll();                    // call often: HomeKit plus data stream traffic
void pollStream();              // data stream traffic only (cheap, use while recording)

// Wi-Fi fully off and back on. sleep() does nothing unless paired and connected.
void sleep();
void wake();

bool paired();
const char* pairingCode();
const char* pairingUri();  // what the Home app QR code contains
void unpair();  // forgets the home and the saved Apple TVs; the stick can then be added again
bool wifiUp();
uint8_t wifiError();  // reason code of the last Wi-Fi disconnect
bool ready();  // the selected Apple TV has a working voice channel

// One voice command: open(), frame() for every 20 ms Opus packet, finish(), then wait for result().
bool open();
void frame(const uint8_t* data, size_t length, float rms);
void finish();
enum class Result { Pending, Sent, Failed };
Result result();
void abort();
const char* error();

}  // namespace hds
