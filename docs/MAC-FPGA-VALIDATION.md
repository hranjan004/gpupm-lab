# Mac dashboard and FPGA build validation

Observed October 25, 2026. This extends the earlier Linux guest validation; it does
not replace it or claim that the Linux module is now a macOS kernel driver.

## Completed

- Mac-native C shared library built with warnings as errors; existing model/CLI
  tests passed again.
- Six dashboard/backend tests passed: persistent state and timeout recovery,
  four-thread request contention, input validation and benchmark accounting,
  loopback HTTP controls/access checks, UART codec rejection, and a virtual UART
  integration test against the C controller.
- The dashboard was opened in the browser and its guided demo was exercised.
  Live host data came from macOS: ARM64, 10 CPU cores, 24 GiB installed memory,
  and system load averages. Controller frequency/voltage/temperature remained
  separately labeled as modeled/injected values.
- Responsive browser rendering was observed at both wide and narrow panel sizes.
- Verilog and C matched after **5,262 operations**, comparing all 14 registers
  and IRQ state after every operation.
- Full top-level UART simulation passed: ID, transitions, checksum rejection,
  invalid inputs, thermal trip, stall/abort, partial-frame resynchronization and
  reset.
- Yosys synthesis, nextpnr placement/routing, and icepack bitstream generation
  passed for **iCE40UP5K-SG48**, with a 12 MHz constraint.

## FPGA build results

| Resource / result | Observed |
|---|---:|
| Logic cells | 1276 / 5280 (24%) |
| RAM blocks | 0 / 30 |
| I/O pins | 6 / 39 |
| Global buffers | 3 / 8 |
| PLLs / DSPs | 0 / 0 used |
| Post-route reported maximum clock | 28.54 MHz |
| Required clock | 12 MHz — PASS |
| Bitstream SHA-256 | `a043d3300444a368da029f6524b72cfbcf703452b602ad1f75b72c7d436a14a8` |

The frequency report is a static timing estimate from nextpnr, not a physical
measurement. Different tool versions/seeds can produce different placements,
resource counts, hashes and timing estimates.

## Initial inspection and subsequent deployment

The initial validation was inspection-only. Following explicit authorization on
October 25, 2026, the board was programmed and tested through its physical UART.
See [hardware results](FPGA-HARDWARE-RESULTS.md) for the subsequent deployment,
flash verification, latency measurements, protection tests and backup location.

No Mac voltage, frequency, fan or power-management settings were changed. No
physical thermal sensor, regulator or wattmeter was connected. The USB UART
backend uses polled status; it does not provide native macOS hardware IRQ support.

## Evidence

- [Dashboard tests](evidence/dashboard-tests.txt)
- [FPGA differential and UART tests](evidence/fpga-tests.txt)
- [Place-and-route report](evidence/fpga-place-route.txt)
- [Browser screenshot](assets/mac-dashboard.png)
- [Dashboard operation and source boundaries](../dashboard/README.md)
- [FPGA build, wire protocol and explicit programming procedure](../fpga/README.md)

Repeat with `make test`, `make dashboard-test`, `make fpga-test`, and `make fpga`.
None of these commands opens or programs the physical FPGA. `make dashboard`
starts the native emulator on loopback. Selecting the FPGA backend is explicit
and should happen only after programming is authorized and completed.
