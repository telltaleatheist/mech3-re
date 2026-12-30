#!/usr/bin/env python3
"""edit_vehicle.py and web/vehicle-edit.js (BT-290) on the game's own files: the two must give the same gamez, the very
same anim.zbd and reader.zbd and the same words, for every vehicle in every world, and refuse the same things with the
same reason and nothing changed. What they give is checked on its own too: every animation and node of the game's is as
it was, the copies differ from their originals only in names, only vehicle.zrd changes in reader.zbd, the gamez check
stays quiet. Then steps are switched off, in both files or one, and the runs must catch each.

    python3 tools/weapon-patch/test_vehicle_edit.py [--game GAME] [--no-breaks] [--extra C1_GAMEZ ...]

  1. every world's anim.zbd and the game's reader.zbd read and written back: byte for byte the same;
  2. in each world, every ordinary vehicle copied, one after another into the same files (so the second finds the
     first), with reader.zbd handed on from world to world (the entries are there already from the second on);
  3. in c4b: a copy of a copy, a copy with everything set and one with a beam weapon, and every refusal;
  4. --extra: a c1 gamez.zbd already edited by other tools (an older mech3ax's, or the page's turrets), run as in 2.

GAME defaults to game/mw3-1.2 at the top of the repository; without it the test says so and passes. Needs Node 18.
"""
import copy
import hashlib
import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
WORLDS = ('c4b', 't1', 'c1', 'c2', 'c3', 'c4')
TYPES = ('ttruck', 'bulldog', 'harasser', 'striker', 'apc')
NEW = {'ttruck': 'hauler', 'bulldog': 'myrmidon', 'harasser': 'wolf2', 'striker': 'abcdefghijklmnop', 'apc': 'hound5'}

# Argv: the page's folder, the work folder (each world's five files in <world>/, jobs.json); writes <n>.anim, <n>.reader
# and jobs-js.json: for each job, each step's words or refusal, and the files' sums after each step.
RUN = r"""
const fs = require('fs'), path = require('path'), crypto = require('crypto');
const [web, dir, wasm] = process.argv.slice(1);
const G = require(path.join(web, 'gamez-edit.js')), V = require(path.join(web, 'vehicle-edit.js'));
const sum = (b) => crypto.createHash('sha256').update(b).digest('hex');
const out = [];
const Z = require(path.join(web, 'gamez-zbd.js'));
Z.load(fs.readFileSync(wasm)).then((z) => {
JSON.parse(fs.readFileSync(path.join(dir, 'jobs.json'))).forEach((job) => {
  const files = {};
  G.FILES.forEach((f) => { files[f] = fs.readFileSync(path.join(dir, job.world, f), 'utf8'); });
  const w = G.worldFromFiles(files), known = G.recognize(w), steps = [];
  let anim = new Uint8Array(fs.readFileSync(job.anim)), reader = new Uint8Array(fs.readFileSync(job.reader));
  const types = V.vehicleTypes(w, V.openReader(reader));
  job.steps.forEach((s) => {
    let said;
    try {
      const r = V.makeVehicle(w, known, s.anim ? new Uint8Array(fs.readFileSync(s.anim)) : anim,
        s.reader ? new Uint8Array(fs.readFileSync(s.reader)) : reader, s.source, s.name, s);
      anim = r.anim; reader = r.reader; said = r.text;
    } catch (e) { if (!(e instanceof G.EditError)) throw e; said = 'refused: ' + e.what; }
    steps.push([said, sum(anim), sum(reader)]);
  });
  const py = {};
  G.FILES.forEach((f) => { py[f] = fs.readFileSync(path.join(dir, job.id + '.py', f), 'utf8'); });
  fs.writeFileSync(path.join(dir, job.id + '.js.anim'), anim);
  fs.writeFileSync(path.join(dir, job.id + '.js.reader'), reader);
  const again = V.writeAnim(V.readAnim(anim));
  out.push({ types, steps, gamez: [sum(z.pack(G.worldToFiles(w))), sum(z.pack(py))], again: sum(again) === sum(anim) });
});
fs.writeFileSync(path.join(dir, 'jobs-js.json'), JSON.stringify(out));
}).catch((e) => { console.error(e); process.exit(1); });
"""

