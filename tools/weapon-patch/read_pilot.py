#!/usr/bin/env python3
"""A MechWarrior 3 pilot file (pilots/<name>.mw3, the original game's 1.2) as JSON.

    python read_pilot.py Name.mw3 [--rows weapon-rows.txt] [--out Name.json]

Shows what the game keeps of a pilot: the training, multiplayer, Instant Action and mech lab records, then each saved
campaign game with the player's mech and loadout, the store of mechs and parts, and the lancemates. Every number that
stands for something has its name beside it. --rows names the weapons a mod adds. It only reads: the pilot file is never
changed. The file's layout is docs/pilot.md's; web/pilot-read.js is the same reader for the page (test_pilot_read.py).
Needs Python 3.
"""
import argparse
import json
import math
import re
import struct
import sys
from pathlib import Path

from patch_weapons import Refused, parse_rows

VERSION, PM_VERSION = 47, 62
MECHS = ('annihilator avatar blackhawk bushwacker cauldron champion daishi elemental firefly madcat orion owens puma '
         'shadowcat strider sunder supernova thor vulture').split()
WEAPONS = ('AC2 AC5 AC10 AC20 ERLaser_Small ERLaser_Medium ERLaser_Large ERPPC Flamer GaussRifle Laser_Small Laser_Medium '
           'Laser_Large LB2XAC LB5XAC LB10XAC LB20XAC LRM5 LRM10 LRM15 LRM20 MGUN NARC PulseLaser_Small PulseLaser_Medium '
           'PulseLaser_Large SRM2 SRM4 SRM6 StreakSRM2 StreakSRM4 StreakSRM6 TAG UltraAC2 UltraAC5 UltraAC10 '
           'UltraAC20').split()
EQUIPMENT = 'ams armor armorff fcs bap case c3 c3slave ecm sink dsink jjets masc tag tc'.split()
PARTS = 'torso larm rarm lthigh rthigh head ltorso rtorso lhand rhand lcalf rcalf lfoot rfoot hip'.split()
ARMOR = 'torso ltorso rtorso torso_rear ltorso_rear rtorso_rear head larm rarm lleg rleg'.split()
TECHS = {1: 'clan', 2: 'sphere', 3: 'any'}
KINDS = ('mech', 'weapon', 'ammo', 'equipment', 'engine')
ITEM_LEAST, SLOT_LEAST, CAMPAIGN_LEAST = 20, 16, 77  # bytes


def float32(x):
    """The shortest number that is the same 32-bit float."""
    if math.isnan(x):
        return 'NaN'
    if math.isinf(x):
        return 'Infinity' if x > 0 else '-Infinity'
    for n in range(1, 10):
        v = float(f'{x:.{n}g}')
        try:
            if struct.unpack('<f', struct.pack('<f', v))[0] == x:
                return int(v) if v == int(v) and abs(v) < 1e21 else v
        except OverflowError:
            pass
    return x


def pick(names, i):
    return names[i] if 0 <= i < len(names) else None


def other_file(data):
    """What a file is when it isn't a pilot's, from its end; None when that says nothing."""
    n = len(data)
    if n >= 8 and struct.unpack_from('<I', data, n - 8)[0] == 1:
        count = struct.unpack_from('<I', data, n - 4)[0]
        table = n - 8 - count * 148
        if count > 0 and table >= 0:
            for i in range(count):
                name = data[table + i * 148 + 8:table + i * 148 + 72].split(b'\0')[0]
                if name == b'zSaveHeader':
                    return ("This is a saved mission from the pilots\\games folder: it holds the state of the world's "
                            "animations, not the pilot. Give the file with the pilot's name from the pilots folder itself.")
                if name == b'version':
                    return ("This is a mech's saved loadouts from the configs folder, not a pilot. Give a file from the "
                            'pilots folder.')
    return None


