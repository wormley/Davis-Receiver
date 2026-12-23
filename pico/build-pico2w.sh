#!/usr/bin/env bash
# Build the RP2350 firmware in the site's Pico SDK container.
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
runner="$here/../container/rp2350-build.sh"
cd "$here"

"$runner" -- cmake -S . -B build-container -G Ninja \
    -DPICO_BOARD=pico2_w -DCMAKE_BUILD_TYPE=Release "$@"
"$runner" -- cmake --build build-container

printf 'Built %s/build-container/feather_davis_pico2w.uf2\n' "$here"
