# gdb -p PID -batch -x hang_stacks.py: every thread's Unix backtrace, its PE stack below Wine's syscall frame, the
# address it waits on, and the log lines still queued in version.dll.
import bisect, os, re, subprocess
import gdb

inf = gdb.selected_inferior()
pid = inf.pid
IMAGE, SYMS, EXPORTS = {}, {}, {}


def mods():
    found = {}
    for line in open(f'/proc/{pid}/maps'):
        p = line.split(None, 5)
        if len(p) == 6 and re.search(r'\.(dll|exe|drv)$', p[5].strip(), re.I):
            lo, hi = (int(x, 16) for x in p[0].split('-'))
            path = p[5].strip()
            a = found.setdefault(path, [lo, hi])
            a[0], a[1] = min(a[0], lo), max(a[1], hi)
    out = []
    for path, (lo, hi) in found.items():
        head = open(path, 'rb').read(4096)
        nt = int.from_bytes(head[0x3c:0x40], 'little')
        if head[nt + 24:nt + 26] == b'\x0b\x02':
            IMAGE[path] = int.from_bytes(head[nt + 48:nt + 56], 'little')
            hi = max(hi, lo + int.from_bytes(head[nt + 80:nt + 84], 'little'))
        out.append((lo, hi, path))
    return sorted(out)


MODS = mods()


def module(a):
    i = bisect.bisect_right([m[0] for m in MODS], a) - 1
    return MODS[i] if i >= 0 and MODS[i][0] <= a < MODS[i][1] else None


def run(*args):
    return subprocess.run(args, capture_output=True, text=True, errors='replace').stdout


def exports(path):
    if path not in EXPORTS:
        rva, names, sec = {}, {}, ''
        for line in run('objdump', '-p', path).splitlines():
            if 'Export Address Table' in line:
                sec = 'eat'
            elif 'Ordinal/Name Pointer' in line:
                sec = 'names'
            e = re.match(r'\s*\[\s*(\d+)\]\s+\+base\[\s*(\d+)\]\s+([0-9a-fA-F]+)\s+(\S+)', line)
            if e and sec == 'eat' and e.group(4) == 'Export':
                rva[int(e.group(2))] = int(e.group(3), 16)
            elif e and sec == 'names':
                names[int(e.group(2))] = e.group(4)
        EXPORTS[path] = sorted((r, names.get(o, f'#{o}')) for o, r in rva.items())
    return EXPORTS[path]


def symbols(path):
    if path not in SYMS:
        out = []
        for line in run('nm', '-C', path).splitlines():
            p = line.split(None, 2)
            if len(p) == 3 and re.fullmatch('[0-9a-f]+', p[0]):
                out.append((int(p[0], 16) - IMAGE.get(path, 0), p[2]))
        SYMS[path] = sorted(out)
    return SYMS[path]


def name(a):
    m = module(a)
    if not m:
        return None
    rva, path = a - m[0], m[2]
    table = symbols(path) or exports(path)
    i = bisect.bisect_right([t[0] for t in table], rva) - 1
    near = f' {table[i][1][:150]}+0x{rva - table[i][0]:x}' if i >= 0 else ''
    return f'{os.path.basename(path)}+0x{rva:x}{near}'


def q(a):
    try:
        return int.from_bytes(bytes(inf.read_memory(a, 8)), 'little')
    except gdb.MemoryError:
        return 0


def log_ring():
    for lo, _, path in MODS:
        if os.path.basename(path).lower() != 'version.dll' or 'game' not in path:
            continue
        for rva, sym in symbols(path):
            if sym == 'alog_state':
                at = lo + rva
                slots, head, tail = q(at + 0x48), q(at + 0x80), q(at + 0xc0)
                print(f'log ring: head {head}, tail {tail}, stop/live {q(at + 0xc8):x} {q(at + 0xd0):x}')
                for n in range(tail, min(head, tail + 60)):
                    s = slots + (n & 1023) * 2072
                    size = min(q(s + 16) >> 32, 300)
                    print(f'  queued [{q(s + 16) & 0xffffffff}] utc {q(s + 8)}:',
                          bytes(inf.read_memory(s + 24, size)).decode('utf-8', 'replace'))


gdb.execute('set pagination off')
for t in sorted(inf.threads(), key=lambda t: t.num):
    t.switch()
    f = gdb.newest_frame()
    pc, sp, gs = (int(f.read_register(r)) & (1 << 64) - 1 for r in ('rip', 'rsp', 'gs_base'))
    print(f"\n== thread {t.ptid[1]} '{t.name}' pc {pc:x} {name(pc) or 'unix'} teb {gs:x}")
    try:
        gdb.execute('bt 14')
    except gdb.error as e:
        print('bt:', e)
    if not gs:
        continue
    print(f'  wine tid {q(gs + 0x48)}, last error {q(gs + 0x68) & 0xffffffff}')
    if not module(pc):
        for off in (0x328, 0x378):
            fr = q(gs + off)
            if fr > 0x10000 and module(q(fr + 0x70)):
                args = [q(fr + o) for o in (0x40, 0x18, 0x30, 0x38)]
                print(f'  syscall from {name(q(fr + 0x70))}, args', ', '.join(f'{x:x} ({name(x)})' if name(x) else f'{x:x}' for x in args))
                print(f'  saved rbx {q(fr + 8):x} rsi {q(fr + 0x20):x} rdi {q(fr + 0x28):x}',
                      '; '.join(filter(None, (name(q(fr + o)) for o in (8, 0x20, 0x28, 0x50, 0x58, 0x60, 0x68)))))
                sp = q(fr + 0x88)
                break
    base, shown = q(gs + 8), 0
    if sp < base < sp + (1 << 26):
        for a in range(sp & ~7, min(base, sp + 0x8000), 8):
            n = name(q(a))
            if n:
                print(f'  [{a:x}] {n}')
                shown += 1
                if shown == 90:
                    break
log_ring()
