"""The stand-in IFORCE2.dll (proxy/, README.md) against the unpatched exe in the emulator. The built DLL is mapped with
kernel32 stubbed and its DllMain run; then the same checks as the on-disk patch, with the exe's code pages and the table
really protected, so a stray write faults. Then the turrets' PITCH: the constructor's redirected call run with made-up
definitions through the game's own reader and turn limits, against the limits 0x4a4b30 builds directly. Then ECM_HIDE:
the settings file, and the sensors' five contact calls run through the stand-in with made-up mechs. Then its
refusals, the installer, and breaks of the source, rebuilt each. Then FLYOUT_HEALTH_DECIMALS: the weapon reader's
FLYOUT_HEALTH load run on made-up values, with the line and without. Then FLYOUT_IGNORE_OWN: the shot frame's two
redirected calls run on made-up definitions and shots. Then MORE_SKINS: the settings line, the names checked in a made-up
Mech3Msg.dll, and the AI's cap, Instant Action's clamp, the lobby's colour list and its three names run. Then
SKIN_SLOTS: the settings line and the code it changes (test_skin_slots.py runs the lab with it). Then the
critical-hit crash fix: CriticalPick's part loop run on
made-up weapons, against the unpatched exe's. Then the vehicles' lasers, and a designator beam's whole start, frame and
stop with sounds that play and sounds that can't. Then a new campaign's call (test_new_campaign.py runs the campaign
with it). Then the loadout weapons' call (test_loadout_tech.py runs the mech reader with it). Then the target's voice: the player's new target set on every kind of
entity (the exe's own vtables), what it plays and for which names, against the unpatched exe's.

    python tools/weapon-patch/test_proxy.py [--base OTHER.exe] [--breaks WORD]

--breaks WORD runs only the breaks whose name holds WORD, or any of WORD,WORD (the ones for the code that changed).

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
from types import SimpleNamespace

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import proxy_install as pi  # noqa: E402
import test_weapon_patch as t  # noqa: E402
from original import STACK_TOP  # noqa: E402
from unicorn import UC_HOOK_CODE, UC_PROT_EXEC, UC_PROT_READ, UC_PROT_WRITE, UcError  # noqa: E402
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBP, UC_X86_REG_EBX, UC_X86_REG_ECX,  # noqa: E402
                               UC_X86_REG_EDI, UC_X86_REG_EDX, UC_X86_REG_EFLAGS, UC_X86_REG_EIP, UC_X86_REG_ESI,
                               UC_X86_REG_ESP, UC_X86_REG_FPTAG)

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
        # The target voices' line, written last, is kept apart: check_voice and unchanged() check it and its call.
        self.voice_log, cut = None, self.log.rfind(VOICE_PREFIX)
        if cut >= 0 and self.log[cut - 2:cut] in (b'', b'\r\n'):
            self.voice_log, self.log = self.log[cut:].removesuffix(b'\r\n'), self.log[:cut]
        # So is the loadout weapons' line, written just before it: check_loadout and unchanged() check it and its call.
        self.loadout_log, cut = None, self.log.rfind(LOADOUT_PREFIX)
        if cut >= 0 and self.log[cut - 2:cut] in (b'', b'\r\n'):
            self.loadout_log, self.log = self.log[cut:].removesuffix(b'\r\n'), self.log[:cut]
        # So is the new campaigns' line, written just before it: check_campaign and unchanged() check it and its call.
        self.campaign_log, cut = None, self.log.rfind(CAMPAIGN_PREFIX)
        if cut >= 0 and self.log[cut - 2:cut] in (b'', b'\r\n'):
            self.campaign_log, self.log = self.log[cut:].removesuffix(b'\r\n'), self.log[:cut]
        # So is the designator beams' line, written just before it: check_pitch and unchanged() check it and its range.
        self.pitch_log, cut = None, self.log.rfind(PITCH_PREFIX)
        if cut >= 0 and self.log[cut - 2:cut] in (b'', b'\r\n'):
            self.pitch_log, self.log = self.log[cut:].removesuffix(b'\r\n'), self.log[:cut]
        # So is the line of the vehicles' lasers, written just before it: check_beam and unchanged() check it and its ranges.
        self.beam_log, cut = None, self.log.rfind(BEAM_PREFIX)
        if cut >= 0 and self.log[cut - 2:cut] in (b'', b'\r\n'):
            self.beam_log, self.log = self.log[cut:].removesuffix(b'\r\n'), self.log[:cut]
        # So is the critical-hit line, written just before it: check_crit and unchanged() check it and its range.
        self.crit_log, cut = None, self.log.rfind(CRIT_PREFIX)
        if cut >= 0 and self.log[cut - 2:cut] in (b'', b'\r\n'):
            self.crit_log, self.log = self.log[cut:].removesuffix(b'\r\n'), self.log[:cut]
        # And the settings file's skipped lines, written before ECM's: check_settings checks them.
        keep = self.log.split(b'\r\n')
        self.skipped = [x for x in keep if x.startswith(SKIP_PREFIX)]
        self.log = b'\r\n'.join(x for x in keep if not x.startswith(SKIP_PREFIX))
        # So is SKIN_SLOTS's, written just before it: check_slots checks it and its sites.
        self.slots_log, cut = None, self.log.rfind(SLOTS_PREFIX)
        if cut >= 0 and self.log[cut - 2:cut] in (b'', b'\r\n'):
            self.slots_log, self.log = self.log[cut:].removesuffix(b'\r\n'), self.log[:cut]
        # So is MORE_SKINS's, written just before it: check_skins checks it and its sites.
        self.skins_log, cut = None, self.log.rfind(SKINS_PREFIX)
        if cut >= 0 and self.log[cut - 2:cut] in (b'', b'\r\n'):
            self.skins_log, self.log = self.log[cut:].removesuffix(b'\r\n'), self.log[:cut]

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
        """Each changed code byte, outside the crash fixes' ranges and the skins' sites."""
        return [i + TEXT[0] for i, (x, y) in enumerate(zip(self.before, self.after())) if x != y
                and i + TEXT[0] not in CRIT_REL and i + TEXT[0] not in BEAM_REL and i + TEXT[0] not in PITCH_REL
                and i + TEXT[0] not in SKIN_REL and i + TEXT[0] not in VOICE_REL and i + TEXT[0] not in CAMPAIGN_REL
                and i + TEXT[0] not in LOADOUT_REL and i + TEXT[0] not in SLOT_REL]

    def skin_bytes(self):
        return {a: self.cpu.read(a, 1)[0] for a in sorted(SKIN_REL)}

    def crit_state(self):
        """The critical-hit line and range: 'on', 'off', or what they hold."""
        got = (self.crit_log, self.cpu.read(CRIT_SITE, CRIT_LEN))
        if got == (CRIT_ON_LINE, CRIT_NEW):
            return 'on'
        old = self.before[CRIT_SITE - TEXT[0]:CRIT_SITE - TEXT[0] + CRIT_LEN]
        return 'off' if got == (CRIT_OFF_LINE, old) else repr((got[0], got[1].hex()))

    def beam_state(self):
        """The line and ranges of the vehicles' lasers: 'on', 'off', or what they hold."""
        got = (self.beam_log, *(self.cpu.read(a, len(new)) for a, new in BEAM_NEW.items()))
        if got == (BEAM_ON_LINE, *BEAM_NEW.values()):
            return 'on'
        old = [self.before[a - TEXT[0]:a - TEXT[0] + len(new)] for a, new in BEAM_NEW.items()]
        return 'off' if got == (BEAM_OFF_LINE, *old) else repr((got[0], *(x.hex() for x in got[1:])))

    def pitch_state(self):
        """The designator beams' line and range: 'on', 'off', or what they hold."""
        got = (self.pitch_log, self.cpu.read(PITCH, len(PITCH_NEW)))
        if got == (PITCH_ON_LINE, PITCH_NEW):
            return 'on'
        old = self.before[PITCH - TEXT[0]:PITCH - TEXT[0] + len(PITCH_NEW)]
        return 'off' if got == (PITCH_OFF_LINE, old) else repr((got[0], got[1].hex()))

    def voice_state(self):
        """The target voices' line and call: 'on', 'off', or what they hold."""
        rel, = struct.unpack('<i', self.cpu.read(TARGET_CALL + 1, 4))
        if self.voice_log == VOICE_ON_LINE and self.dll_base <= TARGET_CALL + 5 + rel < self.dll_end:
            return 'on'
        old = self.before[TARGET_CALL + 1 - TEXT[0]:TARGET_CALL + 5 - TEXT[0]]
        same = self.cpu.read(TARGET_CALL + 1, 4) == old
        return 'off' if self.voice_log == VOICE_OFF_LINE and same else repr((self.voice_log, hex(rel & 0xffffffff)))

    def campaign_state(self):
        """The new campaigns' line and call: 'on', 'off', or what they hold."""
        rel, = struct.unpack('<i', self.cpu.read(CAMPAIGN_CALL + 1, 4))
        if self.campaign_log == CAMPAIGN_ON_LINE and self.dll_base <= CAMPAIGN_CALL + 5 + rel < self.dll_end:
            return 'on'
        old = self.before[CAMPAIGN_CALL + 1 - TEXT[0]:CAMPAIGN_CALL + 5 - TEXT[0]]
        same = self.cpu.read(CAMPAIGN_CALL + 1, 4) == old
        return 'off' if self.campaign_log == CAMPAIGN_OFF_LINE and same else repr((self.campaign_log, hex(rel & 0xffffffff)))

    def loadout_state(self):
        """The loadout weapons' line and call: 'on', 'off', or what they hold."""
        got = self.cpu.read(LOADOUT_CALL, 6)
        rel, = struct.unpack('<i', got[1:5])
        if self.loadout_log == LOADOUT_ON_LINE and got[0] == 0xe8 and got[5] == 0x90 and \
                self.dll_base <= LOADOUT_CALL + 5 + rel < self.dll_end:
            return 'on'
        same = got == self.before[LOADOUT_CALL - TEXT[0]:LOADOUT_CALL + 6 - TEXT[0]]
        return 'off' if self.loadout_log == LOADOUT_OFF_LINE and same else repr((self.loadout_log, got.hex()))

    def text_perms(self):
        return {(s, e, p) for s, e, p in self.cpu.uc.mem_regions() if s < TEXT[0] + TEXT[1] and e >= TEXT[0]
                and not (s == t.IMAGE_BASE and e < TEXT[0])}


def unchanged(m, what, want_log, turrets=False, crit=True):
    """No weapons added. turrets: the exe is one the stand-in knows, so the turret call is redirected all the same
    and the log has the turrets' line after the weapons'; else nothing changes and the log is one line. crit: the
    critical-hit fix, the vehicles' lasers', the designator beams', the new campaigns', the loadout weapons' and the target voices are in
    all the same; else each says no changes."""
    out = t.fails(f'{what}: DllMain', m.main_result, 1)
    out += t.fails(f'{what}: the critical-hit fix', m.crit_state(), 'on' if crit else 'off')
    out += t.fails(f"{what}: the vehicles' lasers' fix", m.beam_state(), 'on' if crit else 'off')
    out += t.fails(f"{what}: the designator beams' fix", m.pitch_state(), 'on' if crit else 'off')
    out += t.fails(f'{what}: the new campaigns', m.campaign_state(), 'on' if crit else 'off')
    out += t.fails(f'{what}: the loadout weapons', m.loadout_state(), 'on' if crit else 'off')
    out += t.fails(f'{what}: the target voices', m.voice_state(), 'on' if crit else 'off')
    changed = [a for a in m.changed() if not (turrets and a in TURRET_REL)]
    if changed:
        out.append(f'{what}: the exe changed at {changed[0]:#x}')
    if turrets and not hooked(m):
        out.append(f'{what}: the turret call not redirected to the stand-in')
    if m.allocs:
        out.append(f'{what}: memory left allocated')
    out += protections(m, what)
    lines = m.log.split(b'\r\n')
    if want_log.encode() not in lines[0] or lines[1:] != ([TURRET_LOG_LINE, ECM_NONE_LINE, FLYOUT_NONE_LINE, OWN_NONE_LINE, b'']
                                                          if turrets else [b'']):
        out.append(f'{what}: the log says {m.log!r}, wanted {want_log!r}' + (' and the turrets\', ECM\'s and FLYOUT_HEALTH\'s lines'
                                                                             if turrets else ' on one line'))
    return out


TURRET_LOG_LINE = pi.MARKER + b': ' + TURRET_LOG
ECM_NONE_LINE = pi.MARKER + b': ECM: as in the original: no weapon-patch-settings.txt it can read'
FLYOUT_NONE_LINE = pi.MARKER + b': FLYOUT_HEALTH: as in the original: no weapon-patch-settings.txt it can read'
FLYOUT_NO_LINE = pi.MARKER + b': FLYOUT_HEALTH: as in the original: no FLYOUT_HEALTH_DECIMALS line'
OWN_NONE_LINE = pi.MARKER + b': FLYOUT_IGNORE_OWN: as in the original: no weapon-patch-settings.txt it can read'
OWN_NO_LINE = pi.MARKER + b': FLYOUT_IGNORE_OWN: as in the original: no FLYOUT_IGNORE_OWN line'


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
                   b'\r\n' + ECM_NONE_LINE + b'\r\n' + FLYOUT_NONE_LINE + b'\r\n' + OWN_NONE_LINE + b'\r\n')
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
    out += unchanged(Proxied(base_bytes, dll, [PPC], edit=small), 'a small image', 'not an exe', crit=False)
    out += unchanged(Proxied(base_bytes, dll, [PPC], base=0x500000), 'loaded elsewhere', 'not an exe', crit=False)
    return out


def check_exes(dll):
    """Exes it must leave alone, with good rows: Pirate's Moon's, and an exe patched on disk."""
    out = unchanged(Proxied(pw.build(t.OFFICIAL, [PPC]), dll, [PPC]), 'an on-disk patched exe', 'not an exe')
    pm = ROOT / 'game' / 'pm' / 'Mech3.exe'
    if pm.is_file():
        out += unchanged(Proxied(pm.read_bytes(), dll, [PPC], exe='pm'), "Pirate's Moon's exe", 'not an exe', crit=False)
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


def u2f(x):
    return struct.unpack('<f', struct.pack('<I', x))[0]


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
                       [pi.MARKER + b': turrets: no changes: the turret setup differs from Mech3.exe 1.2\'s',
                        ECM_NONE_LINE, FLYOUT_NONE_LINE, OWN_NONE_LINE, b''])
        if any(a in TURRET_REL for a in m.changed()):
            out.append(f'{what}: the turret call changed')
    return out


# ---- ECM_HIDE (iforce2_proxy.c, ECM; docs/ai.md, the sensors) ----

CONTACT_MAKE = 0x4a9530
CONTACT_CALLS = (0x4a9444, 0x4a9512, 0x4a976d, 0x4a9a45, 0x4a9e55)
CONTACT_REL = {a + 1 + i: 1 for a in CONTACT_CALLS for i in range(4)}
# Each byte the hook relies on besides the calls (iforce2_proxy.c's ECM_SITES): one differing leaves ECM alone.
ECM_SITES = (*range(0x4a9530, 0x4a9533), *range(0x4a967d, 0x4a9680), *range(0x4a95d9, 0x4a95e0),
             *range(0x4a960e, 0x4a9622), *range(0x4a80cf, 0x4a80d2), *range(0x4a8134, 0x4a813a),
             *(a + i for a in CONTACT_CALLS for i in range(5)))
SETTINGS = 'weapon-patch-settings.txt'
MADE = 0x0c0ffee0  # what the stubbed 0x4a9530 answers


def ecm_line(text):
    return pi.MARKER + b': ECM: ' + text.encode()


def ecm_hooked(m):
    """Each contact call's target: 'game' (0x4a9530), 'stand-in' (inside the DLL) or 'other'."""
    out = []
    for a in CONTACT_CALLS:
        to = (a + 5 + m.r32(a + 1)) & 0xffffffff
        out.append('game' if to == CONTACT_MAKE else 'stand-in' if m.dll_base <= to < m.dll_end else 'other')
    return out


def getter(m, value):
    """A method that answers value (mov eax, imm32; ret)."""
    return m.cpu.code(b'\xb8' + struct.pack('<I', value) + b'\xc3')


def thing(m, size, slots):
    """An object whose vtable answers each slot's value."""
    vt = m.new(0x100)
    for slot, value in slots.items():
        m.cpu.u32(vt + slot, getter(m, value))
    p = m.new(size)
    m.cpu.u32(p, vt)
    return p


def sensor_case(m, ecm=1, enemy=True, vehicle=True, mech=True, team=True, seen=True):
    """A record whose observer's team is bit 2, and a seen vehicle (its own vt+0x2c) with its mech."""
    mech_p = m.new(0x400)
    m.cpu.u32(mech_p + 0x3cc, ecm & 0xffffffff)
    v = thing(m, 0x100, {0x50: mech_p if mech else 0})
    m.cpu.u32(m.r32(v) + 0x2c, getter(m, v if vehicle else 0))
    m.cpu.u32(v + 0xc8, 0x6 if enemy else 0x1)
    team_p = m.new(0x100)
    m.cpu.u32(team_p + 0xc0, 0x4)
    observer = thing(m, 0x100, {0x28: team_p if team else 0})
    record = m.new(0x44)
    m.cpu.u32(record + 4, observer)
    return record, v if seen else 0


def run_contact_call(m, site, record, seen, d2, vis=0x5a5a5a01):
    """One contact call as the exe makes it: the four arguments pushed, ECX the record, through whatever is at site.
    0x4a9530 is a stub that records its arguments and answers MADE. Returns (eax, calls, problems)."""
    if not hasattr(m, 'contact_calls'):  # one stub per machine: each hook added would run it again
        m.contact_calls = []
        m.cpu.stub_function(CONTACT_MAKE, lambda c: m.contact_calls.append((c.ecx, c.arg(0), c.arg(1), c.arg(2),
                                                                            c.arg(3))) or MADE, pop_bytes=0x10)
    calls = m.contact_calls
    calls.clear()
    offset = m.new(12)
    esp = STACK_TOP - 0x2000
    m.cpu.write(esp, struct.pack('<IIII', seen, offset, d2, vis))
    regs = {UC_X86_REG_ESI: 0x1234567, UC_X86_REG_EDI: 0x7654321, UC_X86_REG_EBX: 0x2468ace, UC_X86_REG_EBP: 0x13579bd}
    for r, v in regs.items():
        m.cpu.uc.reg_write(r, v)
    m.cpu.uc.reg_write(UC_X86_REG_ESP, esp)
    m.cpu.uc.reg_write(UC_X86_REG_ECX, record)
    m.cpu.uc.emu_start(site, site + 5, count=1_000_000)
    out = []
    if m.cpu.uc.reg_read(UC_X86_REG_EIP) != site + 5:
        out.append('the call did not come back')
    if m.cpu.uc.reg_read(UC_X86_REG_ESP) != esp + 0x10:
        out.append('the stack is not as ret 0x10 leaves it')
    if any(m.cpu.uc.reg_read(r) != v for r, v in regs.items()):
        out.append('a saved register differs after the call')
    if calls and calls != [(record, seen, offset, d2, vis)]:
        out.append(f'0x4a9530 was called with {calls}, wanted the record and the four arguments as pushed')
    return m.eax(), len(calls), out


# Each: what, sensor_case's arguments, the distance, hidden (True: no contact, 0x4a9530 not called).
ECM_CASES = [
    ('an enemy with ECM beyond', {}, 401.0, True),
    ('an enemy with ECM far beyond', {'ecm': 2}, 3000.0, True),
    ('an enemy with ECM inside', {}, 399.0, False),
    ('an enemy with ECM at the range', {}, 400.0, False),
    ('an enemy without ECM', {'ecm': 0}, 900.0, False),
    ('an ECM count below 0', {'ecm': -1}, 900.0, False),
    ('an ally with ECM', {'enemy': False}, 900.0, False),
    ('no vehicle', {'vehicle': False}, 900.0, False),
    ('a vehicle that is no mech', {'mech': False}, 900.0, False),
    ('an observer with no team', {'team': False}, 900.0, False),
    ('nothing seen', {'seen': False}, 900.0, False),
]


