# Embedded Firmware Boot and Recovery System

I extended the ESP32 weather-station concept into a firmware lifecycle project:
separate acquisition, weather communication and health-monitoring tasks, a
persistent reset/fault journal, and dual-slot updates with image validation and
trial-boot rollback using ESP-IDF's supported bootloader.

The recovery policy distinguishes broken firmware from unavailable data. A weather
outage or optional sensor failure degrades telemetry while healthy tasks continue
running. A stalled task, failed local startup check or unconfirmed trial image
triggers recovery. Update transfers are bounded, sequential and integrity checked;
boot selection changes only after the entire image is validated.

I recovered the existing SHTC3 coursework source and board logs, built a C/ESP-IDF
extension, and cross-compiled normal and sensor/fault-injection profiles. The
shared C policy passes sanitizer-backed host tests; a separate behavioral model
and host protocol suite exercise corruption, interrupted transfers, trial-boot
resets, stalled tasks and outage behavior. The model is not an ESP32 emulator.

**Current boundary:** physical board validation is pending. No measured power-on
latency, watchdog reset time or runtime memory figures are claimed. The trusted
local update channel provides integrity checking, not production release signing
or secure boot. The wttr.in service supplies remote weather data and does not run
on the microcontroller.

This work is most relevant to platform firmware: bring-up gates, RTOS task health,
telemetry, bounded communication and fault recovery. It does not demonstrate
external power-rail sequencing or ML compute-kernel optimization.

## Resume-ready statement (current evidence)

Built and cross-compiled an ESP32-C3/FreeRTOS firmware lifecycle application with
dual-slot image validation, trial-boot rollback, task watchdogs and persistent
fault logging; validated recovery policy and update tooling through native C
sanitizer tests and deterministic host fault injection.

Publish only after reviewing this draft and adding physical board results when
available. The original validation did not publish a portfolio page or GitHub repository.
This draft now accompanies the source in gpupm-lab; no portfolio page was deployed.
