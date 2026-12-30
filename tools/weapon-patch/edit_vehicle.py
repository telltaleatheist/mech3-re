#!/usr/bin/env python3
"""A new vehicle made from one the game has: a copy of its model and its animations in one world, and its entry in
vehicle.zrd, under a new name with its own health, shown name and weapon.

    edit_vehicle.py --gamez gamez.zip --anim anim.zbd --reader reader.zbd -o DIR bulldog myrmidon
                    [--shown Myrmidon] [--health 40] [--weapon AC5] [--mission readerm2.zbd --beside bulldog_01]

--mission prints the lines that put it in a mission, to paste in the mission's aiv.zrd.json.

gamez.zip is unzbd's zip of the world's gamez.zbd; anim.zbd is that world's, reader.zbd the one in the game's zbd
folder itself. DIR gets gamez.zip (for rezbd), anim.zbd, reader.zbd and what-was-changed.txt. For another world, run it
again on that world's gamez and anim with the reader.zbd the first run gave.

make_vehicle takes parsed files and bytes and does no file reading or writing: the page's web/vehicle-edit.js is the
same code in JavaScript, held to the same output by test_vehicle_edit.py. It checks everything first and changes
nothing when it refuses (EditError). The formats and the reasons: docs/anim.md, docs/vehicles.md (A new vehicle).
Standard library only.
"""
import argparse
import copy
import json
import math
import re
import struct
import sys
import zipfile
from pathlib import Path

import check_gamez
import edit_gamez
import reader_zbd as rz
from edit_gamez import EditError, cls_of
from reader_zbd import FLOAT, LIST, STRING

NAME_MAX = 16  # the exe's 20 bytes for a vehicle's whole name, less "_01" and the zero (0x0049fb90)
WEAPON_ROOM = 20  # the exe's buffer for the weapon's name (0x004af2a0)
SPECIAL = {'mobilehq': 'the game has its own code for the mobile field base, which a copy wouldn\'t get',
           'stealth': 'it has no model'}
MECHS = ('annihilator', 'avatar', 'blackhawk', 'bushwacker', 'cauldron', 'champion', 'daishi', 'elemental', 'firefly',
         'madcat', 'orion', 'owens', 'puma', 'shadowcat', 'strider', 'sunder', 'supernova', 'thor', 'vulture')
# The parts whose names other animations look for in the whole world, newest node first (0x00509640).
PARTS = ('destroyed', 'dbase', 'part01', 'part02', 'part03', 'part04', 'part05')

# anim.zbd (docs/anim.md): a definition's lists, as (the count's offset in it, an item's size).
ANIM_MAGIC, ANIM_VERSION, DEF, SEQ = 0x08170616, 39, 0x13c, 0x40
LISTS = ((0x109, 0x60), (0x10a, 0x28), (0x10b, 0x2c), (0x10c, 0x2c), (0x10d, 0x2c), (0x10e, 0x24), (0x10f, 0x24),
         (0x110, 0x30), (0x112, 0x48))
ANIM_NAME, ANIM_NODE, ANIM_ROOT, ANIM_NAMES = 0x00, 0x20, 0x44, 32


# ---- anim.zbd ----

def text_at(b, at):
    return bytes(b[at:at + ANIM_NAMES]).split(b'\0')[0].decode('latin-1')


