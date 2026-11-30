# Architecture and policy

```mermaid
flowchart LR
    S[SHTC3 physical sensor] --> A[Acquisition task]
    W[wttr.in HTTPS service] --> N[Weather task]
    PC[Trusted local host updater] --> C[Console / update task]
    C --> O[ESP-IDF OTA APIs]
    O --> I[Inactive application slot]
    I --> B[Rollback-enabled ESP-IDF bootloader]
    A --> H[Health supervisor]
    N --> H
    C --> H
    H --> V[Confirm or reject trial image]
    H --> J[NVS boot/fault journal]
```

## Execution and ownership

Acquisition runs at a two-second absolute schedule, priority 4, 4 KiB stack.
With the verified historical RUST-2 profile it issues bounded I2C commands and
checks both CRC bytes of a single six-byte SHTC3 measurement. It never substitutes
remote weather for failed local sensing. Disabled or failed sensors report
`valid=0`; zero-valued fields in such a record are not measurements.

Weather runs at priority 3 with an 8 KiB stack and a 500 ms progress loop. Wi-Fi
reconnection runs separately from polling. Successful polls are five minutes
apart; failures retry after 5, 10, 20, 40, 80, 160, then 300 seconds. Data retained
from a prior success remain explicitly stale when a fetch fails. `last_valid_ms`
is acquisition time since application startup, not the weather provider's observation
time. TLS uses a CA bundle, hostname validation and certificate-time checks. No
redirect is followed; compact metric text is bounded and strictly parsed. Each
network operation times out after one second; the body loop also has a five-second
monotonic deadline. The weather task owns the HTTP handle and reads configuration
changes from a one-entry queue. Failure of its driver setup is a fatal initialization
failure; external reachability is not.

Console/update runs at priority 4 with a 6 KiB stack. It owns one transfer and one
inactive-slot handle. Acknowledged chunks are at most 256 bytes; line storage is
600 bytes, UART input buffering is 2 KiB. Malformed/oversized DATA, offset mismatch,
write failure, timeout or explicit ABORT cancel the active handle. The task polls
the selected console transport and continues heartbeats while idle. Release
builds reject lab fault commands.

The supervisor runs every 500 ms at priority 5 with a 4 KiB stack. The shared
`core/recovery.c` policy requires storage/heap self-tests, progress from all three
workers, and at least 15 seconds since policy initialization. Any seen task older
than 10 seconds fails health; a never-started task fails by 25 seconds. Confirmation
is independent of remote weather and optional sensor success. Task allocation or
critical ESP-IDF setup failures panic rather than produce false readiness.

All four tasks individually subscribe to the 20-second task watchdog. Idle CPU
monitoring is enabled. The supervisor normally detects a sleeping/stalled worker
first and records a software recovery. If the supervisor or scheduling itself
stalls, TWDT/panic reset is the fallback. JTAG breakpoints can disable watchdogs;
do hardware watchdog validation without an attached debugger.

## Boot and persistence

NVS initialization never erases storage automatically. A schema-1 journal blob
stores 16 recent events, a boot sequence and consecutive not-yet-stable boots.
NVS's blob/commit and CRC facilities handle persistence; incompatible journal data
or storage errors fail the startup gate. Reset cause is recorded after reboot,
including watchdog/brownout/panic reset reasons returned by ESP-IDF. No flash
writes or logging occur in a watchdog ISR.

After three consecutive short/unclean boots, stable firmware starts in safe mode:
physical sensing and external weather work are skipped, while the local updater
remains available. A pending candidate cannot be confirmed in safe mode. A healthy
60-second run clears the short-boot counter; planned firmware-update restarts also
clear it. This is a conservative crash-loop heuristic, not a precise power-cycle
classifier: repeated quick manual resets also enter safe mode.

Noncritical sensor/network transitions update the RAM ring but commit at most
once per minute (critical events commit immediately and include preceding RAM
records). This limits flash wear; an abrupt power cut can lose recent uncommitted
noncritical events. Logs show whether storage remains available, not a guarantee
that that particular noncritical event has already reached flash. NVS failure
keeps stable firmware unready for updates rather than erasing evidence or looping
on reboot. A candidate with an available rollback target is rejected.

## Update lifecycle

Only application slots are updated. `esp_ota_begin` uses sequential erase, every
accepted chunk is hashed, and `esp_ota_end` validates the native ESP image. The
candidate's project name must match the running application. Only after those
checks does `esp_ota_set_boot_partition` change boot selection. The previous slot
is retained. A failed transfer never changes boot selection. A power cut while
writing the inactive slot leaves the old selected image available. Transfer resume
is deliberately unsupported; a new session starts at offset zero.

The rollback-enabled bootloader transitions a selected new image to pending
verification. The application confirms it after its health window. A reset before
confirmation, or explicit rejection, returns to a previously bootable slot using
ESP-IDF's OTA metadata rules. A first provisioned image has no second valid image
until a successful update has been completed; serial ROM recovery is required if
that first image is unusable. Neither this design nor host tests prove physical
power-loss safety on a particular board.

## Measurement boundaries

`READY app_uptime_ms` measures from ESP-IDF's timer origin, not a measured power-on
edge. `TASK max_work_us` measures elapsed worker-loop time, including bounded I/O
waits, not CPU execution cycles. Stack high-water marks use ESP-IDF's byte units.
Heap free/minimum values are logged at readiness. They are instrumented outputs,
not measurements collected in this session. To measure true power-on-to-ready,
record the supply edge and a serial/GPIO ready marker on external equipment.
