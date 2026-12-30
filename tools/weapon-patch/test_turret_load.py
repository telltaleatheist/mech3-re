#!/usr/bin/env python3
"""The page's turrets as the rebuild loads them (BT-165): c1's gamez.zbd with rbunk's ready-made guns, packed by the
page's wasm, and the game's reader.zbd with their entries added by the turret table's code, are put in a folder that
mw3tests' mission_c1_bunker_turrets_headless mounts in front of the game (MW3_TURRET_MOD). That test loads c1m1 and
checks each gun is a turret, active, with its own centroid and target made under it and its parts untouched, that it
goes quiet when its bunker's healthy part goes, and that the bunker's own parts are the ones the game finds; its
target marker and centroid are at its gun's height, its AiTarget height 9.2, and the player's mech can see it.

Then the folder is made wrong in turn (the free slots starting at the first gun, the guns put first under the bunker,
DEACTIVATE naming another part, the boxes without bbox_model) and the test must fail on each. (The page's wasm writes the chain itself, from the
head to the last free slot's link past the list, so the written file's head is put on the first gun, the gun's link
on to the old head: the load's first new node takes the gun's slot.)

    python3 tools/weapon-patch/test_turret_load.py [--game GAME] [--build BUILD] [--no-breaks] [--tower | --arm]

--tower does the same for c1m4's naval laser towers (lastower's ready-made lasers, mw3tests'
mission_c1m4_tower_turrets_headless, MW3_TOWER_MOD), each with its gun and the gun's matrix set (the aim reads it with
no null check in the exe); its breaks name a gun that isn't there, put the centroid level with the arm's top (nothing
sees it) and drop bbox_model.

--arm: the same towers with their arms then made to turn (BT-293), mw3tests' mission_c1m4_tower_arm_headless: raised as
in the stock model until the first aim, then turned at the player, shots on the player, a line down through the arm
meeting it where it is and not where it was; lastower01 destroyed by hits on the arm, lastower02 by hits on the plinth,
the arms gone with them and the other turrets on; and a healthy part hidden by hand. And
tower_arm_takes_an_older_save_headless: a save made without the turning arm, lastower01 destroyed in it. The breaks put
the gun beside the healthy part, the healthy part first, the arm on a part that doesn't turn, and the gun level at rest.

GAME defaults to game/mw3-1.2 at the top of the repository, BUILD to build. Runs mw3tests under run_capped.py with no
sound, the right folder through the test ledger; every file it makes goes to a temporary folder. The game's files are read, never changed.
"""
import json
import struct
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOP = HERE.parents[1]
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE))
import check_gamez  # noqa: E402
import edit_gamez  # noqa: E402

TEST = 'mission_c1_bunker_turrets_headless'

MOD_RUN = r"""
const fs = require('fs'), path = require('path');
const [web, dir, reader, out] = process.argv.slice(1);
const Z = require(path.join(web, 'gamez-zbd.js')), T = require(path.join(web, 'turret-edit.js'));
const files = {};
Z.FILES.forEach((f) => { files[f] = fs.readFileSync(path.join(dir, f), 'utf8'); });
const entries = JSON.parse(fs.readFileSync(path.join(dir, 'entries.json'), 'utf8'));
Z.load(fs.readFileSync(path.join(web, 'mech3ax-gamez.wasm'))).then((z) => {
  fs.mkdirSync(path.join(out, 'zbd', 'c1'), { recursive: true });
  fs.writeFileSync(path.join(out, 'zbd', 'c1', 'gamez.zbd'), z.pack(files));
  fs.writeFileSync(path.join(out, 'zbd', 'reader.zbd'), T.addToReader(new Uint8Array(fs.readFileSync(reader)), entries).bytes);
}).catch((e) => { console.error(e); process.exit(1); });
"""

UNPACK_RUN = r"""
const fs = require('fs'), path = require('path');
const [web, zbd, out] = process.argv.slice(1);
const Z = require(path.join(web, 'gamez-zbd.js'));
Z.load(fs.readFileSync(path.join(web, 'mech3ax-gamez.wasm'))).then((z) => {
  const files = z.unpack(new Uint8Array(fs.readFileSync(zbd)));
  fs.mkdirSync(out, { recursive: true });
  Z.FILES.forEach((f) => fs.writeFileSync(path.join(out, f), files[f]));
}).catch((e) => { console.error(e); process.exit(1); });
"""


