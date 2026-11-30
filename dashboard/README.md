# Power Lab — Mac-local dashboard

The dashboard runs natively on macOS. It hosts a persistent instance of the C
controller through a small shared-library ABI, with live graphs, P-state requests,
power/temperature controls, fault injection, recovery, a request journal,
benchmarks and a concurrent-client stress job. It also displays real, read-only
OS information: machine model, core count, installed memory and load averages.

The Linux `.ko` is not loaded on macOS. macOS uses a different kernel/driver
architecture. The existing QEMU workflow remains the way to exercise the actual
Linux platform driver on this Mac. The native dashboard controls only its own
controller instance; it does not alter CPU/GPU clocks, fan settings or power rails.

## Start

Requires a C11 compiler, Make and Python 3.9+. No pip/npm dependencies or root
privileges are needed for the emulator dashboard.

```sh
make dashboard
# Open http://127.0.0.1:8765
```

Keep the terminal running; Ctrl-C stops the service. Start with **Run guided demo**
to boost to P0, reduce the budget and request P2. Use **Recover to safe state**
before the benchmark to restore 250 W, 40°C and no faults. Changes persist while
the server process runs. A separate `pmctl --emulate` process owns a separate
controller and does not modify the dashboard's instance.

```sh
make dashboard-test
# Custom port:
python3 dashboard/server.py --port 8766
```

`build/libgpupm.dylib` is used on macOS; Linux builds `build/libgpupm.so`. The HTTP
server uses Python's standard library; the frontend is buildless HTML/CSS/JS.
The server binds only `127.0.0.1`. It validates Host, checks Origin on writes,
requires JSON and a per-session token, and serves only three whitelisted assets.
It is a local development tool, not an authenticated multi-user/cloud service.

## Data sources

| Display | Source |
|---|---|
| P-state / modeled MHz / modeled mV | C controller or explicitly selected FPGA registers |
| Temperature / budget | Injected/controller configuration, not a physical sensor |
| Host model, core count, memory, load | Read-only macOS/OS APIs; unavailable values stay blank |
| Transition latency | Host monotonic clock around the operation, including request contention |
| Timeline | Up to 120 polling snapshots; not a per-clock or per-tick capture |
| Journal | Up to 80 most recent requests; 30 displayed |
| p95 | Nearest-rank percentile of the last 2,000 successful P-state requests |

Benchmark clears prior latency samples, excludes its warmup and submits 40
alternating P0/P3 requests. Errors are counted and successful latency samples are
reported; check the error count before interpreting a run. Stress submits 80
requests using four threads. A transaction lock serializes controller access.
Inputs are disabled during jobs, and a second job is rejected. These operations
exercise the native C/runtime or serial host, not the Linux kernel module.

## FPGA backend

See [the hardware guide](../fpga/README.md). It requires an already-programmed
board and explicit `--backend fpga --serial-port ...` arguments. Default startup
never opens a serial port. A serial error never switches silently to simulation.
There is no programming action in the dashboard. The FPGA backend implements
register access over UART and polls status, rather than registering a macOS
hardware IRQ handler.

## Tests

`make dashboard-test` covers persistence, recovery, concurrent native requests,
input validation, benchmark accounting, HTTP controls and access restrictions,
protocol encoding/checksum/sequence validation, and a virtual serial device
backed by the same C model. The pseudo-terminal test never accesses real hardware.
The FPGA suite separately validates Verilog behavior and the complete UART path.
