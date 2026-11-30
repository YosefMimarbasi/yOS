#!/usr/bin/env python3
"""Convert a raw flash binary into a UF2 file for drag-and-drop programming.

Hold BOOTSEL while plugging in a Pico and it appears as a USB drive; copying a
.uf2 file onto that drive programs the flash. A UF2 file is a list of 512-byte
blocks, each carrying 256 bytes of data plus the flash address it belongs at.

usage: uf2conv.py input.bin output.uf2 [base_address]
"""
import struct
import sys

UF2_MAGIC_START0 = 0x0A324655  # "UF2\n"
UF2_MAGIC_START1 = 0x9E5D5157
UF2_MAGIC_END = 0x0AB16F30
UF2_FLAG_FAMILY_ID = 0x00002000
RP2040_FAMILY_ID = 0xE48BFF56
PAYLOAD = 256


def main() -> None:
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    data = open(sys.argv[1], "rb").read()
    base = int(sys.argv[3], 0) if len(sys.argv) == 4 else 0x10000000
    data = data.ljust((len(data) + PAYLOAD - 1) // PAYLOAD * PAYLOAD, b"\x00")
    nblocks = len(data) // PAYLOAD

    out = bytearray()
    for i in range(nblocks):
        chunk = data[i * PAYLOAD:(i + 1) * PAYLOAD]
        header = struct.pack("<8I", UF2_MAGIC_START0, UF2_MAGIC_START1,
                             UF2_FLAG_FAMILY_ID, base + i * PAYLOAD, PAYLOAD,
                             i, nblocks, RP2040_FAMILY_ID)
        block = header + chunk.ljust(476, b"\x00") + struct.pack("<I", UF2_MAGIC_END)
        assert len(block) == 512
        out += block
    open(sys.argv[2], "wb").write(out)


if __name__ == "__main__":
    main()