def make_mod(game, tmp, label, wrong=None, spec='rbunk', arm=False):
    """The folder to mount: `spec`'s ready-made guns, or with one thing made wrong; `arm`: the towers' arms then turned
    by the edit for towers made turrets before."""
    stock = tmp / 'c1'
    if not stock.is_dir():
        subprocess.run(['node', '-e', UNPACK_RUN, str(HERE / 'web'), str(game / 'zbd' / 'c1' / 'gamez.zbd'),
                        str(stock)], check=True, timeout=600)
    w = edit_gamez.world_from_files(check_gamez.read_files(stock))
    st = edit_gamez.turret_settings(spec)
    old_nn = len(w['nodes'])
    r = edit_gamez.make_turrets(w, spec, st['shape'], st['slits'], None, None, None, 1, st['at'],
                                56.0 if wrong == 'atgun' else None)  # a tower's gun level with the arm's top
    if arm:
        edit_gamez.turn_arms(w, spec)
    for t in [i for i, n in enumerate(w['nodes']) if arm and n['name'] in ('lastower01', 'lastower02')]:
        n = w['nodes']
        k = n[t]['child_indices']
        h, g = k[-1], n[k[-1]]['child_indices'][0]
        inner = n[g]['child_indices'][0]
        gun = n[n[inner]['child_indices'][0]]['child_indices'][0]
        if wrong == 'outside':  # the gun beside the healthy part, not under it: the arm outlives the tower
            n[t]['child_indices'], n[h]['child_indices'], n[g]['parent_indices'] = k + [g], [], [t]
        if wrong == 'healthyfirst':  # the game finds the gun's target and centroid before the tower's
            n[t]['child_indices'] = [h] + k[:-1]
        if wrong == 'stiff':  # the arm on a part that doesn't turn
            n[inner]['model_index'], n[gun]['model_index'] = n[gun]['model_index'], -1
        if wrong == 'level':  # the gun not raised at rest
            n[gun]['data']['Object3d']['transform']['RotateTranslateScale']['rotate']['x'] = 0.0
    if wrong == 'first':
        for n in w['nodes']:
            k = n['child_indices']
            if n['name'] in ('rbunk01', 'rbunk02', 'rbunk03'):
                n['child_indices'] = k[-3:] + k[:-3]
    if wrong == 'nomodel':  # a box without bbox_model: the game's box update takes it off again
        for n in w['nodes']:
            if '_t' in str(n.get('name')) and 'flags' in n:
                n['flags']['bbox_model'] = False
    entries = [edit_gamez.turret_entry(t, st['weapon'], st['fire_rate'], st['fire_limits']) for t in r['turrets']]
    if wrong == 'nogun':  # a gun PARTS names that isn't there, as in a hand-made tower's crash
        for e in entries:
            e[1][e[1].index('PARTS') + 1] = ['turret', 'nogun', 'firepoint']
    if wrong == 'deactivate':
        for e in entries:
            e[1][e[1].index('DEACTIVATE') + 1] = [e[1][e[1].index('DEACTIVATE') + 1][0], 'dbase']
    src = tmp / f'src-{label}'
    src.mkdir()
    for k, v in edit_gamez.world_to_files(w).items():
        (src / k).write_text(v)
    (src / 'entries.json').write_text(json.dumps(entries))
    out = tmp / f'mod-{label}'
    subprocess.run(['node', '-e', MOD_RUN, str(HERE / 'web'), str(src), str(game / 'zbd' / 'reader.zbd'), str(out)],
                   check=True, timeout=600)
    if wrong == 'chain':  # the head (header +0x1c) on the first gun, its link (+0xd0) on to the old head
        z = out / 'zbd' / 'c1' / 'gamez.zbd'
        b = bytearray(z.read_bytes())
        head, = struct.unpack_from('<i', b, 0x1c)
        nodes_at, = struct.unpack_from('<i', b, 0x20)
        b[0x1c:0x20] = struct.pack('<i', old_nn)
        struct.pack_into('<I', b, nodes_at + old_nn * 0xd4 + 0xd0, head)
        z.write_bytes(bytes(b))
    return out


def run_test(build, mod, brk, test=TEST, var='MW3_TURRET_MOD', programs=('--programs', 'mw3')):
    """mw3tests' test on `mod`: (passed, output). The right folder goes through the test ledger; a break runs the
    binary straight (MW3_TEST selects the test), so its failure isn't logged against the code."""
    env = dict(os.environ, SDL_AUDIO_DRIVER='dummy')
    env[var] = str(mod)
    cap = [sys.executable, str(TOP / 'tests' / 'differential' / 'run_capped.py'), '--mem-gb', '6', '--secs', '900', '--']
    if brk:
        env['MW3_TEST'] = test
        cmd = cap + [str(build / 'mw3tests')]
    else:
        cmd = cap + [sys.executable, str(TOP / 'tools' / 'test_ledger.py'), 'run', str(build / 'mw3tests'),
                     '--tests', test, *programs]
    r = subprocess.run(cmd, capture_output=True, text=True, env=env, timeout=1000)
    return r.returncode == 0, r.stdout + r.stderr


