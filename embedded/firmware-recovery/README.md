# Embedded Firmware Boot and Recovery — Weather Station

An ESP32-C3 application that keeps local acquisition, remote weather, and firmware
lifecycle management independent. Built on ESP-IDF **v5.5.6**, not a replacement bootloader.

**Validation status:** both normal and SHTC3/fault-injection profiles cross-compiled;
the shared C policy and host behavioral/protocol tests run on macOS. Physical board
recovery, watchdog resets, radio behavior, and runtime timing remain **unverified**.
No board was flashed during validation. This directory is the gpupm-lab firmware extension.

## What this adds

- FreeRTOS acquisition, weather communication, serial update, and health tasks.
- Startup heap/storage checks; progress deadlines; task and idle watchdogs.
- Versioned, bounded NVS boot/fault journal and a conservative repeated-boot safe mode.
- Two application slots; bounded sequential transfer; SHA-256 plus ESP-IDF native
  image validation and product-name check; trial boot and rollback.
- Trusted-local-console host updater, fault-injection controls, host tests, and an
  opt-in hardware validation runner.
- Explicit provenance: SHTC3 temperature/humidity are local physical measurements;
  wttr.in data are remote weather estimates. Neither absent weather nor failed
  optional sensing makes a healthy application fail boot confirmation.

## Start with tests (no board required)

```sh
cd embedded/firmware-recovery
./tools/test.sh
```

Requires CMake, a C11 compiler, and Python 3.9+. No third-party Python modules are
needed for the host tests. AddressSanitizer and UndefinedBehaviorSanitizer are
on by default. The Python model is explicitly a model, not an ESP32 emulator.

## Build

The local toolchain is `$HOME/esp-idf-v5.5.6`, pinned to commit
`880a203ae603d08a94d06aa01e0d6761958e5e9e`.
For a fresh machine, clone the official `espressif/esp-idf` repository recursively
at tag `v5.5.6`, run `./install.sh esp32c3`, and source its `export.sh`.

```sh
. $HOME/esp-idf-v5.5.6/export.sh
./tools/build.sh
python3 tools/record_build.py
```

Normal image: `firmware/build/weather_recovery.bin` — sensor pins disabled;
UART0 console, no fault commands. Lab image: `build-lab/weather_recovery.bin` —
SHTC3 GPIO7/8, native USB Serial/JTAG console, fault commands enabled.
The lab profile uses separate `firmware/sdkconfig.lab` and `build-lab/` outputs.
`firmware/partitions.csv` reserves two 1,966,080-byte slots on a 4 MiB target.
Both profiles must use the same partition layout and rollback-enabled bootloader.

These profiles are **candidates for the historically documented board**. The
saved CSE 121 log detects a 4 MiB ESP32-C3 with SHTC3 on GPIO7/8; this session
has no attached board. The old `sdkconfig`'s 2 MB value was an image-header setting,
not the detected capacity. Confirm the current board and console connection first.
See [hardware evidence](docs/HARDWARE.md) and [initial provisioning](docs/HARDWARE.md#initial-provisioning).

## Use a provisioned board

The Python environment installed with ESP-IDF includes pyserial. Close serial
monitors before using the updater. Substitute the actual port; none was detected
in this session. These commands require an already provisioned recovery image.

```sh
python3 -m host.fwtool --port /dev/cu.usbmodemPORT status
python3 -m host.fwtool --port /dev/cu.usbmodemPORT wifi
python3 -m host.fwtool --port /dev/cu.usbmodemPORT update build-lab/weather_recovery.bin
python3 -m host.fwtool --port /dev/cu.usbmodemPORT logs
```

Use an image with the **same console transport** as the running image unless you
intend to change cables. The updater reports selection for trial boot; only a
subsequent `ready=1` with the new slot confirms the update. Allow at least 15 seconds
for health confirmation. The Wi-Fi command prompts without printing the password;
credentials travel in clear text over the local cable and are stored by ESP-IDF
Wi-Fi in NVS. They are not sent to the weather provider or committed to this project.

Default weather location is a configurable example, Santa Cruz. Change
`REC_WEATHER_URL` in menuconfig for another location using metric `%t,%h` format.
Weather fetches verify HTTPS certificates with the ESP-IDF CA bundle, disable
redirects, bound the response to 80 bytes, and back off on failures. SNTP provides
wall-clock time for certificate checks; unavailable time/network means degraded
weather reporting. Health checks use monotonic time.

## Read next

- [Architecture and fault policy](docs/ARCHITECTURE.md)
- [Hardware evidence and recovery path](docs/HARDWARE.md)
- [Update protocol and trust boundary](docs/PROTOCOL.md)
- [Reproduce host and hardware checks](docs/VALIDATION.md)
- [Portfolio case study draft](docs/PORTFOLIO.md)
- [Official references and archive provenance](docs/SOURCES.md)

This project demonstrates platform firmware lifecycle engineering. It does not
claim secure boot, production update authentication, external rail sequencing,
or accelerator compute-kernel optimization. The original coursework and portfolio
files remain untouched; this is a C/ESP-IDF extension, not a recovered Rust tree.

## Repository integration and license

Run the commands above from this directory after entering it from the gpupm-lab
root. New project source follows the repository's [GPL-2.0-only license](../../LICENSE).
The independent wttr.in reference documents retain their [Apache-2.0 license](reference/wttr-LICENSE).
No wttr.in implementation is linked into this firmware. Paths in historical
evidence have been anonymized; recorded binary hashes still describe the original
cross-compiled artifacts. Generated builds, local credentials and backups are excluded.
