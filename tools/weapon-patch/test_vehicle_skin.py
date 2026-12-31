#!/usr/bin/env python3
"""A vehicle's own textures (BT-292): edit_gamez.py's own_textures and web/gamez-edit.js's ownTextures, held together.

    python3 tools/weapon-patch/test_vehicle_skin.py [--game GAME] [--no-breaks]
    python3 tools/weapon-patch/test_vehicle_skin.py --load [--game GAME] [--build BUILD] [--no-breaks]

Without --load: made-up worlds (which textures a vehicle shows and are ticked, the new names, the copies, the wreck, the
source untouched, each refusal changing nothing, the steps and the manifest's entries), the two twins giving the same;
then the game's six worlds, each with a copied bulldog: the same names in each, the bulldog as it was, the result packed by
the page's wasm. Then steps are switched off in either file and the run must catch each. Python 3 and Node 18.

--load: the pictures in the world's rtexture.zbd, rtexture2.zbd and rtexture3.zbd. The original's own loader
(tests/differential/test_texload.py, needs its Python) and the rebuild's find the new pictures at each texture detail, in the
same place, and with the game's own files give the placeholder. Then the original's code in the order the game runs it (the
start-up, a menu picture, a mission's load, a HUD picture, the mission's end, the menu, a second mission; its own search of
the folders too): the pictures are there in both missions, from rtexture*.zbd and also from rimage.zbd. Then mw3tests'
mission_c1m2_vehicle_textures_headless plays c1m2 with the new tank among the bulldogs. Its breaks: an rtexture.zbd without
the pictures, the wreck left on the bulldog's textures, and the bulldog's own materials changed. Everything goes to a temporary folder; the game's files are read, never changed.
"""
import copy
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOP = HERE.parents[1]
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE))
import check_gamez  # noqa: E402
from test_gamez_edit import load_python, model, node, poly, world  # noqa: E402
from test_vehicle_edit import UNPACK  # noqa: E402

PY, JS = HERE / 'edit_gamez.py', HERE / 'web' / 'gamez-edit.js'
WORLDS = ('c1', 'c2', 'c3', 'c4', 'c4b', 't1')
NAMES = ['bulldog01', 'bulldog02', 'bulldog03', 'engineparts', 'tanktrak', 'tredtruck07']


# ---- made-up worlds ----

def with_vehicles(name='myrmidon'):
    """world() and a bulldog (its body, its tracks, its wreck), a copy of it called `name` on the same models, a launcher
    that shows bulldog01, and a piece of the map that shows bulldog03."""
    w = world()
    t0, m0, mo = len(w['textures']), len(w['materials']), len(w['models'])
    w['textures'] += [{'name': n + '.tif'} for n in NAMES]
    w['materials'] += [{'Textured': {'texture_index': t0 + i, 'soil': 'Default', 'cycle': None}} for i in range(len(NAMES))]
    w['models'] += [model([poly(m0), poly(m0 + 1), poly(1), poly(m0 + 2), poly(m0)], parents=2),  # the body
                    model([poly(m0 + 3), poly(m0 + 4), poly(m0 + 5)], parents=2),                   # the tracks
                    model([poly(m0), poly(m0 + 4)], parents=2),                                     # the wreck
                    model([poly(m0)], parents=1), model([poly(m0 + 2)], parents=1)]
    n = w['nodes']

    def vehicle(v, wreck):
        r = len(n)
        n.extend([node(v, 'Object3d', [], [r + 1], data={'unk': 0.0}),
                  node('veh_bulldog', 'Object3d', [r], [r + 2, r + 4], data={'unk': 0.0}),
                  node('healthy', 'Object3d', [r + 1], [r + 3], model=mo, data={'unk': 0.0}),
                  node('tracks', 'Object3d', [r + 2], [], model=mo + 1, data={'unk': 0.0}),
                  node(wreck, 'Object3d', [r + 1], [], model=mo + 2, data={'unk': 0.0})])
    vehicle('bulldog', 'destroyed')
    vehicle(name, 'destroyed_' + name)
    n.append(node('mobmissle', 'Object3d', [], [], model=mo + 3, data={'unk': 0.0}))
    n[0]['child_indices'].append(len(n))
    n.append(node('shed', 'Object3d', [0], [], model=mo + 4, data={'unk': 0.0}))
    n[7]['parent_indices'] = [len(n)]
    w['metadata'].update({'node_array_size': 40, 'material_array_size': 30, 'model_array_size': 30})
    return w


def used_names():  # myrmidon01 is there already, and 51
    w = with_vehicles()
    w['textures'] += [{'name': 'Myrmidon01.tif'}, {'name': 'myrmidon51.tif'}, {'name': 'desert_01.tif'}]
    return w


def full():
    w = with_vehicles()
    w['textures'] += [{'name': f't{i}.tif'} for i in range(4095 - len(w['textures']))]
    return w


