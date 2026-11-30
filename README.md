<div align="center">

# gpupm-lab
### Linux Kernel Power-Management Driver

**A register-level controller, a concurrent Linux driver, and a repeatable validation lab.**

[![Build and tests](https://github.com/hranjan004/gpupm-lab/actions/workflows/ci.yml/badge.svg)](https://github.com/hranjan004/gpupm-lab/actions/workflows/ci.yml)
[![C11](https://img.shields.io/badge/language-C11-67d8ef)](core/pm_model.c)
[![Linux](https://img.shields.io/badge/validated-Linux_6.1_ARM64-6ee7b7)](docs/VALIDATION.md)
[![License](https://img.shields.io/badge/license-GPL--2.0--only-97aac5)](LICENSE)

[Quick start](#start-here-native-vertical-slice) · [Linux guest](#run-the-actual-linux-driver-in-a-disposable-vm) · [Architecture](docs/ARCHITECTURE.md) · [Register spec](docs/SPEC.md) · [Test evidence](docs/VALIDATION.md)

![Animated CLI demo: start at P3, boost to P0, enforce a 70 W budget, then request P2](docs/assets/native-demo.gif)

*Actual CLI output, revealed slowly for readability. [Static view](docs/assets/native-demo-still.png) · [Plain-text output](docs/assets/native-demo.txt)*

</div>

A runnable systems-engineering portfolio project for GPU power and performance
management: a synthetic register-level controller, a Linux platform driver, and
a C CLI. It demonstrates P-state arbitration, safe DVFS ordering, power and
thermal constraints, asynchronous completion, fault recovery, and validation.

**This is an educational controller, not an NVIDIA driver.** It does not access a
GPU, implement NVIDIA's proprietary register/firmware interface, or measure real
GPU power. The performance states and electrical values are invented.

## Run the Mac dashboard

```sh
make dashboard
# Open http://127.0.0.1:8765
```

The dashboard runs the persistent C controller directly on macOS, with live state
history, P-state requests, power/temperature injection, fault recovery, latency
benchmarks and concurrent tests. It shows real Mac core count, memory and system
load separately from modeled controller telemetry. **It does not change Mac
CPU/GPU voltages, clocks or power settings.** The Linux driver still runs in QEMU.

[Dashboard guide](dashboard/README.md) · [iCEBreaker FPGA guide](fpga/README.md) · [Mac/FPGA validation](docs/MAC-FPGA-VALIDATION.md)

![Mac-local dashboard, narrow responsive view](docs/assets/mac-dashboard.png)

### iCEBreaker V1.1a target

**Direct monitor output now works:** the 12-bit DVI V1.1b Pmod displays live
controller registers and transition rules. [DVI build and verified results](docs/DVI-DISPLAY.md).


`make fpga-test` compares RTL against the C controller and simulates the UART link.
`make fpga` synthesizes, places/routes and creates an iCE40UP5K bitstream. After
explicit programming, the Mac can use the same dashboard through USB UART. The
FPGA implements the controller in logic, not the Linux driver. Voltage, frequency,
temperature and power values remain modeled; the physical supply and clock stay
fixed. The connected iCEBreaker was programmed and verified on October 25, 2026.
See [physical-board test results](docs/FPGA-HARDWARE-RESULTS.md) for measured latency,
protection checks and concurrent-client testing.

## Embedded firmware boot and recovery

The [ESP32-C3 firmware extension](embedded/firmware-recovery/README.md) adds an
independent weather-station lifecycle lab: FreeRTOS task health, watchdogs,
persistent fault logs, dual-slot image validation and trial-boot rollback using
ESP-IDF. Firmware delivery uses a trusted local serial console.

Both firmware profiles cross-compile, and native sanitizer tests plus 11 host
protocol/model tests pass. **Physical ESP32 recovery and runtime timing remain
unverified.** This is a separate microcontroller application; it does not control
the GPU power model or the iCEBreaker. See its [architecture](embedded/firmware-recovery/docs/ARCHITECTURE.md)
and [validation record](embedded/firmware-recovery/docs/VALIDATION.md).

```sh
cd embedded/firmware-recovery
./tools/test.sh
```

## At a glance

| Engineering concern | Implemented mechanism | Evidence |
|---|---|---|
| Electrical sequencing | Voltage before clock on boost; clock before voltage on downshift | All 16 state pairs and per-tick invariants |
| Concurrent callers | Transaction mutex plus IRQ-safe register spinlock | 400 concurrent sysfs requests in Linux |
| Completion handling | Delayed work, software IRQ, completion and terminal-status fallback | Successful, lost-notification and timeout tests |
| Safe recovery | Abort to P3, drain old work before reusing completion | Stalled-controller recovery and subsequent success |
| Thermal and power policy | Budget admission, hot-state rejection, critical-temperature fallback | Boundary, trip and mid-flight model tests |
| Lifecycle | Remove attributes, drain callbacks, stop work before release | Active-client removal and 10 reload cycles |
| Portability | Shared C model in a POSIX harness and kernel module | Native sanitizers and ARM64 guest validation |

## Start here: native vertical slice

Requires a C11 compiler, Make, and POSIX threads (macOS or Linux). No root access.

```sh
make
make test
./build/pmctl --emulate demo
./build/pmctl --emulate bench 200
./build/pmctl --emulate stress 8 100
make sanitize
```

`--emulate` creates a fresh controller **per process**. `demo` runs a complete
session: start at P3, boost to P0, reduce the power limit to 70 W (forcing P3),
then request P2. For persistent cross-process state, use the Linux module.
Native measurements include a pthread worker and nominal 1 ms scheduling steps;
they are emulator response times, not hardware transition measurements.

## Watch the transition contract

![Animated trace of voltage and frequency ordering from the shared C controller](docs/assets/dvfs-sequence.gif)

Each frame comes from the executable model: P3 → P0 → P3. The controller first
raises voltage, then the clock, and finally commits the requested state. On the
way down, the clock falls before voltage. `CURRENT` remains the last committed
state until completion; instantaneous `FREQ` and `VOLT` expose the intermediate
state. Playback is deliberately slowed and does not represent silicon latency.

[Static view](docs/assets/dvfs-sequence-still.png) · [Raw trace](docs/assets/transition-trace.csv) · [Trace producer](scripts/trace-model.c)

| P-state | Frequency | Voltage | Required budget |
|---|---:|---:|---:|
| P0 — highest performance | 1500 MHz | 950 mV | 200 W |
| P1 | 1000 MHz | 850 mV | 125 W |
| P2 | 600 MHz | 750 mV | 70 W |
| P3 — safe fallback | 300 MHz | 650 mV | 35 W |

Values are synthetic. At 85°C, performance increases are rejected; at 95°C,
the controller forces P3. A reduced budget that cannot support the current state
also forces P3. The [full specification](docs/SPEC.md) defines boundary behavior,
register access, fault precedence and Linux error mappings.

## Run the actual Linux driver in a disposable VM

Requires Docker (running), Python 3, and `qemu-system-aarch64` on the host. Docker
builds a matching ARM64 kernel, module and static CLI. QEMU boots a small
initramfs, runs integration tests, and powers off. No privileged container,
host kernel module loading, disk image, or guest networking is required.

```sh
make image                         # downloads Debian build dependencies
make guest                         # builds module and initramfs
python3 scripts/run-qemu.py         # portable TCG emulation; ~20 seconds here
# Optional on an ARM Mac, if permitted by your host:
# python3 scripts/run-qemu.py --accel hvf
```

On an x86 host, Docker needs ARM64 binfmt support (Docker Desktop normally supplies
it); otherwise use an ARM64 Linux builder. The default TCG guest works on either
host architecture. The runner requires `GPUPM_GUEST_PASS`, successful QEMU exit,
and absence of kernel error markers. Logs and hashes are in `build/guest/`.
A failed test or a 180-second timeout returns nonzero.

The build recipe pins the Debian base image and tested kernel package versions.
Other Debian build tools are resolved from the package repositories; the workflow
is reproducible, but binaries are not claimed to be bit-for-bit reproducible.
Package retention may require a Debian snapshot mirror in the future. See the
checked-in [validation record](docs/VALIDATION.md) for actual tested versions.

### Guest verification in action

![Recorded guest results showing model tests, fault recovery, concurrent sysfs requests and module reloads](docs/assets/guest-validation.gif)

This animation replays selected lines from the saved QEMU console; it is not a
live screen recording. [Static view](docs/assets/guest-validation-still.png) ·
[Complete console](docs/evidence/guest-console.txt) · [Validation record](docs/VALIDATION.md)

## Use on a Linux development machine

Prefer the VM first. Building needs headers matching the kernel where you load
it; module loading requires root and may require signing under Secure Boot.

```sh
make
make module KDIR=/lib/modules/$(uname -r)/build
sudo insmod kernel/gpupm.ko
./build/pmctl status
sudo ./build/pmctl set 0
sudo ./build/pmctl limit 125
sudo ./build/pmctl temp 95000         # inject thermal trip; goes to P3
sudo ./build/pmctl temp 40000
sudo ./build/pmctl fault 1            # stalled transition
sudo ./build/pmctl set 0              # fails after 100 ms, returns to P3
sudo ./build/pmctl fault 0
sudo ./build/pmctl set 0              # recovery
sudo ./build/pmctl stress 8 50
sudo ./build/pmctl bench 200
sudo rmmod gpupm
```

Only Linux 6.1.190 ARM64 has been compiled and boot-tested in this project. The
source includes the platform-driver remove signature change for Linux 6.11+,
but those versions are not validated. `pmctl --sysfs PATH ...` selects another
instance path. The default is `/sys/devices/platform/gpupm-emu`.

## What's implemented

- A shared C controller with aligned 32-bit register semantics, write-one-to-clear
  IRQ status, power limits, injected temperatures, sequence IDs and faults.
- Four P-states; voltage rises before frequency, frequency falls before voltage.
  Every tick is testable. Error and timeout paths force the safe P3 state.
- A platform driver with a transaction mutex, IRQ-safe register spinlock,
  delayed-work controller ticks, software IRQ handler and completion wait.
  Lost completion notifications are recovered by checking terminal status.
- Root-writable sysfs controls, read-only status/counters, strict range checking,
  concurrent-client serialization, and teardown that drains outstanding work.
- CLI demo, stress and latency benchmark commands; deterministic randomized model
  tests, ASan/UBSan checks, and guest integration tests including active removal.

The emulated register backend uses accessor functions over a software register
bank. It **does not** map RAM with `ioremap`, expose a real MMIO bus address, or
inject a virtual GIC interrupt. The worker calls the common IRQ handler directly.
The guest therefore validates Linux driver synchronization and lifecycle, but
not bus ordering or physical interrupt delivery. See [architecture](docs/ARCHITECTURE.md)
and [register/ABI specification](docs/SPEC.md).

## Driver request lifecycle

```text
pmctl → sysfs write → transaction mutex → validate TARGET + START
                                              │
                                      schedule controller tick
                                              │
                                      update register state
                                              │
                                 software IRQ → W1C ack → complete()
                                              │
                                drain work → inspect status → return
```

The driver holds its transaction mutex through the wait so one request owns the
completion. Its register spinlock protects model accesses without sleeping.
A 100 ms timeout triggers a status check after the worker is drained: terminal
DONE recovers a lost IRQ; BUSY triggers an abort to P3. This prevents stale work
from completing a later request. See the [locking and lifetime analysis](docs/ARCHITECTURE.md).

## CLI reference

| Command | Purpose | Example |
|---|---|---|
| `status` | Read a stable state and counter snapshot | `./build/pmctl status` |
| `set P` | Request P0–P3 and wait for completion | `sudo ./build/pmctl set 0` |
| `limit W` | Set a 35–250 W budget | `sudo ./build/pmctl limit 125` |
| `temp MC` | Inject 0–125000 milli-degrees Celsius | `sudo ./build/pmctl temp 95000` |
| `fault MASK` | Inject stall=1, failure=2, dropped IRQ=4 | `sudo ./build/pmctl fault 4` |
| `demo` | Run boost, power clamp and recovery in one process | `./build/pmctl --emulate demo` |
| `stress T N` | Run N requests from each of T threads | `sudo ./build/pmctl stress 8 50` |
| `bench N` | Measure N alternating P0/P3 requests | `sudo ./build/pmctl bench 200` |

`--emulate` selects the native runtime. `--sysfs PATH` selects a Linux device path.
The kernel exposes root-write-only controls and a world-readable `status` file.
A failed command exits nonzero. Fault injection persists until cleared; use
`fault 0`, `temp 40000` and `limit 250` before a normal Linux benchmark.

## Tests and measured latency

The baseline includes 10,000 randomized transitions, 50,000 adversarial register
writes/ticks, ASan/UBSan, CLI input validation and the guest integration suite.
The [CI workflow](.github/workflows/ci.yml) runs native tests/sanitizers and a Linux
module compilation. The QEMU end-to-end suite is a separately reproducible local
run; the CI badge does not claim guest or real-hardware coverage.

| Backend · 200 requests | Mean | p50 | p95 | p99 |
|---|---:|---:|---:|---:|
| Native pthread emulator | 3.803 ms | 3.826 ms | 3.898 ms | 4.189 ms |
| Linux sysfs in QEMU TCG | 24.053 ms | 24.033 ms | 25.218 ms | 26.578 ms |

Both runs alternate P0/P3 after a P3 warmup. These are emulator response times;
workqueue scheduling, kernel jiffies, TCG and host load affect the numbers.
They do not measure GPU silicon. [Method, exact values and logs](docs/VALIDATION.md).

## Repository map

| Path | Purpose |
|---|---|
| `include/pm_model.h`, `core/pm_model.c` | Controller ABI and deterministic hardware model |
| `kernel/pm_driver.c` | Linux platform driver and sysfs interface |
| `userspace/emulator.c` | Native asynchronous controller runtime |
| `userspace/pmctl.c` | C CLI, concurrency stress and latency statistics |
| `tests/` | Model assertions and Linux guest integration suite |
| `scripts/` | Guest assembly, boot, and result verification |
| `docs/` | Specification, architecture, validation and development notes |

## Scope and next steps

This slice models a single controller and serializes host operations. It has no
real voltage regulator, PLL, firmware mailbox, telemetry sensor, workload-based
governor, runtime/system suspend integration, PCI enumeration, or GPU driver
integration. Thermal input is explicit injection, not a simulated thermal plant.
A real bus backend would need a QEMU device/DT binding, `devm_ioremap_resource`,
`readl`/`writel`, a registered IRQ, posted-write handling, and separate validation.
The existing register contract and controller tests provide a starting point.

The project maps to NVIDIA GPU power/performance work through controller/driver
contracts, DVFS sequencing, thermal policy, pre-silicon fault injection, concurrency
reasoning and measured host response latency—not through unsupported claims about
NVIDIA hardware. See [engineering discussion](docs/DEVELOPMENT.md).

## Documentation and animation sources

The [documentation guide](docs/README.md) gives a reading order, operational
troubleshooting and links to the evidence. The GIFs are local repository assets,
with PNG fallbacks and text/CSV equivalents for readers who prefer no animation.
Regenerate them with:

```sh
make
python3 -m venv .venv-docs
. .venv-docs/bin/activate
pip install -r scripts/requirements-docs.txt
python3 scripts/render-readme.py
```

Rendering executes the CLI demo and controller trace. The validation animation
reads the checked-in guest evidence; rerun the guest and deliberately update that
record before presenting a newer validation run. See [asset provenance](docs/assets/README.md).

## License

[GPL-2.0-only](LICENSE).
