#!/usr/bin/env python3
"""Checks a mech's definition, dfn_<mech>.zrd.json (mech3ax's unzbd output of reader.zbd), its models, sounds.zrd, and
a mission's targets.zrd, aiv.zrd (with its reg_*.zrd regions) and the world's anim names (anim.zbd's metadata.json),
detail.zrd and interp.zbd's scripts (unzbd's interp.json), as the game reads them, and says what is wrong, where, and
what it means in the game. Given Mech3Msg.dll, it also checks every message name (MSG_...) in the reader files against
the DLL's names.

    check_mech.py dfn_madcat.zrd.json [more files] [--rows weapon-rows.txt] [--msg-dll Mech3Msg.dll] [--json]

web/mech-check.js is the same check for the browser; test_mech_check.py holds the two to the same output, and each
rule's report line carries a `rule:` tag both sides share. The readers it follows are mech3/mech_reader.cpp (read_dfn,
0x46ba40), player_view.cpp (the cameras) and mech_data.cpp (the canned effects and gaits); docs/mechdef-*.md; for the
missions zrdraiv.cpp (targets and vehicles), options.cpp (detail.zrd) and zinterp_parse.cpp (the scripts); for
the message names zutl_msgdll.cpp (ZLocGetID's table) and zutl::localize. Standard library only.
"""
import argparse
import json
import math
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from check_weapons import JsonError, Node, check_rows, describe, game_find, is_decimal, parse_json, plural  # noqa: E402
import patch_weapons as pw  # noqa: E402


def load_fields():
    """The field table shared with the page: the JSON between /*FIELDS*/ and /*END*/ in web/mech-check.js."""
    js = (HERE / 'web' / 'mech-check.js').read_text()
    return json.loads(js[js.index('/*FIELDS*/') + len('/*FIELDS*/'):js.index('/*END*/')])


FIELDS = load_fields()
TABLES = FIELDS['contexts']
CLAN, SPHERE, ANY_TECH = 1, 2, 3  # mech_names.h
MAX_WEAPONS = 16  # read_weapons
TEXT_NUMBER = re.compile(r'\s*[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?')  # what strtof takes
RECORD_NAMES = {'view': 'views', 'canned': 'canned', 'gait': 'gaits'}  # records the game looks up by name
NAME_WHAT = {'part': 'a part name', 'node': 'a node name', 'anim': 'an animation name', 'word': 'a word',
             'wep': 'a weapon name', 'fp': 'a firepoint name', 'eqp': 'an equipment name', 'valve': 'a valve name',
             'mech': 'a mech name', 'msg': 'a message name'}


def problem(out, code, file, line, where, text, severity='error'):
    out.append({'code': code, 'severity': severity, 'file': file, 'line': line, 'where': where, 'text': text})


def pairs_of(block, start=0):
    """Each string followed by a list, as the game's find sees a field; loose items in between are skipped."""
    v, i, out = block.value, start, []
    while i < len(v) - 1:
        if v[i].kind == 'str' and v[i + 1].kind == 'list':
            out.append((v[i], v[i + 1]))
            i += 2
        else:
            i += 1
    return out


def ftol(x):
    """The CRT's float to int: toward zero, and 0x80000000 for what doesn't fit."""
    return int(x) if math.isfinite(x) and -2147483648.0 < x < 2147483648.0 else -2147483648


def int_value(node):
    return int(node.value) if node is not None and node.kind == 'num' and not is_decimal(node) else None


def form_problem(kind, node):
    """What goes wrong when `node` sits where the reader takes `kind`, or None."""
    if kind in ('region', 'valve'):  # an order's names, or 0: Aiv.vlist checks them
        return None
    if kind == 'd':
        if node.kind != 'num':
            return f'{describe(node)} is where a number goes, so the game reads nonsense here.'
        if not is_decimal(node) and int(node.value) != 0:
            gets = 'almost 0' if int(node.value) > 0 else 'not a number at all'
            return (f'{node.value} is a whole number where the game reads a decimal, so it reads it as {gets}. '
                    f'Write {node.value}.0.')
    elif kind == 'w':
        if node.kind != 'num':
            return f'{describe(node)} is where a whole number goes, so the game reads nonsense here.'
        if is_decimal(node) and float(node.value) != 0:
            return f'{node.value} is a decimal where the game reads a whole number, so it reads a huge wrong number.'
    elif kind == 'i':
        if is_decimal(node):
            return f'{node.value} is a decimal where the game takes a whole number, so it ignores it.'
        if node.kind != 'num':
            return f'{describe(node)} is where a whole number goes, so the game ignores it.'
    elif kind in ('f', 'c'):
        if node.kind != 'num':
            return f'{describe(node)} is where a number goes, so the game ignores it.'
    elif kind == 'z':
        if node.kind != 'num':
            return (f'{describe(node)} is where a switch goes (0 off, any other number on), so the original reads it '
                    'as on and this rebuild as off. Write 0 or 1.')
    elif kind == 'n':
        if node.kind != 'num':
            return f'{describe(node)} is where a number goes, so the game reads nonsense here.'
    elif kind == 'b':
        if node.kind == 'str' and node.value.lower() in ('true', 'on', 'false', 'off'):
            return None
        if is_decimal(node):
            return f'{node.value} is a decimal where a switch goes (0 or 1), so the game ignores it.'
        if node.kind != 'num':
            return f'{describe(node)} is where a switch goes (0 or 1, true or false), so the game ignores it.'
    elif node.kind != 'str':
        return f'{describe(node)} is where {NAME_WHAT[kind]} goes, so the game ignores it.'
    return None


class Check:
    """One file's report: what it says and where, and the value rules both files share."""

    def __init__(self, file, name, out):
        self.file, self.name, self.out = file, name, out

    def say(self, code, line, where, text, severity='error'):
        problem(self.out, code, self.file, line, where, text, severity)

    def values(self, where, key, spec, values):
        """One field's values against its spec; the values the game reads, or None."""
        items = values.value
        kinds = spec['v']
        need = spec.get('min', len(kinds))
        lead = f'{where}: {key}'
        if len(items) < need:
            self.say('F2', values.line, where,  # rule:F2
                     f'{lead} needs {need} {plural(need, "value", "values")} and has {len(items)}, so the game '
                     + ('reads past the end of the list: nonsense.' if kinds[0] == 'w' or spec.get('past') else
                        'ignores it.'))
            return None
        for kind, node in zip(kinds, items):
            text = form_problem(kind, node)
            number = TEXT_NUMBER.match(node.value) if node.kind == 'str' else None
            if text and spec.get('text_read') and number:
                self.say('M14', node.line, where,  # rule:M14
                         f'{lead}: "{node.value}" is text where a number goes, so the original game ignores it; this '
                         f'rebuild reads the {number.group(0).strip()} at its start. Write it as a number.',
                         severity='note')
            elif text:
                self.say('F1', node.line, where, f'{lead}: {text}')  # rule:F1
            elif kind == 'part' and node.value not in FIELDS['parts']:
                self.say('M7', node.line, where,  # rule:M7
                         f'{lead}: "{node.value}" isn\'t a part the game knows ({", ".join(FIELDS["parts"])}), so '
                         'it counts as on no part. Names must match exactly, capitals too.', severity='warning')
            elif kind == 'word' and node.value.lower() != 'endosteel':
                self.say('M9', node.line, where,  # rule:M9
                         f'{lead}: only "endosteel" (any capitals) means an endo steel structure, so the game '
                         f'reads "{node.value}" as a standard one.', severity='warning')
        return items


