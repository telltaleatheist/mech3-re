"""The stand-in IFORCE2.dll (proxy/, README.md) against the unpatched exe in the emulator. The built DLL is mapped with
kernel32 stubbed and its DllMain run; then the same checks as the on-disk patch, with the exe's code pages and the table
really protected, so a stray write faults. Then the turrets' PITCH: the constructor's redirected call run with made-up
definitions through the game's own reader and turn limits, against the limits 0x4a4b30 builds directly. Then its
refusals, the installer, and breaks of the source, rebuilt each.

    python tools/weapon-patch/test_proxy.py [--base OTHER.exe]

Needs what test_weapon_patch.py needs, and mingw (i686-w64-mingw32-gcc). Everything built goes in a temporary folder
under build/ and is deleted.
"""
import contextlib
import hashlib
import io
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import proxy_install as pi  # noqa: E402
import test_weapon_patch as t  # noqa: E402
from original import STACK_TOP  # noqa: E402
from unicorn import UC_PROT_EXEC, UC_PROT_READ, UC_PROT_WRITE, UcError  # noqa: E402
from unicorn.x86_const import (UC_X86_REG_EBP, UC_X86_REG_EBX, UC_X86_REG_EDI, UC_X86_REG_EIP,  # noqa: E402
                               UC_X86_REG_ESI, UC_X86_REG_ESP)

pw, ROOT = t.pw, t.ROOT
GAME_DIR = 'C:\\game\\'
EXE_LOG = 'weapon-patch.log'
TEXT = (0x401000, 0x1ba000)
RX, R, RW, RWX = 0x20, 0x02, 0x04, 0x40
PERM = {RX: UC_PROT_READ | UC_PROT_EXEC, R: UC_PROT_READ, RW: UC_PROT_READ | UC_PROT_WRITE,
        RWX: UC_PROT_READ | UC_PROT_WRITE | UC_PROT_EXEC}
SITES = {**{s + 2: 1 for s in pw.COUNT_SITES},
         **{a: 4 for a in (0x4848b8, 0x4848cf, 0x4848e3, 0x48490f, 0x48492f, 0x48494f, 0x48496f, 0x4853c6)}}
TURRET_CALL = 0x4a5fa1  # the constructor's call to the setup; its rel32 is the stand-in's one turret write
TURRET_REL = {a: 1 for a in range(TURRET_CALL + 1, TURRET_CALL + 5)}
# Each byte or dword the turret hook relies on (iforce2_proxy.c's TURRET_SITES): one differing leaves the turrets.
TURRET_SITES = (0x4a5fa1, 0x4a5fa2, 0x4a6278, 0x4a6279, 0x4a6bd4, 0x4a6bd5, 0x4a674b, 0x4a6767, 0x4a67a9, 0x4a67c0,
                0x4a67cc, 0x4a67d5, 0x4a67d6, 0x5569e0, 0x5569e1, 0x5569e2, 0x5569e3, 0x5570d0, 0x5570d1, 0x5570db,
                0x5570dc, 0x5570e0, 0x5570e1, 0x4a4b30, 0x4a4b31, 0x4a4b32, 0x4a4b83, 0x4a4b84, 0x5c8860, 0x5c8864)
TURRET_LOG = b'turrets: LIMITS / PITCH in aiTurrets.zrd is read'
PPC, BG, TWO = t.PPC, t.BG, t.TWO
TECH_WORD = {0: 'none', 1: 'clan', 2: 'sphere', 3: 'both'}
MSG_DLL = (ROOT / 'game' / 'mw3-1.2' / 'Mech3Msg.dll').read_bytes()


def row_text(rows):
    return ''.join(f'{r["name"]} {r["family"]} {TECH_WORD[r["tech"]]} {"yes" if r["ammo"] else "no"} {r["label"]:#x}\n'
                   for r in rows)


