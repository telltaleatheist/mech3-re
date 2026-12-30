#!/usr/bin/env python3
"""web/gamez-zbd.js with web/mech3ax-gamez.wasm (mech3ax's gamez reader and writer, built by wasm/build.sh) on the
game's own worlds, against the mech3ax programs the modders use:

  1. unpack: the five JSON texts the wasm gives for each world's gamez.zbd are byte for byte what unzbd writes;
  2. round trip: packing them again gives back the very bytes of the game's gamez.zbd (and so does rezbd);
  3. edit: the page's path (wasm unpack, web/gamez-edit.js, wasm pack) gives the same bytes as edit_gamez.py's zip
     through rezbd, for each of the four operations on each world;
  4. a file that isn't a gamez.zbd, and JSON rezbd wouldn't take, give a plain error and not a crash;
  5. each step of the loader is switched off in turn and the checks must catch it.

--mechlib does the same for the mechs' models (mechlibUnpack, mechlibPack): each file the wasm gives for the game's
mechlib.zbd is byte for byte unzbd's, packing them gives back the game's file byte for byte, a missing or unreadable
model is a plain message, and its own breaks are caught.

    python3 tools/weapon-patch/test_gamez_zbd.py --game game/mw3-1.2 --unzbd PROGRAM --rezbd PROGRAM
                                                 --weapons weapons.zrd.json [--wasm FILE] [--no-breaks]
    python3 tools/weapon-patch/test_gamez_zbd.py --mechlib --game game/mw3-1.2 --unzbd PROGRAM --rezbd PROGRAM
                                                 [--wasm FILE] [--no-breaks]

unzbd and rezbd are the programs built from the same mech3ax fork commit as the wasm. Needs the game's files (read only;
nothing in them is changed), Python 3 and Node 18 or later. Every output goes to a temporary folder.
"""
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
import edit_gamez  # noqa: E402

WEB = HERE / 'web'
WORLDS = ('c1', 'c2', 'c3', 'c4', 'c4b')
OPS = {'look': ['look', 'Laser_Large'], 'texture': ['texture', 'laser_red.flt', 'wasm_tex'],
       'copy': ['copy', 'gaus_trc.flt', 'twin_trc.flt'], 'bullets': ['bullets']}

NODE_RUN = r'''
const fs = require('fs'), path = require('path');
const [web, wasm, zbd, outdir, weaponsPath] = process.argv.slice(1);
const Z = require(path.join(web, 'gamez-zbd.js')), E = require(path.join(web, 'gamez-edit.js'));
const weapons = JSON.parse(fs.readFileSync(weaponsPath, 'utf8'));
const ops = {
  look: (w) => E.weaponLook(w, weapons, 'Laser_Large'),
  texture: (w) => E.ownTexture(w, 'laser_red.flt', 'wasm_tex'),
  copy: (w) => E.copyNode(w, 'gaus_trc.flt', 'twin_trc.flt'),
  bullets: (w) => E.biggerMgBullets(w),
};
Z.load(fs.readFileSync(wasm)).then((z) => {
  const bytes = fs.readFileSync(zbd);
  const files = z.unpack(new Uint8Array(bytes));
  Z.FILES.forEach((f) => fs.writeFileSync(path.join(outdir, 'unpacked-' + f), files[f]));
  fs.writeFileSync(path.join(outdir, 'roundtrip.zbd'), z.pack(files));
  for (const [name, op] of Object.entries(ops)) {
    const world = E.worldFromFiles(files);
    op(world);
    fs.writeFileSync(path.join(outdir, 'edit-' + name + '.zbd'), z.pack(E.worldToFiles(world)));
  }
  const errors = {};
  try { z.unpack(new Uint8Array([1, 2, 3, 4])); errors.garbage = 'no error'; } catch (e) { errors.garbage = e.message; }
  try { const f = Object.assign({}, files, { 'nodes.json': '[{"name": 5}]' }); z.pack(f); errors.json = 'no error'; } catch (e) { errors.json = e.message; }
  fs.writeFileSync(path.join(outdir, 'errors.json'), JSON.stringify(errors));
}).catch((e) => { console.error(e); process.exit(1); });
'''

