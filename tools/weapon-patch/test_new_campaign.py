"""A new campaign's mech (proxy/iforce2_proxy.c; README, Mission 1 without a mech): the exe's own
constructor 0x4345a0 (operation 1, mission 1), its store, its ring of 16 texts and its mech reader on the Bushwacker's
real dfn_bushwacker.zrd with more skins and loadouts put in, with the stand-in and without.

1. The stand-in, 8 to 40 skins, the file not read yet or read before: one Bushwacker, its "Primary" loadout's items, the
   starting ammunition, and nothing else, the same as the exe's own with the file read before.
2. The exe alone with the file not read: no Bushwacker from 16 skins on, and another loadout's items when the 16th text
   is a loadout's name, which is what the stand-in puts right.
3. Another campaign mission starts with an empty store and reads no file.

    python tools/weapon-patch/test_new_campaign.py [--breaks]

--breaks: each of BREAKS, a change to the source, must fail 1 to 3.

Needs what test_proxy.py and tests/differential/test_mechdef.py need (mingw, unicorn, build/'s probe library).
"""
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from unicorn import UcError
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBP, UC_X86_REG_EBX, UC_X86_REG_EDI, UC_X86_REG_ESI,
                               UC_X86_REG_ESP)

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parents[1] / 'tests' / 'differential')]
import proxy_install as pi  # noqa: E402
import reader_zbd as rz  # noqa: E402
import test_mechdef as md  # noqa: E402
import test_proxy as tp  # noqa: E402
from original import STACK_TOP  # noqa: E402

CAMPAIGN, MECH_DEF, LOAD_DEF, FORMAT, HAS_MECH = 0x4345a0, 0x4846a0, 0x46b7a0, 0x575fd0, 0x409f00
SLOT = 0x5e60b0 + 3 * 0x3c  # the Bushwacker's definition once read
NEW, DELETE, CS_CTOR, CS_DTOR = 0x5abd26, 0x5abd1a, 0x5abdb0, 0x5abda4
PRIMARY = 0xf20
KINDS = {0x5bc160: 'mech', **{vt: {1: 'weapon', 2: 'ammo', 3: 'equipment'}[k] for vt, k in md.VT_KIND.items()}}
STOCK = md.READER.read_bytes()
ESP = -0x1000  # where a call starts, its arguments popped
LEFT = [0x1111, 0x2222, 0x3333, 0x4444]
REGS = (UC_X86_REG_EBX, UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP)


def made_reader(skins=8, loadouts=1):
    """(the .zbd, where the file starts): the Bushwacker with that many named skins, and that many loadouts with a
    MSG_ name, each new one without weapons."""
    archive, at = rz.read_archive(STOCK), 0
    for e in archive['entries']:
        if e['name'] == 'dfn_bushwacker.zrd':
            break
        at += len(e['data'])
    tree = rz.read_zrd(e['data'])
    top = tree[1][0][1]
    get = lambda key: top[next(i for i, x in enumerate(top) if x == [rz.STRING, key]) + 1][1]  # noqa: E731
    names, configs = get('skins'), get('configurations')
    for i in range(8, skins):
        names += [[rz.STRING, f'MSG_SKIN_X{i}'], names[3]]
    bare = [rz.LIST, [x for x in configs[1][1]]]
    weapons = next(i for i, x in enumerate(bare[1]) if x == [rz.STRING, 'weapons'])
    del bare[1][weapons:weapons + 2]
    for i in range(1, loadouts):
        configs += [[rz.STRING, f'MSG_CONFIG_X{i}'], bare]
    e['data'] = rz.write_zrd(tree)
    return rz.write_archive(archive), at