class Proxied(t.Machine):
    """An exe with the stand-in loaded, as Windows would: mapped, imports bound, DllMain run."""

    def __init__(self, exe_bytes, dll, rows=None, files=None, exe='mw3', base=None, edit=None):
        super().__init__(exe_bytes, exe=exe)
        self.files = {'weapon-rows.txt': row_text(rows).encode()} if rows is not None else {}
        self.files['Mech3Msg.dll'] = MSG_DLL
        self.files.update(files or {})
        self.files = {k: v for k, v in self.files.items() if v is not None}
        self.module_base = t.IMAGE_BASE if base is None else base
        self.prot, self.allocs, self.next_alloc, self.handles, self.log, self.read_at_h = {}, {}, 0x33000000, {}, b'', {}
        cpu = self.cpu
        if edit:
            edit(cpu)
        cpu.uc.mem_protect(TEXT[0], TEXT[1], PERM[RX])
        for page in range(TEXT[0], TEXT[0] + TEXT[1], 0x1000):
            self.prot[page] = RX
        self.before = cpu.read(TEXT[0], TEXT[1])
        self.load(dll)

    def load(self, dll):
        cpu = self.cpu
        pe = struct.unpack_from('<I', dll, 0x3c)[0]
        count = struct.unpack_from('<H', dll, pe + 6)[0]
        table = pe + 24 + struct.unpack_from('<H', dll, pe + 20)[0]
        entry, image = struct.unpack_from('<I', dll, pe + 40)[0], struct.unpack_from('<I', dll, pe + 80)[0]
        base = struct.unpack_from('<I', dll, pe + 52)[0]
        cpu.uc.mem_map(base, (image + 0xfff) & ~0xfff)
        self.dll_base, self.dll_end = base, base + image
        cpu.write(base, dll[:0x400])
        for i in range(count):
            _, va, rsize, raw = struct.unpack_from('<IIII', dll, table + i * 40 + 8)
            cpu.write(base + va, dll[raw:raw + rsize])
        imports = struct.unpack_from('<I', dll, pe + 24 + 104)[0]
        stubs = {'CloseHandle': (lambda c: 1, 4), 'CreateFileA': (self.create_file, 28),
                 'FlushInstructionCache': (lambda c: 1, 12), 'GetCurrentProcess': (lambda c: 0xffffffff, 0),
                 'GetFileSize': (self.file_size, 8), 'GetModuleFileNameA': (self.module_name, 12),
                 'GetModuleHandleA': (lambda c: self.module_base, 4), 'ReadFile': (self.read_h, 20),
                 'WriteFile': (self.write_h, 20), 'VirtualAlloc': (self.valloc, 16), 'VirtualFree': (self.vfree, 12),
                 'VirtualProtect': (self.vprotect, 16)}
        for d in range(0, 0x100, 20):
            look, _, _, name, bound = struct.unpack_from('<5I', cpu.read(base + imports + d, 20))
            if not name:
                break
            i = 0
            while (thunk := self.r32(base + look + i * 4)):
                fn = self.cstr(base + thunk + 2)
                cpu.stub_import(base + bound + i * 4, stubs[fn][0], pop_bytes=stubs[fn][1])
                i += 1
        cpu.call(base + entry, ecx=0, edx=0, stack_args=(base, 1, 0))
        self.main_result = self.eax()

    def create_file(self, c):
        path, access = self.cstr(c.arg(0)), c.arg(1)
        name = path[len(GAME_DIR):] if path.startswith(GAME_DIR) else path
        if access & 0x40000000:
            self.handles[0x700] = EXE_LOG
            self.log = b''
            return 0x700
        if name not in self.files:
            return 0xffffffff
        h = 0x800 + len(self.handles)
        self.handles[h] = name
        self.read_at_h[h] = 0
        return h

    def file_size(self, c):
        if c.arg(1):
            c.u32(c.arg(1), 0)
        return len(self.files[self.handles[c.arg(0)]])

    def module_name(self, c):
        text = (GAME_DIR + 'IFORCE2.dll').encode() + b'\0'
        c.write(c.arg(1), text)
        return len(text) - 1

    def read_h(self, c):
        h = c.arg(0)
        chunk = self.files[self.handles[h]][self.read_at_h[h]:self.read_at_h[h] + c.arg(2)]
        self.read_at_h[h] += len(chunk)
        c.write(c.arg(1), chunk)
        c.u32(c.arg(3), len(chunk))
        return 1

    def write_h(self, c):
        self.log += c.read(c.arg(1), c.arg(2))
        c.u32(c.arg(3), c.arg(2))
        return 1

    def valloc(self, c):
        size = (c.arg(1) + 0xfff) & ~0xfff
        addr = self.next_alloc
        self.next_alloc += size + 0x1000
        c.uc.mem_map(addr, size, PERM[c.arg(3)])
        self.allocs[addr] = size
        for page in range(addr, addr + size, 0x1000):
            self.prot[page] = c.arg(3)
        return addr

    def vfree(self, c):
        c.uc.mem_unmap(c.arg(0), self.allocs.pop(c.arg(0)))
        return 1

    def vprotect(self, c):
        addr, size, new = c.arg(0), c.arg(1), c.arg(2)
        start, end = addr & ~0xfff, (addr + size + 0xfff) & ~0xfff
        c.u32(c.arg(3), self.prot.get(start, RW))
        c.uc.mem_protect(start, end - start, PERM[new])
        for page in range(start, end, 0x1000):
            self.prot[page] = new
        return 1

    def after(self):
        return self.cpu.read(TEXT[0], TEXT[1])

    def changed(self):
        return [i + TEXT[0] for i, (x, y) in enumerate(zip(self.before, self.after())) if x != y]

    def text_perms(self):
        return {(s, e, p) for s, e, p in self.cpu.uc.mem_regions() if s < TEXT[0] + TEXT[1] and e >= TEXT[0]
                and not (s == t.IMAGE_BASE and e < TEXT[0])}


