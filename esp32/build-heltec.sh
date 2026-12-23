#!/usr/bin/env bash
# Build the native ESP-IDF Heltec WiFi LoRa 32 V3 firmware in the shared image.
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
runner="$here/../container/rp2350-build.sh"
cd "$here"
"$runner" -- /bin/bash -lc '
    source /opt/esp-idf/export.sh >/dev/null 2>&1
    idf.py -B build-esp-idf set-target esp32s3
    idf.py -B build-esp-idf build
'
printf 'Built %s/build-esp-idf/heltec_davis_receiver.bin\n' "$here"