def read_anim(b):
    """{'head', 'defs', 'tail'}: the bytes before the definitions, each definition's own bytes, the bytes after."""
    if len(b) < 12 or struct.unpack_from('<I', b)[0] != ANIM_MAGIC:
        raise EditError('This isn\'t an anim.zbd.')
    if struct.unpack_from('<I', b, 4)[0] != ANIM_VERSION:
        raise EditError('This isn\'t MechWarrior 3\'s anim.zbd (another version of the file).')
    short = EditError('This anim.zbd is cut short.')
    at = 12 + struct.unpack_from('<I', b, 8)[0] * 0x54 + 0x44
    if at > len(b):
        raise short
    head, defs = bytes(b[:at]), []
    for _ in range(struct.unpack_from('<h', b, at - 0x3a)[0]):
        start = at
        at += DEF
        if at > len(b):
            raise short
        d = b[start:at]
        at += sum(d[c] * size for c, size in LISTS)
        for _ in range(1 + d[0x108]):
            if at + SEQ > len(b):
                raise short
            at += SEQ + max(struct.unpack_from('<i', b, at + 0x3c)[0], 0)
        if at > len(b):
            raise short
        defs.append(bytes(b[start:at]))
    return {'head': head, 'defs': defs, 'tail': bytes(b[at:])}


def write_anim(a):
    head = bytearray(a['head'])
    struct.pack_into('<h', head, len(head) - 0x3a, len(a['defs']))
    return bytes(head) + b''.join(a['defs']) + a['tail']


def copy_def(d, names):
    """A definition with its name, node, root and the parts it lists renamed by `names`. Its pointers stay: the load
    replaces every one (0x0050a0e0)."""
    out = bytearray(d)

    def rename(at, table):
        n = text_at(out, at)
        if n in table:
            out[at:at + ANIM_NAMES] = table[n].encode('ascii').ljust(ANIM_NAMES, b'\0')
    rename(ANIM_NAME, names['anims'])
    rename(ANIM_NODE, names['nodes'])
    rename(ANIM_ROOT, names['nodes'])
    at = DEF
    for c, size in LISTS[:2]:
        for _ in range(d[c]):
            rename(at, names['nodes'])
            at += size
    return bytes(out)


# ---- the .zrd files ----

def pairs(tree):
    """vehicle.zrd's list of names, each with its list."""
    v = tree
    if v[0] == LIST and v[1] and v[1][0][0] == LIST:
        v = v[1][0]
    return v[1] if v[0] == LIST else []


def value_of(items, key):
    for i in range(len(items) - 1):
        if items[i] == [STRING, key]:
            return items[i + 1]
    return None


def find(tree, key):
    """The reader's find (0x005569e0): depth first, in order; the value after the key, or None."""
    items = tree[1]
    for i, v in enumerate(items):
        if v[0] == LIST:
            got = find(v, key)
            if got is not None:
                return got
        elif v == [STRING, key]:
            return items[i + 1] if i + 1 < len(items) else None
    return None


def words(tree, out):
    for v in tree[1]:
        if v[0] == LIST:
            words(v, out)
        elif v[0] == STRING:
            out.add(v[1])
    return out


def open_reader(b):
    """{'archive', 'trees': {name: tree}} of the game's zbd/reader.zbd."""
    try:
        a = rz.read_archive(b)
        got = {e['name'].lower(): e for e in a['entries']}
        trees = {n: rz.read_zrd(got[n.lower()]['data']) for n in ('vehicle.zrd', 'weapons.zrd', 'aiTurrets.zrd')
                 if n.lower() in got}
    except rz.ReaderError as e:
        raise EditError(f'This reader.zbd can\'t be read: {e}')
    if 'vehicle.zrd' not in trees:
        raise EditError('This reader.zbd has no vehicle.zrd. The vehicles are in the reader.zbd in the game\'s zbd folder '
                        'itself, not in a world\'s folder (c1, c2, ...).')
    return {'archive': a, 'trees': trees}


def put_file(archive, name, tree):
    """The archive's bytes with one file's tree written in."""
    entries = [dict(e, data=rz.write_zrd(tree)) if e['name'].lower() == name.lower() else e
               for e in archive['entries']]
    return rz.write_archive({'entries': entries, 'gap': archive['gap']})


def weapon_list(reader):
    """[name, is a beam] for each weapon of weapons.zrd, in its order."""
    t = reader['trees'].get('weapons.zrd')
    b = find(t, 'BALLISTICS') if t else None
    if not b or b[0] != LIST:
        return []
    k = b[1]
    return [[k[i][1], any(x == [STRING, 'BEAM'] for x in k[i + 1][1])] for i in range(0, len(k) - 1, 2)
            if k[i][0] == STRING and k[i + 1][0] == LIST]