def unchanged(m, what, want_log, turrets=False):
    """No weapons added. turrets: the exe is one the stand-in knows, so the turret call is redirected all the same
    and the log has the turrets' line after the weapons'; else nothing changes and the log is one line."""
    out = t.fails(f'{what}: DllMain', m.main_result, 1)
    changed = [a for a in m.changed() if not (turrets and a in TURRET_REL)]
    if changed:
        out.append(f'{what}: the exe changed at {changed[0]:#x}')
    if turrets and not hooked(m):
        out.append(f'{what}: the turret call not redirected to the stand-in')
    if m.allocs:
        out.append(f'{what}: memory left allocated')
    out += protections(m, what)
    lines = m.log.split(b'\r\n')
    if want_log.encode() not in lines[0] or lines[1:] != ([TURRET_LOG_LINE, b''] if turrets else [b'']):
        out.append(f'{what}: the log says {m.log!r}, wanted {want_log!r}' + (' and the turrets\' line' if turrets else
                                                                             ' on one line'))
    return out


TURRET_LOG_LINE = pi.MARKER + b': ' + TURRET_LOG


def hooked(m):
    """The constructor's call goes into the stand-in's image."""
    to = (TURRET_CALL + 5 + m.r32(TURRET_CALL + 1)) & 0xffffffff
    return m.cpu.read(TURRET_CALL, 1) == b'\xe8' and m.dll_base <= to < m.dll_end


def protections(m, what):
    out = []
    bad = [hex(p) for p in range(TEXT[0], TEXT[0] + TEXT[1], 0x1000) if m.prot[p] != RX]
    if bad:
        out.append(f'{what}: code pages left unprotected, first {bad[0]}')
    for s, e, p in m.cpu.uc.mem_regions():
        if s < TEXT[0] + TEXT[1] and e >= TEXT[0] and s >= TEXT[0] and p != PERM[RX]:
            out.append(f'{what}: the emulator sees code at {s:#x} with protection {p}')
    return out


def check_patched(base_bytes, dll, rows):
    """Every check on the stand-in's result; base_bytes is the exe it was loaded on."""
    total = pw.OLD_ROWS + len(rows)

    def proxied():
        return Proxied(base_bytes, dll, rows)

    base, patched = t.Machine(base_bytes), proxied()
    out = t.fails('DllMain', patched.main_result, 1)
    out += t.fails('the log', patched.log, pi.MARKER + f': weapons in the lab: {total}\r\n'.encode() + TURRET_LOG_LINE +
                   b'\r\n')
    out += t.fails('the turret call redirected', hooked(patched), True)
    table = patched.r32(0x48490f)
    out += t.fails('the table is alone in memory', list(patched.allocs), [table & ~0xfff])
    out += t.fails('its protection', patched.prot.get(table), R)
    allowed = {a + i for a, n in {**SITES, **TURRET_REL}.items() for i in range(n)}
    stray = [a for a in patched.changed() if a not in allowed]
    if stray:
        out.append(f'a change off the sites, at {stray[0]:#x}')
    out += protections(patched, 'patched')
    try:
        patched.cpu.call(patched.cpu.code(b'\xa3' + struct.pack('<I', table) + b'\xc3'))
        out.append('a store into the table did not fault')
    except UcError:
        pass
    try:
        patched.cpu.call(patched.cpu.code(b'\xa3' + struct.pack('<I', 0x484904) + b'\xc3'))
        out.append('a store into the code did not fault')
    except UcError:
        pass
    # A fault in any of these would be a write to the table or the code.
    patched = proxied()
    out += t.check_rows(base, patched, rows)
    out += t.check_equipment(base, patched, table=pw.EQUIPMENT)
    out += t.check_self(patched)
    out += t.check_count_sites(patched, total)
    out += t.check_missing_name(patched, rows)
    out += t.check_fill(t.Machine(base_bytes), proxied(), rows)
    out += t.check_timers(proxied(), rows)
    out += t.check_loadouts(t.Machine(base_bytes), proxied(), rows)
    out += t.check_unpatched_save(t.Machine(base_bytes), rows)
    return out