def check_ecm(base_bytes, dll):
    out = []
    plain = Proxied(base_bytes, dll, [PPC])
    out += t.fails('no settings: the calls are the game\'s', ecm_hooked(plain), ['game'] * 5)
    refusals = {
        'an empty file': (b'', 'as in the original: no ECM_HIDE line'),
        'only comments': (b'# ECM_HIDE 400\n\n  # nothing\n', 'as in the original: no ECM_HIDE line'),
        'lower case': (b'ecm_hide 400\n', 'as in the original: no ECM_HIDE line'),
        'no number': (b'ECM_HIDE\n', 'wants ECM_HIDE and a number'),
        'two numbers': (b'ECM_HIDE 400 500\n', 'wants ECM_HIDE and a number'),
        '0 metres': (b'ECM_HIDE 0\n', 'not 1 to 50000'),
        '50001 metres': (b'ECM_HIDE 50001\n', 'not 1 to 50000'),
        'a decimal': (b'ECM_HIDE 400.5\n', 'not 1 to 50000'),
        'a minus': (b'ECM_HIDE -400\n', 'not 1 to 50000'),
        'twice': (b'ECM_HIDE 400\nECM_HIDE 500\n', 'there twice'),
        'a NUL': (b'ECM_HIDE 400\n\0', 'not plain text'),
        'too big a file': (b'#' * 0x10001, 'as in the original: no weapon-patch-settings.txt it can read'),
    }
    for what, (text, want) in refusals.items():
        m = Proxied(base_bytes, dll, [PPC], files={SETTINGS: text})
        lines = m.log.split(b'\r\n')
        out += t.fails(f'{what}: the weapons', lines[0], pi.MARKER + b': weapons in the lab: 38')
        out += t.fails(f'{what}: the turrets', lines[1], TURRET_LOG_LINE)
        if len(lines) != 6 or want.encode() not in lines[2] or not lines[2].startswith(ecm_line('')):
            out.append(f'{what}: the log says {m.log!r}, wanted an ECM line with {want!r}')
        elif not lines[3].startswith(pi.MARKER + b': FLYOUT_HEALTH: ') or b'a decimal is read' in lines[3]:
            out.append(f'{what}: the FLYOUT_HEALTH line says {lines[3]!r}')
        elif not lines[4].startswith(own_line('')) or b"don't hit" in lines[4]:
            out.append(f'{what}: the FLYOUT_IGNORE_OWN line says {lines[4]!r}')
        out += t.fails(f'{what}: the calls', ecm_hooked(m), ['game'] * 5)
    shipped = (HERE / 'package' / 'weapon-patch-settings.txt').read_bytes().replace(b'\n', b'\r\n')  # as the zip has it
    m = Proxied(base_bytes, dll, [PPC], files={SETTINGS: shipped})
    out += t.fails('the shipped settings: the log', m.log.split(b'\r\n')[2], ecm_line('as in the original: no ECM_HIDE line'))
    out += t.fails('the shipped settings: the calls', ecm_hooked(m), ['game'] * 5)
    turned_on = shipped.replace(b'# ECM_HIDE 400', b'ECM_HIDE 400')
    out += t.fails('the shipped settings have the line to turn on', turned_on != shipped, True)
    for text, metres in ((b'ECM_HIDE 400\n', 400), (b'# hide beyond\r\n  ECM_HIDE\t1   # metres\r\n', 1),
                         (b'ECM_HIDE 50000', 50000), (turned_on, 400)):
        m = Proxied(base_bytes, dll, files={SETTINGS: text})
        want = ecm_line(f'a mech carrying ECM is hidden from its enemies beyond ECM_HIDE metres: {metres}')
        out += t.fails(f'ECM_HIDE {metres}: the log', m.log.split(b'\r\n')[1:],
                       [TURRET_LOG_LINE, want, FLYOUT_NO_LINE, OWN_NO_LINE, b''])
        out += t.fails(f'ECM_HIDE {metres}: the calls', ecm_hooked(m), ['stand-in'] * 5)
        stray = [a for a in m.changed() if a not in TURRET_REL and a not in CONTACT_REL]
        if stray:
            out.append(f'ECM_HIDE {metres}: a change off the calls, at {stray[0]:#x}')
        out += protections(m, f'ECM_HIDE {metres}')
    # Each call, with each case: hidden ones make no contact; the rest reach 0x4a9530 with the arguments as pushed.
    m = Proxied(base_bytes, dll, [PPC], files={SETTINGS: b'ECM_HIDE 400\n'})
    nan = 0x7fc00000
    for site in CONTACT_CALLS:
        for what, case, metres, hidden in ECM_CASES:
            record, seen = sensor_case(m, **case)
            eax, calls, problems = run_contact_call(m, site, record, seen, f2u(metres * metres))
            out += [f'{site:#x}, {what}: {e}' for e in problems]
            out += t.fails(f'{site:#x}, {what}: 0x4a9530 calls', calls, 0 if hidden else 1)
            out += t.fails(f'{site:#x}, {what}: the answer', eax, 0 if hidden else MADE)
        record, seen = sensor_case(m)
        out += t.fails(f'{site:#x}, a NaN distance: 0x4a9530 calls', run_contact_call(m, site, record, seen, nan)[1], 1)
    # Without the line, an ECM enemy far off is the game's as ever.
    for site in CONTACT_CALLS:
        record, seen = sensor_case(plain)
        out += t.fails(f'no ECM_HIDE, {site:#x}: 0x4a9530 calls', run_contact_call(plain, site, record, seen,
                                                                                    f2u(3000.0 ** 2))[1], 1)
    # Any one byte the hook relies on different: ECM left alone, the rest as usual.
    for site in ECM_SITES:
        def edit(cpu, site=site):
            cpu.write(site, bytes([cpu.read(site, 1)[0] ^ 1]))
        m = Proxied(base_bytes, dll, [PPC], files={SETTINGS: b'ECM_HIDE 400\n'}, edit=edit)
        what = f'ECM site {site:#x} different'
        out += t.fails(f'{what}: the log', m.log.split(b'\r\n'),
                       [pi.MARKER + b': weapons in the lab: 38', TURRET_LOG_LINE,
                        ecm_line('no changes: the sensors differ from Mech3.exe 1.2\'s'), FLYOUT_NO_LINE, OWN_NO_LINE, b''])
        if any(a in CONTACT_REL for a in m.changed()):
            out.append(f'{what}: a contact call changed')
    return out


# ---- FLYOUT_HEALTH_DECIMALS (iforce2_proxy.c, FLYOUT_HEALTH; docs/discoveries.md) ----

FLYOUT_SITE = 0x5842c9  # mov eax, [ebx+0x100]; fild [edx+0xc]: 9 bytes, the call and four nops
FLYOUT_REL = {a: 1 for a in range(FLYOUT_SITE, FLYOUT_SITE + 9)}
READ_FROM, READ_TO = 0x5842c6, 0x5842da  # mov edx, [eax+4] .. the je after the store
# Each byte the hook relies on (iforce2_proxy.c's FLYOUT_SITES): one differing leaves the reader alone.
FLYOUT_SITES = (*range(0x5842ad, 0x5842b2), *range(0x5f1f20, 0x5f1f2e), *range(0x5842bd, 0x5842da))
INT, FLOAT, STRING = 1, 2, 3


def flyout_line(text):
    return pi.MARKER + b': FLYOUT_HEALTH: ' + text.encode()


FLYOUT_ON_LINE = flyout_line('a decimal is read as a decimal (FLYOUT_HEALTH_DECIMALS)')


def flyout_hooked(m):
    """What is at the site: 'game' (the original bytes), 'stand-in' (a call into the DLL and four nops), or 'other'."""
    code = m.cpu.read(FLYOUT_SITE, 9)
    if code == bytes.fromhex('8b8300010000db420c'):
        return 'game'
    to = (FLYOUT_SITE + 5 + m.r32(FLYOUT_SITE + 1)) & 0xffffffff
    if code[0] == 0xe8 and code[5:] == b'\x90' * 4 and m.dll_base <= to < m.dll_end:
        return 'stand-in'
    return 'other'


def run_reader(m, kind, value, model=0x5e5e5e5e):
    """The reader's FLYOUT_HEALTH load as the exe runs it: EAX the key's node (+4 its list: the value's type at +8,
    the value at +0xc), EBX the definition. Returns (the stored +0x80's bits, EAX, ZF, problems)."""
    node, lst, d = m.new(0x10), m.new(0x20), m.new(0x200)
    m.cpu.u32(node + 4, lst)
    m.cpu.u32(lst + 8, kind)
    m.cpu.u32(lst + 0xc, value)
    m.cpu.u32(d + 0x100, model)
    m.cpu.u32(d + 0x80, 0xdeadbeef)
    esp = STACK_TOP - 0x2000
    regs = {UC_X86_REG_ESI: 0x1234567, UC_X86_REG_EDI: 0x7654321, UC_X86_REG_EBP: 0x13579bd}
    for r, v in regs.items():
        m.cpu.uc.reg_write(r, v)
    m.cpu.uc.reg_write(UC_X86_REG_ESP, esp)
    m.cpu.uc.reg_write(UC_X86_REG_EBX, d)
    m.cpu.uc.reg_write(UC_X86_REG_EAX, node)
    m.cpu.uc.emu_start(READ_FROM, READ_TO, count=1_000)
    out = []
    if m.cpu.uc.reg_read(UC_X86_REG_EIP) != READ_TO:
        out.append('the load did not come back')
    if m.cpu.uc.reg_read(UC_X86_REG_ESP) != esp:
        out.append('the stack moved')
    if any(m.cpu.uc.reg_read(r) != v for r, v in regs.items()) or m.cpu.uc.reg_read(UC_X86_REG_EBX) != d:
        out.append('a saved register differs')
    if m.cpu.uc.reg_read(UC_X86_REG_EDX) != lst:
        out.append('EDX is not the list')
    zf = bool(m.cpu.uc.reg_read(UC_X86_REG_EFLAGS) & 0x40)
    return m.r32(d + 0x80), m.eax(), zf, out


# Each: what, the item's type and value, the health stored with the line (as a float's bits).
FLYOUT_CASES = [
    ('a decimal 0.1', FLOAT, f2u(0.1), f2u(0.1)),
    ('a decimal 1.0', FLOAT, f2u(1.0), f2u(1.0)),
    ('a decimal 2.5', FLOAT, f2u(2.5), f2u(2.5)),
    ('a decimal 0.0', FLOAT, f2u(0.0), f2u(0.0)),
    ('a whole 1', INT, 1, f2u(1.0)),
    ('a whole 50', INT, 50, f2u(50.0)),
    ('a whole -1', INT, 0xffffffff, f2u(-1.0)),
]


def check_flyout(base_bytes, dll):
    out = []
    plain = Proxied(base_bytes, dll, [PPC])
    out += t.fails('no settings: the reader is the game\'s', flyout_hooked(plain), 'game')
    out += t.fails('no settings: the log', plain.log.split(b'\r\n')[3], FLYOUT_NONE_LINE)
    refusals = {
        'an empty file': (b'', 'as in the original: no FLYOUT_HEALTH_DECIMALS line'),
        'only comments': (b'# FLYOUT_HEALTH_DECIMALS\n', 'as in the original: no FLYOUT_HEALTH_DECIMALS line'),
        'ECM_HIDE alone': (b'ECM_HIDE 400\n', 'as in the original: no FLYOUT_HEALTH_DECIMALS line'),
        'with a number': (b'FLYOUT_HEALTH_DECIMALS 1\n', 'no changes: weapon-patch-settings.txt line 1'),
        'with a word': (b'FLYOUT_HEALTH_DECIMALS on\n', 'wants FLYOUT_HEALTH_DECIMALS alone'),
        'twice': (b'FLYOUT_HEALTH_DECIMALS\nFLYOUT_HEALTH_DECIMALS\n', 'there twice'),
        'lower case': (b'flyout_health_decimals\n', 'as in the original: no FLYOUT_HEALTH_DECIMALS line'),
    }
    for what, (text, want) in refusals.items():
        m = Proxied(base_bytes, dll, [PPC], files={SETTINGS: text})
        lines = m.log.split(b'\r\n')
        if len(lines) != 6 or want.encode() not in lines[3] or not lines[3].startswith(flyout_line('')):
            out.append(f'{what}: the log says {m.log!r}, wanted a FLYOUT_HEALTH line with {want!r}')
        out += t.fails(f'{what}: the reader', flyout_hooked(m), 'game')
    shipped = (HERE / 'package' / 'weapon-patch-settings.txt').read_bytes().replace(b'\n', b'\r\n')
    m = Proxied(base_bytes, dll, [PPC], files={SETTINGS: shipped})
    out += t.fails('the shipped settings: the FLYOUT_HEALTH line', m.log.split(b'\r\n')[3], FLYOUT_NO_LINE)
    out += t.fails('the shipped settings: the reader', flyout_hooked(m), 'game')
    turned_on = shipped.replace(b'\r\n# FLYOUT_HEALTH_DECIMALS\r\n', b'\r\nFLYOUT_HEALTH_DECIMALS\r\n')
    out += t.fails('the shipped settings have the line to turn on', turned_on != shipped, True)
    both = turned_on.replace(b'# ECM_HIDE 400', b'ECM_HIDE 400')
    for what, text, ecm in (('the line', b'FLYOUT_HEALTH_DECIMALS\n', False),
                            ('the line with spaces and a comment', b'  FLYOUT_HEALTH_DECIMALS\t# decimals\r\n', False),
                            ('the shipped settings turned on', turned_on, False), ('both settings on', both, True)):
        m = Proxied(base_bytes, dll, files={SETTINGS: text})
        lines = m.log.split(b'\r\n')
        out += t.fails(f'{what}: the FLYOUT_HEALTH line', lines[3:], [FLYOUT_ON_LINE, OWN_NO_LINE, b''])
        out += t.fails(f'{what}: ECM', ecm_hooked(m), ['stand-in' if ecm else 'game'] * 5)
        out += t.fails(f'{what}: the reader', flyout_hooked(m), 'stand-in')
        stray = [a for a in m.changed() if a not in TURRET_REL and a not in FLYOUT_REL and a not in CONTACT_REL]
        if stray:
            out.append(f'{what}: a change off the site, at {stray[0]:#x}')
        out += protections(m, what)
    # The load itself, with the line and without: a whole number as ever, a decimal as itself only with the line.
    on = Proxied(base_bytes, dll, files={SETTINGS: b'FLYOUT_HEALTH_DECIMALS\n'})
    for what, kind, value, want in FLYOUT_CASES:
        for model in (0x5e5e5e5e, 0):
            got, eax, zf, problems = run_reader(on, kind, value, model)
            out += [f'{what}, model {model:#x}: {e}' for e in problems]
            out += t.fails(f'{what}, model {model:#x}: the health', hex(got), hex(want))
            out += t.fails(f'{what}, model {model:#x}: EAX the model', eax, model)
            out += t.fails(f'{what}, model {model:#x}: ZF from the test', zf, model == 0)
        got = run_reader(plain, kind, value)[0]
        as_int = struct.unpack('<f', struct.pack('<f', float(struct.unpack('<i', struct.pack('<I', value))[0])))[0]
        out += t.fails(f'{what} without the line: the game\'s whole number', hex(got), hex(f2u(as_int)))
    for what, kind in (('a string', STRING), ('a list', 4)):
        out += t.fails(f'{what}: as the game loads it', hex(run_reader(on, kind, 0x5f1f20)[0]),
                       hex(run_reader(plain, kind, 0x5f1f20)[0]))
    # Any one byte the hook relies on different: the reader left alone, the rest as usual.
    for site in FLYOUT_SITES:
        def edit(cpu, site=site):
            cpu.write(site, bytes([cpu.read(site, 1)[0] ^ 1]))
        m = Proxied(base_bytes, dll, [PPC], files={SETTINGS: b'FLYOUT_HEALTH_DECIMALS\n'}, edit=edit)
        what = f'FLYOUT_HEALTH site {site:#x} different'
        out += t.fails(f'{what}: the log', m.log.split(b'\r\n')[3:],
                       [flyout_line('no changes: the weapon reader differs from Mech3.exe 1.2\'s'), OWN_NO_LINE, b''])
        if any(a in FLYOUT_REL for a in m.changed()):
            out.append(f'{what}: the reader changed')
    return out


# ---- FLYOUT_IGNORE_OWN (iforce2_proxy.c, FLYOUT_IGNORE_OWN) ----

SHOT_HIDE, SHOT_SHOW = 0x586160, 0x5861c0
HIDE_CALL, SHOW_CALL = 0x58584e, 0x585887  # the shot frame's calls; each rel32 is a write
OWN_REL = {a + 1 + i: 1 for a in (HIDE_CALL, SHOW_CALL) for i in range(4)}
DEFS, DEF_COUNT, DEF_SIZE = 0x9a0eac, 0x9a0ea8, 0x1f4
MAX_HIDDEN = 1024
# Each byte the hook relies on (iforce2_proxy.c's OWN_SITES and the two calls): one differing leaves the frame alone.
OWN_SITES = (*range(0x58584a, 0x585853), *range(0x585883, 0x58588c), *range(0x585853, 0x58585b),
             *range(0x58588c, 0x585891), *range(0x585719, 0x585720), *range(0x585899, 0x58589b),
             *range(0x586198, 0x58619b), *range(0x5861a2, 0x5861ab), *range(0x4eb6f6, 0x4eb6ff),
             *range(0x5823c0, 0x5823cb), *range(0x58244e, 0x582451), *range(0x582468, 0x58246e))
GAME_CALL_EAX = 0x51515151  # what the stubbed game functions answer


def own_line(text):
    return pi.MARKER + b': FLYOUT_IGNORE_OWN: ' + text.encode()


OWN_ON_LINE = own_line("a shooter's shots don't hit its own shootable shots")


def own_hooked(m):
    """Where the frame's two calls go: 'game' (0x586160 and 0x5861c0), 'stand-in' (both into the DLL), or 'other'."""
    to = [(a + 5 + m.r32(a + 1)) & 0xffffffff for a in (HIDE_CALL, SHOW_CALL)]
    if to == [SHOT_HIDE, SHOT_SHOW]:
        return 'game'
    if all(m.dll_base <= x < m.dll_end for x in to):
        return 'stand-in'
    return 'other'


class Shots:
    """Made-up definitions (DEF_SIZE each, the array at [DEFS], the count at [DEF_COUNT]) and their shot lists; each
    shot's node's flags at +0x24 start as `flags`."""

    def __init__(self, m, n_defs=4):
        self.m = m
        self.defs = m.new(n_defs * DEF_SIZE)
        m.cpu.u32(DEFS, self.defs)
        m.cpu.u32(DEF_COUNT, n_defs)
        self.nodes = []

    def define(self, i, shootable=True, key=True):
        d = self.defs + i * DEF_SIZE
        self.m.cpu.u32(d, 0x5f1f20 if key else 0)
        self.m.cpu.u32(d + 0x6c, 0x10002 | (8 if shootable else 0))
        return d

    def shot(self, d, owner, flags=0x8000013, node=True):
        """A shot put at the head of definition d's list (as spawn does); returns (shot, node or 0)."""
        q, n = self.m.new(0x20), self.m.new(0x30) if node else 0
        self.m.cpu.u32(q, self.m.r32(d + 0x7c))
        self.m.cpu.u32(q + 4, owner)
        self.m.cpu.u32(q + 0xc, n)
        if n:
            self.m.cpu.u32(n + 0x24, flags)
            self.nodes.append(n)
        self.m.cpu.u32(d + 0x7c, q)
        return q, n

    def flags(self, n):
        return self.m.r32(n + 0x24)