def turret_names(reader):
    t = reader['trees'].get('aiTurrets.zrd')
    v = find(t, 'TURRET') if t else None
    return [x[1] for x in v[1][::2] if x[0] == STRING] if v and v[0] == LIST else []


def settings_of(entry):
    """A vehicle's common_mode, and its health, shown name and weapons as they stand."""
    cm = value_of(entry[1], 'common_mode')
    if not cm or cm[0] != LIST:
        return None

    def first(key):
        v = value_of(cm[1], key)
        return v[1][0] if v and v[0] == LIST and v[1] else None
    hp, shown, motion, w = first('health'), first('name'), first('motion_anim'), value_of(cm[1], 'weapons')
    guns = [x for x in w[1] if x[0] == LIST and x[1] and x[1][0][0] == STRING] if w and w[0] == LIST else []
    return {'cm': cm, 'health': hp, 'shown': shown, 'motion': motion, 'guns': guns}


# ---- which vehicles, which names ----

def vehicle_types(world, reader):
    """The vehicles this world can copy: [{'type', 'shown', 'health', 'weapon'}]; weapon is None for an unarmed one."""
    out, k = [], pairs(reader['trees']['vehicle.zrd'])
    names = {n['name'] for n in world['nodes'] if cls_of(n) != 'Empty' and not n['parent_indices']}
    for i in range(0, len(k) - 1, 2):
        if k[i][0] != STRING or k[i][1] in SPECIAL or k[i][1] not in names or k[i + 1][0] != LIST:
            continue
        s = settings_of(k[i + 1])
        if s:
            out.append({'type': k[i][1], 'shown': s['shown'][1] if s['shown'] else k[i][1],
                        'health': s['health'][1] if s['health'] else None,
                        'weapon': s['guns'][0][1][0][1] if s['guns'] else None})
    return out


def check_name(name, reader, have):
    """The new vehicle's name, refused with the reason. `have`: vehicle.zrd holds it already (made for another
    world)."""
    if not name:
        raise EditError('Give the new vehicle a name.')
    if not re.fullmatch('[a-z][a-z0-9]*', name):
        raise EditError(f'"{name}": use only small letters and digits, starting with a letter, with no spaces and no _ '
                        '(the game ends a vehicle\'s name at the first _). The name players see is the other box.')
    if len(name) > NAME_MAX:
        raise EditError(f'"{name}" is {len(name)} letters long, and the game has room for {NAME_MAX}.')
    if name in MECHS:
        raise EditError(f'"{name}" is a mech: the game would make the mech instead. Pick another name.')
    if name in ('player', 'stealth') or name.startswith('mobilehq'):
        raise EditError(f'"{name}" means something else to the game. Pick another name.')
    if not have and name in words(reader['trees']['vehicle.zrd'], set()):
        raise EditError(f'"{name}" is already a word in vehicle.zrd, so the game would find that instead. Pick another '
                        'name.')
    for t in turret_names(reader):
        if name.startswith(t):
            raise EditError(f'aiTurrets.zrd has a turret named {t}, and the game makes a turret of everything whose name '
                            'starts with that. Pick another name.')


# ---- the operation ----