def check_refusals(base_bytes, dll):
    out = []
    ok = row_text([PPC])
    cases = {
        'no row file': ({'weapon-rows.txt': None}, 'no weapon-rows.txt'),
        'an empty row file': ({'weapon-rows.txt': b''}, 'has no rows'),
        'only comments': ({'weapon-rows.txt': b'# nothing\n  \n'}, 'has no rows'),
        'family 15': ('PPC 15 sphere no 0x2fd\n', 'family'),
        'family -1': ('PPC -1 sphere no 0x2fd\n', 'family'),
        'a long family': ('PPC 123456789012 sphere no 0x2fd\n', 'family'),
        'a bad tech': ('PPC 3 martian no 0x2fd\n', 'tech'),
        'a bad ammo': ('PPC 3 sphere maybe 0x2fd\n', 'ammo'),
        'few fields': ('PPC 3 sphere no\n', 'wants name'),
        'many fields': ('PPC 3 sphere no 0x2fd extra\n', 'wants name'),
        'a string label': ('PPC 3 sphere no "Plain"\n', 'message id'),
        'id 0': ('PPC 3 sphere no 0\n', 'message id'),
        'id 0x10000': ('PPC 3 sphere no 0x10000\n', 'message id'),
        'a leading zero': ('PPC 3 sphere no 0765\n', 'message id'),
        'a clash with the game': ('erppc 3 sphere no 0x2fd\n', 'already has'),
        'a repeat': ('PPC 3 sphere no 0x2fd\nppc 3 sphere no 0x2fd\n', 'twice'),
        'a long name': (f'{"G" * 32} 3 sphere no 0x2fd\n', 'bad name'),
        'a bad name': ('P-C 3 sphere no 0x2fd\n', 'bad name'),
        'a bad line after a good one': (ok + 'LRM_BG 99 both yes 0x2fe\n', 'line 2'),
        'a NUL': ({'weapon-rows.txt': ok.encode() + b'\0'}, 'not plain text'),
        'a high byte': ({'weapon-rows.txt': ok.encode() + b'\x80\n'}, 'not plain text'),
        '91 new rows': (''.join(f'G{i} 3 sphere no 0x2fd\n' for i in range(91)), 'too many'),
        'too big a file': ({'weapon-rows.txt': b'#' * 0x10001}, 'no weapon-rows.txt'),
        'an id the DLL lacks': ('PPC 3 sphere no 0x2ee\n', 'no message for row'),
        'no Mech3Msg.dll': ({'weapon-rows.txt': ok.encode(), 'Mech3Msg.dll': None}, "can't read Mech3Msg"),
        'a broken Mech3Msg.dll': ({'weapon-rows.txt': ok.encode(), 'Mech3Msg.dll': b'MZ' + bytes(50)}, 'message table'),
    }
    for what, (case, want) in cases.items():
        files = case if isinstance(case, dict) else {'weapon-rows.txt': case.encode()}
        out += unchanged(Proxied(base_bytes, dll, files=files), what, want, turrets=True)
    # The exe, by every site: any one different and nothing changes.
    for site, size in SITES.items():
        def edit(cpu, site=site):
            cpu.write(site, bytes([cpu.read(site, 1)[0] ^ 1]))
        out += unchanged(Proxied(base_bytes, dll, [PPC], edit=edit), f'site {site:#x} different', 'not an exe')
    for op in (0x44b37b, 0x484904):
        def edit(cpu, op=op):
            cpu.write(op, b'\x90')
        out += unchanged(Proxied(base_bytes, dll, [PPC], edit=edit), f'an opcode at {op:#x} different', 'not an exe')

    def small(cpu):
        pe = struct.unpack('<I', cpu.read(t.IMAGE_BASE + 0x3c, 4))[0]
        cpu.u32(t.IMAGE_BASE + pe + 80, 0x1000)
    out += unchanged(Proxied(base_bytes, dll, [PPC], edit=small), 'a small image', 'not an exe')
    out += unchanged(Proxied(base_bytes, dll, [PPC], base=0x500000), 'loaded elsewhere', 'not an exe')
    return out


def check_exes(dll):
    """Exes it must leave alone, with good rows: Pirate's Moon's, and an exe patched on disk."""
    out = unchanged(Proxied(pw.build(t.OFFICIAL, [PPC]), dll, [PPC]), 'an on-disk patched exe', 'not an exe')
    pm = ROOT / 'game' / 'pm' / 'Mech3.exe'
    if pm.is_file():
        out += unchanged(Proxied(pm.read_bytes(), dll, [PPC], exe='pm'), "Pirate's Moon's exe", 'not an exe')
    return out


def check_exports(dll):
    real = (ROOT / 'game' / 'mw3-1.2' / 'IFORCE2.dll').read_bytes()
    want, have = pi.exports(real), pi.exports(dll)
    out = t.fails('export names and ordinals', {o: n for o, (n, _) in have.items()}, {o: n for o, (n, _) in want.items()})
    out += t.fails('forwards', {n: f for n, f in have.values()}, {n: 'IFORCE2o.' + n for n, _ in want.values()})
    out += t.fails('export count', len(have), 10)
    imports = subprocess.run(['objdump', '-p', str(ROOT / 'game' / 'mw3-1.2' / 'Mech3.exe')], capture_output=True, text=True).stdout
    names = imports[imports.index('DLL Name: IFORCE2'):].split('DLL Name:')[1]
    used = [line.split()[-1] for line in names.splitlines() if line.strip().endswith(('@4', '@8', '@12'))]
    if len(used) != 4 or set(used) - {n for n, _ in have.values()}:
        out.append(f"the exe's imports {used} are not all forwarded")
    out += t.fails('the marker', pi.MARKER in dll, True)
    return out