def own_stubs(m):
    """The game's 0x586160 and 0x5861c0 as stubs that record (which, ECX, EDX, every node's flags then)."""
    if not hasattr(m, 'shot_calls'):  # one stub per machine
        m.shot_calls = []

        def rec(which):
            return lambda c: m.shot_calls.append((which, c.ecx, c.edx, [m.r32(n + 0x24) for n in m.shot_nodes])) \
                or GAME_CALL_EAX
        m.cpu.stub_function(SHOT_HIDE, rec('hide'), pop_bytes=0)
        m.cpu.stub_function(SHOT_SHOW, rec('show'), pop_bytes=0)
    m.shot_calls.clear()


def run_frame_call(m, site, d, q):
    """One of the frame's calls as the exe makes it: ECX the definition, EDX the shot, nothing pushed. Returns its
    problems."""
    esp = STACK_TOP - 0x2000
    regs = {UC_X86_REG_ESI: 0x1234567, UC_X86_REG_EDI: 0x7654321, UC_X86_REG_EBX: 0x2468ace, UC_X86_REG_EBP: 0x13579bd}
    for r, v in regs.items():
        m.cpu.uc.reg_write(r, v)
    m.cpu.uc.reg_write(UC_X86_REG_ESP, esp)
    m.cpu.uc.reg_write(UC_X86_REG_ECX, d)
    m.cpu.uc.reg_write(UC_X86_REG_EDX, q)
    m.cpu.uc.emu_start(site, site + 5, count=5_000_000)
    out = []
    if m.cpu.uc.reg_read(UC_X86_REG_EIP) != site + 5:
        out.append('the call did not come back')
    if m.cpu.uc.reg_read(UC_X86_REG_ESP) != esp:
        out.append('the stack moved')
    if any(m.cpu.uc.reg_read(r) != v for r, v in regs.items()):
        out.append('a saved register differs after the call')
    return out


def own_case(m, what, build, between=None):
    """build(shots) makes the world and returns (definition, shot, the nodes to be taken out). The hide, then the
    show: the game's call made once each, with the definition and the shot; the hide's before anything is taken out,
    the show's after all are back; only the nodes named lose bit 0x10, every other bit and node untouched.
    between(shots), if given, changes the lists between the two (as the hit test can) and returns {node: its flags
    after the show} for the nodes it ended, made or moved."""
    out = []
    shots = Shots(m)
    d, q, gone = build(shots)
    m.shot_nodes = shots.nodes
    before = [shots.flags(n) for n in shots.nodes]
    own_stubs(m)
    out += [f'{what}, the hide: {e}' for e in run_frame_call(m, HIDE_CALL, d, q)]
    mid = [shots.flags(n) for n in shots.nodes]
    want_mid = [f & ~0x10 if n in gone else f for n, f in zip(shots.nodes, before)]
    out += t.fails(f'{what}: after the hide, the nodes taken out', [hex(x) for x in mid], [hex(x) for x in want_mid])
    want = dict(zip(shots.nodes, before))
    if between:
        want.update(between(shots))
        m.shot_nodes = shots.nodes
    out += [f'{what}, the show: {e}' for e in run_frame_call(m, SHOW_CALL, d, q)]
    after = [shots.flags(n) for n in shots.nodes]
    out += t.fails(f'{what}: after the show, every node as it should be', [hex(x) for x in after],
                   [hex(want[n]) for n in shots.nodes])
    out += t.fails(f'{what}: the game\'s calls', [c[:3] for c in m.shot_calls], [('hide', d, q), ('show', d, q)])
    if len(m.shot_calls) == 2:
        out += t.fails(f'{what}: the game\'s hide made first', m.shot_calls[0][3], before)
        out += t.fails(f'{what}: the game\'s show made last', m.shot_calls[1][3], [want[n] for n in shots.nodes])
    return out


def unlink(m, d, q):
    """Take shot q out of definition d's list, as the game does when it ends one."""
    link = d + 0x7c
    while m.r32(link) and m.r32(link) != q:
        link = m.r32(link)
    m.cpu.u32(link, m.r32(q))


def own_between_cases():
    """Each: what, build, between. The hit test can end a hidden shot (its node freed: here scribbled over, to be
    left alone), start one, or (as no game code does) move one."""
    me = 0xa0000001
    made = {}

    def three(s):
        d = s.define(0)
        _, a = s.shot(d, me)
        q, _ = s.shot(d, me)
        _, b = s.shot(d, me)
        made.update(d=d, q=q, a=a, b=b, shot_a=s.m.r32(q))  # the list: b, q, a
        return d, q, {a, b}

    def ended(s):
        unlink(s.m, made['d'], made['shot_a'])
        s.m.cpu.u32(made['a'] + 0x24, 0x5a5a5a00)  # freed memory: nothing may write it
        return {made['a']: 0x5a5a5a00}

    def started(s):
        _, n = s.shot(made['d'], me)  # a new one at the head, bit on as spawn leaves it
        return {n: 0x8000013}

    def moved(s):  # a (at the tail) to the head: the search goes round
        d, a = made['d'], made['shot_a']
        unlink(s.m, d, a)
        s.m.cpu.u32(a, s.m.r32(d + 0x7c))
        s.m.cpu.u32(d + 0x7c, a)
        return {}

    def ended_all(s):
        for x in (made['shot_a'], s.m.r32(made['d'] + 0x7c)):
            unlink(s.m, made['d'], x)
        for n in (made['a'], made['b']):
            s.m.cpu.u32(n + 0x24, 0)
        return {made['a']: 0, made['b']: 0}

    def looped(s):
        d = s.define(0)
        _, a = s.shot(d, me)
        q, _ = s.shot(d, me)
        _, b = s.shot(d, me)
        last = s.m.r32(q)
        s.m.cpu.u32(last, s.m.r32(d + 0x7c))  # a's next is b again: the list never ends
        return d, q, {a, b}

    return [('a hidden shot ended in between', three, ended), ('a shot started in between', three, started),
            ('a hidden shot moved in its list', three, moved), ('every hidden shot ended', three, ended_all),
            ('a list that loops', looped, None)]


def own_cases():
    """Each: what, build. The shooter is 0xa0000001; another is 0xb0000002."""
    me, other = 0xa0000001, 0xb0000002

    def mates(s):
        d = s.define(0)
        _, a = s.shot(d, me)
        q, _ = s.shot(d, me)
        _, b = s.shot(d, me)
        return d, q, {a, b}

    def other_weapon(s):
        d, e = s.define(0), s.define(2)
        q, _ = s.shot(d, me)
        _, a = s.shot(e, me)
        return d, q, {a}

    def others(s):
        d = s.define(0)
        _, a = s.shot(d, other)
        q, _ = s.shot(d, me)
        _, b = s.shot(d, 0)
        return d, q, set()

    def not_shootable(s):
        d, e = s.define(0), s.define(1, shootable=False)
        q, _ = s.shot(d, me)
        s.shot(e, me)  # its node's bit on, all the same
        return d, q, set()

    def empty_slot(s):
        d, e = s.define(0), s.define(1, key=False)
        q, _ = s.shot(d, me)
        s.shot(e, me)
        return d, q, set()

    def already_out(s):
        d = s.define(0)
        q, _ = s.shot(d, me)
        _, a = s.shot(d, me, flags=0x8000003)
        _, b = s.shot(d, me, flags=0xffffffff)
        return d, q, {b}

    def no_owner(s):
        d = s.define(0)
        s.shot(d, 0)
        q, _ = s.shot(d, 0)
        return d, q, set()

    def no_node(s):
        d = s.define(0)
        s.shot(d, me, node=False)
        q, _ = s.shot(d, me)
        _, a = s.shot(d, me)
        return d, q, {a}

    def the_last_slot(s):
        d, e = s.define(0), s.define(3)
        q, _ = s.shot(d, me)
        _, a = s.shot(e, me)
        return d, q, {a}

    def own_unshootable_weapon(s):  # a shot of a weapon without FLYOUT_HEALTH (a bullet): its shooter's missiles out
        d, e = s.define(0, shootable=False), s.define(1)
        q, _ = s.shot(d, me, flags=0x8000003)
        _, a = s.shot(e, me)
        return d, q, {a}

    return [('salvo mates', mates), ('a shot of another weapon of the shooter', other_weapon),
            ("other shooters' and unowned shots", others), ('a weapon without FLYOUT_HEALTH', not_shootable),
            ('a definition with no key', empty_slot), ('nodes already out, and every other bit', already_out),
            ('a shot with no shooter', no_owner), ('a shot with no node', no_node),
            ('the last definition', the_last_slot), ('a bullet among its shooter\'s missiles', own_unshootable_weapon)]


def check_own(base_bytes, dll):
    out = []
    plain = Proxied(base_bytes, dll, [PPC])
    out += t.fails('no settings: the frame\'s calls are the game\'s', own_hooked(plain), 'game')
    out += t.fails('no settings: the log', plain.log.split(b'\r\n')[4], OWN_NONE_LINE)
    refusals = {
        'an empty file': (b'', 'as in the original: no FLYOUT_IGNORE_OWN line'),
        'only comments': (b'# FLYOUT_IGNORE_OWN\n', 'as in the original: no FLYOUT_IGNORE_OWN line'),
        'the other two alone': (b'ECM_HIDE 400\nFLYOUT_HEALTH_DECIMALS\n', 'as in the original: no FLYOUT_IGNORE_OWN line'),
        'with a number': (b'FLYOUT_IGNORE_OWN 1\n', 'no changes: weapon-patch-settings.txt line 1'),
        'with a word': (b'FLYOUT_IGNORE_OWN yes\n', 'wants FLYOUT_IGNORE_OWN alone'),
        'twice': (b'FLYOUT_IGNORE_OWN\nFLYOUT_IGNORE_OWN\n', 'there twice'),
        'lower case': (b'flyout_ignore_own\n', 'as in the original: no FLYOUT_IGNORE_OWN line'),
    }
    for what, (text, want) in refusals.items():
        m = Proxied(base_bytes, dll, [PPC], files={SETTINGS: text})
        lines = m.log.split(b'\r\n')
        if len(lines) != 6 or want.encode() not in lines[4] or not lines[4].startswith(own_line('')):
            out.append(f'{what}: the log says {m.log!r}, wanted a FLYOUT_IGNORE_OWN line with {want!r}')
        out += t.fails(f'{what}: the frame', own_hooked(m), 'game')
    shipped = (HERE / 'package' / 'weapon-patch-settings.txt').read_bytes().replace(b'\n', b'\r\n')
    m = Proxied(base_bytes, dll, [PPC], files={SETTINGS: shipped})
    out += t.fails('the shipped settings: the FLYOUT_IGNORE_OWN line', m.log.split(b'\r\n')[4:], [OWN_NO_LINE, b''])
    out += t.fails('the shipped settings: the frame', own_hooked(m), 'game')
    turned_on = shipped.replace(b'\r\n# FLYOUT_IGNORE_OWN\r\n', b'\r\nFLYOUT_IGNORE_OWN\r\n')
    out += t.fails('the shipped settings have the line to turn on', turned_on != shipped, True)
    every = turned_on.replace(b'# ECM_HIDE 400', b'ECM_HIDE 400').replace(b'\r\n# FLYOUT_HEALTH_DECIMALS\r\n',
                                                                          b'\r\nFLYOUT_HEALTH_DECIMALS\r\n')
    for what, text, rest in (('the line', b'FLYOUT_IGNORE_OWN\n', False),
                             ('the line with spaces and a comment', b'\tFLYOUT_IGNORE_OWN  # salvos\r\n', False),
                             ('the shipped settings turned on', turned_on, False), ('every setting on', every, True)):
        m = Proxied(base_bytes, dll, files={SETTINGS: text})
        lines = m.log.split(b'\r\n')
        out += t.fails(f'{what}: the FLYOUT_IGNORE_OWN line', lines[4:], [OWN_ON_LINE, b''])
        out += t.fails(f'{what}: the frame', own_hooked(m), 'stand-in')
        out += t.fails(f'{what}: ECM', ecm_hooked(m), ['stand-in' if rest else 'game'] * 5)
        out += t.fails(f'{what}: the reader', flyout_hooked(m), 'stand-in' if rest else 'game')
        stray = [a for a in m.changed() if a not in TURRET_REL and a not in OWN_REL and a not in FLYOUT_REL
                 and a not in CONTACT_REL]
        if stray:
            out.append(f'{what}: a change off the calls, at {stray[0]:#x}')
        out += protections(m, what)
    # The calls themselves, on made-up shots.
    on = Proxied(base_bytes, dll, files={SETTINGS: b'FLYOUT_IGNORE_OWN\n'})
    for what, build in own_cases():
        out += own_case(on, what, build)

    def crowd(s):  # more of the shooter's shots than it keeps: the first MAX_HIDDEN taken out, all put back
        d = s.define(0)
        q, _ = s.shot(d, 0xa0000001)
        for _ in range(MAX_HIDDEN + 20):
            s.shot(d, 0xa0000001)
        order = []  # the list's order: the last made first
        x = on.r32(d + 0x7c)
        while x:
            if x != q:
                order.append(on.r32(x + 0xc))
            x = on.r32(x)
        return d, q, set(order[:MAX_HIDDEN])
    out += own_case(on, 'more shots than it keeps', crowd)
    for what, build, between in own_between_cases():
        out += own_case(on, what, build, between)
    # Without the line, the frame's calls reach the game's own, and nothing is taken out.
    for what, build in own_cases()[:2]:
        shots = Shots(plain)
        d, q, _ = build(shots)
        plain.shot_nodes = shots.nodes
        before = [shots.flags(n) for n in shots.nodes]
        own_stubs(plain)
        out += [f'no line, {what}: {e}' for e in run_frame_call(plain, HIDE_CALL, d, q)]
        out += t.fails(f'no line, {what}: nothing taken out', [shots.flags(n) for n in shots.nodes], before)
        out += [f'no line, {what}: {e}' for e in run_frame_call(plain, SHOW_CALL, d, q)]
        out += t.fails(f'no line, {what}: the game\'s calls', [c[:3] for c in plain.shot_calls],
                       [('hide', d, q), ('show', d, q)])
    # Any one byte the hook relies on different: the frame left alone, the rest as usual.
    for site in OWN_SITES:
        def edit(cpu, site=site):
            cpu.write(site, bytes([cpu.read(site, 1)[0] ^ 1]))
        m = Proxied(base_bytes, dll, [PPC], files={SETTINGS: b'FLYOUT_IGNORE_OWN\n'}, edit=edit)
        what = f'FLYOUT_IGNORE_OWN site {site:#x} different'
        out += t.fails(f'{what}: the log', m.log.split(b'\r\n')[4:],
                       [own_line('no changes: the shot frame differs from Mech3.exe 1.2\'s'), b''])
        if any(a in OWN_REL for a in m.changed()):
            out.append(f'{what}: a call changed')
    return out


# ---- MORE_SKINS (iforce2_proxy.c, MORE_SKINS; README, more skins) ----

SKINS_PREFIX = pi.MARKER + b': MORE_SKINS: '
SKIN_IMM = {0x49fb1e: 'count', 0x49df0d: 'count - 1', 0x49df16: 'count - 1', 0x49c3f3: 'count'}
SKIN_CALLS = (0x498857, 0x498e26, 0x49c3d8)
SKIN_REL = frozenset({0x49fb1e, 0x49df0d, 0x49c3f3, *range(0x49df16, 0x49df1a), *range(0x49df3e, 0x49df50),
                      *(c + i for c in SKIN_CALLS for i in range(1, 5))})
SKIN_SITE_BYTES = (*range(0x49fb1c, 0x49fb21), *range(0x49df0b, 0x49df0e), *range(0x49df13, 0x49df1a), *range(0x49df3e, 0x49df53),
                   *range(0x49c3f1, 0x49c3f6), *range(0x498851, 0x49885c), *range(0x498e18, 0x498e1e),
                   *range(0x498e26, 0x498e2b), *range(0x49c3d2, 0x49c3dd))
STOCK_NAMES = list(range(0xdd7, 0xddf))  # skins 1..8: GUNMETAL .. SPECTRE
NAME_TEXT = 0x5e3000  # what the stubbed 0x576040 answers: a string the exe has, never written


def skins_line(text):
    return SKINS_PREFIX + text.encode()


def msg_blocks(dll):
    """A Mech3Msg.dll's message blocks, [(low id, high id)]."""
    pe = struct.unpack_from('<I', dll, 0x3c)[0]
    table = pe + 24 + struct.unpack_from('<H', dll, pe + 20)[0]
    for i in range(struct.unpack_from('<H', dll, pe + 6)[0]):
        if dll[table + i * 40:table + i * 40 + 5] == b'.rsrc':
            va, raw = struct.unpack_from('<I', dll, table + i * 40 + 12)[0], struct.unpack_from('<I', dll, table + i * 40 + 20)[0]

    def entry(d, want=None):
        for j in range(sum(struct.unpack_from('<HH', dll, d + 12))):
            ident, off = struct.unpack_from('<II', dll, d + 16 + j * 8)
            if want is None or ident == want:
                return off
    e = entry(raw, 11)
    e = entry(raw + (e & 0x7fffffff))
    e = entry(raw + (e & 0x7fffffff))
    data = struct.unpack_from('<I', dll, raw + e)[0] - va + raw
    return [struct.unpack_from('<II', dll, data + 4 + i * 12) for i in range(struct.unpack_from('<I', dll, data)[0])]


def made_msg_dll(add=(), drop=()):
    """A Mech3Msg.dll that is only what the stand-in reads: the shipped one's message blocks, with the ids in add
    and without those in drop. Its texts are never read."""
    ids = sorted((set().union(*(range(lo, hi + 1) for lo, hi in msg_blocks(MSG_DLL))) | set(add)) - set(drop))
    blocks = []
    for i in ids:
        if blocks and blocks[-1][1] == i - 1:
            blocks[-1][1] = i
        else:
            blocks.append([i, i])
    va, raw = 0x1000, 0x200
    rsrc = bytearray(0x58)
    struct.pack_into('<HH', rsrc, 12, 0, 1)
    struct.pack_into('<II', rsrc, 16, 11, 0x80000018)
    struct.pack_into('<HH', rsrc, 0x18 + 12, 0, 1)
    struct.pack_into('<II', rsrc, 0x18 + 16, 1, 0x80000030)
    struct.pack_into('<HH', rsrc, 0x30 + 12, 0, 1)
    struct.pack_into('<II', rsrc, 0x30 + 16, 1033, 0x48)
    table = struct.pack('<I', len(blocks)) + b''.join(struct.pack('<III', lo, hi, 0) for lo, hi in blocks)
    struct.pack_into('<II', rsrc, 0x48, va + 0x58, len(table))
    rsrc += table
    head = bytearray(raw)
    head[:2], head[0x3c:0x40] = b'MZ', struct.pack('<I', 0x40)
    head[0x40:0x44] = b'PE\0\0'
    struct.pack_into('<HH', head, 0x44, 0x14c, 1)
    struct.pack_into('<H', head, 0x44 + 16, 0xe0)
    sec = 0x40 + 24 + 0xe0
    head[sec:sec + 8] = b'.rsrc\0\0\0'
    struct.pack_into('<IIII', head, sec + 8, len(rsrc), va, len(rsrc), raw)
    return bytes(head + rsrc)


THEIRS = list(range(4087, 4087 + 18))  # skins 9..26 at the default ids, as a mod's file has them
NAMES26 = made_msg_dll(THEIRS)


def stub_names(m):
    """0x576040 recording each id asked (ECX); 0x49bd10 answering every skin free; 0x48bac0 recording each item."""
    if not hasattr(m, 'names'):  # one stub each per machine
        m.cpu.stub_function(0x576040, lambda c: m.names.append(c.ecx) or NAME_TEXT)
        m.cpu.stub_function(0x49bd10, lambda c: 0, pop_bytes=8)
        m.cpu.stub_function(0x48bac0, lambda c: m.items.append((c.arg(0), c.arg(1))) or 0, pop_bytes=8)
    m.names, m.items = [], []


