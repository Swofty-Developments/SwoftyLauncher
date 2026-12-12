"""Preview the Steam 1.0.145 standing-grid storage and accessor changes without writing to the executable.

A future capacity plan supplies a contiguous 64-byte grid owner table inside the enlarged placement system.
It must migrate stock owners and initialize empty slots to 0xff before the reader can use the new table.
The request hooks preserve stock slots and redirect high slots. This preview publishes no runtime patch.
"""

import argparse
import hashlib
import struct
from pathlib import Path

STEAM_145_SHA256 = '46009bd31f49d93a92d73cbd0b66131d2b37964a92da7293168d3c3a872d9389'
GRID_CAPACITY = 64
STOCK_SLOTS = 32
PLACEMENT_KINDS = 9
STOCK_OWNER_SIZE = 0xad8
GRID_OWNER_TAIL = 0xae0
REQUESTS_TAIL = GRID_OWNER_TAIL + GRID_CAPACITY
# Keep the engine's 0x100-byte kind stride. The tail holds only IDs 32 through 63.
REQUEST_ROW_BYTES = (GRID_CAPACITY - STOCK_SLOTS) * 8
REQUESTS_HIGH_BASE = REQUESTS_TAIL - STOCK_SLOTS * 8
EXPANDED_OWNER_SIZE = REQUESTS_TAIL + PLACEMENT_KINDS * REQUEST_ROW_BYTES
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
REQUEST_STORE = (0x142f632ec, bytes.fromhex(
    '0f b6 46 1c 48 89 c1 48 c1 e1 08 48 63 5e 18 48 01 f9 48 83 c1 38 48 89 34 d9'))
DERIVED_REQUEST_BASE = (0x142f6336d, bytes.fromhex('48 8d 47 38 4c 8d 3c d8'))
REQUEST_LOOKUP = (0x142f369d3, bytes.fromhex(
    '83 fd 1f 0f 87 d4 00 00 00 89 e8 40 0f b6 ce 48 c1 e1 08 48 01 f9 4c 8b 64 c1 38'))