def check_installer(folder, dll_path):
    out = []
    game = folder / 'game'
    (game / 'zbd').mkdir(parents=True)
    real = (ROOT / 'game' / 'mw3-1.2' / 'IFORCE2.dll').read_bytes()
    (game / 'IFORCE2.dll').write_bytes(real)
    (game / 'Mech3Msg.dll').write_bytes(MSG_DLL)
    (game / 'zbd' / 'reader.zbd').write_bytes((ROOT / 'game' / 'mw3-1.2' / 'zbd' / 'reader.zbd').read_bytes())
    rows = folder / 'rows.txt'
    rows.write_text(row_text([PPC]))

    def run(*args):
        return pi.main([str(a) for a in args])

    def state():
        return {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in game.iterdir() if p.is_file()}

    rows.write_text('erppc 3 sphere no 0x2fd\n')
    (game / 'Mech3fixup.exe').write_bytes(t.OFFICIAL)
    out += t.fails('check reads the names of a Mech3fixup.exe alone', run('check', game, rows), 1)
    (game / 'Mech3fixup.exe').unlink()
    start = state()
    rows.write_text('PPC 99 sphere no 0x2fd\n')
    out += t.fails('bad rows', run('install', game, dll_path, rows), 1)
    out += t.fails('bad rows changed nothing', state(), start)
    rows.write_text('NoSuchGun 3 sphere no 0x2fd\n')
    out += t.fails('no definition', run('install', game, dll_path, rows), 1)
    rows.write_text('PPC 3 sphere no 0x2ee\n')
    out += t.fails('an id the DLL lacks', run('install', game, dll_path, rows), 1)
    out += t.fails('still nothing changed', state(), start)
    out += t.fails('not the stand-in', run('install', game, game / 'Mech3Msg.dll', rows), 1)
    out += t.fails('restore with nothing installed', run('restore', game), 1)
    out += t.fails('and nothing changed', state(), start)
    rows.write_text(row_text([PPC]))
    out += t.fails('install', run('install', game, dll_path, rows), 0)
    out += t.fails('the original is kept', (game / 'IFORCE2o.dll').read_bytes() == real, True)
    out += t.fails('the stand-in is in', (game / 'IFORCE2.dll').read_bytes() == dll_path.read_bytes(), True)
    out += t.fails('the rows are in', (game / 'weapon-rows.txt').read_text(), rows.read_text())
    installed = state()
    out += t.fails('install twice', run('install', game, dll_path, rows), 1)
    out += t.fails('install twice changed nothing', state(), installed)
    keep = (game / 'IFORCE2.dll').read_bytes()
    (game / 'IFORCE2.dll').write_bytes(b'someone else\'s file')
    out += t.fails('restore over a foreign file', run('restore', game), 1)
    out += t.fails('the foreign file stays', (game / 'IFORCE2.dll').read_bytes(), b'someone else\'s file')
    (game / 'IFORCE2.dll').write_bytes(keep)
    out += t.fails('restore', run('restore', game), 0)
    out += t.fails('the original is back', (game / 'IFORCE2.dll').read_bytes() == real, True)
    out += t.fails('no renamed file', (game / 'IFORCE2o.dll').exists(), False)
    (game / 'weapon-rows.txt').unlink()
    (game / 'IFORCE2o.dll').write_bytes(b'foreign')
    out += t.fails('install over a foreign rename target', run('install', game, dll_path, rows), 1)
    out += t.fails('that file stays', (game / 'IFORCE2o.dll').read_bytes(), b'foreign')
    (game / 'IFORCE2o.dll').unlink()
    return out


# ---- the turrets' PITCH (iforce2_proxy.c, the turrets; docs/vehicles.md, The turrets) ----

SETUP, MAKE, FULL_TURN, CTOR_LIMITS = 0x4a6270, 0x4a4b30, 0x4a4af0, 0x4a4ac0
DEG = struct.unpack('<d', bytes.fromhex('8399 52a2 46df 913f'))[0]  # [0x5c8860], YAW's and PITCH's degrees
HALF_PI, TWO_PI = 0x3fc90fd8, 0x40c90fdb  # the constructor's pitch and yaw (0x4a5e3c, 0x4a5e37)
ANIM = 0x2a000010  # the destroy animation handed through, never read


def f2u(x):
    return struct.unpack('<I', struct.pack('<f', x))[0]


def tree(m, value):
    """A zReader node (gamez/zreader/zreader.h) for a Python value, in the emulator: a list's first slot is its count."""
    node = m.new(8)
    if isinstance(value, list):
        items = m.new(8 * (len(value) + 1))
        m.cpu.write(items, struct.pack('<iI', 1, len(value) + 1))
        for i, v in enumerate(value):
            m.cpu.write(items + 8 + 8 * i, m.cpu.read(tree(m, v), 8))
        m.cpu.write(node, struct.pack('<iI', 4, items))
    elif isinstance(value, str):
        m.cpu.write(node, struct.pack('<iI', 3, m.string(value)))
    elif isinstance(value, float):
        m.cpu.write(node, struct.pack('<iI', 2, f2u(value)))
    else:
        m.cpu.write(node, struct.pack('<ii', 1, value))
    return node


