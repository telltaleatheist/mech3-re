#!/usr/bin/env python3
"""edit_gamez.py and web/gamez-edit.js on the same made-up worlds: each operation must do what is wanted (the counts,
the numbers, the chain of free slots, shared things left alone, a refusal changing nothing), the two must give the very
same edited files and list of changes, and the gamez check (check_gamez.py and the page's) must stay quiet on every
result. Then each guarded step is switched off, in either file, and the cases must catch it.

    python3 tools/weapon-patch/test_gamez_edit.py [--no-breaks]
    python3 tools/weapon-patch/test_gamez_edit.py --stock DIR [--rezbd PROGRAM]
    python3 tools/weapon-patch/test_gamez_edit.py --worlds [GAME] [--extra FILE=WORLD ...]
    python3 tools/weapon-patch/test_gamez_edit.py --stock-turrets [GAME]
    python3 tools/weapon-patch/test_gamez_edit.py --again [GAME] [--no-breaks]

--stock: DIR holds <world>-gamez.zip (unzbd's output for c1, c2, c3, c4, c4b) and weapons.zrd.json; each operation is
run on each world by both twins and checked; with --rezbd each result is also written back by mech3ax's rezbd.
--worlds: each world's gamez.zbd under GAME/zbd (default: game/mw3-1.2 at the top of the repository; skipped when it
isn't there), unpacked by the page's wasm, must be named as that world by both twins with the same line; --extra adds
another gamez.zbd and the world it must be named as (FILE= for "not recognized").
--stock-turrets: c1's gamez.zbd under GAME/zbd (default as --worlds) gets the ready-made turrets (rbunk, lastower) from
both twins, which must agree; the result is checked, searched as the game does, and packed by the page's wasm.
--again: a file the page wrote is one it can read (BT-294): on each world under GAME/zbd, a new texture for the game's own
laser_red.flt, and own textures for each of its vehicles, twice over on one of them, packed by the page's wasm and read
back; both twins agree; and a file with a model no node uses, as the page wrote them before, is read too, only that
model's count changed. The breaks: the model copied always, and the reader's mending off.
Needs Python 3 and Node 18 or later. Without --stock or --worlds no game files: every world here is made up.
"""
import copy
import importlib.util
import json
import math
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
PY, JS = HERE / 'edit_gamez.py', HERE / 'web' / 'gamez-edit.js'
CHECK_JS = HERE / 'web' / 'gamez-check.js'
sys.path.insert(0, str(HERE))
import check_gamez  # noqa: E402

FILES = check_gamez.FILES


# ---- the made-up world ----

def node(name, cls, parents, children, model=-1, data=None):
    return {'name': name, 'model_index': model, 'parent_indices': parents, 'child_indices': children,
            'area_partition': None, 'virtual_partition': None, 'update_flags': 1, 'zone_id': -1,
            'data': cls if data is None else {cls: data}}


def poly(mat, n=3):
    return {'vertex_indices': list(range(n)), 'normal_indices': None,
            'vertex_colors': [{'r': 255.0, 'g': 255.0, 'b': 255.0}] * n,
            'materials': [{'material_index': mat, 'uv_coords': None}]}


def model(polys, verts=3, parents=1, lights=()):
    return {'model_type': 'Default', 'parent_count': parents, 'bbox_mid': {'x': 0.0, 'y': 0.0, 'z': 0.0},
            'bbox_diag': 1.0, 'vertices': [{'x': float(i), 'y': 0.0, 'z': -float(i)} for i in range(verts)],
            'normals': [], 'morphs': [], 'lights': list(lights), 'polygons': polys}


def world():
    """Seventeen nodes: world, window, camera, display, sun (0-4); laser_red.flt (5) with its beam (6); a free slot
    (7, next 17); hvy.flt (8) with g1 and g2 (9, 10) sharing model 1; mac_trc.flt (11) with its tracer (12, a point
    of light); ultra_trc.flt (13) with its "a" (14, a streak); plain.flt (15) with a colored child (16)."""
    models = [model([poly(0), poly(0)], parents=1),                       # 0 beam
              model([poly(0)], parents=2),                                # 1 g1 and g2
              model([], verts=0, parents=1, lights=[{'color': 1}]),       # 2 the tracer: a point of light
              model([poly(0), poly(0)], verts=5, parents=1),              # 3 the streak
              model([poly(1)], parents=1)]                                # 4 colored only
    return {
        'metadata': {'material_array_size': 10, 'model_array_size': 10, 'node_array_size': 30, 'node_last_free': 7},
        'textures': [{'name': 'rock.tif'}, {'name': 'sky.tif', 'mip_index': -1}],
        'materials': [{'Textured': {'texture_index': 0, 'soil': 'Default', 'cycle': None}},
                      {'Colored': {'color': {'r': 1.0, 'g': 1.0, 'b': 1.0}, 'alpha': 255}},
                      {'Textured': {'texture_index': 1, 'cycle': {'texture_indices': [0, 1], 'speed': 1.0}}}],
        'models': models,
        'nodes': [
            node('world1', 'World', [], [], data={'light_indices': [4], 'sound_indices': [], 'partitions': [[]]}),
            node('window1', 'Window', [], [], data={'origin_x': 0}),
            node('camera1', 'Camera', [], [], data={'world_index': 0, 'window_index': 1, 'focus_node_xy': -1,
                                                    'focus_node_xz': -1}),
            node('display', 'Display', [], [], data={'origin_x': 0}),
            node('sunlight', 'Light', [], [], data={'parent_indices': [0]}),
            node('laser_red.flt', 'Object3d', [], [6], data={'unk': 0.0}),
            node('beam', 'Object3d', [5], [], model=0, data={'unk': 0.0}),
            node('free1', 'Empty', [17], []),
            node('hvy.flt', 'Object3d', [], [9, 10], data={'unk': 0.0}),
            node('g1', 'Object3d', [8], [], model=1, data={'unk': 0.0}),
            node('g2', 'Object3d', [8], [], model=1, data={'unk': 0.0}),
            node('mac_trc.flt', 'Object3d', [], [12], data={'unk': 0.0}),
            node('tracer', 'Object3d', [11], [], model=2, data={'unk': 0.0}),
            node('ultra_trc.flt', 'Object3d', [], [14], data={'unk': 0.0}),
            node('a', 'Object3d', [13], [], model=3, data={'unk': 0.0}),
            node('plain.flt', 'Object3d', [], [16], data={'unk': 0.0}),
            node('dot', 'Object3d', [15], [], model=4, data={'unk': 0.0}),
        ],
    }


def weapons():
    def weapon(name, flyout):
        return [name, ['MASS', [1.0], 'FLYOUT', ['MODEL', [flyout], 'SOUND', ['snd']], 'IMPACT', ['HEAT', [1.0]]]]
    body = []
    for name, flyout in (('Laser_Large', 'laser_red.flt'), ('Laser_Small', 'laser_red.flt'), ('Gauss', 'hvy.flt'),
                         ('Ghost', 'nowhere.flt'), ('Plain', 'plain.flt')):
        body += weapon(name, flyout)
    return ['VERSION', [1], 'BALLISTICS', body]


def ambiguous():
    w = world()
    w['nodes'].append(node('beam', 'Object3d', [], [], model=0, data={'unk': 0.0}))
    w['nodes'][7]['parent_indices'] = [18]
    w['models'][0]['parent_count'] = 2
    return w


def cycling():
    w = world()
    w['models'].append(model([poly(2)], parents=1))
    w['nodes'].append(node('cyc', 'Object3d', [], [], model=5, data={'unk': 0.0}))
    w['nodes'][7]['parent_indices'] = [18]
    return w


def full_textures():
    w = world()
    w['textures'] += [{'name': f't{i}.tif'} for i in range(4095 - 2)]
    return w


def head_at_end():
    w = world()
    w['metadata']['node_last_free'] = 17  # the chain starts at the list's end, no free slot of its own
    w['nodes'][7]['parent_indices'] = [17]
    return w


def small_arrays():
    w = world()
    w['metadata'].update({'material_array_size': 4, 'model_array_size': 6, 'node_array_size': 18})
    return w


def no_mac():
    w = world()
    w['nodes'][11]['name'] = 'mac_other.flt'
    return w


def shared_tracer():
    w = world()
    w['nodes'][9]['model_index'] = 2
    return w


def building(names=('bunk01',), own=True):
    """world() and, from 17, each building: its node (a box 6 high), then healthy (model 5, a square 24 across at
    the ground and 20 at the top), target and centroid; the free slot points past them. own=False puts a part with a healthy of
    its own first under the first building."""
    w = world()
    w['models'].append(model([poly(0)], verts=0, parents=len(names)))
    w['models'][5]['vertices'] = [{'x': x * r, 'y': y, 'z': z * r} for y, r in ((0.0, 12.0), (6.0, 10.0))
                                  for x, z in ((1.0, 1.0), (1.0, -1.0), (-1.0, 1.0), (-1.0, -1.0))]
    for name in names:
        b = len(w['nodes'])
        kids = [b + 1, b + 2, b + 3]
        w['nodes'].append(node(name, 'Object3d', [], kids, data={'unk': 0.0}))
        w['nodes'][b]['node_bbox'] = {'a': {'x': -10.0, 'y': 0.0, 'z': -10.0}, 'b': {'x': 10.0, 'y': 6.0, 'z': 10.0}}
        w['nodes'].append(node('healthy', 'Object3d', [b], [], model=5, data={'unk': 0.0}))
        w['nodes'].append(node('target', 'Object3d', [b], [], data={'unk': 0.0}))
        w['nodes'].append(node('centroid', 'Object3d', [b], [], data={'unk': 0.0}))
    if not own:
        b = len(w['nodes'])
        w['nodes'].append(node('dbase', 'Object3d', [17], [b + 1], data={'unk': 0.0}))
        w['nodes'].append(node('healthy', 'Object3d', [b], [], data={'unk': 0.0}))
        w['nodes'][17]['child_indices'].insert(0, b)
    w['nodes'][7]['parent_indices'] = [len(w['nodes'])]
    return w


def two_buildings():
    return building(('bunk01', 'bunk02'))


def nested_healthy():
    return building(own=False)


def twice_named():
    return building(('bunk01', 'bunk01'))


def long_named():
    return building(('a_building_with_a_very_long_name_x',))


def made_before():
    w = building()
    w['nodes'].append(node('bunk01_t1', 'Object3d', [], [], data={'unk': 0.0}))
    w['nodes'][7]['parent_indices'] = [len(w['nodes'])]
    return w