def make_vehicle(world, known, anim, reader_bytes, source, name, shown=None, health=None, weapon=None):
    """A copy of the vehicle `source` named `name`: its model in `world` (changed in place), its animations in `anim`
    (anim.zbd's bytes) and its entry in vehicle.zrd. `shown`, `health`, `weapon`: None or '' keeps the entry's, or the
    source's when it's new. Returns {'anim', 'reader' (bytes), 'text', 'notes', 'beam', 'type'}."""
    nodes = world['nodes']
    a, reader = read_anim(anim), open_reader(reader_bytes)
    vehicles = reader['trees']['vehicle.zrd']
    if source in SPECIAL:
        raise EditError(f'{source} can\'t be copied: {SPECIAL[source]}.')
    k = pairs(vehicles)
    entry, old = value_of(k, source), value_of(k, name)
    if not entry or entry[0] != LIST or not settings_of(entry):
        raise EditError(f'vehicle.zrd has no vehicle named "{source}".')
    check_name(name, reader, old is not None)
    where = f' in {known}' if known else ''
    roots = [i for i, n in enumerate(nodes) if n['name'] == source and cls_of(n) != 'Empty' and not n['parent_indices']]
    if not roots:
        raise EditError(f'This world has no model named {source}. If {source} is a vehicle you made, make it in this world '
                        'first, or copy the vehicle it was made from.')
    if len(roots) > 1:
        raise EditError(f'This world has {len(roots)} models named {source}, so it isn\'t clear which one to copy.')
    if any(n['name'] == name for n in nodes):
        raise EditError(f'This world already has something named {name}. If it\'s the vehicle you made before, start again '
                        'from the files you had before making it; if not, pick another name.')
    have = {n['name'] for n in nodes}
    lost = {text_at(d, ANIM_NODE) for d in a['defs'][1:]} - have
    if len(lost) > 20:
        raise EditError(f'This anim.zbd isn\'t from the same world as the gamez.zbd: {len(lost)} of the things it moves '
                        'aren\'t there. Take both from the same folder (c1, c2, ...).')
    made_names = {text_at(d, ANIM_NAME) for d in a['defs']}
    mine = [d for d in a['defs'] if text_at(d, ANIM_NODE) == source]
    if source not in [text_at(d, ANIM_NAME) for d in mine]:
        raise EditError(f'This anim.zbd has no animation named {source}, the one that shows its wreck.')
    anims = {}
    for d in mine:
        n = text_at(d, ANIM_NAME)
        if n != source and not n.startswith(source + '_'):
            raise EditError(f'{source}\'s animation {n} isn\'t named after it ({source} or {source}_...), so its copy '
                            'can\'t be named.')
        anims[n] = name + n[len(source):]
    s = settings_of(entry)
    want = None
    if s['motion']:
        if s['motion'][1] not in anims:
            raise EditError(f'{source} moves with the animation {s["motion"][1]}, which isn\'t one of its own in this '
                            'anim.zbd.')
        want = anims[s['motion'][1]]
    new = copy.deepcopy(old if old is not None else entry)
    t = settings_of(new)
    if old is not None:
        if not t or (t['motion'][1] if t['motion'] else None) != want:
            raise EditError(f'vehicle.zrd already has a {name} that wasn\'t made from {source}. Pick another name, or copy '
                            'the vehicle it was made from.')
    order = edit_gamez.plan_copy(world, roots[0], name)[1]
    parts = {}
    for i in order[1:]:
        n = nodes[i]['name']
        base = n[:-len(source) - 1] if n.endswith('_' + source) else n
        if base in PARTS:
            parts[n] = f'{base}_{name}'
    for new_part in list(parts.values()) + list(anims.values()):
        if len(new_part) >= ANIM_NAMES or len(new_part) > edit_gamez.TABLE['node_name']:
            raise EditError(f'"{new_part}" is longer than the file has room for: use a shorter name.')
    for p in parts.values():
        if p in have:
            raise EditError(f'This world already has a part named {p}. Pick another name.')
    for n in anims.values():
        if n in made_names:
            raise EditError(f'This anim.zbd already has an animation named {n}. Pick another name, or start again from the '
                            'files you had before.')
    if len(a['defs']) + len(mine) > 0x7fff:
        raise EditError('This anim.zbd is full.')

    # the entry's settings
    if shown:
        if not check_gamez.ascii_only(shown) or len(shown) > 31 or '"' in shown:
            raise EditError(f'"{shown}": the name players see can have up to 31 plain letters (no accents or quotes).')
    if health is not None and not (isinstance(health, (int, float)) and math.isfinite(health) and 0 < health <= 1e6):
        raise EditError('The health is a number above 0.')
    if weapon:
        if not t['guns']:
            raise EditError(f'{source} carries no weapon, so its copy can\'t be given one.')
        kinds = dict((w[0], w[1]) for w in weapon_list(reader))
        if weapon not in kinds:
            raise EditError(f'This reader.zbd has no weapon named "{weapon}" (capitals count).')
        if len(weapon) >= WEAPON_ROOM:
            raise EditError(f'"{weapon}" is {len(weapon)} letters long, and a vehicle\'s weapon can have {WEAPON_ROOM - 1}.')
    if t['motion']:
        t['motion'][1] = want
    if shown or old is None:
        value = [LIST, [[STRING, shown or name[0].upper() + name[1:]]]]
        if t['shown']:
            t['shown'][1] = value[1][0][1]
        else:
            t['cm'][1] += [[STRING, 'name'], value]
    if health is not None:
        if t['health']:
            t['health'][:] = [FLOAT, health]
        else:
            t['cm'][1] += [[STRING, 'health'], [LIST, [[FLOAT, health]]]]
    if weapon:
        for g in t['guns']:
            g[1][0][1] = weapon
    t = settings_of(new)
    gun = t['guns'][0][1][0][1] if t['guns'] else None
    beam = any(w == [g[1][0][1], True] for g in t['guns'] for w in weapon_list(reader))

    # everything is checked: the model
    r = edit_gamez.apply_copy(world, roots[0], name, order)
    for i in order[1:]:
        n = nodes[r['map'][i]]
        if n['name'] in parts:
            n['name'] = parts[n['name']]
    a['defs'] += [copy_def(d, {'anims': anims, 'nodes': dict(parts, **{source: name})}) for d in mine]
    if old is None:
        k += [[STRING, name], new]
    else:
        old[1][:] = new[1]
    out = put_file(reader['archive'], 'vehicle.zrd', vehicles)
    first, last = r['map'][roots[0]], len(nodes) - 1
    hp = t['health'][1] if t['health'] else None
    lines = [f'A new vehicle, {name}, made from {source}{where}.', '',
             f'gamez.zbd: {source}\'s model copied as {name} ({len(order)} parts, nodes {first} to {last}).',
             '  Its wreck\'s parts have their own names (' + ', '.join(parts.values()) + '), so the game\'s other '
             'animations don\'t pick them up.' if parts else '  It has no wreck parts of its own.',
             'anim.zbd: ' + ', '.join(f'{x} copied as {y}' for x, y in anims.items()) + ', at the end of the list.']
    if old is None:
        lines.append(f'reader.zbd: {name} added to vehicle.zrd.')
    elif out == bytes(reader_bytes):
        lines.append(f'reader.zbd: vehicle.zrd already has this {name}; nothing changed.')
    else:
        lines.append(f'reader.zbd: {name} in vehicle.zrd changed.')
    lines.append(f'  Shown as {t["shown"][1] if t["shown"] else name}' + (f', health {plain(hp)}' if hp is not None else '') +
                 (f', weapon {gun}' if gun else ', no weapon') + '.')
    notes = ['Use the three files together: this gamez.zbd without this anim.zbd, or the other way round, gives a vehicle '
             'that doesn\'t work or a mission that doesn\'t load.',
             f'{name} still wears {source}\'s textures: repaint one and both change. To give it its own, put this gamez.zbd '
             'in "Edit a world\'s models" on this page and choose "Give a vehicle its own textures".']
    if beam:
        notes.append(f'{gun} is a beam weapon. The original game crashes when a vehicle fires one, unless weapon patch '
                     '1.7.0 or later is installed. Our rebuild doesn\'t need the patch.')
    return {'anim': write_anim(a), 'reader': out, 'text': '\n'.join(lines + [''] + notes) + '\n', 'notes': notes,
            'beam': beam, 'type': name, 'map': r['map']}


