# Hardware evidence and initial provisioning

## Recovered evidence

The original Rust weather-station source was not found in the targeted local
search. The portfolio page describes an ESP32-C3/Raspberry Pi project, Rust,
GET `/location`, and posting readings. That description is background, not proof
that its source or its deployment is present here. The related CSE 121 **C** driver
and saved serial captures are available:


The lab 2.2 capture identifies an ESP32-C3, silicon revision v1.1, detected flash
4096 KiB (with a 2048 KiB binary header), and SHTC3 at 0x70 on GPIO7/8. The old
source tried GPIO10 then GPIO7; this extension deliberately avoids probing unknown
pins and uses only the opt-in RUST-2 profile. The capture names a development IDF
bootloader; this project builds a matched application and bootloader at v5.5.6.
Do not assume an older installed bootloader already has rollback enabled.

No unrelated FPGA or microgrid sources were modified.

The host currently has no ESP32 USB serial device attached. The captured evidence
supports a board profile, but does not establish the identity or current contents
of any future connected board. UART0 and native USB Serial/JTAG are different
connections. The release profile receives commands on UART0; the lab profile on
native USB Serial/JTAG. A USB-UART adapter must use the board's documented wiring.

## Initial provisioning

This is a future hardware procedure, **not performed in this session**. An initial
flash replaces bootloader, partition table and application; ordinary application
updates afterward preserve the other slot. Do not use `erase_flash`.

1. Identify the actual ESP32-C3 board revision and console connection. Close any
   other serial owner. Read chip identity, flash capacity and security information
   with the pinned toolchain. Reading via the ROM loader may reset the board.
2. If secure boot or flash encryption is already enabled, stop and use the board's
   existing provisioning/recovery process. This project does not manage its keys,
   eFuses or anti-rollback state.
3. Save a **full flash backup** matching the detected capacity, capture its hash,
   save the old partition table, and document how to enter ROM download mode.
   Backups can contain Wi-Fi credentials; keep them local and private. Do not push.
4. Check that the backup is the full expected length and that it is readable with
   your recovery equipment. A backup alone is not proof it can be restored on an
   encrypted/protected device. Preserve any original coursework binaries too.
5. Confirm the 4 MiB partition profile and chosen console/sensor settings, then
   build and inspect the generated flash arguments. Only then perform the initial
   flash of the matched bootloader/table/application with `idf.py` for that build.
   This step still needs the actual board and the user's hardware-operation context.
6. Capture startup and READY records. Provision Wi-Fi over the local console.
   Verify local sensing and remote weather independently. Install one known-good
   candidate with the updater and confirm it to establish a usable fallback slot.

Read-only/backup command examples after selecting the **actual** port:

```sh
python -m esptool --chip esp32c3 --port "$PORT" chip_id
python -m esptool --chip esp32c3 --port "$PORT" flash_id
python -m esptool --chip esp32c3 --port "$PORT" get_security_info
# Only if 4 MiB was just detected and no protected provisioning conflicts exist:
mkdir -m 700 backups
python -m esptool --chip esp32c3 --port "$PORT" read_flash 0 0x400000 backups/original-flash.bin
shasum -a 256 backups/original-flash.bin
```

No automated initial-flash script is supplied, to keep the existing-image backup
and recovery decisions tied to the actual board. Ordinary updater and HIL tools
never rewrite the bootloader, partition table, eFuses, or the currently running slot.
