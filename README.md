# S3SiriTalkStick

**Turn an M5Stack StickS3 into a push-to-talk Siri remote for your Apple TV.**

Hold the front button, speak, release. Your voice goes over Wi-Fi straight to the Apple TV, and
Siri does the rest: "turn off the office lights", "pause", "open YouTube".

**Video:** https://youtu.be/kZ4lKIdVPLs

> **Provided as is.** I take no credit for it. It was tested on my own setup, and that's it.
> No warranty and no promise of support. Use it at your own risk.
> Not made or certified by Apple or M5Stack. A tvOS update could break it.

## What you need

- An M5Stack StickS3 and a USB-C data cable
- An Apple TV that has Siri, set up in your Home
- An iPhone or iPad with the Home app, for pairing
- 2.4 GHz Wi-Fi, on the same network as the Apple TV
- A Mac, only to install the firmware

Only the StickS3 is supported. In the Home app it appears as **S3 Stick Remote**.

## 1. Install

Done once, in Terminal. Download this repository, open Terminal in its folder, install
[arduino-cli](https://arduino.github.io/arduino-cli/), then run:

```bash
arduino-cli core update-index --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core install esp32:esp32@3.3.13 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli lib install M5Unified@0.3.0 M5GFX@0.3.0
ARDUINO_LIBRARY_ENABLE_UNSAFE_INSTALL=true arduino-cli lib install --git-url https://github.com/sh123/esp32_opus_arduino.git
tools/setup-homespan.sh
```

Find the stick's port with `arduino-cli board list`, then flash it (replace `XXXX`):

```bash
tools/build.sh /dev/cu.usbmodemXXXX
```

Flashing replaces the factory firmware, so back that up first if you want it. If the upload fails,
hold the power button until the green LED blinks.

## 2. Set up

1. **Wi-Fi:** on the stick, open the menu (hold the side button) and choose **Wi-Fi setup**.
   Connect USB, open the `S3STICK` drive, edit `WIFI.TXT`, save and eject. The stick restarts.
2. **Pair:** choose **Pairing** and scan the QR code in the Home app (Add Accessory). Accept the
   warning that the accessory is not certified. Each stick creates its own random code.
3. **Talk:** open **Siri**. When you see the microphone and "hold to speak", you are ready. If it keeps waiting,
   wake the Apple TV and check that it is the selected TV in the remote's Home app settings.

## 3. Use

| Where | Front button (A) | Side button (B) |
|---|---|---|
| Siri | hold: talk, release: send | hold: menu |
| Menu | click: open | click: next |
| Pairing | click: reset pairing (asks first) | hold: menu |
| Wi-Fi setup | click: apply | hold: menu |

Power button: click to turn on or reset, double-click to turn off.

## Battery and settings

The processor runs at 240 MHz with the screen on and 80 MHz with it off.

After 2 minutes without a button press, a paired stick goes into idle mode: Wi-Fi and speaker off,
and on battery the processor sleeps too. The Home app may show it as not responding meanwhile.
Press a button, wait for the microphone, then speak. Reconnecting can take a while.

Volume, brightness and timeouts are in `config.h`. Flash again after changing them.

The stick plays its own built-in chirps. To use your own sounds (needs FFmpeg):

```bash
tools/make-sound.sh ready my-sound.wav
```

The other two names are `sent` and `failed`. Flash again to hear them. Only share sounds you have
the right to share.

## Privacy

- No Wi-Fi details or pairing codes are in this repository.
- Wi-Fi details are stored **unencrypted** in the stick's flash. Anyone with the stick could read
  them. `WIFI.TXT` never shows the saved password.
- `secrets.h` is optional (see `secrets.example.h`) and ignored by git. A firmware binary built
  with it contains your password, so don't share that binary.
- Voice goes from the stick to your Apple TV, encrypted. Siri then handles it under Apple's terms.

## License

Copyright (C) 2026 the S3SiriTalkStick authors. Free software under the **GNU General Public
License v3.0 or later**, with no warranty. See [LICENSE](LICENSE). All third-party packages and
their licenses are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
