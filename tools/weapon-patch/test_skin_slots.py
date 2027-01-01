"""SKIN_SLOTS (proxy/iforce2_proxy.c; README, A skin that takes critical slots) on the exe's own mech lab, whole: the
screen 0x44b920 built from dlgMechLabII.zrd in the emulator, as tests/differential/test_lab_screen.py does, with the
stand-in's memory and its nine changes put in and the loadouts' slots really counted.

1. A skin that costs nothing: the same random presses with the stand-in and without give the same screens.
2. The skin worn by every mech: the same presses give the screens of an exe whose 0x425d80 itself answers 8 less, below
   0 too, but for ACCEPT and the message line; ACCEPT is checked after every refresh.
3. Played out: the skin picked with room and without, by the shown mech and by a lancemate, from either side; a full
   loadout chosen after it; items taken off; another skin; a locked lab; the Elemental.

    python tools/weapon-patch/test_skin_slots.py [--runs N] [--first N] [--breaks WORD[,WORD]]

--breaks: each of BREAKS whose name holds a WORD (an empty one is all), a change to the source, must fail 1 to 3.

Needs what test_proxy.py and test_lab_screen.py need (mingw, unicorn, build/'s probe library, the exe's disassembly).
"""
import hashlib
import os
import random
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from unicorn import UcError

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parents[1] / 'tests' / 'differential')]
import proxy_install as pi  # noqa: E402
import test_lab_screen as lab  # noqa: E402
import test_proxy as tp  # noqa: E402

KEY = 'MSG_SKIN_VARIANTT'
COST = 8
LINE = f'SKIN_SLOTS {KEY} {COST}\n'.encode()
LEFT_CODE = (0x425da8, bytes.fromhex('5f8bc65ec3'))  # 0x425d80's end: pop edi; mov eax, esi; pop esi; ret
REAL = (0x425d80, 0x425e40, 0x425e80, 0x425e60, 0x425e20, 0x426070, 0x425f30, 0x425ea0, 0x473570, 0x425bd0, 0x575fb0)
MESSAGE, ACCEPT = 0x1afb0, lab.TABS[6]
TEXT_IDS = 0x72c670  # Mech3Msg.dll's name-to-id function
OTHER = ['GUNMETAL', 'SUNFIRE', 'DESERT', 'WASP']


class Standin:
    """What the stand-in leaves in memory once DllMain has run with the line."""

    def __init__(self, dll):
        m = tp.Proxied(tp.t.OFFICIAL, dll, files={tp.SETTINGS: LINE})
        self.base, self.size = m.dll_base, (m.dll_end - m.dll_base + 0xfff) & ~0xfff
        self.image = m.cpu.read(self.base, self.size)
        self.sites = {a: m.cpu.read(a, 1) for a in tp.SLOT_REL}


class Lab(lab.Original):
    """The lab of test_lab_screen.py with the slots counted for real. less: 0x425d80 answers this many fewer."""

    def __init__(self, seed, cfg, standin=None, skins=None, less=0, text_id=None):
        data = lab.READER.read_bytes()
        start = next(s for n, s, _ in lab.entries(data) if n.lower() == 'dlgmechlabii.zrd')
        super().__init__(seed, data, start, cfg)
        e = self.e
        for a in REAL:
            del e.slots[a]
        self.w.answers.update({'0x004254d0': 1, '0x0056e3d0': 0x700001})  # no random share: the stand-in says more lines
        for mech, d in self.dfns.items():
            if d and skins is not None:
                self.set_skins(d, skins(mech))
        if text_id:  # the line's name has a text, M<id>, as 0x576040 is answered
            e.w32(TEXT_IDS, e.new_stub('@name id', 'zs0', 0, lambda emu, k, a, p: emu._ret(text_id if a[0] == KEY else 0, 0)))
        if less:
            at, old = LEFT_CODE
            assert e.cpu.read(at, 8) == old + b'\x90' * 3
            e.cpu.write(at, bytes.fromhex('5f8d46') + bytes([256 - less]) + bytes.fromhex('5ec3'))
        if standin:
            e.uc.mem_map(standin.base, standin.size)
            e.cpu.write(standin.base, standin.image)
            for a, b in standin.sites.items():
                e.cpu.write(a, b)

    def set_skins(self, d, names):
        e = self.e
        arr, st = e.world_alloc(4 * max(1, len(names))), e.r32(d + 0x1c)
        for k, name in enumerate(names):
            sk = e.world_alloc(0x18)
            e.w32(sk, e.world_string(name))
            e.w32(arr + 4 * k, sk)
        e.w32(st + 4, arr)
        e.w32(st + 8, arr + 4 * len(names))

    def config(self, i):
        return self.e.r32(self.slots[i] + 8) if self.slots[i] else 0

    def left(self, config):
        """A loadout's free slots, recounted by the exe alone."""
        self.e.call(0x425bd0, ecx=config)
        return lab.i32(self.e.call(0x425d80, ecx=config))

    def accept(self):
        return self.e.r32(self.m + ACCEPT + 0xc4)

    def message(self):
        return self.e.cstr(self.m + MESSAGE + 0x34)

    def skin(self):
        """Slot 0's skin, and the list's row."""
        return lab.i32(self.e.r32(self.slots[0] + 0x10)), lab.i32(self.e.r32(self.m + lab.SKINS + 0x16c))

    def step(self, by):
        self.vcall(self.m + lab.SKINS, 0xa4, (by & 0xffffffff,))

    def title(self):
        """UNASSIGNED_LIST's first title: the free slots it shows."""
        first = self.e.r32(self.m + lab.UNASSIGNED + 0xd60 + 0x110)
        return self.e.cstr(self.e.r32(first) + 0x34)