def new_turret(m, yaw):
    """A turret's limits as the constructor leaves them (0x4a5f02..0x4a5f46), then the setup's YAW (0x4a6787..0x4a67d5)."""
    p = m.new(0x284)
    m.cpu.call(FULL_TURN, ecx=p + 0x20c)
    m.cpu.u32(p + 0x204, TWO_PI | 0x80000000)
    m.cpu.u32(p + 0x208, TWO_PI)
    m.cpu.call(CTOR_LIMITS, ecx=p + 0x20c, stack_args=(HALF_PI, TWO_PI))
    if yaw:
        lo, hi = (f2u(v * DEG) for v in yaw)
        m.cpu.u32(p + 0x204, lo)
        m.cpu.u32(p + 0x208, hi)
        m.cpu.call(MAKE, ecx=p + 0x20c, stack_args=(HALF_PI | 0x80000000, HALF_PI, lo, hi))
    return p


def limits_of(m, p):
    return m.cpu.read(p + 0x204, 0x80)


def within(m, p, d):
    """The turn limits' vt+0x08 on a direction, as the aim asks it (0x4a71c0)."""
    v = m.new(12)
    m.cpu.write(v, struct.pack('<3f', *d))
    lim = m.r32(p + 0x20c)
    m.cpu.call(m.r32(m.r32(lim) + 8), ecx=lim, stack_args=(v,))
    return m.eax() & 0xff


def run_constructor_call(m, p, definition):
    """The constructor's last lines, 0x4a5f95..0x4a5fa6: the setup's call as the exe makes it, through whatever is
    at 0x4a5fa1. The setup itself is a stub here that records its arguments (it reads the node, out of reach)."""
    calls = []
    m.cpu.stub_function(SETUP, lambda c: calls.append((c.ecx, c.arg(0), c.arg(1))), pop_bytes=8)
    d = tree(m, definition)
    esp = STACK_TOP - 0x2000
    m.cpu.u32(esp + 0x28, ANIM)
    m.cpu.u32(esp + 0x2c, d)
    regs = {UC_X86_REG_ESP: esp, UC_X86_REG_ESI: p, UC_X86_REG_EDI: 0x1234567, UC_X86_REG_EBX: 0x7654321,
            UC_X86_REG_EBP: 0x2468ace}
    for r, v in regs.items():
        m.cpu.uc.reg_write(r, v)
    m.cpu.uc.emu_start(0x4a5f95, 0x4a5fa6, count=5_000_000)
    out = []
    if m.cpu.uc.reg_read(UC_X86_REG_EIP) != 0x4a5fa6:
        out.append('the constructor\'s call did not come back')
    if any(m.cpu.uc.reg_read(r) != v for r, v in regs.items()):
        out.append('the stack or a saved register differs after the call')
    if calls != [(p, ANIM, d)]:
        out.append(f'the setup was called {calls}, wanted once with the turret, its animation and its definition')
    return out


# Each: what, the definition, the setup's YAW (None: none), the PITCH the limits are rebuilt with (None: left alone),
# and directions the limits must take (1) or refuse (0).
TURRET_CASES = [
    ('no LIMITS', ['HEALTH', [20.0]], None, None, [((0.0, -0.99, -0.1), 1)]),
    ('YAW alone', ['LIMITS', ['YAW', [-30.0, 30.0]]], (-30.0, 30.0), None, []),
    ('PITCH 0..60', ['HEALTH', [20.0], 'LIMITS', ['PITCH', [0.0, 60.0]]], None, (0.0, 60.0),
     [((0.0, -0.5, -0.866), 0), ((0.0, 0.1, -0.99), 1), ((0.8, 0.5, 0.33), 1), ((0.0, 0.9, -0.43), 0)]),
    ('YAW and PITCH', ['LIMITS', ['YAW', [-30.0, 30.0], 'PITCH', [-10.0, 45.0]]], (-30.0, 30.0), (-10.0, 45.0),
     [((0.0, 0.1, -0.99), 1), ((0.0, -0.3, -0.95), 0), ((0.9, 0.1, -0.4), 0)]),
    ('PITCH in whole numbers', ['LIMITS', ['PITCH', [0, 60]]], None, (0.0, 60.0), [((0.0, -0.5, -0.866), 0)]),
    ('PITCH of one value', ['LIMITS', ['PITCH', [10.0]]], None, None, [((0.0, -0.5, -0.866), 1)]),
    ('PITCH with a word', ['LIMITS', ['PITCH', ['low', 60.0]]], None, (-90.0, 60.0), []),
    ('PITCH outside LIMITS', ['PITCH', [0.0, 60.0], 'LIMITS', ['YAW', [-90.0, 90.0]]], (-90.0, 90.0), None, []),
    ('LIMITS empty', ['LIMITS', []], None, None, []),
]


