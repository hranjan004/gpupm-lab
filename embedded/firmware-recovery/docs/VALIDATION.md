# Validation record — 2026-10-29

## Completed here

Both profiles compiled with official ESP-IDF v5.5.6 for ESP32-C3. The final rebuild
reported no compiler warnings/errors. ESP-IDF's partition-size checks passed.
Normal application binary: **968,112 bytes**; lab binary: **971,968 bytes**. Each
slot holds 1,966,080 bytes. Their measured headroom is 997,968 and 994,112 bytes.
Hashes and host environment are recorded in `evidence/build-summary.json`.

The linker reports 112,236 bytes of DRAM allocation for normal and 112,058 for lab.
These are **static link allocations**, not measured runtime heap usage or remaining
usable RAM. Runtime stack, heap, boot latency, recovery latency and I2C timing have
not been measured. Instrumentation for those measurements is in the application.

The sanitizer-backed native executable passed **172,720 assertions**, including
500 deterministic randomized update sessions and 2,000 hostile weather strings.
It executes the **same `core/recovery.c` code linked into firmware**, covering local
health gates, progress expiry, timeout/offset/size validation, backend failures,
no premature slot selection, parser bounds and the SHTC3 CRC known vector.
The backend is fake storage; this does not exercise real flash or the bootloader.

The **11 Python tests** passed. They exercise the actual host `Client` against a
separately labeled behavioral model: all chunk interruption boundaries in a
2,055-byte fixture, first/middle/last corruption, invalid native-image marker,
trial-boot reset rollback, each of three worker stalls, outage independence,
unready-update rejection, duplicate chunks, missing acknowledgements and repeated
slot alternation. The model's native image marker is deliberately artificial; it
does not validate ESP image structure or emulate FreeRTOS.

The **actual compiled binaries** also passed host esptool parsing with explicit
checksum/SHA-256 verification. For each binary, three mutated copies and four
truncated copies were rejected: **14 corrupt/truncated images rejected in total**.
These tests do not execute `esp_ota_end` on a device. Both images report ESP32-C3
chip ID 5 and valid appended digests in `evidence/image-info-*.log`.

The supplied wttr.in archive's hash remained unchanged. Only three reference
files were extracted; no archive code was executed. Related CSE 121 files and
portfolio content were read, not modified.

## Reproduce

```sh
./tools/test.sh
. $HOME/esp-idf-v5.5.6/export.sh
./tools/build.sh
python3 tools/record_build.py
python3 tools/validate_images.py
idf.py -C firmware size
idf.py -C firmware -B build-lab -D SDKCONFIG=sdkconfig.lab size
```

Main records: `evidence/all-host-tests.log`, `evidence/final-build.log`,
`evidence/image-validation.json`, `evidence/build-summary.json`, and the two
`size-*.log` files. ESP-IDF installation/build required process/network access
outside the sandbox; those approved operations installed/build files only. No
serial device was opened and no hardware-writing command was executed.

Build instructions are reproducible at the pinned source/toolchain. Firmware
build timestamps and embedded build paths may change byte-for-byte hashes across
machines; reproducibility here means a repeatable build/test procedure, not a
claim of reproducible binary hashes.

## Hardware validation still required

Follow `HARDWARE.md` first. Use the lab image and the correct console transport,
retain a bootable known-good slot, and close other serial clients. Do not use the
normal profile for fault commands. The following runner operates an already
provisioned board; it never performs its initial flash:

```sh
python3 -m host.hil --port "$PORT" --image build-lab/weather_recovery.bin \
  --case normal --output evidence/hardware-normal.json
```

Run separate cases `corrupt`, `interrupted`, `rollback`, `sensor`, `network`,
`stall`, and `watchdog`, capturing each result to its own file. Run one case at a
time and let the application stabilize for more than 60 seconds between unrelated
reset experiments so crash-loop safe mode does not confound them. `normal` must
change active slots; `rollback` must return to the prior slot; corrupt/interrupted
transfers must retain the original selection. `watchdog` stalls the supervisor;
`stall` exercises the earlier software progress deadline. Fault settings are
volatile and clear on reboot.

The runner's elapsed time includes transfer, sleeps and polling and is labeled
accordingly. It is not a device recovery-time measurement. Save the raw boot logs
with reset reason, READY event, active slot, task maxima and heap/stack telemetry.
Native USB may disconnect/re-enumerate during reset; if the port changes, reopen
it and continue manually. The runner records failure rather than claiming success.

For **actual interrupted-power testing**, independently cut power during inactive
slot erase/write, around boot selection, and during pending verification. The
software `interrupted` case only drops the transfer, and `rollback` stalls a task;
neither is a physical power-cut experiment. Verify the board's boot state after
every trial and preserve the known-good image. Observe supply/ready edges with
external timing equipment for genuine power-on-to-ready measurements.

Weather-service outage injection suppresses the task's fetch work. Also test a
real unavailable AP, DNS failure, invalid certificate, slow response, HTTP error,
and malformed response against a controlled endpoint. Sensor injection forces
sample failure; also test actual disconnected/CRC-failing sensors and bus recovery.
Host policy results are not substitutes for those peripheral/network tests.

## Limits

No physical ESP32 was connected. During the original validation, no eFuses, secure-boot flags, anti-rollback settings,
existing flash images, GitHub repositories or portfolio deployments were changed.
Release authentication, network OTA delivery, Raspberry Pi posting, hardware
power sequencing and runtime performance optimization are outside the implemented
scope. The implemented update mechanism uses ESP-IDF OTA slot APIs over a trusted
local serial transport; it is not over-the-air delivery.