def run_from(m, start, until, regs, count=10_000):
    """The exe's code from start to until with these registers and a stack; returns its problems."""
    esp = STACK_TOP - 0x3000
    keep = {UC_X86_REG_EBX: 0x2468ace, UC_X86_REG_EDI: 0x7654321, UC_X86_REG_EBP: STACK_TOP - 0x1000,
            UC_X86_REG_ESI: 0x1234567, UC_X86_REG_EDX: 0x13579bd, **regs}
    for r, v in keep.items():
        m.cpu.uc.reg_write(r, v & 0xffffffff)
    m.cpu.uc.reg_write(UC_X86_REG_ESP, esp)
    m.cpu.uc.emu_start(start, until, count=count)
    out = []
    if m.cpu.uc.reg_read(UC_X86_REG_EIP) != until:
        out.append(f'did not reach {until:#x}')
    if m.cpu.uc.reg_read(UC_X86_REG_ESP) != esp:
        out.append('the stack moved')
    return out


def ai_takes(m, v):
    """Whether the aiv skin check (0x49fb1c) lets skin number v through."""
    m.cpu.uc.reg_write(UC_X86_REG_EAX, v)
    m.cpu.uc.emu_start(0x49fb1c, 0, count=2)
    return {0x49fb21: True, 0x49fb8f: False}.get(m.cpu.uc.reg_read(UC_X86_REG_EIP), 'lost')


def ia_paint(m, p):
    """Instant Action's clamp (0x49df0b): the player's paint it keeps."""
    ebp = STACK_TOP - 0x1000
    m.cpu.u32(ebp - 0x30, 0xdeadbeef)
    m.cpu.uc.reg_write(UC_X86_REG_EAX, p & 0xffffffff)
    m.cpu.uc.reg_write(UC_X86_REG_EBP, ebp)
    hooks = [m.cpu.uc.hook_add(UC_HOOK_CODE, lambda uc, a, size, user: uc.emu_stop(), begin=x, end=x)
             for x in (0x49df27, 0x49df3e)]
    try:
        m.cpu.uc.emu_start(0x49df0b, 0, count=20)
    finally:
        for h in hooks:
            m.cpu.uc.hook_del(h)
    if m.cpu.uc.reg_read(UC_X86_REG_EIP) not in (0x49df27, 0x49df3e):
        return 'lost'
    return struct.unpack('<i', m.cpu.read(ebp - 0x30, 4))[0]


def enemy_paint(m, p):
    """Instant Action's enemies' paint (0x49df3e..0x49df53) for the player's clamped paint p, and whether ECX holds
    the mission's mech count [edi+0x7c] and EDX 0 after it, as the original leaves them."""
    ebp, edi = STACK_TOP - 0x1000, m.new(0x100)
    m.cpu.u32(edi + 0x7c, 0x31)
    m.cpu.u32(ebp - 0x64, 0xdeadbeef)
    for r, v in ((UC_X86_REG_EAX, p), (UC_X86_REG_EBP, ebp), (UC_X86_REG_EDI, edi), (UC_X86_REG_EDX, 0x5555)):
        m.cpu.uc.reg_write(r, v)
    m.cpu.uc.emu_start(0x49df3e, 0x49df53, count=20)
    if m.cpu.uc.reg_read(UC_X86_REG_EIP) != 0x49df53:
        return 'lost'
    regs = (m.cpu.uc.reg_read(UC_X86_REG_ECX), m.cpu.uc.reg_read(UC_X86_REG_EDX))
    return struct.unpack('<i', m.cpu.read(ebp - 0x64, 4))[0] if regs == (0x31, 0) else f'registers {regs}'


def skin_list(m):
    """The colour list (0x49c3bc..0x49c3f6) with every skin free: [(its name's id, its value)]."""
    stub_names(m)
    problems = run_from(m, 0x49c3bc, 0x49c3f6, {UC_X86_REG_EDI: 0, UC_X86_REG_EBX: m.new(0x12000),
                                                UC_X86_REG_EBP: m.new(0x400)})
    if problems or len(m.names) != len(m.items):
        return problems or ['names and items differ']
    return [(n, v) for n, (_, v) in zip(m.names, m.items)]


def list_names(m, skins):
    """The players list's (0x498851) and the teams list's (0x498e18) name for each skin: the ids asked."""
    stub_names(m)
    out = []
    for n in skins:
        out += run_from(m, 0x498851, 0x49885c, {UC_X86_REG_ECX: n})
        out += run_from(m, 0x498e18, 0x498e2b, {UC_X86_REG_ESI: n})
    return out or m.names


def check_skins(base_bytes, dll):
    out = []
    plain = Proxied(base_bytes, dll, [PPC])
    out += t.fails('no settings: the line', plain.skins_log, skins_line('as in the original: no weapon-patch-settings.txt it can read'))
    stock_bytes = plain.skin_bytes()
    out += t.fails('no settings: the sites', [hex(a) for a in SKIN_REL if plain.cpu.read(a, 1) != base_bytes[a - 0x400c00:a - 0x400c00 + 1]], [])
    refusals = {
        'no line': (b'ECM_HIDE 400\n', 'as in the original: no MORE_SKINS line'),
        'behind a #': (b'# MORE_SKINS 26\n', 'as in the original: no MORE_SKINS line'),
        'no count': (b'MORE_SKINS\n', 'wants MORE_SKINS, a number of skins'),
        '8 skins': (b'MORE_SKINS 8\n', 'not 9 to 26 skins'),
        '27 skins': (b'MORE_SKINS 27\n', 'not 9 to 26 skins'),
        'a word': (b'MORE_SKINS many\n', 'not 9 to 26 skins'),
        'id 0': (b'MORE_SKINS 26 0\n', "skin 9's name is not 1 to 65535"),
        'ids past 65535': (b'MORE_SKINS 26 65519\n', "skin 9's name is not 1 to 65535"),
        'an id word': (b'MORE_SKINS 26 x\n', "skin 9's name is not 1 to 65535"),
        'four words': (b'MORE_SKINS 26 4087 1\n', 'wants MORE_SKINS'),
        'twice': (b'MORE_SKINS 26\nMORE_SKINS 26\n', 'there twice'),
        'lower case': (b'more_skins 26\n', 'as in the original: no MORE_SKINS line'),
        'the shipped DLL': (b'MORE_SKINS 26\n', 'no changes: Mech3Msg.dll has no name for skin 9'),
    }
    for what, (text, want) in refusals.items():
        m = Proxied(base_bytes, dll, [PPC], files={SETTINGS: text, 'Mech3Msg.dll': NAMES26 if what != 'the shipped DLL' else MSG_DLL})
        if not m.skins_log or want.encode() not in m.skins_log:
            out.append(f'{what}: the line says {m.skins_log!r}, wanted {want!r}')
        out += t.fails(f'{what}: the sites', m.skin_bytes(), stock_bytes)
    for what, drop, n in (('no name for skin 17', [4095], 17), ('no name for skin 26', [4104], 26),
                          ('no name for skin 3', [0xdd9], 3)):
        m = Proxied(base_bytes, dll, [PPC], files={SETTINGS: b'MORE_SKINS 26\n', 'Mech3Msg.dll': made_msg_dll(THEIRS, drop)})
        out += t.fails(f'{what}: the line', m.skins_log, skins_line(f'no changes: Mech3Msg.dll has no name for skin {n}'))
        out += t.fails(f'{what}: the sites', m.skin_bytes(), stock_bytes)
    # On: the bytes, then each changed piece of code run.
    for what, text, msg, count, ids in (
            ('26 skins', b'MORE_SKINS 26\n', NAMES26, 26, STOCK_NAMES + THEIRS),
            ('9 skins', b'MORE_SKINS 9\n', made_msg_dll([4087]), 9, STOCK_NAMES + [4087]),
            ('12 skins at 5000', b'  MORE_SKINS\t12   5000 # mine\r\n', made_msg_dll(range(5000, 5004)), 12,
             STOCK_NAMES + list(range(5000, 5004)))):
        m = Proxied(base_bytes, dll, [PPC], files={SETTINGS: text, 'Mech3Msg.dll': msg})
        out += t.fails(f'{what}: the line', m.skins_log, skins_line(f'skins for the AI, Instant Action and the lobby: {count}'))
        out += t.fails(f'{what}: the others', m.log.split(b'\r\n')[0], pi.MARKER + b': weapons in the lab: 38')
        got = {a: m.cpu.read(a, 4 if a == 0x49df16 else 1) for a in SKIN_IMM}
        want = {a: (count - (v != 'count')).to_bytes(4 if a == 0x49df16 else 1, 'little') for a, v in SKIN_IMM.items()}
        out += t.fails(f'{what}: the counts', got, want)
        to = [(c + 5 + struct.unpack('<i', m.cpu.read(c + 1, 4))[0]) & 0xffffffff for c in SKIN_CALLS]
        if not all(m.dll_base <= x < m.dll_end for x in to) or len(set(to)) != 1:
            out.append(f'{what}: the name calls go to {[hex(x) for x in to]}')
        out += protections(m, what)
        out += t.fails(f'{what}: the AI', [ai_takes(m, v) for v in (1, 7, 8, count - 1, count, 40)],
                       [True, True, True, True, False, False])
        out += t.fails(f'{what}: Instant Action', [ia_paint(m, p) for p in (0, 7, 8, count - 1, count, 99, -1)],
                       [0, 7, 8, count - 1, count - 1, count - 1, 0])
        out += t.fails(f'{what}: Instant Action\'s enemies', [enemy_paint(m, p) for p in range(count)],
                       [(p + count - 1) % count for p in range(count)])
        out += t.fails(f'{what}: the colour list', skin_list(m), [(ids[i], i + 1) for i in range(count)])
        out += t.fails(f'{what}: the lists\' names', list_names(m, range(1, count + 1)),
                       [x for i in ids for x in (i, i)])
    # As the original without the line: eight of each.
    out += t.fails('no line: the AI', [ai_takes(plain, v) for v in (7, 8)], [True, False])
    out += t.fails('no line: Instant Action', [ia_paint(plain, p) for p in (7, 8, -1)], [7, 7, 0])
    out += t.fails('no line: Instant Action\'s enemies', [enemy_paint(plain, p) for p in range(8)], [7, 0, 1, 2, 3, 4, 5, 6])
    out += t.fails('no line: the colour list', skin_list(plain), [(STOCK_NAMES[i], i + 1) for i in range(8)])
    out += t.fails('no line: the lists\' names', list_names(plain, (1, 8, 9)), [0xdd7, 0xdd7, 0xdde, 0xdde, 0xddf, 0xddf])
    # Any one byte the hook relies on different: the skins left alone, the rest as usual.
    for site in SKIN_SITE_BYTES:
        def edit(cpu, site=site):
            cpu.write(site, bytes([cpu.read(site, 1)[0] ^ 1]))
        m = Proxied(base_bytes, dll, [PPC], files={SETTINGS: b'MORE_SKINS 26\n', 'Mech3Msg.dll': NAMES26}, edit=edit)
        what = f'MORE_SKINS site {site:#x} different'
        out += t.fails(f'{what}: the line', m.skins_log, skins_line("no changes: the skin code differs from Mech3.exe 1.2's"))
        if [a for a in SKIN_REL if m.cpu.read(a, 1) != m.before[a - TEXT[0]:a - TEXT[0] + 1]]:
            out.append(f'{what}: a site changed')
        out += t.fails(f'{what}: the weapons', m.log.split(b'\r\n')[0], pi.MARKER + b': weapons in the lab: 38')
    return out


# ---- SKIN_SLOTS (iforce2_proxy.c, SKIN_SLOTS; README, a skin that takes critical slots) ----

SLOTS_PREFIX = pi.MARKER + b': SKIN_SLOTS: '
SLOT_CALLS = (0x44d94e, 0x453a98, 0x453c6b, 0x453f6d, 0x455577, 0x455c5f, 0x4571ad)  # each call 0x425d80
ACCEPT_CALL, SKIN_STEP_SLOT = 0x44d3a1, 0x5c14ec  # call 0x4254d0; the skin list's step 0x48b790
SLOT_REL = frozenset({*(c + i for c in (*SLOT_CALLS, ACCEPT_CALL) for i in range(1, 5)), *range(SKIN_STEP_SLOT, SKIN_STEP_SLOT + 4)})
# Each run of the exe's bytes the hooks rely on (SLOT_SITES, and the calls): its start and length.
SLOT_RUNS = (*((c, 5) for c in (*SLOT_CALLS, ACCEPT_CALL)), (0x425d80, 45), (0x425bd0, 10), (0x425d2f, 6), (0x4254d0, 18),
             (0x44d382, 31), (0x44d3a1, 12), (0x44d022, 3), (0x44cfe2, 3), (0x44d077, 6), (0x44d085, 2), (0x44b1db, 38),
             (0x5a2b90, 10), (0x44bb23, 6), (0x5c14ec, 4), (0x48b790, 48), (0x48b7ed, 46), (0x48b832, 23), (0x44cf50, 21),
             (0x44e680, 21), (0x44e6a0, 21), (0x4846a0, 20), (0x484670, 31), (0x575fb0, 25), (0x4571cf, 31), (0x5c17bc, 4),
             (0x44e740, 48), (0x44dc8c, 7))


def slots_line(text):
    return SLOTS_PREFIX + text.encode()


def slots_to(m):
    """Where the nine changed places lead: 'exe' as the original, 'stand-in', or what they hold."""
    to = [(c + 5 + m.r32(c + 1)) & 0xffffffff for c in (*SLOT_CALLS, ACCEPT_CALL)] + [m.r32(SKIN_STEP_SLOT)]
    if to == [0x425d80] * 7 + [0x4254d0, 0x48b790]:
        return 'exe'
    if all(m.dll_base <= x < m.dll_end for x in to) and len(set(to[:7])) == 1 and len(set(to)) == 3:
        return 'stand-in'
    return [hex(x) for x in to]


def check_slots(base_bytes, dll):
    out = []
    line = 'free slots a mech in this skin loses in the mech lab: '
    key63 = b'K' * 63
    for what, text, want, to in (
            ('no settings file', None, 'as in the original: no weapon-patch-settings.txt it can read', 'exe'),
            ('no line', b'ECM_HIDE 400\n', 'as in the original: no SKIN_SLOTS line', 'exe'),
            ('behind a #', b'# SKIN_SLOTS MSG_SKIN_VARIANTT 8\n', 'as in the original: no SKIN_SLOTS line', 'exe'),
            ('the word alone', b'SKIN_SLOTS\n', 'no changes: weapon-patch-settings.txt line 1: wants SKIN_SLOTS, a skin', 'exe'),
            ('no number', b'SKIN_SLOTS MSG_SKIN_VARIANTT\n', 'line 1: wants SKIN_SLOTS, a skin', 'exe'),
            ('four words', b'SKIN_SLOTS MSG_SKIN_VARIANTT 8 1\n', 'line 1: wants SKIN_SLOTS, a skin', 'exe'),
            ('0 slots', b'\nSKIN_SLOTS MSG_SKIN_VARIANTT 0\n', 'line 2: SKIN_SLOTS is not 1 to 17 slots', 'exe'),
            ('18 slots', b'SKIN_SLOTS MSG_SKIN_VARIANTT 18\n', 'line 1: SKIN_SLOTS is not 1 to 17 slots', 'exe'),
            ('-8 slots', b'SKIN_SLOTS MSG_SKIN_VARIANTT -8\n', 'line 1: SKIN_SLOTS is not 1 to 17 slots', 'exe'),
            ('the words the other way', b'SKIN_SLOTS 8 MSG_SKIN_VARIANTT\n', 'line 1: SKIN_SLOTS is not 1 to 17 slots', 'exe'),
            ('a name of 64', b'SKIN_SLOTS K' + key63 + b' 8\n', "line 1: SKIN_SLOTS's skin name is longer than 63 letters", 'exe'),
            ('twice', b'SKIN_SLOTS MSG_SKIN_VARIANTT 8\nSKIN_SLOTS MSG_SKIN_VARIANTS 4\n', 'line 2: SKIN_SLOTS is there twice', 'exe'),
            ('8 slots', b'SKIN_SLOTS MSG_SKIN_VARIANTT 8\n', line + '8: MSG_SKIN_VARIANTT', 'stand-in'),
            ('17 slots, a name of 63', b' SKIN_SLOTS\t' + key63 + b'  17 # mine\r\n', line + '17: ' + key63.decode(), 'stand-in')):
        m = Proxied(base_bytes, dll, [PPC], files={SETTINGS: text})
        if not m.slots_log or not m.slots_log.startswith(SLOTS_PREFIX) or not m.slots_log.endswith(want.encode()) \
                and not (want.endswith('a skin') and want.encode() in m.slots_log):
            out.append(f'SKIN_SLOTS, {what}: the line says {m.slots_log!r}, wanted {want!r}')
        out += t.fails(f'SKIN_SLOTS, {what}: the calls', slots_to(m), to)
        out += t.fails(f'SKIN_SLOTS, {what}: the weapons', m.log.split(b'\r\n')[0], pi.MARKER + b': weapons in the lab: 38')
        out += protections(m, f'SKIN_SLOTS, {what}')
        out += t.fails(f'SKIN_SLOTS, {what}: the vtable\'s page', m.prot.get(SKIN_STEP_SLOT & ~0xfff, RW), RW)
    # The first and the last byte of each run different: the lab left alone, the rest as usual.
    for site in sorted({a for start, n in SLOT_RUNS for a in (start, start + n - 1)}):
        def edit(cpu, site=site):
            cpu.write(site, bytes([cpu.read(site, 1)[0] ^ 1]))
        m = Proxied(base_bytes, dll, [PPC], files={SETTINGS: b'SKIN_SLOTS MSG_SKIN_VARIANTT 8\n'}, edit=edit)
        what = f'SKIN_SLOTS site {site:#x} different'
        out += t.fails(f'{what}: the line', m.slots_log, slots_line("no changes: the mech lab's code differs from Mech3.exe 1.2's"))
        if any(m.dll_base <= (c + 5 + m.r32(c + 1)) & 0xffffffff < m.dll_end for c in (*SLOT_CALLS, ACCEPT_CALL)) \
                or m.dll_base <= m.r32(SKIN_STEP_SLOT) < m.dll_end:
            out.append(f'{what}: a call changed')
        out += t.fails(f'{what}: the weapons', m.log.split(b'\r\n')[0], pi.MARKER + b': weapons in the lab: 38')
    return out


# ---- the settings file's lines (iforce2_proxy.c, parse_settings; README, the settings file) ----

SKIP_PREFIX = pi.MARKER + b': weapon-patch-settings.txt'


def skip_line(n, word):
    return SKIP_PREFIX + f' line {n}: not a setting this version knows, skipped: {word}'.encode()


def settings_state(m):
    """Each setting's log line after its name, and whether its code is the stand-in's."""
    lines = m.log.split(b'\r\n')
    return {'ECM': (lines[2], ecm_hooked(m) == ['stand-in'] * 5), 'FLYOUT_HEALTH': (lines[3], flyout_hooked(m) == 'stand-in'),
            'FLYOUT_IGNORE_OWN': (lines[4], own_hooked(m) == 'stand-in'), 'MORE_SKINS': (m.skins_log, ai_takes(m, 19) is True),
            'SKIN_SLOTS': (m.slots_log, slots_to(m) == 'stand-in')}