def turning():  # the tracks' picture is one of several shown in turn
    w = with_vehicles()
    t = [x['name'] for x in w['textures']].index('tanktrak.tif')
    m = next(x['Textured'] for x in w['materials'] if x.get('Textured', {}).get('texture_index') == t)
    m['cycle'] = {'texture_indices': [t, 0], 'speed': 1.0}
    return w


def copied_again():  # a copy of the vehicle that has its own already
    m = load_python(PY)
    w = twice()
    m.own_textures(w, 'myrmidon', ['tanktrak'])
    m.copy_node(w, next(i for i, n in enumerate(w['nodes']) if n['name'] == 'myrmidon'), 'hunter')
    return w


def painted():  # a modder's own texture on the copied vehicle and on the one it came from
    w = with_vehicles()
    next(t for t in w['textures'] if t['name'] == 'engineparts.tif')['name'] = 'my_engine.tif'
    return w


def renamed():  # the parts named another way: only the textures say it was a bulldog
    w = with_vehicles()
    for n in w['nodes']:
        n['name'] = 'body' if n['name'] == 'veh_bulldog' else n['name']
    return w


def long_name():
    return with_vehicles('a' * 18)


def twice():
    w = with_vehicles()
    load_python(PY).own_textures(w, 'myrmidon')
    return w


# (what, the world, [vehicle, textures, the names' beginning], the new names, or the words of the refusal)
THREE = {'bulldog01': 'myrmidon01', 'bulldog02': 'myrmidon02', 'bulldog03': 'myrmidon03'}
CASES = [
    ('the ones named after it', with_vehicles, ['myrmidon', None, None], THREE),
    ('known by its textures', renamed, ['myrmidon', None, None], THREE),
    ('two others, numbered by the texture', with_vehicles, ['myrmidon', ['tanktrak', 'engineparts'], None],
     {'engineparts': 'myrmidon21', 'tanktrak': 'myrmidon25'}),
    ('one of them', with_vehicles, ['myrmidon', ['bulldog03'], None], {'bulldog03': 'myrmidon03'}),
    ('a beginning of its own', with_vehicles, ['myrmidon', ['bulldog01'], 'desert_'], {'bulldog01': 'desert_01'}),
    ('the names used already', used_names, ['myrmidon', ['bulldog01', 'bulldog02'], None],
     {'bulldog01': 'myrmidon52', 'bulldog02': 'myrmidon02'}),
    ('a name used already but for a capital', used_names, ['myrmidon', ['bulldog01'], 'Desert_'], {'bulldog01': 'Desert_51'}),
    ('the game\'s own vehicle', with_vehicles, ['bulldog', ['bulldog01'], None], {'bulldog01': 'bulldog_n01'}),
    ('a modder\'s own texture', painted, ['myrmidon', ['bulldog01', 'my_engine'], None],
     {'bulldog01': 'myrmidon01', 'my_engine': 'myrmidon51'}),
    ('the rest, a second time', twice, ['myrmidon', ['tanktrak'], None], {'tanktrak': 'myrmidon25'}),
    ('a copy of one that has its own', copied_again, ['hunter', None, None],
     {'myrmidon01': 'hunter01', 'myrmidon02': 'hunter02', 'myrmidon03': 'hunter03', 'myrmidon25': 'hunter25'}),
    ('the same a second time', twice, ['myrmidon', ['myrmidon01'], None], 'so it is myrmidon\'s own already'),
    ('nothing left to tick', twice, ['myrmidon', None, None], 'Pick at least one'),
    ('nothing picked', with_vehicles, ['myrmidon', [], None], 'Pick at least one'),
    ('a texture it hasn\'t', with_vehicles, ['myrmidon', ['rock'], None], 'has no texture named rock'),
    ('one shown in turn', turning, ['myrmidon', ['tanktrak'], None], 'shows in turn'),
    ('a beginning the game uses', with_vehicles, ['myrmidon', None, 'Rockcliff'], 'already has pictures named Rockcliff'),
    ('a beginning with a dot', with_vehicles, ['myrmidon', None, 'my.tank'], 'leave the "." out'),
    ('a beginning with a space', with_vehicles, ['myrmidon', None, 'my tank'], 'can\'t have spaces'),
    ('a beginning too long', long_name, ['a' * 18, None, None], 'is too long'),
    ('not a vehicle', with_vehicles, ['mobmissle', None, None], 'isn\'t a vehicle'),
    ('no such vehicle', with_vehicles, ['tank9', None, None], 'no vehicle named "tank9"'),
    ('no room for more textures', full, ['myrmidon', None, None], 'takes at most'),
]

# One picture from the world's file, one from the mechs' and one the page doesn't know: the steps for them, in c4b.
SOME = [{'old': 'harasser01', 'new': 'myrmidon01', 'size': [64, 64], 'from': 'rtexture.zbd'},
        {'old': 'mcat16', 'new': 'myrmidon24', 'size': [64, 64], 'from': 'rmechtex.zbd'},
        {'old': 'my_engine', 'new': 'myrmidon51', 'size': None, 'from': None}]

