#!/bin/zsh
# Compiles the firmware; with a port it also flashes.  Usage: tools/build.sh [/dev/cu.usbmodemXXXX]
set -e
root="${0:A:h:h}"
fqbn='esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=cdc,FlashSize=8M,PartitionScheme=default_8MB,PSRAM=opi'
out="${TMPDIR:-/tmp}/s3build"
# Stick-only Siri needs HomeSpan with a small patch.
lib="$root/third_party/HomeSpan"
[[ -d "$lib" ]] || { echo "Run tools/setup-homespan.sh first."; exit 1 }
# Arduino needs the folder and the .ino to share a name, so build from a copy that does.
sketch="${TMPDIR:-/tmp}/s3sketch/S3SiriTalkStick"
rm -rf "$sketch"
mkdir -p "$sketch"
cp -R "$root/S3SiriTalkStick.ino" "$root/config.h" "$root/src" "$sketch/"
[[ -f "$root/secrets.h" ]] && cp "$root/secrets.h" "$sketch/"
arduino-cli compile --fqbn "$fqbn" --build-path "$out" --library "$lib" "$sketch"
[[ -n "$1" ]] && arduino-cli upload --upload-property upload.use_1200bps_touch=true --upload-property upload.wait_for_upload_port=true --fqbn "$fqbn" --input-dir "$out" -p "$1" "$sketch"
true
