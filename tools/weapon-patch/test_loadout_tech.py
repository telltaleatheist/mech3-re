"""A loadout weapon's own tech (proxy/iforce2_proxy.c; README, A mech with the other side's weapons): the exe's own mech
reader (0x46ba40) on the game's dfn_<mech>.zrd files with "tech" put in weapon lines, with the stand-in and without.

1. The game's 19 files read exactly as by the exe alone, and the stand-in's own call on lines laid in memory.
2. Made-up loadouts (an Orion with Clan weapons, an Annihilator with four Clan UltraAC10s, a Mad Cat with Inner Sphere
   ones, a weapon the patch adds): each line gets its tech and nothing else changes. A wrong word, no word, a number, an
   empty list or a tech the weapon isn't made in gives the mech's.
3. The exe alone reads every one of those files as if "tech" weren't there.
4. What follows, in the exe's own code: each item's tons and slots, the loadout's weapon tons, its save and reload, and
   the lab's match of two items (0x44ece0).
5. The equipment lines' third word (0x46c320), by the exe alone: read, and kept for the lines after it.

    python tools/weapon-patch/test_loadout_tech.py [--breaks [WORD,WORD]]

--breaks: each of BREAKS, a change to the source, must fail 1 to 4 (the ones whose name holds a WORD, if given).

Needs what test_proxy.py and tests/differential/test_mechsave.py need (mingw, unicorn, build/'s probe library).
"""
import copy
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from unicorn import UcError
from unicorn.x86_const import UC_X86_REG_EAX

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parents[1] / 'tests' / 'differential')]
import proxy_install as pi  # noqa: E402
import reader_zbd as rz  # noqa: E402
import test_mechdef as md  # noqa: E402
import test_mechsave as ms  # noqa: E402
import test_proxy as tp  # noqa: E402

CLAN, SPHERE = 1, 2
WEAPON_VT, SLOTS, SAME = 0x5c0fc0, 0x4731b0, 0x44ece0
STOCK = md.READER.read_bytes()
INDEX = {m: i for i, m in enumerate(md.MECHS)}
S = lambda s: [rz.STRING, s]  # noqa: E731
I = lambda n: [rz.INT, n]  # noqa: E731
L = lambda *x: [rz.LIST, list(x)]  # noqa: E731


def line(name, fp, *rest, ammo=None):
    out = [S(name), S(fp), S('group'), L(I(1)), *rest]
    return L(*out, *([S('ammo'), L(I(ammo), S('part'), L(S('ltorso')))] if ammo else []))


def tech(word):
    return S('tech'), L(S(word))


def find(body, key):
    return next(i for i, x in enumerate(body) if x == S(key)) + 1


def made(mech, lines=None, equipment=None):
    """(the .zbd, where the mech's file starts): its first loadout with those weapon or equipment lines."""
    archive, at = rz.read_archive(STOCK), 0
    for e in archive['entries']:
        if e['name'] == f'dfn_{mech}.zrd':
            break
        at += len(e['data'])
    if lines is not None or equipment is not None:
        tree = rz.read_zrd(e['data'])
        top = tree[1][0][1]
        body = top[find(top, 'configurations')][1][1][1]
        if lines is not None:
            body[find(body, 'weapons')] = L(*lines)
        if equipment is not None:
            body[find(body, 'equipment')] = L(*equipment)
        e['data'] = rz.write_zrd(tree)
    return rz.write_archive(archive), at


def without_tech(lines):
    out = []
    for kind, items in copy.deepcopy(lines):
        if S('tech') in items[2:]:
            i = find(items, 'tech')
            del items[i - 1:i + 1]
        out.append([kind, items])
    return out


class Standin:
    """What the stand-in leaves in memory: its image, the exe's changed bytes and the new weapon table."""

    def __init__(self, dll, rows=None):
        m = tp.Proxied(tp.t.OFFICIAL, dll, rows)
        self.state = m.loadout_state()
        self.parts = [(m.dll_base, m.cpu.read(m.dll_base, (m.dll_end - m.dll_base + 0xfff) & ~0xfff))]
        self.parts += [(a, m.cpu.read(a, (n + 0xfff) & ~0xfff)) for a, n in m.allocs.items()]
        now = m.after()
        self.sites = {i + tp.TEXT[0]: now[i:i + 1] for i, (x, y) in enumerate(zip(m.before, now)) if x != y}

    def put(self, cpu):
        for base, image in self.parts:
            cpu.uc.mem_map(base, len(image))
            cpu.write(base, image)
        for a, b in self.sites.items():
            cpu.write(a, b)