UNPACK = r"""
const fs = require('fs'), path = require('path');
const [web, zbd, out] = process.argv.slice(1);
const Z = require(path.join(web, 'gamez-zbd.js'));
Z.load(fs.readFileSync(path.join(web, 'mech3ax-gamez.wasm'))).then((z) => {
  const files = z.unpack(new Uint8Array(fs.readFileSync(zbd)));
  fs.mkdirSync(out, { recursive: true });
  Z.FILES.forEach((f) => fs.writeFileSync(path.join(out, f), files[f]));
}).catch((e) => { console.error(e); process.exit(1); });
"""


def sha(b):
    return hashlib.sha256(b).hexdigest()


def unpack(web, zbd, out):
    if not out.is_dir():
        subprocess.run(['node', '-e', UNPACK, str(web), str(zbd), str(out)], check=True, timeout=600)


LONG = 'A_Weapon_Name_Of_24_Long'


def own_weapons(V, R, top):
    """The game's reader.zbd with two weapons of a modder's own."""
    r = V.open_reader(top.read_bytes())
    t = r['trees']['weapons.zrd']
    b = V.find(t, 'BALLISTICS')[1]
    for n in ('My_Gun', LONG):
        b += [[R.STRING, n], copy.deepcopy(V.value_of(b, 'AC5'))]
    return V.put_file(r['archive'], 'weapons.zrd', t)


def refusals(game, mine):
    """Steps that must be refused, with a word of the reason."""
    return [({'source': 'bulldog', 'name': n}, w) for n, w in (
        ('', 'Give the new'), ('my_tank', 'no _'), ('Myrmidon', 'small letters'), ('2tank', 'small letters'),
        ('tänk', 'small letters'), ('abcdefghijklmnopq', '17 letters'), ('owens', 'is a mech'), ('player', 'means something'),
        ('mobilehq2', 'means something'), ('health', 'already a word'), ('basic', 'already a word'), ('apc', 'something named apc'), ('choppr01', 'turret named choppr01'),
        ('triturret9', 'turret named triturret'))] + [
        ({'source': 'mobilehq', 'name': 'base2'}, 'can\'t be copied'), ({'source': 'stealth', 'name': 'ghost'}, 'can\'t be copied'),
        ({'source': 'nothing', 'name': 'ghost'}, 'no vehicle named'),
        ({'source': 'bulldog', 'name': 'myrmidon'}, 'something named myrmidon'),
        ({'source': 'bulldog', 'name': 'tank3', 'health': 0}, 'health is a number'),
        ({'source': 'bulldog', 'name': 'tank3', 'weapon': 'ac5'}, 'no weapon named "ac5"'),
        ({'source': 'ttruck', 'name': 'tank3', 'weapon': 'AC5'}, 'carries no weapon'),
        ({'source': 'bulldog', 'name': 'tank3', 'weapon': LONG, 'reader': str(mine)}, 'can have 19'),
        ({'source': 'bulldog', 'name': 'tank3', 'shown': 'Größe'}, 'plain letters'),
        ({'source': 'bulldog', 'name': 'tank3', 'anim': str(game / 'zbd' / 'c1' / 'anim.zbd')}, 'same world'),
        ({'source': 'bulldog', 'name': 'tank3', 'anim': str(game / 'zbd' / 'reader.zbd')}, 'isn\'t an anim.zbd'),
        ({'source': 'bulldog', 'name': 'tank3', 'reader': str(game / 'zbd' / 'c1' / 'readerm2.zbd')}, 'no vehicle.zrd'),
        ({'source': 'bulldog', 'name': 'tank3', 'reader': str(game / 'zbd' / 'c1' / 'anim.zbd')}, 'can\'t be read')]


