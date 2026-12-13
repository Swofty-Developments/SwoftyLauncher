"""Picks F1 Manager's own asset for each stock F1 25 asset a track places, from port-export's substitutions.json.

    substitutes.py <substitutions.json> <catalog.json> <out dir> [--overrides <json>] [--rules <json>]

For each stock id it takes the kind's folders of the game (RULES, or --rules: [[regex on kind or id, [package
path prefixes], optional regex on the asset name], ...]), and among their static meshes (catalog.py's output) the one whose size is closest to the
stock asset's, axis by axis, as placed or turned 90 degrees about Z (a prefix not starting with /Game/ matches
anywhere in the path). The scale brings the sizes together (the geometric mean of the three ratios, held to 0.5-2). --overrides ({stock id: rule}) wins over the pick. Writes
<out>/substitutes.json (stock id -> {asset, yaw, scale, offset, kind, size, score}) for editor/import_track.py and
<out>/game-assets.json ([{path, class}]) for editor/placeholders.py, and prints what it could not place.
Both pivots are taken to be at the base centre; a rule's offset (cm, the game asset's axes) fixes one that isn't.
"""

import argparse
import json
import math
import os
import re

RULES = [
    (r'tree|palm|pine|conifer', ['/Game/SharedAssets/Foliage/Trees/', '/Game/SharedAssets/Foliage/Forest/']),
    (r'bush|hedge|shrub', ['/Game/SharedAssets/Foliage/Bushes/']),
    (r'plant|flower|grass', ['/Game/SharedAssets/Foliage/Plants/', '/Game/SharedAssets/Foliage/Flowers/',
                             '/Game/SharedAssets/Foliage/Grass/']),
    (r'tyre|tire', ['/Game/SharedAssets/Props/', '/Game/Environment/Props/'], r'Tyre|Tire'),
    (r'barrier|armco|guard_?rail|wall|safer|tecpro', ['/Game/SharedAssets/Props/FencingWalls/',
                                                      '/Game/Environment/Props/FencingWalls/']),
    (r'fence|catch|debris', ['/Game/SharedAssets/Props/FencingWalls/', '/Game/Environment/Props/FencingWalls/']),
    (r'sign|board|billboard|advert|sponsor|screen|banner|flag|gantry', [
        '/Game/SharedAssets/Props/SignsScreens/', '/Game/Environment/Props/SignsScreens/',
        '/Game/SharedAssets/Props/BannersFlags/']),
    (r'light|lamp|flood', ['/Game/SharedAssets/Props/LightingProps/', '/Game/Environment/Props/Lighting/']),
    (r'garage|(?<![a-z])pit', ['/Game/SharedAssets/Props/DressingProps/Pitgarage/', '/Game/Environment/Props/PitLanes/',
                               '/Game/Circuits/'], r'Garage|Pit'),
    (r'grand_?stand|(?<![a-z])stand|tribune|(?<![a-z])seat', ['/Game/Circuits/', '/Game/Environment/Architecture/'],
     r'Gran_?d?stand'),
    (r'build|house|tower|hospitality|paddock', ['/Game/Environment/Architecture/']),
    (r'(?<![a-z])(car|van|truck|crane)(?![a-z])|vehicle', ['/Game/SharedAssets/Vehicles/',
                                                          '/Game/Environment/Props/Vehicles/']),
    (r'kerb|curb', ['/Assets/Kerbs/']),
    (r'.', ['/Game/SharedAssets/Props/DressingProps/', '/Game/Environment/Props/Dressing/']),
]


def under(path, prefixes):
    return any(path.startswith(pre) if pre.startswith('/Game/') else pre in path for pre in prefixes)


def ue_size(size_m):
    """Stock size in glTF axes (m) to UE axes (cm): UE x = glTF z, UE y = glTF x, UE z = glTF y."""
    x, y, z = size_m
    return [abs(z) * 100.0, abs(x) * 100.0, abs(y) * 100.0]


