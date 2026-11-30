# Local update protocol and trust

A single trusted operator owns the serial port at 115200 baud. Commands are ASCII
lines ending in LF; CR is ignored. Maximum line storage is 599 characters plus
NUL; nonprintable or overlong lines are discarded. Incomplete lines time out in
three seconds. Responses begin `OK <command>` or `ERR`; other telemetry can appear
between responses. There are no request IDs; use exactly one outstanding command,
close serial monitors, and do not replay chunks after a missing acknowledgement.
After an ambiguous response, reconnect and inspect STATUS before deciding whether
to ABORT or start again. The host disables RTS/DTR before opening, but adapters and
OS drivers can still reset hardware; verify the chosen connection.

- `STATUS` → readiness, safe mode, transfer status, byte count and active slot.
- `LOGS` → bounded journal records followed by `OK LOGS`.
- `WIFI <hex-ssid> <hex-password>` → queue a Wi-Fi configuration change; credentials
  are not echoed. Passwords are 1–63 bytes in the host CLI; open networks are not
  supported by its prompt. Configuration is stored in ESP-IDF Wi-Fi NVS.
- `BEGIN <decimal-length> <64-hex-sha256>` → requires confirmed local health,
  no active/selected update, nonzero image size within the inactive slot.
- `DATA <decimal-offset> <hex-bytes>` → 1–256 decoded bytes, exact next offset;
  response `OK DATA <total>` follows a successful write/hash update.
- `END` → exact length, expected SHA-256, native image validation, matching project
  name; selects the other slot, acknowledges and restarts. Host result is only
  **selected for trial boot**, never “successfully booted.”
- `ABORT` → release the unselected OTA handle. It cannot undo a committed boot selection.

No accepted DATA for 15 seconds aborts a transfer. A malformed line, bad DATA,
write error or failed digest cannot select the new slot. A lost END reply is
ambiguous: selection may already have succeeded. Do not erase a slot or retry
blindly. Inspect the booted slot and readiness. A full retransmission starts at
zero; there is no persistent transfer-resume metadata.

## Lab-only fault commands

With `REC_FAULT_INJECTION=y`:

- `FAULT sensor on` / `off`: force local sample failure (when sensor support is enabled).
- `FAULT network on` / `off`: suppress weather/reconnection work without blocking the task.
- `FAULT stall 0`: stop acquisition progress and watchdog feeds.
- `FAULT stall 1`: stop weather-task progress and watchdog feeds.
- `FAULT stall 2`: stop console-task progress and watchdog feeds.
- `FAULT stall 3`: stop health-supervisor progress and feeds, allowing TWDT to reset.
- `FAULT reset now`: immediate recorded software restart; an acknowledgement is not guaranteed.

Fault injection is disabled in the normal profile. The default recovery deadline
for a stalled worker is just over 10 seconds plus scheduling/reset time; the
supervisor watchdog is configured for 20 seconds. These are configured policies,
not hardware timings measured in this session.

## Security boundary

The updater is a **trusted physical-console lab mechanism**. SHA-256 verifies
transfer integrity, and native validation detects invalid ESP images; neither
proves publisher authenticity when the same console supplies the expected hash.
Anyone with control of that console can submit a matching-product image. There
is no signature-verification claim, release signing, secure boot, anti-rollback,
network update listener or remote update command.

Weather HTTPS trust is limited to accepting weather data. Weather bodies have no
control over update URLs, hashes, firmware selection, configuration or commands.
Endpoint failure and malformed weather are handled as invalid/stale data. CA and
SNTP configuration are separate from firmware-update authority. NVS credentials
and diagnostic history are unencrypted in the default lab setup.

A production extension would need authenticated signed releases, key provisioning,
version/replay policy, credential provisioning and a reviewed hardware recovery
process. This project deliberately does not program irreversible security settings.
