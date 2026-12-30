#!/usr/bin/env python3
"""The lines that put a new vehicle in a mission (edit_vehicle.py's mission_entry and web/vehicle-edit.js's missionEntry):
for each vehicle of each of the game's missions, the two give the same lines and words; the record is that vehicle's but
for its place, on a free node of the same route, its shown name and its signals, which it has none of; the refusals say
the same. Then steps of the page's code are switched off in turn, and the run must catch each.

    python3 tools/weapon-patch/test_vehicle_mission.py [--game GAME] [--unzbd PROGRAM]

--unzbd: the lines are also compared with what mech3ax's unzbd writes for the mission with the record in it. Skipped without the
game's files or node."""
import json
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE))
import edit_vehicle as V  # noqa: E402
import reader_zbd as R  # noqa: E402

JS = r"""
const fs = require('fs'), path = require('path');
const V = require(path.join(process.argv[1], 'vehicle-edit.js')), read = (f) => new Uint8Array(fs.readFileSync(f));
process.stdout.write(JSON.stringify(JSON.parse(fs.readFileSync(0, 'utf8')).map((j) => {
  try {
    const m = read(j.mission), top = read(j.reader);
    if (j.list) return V.missionVehicles(V.openMission(m), V.openReader(top));
    const r = V.missionEntry(m, top, j.name, j.beside);
    return [r.name, r.paste, r.text];
  } catch (e) { return 'refused: ' + e.message; }
})));
"""

BREAKS = [
    ('the mission\'s signals copied', "if (isStr(record.items[i], 'vlist'))", "if (isStr(record.items[i], 'no'))"),
    ('on top of another', 'flat(p, q) >= ROOM', 'true'),
    ('the farthest place', 'far < best.far', 'far > best.far'),
    ('the first number taken again', "while (has(names, called));", "while (false);"),
    ('the neighbor\'s name on the radar', 'pilot.items[0] = str(shown.s);', ''),
]


def new_reader(top):
    """The game's reader.zbd with a myrmidon that has the bulldog's settings, and one whose name is as long as can be."""
    r = V.open_reader(top)
    t = r['trees']['vehicle.zrd']
    k = V.pairs(t)
    for name in ('myrmidon', 'm' * V.NAME_MAX):
        e = V.copy.deepcopy(V.value_of(k, 'bulldog'))
        V.settings_of(e)['shown'][1] = 'Myrmidon II'
        k += [[R.STRING, name], e]
    return V.put_file(r['archive'], 'vehicle.zrd', t)


def with_record(b, r):
    """The mission's bytes with the record at the end of its aiv.zrd."""
    m = V.open_mission(b)
    V.pairs(m['tree']).extend([[R.STRING, r['name']], r['value']])
    return V.put_file(m['archive'], 'aiv.zrd', m['tree'])


def own_checks(m, beside, r):
    """What must hold of the record, apart from the twins agreeing."""
    bad, of = [], dict(m['records'])
    if r['name'] in of:
        bad.append(f'{r["name"]} is there already')
    old, new = of[beside][1], r['value'][1]
    at = V.place_of(new[1])
    if at not in [p for p, _ in V.route_nodes(m, of[beside]).values()]:
        bad.append(f'{at} is no node of its route')
    room = min(V.flat(at, V.place_of(x[1][1])) for x in of.values())
    if room < 30:
        bad.append(f'only {room} m from another')
    if V.value_of(new, 'vlist') or V.value_of(new, 'pilot')[1][0][1] != 'Myrmidon II':
        bad.append('its signals or its shown name')
    i = next((i for i, x in enumerate(old) if x == [R.STRING, 'vlist']), None)
    rest = old if i is None else old[:i] + old[i + 2:]
    pilot = next(i for i, x in enumerate(rest) if x == [R.STRING, 'pilot']) + 1
    if len(rest) != len(new) or any(x != y for i, (x, y) in enumerate(zip(rest, new)) if i not in (1, pilot)):
        bad.append(f'its settings aren\'t {beside}\'s')
    return bad