# ---- a mission's vehicles ----

ROOM = 30.0  # meters between a new vehicle and every other one: nearer, they push each other's way aside (ai.md 17.4)
ENTITY_MAX = 19  # aiv.zrd's names: 20 bytes (0x0049fb90)


def open_mission(b):
    """{'archive', 'tree', 'records': [[name, record]]} of a world's readerm<n>.zbd."""
    try:
        a = rz.read_archive(b)
        got = [e for e in a['entries'] if e['name'].lower() == 'aiv.zrd']
        tree = rz.read_zrd(got[0]['data']) if got else None
    except rz.ReaderError as e:
        raise EditError(f'This mission file can\'t be read: {e}')
    if not tree:
        raise EditError('This file has no aiv.zrd, the list of a mission\'s vehicles. The missions are the readerm1.zbd, '
                        'readerm2.zbd, ... in the world\'s folder.')
    k = pairs(tree)
    return {'archive': a, 'tree': tree, 'records': [[k[i][1], k[i + 1]] for i in range(0, len(k) - 1, 2)
                                                    if k[i][0] == STRING and k[i + 1][0] == LIST]}


def place_of(v):
    """A list of three numbers, or None."""
    return [x[1] for x in v[1]] if v[0] == LIST and len(v[1]) == 3 and all(x[0] != STRING and x[0] != LIST
                                                                          for x in v[1]) else None


