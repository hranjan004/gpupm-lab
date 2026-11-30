# Physical iCEBreaker deployment and results

Run started 2026-10-25T20:48:55.540993+00:00; completed 2026-10-25T20:49:46.653067+00:00.

## Deployment

- Board: iCEBreaker V1.1a, FTDI serial `ib0K3xH8`, iCE40UP5K-SG48.
- Rebuilt locally after passing 5,262 RTL/C differential operations and full UART simulation.
- Bitstream: 104,090 bytes; SHA-256 `a043d3300444a368da029f6524b72cfbcf703452b602ad1f75b72c7d436a14a8`.
- First 128 KiB of previous flash backed up before erasing two 64 KiB sectors.
- Flash programmer returned **VERIFY OK**, configuration-done high, exit code 0.
- Physical UART channel B responded with controller ID `0x504d0001`.

## Recorded tests

| Test | Result |
|---|---|
| safe recovery | PASS |
| all state pairs and committed frequency/voltage | PASS |
| invalid writes preserve registers | PASS |
| power cap and thermal protection | PASS |
| failure, stall deadline, drop-IRQ and recovery | PASS |
| busy rejection and IRQ latch acknowledgement | PASS |
| 200 alternating transition latency samples | PASS |
| 8-client concurrent transition stress | PASS |

The stress test submitted 400 transitions from eight host threads, with zero
errors. A host lock serialized complete UART transactions. All 16 ordered state
pairs were checked against committed state, frequency and voltage registers.
The board was restored to P3, 300 modeled MHz, 650 modeled mV, 40°C injected
temperature, 250 W budget and no injected faults after the tests.

## Measured end-to-end transition latency

200 alternating P3→P0 and P0→P3 requests, measured using the Mac monotonic clock:

| Statistic | Milliseconds |
|---|---:|
| Mean | 63.994 |
| p50 | 63.997 |
| p95 | 64.148 |
| p99 | 64.200 |
| Maximum | 64.319 |

These include host scheduling, USB/FTDI buffering, serial transactions and status
polling. They are not isolated FPGA state-machine timing. The 12 MHz clock timing
closure is a separate synthesis/place-and-route result.

## Evidence and reproduction

- [Machine-readable results with all 200 samples](evidence/fpga-hardware-2026-10-25.json)
- [Programming log (progress counters removed)](evidence/fpga-programming-2026-10-25.txt)
- [Repeatable hardware test script](../scripts/test-fpga-hardware.py)
- [Build, UART protocol, programming and test instructions](../fpga/README.md)

The original flash backup is local only, outside the repository, at
`../fpga-backups/ib0K3xH8-20261025-134816-4613.bin` relative to the repository.
Its SHA-256 is `29f815478cdea2f31b86930ed598f4a51a0c571d616d3c48802006265b63e90d`.
It preserves only the overwritten first 128 KiB, not the entire flash.

## Scope

The physical FPGA runs the controller register/state machine. MHz, mV, temperature
and watts remain modeled values; no physical regulator or thermal sensor was
controlled. The Linux module remains a separate Linux guest test path. UART uses
polled completion; IRQ register latches were checked, not a physical interrupt
wire. LED appearance and the physical reset button were not manually verified.
