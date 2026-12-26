#!/usr/bin/env python3
"""Fail when a firmware ELF links both ESP-IDF I2C driver generations.

ESP-IDF aborts before setup() in that case, so the firmware compiles but
never boots. Usage: check_firmware_elf.py path/to/arrudeia.ino.elf
"""
import struct
import sys

SHT_SYMTAB = 2
SHN_UNDEF = 0
LEGACY_I2C = "i2c_driver_install"
NEW_I2C = "i2c_new_master_bus"


def defined_symbols(path):
    with open(path, "rb") as elf_file:
        data = elf_file.read()
    if data[:6] != b"\x7fELF\x01\x01":
        sys.exit(f"{path}: not a 32-bit little-endian ELF")
    section_offset = struct.unpack_from("<I", data, 32)[0]
    section_count = struct.unpack_from("<H", data, 48)[0]
    sections = [
        struct.unpack_from("<10I", data, section_offset + 40 * index)
        for index in range(section_count)
    ]
    names = set()
    for section in sections:
        if section[1] != SHT_SYMTAB:
            continue
        strings = sections[section[6]][4]
        for offset in range(section[4], section[4] + section[5], 16):
            name_offset, _, _, _, _, section_index = struct.unpack_from("<IIIBBH", data, offset)
            if section_index != SHN_UNDEF:
                start = strings + name_offset
                names.add(data[start:data.index(b"\0", start)].decode())
    if not names:
        sys.exit(f"{path}: no symbol table, cannot check")
    return names


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    names = defined_symbols(sys.argv[1])
    if LEGACY_I2C in names and NEW_I2C in names:
        sys.exit("FAIL: legacy and new I2C drivers are both linked; the firmware would abort at boot")
    print("OK: no I2C driver conflict")


if __name__ == "__main__":
    main()