LABS = ms.weapon_labs(STOCK)
LAB = dict(zip((n.decode() for n in ms.WEAPON_NAMES), LABS))


class Game(ms.Emulated):
    def __init__(self, data, standin=None):
        super().__init__(data, LABS)
        if standin:
            standin.put(self.cpu)

    def fitted(self, config):
        """(index, tech, tons, slots) of each of the loadout's weapons, by the exe's own functions."""
        c, out = self.cpu, []
        for it in self.items(config):
            if self.u32(it) != WEAPON_VT:
                continue
            c.u32(self.wslot, it)
            c.u32(self.wslot + 4, 1)
            c.call(self.item_tons())
            c.call(SLOTS, ecx=it)
            out.append((self.u32(it + 0x14), self.u32(it + 0x18), struct.unpack('<f', c.read(self.wslot + 8, 4))[0],
                        c.uc.reg_read(UC_X86_REG_EAX)))
        return out

    def item_tons(self):  # 0x4730e0 returns on the x87 stack
        if not hasattr(self, 'tons_thunk'):
            p = struct.pack
            self.tons_thunk = self.cpu.code(
                b'\x8b\x0d' + p('<I', self.wslot) + b'\xff\x35' + p('<I', self.wslot + 4) + b'\xb8' + p('<I', 0x4730e0) +
                b'\xff\xd0\xd9\x1d' + p('<I', self.wslot + 8) + b'\xc3')
            self.base_heap = self.cpu.heap_next
        return self.tons_thunk

    def same(self, a, b):
        self.cpu.call(SAME, ecx=a, stack_args=(b,))
        return self.cpu.uc.reg_read(UC_X86_REG_EAX) & 0xff != 0


# (mech, its lines, the techs they must get). The Annihilator and the Orion are Inner Sphere, the Mad Cat Clan.
CASES = [
    ('the Orion with Clan weapons', 'orion', [
        line('ERLaser_Large', 'firepoint01', *tech('clan')), line('GaussRifle', 'firepoint02', *tech('clan'), ammo=16),
        line('LRM20', 'firepoint03', *tech('clan'), ammo=120), line('Laser_Medium', 'firepoint04'),
        line('MGUN', 'firepoint05', *tech('sphere'), ammo=200)], [CLAN, CLAN, CLAN, SPHERE, SPHERE]),
    ('the Annihilator with four Clan UltraAC10s', 'annihilator', [
        line('UltraAC10', f'firepoint0{i}', *tech('clan'), ammo=20) for i in range(1, 5)], [CLAN] * 4),
    ('the Mad Cat with Inner Sphere weapons', 'madcat', [
        line('AC20', 'firepoint01', *tech('sphere'), ammo=10), line('ERPPC', 'firepoint02', *tech('sphere')),
        line('ERPPC', 'firepoint03')], [SPHERE, SPHERE, CLAN]),
    ('a tech the weapon lacks', 'orion', [
        line('AC20', 'firepoint01', *tech('clan'), ammo=10), line('TAG', 'firepoint02', *tech('clan'))], [SPHERE] * 2),
    ('a tech the weapon lacks, a Clan mech', 'madcat', [
        line('UltraAC20', 'firepoint01', *tech('sphere'), ammo=10)], [CLAN]),
    ('words that are no tech', 'orion', [
        line('ERPPC', 'firepoint01', *tech('inner')), line('ERPPC', 'firepoint02', *tech('Clan')),
        line('ERPPC', 'firepoint03', *tech('')), line('ERPPC', 'firepoint04', S('tech'), L()),
        line('ERPPC', 'firepoint05', S('tech'), L(I(1))), line('ERPPC', 'firepoint06', S('tech'), I(1)),
        line('ERPPC', 'firepoint07', S('tech')), line('ERPPC', 'firepoint08', S('tech'), L(L(S('clan')))),
        line('ERPPC', 'firepoint09', *tech('any'))], [SPHERE] * 9),
    ('a bare word, before and after the group', 'orion', [
        line('ERPPC', 'firepoint01', S('tech'), S('clan')),
        L(S('ERPPC'), S('firepoint02'), *tech('clan'), S('group'), L(I(3))),
        L(S('ERPPC'), S('firepoint03'), *tech('clan')),
        line('LRM5', 'firepoint04', *tech('clan'), *tech('sphere'), ammo=24)], [CLAN] * 4),
    ('tech inside the ammo, and as a firepoint', 'orion', [
        L(S('LRM5'), S('firepoint01'), S('group'), L(I(1)), S('ammo'), L(I(24), *tech('clan'))),
        L(S('LRM5'), S('tech'), S('clan'), S('group'), L(I(1)))], [SPHERE] * 2),
]
ROW = [dict(tp.PPC, name='PPC', tech=3)]
ROW_CASES = [('an added weapon', 'orion', [line('PPC', 'firepoint01', *tech('clan')), line('PPC', 'firepoint02')],
              [CLAN, SPHERE]),
             ('a stock weapon beside added rows', 'orion', CASES[0][2], CASES[0][3])]