RUN_JS = r"""
const E = require(process.argv[1]), PICTURES = JSON.parse(process.argv[2]);
const out = JSON.parse(require('fs').readFileSync(0, 'utf8')).map((c) => {
  const w = c.world, before = JSON.stringify(w), a = c.args;
  try {
    const seen = E.vehicleTextures(w, a[0]), r = E.ownTextures(w, ...a), known = E.recognize(JSON.parse(before));
    return { kind: 'ok', seen, report: r, world: w, vehicles: E.vehiclesIn(w), text: E.picturesText(r.pictures, known), rows: E.manifestRows(r.pictures),
      steps: E.pictureSteps(PICTURES, 'c4b') };
  } catch (e) {
    if (!(e instanceof E.EditError)) return { kind: 'crashed', what: String(e) };
    return { kind: 'refused', what: e.what, unchanged: JSON.stringify(w) === before };
  }
});
process.stdout.write(JSON.stringify(out));
"""


def run_js(path, jobs):
    r = subprocess.run(['node', '-e', RUN_JS, str(path), json.dumps(SOME)], input=json.dumps(jobs), capture_output=True, text=True, timeout=600)
    if r.returncode:
        return [{'kind': 'crashed', 'what': r.stderr.strip()[-300:]}] * len(jobs)
    return json.loads(r.stdout)


def run_py(m, jobs):
    out = []
    for j in jobs:
        w = copy.deepcopy(j['world'])
        try:
            seen, known = m.vehicle_textures(w, j['args'][0]), m.recognize(w)
            r = m.own_textures(w, *j['args'])
            out.append({'kind': 'ok', 'seen': seen, 'report': r, 'world': w, 'vehicles': m.vehicles_in(w),
                        'text': m.pictures_text(r['pictures'], known), 'rows': m.manifest_rows(r['pictures']),
                        'steps': m.picture_steps(SOME, 'c4b')})
        except m.EditError as e:
            out.append({'kind': 'refused', 'what': e.what, 'unchanged': w == j['world']})
        except Exception as e:  # a break can make the code after a guard fail
            out.append({'kind': 'crashed', 'what': repr(e)})
    return json.loads(json.dumps(out))


# ---- what must hold, worked out from the worlds themselves ----

def shows(w, root):
    """Under the node named `root`, for each node: its name and, polygon by polygon, the texture (or None for a color)."""
    n = w['nodes']
    r = next(i for i, x in enumerate(n) if x['name'] == root and not x['parent_indices'])
    out, todo = [], [r]
    while todo:
        i = todo.pop(0)
        todo += n[i]['child_indices']
        m = n[i]['model_index']
        seen = []
        for p in w['models'][m]['polygons'] if m >= 0 else []:
            for pm in p['materials']:
                v = w['materials'][pm['material_index']].get('Textured')
                seen.append(v and w['textures'][v['texture_index']]['name'].rsplit('.', 1)[0])
        out.append((n[i]['name'], seen))
    return out


def judge_ok(name, before, got, vehicle, names):
    bad, w = [], got['world']
    pictures = {p['old']: p['new'] for p in got['report']['pictures']}
    if pictures != names:
        bad.append(f'{name}: the new names are {pictures}, wanted {names}')
    want = [(n, [names.get(t, t) for t in seen]) for n, seen in shows(before, vehicle)]
    if shows(w, vehicle) != want:
        bad.append(f'{name}: {vehicle} shows {shows(w, vehicle)}, wanted {want}')
    for i, n in enumerate(before['nodes']):
        if n['parent_indices'] or n['name'] == vehicle or not n['child_indices'] and n['model_index'] < 0:
            continue
        if check_gamez.node_class(n) in ('Object3d', 'World') and shows(w, n['name']) != shows(before, n['name']):
            bad.append(f'{name}: {n["name"]} doesn\'t show what it did')
    for k in ('textures', 'materials'):
        if w[k][:len(before[k])] != before[k]:
            bad.append(f'{name}: an old entry of {k} changed')
    its, todo = set(), [i for i, n in enumerate(before['nodes']) if n['name'] == vehicle and not n['parent_indices']]
    while todo:
        its.add(todo[-1])
        todo += before['nodes'][todo.pop()]['child_indices']
    for k, m in enumerate(before['models']):
        if all(i in its for i, n in enumerate(before['nodes']) if n['model_index'] == k):
            continue  # the vehicle's alone: changed where it is
        if m and dict(m, parent_count=0) != dict(w['models'][k], parent_count=0):
            bad.append(f'{name}: model {k} changed')
    if len(w['textures']) != len(before['textures']) + len(names):
        bad.append(f'{name}: {len(w["textures"]) - len(before["textures"])} new textures, wanted {len(names)}')
    for k, m in enumerate(w['models']):
        if m and m['parent_count'] != (c := sum(n['model_index'] == k for n in w['nodes'])) and \
                (k >= len(before['models']) or before['models'][k]['parent_count'] == sum(n['model_index'] == k for n in before['nodes'])):
            bad.append(f'{name}: model {k} has parent_count {m["parent_count"]}, and {c} nodes use it')
    rows = json.loads('[' + got['rows'].rstrip().rstrip(',') + ']')
    if [r['name'] for r in rows] != [p['new'] for p in got['report']['pictures'] if p['size']]:
        bad.append(f'{name}: the entries for manifest.json name {[r["name"] for r in rows]}')
    return bad