def run(web, game, tmp):
    zbd, top = game / 'zbd', tmp / 'reader.zbd'
    top.write_bytes(new_reader((zbd / 'reader.zbd').read_bytes()))
    reader, jobs, want, bad = V.open_reader(top.read_bytes()), [], [], []

    def add(mission, name, beside):
        jobs.append({'mission': str(mission), 'reader': str(top), 'name': name, 'beside': beside})
        try:
            r = V.mission_entry(mission.read_bytes(), top.read_bytes(), name, beside)
            want.append(([r['name'], r['paste'], r['text']], r))
        except V.EditError as e:
            want.append((f'refused: {e.what}', None))

    for f in sorted(zbd.glob('*/readerm[0-9].zbd')):
        b = f.read_bytes()
        m = V.open_mission(b)
        if V.put_file(m['archive'], 'aiv.zrd', m['tree']) != b:
            bad.append(f'{f.parent.name} {f.name}: read and written it isn\'t the same file')
        jobs.append({'list': True, 'mission': str(f), 'reader': str(top)})
        names = V.mission_vehicles(m, reader)
        want.append((names, None))
        for n in names:
            add(f, 'myrmidon', n)
    good = len(jobs)
    c1m2 = zbd / 'c1' / 'readerm2.zbd'
    again = tmp / 'again.zbd'
    again.write_bytes(with_record(c1m2.read_bytes(),
                                  V.mission_entry(c1m2.read_bytes(), top.read_bytes(), 'myrmidon', 'bulldog_01')))
    add(again, 'myrmidon', 'myrmidon_01')
    add(c1m2, 'm' * V.NAME_MAX, 'bulldog_03')
    for mission, name, beside, says in ((c1m2, 'tank9', 'bulldog_01', 'Make it first'),
                                        (c1m2, 'myrmidon', 'owens_01', 'has no vehicle named'),
                                        (c1m2, 'myrmidon', 'mobilehq_01', 'has no vehicle named'),
                                        (zbd / 'reader.zbd', 'myrmidon', 'bulldog_01', 'no aiv.zrd'),
                                        (zbd / 'c1' / 'gamez.zbd', 'myrmidon', 'bulldog_01', 'can\'t be read')):
        add(mission, name, beside)
        if says not in str(want[-1][0]):
            bad.append(f'{name} beside {beside}: {want[-1][0]}')
    if want[good][0][0] != 'myrmidon_02' or len(want[good + 1][0][0]) != V.ENTITY_MAX:
        bad.append(f'the second one is {want[good][0][0]}, the longest {want[good + 1][0][0]}')
    r = subprocess.run(['node', '-e', JS, str(web)], input=json.dumps(jobs), capture_output=True, text=True, timeout=600)
    if r.returncode:
        return [r.stderr[-400:]], jobs, want
    for j, (w, b), g in zip(jobs, want, json.loads(r.stdout)):
        what = f'{"/".join(j["mission"].split("/")[-2:])} {j.get("beside", "its vehicles")}'
        if g != w and not (isinstance(g, str) and 'can\'t be read' in g and 'can\'t be read' in str(w)):
            bad.append(f'{what}: the twins differ: {str(g)[:200]} against {str(w)[:200]}')
        elif b is not None:
            bad += [f'{what}: {x}' for x in own_checks(V.open_mission(Path(j['mission']).read_bytes()), j['beside'], b)]
    return bad, jobs, want


def main(argv):
    def arg(name):
        return argv[argv.index(name) + 1] if name in argv else None
    game = Path(arg('--game') or HERE.parents[1] / 'game' / 'mw3-1.2')
    if not (game / 'zbd' / 'reader.zbd').is_file() or not shutil.which('node'):
        print('no game files or no node: skipped')
        return 0
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        bad, jobs, want = run(HERE / 'web', game, tmp)
        if arg('--unzbd') and not bad:
            for j, (w, b) in zip(jobs, want):
                if b is None:
                    continue
                (tmp / 'u.zbd').write_bytes(with_record(Path(j['mission']).read_bytes(), b))
                subprocess.run([arg('--unzbd'), 'mw', 'reader', str(tmp / 'u.zbd'), str(tmp / 'u.zip')], check=True, capture_output=True)
                with zipfile.ZipFile(tmp / 'u.zip') as z:
                    got = json.loads(z.read(next(n for n in z.namelist() if n.split('.')[0].lower() == 'aiv')))
                got = got[0] if isinstance(got[0], list) else got
                if got[-2:] != json.loads('[' + w[1] + ']'):
                    bad.append(f'{j["mission"]} {j["beside"]}: unzbd reads another record')
            print('unzbd reads each new record as the lines to paste' if not bad else '')
        for x in bad[:20]:
            print('FAIL', x)
        print(f'{sum(b is not None for _, b in want)} places in {sum("list" in j for j in jobs)} missions: {"FAILED" if bad else "pass"}')
        if bad:
            return 1
        missed = 0
        for k, (what, a, b) in enumerate(BREAKS):
            web = tmp / f'web{k}'
            shutil.copytree(HERE / 'web', web)
            s = (web / 'vehicle-edit.js').read_text()
            assert s.count(a) == 1, a
            (web / 'vehicle-edit.js').write_text(s.replace(a, b))
            bad = run(web, game, tmp)[0]
            print(f'break, {what}: {"caught: " + bad[0][:200] if bad else "MISSED"}')
            missed += not bad
        return 1 if missed else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