def suite(dll):
    fails, out = tp.t.fails, []
    plain, rows = Standin(dll), Standin(dll, ROW)
    out += fails('the stand-in', (plain.state, rows.state), ('on', 'on'))
    read = lambda data, at, mech, s: (lambda g: g.read_whole(at, INDEX[mech]))(Game(data, s))  # noqa: E731
    if plain.state == 'on':
        out += by_hand(plain)
    for mech in md.MECHS:
        data, at = made(mech)
        out += fails(f'dfn_{mech}.zrd as it is', read(data, at, mech, plain) == read(data, at, mech, None), True)
    for what, mech, lines, want in CASES + ROW_CASES:
        added = (what, mech, lines, want) in ROW_CASES
        standin = rows if added else plain
        data, at = made(mech, lines)
        none, none_at = made(mech, without_tech(lines))
        if not added:  # the exe alone: "tech" changes nothing
            odd = what in ('words that are no tech', 'tech inside the ammo, and as a firepoint')
            if not odd:
                out += fails(f'{what}: the exe alone', read(data, at, mech, None) == read(none, none_at, mech, None), True)
            else:
                read(data, at, mech, None)  # no crash
        g = Game(data, standin)
        configs = g.stock_configs(at, INDEX[mech])
        c = configs[0]
        got = g.fitted(c)
        out += fails(f'{what}: the techs', [x[1] for x in got], want)
        for (index, t, tons, slots), entry in zip(got, lines):
            lab = LAB.get(entry[1][0][1])  # none for an added weapon here
            if lab:
                out += fails(f'{what}: {entry[1][0][1]} tons and slots', (round(tons, 3), slots),
                             (round(lab[t != CLAN], 3), lab[2 + (t != CLAN)]))
        total = struct.unpack('<f', g.fweight(c, 5))[0]
        out += fails(f'{what}: the weapons\' tons', round(total, 3), round(sum(x[2] for x in got), 3))
        items = [it for it in g.items(c) if g.u32(it) == WEAPON_VT]
        out += fails(f'{what}: which items are the same to the lab', [[g.same(a, b) for a in items] for b in items],
                     [[a[:2] == b[:2] for a in got] for b in got])
        # The dump but for the techs: put back to the mech's, it is the exe's own.
        mine = {k: g.dump_config(x) for k, x in enumerate(configs)}
        own = SPHERE if mech != 'madcat' else CLAN
        for it in g.items(c):
            if g.u32(it) == WEAPON_VT:
                g.cpu.u32(it + 0x18, own)
        reset = g.dump_config(c)
        if not added:
            e = Game(data)
            theirs = [e.dump_config(x) for x in e.stock_configs(at, INDEX[mech])]
            out += fails(f'{what}: all but the techs', [reset] + [mine[k] for k in range(1, len(mine))] == theirs, True)
        if want != [own] * len(want):
            out += fails(f'{what}: a loadout the exe would read', reset != mine[0], True)
        # Saved and loaded: the techs kept.
        g = Game(data, standin)
        c = g.stock_configs(at, INDEX[mech])[0]
        blob, before = g.save(c), g.dump_config(c)
        out += fails(f'{what}: saved and loaded', reload(g, c, blob), want)
        out += fails(f'{what}: saved unchanged', g.dump_config(c) == before, True)
    return out