def random_cfg(seed):
    """A lab of one to four mechs with room or without, every slot with a loadout, the first shown."""
    r = random.Random(f'skin slots:{seed}')
    n = r.choice([1, 2, 3, 4])
    mechs = [r.choice([0, 3, 18]) for _ in range(n)]
    store = [{'kind': 0, 'id': m, 'n': 2} for m in (0, 3, 18)] + [
        {'kind': k, 'id': i, 'n': r.choice([1, 4]), 'unl': r.choice([0, 1]), 'tech': r.choice([1, 2])}
        for k, i in ((1, 0), (1, 3), (1, 9), (2, 9), (3, 0), (3, 1), (3, 2), (3, 5), (3, 9), (3, 10), (3, 13))]
    return {'store': store, 'model': 0, 'full': 0, 'slots': n, 'mechs': mechs, 'shown': 0, 'flag': r.choice([0, 0, 0, 1]),
            'kind': 1, 'fast': 1, 'skins': [r.randrange(4) for _ in range(n)],
            'configs': [{'mech': m, 'name': 'Stock', 'modified': 0, 'tons': r.choice([0.0, 4.5, 10.0]), 'tech': r.choice([1, 2]),
                         'ferro': r.choice([0, 1]), 'endo': r.choice([0, 1]), 'engine': r.randrange(79), 'xl': r.choice([0, 1]),
                         'items': lab.loadout_items(r) + ammo(r.randrange(0, 50))} for m in mechs]}


def ammo(n):
    """n one-slot items, on any parts."""
    return [{'kind': 2, 'id': 9, 'n': 20, 'part': 1 + k % 8} for k in range(n)]


def plan_of(seed):
    """test_lab_screen.py's presses, without the Elemental as a chassis, or a skin set by hand."""
    out = []
    for line in lab.make_plan(seed):
        if line[0] == 'K':
            continue
        out.append('C 3' if line == 'C 7' else line)
    return out


def tidy(dump):
    """A dump with its addresses numbered as they come."""
    seen = {}
    return re.sub(r'(?<![0-9a-f])(2c[0-9a-f]{6}|10[0-9a-f]{6})(?![0-9a-f])', lambda m: f'@{seen.setdefault(m[0], len(seen))}', dump)


def play(x, plan, after=None, same=False):
    """The plan's presses, a dump after each E, up to the first the exe itself faults on (a page whose loadout is gone,
    which no player can press): the dumps, and how many presses were made. same: ACCEPT and the message line, which the
    stand-in does set, are left out."""
    dumps, line_of = [], x.e.cpu.read(x.m + MESSAGE, 0x4b8) if x.m else None
    for k, line in enumerate(plan):
        kept = None
        if same and line == 'E' and x.m:
            kept = x.e.cpu.read(x.m + MESSAGE, 0x4b8)
            x.e.cpu.write(x.m + MESSAGE, line_of)
        try:
            dump = x.run([line])
        except UcError:
            return dumps, k
        if line == 'S':
            line_of = x.e.cpu.read(x.m + MESSAGE, 0x4b8)
        if kept:
            x.e.cpu.write(x.m + MESSAGE, kept)
            at = ' x={:x} y={:x} '.format(*(x.e.r32(x.m + ACCEPT + o) for o in (0x14, 0x18)))
            lines = [ln for ln in dump.split('\n') if at not in ln and not ln.startswith('tab6 ')]
            assert len(lines) < dump.count('\n')
            dump = '\n'.join(lines)
        if line == 'E':
            dumps.append(tidy(dump))
        if after:
            after(line)
    return dumps, len(plan)


