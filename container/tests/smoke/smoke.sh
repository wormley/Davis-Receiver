#!/usr/bin/env bash
# Smoke test for the rp2350-build container.
#
# Intended to run *inside* the container with this directory mounted at /work
# (see tests/run-smoke.sh for the host-side wrapper).
#
# It checks: cross compiler, pico-sdk, pioasm (PIO header generation), LVGL
# (CMake subproject, C++ link), UF2/bin/hex/dis generation via picotool.
set -euo pipefail

echo "== toolchain =="
arm-none-eabi-gcc --version | head -1
arm-none-eabi-g++ --version | head -1
cmake --version | head -1
ninja --version | sed 's/^/ninja /'
python3 --version
pioasm --version | sed 's/^/pioasm /'
picotool version 2>&1 | head -2 | sed 's/^/picotool /'
echo "pico-sdk: ${PICO_SDK_PATH} ($(git -C "${PICO_SDK_PATH}" describe --tags 2>/dev/null || echo unknown))"
echo "lvgl:     ${LVGL_PATH:-/opt/lvgl} ($(git -C "${LVGL_PATH:-/opt/lvgl}" describe --tags 2>/dev/null || echo unknown))"

# LVGL needs an lv_conf.h; derive one from the pinned template.
if [[ ! -f lv_conf.h ]]; then
    echo "== generating lv_conf.h from ${LVGL_PATH:-/opt/lvgl}/lv_conf_template.h =="
    sed -r 's/^#if 0( .*Set this to)/#if 1\1/' "${LVGL_PATH:-/opt/lvgl}/lv_conf_template.h" > lv_conf.h
    grep -m1 '^#if 1' lv_conf.h >/dev/null || { echo "failed to enable lv_conf.h content"; exit 1; }
fi

echo "== configure =="
rm -rf build
cmake -S . -B build -G Ninja \
    -DPICO_BOARD=pico2 \
    -DCMAKE_BUILD_TYPE=Release

echo "== build =="
cmake --build build --parallel "$(nproc)"

echo "== artefacts =="
rc=0
for f in smoke_blink.elf smoke_blink.bin smoke_blink.hex smoke_blink.uf2 \
         smoke_blink.dis blink.pio.h smoke_ui.elf smoke_ui.bin smoke_ui.uf2; do
    found=$(find build -name "$(basename "$f")" | head -1)
    if [[ -n "$found" ]]; then
        printf 'ok   %s\n' "$found"
    else
        printf 'MISSING %s\n' "$f"
        rc=1
    fi
done

echo "== sizes =="
arm-none-eabi-size build/smoke_blink.elf build/smoke_ui.elf || true

echo "== picotool info (reads the UF2 file, no hardware needed) =="
picotool info "$(find build -name smoke_blink.uf2 | head -1)" | head -20 || rc=1

exit "$rc"