def by_hand(standin):
    """The stand-in's call alone, on lines laid in memory with a tech just past where it may read."""
    g = Game(STOCK, standin)
    c = g.cpu
    site = tp.LOADOUT_CALL
    hook = site + 5 + struct.unpack('<i', c.read(site + 1, 4))[0]
    text = {}
    for w in ('ERPPC', 'firepoint01', 'tech', 'clan'):
        text[w] = c.alloc(16)
        c.write(text[w], w.encode() + b'\0')
    name, fp, key, clan = ((rz.STRING, text[w]) for w in ('ERPPC', 'firepoint01', 'tech', 'clan'))

    def items(*inside, past=()):
        p = c.alloc(8 * (len(inside) + len(past) + 2))
        c.write(p, b''.join(struct.pack('<II', *x) for x in ((rz.INT, len(inside) + 1), *inside, *past, (0, 0))))
        return p
    some = (rz.LIST, items(clan))
    out = []
    for what, node, want in (
            ('a tech', (rz.LIST, items(name, fp, key, some)), CLAN),
            ('a bare word', (rz.LIST, items(name, fp, key, clan)), CLAN),
            ('an empty list, a word past it', (rz.LIST, items(name, fp, key, (rz.LIST, items(past=(clan,))))), SPHERE),
            ('no list', (rz.LIST, items(name, fp, key, (rz.LIST, 0))), SPHERE),
            ('no text', (rz.LIST, items(name, fp, key, (rz.STRING, 0))), SPHERE),
            ('a number as the key', (rz.LIST, items(name, fp, (rz.INT, text['tech']), some)), SPHERE),
            ('no text as a key', (rz.LIST, items(name, fp, (rz.STRING, 0), some)), SPHERE),
            ('the key last, a word past it', (rz.LIST, items(name, fp, key, past=(clan,))), SPHERE),
            ('a line that is no list', (rz.STRING, items(name, fp, key, some)), SPHERE),
            ('a line with nothing', (rz.LIST, 0), SPHERE)):
        line_at, item = c.alloc(8), c.alloc(0x1c)
        c.write(line_at, struct.pack('<II', *node))
        c.write(item, struct.pack('<7I', 0, 1, 0, 0xffffffff, 0, 7, SPHERE))  # the ERPPC
        c.uc.reg_write(UC_X86_REG_EAX, item)
        c.call(hook, stack_args=(*[0] * 7, line_at))
        out += tp.t.fails(f'by hand, {what}', struct.unpack('<7I', c.read(item, 0x1c)),
                          (WEAPON_VT, 1, 0, 0xffffffff, 0, 7, want))
        out += tp.t.fails(f'by hand, {what}: EAX', c.uc.reg_read(UC_X86_REG_EAX), item)
    return out


def reload(g, c, blob):
    """The techs of the loadout's weapons after the exe's own load of what it saved."""
    cpu = g.cpu
    name = g.cstr(g.u32(c + 0x18))
    p = cpu.alloc(len(name) + 1)
    cpu.write(p, name + b'\0')
    n = cpu.alloc(0xd8)
    cpu.write(n, bytes(0xd8))
    cpu.call(ms.CONFIG_CTOR, ecx=n, stack_args=(0xffffffff, p))
    saved = g.data, g.pos
    g.data, g.pos = blob, 0
    cpu.call(ms.LOAD, ecx=n, stack_args=(ms.HANDLE,))
    g.data, g.pos = saved
    return [g.u32(it + 0x18) for it in g.items(n) if g.u32(it) == WEAPON_VT]


def equipment_word():
    """The exe alone on ("dsink" "rarm" "clan"): the tech each line gets, by its part."""
    out = []
    for what, lines, want in (
            ('a third word', [('case', 'larm'), ('case', 'rarm', 'clan'), ('case', 'ltorso'), ('case', 'rtorso', 'sphere'),
                              ('case', 'lleg')], [2, 1, 1, 2, 2]),
            ('another word', [('case', 'larm', 'inner'), ('case', 'rarm')], [3, 3]),
            ('no word', [('case', 'larm'), ('case', 'rarm')], [2, 2])):
        data, at = made('orion', equipment=[L(*map(S, x)) for x in lines])
        g = Game(data)
        c = g.stock_configs(at, INDEX['orion'])[0]
        got = [g.u32(it + 0x1c) for it in g.items(c) if ms.VT_KIND[g.u32(it)] == 3 and g.u32(it + 0x18) not in (1, 2)]
        out += tp.t.fails(f'equipment, {what}', got, want)
    return out