def random_runs(standin, seed):
    """Parts 1 and 2 on one seed: what is wrong, the dumps compared, the refreshes and how many had a mech over."""
    out, compared = [], 0
    cfg, plan = random_cfg(seed), plan_of(seed)
    counts = {'refreshes': 0, 'over': 0}
    for what, names, less in (('a skin that costs nothing', OTHER, 0), ('the skin worn', [KEY] * 4, COST)):
        a = play(Lab(seed, cfg, None, lambda mech: names, less), plan, same=bool(less))
        x = Lab(seed, cfg, standin, lambda mech: names)

        def accept(line):
            if line != 'R' or not x.m or not less:
                return
            short = any(x.config(i) and x.left(x.config(i)) < COST for i in range(cfg['slots']))
            counts['refreshes'] += 1
            counts['over'] += short
            if x.accept() != int(bool(cfg['flag']) or not short):
                out.append(f'seed {seed}: ACCEPT is {x.accept()} with{"" if short else "out"} a mech over')
        b = play(x, plan, accept, same=bool(less))
        if a[1] != b[1]:
            out.append(f'seed {seed}, {what}: {a[1]} presses without the stand-in, {b[1]} with')
        elif a[0] != b[0]:
            k = next(i for i, (p, q) in enumerate(zip(a[0], b[0])) if p != q)
            out.append(f'seed {seed}, {what}: dump {k}: {first_difference(a[0][k], b[0][k])}')
        compared += len(a[0])
    return out, compared, counts['refreshes'], counts['over']


def first_difference(a, b):
    for p, q in zip(a.split('\n'), b.split('\n')):
        if p != q:
            return f'{p[:300]!r} / {q[:300]!r}'
    return 'another length'


def scene(standin, loads, skin=0, skins=None, flag=0, text_id=None, less=0):
    """A lab with the first of `loads` shown, each (mech, free slots): a stock loadout filled to leave that many free."""
    store = [{'kind': 0, 'id': 3, 'n': 1}] + [{'kind': 1, 'id': i, 'n': 1, 'tech': 2} for i in (0, 3, 6, 9, 19)] + [
        {'kind': 2, 'id': 9, 'n': 20}] + [{'kind': 3, 'id': i, 'n': 2, 'tech': t} for i in range(15) for t in (1, 2)]
    cfg = {'store': store, 'model': 0, 'full': 0, 'slots': len(loads), 'mechs': [m for m, _ in loads],
           'shown': 0, 'flag': flag, 'kind': 1, 'fast': 1, 'skins': [skin] * len(loads),
           'configs': [{'mech': m, 'name': 'Stock', 'modified': 0, 'items': []} for m, _ in loads]}
    x = Lab(1, cfg, standin, skins or (lambda mech: ['GUNMETAL', KEY, 'SUNFIRE']), text_id=text_id, less=less)
    for i, (_, free) in enumerate(loads):
        fill(x, i, free - less)
    x.run(['S', 'R'])
    return x


def fill(x, i, free):
    """Lance slot i's loadout given the items that leave it `free` slots."""
    x.item_list(x.config(i), [])
    empty = x.left(x.config(i))
    x.item_list(x.config(i), ammo(empty - free))
    assert x.left(x.config(i)) == free, (x.left(x.config(i)), free)


