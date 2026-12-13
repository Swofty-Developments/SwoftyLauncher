#!/usr/bin/env python3
"""Writes sites.h, the table swofty_std.dll is built with, and loader_rows.h, the loader's (version.dll), from
native/f1m/re/db.

From the RE lane's files (import_re.py copies them in):
- signatures.json: the rows. Each has an id, a kind, the section to scan, a pattern of hex bytes and `??`, and how its
  match resolves to the site: `addr` (the match plus its anchor), `riprel` (the rip-relative operand of the
  instruction at `insn`, `len` bytes long) or `rel32` (the target of the call or jmp at `insn`). A `mid` row may name
  the bytes its target starts with (`expect`); `thunk_body` marks a target that is a jmp thunk into `.xtext`.
- builds/*.json: the known builds, by SHA-256. Only on these does the core read anything of the exe.

The core's own files:
- pending.tsv: rows the core needs that are not found yet (id, notes). A capability or method that needs one is
  unavailable: <id>.
- capabilities.tsv: each capability, the methods that need a session grant (`-` none, `*` all), and the rows it needs,
  with `@<capability>` standing for that capability's rows.
- methods.tsv: rows a single method needs on top of its capability's.
- loader.tsv: rows the loader itself reads before the game starts (row, notes), by their image offset on each known
  build: the KB build's from signatures.json's target, another build's from its overrides (`{"<row>": {"target":
  "0x..."}}`). The loader checks what it finds there before it writes anything.

A capability or method naming a row neither file has, a malformed pattern or resolve, a rel32 row whose instruction is
not a call or jmp, or a build file that disagrees with signatures.json about the exe stops the build.
"""

import json
import os
import re
import sys

RESOLVE = {'addr': 0, 'riprel': 1, 'rel32': 2}
PATTERN = re.compile(r'(?:[0-9A-Fa-f]{2}|\?\?)(?: (?:[0-9A-Fa-f]{2}|\?\?))*')


def c_string(text):
    if text is None:
        return 'NULL'
    return '"' + text.replace('\\', '\\\\').replace('"', '\\"') + '"'


def number(value, what):
    if isinstance(value, int):
        return value
    try:
        return int(str(value), 0)
    except ValueError:
        sys.exit(f'sites.py: {what} {value!r} is not a number')


def tsv(path):
    lines = [line.rstrip('\n') for line in open(path)][1:]
    return [line.split('\t') for line in lines if line.strip()]


def load_rows(db):
    sigs = json.load(open(os.path.join(db, 'signatures.json')))
    rows = []
    for s in sigs['signatures']:
        rid = s['id']
        pattern = s.get('pattern')
        if pattern is None or not PATTERN.fullmatch(pattern):
            sys.exit(f'sites.py: row {rid}: pattern {pattern!r} is not hex bytes and ??')
        resolve = s.get('resolve', {'kind': 'addr'})
        kind = resolve.get('kind')
        if kind not in RESOLVE:
            sys.exit(f'sites.py: row {rid}: resolve {kind!r} is not one of {", ".join(RESOLVE)}')
        insn = number(resolve.get('insn', 0), f'row {rid} insn')
        size = number(resolve.get('len', 5 if kind == 'rel32' else 0), f'row {rid} len')
        anchor = number(s.get('anchor', 0), f'row {rid} anchor')
        cells = pattern.split()
        if kind != 'addr' and not 0 <= insn < len(cells):
            sys.exit(f'sites.py: row {rid}: its instruction at +{insn:#x} is outside its pattern')
        if kind == 'rel32' and cells[insn] not in ('E8', 'E9', 'e8', 'e9'):
            sys.exit(f'sites.py: row {rid}: rel32 at +{insn:#x} is {cells[insn]}, not a call or jmp')
        if kind == 'riprel' and size < 5:
            sys.exit(f'sites.py: row {rid}: a rip-relative instruction of {size} bytes')
        expect = s.get('expect')
        if expect is not None and not PATTERN.fullmatch(expect):
            sys.exit(f'sites.py: row {rid}: expect {expect!r} is not hex bytes')
        rows.append({'id': rid, 'kind': s.get('kind', 'func_start'), 'section': s.get('section'), 'pattern': pattern,
                     'resolve': RESOLVE[kind], 'insn': insn, 'len': size, 'anchor': anchor, 'expect': expect,
                     'thunk': 1 if s.get('thunk_body') else 0})
    pending = os.path.join(db, 'pending.tsv')
    for cells in tsv(pending) if os.path.exists(pending) else []:
        rows.append({'id': cells[0], 'kind': 'pending', 'section': None, 'pattern': None, 'resolve': 0, 'insn': 0,
                     'len': 0, 'anchor': 0, 'expect': None, 'thunk': 0})
    ids = [r['id'] for r in rows]
    for rid in ids:
        if ids.count(rid) > 1:
            sys.exit(f'sites.py: row {rid} is in signatures.json or pending.tsv twice')
    return sigs.get('build', {}), rows


