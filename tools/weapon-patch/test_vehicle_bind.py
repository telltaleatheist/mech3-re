#!/usr/bin/env python3
"""New vehicles as the original game's own code loads them (BT-290): Mech3.exe 1.2's world and animation readers
(0x004ff520, 0x0050a0e0) and its pass after the load (0x0050ae60, which runs each animation's reset), in Unicorn, on
each world as it ships and with every ordinary vehicle copied by edit_vehicle.py. The load finds an animation's things
by name, and one that isn't under its own node is taken from the whole world, newest first (0x00509640), so a copied
part can be taken by an animation of the game's:

  - every animation of the game's must be bound to the same nodes with the copies there;
  - every copied animation must be bound inside its own copy;
  - each copy's wreck must be hidden after the load, as each of the game's is.

Then the parts keep their names in one run, and the worlds must show it.

    python3 tools/weapon-patch/test_vehicle_bind.py [--game GAME] [--worlds c1,c2] [--no-breaks]

GAME defaults to game/mw3-1.2 at the top of the repository; the test says so and passes without it. Needs unicorn and
Node 18. About three minutes.
"""
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOP = HERE.parents[1]
sys.dont_write_bytecode = True
sys.path[:0] = [str(HERE), str(TOP / 'tests' / 'differential')]
import check_gamez  # noqa: E402
import edit_gamez  # noqa: E402
import edit_vehicle as V  # noqa: E402
from test_vehicle_edit import NEW, TYPES, UNPACK, WORLDS  # noqa: E402

POST = 0x50ae60
PACK = r"""
const fs = require('fs'), path = require('path');
const [web, dir, out] = process.argv.slice(1);
const Z = require(path.join(web, 'gamez-zbd.js')), files = {};
Z.FILES.forEach((f) => { files[f] = fs.readFileSync(path.join(dir, f), 'utf8'); });
Z.load(fs.readFileSync(path.join(web, 'mech3ax-gamez.wasm'))).then((z) => fs.writeFileSync(out, z.pack(files)))
  .catch((e) => { console.error(e); process.exit(1); });
"""


class Short:
    """A file under a short name: the exe keeps 0x80 bytes of it."""

    def __init__(self, path):
        self.path, self.name = path, f'{path.parent.name}/{path.name}'

    def read_bytes(self):
        return self.path.read_bytes()

    def __str__(self):
        return self.name


def emulated(ta):
    class Emu(ta.Emulated):
        def sprintf(self, c):  # the pass names an object after its animation too: _%s
            t = self.cstr(c.arg(1)).replace(b'%s', self.cstr(c.arg(2)))
            c.write(c.arg(0), t + b'\0')
            return len(t)
    return Emu


def bindings(ta, world, anim):
    """After the original's load: [(animation, [its nodes, as paths and numbers])], and each vehicle's wreck, shown or
    hidden: {type: bool}."""
    e = emulated(ta)()
    out = e.run(Short(world), Short(anim))
    if struct.unpack_from('<i', out)[0] != 0:
        raise RuntimeError(f'the original refused {world} and {anim}')
    u, read = e.u, e.cpu.read

    def name(p):
        return read(p, 36).split(b'\0')[0].decode('latin-1')

    def path(p):
        s = []
        while p and len(s) < 12:
            s.append(name(p))
            p = u(u(p + 0x58)) if e.i32(p + 0x54) > 0 else 0
        return '/'.join(reversed(s))
    n, base, got = struct.unpack('<h', read(ta.BLOCK + 0xa, 2))[0], u(ta.DEFS), []
    wrecks = {}
    for i in range(1, n):
        d = base + 0x13c * i
        at = [u(d + 0x40), u(d + 0x64)]
        for c, p, z in ((0x109, 0x114, 0x60), (0x10a, 0x118, 0x28)):
            at += [u(u(d + p) + z * k + 0x24) for k in range(1, read(d + c, 1)[0])]
        for k in range(read(d + 0x110, 1)[0]):
            x = u(d + 0x130) + 0x30 * k
            if read(x + 4, 1)[0] in (2, 3):
                at.append(u(x + 0x2c))
        got.append((name(d), [(path(p), e.index(p)) for p in at]))
        if got[-1][0] in TYPES or got[-1][0] in NEW.values():
            wrecks[got[-1][0]] = [p for p in at if name(p).startswith('destroyed')][0]
    # The pass after the load, without its own call of the load: it runs the reset of every animation.
    before = {t: bool(u(p + 0x24) & 4) for t, p in wrecks.items()}
    cpu = e.cpu
    cpu.uc.mem_map(0x70000000, 0x200000)  # the made-up puffers and sounds of the run above
    first = u(u(0x5ea6d0 + 4 * 13))  # list 13, the worlds
    cpu.u32(0x73f738, u(first) if first else 0)
    cpu.stub_function(0x549410, lambda c: 0)
    cpu.stub_function(0x50a0e0, lambda c: 0)
    p = e.alloc(16)
    cpu.write(p, b'anim.zrd\0')
    cpu.u32(0x73f720, 0)
    cpu.call(POST, ecx=p, count=2_000_000_000)
    return got, before, {t: bool(u(p + 0x24) & 4) for t, p in wrecks.items()}