TOWER = 'mission_c1m4_tower_turrets_headless'


def tower(game, build, tmp, argv):
    """--tower: lastower's ready-made lasers in c1m4 (mw3tests' TOWER, MW3_TOWER_MOD); the break names a gun that
    isn't there."""
    ok, out = run_test(build, make_mod(game, tmp, 'tower', spec='lastower'), None, TOWER, 'MW3_TOWER_MOD')
    print(out.strip()[-3000:])
    print(f'the towers\' lasers as the rebuild loads them: {"pass" if ok else "FAILED"}')
    if not ok or '--no-breaks' in argv:
        return 0 if ok else 1
    missed = 0
    for wrong in ('nogun', 'atgun', 'nomodel'):
        ok, out = run_test(build, make_mod(game, tmp, f'tower-{wrong}', wrong, 'lastower'), wrong, TOWER, 'MW3_TOWER_MOD')
        fails = [x for x in out.splitlines() if 'FAIL' in x or 'marker ' in x]
        print(f'break {wrong}: {"MISSED" if ok else "caught: " + "; ".join(fails[:4])}')
        missed += ok
    return 1 if missed else 0


ARM, ARM_SAVE = 'mission_c1m4_tower_arm_headless', 'tower_arm_takes_an_older_save_headless'


def arms(game, build, tmp, argv):
    """--arm: the towers' arms turning with their guns (mw3tests' ARM and ARM_SAVE, MW3_TOWER_ARM_MOD; the older save is
    made on the towers without it, MW3_TOWER_STILL_MOD)."""
    os.environ['MW3_TOWER_STILL_MOD'] = str(make_mod(game, tmp, 'still', spec='lastower'))
    right = make_mod(game, tmp, 'arm', spec='lastower', arm=True)
    good = True
    for test in (ARM, ARM_SAVE):
        ok, out = run_test(build, right, None, test, 'MW3_TOWER_ARM_MOD')
        print(out.strip()[-3000:])
        print(f'{test}: {"pass" if ok else "FAILED"}')
        good = good and ok
    if not good or '--no-breaks' in argv:
        return 0 if good else 1
    missed = 0
    for wrong, test in (('outside', ARM), ('outside', ARM_SAVE), ('healthyfirst', ARM), ('stiff', ARM), ('level', ARM)):
        mod = tmp / f'mod-arm-{wrong}'
        if not mod.is_dir():
            make_mod(game, tmp, f'arm-{wrong}', wrong, 'lastower', True)
        ok, out = run_test(build, mod, wrong, test, 'MW3_TOWER_ARM_MOD')
        fails = [x.strip() for x in out.splitlines() if 'FAIL' in x or 'EXPECT' in x]
        print(f'break {wrong}, {test}: {"MISSED" if ok else "caught: " + "; ".join(fails[:4])}')
        missed += ok
    return 1 if missed else 0


def main(argv):
    def arg(name, default):
        return Path(argv[argv.index(name) + 1]) if name in argv else default
    game, build = arg('--game', TOP / 'game' / 'mw3-1.2'), arg('--build', TOP / 'build')
    if not (game / 'zbd' / 'c1' / 'gamez.zbd').is_file():
        print(f'no {game}/zbd/c1/gamez.zbd: skipped')
        return 0
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        if '--arm' in argv:
            return arms(game, build, tmp, argv)
        if '--tower' in argv:
            return tower(game, build, tmp, argv)
        ok, out = run_test(build, make_mod(game, tmp, 'right'), None)
        print(out.strip()[-3000:])
        print(f'the ready-made guns as the rebuild loads them: {"pass" if ok else "FAILED"}')
        if not ok or '--no-breaks' in argv:
            return 0 if ok else 1
        missed = []
        for wrong in ('chain', 'first', 'deactivate', 'nomodel'):
            ok, out = run_test(build, make_mod(game, tmp, wrong, wrong), wrong)
            fails = [x for x in out.splitlines() if 'FAIL' in x or 'EXPECT' in x]
            print(f'break {wrong}: {"MISSED" if ok else "caught: " + "; ".join(fails[:4])}')
            if ok:
                missed.append(wrong)
        print(f'breaks: {"all caught" if not missed else "missed " + ", ".join(missed)}')
        return 1 if missed else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
