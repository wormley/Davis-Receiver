#!/usr/bin/env bash
# Build the Davis Receiver container (optionally push it with PUSH=1).
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"

IMAGE="${IMAGE:-davis-receiver-build:latest}"
PICO_SDK_VERSION="${PICO_SDK_VERSION:-2.3.1}"
LVGL_VERSION="${LVGL_VERSION:-9.5.0}"
PICOTOOL_VERSION="${PICOTOOL_VERSION:-2.3.1}"
ESP_IDF_VERSION="${ESP_IDF_VERSION:-6.1.1}"

podman build \
    --platform linux/amd64 \
    --build-arg PICO_SDK_VERSION="$PICO_SDK_VERSION" \
    --build-arg LVGL_VERSION="$LVGL_VERSION" \
    --build-arg PICOTOOL_VERSION="$PICOTOOL_VERSION" \
    --build-arg ESP_IDF_VERSION="$ESP_IDF_VERSION" \
    --build-arg "BUILD_DATE=$(date -u +%Y-%m-%dT%H:%M:%SZ)" \
    -t "$IMAGE" \
    -f Containerfile .

echo "built $IMAGE"

if [[ "${PUSH:-0}" == "1" ]]; then
    # The environment is ephemeral: the image must live in the registry.
    podman push "$IMAGE" || echo "WARNING: push failed - registry offline? re-run: podman push $IMAGE" >&2
fi