def check_scenes(standin):
    """Part 3, by the README's words."""
    bad, n = [], 0

    def expect(what, x, skin, accept, shown, said=None):
        nonlocal n
        n += 1
        got = (x.skin(), x.accept(), x.title(), 'not enough criticals' in x.message())
        want = ((skin, skin), accept, None if shown is None else str(shown), said is not None)
        if shown is None:
            got = got[:2] + (None, got[3])
        elif got[2].split()[-1:] == [str(shown)]:
            got = got[:2] + (str(shown), got[3])
        if got != want:
            bad.append(f'{what}: {got}, wanted {want}')
        elif said and x.message() != said:
            bad.append(f'{what}: it says {x.message()!r}, wanted {said!r}')

    def say(mech, have, text=KEY):
        return f'{x.e.cstr(x.e.call(0x484670, ecx=mech))}: not enough criticals free for {text} (need {COST}, have {have})'

    def steps(x, *by):
        for b in by:
            x.step(b)

    def criticals(x):  # the page that shows the slots
        x.run(['G 3 1', 'R'])
        return x

    x = criticals(scene(standin, [(3, 8)]))
    expect('room for it, another skin', x, 0, 1, 8)
    steps(x, 1)
    expect('just room for it', x, 1, 1, 0)
    steps(x, 1)
    expect('changed away', x, 2, 1, 8)
    steps(x, -1, -1)
    expect('through it and back', x, 0, 1, 8)
    x = criticals(scene(standin, [(3, 7)]))
    steps(x, 1)
    expect('no room', x, 0, 1, 7, say(3, 7))
    steps(x, -1)
    expect('round the other way', x, 2, 1, 7, say(3, 7))
    steps(x, -1)
    expect('no room from the other side', x, 2, 1, 7, say(3, 7))
    steps(x, 1)
    expect('round the end', x, 0, 1, 7, say(3, 7))
    x = scene(standin, [(3, 20), (0, 7)])
    steps(x, 1)
    expect('a lancemate without room', x, 0, 1, None, say(0, 7))
    x = scene(standin, [(3, 20), (0, 8)])
    x.e.w32(x.config(1) + 0x8c, 0)  # a loadout the lab hasn't shown yet may not be counted
    steps(x, 1)
    expect('a lancemate with room', x, 1, 1, None)
    x = scene(standin, [(3, 20), (0, 0)], skins=lambda m: ['GUNMETAL', KEY] if m == 3 else ['GUNMETAL', 'SUNFIRE', KEY])
    steps(x, 1)
    expect("a lancemate whose skin of that number is another", x, 1, 1, None)
    x = scene(standin, [(3, 0), (0, 20)], skins=lambda m: ['GUNMETAL', 'SUNFIRE'] if m == 3 else ['GUNMETAL', KEY])
    steps(x, 1)
    expect("a lancemate's alone, with room", x, 1, 1, None)
    x = scene(standin, [(3, 20), (0, 0)], skins=lambda m: ['GUNMETAL', KEY] if m == 3 else ['GUNMETAL'])
    steps(x, 1)
    expect('a lancemate with fewer skins', x, 1, 1, None)
    x = criticals(scene(standin, [(3, 20)], skin=1))
    expect('worn on entering', x, 1, 1, 12)
    fill(x, 0, 3)
    x.run(['R'])
    expect('a full loadout after it', x, 1, 0, -5, say(3, 3))
    steps(x, 1)
    expect('another skin then', x, 2, 1, 3, say(3, 3))  # the line stays until the next, as the game's own do
    x = criticals(scene(standin, [(3, 3)], skin=1))
    expect('over on entering', x, 1, 0, -5, say(3, 3))
    fill(x, 0, 8)
    x.run(['R'])
    n += 1
    if x.accept() != 1:
        bad.append('items taken off: ACCEPT stays off')
    fill(x, 0, -4)
    x.run(['R'])
    expect('more than full', x, 1, 0, -12, say(3, 0))
    x = scene(standin, [(3, 20), (0, 2)], skin=1)
    expect('a lancemate over on entering', x, 1, 0, None, say(0, 2))
    x = criticals(scene(standin, [(3, 3)], skin=1, flag=1))
    expect('a locked lab', x, 1, 1, -5)
    steps(x, 1, -1)
    expect('a locked lab, chosen', x, 1, 1, -5)
    x = scene(standin, [(7, 3)])
    steps(x, 1)
    expect('the Elemental', x, 1, 1, None)
    x = scene(standin, [(3, 7)], skins=lambda m: ['GUNMETAL', 'Md77'], text_id=0xd77)
    steps(x, 1)
    expect("the name's text in Mech3Msg.dll", x, 0, 1, None, say(3, 7, 'Md77'))
    x = scene(standin, [(3, 7)], skins=lambda m: ['GUNMETAL', 'SUNFIRE', KEY])
    x.e.w8(x.m + lab.SKINS + 0x170, 0)
    steps(x, 1, 1)
    expect('a list that stops at its ends', x, 1, 1, None, say(3, 7))
    steps(x, -1, -1)
    expect('and at the other', x, 0, 1, None, say(3, 7))
    for stops in (0, 1):
        for names, skin, by in ((['GUNMETAL', 'SUNFIRE', KEY], 0, -1), ([KEY, 'GUNMETAL', 'SUNFIRE'], 2, 1)):
            x = scene(standin, [(3, 7)], skin=skin, skins=lambda m, names=names: names)
            x.e.w8(x.m + lab.SKINS + 0x170, 1 - stops)
            steps(x, by)
            expect(f'past the end {by:+d}, {"stopped" if stops else "round to the skin"}', x, skin, 1, None, None if stops else say(3, 7))
    x = scene(standin, [(3, 3)], skins=lambda m: ['GUNMETAL', 'SUNFIRE', KEY])
    skins = x.e.r32(x.dfns[3] + 0x1c)
    x.e.w32(skins + 8, x.e.r32(skins + 8) - 4)  # two skins, with the third still behind them in memory
    x.e.w32(x.slots[0] + 0x10, 2)
    x.run(['R'])
    n += 1
    if x.accept() != 1:
        bad.append('no skin (the number past the last): ACCEPT is off')
    x = scene(standin, [(3, 20)])
    x.w.answers['0x004254d0'] = 0
    x.run(['R'])
    expect("a loadout the game's own check refuses", x, 0, 0, None)
    x = scene(standin, [(3, 3)], skin=1, skins=lambda m: ['GUNMETAL', KEY, KEY])
    steps(x, 1)
    expect('from the skin to one of the same name', x, 2, 0, None, say(3, 3))
    return bad, n