def made_up(m, js):
    jobs = [{'world': build(), 'args': args} for _, build, args, _ in CASES]
    py, got = run_py(m, jobs), run_js(js, jobs)
    bad = []
    for (name, _, args, want), j, a, b in zip(CASES, jobs, py, got):
        if a != b:
            bad.append(f'{name}: the twins differ: {a.get("what", a["kind"])} / {b.get("what", b["kind"])}')
        for g in (a, b):
            if isinstance(want, str):
                if g['kind'] != 'refused' or want not in g['what'] or not g['unchanged']:
                    bad.append(f'{name}: wanted a refusal with "{want}", got {g["kind"]} {g.get("what", "")} {g.get("unchanged", "")}')
            elif g['kind'] != 'ok':
                bad.append(f'{name}: {g["kind"]}: {g["what"]}')
            else:
                bad += judge_ok(name, j['world'], g, args[0], want)
    for g in (py[0], got[0]):  # what the form shows for the copied vehicle
        if g['kind'] != 'ok':
            continue
        seen = {t['name']: t for t in g['seen']['textures']}
        n = [x['name'] for x in jobs[0]['world']['nodes']]
        if g['seen']['source'] != 'bulldog' or [t for t in seen if seen[t]['tick']] != ['bulldog01', 'bulldog02', 'bulldog03'] or \
                seen['bulldog01']['others'] != ['bulldog', 'mobmissle'] or seen['bulldog03']['others'] != ['bulldog', 'the map'] or \
                [t for t in seen if seen[t]['wreck']] != ['bulldog01', 'tanktrak'] or not seen['tanktrak']['healthy'] or \
                [n[i] for i in g['vehicles']] != ['bulldog', 'myrmidon']:
            bad.append(f'what the form shows: {g["seen"]}, vehicles {g["vehicles"]}')
    for g in (py[0], got[0]):  # the file, its world's folder at both ends, and where each picture comes from
        s = g.get('steps', [''])
        if 'rimage' in ' '.join(s) + g.get('text', '') or 'copy of rtexture.zbd from the game\'s zbd\\c4b folder, and rmechtex.zbd' not in s[0] or \
                [x for x in s if 'to rtexture.zbd and put it in the game\'s zbd\\c4b folder' in x] != s[-2:-1] or \
                not any(x.startswith('In the rtexture folder') and 'harasser01.png as myrmidon01.png.' in x for x in s) or \
                not any('from the rmechtex folder' in x and x.endswith(': mcat16.png as myrmidon24.png.') for x in s):
            bad.append(f'the steps: {s}')
    odd = [c[0] for c in CASES].index('a modder\'s own texture')
    for g in (py[odd], got[odd]):  # a texture the page doesn't know: where to look, no entry made up
        if g['kind'] == 'ok' and ('my_engine isn\'t one of the game\'s own' not in g['text'] or 'myrmidon51' in g['rows']):
            bad.append('a modder\'s own texture: the steps don\'t say where to look, or an entry is made up')
    return bad


# ---- the game's worlds ----

COPY_PACK = r"""
const fs = require('fs'), path = require('path');
const [web, dir, out] = process.argv.slice(1);
const E = require(path.join(web, 'gamez-edit.js')), Z = require(path.join(web, 'gamez-zbd.js')), C = require(path.join(web, 'gamez-check.js'));
const files = {};
E.FILES.forEach((f) => { files[f] = fs.readFileSync(path.join(dir, f), 'utf8'); });
const w = E.worldFromFiles(files);
const r = E.copyNode(w, w.nodes.findIndex((n) => n.name === 'bulldog' && !n.parent_indices.length), 'myrmidon');
const before = JSON.parse(JSON.stringify(w)), s = E.ownTextures(w, 'myrmidon', null, null), texts = E.worldToFiles(w);
Z.load(fs.readFileSync(path.join(web, 'mech3ax-gamez.wasm'))).then((z) => {
  const b = z.pack(texts), back = z.unpack(b);
  if (out) fs.writeFileSync(out, b);
  process.stdout.write(JSON.stringify({ before, report: s, world: w, rows: E.manifestRows(s.pictures),
    errors: C.check(texts).problems.filter((p) => p.severity === 'error').map((p) => p.text),
    same: E.FILES.every((f) => JSON.stringify(JSON.parse(back[f])) === JSON.stringify(JSON.parse(texts[f]))) }));
}).catch((e) => { console.error(e); process.exit(1); });
"""