def run(here, game, tmp, worlds, full):
    """Every job with both twins of the folder `here`: a list of what's wrong."""
    code = str(here)
    for m in ('edit_vehicle', 'edit_gamez', 'check_gamez', 'reader_zbd'):
        sys.modules.pop(m, None)
    sys.path.insert(0, code)
    try:
        import check_gamez
        import edit_gamez as G
        import edit_vehicle as V
        import reader_zbd as R
    finally:
        sys.path.remove(code)
    bad, jobs, sources = [], [], {}
    top = game / 'zbd' / 'reader.zbd'
    if R.write_archive(R.read_archive(top.read_bytes())) != top.read_bytes():
        bad.append('reader.zbd read and written back isn\'t the same')
    for w in worlds:
        name, gamez = w if isinstance(w, tuple) else (w, game / 'zbd' / w / 'gamez.zbd')
        folder = name.split('-')[0]
        anim = game / 'zbd' / folder / 'anim.zbd'
        if V.write_anim(V.read_anim(anim.read_bytes())) != anim.read_bytes():
            bad.append(f'{name}: anim.zbd read and written back isn\'t the same')
        unpack(HERE / 'web', gamez, tmp / name)
        jobs.append({'id': name, 'world': name, 'anim': str(anim), 'reader': None,
                     'steps': [{'source': t, 'name': NEW[t]} for t in TYPES]})
        if name == 'c4b' and full:
            steps = [{'source': 'bulldog', 'name': 'myrmidon'}, {'source': 'myrmidon', 'name': 'lava2'},
                     {'source': 'lava2', 'name': 'third', 'shown': 'Third One', 'health': 12.3, 'weapon': 'My_Gun'},
                     {'source': 'bulldog', 'name': 'beamer', 'weapon': 'ERLaser_Large'}]
            mine = tmp / 'own-weapons.zbd'
            mine.write_bytes(own_weapons(V, R, top))
            jobs.append({'id': 'c4b-more', 'world': name, 'anim': str(anim), 'reader': str(mine), 'steps': steps,
                         'want': [None] * 3 + ['beam weapon']})
            no = refusals(game, mine)
            jobs.append({'id': 'c4b-refused', 'world': name, 'anim': str(anim), 'reader': str(top),
                         'steps': steps[:1] + [s for s, _ in no], 'want': [None] + [w for _, w in no]})
    # reader.zbd goes from world to world, so the Python twin runs first and names each job's
    reader, results = top, []
    for j in jobs:
        if j['reader'] is None:
            j['reader'] = str(reader)
        files = check_gamez.read_files(tmp / j['world'])
        w = G.world_from_files(files)
        before, anim, rd = copy.deepcopy(w['nodes']), Path(j['anim']).read_bytes(), Path(j['reader']).read_bytes()
        anim0, rd0, steps, made = anim, rd, [], []
        types = V.vehicle_types(w, V.open_reader(rd))
        for s in j['steps']:
            a, r = (Path(s['anim']).read_bytes() if 'anim' in s else anim), (Path(s['reader']).read_bytes() if 'reader' in s else rd)
            try:
                got = V.make_vehicle(w, G.recognize(w), a, r, s['source'], s['name'], s.get('shown'), s.get('health'),
                                     s.get('weapon'))
                anim, rd, said = got['anim'], got['reader'], got['text']
                made.append((s['source'], s['name']))
            except G.EditError as e:
                said = f'refused: {e.what}'
            steps.append([said, sha(anim), sha(rd)])
        out = G.world_to_files(w)
        (tmp / f'{j["id"]}.py').mkdir(exist_ok=True)
        for f in G.FILES:
            (tmp / f'{j["id"]}.py' / f).write_text(out[f])
        results.append({'types': types, 'steps': steps, 'again': True})
        for i, s in enumerate(j['steps']):
            want = j.get('want', [None] * len(steps))[i]
            said = steps[i][0]
            if (want is None or want == 'beam weapon') == said.startswith('refused: ') or want and want not in said:
                bad.append(f'{j["id"]} {s["source"]} as {s["name"]}: said "{said[:160]}"')
        bad += [f'{j["id"]}: {x}' for x in judge(check_gamez, V, R, before, w, out, anim0, anim, rd0, rd, made)]
        if 'want' not in j:
            reader = tmp / f'{j["id"]}.reader'
            reader.write_bytes(rd)
    (tmp / 'jobs.json').write_text(json.dumps(jobs))
    r = subprocess.run(['node', '-e', RUN, str(here / 'web'), str(tmp), str(HERE / 'web' / 'mech3ax-gamez.wasm')], capture_output=True, text=True, timeout=1200)
    if r.returncode:
        return bad + ['the page\'s code failed: ' + r.stderr[-400:]]
    for j, py, js in zip(jobs, results, json.loads((tmp / 'jobs-js.json').read_text())):
        if js['gamez'][0] != js['gamez'][1]:
            bad.append(f'{j["id"]}: the twins\' gamez.zbd differ')
        for k in py:
            if py[k] != js[k]:
                n = next((i for i, (p, q) in enumerate(zip(py[k], js[k])) if p != q), 0) if isinstance(py[k], list) else 0
                p, q = (py[k][n], js[k][n]) if isinstance(py[k], list) and py[k] and js[k] else (py[k], js[k])
                bad.append(f'{j["id"]}: the twins differ in {k} {n}: {str(p)[:200]} / {str(q)[:200]}')
    return bad


