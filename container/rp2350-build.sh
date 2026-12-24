#!/usr/bin/env bash
# rp2350-build.sh -- run the RP2350 build container (podman).
#
# The current working directory is mounted at /work and is the container's
# working directory, so:
#
#   cd /root/code/Davis-Receiver/pico
#   ../container/rp2350-build.sh                                  # shell in /work
#   ../container/rp2350-build.sh cmake -B build -G Ninja \
#       -DPICO_BOARD=pico2_w && ../container/rp2350-build.sh \
#       cmake --build build
#
# or simply:  rp2350-build.sh -- cmake --build build
#
# Container contents: arm-none-eabi GCC, pico-sdk (PICO_SDK_PATH=/opt/pico-sdk),
# ESP-IDF/ESP32-S3 tools (/opt/esp-idf, /opt/esp-tools), LVGL (/opt/lvgl, also
# reachable as /lvgl and ../lvgl from /work), picotool, pioasm, and
# cmake/ninja/python3. No device access -- flash from the host.
set -euo pipefail

IMAGE="${DAVIS_BUILD_IMAGE:-${RP2350_BUILD_IMAGE:-davis-receiver-build:latest}}"
CCACHE_VOLUME="${RP2350_CCACHE_VOLUME:-rp2350-ccache}"
WORK_DIR="${PWD}"

usage() {
    cat <<EOF
Usage: $(basename "$0") [options] [--] [command ...]

Runs ${IMAGE} with \$PWD mounted at /work. With no command, starts a login shell.

Options:
  -m, --mount SRC[:DEST]   extra bind mount (repeatable)
  -e, --env  VAR[=VALUE]   extra environment variable (repeatable)
  -p, --publish SPEC       extra podman port publish (repeatable)
      --keep-id            keep host uid inside the container (build output is
                           then owned by you, not root; needs a capable host)
      --no-cache-volume    don't mount the shared ccache volume
      --image IMAGE        override image name (default: \$DAVIS_BUILD_IMAGE)
  -h, --help               this help

Environment:
  DAVIS_BUILD_IMAGE        defaults to davis-receiver-build:latest
  RP2350_BUILD_IMAGE       legacy image override
  PICO_SDK_PATH            defaults to /opt/pico-sdk inside the container
  IDF_PATH                 defaults to /opt/esp-idf inside the container
  IDF_TOOLS_PATH           defaults to /opt/esp-tools inside the container
  LVGL_PATH                defaults to /opt/lvgl

Examples:
  cd ~/code/displaypico
  $(basename "$0")                                  # interactive shell
  $(basename "$0") -- cmake -B build -G Ninja -DPICO_BOARD=pico2
  $(basename "$0") -- cmake --build build -j
  $(basename "$0") -- picotool version
EOF
}

OPT_ARGS=()
while [[ $# -gt 0 ]]; do
    case "$1" in
        -m|--mount)   OPT_ARGS+=(-v "$2"); shift 2 ;;
        -e|--env)     OPT_ARGS+=(-e "$2"); shift 2 ;;
        -p|--publish) OPT_ARGS+=(-p "$2"); shift 2 ;;
        --keep-id)    OPT_ARGS+=(--userns=keep-id); shift ;;
        --no-cache-volume) NO_CACHE_VOLUME=1; shift ;;
        --image)      IMAGE="$2"; shift 2 ;;
        -h|--help)    usage; exit 0 ;;
        --)           shift; break ;;
        -*)           echo "Unknown option: $1" >&2; usage >&2; exit 2 ;;
        *)            break ;;
    esac
done

if [[ ! -t 1 ]]; then
    TTY=()
else
    TTY=(-t)
fi

if [[ -z "${NO_CACHE_VOLUME:-}" ]]; then
    podman volume exists "$CCACHE_VOLUME" 2>/dev/null || podman volume create "$CCACHE_VOLUME" >/dev/null
    OPT_ARGS+=(-v "${CCACHE_VOLUME}:/ccache")
fi

if [[ $# -eq 0 ]]; then
    set -- /bin/bash -l
fi

exec podman run --rm -i "${TTY[@]}" \
    -w /work \
    -v "${WORK_DIR}:/work" \
    "${OPT_ARGS[@]}" \
    "$IMAGE" "$@"
