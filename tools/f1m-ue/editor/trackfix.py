"""Fixes a port's level after import_track.py and lods_track.py, as a cook job's post:

    uelane <lane> cook <Name> <in/x/track.glb> --skip-import --post scripts/trackfix.py --name <Name> --glb in/x/track.glb
        --substitutions in/x/substitutions.json --rules in/catalog/substitute-rules.json --line in/x/line.json

- Garages: each substitute garage and garage board is moved so its box (the static mesh's bounds through the actor's
  transform; the actor's own bounds are empty in -nullrhi) stands where the stock asset's box did. A game asset's pivot
  is not the stock one's, which stood the garages out in front of their building. The stock shadow proxies, the team
  livery panels and the pit perches are left out: no game asset stands in for them cleanly.
- Materials: a colour map left out because it is stock and blank (walls and huts whose colour is a flat tint in F1 25)
  gets the game's texture the rules' `material_textures` ([[regex on the material name, game texture], ...]) name,
  referenced like every game asset.
- Sky view: the race view's top-down camera looks at a 1/400 miniature of the track at the game's FullScreenMap tile
  transform, which an own level lacks; the port's own surface meshes are placed there, centred on the lap and turned to
  Bahrain's lap axis, scaled to fit.
- Slot names: every mesh slot is rebuilt with its instance's neutral name, so no source path is cooked in a slot name
  or an imported slot name.
"""

import argparse
import json
import math
import os
import re
import sys
import traceback

import unreal

sys.path.insert(0, 'C:/f1m/tools')
import glb  # noqa: E402

ROOT = '/Game/SwoftyTracks'
WARNINGS = []
LEAVE_OUT = re.compile(r'shadow|collision|proxy', re.I)
LEAVE_OUT_KINDS = {'pit_perch', 'garage_livery'}
FIT_KINDS = {'garage', 'garage_board'}


def log(msg):
    unreal.log('f1m-ue: ' + msg)
    print('f1m-ue: ' + msg, flush=True)


def warn(msg):
    WARNINGS.append(msg)
    unreal.log_warning('f1m-ue: ' + msg)
    print('f1m-ue: warning: ' + msg, flush=True)


def placements_of(path):
    data = json.load(open(path))
    data = data.get('placements', data) if isinstance(data, dict) else data
    return [p for p in data if p.get('kind') != 'texture']


def stock_box(bounds, matrix):
    lo, hi = bounds['min'], bounds['max']
    m = matrix
    local = [[x, y, z] for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])]
    pts = [[sum(m[c * 4 + r] * q[c] for c in range(3)) + m[12 + r] for r in range(3)] for q in local]
    ue = [[sum(glb.K[r][k] * q[k] for k in range(3)) for r in range(3)] for q in pts]
    return [min(q[a] for q in ue) for a in range(3)], [max(q[a] for q in ue) for a in range(3)]


def garages(level_actors, placements, report):
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    moved, removed = {}, {}
    for actor in level_actors:
        label = actor.get_actor_label()
        m = re.fullmatch(r'Sub_(.+)_(\d+)', label)
        if not m:
            continue
        kind, k = m.group(1), int(m.group(2))
        if k >= len(placements) or placements[k].get('kind') != kind:
            continue
        p = placements[k]
        if kind in LEAVE_OUT_KINDS or LEAVE_OUT.search(p.get('stock') or ''):
            eas.destroy_actor(actor)
            removed[kind] = removed.get(kind, 0) + 1
            continue
        if kind in FIT_KINDS and p.get('bounds'):
            box = actor.static_mesh_component.static_mesh.get_bounds()
            tf = actor.get_actor_transform()
            cs = [tf.transform_location(unreal.Vector(box.origin.x + sx * box.box_extent.x, box.origin.y + sy * box.box_extent.y,
                                                      box.origin.z + sz * box.box_extent.z))
                  for sx in (-1, 1) for sy in (-1, 1) for sz in (-1, 1)]
            origin = unreal.Vector(sum(c.x for c in cs) / 8, sum(c.y for c in cs) / 8, 0)
            extent = unreal.Vector(0, 0, (max(c.z for c in cs) - min(c.z for c in cs)) / 2)
            origin.z = (max(c.z for c in cs) + min(c.z for c in cs)) / 2
            lo, hi = stock_box(p['bounds'], p['matrix'])
            dx = (lo[0] + hi[0]) / 2 - origin.x
            dy = (lo[1] + hi[1]) / 2 - origin.y
            dz = lo[2] - (origin.z - extent.z)
            loc = actor.get_actor_location()
            actor.set_actor_location(unreal.Vector(loc.x + dx, loc.y + dy, loc.z + dz), False, True)
            moved.setdefault(kind, []).append(math.hypot(dx, dy))
    for kind, n in sorted(removed.items()):
        log(f'{n} {kind} stand-ins left out')
    for kind, ds in sorted(moved.items()):
        log(f'{len(ds)} {kind} stand-ins fitted to the stock bounds (mean move {sum(ds) / len(ds):.0f} cm, largest {max(ds):.0f} cm)')
    report['garages'] = {k: len(v) for k, v in moved.items()}
    report['left_out'] = removed