def check_settings(base_bytes, dll):
    out = []
    on = {'ECM': (ecm_line('a mech carrying ECM is hidden from its enemies beyond ECM_HIDE metres: 400'), True),
          'FLYOUT_HEALTH': (FLYOUT_ON_LINE, True), 'FLYOUT_IGNORE_OWN': (own_line("a shooter's shots don't hit its own shootable shots"), True),
          'MORE_SKINS': (skins_line('skins for the AI, Instant Action and the lobby: 20'), True),
          'SKIN_SLOTS': (slots_line('free slots a mech in this skin loses in the mech lab: 8: MSG_SKIN_VARIANTT'), True)}
    names, slots = made_msg_dll(THEIRS), b'SKIN_SLOTS MSG_SKIN_VARIANTT 8\n'  # the line, last in each
    # A modder's file as reported: the ECM notes, then the five settings, SKIN_SLOTS last.
    shipped = (HERE / 'package' / 'weapon-patch-settings.txt').read_bytes()
    notes = shipped[:shipped.index(b'# ECM_HIDE 400')].replace(b'\n', b'\r\n')
    cases = (
        ('a modder\'s file', notes + b'ECM_HIDE 400\r\nFLYOUT_HEALTH_DECIMALS\r\nFLYOUT_IGNORE_OWN\r\nMORE_SKINS 20\r\n', on, []),
        ('words it doesn\'t know between', b'ECM_HIDE 400\nBAP_RANGE 10\nFLYOUT_HEALTH_DECIMALS\n  more_skins 26 # mine\n'
         b'FLYOUT_IGNORE_OWN\nMORE_SKINS 20\nSKINS_GALORE\n', on,
         [skip_line(2, 'BAP_RANGE'), skip_line(4, 'more_skins'), skip_line(7, 'SKINS_GALORE')]),
        ('a word it doesn\'t know first', b'NEW_SETTING 1 2 3\nECM_HIDE 400\nFLYOUT_HEALTH_DECIMALS\nFLYOUT_IGNORE_OWN\nMORE_SKINS 20',
         on, [skip_line(1, 'NEW_SETTING')]),
        ('a long word', b'ECM_HIDE 400\n' + b'X' * 40 + b'\nFLYOUT_HEALTH_DECIMALS\nFLYOUT_IGNORE_OWN\nMORE_SKINS 20\n', on,
         [skip_line(2, 'X' * 32 + '...')]),
        ('a bad ECM_HIDE, then a good one', b'ECM_HIDE 0\nFLYOUT_HEALTH_DECIMALS\nFLYOUT_IGNORE_OWN\nMORE_SKINS 20\nECM_HIDE 400\n',
         {**on, 'ECM': (ecm_line('no changes: weapon-patch-settings.txt line 1: ECM_HIDE is not 1 to 50000 metres'), False)}, []),
        ('a bad ECM_HIDE, then another', b'ECM_HIDE 0\nFLYOUT_HEALTH_DECIMALS\nECM_HIDE\nFLYOUT_IGNORE_OWN\nMORE_SKINS 20\n',
         {**on, 'ECM': (ecm_line('no changes: weapon-patch-settings.txt line 1: ECM_HIDE is not 1 to 50000 metres'), False)}, []),
        ('ECM_HIDE twice', b'ECM_HIDE 400\nFLYOUT_HEALTH_DECIMALS\nECM_HIDE 500\nFLYOUT_IGNORE_OWN\nMORE_SKINS 20\n',
         {**on, 'ECM': (ecm_line('no changes: weapon-patch-settings.txt line 3: ECM_HIDE is there twice'), False)}, []),
        ('a bad MORE_SKINS beside the rest', b'ECM_HIDE 400\nFLYOUT_HEALTH_DECIMALS\nFLYOUT_IGNORE_OWN\nMORE_SKINS 30\n',
         {**on, 'MORE_SKINS': (skins_line('no changes: weapon-patch-settings.txt line 4: MORE_SKINS is not 9 to 26 skins'), False)}, []),
        ('a bad line of each', b'ECM_HIDE x\nFLYOUT_HEALTH_DECIMALS 1\nFLYOUT_IGNORE_OWN yes\nMORE_SKINS\nBAP_RANGE 10\n',
         {'ECM': (ecm_line('no changes: weapon-patch-settings.txt line 1: ECM_HIDE is not 1 to 50000 metres'), False),
          'FLYOUT_HEALTH': (flyout_line('no changes: weapon-patch-settings.txt line 2: wants FLYOUT_HEALTH_DECIMALS alone'), False),
          'FLYOUT_IGNORE_OWN': (own_line('no changes: weapon-patch-settings.txt line 3: wants FLYOUT_IGNORE_OWN alone'), False),
          'MORE_SKINS': (skins_line('no changes: weapon-patch-settings.txt line 4: wants MORE_SKINS, a number of skins and maybe a message id'), False),
          'SKIN_SLOTS': on['SKIN_SLOTS']},
         [skip_line(5, 'BAP_RANGE')]),
        ('a bad SKIN_SLOTS beside the rest', b'ECM_HIDE 400\nFLYOUT_HEALTH_DECIMALS\nFLYOUT_IGNORE_OWN\nMORE_SKINS 20\nSKIN_SLOTS 8\n',
         {**on, 'SKIN_SLOTS': (slots_line("no changes: weapon-patch-settings.txt line 5: wants SKIN_SLOTS, a skin's name as the mechs' files have it "
                                          'and a number of slots'), False)}, []),
        ('a NUL turns all off', b'ECM_HIDE 400\nBAP_RANGE 10\nFLYOUT_HEALTH_DECIMALS\nFLYOUT_IGNORE_OWN\nMORE_SKINS 20\n\0',
         {k: (v[0].split(b': ')[0] + b': ' + v[0].split(b': ')[1] + b': no changes: weapon-patch-settings.txt line: a character that is not plain text', False)
          for k, v in on.items()}, []),
    )
    for what, text, want, skipped in cases:
        text = text.replace(b'\n\0', b'\n' + slots + b'\0') if text.endswith(b'\0') else text + b'\n' * (not text.endswith(b'\n')) + slots
        m = Proxied(base_bytes, dll, [PPC], files={SETTINGS: text, 'Mech3Msg.dll': names})
        out += t.fails(f'{what}: the weapons', m.log.split(b'\r\n')[0], pi.MARKER + b': weapons in the lab: 38')
        out += t.fails(f'{what}: the settings', settings_state(m), want)
        out += t.fails(f'{what}: the lines skipped', m.skipped, skipped)
        out += t.fails(f'{what}: the log\'s length', len(m.log.split(b'\r\n')), 6)
    many = b''.join(f'WORD_{i}\n'.encode() for i in range(11)) + b'ECM_HIDE 400\nFLYOUT_HEALTH_DECIMALS\nFLYOUT_IGNORE_OWN\nMORE_SKINS 20\n' + slots
    m = Proxied(base_bytes, dll, [PPC], files={SETTINGS: many, 'Mech3Msg.dll': names})
    out += t.fails('eleven words: the settings', settings_state(m), on)
    out += t.fails('eleven words: the lines skipped', m.skipped, [skip_line(i + 1, f'WORD_{i}') for i in range(8)]
                   + [SKIP_PREFIX + b': more lines that are no setting skipped: 3'])
    return out


# ---- the critical-hit crash (iforce2_proxy.c, critical hits; README, the crash fix) ----

CRIT_SITE, CRIT_LEN = 0x4b0f5e, 31
CRIT_OLD = bytes.fromhex('83fbff74188b0e8b41248b400885c074058b4028eb0383c8ff3bc375658b0e')
CRIT_NEW = bytes.fromhex('8b0e83fbff7418817970000080 3f74728b41248b400885c074683958287563'.replace(' ', ''))
CRIT_REL = frozenset(range(CRIT_SITE, CRIT_SITE + CRIT_LEN))
# Each byte past the range the new bytes rely on: call 0x4b3010 and fcomp [1.0], the next weapon, 0x4b3010, 1.0.
CRIT_SITES = (*range(0x4b0f7d, 0x4b0f88), *range(0x4b0fe0, 0x4b0fe4), *range(0x4b3010, 0x4b3014),
              *range(0x5c8ff4, 0x5c8ff8))
CRIT_PICKED, CRIT_NEXT, CRIT_DONE = 0x4b0f9c, 0x4b0fe0, 0x4b0ff1  # a weapon taken on; the next one; the loop's end
CRIT_PREFIX = pi.MARKER + b': critical hits: '
CRIT_ON_LINE = CRIT_PREFIX + b'a destroyed weapon is passed over before its part is read (the crash fix)'
CRIT_OFF_LINE = CRIT_PREFIX + b"no changes: the code differs from Mech3.exe 1.2's"
FREED = 0xdead0000  # a hand's part after Arm::destroy: nothing mapped there


def crit_weapons(m, specs):
    """A weapon list (+0x24 the count, +0x40 the weapons) of made-up weapons, each (part, destroyed): part a node
    id, 'freed' (the part freed) or 'no node'."""
    w = m.new(0x40 + 4 * len(specs))
    m.cpu.u32(w + 0x24, len(specs))
    for i, (part, destroyed) in enumerate(specs):
        weapon = m.new(0x80)
        m.cpu.u32(w + 0x40 + 4 * i, weapon)
        m.cpu.u32(weapon + 0x70, f2u(1.0 if destroyed else 0.25))
        if part == 'freed':
            m.cpu.u32(weapon + 0x24, FREED)
            continue
        p = m.new(0x10)
        m.cpu.u32(weapon + 0x24, p)
        if part != 'no node':
            node = m.new(0x30)
            m.cpu.u32(p + 8, node)
            m.cpu.u32(node + 0x28, part & 0xffffffff)
    return w


def run_part_loop(m, specs, part):
    """CriticalPick's loop from 0x4b0f5e for one part id (-1: any): the indexes of the weapons it takes on, or
    'crashed' when it reads memory that isn't there."""
    w = crit_weapons(m, specs)
    esp = STACK_TOP - 0x2000
    m.cpu.u32(esp + 0x18, w)
    for r, v in ((UC_X86_REG_ESP, esp), (UC_X86_REG_EBX, part & 0xffffffff), (UC_X86_REG_ESI, w + 0x40),
                 (UC_X86_REG_EDI, 0), (UC_X86_REG_EBP, 0)):
        m.cpu.uc.reg_write(r, v)
    picked = []

    def take(uc, address, size, user):
        picked.append(uc.reg_read(UC_X86_REG_EDI))
        uc.reg_write(UC_X86_REG_EIP, CRIT_NEXT)
    hook = m.cpu.uc.hook_add(UC_HOOK_CODE, take, begin=CRIT_PICKED, end=CRIT_PICKED)
    try:
        m.cpu.uc.emu_start(CRIT_SITE, CRIT_DONE, count=100_000)
    except UcError:
        return 'crashed'
    finally:
        m.cpu.uc.hook_del(hook)
    if m.cpu.uc.reg_read(UC_X86_REG_EIP) != CRIT_DONE or m.cpu.uc.reg_read(UC_X86_REG_EDI) != len(specs):
        return 'lost its way'
    return picked


ARM = [(2, False), (3, False), (2, True), ('no node', False), (9, False), (2, False)]  # no freed part
GONE = [(2, False), ('freed', True), (3, False), ('freed', True), (2, False)]  # hand weapons of a lost arm


def check_crit(base_bytes, dll):
    out = []
    m = Proxied(base_bytes, dll, [PPC])
    out += t.fails('the critical-hit fix', m.crit_state(), 'on')
    out += t.fails('the critical-hit line is the last', m.log.endswith(OWN_NONE_LINE + b'\r\n'), True)
    out += protections(m, 'the critical-hit fix')
    plain = t.Machine(base_bytes)
    # As the original wherever it doesn't crash: every part id, any part, with and without a weapon destroyed.
    for part in (2, 3, 9, 7, 0, -1):
        out += t.fails(f'no freed part, part {part}', run_part_loop(m, ARM, part), run_part_loop(plain, ARM, part))
    out += t.fails('a freed part, any part, as the original', run_part_loop(m, GONE, -1), run_part_loop(plain, GONE, -1))
    out += t.fails('no freed part, part 2', run_part_loop(m, ARM, 2), [0, 5])
    out += t.fails('no freed part, any part', run_part_loop(m, ARM, -1), [0, 1, 3, 4, 5])
    # The crash: a part named, and a destroyed hand weapon's freed part read. The fix passes it over.
    out += t.fails('the original with a freed part', run_part_loop(plain, GONE, 2), 'crashed')
    out += t.fails('a freed part, part 2', run_part_loop(m, GONE, 2), [0, 4])
    out += t.fails('a freed part, part 3', run_part_loop(m, GONE, 3), [2])
    out += t.fails('a freed part, any part', run_part_loop(m, GONE, -1), [0, 2, 4])
    # Any one byte it relies on different: the range left alone, the rest as usual.
    for site in (*sorted(CRIT_REL), *CRIT_SITES):
        def edit(cpu, site=site):
            cpu.write(site, bytes([cpu.read(site, 1)[0] ^ 1]))
        e = Proxied(base_bytes, dll, [PPC], edit=edit)
        what = f'critical-hit site {site:#x} different'
        out += t.fails(f'{what}: the fix', e.crit_state(), 'off')
        out += t.fails(f'{what}: the weapons', e.log.split(b'\r\n')[0], pi.MARKER + b': weapons in the lab: 38')
    # An exe the rest leaves alone, the weapon table differing: the fix is in all the same.
    def table(cpu):
        cpu.write(0x48490f, bytes([cpu.read(0x48490f, 1)[0] ^ 1]))
    out += unchanged(Proxied(base_bytes, dll, [PPC], edit=table), 'the table different', 'not an exe')
    return out


# ---- the crash when a vehicle fires a laser (iforce2_proxy.c, vehicles' lasers; README, the crash fix) ----

BEAM_NEW = {0x4b405f: bytes.fromhex('8b4e24885c240fe31080794900740ac705d4179a000000003f'),
            0x4b43b1: bytes.fromhex('8b86940000008b8880000000e3538b11ff929c000000d81528905c00')}
BEAM_REL = frozenset(a + i for a, new in BEAM_NEW.items() for i in range(len(new)))
# Each byte past the ranges the new bytes rely on, and the 0.5.
BEAM_SITES = (*range(0x4b3fcd, 0x4b3fcf), *range(0x4b4009, 0x4b400b), *range(0x4b402e, 0x4b4036),
              *range(0x4b4078, 0x4b4080), *range(0x4b4084, 0x4b4087), *range(0x4b43cd, 0x4b43d4),
              *range(0x4b4410, 0x4b441e), *range(0x4b4423, 0x4b442b), *range(0x5c9028, 0x5c902c))
BEAM_PREFIX = pi.MARKER + b": vehicles' lasers: "
BEAM_ON_LINE = BEAM_PREFIX + b"a vehicle's laser fires and recharges without a mech's part and heat (the crash fix)"
BEAM_OFF_LINE = BEAM_PREFIX + b"no changes: the code differs from Mech3.exe 1.2's"
BEAM_TRIGGER, BEAM_UPDATE, BEAM_START = 0x4b3fc0, 0x4b4230, 0x581230
RANGE_SCALE = 0x9a17d4  # zWeapon's beam range scale, 0.5 under water


def beam_run(m, op, mech=None, part=None, charge=10000, dt=1 / 30):
    """The trigger or the update, whole, on a made-up Laser_Large. mech: its heat, or None for a vehicle; part:
    whether it's under water, or None for none. What it leaves: al, the charge, whether it fires, its +0x14, the
    beams started, the range scale and the x87's tags; or 'crashed'."""
    cpu = m.cpu
    cpu.u32(0x5f4c8c, m.new(0x80)), cpu.u32(0x60861c, m.new(0x80)), cpu.u32(0x608620, 0)  # no player's HUD
    cpu.u32(RANGE_SCALE, f2u(1.0))
    if not hasattr(m, 'beam_code'):
        heat = m.new(0x10)
        m.beam_code = SimpleNamespace(heat=heat, get_heat=cpu.code(b'\xd9\x05' + struct.pack('<I', heat) + b'\xc3'),  # fld [heat]; ret
                                      event=cpu.code(b'\xc2\x08\x00'),  # ret 8
                                      aim=cpu.code(b'\xb0\x01\xc2\x08\x00'))  # mov al,1; ret 8
    code = m.beam_code
    kind = m.new(0x100)
    cpu.u32(kind + 0x98, f2u(10000 / 3))  # the weapon type's recharge a second
    defn = m.new(0x200)
    cpu.u32(defn + 0x14, f2u(10000.0)), cpu.u32(defn + 0x1f0, kind)
    bin_ = m.new(0x20)
    cpu.u32(bin_ + 4, charge), cpu.u32(bin_ + 8, 10000)
    manager = m.new(0x100)
    if mech is not None:
        cpu.u32(code.heat, f2u(mech))
        table = m.new(0x200)
        cpu.u32(table + 0x9c, code.get_heat), cpu.u32(table + 0x168, code.event)
        owner = m.new(0x700)
        cpu.u32(owner, table), cpu.u32(manager + 0x80, owner)
    table = m.new(0x80)
    cpu.u32(table + 0x24, code.aim)
    w = m.new(0xa4)
    cpu.u32(w, table), cpu.u32(w + 0x2c, defn), cpu.u32(w + 0x58, bin_), cpu.u32(w + 0x94, manager)
    cpu.u32(w + 0xa0, m.new(0x150)), cpu.u32(w + 0x14, 7)
    if part is not None:
        p = m.new(0x100)
        cpu.write(p + 0x49, bytes([part]))
        cpu.u32(w + 0x24, p)
    started = []

    def leave(uc, address, size, user):  # the beam's start, and the part's weapon-fired call (one argument)
        esp = uc.reg_read(UC_X86_REG_ESP)
        if address == BEAM_START:
            started.append(uc.reg_read(UC_X86_REG_ECX) == m.r32(w + 0xa0))
        uc.reg_write(UC_X86_REG_EIP, m.r32(esp))
        uc.reg_write(UC_X86_REG_ESP, esp + (4 if address == BEAM_START else 8))
    hooks = [cpu.uc.hook_add(UC_HOOK_CODE, leave, begin=a, end=a) for a in (BEAM_START, 0x461670)]
    cpu.uc.reg_write(UC_X86_REG_FPTAG, 0xffff)  # the x87's stack empty; it must be after
    try:
        if op == 'trigger':
            cpu.call(BEAM_TRIGGER, ecx=w)
            al = cpu.uc.reg_read(UC_X86_REG_EAX) & 0xff
        else:
            cpu.call(BEAM_UPDATE, ecx=w, stack_args=(f2u(dt),))
            al = None
    except UcError:
        return 'crashed'
    finally:
        for h in hooks:
            cpu.uc.hook_del(h)
    return (al, m.r32(bin_ + 4), cpu.read(w + 0x98, 1)[0], m.r32(w + 0x14), started, u2f(m.r32(RANGE_SCALE)),
            cpu.uc.reg_read(UC_X86_REG_FPTAG))


