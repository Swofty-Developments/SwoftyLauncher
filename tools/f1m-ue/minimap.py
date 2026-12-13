"""A port's track pictures: the base track's stock minimap SVGs with the port's lap drawn in place of the base's.

    minimap.py <stock minimap dir> <base UI name> <base race line json> <line.json> <out dir>
               [--picture <png> | --angle <degrees> [--mirror]]

The stock SVGs are `minimap<UI name><Variant>.svg` from the game's UIGameface pak (never committed). The base race
line json is the track lane's dump of the base level's RaceSimTrackComponent (m_trackNodes, m_trackNodesCount);
line.json is the port's line file (track generate::AiLine, lap points in the level's frame, centimetres).

The game draws a track picture as the lap seen from above, turned and mirrored as each circuit's artist chose. The
turn is found by fitting the base's own lap to its stock Medium picture over the eight quarter turns and mirrors.
--picture turns the port's lap instead as its creator's own top-down picture of it does (F1 25's track_installer
spline_large.png from port-export's textures, any 8-bit PNG with the lap drawn on a clear or dark ground): every
angle, mirrored and not, fitted to the picture's drawn pixels (needs numpy). --angle gives that turn by hand, in
degrees, after mirroring the lap's y with --mirror. The port's lap is drawn with the turn, fitted into each variant's
square with the base's margin. The variants with one outline (Small, SmallDark, SmallLight, Medium, Large, LargeDark)
get it in every `track` path, and the Small picture's finish line moves across the port's finish line (the start
line when the line file has no finish): stock Bahrain's marks its finish node 106, not its start node 107, 248 m
on. Background, the base's outline as a filled shape, gets the lap as a white stroke. The race view's live map is
drawn by the game from the race line, and Sectors and Speed stay the base's.
"""

import argparse
import functools
import json
import math
import os
import re
import struct
import zlib

VARIANTS = ['Small', 'SmallDark', 'SmallLight', 'Medium', 'Large', 'LargeDark', 'Background']
TOKEN = re.compile(r'[A-Za-z]|-?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?')
ARGS = {'M': 2, 'L': 2, 'H': 1, 'V': 1, 'C': 6, 'S': 4, 'Q': 4, 'T': 2, 'A': 7, 'Z': 0}


def path_points(d):
    out, cur, start, cmd, i = [], (0.0, 0.0), (0.0, 0.0), None, 0
    toks = TOKEN.findall(d)
    while i < len(toks):
        if toks[i].isalpha():
            cmd = toks[i]
            i += 1
            if cmd in 'Zz':
                cur = start
                out.append(cur)
                continue
        n = ARGS[cmd.upper()]
        a = [float(x) for x in toks[i:i + n]]
        i += n
        rel = cmd.islower()
        x0, y0 = cur if rel else (0.0, 0.0)
        u = cmd.upper()
        if u == 'H':
            cur = (a[0] + (cur[0] if rel else 0.0), cur[1])
        elif u == 'V':
            cur = (cur[0], a[0] + (cur[1] if rel else 0.0))
        else:
            cur = (a[-2] + x0, a[-1] + y0)
        if u == 'M':
            start = cur
            cmd = 'l' if rel else 'L'
        out.append(cur)
    return out


def turned(p, k):
    x, y = p
    if k & 4:
        x, y = y, x
    return (-x if k & 1 else x, -y if k & 2 else y)


def rotated(p, degrees, mirror):
    x, y = p
    if mirror:
        y = -y
    t = math.radians(degrees)
    return (x * math.cos(t) - y * math.sin(t), x * math.sin(t) + y * math.cos(t))


