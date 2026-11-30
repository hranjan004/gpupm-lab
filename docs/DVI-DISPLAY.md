# Physical DVI power-controller display

The iCEBreaker V1.1a drives a **12-bit DVI Pmod V1.1b** directly. DVI J2 connects
to PMOD1A and J1 to PMOD1B. The monitor cable connects to the Pmod, not the Mac.
The working pin mapping and 25.125 MHz PLL configuration were recovered from the
user's “Build GPU power benchmarks” project, where the triangle display had
already been confirmed. Its files were read without modifying that project.

## What appears on the monitor

All fourteen ABI registers appear in hexadecimal, including target/current
P-state, power limit, injected temperature, status, IRQ latches/mask, error,
modeled frequency/voltage, sequence counter and fault injection. The bottom
shows the four P-state configurations and safe transition ordering. Failed
status is highlighted red. Temperature is in millicelsius: hexadecimal 00009C40
means decimal 40000, or 40°C. The P-state reference labels use decimal units.

The FPGA snapshots the complete register bank once per frame, so each displayed
frame uses a coherent sample. This is a live status display, not a logic analyzer;
short intermediate transitions can occur between frame snapshots. The Mac
dashboard sends USB UART controls; video is generated autonomously in the FPGA.
There is no browser, framebuffer streaming from the Mac, or HDMI audio.

![Simulation render of the display](assets/fpga-dvi-simulation.png)

This image is produced by RTL simulation, not a photograph or monitor capture.
The user separately confirmed the table was visible on the physical monitor
on October 25, 2026, after programming this design.

## Build and deploy

```sh
make fpga-test
make -C fpga video-test
make -C fpga dvi
./scripts/program-icebreaker.sh --confirm-replace BOARD_SERIAL --dvi
python3 scripts/test-fpga-hardware.py --port /dev/cu.usbserial-BOARD_SERIAL1 \
  --bitstream build/fpga/gpupm-dvi.bin --output build/fpga/dvi-hardware.json
python3 dashboard/server.py --backend fpga \
  --serial-port /dev/cu.usbserial-BOARD_SERIAL1 --port 8766
```

Programming replaces the active design, including any triangle benchmark image.
The helper first backs up the affected 128 KiB. The backup from this deployment
was also preserved outside the repository in
`../fpga-backups/ib0K3xH8-20261025-140136-7523.bin`.
Close other programs using the UART before tests or dashboard startup.
`make fpga` still builds the separate UART-only image. Neither build target flashes.

## Implementation and verification

640×480 active video, 800×525 total timing, negative sync polarity, RGB444.
12 MHz input → PLL → 25.125 MHz system/pixel clock, about 59.82 frames/second.
The controller tick remains 1 ms; UART divider 218 gives approximately 115252 baud.
All controller and video state uses the same clock domain. Reset release is
synchronized after PLL lock. A three-stage text/output pipeline aligns RGB,
blanking and sync. A DDR output cell forwards an inverted pixel clock to give
registered parallel data approximately half a clock period to settle.

The first unpipelined build failed timing and was not deployed. The final
pipelined design uses **2528/5280 logic cells (47%)**, and nextpnr reports
**29.42 MHz**, passing the 25.125 MHz constraint. This is internal static timing,
not an electrical measurement of the Pmod interface.

- Existing 5262-operation RTL/C differential test and UART simulation passed.
- Video test checks 420000 pixel periods: sync widths/polarities, active area,
  black blanking, representative glyph pixels, reset and atomic frame snapshots.
- Flash programming returned **VERIFY OK** and configuration-done high.
- User confirmed the register table is visible on the attached monitor.
- The first hardware run was interrupted by a manually pressed reset button,
  confirmed by the user. It recorded a UART timeout and sequence reset during
  stress; the [failed first attempt](evidence/fpga-dvi-hardware-2026-10-25-attempt1.json)
  is retained rather than discarded. The uninterrupted repeat passed all eight
  test groups, including 400 transitions from eight clients with zero errors.
- [Physical UART regression and latency measurements](evidence/fpga-dvi-hardware-2026-10-25.json)
- [Video simulation log](evidence/fpga-dvi-simulation.txt)
- [Static timing report](evidence/fpga-dvi-timing.txt)
- [Programming log](evidence/fpga-dvi-programming-2026-10-25.txt)

The video path does not turn modeled MHz/mV/temperature/watts into actual
measurements or control the physical power rails. It does not run the Linux
module; that remains the separate Linux guest path. There is no EDID, hot-plug
or I2C configuration. The already-working Pmod strap configuration is retained.

## Hardware references

- [Official iCEBreaker V1.1a hardware](https://github.com/icebreaker-fpga/icebreaker/tree/master/hardware/v1.1a)
- [Official DVI V1.1b hardware](https://github.com/icebreaker-fpga/icebreaker-pmod/tree/master/dvi-12bit/v1.1b)
- [Manufacturer DVI description](https://1bitsquared.com/products/pmod-digital-video-interface)

The schematic in the V1.1b directory has a V1.1a title block; the physical
revision identification and previously confirmed display setup are retained.

The uninterrupted run's 200 latency samples measured mean **63.994 ms**
and p95 **64.122 ms**, including USB/UART and host overhead.
Deployed bitstream SHA-256: `087d5ca5865e552bf97e137a58271cf19a6499bc10d90024020c310261368d95`.

## CI timing repair (October 29, 2026)

The pre-existing DVI design failed the Ubuntu CI timing gate at 24.88 MHz against
its unchanged 25.125 MHz pixel-clock constraint. The display now registers row
text and the selected telemetry word before selecting a character/nibble. Pixel
coordinates, valid state and failure highlighting advance through the same added
stage, preserving sync and visible output alignment. Neither the PLL nor the
timing constraint was reduced, and timing failures remain fatal.

The first pipeline-only CI rerun exposed a separate long controller comparator.
Frequency and voltage are now explicitly 11 and 10 bits internally, matching their
read-only tables (maximum 1500 MHz and 950 mV). This prevents unnecessarily wide
comparison carry chains. Reads still zero-extend to the same 32-bit register ABI;
request validation and transition ordering are unchanged. A further CI result
identified the same issue in full-width power-limit input comparisons. Bounded
power, temperature, status and fault fields now have explicit widths too. Writable
values reject any nonzero upper bits before a narrow comparison or assignment.
The regression adds one rejected write for every disallowed high bit of each
bounded writable field. The C/RTL differential
suite checks every register after each operation.

Local post-route timing passes at 30.62 MHz with 2,056/5,280 logic cells. This is a
local toolchain result, not a same-toolchain speedup comparison with Ubuntu CI.
The rendered frame is byte-identical to the prior simulation. A new two-frame
scoreboard checks 57,344 numeric-cell pixels across all 14 registers, including
hex glyphs, failure coloring and updates only at frame boundaries; controller
and UART regressions also pass. See [repair evidence](evidence/dvi-ci-timing-fix.json).
The corrected image has not been programmed onto the physical board; earlier
hardware observations above apply to the previously deployed image.
