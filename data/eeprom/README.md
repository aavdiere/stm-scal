# EEPROM dumps

Full EEPROM contents read from two calibration modules, for reference when working on the firmware's EEPROM handling.

| File | Model | Manufactured | Size |
| --- | --- | --- | --- |
| `n4691d.bin` | N4691D | 2022-12-23 | 80 KiB |
| `n4694-60006.bin` | N4694-60001 | 2011-05-11 | 1 MiB |

The serial number (offset 0x64, 12 bytes) and lot code (offset 0xB8, 20 bytes) are blanked: an empty string, i.e. 0x00 followed by 0xFF padding. Everything else is as read from the module.