MECHLIB_RUN = r'''
const fs = require('fs'), path = require('path');
const [web, wasm, zbd, outdir] = process.argv.slice(1);
const Z = require(path.join(web, 'gamez-zbd.js'));
Z.load(fs.readFileSync(wasm)).then((z) => {
  const files = z.mechlibUnpack(new Uint8Array(fs.readFileSync(zbd)));
  fs.mkdirSync(path.join(outdir, 'un'));
  Object.keys(files).forEach((f) => fs.writeFileSync(path.join(outdir, 'un', f), files[f]));
  fs.writeFileSync(path.join(outdir, 'roundtrip.zbd'), z.mechlibPack(files));
  const errors = {};
  const tryPack = (f) => { try { z.mechlibPack(f); return 'no error'; } catch (e) { return e.message; } };
  const less = Object.assign({}, files); delete less['mech_madcat.flt.json'];
  errors.missing = tryPack(less);
  errors.json = tryPack(Object.assign({}, files, { 'mech_madcat.flt.json': '{"nodes": 5}' }));
  try { z.mechlibUnpack(new Uint8Array([1, 2, 3, 4])); errors.garbage = 'no error'; } catch (e) { errors.garbage = e.message; }
  fs.writeFileSync(path.join(outdir, 'errors.json'), JSON.stringify(errors));
}).catch((e) => { console.error(e); process.exit(1); });
'''


def check_mechlib(game, unzbd, rezbd, wasm, web, tmp):
    """The wasm's mechlib.zbd against unzbd and rezbd; a list of what disagreed."""
    zbd = Path(game) / 'zbd' / 'mechlib.zbd'
    out = Path(tempfile.mkdtemp(dir=tmp))
    bad = []
    r = run(['node', '-e', MECHLIB_RUN, str(web), str(wasm), str(zbd), str(out)], timeout=600)
    if r.returncode:
        return [f'mechlib: the page\'s loader failed: {r.stderr[-300:]}']
    native = out / 'native.zip'
    r = run([unzbd, 'mw', 'mechlib', str(zbd), str(native)])
    if not native.exists():
        return [f'mechlib: unzbd failed: {r.stderr[-200:]}']
    with zipfile.ZipFile(native) as z:
        want = set(z.namelist())
        got = {f.name for f in (out / 'un').iterdir()}
        if want != got:
            bad.append(f'mechlib: the wasm gives {len(got)} files, unzbd {len(want)} '
                       f'(only the wasm: {sorted(got - want)[:3]}, only unzbd: {sorted(want - got)[:3]})')
        for f in sorted(want & got):
            if z.read(f) != (out / 'un' / f).read_bytes():
                bad.append(f'mechlib: the wasm\'s {f} isn\'t what unzbd writes')
    back = out / 'native.zbd'
    run([rezbd, 'mw', 'mechlib', str(native), str(back)])
    if not back.exists() or back.read_bytes() != zbd.read_bytes():
        bad.append('mechlib: unzbd then rezbd isn\'t the game\'s mechlib.zbd, byte for byte (so the comparison is void)')
    if (out / 'roundtrip.zbd').read_bytes() != zbd.read_bytes():
        bad.append('mechlib: the wasm\'s unpack then pack isn\'t the game\'s mechlib.zbd, byte for byte')
    errors = json.loads((out / 'errors.json').read_text())
    if errors['missing'] != "mech_madcat.flt.json wasn't given":
        bad.append(f'mechlib: a model left out gave "{errors["missing"][:120]}"')
    if not errors['json'].startswith("mech_madcat.flt.json isn't what rezbd reads"):
        bad.append(f'mechlib: a model rezbd wouldn\'t read gave "{errors["json"][:120]}"')
    if errors['garbage'] in ('no error', '') or 'JSON' in errors['garbage']:  # mech3ax's message, not the loader's
        bad.append(f'mechlib: a file that isn\'t a mechlib.zbd gave "{errors["garbage"]}"')
    shutil.rmtree(out, ignore_errors=True)
    return bad