def judge(check_gamez, V, R, before, w, out, anim0, anim, rd0, rd, made):
    """What the files hold after the steps that were taken, whatever the code says of it."""
    bad, nodes = [], w['nodes']
    moved = [i for i, n in enumerate(before) if n != nodes[i]]
    if len(moved) > 1 or any(before[i]['data'] != 'Empty' for i in moved):
        bad.append(f'nodes of the game\'s changed: {moved[:5]}')
    problems, _ = check_gamez.check(out)
    bad += [f'the gamez check: {p["code"]} {p["text"][:120]}' for p in problems if p['severity'] == 'error'][:3]
    a, b = V.read_anim(anim0), V.read_anim(anim)
    n = len(a['defs'])
    if b['defs'][:n] != a['defs'] or a['tail'] != b['tail'] or \
            [i for i, (x, y) in enumerate(zip(a['head'], b['head'])) if x != y and not 0 <= i - (len(a['head']) - 0x3a) < 2]:
        bad.append('the game\'s own animations aren\'t as they were, or the new ones aren\'t at the end')
    roots = {}
    for i, x in enumerate(nodes):
        if not x['parent_indices'] and x['data'] != 'Empty':
            roots.setdefault(x['name'], []).append(i)

    def names_under(i):
        got = {nodes[i]['name']}
        for c in nodes[i]['child_indices']:
            got |= names_under(c)
        return got
    at = n
    for source, name in made:
        if len(roots.get(name, [])) != 1:
            bad.append(f'{name}: {len(roots.get(name, []))} models')
            continue
        tree, old = names_under(roots[name][0]), names_under(roots[source][0])
        if len(tree) != len(old) or (tree & old) & {'destroyed', 'dbase', 'part01', 'part02', 'part03', 'part04', 'part05'}:
            bad.append(f'{name}: its parts are {sorted(tree)}')
        if not {'healthy', 'target', 'support00', 'collide00'} <= tree:
            bad.append(f'{name}: a part the game asks for by name is gone')
        for d in [d for d in b['defs'] if V.text_at(d, 0x20) == source]:
            if at >= len(b['defs']):
                bad.append(f'{name}: an animation is missing')
                break
            c = b['defs'][at]
            at += 1
            texts = [0, 0x20, 0x44] + [0x13c + 0x60 * k for k in range(d[0x109])] + \
                [0x13c + 0x60 * d[0x109] + 0x28 * k for k in range(d[0x10a])]
            inside = {t + k for t in texts for k in range(32)}
            if len(c) != len(d) or any(x != y for i, (x, y) in enumerate(zip(c, d)) if i not in inside):
                bad.append(f'{name}: its copy of {V.text_at(d, 0)} differs in more than names')
            if V.text_at(c, 0) != name + V.text_at(d, 0)[len(source):] or V.text_at(c, 0x20) != name:
                bad.append(f'{name}: an animation is {V.text_at(c, 0)} on {V.text_at(c, 0x20)}')
            gone = {V.text_at(c, t) for t in texts[2:]} - tree - {''}
            if gone:
                bad.append(f'{name}: {V.text_at(c, 0)} names {sorted(gone)}, not in its model')
    if at != len(b['defs']):
        bad.append(f'{len(b["defs"]) - at} animations too many')
    x, y = R.read_archive(rd0)['entries'], R.read_archive(rd)['entries']
    if [p['name'] for p, q in zip(x, y) if (p['name'], p['data'], p['table'][8:]) != (q['name'], q['data'], q['table'][8:])] not in ([], ['vehicle.zrd']) or len(x) != len(y):
        bad.append('reader.zbd: more than vehicle.zrd changed')
    v = V.pairs(V.open_reader(rd)['trees']['vehicle.zrd'])
    for source, name in made:
        e, s = V.value_of(v, name), V.value_of(v, source)
        if not e or [z[1] for z in v[::2]].count(name) != 1:
            bad.append(f'{name}: vehicle.zrd has no entry, or two')
            continue
        m = V.settings_of(e)['motion']
        if (m[1] if m else None) != (f'{name}_move' if V.settings_of(s)['motion'] else None) or \
                m and m[1] not in [V.text_at(d, 0) for d in b['defs']]:
            bad.append(f'{name}: its motion_anim is {m}')
    return bad