def check_beam(base_bytes, dll):
    out = []
    m = Proxied(base_bytes, dll, [PPC])
    out += t.fails("the vehicles' lasers' fix", m.beam_state(), 'on')
    out += protections(m, "the vehicles' lasers' fix")
    plain = t.Machine(base_bytes)
    out += t.fails('a cold mech and a hot one, a frame', [beam_run(plain, 'update', h, False, 0)[1::5] for h in (0.0, 2.0)],
                   [(111, 0xffff), (55, 0xffff)])
    # A mech, or a turret's part: as the original, dry and under water, at any heat and frame time.
    for part in (False, True):
        for charge in (10000, 9999, 0):
            got, want = (beam_run(x, 'trigger', 0.0, part, charge) for x in (m, plain))
            out += t.fails(f'a mech, under water {part}, charge {charge}', got, want)
            fires = charge == 10000
            out += t.fails('the same: fired, scale', (want[0], want[5]), (int(fires), 0.5 if fires and part else 1.0))
    heats = (-1.0, 0.0, 0.25, 0.499, 0.5, 0.501, 0.75, 0.999, 1.0, 1.001, 3.0, float('nan'))
    for heat in heats:
        for dt in (1 / 30, 1 / 60, 1.0, 5.0):
            for charge in (0, 4000, 9999, 10000):
                got, want = (beam_run(x, 'update', heat, False, charge, dt) for x in (m, plain))
                out += t.fails(f'a mech at heat {heat}, {dt:.3f} s, charge {charge}', got, want)
    # A vehicle: the original crashes at the shot and at the recharge; fixed, it is a dry, cold mech's.
    out += t.fails("the original, a vehicle's shot", beam_run(plain, 'trigger'), 'crashed')
    plain = t.Machine(base_bytes)
    out += t.fails("the original, a vehicle's recharge", beam_run(plain, 'update', charge=0), 'crashed')
    plain = t.Machine(base_bytes)
    got, want = beam_run(m, 'trigger'), beam_run(plain, 'trigger', 0.0, False)
    out += t.fails("a vehicle's shot", got, (*want[:3], 7, *want[4:]))  # +0x14 is cleared for a mech alone (0x4b40d4)
    out += t.fails("a vehicle's shot: a beam", got[4], [True])
    out += t.fails("a vehicle's shot, not charged", beam_run(m, 'trigger', charge=9999), beam_run(plain, 'trigger', 0.0, False, 9999))
    for dt in (1 / 30, 1 / 60, 1.0, 5.0):
        for charge in (0, 4000, 9999, 10000):
            out += t.fails(f"a vehicle's recharge, {dt:.3f} s, charge {charge}", beam_run(m, 'update', charge=charge, dt=dt),
                           beam_run(plain, 'update', 0.0, False, charge, dt))
    # Any one byte it relies on different: the ranges left alone, the rest as usual.
    for site in (*sorted(BEAM_REL), *BEAM_SITES):
        def edit(cpu, site=site):
            cpu.write(site, bytes([cpu.read(site, 1)[0] ^ 1]))
        e = Proxied(base_bytes, dll, [PPC], edit=edit)
        what = f"vehicles' lasers site {site:#x} different"
        out += t.fails(f'{what}: the fix', e.beam_state(), 'off')
        out += t.fails(f'{what}: the critical-hit fix', e.crit_state(), 'on')
        out += t.fails(f'{what}: the weapons', e.log.split(b'\r\n')[0], pi.MARKER + b': weapons in the lab: 38')
    return out


# ---- the crash when a designator beam's sound can't play (iforce2_proxy.c, designator beams; README, the crash fix) ----

PITCH = 0x56f280
PITCH_NEW = bytes.fromhex('5657e3158b410485c0750e909090909090')
PITCH_REL = frozenset(range(PITCH, PITCH + len(PITCH_NEW)))
PITCH_SITES = range(0x56f291, 0x56f2a1)
PITCH_PREFIX = pi.MARKER + b': designator beams: '
PITCH_ON_LINE = PITCH_PREFIX + b"a TAG-type beam whose sound can't play fires without it (the crash fix)"
PITCH_OFF_LINE = PITCH_PREFIX + b"no changes: the code differs from Mech3.exe 1.2's"
BEAM_STOP = 0x581400
LOOPED, IS_3D, LOADED, VOICE_FLAG, QUEUED = 1, 4, 8, 0x10, 0x200
EARSHOT = 100.0
# The buffer's methods the two sound systems call: offset, arguments with the buffer.
BUFFER = {0: {0x20: 2, 0x24: 2, 0x30: 4, 0x34: 2, 0x3c: 2, 0x40: 2, 0x44: 2, 0x48: 1, 0x50: 1},
          1: {0x34: 2, 0x38: 1, 0x48: 2, 0x50: 4, 0x80: 4, 0xa0: 2, 0xa8: 2, 0xb0: 2, 0xd0: 2, 0xe0: 2}}


def sound_system(m, mode, opened=True, voices=True):
    """zSound as a mission has it, the listener at the origin; each call to a buffer noted in m.heard."""
    cpu = m.cpu
    if not hasattr(m, 'buffers'):
        m.heard, m.buffers, m.hr = [], {}, 0
        for k, methods in BUFFER.items():
            table = m.new(0x100)
            for at, args in methods.items():
                def method(c, at=at, args=args):
                    asks = at in (0x20, 0x24, 0xe0)  # the frequency or the status, through a pointer: 22050 Hz, stopped
                    m.heard.append((at, *(c.arg(i) for i in range(1, 1 if asks else args))))
                    if asks:
                        c.u32(c.arg(1), 22050 if at == 0x20 else 0)
                    return m.hr if at in (0x44, 0xa8) else 0
                cpu.stub_import(table + at, method, pop_bytes=4 * args)
            m.buffers[k] = m.new(0x10)
            cpu.u32(m.buffers[k], table)
        cpu.stub_function(0x574af0, lambda c: 0, pop_bytes=4)  # the DirectSound error's report
        cpu.stub_function(0x49bfd0, lambda c: 0)  # a warning: the beam has no light here
        for at in (0x72be80, 0x72c4c0):  # the lists' free nodes, the queue
            cpu.call(0x555e50)
            cpu.u32(at, m.eax())
        volume = m.new(4)
        cpu.u32(volume, f2u(1.0))
        cpu.u32(0x72c4a0, volume), cpu.u32(0x72c494, 0), cpu.u32(0x72c444, 1), cpu.u32(0x9a0ebc, 0)
    cpu.u32(0x72c2c0, 1), cpu.u32(0x72c2c4, opened), cpu.u32(0x72c2cc, mode), cpu.u32(0x72c4a4, voices)
    m.heard.clear()


def made_sound(m, mode, flags):
    """A sound with its own buffer: heard to EARSHOT, 20,000 to 90,000 Hz."""
    cpu, s = m.cpu, m.new(0xd0)
    cpu.u32(s + 0xc, flags), cpu.u32(s + 0x18, f2u(1.0)), cpu.u32(s + 0x1c, f2u(10.0)), cpu.u32(s + 0x20, f2u(EARSHOT))
    cpu.u32(s + 0x24, f2u(90000.0)), cpu.u32(s + 0x28, f2u(20000.0)), cpu.u32(s + 0x2c, f2u(100.0))
    cpu.u32(s + 0x54, m.buffers[mode])
    return s


def tag_beam(m, mode, flags, away, opened=True, voices=True):
    """A DESIGNATE beam away metres from the listener, whole: its start, a frame on the ground and one on open sky (from
    the length's test on, 0x581cb6 and 0x581d88), its stop. flags: its FLYOUT sound's, or None for no sound. What each
    did to the buffer, and whether the start got a voice; or 'crashed at' the step."""
    cpu = m.cpu
    sound_system(m, mode, opened, voices)
    d, b, muzzle, ahead = m.new(0x200), m.new(0x150), m.new(12), m.new(12)
    cpu.u32(d + 0x6c, 0x1000), cpu.u32(d + 0x44, f2u(1.0))
    cpu.u32(d + 0x108, 0 if flags is None else made_sound(m, mode, flags))
    cpu.u32(muzzle, f2u(away)), cpu.u32(ahead + 8, f2u(-1.0))
    cpu.u32(b + 8, d), cpu.u32(b + 0x20, muzzle), cpu.u32(b + 0x24, ahead)
    regs = {UC_X86_REG_ESI: b, UC_X86_REG_EBP: d, UC_X86_REG_EDX: 0, UC_X86_REG_EAX: 0}
    cpu.uc.reg_write(UC_X86_REG_FPTAG, 0xffff)
    did = []
    for step in ('start', 'ground', 'sky', 'stop'):
        m.heard.clear()
        try:
            if step == 'start':
                cpu.call(BEAM_START, ecx=b)
                did.append(m.r32(b + 0x14) != 0)
            elif step == 'ground':
                cpu.u32(b + 0x2c, f2u(0.75)), cpu.u32(0x72c52c, f2u(0.25))
                run_to(m, 0x581cb6, 0x581d33, regs)
            elif step == 'sky':
                run_to(m, 0x581d88, 0x581dab, regs)
            else:
                cpu.call(BEAM_STOP, ecx=b)
        except UcError:
            return f'crashed at {step}, {cpu.uc.reg_read(UC_X86_REG_EIP):#x}'
        did.append(tuple(m.heard))
    did.append((u2f(m.r32(b + 0x2c)), m.r32(d + 0x7c), cpu.uc.reg_read(UC_X86_REG_FPTAG)))
    return did


def run_to(m, start, until, regs):
    uc = m.cpu.uc
    uc.reg_write(UC_X86_REG_ESP, STACK_TOP - 0x2000)
    for r, v in regs.items():
        uc.reg_write(r, v)
    uc.emu_start(start, until, count=100_000)
    if uc.reg_read(UC_X86_REG_EIP) != until or uc.reg_read(UC_X86_REG_ESP) != STACK_TOP - 0x2000:
        raise ValueError(f'{start:#x} lost its way')


def set_pitch(m, mode, pitch, kind=0, sound_kind=0, buffer=True, hr=0, voice=True):
    """0x56f280 alone: eax, what the buffer got, the registers it keeps, the x87's tags; or 'crashed'."""
    cpu, uc = m.cpu, m.cpu.uc
    sound_system(m, min(mode, 1))
    s = made_sound(m, min(mode, 1), LOADED)
    cpu.u32(0x72c2cc, mode)
    cpu.u32(s, sound_kind), cpu.u32(s + 0x50, kind), cpu.u32(s + 0x78, s)
    if not buffer:
        cpu.u32(s + 0x54, 0)
    m.hr = hr
    kept = (UC_X86_REG_EBX, UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP)
    for i, r in enumerate(kept):
        uc.reg_write(r, 0x1111 * (i + 1))
    uc.reg_write(UC_X86_REG_FPTAG, 0xffff)
    try:
        cpu.call(PITCH, ecx=s + 0x4c if voice else 0, stack_args=(f2u(pitch),))
    except UcError:
        return 'crashed'
    finally:
        m.hr = 0
    return (m.eax(), tuple(m.heard), [uc.reg_read(r) for r in kept], uc.reg_read(UC_X86_REG_ESP) - STACK_TOP,
            uc.reg_read(UC_X86_REG_FPTAG))


# A FLYOUT sound that gives no voice: its flags, metres from the listener, the sound system open, its voices on.
NO_VOICE = {'no sound': (None, 5.0), 'not loaded': (LOOPED | IS_3D, 5.0), 'queued': (LOADED | IS_3D | QUEUED, 5.0),
            'the sound system closed': (LOOPED | IS_3D | LOADED, 5.0, False),
            'a voice with voices off': (LOOPED | LOADED | VOICE_FLAG, 5.0, True, False)}


def check_pitch(base_bytes, dll):
    out = []
    m = Proxied(base_bytes, dll, [PPC])
    out += t.fails("the designator beams' fix", m.pitch_state(), 'on')
    out += protections(m, "the designator beams' fix")
    plain = t.Machine(base_bytes)
    # The function with a voice: as the original.
    for mode in (0, 1, 2):
        for case in ({}, {'kind': 1}, {'sound_kind': 1}, {'buffer': False}, {'hr': 0x8878001e}):
            for pitch in (0.0, 0.25, 1.0, -1.0, 2.0, float('nan')):
                got, want = (set_pitch(x, mode, pitch, **case) for x in (m, plain))
                out += t.fails(f'the pitch {pitch}, mode {mode}, {case}', got, want)
    out += t.fails('a quarter of the range', set_pitch(plain, 0, 0.25)[:2], (1, ((0x44, 37500),)))
    # A beam whose sound plays: as the original, start to stop.
    near, far = (LOADED | IS_3D, 5.0), (LOADED | IS_3D, EARSHOT + 1)
    for mode in (0, 1):
        for what, case in {'looped': (LOOPED | near[0], 5.0), 'looped, out of earshot': (LOOPED | far[0], far[1]),
                           'not looped': near, 'not 3D, far away': (LOADED, far[1]),
                           **({'not looped, out of earshot, hardware 3D': far} if mode else {})}.items():
            got, want = (tag_beam(x, mode, *case) for x in (m, plain))
            out += t.fails(f'a beam, sound {what}, mode {mode}', got, want)
            hz = [c[1] for x in want[1:4] for c in x if c[0] == (0xa8 if mode else 0x44)]
            out += t.fails('the same: a voice, its pitch on the ground and on the sky', (want[0], hz[-2:]),
                           (True, [f2u(550.0) if mode else 55000, f2u(200.0) if mode else 20000]))
    # A beam whose sound can't: the original crashes at its start; fixed, it runs with nothing sent to the buffer's pitch.
    for mode in (0, 1):
        for what, case in {**NO_VOICE, **({} if mode else {'not looped, out of earshot': far})}.items():
            what = f'a beam, {what}, mode {mode}'
            out += t.fails(f'the original, {what}', tag_beam(t.Machine(base_bytes), mode, *case), 'crashed at start, 0x56f280')
            got = tag_beam(m, mode, *case)
            out += t.fails(what, (got[0], got[2:]), (False, [(), (), (), (0.0, 0, 0xffff)]))
            out += t.fails(f'{what}: the pitch', [c for c in got[1] if c[0] in (0x44, 0xa8)], [])
    for mode in (0, 1, 2):
        out += t.fails(f'the original, no voice, mode {mode}', set_pitch(t.Machine(base_bytes), mode, 0.5, voice=False), 'crashed')
        out += t.fails(f'no voice, mode {mode}', set_pitch(m, mode, 0.5, voice=False),
                       (0xffffffff, (), [0x1111, 0x2222, 0x3333, 0x4444], -0x1000, 0xffff))
    # Any one byte it relies on different: the range left alone, the rest as usual.
    for site in (*sorted(PITCH_REL), *PITCH_SITES):
        def edit(cpu, site=site):
            cpu.write(site, bytes([cpu.read(site, 1)[0] ^ 1]))
        e = Proxied(base_bytes, dll, [PPC], edit=edit)
        what = f'designator beams site {site:#x} different'
        out += t.fails(f'{what}: the fix', e.pitch_state(), 'off')
        out += t.fails(f"{what}: the vehicles' lasers' fix", e.beam_state(), 'on')
        out += t.fails(f'{what}: the weapons', e.log.split(b'\r\n')[0], pi.MARKER + b': weapons in the lab: 38')
    return out


# ---- a new campaign without a mech (iforce2_proxy.c; README); test_new_campaign.py runs the campaign ----

CAMPAIGN_CODE, CAMPAIGN_CALL = 0x4346ab, 0x4346b0
CAMPAIGN_REL = frozenset(range(CAMPAIGN_CALL + 1, CAMPAIGN_CALL + 5))
CAMPAIGN_PREFIX = pi.MARKER + b': new campaigns: '
CAMPAIGN_ON_LINE = CAMPAIGN_PREFIX + b"the first mech's file is read before its loadout's name is asked for (the crash fix)"
CAMPAIGN_OFF_LINE = CAMPAIGN_PREFIX + b"no changes: the code differs from Mech3.exe 1.2's"


def check_campaign(base_bytes, dll):
    m = Proxied(base_bytes, dll, [PPC])
    out = t.fails('the new campaigns', m.campaign_state(), 'on') + protections(m, 'the new campaigns')
    # A byte it relies on different: the call left alone, the rest as usual. The functions' bytes past their first 20 are
    # the other hooks' too, or nobody's.
    for site in (*range(CAMPAIGN_CODE, CAMPAIGN_CODE + 49), 0x4846a0, 0x4846b4, 0x4846c3, 0x576040, 0x576053):
        def edit(cpu, site=site):
            cpu.write(site, bytes([cpu.read(site, 1)[0] ^ 1]))
        e = Proxied(base_bytes, dll, [PPC], edit=edit)
        out += t.fails(f'new campaigns site {site:#x} different', e.campaign_state(), 'off')
        out += t.fails(f'site {site:#x} different: the target voices', e.voice_state(), 'on')
        out += t.fails(f'site {site:#x} different: the weapons', e.log.split(b'\r\n')[0],
                       pi.MARKER + b': weapons in the lab: 38')
    return out


# ---- a loadout weapon's own tech (iforce2_proxy.c; README); test_loadout_tech.py runs the mech reader ----

LOADOUT_CODE, LOADOUT_CALL = 0x46c90c, 0x46c970
LOADOUT_REL = frozenset(range(LOADOUT_CALL, LOADOUT_CALL + 6))
LOADOUT_PREFIX = pi.MARKER + b': loadout weapons: '
LOADOUT_ON_LINE = LOADOUT_PREFIX + b'a line\'s own tech ("tech" "clan" or "sphere") is read'
LOADOUT_OFF_LINE = LOADOUT_PREFIX + b"no changes: the code differs from Mech3.exe 1.2's"


def check_loadout(base_bytes, dll):
    m = Proxied(base_bytes, dll, [PPC])
    out = t.fails('the loadout weapons', m.loadout_state(), 'on') + protections(m, 'the loadout weapons')
    # A byte it relies on different: the code left alone, the rest as usual. 0x484946 and 0x48494f to 0x484952 are the
    # weapon rows' own.
    for site in (*range(LOADOUT_CODE, LOADOUT_CODE + 115), *range(0x484940, 0x484946), *range(0x484953, 0x48495f)):
        def edit(cpu, site=site):
            cpu.write(site, bytes([cpu.read(site, 1)[0] ^ 1]))
        e = Proxied(base_bytes, dll, [PPC], edit=edit)
        out += t.fails(f'loadout weapons site {site:#x} different', e.loadout_state(), 'off')
        out += t.fails(f'site {site:#x} different: the target voices', e.voice_state(), 'on')
        out += t.fails(f'site {site:#x} different: the new campaigns', e.campaign_state(), 'on')
    return out


# ---- the target's voice (iforce2_proxy.c, a voice that names a vehicle, a turret or an object; README) ----

SET_TARGET, TARGET_CALL = 0x41d890, 0x41d906
VOICE_REL = frozenset(range(TARGET_CALL + 1, TARGET_CALL + 5))
VOICE_PREFIX = pi.MARKER + b': target voices: '
VOICE_ON_LINE = VOICE_PREFIX + b'vehicle_, turret_ and object_ sounds in sounds.zrd are played'
VOICE_OFF_LINE = VOICE_PREFIX + b"no changes: the code differs from Mech3.exe 1.2's"
# The bytes it checks besides 0x41d890's whole 170.
VOICE_SITES = ((0x441780, 9), (0x4e6fe0, 16), (0x56f6f0, 20), (0x4e6d80, 14), (0x4e6db2, 5), (0x40eaa8, 12), (0x40eac0, 9),
               (0x40eb50, 12), (0x40ead8, 9), (0x40eba3, 12))
# The exe's own vtables.
VTABLE = {'mech': 0x5bcef8, 'vehicle': 0x5c88e8, 'field base': 0x5c23d8, 'turret': 0x5c8770, 'target': 0x5ccb90,
          'trap': 0x5ccc80, 'plain target': 0x5cced8, 'marker': 0x5ccfe0}
LONG = 'abcdefghijklmnopqrstuvwxyz_01234567'  # 35, a node's longest name