MECHLIB_BREAKS = [
    ("x.mechlib_unpack(p, bytes.length)", "x.mechlib_unpack(p, bytes.length - 1)"),
    ("names.forEach(function (f, i) { files[f] = dec.decode(out(i + 1)); });",
     "names.forEach(function (f, i) { files[f] = dec.decode(out(i)); });"),
    ("try { r = x.mechlib_pack(table, names.length); }", "try { r = x.mechlib_pack(table, names.length - 1); }"),
    ("if (r !== 0) throw new Error(message());\n          var names", "var names"),
]


def mechlib_main(game, unzbd, rezbd, wasm, argv):
    with tempfile.TemporaryDirectory() as tmp:
        bad = check_mechlib(game, unzbd, rezbd, wasm, WEB, tmp)
        ok = "unpack = unzbd, round trip = the game's file, errors plain"
        print(f'mechlib: {ok if not bad else bad}')
        if bad or '--no-breaks' in argv:
            return 1 if bad else 0
        missed = []
        for old, new in MECHLIB_BREAKS:
            src = (WEB / 'gamez-zbd.js').read_text()
            assert src.count(old) == 1, old
            d = Path(tmp) / f'break{abs(hash(old))}' / 'web'
            d.mkdir(parents=True)
            (d / 'gamez-zbd.js').write_text(src.replace(old, new))
            caught = check_mechlib(game, unzbd, rezbd, wasm, d, tmp)
            print(f'break {old[:60]!r}: {"caught: " + caught[0][:100] if caught else "MISSED"}')
            if not caught:
                missed.append(old[:60])
        print(f'breaks: {"all caught" if not missed else "missed " + "; ".join(missed)}')
        return 1 if missed else 0


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


def check_world(world, game, unzbd, rezbd, weapons, wasm, web, tmp):
    """The failures for one world with the loader found in `web`."""
    bad = []
    out = Path(tmp) / f'{world}-{web.name}-{abs(hash(str(web)))}'
    out.mkdir(parents=True)
    zbd = Path(game) / 'zbd' / world / 'gamez.zbd'
    native = out / 'native.zip'
    r = run([unzbd, 'mw', 'gamez', str(zbd), str(native)])
    if not native.exists():
        return [f'{world}: unzbd failed: {r.stderr[-200:]}']
    r = run(['node', '-e', NODE_RUN, str(web), str(wasm), str(zbd), str(out), str(weapons)], timeout=900)
    if r.returncode:
        return [f'{world}: the page\'s loader failed: {r.stderr.strip()[-300:]}']
    original = zbd.read_bytes()
    with zipfile.ZipFile(native) as z:
        for f in edit_gamez.FILES:
            if z.read(f).decode('utf-8') != (out / f'unpacked-{f}').read_text(encoding='utf-8'):
                bad.append(f'{world}: the wasm\'s {f} isn\'t what unzbd writes')
    if (out / 'roundtrip.zbd').read_bytes() != original:
        bad.append(f'{world}: wasm unpack then pack isn\'t the game\'s gamez.zbd, byte for byte')
    rt = out / 'native-rt.zbd'
    run([rezbd, 'mw', 'gamez', str(native), str(rt)])
    if not rt.exists() or rt.read_bytes() != original:
        bad.append(f'{world}: unzbd then rezbd isn\'t the game\'s gamez.zbd, byte for byte (so the comparison is void)')
    for name, op in OPS.items():
        edited = out / f'{name}.zip'
        args = list(op)
        if op[0] == 'look':
            args += ['--weapons', str(weapons)]
        r = run([sys.executable, str(HERE / 'edit_gamez.py'), str(native), '-o', str(edited)] + args)
        if r.returncode:
            bad.append(f'{world}: edit_gamez.py {name} failed: {r.stdout[-200:]}{r.stderr[-200:]}')
            continue
        # edit_gamez.py's zip also holds what-was-changed.txt; rezbd only reads the five files
        pure = out / f'{name}-pure.zip'
        with zipfile.ZipFile(edited) as zin, zipfile.ZipFile(pure, 'w', zipfile.ZIP_DEFLATED) as zout:
            for f in edit_gamez.FILES:
                zout.writestr(f, zin.read(f))
        want = out / f'{name}-native.zbd'
        r = run([rezbd, 'mw', 'gamez', str(pure), str(want)])
        if not want.exists():
            bad.append(f'{world}: rezbd refused the {name} edit: {r.stderr[-200:]}')
            continue
        if (out / f'edit-{name}.zbd').read_bytes() != want.read_bytes():
            bad.append(f'{world}: the page\'s {name} edit gives other bytes than edit_gamez.py through rezbd')
    errors = json.loads((out / 'errors.json').read_text())
    if errors['garbage'] == 'no error' or not errors['garbage']:
        bad.append(f'{world}: a file that isn\'t a gamez.zbd gave "{errors["garbage"]}", not an error message')
    if errors['json'] == 'no error' or 'nodes.json' not in errors['json']:
        bad.append(f'{world}: nodes.json that isn\'t what rezbd reads gave "{errors["json"]}"')
    shutil.rmtree(out, ignore_errors=True)
    return bad