class Reader:
    def __init__(self, data, rows):
        self.data, self.at, self.where = data, 0, 'the header'
        self.rows, self.unnamed = rows, set()

    def take(self, fmt, n):
        if self.at + n > len(self.data):
            raise Refused(f'The file ends too early, at byte {len(self.data)}, in {self.where}. It is damaged or not a '
                          'whole pilot file.')
        v, = struct.unpack_from(fmt, self.data, self.at)
        self.at += n
        return v

    def u32(self):
        return self.take('<I', 4)

    def i32(self):
        return self.take('<i', 4)

    def f32(self):
        return float32(self.take('<f', 4))

    def u8(self):
        return self.take('<B', 1)

    def yes(self):
        v = self.u8()
        return bool(v) if v < 2 else v

    def count(self, least, what):
        n = self.u32()
        if n * least > len(self.data) - self.at:
            raise Refused(f'Byte {self.at - 4} says {n} {what} follow, in {self.where}, more than the file has room for. '
                          'It is damaged or not a pilot file.')
        return n

    def text(self):
        n = self.count(1, 'letters')
        raw = self.data[self.at:self.at + n]
        self.at += n
        return ''.join(bytes([b]).decode('cp1252') if b not in (0x81, 0x8d, 0x8f, 0x90, 0x9d) else chr(b) for b in raw)

    def mech(self, v):
        return 'none' if v in (-1, 19) else pick(MECHS, v) or 'unknown'

    def weapon(self, v):
        name = pick(WEAPONS, v) or pick(self.rows or [], v - len(WEAPONS))
        if not name:
            self.unnamed.add(v)
        return name or 'unknown'

    def tech(self):
        v = self.i32()
        return TECHS.get(v, v)

    @staticmethod
    def rating(v):
        return 10 + 5 * v if 0 <= v < 79 else 'unknown'

    def item(self):
        start, kind = self.at, self.u32()
        if kind >= len(KINDS):
            raise Refused(f"Byte {start}, in {self.where}, should start a mech or a part, and doesn't. The file is "
                          'damaged or not a pilot file.')
        n, number, place, group = self.i32(), self.i32(), self.i32(), self.i32()
        out = {'kind': KINDS[kind]}
        if kind == 4:
            out['rating'] = self.rating(number)
        else:
            out['name'] = (self.mech(number) if kind == 0 else self.weapon(number) if kind < 3 else
                           pick(EQUIPMENT, number) or 'unknown')
        out['number'] = number
        out['count'] = n
        if kind == 1:
            out['firepoint_number'] = place
            out['weapon_group'] = group + 1
        else:
            out['part'] = pick(PARTS, place - 1) or 'none'
            if place != -1 and out['part'] == 'none':
                out['part_number'] = place
            if group:
                out['weapon_group'] = group + 1
        if kind in (1, 3):
            out['tech'] = self.tech()
        if kind == 4:
            out['xl'] = self.yes()
        return out

    def items(self):
        return [self.item() for _ in range(self.count(ITEM_LEAST, 'mechs and parts'))]

    def loadout(self):
        out = {'name': self.text(), 'items': self.items()}
        m = self.i32()
        out['mech'], out['mech_number'] = self.mech(m), m
        g70 = self.u32()
        out['turn_rate'] = self.f32()
        g78 = self.u32()
        out['acceleration'] = self.f32()
        out['deceleration'] = self.f32()
        out['turn_acceleration'] = self.f32()
        out['endo_steel'] = self.yes()
        out['checksum'] = self.u32()
        b1d = self.u8()
        out['modified'] = self.yes()
        out['armor_tons'] = self.f32()
        out['armor_tech'] = self.tech()
        out['ferro_fibrous'] = self.yes()
        out['armor_points'] = {p: self.i32() for p in ARMOR}
        e = self.i32()
        out['engine_rating'], out['engine_number'] = self.rating(e), e
        out['engine_xl'] = self.yes()
        out['heat_sink_tech'] = self.tech()
        out['heat_sinks'] = self.i32()
        out['double_heat_sinks'] = self.yes()
        out['unknown'] = [g70, g78, b1d]
        return out

    def slot(self):
        m, record, skin, has = self.i32(), self.i32(), self.i32(), self.u32()
        return {'mech': self.mech(m), 'mech_number': m, 'skin_number': skin, 'record_number': record,
                'loadout': self.loadout() if has else None}

    def head(self):
        return {'player': self.slot(), 'store': self.items()}


