#include "Sounds.h"
#include <M5Unified.h>
#include <math.h>
#include "../../config.h"

// Optional custom sounds made with tools/make-sound.sh. Without them the built-in chirps play.
#if __has_include("custom/ready.h")
#include "custom/ready.h"
#define HAS_CUSTOM_READY 1
#endif
#if __has_include("custom/sent.h")
#include "custom/sent.h"
#define HAS_CUSTOM_SENT 1
#endif
#if __has_include("custom/failed.h")
#include "custom/failed.h"
#define HAS_CUSTOM_FAILED 1
#endif

namespace {

constexpr uint32_t RATE = 16000;
int16_t synth[RATE / 2];  // up to 500 ms
size_t used = 0;

// A tone gliding from one pitch to another, with an optional fast warble and soft edges.
void sweep(float fromHz, float toHz, int ms, float warbleHz = 0) {
  const size_t count = RATE * ms / 1000;
  static float phase = 0;
  for (size_t i = 0; i < count && used < RATE / 2; i++) {
    float hz = fromHz + (toHz - fromHz) * i / count;
    if (warbleHz && fmodf(i * warbleHz / RATE, 1.0f) > 0.5f) hz *= 1.26f;
    phase = fmodf(phase + 2 * PI * hz / RATE, 2 * PI);
    const float edge = min(1.0f, min(i, count - i) / (RATE * 0.004f));
    synth[used++] = int16_t(edge * (9000 * sinf(phase) + 2500 * sinf(2 * phase)));
  }
}

void gap(int ms) {
  for (size_t i = 0; i < RATE * ms / 1000 && used < RATE / 2; i++) synth[used++] = 0;
}

void play(const int16_t* data, size_t count) {
  M5.Speaker.playRaw(data, count, RATE);
  while (M5.Speaker.isPlaying()) delay(2);
}

}  // namespace

void playSound(Sound sound) {
  if (!SOUND_VOLUME) return;
  M5.Speaker.setVolume(SOUND_VOLUME);
#ifdef HAS_CUSTOM_READY
  if (sound == Sound::Ready) return play(sound_ready, sizeof(sound_ready) / 2);
#endif
#ifdef HAS_CUSTOM_SENT
  if (sound == Sound::Sent) return play(sound_sent, sizeof(sound_sent) / 2);
#endif
#ifdef HAS_CUSTOM_FAILED
  if (sound == Sound::Failed) return play(sound_failed, sizeof(sound_failed) / 2);
#endif
  used = 0;
  if (sound == Sound::Ready) {  // rising two-part chirp
    sweep(1700, 2300, 70, 38);
    gap(20);
    sweep(2500, 3100, 110, 38);
  } else if (sound == Sound::Sent) {  // short falling acknowledgement
    sweep(2900, 2500, 60, 38);
    gap(25);
    sweep(2200, 1800, 80);
  } else {  // two low buzzes
    sweep(420, 380, 120);
    gap(60);
    sweep(340, 300, 180);
  }
  play(synth, used);
}