def mission_vehicles(mission, reader):
    """The names of the mission's vehicles of vehicle.zrd that drive a route: bulldog_01, ..."""
    k = pairs(reader['trees']['vehicle.zrd'])
    types = {x[1] for x in k[::2] if x[0] == STRING and x[1] not in SPECIAL}
    return [n for n, r in mission['records'] if n.split('_')[0] in types and r[1] and r[1][0][0] == rz.INT and
            len(r[1]) > 1 and place_of(r[1][1])]


def flat(a, b):
    return math.sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[2] - b[2]) * (a[2] - b[2]))


def route_nodes(mission, record):
    """{number: [place, links]}: the nodes with a place of the route a record drives (its first number's net)."""
    f, out = 'net_%02d.zrd' % record[1][0][1], {}
    data = [e['data'] for e in mission['archive']['entries'] if e['name'].lower() == f]
    k = pairs(rz.read_zrd(data[0])) if data else []
    for i in range(len(k) - 1):
        v = k[i + 1][1] if k[i + 1][0] == LIST else []
        if k[i][0] == STRING and re.fullmatch('node_[0-9]+', k[i][1]) and len(v) > 2 and place_of(v[1]):
            out[int(k[i][1][5:])] = [place_of(v[1]), [x[1] for x in v[2][1] if x[0] == rz.INT] if v[2][0] == LIST else []]
    return out