def load_builds(db, exe):
    builds = []
    folder = os.path.join(db, 'builds')
    for name in sorted(os.listdir(folder)):
        if not name.endswith('.json'):
            continue
        b = json.load(open(os.path.join(folder, name)))['build']
        sha = b['sha256'].lower()
        if exe.get('sha256') and exe['sha256'].lower() == sha:
            for key in ('size', 'image_base'):
                if key in exe and key in b and exe[key] != b[key]:
                    sys.exit(f'sites.py: builds/{name} and signatures.json disagree about the exe\'s {key}')
        stem = name[:-5]
        version = b.get('version') or (stem.split('-', 1)[1] if '-' in stem else stem)
        builds.append((sha, f'{b.get("distribution", "unknown")} {version}'))
    return builds


def load_caps(db, ids):
    caps = {}
    for name, session, needs, *_ in tsv(os.path.join(db, 'capabilities.tsv')):
        expanded = []
        for need in needs.split(','):
            need = need.strip()
            if need.startswith('@'):
                if need[1:] not in caps:
                    sys.exit(f'sites.py: {name} names @{need[1:]}, which comes later or does not exist')
                expanded += caps[need[1:]][1]
            elif need not in ids:
                sys.exit(f'sites.py: {name} needs row {need}, which neither signatures.json nor pending.tsv has')
            else:
                expanded.append(need)
        caps[name] = (session, list(dict.fromkeys(expanded)))
    methods = []
    path = os.path.join(db, 'methods.tsv')
    for cap, method, needs, *_ in tsv(path) if os.path.exists(path) else []:
        if cap not in caps:
            sys.exit(f'sites.py: methods.tsv names the capability {cap}, which capabilities.tsv lacks')
        rows = [n.strip() for n in needs.split(',') if n.strip()]
        for row in rows:
            if row not in ids:
                sys.exit(f'sites.py: {cap}.{method} needs row {row}, which neither signatures.json nor pending.tsv has')
        methods.append((cap, method, rows))
    return caps, methods