def fit(want, have):
    logs = [math.log(max(w, 1.0) / max(h, 1.0)) for w, h in zip(want, have)]
    mean = sum(logs) / 3
    score = sum(abs(v - mean) for v in logs) + 0.25 * abs(mean)
    return score, math.exp(mean)


def best(want, candidates, lo=0.5, hi=2.0):
    inside = outside = None
    for path, info in candidates:
        have = info['size']
        for yaw, h in ((0.0, have), (90.0, [have[1], have[0], have[2]])):
            score, scale = fit(want, h)
            found = (score, path, yaw, scale)
            if lo <= scale <= hi:
                if inside is None or score < inside[0]:
                    inside = found
            elif outside is None or score < outside[0]:
                outside = found
    return inside or outside


def pick(placements, catalog, rules=RULES, overrides=None):
    overrides = overrides or {}
    meshes = [(p, v) for p, v in catalog.items() if v.get('class') == 'StaticMesh' and v.get('size')]
    by_rule = {}
    table = {}
    unplaced = {}
    seen = {}
    for p in placements:
        if p.get('kind') == 'texture':
            continue
        sid = p.get('stock') or p.get('kind')
        if sid and sid not in seen and p.get('size'):
            seen[sid] = p
    for sid, p in sorted(seen.items()):
        if sid in overrides:
            table[sid] = dict(overrides[sid])
            continue
        key = f'{p.get("kind", "")} {sid}'.lower()
        rule = next((r for r in rules if re.search(r[0], key)), None)
        if not rule:
            unplaced[sid] = 'no rule'
            continue
        prefixes, name_rx = rule[1], rule[2] if len(rule) > 2 else None
        k = (tuple(prefixes), name_rx)
        if k not in by_rule:
            by_rule[k] = [(path, v) for path, v in meshes if under(path, prefixes)
                          and (not name_rx or re.search(name_rx, path.rsplit('/', 1)[1]))]
        want = ue_size(p['size'])
        found = best(want, by_rule[k])
        if not found:
            unplaced[sid] = f'nothing under {", ".join(prefixes)}'
            continue
        score, path, yaw, scale = found
        if not 0.5 <= scale <= 2.0:
            unplaced[sid] = f'closest {path} needs scale {scale:.2f}'
            continue
        table[sid] = dict(asset=path, yaw=yaw, scale=round(scale, 4), offset=[0.0, 0.0, 0.0],
                          kind=p.get('kind'), size=catalog[path]['size'], score=round(score, 3))
    for sid, rule in overrides.items():
        table.setdefault(sid, dict(rule))
    return table, unplaced


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('substitutions')
    ap.add_argument('catalog')
    ap.add_argument('out')
    ap.add_argument('--overrides')
    ap.add_argument('--rules')
    a = ap.parse_args()
    with open(a.substitutions) as f:
        placements = json.load(f)
    if isinstance(placements, dict):
        placements = placements.get('placements', [])
    with open(a.catalog) as f:
        catalog = json.load(f)
    overrides = {}
    if a.overrides:
        with open(a.overrides) as f:
            overrides = json.load(f)
    rules = RULES
    if a.rules:
        with open(a.rules) as f:
            rules = [tuple(r) for r in json.load(f)]
    table, unplaced = pick(placements, catalog, rules, overrides)
    os.makedirs(a.out, exist_ok=True)
    with open(os.path.join(a.out, 'substitutes.json'), 'w') as f:
        json.dump(table, f, indent=1, sort_keys=True)
    assets = sorted({r['asset'] for r in table.values() if r.get('asset')})
    classes = {p: catalog.get(p, {}).get('class', 'StaticMesh') for p in assets}
    with open(os.path.join(a.out, 'game-assets.json'), 'w') as f:
        json.dump([{'path': p, 'class': classes[p]} for p in assets], f, indent=1)
    print(f'{len(table)} stock assets placed with {len(assets)} game assets; {len(unplaced)} not placed')
    for sid, why in sorted(unplaced.items()):
        print(f'  {sid}: {why}')


if __name__ == '__main__':
    main()