class Targets:
    """The player's mech with its HUD, and the loaded sounds: `names`, each with a subtitle."""

    def __init__(self, m, names, mode=1, opened=True):
        self.m, cpu, self.calls = m, m.cpu, []
        self.mech, self.hud = self.entity('mech', 'player'), m.new(0x7000)
        manager, app = m.new(0x300), m.new(0x100)
        cpu.u32(self.mech + 0x684, manager)
        cpu.write(manager + 0x20, b'\1'), cpu.u32(manager + 0x224, self.hud)
        cpu.u32(app + 0x64, self.mech), cpu.u32(0x5f4c8c, app)
        self.manager = manager
        sounds = m.new(0xd0 * (len(names) + 1))
        self.sound = {}
        for i, name in enumerate(names):
            s, said = sounds + i * 0xd0, m.new(0xc)
            cpu.u32(s + 8, m.string(name)), cpu.u32(s + 0xc, 0x218), cpu.u32(s + 0x54, 0xb0f)
            cpu.u32(said, 1000 + i), cpu.u32(s + 0xcc, said)  # the subtitle's message id, its delay and next time
            self.sound[s] = name
        sets, one = m.new(8), m.new(0x20)
        cpu.u32(one + 4, len(names)), cpu.u32(one + 8, sounds), cpu.u32(sets, one)
        cpu.u32(0x72c2ac, sets), cpu.u32(0x72c2b0, sets + 4), cpu.u32(0x72c508, 0)
        cpu.u32(0x72c2c4, opened), cpu.u32(0x72c2cc, mode)
        cpu.u32(0x60991c, f2u(1.0)), cpu.write(0x60b878, b'\1')
        stubbed, m.targets = hasattr(m, 'targets'), self
        if not stubbed:
            self.stub()

    def stub(self):
        m, cpu, uc = self.m, self.m.cpu, self.m.cpu.uc

        def note(call, answer):
            m.targets.calls.append(call)
            return answer

        def play(c):  # zSound's start: ECX the sound, EDX the place, the volume and what follows it
            s = uc.reg_read(UC_X86_REG_ECX)
            return note(('play', m.targets.sound.get(s, hex(s)), uc.reg_read(UC_X86_REG_EDX), *(c.arg(i) for i in range(4))), 0x5a5a)
        cpu.stub_function(0x571cc0, play, pop_bytes=0x10)
        cpu.stub_function(0x4d5e40, lambda c: note(('set', c.arg(0), c.arg(1)), 0x77), pop_bytes=8)
        cpu.stub_function(0x441780, lambda c: note(
            ('target on', uc.reg_read(UC_X86_REG_ECX) - m.targets.hud, c.arg(0)), 0x1234), pop_bytes=4)
        cpu.stub_function(0x40fe50, lambda c: note(('subtitle', c.arg(0)), 0))

    def entity(self, kind, name):
        """An entity of a class of the exe's, on a node of that name (bytes: the node's as they are; None: no node)."""
        m, e = self.m, self.m.new(0x800)
        m.cpu.u32(e, VTABLE.get(kind, kind))
        if name is not None:
            node = m.new(0x1000)
            m.cpu.write(node, name if isinstance(name, bytes) else name.encode() + b'\0')
            m.cpu.u32(e + 4, node)
        return e

    def target(self, entity, flag=0, contact=True, mech=None):
        """0x41d890 with a contact of that entity: what it did, or 'crashed'."""
        m, cpu, uc = self.m, self.m.cpu, self.m.cpu.uc
        c = m.new(0x40) if contact else 0
        if contact:
            cpu.u32(c + 4, entity)
        self.calls.clear()
        kept = (UC_X86_REG_EBX, UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP)
        for i, r in enumerate(kept):
            uc.reg_write(r, 0x1111 * (i + 1))
        uc.reg_write(UC_X86_REG_FPTAG, 0xffff)
        try:
            cpu.call(SET_TARGET, ecx=mech or self.mech, stack_args=(c, flag))
        except UcError:
            return 'crashed'
        did = [('set', x[1] == c, x[2]) if x[0] == 'set' else x for x in self.calls]
        return (did, m.eax() & 0xff, [uc.reg_read(r) for r in kept], uc.reg_read(UC_X86_REG_ESP) - STACK_TOP,
                uc.reg_read(UC_X86_REG_FPTAG))


SOUNDS = ('vehicle_bulldog', 'vehicle_bull', 'vehicle_apc_02', 'vehicle_myrmidon', 'vehicle_stealth', 'vehicle_',
          'turret_tur_srm', 'turret_tur_srm02', 'turret_lastower01_t1', 'turret_lastower', 'turret_choppr', 'turret_',
          'object_hex', 'object_lastower01', 'object_' + LONG, 'turret_' + LONG, 'object_', 'mech_orion',
          'vehicle_abcdefghijklmnopqrstuvwxyzabcdefghi', 'bulldog', 'hex02', 'object_bulldog', 'turret_bulldog_01')
VOICE_CASES = [  # the class, its node's name, the sound that plays
    ('vehicle', 'bulldog_01', 'vehicle_bulldog'), ('vehicle', 'bulldog_12', 'vehicle_bulldog'),
    ('vehicle', 'bulldog', 'vehicle_bulldog'), ('vehicle', 'myrmidon_01', 'vehicle_myrmidon'),
    ('vehicle', 'bulldogs_01', None), ('vehicle', 'Bulldog_01', None), ('vehicle', 'apc_02', None),
    ('vehicle', 'harasser_01', None), ('vehicle', '_01', None), ('vehicle', '', None), ('vehicle', None, None),
    ('vehicle', 'abcdefghijklmnopqrstuvwxyzabcdefghi', 'vehicle_abcdefghijklmnopqrstuvwxyzabcdefghi'),
    ('field base', 'bulldog_03', 'vehicle_bulldog'), ('field base', 'mobilehq_01', None),
    ('turret', 'tur_srm01', 'turret_tur_srm'), ('turret', 'tur_srm02', 'turret_tur_srm02'),
    ('turret', 'tur_srm', 'turret_tur_srm'), ('turret', 'tur_sr', None), ('turret', 'tur_lbx01', None),
    ('turret', 'lastower01_t1', 'turret_lastower01_t1'), ('turret', 'lastower01_t2', 'turret_lastower'),
    ('turret', 'choppr06', 'turret_choppr'), ('turret', 'bulldog_01', 'turret_bulldog_01'), ('turret', '', None),
    ('turret', None, None), ('turret', LONG, 'turret_' + LONG), ('turret', LONG.encode() + b'Z' * 0xf00, 'turret_' + LONG),
    ('target', 'hex02', 'object_hex'), ('target', 'lastower01', 'object_lastower01'), ('target', 'lastower02', None),
    ('target', LONG, 'object_' + LONG), ('target', '', None), ('target', None, None), ('trap', 'hex05', 'object_hex'),
    ('plain target', 'hex02', None), ('marker', 'hex02', None),
]


def played(name):
    """What a sound's start and its subtitle look like: volume 1, no place, as the mech's own."""
    return [('play', name, 0, f2u(1.0), 0, f2u(-1.0), 0), ('subtitle', 1000 + SOUNDS.index(name))] if name else []


