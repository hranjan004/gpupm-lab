# iCEBreaker hardware controller

This is a synthesizable controller for the iCEBreaker V1.1a (iCE40UP5K-SG48).
It implements the register contract from `core/pm_model.c` in FPGA logic. The
Mac uses USB UART to read registers and submit requests through the dashboard.
The FPGA does not run Linux or load the Linux platform module.

**Current validation:** RTL/C differential tests, full UART simulation, synthesis,
placement/routing, programming with flash verification, and physical USB UART
controller tests passed. See [recorded hardware results](../docs/FPGA-HARDWARE-RESULTS.md).

## What is physical and what is modeled?

| Item | Behavior |
|---|---|
| FPGA registers and state machine | Real flip-flops and combinational logic after programming |
| UART transport | Physical 115200 baud 8-N-1 via FTDI channel B after programming |
| Green LED | Heartbeat rate changes with the committed P-state |
| Red LED | Lights on controller failure/thermal/timeout status |
| Button | Active-low reset, synchronized into the clock domain |
| FPGA clock | Fixed board 12 MHz clock; no dynamic PLL reconfiguration |
| Voltage / MHz / temperature / watts registers | Modeled values; no real rail control, sensor or wattmeter |
| Linux platform driver | Still runs in the separate Linux guest; not connected to this UART backend |

The board's supply voltages are fixed by its hardware. Do not wire the modeled
voltage or power values to a regulator as if they were validated electrical
setpoints. A physical DVFS experiment would need a suitable programmable load,
regulator/sensor interface and a separately specified safety design.

## Build and simulate on macOS

The installed tools used here were Yosys 0.55, nextpnr-ice40, IceStorm (`icepack`),
and Icarus Verilog 12.0. Python 3.9+ and a C compiler generate comparison vectors.
The build requires no connection to the board and never programs it.

```sh
make fpga-test
make fpga
# Outputs:
# build/fpga/gpupm.bin
# build/fpga/place-route.log
# build/fpga/timing.json
```

The C oracle and RTL are compared after 5,262 operations, including every register
and IRQ flag. The UART testbench covers framing, checksums, state changes, thermal
trips, stalled requests and abort, partial-frame timeout recovery, and reset.
These tests validate functional RTL. Timing closure is a separate nextpnr check;
neither is a substitute for testing the programmed board.

## Pin constraints and official sources

| Port | SG48 pin | Function |
|---|---:|---|
| CLK | 35 | 12 MHz clock |
| RX | 6 | FPGA receive / FTDI transmit |
| TX | 9 | FPGA transmit / FTDI receive |
| BTN_N | 10 | Active-low user button |
| LEDR_N | 11 | Active-low red LED |
| LEDG_N | 37 | Active-low green LED |

The mapping is taken from the board project's [official constraints](https://github.com/icebreaker-fpga/icebreaker-verilog-examples/blob/main/icebreaker/icebreaker.pcf).
The vendor's [V1.1a hardware sources](https://github.com/icebreaker-fpga/icebreaker/tree/master/hardware/v1.1a)
and [board overview](https://docs.icebreaker-fpga.org/hardware/icebreaker/) document
the FTDI programming/UART interfaces. The UART-only image drives no PMOD pins. The optional [DVI image](../docs/DVI-DISPLAY.md)
drives PMOD1A and PMOD1B for the confirmed 12-bit video adapter.

## Wire protocol v1

Exactly one request may be outstanding. All multi-byte values are little-endian.
UART is 115200 baud, 8 data bits, no parity, one stop bit, no flow control.
At 12 MHz, the RTL uses 104 clocks/bit (approximately 115385 baud).

Request, nine bytes:

```text
A5 | sequence | operation | byte offset | data[7:0] | data[15:8] | data[23:16] | data[31:24] | XOR
```

Operation 0 reads; operation 1 writes. XOR is the XOR of the preceding bytes.
Read data in the request is ignored. Reply, eight bytes:

```text
5A | sequence | error | data[7:0] | data[15:8] | data[23:16] | data[31:24] | XOR
```

Writes return zero data. Error codes 0–6 match the C controller; 7 denotes a
protocol error (checksum or opcode). Bad commands do not mutate registers.
Unaligned/unknown reads return `0xffffffff`, matching the C model. Unknown writes
return error 1. Partial frames expire after 20 ms of inactivity. This XOR check
catches basic corruption; it is not cryptographic integrity or a strong CRC.

The host validates the reply header, sequence, size and checksum. It never retries
a possibly executed write automatically. Reconnect after a transport timeout or
framing error rather than assuming the write did not reach hardware. No silent
fallback to emulation occurs.

The host waits for terminal status by **polling over UART**. The register IRQ
latch is implemented and tested, but no interrupt wire is connected to macOS.
DROP_IRQ therefore does not delay the serial host's polled completion, and the
UART backend reports `lost_irqs: null`. A 100 ms controller deadline starts after
the START response; individual serial transfers have a separate 1 s timeout.
Host latency includes FTDI/USB buffering and serial transfer time.

## Program only when explicitly intended

Programming replaces the current board application and resets it. The board was
programmed with user authorization on October 25, 2026. Normal build and dashboard targets never invoke
`iceprog`. When you are ready, review the pin map, close applications using FTDI
channel A/B, then use the explicitly gated helper:

```sh
# Replace BOARD_SERIAL with the serial shown by macOS USB inventory.
./scripts/program-icebreaker.sh --confirm-replace BOARD_SERIAL
```

The helper backs up the first 128 KiB before writing this sub-128-KiB design,
matching the two 64-KiB flash sectors it may replace. It records a restore command.
It does not back up the entire flash. Device selection uses the exact FTDI serial;
there is no default-device programming. Backup reads also reset/reconfigure the
board and must only be run when programming is intended.

After programming and verifying the board, explicitly select its UART channel B:

```sh
python3 dashboard/server.py --backend fpga --serial-port /dev/cu.usbserial-BOARD_SERIAL1
```

Use the actual channel B path from your Mac; do not substitute channel A. The
server checks controller ID `0x504d0001` before serving. A missing ID response
fails startup. The default `make dashboard` always uses the native C emulator.

## Repeat the physical-board tests

Close the FPGA dashboard first so only one process owns UART channel B. This
command changes controller registers, injects faults, and restores P3 afterward;
it does not program flash. Reports include raw latency samples and failures.

```sh
python3 scripts/test-fpga-hardware.py --port /dev/cu.usbserial-BOARD_SERIAL1 \
  --output build/fpga/hardware-results.json
```

## Direct monitor output

The optional `make -C fpga dvi` target adds a live register display through the
12-bit DVI V1.1b Pmod. See [DVI display and verified deployment](../docs/DVI-DISPLAY.md).