def check_turrets(base_bytes, dll):
    out = []
    m = Proxied(base_bytes, dll)  # no weapon-rows.txt: the turrets alone
    out += unchanged(m, 'turrets without rows', 'no weapon-rows.txt', turrets=True)
    for what, definition, yaw, pitch, dirs in TURRET_CASES:
        m, base = Proxied(base_bytes, dll), t.Machine(base_bytes)
        p, want = new_turret(m, yaw), new_turret(base, yaw)
        before = limits_of(m, p)
        out += [f'{what}: {e}' for e in run_constructor_call(m, p, definition)]
        if pitch:
            lo, hi = (f2u(v * DEG) for v in pitch)
            base.cpu.call(MAKE, ecx=want + 0x20c, stack_args=(lo, hi, base.r32(want + 0x204), base.r32(want + 0x208)))
            out += t.fails(f'{what}: the limits', limits_of(m, p).hex(), limits_of(base, want).hex())
        else:
            out += t.fails(f'{what}: the limits left alone', limits_of(m, p).hex(), before.hex())
        for d, ok in dirs:
            out += t.fails(f'{what}: within {d}', within(m, p, d), ok)
    # Any one site the hook relies on different: the weapons as usual, the turret call left alone.
    for site in TURRET_SITES:
        def edit(cpu, site=site):
            cpu.write(site, bytes([cpu.read(site, 1)[0] ^ 1]))
        m = Proxied(base_bytes, dll, [PPC], edit=edit)
        what = f'turret site {site:#x} different'
        lines = m.log.split(b'\r\n')
        out += t.fails(f'{what}: the weapons', lines[0], pi.MARKER + b': weapons in the lab: 38')
        out += t.fails(f'{what}: the turrets\' line', lines[1:],
                       [pi.MARKER + b': turrets: no changes: the turret setup differs from Mech3.exe 1.2\'s', b''])
        if any(a in TURRET_REL for a in m.changed()):
            out.append(f'{what}: the turret call changed')
    return out


def suite(base_bytes, dll):
    out = check_exports(dll)
    out += check_turrets(base_bytes, dll)
    for rows in ([PPC], TWO):
        out += check_patched(base_bytes, dll, rows)
    many = [dict(PPC, name=f'G{i}', tech=3, ammo=True) for i in range(pw.MAX_ROWS_PROXY - pw.OLD_ROWS)]
    out += check_patched(base_bytes, dll, many)
    out += check_refusals(base_bytes, dll)
    out += check_exes(dll)
    return out


# ---- breaks: each a change to the source, rebuilt; the suite must then fail ----

COUNT_BREAKS = [(f'count site {a:#x} missed', f'{{{a:#x}, 0x{m:02x}}},', '')
                for a, m in ((0x44b37b, 0xfd), (0x45de3b, 0xff), (0x45deef, 0xff), (0x470ffe, 0xfe), (0x484904, 0xf9),
                             (0x484924, 0xf9), (0x484944, 0xf9), (0x484964, 0xf9))]
BREAKS = COUNT_BREAKS + [
    ('count site 0x4b4bfe missed', ', {0x4b4bfe, 0xfe},', ','),
    ('ref 0x4848b8 missed', '{0x4848b8, 0x00}, ', ''),
    ('ref 0x48490f missed', '{0x48490f, 0x00}, ', ''),
    ('ref 0x48492f missed', '{0x48492f, 0x04}, ', ''),
    ('ref 0x4853c6 missed', ', {0x4853c6, 0x08},', ','),
    ('ref 0x4848e3 missed', '{0x4848e3, 0x0c}, ', ''),
    ('ref 0x48494f missed', '{0x48494f, 0x10}, ', ''),
    ('ref 0x48496f missed', ', {0x48496f, 0x14},', ','),
    ("the walk's end not written", 'at[n] = END_REF, value[n] = (DWORD)(ULONG_PTR)table + total * ROW, size[n++] = 4;', ''),
    ('code left writable', 'if (!VirtualProtect((void*)(ULONG_PTR)at[i], size[i], prot, &unused)) {', 'if (0) {'),
    ('no protection change', 'if (!VirtualProtect((void*)(ULONG_PTR)at[i], size[i], PAGE_EXECUTE_READWRITE, &prot)) break;', 'prot = 0;'),
    ('the table left writable', 'if (!VirtualProtect(table, size, PAGE_READONLY, &prot)) {', 'if (0) {'),
    ('any exe taken', 'if (!known_exe()) {', 'if (0) {'),
    ('one site unchecked', 'if (at32(REFS[i].at) != TABLE + REFS[i].offset) return 0;', 'if (i && at32(REFS[i].at) != TABLE + REFS[i].offset) return 0;'),
    ('the image size unchecked', '|| nt->OptionalHeader.SizeOfImage < TABLE + OLD_ROWS * ROW - IMAGE', ''),
    ('family unchecked', '|| row->family > MAX_FAMILY', ''),
    ('tech unchecked', 'else return "tech is not none, clan, sphere or both";', ''),
    ('ammo unchecked', 'else return "ammo is not yes or no";', ''),
    ('id range unchecked', '|| !row->label || row->label >= 0x10000', ''),
    ('field count unchecked', 'if (n != 5) return "wants name family tech ammo label";', ''),
    ('row count unchecked', 'if (*count == MAX_ROWS - OLD_ROWS) return "too many rows, 127 weapons in all";', 'if (*count == MAX_ROWS - OLD_ROWS + 1) return "x";'),
    ('game names unchecked', 'if (game_has_name(rows[*count].name)) return "the table already has that name";', ''),
    ('repeats unchecked', 'if (same_name(rows[i].name, rows[*count].name)) return "that name is listed twice";', ';'),
    ('text unchecked', 'return "a character that is not plain text";', 'continue;'),
    ('messages unchecked', 'if (!found) {', 'if (0) {'),
    ('file size unchecked', '&& n <= limit', ''),
    ('memory not freed', 'if (text) VirtualFree(text, 0, MEM_RELEASE);', ''),
    ('a bad row kept the good ones', 'if (bad) {', 'if (0) {'),
    ('no log', 'WriteFile(f, g_log, g_log_len, &done, NULL);', ''),
    ('the turret call not redirected', 'if (!write_sites(&at, &value, &size, 1)) {', 'if (0) {'),
    ('the turret sites unchecked', 'if (!turret_sites()) {', 'if (0) {'),
    ('the call site unchecked', 'for (i = 0; i < TURRET_SITE_COUNT; i++)', 'for (i = 1; i < TURRET_SITE_COUNT; i++)'),
    ('the last turret site unchecked', '{DEG_TO_RAD, 4, 0xa2529983}, {DEG_TO_RAD + 4, 4, 0x3f91df46},',
     '{DEG_TO_RAD, 4, 0xa2529983},'),
    ("the game's setup not run", '((SetupFn)TURRET_SETUP)(turret, anim, def);', ''),
    ('PITCH not read', 'if (!limits || !((Vec2Fn)READER_VEC2)(limits, "PITCH", pitch)) return;', 'return;'),
    ('PITCH read outside LIMITS', '((FindFn)READER_FIND)(def, "LIMITS")', 'def'),
    ('the setup\'s yaw not kept', '*(const float*)(turret + 0x204), *(const float*)(turret + 0x208)',
     '-6.2831855f, 6.2831855f'),
    ('degrees taken as radians', 'rad = *(const double*)DEG_TO_RAD;', 'rad = 1;'),
    ('another default low pitch', '{-90.0f, 90.0f}', '{-89.0f, 90.0f}'),
    ("the turrets' line lost", 'log_line("turrets: LIMITS / PITCH in aiTurrets.zrd is read", 0, NULL);', ''),
    ('the turrets left out', '  apply_turrets();\n', '\n'),
]