def real_worlds(m, web, game, tmp, worlds):
    bad = []
    for w in worlds:
        d = tmp / w
        if not d.is_dir():
            subprocess.run(['node', '-e', UNPACK, str(HERE / 'web'), str(game / 'zbd' / w / 'gamez.zbd'), str(d)], check=True, timeout=600)
        r = subprocess.run(['node', '-e', COPY_PACK, str(web), str(d)], capture_output=True, text=True, timeout=600)
        if r.returncode:
            bad.append(f'{w}: {r.stderr.strip()[-300:]}')
            continue
        g = json.loads(r.stdout)
        py = run_py(m, [{'world': g['before'], 'args': ['myrmidon', None, None]}])[0]
        if py['kind'] != 'ok' or py['report'] != g['report'] or py['world'] != g['world']:
            bad.append(f'{w}: the twins differ ({py.get("what", "")})')
        bad += judge_ok(w, g['before'], g, 'myrmidon', THREE)
        if g['errors'] or not g['same']:
            bad.append(f'{w}: the world check says {g["errors"][:2]}; packed and read back the same: {g["same"]}')
        n = sum(len(x) for _, x in shows(g['world'], 'myrmidon'))
        print(f'{w}: {sorted(THREE.values())}, {n} polygons of the myrmidon, the bulldog as it was')
    return bad


BREAKS = [
    (JS, "      if (its.length) users.push(i);", "      if (its.length && !isWreck(nodes[i])) users.push(i);"),
    (PY, "        if mine:\n            users.append(i)", "        if mine and not nodes[i]['name'].startswith('destroyed'):\n            users.append(i)"),
    (JS, "c = clone(models[mo]);", "c = models[mo];"),
    (JS, "      if (!byName[t].others.length) {", "      if (false) {"),
    (PY, "        if not by_name[t]['others']:", "        if False:"),
    (JS, "f.others.every(function (o) { return has(vehicles, o); })", "false"),
    (PY, "all(o in vehicles for o in f['others'])", "False"),
    (JS, "/[0-9][0-9]$/.test(t)", "false"),
    (PY, "re.search('[0-9][0-9]$', t)", "False"),
    (JS, "      if (byName[t].cycles) {", "      if (false) {"),
    (PY, "        if by_name[t]['cycles']:", "        if False:"),
    (JS, "    if (has(PICTURES.taken, start.toLowerCase())) {", "    if (false) {"),
    (PY, "    if start.lower() in PICTURES['taken']:", "    if False:"),
    (JS, "has(PICTURES.taken, vehicle) ? vehicle + '_n' : vehicle", "vehicle"),
    (PY, "vehicle + '_n' if vehicle in PICTURES['taken'] else vehicle", "vehicle"),
    (JS, "      if (n === null) n = has(rest, t) ? 21 + rest.indexOf(t) : 51;", "      if (n === null) n = 51;"),
    (PY, "n = 21 + rest.index(t) if t in rest else 51", "n = 51"),
    (JS, "while (owns(taken, named(n).toLowerCase()))", "while (owns(taken, named(n)))"),
    (PY, "while f'{start}{n:02d}'.lower() in taken:", "while False:"),
    (JS, "if (share[v] > best) {", "if (false) {"),
    (PY, "        if share > best:", "        if False:"),
    (JS, "    if (named.length) return named[0];", ""),
    (PY, "in under:\n            return v", "in under:\n            pass"),
    (PY, "    if len(textures) + len(names) > TABLE['most_textures']:", "    if False:"),
    (JS, "    if (textures.length + list.length > TABLE.most_textures) {", "    if (false) {"),
    (JS, "    if (!has(vehiclesIn(world), rootIdx)) {", "    if (false) {"),
    (PY, "    if root not in vehicles_in(world):", "    if False:"),
    (JS, "known ? 'zbd\\\\' + known + ' folder' :", "known ? 'zbd folder' :"),
    (PY, "f'zbd\\\\{known} folder' if known", "'zbd folder' if known"),
    (JS, "return { old: p[0], 'new': p[1], size: known ? PICTURES.sizes[p[0]] : null,", "return { old: p[0], 'new': p[1], size: known ? PICTURES.sizes[p[0]] : [64, 64],"),
]


def code_main(argv, game):
    m = load_python(PY)
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        bad = made_up(m, JS)
        have = (game / 'zbd' / 'c1' / 'gamez.zbd').is_file()
        if have:
            bad += real_worlds(m, HERE / 'web', game, tmp, WORLDS)
        for x in bad[:20]:
            print('FAIL', x[:600])
        print(f'{len(CASES)} made-up cases, {len(WORLDS) if have else 0} worlds: {"FAILED" if bad else "pass"}')
        if bad or '--no-breaks' in argv:
            return 1 if bad else 0
        missed = 0
        for path, old, new in BREAKS:
            assert path.read_text().count(old) == 1, f'{path.name} has {path.read_text().count(old)} of {old!r}'
            d = Path(tempfile.mkdtemp(dir=tmp))
            (d / 'web').mkdir()
            for f in ('check_gamez.py', 'edit_gamez.py', 'web/gamez-check.js', 'web/gamez-edit.js'):
                shutil.copy(HERE / f, d / f)
            at = d / path.relative_to(HERE)
            at.write_text(path.read_text().replace(old, new))
            caught = made_up(load_python(d / 'edit_gamez.py'), d / 'web' / 'gamez-edit.js')
            print(f'break {path.name}: {old.strip()[:70]!r}: {"caught: " + caught[0][:110] if caught else "MISSED"}')
            missed += not caught
        return 1 if missed else 0


