"""Preview the Steam 1.0.145 standing-grid storage and accessor changes without writing to the executable.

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
PLACEMENT_KINDS = 9
STOCK_OWNER_SIZE = 0xad8
GRID_OWNER_TAIL = 0xae0
REQUESTS_TAIL = GRID_OWNER_TAIL + GRID_CAPACITY
EXPANDED_OWNER_SIZE = REQUESTS_TAIL + PLACEMENT_KINDS * GRID_CAPACITY * 8
TRACE_VA = 0x146fb1000
TRACE_FILE_OFFSET = 0x60fa000
TEXT_VA = 0x140001000
TEXT_FILE_OFFSET = 0x600

ALLOCATION_SIZE = (0x1407e7aa6, bytes.fromhex('ba d8 0a 00 00'))
INIT_REQUESTS = (0x1407e7b57, bytes.fromhex('48 8d 4f 38 41 b8 50 09 00 00 31 d2'))
INIT_OWNERS = (0x1407e7b68, bytes.fromhex(
    'c5 f9 76 c0 c5 fa 7f 87 98 09 00 00 c5 fa 7f 87 88 09 00 00'))
RESET_OWNERS = (0x142d3eb93, bytes.fromhex(
    'c5 c9 76 f6 c5 fa 7f b0 98 09 00 00 c5 fa 7f b0 88 09 00 00'))
GRID_WRITERS = (
    ((0x142d3ec17, bytes.fromhex('80 fa 1f')), (0x142d3ec2b, bytes.fromhex('45 88 84 09 88 09 00 00'))),
    ((0x142df9cdd, bytes.fromhex('83 fa 1f')), (0x142df9ceb, bytes.fromhex('41 88 8c 17 88 09 00 00'))),
)
OWNER_LOOP_CALL = (0x14f57e10f, bytes.fromhex('e8 4c 88 9b f3'))
OWNER_LOOP_BOUND = (0x14f57e117, bytes.fromhex('49 83 fe 20'))
OWNER_LOOP_READ = (0x14f57e121, bytes.fromhex('42 0f b6 94 36 88 09 00 00'))
SLOT_BOUND = (0x142f369d3, bytes.fromhex('83 fd 1f 0f 87 d4 00 00 00'))
SLOT_TABLE_READ = (0x142f369e2, bytes.fromhex('48 c1 e1 08 48 01 f9 4c 8b 64 c1 38'))
REQUEST_STORE = (0x142f632ec, bytes.fromhex(
    '0f b6 46 1c 48 89 c1 48 c1 e1 08 48 63 5e 18 48 01 f9 48 83 c1 38 48 89 34 d9'))
REQUEST_RELEASE = (0x14f5693dd, bytes.fromhex(
    '44 0f b6 79 1c 4c 63 61 18 4c 8d 6d 38 4a 8b 9c e5 38 01 00 00'))
STOCK_SITES = (
    ALLOCATION_SIZE, INIT_REQUESTS, INIT_OWNERS, RESET_OWNERS, *GRID_WRITERS[0], *GRID_WRITERS[1],
    OWNER_LOOP_CALL, OWNER_LOOP_BOUND, OWNER_LOOP_READ, SLOT_BOUND, SLOT_TABLE_READ, REQUEST_STORE, REQUEST_RELEASE,
)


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
    if old_size != STOCK_OWNER_SIZE or owner_offset < old_size:
        raise ValueError('the proposed owner table overlaps the stock placement object')
    if owner_offset > 0x7fffffff or owner_offset + GRID_CAPACITY > expanded_size:
        raise ValueError('the proposed owner table is outside the expanded placement object')

    bound_address, bound_bytes = OWNER_LOOP_BOUND
    read_address, read_bytes = OWNER_LOOP_READ
    return (
        (bound_address, bound_bytes, bound_bytes[:-1] + bytes([GRID_CAPACITY])),
        (read_address, read_bytes, read_bytes[:-4] + struct.pack('<i', owner_offset)),
    )


def storage_replacements():
    """Draft allocator, standing reader and two observed local owner writers as one layout."""
    size_address, size_bytes = ALLOCATION_SIZE
    allocation = size_address, size_bytes, size_bytes[:1] + struct.pack('<I', EXPANDED_OWNER_SIZE)
    changes = [allocation, *reader_replacements(GRID_OWNER_TAIL, STOCK_OWNER_SIZE, EXPANDED_OWNER_SIZE)]
    for (bound, bound_bytes), (write, write_bytes) in GRID_WRITERS:
        changes.extend((
            (bound, bound_bytes, bound_bytes[:-1] + bytes([GRID_CAPACITY - 1])),
            (write, write_bytes, write_bytes[:-4] + struct.pack('<i', GRID_OWNER_TAIL)),
        ))
    return changes


def fill_grid_owners(store):
    """Four 16-byte stores from the game's existing all-ones vector."""
    return b''.join(store + struct.pack('<i', GRID_OWNER_TAIL + offset)
                    for offset in range(0, GRID_CAPACITY, 16))