def png_pixels(np, path):
    data = open(path, 'rb').read()
    if data[:8] != b'\x89PNG\r\n\x1a\n':
        raise ValueError(f'{path} is not a PNG')
    i, idat, head = 8, b'', None
    while i < len(data):
        n, kind = struct.unpack('>I4s', data[i:i + 8])
        if kind == b'IHDR':
            head = struct.unpack('>IIBBBBB', data[i + 8:i + 21])
        elif kind == b'IDAT':
            idat += data[i + 8:i + 8 + n]
        i += 12 + n
    w, h, depth, color, _, _, interlace = head
    ch = {0: 1, 2: 3, 4: 2, 6: 4}.get(color)
    if depth != 8 or ch is None or interlace:
        raise ValueError(f'{path}: only 8-bit grey, RGB, grey+alpha or RGBA PNGs without interlacing are read')
    raw = np.frombuffer(zlib.decompress(idat), np.uint8).reshape(h, 1 + w * ch)
    img = np.zeros((h, w * ch), np.int32)
    prev = np.zeros(w * ch, np.int32)
    for y in range(h):
        kind, line = raw[y, 0], raw[y, 1:].astype(np.int32)
        if kind == 0:
            cur = line
        elif kind == 1:
            cur = np.cumsum(line.reshape(w, ch), axis=0).reshape(-1) & 255
        elif kind == 2:
            cur = (line + prev) & 255
        else:
            cur = line.copy()
            for x in range(w * ch):
                a = int(cur[x - ch]) if x >= ch else 0
                b = int(prev[x])
                if kind == 3:
                    cur[x] = (cur[x] + (a + b) // 2) & 255
                    continue
                c = int(prev[x - ch]) if x >= ch else 0
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                cur[x] = (cur[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        img[y] = cur
        prev = cur
    img = img.reshape(h, w, ch)
    ink = img[..., ch - 1] if ch in (2, 4) else img[..., :ch].max(axis=2)
    ys, xs = np.nonzero(ink > 128)
    return np.stack([xs, ys], 1).astype(np.float64)


def picture_turn(lap, path):
    import numpy as np

    def norm(p):
        p = p - p.mean(0)
        return p / np.sqrt((p ** 2).sum(1).mean())

    def chamfer(a, b):
        d = np.sqrt(((a[:, None, :] - b[None, :, :]) ** 2).sum(2))
        return float(d.min(1).mean() + d.min(0).mean()) / 2

    ink = png_pixels(np, path)
    if len(ink) < 50:
        raise ValueError(f'{path}: too few drawn pixels for a track picture')
    ink = norm(ink[np.random.default_rng(1).choice(len(ink), min(1500, len(ink)), replace=False)])
    pts = np.array(lap, np.float64)

    def score(degrees, mirror):
        return chamfer(norm(np.array([rotated(p, degrees, mirror) for p in pts])), ink)

    best = min((score(a, m), a, m) for m in (False, True) for a in range(0, 360, 2))
    _, a0, m0 = best
    best = min([best] + [(score(a0 + d / 4, m0), (a0 + d / 4) % 360, m0) for d in range(-8, 9) if d])
    return best


def fit(pts, size, margin):
    xs, ys = [q[0] for q in pts], [q[1] for q in pts]
    w, h = max(xs) - min(xs), max(ys) - min(ys)
    s = (size - 2 * margin) / max(w, h)
    ox = (size - w * s) / 2 - min(xs) * s
    oy = (size - h * s) / 2 - min(ys) * s
    return lambda q: (q[0] * s + ox, q[1] * s + oy)


def spread(pts, step):
    out = [pts[0]]
    for q in pts[1:]:
        if math.dist(q, out[-1]) >= step:
            out.append(q)
    return out


def distance_to(pts, ref):
    return sum(min(math.dist(p, r) for r in ref) for p in pts) / len(pts)


def view(svg):
    v = [float(x) for x in re.search(r'viewBox="([^"]+)"', svg).group(1).split()]
    return v[2]


def track_paths(svg):
    return re.findall(r'<path[^>]*\bid="track(?:-\d+)?"[^>]*>', svg)


def outline_paths(svg):
    group = re.search(r'<g id="track">(.*?)</g>', svg, re.S)
    if group and not track_paths(svg):
        return re.findall(r'<path[^>]*>', group.group(1))
    return track_paths(svg)


def margin_of(svg):
    size = view(svg)
    pts = [q for tag in outline_paths(svg) for q in path_points(re.search(r'\bd="([^"]+)"', tag).group(1))]
    xs, ys = [q[0] for q in pts], [q[1] for q in pts]
    return min(min(xs), size - max(xs), min(ys), size - max(ys)), pts


def base_turn(stock, ui, base_json):
    base = json.load(open(base_json))
    base_lap = [(n['m_pos'][0], n['m_pos'][1]) for n in base['m_trackNodes'][:base['m_trackNodesCount']]]
    medium = open(os.path.join(stock, f'minimap{ui}Medium.svg')).read()
    margin, ref = margin_of(medium)
    ref = spread(ref, 1.0)
    scores = []
    for k in range(8):
        q = [turned(p, k) for p in base_lap]
        f = fit(q, view(medium), margin)
        scores.append((distance_to([f(p) for p in q], ref), k))
    err, k = min(scores)
    print(f'{ui}: turn {k} (swap {bool(k & 4)}, mirror x {bool(k & 1)}, y {bool(k & 2)}), mean error {err:.2f} '
          f'of {view(medium):.0f}', flush=True)
    return k


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for name in ('stock', 'ui', 'base_json', 'line_json', 'out'):
        ap.add_argument(name)
    how = ap.add_mutually_exclusive_group()
    how.add_argument('--picture')
    how.add_argument('--angle', type=float)
    ap.add_argument('--mirror', action='store_true')
    args = ap.parse_args()
    if args.mirror and args.angle is None:
        ap.error('--mirror goes with --angle')
    stock, ui, out = args.stock, args.ui, args.out
    line = json.load(open(args.line_json))
    lap = [(q[0], q[1]) for q in line['lap']]
    if args.picture:
        err, degrees, mirror = picture_turn(lap, args.picture)
        print(f'{args.picture}: angle {degrees:g}{" mirrored" if mirror else ""}, mean error {err:.3f} of the '
              'picture\'s spread', flush=True)
        turn = functools.partial(rotated, degrees=degrees, mirror=mirror)
    elif args.angle is not None:
        turn = functools.partial(rotated, degrees=args.angle, mirror=args.mirror)
    else:
        turn = functools.partial(turned, k=base_turn(stock, ui, args.base_json))
    os.makedirs(out, exist_ok=True)
    port = [turn(p) for p in lap]
    mark = line.get('finish', line['start'])
    marked = turn((mark[0], mark[1]))
    for variant in VARIANTS:
        src = os.path.join(stock, f'minimap{ui}{variant}.svg')
        if not os.path.exists(src):
            continue
        svg = open(src).read()
        size = view(svg)
        vm, _ = margin_of(svg)
        f = fit(port, size, vm)
        d = 'M' + ' '.join(f'{x:.2f},{y:.2f}' for x, y in map(f, port)) + 'Z'
        if track_paths(svg):
            for tag in track_paths(svg):
                svg = svg.replace(tag, re.sub(r'\bd="[^"]+"', f'd="{d}"', tag))
        else:
            width = size * 0.024
            svg = re.sub(r'<g id="track">.*?</g>', f'<g id="track"><path fill="none" stroke="#fff" '
                         f'stroke-width="{width:.1f}" stroke-linejoin="round" d="{d}"/></g>', svg, flags=re.S)
        finish = re.search(r'<line[^>]*\bid="finish"[^>]*>', svg)
        if finish:
            tag = finish.group(0)
            x1, y1, x2, y2 = (float(re.search(rf'\b{a}="([^"]+)"', tag).group(1)) for a in ('x1', 'y1', 'x2', 'y2'))
            half = math.dist((x1, y1), (x2, y2)) / 2
            drawn = [f(p) for p in port]
            j = min(range(len(drawn)), key=lambda i: math.dist(drawn[i], f(marked)))
            (ax, ay), (bx, by) = drawn[j], drawn[(j + 1) % len(drawn)]
            n = math.hypot(bx - ax, by - ay) or 1.0
            nx, ny = -(by - ay) / n, (bx - ax) / n
            sx, sy = f(marked)
            moved = tag
            for a, v in (('x1', sx - nx * half), ('y1', sy - ny * half), ('x2', sx + nx * half), ('y2', sy + ny * half)):
                moved = re.sub(rf'\b{a}="[^"]+"', f'{a}="{v:.2f}"', moved)
            svg = svg.replace(tag, moved)
        dst = os.path.join(out, f'{variant.lower()}.svg')
        open(dst, 'w').write(svg)
        print(f'{dst}: {len(port)} points in {size:.0f}, margin {vm:.1f}', flush=True)


if __name__ == '__main__':
    main()