def no_healthy():
    w = building()
    w['nodes'][18]['name'] = 'alive'
    return w


# lastower's shape as the page knows it (gamez-edit.js, ARMS), written out here: 16 polygons, then the arm's 40, none
# of whose points or normals the first 16 use.
ARM_BOX = [[-6.763635, 39.99394, -8.510903], [6.763635, 56.002514, 8.961225]]
TIP = [0.0, 56.0, -8.3]


def towers(count=2):
    """building() with lastower01 (17) and lastower02 (21), both showing model 5 made in the laser tower's shape."""
    w = building(tuple(f'lastower0{k + 1}' for k in range(count)))
    m = w['models'][5]
    corner = [{k: ARM_BOX[(i >> b) & 1][b] for b, k in enumerate('xyz')} for i in range(8)]
    m['vertices'] = [{'x': float(i % 3) - 1.0, 'y': float(i), 'z': float(i % 2)} for i in range(22)] + corner + \
        [{'x': 0.1 * i, 'y': 45.0 + 0.1 * i, 'z': -0.2 * i} for i in range(30)]
    m['normals'] = [{'x': 0.0, 'y': 1.0, 'z': 0.0} for _ in range(22)] + \
        [{'x': 0.0, 'y': 0.0, 'z': 1.0} for _ in range(45)]
    m['polygons'] = []
    for i in range(56):
        low, nv, nn = (0, 22, 22) if i < 16 else (22, 38, 45)
        q, k = poly(0), i if i < 16 else i - 16
        q['vertex_indices'] = [low + (3 * k + j) % nv for j in range(3)]
        q['normal_indices'] = [low + (3 * k + j) % nn for j in range(3)]
        m['polygons'].append(q)
    for i, n in enumerate(w['nodes'][17:], 17):
        n['flags'] = {'active': True, 'bbox_node': n['name'] == 'healthy', 'bbox_model': n['name'] == 'healthy',
                      'bbox_child': False}
        n['data']['Object3d'] = {'unk': 0.0, 'transform': 'Initial', 'signs': 128}
    return w


def still(change=None, marker=None, firepoints=1):
    """towers() already made turrets, their arms still; then `change` (what a modder did to them since)."""
    def build():
        w = towers()
        load_python(PY).make_turrets(w, 'lastower', 'circle', None, None, None, None, firepoints, TIP, marker)
        if change:
            change(w)
        return w
    return build


def place_x(node, by):
    node['data']['Object3d']['transform']['RotateTranslateScale']['translate']['x'] += by


def no_box(w):  # as an earlier version of the page made them
    for i in (25, 30):
        w['nodes'][i]['flags'].update(bbox_node=False, bbox_model=False)


def other_shape(w):
    w['models'][5]['vertices'][25]['y'] += 1.0


def shared_normal(w):
    w['models'][5]['polygons'][20]['normal_indices'][0] = 3


SLITS = [{'yaw': 180, 'arc': 30, 'height': 3.0, 'out': 10.5}, {'yaw': -90, 'arc': 45, 'height': 3.0, 'out': 10.5}]


# What both towers' arms give: two models each (the second tower's keeps the stock one's number), no node but the guns',
# healthy last, marker and centroid in meters up.
ARMED = {'nodes': 35, 'models': 9, 'chain': 35, 'parent_count': {'5': 1, '6': 1, '7': 1, '8': 1},
         'own_parts': [17, 21], 'last_child': {'17': 18, '21': 22},
         'arms': {'17': [54.406, 52.004], '21': [54.406, 52.004]}}


def texts(w):
    return {name + '.json': json.dumps(w[name], indent=2) + '\n' for name in ('metadata', 'textures', 'materials',
                                                                              'models', 'nodes')}


# ---- the cases: (name, world builder, call as [operation, args...], what to expect) ----
# expect: 'refuse' with a text that must be in the refusal, or a dict of checks run on the result (see check_case)

