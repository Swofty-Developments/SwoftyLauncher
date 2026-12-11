"""Preview the Steam 1.0.145 standing-grid reader changes without writing to the executable.

A future capacity plan supplies a contiguous 64-byte grid owner table inside the enlarged placement system.
It must migrate stock owners and initialize empty slots to 0xff before the reader can use the new table.
The request table and PlaceOnSlot need independent extensions; this preview publishes no runtime patch.
"""

import argparse
import hashlib
import struct
from pathlib import Path

STEAM_145_SHA256 = '46009bd31f49d93a92d73cbd0b66131d2b37964a92da7293168d3c3a872d9389'
GRID_CAPACITY = 64
# Fields through +0xa94 are observed on this build. The allocation plan must supply the actual old size.
LAST_OBSERVED_STOCK_FIELD_END = 0xa98
TRACE_VA = 0x146fb1000
TRACE_FILE_OFFSET = 0x60fa000
TEXT_VA = 0x140001000
TEXT_FILE_OFFSET = 0x600

OWNER_LOOP_CALL = (0x14f57e10f, bytes.fromhex('e8 4c 88 9b f3'))
OWNER_LOOP_BOUND = (0x14f57e117, bytes.fromhex('49 83 fe 20'))
OWNER_LOOP_READ = (0x14f57e121, bytes.fromhex('42 0f b6 94 36 88 09 00 00'))
SLOT_BOUND = (0x142f369d3, bytes.fromhex('83 fd 1f 0f 87 d4 00 00 00'))
SLOT_TABLE_READ = (0x142f369e2, bytes.fromhex('48 c1 e1 08 48 01 f9 4c 8b 64 c1 38'))
REQUEST_STORE = (0x142f632ec, bytes.fromhex(
    '0f b6 46 1c 48 89 c1 48 c1 e1 08 48 63 5e 18 48 01 f9 48 83 c1 38 48 89 34 d9'))
STOCK_SITES = (OWNER_LOOP_CALL, OWNER_LOOP_BOUND, OWNER_LOOP_READ, SLOT_BOUND, SLOT_TABLE_READ, REQUEST_STORE)


def check_executable(path):
    with path.open('rb') as exe:
        if hashlib.file_digest(exe, 'sha256').hexdigest() != STEAM_145_SHA256:
            raise ValueError('only the verified Steam 1.0.145 executable is supported')
        for address, expected in STOCK_SITES:
            if address >= TRACE_VA:
                offset = address - TRACE_VA + TRACE_FILE_OFFSET
            else:
                offset = address - TEXT_VA + TEXT_FILE_OFFSET
            exe.seek(offset)
            if exe.read(len(expected)) != expected:
                raise ValueError(f'standing-grid instruction mismatch at {address:#x}')


def reader_replacements(owner_offset, old_size, expanded_size):
    """Return length-preserving instruction replacements for the standing reader."""
    if old_size < LAST_OBSERVED_STOCK_FIELD_END or owner_offset < old_size:
        raise ValueError('the proposed owner table overlaps the stock placement object')
    if owner_offset > 0x7fffffff or owner_offset + GRID_CAPACITY > expanded_size:
        raise ValueError('the proposed owner table is outside the expanded placement object')

    bound_address, bound_bytes = OWNER_LOOP_BOUND
    read_address, read_bytes = OWNER_LOOP_READ
    return (
        (bound_address, bound_bytes, bound_bytes[:-1] + bytes([GRID_CAPACITY])),
        (read_address, read_bytes, read_bytes[:-4] + struct.pack('<i', owner_offset)),
    )


def integer(value):
    return int(value, 0)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('--owner-offset', type=integer)
    parser.add_argument('--old-size', type=integer)
    parser.add_argument('--expanded-size', type=integer)
    args = parser.parse_args()
    try:
        check_executable(args.executable)
        layout = (args.owner_offset, args.old_size, args.expanded_size)
        if any(value is not None for value in layout):
            if any(value is None for value in layout):
                raise ValueError('provide the owner offset and both allocation sizes together')
            for at, old, new in reader_replacements(*layout):
                print(f'{at:#x} {old.hex(" ")} -> {new.hex(" ")}')
    except (OSError, ValueError) as error:
        parser.error(str(error))
    print('Standing-grid reader, slot limit and registration bytes verified. No executable changes made.')


if __name__ == '__main__':
    main()
