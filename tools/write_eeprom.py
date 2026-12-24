#!/usr/bin/env python3
"""Write an EEPROM image to the SCal SPI flash over USB and verify it.

Uses the firmware's vendor requests: erase sector (0x05), set address (0x04),
then per 4 KiB chunk set write length (0x03) and send the data on bulk OUT
0x01. The image is read back (0x02, bulk IN 0x81) and compared afterwards.

    ./write_eeprom.py ../data/eeprom/n4691d.bin --backup old.bin

The module is found by the USB IDs in src/usb.c. If your build uses other IDs,
pass them with --vid and --pid.
"""

import argparse
import sys
from pathlib import Path

import usb.core
import usb.util

# Placeholder IDs from src/usb.c
USB_VID = 0x1209
USB_PID = 0x0001

REQ_TYPE_OUT = 0x41  # vendor, host to device, interface
REQ_READ_LEN = 0x02
REQ_WRITE_LEN = 0x03
REQ_ADDRESS = 0x04
REQ_ERASE = 0x05
EP_OUT = 0x01
EP_IN = 0x81

SECTOR_SIZE = 4096
FLASH_SIZE = 256 * 1024


def set_address(dev, address: int) -> None:
    dev.ctrl_transfer(REQ_TYPE_OUT, REQ_ADDRESS, address >> 16, address & 0xFFFF)


def read(dev, address: int, length: int) -> bytes:
    data = bytearray()
    while len(data) < length:
        n = min(SECTOR_SIZE, length - len(data))
        set_address(dev, address + len(data))
        dev.ctrl_transfer(REQ_TYPE_OUT, REQ_READ_LEN, n, 0)
        chunk = bytearray()
        while len(chunk) < n:
            chunk += dev.read(EP_IN, 64, timeout=1000)
        data += chunk[:n]
    return bytes(data)


def write(dev, image: bytes) -> None:
    nsectors = -(-len(image) // SECTOR_SIZE)
    for sector in range(nsectors):
        dev.ctrl_transfer(REQ_TYPE_OUT, REQ_ERASE, sector, 0, timeout=5000)
    set_address(dev, 0)
    padded = image + b"\xff" * (nsectors * SECTOR_SIZE - len(image))
    for offset in range(0, len(padded), SECTOR_SIZE):
        dev.ctrl_transfer(REQ_TYPE_OUT, REQ_WRITE_LEN, SECTOR_SIZE, 0)
        dev.write(EP_OUT, padded[offset:offset + SECTOR_SIZE], timeout=5000)
        print(f"\rwritten {offset + SECTOR_SIZE}/{len(padded)} bytes", end="", flush=True)
    print()


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("image", type=Path)
    p.add_argument("--backup", type=Path, help="save the current flash contents first")
    p.add_argument("--vid", type=lambda s: int(s, 0), default=USB_VID,
                   help=f"USB vendor ID (default 0x{USB_VID:04X})")
    p.add_argument("--pid", type=lambda s: int(s, 0), default=USB_PID,
                   help=f"USB product ID (default 0x{USB_PID:04X})")
    args = p.parse_args()

    image = args.image.read_bytes()
    if len(image) > FLASH_SIZE:
        sys.exit(f"image is {len(image)} bytes, flash is {FLASH_SIZE}")

    dev = usb.core.find(idVendor=args.vid, idProduct=args.pid)
    if dev is None:
        sys.exit(f"SCal module not found ({args.vid:04X}:{args.pid:04X})")

    try:
        if args.backup:
            args.backup.write_bytes(read(dev, 0, FLASH_SIZE))
            print(f"backup saved to {args.backup}")
        write(dev, image)
        if read(dev, 0, len(image)) != image:
            sys.exit("verify FAILED")
        print(f"verified {len(image)} bytes")
    finally:
        usb.util.dispose_resources(dev)


if __name__ == "__main__":
    main()