# ResolveTransform follows the type-5 request into type 2 and then the authored type-0 marker.
RESOLVE_OWNER = (0x142f64b54, bytes.fromhex('0f b6 84 1f 88 09 00 00'))
RESOLVE_BOUNDS = (
    (0x142f64b4a, bytes.fromhex('48 83 fb 1f')),
    (0x142f64c9f, bytes.fromhex('83 fb 1f')),
    (0x142f64d2b, bytes.fromhex('83 fb 1f')),
)
RESOLVE_REQUESTS = (
    (0x142f64be2, bytes.fromhex('48 8b 5c df 38')),
    (0x142f64caa, bytes.fromhex('48 8b 5c df 38')),
    (0x142f64d88, bytes.fromhex('48 8b 5c df 38')),
)
RESOLVE_TYPE_2 = (0x142f64e1e, bytes.fromhex('4c 8b bc df 38 02 00 00'))
RESOLVE_BASE = (0x142f64f8f, bytes.fromhex('48 8b 5c c1 38'))
GARAGE_BOUNDS = (
    (0x14feb967d, bytes.fromhex('41 83 f8 1f'), GRID_CAPACITY - 1),
    (0x140388eea, bytes.fromhex('83 fd 0f'), GRID_CAPACITY // 2 - 1),
    (0x140388f55, bytes.fromhex('83 fb 1f'), GRID_CAPACITY - 1),
)
GARAGE_REQUESTS = (
    ((0x14feb968d, bytes.fromhex('48 8b 94 d9 38 06 00 00')), '83 fb 20'),
    ((0x14feb96a3, bytes.fromhex('48 8b bc d9 38 06 00 00')), '83 fb 20'),
    ((0x140388efd, bytes.fromhex('48 8b b4 c1 38 06 00 00')), '83 f8 20'),
    ((0x140388f6c, bytes.fromhex('48 8b 9c c1 38 06 00 00')), '83 f8 20'),
)
# Game_PitLane_HoldInGarage holds a car past 31 at a default pose unless its type-5 request is in the tail.
HOLD_IN_GARAGE_BOUND = (0x1434c06eb, bytes.fromhex('80 fb 1f'))
HOLD_IN_GARAGE_REQUEST = (0x1434c06fb, bytes.fromhex('4a 8b bc f9 38 05 00 00'))
# Game_VehicleSpawning_ObjectPreCreation spawns a car past 31 at the session's identity transform, the world origin,
# unless its type-5 request is in the tail.
SPAWN_BOUNDS = (
    (0x142f408b2, bytes.fromhex('48 83 f8 1f')),
    (0x142f408d4, bytes.fromhex('48 83 f8 1f')),
)
SPAWN_REQUESTS = (
    (0x142f408bf, bytes.fromhex('48 8b 94 c1 38 05 00 00')),
    (0x142f408e5, bytes.fromhex('4c 8b b4 c1 38 05 00 00')),
)
FORMATION_FIND_OWNER = (0x14361511f, bytes.fromhex('b9 88 09 00 00 48 03 8f 90 00 00 00 e8 a0 16 92 ff'))
FORMATION_BOUND = (0x143615145, bytes.fromhex('83 f8 1f'))
FORMATION_REQUEST = (0x143615153, bytes.fromhex('48 8b bc c1 38 05 00 00'))
RELEASE_CALLBACK = (0x142f63740, bytes.fromhex('e9 7b 5c 60 0c'))
BASE_COMPONENT_RELEASE = (0x143f9c440, bytes.fromhex('41 57 41 56 56 57 55 53 48 83 ec 28'))
REQUEST_RELEASE = (0x14f5693dd, bytes.fromhex(
    '44 0f b6 79 1c 4c 63 61 18 4c 8d 6d 38 4a 8b 9c e5 38 01 00 00'))
STOCK_SITES = (
    ALLOCATION_SIZE, INIT_REQUESTS, INIT_OWNERS, RESET_OWNERS, *GRID_WRITERS[0], *GRID_WRITERS[1],
    OWNER_LOOP_CALL, OWNER_LOOP_BOUND, OWNER_LOOP_READ, REQUEST_STORE, DERIVED_REQUEST_BASE, REQUEST_LOOKUP, RELEASE_CALLBACK, BASE_COMPONENT_RELEASE, REQUEST_RELEASE,
    RESOLVE_OWNER, *RESOLVE_BOUNDS, *RESOLVE_REQUESTS, RESOLVE_TYPE_2, RESOLVE_BASE,
    *((at, old) for at, old, _ in GARAGE_BOUNDS), *(site for site, _ in GARAGE_REQUESTS),
    HOLD_IN_GARAGE_BOUND, HOLD_IN_GARAGE_REQUEST, *SPAWN_BOUNDS, *SPAWN_REQUESTS,
    FORMATION_FIND_OWNER, FORMATION_BOUND, FORMATION_REQUEST,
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
    changes = [allocation, reader_replacements(GRID_OWNER_TAIL, STOCK_OWNER_SIZE, EXPANDED_OWNER_SIZE)[0]]
    changes.extend((bound, old, old[:-1] + bytes([GRID_CAPACITY - 1])) for (bound, old), _ in GRID_WRITERS)
    changes.extend((at, old, old[:-1] + bytes([GRID_CAPACITY - 1])) for at, old in RESOLVE_BOUNDS)
    changes.extend((at, old, old[:-1] + bytes([bound])) for at, old, bound in GARAGE_BOUNDS)
    at, old = HOLD_IN_GARAGE_BOUND
    changes.append((at, old, old[:-1] + bytes([GRID_CAPACITY - 1])))
    changes.extend((at, old, old[:-1] + bytes([GRID_CAPACITY - 1])) for at, old in SPAWN_BOUNDS)
    at, old = FORMATION_BOUND
    changes.append((at, old, old[:-1] + bytes([GRID_CAPACITY - 1])))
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
        + struct.pack('<I', REQUEST_ROW_BYTES * PLACEMENT_KINDS // 8)
        + bytes.fromhex('31 c0 f3 48 ab 5f 59 58 9d')
    )
    init = init_stock + fill_grid_owners(bytes.fromhex('c5 fa 7f 87')) + clear_requests
    reset = reset_stock + fill_grid_owners(bytes.fromhex('c5 fa 7f b0'))
    return (
        (init_at, init_stock, init, init_at + len(init_stock)),
        (reset_at, reset_stock, reset, reset_at + len(reset_stock)),
    )


def extension_base(stock, high):
    """Select the displaced base using the preceding comparison with stock capacity."""
    return bytes([0x73, len(stock) + 2]) + stock + bytes([0xeb, len(high)]) + high


def owner_access_trampoline_bodies():
    """Keep IDs 0–31 compatible with the original owner table and its message layout."""
    sites = (
        (OWNER_LOOP_READ, '41 83 fe 20'),  # r14d
        (RESOLVE_OWNER, '83 fb 20'),     # ebx
        (GRID_WRITERS[0][1], '83 f9 20'),  # ecx
        (GRID_WRITERS[1][1], '83 fa 20'),  # edx
    )
    out = []
    for (at, stock), compare in sites:
        high = stock[:-4] + struct.pack('<i', GRID_OWNER_TAIL)
        body = b'\x9c' + bytes.fromhex(compare) + extension_base(stock, high) + b'\x9d'
        out.append((at, stock, body, at + len(stock)))
    return out


def request_trampoline_bodies(gate=False):
    """Site-local request bodies with native code retaining transform and allocator ownership."""
    high = struct.pack('<i', REQUESTS_HIGH_BASE)

    # Preserve rdi (owner), rsi (request), rbx (slot) and rax (kind for the following derived-kind switch).
    select_write = extension_base(bytes.fromhex('48 83 c1 38'), bytes.fromhex('48 81 c1') + high)
    # A second high marker may not replace a live one. Preserve all stock marker replacement rules.
    own = bytes.fromhex('83 fb 20 72 0d 48 83 3c d9 00 74 06 48 39 34 d9 75 06') if gate else b''
    write = (bytes.fromhex('48 89 c1 48 c1 e1 08 48 01 f9 83 fb 20') + select_write + own
             + bytes.fromhex('48 89 34 d9'))
    # Out-of-range values take the native non-derived return path. The unsigned check rejects a negative slot as well.
    skip_write = bytes.fromhex('b8 01 00 00 00')
    # Only high slots need the admitted-world flag. The loader replaces the imm64 at byte 25 before publishing.
    admit = (bytes.fromhex('83 fb 20 72 10 49 bb') + b'\0' * 8 + bytes.fromhex('41 80 3b 00')
             + bytes([0x74, len(write) + 2])) if gate else b''
    register = (
        bytes.fromhex('0f b6 46 1c 48 63 5e 18 83 f8 09') + bytes([0x73, len(admit) + len(write) + 7])
        + bytes.fromhex('83 fb 40') + bytes([0x73, len(admit) + len(write) + 2])
        + admit + write + bytes([0xeb, len(skip_write)]) + skip_write
    )

    # The original derived-kind loop keeps its 0x100-byte stride and still allocates native request objects.
    derived = (
        bytes.fromhex('83 fb 20')
        + extension_base(bytes.fromhex('48 8d 47 38'), bytes.fromhex('48 8d 87') + high)
        + bytes.fromhex('4c 8d 3c d8')
    )

    # Pass r12 = nullptr to the native fallback for any out-of-range kind or slot.
    select_read = extension_base(bytes.fromhex('48 83 c1 38'), bytes.fromhex('48 81 c1') + high)
    read = bytes.fromhex('89 e8 48 c1 e1 08 48 01 f9 83 fd 20') + select_read + bytes.fromhex('4c 8b 24 c1')
    lookup = (
        bytes.fromhex('45 31 e4 83 fd 40') + bytes([0x73, len(read) + 9])
        + bytes.fromhex('40 0f b6 ce 83 f9 09') + bytes([0x73, len(read)])
        + read
    )

    # The native deactivator uses r13 for every subsequent derived release and slot clear.
    # A live installer must route invalid requests to the base component cleanup before this fragment.
    # Type 5 also needs its independently owned release path before this fragment can be installed.
    release = (
        bytes.fromhex('44 0f b6 79 1c 4c 63 61 18 41 83 fc 20')
        + extension_base(bytes.fromhex('4c 8d 6d 38'), bytes.fromhex('4c 8d ad') + high)
        + bytes.fromhex('4b 8b 9c e5 00 01 00 00')
    )
    marker_displacement = struct.pack('<i', REQUESTS_HIGH_BASE)
    resolve_marker = (
        bytes.fromhex('83 fb 20')
        + extension_base(bytes.fromhex('48 8b 5c df 38'), bytes.fromhex('48 8b 9c df') + marker_displacement)
    )
    resolve_type_2 = (
        bytes.fromhex('83 fb 20')
        + extension_base(RESOLVE_TYPE_2[1], bytes.fromhex('4c 8b bc df')
                         + struct.pack('<i', REQUESTS_HIGH_BASE + 2 * REQUEST_ROW_BYTES))
    )
    resolve_base = (
        bytes.fromhex('83 f8 20')
        + extension_base(RESOLVE_BASE[1], bytes.fromhex('48 8b 9c c1') + marker_displacement)
    )
    sites_and_bodies = (
        (REQUEST_STORE, register), (DERIVED_REQUEST_BASE, derived), (REQUEST_LOOKUP, lookup), (REQUEST_RELEASE, release),
        *((site, resolve_marker) for site in RESOLVE_REQUESTS), (RESOLVE_TYPE_2, resolve_type_2), (RESOLVE_BASE, resolve_base),
    )
    return tuple((at, stock, body, at + len(stock)) for (at, stock), body in sites_and_bodies)


def vehicle_request_trampoline_bodies():
    """The vehicle-indexed type-5 reads; each loaded register is tested after it, so the flags are free."""
    disp = struct.pack('<i', REQUESTS_HIGH_BASE + 5 * REQUEST_ROW_BYTES)
    sites = ((HOLD_IN_GARAGE_REQUEST, '41 83 ff 20'), *((site, '83 f8 20') for site in SPAWN_REQUESTS))
    out = []
    for (at, stock), compare in sites:
        body = bytes.fromhex(compare) + extension_base(stock, stock[:-4] + disp)
        out.append((at, stock, body, at + len(stock)))
    return out


def garage_and_formation_trampoline_bodies():
    """The native type-6 garage readers and the formation presentation's type-5 lookup."""
    garage_disp = struct.pack('<i', REQUESTS_HIGH_BASE + 6 * REQUEST_ROW_BYTES)
    out = []
    for (at, stock), compare in GARAGE_REQUESTS:
        body = bytes.fromhex(compare) + extension_base(stock, stock[:-4] + garage_disp)
        out.append((at, stock, body, at + len(stock)))

    # Search the stock owner table first, then IDs 32–63. The native function returns -1 for a miss.
    find = bytes.fromhex(
        '48 8b 8f 90 00 00 00 31 c0 '
        '38 94 01 88 09 00 00 74 1c ff c0 83 f8 20 72 f0 '
        '38 94 01') + struct.pack('<i', GRID_OWNER_TAIL) + bytes.fromhex(
        '74 0c ff c0 83 f8 40 72 f0 b8 ff ff ff ff')
    at, stock = FORMATION_FIND_OWNER
    out.append((at, stock, find, at + len(stock)))

    at, stock = FORMATION_REQUEST
    formation_disp = struct.pack('<i', REQUESTS_HIGH_BASE + 5 * REQUEST_ROW_BYTES)
    body = bytes.fromhex('83 f8 20') + extension_base(stock, stock[:-4] + formation_disp)
    out.append((at, stock, body, at + len(stock)))
    return out


def cpp_source():
    """Emit the pinned sources for the opt-in, formation-off native transaction."""
    base = 0x140000000
    def quoted(data):
        return '"' + data.hex() + '"'

    print('// Generated by re/tools/standing_grid_preflight.py --emit-cpp. Retain the exact Steam proof.')
    print('constexpr ExactSite GT3_EXPECTED[] = {')
    for at, old in STOCK_SITES:
        print(f'    {{0x{at-base:x}, {quoted(old)}}},')
    print('};')
    print('constexpr DraftSite GT3_PATCHES[] = {')
    for at, old, new in storage_replacements():
        if at != FORMATION_BOUND[0]:
            print(f'    {{0x{at-base:x}, {quoted(old)}, {quoted(new)}, false, 0}},')
    candidates = (*storage_trampoline_bodies(), *owner_access_trampoline_bodies(), *request_trampoline_bodies(gate=True),
                  *garage_and_formation_trampoline_bodies()[:-2], *vehicle_request_trampoline_bodies())
    for at, old, body, _ in candidates:
        if at == REQUEST_RELEASE[0]:
            continue
        gate_offset = 25 if at == REQUEST_STORE[0] else 0
        print(f'    {{0x{at-base:x}, {quoted(old)}, {quoted(body)}, true, {gate_offset}}},')
    print('};')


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
    parser.add_argument('--emit-cpp', action='store_true', help='emit the opt-in native patch descriptors')
    args = parser.parse_args()
    try:
        check_executable(args.executable)
        if args.emit_cpp:
            cpp_source()
            return
        layout = (args.owner_offset, args.old_size, args.expanded_size)
        if args.storage_draft:
            if any(value is not None for value in layout):
                raise ValueError('--storage-draft has a pinned layout')
            print(f'placement allocation {STOCK_OWNER_SIZE:#x} -> {EXPANDED_OWNER_SIZE:#x}, '
                  f'owners +{GRID_OWNER_TAIL:#x}, requests +{REQUESTS_TAIL:#x}')
            for at, old, new in storage_replacements():
                print(f'{at:#x} {old.hex(" ")} -> {new.hex(" ")}')
            trampolines = (
                *storage_trampoline_bodies(), *owner_access_trampoline_bodies(), *request_trampoline_bodies(),
                *garage_and_formation_trampoline_bodies(), *vehicle_request_trampoline_bodies(),
            )
            for at, stock, body, resume in trampolines:
                print(f'{at:#x} {len(stock)}-byte window, resume {resume:#x}, body {body.hex(" ")}')
            print('Requires type-5 release proof, offline mode gating and validation of remaining session consumers.')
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
