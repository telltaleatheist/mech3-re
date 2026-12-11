#!/usr/bin/env python3
"""edit_gamez.py and web/gamez-edit.js on the same made-up worlds: each operation must do what is wanted (the counts,
the numbers, the chain of free slots, shared things left alone, a refusal changing nothing), the two must give the very
same edited files and list of changes, and the gamez check (check_gamez.py and the page's) must stay quiet on every
result. Then each guarded step is switched off, in either file, and the cases must catch it.

    python3 tools/weapon-patch/test_gamez_edit.py [--no-breaks]
    python3 tools/weapon-patch/test_gamez_edit.py --stock DIR [--rezbd PROGRAM]
    python3 tools/weapon-patch/test_gamez_edit.py --worlds [GAME] [--extra FILE=WORLD ...]

--stock: DIR holds <world>-gamez.zip (unzbd's output for c1, c2, c3, c4, c4b) and weapons.zrd.json; each operation is
run on each world by both twins and checked; with --rezbd each result is also written back by mech3ax's rezbd.
--worlds: each world's gamez.zbd under GAME/zbd (default: game/mw3-1.2 at the top of the repository; skipped when it
isn't there), unpacked by the page's wasm, must be named as that world by both twins with the same line; --extra adds
another gamez.zbd and the world it must be named as (FILE= for "not recognized").
Needs Python 3 and Node 18 or later. Without --stock or --worlds no game files: every world here is made up.
"""
import copy
import importlib.util
import json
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


def texts(w):
    return {name + '.json': json.dumps(w[name], indent=2) + '\n' for name in ('metadata', 'textures', 'materials',
                                                                              'models', 'nodes')}


# ---- the cases: (name, world builder, call as [operation, args...], what to expect) ----
# expect: 'refuse' with a text that must be in the refusal, or a dict of checks run on the result (see check_case)

def cases():
    return [
        ('texture on a node with a model', world, ['own_texture', 'beam', 'beam_new'],
         {'textures': 3, 'materials': 4, 'models': 6, 'node_model': {'6': 5}, 'parent_count': {'0': 0, '5': 1},
          'chain': 17}),
        ('texture on a weapon root with no model finds its child', world, ['own_texture', 'laser_red.flt', 'beam_new'],
         {'textures': 3, 'materials': 4, 'models': 6, 'node_model': {'6': 5}}),
        ('texture: two nodes show a model, none chosen', world, ['own_texture', 'hvy.flt', 'g_new'],
         'refuse: choose which'),
        ('texture: two nodes picked, one model copy for both', world, ['own_texture', 'hvy.flt', 'g_new', [9, 10]],
         {'textures': 3, 'materials': 4, 'models': 6, 'node_model': {'9': 5, '10': 5}, 'parent_count': {'1': 0,
                                                                                                         '5': 2}}),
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
         {'node_model': {'17': 5}}),
        ('texture: raises the sizes it reaches', small_arrays, ['own_texture', 'beam', 'beam_new'],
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
        else:
            r = m.weapon_look(world_, weapons_, *args)
    except m.EditError as e:
        return 'refused', {'what': e.what, 'choices': e.choices}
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
            got = {'refused': got, 'unchanged': w == before}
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
    else r = E.weaponLook(w, c.weapons, ...a);
    delete r.map;
    r.world = E.worldLine(E.recognize(JSON.parse(before)));
    const files = E.worldToFiles(w);
    E.locate(r, files);
    const problems = C.check(files).problems.filter((p) => p.severity !== 'note').map((p) => [p.code, p.severity, p.text]);
    const negzeros = Object.values(files).reduce((n, t) => n + t.split('-0.0').length - 1, 0);
    return { kind: 'ok', got: { report: r, world: w, text: E.reportText(r), check: problems, negzeros } };
  } catch (e) {
    if (!(e instanceof E.EditError)) throw e;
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


def judge_case(name, expect, got):
    """What is wrong with one result, as a list."""
    bad = []
    kind, g = got['kind'], got['got']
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
        if got_m != {k: v for k, v in m.items() if k != 'parent_count'} and not (expect.get('streak') and i == 2):
            bad.append(f'{name}: original model {i} was edited')
    return bad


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
    (PY, "models[mo]['parent_count'] = max(0, models[mo]['parent_count'] - len(who))", "pass"),
    (JS, "models[mo].parent_count = Math.max(0, models[mo].parent_count - who.length);", ""),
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


def main(argv):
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
