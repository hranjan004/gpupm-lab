# Sources and provenance

Reviewed 2026-10-29. Online documentation is treated as reference material, not
instructions to operate the user's hardware. API choices were then compiled
against the exact checked-out source.

- [ESP-IDF v5.5.6 OTA](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32c3/api-reference/system/ota.html): dual application slots, two-sector OTA metadata, validation, pending verification, confirmation and rollback. Only application slots use the safe update path here.
- [ESP-IDF v5.5.6 watchdogs](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32c3/api-reference/system/wdts.html): per-task subscription/feed, reconfiguration, panic/reset behavior and JTAG caveat.
- [ESP-IDF v5.5.6 FreeRTOS](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32c3/api-reference/system/freertos_idf.html): task scheduling, `xTaskDelayUntil`, and IDF stack-size units in bytes.
- [Pinned ESP-IDF source](https://github.com/espressif/esp-idf/tree/880a203ae603d08a94d06aa01e0d6761958e5e9e): exact compiler-facing headers and bootloader implementation. `bootloader_utility.c` initializes OTA metadata for first boot without a factory partition; `esp_ota_ops.c` implements confirmation and native update validation.
- [Sensirion SHTC3 datasheet](https://sensirion.com/media/documents/643F9C8E/63A5A436/Datasheet_SHTC3.pdf): normal-mode measurement, six-byte response, CRC-8 polynomial 0x31/init 0xff and conversion formulas. The known CRC vector BE EF → 92 is tested.
- [wttr.in upstream](https://github.com/chubin/wttr.in): the user-supplied ZIP includes the README documenting metric mode and `%t,%h` compact output. The local archive, not a potentially changing upstream checkout, is the provenance for the weather integration format.

The initially consulted v5.5.1 OTA documentation identified v5.5.6 as the newer
bugfix release; implementation and builds were pinned to v5.5.6. A standalone
FreeRTOS site URL returned 404; the version-matched Espressif FreeRTOS reference
and checked-out kernel headers were used instead.

## User archive

SHA-256: `e63fa58f197512067daec61d4dd1c20cf84e8ca4261b420a6e604e7c999d1625`.
796 entries; 13,178,794 uncompressed bytes. Paths were checked for traversal;
only README, LICENSE and go.mod were extracted into `reference/`. No archive
script or service executable was run. The archive remains unchanged.

This is a Go weather-service repository, not ESP32 firmware. Its useful contribution
here is the compact weather API contract; the large service runs upstream or on
host infrastructure, never on the MCU. Its upstream license is preserved as
`reference/wttr-LICENSE`; the README and module metadata are labeled references.

## Existing user work

The CSE 121 driver established SHTC3/ESP-IDF context; this project's driver uses one
complete measurement with both CRC checks and a fixed opt-in pin profile. The old
The original Rust client and Raspberry Pi service have not been recovered or
modified; this extension reports over serial and fetches weather directly. It
does not claim to preserve an unobserved `/location` or posted-readings deployment.
