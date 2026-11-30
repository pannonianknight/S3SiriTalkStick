#pragma once

// Feedback sounds. Each call returns after the sound has finished, so the mic can start safely.
enum class Sound { Ready, Sent, Failed };

void playSound(Sound sound);