class Mech(Check):
    """One mech definition's check: its name, tech, firepoints and the known weapon names."""

    def __init__(self, file, name, out, weapons):
        super().__init__(file, name, out)
        self.weapons = weapons
        tech = FIELDS['mechs'].get(name)
        self.tech = CLAN if tech == 'clan' else SPHERE if tech == 'sphere' else None
        self.firepoints = set()
        self.fp_lines = {}  # each firepoint name's first line, for the model check
        self.fp_parts = {}  # each firepoint's part as the game reads it (get_string), and its line

    def block(self, ctx, where, block, lead=()):
        """Every field of one block: whether the game reads it, which copy it finds, its values and names."""
        table = TABLES[ctx]
        for kind, node in zip(lead, block.value):
            text = form_problem(kind, node)
            if text:
                self.say('F1', node.line, where, f'{where}: {text}')  # rule:F1
        pairs = pairs_of(block, len(lead))
        seen = {}
        for key, values in pairs:
            name = key.value
            spec = table.get(name)
            if spec is None:
                self.say('F3', key.line, where,  # rule:F3
                         f'{where}: the game never reads a field called {name} here, so it does nothing. Check the '
                         'spelling (capitals count) and that it sits in the right block.', severity='note')
                continue
            if name in seen and 'unread' not in spec:
                self.say('F7', key.line, where,  # rule:F7
                         f'{where} has {name} twice (lines {seen[name]} and {key.line}). The game reads the first.',
                         severity='warning')
                continue
            seen[name] = key.line
            if 'unread' in spec:
                if not spec['unread'].startswith('stock'):
                    self.say('F3', key.line, where,  # rule:F3
                             f'{where}: the game never reads {name} ({spec["unread"]}).', severity='note')
                continue
            if 'patch' in spec:
                continue  # weapon_tech's
            found = game_find(block, name)
            if found[0] is not key:
                self.say('F4', key.line, where,  # rule:F4
                         f'{where}: the game doesn\'t read this {name}. It looks through the file in order and '
                         f'finds the "{name}" at line {found[0].line} first, inside an earlier block. Move this '
                         f'{name} above that block.')
                continue
            if 'beside' in spec:
                continue  # read_weapons' own
            if 'block' in spec:
                if spec['block'] == 'ammo':
                    continue  # read_weapons' own
                self.block(spec['block'], f'{where}: {name}', values)
            elif 'records' in spec:
                self.records(spec['records'], f'{where}: {name}', values)
            elif 'entries' in spec:
                continue  # the loadout's own
            elif name == 'version':
                continue  # the head's own
            else:
                self.values(where, name, spec, values)
        here = {k.value for k, _ in pairs}
        for name, spec in table.items():
            if name in here or name.startswith('_') or 'unread' in spec or 'beside' in spec or \
                    'patch' in spec:
                continue
            found = game_find(block, name)
            if not found:
                continue
            outer = next((k for k, v in pairs if (game_find(v, name) or (None,))[0] is found[0]), None)
            if outer is None:
                self.say('F6', found[0].line, where,  # rule:F6
                         f'{where}: "{name}" (line {found[0].line}) sits loose, not as a field, and the game reads '
                         f'the item after it as {name}.', severity='warning')
            else:
                self.say('F5', found[0].line, where,  # rule:F5
                         f'{where} has no {name} of its own, so the game takes the {name} inside {outer.value} (line '
                         f'{found[0].line}) as its own. Give it its own {name}, above {outer.value}.',
                         severity='warning')

    def records(self, ctx, where, block):
        """A block of NAME ( ... ) records."""
        items = block.value
        if any(items[i].kind != 'str' or items[i + 1].kind != 'list' for i in range(0, len(items) - 1, 2)) or \
                len(items) % 2:
            self.say('F8', block.line, where,  # rule:F8
                     f'{where} is read as pairs: a name, then its ( ) block. This one isn\'t, so the game reads '
                     'nonsense from it.')
            if ctx == 'firepoint':  # the names it does read, so the weapons aren't reported too
                for x in items[::2]:
                    if x.kind == 'str':
                        self.firepoints.add(x.value)
                        self.fp_lines.setdefault(x.value, x.line)
            return
        if ctx not in TABLES:
            return  # skins: not checked yet
        known = FIELDS['names'].get(RECORD_NAMES.get(ctx))
        for key, body in zip(items[::2], items[1::2]):
            if known is not None:
                if key.value not in known:
                    self.say('F3', key.line, where,  # rule:F3
                             f'{where}: the game never looks up a block called {key.value} here, so it does '
                             f'nothing. The names it reads are {", ".join(known)}.', severity='note')
                    continue
                found = game_find(block, key.value)
                if found[0] is not key:
                    self.say('F4', key.line, where,  # rule:F4
                             f'{where}: the game doesn\'t read this {key.value}. It finds the "{key.value}" at line '
                             f'{found[0].line} first.')
                    continue
            if ctx == 'firepoint':
                self.firepoints.add(key.value)
                self.fp_lines.setdefault(key.value, key.line)
                found = game_find(body, 'part') if body.kind == 'list' else None
                v = found[1] if found else None
                if v is not None and v.kind == 'list' and v.value and v.value[0].kind == 'str':
                    self.fp_parts.setdefault(key.value, (v.value[0].value, v.value[0].line))
            if ctx == 'config':
                self.loadout(f'{self.name}: {key.value}', body)
            else:
                self.block(ctx, f'{where} {key.value}', body, TABLES[ctx].get('_lead', ()))

    def loadout(self, where, body):
        """One loadout: its fields, equipment, armor and weapons (read_configurations)."""
        self.block('config', where, body)
        found = game_find(body, 'equipment')
        if found and found[1] is not None and found[1].kind == 'list' and found[0] in body.value:
            self.equipment(where, found[1])
        found = game_find(body, 'armor')
        if not found or found[1] is None or found[1].kind != 'list':
            self.say('M3', body.line, where,  # rule:M3
                     f'{where} has no armor block, so the game gives it no armor at all.', severity='warning')
        elif found[0] in body.value:
            self.armor(where, found[1])
        found = game_find(body, 'weapons')
        if found and found[1] is not None and found[1].kind == 'list' and found[0] in body.value:
            self.weapon_list(where, found[1])

    def equipment(self, where, eq):
        tech_line = None
        for e in eq.value:
            if e.kind == 'str':
                name, part, tech = e, None, None
            elif e.kind == 'list' and len(e.value) >= 2 and all(x.kind == 'str' for x in e.value[:2]):
                name, part = e.value[0], e.value[1]
                tech = e.value[2] if len(e.value) > 2 else None
            else:
                self.say('M10', e.line, where,  # rule:M10
                         f'{where}: each equipment entry is a name, or a list of a name and a part such as '
                         '["sink", "torso"]. The game reads this one as a name anyway, which can crash it.')
                continue
            if name.value not in FIELDS['equipment']:
                self.say('M8', name.line, where,  # rule:M8
                         f'{where}: "{name.value}" isn\'t equipment the game knows ({", ".join(FIELDS["equipment"])}), '
                         'so it leaves it out. Names must match exactly, capitals too.', severity='warning')
            if part is not None and (part.value not in FIELDS['parts']):
                self.say('M7', part.line, where,  # rule:M7
                         f'{where}: "{part.value}" isn\'t a part the game knows ({", ".join(FIELDS["parts"])}), so '
                         f'the {name.value} is on no part. Names must match exactly, capitals too.',
                         severity='warning')
            if tech is not None:
                if tech.kind != 'str' or tech.value not in ('clan', 'sphere'):
                    self.say('M13', tech.line, where,  # rule:M13
                             f'{where}: the tech of an equipment entry is "clan" or "sphere"; the game reads '
                             f'{describe(tech)} as either.', severity='note')
                tech_line = tech.line
            elif tech_line is not None:
                self.say('M13', e.line, where,  # rule:M13
                         f'{where}: this entry has no tech of its own, so the game gives it the tech written at '
                         f'line {tech_line}, not the mech\'s.', severity='note')

    def armor(self, where, a):
        """read_armor: the points written against what the tonnage gives (0x424760)."""
        def get(key):
            found = game_find(a, key)
            return found[1].value if found and found[1] is not None and found[1].kind == 'list' else []

        def num(key, whole):
            v = get(key)
            if not v or v[0].kind != 'num' or (whole and is_decimal(v[0])):
                return 0
            return float(v[0].value) if is_decimal(v[0]) else int(v[0].value)

        def pair(key):  # get_ivec2: a decimal goes through ftol
            v = get(key)
            if len(v) < 2:
                return [0, 0]
            return [ftol(float(x.value)) if x.kind == 'num' else 0 for x in v[:2]]

        ff_v = get('ferro-fibrous')
        ff = bool(ff_v) and ((ff_v[0].kind == 'num' and not is_decimal(ff_v[0]) and int(ff_v[0].value) != 0) or
                             (ff_v[0].kind == 'str' and ff_v[0].value.lower() in ('true', 'on')))
        mass = float(num('mass', False))
        legs, arms, head = num('legs', True), num('arms', True), num('head', True)
        torso, lr = pair('torso'), pair('torsolr')
        assigned = 2 * legs + 2 * arms + head + torso[0] + torso[1] + 2 * lr[0] + 2 * lr[1]
        halves = max(ftol(math.floor(2.0 * mass + 0.5)), 0)  # add_equipment's count, half tons
        tons = halves * 0.5
        k = 16.000099182128906

        def points(tech):
            return math.floor((k * (1.2000000476837158 if tech == CLAN else 1.12) if ff else k) * tons)

        techs = [self.tech] if self.tech is not None else [CLAN, SPHERE]
        computed = [points(t) for t in techs]
        if mass > 0 and assigned in computed:
            return
        kind = 'ferro-fibrous' if ff else 'standard'
        makes = ' or '.join(str(c) for c in sorted(set(computed)))
        shown = str(halves // 2) + ('.5' if halves % 2 else '')
        self.say('M3', a.line, where,  # rule:M3
                 f'{where}: the armor adds up to {assigned} points, and {shown} {"ton" if halves == 2 else "tons"} '
                 f'of {kind} armor makes {makes}. The game only logs an armor allocation error and uses the points '
                 'as written.', severity='note')

    def weapon_list(self, where, w):
        entries = w.value
        if len(entries) > MAX_WEAPONS:
            self.say('M4', w.line, where,  # rule:M4
                     f'{where} has {len(entries)} weapons and the game takes the first {MAX_WEAPONS}.',
                     severity='warning')
        for e in entries[:MAX_WEAPONS]:
            if e.kind != 'list' or len(e.value) < 2 or any(x.kind != 'str' for x in e.value[:2]):
                self.say('M10', e.line, where,  # rule:M10
                         f'{where}: each weapon is a list that starts with its name and its firepoint, such as '
                         '["AC20", "firepoint03", "group", [1]]. The game reads this one anyway, which can crash it.')
                continue
            name, fp = e.value[0], e.value[1]
            if name.value.lower() not in self.weapons:
                self.say('M5', name.line, where,  # rule:M5
                         f'{where}: "{name.value}" isn\'t a weapon the game knows, so it leaves it out. Weapon names '
                         'are the game\'s and your weapon-rows.txt\'s (capitals don\'t count).')
                continue
            if fp.value not in self.firepoints:
                self.say('M6', fp.line, where,  # rule:M6
                         f'{where}: {name.value}\'s firepoint {fp.value} isn\'t in the firepoints block, so the game '
                         'makes one with no part.', severity='warning')
            self.block('weapon', f'{where}: {name.value}', e, TABLES['weapon']['_lead'])
            group = game_find(e, 'group')
            g = int_value(group[1].value[0]) if group and group[1] is not None and group[1].kind == 'list' and \
                group[1].value else None
            if g is not None and not 1 <= g <= 5:
                self.say('M12', group[1].line, where,  # rule:M12
                         f'{where}: {name.value} is in group {g}, and the groups are 1 to 5, so the game puts it in '
                         f'{1 if g < 1 else 5}.', severity='warning')
            self.weapon_tech(f'{where}: {name.value}', name.value.lower(), e)
            ammo = game_find(e, 'ammo')
            if not ammo or ammo[1] is None or ammo[1].kind != 'list':
                continue
            if not ammo[1].value:
                self.say('F2', ammo[1].line, where,  # rule:F2
                         f'{where}: {name.value}\'s ammo needs its number of rounds first, and is empty, so the game '
                         'reads past the end of the list: nonsense.')
                continue
            self.block('ammo', f'{where}: {name.value} ammo', ammo[1], TABLES['ammo']['_lead'])
            inside, beside = game_find(ammo[1], 'extra'), game_find(e, 'extra')
            if not inside and beside:
                self.say('M11', beside[0].line, where,  # rule:M11
                         f'{where}: {name.value}\'s extra is beside its ammo, not inside it, so the original game '
                         'loads none of it; this rebuild does. Move it inside ammo ( ).', severity='note')

    def weapon_tech(self, where, name, e):
        """The "tech" the weapon patch's stand-in reads (line_tech in proxy/iforce2_proxy.c): the line's own, the first."""
        i = next((i for i, x in enumerate(e.value) if i >= 2 and x.kind == 'str' and x.value == 'tech'), None)
        if i is None:
            return
        v = e.value[i + 1] if i + 1 < len(e.value) else None
        if v is not None and v.kind == 'list':
            v = v.value[0] if v.value else None
        if v is None or v.kind != 'str' or v.value not in ('clan', 'sphere'):
            self.say('M15', (v or e.value[i]).line, where,  # rule:M15
                     f'{where}: tech is "clan" or "sphere", such as "tech", ["clan"] (small letters). Anything else gives '
                     'the weapon the mech\'s own tech.', severity='warning')
            return
        bit = CLAN if v.value == 'clan' else SPHERE
        if not self.weapons[name] & bit:
            self.say('M16', v.line, where,  # rule:M16
                     f'{where} isn\'t made in {"Clan" if bit == CLAN else "Inner Sphere"} tech, so it gets the mech\'s own '
                     'tech.', severity='warning')
            return
        self.say('M17', v.line, where,  # rule:M17
                 f'{where}: only a game with the weapon patch (1.10.0 or later) reads tech. Without it the weapon gets '
                 'the mech\'s own tech.', severity='note')

    def check(self, root):
        if root.kind != 'list' or not root.value or root.value[0].kind != 'list':
            self.say('M0', root.line, self.name,  # rule:M0
                     'A mech definition is one list holding the mech\'s fields. This file isn\'t, so the game reads '
                     'nothing from it.')
            return
        top = root.value[0]
        version = game_find(root, 'version')
        v = int_value(version[1].value[0]) if version and version[1] is not None and version[1].kind == 'list' and \
            version[1].value else None
        if v != TABLES['top']['version']['is']:
            self.say('M1', version[0].line if version else top.line, self.name,  # rule:M1
                     f'version must be {TABLES["top"]["version"]["is"]}, and '
                     + (f'this file\'s is {describe(version[1].value[0])}' if v is None and version and
                        version[1] is not None and version[1].kind == 'list' and version[1].value else
                        f'this file\'s is {v}' if v is not None else 'this file has none')
                     + ': the game refuses the mech (the original crashes when it frees it, on quitting at the '
                     'latest).')
            return
        self.block('top', self.name, top)
        configs = game_find(root, 'configurations')
        if not configs or configs[1] is None or configs[1].kind != 'list':
            self.say('M2', top.line, self.name,  # rule:M2
                     'The file has no configurations block, so the mech has no loadouts (the original crashes '
                     'when it frees the mech, on quitting at the latest).')

SOUND_FLAGS = ('3D', 'LOOPED', 'FREQUENCY', 'HARDWARE', 'PURGEABLE', 'VOICE')  # read_syntax2's has()
SOUND_FORMATS = ('HIGH', 'MEDIUM', 'MED', 'LOW')  # MED: the original's spelling (read_format)
GROUP_VALUES = ('DELAY_REPEAT', 'DELAY_TERMINATION', 'DYNAMIC_WEIGHTS', 'REPEAT')  # read_group, a number after each
ENTRY_VALUES = ('DELAY_PLAY', 'PLAY_COUNT', 'WEIGHT')  # read_entry


class Sounds(Check):
    """sounds.zrd as read_syntax2 (0x570af0), read_groups (0x573420) and the sounds' EXTRA reader read it."""

    def __init__(self, file, out):
        super().__init__(file, 'sounds', out)
        self.names = set()
        self.summary = {'sets': 0, 'sounds': 0, 'groups': 0}

    def check(self, root):
        if root.kind != 'list' or not root.value or root.value[0].kind != 'list':
            self.say('A0', root.line, None,  # rule:A0
                     'sounds.zrd is one list holding its fields. This file isn\'t, so the game reads nothing from it.')
            return
        top = root.value[0]
        syntax = game_find(root, 'SYNTAX')
        v = int_value(syntax[1].value[0]) if syntax and syntax[1] is not None and syntax[1].kind == 'list' and \
            syntax[1].value else None
        if v != 2:
            self.say('A1', syntax[0].line if syntax else top.line, None,  # rule:A1
                     ('SYNTAX isn\'t 2' if syntax else 'There is no SYNTAX') + ', so the game reads the file the '
                     'older way (sounds.md): no keywords, sub-sets or groups\' load callback, and every sound as name, '
                     'file, volume and TRUE words. Write SYNTAX (2).', severity='warning')
            return
        for key in ('HIGH_DEFAULT', 'MEDIUM_DEFAULT', 'LOW_DEFAULT'):
            found = game_find(root, key)
            if found and found[1] is not None and found[1].kind == 'list':
                self.values(key, 'rate, bits and channels', {'v': ['w', 'w', 'w']}, found[1])
        found = game_find(root, 'SPEED_OF_SOUND')
        if found and found[1] is not None and found[1].kind == 'list':
            self.values('SPEED_OF_SOUND', 'its value', {'v': ['f']}, found[1])
        playback = game_find(root, 'PLAYBACK_FORMAT')
        if playback and playback[1] is not None and playback[1].kind == 'list':
            for key in ('HIGH', 'MEDIUM', 'LOW'):
                found = game_find(playback[1], key)
                if found and found[1] is not None and found[1].kind == 'list':
                    self.values(f'PLAYBACK_FORMAT {key}', 'rate, bits and channels', {'v': ['w', 'w', 'w']},
                                found[1])
        sets = game_find(root, 'SETS')
        if not sets or sets[1] is None or sets[1].kind != 'list':
            self.say('A2', top.line, None,  # rule:A2
                     'There is no SETS block, so the game has no sounds at all.', severity='warning')
        else:
            self.sets(sets[1])
        groups = game_find(root, 'SOUND_GROUPS')
        if groups and groups[1] is not None and groups[1].kind == 'list':
            self.groups(groups[1])

    def sets(self, block):
        items = block.value
        if len(items) % 2 or any(items[i].kind != 'str' or items[i + 1].kind != 'list'
                                 for i in range(0, len(items) - 1, 2)):
            self.say('A2', block.line, None,  # rule:A2
                     'SETS is read as pairs: a set\'s name, then its ( ) list of sounds. This one isn\'t, so the game '
                     'reads nonsense from it.')
            return
        defined = set()
        for name, body in zip(items[::2], items[1::2]):
            where = f'set {name.value}'
            self.summary['sets'] += 1
            sub = game_find(body, 'SUB_SET')
            if sub and sub[0] in body.value:
                if sub[1] is None or sub[1].kind != 'list' or any(x.kind != 'str' for x in sub[1].value):
                    self.say('A5', sub[0].line, where,  # rule:A5
                             f'{where}: SUB_SET takes a list of set names, such as SUB_SET ( dom alan ). The game '
                             'reads nonsense from this one.')
                else:
                    for x in sub[1].value:
                        if x.value not in defined:
                            self.say('A5', x.line, where,  # rule:A5
                                     f'{where}: its SUB_SET names {x.value}, which isn\'t a set above this one, so '
                                     'the game loads nothing for it. The game only finds sets written earlier.',
                                     severity='warning')
            seen = {}
            i = 0
            while i < len(body.value):
                e = body.value[i]
                if e.kind != 'list':
                    if not (sub and e is sub[0]):
                        self.say('A4', e.line, where,  # rule:A4
                                 f'{where}: {describe(e)} sits among the sounds, and the game skips it and the item '
                                 'after it. A set holds sounds, each a ( name file ... ) list, and one SUB_SET.',
                                 severity='warning')
                    i += 2
                    continue
                i += 1
                name_node = self.sound(where, e)
                if name_node is None:
                    continue
                if name_node.value in seen:
                    self.say('A8', name_node.line, where,  # rule:A8
                             f'{where} has a sound called {name_node.value} twice (lines {seen[name_node.value]} and '
                             f'{name_node.line}). The game plays the first.', severity='warning')
                else:
                    seen[name_node.value] = name_node.line
            defined.add(name.value)

    def sound(self, where, e):
        """One ( name file ... ) entry; its name node, or None."""
        items = e.value
        if len(items) < 2 or items[0].kind != 'str' or items[1].kind != 'str':
            self.say('A3', e.line, where,  # rule:A3
                     f'{where}: each sound is a list that starts with its name and its file, such as '
                     '["menu_select", "sfx_button6.wav"]. The game reads this one anyway, which can crash it.')
            return None
        self.summary['sounds'] += 1
        self.names.add(items[0].value)
        here = f'{where}: {items[0].value}'
        k = 2
        while k < len(items):
            x = items[k]
            v = items[k + 1] if k + 1 < len(items) else None
            if x.kind != 'str':
                self.say('A7', x.line, here,  # rule:A7
                         f'{here}: {describe(x)} isn\'t after a keyword that takes it, so the game never reads it.',
                         severity='note')
                k += 1
            elif x.value in SOUND_FLAGS:
                if v is not None and v.kind == 'list' and v.value:
                    self.say('A7', v.line, here,  # rule:A7
                             f'{here}: {x.value} is a word by itself, so the game never reads the list after it.'
                             + (' RANGE ( near far ) sets how far a 3D sound is heard.' if x.value == '3D' else ''),
                             severity='note')
                    k += 2
                else:
                    k += 1
            elif x.value in ('VOLUME', 'A3DDIST'):
                if v is None or (v.kind == 'list' and not v.value) or (v.kind == 'list' and v.value[0].kind != 'num') \
                        or v.kind == 'str':
                    self.say('F1', x.line, here,  # rule:F1
                             f'{here}: {x.value} needs a number after it, so the game ignores it.')
                else:
                    n = float((v.value[0] if v.kind == 'list' else v).value)
                    if x.value == 'VOLUME' and not 0 <= n <= 1:
                        self.say('A6', x.line, here,  # rule:A6
                                 f'{here}: VOLUME goes from 0 to 1, so the game plays it at {0 if n < 0 else 1}.',
                                 severity='note')
                k += 2
            elif x.value in ('QUEUE', 'RANGE', 'MINDELAY', 'SUBTITLE'):
                need = {'QUEUE': 0, 'RANGE': 2, 'MINDELAY': 1, 'SUBTITLE': 1}[x.value]
                if v is None or v.kind != 'list':
                    self.say('A6', x.line, here,  # rule:A6
                             f'{here}: {x.value} takes a list after it, such as {x.value} '
                             + {'QUEUE': '( ) or QUEUE ( 2.0 )', 'RANGE': '( 50.0 400.0 )',
                                'MINDELAY': '( 30.0 )', 'SUBTITLE': '( MSG_NAME )'}[x.value]
                             + ', so the game reads nonsense here.')
                elif x.value == 'SUBTITLE':
                    self.subtitle(here, v)
                else:
                    self.values(here, x.value, {'v': {'QUEUE': ['d'], 'RANGE': ['d', 'd'], 'MINDELAY': ['d']}[x.value],
                                                'min': need}, v)
                k += 2
            elif x.value in SOUND_FORMATS:
                if v is not None and v.kind == 'list':
                    self.values(here, x.value, {'v': ['w', 'w', 'w']}, v)
                elif v is None or v.kind != 'str':
                    self.say('F1', x.line, here,  # rule:F1
                             f'{here}: {x.value} takes a file name or a list of rate, bits and channels, so the game '
                             'ignores this one.')
                k += 2
            else:
                self.say('A7', x.line, here,  # rule:A7
                         f'{here}: the game doesn\'t know the word {x.value}, so it does nothing. The words a sound '
                         f'takes are {", ".join(SOUND_FLAGS)}, QUEUE, VOLUME, A3DDIST, RANGE, HIGH, MEDIUM, LOW, '
                         'MINDELAY and SUBTITLE.', severity='note')
                k += 2 if v is not None and v.kind == 'list' else 1
        return items[0]

    def subtitle(self, here, v):
        if not v.value or v.value[0].kind != 'str':
            self.say('F1', v.line, here,  # rule:F1
                     f'{here}: SUBTITLE takes a message name, such as SUBTITLE ( MSG_NAME ), so the game reads '
                     'nonsense here.')

    def groups(self, block):
        named = {}
        self.missing = {}
        # an entry may name a group too: find() (0x56f6f0) tries the sets, then every group, when it first plays
        self.group_names = {x.value for g in block.value if g.kind == 'list' for x in g.value
                            if x.kind == 'str' and x.value not in GROUP_VALUES + ('EXTRA', 'PLAY_COUNT', 'PLAY_SOLO')}
        for g in block.value:
            if g.kind != 'list':
                self.say('A9', g.line, None,  # rule:A9
                         f'SOUND_GROUPS: {describe(g)} isn\'t a group (a list), so the game skips it.',
                         severity='warning')
                continue
            self.summary['groups'] += 1
            name = None
            items = g.value
            i = 0
            while i < len(items):
                x = items[i]
                if x.kind == 'list':
                    self.entry(name, x)
                elif x.kind == 'str' and x.value in GROUP_VALUES:
                    v = items[i + 1] if i + 1 < len(items) else None
                    if v is None or v.kind != 'num':
                        self.say('A9', x.line, name,  # rule:A9
                                 f'group {name}: {x.value} needs a number after it, so the game logs an error and '
                                 'keeps its default.')
                    i += 1
                elif x.kind == 'str' and x.value == 'EXTRA':
                    i += 1
                elif x.kind == 'str' and x.value == 'PLAY_COUNT':
                    self.say('A10', x.line, name,  # rule:A10
                             f'group {name}: PLAY_COUNT belongs inside each entry. The original game takes it as the '
                             'group\'s name, so nothing finds this group; this rebuild gives every entry the count.',
                             severity='note')
                    i += 1
                elif x.kind == 'str' and x.value != 'PLAY_SOLO':
                    if name is not None:
                        self.say('A10', x.line, x.value,  # rule:A10
                                 f'group {name}: "{x.value}" isn\'t a group keyword, so the game takes it as the '
                                 f'group\'s name instead: the group is called {x.value}.', severity='warning')
                    name = x.value
                i += 1
            if name is None:
                self.say('A10', g.line, None,  # rule:A10
                         'SOUND_GROUPS: this group has no name, so nothing can play it.', severity='warning')
            elif name in named:
                self.say('A12', g.line, name,  # rule:A12
                         f'group {name} is in SOUND_GROUPS twice (lines {named[name]} and {g.line}). The game finds '
                         'this later one.', severity='warning')
            else:
                named[name] = g.line
        for sound, (line, group, count) in self.missing.items():
            self.say('A11', line, sound if group is None else f'{group}: {sound}',  # rule:A11
                     f'group {group}: {sound} is neither a sound in SETS nor a group, so this entry plays nothing'
                     + (f' (and in {count - 1} more {plural(count - 1, "place", "places")}).' if count > 1 else '.'),
                     severity='note')

    def entry(self, group, e):
        items = e.value
        i = 0
        while i < len(items):
            x = items[i]
            if x.kind == 'list':
                self.entry(group, x)
            elif x.kind == 'str' and x.value in ENTRY_VALUES:
                v = items[i + 1] if i + 1 < len(items) else None
                if v is None or v.kind != 'num':
                    self.say('A9', x.line, group,  # rule:A9
                             f'group {group}: {x.value} needs a number after it, so the game logs an error and keeps '
                             'its default.')
                i += 1
            elif x.kind == 'str' and x.value != 'PLAY_SOLO' and x.value != 'NULL' and x.value not in self.names \
                    and x.value not in self.group_names:
                line, first, count = self.missing.get(x.value, (x.line, group, 0))
                self.missing[x.value] = (line, first, count + 1)
            i += 1


# part_name (0x484cc0) by id - 1, and the order mech_parts (0x415e40) makes them in: each marks its node's whole
# subtree as its own, so a later (inner) part takes over from an earlier one.
PART_NAMES = ('torso', 'larm', 'rarm', 'lthigh', 'rthigh', 'head', 'ltorso', 'rtorso', 'lhand', 'rhand', 'lcalf',
              'rcalf', 'lfoot', 'rfoot', 'hip')
BUILD_ORDER = ('hip', 'torso', 'head', 'larm', 'lhand', 'rarm', 'rhand', 'lthigh', 'lcalf', 'lfoot', 'rthigh', 'rcalf',
               'rfoot')
OPTIONAL_PARTS = ('lhand', 'rhand')  # four stock mechs have no hands
LAB_PARTS = set(PART_NAMES) | {'lleg', 'rleg'}  # the names part_id (mech_names.cpp) knows
# Which limb a part is on, for a firepoint's two parts (docs/damage.md, Which part a weapon belongs to); the rest is the
# body (torso, side torsos, head, hip).
LIMBS = {'larm': 'the left arm', 'lhand': 'the left arm', 'rarm': 'the right arm', 'rhand': 'the right arm',
         'lthigh': 'the left leg', 'lleg': 'the left leg', 'lcalf': 'the left leg', 'lfoot': 'the left leg',
         'rthigh': 'the right leg', 'rleg': 'the right leg', 'rcalf': 'the right leg', 'rfoot': 'the right leg'}


class Tree:
    """A mechlib model as unzbd writes it ({"nodes": [...]}), or None when it isn't one."""

    def __init__(self, data):
        self.ok = False
        if not isinstance(data, dict) or not isinstance(data.get('nodes'), list) or not data['nodes']:
            return
        nodes = data['nodes']
        for n in nodes:
            if not isinstance(n, dict) or not isinstance(n.get('name'), str) or \
                    not isinstance(n.get('child_indices'), list) or \
                    any(not isinstance(c, int) or isinstance(c, bool) or not 0 <= c < len(nodes)
                        for c in n['child_indices']):
                return
        self.nodes = nodes
        self.ok = True

    def child(self, i, k=0):
        c = self.nodes[i]['child_indices']
        return c[k] if len(c) > k else None

    def name(self, i):
        return self.nodes[i]['name']

    def object3d(self, i):
        d = self.nodes[i].get('data')
        return isinstance(d, dict) and 'Object3d' in d

    def walk(self, start):
        """start and everything under it, depth first (as zClass's find walks), each node once."""
        seen, order, stack = set(), [], [start]
        while stack:
            i = stack.pop()
            if i in seen:
                continue
            seen.add(i)
            order.append(i)
            stack.extend(reversed(self.nodes[i]['child_indices']))
        return order

    def find(self, start, name):
        if start is None:
            return None
        return next((i for i in self.walk(start) if self.nodes[i]['name'] == name), None)

    def owners(self, start):
        """Each node's part, as the parts' set-up marks them (0x460050)."""
        out = {}
        for part in BUILD_ORDER:
            i = self.find(start, part)
            if i is not None and self.object3d(i):
                for j in self.walk(i):
                    out[j] = part
        return out


class Model(Check):
    """mech_<name>.flt (and mech_<name>_1.flt, the low-detail one) as the mech's build reads it (0x415b00, 0x415e40,
    the feet 0x462590, the firepoints 0x46cb80), against the mech's definition when it's given."""

    def check(self, main, main_file, low, low_file, mech):
        top = main.child(0) if main else None
        if main and top is None:
            self.file = main_file
            self.say('L0', None, self.name,  # rule:L0
                     f'{self.name}: the model has nothing under its top node, so the game can\'t build the mech '
                     '("Failed to copy Mech Database Tree").')
            return
        low_top = low.child(low.child(0)) if low and low.child(0) is not None else None
        if main:
            self.file = main_file
            for part in BUILD_ORDER:
                i = main.find(top, part)
                if i is None or not main.object3d(i):
                    what = 'no node called' if i is None else 'a node that isn\'t an object3d for'
                    if part in ('lfoot', 'rfoot'):
                        self.say('L1', None, self.name,  # rule:L1
                                 f'{self.name}: the model has {what} {part}, and the original game crashes building '
                                 'a mech without its feet.')
                    elif part not in OPTIONAL_PARTS:
                        self.say('L2', None, self.name,  # rule:L2
                                 f'{self.name}: the model has {what} {part}, so that part has nothing to move or '
                                 'show. Every stock mech has one.', severity='warning')
                elif low and low_top is not None and low.find(low_top, part) is None:
                    self.file = low_file
                    self.say('L5', None, self.name,  # rule:L5
                             f'{self.name}: the low-detail model has no {part}, so at a distance that part doesn\'t '
                             'move with the mech, and stays on when it\'s shot off.', severity='warning')
                    self.file = main_file
            self.feet(main, top)
            if main.find(top, 'butt') is None:
                self.say('L7', None, self.name,  # rule:L7
                         f'{self.name}: the model has no node called butt, so the jump jets show no flame.',
                         severity='note')
            if mech is not None:
                owners = main.owners(top)
                self.file = mech.file
                for fp in sorted(mech.fp_lines, key=lambda k: mech.fp_lines[k]):
                    i = main.find(top, fp)
                    if i is None:
                        self.say('L3', mech.fp_lines[fp], fp,  # rule:L3
                                 f'{fp} isn\'t in {main_file}\'s tree. The original game crashes when it builds this '
                                 'mech; this rebuild leaves the firepoint on no part.')
                    elif i not in owners:
                        self.say('L4', mech.fp_lines[fp], fp,  # rule:L4
                                 f'{fp} is in {main_file}, but not under any of the mech\'s parts (hip, torso, arms, '
                                 'legs, head). The original game crashes when it builds this mech; this rebuild leaves '
                                 'the firepoint on no part.')
                    elif fp in mech.fp_parts and mech.fp_parts[fp][0] in LAB_PARTS:
                        self.apart(fp, mech.fp_parts[fp], owners[i])
        if low and low_top is not None:
            self.file = low_file
            self.feet(low, low_top)

    def apart(self, fp, lab, tree):
        """A firepoint the mech lab puts on one limb (or the body) and the model on another: the weapon is lost with
        the lab's part (0x4b1040) but fires from, and takes criticals on, the model's (0x4b36e0, 0x4b0de0)."""
        lab_limb, tree_limb = LIMBS.get(lab[0], 'the body'), LIMBS.get(tree, 'the body')
        if lab_limb == tree_limb:
            return
        text = f'{fp} is in {lab[0]} in the mech lab but under {tree} in the model.'
        if lab_limb.endswith('arm'):
            text += f' Losing {lab_limb} destroys its weapon even so.'
        if tree_limb.endswith('arm'):
            text += f' Losing {tree_limb} doesn\'t destroy its weapon, ' + (
                'which stays on the mech but never fires again: the hand goes with the arm.' if tree.endswith('hand')
                else 'which keeps firing from where the arm was.')
        self.say('L8', lab[1], fp,  # rule:L8
                 text + ' Weapon critical hits look for it where the model has it.', severity='note')

    def feet(self, tree, top):
        for part in ('lfoot', 'rfoot'):
            i = tree.find(top, part)
            if i is None:
                continue
            c = tree.name(i)[:1]
            count = sum(tree.name(k).startswith(c + 'toe') for k in tree.nodes[i]['child_indices'])
            missing = [f'{c}toe{n:02d}' for n in range(1, count + 1) if tree.find(i, f'{c}toe{n:02d}') is None]
            if missing:
                self.say('L6', None, self.name,  # rule:L6
                         f'{self.name}: {part} has {count} {plural(count, "child", "children")} named {c}toe..., and '
                         f'the game looks them up as {c}toe01 to {c}toe{count:02d}, so it finds no '
                         f'{", ".join(missing)}. Number the toes from 01.', severity='warning')


def records_of(root):
    """A reader file's records as (name Node, value Node) pairs; None when it isn't one list of name, value pairs
    (an empty file, [null], is no records)."""
    if root.kind != 'list' or len(root.value) != 1 or root.value[0].kind != 'list':
        return None
    top = root.value[0].value
    if len(top) % 2 or any(top[i].kind != 'str' for i in range(0, len(top), 2)):
        return None
    return list(zip(top[::2], top[1::2]))


def folder_of(file):
    parts = re.split(r'[/\\]', file)
    return '/'.join(parts[:-1])


def base_of(file):
    return re.split(r'[/\\]', file)[-1]


def near(a, b):
    """Two names a letter or two apart (an edit distance of 2 or less, capitals ignored)."""
    a, b = a.lower(), b.lower()
    if abs(len(a) - len(b)) > 2:
        return False
    row = list(range(len(b) + 1))
    for i, ca in enumerate(a, 1):
        prev, row[0] = row[0], i
        for j, cb in enumerate(b, 1):
            prev, row[j] = row[j], min(row[j] + 1, row[j - 1] + 1, prev + (ca != cb))
    return row[-1] <= 2


class Records(Check):
    """The record files of a mission's reader archive (targets.zrd, aiv.zrd): the checks they share."""

    def duplicates(self, code, recs, what):
        seen = {}
        for name, _ in recs:
            if name.value in seen:
                self.say(code, name.line, name.value,  # rule:O6
                         f'{name.value}: a second record by this name (the first is on line {seen[name.value]}). '
                         + what, severity='warning')
            else:
                seen[name.value] = name.line

    def shadows(self, code, where, rec, keys):
        """The reader finds a key anywhere in the record, depth first: a value spelled like a key, inside another
        key's list, hides the key that follows it."""
        for key in keys:
            hit = game_find(rec, key)
            if hit and not any(hit[0] is n for n in rec.value):
                self.say(code, hit[0].line, where,  # rule:O8
                         f'{where}: the game looks for {key} anywhere in the record, in order, and first finds the '
                         f'"{key}" on line {hit[0].line}, inside another key\'s list, so it reads what follows that '
                         f'one as {key}. Rename what is called {key} there.', severity='warning')


class Targets(Records):
    """targets.zrd as ZRdrTarget (0x4e08c0) reads it and the targets are made (zai_target.cpp, 0x4d2d80)."""

    def __init__(self, file, out, anims):
        super().__init__(file, 'targets', out)
        self.anims = anims  # (node, animation) pairs of the world's anim.zbd, or None

    def check(self, root):
        recs = records_of(root)
        if recs is None:
            self.say('O0', root.line, None,  # rule:O0
                     'targets.zrd is one list holding each target\'s name, then its ( ) list. This file isn\'t, so '
                     'the game reads nonsense from it.')
            return 0
        self.duplicates('O6', recs, 'The game makes a target from each, so that object takes two.')
        for name, rec in recs:
            self.record(name.value, rec)
        return len(recs)

    def record(self, where, rec):
        if rec.kind != 'list':
            self.say('O1', rec.line, where,  # rule:O1
                     f'{where}: a target\'s value is a ( ) list. This one isn\'t, and the original reads it as one: '
                     'nonsense.')
            return
        items = rec.value
        if items and items[0].kind == 'str':
            self.say('O2', items[0].line, where,  # rule:O2
                     f'{where}: the first item is the target\'s side (2 in most stock targets, 1 for a few), and here '
                     f'it is "{items[0].value}", so the game reads the text\'s address as the side. Write the side '
                     'first.')
        elif items:
            self.values(where, 'its side', {'v': ['w']}, Node('list', items[:1], rec.line))
        keys = FIELDS['targets']['keys']
        anim = None
        i = 1
        while i < len(items):
            k = items[i]
            v = items[i + 1] if i + 1 < len(items) else None
            if k.kind != 'str':
                self.say('O7', k.line, where,  # rule:O7
                         f'{where}: {describe(k)} isn\'t after a key, so the game never reads it.', severity='note')
                i += 1
                continue
            has_list = v is not None and v.kind == 'list'
            bare = k.value == 'height' and v is not None and v.kind == 'num'
            i += 2 if has_list or bare else 1
            if k.value not in keys:
                self.say('O7', k.line, f'{where}: {k.value}',  # rule:O7
                         f'{where}: the game doesn\'t read {k.value} in a target, so it does nothing. A target takes '
                         f'{", ".join(keys)}.', severity='warning')
                continue
            if k.value == 'translate_to_anim_root':
                continue
            if k.value == 'height':
                node = v.value[0] if has_list and v.value else v
                if node is None or (node.kind != 'num'):
                    self.say('F1', k.line, where,  # rule:F1
                             f'{where}: height takes a number, so the game ignores it.', severity='warning')
                continue
            if not has_list:
                self.say('O3', k.line, where,  # rule:O3
                         f'{where}: {k.value} takes a ( ) list after it, and the original reads what is there as '
                         'one: nonsense.')
                continue
            here = f'{where}: {k.value}'
            if k.value == 'health':
                self.values(where, k.value, {'v': ['d'], 'past': True}, v)
            elif k.value in FIELDS['targets']['switches']:
                self.values(where, k.value, {'v': ['b'], 'past': True}, v)
            elif k.value == 'destroy_anim':
                if v.value and v.value[0].kind == 'str':
                    anim = v.value[0]
            elif k.value == 'name':
                if not v.value or v.value[0].kind != 'str':
                    self.say('F1', v.line, where,  # rule:F1
                             f'{here} takes a message name (MSG_...), so the game ignores it.', severity='warning')
            elif k.value in ('target', 'centroid'):
                if not v.value or v.value[0].kind != 'str':
                    self.say('F1', v.line, where,  # rule:F1
                             f'{here} takes a node\'s name first, so the game ignores it.', severity='warning')
                if len(v.value) > 1 and (v.value[1].kind != 'list' or len(v.value[1].value) < 3 or
                                         any(x.kind != 'num' for x in v.value[1].value[:3])):
                    self.say('F1', v.value[1].line, where,  # rule:F1
                             f'{here}: its offset is a list of three numbers, such as [0.0, 2.5, 0.0], so the game '
                             'ignores this one.', severity='warning')
            elif k.value == 'health_below':
                self.health_below(where, v)
        if anim is None:
            self.say('O4', rec.line, where,  # rule:O4
                     f'{where} has no destroy_anim (an animation\'s name). The game still makes the target, but its health, name, '
                     'health_below and the four switches come with that animation, so they are all ignored and '
                     'nothing happens when it is destroyed.', severity='warning')
        elif self.anims is not None and not any(a.startswith(where + '-') and a[len(where) + 1:].startswith(anim.value)
                                                for a in self.anims):
            self.say('O5', anim.line, where,  # rule:O5
                     f'{where}: destroy_anim is "{anim.value}", and the world\'s anim.zbd has no animation of the node '
                     f'{where} whose name starts that way, so the game makes no target here: it can\'t be targeted '
                     'or destroyed.')
        self.shadows('O8', where, rec, FIELDS['targets']['keys'])

    def health_below(self, where, v):
        items = v.value
        if len(items) % 3:
            self.say('F2', v.line, where,  # rule:F2
                     f'{where}: health_below is read in threes (valve, value, health), and this one has {len(items)} '
                     'items, so the game reads past the end of the list: nonsense.')
        for i in range(0, len(items) - len(items) % 3, 3):
            valve, value, health = items[i:i + 3]
            if valve.kind != 'str':
                self.say('F1', valve.line, where,  # rule:F1
                         f'{where}: health_below: {describe(valve)} is where a valve\'s name goes, so the game skips '
                         'this one.', severity='warning')
                continue
            self.values(f'{where}: health_below {valve.value}', 'its value and health', {'v': ['w', 'd']},
                        Node('list', [value, health], v.line))


AIV_LEAD = 'its kind, place, facing and side'


class Aiv(Records):
    """aiv.zrd as ZRdrAiv (0x4df730) reads it: every number is copied as its four bytes."""

    def __init__(self, file, out, regions):
        super().__init__(file, 'aiv', out)
        self.regions = regions  # the region files beside it, or None
        self.orders = 0

    def check(self, root):
        recs = records_of(root)
        if recs is None:
            self.say('V0', root.line, None,  # rule:V0
                     'aiv.zrd is one list holding each vehicle\'s name, then its ( ) list. This file isn\'t, so the '
                     'game reads nonsense from it.')
            return 0
        self.duplicates('V6', recs, 'The game looks a vehicle up by name and reads only the first.')
        for name, rec in recs:
            self.record(name.value, rec)
        return len(recs)

    def record(self, where, rec):
        if rec.kind != 'list':
            self.say('V1', rec.line, where,  # rule:V1
                     f'{where}: a vehicle\'s value is a ( ) list. This one isn\'t, and the original reads it as one: '
                     'nonsense.')
            return
        items = rec.value
        if len(items) < 3:
            self.say('V2', rec.line, where,  # rule:V2
                     f'{where}: a vehicle starts with its kind, its place ( x y z ) and its facing, and this one has '
                     f'{len(items)} items, so the game reads past the end of the list: nonsense.')
            return
        self.values(where, 'its kind', {'v': ['w']}, Node('list', items[:1], rec.line))
        if items[1].kind != 'list':
            self.say('V2', items[1].line, where,  # rule:V2
                     f'{where}: the second item is its place, a list of three numbers, and the original reads '
                     f'{describe(items[1])} as one: nonsense.')
        else:
            self.values(where, 'its place', {'v': ['d', 'd', 'd'], 'past': True}, items[1])
        self.values(where, 'its facing', {'v': ['d']}, Node('list', items[2:3], rec.line))
        if len(items) > 3:
            if items[3].kind == 'str':
                self.say('V2', items[3].line, where,  # rule:V2
                         f'{where}: the fourth item is its side, and here it is "{items[3].value}", so the original '
                         'reads the text\'s address as the side (this rebuild reads 0). Write the side (0, 1 or 2) '
                         'before the tags.')
            else:
                self.values(where, 'its side', {'v': ['w']}, Node('list', items[3:4], rec.line))
        if len(items) < 5:
            return
        tags, specs, seen = FIELDS['aiv'], FIELDS['aiv']['tags'], set()
        has_vlist = any(x.kind == 'str' and x.value == 'vlist' for x in items[4:])
        loose = []
        i = 4
        while i < len(items):
            k = items[i]
            v = items[i + 1] if i + 1 < len(items) else None
            if k.kind != 'str':
                if k.kind == 'list' and len(k.value) >= 17 and k.value[0].kind != 'str' and \
                        items[i - 1].kind != 'str':
                    loose.append(k)
                else:
                    self.say('V7', k.line, where,  # rule:V7
                             f'{where}: {describe(k)} isn\'t after a tag, so the game never reads it.',
                             severity='note')
                i += 1
                continue
            has_list = v is not None and v.kind == 'list'
            bare = k.value in ('sound_tag', 'lancemate') and v is not None and v.kind in ('str', 'num')
            i += 2 if has_list or bare else 1
            if bare:
                v = Node('list', [v], v.line)
                has_list = True
            tag = k.value
            here = f'{where}: {tag}'
            if tag not in specs and tag not in tags['other'] and tag not in tags['old']:
                self.say('V7', k.line, here,  # rule:V7
                         f'{where}: the game doesn\'t read {tag} in a vehicle, so it does nothing.',
                         severity='warning')
                continue
            seen.add(tag)
            if not has_list:
                self.say('V3', k.line, here,  # rule:V3
                         f'{here} takes a ( ) list after it, and the original reads what is there as one: '
                         'nonsense.')
                continue
            if tag in tags['old']:
                self.say('V5', k.line, here,  # rule:V5
                         f'{here}: an older form of the AI settings, which p8 replaced; no stock file has it.',
                         severity='note')
                self.values(where, tag, {'v': ['n'] * tags['old'][tag], 'past': True}, v)
            elif tag == 'p12':
                self.p12(where, v)
            elif tag in specs:
                self.values(where, tag, {'v': specs[tag], 'past': True}, v)
            elif tag == 'pilot':
                if not v.value or v.value[0].kind != 'str':
                    self.say('F1', v.line, where,  # rule:F1
                             f'{here} takes the pilot\'s message name first, so the game gives no name.',
                             severity='warning')
                found = game_find(v, 'can_configure')
                if found:
                    node = found[1]
                    node = node.value[0] if node is not None and node.kind == 'list' and node.value else node
                    if node is None or form_problem('b', node):
                        self.say('F1', found[0].line, where,  # rule:F1
                                 f'{here}: can_configure takes a switch (0 or 1, true or false), so the game ignores '
                                 'it.', severity='warning')
            elif tag == 'sound_tag':
                node = v.value[0] if v.value else None
                if node is None or not (node.kind == 'str' or (node.kind == 'num' and node.value == '0')):
                    self.say('F1', v.line, where,  # rule:F1
                             f'{here} takes the radio voice\'s name (dom, alan or epona), so the game ignores it.',
                             severity='warning')
            elif tag == 'lancemate':
                node = v.value[0] if v.value else None
                ok = node is not None and ((node.kind == 'num' and not is_decimal(node)) or (
                    node.kind == 'str' and node.value.lower() in ('true', 'on', 'false', 'off', 'none', 'default')))
                if not ok:
                    self.say('F1', v.line, where,  # rule:F1
                             f'{here} takes 0, 1 or 2 (or on, off, none, default), so the game ignores it.',
                             severity='warning')
            elif tag == 'vlist':
                self.vlist(where, v)
        if loose:
            n = len(loose)
            self.say('V8', loose[0].line, where,  # rule:V8
                     f'{where}: {n} {plural(n, "order sits", "orders sit")} loose in the record, outside a vlist, so '
                     + ('the game never reads ' + plural(n, 'it', 'them') if has_vlist else
                        'the original never reads ' + plural(n, 'it', 'them') + ' (this rebuild does, with SMALL FIXES '
                        'on)') + '. Put the orders in vlist [ ... ].', severity='warning')
        if 'p8' in seen and seen & set(tags['old']):
            self.say('V5', rec.line, where,  # rule:V5
                     f'{where} has p8 and the older ' + ', '.join(sorted(seen & set(tags['old'])))
                     + ': the game takes p8 and logs that they don\'t go together.', severity='warning')
        if 'sound_tag' not in seen:
            for voice in tags['voices']:
                if where != voice and near(where, voice):
                    self.say('V9', rec.line, where,  # rule:V9
                             f'{where}: the game gives a lancemate\'s radio voice only to a record named exactly '
                             f'{voice} (or one with a sound_tag), so this one has none'
                             f'{" in the original (this rebuild knows this spelling)" if where in tags["misspelt"] else ""}'
                             '. Rename it or add sound_tag.',
                             severity='warning')
        self.shadows('V10', where, rec, list(specs) + tags['other'] + list(tags['old']))

    def p12(self, where, v):
        if not v.value or v.value[0].kind != 'str':
            self.say('V4', v.line, where,  # rule:V4
                     f'{where}: p12 starts with the mech\'s name, and without one the original crashes.')
            return
        self.values(where, 'p12', {'v': ['mech', 'z', 'z'], 'past': True}, v)
        if v.value[0].value.lower() not in FIELDS['mechs'] and v.value[0].value != 'notmech':  # the files' none
            self.say('V4', v.value[0].line, where,  # rule:V4
                     f'{where}: p12 names the mech "{v.value[0].value}", which isn\'t one of the game\'s 19 (capitals '
                     'don\'t matter), so the game finds none for it.', severity='warning')

    def vlist(self, where, v):
        for order in v.value:
            if order.kind != 'list':
                self.say('V3', order.line, where,  # rule:V3
                         f'{where}: vlist holds orders, each a ( ) list, and the original reads {describe(order)} as '
                         'one: nonsense.')
                continue
            self.orders += 1
            here = f'{where}: order on line {order.line}'
            got = self.values(here, 'the order', {'v': FIELDS['aiv']['order'], 'min': 16, 'past': True}, order)
            if got is None:
                continue
            for slot, what in ((9, 'region'), (15, 'valve')):
                x = order.value[slot]
                if x.kind == 'list' or (x.kind == 'num' and float(x.value) != 0):
                    self.say('V3', x.line, here,  # rule:V3
                             f'{here}: item {slot + 1} is a {what}\'s name, or 0 for none, and the original reads '
                             f'{describe(x)} as a name: a crash.')
            x = order.value[9]
            if x.kind == 'str' and self.regions is not None and x.value not in self.regions:
                self.say('V11', x.line, f'{where}: {x.value}',  # rule:V11
                         f'{where}: an order names the region {x.value}, and there is no {x.value}.zrd beside this '
                         'file, so the game finds none and the order acts as if it had no region.',
                         severity='warning')


class Detail(Check):
    """detail.zrd as the settings loader reads it (0x40c3b0): each setting a list of ( condition value ) pairs."""

    def check(self, root):
        recs = records_of(root)
        if recs is None:
            self.say('E0', root.line, None,  # rule:E0
                     'detail.zrd is one list holding each setting\'s name, then its ( ) list. This file isn\'t, so '
                     'the game reads nonsense from it.')
            return 0
        d = FIELDS['detail']
        seen = {}
        for name, v in recs:
            where = name.value
            if where in seen:
                self.say('E1', name.line, where,  # rule:E1
                         f'{where} is here twice; the game reads the first (line {seen[where]}).', severity='warning')
                continue
            seen[where] = name.line
            if where not in d['read']:
                self.say('E1', name.line, where,  # rule:E1
                         f'The game doesn\'t read a setting called {where}, so it does nothing. It reads '
                         f'{", ".join(d["read"])}.', severity='warning')
                continue
            if v.kind != 'list':
                self.say('E2', v.line, where,  # rule:E2
                         f'{where} takes a ( ) list of ( condition value ) pairs, and the original reads '
                         f'{describe(v)} as one: nonsense.')
                continue
            after_default = None
            for e in v.value:
                if after_default is not None:
                    self.say('E6', e.line, where,  # rule:E6
                             f'{where}: this comes after DEFAULT (line {after_default}), which always matches, so the '
                             'game never reaches it.', severity='warning')
                    break
                if e.kind != 'list' or len(e.value) < 2:
                    self.say('E3', e.line, where,  # rule:E3
                             f'{where}: each entry is a ( condition value ) pair, and the original reads this one as '
                             'one anyway: nonsense.')
                    continue
                cond, value = e.value[0], e.value[1]
                if self.condition(where, cond):
                    after_default = cond.line
                self.named(where, value)
        if recs:
            self.say('E7', root.line, 'detail.zrd',  # rule:E7
                     'detail.zrd sets the options only on a first start, or after the options are reset: a player\'s '
                     'saved options win over it.', severity='note')
        return len(recs)

    def condition(self, where, cond):
        """Checks one condition; True when it is DEFAULT."""
        d = FIELDS['detail']
        if cond.kind == 'str':
            if cond.value == 'DEFAULT':
                return True
            self.say('E4', cond.line, where,  # rule:E4
                     f'{where}: a condition is DEFAULT or ( NAME OP VALUE ), and "{cond.value}" is neither, so it '
                     'never matches.', severity='warning')
            return False
        if cond.kind != 'list' or len(cond.value) != 3:
            self.say('E4', cond.line, where,  # rule:E4
                     f'{where}: a condition is DEFAULT or ( NAME OP VALUE ), three items, so this one never matches.',
                     severity='warning')
            return False
        name, op, value = cond.value
        if name.kind != 'str' or name.value not in d['conditions']:
            self.say('E4', name.line, where,  # rule:E4
                     f'{where}: the game knows {", ".join(d["conditions"])}, so it compares {describe(name)} as 0.',
                     severity='warning')
        elif name.value == 'VIDEO_KB':
            self.say('E4', name.line, where,  # rule:E4
                     f'{where}: VIDEO_KB is always 0 in the game (it reads the value beside it), so this compares 0.',
                     severity='note')
        if op.kind != 'str' or op.value not in d['ops']:
            self.say('E4', op.line, where,  # rule:E4
                     f'{where}: the game compares with {" ".join(d["ops"])}, so {describe(op)} never matches.',
                     severity='warning')
        self.named(where, value)
        return False

    def named(self, where, value):
        if value.kind == 'str' and value.value not in FIELDS['detail']['values']:
            self.say('E5', value.line, where,  # rule:E5
                     f'{where}: the game doesn\'t know the value "{value.value}", so it reads 0. Names must match '
                     'exactly, capitals too.', severity='warning')
        elif value.kind == 'list':
            self.say('E5', value.line, where,  # rule:E5
                     f'{where}: a value is a number or a name, so the game reads this list as 0.', severity='warning')


def tokens(line):
    """The interpreter's tokens (0x595850): '#' ends the line; split on comma, space, tab; a comma after a space
    leaves an empty token; 16 at most."""
    hash_at = line.find('#')
    p = line[:hash_at] if hash_at >= 0 else line
    p = p.lstrip(' \t\n\r\v\f')
    out = []
    while True:
        m = re.search(r'[, \t\n]', p)
        if not m:
            break
        out.append(p[:m.start()])
        c, p = m.group(0), p[m.end():]
        if c == '\n':
            p = ''
            break
        p = p.lstrip(' \t\n\r\v\f')
    if p:
        out.append(p)
    return out


def interp_word(word):
    """What the interpreter does with a line's first word: ('pre', name), ('cmd', name), ('none', why) or
    ('miss', None)."""
    t = FIELDS['interp']

    def hit(name, n):
        return word == name if n < 0 else word[:n] == name[:n] and len(word) >= n

    for name, n in t['pre']:
        if hit(name, n):
            return 'pre', name
    if word == 'WorldSetGravity':
        return 'cmd', word
    if word[0] == 'I':
        return 'none', 'I'
    for name, n in t['letters'].get('M' if word[0] == 'm' else word[0], []):
        if hit(name, n):
            if name != 'SEQ':
                return 'cmd', name
            for seq, k in t['letters']['SEQ']:
                if hit(seq, k):
                    return 'cmd', seq
            return 'none', 'SEQ'
    return 'miss', None


class Turrets(Check):
    """aiTurrets.zrd as the turret loader (0x4a76b0) walks TURRET's name and definition pairs, and each definition's
    LIMITS as the setup (0x4a6270) and the weapons patch's stand-in read it: YAW, and PITCH, which only the stand-in and
    this rebuild's TURRET PITCH read (docs/vehicles.md, The turrets)."""

    def check(self, root):
        found = game_find(root, 'TURRET') if root.kind == 'list' else None
        if not found or found[1] is None or found[1].kind != 'list':
            self.say('T0', root.line, None,  # rule:T0
                     'aiTurrets.zrd holds TURRET, then a ( ) list of each turret\'s name and its ( ) list. This file '
                     'has none, so the game makes no turrets from it.')
            return 0
        v, n = found[1].value, 0
        for i in range(0, len(v) - 1, 2):
            if v[i].kind == 'str' and v[i + 1].kind == 'list':
                self.entry(v[i].value, v[i + 1])
                n += 1
        return n

    def entry(self, where, d):
        lim = game_find(d, 'LIMITS')
        if not lim or lim[1] is None or lim[1].kind != 'list':
            return
        for key, _ in pairs_of(lim[1]):
            if key.value not in ('YAW', 'PITCH'):
                self.say('T4', key.line, where,  # rule:T4
                         f'{where}: LIMITS holds YAW and PITCH, so the game ignores {key.value}. Names must match '
                         'exactly, capitals too.', severity='warning')
        pitch = game_find(lim[1], 'PITCH')
        if pitch:
            self.pitch(where, pitch[0], pitch[1])

    def pitch(self, where, key, v):
        lead = f'{where}: LIMITS PITCH'
        if v is None or v.kind != 'list' or len(v.value) < 2:
            self.say('T1', key.line, where,  # rule:T1
                     f'{lead} takes a ( ) list of two numbers, low and high, in degrees. This isn\'t one, so it is '
                     'ignored and the turret aims from straight down to straight up.')
            return
        lo, hi = v.value[0], v.value[1]
        bad = False
        for node, default in ((lo, '-90'), (hi, '90')):
            if node.kind != 'num':
                self.say('T1', node.line, where,  # rule:T1
                         f'{lead}: {describe(node)} is where a number goes, so {default} is read in its place.')
                bad = True
        if len(v.value) > 2:
            self.say('T1', v.value[2].line, where,  # rule:T1
                     f'{lead} takes two numbers, low and high; the rest are ignored.', severity='warning')
        if bad:
            return
        for node in (lo, hi):
            if not -90 <= float(node.value) <= 90:
                self.say('T3', node.line, where,  # rule:T3
                         f'{lead}: {node.value} is outside -90 to 90. The limit is taken as the angle\'s sine, so past '
                         'straight up or down it turns back on itself. Write an angle from -90 (down) to 90 (up).')
        if float(lo.value) > float(hi.value):
            self.say('T2', lo.line, where,  # rule:T2
                     f'{lead}: the low limit, {lo.value}, is above the high one, {hi.value}, so no direction is '
                     'between them and the turret never fires. Write the lower angle first.')
        self.say('T5', key.line, where,  # rule:T5
                 f'{where}: the original game ignores PITCH. It works with the weapons patch\'s stand-in IFORCE2.dll, '
                 'and in this rebuild with turretpitch=1 in mw3.cfg.', severity='note')


class Scripts(Check):
    """interp.zbd's scripts (unzbd's interp.json): each line's command as the interpreter matches it (0x590e80, the
    dispatcher 0x591300)."""

    def check(self, text):
        try:
            data = json.loads(text)
        except ValueError:
            data = None
        if not isinstance(data, list) or any(not isinstance(s, dict) or not isinstance(s.get('name'), str) or
                                             not isinstance(s.get('lines'), list) or
                                             any(not isinstance(x, str) for x in s['lines']) for s in data):
            self.say('I0', None, None,  # rule:I0
                     'This isn\'t interp.zbd\'s scripts as unzbd writes them (a list of scripts, each with its name '
                     'and its lines), so it isn\'t checked.')
            return 0
        names = {s['name'].lower().replace('/', '\\') for s in data}
        for s in data:
            self.script(s['name'], s['lines'], names)
        return len(data)

    def script(self, script, lines, names):
        types = FIELDS['interp']['types']
        found = {}
        depth = []
        for number, line in enumerate(lines, 1):
            t = tokens(line)
            if not t:
                continue
            word = t[0]
            if len(t) > 16:
                self.say('I6', None, f'{script} line {number}',  # rule:I6
                         f'{script} line {number}: the game reads 16 words a line at most, and this one has more '
                         '(the original writes the rest over its macros: a crash).')
            kind, name = interp_word(word) if word else ('miss', None)
            if kind == 'pre':
                if name in ('ifdef', 'ifndef'):
                    depth.append(number)
                elif name == 'endif' and depth:
                    depth.pop()
                elif name == 'source' and len(t) > 1 and '%' not in t[1] and \
                        t[1].lower().replace('/', '\\') not in names:
                    self.say('I5', None, f'{script}: {t[1]}',  # rule:I5
                             f'{script} line {number}: source {t[1]}: there is no script by that name here, so the '
                             'game looks for a loose file of that name and runs nothing if there is none.',
                             severity='warning')
                continue
            if kind in ('miss', 'none'):
                found.setdefault((word, kind, name), []).append(number)
                continue
            if name != word:
                found.setdefault((word, 'prefix', name), []).append(number)
            want = types.get(name, '-')
            args = t[1:]
            if want != '-' and len(args) < len(want):
                self.say('I3', None, f'{script} line {number}',  # rule:I3
                         f'{script} line {number}: {name} takes {len(want)} '
                         f'{plural(len(want), "argument", "arguments")} and has {len(args)}, so the game reads the '
                         'missing ones as 0, off or no name.', severity='warning')
            for a, k in zip(args, want if want != '-' else ''):
                if '%' in a:
                    continue
                if k in 'fi' and not TEXT_NUMBER.match(a):
                    self.say('I4', None, f'{script} line {number}',  # rule:I4
                             f'{script} line {number}: {name}: "{a}" is where a number goes, so the game reads 0.',
                             severity='warning')
                elif k == 'b' and a.lower() not in ('on', 'true', 'off', 'false'):
                    self.say('I4', None, f'{script} line {number}',  # rule:I4
                             f'{script} line {number}: {name}: only on or true (any capitals) turns it on, so the '
                             f'game reads "{a}" as off.', severity='warning')
        for (word, kind, name), at in found.items():
            lines_said = f'{plural(len(at), "line", "lines")} {", ".join(map(str, at[:5]))}' + \
                (f' and {len(at) - 5} more' if len(at) > 5 else '')
            if kind == 'prefix':
                self.say('I2', None, f'{script}: {word}',  # rule:I2
                         f'{script}, {lines_said}: the game runs {word} as {name}, the command it starts with. Write '
                         f'{name}.', severity='warning')
            elif kind == 'none':
                self.say('I1', None, f'{script}: {word}',  # rule:I1
                         f'{script}, {lines_said}: {word} does nothing: '
                         + ('the game has no command starting with I and skips these without a word.' if name == 'I'
                            else 'no SEQ command has that name, and the game skips it without a word.'),
                         severity='warning')
            else:
                close = [n for n in FIELDS['interp']['types'] if near(word, n)]
                self.say('I1', None, f'{script}: {word}',  # rule:I1
                         f'{script}, {lines_said}: the game has no command {word}, so it skips '
                         + ('it' if len(at) == 1 else 'them') + (f' (did you mean {close[0]}?)' if close else '')
                         + '.', severity='warning')
        if depth:
            self.say('I7', None, f'{script} line {depth[-1]}',  # rule:I7
                     f'{script} line {depth[-1]}: this if has no endif, so when its condition fails the game skips '
                     'the rest of the script.', severity='warning')


def model_name(file):
    """mech_<mech>.flt.json: (mech, '' or '_1' or '_hud'); any other .flt model: ('', 'other'); else None."""
    m = re.match(r'(?:.*[/\\])?mech_([A-Za-z0-9]+?)(_1|_hud)?\.flt(?:\.json)?$', file, re.I)
    if m:
        return m.group(1).lower(), (m.group(2) or '').lower()
    return ('', 'other') if re.search(r'\.flt(?:\.json)?$', file, re.I) else None


MISSION_FILES = {'targets': Targets, 'aiv': Aiv, 'detail': Detail}


def reader_kind(file):
    """What a file is to this check, by its name: 'model', 'sounds', 'turrets', 'targets', 'aiv', 'detail', 'interp',
    'meta' (a metadata.json: the anim export's names), 'region', 'skip' (another reader file) or 'dfn'."""
    base = base_of(file).lower()
    if model_name(file):
        return 'model'
    if base.startswith('sounds'):
        return 'sounds'
    if base.startswith('aiturrets') and base.endswith('.json'):
        return 'turrets'
    for kind in ('targets', 'aiv', 'detail', 'interp'):
        if base.startswith(kind) and base.endswith('.json'):
            return kind
    if base == 'metadata.json':
        return 'meta'
    if base.startswith('reg_') and base.endswith('.zrd.json'):
        return 'region'
    if base == 'manifest.json' or (base.endswith('.zrd.json') and not base.startswith('dfn_')):
        return 'skip'
    return 'dfn'


def mech_name(file):
    """dfn_<mech>.zrd.json's mech, lower case; else the file's name without its last extension."""
    m = re.match(r'(?:.*[/\\])?dfn_([A-Za-z0-9_]+?)(?:\.zrd)?\.json$', file, re.I)
    if m:
        return m.group(1).lower()
    base = re.split(r'[/\\]', file)[-1]
    dot = base.rfind('.')
    return base[:dot] if dot > 0 else base


def message_names(dll):
    """Mech3Msg.dll's message names (patch_weapons.message_names), or the reason it can't be read."""
    if dll[:2] != b'MZ' or len(dll) < 0x40 or dll[int.from_bytes(dll[0x3c:0x40], 'little'):][:4] != b'PE\0\0':
        return None, 'it isn\'t a Windows DLL'
    try:
        names = pw.message_names(dll)
    except IndexError:
        return None, 'its names can\'t be read'
    if not names:
        return None, 'it has no message names (no ZLocGetID table), so it isn\'t a Mech3Msg.dll'
    return names, None


def check_messages(files, dll, out, summary):
    """Every message name (a string starting MSG_, any case) in the reader files against the DLL's: the game looks one
    up by its exact name, and shows the name itself where its text belongs when the DLL lacks it (zutl::localize).
    One report per name and file, at its first line."""
    names, why = message_names(dll)
    if why:
        problem(out, 'D0', 'Mech3Msg.dll', None, None,  # rule:D0
                f'Mech3Msg.dll can\'t be checked: {why}. The message names were not checked.')
        return
    folded = {}
    for n in names:
        folded.setdefault(n.lower(), n)
    for file in sorted(files):
        if reader_kind(file) in ('model', 'meta', 'interp'):
            continue
        try:
            root = parse_json(files[file])
        except JsonError:
            continue  # the file's own check says so, where it has one
        seen = {}
        stack = [root]
        while stack:
            node = stack.pop()
            if node.kind == 'list':
                stack.extend(reversed(node.value))
            elif node.kind == 'str' and node.value[:4].upper() == 'MSG_':
                summary['messages'] += 1
                if node.value not in names:
                    seen.setdefault(node.value, []).append(node.line)
        for name in seen:  # in the file's order
            lines = seen[name]
            more = f' It is used {len(lines)} times in this file.' if len(lines) > 1 else ''
            near = folded.get(name.lower())
            hint = f' The DLL has {near}: the game matches capitals exactly.' if near else ''
            problem(out, 'D3', file, lines[0], name,  # rule:D3
                    f'{name} isn\'t in this Mech3Msg.dll, so the game shows "{name}" itself where its text '
                    f'belongs.{hint}{more} Check against the Mech3Msg.dll you play with.', severity='warning')


def check(files, rows_text=None, dll=None):
    """files: {file name: text}; dll: Mech3Msg.dll's bytes, or None. Returns (problems, summary)."""
    out = []
    weapons = {w.lower(): tech for w, tech in zip(FIELDS['weapons'], FIELDS['techs'])}
    if rows_text is not None:
        weapons.update({row['name'].lower(): row['tech'] for row in check_rows(rows_text, out)})
    summary = {'mechs': 0, 'loadouts': 0, 'weapons': 0, 'models': 0, 'sets': 0, 'sounds': 0, 'groups': 0,
               'turrets': 0, 'targets': 0, 'vehicles': 0, 'orders': 0, 'settings': 0, 'scripts': 0, 'messages': 0}
    mechs, models = {}, {}
    anims, regions = None, {}
    for file in sorted(files):
        kind = reader_kind(file)
        if kind == 'meta':
            try:
                meta = json.loads(files[file])
            except ValueError:
                meta = None
            if isinstance(meta, dict) and isinstance(meta.get('anim_def_names'), list):
                anims = (anims or set()) | {a for a in meta['anim_def_names'] if isinstance(a, str)}
        elif kind == 'region':
            regions.setdefault(folder_of(file), set()).add(base_of(file)[:-len('.zrd.json')])
    for file in sorted(files):
        kind = reader_kind(file)
        if kind in ('meta', 'region', 'skip'):
            continue
        if kind == 'interp':
            summary['scripts'] += Scripts(file, 'interp', out).check(files[file])
            continue
        if kind == 'turrets':
            try:
                root = parse_json(files[file])
            except JsonError as e:
                problem(out, 'T0', file, e.line, None,  # rule:T0
                        f'This isn\'t valid JSON at line {e.line}, column {e.column}: {e.what}.')
                continue
            summary['turrets'] += Turrets(file, 'turrets', out).check(root)
            continue
        if kind in MISSION_FILES:
            if kind == 'targets':
                checker = Targets(file, out, anims)
            elif kind == 'aiv':
                checker = Aiv(file, out, regions.get(folder_of(file)))
            else:
                checker = Detail(file, 'detail', out)
            try:
                root = parse_json(files[file])
            except JsonError as e:
                problem(out, {'targets': 'O0', 'aiv': 'V0', 'detail': 'E0'}[kind], file, e.line, None,  # rule:O0
                        f'This isn\'t valid JSON at line {e.line}, column {e.column}: {e.what}.')
                continue
            n = checker.check(root)
            summary[{'targets': 'targets', 'aiv': 'vehicles', 'detail': 'settings'}[kind]] += n
            if kind == 'aiv':
                summary['orders'] += checker.orders
            continue
        named = model_name(file)
        if named:
            if named[1] not in ('_hud', 'other'):  # the cockpit's model, the mech lab's: not the mech's build
                models.setdefault(named[0], {})[named[1]] = file
            continue
        if kind == 'sounds':
            sounds = Sounds(file, out)
            try:
                root = parse_json(files[file])
            except JsonError as e:
                problem(out, 'A0', file, e.line, None,  # rule:A0
                        f'This isn\'t valid JSON at line {e.line}, column {e.column}: {e.what}.')
                continue
            sounds.check(root)
            for k, v in sounds.summary.items():
                summary[k] += v
            continue
        mech = Mech(file, mech_name(file), out, weapons)
        try:
            root = parse_json(files[file])
        except JsonError as e:
            problem(out, 'M0', file, e.line, mech.name,  # rule:M0
                    f'This isn\'t valid JSON at line {e.line}, column {e.column}: {e.what}.')
            continue
        mech.check(root)
        mechs[mech.name] = mech
        summary['mechs'] += 1
        configs = game_find(root, 'configurations')
        if configs and configs[1] is not None and configs[1].kind == 'list':
            bodies = configs[1].value[1::2]
            summary['loadouts'] += len(bodies)
            for b in bodies:
                w = game_find(b, 'weapons') if b.kind == 'list' else None
                if w and w[1] is not None and w[1].kind == 'list':
                    summary['weapons'] += len(w[1].value)
    for name in sorted(models):
        trees = {}
        for kind, file in sorted(models[name].items()):
            try:
                tree = Tree(json.loads(files[file]))
            except ValueError:
                tree = None
            if tree is None or not tree.ok:
                problem(out, 'L0', file, None, name,  # rule:L0
                        f'{name}: this isn\'t a mechlib model as unzbd writes it (valid JSON with a "nodes" list), so '
                        'it isn\'t checked.')
                continue
            trees[kind] = (tree, file)
        if not trees:
            continue
        summary['models'] += 1
        main, main_file = trees.get('', (None, None))
        low, low_file = trees.get('_1', (None, None))
        Model(main_file or low_file, name, out).check(main, main_file, low, low_file, mechs.get(name))
    if dll is not None:
        check_messages(files, dll, out, summary)
    mark_stock(out)
    return out, summary


def mark_stock(out):
    """The game's own files raise these too: say so, so a modder knows they aren't theirs."""
    for p in out:
        base = '' if p['file'] is None else re.split(r'[/\\]', p['file'])[-1]
        if f'{p["code"]} {base} {p["where"]}' in FIELDS['stock_notes']:
            p['stock'], p['severity'] = True, 'note'


def read_text(path):
    text = path.read_bytes().decode('utf-8', 'replace')
    return text[1:] if text.startswith('﻿') else text


def main(argv=None):
    parser = argparse.ArgumentParser(description='Checks mech definitions, sounds and mission files (from unzbd).')
    parser.add_argument('dfn', type=Path, nargs='+',
                        help='dfn_<mech>.zrd.json, sounds.zrd.json, mechlib\'s mech_<mech>(_1).flt.json, a mission\'s '
                             'targets.zrd.json and aiv.zrd.json (with its reg_*.zrd.json), anim\'s metadata.json, '
                             'detail.zrd.json and interp.json; any other reader file (*.zrd.json) for its message '
                             'names')
    parser.add_argument('--rows', type=Path, help='weapon-rows.txt, when a mod adds weapons')
    parser.add_argument('--msg-dll', type=Path, help='the Mech3Msg.dll you play with, to check the message names')
    parser.add_argument('--json', action='store_true', help='print the problems as JSON')
    args = parser.parse_args(argv)
    try:
        files = {str(p): read_text(p) for p in args.dfn}
        problems, summary = check(files, read_text(args.rows) if args.rows else None,
                                  args.msg_dll.read_bytes() if args.msg_dll else None)
    except OSError as e:
        print(f'refused: {e}', file=sys.stderr)
        return 2
    if args.json:
        print(json.dumps({'problems': problems, 'summary': summary}, indent=1))
    else:
        for p in problems:
            where = p['file'] + (f' line {p["line"]}' if p['line'] else '')
            print(f'{p["severity"]} {p["code"]} {where}: {p["text"]}' + (' (also in the stock game)' if p.get('stock') else ''))
        errors = sum(p['severity'] == 'error' for p in problems)
        print(f'{errors} {plural(errors, "problem", "problems")}; ' +
              ', '.join(f'{v} {"message names" if k == "messages" else k}' for k, v in summary.items() if v))
    return 1 if any(p['severity'] == 'error' for p in problems) else 0


if __name__ == '__main__':
    sys.exit(main())