def breaks(folder, base_bytes):
    source = (HERE / 'proxy' / 'iforce2_proxy.c').read_text()
    missed = []
    for what, old, new in BREAKS:
        if old not in source:
            missed.append(f'{what}: its text is gone')
            continue
        src = folder / 'broken.c'
        src.write_text(source.replace(old, new))
        out = folder / 'broken.dll'
        run = subprocess.run(pi.build_command(src, HERE / 'proxy' / 'iforce2_proxy.def', out), capture_output=True)
        if run.returncode:
            missed.append(f'{what}: did not build: {run.stderr[:200]!r}')
            continue
        dll = out.read_bytes()
        try:
            found = suite(base_bytes, dll)
        except (UcError, KeyError, struct.error, ValueError) as e:
            found = [repr(e)]
        print(f'  {what}: {found[0] if found else "NOT CAUGHT"}'[:125])
        if not found:
            missed.append(what)
    return len(BREAKS) - len(missed), missed


def main():
    base_bytes = t.OFFICIAL
    if '--base' in sys.argv:
        path = Path(sys.argv[sys.argv.index('--base') + 1])
        base_bytes = path.read_bytes()
        print(f'base {path.name}, sha256 {hashlib.sha256(base_bytes).hexdigest()}')
    t.ORIGINAL = base_bytes
    failures = []
    (ROOT / 'build').mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT / 'build', prefix='weaponproxy') as name:
        folder = Path(name)
        dll_path = folder / 'IFORCE2.dll'
        pi.build(dll_path)
        dll = dll_path.read_bytes()
        print(f'built {len(dll)} bytes, sha256 {hashlib.sha256(dll).hexdigest()}')
        print('command:', ' '.join(pi.build_command('proxy/iforce2_proxy.c', 'proxy/iforce2_proxy.def', 'IFORCE2.dll')))
        found = suite(base_bytes, dll)
        print(f'the suite: {"ok" if not found else f"{len(found)} failures"}')
        failures += found
        m = Proxied(base_bytes, dll, [dict(PPC, name=f'G{i}', tech=3, ammo=True) for i in range(pw.MAX_ROWS_PROXY - pw.OLD_ROWS)])
        items, _ = t.fill_counts(m)
        print(f'127 weapons: the store fill holds {items} items')
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            found = check_installer(folder, dll_path)
        print(f'the installer: {"ok" if not found else found}')
        failures += found
        if failures:
            for f in failures[:40]:
                print(' ', f)
            print('FAILED')
            return 1
        n, missed = breaks(folder, base_bytes)
        print(f'breaks: {n} caught' + (f', missed {missed}' if missed else ''))
        failures += missed
    print('FAILED' if failures else 'all good')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