def mission_entry(mission_bytes, reader_bytes, name, beside):
    """The record of one more vehicle, of the type `name`, for a mission's aiv.zrd: a copy of the record `beside` on a
    free node of the same route, with no signals of its own. Returns {'name', 'value' (the record), 'paste', 'text'}."""
    m, reader = open_mission(mission_bytes), open_reader(reader_bytes)
    entry = value_of(pairs(reader['trees']['vehicle.zrd']), name)
    if not entry or entry[0] != LIST or not settings_of(entry):
        raise EditError(f'This reader.zbd has no vehicle named "{name}". Make it first.')
    if beside not in mission_vehicles(m, reader):
        raise EditError(f'This mission has no vehicle named "{beside}" to put it near.')
    have, n = {r[0] for r in m['records']}, 1
    while '%s_%02d' % (name, n) in have:
        n += 1
    called = '%s_%02d' % (name, n)
    if len(called) > ENTITY_MAX:
        raise EditError(f'"{called}" is longer than the game has room for.')
    record = copy.deepcopy(next(r for x, r in m['records'] if x == beside))
    # On a node of the route, as each of the game's own starts, the nearest one free (docs/vehicles.md, In a mission).
    at, best = place_of(record[1][1]), None
    others = [p for p in (place_of(r[1][1]) for _, r in m['records'] if len(r[1]) > 1) if p]
    for p, _ in route_nodes(m, record).values():
        far = flat(p, at)
        if all(flat(p, q) >= ROOM for q in others) and (best is None or far < best[0]):
            best = (far, p)
    if best is None:
        raise EditError(f'The route of {beside} has no free place on it. Pick another vehicle.')
    items = record[1]
    items[1] = [LIST, [[rz.FLOAT, f32(x)] for x in best[1]]]
    # Its triggers (vlist) set the mission's signals, some of them "this one is down": the copy sets none.
    i = next((i for i, x in enumerate(items) if x == [STRING, 'vlist']), len(items))
    del items[i:i + 2]
    shown, pilot = settings_of(entry)['shown'], value_of(items, 'pilot')
    if shown and pilot and pilot[0] == LIST and pilot[1]:
        pilot[1][0] = [STRING, shown[1]]
    return {'name': called, 'value': record, 'paste': json.dumps(called) + ',\n' + rz.zrd_json(record),
            'text': f'{called}, {math.floor(best[0] + 0.5)} m from {beside}, on the same route.'}


def plain(x):
    """A 32-bit number, short: 30, 12.5."""
    x = float('%.6g' % x)
    return str(int(x)) if x == int(x) else repr(x)


def f32(x):
    return struct.unpack('<f', struct.pack('<f', x))[0]


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    p.add_argument('--gamez', type=Path, required=True, help='the zip unzbd wrote for the world\'s gamez.zbd')
    p.add_argument('--anim', type=Path, required=True, help='the same world\'s anim.zbd')
    p.add_argument('--reader', type=Path, required=True, help='the reader.zbd in the game\'s zbd folder itself')
    p.add_argument('-o', '--out', type=Path, required=True, help='the folder to write')
    p.add_argument('source', help='the vehicle to copy: bulldog')
    p.add_argument('name', help='the new one\'s name: myrmidon')
    p.add_argument('--shown', help='the name players see')
    p.add_argument('--health', type=float)
    p.add_argument('--weapon', help='a weapon of weapons.zrd, by its name there')
    p.add_argument('--mission', type=Path, help='also give the lines for this mission: the world\'s readerm<n>.zbd')
    p.add_argument('--beside', help='the mission\'s vehicle it takes its route and orders from: bulldog_01')
    args = p.parse_args(argv)
    if bool(args.mission) != bool(args.beside):
        p.error('--mission and --beside go together')
    try:
        world = edit_gamez.world_from_files(check_gamez.read_files(args.gamez))
        r = make_vehicle(world, edit_gamez.recognize(world), args.anim.read_bytes(), args.reader.read_bytes(),
                         args.source, args.name, args.shown, args.health, args.weapon)
        m = mission_entry(args.mission.read_bytes(), r['reader'], args.name, args.beside) if args.mission else None
    except EditError as e:
        print(f'refused: {e.what}', file=sys.stderr)
        return 1
    except (OSError, zipfile.BadZipFile, check_gamez.JsonError) as e:
        print(f'refused: {e}', file=sys.stderr)
        return 2
    args.out.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(args.out / 'gamez.zip', 'w', zipfile.ZIP_DEFLATED) as z:
        for name, text in edit_gamez.world_to_files(world).items():
            z.writestr(name, text)
    (args.out / 'anim.zbd').write_bytes(r['anim'])
    (args.out / 'reader.zbd').write_bytes(r['reader'])
    if m:
        r['text'] += f'\nFor {args.mission.name}: {m["text"]}\n{m["paste"]}\n'
    (args.out / 'what-was-changed.txt').write_text(r['text'])
    print(r['text'])
    return 0


if __name__ == '__main__':
    sys.exit(main())
