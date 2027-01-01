#!/usr/bin/env python3
"""Map the KB function names onto a port build's code, for the crash reporter's symbols.tsv.

  symmap.py --port EXE --build steam-26566308 [--ref KB_EXE] [--jobs N] [--out PATH]

Writes re/db/symmaps/<build>.tsv. It hashes every function in both images' .pdata, so run it on the build box, not on
a desktop.

Each function is hashed with its rip-relative displacements and rel32 branch targets masked out. A hash that is unique
in its section on both images makes an anchor. The longest run of anchors in address order is kept. Between two kept
anchors, the functions pair up in order when both sides have the same count. Otherwise they pair from both ends for as
long as the hashes or the sizes agree. A pair in order whose sizes differ by more than a tenth is dropped.

Only functions named in re/db/functions.tsv are kept. They are written as runs of names that share one delta (port rva
minus KB rva): `kb_first<TAB>kb_last<TAB>delta`. A name between kb_first and kb_last takes that delta, which includes a
name added to functions.tsv later. bindgen.py writes a symbols.tsv block for every build overlay that has a map.
"""
import argparse, bisect, collections, hashlib, json, multiprocessing as mp, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kb
from sigcheck import Image, sha256_file

OUT_DIR = os.path.join(kb.DB, 'symmaps')
KB_EXE = os.environ.get('SWOFTY_KB_EXE', '/mnt/work/VSC/f1-modding/work/exe/F1_25.exe')

_IMG = {}


def functions(img):
    starts, ends = img.pdata()
    bounds = [(s[1], s[1] + s[2]) for s in img.secs]
    out = []
    for st, en in zip(starts, ends):
        k = next((i for i, (a, b) in enumerate(bounds) if a <= st < b), None)
        if k is not None:
            out.append((st, en, k))
    return out


def norm_hash(img, st, en):
    from capstone import CS_GRP_CALL, CS_GRP_JUMP
    from capstone.x86 import X86_OP_IMM
    raw = img.read(img.base + st, en - st) or b''
    buf = bytearray(raw)
    for i in img.md.disasm(raw, img.base + st):
        o = i.address - img.base - st
        if i.disp_size == 4 and i.modrm is not None and (i.modrm & 0xc7) == 0x05:
            buf[o + i.disp_offset:o + i.disp_offset + 4] = b'\0\0\0\0'
        if i.imm_size == 4 and (i.group(CS_GRP_JUMP) or i.group(CS_GRP_CALL)) and i.operands and \
                i.operands[0].type == X86_OP_IMM:
            buf[o + i.imm_offset:o + i.imm_offset + 4] = b'\0\0\0\0'
    return hashlib.blake2b(bytes(buf), digest_size=12).hexdigest()


def _init(paths):
    from capstone import CS_ARCH_X86, CS_MODE_64, Cs
    for k, p in paths.items():
        img = Image(p)
        img.md = Cs(CS_ARCH_X86, CS_MODE_64)
        img.md.detail = True
        _IMG[k] = img


def _work(job):
    k, chunk = job
    img = _IMG[k]
    return k, [(st, norm_hash(img, st, en)) for st, en, _ in chunk]


def hash_all(paths, fl, jobs):
    jobs_list = [(k, fl[k][i:i + 500]) for k in fl for i in range(0, len(fl[k]), 500)]
    out = {k: {} for k in fl}
    with mp.Pool(jobs, initializer=_init, initargs=(paths,)) as pool:
        for k, res in pool.imap_unordered(_work, jobs_list):
            out[k].update(res)
    return out


def longest_monotone(pairs):
    pairs.sort()
    tails, idx, prev = [], [], [None] * len(pairs)
    for j, (_, b) in enumerate(pairs):
        k = bisect.bisect_left(tails, b)
        if k == len(tails):
            tails.append(b)
            idx.append(j)
        else:
            tails[k] = b
            idx[k] = j
        prev[j] = idx[k - 1] if k else None
    out, j = [], idx[-1] if idx else None
    while j is not None:
        out.append(pairs[j])
        j = prev[j]
    return out[::-1]