class Game(md.Emulated):
    """The exe with the Bushwacker's file one call away, as 0x46b7a0 finds it, and the stand-in's memory if given."""

    def __init__(self, data, at, standin=None):
        super().__init__(data)
        c = self.cpu
        self.configs(at, 3, 0)  # puts in its stubs
        c.stub_function(md.LOAD_SAVED, lambda c: 0)  # the player's saved loadouts
        del c.stubs[md.MSG_TEXT]  # the exe's own, with its 16 texts
        self.texts, self.ids, self.asked = {PRIMARY: b'Primary'}, {b'MSG_CONFIG_PRIMARY': PRIMARY}, 0
        c.stubs[self.msg_hook] = (self.text_id, 0)
        c.stub_function(FORMAT, self.text)
        c.stub_function(NEW, lambda c: c.alloc(max(c.arg(0), 1)))
        c.stub_function(DELETE, lambda c: 0)
        empty = c.alloc(4)
        c.write(empty, bytes(4))
        c.stub_function(CS_CTOR, lambda c: (c.u32(c.ecx, empty), c.ecx)[1])
        c.stub_function(CS_DTOR, lambda c: 0)
        self.base_heap = c.heap_next
        self.load(at)
        c.u32(md.MSG_HOOK, self.msg_hook)
        self.reports = []
        c.call(md.LIST_INIT)
        dfn = c.alloc(0x1a8)
        c.write(dfn, bytes(0x1a8))
        c.call(md.DFN_CTOR, ecx=dfn, stack_args=(3, self.root))
        rel = struct.pack('<i', md.READ_DFN - (LOAD_DEF + 10))
        c.write(LOAD_DEF, b'\xb9' + struct.pack('<I', dfn) + b'\xe8' + rel + b'\xb8' + struct.pack('<I', dfn) + b'\xc3')
        c.u32(SLOT, 0)
        if standin:
            c.uc.mem_map(standin.base, standin.size)
            c.write(standin.base, standin.image)
            for a, b in standin.sites.items():
                c.write(a, b)

    def text_id(self, c):
        key = self.cstr(c.arg(0))
        if key.startswith(b'MSG_') and key not in self.ids:
            self.ids[key] = 0x2000 + len(self.ids)
            self.texts[self.ids[key]] = key[4:]
        return self.ids.get(key, 0)

    def text(self, c):
        self.asked += 1
        s = self.texts[c.arg(2)]
        c.write(c.arg(0), s + b'\0')
        return len(s)

    def new_campaign(self, op=1, mission=1):
        """What the constructor leaves: the store's items, and the registers and stack."""
        c, u = self.cpu, self.u32
        game, pilot = c.alloc(200), c.alloc(64)
        c.write(pilot, bytes(64))
        for r, v in zip(REGS, LEFT):
            c.uc.reg_write(r, v)
        c.call(CAMPAIGN, ecx=game, stack_args=(pilot, op, mission))
        kept = [c.uc.reg_read(r) for r in REGS], c.uc.reg_read(UC_X86_REG_ESP) - STACK_TOP
        items, sentinel = {}, u(game + 8 + 8)
        node = u(sentinel)
        while node != sentinel:
            it = u(node + 8)
            kind = KINDS[u(it)]
            what = u(it + 0x14) if kind != 'equipment' else (u(it + 0x18), u(it + 0x1c))
            items[kind, what] = items.get((kind, what), 0) + u(it + 4)
            node = u(node)
        c.call(HAS_MECH, ecx=game + 8, stack_args=(3,))
        return items, c.uc.reg_read(UC_X86_REG_EAX) != 0, kept


class Standin:
    def __init__(self, dll):
        m = tp.Proxied(tp.t.OFFICIAL, dll)
        self.state = m.campaign_state()
        self.base, self.size = m.dll_base, (m.dll_end - m.dll_base + 0xfff) & ~0xfff
        self.image = m.cpu.read(self.base, self.size)
        self.sites = {a: m.cpu.read(a, 1) for a in tp.CAMPAIGN_REL}


CASES = [(8, 1), (15, 1), (16, 1), (19, 1), (20, 1), (40, 1), (8, 7), (8, 8), (8, 9), (15, 5), (20, 5)]