SURFACE_WORDS = ('asphalt', 'kerb', 'grass', 'gravel', 'concrete', 'sand', 'road')
STOCK_TILE = dict(loc=(-8.0, -2.0, -4995.0), yaw=-107.6, scale=0.0025)
BAHRAIN = dict(angle=-79.215, major=118338.0, minor=80848.0)


def lap_stats(points):
    n = len(points)
    cx = sum(p[0] for p in points) / n
    cy = sum(p[1] for p in points) / n
    sxx = sum((p[0] - cx) ** 2 for p in points)
    syy = sum((p[1] - cy) ** 2 for p in points)
    sxy = sum((p[0] - cx) * (p[1] - cy) for p in points)
    a = 0.5 * math.atan2(2 * sxy, sxx - syy)
    u = [(p[0] - cx) * math.cos(a) + (p[1] - cy) * math.sin(a) for p in points]
    v = [-(p[0] - cx) * math.sin(a) + (p[1] - cy) * math.cos(a) for p in points]
    return cx, cy, math.degrees(a), max(u) - min(u), max(v) - min(v)


def sky_miniature(level_actors, line_path, report):
    """The race view's top-down sky camera looks at a 1/400 miniature of the track at the game's FullScreenMap tile
    transform; an own level has no such tile, so the camera saw only sky. The port's own surface meshes are placed
    there, centred and turned so the lap lies as Bahrain's does on the camera's view."""
    lap = json.load(open(line_path))['lap']
    cx, cy, angle, major, minor = lap_stats([(p[0], p[1]) for p in lap])
    turn = BAHRAIN['angle'] - angle
    turn = (turn + 90.0) % 180.0 - 90.0
    fit = min(BAHRAIN['major'] / major, BAHRAIN['minor'] / minor)
    k = STOCK_TILE['scale'] * fit
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    lib = unreal.MathLibrary
    def tf(loc=(0, 0, 0), yaw=0.0, scale=1.0):
        return unreal.Transform(unreal.Vector(*loc), unreal.Rotator(0.0, 0.0, yaw), unreal.Vector(scale, scale, scale))
    shift = tf((-cx, -cy, 0.0))
    turn_tf = tf(yaw=STOCK_TILE['yaw'] + turn)
    base = tf(loc=STOCK_TILE['loc'])
    made = 0
    for actor in level_actors:
        comp = getattr(actor, 'static_mesh_component', None)
        if comp is None or comp.static_mesh is None or actor.get_actor_label().startswith(('Sub_', 'Sky_')):
            continue
        mat = comp.get_material(0)
        if mat is None or not str(mat.get_name()).lower().startswith(('mi_asphalt', 'mi_kerb', 'mi_grass', 'mi_gravel', 'mi_concrete', 'mi_sand', 'mi_road')):
            continue
        t = lib.compose_transforms(actor.get_actor_transform(), shift)
        t = lib.compose_transforms(t, tf(scale=k))
        t = lib.compose_transforms(t, turn_tf)
        t = lib.compose_transforms(t, base)
        mini = eas.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
        c = mini.static_mesh_component
        c.set_static_mesh(comp.static_mesh)
        c.set_mobility(unreal.ComponentMobility.STATIC)
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        c.set_editor_property('cast_shadow', False)
        mini.set_actor_transform(t, False, True)
        mini.set_actor_label(f'Sky_{made}')
        made += 1
    log(f'sky miniature: {made} surface actors at scale {k:.5f}, turned {turn:.1f} degrees from the lap centre ({cx:.0f}, {cy:.0f})')
    report['sky'] = dict(actors=made, scale=k, turn=turn, centre=[cx, cy])