BREAKS = [
    ('a line that is no list read', 'if (line[0] != READ_LIST || !list) return;', 'if (!list) return;'),
    ('a line with nothing read', 'if (line[0] != READ_LIST || !list) return;', 'if (line[0] != READ_LIST) return;'),
    ('not put in', '  apply_loadout();\n', '\n'),
    ("the item's vtable lost", '"movl $0x5c0fc0, (%eax)\\n\\t"', '""'),
    ('the item lost', '"popl %eax\\n\\t"\n      "ret"', '"popl %edx\\n\\t"\n      "ret"'),
    ('another stack slot', '"movl 0x24(%esp), %ecx\\n\\t"', '"movl 0x28(%esp), %ecx\\n\\t"'),
    ('the line not checked for a list', 'v += 2;', 'v += 0;'),
    ('an empty list read', 'if (!v || v[1] < 2) return;', 'if (!v) return;'),
    ('a value that is no text read', 'if (v[0] != READ_STRING || !v[1]) return;', ''),
    ('a key that is no text read', 'if (list[2 * i] != READ_STRING || !list[2 * i + 1] || ', 'if ('),
    ('the last item read as the key', 'i + 1 < list[1]', 'i < list[1]'),
    ('the firepoint taken for the key', 'for (i = 3;', 'for (i = 2;'),
    ('the weapon not asked', 'if (tech && ((HasTechFn)WEAPON_HAS_TECH)(item[5], tech))', 'if (tech)'),
    ('a wrong word written', 'if (tech && ((HasTechFn)WEAPON_HAS_TECH)(item[5], tech))', 'if (!tech || ((HasTechFn)WEAPON_HAS_TECH)(item[5], tech))'),
    ('clan and sphere swapped', '"clan") ? 1 : same((const char*)(ULONG_PTR)v[1], "sphere") ? 2 : 0', '"clan") ? 2 : same((const char*)(ULONG_PTR)v[1], "sphere") ? 1 : 0'),
    ('sphere not known', '"sphere") ? 2 : 0', '"sphere") ? 0 : 0'),
]


def main():
    failures = equipment_word()
    print(f'equipment\'s third word, the exe alone: {"ok" if not failures else failures}')
    (tp.ROOT / 'build').mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=tp.ROOT / 'build', prefix='loadouttech') as name:
        folder = Path(name)
        pi.build(folder / 'IFORCE2.dll')
        found = suite((folder / 'IFORCE2.dll').read_bytes())
        failures += found
        print(f'loadout weapons: {len(md.MECHS)} of the game\'s files, {len(CASES) + len(ROW_CASES)} made-up loadouts: '
              f'{"ok" if not found else found[:12]}')
        if '--breaks' in sys.argv and not failures:
            source = (HERE / 'proxy' / 'iforce2_proxy.c').read_text()
            words = sys.argv[sys.argv.index('--breaks') + 1:]
            for what, old, new in BREAKS:
                if words and not any(w in what for w in words[0].split(',')):
                    continue
                if source.count(old) != 1:
                    failures.append(f'{what}: its text is there {source.count(old)} times')
                    continue
                (folder / 'broken.c').write_text(source.replace(old, new))
                subprocess.run(pi.build_command(folder / 'broken.c', HERE / 'proxy' / 'iforce2_proxy.def', folder / 'broken.dll'),
                               check=True, capture_output=True)
                try:
                    found = suite((folder / 'broken.dll').read_bytes())
                except (UcError, KeyError, struct.error, ValueError, AssertionError, IndexError) as e:
                    found = [repr(e)]
                print(f'  {what}: {found[0] if found else "NOT CAUGHT"}'[:170])
                if not found:
                    failures.append(what)
    print('FAILED' if failures else 'all good', *failures[:12], sep='\n  ')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