def check_voice(base_bytes, dll):
    out = []
    m, plain = Proxied(base_bytes, dll, [PPC]), t.Machine(base_bytes)
    out += t.fails('the target voices', m.voice_state(), 'on')
    out += protections(m, 'the target voices')
    base = [('set', True, 0), ('target on', 0x410c, 1)]
    left = (0x77, [0x1111, 0x2222, 0x3333, 0x4444], -0x1000, 0xffff)
    for mode in (0, 1):
        ours, theirs = Targets(m, SOUNDS, mode), Targets(plain, SOUNDS, mode)
        for kind, name, want in VOICE_CASES:
            what = f'targeting {kind} {name!r}, mode {mode}'
            out += t.fails(what, ours.target(ours.entity(kind, name)), (base + played(want), *left))
            out += t.fails(f'the original, {what}', theirs.target(theirs.entity(kind, name)), (base, *left))
        # A vehicle's base that no class answers for, and what plays nothing in the original: as the original.
        for x in (ours, theirs):
            x.kinds = {'a base': thing(x.m, 0x800, {})}
            e = x.kinds['a base']
            vt = x.m.r32(e)
            for slot in (0x2c, 0x40):
                x.m.cpu.u32(vt + slot, getter(x.m, e))
            for slot in (0x48, 0x50, 0x60, 0xdc, 0xec):
                x.m.cpu.u32(vt + slot, getter(x.m, 0))
            node = x.m.new(0x40)
            x.m.cpu.write(node, b'bulldog_01\0'), x.m.cpu.u32(e + 4, node)
        out += t.fails(f"a vehicle's base, mode {mode}", ours.target(ours.kinds['a base']), (base, *left))
        # A mech: its own sound, the same call for call.
        for x in (ours, theirs):
            x.orion = x.entity('mech', 'orion_01')
            own = x.m.new(0x300)
            x.m.cpu.u32(x.orion + 0x684, own)
            x.m.cpu.u32(own + 0x28 + 4 * 0x18, next(s for s, n in x.sound.items() if n == 'mech_orion'))
        for what, args in {'a mech': {}, 'a mech, flag 1': {'flag': 1}}.items():
            got, want = (x.target(x.orion, **args) for x in (ours, theirs))
            out += t.fails(f'{what}, mode {mode}', got, want)
        out += t.fails("the original's mech sound", theirs.target(theirs.orion)[0], base + played('mech_orion'))
        for what, args in {'no contact': {'contact': False}, 'a contact of nothing': {}}.items():
            got, want = (x.target(0, **args) for x in (ours, theirs))
            out += t.fails(f'{what}, mode {mode}', got, want)
        # Flag 1, another mech than the player's, no HUD, the sound system closed: no voice.
        for what in ('flag 1', "another mech's target", 'no HUD', 'the sound system closed'):
            got = []
            for x in (ours, theirs):
                if what == 'no HUD':
                    x.m.cpu.write(x.manager + 0x20, b'\0')
                if what == 'the sound system closed':
                    x.m.cpu.write(x.manager + 0x20, b'\1'), x.m.cpu.u32(0x72c2c4, 0)
                got.append(x.target(x.entity('vehicle', 'bulldog_01'), flag=int(what == 'flag 1'),
                                    mech=x.orion if what.startswith('another') else None))
            out += t.fails(f'{what}, mode {mode}', *got)
    # No such sound loaded, as with the game's own sounds.zrd: nothing.
    bare = Targets(m, ('mech_orion', 'mech_engine'))
    for kind, name, _ in VOICE_CASES:
        out += t.fails(f'no sounds, {kind} {name!r}', bare.target(bare.entity(kind, name)), (base, *left))
    # A byte it relies on different: the call left alone, the rest as usual.
    sites = {SET_TARGET + i for i in (*range(0, 170, 9), 169)} | set(range(TARGET_CALL, TARGET_CALL + 5))
    for a, n in VOICE_SITES:
        sites |= {a, a + n // 2, a + n - 1}
    for site in sorted(sites):
        def edit(cpu, site=site):
            cpu.write(site, bytes([cpu.read(site, 1)[0] ^ 1]))
        e = Proxied(base_bytes, dll, [PPC], edit=edit)
        out += t.fails(f'target voices site {site:#x} different', e.voice_state(), 'off')
        out += t.fails(f"site {site:#x} different: the designator beams' fix", e.pitch_state(), 'on')
        out += t.fails(f'site {site:#x} different: the weapons', e.log.split(b'\r\n')[0],
                       pi.MARKER + b': weapons in the lab: 38')
    return out


def suite(base_bytes, dll):
    out = check_exports(dll)
    out += check_skins(base_bytes, dll)
    out += check_slots(base_bytes, dll)
    out += check_settings(base_bytes, dll)
    out += check_crit(base_bytes, dll)
    out += check_beam(base_bytes, dll)
    out += check_pitch(base_bytes, dll)
    out += check_campaign(base_bytes, dll)
    out += check_loadout(base_bytes, dll)
    out += check_voice(base_bytes, dll)
    out += check_turrets(base_bytes, dll)
    out += check_ecm(base_bytes, dll)
    out += check_flyout(base_bytes, dll)
    out += check_own(base_bytes, dll)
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
    ('any exe taken', 'if (known_exe()) {', 'if (1) {'),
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
    ('ECM: the hook not put in', 'if (!write_sites(at, value, sizes, CONTACT_CALL_COUNT)) {', 'if (0) {'),
    ('ECM: a call missed', ', 0x4a9e55u};', '};'),
    ('ECM: the sites unchecked', 'if (!ecm_sites()) {', 'if (0) {'),
    ('ECM: a call\'s target unchecked', 'at32(CONTACT_CALLS[i] + 1) != CONTACT_MAKE - (CONTACT_CALLS[i] + 5)', '0'),
    ('ECM: the last site unchecked', '{0x4a8134, 6, {0x8b, 0x98, 0xcc, 0x03, 0x00, 0x00}},', ''),
    ('ECM: the range not squared', 'g_ecm_hide2 = (float)metres * (float)metres;', 'g_ecm_hide2 = (float)metres;'),
    ('ECM: hidden at the range', '!(d2 > g_ecm_hide2)', '!(d2 >= g_ecm_hide2)'),
    ('ECM: allies hidden too', 'return team && (*(const DWORD*)(vehicle + 0xc8) & *(const DWORD*)(team + 0xc0)) != 0;',
     'return team != 0;'),
    ('ECM: no ECM test', 'if (!mech || *(const int*)(mech + 0x3cc) <= 0) return 0;', 'if (!mech) return 0;'),
    ('ECM: the count unsigned', '*(const int*)(mech + 0x3cc) <= 0', '*(const DWORD*)(mech + 0x3cc) == 0'),
    ('ECM: no vehicle check', 'if (!vehicle) return 0;', ''),
    ('ECM: no team check', 'return team && (', 'return ('),
    ("ECM: the game's call not made", 'return ((ContactFn)CONTACT_MAKE)(record, seen, offset, d2, in_sight);', 'return NULL;'),
    ('ECM: an argument changed', '(record, seen, offset, d2, in_sight);', '(record, seen, offset, d2, in_sight & 0xff);'),
    ('ECM: twice taken', 'if (st->metres) return "ECM_HIDE is there twice";', ''),
    ('ECM: the range unchecked', ' || v > MAX_ECM_HIDE', ''),
    ('SETTINGS: an unknown word turns all off', '      skip_line(st, st->line, words[0]);\n      continue;', '      return "not a setting it knows";'),
    ('SETTINGS: an unknown word not logged', 'if (++st->skipped <= MAX_SKIPPED_LOGGED)', 'if (++st->skipped > 1000)'),
    ('SETTINGS: its line number lost', 'skip_line(st, st->line, words[0]);', 'skip_line(st, 0, words[0]);'),
    ('SETTINGS: a long word not cut', 'word[i] && i < 32;', 'word[i] && i < 40;'),
    ('SETTINGS: the rest not counted', '  if (st->skipped > MAX_SKIPPED_LOGGED)\n', '  if (0)\n'),
    ('SETTINGS: a bad value turns all off', 'st->why[k] = why, st->why_line[k] = st->line;', 'return why;'),
    ('SETTINGS: a later refusal kept', '    if (st->why[k]) continue;\n', ''),
    ('SETTINGS: case ignored', 'for (k = 0; k < SET_COUNT && !same(words[0], names[k]); k++) {', 'for (k = 0; k < SET_COUNT && !same_name(words[0], names[k]); k++) {'),
    ('ECM: the line lost', 'log_line("ECM: a mech carrying ECM is hidden from its enemies beyond ECM_HIDE metres:", metres, NULL);', ''),
    ('ECM left out', '  apply_ecm(&st);\n', '\n'),
    ('FLYOUT: the hook not put in', 'if (!write_sites(at, value, sizes, 3)) {', 'if (0) {'),
    ('FLYOUT: the sites unchecked', 'if (!flyout_sites()) {', 'if (0) {'),
    ('FLYOUT: the string unchecked', "{0x5f1f20, 14, {'F', 'L', 'Y', 'O', 'U', 'T', '_', 'H', 'E', 'A', 'L', 'T', 'H', 0}},", ''),
    ('FLYOUT: the store unchecked', '{0x5842d5, 5, {0x9b, 0x80, 0x00, 0x00, 0x00}},', ''),
    ('FLYOUT: a decimal loaded as a whole number', '"flds 12(%edx)\\n\\t"', '"fildl 12(%edx)\\n\\t"'),
    ('FLYOUT: every type loaded as a decimal', '"jne 1f\\n\\t"', '"nop\\n\\t"'),
    ('FLYOUT: the type read from the value', '"cmpl $2, 8(%edx)\\n\\t"', '"cmpl $2, 12(%edx)\\n\\t"'),
    ('FLYOUT: the model not loaded', '"movl 0x100(%ebx), %eax\\n\\t"', '"xorl %eax, %eax\\n\\t"'),
    ('FLYOUT: no nops after the call', 'value[2] = 0x90909090u;', 'value[2] = 0x9090900cu;'),
    ('FLYOUT: the call misaimed', '(FLYOUT_SITE + 5);', '(FLYOUT_SITE + 4);'),
    ('FLYOUT: twice taken', 'if (st->decimals) return "FLYOUT_HEALTH_DECIMALS is there twice";', ''),
    ('FLYOUT: a value taken', 'if (n != 1) return "wants FLYOUT_HEALTH_DECIMALS alone";', ''),
    ('FLYOUT: on without the line', 'if (!st->decimals) {', 'if (0) {'),
    ('FLYOUT: on with a bad file', '  if ((why = refused(st, SET_DECIMALS, &line))) {', '  if ((why = refused(st, SET_DECIMALS, &line)) && 0) {'),
    ('FLYOUT: the line lost', 'log_line("FLYOUT_HEALTH: a decimal is read as a decimal (FLYOUT_HEALTH_DECIMALS)", 0, NULL);', ''),
    ('FLYOUT left out', '  apply_flyout(&st);\n', '\n'),
    ('OWN: the hook not put in', 'if (!write_sites(at, value, sizes, 2)) {', 'if (0) {'),
    ('OWN: the sites unchecked', 'if (!own_sites()) {', 'if (0) {'),
    ("OWN: the calls' targets unchecked", 'if (at8(HIDE_CALL) != 0xe8 || at32(HIDE_CALL + 1) != SHOT_HIDE - (HIDE_CALL + 5) || at8(SHOW_CALL) != 0xe8 ||\n      at32(SHOW_CALL + 1) != SHOT_SHOW - (SHOW_CALL + 5))\n    return 0;', ''),
    ('OWN: the last site unchecked', '{0x582468, 6, {0x81, 0xc6, 0xf4, 0x01, 0x00, 0x00}},              // DEF_SIZE\n', ''),
    ("OWN: the game's hide not made", '((ShotFn)SHOT_HIDE)(def, shot);', ''),
    ("OWN: the game's show not made", '((ShotFn)SHOT_SHOW)(def, shot);', ''),
    ('OWN: hidden before the game\'s hide', '  ((ShotFn)SHOT_HIDE)(def, shot);\n  g_hidden_n = 0;', '  g_hidden_n = 0;'),
    ('OWN: other shooters hidden', ' || *(void**)(q + 4) != g_owner', ''),
    ('OWN: the shot itself hidden', 'if (q == shot || ', 'if ('),
    ('OWN: unowned shots grouped', 'if (!g_owner || !defs) return;', 'if (!defs) return;'),
    ('OWN: weapons without FLYOUT_HEALTH walked', ' || !(*(const DWORD*)(d + 0x6c) & 8)', ''),
    ('OWN: empty definitions walked', '!*(const DWORD*)d || ', ''),
    ('OWN: the last definition missed', 'for (i = 0; i < count; i++) {\n    BYTE* d = defs + i * DEF_SIZE;', 'for (i = 0; i + 1 < count; i++) {\n    BYTE* d = defs + i * DEF_SIZE;'),
    ('OWN: the wrong size', '#define DEF_SIZE 0x1f4u', '#define DEF_SIZE 0x1f0u'),
    ('OWN: nodes already out put back', 'if (!(*flags & 0x10)) return 1;', ''),
    ('OWN: other bits cleared', '*flags &= ~0x10u;', '*flags = 0;'),
    ('OWN: not put back', 'if (g_hidden_n) own_walk(shot, own_put_back);', ''),
    ('OWN: ended shots put back', '  g_hidden_n = 0;\n  ((ShotFn)SHOT_SHOW)(def, shot);',
     '  while (g_hidden_n) {\n    BYTE* q = g_hidden[--g_hidden_n];\n    if (q) *(DWORD*)(*(BYTE**)(q + 0xc) + 0x24) |= 0x10u;\n  }\n  ((ShotFn)SHOT_SHOW)(def, shot);'),
    ('OWN: no going round', 'if (j >= g_hidden_n) j -= g_hidden_n;', 'if (j >= g_hidden_n) break;'),
    ('OWN: no walk limit', 'if (++walked > MAX_WALK) return;', '++walked;'),
    ('OWN: past its room', 'if (g_hidden_n == MAX_HIDDEN) return 0;', 'if (g_hidden_n == MAX_HIDDEN + 8) return 0;'),
    ('OWN: no null node check', ' || !*(BYTE**)(q + 0xc)) continue;', ') continue;'),
    ('OWN: twice taken', 'if (st->own) return "FLYOUT_IGNORE_OWN is there twice";', ''),
    ('OWN: a value taken', 'if (n != 1) return "wants FLYOUT_IGNORE_OWN alone";', ''),
    ('OWN: on without the line', 'if (!st->own) {', 'if (0) {'),
    ('OWN: on with a bad file', '  if ((why = refused(st, SET_OWN, &line))) {', '  if ((why = refused(st, SET_OWN, &line)) && 0) {'),
    ('OWN: the line lost', 'log_line("FLYOUT_IGNORE_OWN: a shooter\'s shots don\'t hit its own shootable shots", 0, NULL);', ''),
    ('OWN left out', '  apply_own(&st);\n', '\n'),
    ('SKINS left out', '    apply_skins(&st);\n', ''),
    ('SKINS: the sites unchecked', 'if (!skin_sites()) {', 'if (0) {'),
    ('SKINS: the last site unchecked', '    {0x49c3d2, 11, {0x8d, 0x8e, 0xd6, 0x0d, 0x00, 0x00, 0xe8, 0x63, 0x9c, 0x0d, 0x00}},  // lea ecx, [esi+0xdd6]; call\n', ''),
    ('SKINS: the names unchecked', 'if (found == 0) {', 'if (0) {'),
    ('SKINS: names 1..8 not the game\'s', 'i < 8 ? SKIN_FIRST_ID + i', 'i < 7 ? SKIN_FIRST_ID + i'),
    ('SKINS: the AI one short', 'value[0] = st->skins;', 'value[0] = st->skins - 1;'),
    ('SKINS: Instant Action past the last', 'value[1] = st->skins - 1;', 'value[1] = st->skins;'),
    ('SKINS: Instant Action\'s store left at 7', 'value[2] = st->skins - 1;', 'value[2] = 7;'),
    ('SKINS: the list left at 8', 'value[3] = st->skins;', 'value[3] = 8;'),
    ('SKINS: enemies left at 8', 'enemy[2] = (BYTE)(st->skins - 1);', 'enemy[2] = 7;'),
    ('SKINS: enemies not wrapped', 'enemy[8] = enemy[13] = (BYTE)st->skins;', 'enemy[8] = enemy[13] = 0x7f;'),
    ('SKINS: enemy bytes unchecked', '    {0x49df49, 10, {0x83, 0xe0, 0x07, 0x33, 0xc2, 0x2b, 0xc2, 0x89, 0x45, 0x9c}},', ''),
    ('SKINS: an enemy byte not written', 'for (; i < ENEMY_LEN; i++, n++)', 'for (; i < ENEMY_LEN - 1; i++, n++)'),
    ('SKINS: a name call missed', ', 0x49c3d8u};', '};'),
    ('SKINS: skin 9 not moved', '"cmpl $0xddf, %ecx\\n\\t"', '"cmpl $0xde0, %ecx\\n\\t"'),
    ('SKINS: the names one off', 'g_skin_shift = st->skin9 - (SKIN_FIRST_ID + 8);', 'g_skin_shift = st->skin9 - (SKIN_FIRST_ID + 7);'),
    ('SKINS: 27 taken', '#define MAX_SKINS 26u', '#define MAX_SKINS 27u'),
    ('SKINS: 8 taken', 'v < MIN_SKINS', 'v < 8'),
    ('SKINS: on with a bad file', '  if ((why = refused(st, SET_SKINS, &line))) {', '  if ((why = refused(st, SET_SKINS, &line)) && 0) {'),
    ('SKINS: on without the line', 'if (!st->skins) {', 'if (0) {'),
    ('SKINS: the id range unchecked', ' || id + (v - MIN_SKINS) > 0xffffu', ''),
    ('SKINS: four words taken', 'if (n < 2 || n > 3) return', 'if (n < 2) return'),
    ('SKINS: twice taken', 'if (st->skins) return "MORE_SKINS is there twice";', ''),
    ('SKINS: the line lost', 'log_line("MORE_SKINS: skins for the AI, Instant Action and the lobby:", st->skins, NULL);', ''),
    ('CRIT left out', '  apply_crit();\n', '\n'),
    ('CRIT: only with an exe it knows', '    apply_skins(&st);\n  } else {\n    log_line("no changes: not an exe it knows (each patch site differs from Mech3.exe 1.2\'s)", 0, NULL);\n  }\n  apply_crit();',
     '    apply_skins(&st);\n    apply_crit();\n  } else {\n    log_line("no changes: not an exe it knows (each patch site differs from Mech3.exe 1.2\'s)", 0, NULL);\n  }'),
    ('CRIT: the bytes unchecked', 'if (!crit_sites()) {', 'if (0) {'),
    ('CRIT: the last old byte unchecked', 'for (i = 0; i < CRIT_LEN; i++)\n    if (at8', 'for (i = 0; i + 1 < CRIT_LEN; i++)\n    if (at8'),
    ('CRIT: 1.0 unchecked', '    {0x5c8ff4, 4, {0x00, 0x00, 0x80, 0x3f}},', ''),
    ('CRIT: the image unchecked', 'if (!image_covers(CRIT_END)) return 0;', ''),
    ('CRIT: the destroyed test left out', '0x80, 0x3f, 0x74, 0x72, 0x8b', '0x80, 0x3f, 0x90, 0x90, 0x8b'),
    ('CRIT: a destroyed weapon taken', '0x80, 0x3f, 0x74, 0x72, 0x8b', '0x80, 0x3f, 0x74, 0x2e, 0x8b'),
    ('CRIT: no node taken as a match', '0x85, 0xc0, 0x74, 0x68, 0x39', '0x85, 0xc0, 0x74, 0x05, 0x39'),
    ('CRIT: any part taken', '0x39, 0x58, 0x28, 0x75, 0x63}', '0x39, 0x58, 0x28, 0x90, 0x90}'),
    ('CRIT: the last byte not written', 'for (; i < CRIT_LEN; i++, n++)', 'for (; i + 1 < CRIT_LEN; i++, n++)'),
    ('CRIT: the line lost', 'log_line("critical hits: a destroyed weapon is passed over before its part is read (the crash fix)", 0, NULL);', ''),
    ('BEAM left out', '  apply_beam();\n', '\n'),
    ('BEAM: the bytes unchecked', 'if (!beam_sites()) {', 'if (0) {'),
    ('BEAM: the image unchecked', 'if (!image_covers(BEAM_END)) return 0;', ''),
    ('BEAM: the image\'s size unchecked', ' && nt->OptionalHeader.SizeOfImage >= end - IMAGE;', ' && end;'),
    ('BEAM: the shot\'s old bytes unchecked', '!bytes_are(SHOT_SITE, SHOT_OLD, SHOT_LEN) || ', ''),
    ('BEAM: the last old byte unchecked', 'bytes_are(HEAT_SITE, HEAT_OLD, HEAT_LEN)', 'bytes_are(HEAT_SITE, HEAT_OLD, HEAT_LEN - 1)'),
    ('BEAM: 0.5 unchecked', '    {0x5c9028, 4, {0x00, 0x00, 0x00, 0x3f}},              // 0.5\n', ''),
    ('BEAM: no part still read', '0x0f, 0xe3, 0x10, 0x80', '0x0f, 0x90, 0x90, 0x80'),
    ('BEAM: every part dry', '0x49, 0x00,\n                                        0x74, 0x0a, 0xc7', '0x49, 0x00,\n                                        0xeb, 0x0a, 0xc7'),
    ('BEAM: every part under water', '0x79, 0x49, 0x00,\n                                        0x74, 0x0a,', '0x79, 0x49, 0x00,\n                                        0x90, 0x90,'),
    ('BEAM: no mech still called', '0xe3, 0x53, 0x8b, 0x11', '0x90, 0x90, 0x8b, 0x11'),
    ('BEAM: no mech pops the x87', '0xe3, 0x53, 0x8b, 0x11', '0xe3, 0x51, 0x8b, 0x11'),
    ('BEAM: the heat popped', '0xd8, 0x15, 0x28', '0xd8, 0x1d, 0x28'),
    ('BEAM: the shot\'s last byte not written', 'at[n] = SHOT_SITE + i, value[n] = SHOT_NEW[i], sizes[n++] = 1;', 'at[n] = SHOT_SITE + i, value[n] = 0, sizes[n++] = 1;'),
    ('BEAM: the last changed recharge bytes not written', 'for (i = 0; i < HEAT_LEN; i += 4, n++)', 'for (i = 0; i + 8 < HEAT_LEN; i += 4, n++)'),
    ('BEAM: the line lost', 'log_line("vehicles\' lasers: a vehicle\'s laser fires and recharges without a mech\'s part and heat (the crash fix)", 0, NULL);', ''),
    ('TAG left out', '  apply_pitch();\n', '\n'),
    ('TAG: the image unchecked', '!image_covers(PITCH_END) || ', ''),
    ('TAG: the old bytes unchecked', '!bytes_are(PITCH_SITE, PITCH_OLD, PITCH_LEN) ||\n', '\n'),
    ('TAG: the last old byte unchecked', 'PITCH_OLD, PITCH_LEN)', 'PITCH_OLD, PITCH_LEN - 1)'),
    ('TAG: the code after unchecked', '      !bytes_are(PITCH_SITE + PITCH_LEN, PITCH_NEXT, sizeof PITCH_NEXT)', '      0'),
    ('TAG: the last byte after unchecked', 'sizeof PITCH_NEXT)', 'sizeof PITCH_NEXT - 1)'),
    ('TAG: no voice still read', '0x56, 0x57, 0xe3, 0x15, 0x8b', '0x56, 0x57, 0x90, 0x90, 0x8b'),
    ('TAG: no voice gives 0', '0x56, 0x57, 0xe3, 0x15, 0x8b', '0x56, 0x57, 0xe3, 0x18, 0x8b'),
    ('TAG: a group\'s voice set', '0x75, 0x0e, 0x90', '0x90, 0x90, 0x90'),
    ('TAG: every voice left', '0x75, 0x0e, 0x90', '0xeb, 0x0e, 0x90'),
    ('TAG: esi and edi swapped', '{0x56, 0x57, 0xe3', '{0x57, 0x56, 0xe3'),
    ('TAG: the last byte not written', 'value[n] = PITCH_NEW[i], sizes[n++] = 1;', 'value[n] = PITCH_OLD[i], sizes[n++] = 1;'),
    ('TAG: the line lost', 'log_line("designator beams: a TAG-type beam whose sound can\'t play fires without it (the crash fix)", 0, NULL);', ''),
    ('VOICE left out', '  apply_voice();\n', '\n'),
    ('VOICE: the image unchecked', '!image_covers(TARGET_END) || ', ''),
    ('VOICE: the function unchecked', ' || !bytes_are(TARGET_FN, TARGET_OLD, TARGET_FN_LEN)', ''),
    ('VOICE: its last byte unchecked', 'TARGET_OLD, TARGET_FN_LEN)', 'TARGET_OLD, TARGET_FN_LEN - 1)'),
    ('VOICE: the functions it calls unchecked', 'i < TARGET_SITE_COUNT', 'i < 0'),
    ('VOICE: their last bytes unchecked', 'TARGET_SITES[i].bytes, TARGET_SITES[i].n)', 'TARGET_SITES[i].bytes, TARGET_SITES[i].n - 1)'),
    ("VOICE: the game's function not run", '"call *%eax\\n\\t"\n      "testl', '"popl %eax\\n\\t"\n      "testl'),
    ("VOICE: the call's argument lost", '"pushl 4(%esp)\\n\\t"\n      "movl $0x441780', '"pushl $0\\n\\t"\n      "movl $0x441780'),
    ('VOICE: the argument left on the stack', '"1:\\n\\t"\n      "ret $4");\n}\n\nstatic int target_sites', '"1:\\n\\t"\n      "ret");\n}\n\nstatic int target_sites'),
    ('VOICE: another word for the contact', '"pushl 0x18(%esp)', '"pushl 0x14(%esp)'),
    ('VOICE: no contact read', 'if (!contact || !(entity', 'if (!(entity'),
    ('VOICE: no entity read', 'if (!contact || !(entity = ((GetFn)CONTACT_ENTITY)(contact))) return;', 'if (!contact) return;\n  entity = ((GetFn)CONTACT_ENTITY)(contact);'),
    ('VOICE: no node read', '  if (!name) return;\n', ''),
    ('VOICE: a long name runs on', 'n < NODE_NAME - 1 && name[n]', 'name[n]'),
    ('VOICE: a name cut short', 'n < NODE_NAME - 1 && name[n]', 'n < NODE_NAME - 2 && name[n]'),
    ("VOICE: a vehicle's whole name", 'target_sound("vehicle_", name, type, 0)', 'target_sound("vehicle_", name, n, 0)'),
    ("VOICE: a vehicle by its type's start", 'target_sound("vehicle_", name, type, 0)', 'target_sound("vehicle_", name, type, 1)'),
    ("VOICE: a turret by its whole name alone", 'target_sound("turret_", name, n, 1)', 'target_sound("turret_", name, n, 0)'),
    ("VOICE: an object by its whole name alone", 'target_sound("object_", name, n, 1)', 'target_sound("object_", name, n, 0)'),
    ('VOICE: an empty name looked up', 'for (; n && !sound; n = shorter ? n - 1 : 0) {', 'for (i = 1; i && !sound; i = shorter && n, n = i ? n - 1 : 0) {'),
    ('VOICE: the shortest start first', '  for (; n && !sound; n = shorter ? n - 1 : 0) {\n    text[at + n] = 0;', '  for (i = 1; i <= n && !sound; i++) {\n    text[at + (shorter ? i : n)] = 0;'),
    ('VOICE: no turret', 'if (entity_as(entity, 0x48))', 'if (0)'),
    ('VOICE: no vehicle', '(thing = entity_as(entity, 0x40)) != NULL', '(thing = NULL) != NULL'),
    ('VOICE: no object', '(thing = entity_as(entity, 0x60)) != NULL', '(thing = NULL) != NULL'),
    ("VOICE: a vehicle's base taken for one", 'entity_as(thing, 0xec) ?', '1 ?'),
    ('VOICE: a marker taken for an object', 'entity_as(thing, 0xdc) ?', '1 ?'),
    ('VOICE: another volume', '(sound, NULL, 1.0f, 0, -1.0f)', '(sound, NULL, 0.5f, 0, -1.0f)'),
    ('VOICE: the last number lost', '(sound, NULL, 1.0f, 0, -1.0f)', '(sound, NULL, 1.0f, 0, 0.0f)'),
    ('VOICE: a place', '(sound, NULL, 1.0f, 0, -1.0f)', '(sound, entity, 1.0f, 0, -1.0f)'),
    ('SLOTS: a second line taken', 'if (st->slots) return "SKIN_SLOTS is there twice";', ''),
    ('SLOTS: 0 slots taken', '!number(words[2], 0, &v) || !v || v > MAX_SKIN_SLOTS', '!number(words[2], 0, &v) || v > MAX_SKIN_SLOTS'),
    ('SLOTS: 18 slots taken', '|| !v || v > MAX_SKIN_SLOTS', '|| !v'),
    ('SLOTS: a long name taken', 'if (str_len(words[1]) > MAX_SKIN_KEY)', 'if (str_len(words[1]) > MAX_SKIN_KEY + 1)'),
    ('SLOTS: a fourth word taken', 'if (n != 3) return "wants SKIN_SLOTS', 'if (n < 3) return "wants SKIN_SLOTS'),
    ('SLOTS: on without the line', 'if (!st->slots) {', 'if (0) {'),
    ('SLOTS: a bad line not said', 'if ((why = refused(st, SET_SLOTS, &line))) {', 'if (0) {'),
    ('SLOTS: the sites unchecked', 'if (!slot_sites()) {', 'if (0) {'),
    ('SLOTS: a call\'s target unchecked', '|| SLOT_CALLS[i] + 5 + at32(SLOT_CALLS[i] + 1) != SLOTS_LEFT', ''),
    ('SLOTS: the call of ACCEPT unchecked', '{0x44d3a1, 12, {0xe8, 0x2a, 0x81, 0xfd, 0xff, ', '{0x44d3a6, 7, {'),
    ('SLOTS: the last site unchecked', 'i < SLOT_SITE_COUNT; i++', 'i + 1 < SLOT_SITE_COUNT; i++'),
    ('SLOTS: a call missed', ', 0x4571adu};', '};'),
    ('SLOTS: the line lost', 'log_line("SKIN_SLOTS: free slots a mech in this skin loses in the mech lab:", st->slots, st->skin_key);', ''),
    ('VOICE: the line lost', 'log_line("target voices: vehicle_, turret_ and object_ sounds in sounds.zrd are played", 0, NULL);', ''),
    ('CAMPAIGN left out', '  apply_campaign();\n', '\n'),
    ('CAMPAIGN: the image unchecked', '!image_covers(CAMPAIGN_END) || ', ''),
    ('CAMPAIGN: the code unchecked', ' || !bytes_are(CAMPAIGN_CODE, CAMPAIGN_OLD, CAMPAIGN_LEN)', ''),
    ('CAMPAIGN: its last byte unchecked', 'CAMPAIGN_OLD, CAMPAIGN_LEN)', 'CAMPAIGN_OLD, CAMPAIGN_LEN - 1)'),
    ('CAMPAIGN: the functions it calls unchecked', 'i < CAMPAIGN_SITE_COUNT', 'i < 0'),
    ('CAMPAIGN: their last bytes unchecked', 'CAMPAIGN_SITES[i].bytes, CAMPAIGN_SITES[i].n)', 'CAMPAIGN_SITES[i].bytes, CAMPAIGN_SITES[i].n - 1)'),
    ('CAMPAIGN: the line lost', 'log_line("new campaigns: the first mech\'s file is read before its loadout\'s name is asked for (the crash fix)", 0, NULL);', ''),
    ('LOADOUT left out', '  apply_loadout();\n', '\n'),
    ('LOADOUT: the image unchecked', '!image_covers(LOADOUT_END) || ', ''),
    ('LOADOUT: the code unchecked', ' || !bytes_are(LOADOUT_CODE, LOADOUT_OLD, LOADOUT_LEN)', ''),
    ('LOADOUT: its last byte unchecked', 'LOADOUT_OLD, LOADOUT_LEN)', 'LOADOUT_OLD, LOADOUT_LEN - 1)'),
    ('LOADOUT: the function it calls unchecked', 'i < LOADOUT_SITE_COUNT', 'i < 0'),
    ('LOADOUT: its last bytes unchecked', 'LOADOUT_SITES[i].bytes, LOADOUT_SITES[i].n)', 'LOADOUT_SITES[i].bytes, LOADOUT_SITES[i].n - 1)'),
    ('LOADOUT: the sixth byte left', 'value, size, 3)', 'value, size, 2)'),
    ('LOADOUT: the line lost', 'log_line("loadout weapons: a line\'s own tech (\\"tech\\" \\"clan\\" or \\"sphere\\") is read", 0, NULL);', ''),
]


def breaks(folder, base_bytes, word=None):
    source = (HERE / 'proxy' / 'iforce2_proxy.c').read_text()
    missed = []
    chosen = [b for b in BREAKS if word is None or any(w in b[0] for w in word.split(','))]
    for what, old, new in chosen:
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
    return len(chosen) - len(missed), missed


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
        word = sys.argv[sys.argv.index('--breaks') + 1] if '--breaks' in sys.argv else None
        n, missed = breaks(folder, base_bytes, word)
        print(f'breaks: {n} caught' + (f', missed {missed}' if missed else ''))
        failures += missed
    print('FAILED' if failures else 'all good')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