PRESSES = ['R', 'G 3 1', 'R', 'E', 'J 13', 'E', 'J 14', 'E', 'J 15', 'E', 'J 16', 'E', 'D 1', 'E', 'D 1', 'E', 'B 18', 'W 1', 'E']


def check_rules(standin):
    """The engine's, endo steel's and the item lists' rules at the counts where 8 slots decide, against the exe with 8 less."""
    bad, counts, real = [], [0, 0], None
    for free in (8, 16, 21):
        got, may = [], []
        for s, less in ((None, COST), (standin, 0)):
            x = scene(s, [(3, 30)], skins=lambda m: [KEY] * 4, less=less)
            fill(x, 0, free - less)
            got.append(play(x, PRESSES, same=True))
            may.append(items_allowed(x))
        counts[0] += len(may[0])
        counts[1] += sum(a != b for a, b in zip(may[0], real)) if real else 0
        real = may[0]
        if may[0] != may[1]:
            bad.append(f'{free} free: the items that may go on differ: {may}')
        if got[0][1] != len(PRESSES):
            bad.append(f'{free} free: the exe faults at press {got[0][1]}')
        if got[0] != got[1]:
            k = next((i for i, (p, q) in enumerate(zip(got[0][0], got[1][0])) if p != q), 0)
            bad.append(f'{free} free, dump {k}: {first_difference(got[0][0][k], got[1][0][k])}')
    if not bad and counts[1] < 10:
        bad.append(f'the slots decide only {counts[1]} of {counts[0]} answers')
    print(f'  items that may go on: {counts[0]} answers, {counts[1]} by the slots', flush=True)
    return bad


def items_allowed(x):
    """0x453840 (may the item go on) for each row of the weapons, ammunition, equipment and armor tabs on each part."""
    weight = x.w.answers['0x00425300']
    x.w.answers['0x00425300'] = lambda r, k, a: weight(r, k, a) if a[1] == 8 else 0x3f800000  # a ton: never too heavy
    out, u = [], x.m + lab.UNASSIGNED
    for tab in ('B 17', 'B 18', 'B 19', 'B 1a'):
        x.run([tab])
        for part in range(8):
            x.run([f'P {part:x}'])
            rows = (x.e.r32(u + 0x16c) - x.e.r32(u + 0x168)) // 4
            out += [x.e.call(0x453840, ecx=u, stack=(row,)) & 0xff for row in range(rows)]
    return out


def suite(dll, seeds):
    standin, total = Standin(dll), [0, 0, 0]
    out, n = check_scenes(standin)
    out += check_rules(standin)
    for seed in seeds:
        if out:
            break
        out, *more = random_runs(standin, seed)
        total = [a + b for a, b in zip(total, more)]
    return out, n, total