def render(builds, rows, caps, methods):
    text = ['/* Generated by native/f1m/tools/sites.py from native/f1m/re/db; do not edit. */', '#pragma once', '',
            'typedef struct {', '    const char *sha256, *name;', '} SwoftyF1mKnownBuild;', '',
            '/* How a row\'s match resolves to its site: the match plus its anchor, the rip-relative operand of the',
            '   instruction at insn (len bytes), or the target of the call or jmp at insn. */',
            'enum { SWOFTY_F1M_RESOLVE_ADDR = 0, SWOFTY_F1M_RESOLVE_RIPREL = 1, SWOFTY_F1M_RESOLVE_REL32 = 2 };', '',
            '/* A row of pending.tsv has no pattern: not found yet. */',
            'typedef struct {', '    const char *id, *kind, *section, *pattern;', '    int resolve, insn, len, anchor;',
            '    const char *expect;', '    int thunk;', '} SwoftyF1mSiteRow;', '',
            'typedef struct {', '    const char *name, *session, *rows;', '} SwoftyF1mCapRow;', '',
            'typedef struct {', '    const char *capability, *method, *rows;', '} SwoftyF1mMethodRow;', '',
            'static const SwoftyF1mKnownBuild SWOFTY_F1M_KNOWN_BUILDS[] = {']
    text += [f'    {{{c_string(sha)}, {c_string(label)}}},' for sha, label in builds]
    text += ['};', '', 'static const SwoftyF1mSiteRow SWOFTY_F1M_SITE_ROWS[] = {']
    for r in rows:
        text.append(f'    {{{c_string(r["id"])}, {c_string(r["kind"])}, {c_string(r["section"])}, {c_string(r["pattern"])}, '
                    f'{r["resolve"]}, {r["insn"]}, {r["len"]}, {r["anchor"]}, {c_string(r["expect"])}, {r["thunk"]}}},')
    text += ['};', '', 'static const SwoftyF1mCapRow SWOFTY_F1M_CAP_ROWS[] = {']
    text += [f'    {{{c_string(name)}, {c_string(session)}, {c_string(",".join(needs))}}},' for name, (session, needs) in caps.items()]
    text += ['};', '', 'static const SwoftyF1mMethodRow SWOFTY_F1M_METHOD_ROWS[] = {']
    text += [f'    {{{c_string(cap)}, {c_string(method)}, {c_string(",".join(needs))}}},' for cap, method, needs in methods]
    if not methods:
        text.append('    {NULL, NULL, NULL},')
    text += ['};', '']
    return '\n'.join(text)


def load_loader_rows(db):
    path = os.path.join(db, 'loader.tsv')
    if not os.path.exists(path):
        return []
    sigs = json.load(open(os.path.join(db, 'signatures.json')))
    exe = sigs.get('build', {})
    targets = {s['id']: s.get('target') for s in sigs['signatures']}
    out = []
    for cells in tsv(path):
        rid = cells[0]
        if rid not in targets:
            sys.exit(f'sites.py: loader.tsv names row {rid}, which signatures.json lacks')
        folder = os.path.join(db, 'builds')
        for name in sorted(os.listdir(folder)):
            if not name.endswith('.json'):
                continue
            doc = json.load(open(os.path.join(folder, name)))
            b = doc['build']
            sha = b['sha256'].lower()
            base = number(b.get('image_base', exe.get('image_base')), f'builds/{name} image_base')
            if exe.get('sha256', '').lower() == sha:
                target = targets[rid]
            else:
                target = (doc.get('overrides', {}).get(rid) or {}).get('target')
            if target is None:
                continue
            rva = number(target, f'row {rid} target') - base
            if not 0 < rva < 1 << 32:
                sys.exit(f'sites.py: row {rid} on builds/{name}: {target} is not in the image')
            out.append((sha, rid, rva))
    return out


def render_loader(rows):
    text = ['/* Generated by native/f1m/tools/sites.py from native/f1m/re/db (loader.tsv); do not edit. */', '#pragma once',
            '#include "track_slots.h"', '', 'static const SwoftyF1mLoaderRow SWOFTY_F1M_LOADER_ROWS[] = {']
    text += [f'    {{{c_string(sha)}, {c_string(rid)}, {rva:#x}u}},' for sha, rid, rva in rows]
    if not rows:
        text.append('    {"", "", 0u},')
    text += ['};', '']
    return '\n'.join(text)


def put(out, text):
    try:
        if open(out).read() == text:
            return
    except OSError:
        pass
    with open(out, 'w') as f:
        f.write(text)


def write(db, out, loader_out=None):
    exe, rows = load_rows(db)
    builds = load_builds(db, exe)
    caps, methods = load_caps(db, {r['id'] for r in rows})
    put(out, render(builds, rows, caps, methods))
    if loader_out:
        put(loader_out, render_loader(load_loader_rows(db)))
    return len(rows)


def main():
    if len(sys.argv) not in (3, 4):
        sys.exit('usage: sites.py <re/db> <out sites.h> [<out loader_rows.h>]')
    write(*sys.argv[1:])


if __name__ == '__main__':
    main()