# ---- --load: the pictures, as the game finds them ----

COLORS = {'myrmidon01': 0xff0000, 'myrmidon02': 0x00ff00, 'myrmidon03': 0x0000ff}  # whole in 5-6-5


def with_pictures(library, pictures, colors):
    """A texture file with the pictures first, as the steps have them: each one color, 5-6-5, no transparency."""
    count, = struct.unpack_from('<I', library, 12)
    entries, data = [], []
    more = 40 * len(pictures)
    size = 0
    for p in pictures:
        c, (w, h) = colors[p['new']], p['size']
        v = (c >> 19 & 31) << 11 | (c >> 10 & 63) << 5 | c >> 3 & 31
        entries.append(struct.pack('<32sIi', p['new'].encode(), len(library) + more + size, -1))
        data.append(struct.pack('<IHHIHH', 5, w, h, 0, 0, 0) + struct.pack('<H', v) * (w * h))
        size += len(data[-1])
    old = b''.join(struct.pack('<32sIi', n, off + more, pal) for n, off, pal in struct.iter_unpack('<32sIi', library[24:24 + 40 * count]))
    return struct.pack('<6I', 0, 1, 0, count + len(pictures), 0, 0) + b''.join(entries) + old + library[24 + 40 * count:] + b''.join(data)


LOADER = r"""
import ctypes, json, struct, sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
import test_texload as T
names, colors = list(json.loads(sys.argv[3])), json.loads(sys.argv[3])
bad = 0
stock = T.ZBD
for folder, want in ((Path(sys.argv[2]), True), (stock, False)):
    for variant in (0, 2, 3):
        gamez = Path(sys.argv[2]) / 'c1' / 'gamez.zbd'
        e = T.Emu(folder / 'c1', T.CARD)
        orig = e.run(gamez.read_bytes(), variant, 0, 1, 0)
        buf = ctypes.create_string_buffer(1 << 22)
        n = T.probe.probe_texload(str(gamez).encode(), str(folder / 'c1').encode(), str(stock).encode(), variant,
                                  0, 1, 0, 1, (ctypes.c_int32 * 4)(*T.CARD), buf, len(buf))
        same = n > 0 and buf.raw[:n] == orig
        rows = {}
        for i in range(e.i32(T.COUNT)):
            ent = e.cpu.read(T.TABLE + 40 * i, 40)
            name = ent[8:28].split(b'\0')[0].decode()
            if name in names:
                img, rec = struct.unpack_from('<II', ent)
                w, h, px = e.uploads[e.upload_of[struct.unpack('<I', e.cpu.read(rec, 4))[0]]]
                rows[name] = 'placeholder' if img == T.DEFAULT_IMAGE else px[:3].hex() if px[:4] * (w * h) == px else 'mixed'
        right = {n: (f'{c:06x}' if want else 'placeholder') for n, c in colors.items()}
        ok = rows == right and same
        bad += not ok
        print(f"  {'with the pictures' if want else 'the game as it ships'}, detail {variant}: {rows}, "
              f"the rebuild {'the same' if same else 'DIFFERS'}{'' if ok else '  FAILED'}")
sys.exit(1 if bad else 0)
"""