def suite(dll):
    fails, out = tp.t.fails, []
    standin = Standin(dll)
    out += fails('the stand-in', standin.state, 'on')
    want = None
    for skins, loadouts in CASES:
        data, at = made_reader(skins, loadouts)
        what = f'{skins} skins, {loadouts} named loadouts'
        lost = skins >= 16
        wrong = skins < 15 and skins + loadouts >= 16  # with 15 skins the 16th text is "Primary" itself
        for read in (1, 0):
            for patch in (None, standin):
                g = Game(data, at, patch)
                if read:
                    g.cpu.call(MECH_DEF, ecx=3)
                items, has, kept = g.new_campaign()
                if want is None:  # the stock file, read before, the exe alone
                    want = items
                    ammo = {k: n for k, n in items.items() if k[0] == 'ammo'}
                    out += fails('the stock store: mechs', items.get(('mech', 3)), 1)
                    out += fails('the stock store: weapons', sum(n for k, n in items.items() if k[0] == 'weapon'), 12)
                    out += fails("the stock store: the starting ammunition", [ammo.get(('ammo', k), 0) >= n for k, n in
                                                                             ((0x11, 750), (0x15, 4000), (2, 1000))], [True] * 3)
                case = f'{what}, file {"read before" if read else "not read"}, {"the stand-in" if patch else "the exe alone"}'
                out += fails(f'{case}: registers and stack', kept, (LEFT, ESP))
                if patch or read or not (lost or wrong):
                    out += fails(f'{case}: the store', items, want)
                    out += fails(f'{case}: a Bushwacker', has, True)
                elif lost:
                    out += fails(f'{case}: a Bushwacker', (has, ('mech', 3) in items), (False, False))
                else:
                    out += fails(f'{case}: a Bushwacker', has, True)
                    out += fails(f'{case}: another loadout', items != want, True)
    data, at = made_reader(20)
    for patch in (None, standin):
        for op, mission in ((1, 2), (2, 1), (4, 6)):
            g = Game(data, at, patch)
            items, has, _ = g.new_campaign(op, mission)
            out += fails(f'Op {op} Mission {mission}', (items, has, g.asked, g.u32(SLOT)), ({}, False, 0, 0))
    return out


BREAKS = [
    ('not put in', '  apply_campaign();\n', '\n'),
    ('the file not read', '"call *%eax\\n\\t"\n      "popl %ecx\\n\\t"\n      "movl $0x576040', '"popl %ecx\\n\\t"\n      "movl $0x576040'),
    ("another mech's file", '"movl $3, %ecx\\n\\t"', '"movl $19, %ecx\\n\\t"'),
    ("the name's id lost", '"popl %ecx\\n\\t"\n      "movl $0x576040', '"popl %edx\\n\\t"\n      "movl $0x576040'),
    ('the id left on the stack', '"popl %ecx\\n\\t"\n      "movl $0x576040', '"movl (%esp), %ecx\\n\\t"\n      "movl $0x576040'),
    ('the name asked for first', '"pushl %ecx\\n\\t"\n      "movl $3, %ecx\\n\\t"\n      "movl $0x4846a0, %eax\\n\\t"\n      "call *%eax\\n\\t"\n      "popl %ecx\\n\\t"\n      "movl $0x576040, %eax\\n\\t"\n      "jmp *%eax"',
     '"movl $0x576040, %eax\\n\\t"\n      "call *%eax\\n\\t"\n      "pushl %eax\\n\\t"\n      "movl $3, %ecx\\n\\t"\n      "movl $0x4846a0, %eax\\n\\t"\n      "call *%eax\\n\\t"\n      "popl %eax\\n\\t"\n      "ret"'),
    ('the second call in its place', '#define CAMPAIGN_CALL 0x4346b0u', '#define CAMPAIGN_CALL 0x4346c4u'),
]


def main():
    failures = []
    (tp.ROOT / 'build').mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=tp.ROOT / 'build', prefix='newcampaign') as name:
        folder = Path(name)
        pi.build(folder / 'IFORCE2.dll')
        failures += suite((folder / 'IFORCE2.dll').read_bytes())
        print(f'new campaigns: {len(CASES)} files, each read before and not, with the stand-in and without: '
              f'{"ok" if not failures else failures[:12]}')
        if '--breaks' in sys.argv and not failures:
            source = (HERE / 'proxy' / 'iforce2_proxy.c').read_text()
            for what, old, new in BREAKS:
                found = None
                if source.count(old) != 1:
                    failures.append(f'{what}: its text is there {source.count(old)} times')
                    continue
                (folder / 'broken.c').write_text(source.replace(old, new))
                subprocess.run(pi.build_command(folder / 'broken.c', HERE / 'proxy' / 'iforce2_proxy.def', folder / 'broken.dll'),
                               check=True, capture_output=True)
                try:
                    found = suite((folder / 'broken.dll').read_bytes())
                except (UcError, KeyError, struct.error, ValueError) as e:
                    found = [repr(e)]
                print(f'  {what}: {found[0] if found else "NOT CAUGHT"}'[:160])
                if not found:
                    failures.append(what)
    print('FAILED' if failures else 'all good')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