def match_functions(kf, pf, kh, ph):
    kinfo = {st: (en, k) for st, en, k in kf}
    pinfo = {st: (en, k) for st, en, k in pf}
    kc = collections.Counter((kinfo[s][1], h) for s, h in kh.items())
    pc = collections.Counter((pinfo[s][1], h) for s, h in ph.items())
    pby = {(pinfo[s][1], h): s for s, h in ph.items() if pc[(pinfo[s][1], h)] == 1}
    anchors = [(s, pby[(kinfo[s][1], h)]) for s, h in kh.items()
               if kc[(kinfo[s][1], h)] == 1 and (kinfo[s][1], h) in pby]
    good = longest_monotone(anchors)
    match = {a: (b, 'exact') for a, b in good}
    ks, ps = sorted(kinfo), sorted(pinfo)
    size = lambda info, s: info[s][0] - s
    for n in range(len(good) + 1):
        a0, b0 = good[n - 1] if n else (-1, -1)
        a1, b1 = good[n] if n < len(good) else (1 << 40, 1 << 40)
        K = ks[bisect.bisect_right(ks, a0):bisect.bisect_left(ks, a1)]
        P = ps[bisect.bisect_right(ps, b0):bisect.bisect_left(ps, b1)]
        if not K or not P:
            continue
        if len(K) == len(P):
            for a, b in zip(K, P):
                sa, sb = size(kinfo, a), size(pinfo, b)
                if kh[a] == ph[b]:
                    match[a] = (b, 'exact')
                elif abs(sa - sb) <= max(16, sa // 10):
                    match[a] = (b, 'order')
            continue
        i, j = 0, 0
        while i < len(K) and j < len(P) and (kh[K[i]] == ph[P[j]] or size(kinfo, K[i]) == size(pinfo, P[j])):
            match[K[i]] = (P[j], 'exact' if kh[K[i]] == ph[P[j]] else 'size')
            i, j = i + 1, j + 1
        i2, j2 = len(K) - 1, len(P) - 1
        while i2 >= i and j2 >= j and (kh[K[i2]] == ph[P[j2]] or size(kinfo, K[i2]) == size(pinfo, P[j2])):
            match[K[i2]] = (P[j2], 'exact' if kh[K[i2]] == ph[P[j2]] else 'size')
            i2, j2 = i2 - 1, j2 - 1
    return match


def runs_of(named, match):
    runs, cur = [], None
    for a in named:
        m = match.get(a)
        if m is None or m[1] == 'size':
            cur = None
            continue
        d = m[0] - a
        if cur is not None and cur[2] == d:
            cur[1] = a
        else:
            cur = [a, a, d]
            runs.append(cur)
    return runs


def overlay_for(sha):
    bdir = os.path.join(kb.DB, 'builds')
    for f in sorted(os.listdir(bdir)):
        if f.endswith('.json'):
            with open(os.path.join(bdir, f)) as fh:
                doc = json.load(fh)
            if doc['build']['sha256'] == sha:
                return f[:-5], doc
    return None, None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--port', required=True)
    ap.add_argument('--build', required=True)
    ap.add_argument('--ref', default=KB_EXE)
    ap.add_argument('--jobs', type=int, default=os.cpu_count())
    ap.add_argument('--out')
    a = ap.parse_args()
    kb_sha = kb.load_signatures()['build']['sha256']
    if sha256_file(a.ref) != kb_sha:
        raise SystemExit(f'symmap: {a.ref} is not the KB build {kb_sha[:16]}')
    ref_name, _ = overlay_for(kb_sha)
    port_name, _ = overlay_for(sha256_file(a.port))
    if port_name != a.build or port_name == ref_name:
        raise SystemExit(f'symmap: {a.port} is not the {a.build} build (its sha matches {port_name or "no overlay"})')
    paths = {'kb': a.ref, 'port': a.port}
    _init(paths)
    fl = {'kb': functions(_IMG['kb']), 'port': functions(_IMG['port'])}
    h = hash_all(paths, fl, a.jobs)
    match = match_functions(fl['kb'], fl['port'], h['kb'], h['port'])
    base = _IMG['kb'].base
    named = sorted({int(r['addr'], 16) - base for r in kb.read_table('functions')[0]})
    runs = runs_of(named, match)
    mapped = sum(1 for x in named if x in match and match[x][1] != 'size')
    q = collections.Counter(v[1] for v in match.values())
    out = a.out or os.path.join(OUT_DIR, a.build + '.tsv')
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, 'w') as f:
        f.write(f'# {a.build} from {ref_name}: {mapped} of {len(named)} named functions in {len(runs)} runs\n')
        for x, y, d in runs:
            f.write(f'{x:x}\t{y:x}\t{d:x}\n' if d >= 0 else f'{x:x}\t{y:x}\t-{-d:x}\n')
    print(f'symmap: {len(match)} of {len(fl["kb"])} functions matched {dict(q)}; '
          f'{mapped} of {len(named)} named in {len(runs)} runs -> {os.path.relpath(out, kb.ROOT)}')


if __name__ == '__main__':
    main()