# (what, [(file, text, its replacement)]): switched off in both twins, so the checks and not the comparison must see it,
# except the last, in one.
BREAKS = [
    ('the wreck\'s parts keep their names', [('edit_vehicle.py', "            parts[n] = f'{base}_{name}'", '            pass'),
                                             ('web/vehicle-edit.js', "      parts[n] = base + '_' + name;", '      partNames.pop();')]),
    ('the animations go first', [('edit_vehicle.py', "a['defs'] += [copy_def", "a['defs'][:0] = [copy_def"),
                                 ('web/vehicle-edit.js', 'a.defs = a.defs.concat(mine.map(function (d) { return copyDef(d, { anims: anims, nodes: renames }); }));',
                                  'a.defs = mine.map(function (d) { return copyDef(d, { anims: anims, nodes: renames }); }).concat(a.defs);')]),
    ('motion_anim stays the source\'s', [('edit_vehicle.py', "t['motion'][1] = want", 'pass'),
                                         ('web/vehicle-edit.js', 'if (t.motion) t.motion.s = want;', '')]),
    ('the animations keep the parts\' old names', [('edit_vehicle.py', '    for c, size in LISTS[:2]:', '    for c, size in ():'),
                                                   ('web/vehicle-edit.js', 'LISTS.slice(0, 2).forEach', '[].forEach')]),
    ('the wrong world\'s anim.zbd is taken', [('edit_vehicle.py', 'len(lost) > 20', 'False'), ('web/vehicle-edit.js', 'gone > 20', 'false')]),
    ('a turret\'s name is taken', [('edit_vehicle.py', 'if name.startswith(t):', 'if False:'),
                                   ('web/vehicle-edit.js', 'if (starts(name, t)) {', 'if (false) {')]),
    ('the page forgets the weapon', [('web/vehicle-edit.js', 'if (weapon) t.guns.forEach', 'if (false) t.guns.forEach')]),
]


def main(argv):
    game = Path(argv[argv.index('--game') + 1]) if '--game' in argv else HERE.parents[1] / 'game' / 'mw3-1.2'
    if not (game / 'zbd' / 'c1' / 'gamez.zbd').is_file():
        print(f'no {game}/zbd/c1/gamez.zbd: skipped')
        return 0
    extra = [(f'c1-extra{i}', Path(p)) for i, p in enumerate(argv[argv.index('--extra') + 1:] if '--extra' in argv else [])]
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        worlds = list(extra or WORLDS)
        bad = run(HERE, game, tmp, worlds, True)
        for x in bad[:20]:
            print('FAIL', x)
        print(f'{len(worlds)} worlds, {len(TYPES)} vehicles each: {"FAILED" if bad else "pass"}')
        if bad or extra or '--no-breaks' in argv:
            return 1 if bad else 0
        missed = 0
        for what, edits in BREAKS:
            d = Path(tempfile.mkdtemp(dir=tmp))
            for f in ('edit_vehicle.py', 'edit_gamez.py', 'check_gamez.py', 'reader_zbd.py'):
                shutil.copy(HERE / f, d / f)
            shutil.copytree(HERE / 'web', d / 'web', ignore=shutil.ignore_patterns('site', '*.wasm'))
            for f, a, b in edits:
                t = (d / f).read_text()
                assert t.count(a) == 1, f'{what}: {f} has {t.count(a)} of "{a}"'
                (d / f).write_text(t.replace(a, b))
            caught = run(d, game, tmp, ['c4b'], True)
            print(f'break, {what}: {"caught: " + caught[0][:150] if caught else "MISSED"}')
            missed += not caught
        return 1 if missed else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