def cases():
    return [
        ('texture on a node with a model', world, ['own_texture', 'beam', 'beam_new'],
         {'textures': 3, 'materials': 4, 'models': 5, 'node_model': {'6': 0}, 'parent_count': {'0': 1}, 'own': [0],
          'chain': 17}),
        ('texture on a weapon root with no model finds its child', world, ['own_texture', 'laser_red.flt', 'beam_new'],
         {'textures': 3, 'materials': 4, 'models': 5, 'node_model': {'6': 0}, 'own': [0]}),
        ('texture: two nodes show a model, none chosen', world, ['own_texture', 'hvy.flt', 'g_new'],
         'refuse: choose which'),
        ('texture: both nodes of a model picked, no copy needed', world, ['own_texture', 'hvy.flt', 'g_new', [9, 10]],
         {'textures': 3, 'materials': 4, 'models': 5, 'node_model': {'9': 1, '10': 1}, 'parent_count': {'1': 2},
          'own': [1]}),
        ('texture: one of two picked', world, ['own_texture', 'hvy.flt', 'g_new', [10]],
         {'models': 6, 'node_model': {'9': 1, '10': 5}, 'parent_count': {'1': 1, '5': 1}}),
        ('texture: a node that is not under the root', world, ['own_texture', 'hvy.flt', 'g_new', [6]],
         'refuse: aren\'t among'),
        ('texture: the name exists', world, ['own_texture', 'beam', 'ROCK.tif'], 'refuse: already has a texture'),
        ('texture: name too long', world, ['own_texture', 'beam', 'a_very_long_texture_name.tif'], 'refuse: too long'),
        ('texture: name with an accent', world, ['own_texture', 'beam', 'bé.tif'], 'refuse: plain ASCII'),
        ('texture: a plain colored model', world, ['own_texture', 'dot', 'dot_new'], 'refuse: no textured material'),
        ('texture: no model under the root', world, ['own_texture', 'mac_trc.flt', 'x_new'], 'refuse: shows a model'),
        ('texture: unknown node', world, ['own_texture', 'nope', 'x_new'], 'refuse: no node named'),
        ('texture: two nodes with the name', ambiguous, ['own_texture', 'beam', 'x_new'], 'refuse: Give the number'),
        ('texture: the second of two by number', ambiguous, ['own_texture', 17, 'x_new'],
         {'node_model': {'17': 5}, 'parent_count': {'0': 1, '5': 1}}),
        ('texture: raises the sizes it reaches', small_arrays, ['own_texture', 'hvy.flt', 'beam_new', [10]],
         {'sizes': {'material_array_size': 5, 'model_array_size': 7}}),
        ('copy a weapon node', world, ['copy_node', 'laser_red.flt', 'railgun.flt'],
         {'nodes': 19, 'parent_count': {'0': 2}, 'chain': 19, 'copied': {'17': 'railgun.flt', '18': 'beam'},
          'copy_links': {'17': [[], [18]], '18': [[17], []]}}),
        ('copy a node that has a parent: the copy has none', world, ['copy_node', 'g1', 'g1b'],
         {'nodes': 18, 'copy_links': {'17': [[], []]}, 'parent_count': {'1': 3}}),
        ('texture: a material that cycles', cycling, ['own_texture', 'cyc', 'x_new'], 'refuse: cycles through'),
        ('texture: the world has the most textures', full_textures, ['own_texture', 'beam', 'x_new'],
         'refuse: at most'),
        ('copy: the chain starts at the list end', head_at_end, ['copy_node', 'laser_red.flt', 'railgun.flt'],
         {'nodes': 19, 'head': 19}),
        ('copy: raises node_array_size', small_arrays, ['copy_node', 'hvy.flt', 'twin.flt'],
         {'sizes': {'node_array_size': 21}}),
        ('copy: the name exists', world, ['copy_node', 'laser_red.flt', 'hvy.flt'], 'refuse: already exists'),
        ('copy: the name is too long', world, ['copy_node', 'laser_red.flt', 'x' * 36], 'refuse: use a shorter'),
        ('copy: a world node', world, ['copy_node', 'world1', 'w2'], 'refuse: can\'t copy'),
        ('copy: a name with a space', world, ['copy_node', 'laser_red.flt', 'a b'], 'refuse: spaces'),
        ('copy: ambiguous source', ambiguous, ['copy_node', 'beam', 'b2'], 'refuse: Give the number'),
        ('bullets', world, ['biggerMgBullets'],
         {'models': 5, 'streak': 2, 'parent_count': {'2': 1}}),
        ('bullets: no mac_trc.flt', no_mac, ['biggerMgBullets'], 'refuse: no machine-gun tracer'),
        ('bullets: the tracer model is shared', shared_tracer, ['biggerMgBullets'], 'refuse: used by 2 nodes'),
        ('weapon look', world, ['weaponLook', 'Laser_Large'],
         {'nodes': 19, 'textures': 3, 'materials': 4, 'models': 6, 'node_model': {'18': 5}, 'parent_count': {'0': 1},
          'chain': 19, 'copied': {'17': 'laser_large.flt'}, 'last_change_file': 'weapons.json'}),
        ('weapon look, names given', world, ['weaponLook', 'Laser_Small', 'ls.flt', 'ls_tex'],
         {'nodes': 19, 'copied': {'17': 'ls.flt'}, 'new_texture': 'ls_tex.tif'}),
        ('weapon look: two models, none chosen', world, ['weaponLook', 'Gauss'], 'refuse: choose which'),
        ('weapon look: two models, one chosen', world, ['weaponLook', 'Gauss', None, None, [9]],
         {'nodes': 20, 'models': 6, 'node_model': {'18': 5, '19': 1}, 'parent_count': {'1': 3, '5': 1}}),
        ('weapon look: no such weapon', world, ['weaponLook', 'Nothing'], 'refuse: no weapon'),
        ('weapon look: the flyout node is missing', world, ['weaponLook', 'Ghost'], 'refuse: no flyout named'),
        ('weapon look: a plain colored model', world, ['weaponLook', 'Plain'], 'refuse: no textured material'),
        ('turret: two slits', building, ['turret', 'bunk01', 'slits', SLITS],
         {'nodes': 31, 'chain': 31, 'last_child': {'17': 26}, 'own_parts': [17],
          'guns': {'21': ['bunk01_t1', [0.0, 3.0, 10.5], [0.0, 0.0, -0.3]],
                   '26': ['bunk01_t2', [10.5, 3.0, 0.0], [0.0, 0.0, -0.3]]},
          'marks': {'21': [3.0, 3.0], '26': [3.0, 3.0]},
          'entries': 'bunk01_t2 (PARTS (turret gun firepoint) WEAPON (NAME (MGUN) FIRE_RATE (0.1) FIRE_LIMITS (1 3)) '
                     'LIMITS (YAW (-135 -45)) DEACTIVATE (bunk01 healthy))'}),
        ('turret: a full circle reaches past the wall', building, ['turret', 17, 'circle'],
         {'nodes': 26, 'chain': 26, 'last_child': {'17': 21}, 'own_parts': [17],
          'guns': {'21': ['bunk01_t1', [0.0, 6.0, 0.0], [0.0, 0.0, -14.642135623730951]]},
          'marks': {'21': [11.2, 10.0]},
          'entries': 'bunk01_t1 (PARTS (turret gun firepoint) WEAPON (NAME (MGUN) FIRE_RATE (0.1) FIRE_LIMITS (1 3)) '
                     'DEACTIVATE (bunk01 healthy))'}),
        ('turret: a full circle at a place given', building, ['turret', 'bunk01', 'circle', None, None, None, None, 1,
                                                              [1.0, 7.0, -2.0]],
         {'nodes': 26, 'guns': {'21': ['bunk01_t1', [1.0, 7.0, -2.0], [0.0, 0.0, -0.3]]},
          'marks': {'21': [7.5, 7.385]}}),
        ('turret: slits with the marker higher', building,
         ['turret', 'bunk01', 'slits', SLITS, None, None, None, 1, None, 6.0],
         {'marks': {'21': [6.0, 5.308], '26': [6.0, 5.308]}, 'said': 'is 6 m up'}),
        ('turret: a middle gun with its marker given', building,
         ['turret', 'bunk01', 'circle', None, None, None, None, 1, None, 8.0], {'marks': {'21': [8.0, 7.538]}}),
        ('turret: the marker at the gun on a middle gun', building,
         ['turret', 'bunk01', 'circle', None, None, None, None, 1, None, 6.0], {'marks': {'21': [6.0, 6.0]}}),
        ('turret: the marker below the gun', building,
         ['turret', 'bunk01', 'slits', SLITS, None, None, None, 1, None, 2.9], 'refuse: can\'t go below its gun'),
        ('turret: two firepoints', building, ['turret', 'bunk01', 'circle', None, None, None, None, 2],
         {'nodes': 27, 'chain': 27, 'own_parts': [17]}),
        ('turret: the start of the names does every building', two_buildings,
         ['turret', 'bunk', 'slits', SLITS], {'nodes': 45, 'chain': 45, 'last_child': {'17': 30, '21': 40},
                                               'own_parts': [17, 21]}),
        ('turret: a building with no healthy part', no_healthy, ['turret', 'bunk01', 'circle'],
         'refuse: no part named "healthy"'),
        ('turret: another healthy is found first', nested_healthy, ['turret', 'bunk01', 'circle'],
         'refuse: found under bunk01 before its own'),
        ('turret: two buildings with the name', twice_named, ['turret', 21, 'circle'],
         'refuse: More than one node is named'),
        ('turret: the guns\' names would be too long', long_named, ['turret', 17, 'circle'], 'refuse: too long'),
        ('turret: guns made before', made_before, ['turret', 'bunk01', 'circle'], 'refuse: already has guns'),
        ('turret: not a building', building, ['turret', 'sunlight', 'circle'], 'refuse: only a building'),
        ('turret: no such building', building, ['turret', 'shed', 'circle'], 'refuse: none named "shed" and a number'),
        ('turret: slits without any', building, ['turret', 'bunk01', 'slits', []], 'refuse: at least one slit'),
        ('turret: too many guns', building, ['turret', 'bunk01', 'slits', SLITS * 5], 'refuse: 9 at most'),
        ('turret: a laser tower, its arm turning', towers,
         ['turret', 'lastower', 'circle', None, None, None, None, 1, TIP, None, True], ARMED),
        ('turret: the same with its marker raised', towers,
         ['turret', 'lastower', 'circle', None, None, None, None, 1, TIP, 60.5, True],
         dict(ARMED, arms={'17': [60.5, 56.692], '21': [60.5, 56.692]})),
        ('turret: an arm on a building that has none', building, ['turret', 'bunk01', 'circle', None, None, None,
            None, 1,
                                                                  TIP, None, True], 'refuse: can only turn the arm of'),
        ('turret: an arm with the gun elsewhere', towers,
         ['turret', 'lastower', 'circle', None, None, None, None, 1, [0.0, 50.0, 0.0], None, True],
         'refuse: only turn with a gun at its tip'),
        ('turret: a tower that has a gun already', still(), ['turret', 'lastower', 'circle'],
         'refuse: pick "Make a laser tower\'s arm turn" instead'),
        ('arm: towers made turrets before', still(), ['arm', 'lastower'], ARMED),
        ('arm: by an earlier version, without boxes', still(no_box), ['arm', 'lastower'], ARMED),
        ('arm: one of the two', still(), ['arm', 'lastower02'],
         {'models': 8, 'parent_count': {'5': 1, '6': 1, '7': 1}, 'arms': {'21': [54.406, 52.004]}}),
        ('arm: the modder\'s raised marker is kept', still(marker=62.0), ['arm', 'lastower'],
         dict(ARMED, arms={'17': [62.0, 57.846], '21': [62.0, 57.846]}, said='now 62 m up')),
        ('arm: two firepoints', still(firepoints=2), ['arm', 'lastower01'], {'models': 8, 'arms': {'17': [54.406,
            52.004]}}),
        ('arm: done twice', still(lambda w: load_python(PY).turn_arms(w, 'lastower01')), ['arm', 'lastower01'],
         'refuse: arm already turns with its gun'),
        ('arm: no gun yet', towers, ['arm', 'lastower01'], 'refuse: has no gun from this page yet'),
        ('arm: not a laser tower', building, ['arm', 'bunk01'], 'refuse: can only turn the arm of'),
        ('arm: the second tower\'s gun moved: neither is changed', still(lambda w: place_x(w['nodes'][30], 1.0)),
         ['arm', 'lastower'], 'refuse: lastower02\'s gun isn\'t at the tip of the arm'),
        ('arm: the firepoint moved', still(lambda w: place_x(w['nodes'][29], 0.5)), ['arm', 'lastower01'],
         'refuse: firepoint isn\'t where the page puts it'),
        ('arm: the gun renamed', still(lambda w: w['nodes'][28].update(name='barrel')), ['arm', 'lastower01'],
         'refuse: isn\'t built the way the page builds it'),
        ('arm: the tower\'s model changed', still(other_shape), ['arm', 'lastower01'], 'refuse: isn\'t the game\'s '
            'own shape'),
        ('arm: the arm shares a normal with the rest', still(shared_normal), ['arm', 'lastower01'],
         'refuse: isn\'t the game\'s own shape'),
        ('turret: three firepoints', building, ['turret', 'bunk01', 'circle', None, None, None, None, 3],
         'refuse: one or two firepoints'),
    ]


# ---- running both ----

