# Build container for Pico 2 W and ESP32-S3

`Containerfile` builds one Podman image containing both native toolchains:

- Raspberry Pi Pico SDK 2.3.1, picotool 2.3.1, pioasm, and ARM GCC for RP2350.
- ESP-IDF 6.1.1 and the ESP32-S3 Xtensa tools.
- Debian `trixie-slim` as the base, CMake, Ninja, Python, Git, ccache, and the
  Pico SDK submodules needed by lwIP, TinyUSB, and the CYW43 wireless driver.

The image is project-independent. No compiler or ESP toolchain needs to be
installed on the host.

## Create the image

From this directory:

```sh
cd /root/code/Davis-Receiver/container
./build.sh
```

`build.sh` tags and builds the image locally as `davis-receiver-build:latest`.
It does not push by default. To push to a registry you control, set `IMAGE` to
the desired registry-qualified tag and opt in explicitly:

```sh
IMAGE=your-registry.example/davis-receiver-build:latest PUSH=1 ./build.sh
```

The equivalent direct Podman command is:

```sh
podman build --platform linux/amd64 -f Containerfile \
  -t davis-receiver-build:latest .
```

The image is large because it contains both toolchains. The first build needs
network access to fetch the pinned sources and Debian packages.

## Compile the Pico firmware

```sh
cd /root/code/Davis-Receiver/pico
./build-pico2w.sh
```

The script runs CMake with `PICO_BOARD=pico2_w` in the container and writes:

```text
build-container/feather_davis_pico2w.uf2
```

## Compile the ESP32 firmware

```sh
cd /root/code/Davis-Receiver/esp32
./build-heltec.sh
```

The script sources ESP-IDF inside the container, selects `esp32s3`, and writes:

```text
build-esp-idf/heltec_davis_receiver.bin
```

## Compile one or both from the project root

The scripts locate the runner relative to their own directory, so both can be
invoked from anywhere:

```sh
cd /root/code/Davis-Receiver
./pico/build-pico2w.sh
./esp32/build-heltec.sh
```

To run the commands manually instead, use the runner with the desired project
as the current directory. It mounts that directory at `/work`:

```sh
cd /root/code/Davis-Receiver/pico
../container/rp2350-build.sh -- cmake -S . -B build-container -G Ninja \
  -DPICO_BOARD=pico2_w -DCMAKE_BUILD_TYPE=Release
../container/rp2350-build.sh -- cmake --build build-container

cd /root/code/Davis-Receiver/esp32
../container/rp2350-build.sh -- /bin/bash -lc '
  source /opt/esp-idf/export.sh >/dev/null 2>&1
  idf.py -B build-esp-idf set-target esp32s3
  idf.py -B build-esp-idf build
'
```

For an interactive shell in either project directory:

```sh
../container/rp2350-build.sh
```

The runner also supports extra mounts, environment variables, and an alternate
image through `--image`. See `rp2350-build.sh --help` for details.

## Flashing and validation

The container intentionally has no USB/device access. Flash the resulting UF2
or ESP-IDF binary from the host, or add an appropriate device mount when using
a device-visible Podman environment.

A container smoke test is included:

```sh
cd /root/code/Davis-Receiver/container
./tests/run-smoke.sh
```

See `../pico/RP2350.md`, `../esp32/README.md`, and `../README.md` for firmware
configuration, wiring, WeeWX setup, and hardware-validation notes.
