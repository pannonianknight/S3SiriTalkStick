#!/bin/zsh
# Turns an audio file into a stick sound.  Usage: tools/make-sound.sh ready|sent|failed <audio file>
set -e
[[ "$1" == (ready|sent|failed) && -f "$2" ]] || { echo "Usage: $0 ready|sent|failed <audio file>"; exit 1 }
dir="${0:A:h}/../src/core/custom"
mkdir -p "$dir"
{
  echo "#pragma once"
  echo "#include <stdint.h>"
  echo "static const int16_t sound_$1[] = {"
  # 16 kHz mono, at most 2 seconds.
  # Boosted so the loudest peak is just under full scale.
  peak=$(ffmpeg -i "$2" -t 2 -ac 1 -ar 16000 -af volumedetect -f null - 2>&1 | awk '/max_volume/ {print $(NF-1)}')
  gain=$(( -0.5 - ${peak:-0} ))
  ffmpeg -v error -i "$2" -t 2 -ac 1 -ar 16000 -af "volume=${gain}dB" -f s16le - | od -An -v -td2 | awk '{for (i=1;i<=NF;i++) printf "%s,", $i; print ""}'
  echo "};"
} > "$dir/$1.h"
echo "Saved. Compile and flash to hear it."