def storage_trampoline_bodies():
    """Return constructor and reset bodies with their stock return addresses."""
    init_at, init_stock = INIT_OWNERS
    reset_at, reset_stock = RESET_OWNERS
    # rdi is the constructor's placement object. Preserve rflags, rax, rcx and rdi.
    # Zero all nine request rows without calling another engine function.
    clear_requests = (
        bytes.fromhex('9c 50 51 57 fc 48 8d bf')
        + struct.pack('<i', REQUESTS_TAIL)
        + bytes.fromhex('b9')
        + struct.pack('<I', GRID_CAPACITY * PLACEMENT_KINDS)
        + bytes.fromhex('31 c0 f3 48 ab 5f 59 58 9d')
    )
    init = init_stock + fill_grid_owners(bytes.fromhex('c5 fa 7f 87')) + clear_requests
    reset = reset_stock + fill_grid_owners(bytes.fromhex('c5 fa 7f b0'))
    return (
        (init_at, init_stock, init, init_at + len(init_stock)),
        (reset_at, reset_stock, reset, reset_at + len(reset_stock)),
    )


def integer(value):
    return int(value, 0)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('--owner-offset', type=integer)
    parser.add_argument('--old-size', type=integer)
    parser.add_argument('--expanded-size', type=integer)
    parser.add_argument('--storage-draft', action='store_true',
                        help='preview the pinned heap layout and the verified allocator and local grid sites')
    args = parser.parse_args()
    try:
        check_executable(args.executable)
        layout = (args.owner_offset, args.old_size, args.expanded_size)
        if args.storage_draft:
            if any(value is not None for value in layout):
                raise ValueError('--storage-draft has a pinned layout')
            print(f'placement allocation {STOCK_OWNER_SIZE:#x} -> {EXPANDED_OWNER_SIZE:#x}, '
                  f'owners +{GRID_OWNER_TAIL:#x}, requests +{REQUESTS_TAIL:#x}')
            for at, old, new in storage_replacements():
                print(f'{at:#x} {old.hex(" ")} -> {new.hex(" ")}')
            for at, stock, body, resume in storage_trampoline_bodies():
                print(f'{at:#x} {len(stock)}-byte window, resume {resume:#x}, body {body.hex(" ")}')
            print('Requires request registration and release, stock owner coherence and traffic/session consumers.')
        elif any(value is not None for value in layout):
            if any(value is None for value in layout):
                raise ValueError('provide the owner offset and both allocation sizes together')
            for at, old, new in reader_replacements(*layout):
                print(f'{at:#x} {old.hex(" ")} -> {new.hex(" ")}')
    except (OSError, ValueError) as error:
        parser.error(str(error))
    print('Standing-grid reader, slot limit and registration bytes verified. No executable changes made.')


if __name__ == '__main__':
    main()