# Argv: tests/differential, a mod's folder, the texture detail, the colors wanted ({} for the placeholder). The original's
# code as the game runs it: 0x00516f50 (the folders), 0x00516e90 (zImage's start), then for each mission 0x0048fc6e to
# 0x0048fea9 and 0x00516f30 at its end. Only the C runtime, the options and DirectDraw are stood in for.
SEQUENCE = r"""
import json, struct, sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
import test_texload as T
from unicorn.x86_const import UC_X86_REG_EAX
mod, variant, colors = Path(sys.argv[2]), int(sys.argv[3]), json.loads(sys.argv[4])
e = T.Emu(T.ZBD / 'c1', T.CARD)
cpu, opened, rest = e.cpu, [], [0]


def host(name):  # a path the game asks for, in the mod's folder or the game's
    p = name.decode().replace('\\', '/')
    return None if p.startswith('..') else next((r / p for r in (mod, T.ZBD.parent) if (r / p).exists()), None)


def fopen(c):
    name = e.cstr(c.arg(0))
    p = host(name)
    if p is None:
        return 0
    opened.append(name.decode())
    e.files[0x100 + len(e.files)] = [p.read_bytes(), 0]
    return 0xff + len(e.files)


def splitpath(c):
    folder, _, name = e.cstr(c.arg(0)).rpartition(b'\\')
    stem, dot, ext = name.rpartition(b'.')
    for k, v in ((1, b''), (2, folder + b'\\' if folder else b''), (3, stem if dot else name), (4, dot + ext)):
        c.write(c.arg(k), v + b'\0')
    return 0


def text(s):
    a = e.alloc(len(s) + 1)
    cpu.write(a, s + b'\0')
    return a


def strtok(c):
    p, seps = c.arg(0) or rest[0], c.arg(1)
    s, seps = e.cstr(p), e.cstr(seps)
    i = len(s) - len(s.lstrip(seps))
    word = s[i:]
    n = next((k for k, b in enumerate(word) if b in seps), len(word))
    rest[0] = p + i + n + (n < len(word))
    if not word:
        return 0
    c.write(p + i + n, b'\0')
    return p + i


for slot, fn in ((0x5bb558, lambda c: 0 if host(e.cstr(c.arg(0))) else -1), (0x5bb628, fopen), (0x5bb614, splitpath),
                 (0x5bb670, lambda c: text(e.cstr(c.arg(0)))), (0x5bb608, strtok)):
    cpu.stub_import(slot, fn)
cpu.stub_function(0x597d10, lambda c: 0)  # an option's entry
cpu.stub_function(0x5abd1a, lambda c: 0)  # delete
for addr in (T.EXISTS, T.OPEN_PATH):  # the exe's own search
    del cpu.stubs[addr]
nothing = cpu.code(b'\xc3')
for slot in (0x72f378, 0x72f37c):  # DirectDraw's release
    cpu.u32(slot, nothing)
cpu.u32(0x72f348, 1)


def picture(name):  # 0x00518ee0
    cpu.call(0x518ee0, ecx=text(name))
    return cpu.uc.reg_read(UC_X86_REG_EAX) != 0


bad = 0
cpu.call(0x555cd0, ecx=64)  # zUtil's list nodes
cpu.call(0x516f50, ecx=text(b'zbd'))
cpu.call(0x516e90, ecx=0, edx=1)
gamez = (mod / 'zbd' / 'c1' / 'gamez.zbd').read_bytes()
for mission in (1, 2):
    menu = picture(b'credits_text')
    opened.clear()
    cpu.call(0x516f50, ecx=text(b'zbd;zbd\\c1'))
    cpu.call(0x576270)
    cpu.call(0x516f20)
    cpu.call(T.NEW_LIB, ecx=text(b'texture'), edx=variant, stack_args=(1,))
    cpu.call(T.NEW_LIB, ecx=text(b'mechtex'), stack_args=(1,))
    e.files[0x80] = [gamez, struct.unpack_from('<I', gamez, 0x0c)[0]]
    cpu.call(T.TEXDIR, ecx=struct.unpack_from('<I', gamez, 8)[0], edx=0x80)
    cpu.call(0x516f50, ecx=text(b'..\\data\\common\\images\\hud;zbd'))
    cpu.call(0x5190d0, count=4_000_000_000)
    rows = {}
    for i in range(e.i32(T.COUNT)):
        ent = cpu.read(T.TABLE + 40 * i, 40)
        name = ent[8:28].split(b'\0')[0].decode()
        if name.startswith('myrmidon'):
            img, rec = struct.unpack_from('<II', ent)
            w, h, px = e.uploads[e.upload_of[struct.unpack('<I', cpu.read(rec, 4))[0]]]
            rows[name] = 'placeholder' if img == T.DEFAULT_IMAGE else px[:3].hex() if px[:4] * (w * h) == px else 'mixed'
    hud = picture(b'hud_heat_bar')
    want = {n: f'{c:06x}' for n, c in colors.items()} or {n: 'placeholder' for n in rows}
    wants = 'zbd\\c1\\rtexture' + (str(variant) if variant else '') + '.zbd'
    ok = rows == want and len(rows) == 3 and menu and hud and opened[0] == wants
    bad += not ok
    print(f"  mission {mission}, detail {variant}, opened {', '.join(opened)}: {rows}, a menu's picture {menu}, the HUD's {hud}{'' if ok else '  FAILED'}")
    cpu.call(0x516f30, count=4_000_000_000)
    cpu.call(0x516f50, ecx=text(b'zbd'))
sys.exit(1 if bad else 0)
"""


