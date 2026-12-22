#!/usr/bin/env bash
# Collect the files needed to flash one board after a build in src/esp.
#
# Usage: package-firmware.sh BOARD VERSION OUTPUT_DIR
set -euo pipefail

board=$1
version=${2//\//-}   # Pull request refs contain a slash.
mkdir -p "$3"
out=$(cd "$3" && pwd)

esp=$(cd "$(dirname "$0")/../../src/esp" && pwd)
name="$board-$version"
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir "$stage/$name"

# flash_args lists every image and its offset. The images stay separate
# because a single merged image would erase the saved settings (nvs).
cd "$esp/build"
cp flash_args "$stage/$name/"
awk '$1 ~ /^0x/ { print $2 }' flash_args | while read -r image; do
  cp --parents "$image" "$stage/$name/"
done

cat > "$stage/$name/FLASHING.txt" <<EOF
TRS-IO firmware $version for $board

1. Install Python 3, then esptool:

     Windows:      py -m pip install esptool
     Linux/macOS:  python3 -m pip install esptool

2. Connect the ESP32's USB port and find its serial port.

3. In this folder, run the command below with your own port:

     Windows:      py -m esptool --chip esp32 -p COM5 -b 921600 write_flash "@flash_args"
     Linux/macOS:  python3 -m esptool --chip esp32 -p /dev/ttyUSB0 -b 921600 write_flash "@flash_args"

Saved settings (WiFi, SMB share and so on) are kept.
This does not update the FPGA on a Model 1 or Model III card.
EOF

(cd "$stage" && zip -qr "$out/$name.zip" "$name")

if [[ -f "$esp/update.tar" ]]; then
  cp "$esp/update.tar" "$out/$name-update.tar"
fi
ls -l "$out"