def neutral_slots(root, report):
    """A mesh's material slots carry the glTF material's name, a path of the source game, in both the slot name and
    the imported slot name (read-only from Python, and cooked). A StaticMaterial made new has no imported name, so each
    slot is rebuilt with the instance's neutral name (MI_<surface>_<hash>) and nothing else."""
    done = 0
    for path in unreal.EditorAssetLibrary.list_assets(f'{root}/Meshes', recursive=False):
        mesh = unreal.load_asset(path)
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        slots = mesh.get_editor_property('static_materials')
        fresh = []
        for k, slot in enumerate(slots):
            mi = slot.get_editor_property('material_interface')
            name = str(mi.get_name()) if mi else f'slot_{k}'
            fresh.append(unreal.StaticMaterial(material_interface=mi, material_slot_name=unreal.Name(name),
                                               uv_channel_data=slot.get_editor_property('uv_channel_data')))
        mesh.set_editor_property('static_materials', fresh)
        unreal.EditorAssetLibrary.save_loaded_asset(mesh)
        done += 1
    log(f'{done} meshes got neutral material slot names')
    report['neutral_slots'] = done


def pick(names, *wanted):
    low = {n.lower().replace('_', ''): n for n in names}
    for w in wanted:
        for k, n in low.items():
            if w in k:
                return n
    return None


def materials(doc, rules, root, report):
    lib = unreal.MaterialEditingLibrary
    given = {}
    have = {str(a).rsplit('/', 1)[-1].split('.')[0] for a in unreal.EditorAssetLibrary.list_assets(f'{root}/Materials')}
    log('materials in the level: ' + ', '.join(sorted(have)[:12]) + f' ({len(have)})')
    texs = doc['textures']
    imgs = doc['images']
    for m in doc.get('materials', []):
        ref = m.get('pbrMetallicRoughness', {}).get('baseColorTexture')
        if not ref:
            continue
        img = imgs[texs[ref['index']]['source']]
        if not (img.get('extras') or {}).get('stock'):
            continue
        name = m.get('name') or ''
        for rx, asset in rules:
            if re.search(rx, name, re.I):
                path = f'{root}/Materials/MI_{glb.neutral_material_name(name)}'
                mic = unreal.load_asset(path)
                tex = unreal.load_asset(asset)
                if mic is None or tex is None:
                    warn(f'{name}: {path if mic is None else asset} is not there')
                    break
                names = [str(n) for n in lib.get_texture_parameter_names(mic)]
                param = pick(names, 'basecolortexture', 'basecolormap', 'basecolor')
                if param is None:
                    warn(f'{path} has no base colour texture parameter ({names})')
                    break
                lib.set_material_instance_texture_parameter_value(mic, param, tex)
                lib.update_material_instance(mic)
                unreal.EditorAssetLibrary.save_loaded_asset(mic)
                given[path.rsplit('/', 1)[1]] = asset.rsplit('/', 1)[1]
                break
    log(f'{len(given)} materials got a game colour texture in place of their blank stock one')
    report['materials'] = given


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--name', default='Jerez')
    ap.add_argument('--glb', required=True)
    ap.add_argument('--substitutions', required=True)
    ap.add_argument('--rules', required=True)
    ap.add_argument('--line')
    ap.add_argument('--report')
    a = ap.parse_args()
    report = dict(warnings=WARNINGS)
    ok = True
    try:
        root = f'{ROOT}/{a.name}'
        level = f'{root}/Lvl_{a.name}'
        rules = json.load(open(a.rules)).get('material_textures', [])
        doc, _ = glb.read(a.glb)
        materials(doc, rules, root, report)
        les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
        if not les.load_level(level):
            raise RuntimeError(f'could not load {level}')
        eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        garages(list(eas.get_all_level_actors()), placements_of(a.substitutions), report)
        for old in [x for x in eas.get_all_level_actors() if x.get_actor_label().startswith('Sky_')]:
            eas.destroy_actor(old)
        if a.line:
            sky_miniature(list(eas.get_all_level_actors()), a.line, report)
        les.save_current_level()
        neutral_slots(root, report)
        unreal.EditorAssetLibrary.save_directory(root, only_if_is_dirty=True, recursive=True)
    except Exception as e:
        traceback.print_exc()
        report['error'] = str(e)
        ok = False
    if a.report:
        os.makedirs(os.path.dirname(os.path.abspath(a.report)), exist_ok=True)
        json.dump(report, open(a.report, 'w'), indent=1)
    log('done' if ok else 'FAILED: ' + report['error'])


main()
