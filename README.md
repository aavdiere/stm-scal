# stm-scal

Firmware for SCal, a switched calibration kit for vector network analyzers. It runs on an STM32F042K6 and is built on [libopencm3](https://github.com/libopencm3/libopencm3).

The firmware:

- enumerates over USB (crystal-less, HSI48 trimmed to the USB SOF) and answers the vendor requests the VNA software uses to select calibration standards and read the module's characterization data
- drives the RF switch control lines (`src/switch.c`)
- stores the characterization data in an external SPI flash (`src/spi_flash.c`, `src/eeprom.c`)
- monitors the heater temperature through the ADC and reports readiness with the status LEDs (`src/analog.c`, `src/status.c`, `src/led.c`)

## Prerequisites

- [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) (`arm-none-eabi-gcc`)
- CMake and GNU Make
- A J-Link or ST-Link probe for flashing

## Building

```bash
git clone --recurse-submodules git@github.com:aavdiere/stm-scal.git
cd stm-scal

# Build libopencm3 (only the STM32F0 target is needed)
make -C vendor/libopencm3 TARGETS=stm32/f0

# Build the firmware: build-release/stm-scal.{elf,bin,hex}
make
```

`DEVICE` and `BUILD_TYPE` can be overridden on the command line, e.g. `make BUILD_TYPE=Debug`.

## USB vendor and product ID

The USB IDs in `src/usb.c` (`USB_VID`, `USB_PID`) are placeholders: `0x1209:0x0001`, the [pid.codes](https://pid.codes/1209/0001/) test ID, which is meant for private testing only. Host software only recognizes the module by the IDs it expects. Set them to those IDs in your local build. Don't publish or distribute firmware that uses a vendor ID you don't own.

## Flashing

```bash
make flash-jlink    # J-Link (JLinkExe)
make flash-stlink   # ST-Link (st-flash)
```

## EEPROM tools

`tools/` has three Python scripts for the calibration data EEPROM (install the dependencies with `pip install -r tools/requirements.txt`):

```bash
# Read the EEPROM of a connected module over USB and save it as a raw image
tools/read_eeprom.py -o module.bin -s 1M

# Parse an image: print the header and the stored configurations,
# optionally write every standard as a Touchstone file
tools/eeprom.py module.bin --touchstone module-standards/

# Write an image to the SCal's SPI flash, back up the old contents and verify
tools/write_eeprom.py module.bin --backup old.bin
```

`read_eeprom.py` stops on its own at the end of the data; `-s` sets the most it reads (default 64k). On Linux, reading needs access to the USB device: run it as root or add a udev rule for the module's vendor and product ID. `eeprom.py` can also be imported to build new images (`EEPROM.to_file`). `write_eeprom.py` finds the SCal by the USB IDs in `src/usb.c`; pass `--vid`/`--pid` if your build uses others. Images must fit the 256 KiB flash. Example images are in [`data/eeprom`](data/eeprom).

## License

Copyright (C) 2026 Achim Vandierendonck

This project (firmware and tools) is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License version 3 (GPL-3.0-only), see [LICENSE](LICENSE). It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

For use under other terms, such as in a closed-source product, contact the author for a commercial license.

libopencm3, in `vendor/libopencm3`, is licensed separately under the LGPL-3.0.