def read(data, name='pilot.mw3', rows=None):
    """The pilot file's bytes as the object shown as JSON; `rows`, the names of a mod's added weapons, or None."""
    name = re.sub(r'^.*[\\/]', '', str(name))
    pilot = re.sub(r'\.mw3$', '', name, flags=re.I)
    if len(data) < 12:
        raise Refused("This isn't a pilot file: it's too short.")
    r = Reader(data, rows)
    first, version, _ = r.u32(), r.u32(), r.u32()  # the third word is never checked
    if first != 1 or version != VERSION:
        other = other_file(data)
        if other:
            raise Refused(other)
        if first == 1 and version == PM_VERSION:
            raise Refused("This is a Pirate's Moon pilot. This tool reads MechWarrior 3's pilots.")
        raise Refused(f"This isn't a MechWarrior 3 pilot file: those start with 1 and 47, and this one starts with {first} "
                      f'and {version}.')
    out = {'pilot': pilot, 'file_version': version}

    r.where = 'the training record'
    g = r.head()
    g['mission_chosen'] = r.i32()
    g['missions_passed'] = [r.yes() for _ in range(4)]
    out['training'] = g

    r.where = 'the multiplayer record'
    g = r.head()
    g['kills'], g['deaths'], g['kills_to_win'], g['minutes'] = r.i32(), r.i32(), r.i32(), r.f32()
    unknown = [r.u8(), r.u8(), r.u8()]
    g['mobile_field_base'] = r.yes()
    g['world_folder_number'], g['world_number'] = r.i32(), r.i32()
    unknown.append(r.u8())
    g['tons'] = r.i32()
    g['unknown'] = unknown
    out['multiplayer'] = g

    r.where = 'the Instant Action record'
    g = r.head()
    for k in ('player_kills', 'lancemate_kills', 'enemy_kills', 'attack_wins', 'attack_losses', 'defend_wins',
              'defend_losses', 'best_progression_wave'):
        g[k] = r.i32()
    s = {k: r.i32() for k in ('world_row', 'scenario_row', 'wave_row')}
    s['ally_rows'] = [r.i32() for _ in range(5)]
    s['enemy_rows'] = [{'mech_row': r.i32(), 'loadout_row': r.i32()} for _ in range(6)]
    g['last_choices'] = s
    out['instant_action'] = g

    r.where = 'the mech lab record'
    out['mech_lab'] = r.head()

    r.where = 'the saved campaign games'
    games = r.count(CAMPAIGN_LEAST, 'saved campaign games')
    saved = []
    for i in range(games):
        r.where = f'saved campaign game {i + 1} of {games}'
        h = r.head()
        op, mission = r.i32(), r.i32()
        c = {'game': f'Op {op}, Mission {mission}', 'operation': op, 'mission': mission,
             'world_file': f'pilots\\games\\{pilot}{op:02d}{mission:02d}.mw3', **h}
        b38 = r.u8()
        c['field_bases'], c['field_bases_at_mission_start'], c['score'] = r.i32(), r.i32(), r.i32()
        c['mechs_destroyed'] = [r.i32() for _ in range(4)]  # the player's, then the lancemates'
        for k in ('salvage_to_choose_from', 'added_after_a_win', 'returned_after_the_mission',
                  'returned_from_lost_field_bases'):
            c[k] = r.items()
        c['lancemates'] = [r.slot() for _ in range(r.count(SLOT_LEAST, 'lancemates'))]
        c['unknown'] = [b38]
        saved.append(c)
    out['saved_campaign_games'] = saved

    notes, missing = [], sorted(r.unnamed)
    if missing:
        one = len(missing) == 1
        notes.append(f"Weapon number{'' if one else 's'} {', '.join(map(str, missing))} {'isn' if one else 'aren'}'t the "
                     "game's own. " + (f"The weapon-rows.txt given doesn't name {'it' if one else 'them'} either."
                                       if rows is not None else
                                       f"Add the mod's weapon-rows.txt for the name{'' if one else 's'}."))
    left = len(data) - r.at
    if left:
        notes.append(f"{left} bytes after the pilot's end are left from a longer save. The game never reads them.")
    out['bytes_read'], out['bytes_left_over'], out['notes'] = r.at, left, notes
    return out


def main(argv=None):
    parser = argparse.ArgumentParser(description='A MechWarrior 3 pilot file (pilots/<name>.mw3) as JSON.')
    parser.add_argument('pilot', type=Path, help='the .mw3 file with the pilot\'s name, from the pilots folder')
    parser.add_argument('--rows', type=Path, help='weapon-rows.txt, to name the weapons a mod adds')
    parser.add_argument('--out', type=Path, help='write the JSON to this file (it must not exist yet)')
    args = parser.parse_args(argv)
    try:
        rows = None
        if args.rows:
            try:
                rows = [r['name'] for r in parse_rows(args.rows.read_bytes().decode('utf-8', 'replace').lstrip('\ufeff'))]
            except Refused as e:
                raise Refused(f'weapon-rows.txt, {e}')
        text = json.dumps(read(args.pilot.read_bytes(), args.pilot.name, rows), indent=2, ensure_ascii=not args.out) + '\n'
        if args.out:
            with open(args.out, 'x', encoding='utf-8') as f:
                f.write(text)
        else:
            sys.stdout.write(text)
    except (OSError, Refused) as e:
        print(f'refused: {e}', file=sys.stderr)
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main())