def main(argv):
    game = Path(argv[argv.index('--game') + 1]) if '--game' in argv else TOP / 'game' / 'mw3-1.2'
    worlds = argv[argv.index('--worlds') + 1].split(',') if '--worlds' in argv else WORLDS
    if not (game / 'zbd' / 'c1' / 'gamez.zbd').is_file():
        print(f'no {game}/zbd/c1/gamez.zbd: skipped')
        return 0
    import test_anim as ta
    failed, caught = 0, 0
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        for w in worlds:
            zbd = game / 'zbd' / w
            subprocess.run(['node', '-e', UNPACK, str(HERE / 'web'), str(zbd / 'gamez.zbd'), str(tmp / w)], check=True)
            stock, _, stock_wrecks = bindings(ta, zbd / 'gamez.zbd', zbd / 'anim.zbd')
            for wrong in (False,) if '--no-breaks' in argv else (False, True):
                world = edit_gamez.world_from_files(check_gamez.read_files(tmp / w))
                anim, reader = (zbd / 'anim.zbd').read_bytes(), (game / 'zbd' / 'reader.zbd').read_bytes()
                parts, V.PARTS = V.PARTS, () if wrong else V.PARTS
                for t in TYPES:
                    r = V.make_vehicle(world, w, anim, reader, t, NEW[t])
                    anim, reader = r['anim'], r['reader']
                V.PARTS = parts
                out = tmp / f'{w}-{int(wrong)}' / w
                out.mkdir(parents=True)
                for f, text in edit_gamez.world_to_files(world).items():
                    (out / f).write_text(text)
                subprocess.run(['node', '-e', PACK, str(HERE / 'web'), str(out), str(out / 'gamez.zbd')], check=True)
                (out / 'anim.zbd').write_bytes(anim)
                got, before, wrecks = bindings(ta, out / 'gamez.zbd', out / 'anim.zbd')
                bad = []
                for (n, a), (m, b) in zip(stock, got):
                    if n != m or [p for p, _ in a] != [p for p, _ in b]:
                        x = next((p, q) for (p, _), (q, _) in zip(a, b) if p != q)
                        bad.append(f'{n} has {x[1]}, not {x[0]}')
                copies = got[len(stock):]
                outside = [n for n, a in copies if any(p != a[0][0] and not p.startswith(a[0][0] + '/') for p, _ in a)]
                shown = [t for t, on in wrecks.items() if on]
                if len(copies) != 9 or outside or any(a[0][0] not in NEW.values() for _, a in copies):
                    bad.append(f'{len(copies)} copied animations, reaching outside their copy: {outside}')
                if shown or len(wrecks) != 10 or not any(before.values()) or any(stock_wrecks.values()):
                    bad.append(f'wrecks shown after the load: {shown} of {len(wrecks)}; before the reset {before}')
                if wrong:
                    caught += bool(bad)
                    print(f'{w}, the parts\' names kept: {len(bad)} wrong' + (f', first {bad[0]}' if bad else ''), flush=True)
                else:
                    failed += bool(bad)
                    print(f'{w}: {len(stock)} of the game\'s animations and {len(copies)} copied: ' +
                          ('FAILED ' + '; '.join(bad[:3]) if bad else f'as they were; {len(wrecks)} wrecks hidden by the reset'), flush=True)
    if '--no-breaks' not in argv:
        print(f'the break: {"caught in " + str(caught) + " worlds" if caught else "MISSED"}')
        failed += not caught
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