CALL = "the answer of 0x425d80's call at {:#x} as the game's"
BREAKS = [(CALL.format(a), f'{{{a:#x}u, ' if i == 0 else f', {a:#x}u', '{' if i == 0 else '') for i, a in enumerate(tp.SLOT_CALLS)] + [
    ('one slot more taken', 'left - g_skin_slots : left', 'left - g_skin_slots - 1 : left'),
    ('every skin costs', 'return same((const char*)ptr_at(s, 0), g_skin_text);', 'return 1;'),
    ("the name's text not asked", '((TextFn)TEXT_OF)(g_skin_key)', 'g_skin_key'),
    ("past the list's end read", 'skin >= (ptr_at(set, 8) - first) / 4 || ', ''),
    ('the Elemental too', 'mech == ELEMENTAL || ', ''),
    ('room for it refused', 'if (left >= g_skin_slots) return 0;', 'if (left > g_skin_slots) return 0;'),
    ('not recounted', '((IntFn)RECOUNT)(config);', ''),
    ('ACCEPT as the game has it', '|| !no_room(config);', '|| 1;'),
    ("ACCEPT without the game's check", 'if (!(BYTE)((ConfigOkFn)CONFIG_OK)(config, checksum)) return 0;', '(void)checksum;'),
    ('ACCEPT off in a locked lab', 'return at8(LAB_LOCKED) || ', 'return '),
    ('refused in a locked lab', 'if (!at8(LAB_LOCKED) && wears', 'if (wears'),
    ('never refused', ' && no_room(config)) return;', ' && no_room(config)) {}'),
    ('the shown mech alone asked', 'i < (int)at32(LAB_SLOTS); i++', 'i < 1; i++'),
    ('a skin worn already asked again', 'if (wears(config_mech, old) == wears(config_mech, skin)) continue;', ''),
    ('the page not redrawn', 'if (changed) ((IntFn)LAB_REFRESH)(screen);', '(void)changed;'),
    ('round the start', 'skin = list[0x170] ? skin + count : 0;', 'skin = 0;'),
    ('round the end', 'skin = list[0x170] ? skin - count : count - 1;', 'skin = count - 1;'),
    ('round a list that stops at its end', 'skin = list[0x170] ? skin - count : count - 1;', 'skin -= count;'),
    ('round a list that stops at its start', 'skin = list[0x170] ? skin + count : 0;', 'skin += count;'),
]


def main():
    def value(name, default):
        return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default
    seeds = range(int(value('--first', 1)), int(value('--first', 1)) + int(value('--runs', 4)))
    source = (HERE / 'proxy' / 'iforce2_proxy.c').read_text()
    missed = []
    with tempfile.TemporaryDirectory(dir=HERE.parents[1] / 'build', prefix='skinslots') as d:
        dll, src = Path(d) / 'IFORCE2.dll', Path(d) / 'broken.c'
        if '--breaks' not in sys.argv:
            pi.build(dll)
            print(f'built {dll.stat().st_size} bytes, sha256 {hashlib.sha256(dll.read_bytes()).hexdigest()}', flush=True)
            out, n, (dumps, refreshes, over) = suite(dll.read_bytes(), seeds)
            for line in out[:20]:
                print(' ', line[:600])
            print(f'{"FAILED" if out else "ok"}: {n} scenes, {len(seeds)} random runs ({dumps} screens alike, {refreshes} '
                  f'refreshes with the skin worn, {over} with a mech over)')
            return 1 if out else 0
        words = value('--breaks', '').split(',')
        chosen = [b for b in BREAKS if any(w in b[0] for w in words)]
        for what, old, new in chosen:
            if source.count(old) != 1:
                missed.append(f'{what}: its text is there {source.count(old)} times')
                continue
            src.write_text(source.replace(old, new))
            run = subprocess.run(pi.build_command(src, HERE / 'proxy' / 'iforce2_proxy.def', dll), capture_output=True)
            if run.returncode:
                missed.append(f'{what}: did not build: {run.stderr[:200]!r}')
                continue
            try:
                out = suite(dll.read_bytes(), seeds)[0]
            except (UcError, RuntimeError, AssertionError) as e:
                out = [repr(e)]
            print(f'  {what}: {out[0][:160] if out else "NOT CAUGHT"}', flush=True)
            if not out:
                missed.append(what)
        print(f'breaks: {len(chosen) - len(missed)} of {len(chosen)} caught' + (f', missed {missed}' if missed else ''))
        return 1 if missed or not chosen else 0


if __name__ == '__main__':
    code = 1
    try:
        code = main()
    except BaseException:
        import traceback
        traceback.print_exc()
    sys.stdout.flush()
    os._exit(code)  # as test_lab_screen.py: the probe library's teardown crashes