def load_main(argv, game, build):
    from test_turret_load import run_test
    from test_vehicle_load import make_mod
    if not (game / 'zbd' / 'c1' / 'gamez.zbd').is_file():
        print(f'no {game}: skipped')
        return 0
    m, web = load_python(PY), HERE / 'web'
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        stock = game / 'zbd' / 'c1' / 'gamez.zbd'

        def mod_with(label, wrong=None):
            """The myrmidon in c1m2 (test_vehicle_load.py), then its own textures and pictures; `wrong` breaks one thing."""
            out = make_mod(game, tmp, label, stock)
            d = tmp / f'{label}-json'
            subprocess.run(['node', '-e', UNPACK, str(web), str(out / 'zbd' / 'c1' / 'gamez.zbd'), str(d)], check=True, timeout=600)
            w = m.world_from_files(check_gamez.read_files(d))
            before = copy.deepcopy(w)
            r = m.own_textures(w, 'myrmidon')
            if wrong == 'wreck':
                for i, n in enumerate(w['nodes']):
                    if n['name'] == 'destroyed_myrmidon':
                        for k in m.subtree(w, i):
                            w['nodes'][k]['model_index'] = before['nodes'][k]['model_index']
            if wrong == 'shared':  # the bulldog's materials changed, not copies
                new = {p['old']: next(i for i, t in enumerate(w['textures']) if t['name'] == p['new'] + '.tif') for p in r['pictures']}
                for x in w['materials']:
                    if 'Textured' in x and (o := m.file_stem(w['textures'][x['Textured']['texture_index']])) in new:
                        x['Textured']['texture_index'] = new[o]
            for n, t in m.world_to_files(w).items():
                (d / n).write_text(t)
            subprocess.run(['node', '-e', PACK_DIR, str(web), str(d), str(out / 'zbd' / 'c1' / 'gamez.zbd')], check=True, timeout=600)
            if wrong != 'pictures':
                for f in ('c1/rtexture.zbd', 'c1/rtexture2.zbd', 'c1/rtexture3.zbd') if wrong != 'rimage' else ('rimage.zbd',):
                    (out / 'zbd' / f).write_bytes(with_pictures((game / 'zbd' / f).read_bytes(), r['pictures'], COLORS))
            return out, w
        mod, w = mod_with('skin')
        failed = 0
        try:
            import unicorn  # noqa: F401
            python = [sys.executable, '-c']
            tests = str(TOP / 'tests' / 'differential')
            r = subprocess.run(python + [LOADER, tests, str(mod / 'zbd'), json.dumps(COLORS)], capture_output=True, text=True, timeout=1800)
            print(r.stdout + r.stderr[-1500:], end='')
            print(f'the original\'s loader and the rebuild\'s: {"pass" if r.returncode == 0 else "FAILED"}')
            failed += r.returncode != 0
            rimage, none = mod_with('rimage', 'rimage')[0], mod_with('none', 'pictures')[0]
            jobs = [('rtexture*.zbd', mod, v, COLORS) for v in (0, 2, 3)] + [('rimage.zbd', rimage, v, COLORS) for v in (0, 2, 3)] + \
                [('no file', none, 0, {})]
            started = [subprocess.Popen(python + [SEQUENCE, tests, str(d), str(v), json.dumps(c)], stdout=subprocess.PIPE,
                                        stderr=subprocess.STDOUT, text=True) for _, d, v, c in jobs]
            for (where, _, _, _), p in zip(jobs, started):
                said = p.communicate(timeout=1800)[0]
                print(f'  the pictures in {where}:\n{said[-1500:]}', end='')
                failed += p.returncode != 0
            r = subprocess.run(python + [SEQUENCE, tests, str(none), '0', json.dumps(COLORS)], capture_output=True, text=True, timeout=1800)
            print(f'break, no file has the pictures: {"MISSED" if r.returncode == 0 else "caught"}')
            failed += r.returncode == 0 or 'placeholder' not in r.stdout
        except ImportError:
            print('this Python has no unicorn: the original\'s loader wasn\'t run')
        got = m.vehicle_textures(w, 'myrmidon')['textures']
        os.environ.update(MW3_SKIN_WANT=' '.join(f'{n}={c:06x}' for n, c in COLORS.items()),
                          MW3_SKIN_HEALTHY=' '.join(t['name'] for t in got if t['healthy']),
                          MW3_SKIN_WRECK=' '.join(t['name'] for t in got if t['wreck']))
        test = 'mission_c1m2_vehicle_textures_headless'
        ok, out = run_test(build, mod, False, test, 'MW3_SKIN_MOD', ('--data', str(mod / 'zbd')))
        print(out.strip()[-3000:])
        print(f'{test}: {"pass" if ok else "FAILED"}')
        failed += not ok
        if failed or '--no-breaks' in argv:
            return 1 if failed else 0
        missed = 0
        for wrong in ('pictures', 'wreck', 'shared'):
            ok, out = run_test(build, mod_with(wrong, wrong)[0], wrong, test, 'MW3_SKIN_MOD')
            fails = [x.strip() for x in out.splitlines() if 'FAIL' in x or 'EXPECT' in x]
            print(f'break {wrong}: {"MISSED" if ok else "caught: " + "; ".join(fails[:4] or out.splitlines()[-3:])}')
            missed += ok
        return 1 if missed else 0


PACK_DIR = r"""
const fs = require('fs'), path = require('path');
const [web, dir, out] = process.argv.slice(1);
const Z = require(path.join(web, 'gamez-zbd.js')), files = {};
Z.FILES.forEach((f) => { files[f] = fs.readFileSync(path.join(dir, f), 'utf8'); });
Z.load(fs.readFileSync(path.join(web, 'mech3ax-gamez.wasm'))).then((z) => fs.writeFileSync(out, z.pack(files)))
  .catch((e) => { console.error(e); process.exit(1); });
"""


def main(argv):
    def arg(name, default):
        return Path(argv[argv.index(name) + 1]) if name in argv else default
    game, build = arg('--game', TOP / 'game' / 'mw3-1.2'), arg('--build', TOP / 'build')
    return load_main(argv, game, build) if '--load' in argv else code_main(argv, game)


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