BREAKS = [
    ("x.gamez_unpack(p, bytes.length)", "x.gamez_unpack(p, bytes.length - 1)"),
    ("FILES.forEach(function (f, i) { files[f] = dec.decode(out(i)); });",
     "FILES.forEach(function (f, i) { files[f] = dec.decode(out((i + 1) % 5)); });"),
    ("view.setUint32(table + 8 * i + 4, b.length, true);", "view.setUint32(table + 8 * i + 4, b.length - 1, true);"),
    ("if (r !== 0) throw new Error(message());\n          var bytes = out(0);", "var bytes = out(0);"),
]


def main(argv):
    def arg(name, default=None):
        return argv[argv.index(name) + 1] if name in argv else default
    game, unzbd, rezbd, weapons = arg('--game'), arg('--unzbd'), arg('--rezbd'), arg('--weapons')
    wasm = arg('--wasm', str(WEB / 'mech3ax-gamez.wasm'))
    if '--mechlib' in argv and game and unzbd and rezbd:
        return mechlib_main(game, unzbd, rezbd, wasm, argv)
    if not (game and unzbd and rezbd and weapons):
        print(__doc__)
        return 2
    failures = []
    with tempfile.TemporaryDirectory() as tmp:
        for world in WORLDS:
            bad = check_world(world, game, unzbd, rezbd, weapons, wasm, WEB, tmp)
            ok = "unpack = unzbd, round trip = the game's file, 4 edits = rezbd, errors plain"
            print(f'{world}: {ok if not bad else bad}')
            failures += bad
        print(f'{len(WORLDS)} worlds: {"all agree" if not failures else f"{len(failures)} failures"}')
        if failures or '--no-breaks' in argv:
            return 1 if failures else 0
        missed = []
        for old, new in BREAKS:
            src = (WEB / 'gamez-zbd.js').read_text()
            assert old in src, old  # mechlibPack, further down, repeats two of them
            d = Path(tmp) / f'break{abs(hash(old))}' / 'web'
            d.mkdir(parents=True)
            for f in ('gamez-zbd.js', 'gamez-edit.js', 'gamez-check.js'):
                shutil.copy(WEB / f, d / f)
            (d / 'gamez-zbd.js').write_text(src.replace(old, new, 1))
            caught = check_world('c4b', game, unzbd, rezbd, weapons, wasm, d, tmp)  # the smallest world
            print(f'break {old[:60]!r}: {"caught, " + str(len(caught)) + " failing" if caught else "MISSED"}')
            if not caught:
                missed.append(old[:60])
        print(f'breaks: {"all caught" if not missed else "missed " + "; ".join(missed)}')
        return 1 if missed else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
