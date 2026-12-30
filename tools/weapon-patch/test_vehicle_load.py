#!/usr/bin/env python3
"""The page's new vehicle as the rebuild plays it (BT-290): c1 with a copy of the bulldog, made by web/vehicle-edit.js
and packed by the page's wasm, in a folder two of mw3tests' tests mount in front of the game (MW3_VEHICLE_MOD):

  mission_c1m2_new_vehicle_headless       c1m2 with the lines the page gives to paste (bulldog_01's route): the myrmidon
                                          has its health and weapon, its wreck hidden, it drives its route, fires, hits the player, and killed shows its own wreck and
                                          nobody else's; a bulldog killed after it still shows its own
  new_vehicle_takes_an_older_save_headless  a save made on the game's own files is read on the changed ones

Then the folder is made wrong in turn and the test must fail on each: the animations' names for the parts left as they
were, the bulldog's own motion_anim, the free slots starting at the copy, and (the save) the new animations put first.

    python3 tools/weapon-patch/test_vehicle_load.py [--game GAME] [--build BUILD] [--no-breaks] [--gamez FILE]

--gamez: a c1 gamez.zbd edited by other tools to start from. Every file made goes to a temporary folder; the game's are
read, never changed. mw3tests runs under run_capped.py with no sound, the right folder through the test ledger.
"""
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOP = HERE.parents[1]
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE))
import edit_vehicle as V  # noqa: E402
import reader_zbd as R  # noqa: E402
from test_turret_load import run_test  # noqa: E402

TESTS = ('mission_c1m2_new_vehicle_headless', 'new_vehicle_takes_an_older_save_headless')
WANT = {'weapon': 'AC5', 'health': 44}

MAKE = r"""
const fs = require('fs'), path = require('path');
const [web, gamez, zbd, out, want] = process.argv.slice(1);
const G = require(path.join(web, 'gamez-edit.js')), V = require(path.join(web, 'vehicle-edit.js'));
const read = (f) => new Uint8Array(fs.readFileSync(f));
require(path.join(web, 'gamez-zbd.js')).load(read(path.join(web, 'mech3ax-gamez.wasm'))).then((z) => {
  const w = G.worldFromFiles(z.unpack(read(gamez)));
  const r = V.makeVehicle(w, G.recognize(w), read(path.join(zbd, 'c1', 'anim.zbd')), read(path.join(zbd, 'reader.zbd')),
    'bulldog', 'myrmidon', JSON.parse(want));
  fs.mkdirSync(path.join(out, 'zbd', 'c1'), { recursive: true });
  fs.writeFileSync(path.join(out, 'zbd', 'c1', 'gamez.zbd'), z.pack(G.worldToFiles(w)));
  fs.writeFileSync(path.join(out, 'zbd', 'c1', 'anim.zbd'), r.anim);
  fs.writeFileSync(path.join(out, 'zbd', 'reader.zbd'), r.reader);
}).catch((e) => { console.error(e); process.exit(1); });
"""


def make_mod(game, tmp, label, gamez, wrong=None):
    import json
    out, zbd = tmp / f'mod-{label}', game / 'zbd'
    subprocess.run(['node', '-e', MAKE, str(HERE / 'web'), str(gamez), str(zbd), str(out), json.dumps(WANT)],
                   check=True, timeout=600)
    mission = (zbd / 'c1' / 'readerm2.zbd').read_bytes()  # with the lines the page gives to paste
    entry = V.mission_entry(mission, (out / 'zbd' / 'reader.zbd').read_bytes(), 'myrmidon', 'bulldog_01')
    m = V.open_mission(mission)
    V.pairs(m['tree']).extend([[R.STRING, entry['name']], entry['value']])
    (out / 'zbd' / 'c1' / 'readerm2.zbd').write_bytes(V.put_file(m['archive'], 'aiv.zrd', m['tree']))
    anim, reader, world = out / 'zbd' / 'c1' / 'anim.zbd', out / 'zbd' / 'reader.zbd', out / 'zbd' / 'c1' / 'gamez.zbd'
    if wrong == 'parts':
        b = V.read_anim(anim.read_bytes())
        back = {f'{p}_myrmidon': p for p in V.PARTS}
        b['defs'] = [V.copy_def(d, {'anims': {}, 'nodes': back}) for d in b['defs']]
        anim.write_bytes(V.write_anim(b))
    if wrong == 'first':  # the copies before the game's own: every place a save names is two off
        b = V.read_anim(anim.read_bytes())
        b['defs'] = b['defs'][:1] + b['defs'][-2:] + b['defs'][1:-2]
        anim.write_bytes(V.write_anim(b))
    if wrong == 'motion':
        t = V.open_reader(reader.read_bytes())
        v = t['trees']['vehicle.zrd']
        V.settings_of(V.value_of(V.pairs(v), 'myrmidon'))['motion'][1] = 'bulldog_move'
        reader.write_bytes(V.put_file(t['archive'], 'vehicle.zrd', v))
    if wrong == 'chain':  # the head (header +0x1c) on the copy's first node, as an appended node without the relink
        b = bytearray(world.read_bytes())
        struct.pack_into('<i', b, 0x1c, 9560)
        world.write_bytes(bytes(b))
    return out



def main(argv):
    import os

    def arg(name, default):
        return Path(argv[argv.index(name) + 1]) if name in argv else default
    game, build = arg('--game', TOP / 'game' / 'mw3-1.2'), arg('--build', TOP / 'build')
    gamez = arg('--gamez', game / 'zbd' / 'c1' / 'gamez.zbd')
    if not gamez.is_file():
        print(f'no {gamez}: skipped')
        return 0
    os.environ.update(MW3_VEHICLE_WEAPON=WANT['weapon'], MW3_VEHICLE_HEALTH=str(WANT['health']), MW3_VEHICLE_BULLDOGS='4')
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        mod, failed = make_mod(game, tmp, 'right', gamez), 0
        # Another gamez isn't the ledger's to remember: it runs straight, like a break.
        for t in TESTS[:1] if '--gamez' in argv else TESTS:
            ok, out = run_test(build, mod, '--gamez' in argv, t, 'MW3_VEHICLE_MOD', ())
            print(out.strip()[-3500:])
            print(f'{t}: {"pass" if ok else "FAILED"}')
            failed += not ok
        if failed or '--no-breaks' in argv or '--gamez' in argv:
            return 1 if failed else 0
        missed = 0
        for wrong, t in (('parts', 0), ('motion', 0), ('chain', 0), ('first', 1)):
            ok, out = run_test(build, make_mod(game, tmp, wrong, gamez, wrong), wrong, TESTS[t], 'MW3_VEHICLE_MOD')
            fails = [x for x in out.splitlines() if 'FAIL' in x or 'EXPECT' in x]
            print(f'break {wrong}: {"MISSED" if ok else "caught: " + "; ".join(fails[:4] or out.splitlines()[-3:])}')
            missed += ok
        return 1 if missed else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