def load_python(path):
    spec = importlib.util.spec_from_file_location('edit_gamez_under_test', path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def call_py(m, world_, weapons_, op):
    """The twin's call by the name both sides share; (kind, payload)."""
    args = list(op[1:])
    try:
        if op[0] == 'own_texture':
            r = m.own_texture(world_, *args)
        elif op[0] == 'copy_node':
            r = m.copy_node(world_, *args)
        elif op[0] == 'biggerMgBullets':
            r = m.bigger_mg_bullets(world_)
        elif op[0] == 'turret':
            r = m.make_turrets(world_, *args)
            r['entries'] = m.turrets_text([m.turret_entry(t, 'MGUN', 0.1, [1.0, 3.0]) for t in r['turrets']])
        elif op[0] == 'arm':
            r = m.turn_arms(world_, *args)
        else:
            r = m.weapon_look(world_, weapons_, *args)
    except m.EditError as e:
        return 'refused', {'what': e.what, 'choices': e.choices}
    except Exception as e:  # a break can make the code after a guard fail: a failing case, not a stopped run
        return 'crashed', {'what': f'crashed: {e!r}', 'choices': None}
    r.pop('map', None)
    return 'ok', r


def run_py(path, all_cases):
    m = load_python(path)
    out = []
    for name, build, op, expect in all_cases:
        w = build()
        before = copy.deepcopy(w)
        kind, got = call_py(m, w, weapons(), op)
        if kind == 'ok':
            got['world'] = m.world_line(m.recognize(before))
            files = m.world_to_files(w)
            m.locate(got, files)
            got = {'report': got, 'world': w, 'text': m.report_text(got), 'check': check_py(files),
                   'negzeros': sum(t.count('-0.0') for t in files.values())}
        else:
            got = {'refused': got, 'unchanged': w == before and kind == 'refused'}
        out.append(json.loads(json.dumps({'kind': kind, 'got': got})))
    return out


def check_py(files):
    problems, _ = check_gamez.check(files)
    return [[p['code'], p['severity'], p['text']] for p in problems if p['severity'] != 'note']


NODE_RUN = r'''
const E = require(process.argv[1]), C = require(process.argv[2]);
const cases = JSON.parse(require('fs').readFileSync(0, 'utf8'));
const out = cases.map((c) => {
  const w = c.world, before = JSON.stringify(w);
  const a = c.op.slice(1);
  try {
    let r;
    if (c.op[0] === 'own_texture') r = E.ownTexture(w, ...a);
    else if (c.op[0] === 'copy_node') r = E.copyNode(w, ...a);
    else if (c.op[0] === 'biggerMgBullets') r = E.biggerMgBullets(w);
    else if (c.op[0] === 'turret') {
      r = E.makeTurrets(w, ...a);
      r.entries = E.turretsText(r.turrets.map((t) => E.turretEntry(t, 'MGUN', 0.1, [1, 3], null)));
    }
    else if (c.op[0] === 'arm') r = E.turnArms(w, ...a);
    else r = E.weaponLook(w, c.weapons, ...a);
    delete r.map;
    r.world = E.worldLine(E.recognize(JSON.parse(before)));
    const files = E.worldToFiles(w);
    E.locate(r, files);
    const problems = C.check(files).problems.filter((p) => p.severity !== 'note').map((p) => [p.code, p.severity, p.text]);
    const negzeros = Object.values(files).reduce((n, t) => n + t.split('-0.0').length - 1, 0);
    return { kind: 'ok', got: { report: r, world: w, text: E.reportText(r), check: problems, negzeros } };
  } catch (e) {
    if (!(e instanceof E.EditError)) {
      return { kind: 'crashed', got: { refused: { what: 'crashed: ' + e, choices: null }, unchanged: false } };
    }
    return { kind: 'refused', got: { refused: { what: e.what, choices: e.choices }, unchanged: JSON.stringify(w) === before } };
  }
});
process.stdout.write(JSON.stringify(out));
'''


def run_js(path, all_cases):
    payload = [{'world': build(), 'weapons': weapons(), 'op': op} for _, build, op, _ in all_cases]
    r = subprocess.run(['node', '-e', NODE_RUN, str(path), str(CHECK_JS)], input=json.dumps(payload),
                       capture_output=True, text=True, timeout=300)
    if r.returncode:
        raise RuntimeError(f'node failed: {r.stderr.strip()[:400]}')
    return json.loads(r.stdout)


def marks(node):
    """Where the game puts a turret node's target marker and centroid, above the building's ground, and the box's
    width. Only a box with bbox_model (and model_bbox) stays: the game's box update (0x4ecc00) drops any other as the
    markers are made, and then it is 8 high and 4 wide (0x4a6b08)."""
    y = node['data']['Object3d']['transform']['RotateTranslateScale']['translate']['y']
    tall, wide = 8.0, 4.0
    if node['flags']['bbox_model']:
        b = node['model_bbox']
        tall, wide = b['b']['y'] - b['a']['y'], b['b']['x'] - b['a']['x']
    return y + 0.65 * tall, y + 0.5 * tall, wide, tall


def judge_marks(name, nodes, i, want):
    marker, centroid, wide, tall = marks(nodes[i])
    bad = []
    if abs(marker - want[0]) > 0.002 or abs(centroid - want[1]) > 0.002:
        bad.append(f'{name}: {nodes[i]["name"]}\'s marker and centroid are {marker:.3f} and {centroid:.3f} m up, wanted '
                   f'{want[0]} and {want[1]}')
    # The AiTarget's height (+0x68): the box's larger side x 1.15, 9.2 as without a box.
    if nodes[i]['flags']['bbox_model'] and max(tall, wide) != 8.0:
        bad.append(f'{name}: {nodes[i]["name"]}\'s box is {wide} wide and {tall} high: the AiTarget\'s height changes')
    if nodes[i]['flags']['bbox_model'] and (not nodes[i]['flags']['bbox_node'] or
                                            nodes[i]['node_bbox'] != nodes[i]['model_bbox']):
        bad.append(f'{name}: {nodes[i]["name"]} has no node box like its model box')
    return bad


def judge_arm(name, w, t, want, stock):
    """A tower whose arm turns with its gun: the parts under one another, the two models together the stock one (the
    arm, turned up 45 degrees at its pivot, on the stock points), the firepoint 0.3 m past the tip along the barrel, and
    the marker and centroid the game makes from the turret's box: its children's, and its own model box when it has
    one (0x4ecc00), 0.65 and 0.5 of the height (0x4a6b08)."""
    n, bad = w['nodes'], []
    h = next(c for c in n[t]['child_indices'] if n[c]['name'] == 'healthy')
    chain = [h]
    for nm in (n[t]['name'] + '_t1', 'healthy', 'turret', 'gun'):
        kids = n[chain[-1]]['child_indices']
        if [n[c]['name'] for c in kids] != [nm] or n[kids[0]]['parent_indices'] != [chain[-1]]:
            return [f'{name}: under {n[chain[-1]]["name"]} are {[n[c]["name"] for c in kids]}, wanted {nm}']
        chain.append(kids[0])
    k, inner, turret, gun = chain[1:]
    if n[t]['child_indices'][-1] != h or not n[h].get('child_array_ptr'):
        bad.append(f'{name}: healthy isn\'t the last part, or has no child list')
    if any(n[i]['model_index'] != -1 for i in (k, inner, turret)) or n[gun]['model_index'] == n[h]['model_index']:
        bad.append(f'{name}: the arm isn\'t the gun\'s model alone')
    base, arm = w['models'][n[h]['model_index']], w['models'][n[gun]['model_index']]

    def moves(i):
        x = n[i]['data']['Object3d']['transform']
        if x == 'Initial':
            return [0.0, 0.0, 0.0], 0.0
        x = x['RotateTranslateScale']
        return [x['translate'][c] for c in 'xyz'], x['rotate']['x']
    pivot, _ = moves(k)

    def out(v):  # from the gun's frame to the tower's, as the stock tower stands
        _, a = moves(gun)
        return [v[0] + pivot[0], v[1] * math.cos(a) - v[2] * math.sin(a) + pivot[1],
                v[1] * math.sin(a) + v[2] * math.cos(a) + pivot[2]]
    for what, part, polys, turned in (('the tower without its arm', base, stock['polygons'][:16], False),
                                      ('the arm', arm, stock['polygons'][16:], True)):
        if len(part['polygons']) != len(polys):
            bad.append(f'{name}: {what} has {len(part["polygons"])} polygons, wanted {len(polys)}')
            continue
        worst = 0.0
        for q, o in zip(part['polygons'], polys):
            if [q['materials'], q['vertex_colors'], len(q['vertex_indices'])] != \
                    [o['materials'], o['vertex_colors'], len(o['vertex_indices'])]:
                bad.append(f'{name}: a polygon of {what} changed')
            for a, b in zip(q['vertex_indices'], o['vertex_indices']):
                v = [part['vertices'][a][c] for c in 'xyz']
                worst = max(worst, *(abs(x - stock['vertices'][b][c]) for x, c in zip(out(v) if turned else v, 'xyz')))
            for a, b in zip(q['normal_indices'] or [], o['normal_indices'] or []):
                v = [part['normals'][a][c] for c in 'xyz']
                v = [x - y for x, y in zip(out(v), pivot)] if turned else v
                worst = max(worst, *(abs(x - stock['normals'][b][c]) for x, c in zip(v, 'xyz')))
        if worst > 0.0001:
            bad.append(f'{name}: {what} is up to {worst:.4f} off the stock tower at rest')
    fire = [out(moves(c)[0]) for c in n[gun]['child_indices']]
    tip = [0.0, 56.0 + 0.3 * math.sqrt(0.5), -8.3 - 0.3 * math.sqrt(0.5)]
    mid = [sum(f[c] for f in fire) / len(fire) for c in range(3)]
    if any(abs(a - b) > 0.002 for a, b in zip(mid, tip)):
        bad.append(f'{name}: the shots leave from {mid}, wanted {tip}')
    lo, hi = n[inner]['node_bbox']['a']['y'], n[inner]['node_bbox']['b']['y']
    if n[k]['flags']['bbox_model']:
        lo, hi = min(lo, n[k]['model_bbox']['a']['y']), max(hi, n[k]['model_bbox']['b']['y'])
    got = [pivot[1] + 0.65 * (hi - lo), pivot[1] + 0.5 * (hi - lo)]
    if any(abs(a - b) > 0.002 for a, b in zip(got, want)):
        bad.append(f'{name}: the marker and centroid are {got}, wanted {want}')
    top = [[n[gun]['model_bbox'][e][c] for c in 'xyz'] for e in 'ab']
    if any(not top[0][i] - 0.001 <= v[c] <= top[1][i] + 0.001 for v in arm['vertices'] for i, c in enumerate('xyz')):
        bad.append(f'{name}: the gun\'s box doesn\'t hold the arm')
    if n[h]['child_bbox'] != {e: dict(zip('xyz', b)) for e, b in zip('ab', ARM_BOX)}:
        bad.append(f'{name}: healthy\'s box for its children isn\'t the raised arm\'s')
    return bad


def judge_case(name, expect, got):
    """What is wrong with one result, as a list."""
    bad = []
    kind, g = got['kind'], got['got']
    if kind == 'crashed':
        return [f'{name}: {g["refused"]["what"]}']
    if isinstance(expect, str):
        want = expect.split(': ', 1)[1]
        if kind != 'refused':
            return [f'{name}: wanted a refusal ("{want}"), got an edit']
        if want not in g['refused']['what']:
            bad.append(f'{name}: the refusal says "{g["refused"]["what"]}", wanted "{want}"')
        if not g['unchanged']:
            bad.append(f'{name}: a refusal changed the world')
        return bad
    if kind != 'ok':
        return [f'{name}: refused: {g["refused"]["what"]}']
    w = g['world']
    if g['text'].split('\n')[2:4] != ["World not recognized: this gamez matches none of the game's worlds (c1, c2, c3, "
                                       "c4, c4b, t1). Put the result back in the folder you took it from.", '']:
        bad.append(f'{name}: the list doesn\'t start with the world line: {g["text"].splitlines()[:4]}')
    if g['check']:
        bad.append(f'{name}: the gamez check isn\'t quiet on the result: {g["check"][:2]}')
    n = w['nodes']
    if not g['negzeros']:
        bad.append(f'{name}: no -0.0 in the written files (the sign of a negative zero is a bit of the .zbd)')
    for key, k in (('textures', 'textures'), ('materials', 'materials'), ('models', 'models'), ('nodes', 'nodes')):
        if key in expect and len(w[k]) != expect[key]:
            bad.append(f'{name}: {k} has {len(w[k])}, wanted {expect[key]}')
    for i, m in expect.get('node_model', {}).items():
        if n[int(i)]['model_index'] != m:
            bad.append(f'{name}: node {i} has model {n[int(i)]["model_index"]}, wanted {m}')
    for i, c in expect.get('parent_count', {}).items():
        if w['models'][int(i)]['parent_count'] != c:
            bad.append(f'{name}: model {i} parent_count {w["models"][int(i)]["parent_count"]}, wanted {c}')
    if 'chain' in expect and n[7]['parent_indices'] != [expect['chain']]:
        bad.append(f'{name}: free slot 7 points to {n[7]["parent_indices"]}, wanted [{expect["chain"]}]')
    if 'head' in expect and w['metadata']['node_last_free'] != expect['head']:
        bad.append(f'{name}: node_last_free is {w["metadata"]["node_last_free"]}, wanted {expect["head"]}')
    for k, v in expect.get('sizes', {}).items():
        if w['metadata'][k] != v:
            bad.append(f'{name}: {k} is {w["metadata"][k]}, wanted {v}')
    for i, nm in expect.get('copied', {}).items():
        if n[int(i)]['name'] != nm:
            bad.append(f'{name}: node {i} is named {n[int(i)]["name"]}, wanted {nm}')
    for i, (parents, kids) in expect.get('copy_links', {}).items():
        if [n[int(i)]['parent_indices'], n[int(i)]['child_indices']] != [parents, kids]:
            bad.append(f'{name}: node {i} links are {n[int(i)]["parent_indices"]}, {n[int(i)]["child_indices"]}')
    if 'new_texture' in expect and w['textures'][-1]['name'] != expect['new_texture']:
        bad.append(f'{name}: the new texture is {w["textures"][-1]["name"]}')
    if expect.get('streak'):
        m = w['models'][2]
        if len(m['vertices']) != 5 or len(m['polygons']) != 2 or m['lights'] or m['vertices'][1]['z'] != -1.6 or \
                m['bbox_diag'] != 0.83:
            bad.append(f'{name}: the tracer model isn\'t the streak')
    for t, k in expect.get('last_child', {}).items():
        if n[int(t)]['child_indices'][-1] != k:
            bad.append(f'{name}: node {t}\'s last child is {n[int(t)]["child_indices"][-1]}, wanted {k}')
    for t in expect.get('own_parts', []):  # the game's first-to-last search (0x4eb0d0) from the building
        for part in ('healthy', 'target', 'centroid'):
            own = [c for c in n[t]['child_indices'] if n[c]['name'] == part]
            if own and first_found(n, t, part) != own[-1]:
                bad.append(f'{name}: the {part} search from node {t} finds {first_found(n, t, part)}, not its own')
    for i, (nm, at, fire) in expect.get('guns', {}).items():
        gn = n[int(i)]
        tr = gn['data']['Object3d']['transform']['RotateTranslateScale']['translate']
        f = subtree_names(n, int(i))
        fp = n[f['firepoint']]['data']['Object3d']['transform']['RotateTranslateScale']['translate'] \
            if 'firepoint' in f else None
        if gn['name'] != nm or [tr['x'], tr['y'], tr['z']] != at or not fp or [fp['x'], fp['y'], fp['z']] != fire:
            bad.append(f'{name}: node {i} is {gn["name"]} at {tr}, firepoint {fp}; wanted {nm} at {at}, {fire}')
        if sorted(f) != sorted(['firepoint', 'gun', 'healthy', 'turret', nm]) or gn['model_index'] != -1:
            bad.append(f'{name}: {nm}\'s parts are {sorted(f)}')
    for i, want in expect.get('marks', {}).items():
        bad += judge_marks(name, n, int(i), want)
    for t, want in expect.get('arms', {}).items():
        bad += judge_arm(name, w, int(t), want, still()()['models'][5])
    if 'said' in expect and not any(expect['said'] in c['why'] for c in g['report']['changes']):
        bad.append(f'{name}: no change says {expect["said"]!r}')
    if 'entries' in expect and expect['entries'] not in g_entries(got):
        bad.append(f'{name}: the aiTurrets lines lack {expect["entries"]!r}: {g_entries(got)!r}')
    if 'last_change_file' in expect and g['report']['changes'][-1]['file'] != expect['last_change_file']:
        bad.append(f'{name}: the list doesn\'t end with the weapons.json step')
    # the list: every change says what, where and why; searches are found
    for c in g['report']['changes']:
        if not c['what'] or not c['why'] or not c['file']:
            bad.append(f'{name}: a change without what, where or why: {c}')
        if c['search'] and not c['of'] and c['file'] != 'weapons.json':
            bad.append(f'{name}: the search {c["search"]} finds nothing in {c["file"]}')
        if c['search'] and c['of'] and c['file'] != 'weapons.json' and c['index'] is not None and not c['hit']:
            bad.append(f'{name}: the search {c["search"]} has no match inside entry {c["index"]} of {c["file"]}')
    # shared things untouched: every original material and model is as it was, but for parent_count
    base = world()
    for k, a in (('materials', 3), ('textures', 2)):
        if w[k][:a] != base[k]:
            bad.append(f'{name}: an original entry of {k} was edited')
    for i, m in enumerate(base['models']):
        got_m = {k: v for k, v in w['models'][i].items() if k != 'parent_count'}
        if got_m != {k: v for k, v in m.items() if k != 'parent_count'} and not (expect.get('streak') and i == 2) and \
                i not in expect.get('own', []):
            bad.append(f'{name}: original model {i} was edited')
    # a model no node uses can't be read back from the .zbd: no edit may leave one
    for i, m in enumerate(w['models']):
        if m['parent_count'] < 1 and (i >= len(base['models']) or base['models'][i]['parent_count'] > 0):
            bad.append(f'{name}: model {i} is left without a node')
    return bad


def first_found(nodes, root, name):
    if nodes[root]['name'] == name:
        return root
    for c in nodes[root]['child_indices']:
        hit = first_found(nodes, c, name)
        if hit is not None:
            return hit
    return None


def subtree_names(nodes, root):
    out, stack = {}, [root]
    while stack:
        i = stack.pop()
        out[nodes[i]['name']] = i
        stack += nodes[i]['child_indices']
    return out


def g_entries(got):
    return got['got']['report'].get('entries', '')


def judge(all_cases, py, js):
    bad = []
    for (name, _, _, expect), p, j in zip(all_cases, py, js):
        bad += judge_case(name, expect, p)
        if p != j:
            diff = [k for k in p['got'] if p['got'].get(k) != j['got'].get(k)] if p['kind'] == j['kind'] else ['kind']
            bad.append(f'{name}: python and the page differ ({", ".join(diff)})')
    return bad


ZIP_RUN = r'''
const E = require(process.argv[1]), C = require(process.argv[2]);
const entries = JSON.parse(require('fs').readFileSync(0, 'utf8'));
const zip = E.makeZip(entries);
C.readZip(zip, '').then((r) => process.stdout.write(JSON.stringify({ b64: Buffer.from(zip).toString('base64'), read: r })));
'''


def against_zip(js=JS):
    """The page's zip writer: Python's zipfile reads it back (every file, the checksums) and so does the page's own
    reader (check_gamez.read_files' twin); the list of changes in it is plain text with non-ASCII intact."""
    entries = [['metadata.json', '{"a": 1}\n'], ['nodes.json', json.dumps([{'name': 'x' * 40}] * 3000, indent=2)],
               ['what-was-changed.txt', 'Änderung: ok\n']]
    r = subprocess.run(['node', '-e', ZIP_RUN, str(js), str(Path(js).parent / 'gamez-check.js')], input=json.dumps(entries),
                       capture_output=True, text=True, timeout=120)
    if r.returncode:
        return [f'zip: node failed: {r.stderr.strip()[:300]}']
    got = json.loads(r.stdout)
    import base64
    import io
    bad = []
    try:
        with zipfile.ZipFile(io.BytesIO(base64.b64decode(got['b64']))) as z:
            if z.testzip() is not None:
                bad.append(f'zip: python finds {z.testzip()} damaged')
            for name, text in entries:
                if z.read(name).decode('utf-8') != text:
                    bad.append(f'zip: python reads {name} differently')
    except zipfile.BadZipFile as e:
        bad.append(f'zip: python can\'t read it: {e}')
    page = {n: t for n, t in got['read']['entries']}
    for name, text in entries:
        if name.endswith('.json') and page.get(name) != text:
            bad.append(f'zip: the page\'s reader reads {name} differently')
    return bad


# ---- which world it is ----

def dressed(key, change=None):
    """A made-up world with only what the recognition reads: the table's entry for `key` (its first textures, its
    numbered nodes and its counts), then `change` applied to it."""
    t = load_python(PY).WORLDS[key]
    w = {'textures': [{'name': n} for n in t['first_textures']] +
         [{'name': f'x{i}.tif'} for i in range(t['textures'] - len(t['first_textures']))],
         'nodes': [{'name': f'n{i}'} for i in range(t['nodes'])]}
    for i, n in t['named_nodes'].items():
        w['nodes'][int(i)]['name'] = n
    if change:
        change(w)
    return w


def recog_cases():
    """(name, world builder, the world it must be taken for, or None)."""
    def edited(w):
        w['textures'].append({'name': 'new_tex.tif'})
        w['nodes'] += [{'name': 'railgun.flt'}, {'name': 'beam'}]

    def one_texture_short(w):
        w['textures'].pop()

    def one_node_short(w):
        w['nodes'].pop()

    def node_renamed(w):
        w['nodes'][6]['name'] = 'other'

    def texture_renamed(w):
        w['textures'][3]['name'] = 'other.tif'

    def textures_reordered(w):
        w['textures'][0], w['textures'][1] = w['textures'][1], w['textures'][0]

    out = [(f'stock {k}', lambda k=k: dressed(k), k) for k in ('c1', 'c2', 'c3', 'c4', 'c4b', 't1')]
    out += [('c4, edited (a texture and two nodes added)', lambda: dressed('c4', edited), 'c4'),
            ('c4b, edited', lambda: dressed('c4b', edited), 'c4b'),
            ('c4, one texture fewer than stock', lambda: dressed('c4', one_texture_short), None),
            ('c4, one node fewer than stock', lambda: dressed('c4', one_node_short), None),
            ('c4, node 6 renamed', lambda: dressed('c4', node_renamed), None),
            ('c4, its fourth texture renamed', lambda: dressed('c4', texture_renamed), None),
            ('c4, its first two textures swapped', lambda: dressed('c4', textures_reordered), None),
            ('the made-up world of the edit cases', world, None)]
    return out


RECOG_RUN = r"""
const E = require(process.argv[1]);
const worlds = JSON.parse(require('fs').readFileSync(0, 'utf8'));
process.stdout.write(JSON.stringify(worlds.map((w) => { const k = E.recognize(w); return [k, E.worldLine(k)]; })));
"""


def recog_py(path, worlds):
    m = load_python(path)
    return [[m.recognize(w), m.world_line(m.recognize(w))] for w in worlds]


def recog_js(path, worlds):
    r = subprocess.run(['node', '-e', RECOG_RUN, str(path)], input=json.dumps(worlds), capture_output=True, text=True,
                       timeout=300)
    if r.returncode:
        raise RuntimeError(f'node failed: {r.stderr.strip()[:400]}')
    return json.loads(r.stdout)


def judge_recog(names, wants, py, js):
    bad = []
    for name, want, p, j in zip(names, wants, py, js):
        if p != j:
            bad.append(f'{name}: python says {p}, the page says {j}')
        if p[0] != want:
            bad.append(f'{name}: taken for {p[0]}, wanted {want}')
        line = f"This is {want}'s gamez (stock or edited from it). Put the result back in the {want} folder." \
            if want else 'World not recognized: '
        if not p[1].startswith(line):
            bad.append(f'{name}: the line is "{p[1]}"')
    return bad


def recognition(py_path=PY, js_path=JS, js_cached=None):
    """The failures of both twins on the made-up worlds, and the page's results (to reuse when only Python changed)."""
    rc = recog_cases()
    worlds = [build() for _, build, _ in rc]
    js = js_cached if js_cached is not None else recog_js(js_path, worlds)
    return judge_recog([n for n, _, _ in rc], [k for _, _, k in rc], recog_py(py_path, worlds), js), js


def real_worlds(game, extra):
    """The game's worlds (and other gamez.zbd files given as FILE=WORLD), unpacked by the page's own wasm: both twins
    must name each one as wanted and give the same line. Prints each file's line."""
    files = [(Path(game) / 'zbd' / k / 'gamez.zbd', k) for k in load_python(PY).WORLDS]
    files += [(Path(f), (k or None)) for f, k in (e.split('=', 1) for e in extra)]
    m = load_python(PY)
    bad = []
    with tempfile.TemporaryDirectory() as tmp:
        for zbd, want in files:
            if not zbd.is_file():
                bad.append(f'{zbd}: not found')
                continue
            out = Path(tmp) / 'unpacked'
            r = subprocess.run(['node', '-e', UNPACK_RUN, str(HERE / 'web'), str(zbd), str(out)], capture_output=True,
                               text=True, timeout=600)
            if r.returncode:
                bad.append(f'{zbd.name}: the page couldn\'t unpack it: {r.stderr.strip()[-300:]}')
                continue
            page = json.loads(r.stdout)
            w = m.world_from_files({f: (out / f).read_text(encoding='utf-8') for f in FILES})
            got = [m.recognize(w), m.world_line(m.recognize(w))]
            print(f'{zbd}: {got[1]}')
            if got != page:
                bad.append(f'{zbd}: python says {got}, the page says {page}')
            if got[0] != want:
                bad.append(f'{zbd}: taken for {got[0]}, wanted {want}')
    return bad


UNPACK_RUN = r"""
const fs = require('fs'), path = require('path');
const [web, zbd, out] = process.argv.slice(1);
const Z = require(path.join(web, 'gamez-zbd.js')), E = require(path.join(web, 'gamez-edit.js'));
Z.load(fs.readFileSync(path.join(web, 'mech3ax-gamez.wasm'))).then((z) => {
  const files = z.unpack(new Uint8Array(fs.readFileSync(zbd)));
  fs.mkdirSync(out, { recursive: true });
  Z.FILES.forEach((f) => fs.writeFileSync(path.join(out, f), files[f]));
  const k = E.recognize(E.worldFromFiles(files));
  process.stdout.write(JSON.stringify([k, E.worldLine(k)]));
}).catch((e) => { console.error(e); process.exit(1); });
"""


# ---- breaks: each step switched off in turn (file, the text, its replacement) ----

BREAKS = [
    (JS, "return v === 0 && 1 / v === -Infinity ? NEG_ZERO : v;", "return v;"),
    (JS, "    if (Array.isArray(v)) return v.map(clone);\n    if (v !== null && typeof v === 'object') {\n      var o = {};\n      Object.keys(v).forEach(function (k) { o[k] = clone(v[k]); });\n      return o;\n    }\n    return v;",
     "    return JSON.parse(JSON.stringify(v));"),
    (PY, "models[mo]['parent_count'] += 1", "models[mo]['parent_count'] += 0"),
    (JS, "models[mo].parent_count += 1;", "models[mo].parent_count += 0;"),
    (PY, "models[mo]['parent_count'] = max(1, models[mo]['parent_count'] - len(who))", "pass"),
    (JS, "models[mo].parent_count = Math.max(1, models[mo].parent_count - who.length);", ""),
    (PY, "if sum(n.get('model_index') == mo for n in nodes) == len(who):", "if False:"),
    (JS, "if (nodes.filter(function (n) { return n.model_index === mo; }).length === who.length) {", "if (false) {"),
    (PY, "world['nodes'][last]['parent_indices'] = [new]", "pass"),
    (JS, "world.nodes[last].parent_indices = [nw];", ""),
    (PY, "world['metadata']['node_last_free'] = new\n", "pass\n"),
    (JS, "world.metadata.node_last_free = nw;", ""),
    (PY, "next(iter(m.values()))['texture_index'] = nt", "pass"),
    (JS, "v.texture_index = nt;", ""),
    (PY, "pm['material_index'] = new_mat[pm['material_index']]", "pass"),
    (JS, "pm.material_index = newMat[pm.material_index];", "void 0;"),
    (PY, "nodes[i]['model_index'] = new_model[old]", "pass"),
    (JS, "nodes[i].model_index = newModel[old];", ""),
    (PY, "c['parent_indices'] = [] if old == root else", "c['parent_indices'] = c['parent_indices'] if old == root else"),
    (JS, "c.parent_indices = old === rootIdx ? [] :", "c.parent_indices = old === rootIdx ? c.parent_indices :"),
    (PY, "if any(n.get('name') == new_name for n in nodes):", "if False:"),
    (JS, "if (nodes.some(function (n) { return n.name === newName; })) {", "if (false) {"),
    (PY, "if c not in COPYABLE:", "if False:"),
    (JS, "if (!has(COPYABLE, c)) {", "if (false) {"),
    (PY, "if isinstance(v.get('cycle'), dict):", "if False:"),
    (JS, "if (v.cycle !== null && typeof v.cycle === 'object') {", "if (false) {"),
    (PY, "if len(bearing) > 1:", "if False:"),
    (JS, "if (bearing.length > 1) {", "if (false) {"),
    (PY, "if len(users) != 1:", "if False:"),
    (JS, "if (users !== 1) {", "if (false) {"),
    (PY, "c['bbox_diag'] = STREAK['diag']", "pass"),
    (JS, "c.bbox_diag = STREAK.diag;", ""),
    (PY, "if len(textures) + 1 > TABLE['most_textures']:", "if False:"),
    (JS, "if (textures.length + 1 > TABLE.most_textures) {", "if (false) {"),
    (JS, "crc = (crc >>> 8) ^ CRC[(crc ^ bytes[i]) & 255];", "crc = (crc >>> 8) ^ CRC[(crc ^ bytes[i]) & 254];"),
    (PY, "meta[key] = need\n", "pass\n"),
    (JS, "meta[key] = need;", ""),
    (PY, "                c['hit'] = inside[0] + 1 if inside else None", "                c['hit'] = None"),
    (JS, "c.hit = inside >= 0 ? inside + 1 : null;", "c.hit = null;"),
    (PY, "if len(world['textures']) >= w['textures'] and", "if True and"),
    (JS, "return world.textures.length >= w.textures &&", "return true &&"),
    (PY, "and len(world['nodes']) >= w['nodes']", "and True"),
    (JS, "&& world.nodes.length >= w.nodes &&", "&&"),
    (PY, "and all(name_at(world['textures'], i) == t for i, t in enumerate(w['first_textures']))", ""),
    (JS, "w.first_textures.every(function (t, i) { return nameAt(world.textures, i) === t; }) &&", ""),
    (PY, "and all(name_at(world['nodes'], int(i)) == n for i, n in w['named_nodes'].items())", ""),
    (JS, "&&\n        Object.keys(w.named_nodes).every(function (i) { return nameAt(world.nodes, parseInt(i, 10)) === w.named_nodes[i]; })", ""),
    (PY, "        parts += [report['world'], '']\n", "        pass\n"),
    (JS, "if (report.world) parts.push(report.world, '');", ""),
    (PY, "nodes[t]['child_indices'].append(idx[0])", "nodes[t]['child_indices'].insert(0, idx[0])"),
    (JS, "nodes[t].child_indices.push(idx[0]);", "nodes[t].child_indices.unshift(idx[0]);"),
    (PY, "    if not healthy:\n        raise EditError(f'{tn} has no part", "    if False:\n        raise EditError(f'{tn} has no part"),
    (JS, "    if (!healthy.length) {\n      throw new EditError(tn + ' has no part", "    if (false) {\n      throw new EditError(tn + ' has no part"),
    (PY, "if first_named(world, target, 'healthy') != healthy[0]:", "if False:"),
    (JS, "if (firstNamed(world, target, 'healthy') !== healthy[0]) {", "if (false) {"),
    (PY, "if sum(1 for n in nodes if n.get('name') == tn and cls_of(n) != 'Empty') > 1:", "if False:"),
    (JS, "if (nodes.filter(function (n) { return n.name === tn && clsOf(n) !== 'Empty'; }).length > 1) {", "if (false) {"),
    (PY, "if len(g['name']) > TABLE['node_name']:", "if False:"),
    (JS, "if (g.name.length > TABLE.node_name) {", "if (false) {"),
    (PY, "        if clash:\n", "        if False:\n"),
    (JS, "      if (clash.length) {", "      if (false) {"),
    (PY, "    if len(plan) > 9:", "    if False:"),
    (JS, "    if (plan.length > 9) {", "    if (false) {"),
    (PY, "    if firepoints not in (1, 2):", "    if False:"),
    (JS, "    if (firepoints !== 1 && firepoints !== 2) {", "    if (false) {"),
    (PY, "                r = (w[1] if w else 0.0) + 0.5", "                r = (w[0] if w else 0.0) + 0.5"),
    (JS, "          r = (w ? w[1] : 0) + 0.5;", "          r = (w ? w[0] : 0) + 0.5;"),
    (PY, "return [mm(-math.sin(r) * s['out'])", "return [mm(math.sin(r) * s['out'])"),
    (JS, "return [mm(-Math.sin(r) * s.out)", "return [mm(Math.sin(r) * s.out)"),
    (PY, "        body += ['LIMITS', ['YAW', [plain(t['yaw'][0]), plain(t['yaw'][1])]]]", "        pass"),
    (JS, "if (t.yaw !== null) body = body.concat(['LIMITS', ['YAW', [t.yaw[0], t.yaw[1]]]]);", ""),
    (PY, "                if height - 1.0 <= y <= height + 1.0:", "                if True:"),
    (JS, "          if (height - 1.0 <= y && y <= height + 1.0) pts.push", "          if (true) pts.push"),
    (PY, "n['flags']['bbox_node'] = n['flags']['bbox_model'] = True", "n['flags']['bbox_node'] = True"),
    (JS, "n.flags.bbox_node = n.flags.bbox_model = true;", "n.flags.bbox_node = true;"),
    (PY, "BOX_WIDTH = 8.0", "BOX_WIDTH = 6.0"),
    (JS, "BOX_WIDTH = 8,", "BOX_WIDTH = 6,"),
    (PY, "'tall': mm(AT_LIFT / MARKER)})", "'tall': 0.0})"),
    (JS, "tall: mm(AT_LIFT / MARKER) });", "tall: 0 });"),
    (PY, "if not marker >= g['at'][1] - 0.001:", "if False:"),
    (JS, "if (!(marker >= g.at[1] - 0.001)) {", "if (false) {"),
    (PY, "g['tall'] = max(mm((marker - g['at'][1]) / MARKER), 0.0)", "g['tall'] = max(mm(marker - g['at'][1]), 0.0)"),
    (JS, "g.tall = Math.max(mm((marker - g.at[1]) / MARKER), 0);", "g.tall = Math.max(mm(marker - g.at[1]), 0);"),
    (PY, "last = sum(1 for n in nodes if n.get('model_index') == am['model']) == 1", "last = False"),
    (JS, "return n.model_index === am.model; }).length === 1;", "return false; }).length === 1;"),
    (PY, "if c not in (g['chain'][0], h)] + [h]", "if c != g['chain'][0]]"),
    (JS, "    kids.push(h);\n", "    kids.unshift(h);\n"),
    (PY, "'z': z * DIAG - y * DIAG + 0.0}", "'z': z * DIAG + 0.0}"),
    (JS, "z: z * DIAG - y * DIAG + 0 };", "z: z * DIAG + 0 };"),
    (PY, "['rotate']['x'] = math.pi / 4", "['rotate']['x'] = 0.0"),
    (JS, "rotate.x = Math.PI / 4;", "rotate.x = 0;"),
    (PY, "g['marker'] > up:", "False:"),
    (JS, "if (g.marker !== null && g.marker > up) {", "if (false) {"),
    (PY, "if at is None or not is_vec(at, arm['tip']):", "if False:"),
    (JS, "if (at === null || !isVec(at, arm.tip)) throw", "if (false) throw"),
    (PY, "        arm_gun(world, t, arm_model(world, t)['arm'])\n", "        arm_model(world, t)\n"),
    (JS, "var am = armModel(world, t); armGun(world, t, am.arm);", "armModel(world, t);"),
    (PY, "if any(set(used(base, k)) & set(used(top, k)) for k in ('vertex_indices', 'normal_indices')):", "if False:"),
    (JS, "if (used(top, k).some(function (v) { return low.indexOf(v) >= 0; })) ok = false;", ""),
    (PY, "    hn['child_array_ptr'] = nodes[target].get('child_array_ptr') or 1\n", ""),
    (JS, "    hn.child_array_ptr = nodes[target].child_array_ptr || 1;\n", ""),
]


def broken(path, old, new, folder):
    text = path.read_text()
    assert text.count(old) == 1, f'{path.name}: {old!r} found {text.count(old)} times'
    d = Path(tempfile.mkdtemp(dir=folder))
    (d / 'web').mkdir()
    for f in ('check_gamez.py', 'edit_gamez.py'):
        shutil.copy(HERE / f, d / f)
    for f in ('gamez-check.js', 'gamez-edit.js'):
        shutil.copy(HERE / 'web' / f, d / 'web' / f)
    target = d / path.relative_to(HERE)
    target.write_text(text.replace(old, new))
    return target


# ---- the real worlds ----

def stock(folder, rezbd):
    folder = Path(folder)
    m = load_python(PY)
    weapons_json = json.loads((folder / 'weapons.zrd.json').read_text())
    ops = [('texture on a weapon root', ['own_texture', 'laser_red.flt', 'stock_tex']),
           ('copy of a weapon node', ['copy_node', 'gaus_trc.flt', 'twin_trc.flt']),
           ('bullets', ['biggerMgBullets']),
           ('weapon look, Laser_Large', ['weaponLook', 'Laser_Large']),
           ('weapon look, Laser_Medium', ['weaponLook', 'Laser_Medium']),
           ('weapon look, UltraAC2 (four models)', ['weaponLook', 'UltraAC2'])]
    bad = []
    for zpath in sorted(folder.glob('*-gamez.zip')):
        files = check_gamez.read_files(zpath)
        files = {k: v for k, v in files.items() if k in FILES}
        base = m.world_from_files(files)
        quiet = [p for p in check_gamez.check(files)[0] if p['severity'] != 'note']
        for label, op in ops:
            w = copy.deepcopy(base)
            kind, r = call_py(m, w, weapons_json, op)
            if kind == 'refused' and r['choices']:  # several models: the modder picks one, as the page lets them
                w = copy.deepcopy(base)
                op = op[:1 + (len(op) - 1)] + [None, None, [r['choices'][0][0]]] if op[0] == 'weaponLook' else op
                kind, r = call_py(m, w, weapons_json, op)
            if kind != 'ok':
                print(f'{zpath.name}: {label}: refused: {r["what"]}')
                bad.append(f'{zpath.name}: {label}: refused')
                continue
            out = m.world_to_files(w)
            problems = [p for p in check_gamez.check(out)[0] if p['severity'] != 'note']
            line = f'{zpath.name}: {label}: {len(r["changes"])} changes, check {"quiet" if not problems else problems}'
            if rezbd:
                with tempfile.TemporaryDirectory() as tmp:
                    z = Path(tmp) / 'in.zip'
                    with zipfile.ZipFile(z, 'w', zipfile.ZIP_DEFLATED) as zf:
                        for k, v in out.items():
                            zf.writestr(k, v)
                    res = subprocess.run([rezbd, 'mw', 'gamez', str(z), str(Path(tmp) / 'out.zbd')],
                                         capture_output=True, text=True)
                    ok = res.returncode == 0 and (Path(tmp) / 'out.zbd').exists()
                    line += f', rezbd {"ok" if ok else "FAILED: " + res.stderr[-200:]}'
                    if not ok:
                        bad.append(line)
            print(line)
            if problems:
                bad.append(line)
        if quiet:
            print(f'{zpath.name}: the stock world itself isn\'t quiet: {[p["code"] for p in quiet][:5]}')
    return bad


TURRET_RUN = r"""
const fs = require('fs'), path = require('path');
const [web, dir, spec, arm] = process.argv.slice(1);
const E = require(path.join(web, 'gamez-edit.js')), Z = require(path.join(web, 'gamez-zbd.js'));
const files = {};
E.FILES.forEach((f) => { files[f] = fs.readFileSync(path.join(dir, f), 'utf8'); });
const w = E.worldFromFiles(files), st = E.turretSettings(spec);
const r = E.makeTurrets(w, spec, st.shape, st.slits, null, null, null, 1, st.at, null, arm === 'arm' && st.arm);
r.entries = E.turretsText(r.turrets.map((t) => E.turretEntry(t, st.weapon, st.fire_rate, st.fire_limits, null)));
const out = E.worldToFiles(w);
Z.load(fs.readFileSync(path.join(web, 'mech3ax-gamez.wasm'))).then((z) => {
  const back = z.unpack(z.pack(out));
  // The file holds 32-bit floats: a fraction is compared as one, whole numbers exactly.
  const flat = (t) => JSON.stringify(JSON.parse(t, (k, v) => (typeof v === 'number' && !Number.isInteger(v) ? Math.fround(v) : v)));
  const same = E.FILES.every((f) => flat(back[f]) === flat(out[f]));
  process.stdout.write(JSON.stringify({ report: r, files: out, packed_back: same }));
}).catch((e) => { console.error(e); process.exit(1); });
"""


STOCK_MARKS = {'rbunk': [3.4, 3.4], 'lastower': [56.5, 56.385]}  # marker and centroid above the building's ground


def stock_turrets(game):
    """The ready-made turrets on the game's own c1 (rbunk's bunkers, c1m4's laser towers): both twins give the same
    files and lines, the gamez check is quiet, the game's healthy, target and centroid searches from each building
    still find its own parts, the free chain stays a chain, and the page's wasm packs the result and reads it back the
    same. Returns the failures."""
    zbd = Path(game) / 'zbd' / 'c1' / 'gamez.zbd'
    if not zbd.is_file():
        print(f'no {zbd}: the stock turrets were skipped')
        return []
    m, bad = load_python(PY), []
    with tempfile.TemporaryDirectory() as tmp:
        r = subprocess.run(['node', '-e', UNPACK_RUN, str(HERE / 'web'), str(zbd), tmp], capture_output=True,
                           text=True, timeout=300)
        if r.returncode:
            return [f'c1: unpacking failed: {r.stderr.strip()[:300]}']
        for spec, arm in (('rbunk', False), ('lastower', False), ('lastower', True)):
            w = m.world_from_files(check_gamez.read_files(Path(tmp)))
            old_nn, head = len(w['nodes']), w['metadata'].get('node_last_free')
            st = m.turret_settings(spec)
            rep_ = m.make_turrets(w, spec, st['shape'], st['slits'], None, None, None, 1, st['at'], None,
                                  arm and st['arm'])
            rep_['entries'] = m.turrets_text([m.turret_entry(t, st['weapon'], st['fire_rate'], st['fire_limits'])
                                              for t in rep_['turrets']])
            out = m.world_to_files(w)
            js = subprocess.run(['node', '-e', TURRET_RUN, str(HERE / 'web'), tmp, spec, 'arm' if arm else ''],
                                capture_output=True,
                                text=True, timeout=300)
            if js.returncode:
                bad.append(f'c1 {spec}: node failed: {js.stderr.strip()[:300]}')
                continue
            j = json.loads(js.stdout)
            if any(json.loads(out[k]) != json.loads(j['files'][k]) for k in out) or \
                    json.loads(json.dumps(rep_)) != j['report']:
                bad.append(f'c1 {spec}: python and the page differ')
            if not j['packed_back']:
                bad.append(f'c1 {spec}: the wasm doesn\'t read back what it packed')
            problems = [p for p in check_gamez.check(out)[0] if p['severity'] != 'note']
            if problems:
                bad.append(f'c1 {spec}: the gamez check isn\'t quiet: {problems[:2]}')
            n = w['nodes']
            if arm:
                stock = m.world_from_files(check_gamez.read_files(Path(tmp)))
                later = copy.deepcopy(stock)
                m.make_turrets(later, spec, st['shape'], None, None, None, None, 1, st['at'])
                m.turn_arms(later, spec)
                if later != w:
                    bad.append(f'c1 {spec}: the arm turned afterward isn\'t the same as in one go')
            for t in rep_['turrets']:
                if arm:
                    b = next(i for i, x in enumerate(n) if x['name'] == t['building'])
                    got = judge_arm(f'c1 {spec}', w, b, [54.406, 52.004], stock['models'][898])
                    print(f'c1 {t["name"]}: the arm at rest {"on the stock tower" if not got else got}')
                    bad += got
                    continue
                gun = next(i for i, x in enumerate(n) if x['name'] == t['name'])
                bad += judge_marks(f'c1 {spec}', n, gun, STOCK_MARKS[spec])
                print(f'c1 {t["name"]}: marker {marks(n[gun])[0]:.2f}, centroid {marks(n[gun])[1]:.2f} m above the '
                      'building\'s ground')
                b = next(i for i, x in enumerate(n) if x['name'] == t['building'])
                for part in ('healthy', 'target', 'centroid'):
                    own = [c for c in n[b]['child_indices'] if n[c]['name'] == part]
                    if own and first_found(n, b, part) != own[0]:
                        bad.append(f'c1 {spec}: the {part} search from {t["building"]} finds another part')
            i, seen = w['metadata'].get('node_last_free'), set()
            while 0 <= i < old_nn and i not in seen and m.cls_of(n[i]) == 'Empty':
                seen.add(i)
                i = n[i]['parent_indices'][0]
            if i != len(n) and i < old_nn:
                bad.append(f'c1 {spec}: the free chain ends at {i}, not past the new nodes ({len(n)})')
            print(f'c1 {spec}: {len(rep_["turrets"])} guns, {len(n) - old_nn} nodes, chain from {head} '
                  f'ends at {i}, {len(rep_["changes"])} changes')
            print(rep_['entries'], end='')
    return bad


AGAIN_RUN = r'''
const fs = require('fs'), path = require('path');
const [web, zbd, out] = process.argv.slice(1);
const E = require(path.join(web, 'gamez-edit.js')), Z = require(path.join(web, 'gamez-zbd.js'));
// The file holds 32-bit floats: a fraction is compared as one, whole numbers exactly.
const flat = (t) => JSON.stringify(JSON.parse(t, (k, v) => (
  typeof v === 'number' && !Number.isInteger(v) ? Math.fround(v) : v)));
Z.load(fs.readFileSync(path.join(web, 'mech3ax-gamez.wasm'))).then((z) => {
  const files = z.unpack(new Uint8Array(fs.readFileSync(zbd))), bad = [], jobs = [];
  E.FILES.forEach((f) => fs.writeFileSync(path.join(out, f), files[f]));
  const w0 = E.worldFromFiles(files);
  const again = (what, w) => {
    const texts = E.worldToFiles(w), used = new Set(w.nodes.map((n) => n.model_index));
    const alone = w.models.filter((m, i) => !used.has(i) || m.parent_count < 1).length;  // the page's reader mends these
    if (alone) bad.push(what + ': ' + alone + ' models left without a node');
    let back;
    try { back = z.unpack(z.pack(texts)); } catch (e) {
      bad.push(what + ': can\'t be read back: ' + String(e).split('\n')[0]);
      return;
    }
    if (!E.FILES.every((f) => flat(back[f]) === flat(texts[f]))) bad.push(what + ': reads back different');
  };
  const w = E.worldFromFiles(files);
  const did = E.ownTexture(w, 'laser_red.flt', 'again');
  jobs.push({ op: 'own_texture', args: ['laser_red.flt', 'again'], report: did, models: w.models, nodes: w.nodes });
  again('laser_red.flt', w);
  E.vehiclesIn(w0).forEach((v, k) => {
    const x = E.worldFromFiles(files);
    const can = E.vehicleTextures(x, v).textures.filter((t) => t.others.length && !t.cycles).map((t) => t.name);
    if (!can.length) return;
    const one = k === 0 && can.length > 1 ? can.splice(0, 1) : null;  // the first vehicle's in two goes
    if (one) E.ownTextures(x, v, one, 'agn_');
    const r = E.ownTextures(x, v, can, 'agn_');
    jobs.push({ op: 'own_textures', args: [v, can, 'agn_'], first: one, report: r, models: x.models, nodes: x.nodes });
    again(w0.nodes[v].name + (one ? ', in two goes' : ''), x);
  });
  // A file as the page wrote it before: a model that no node uses.
  const y = E.worldFromFiles(files), stray = JSON.parse(JSON.stringify(y.models[0]));
  stray.parent_count = 0;
  y.models.push(stray);
  y.metadata.model_array_size = Math.max(y.metadata.model_array_size, y.models.length + 1);
  const texts = E.worldToFiles(y);
  stray.parent_count = 1;
  const want = E.worldToFiles(y), bytes = z.pack(texts), copy = bytes.slice();
  try {
    const back = z.unpack(bytes);
    if (!E.FILES.every((f) => flat(back[f]) === flat(want[f]))) bad.push('a model without a node: more than its count changed');
  } catch (e) { bad.push('a model without a node: ' + String(e).split('\n')[0]); }
  if (!bytes.every((b, i) => b === copy[i])) bad.push('the reader changed the bytes it was given');
  fs.writeFileSync(path.join(out, 'jobs.json'), JSON.stringify({ bad, jobs }));
}).catch((e) => { console.error(e); process.exit(1); });
'''


def again(game, web, worlds, twins=True):
    m, bad = load_python(PY), []
    for world_name in worlds:
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            r = subprocess.run(['node', '-e', AGAIN_RUN, str(web), str(Path(game) / 'zbd' / world_name / 'gamez.zbd'),
                                str(tmp)], capture_output=True, text=True, timeout=900)
            if r.returncode:
                bad.append(f'{world_name}: node failed: {r.stderr.strip()[-300:]}')
                continue
            got = json.loads((tmp / 'jobs.json').read_text())
            bad += [f'{world_name}: {b}' for b in got['bad']]
            stock = m.world_from_files({f: (tmp / f).read_text() for f in FILES}) if twins else None
            for j in got['jobs'] if twins else []:
                w = copy.deepcopy(stock)
                if j.get('first'):
                    m.own_textures(w, j['args'][0], j['first'], 'agn_')
                report = getattr(m, j['op'])(w, *j['args'])
                if json.loads(json.dumps([report, w['models'], w['nodes']])) != [j['report'], j['models'], j['nodes']]:
                    bad.append(f'{world_name}: python and the page differ on {j["op"]} {j["args"][0]}')
            print(f'{world_name}: {len(got["jobs"])} edits of the game\'s own nodes, {len(got["bad"])} failing')
    return bad


def again_main(argv, game):
    worlds = ('c1', 'c2', 'c3', 'c4', 'c4b', 't1')
    if not (Path(game) / 'zbd' / 'c1' / 'gamez.zbd').is_file():
        print(f'no game folder at {game}: skipped')
        return 0
    bad = again(game, HERE / 'web', worlds)
    for f in bad:
        print('FAIL', f)
    print('again:', 'every file reads back' if not bad else f'{len(bad)} failed')
    if bad or '--no-breaks' in argv:
        return 1 if bad else 0
    missed = 0
    for f, old, new in (
            ('gamez-edit.js', 'if (nodes.filter(function (n) { return n.model_index === mo; }).length === who.length) {',
             'if (false) {'),
            ('gamez-zbd.js', 'bytes = mendModels(bytes);', '')):
        with tempfile.TemporaryDirectory() as tmp:
            web = Path(tmp) / 'web'
            shutil.copytree(HERE / 'web', web, ignore=shutil.ignore_patterns('site'))
            src = (web / f).read_text()
            assert src.count(old) == 1, old
            (web / f).write_text(src.replace(old, new))
            caught = again(game, web, ('c4b',), False)
            print(f'break {f}: {old[:60]}: {"caught: " + caught[0][:150] if caught else "MISSED"}')
            missed += not caught
    return 1 if missed else 0


def main(argv):
    if '--again' in argv:
        k = argv.index('--again')
        given = k + 1 < len(argv) and not argv[k + 1].startswith('--')
        return again_main(argv, argv[k + 1] if given else str(HERE.parents[1] / 'game' / 'mw3-1.2'))
    if '--worlds' in argv:
        k = argv.index('--worlds')
        game = argv[k + 1] if k + 1 < len(argv) and not argv[k + 1].startswith('--') else str(HERE.parents[1] / 'game' / 'mw3-1.2')
        if not (Path(game) / 'zbd').is_dir():
            print(f'no game folder at {game}: the real worlds were skipped')
            return 0
        extra = [argv[i + 1] for i, a in enumerate(argv) if a == '--extra']
        bad = real_worlds(game, extra)
        for f in bad:
            print('FAIL', f)
        print('real worlds:', 'all named, python and the page agree' if not bad else f'{len(bad)} failures')
        return 1 if bad else 0
    if '--stock-turrets' in argv:
        k = argv.index('--stock-turrets')
        game = argv[k + 1] if k + 1 < len(argv) and not argv[k + 1].startswith('--') else str(HERE.parents[1] / 'game' / 'mw3-1.2')
        bad = stock_turrets(game)
        for f in bad:
            print('FAIL', f)
        print('stock turrets:', 'all passed' if not bad else f'{len(bad)} failed')
        return 1 if bad else 0
    if '--stock' in argv:
        folder = argv[argv.index('--stock') + 1]
        rezbd = argv[argv.index('--rezbd') + 1] if '--rezbd' in argv else None
        bad = stock(folder, rezbd)
        print('stock worlds:', 'all passed' if not bad else f'{len(bad)} failed')
        return 1 if bad else 0
    all_cases = cases()
    base = check_py(texts(world()))
    if base:
        print('FAIL the made-up world isn\'t quiet:', base)
        return 1
    py, js = run_py(PY, all_cases), run_js(JS, all_cases)
    recog_bad, recog_js_base = recognition()
    failures = judge(all_cases, py, js) + against_zip() + recog_bad
    for f in failures:
        print('FAIL', f)
    print(f'{len(all_cases)} cases, {len(recog_cases())} worlds to name and the zip writer: '
          f'{"all pass, python and the page agree" if not failures else f"{len(failures)} failures"}')
    if failures or '--no-breaks' in argv:
        return 1 if failures else 0
    missed = []
    with tempfile.TemporaryDirectory() as tmp:
        for path, old, new in BREAKS:
            copy_ = broken(path, old, new, tmp)
            if path == PY:
                caught = judge(all_cases, run_py(copy_, all_cases), js) + recognition(copy_, JS, recog_js_base)[0]
            else:
                caught = judge(all_cases, py, run_js(copy_, all_cases)) + against_zip(copy_) + \
                    recognition(copy_.parent.parent / 'edit_gamez.py', copy_)[0]
            what = f'{path.name}: {old.strip()[:60]}'
            print(f'break {what}: {"caught, " + str(len(caught)) + " failing" if caught else "MISSED"}')
            if not caught:
                missed.append(what)
    print(f'breaks: {"all caught" if not missed else "missed " + "; ".join(missed)}')
    return 1 if missed else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
