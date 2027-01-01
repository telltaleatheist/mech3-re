#!/usr/bin/env python3
"""Holds check_mech.py and web/mech-check.js to the same output on made-up mech definitions, each rule's report to a
case that needs it (a break per tagged line on both sides), and the shared field table to the modding reference
(src/upgrades/reference/reference_dfn.cpp) and the ported readers.

    test_mech_check.py [--no-breaks] [--stock DIR [--mechlib DIR]] [--missions DIR] [--messages DIR]

--stock DIR also checks every dfn_*.json and sounds.zrd.json in DIR (unzbd's reader.zbd export), with --mechlib DIR
every mech_*.flt.json in it (unzbd's mechlib.zbd export): both sides agree, and only the game's own known quirks are
reported (against_stock). --messages DIR checks each game's reader files and its own Mech3Msg.dll (against_games).
Needs node. Standard library only.
"""
import base64
import copy
import importlib.util
import struct
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
PY = HERE / 'check_mech.py'
JS = HERE / 'web' / 'mech-check.js'
SRC = HERE.parent.parent / 'src'
FILE = 'dfn_madcat.zrd.json'


def base():
    """A small mech that checks clean: 10 tons of standard armor, 160 points."""
    top = ['version', [2], 'chicken', [1], 'max_turn_rate', [1.0], 'torso_limits', [60.0, -30.0, 30.0],
           'recoil_slide', [0.5],
           'torso_shake', ['pitch_amp', [28.0], 'freq', [14.0]],
           'camera', ['attach', ['dist', [0.0], 'desired_pos', [0.0, 3, -0.9], 'look_limits', ['up', [17], 'down',
                                                                                               [-15]]]],
           'animations', ['canned', ['jumpjets', ['jumpjets', 'ofs', [0.0, 1.0, 0.0], 'node', ['hip']]],
                          'motion', ['walk', ['anim', ['madcat_walk'], 'trans', [0.02, 0.9]]]],
           'omnimech', ['true'],
           'firepoints', ['fp1', ['radius', [0.5], 'share', [0.5], 'part', ['rarm']], 'fp2', ['part', ['larm']]],
           'configurations', ['MSG_A', [
               'engine', ['rating', [375], 'xl', ['true'], 'max_speed', [64.8]],
               'weapons', [['AC20', 'fp1', 'group', [1], 'ammo', [5, 'part', ['ltorso'], 'extra', [5]]],
                           ['Laser_Large', 'fp2', 'group', [2]]],
               'equipment', [['case', 'ltorso'], 'ams'],
               'internal', ['endosteel'],
               'armor', ['ferro-fibrous', ['false'], 'mass', [10.0], 'head', [10], 'torso', [30, 10],
                         'torsolr', [15, 4], 'arms', [16], 'legs', [20]]]]]
    return top


def text(top):
    return json.dumps([top], indent=2)


def at(top, *path):
    """The list after each key in turn: at(top, 'configurations', 'MSG_A', 'armor')."""
    node = top
    for key in path:
        node = node[node.index(key) + 1]
    return node


def line_of(t, needle, nth=1, after=None):
    """The line of the nth `needle` (after the first `after`, if given)."""
    start = t.index(after) if after else 0
    pos = start - 1
    for _ in range(nth):
        pos = t.index(needle, pos + 1)
    return t.count('\n', 0, pos) + 1


def cases():
    out = []

    def case(name, edit=None, expect=(), files=None, rows=None):
        top = base()
        if edit:
            edit(top)
        t = text(top)
        fs = files(t) if files else {FILE: t}
        out.append({'name': name, 'files': fs, 'rows': rows,
                    'expected': [(c, f, line(t) if callable(line) else line, w) for c, f, line, w in expect]})

    A = 'madcat: MSG_A'
    case('clean')
    case('the stock keys the game never reads, quiet', lambda t: t.extend(['max_mass', [75.0], 'clan', ['true']]))
    case('not JSON', files=lambda t: {FILE: t[:-2] + ',]'},
         expect=[('M0', FILE, lambda t: t.count('\n'), 'madcat')])
    case('not a list of fields', files=lambda t: {'dfn_x.json': '[5]'}, expect=[('M0', 'dfn_x.json', 1, 'x')])
    case('version 3', lambda t: at(t, 'version').__setitem__(0, 3),
         expect=[('M1', FILE, lambda t: line_of(t, '"version"'), 'madcat')])
    case('version as text', lambda t: at(t, 'version').__setitem__(0, '2'),
         expect=[('M1', FILE, lambda t: line_of(t, '"version"'), 'madcat')])
    case('no version', lambda t: t.__delitem__(slice(0, 2)), expect=[('M1', FILE, 2, 'madcat')])
    case('no loadouts', lambda t: t.__delitem__(slice(t.index('configurations'), None)),
         expect=[('M2', FILE, 2, 'madcat')])
    case('a switch and a short list', lambda t: (at(t, 'chicken').__setitem__(0, 'yes'), at(t, 'torso_limits').pop()),
         expect=[('F1', FILE, lambda t: line_of(t, '"yes"'), 'madcat'),
                 ('F2', FILE, lambda t: line_of(t, '"torso_limits"') + 1, 'madcat')])
    case('unknown names', lambda t: (t.extend(['lean_angel', [1.0], 'parts', ['hip']]),
                                     at(t, 'camera').extend(['chase', ['dist', [3.0]]])),
         expect=[('F3', FILE, lambda t: line_of(t, '"chase"'), 'madcat: camera'),
                 ('F3', FILE, lambda t: line_of(t, '"lean_angel"'), 'madcat'),
                 ('F3', FILE, lambda t: line_of(t, '"parts"'), 'madcat')])
    case('a field found first inside an earlier block',
         lambda t: (at(t, 'torso_shake').extend(['lean_angle', [5.0]]), t.extend(['lean_angle', [25.0]])),
         expect=[('F3', FILE, lambda t: line_of(t, '"lean_angle"'), 'madcat: torso_shake'),
                 ('F4', FILE, lambda t: line_of(t, '"lean_angle"', 2), 'madcat')])
    case('a view found first inside an earlier view',
         lambda t: at(t, 'camera').__setitem__(slice(0, 0), ['tether', ['dist', [1.0], 'attach', [2.0]]]),
         expect=[('F3', FILE, lambda t: line_of(t, '"attach"'), 'madcat: camera tether'),
                 ('F4', FILE, lambda t: line_of(t, '"attach"', 2), 'madcat: camera')])
    case('the turn rate taken from a loadout',
         lambda t: (t.__delitem__(slice(t.index('max_turn_rate'), t.index('max_turn_rate') + 2)),
                    at(t, 'configurations', 'MSG_A', 'engine').extend(['max_turn_rate', [2.0]])),
         expect=[('F5', FILE, lambda t: line_of(t, '"max_turn_rate"'), 'madcat')])
    case('a loose key', lambda t: t.extend(['lean_angle', 5.0]),
         expect=[('F6', FILE, lambda t: line_of(t, '"lean_angle"'), 'madcat')])
    case('a field twice', lambda t: t.extend(['chicken', [0]]),
         expect=[('F7', FILE, lambda t: line_of(t, '"chicken"', 2), 'madcat')])
    case('records out of step', lambda t: at(t, 'firepoints').append('fp3'),
         expect=[('F8', FILE, lambda t: line_of(t, '"firepoints"') + 1, 'madcat: firepoints')])
    case('a canned effect without its animation',
         lambda t: at(t, 'animations', 'canned', 'jumpjets').__setitem__(0, 7),
         expect=[('F1', FILE, lambda t: line_of(t, '7', after='"canned"'), 'madcat: animations: canned jumpjets')])
    case('armor that does not add up', lambda t: at(t, 'configurations', 'MSG_A', 'armor', 'head').__setitem__(0, 9),
         expect=[('M3', FILE, lambda t: line_of(t, '"armor"', 1, after='"internal"') + 1, A)])
    case('no armor', lambda t: at(t, 'configurations', 'MSG_A').__delitem__(slice(-2, None)),
         expect=[('M3', FILE, lambda t: line_of(t, '"MSG_A"') + 1, A)])
    case('clan ferro-fibrous adds up', lambda t: [at(t, 'configurations', 'MSG_A', 'armor', k).__setitem__(*v) for k, v in
                                                  (('ferro-fibrous', (0, 'true')), ('mass', (0, 8.0)), ('head', (0, 3)))])
    case('a mod\'s mech: either tech', lambda t: None, files=lambda t: {'dfn_newmech.zrd.json': t})
    case('17 weapons', lambda t: at(t, 'configurations', 'MSG_A', 'weapons').extend([['AC2', 'fp1']] * 15),
         expect=[('M4', FILE, lambda t: line_of(t, '"weapons"') + 1, A)])
    case('a weapon the game lacks', lambda t: at(t, 'configurations', 'MSG_A', 'weapons')[1].__setitem__(0, 'Laser_X'),
         expect=[('M5', FILE, lambda t: line_of(t, '"Laser_X"'), A)])
    case('a weapon from the rows', lambda t: at(t, 'configurations', 'MSG_A', 'weapons')[1].__setitem__(0, 'laser_x'),
         rows='Laser_X 3 sphere no 0x2ee\n')
    case('a firepoint the block lacks', lambda t: at(t, 'configurations', 'MSG_A', 'weapons')[1].__setitem__(1, 'fp9'),
         expect=[('M6', FILE, lambda t: line_of(t, '"fp9"'), A)])
    case('unknown parts', lambda t: (at(t, 'firepoints', 'fp2', 'part').__setitem__(0, 'leftarm'),
                                     at(t, 'configurations', 'MSG_A', 'equipment')[0].__setitem__(1, 'lt')),
         expect=[('M7', FILE, lambda t: line_of(t, '"leftarm"'), 'madcat: firepoints fp2'),
                 ('M7', FILE, lambda t: line_of(t, '"lt"'), A)])
    case('an ammo part', lambda t: at(t, 'configurations', 'MSG_A', 'weapons')[0][5][2].__setitem__(0, 'Ltorso'),
         expect=[('M7', FILE, lambda t: line_of(t, '"Ltorso"'), A + ': AC20 ammo')])
    case('equipment the game lacks', lambda t: at(t, 'configurations', 'MSG_A', 'equipment').append('AMS'),
         expect=[('M8', FILE, lambda t: line_of(t, '"AMS"'), A)])
    case('endo steel misspelled', lambda t: at(t, 'configurations', 'MSG_A', 'internal').__setitem__(0, 'endo_steel'),
         expect=[('M9', FILE, lambda t: line_of(t, '"endo_steel"'), A)])
    case('malformed entries', lambda t: (at(t, 'configurations', 'MSG_A', 'equipment').append(4),
                                         at(t, 'configurations', 'MSG_A', 'weapons').append('PPC')),
         expect=[('M10', FILE, lambda t: line_of(t, '4', after='"equipment"'), A),
                 ('M10', FILE, lambda t: line_of(t, '"PPC"'), A)])
    case('extra beside ammo', lambda t: at(t, 'configurations', 'MSG_A', 'weapons')[0].__setitem__(
        slice(4, 6), ['ammo', [5, 'part', ['ltorso']], 'extra', [5]]),
         expect=[('M11', FILE, lambda t: line_of(t, '"extra"'), A)])
    case('group 9', lambda t: at(t, 'configurations', 'MSG_A', 'weapons')[1][3].__setitem__(0, 9),
         expect=[('M12', FILE, lambda t: line_of(t, '"group"', 2) + 1, A)])
    case('an equipment tech', lambda t: at(t, 'configurations', 'MSG_A', 'equipment')[0].append('inner'),
         expect=[('M13', FILE, lambda t: line_of(t, '"inner"'), A),
                 ('M13', FILE, lambda t: line_of(t, '"ams"'), A)])
    gear = lambda t: at(t, 'configurations', 'MSG_A', 'weapons')  # noqa: E731
    weapon = lambda w, *rest: lambda t: gear(t).append([w, 'fp2', 'group', [1], *rest])  # noqa: E731
    tech_line = lambda t, nth=1: line_of(t, '"tech"', nth) + 2  # noqa: E731
    bare_line = lambda t: line_of(t, '"tech"') + 1  # noqa: E731
    er = A + ': ERPPC'
    case('a weapon tech', weapon('ERPPC', 'tech', ['sphere']), expect=[('M17', FILE, tech_line, er)])
    case('a weapon tech as a bare word', lambda t: gear(t).append(['ERPPC', 'fp2', 'tech', 'clan', 'group', [1]]),
         expect=[('M17', FILE, bare_line, er)])
    case('a weapon tech in capitals', weapon('ERPPC', 'tech', ['Clan']), expect=[('M15', FILE, tech_line, er)])
    case('a weapon tech that is a number', weapon('ERPPC', 'tech', [1]), expect=[('M15', FILE, tech_line, er)])
    case('a weapon tech empty', weapon('ERPPC', 'tech', []), expect=[('M15', FILE, lambda t: line_of(t, '"tech"'), er)])
    case('a weapon tech with nothing after it', weapon('ERPPC', 'tech'),
         expect=[('M15', FILE, lambda t: line_of(t, '"tech"'), er)])
    case('a weapon tech it isn\'t made in', lambda t: [weapon('AC20', 'tech', ['clan'])(t), weapon('UltraAC10', 'tech',
                                                                                                 ['sphere'])(t)],
         expect=[('M16', FILE, tech_line, A + ': AC20'), ('M16', FILE, lambda t: tech_line(t, 2), A + ': UltraAC10')])
    case('a weapon tech twice', weapon('ERPPC', 'tech', ['clan'], 'tech', ['sphere']),
         expect=[('F7', FILE, lambda t: line_of(t, '"tech"', 2), er), ('M17', FILE, tech_line, er)])
    case('a new weapon\'s tech', lambda t: [weapon('Laser_X', 'tech', ['sphere'])(t), weapon('Laser_X', 'tech', ['clan'])(t)],
         rows='Laser_X 3 sphere no 0x2ee\n',
         expect=[('M17', FILE, tech_line, A + ': Laser_X'), ('M16', FILE, lambda t: tech_line(t, 2), A + ': Laser_X')])
    case('a weapon tech inside its ammo', lambda t: gear(t)[0][5].extend(['tech', ['clan']]),
         expect=[('F3', FILE, lambda t: line_of(t, '"tech"'), 'madcat: MSG_A: AC20 ammo')])
    case('a weapon tech inside its ammo and its own after', lambda t: gear(t).append(
        ['LRM5', 'fp2', 'group', [1], 'ammo', [24, 'tech', ['clan']], 'tech', ['clan']]),
         expect=[('M17', FILE, lambda t: tech_line(t, 2), A + ': LRM5'),
                 ('F3', FILE, lambda t: line_of(t, '"tech"'), 'madcat: MSG_A: LRM5 ammo')])
    case('recoil_slide as text', lambda t: at(t, 'recoil_slide').__setitem__(0, '1.5.0'),
         expect=[('M14', FILE, lambda t: line_of(t, '"1.5.0"'), 'madcat')])
    case('other numbers as text', lambda t: at(t, 'max_turn_rate').__setitem__(0, '1.5'),
         expect=[('F1', FILE, lambda t: line_of(t, '"1.5"'), 'madcat')])
    case('ammo empty', lambda t: at(t, 'configurations', 'MSG_A', 'weapons')[0].__setitem__(5, []),
         expect=[('F2', FILE, lambda t: line_of(t, '"ammo"') + 1, A)])
    case('ammo a decimal', lambda t: at(t, 'configurations', 'MSG_A', 'weapons')[0][5].__setitem__(0, 5.5),
         expect=[('F1', FILE, lambda t: line_of(t, '5.5'), 'madcat: MSG_A: AC20 ammo')])
    return out


SND = 'sounds.zrd.json'


def sounds_base():
    """A small sounds.zrd that checks clean."""
    return ['SYNTAX', [2], 'HIGH_DEFAULT', [22050, 8, 2], 'SPEED_OF_SOUND', [340.0],
            'PLAYBACK_FORMAT', ['HIGH', [22050, 16, 2], 'LOW', [11025, 16, 1]],
            'SETS', ['MENU', [['menu_select', 'sfx6.wav'], ['arrow', 'cheesit.wav', 'VOLUME', 0.7]],
                     'mech', [['mech_powerup', '0001.wav', 'VOICE', 'QUEUE', [], 'SUBTITLE', ['MSG_X']],
                              ['wep_fire', 'f.wav', '3D', 'RANGE', [50.0, 400.0], 'HIGH', 'f_hi.wav', 'A3DDIST', [1]]],
                     'c1', ['SUB_SET', ['mech'], ['c1_line', 'c1.wav', 'MINDELAY', [30.0], 'LOW', [11025, 8, 1]]]],
            'SOUND_GROUPS', [['menu_grp', 'DYNAMIC_WEIGHTS', 0.5, 'EXTRA', ['MINDELAY', [30.0]], ['menu_select'],
                              ['arrow', 'WEIGHT', 2.0]],
                             ['chain', 'PLAY_SOLO', ['NULL', 'DELAY_PLAY', 1, ['c1_line', 'PLAY_COUNT', 2],
                                                     ['menu_grp']]]]]


def sound_cases():
    out = []

    def case(name, edit=None, expect=(), raw=None):
        top = sounds_base()
        if edit:
            edit(top)
        t = raw if raw is not None else text(top)
        out.append({'name': 'sounds: ' + name, 'files': {SND: t}, 'rows': None,
                    'expected': [(c, SND, line(t) if callable(line) else line, w) for c, line, w in expect]})

    sets = lambda t: at(t, 'SETS')  # noqa: E731
    groups = lambda t: at(t, 'SOUND_GROUPS')  # noqa: E731
    case('clean')
    case('not JSON', raw='[["SYNTAX", [2]]', expect=[('A0', 1, None)])
    case('not a list of fields', raw='[5]', expect=[('A0', 1, None)])
    case('SYNTAX 1', lambda t: at(t, 'SYNTAX').__setitem__(0, 1), expect=[('A1', lambda t: line_of(t, '"SYNTAX"'), None)])
    case('no SYNTAX', lambda t: t.__delitem__(slice(0, 2)), expect=[('A1', 2, None)])
    case('no SETS', lambda t: t.__delitem__(slice(t.index('SETS'), t.index('SETS') + 2)),
         expect=[('A2', 2, None), ('A11', lambda t: line_of(t, '"menu_select"'), 'menu_grp: menu_select'),
                 ('A11', lambda t: line_of(t, '"arrow"'), 'menu_grp: arrow'), ('A11', lambda t: line_of(t, '"c1_line"'), 'chain: c1_line')])
    case('SETS out of step', lambda t: sets(t).append('extra'),
         expect=[('A2', lambda t: line_of(t, '"SETS"') + 1, None),
                 ('A11', lambda t: line_of(t, '"menu_select"', 2), 'menu_grp: menu_select'),
                 ('A11', lambda t: line_of(t, '"arrow"', 2), 'menu_grp: arrow'),
                 ('A11', lambda t: line_of(t, '"c1_line"', 2), 'chain: c1_line')])
    case('a sound without its file', lambda t: at(sets(t), 'MENU').append(['lonely']),
         expect=[('A3', lambda t: line_of(t, '"lonely"') - 1, 'set MENU')])
    case('a loose word in a set', lambda t: at(sets(t), 'MENU').extend(['LOOPED', ['x', 'x.wav']]),
         expect=[('A4', lambda t: line_of(t, '"LOOPED"'), 'set MENU')])
    case('SUB_SET not a list', lambda t: at(sets(t), 'c1').__setitem__(1, 'mech'),
         expect=[('A5', lambda t: line_of(t, '"SUB_SET"'), 'set c1')])
    case('SUB_SET naming a later set', lambda t: at(sets(t), 'MENU').__setitem__(slice(0, 0), ['SUB_SET', ['c1']]),
         expect=[('A5', lambda t: line_of(t, '"c1"'), 'set MENU')])
    case('VOLUME over 1', lambda t: at(sets(t), 'MENU')[1].__setitem__(3, 1.5),
         expect=[('A6', lambda t: line_of(t, '"VOLUME"'), 'set MENU: arrow')])
    case('RANGE not a list', lambda t: at(sets(t), 'mech')[1].__setitem__(4, 50.0),
         expect=[('A6', lambda t: line_of(t, '"RANGE"'), 'set mech: wep_fire')])
    case('words and values the game never reads',
         lambda t: at(sets(t), 'mech')[0].__setitem__(slice(2, 4), ['VOICE_QUEUE', 7, '3D', [100.0, 1000.0]]),
         expect=[('A7', lambda t: line_of(t, '"VOICE_QUEUE"'), 'set mech: mech_powerup'),
                 ('A7', lambda t: line_of(t, '7', after='"VOICE_QUEUE"'), 'set mech: mech_powerup'),
                 ('A7', lambda t: line_of(t, '"3D"') + 1, 'set mech: mech_powerup'),
                 ('A7', lambda t: line_of(t, '[]', after='"3D"'), 'set mech: mech_powerup')])
    case('a sound twice', lambda t: at(sets(t), 'MENU').append(['arrow', 'a2.wav']),
         expect=[('A8', lambda t: line_of(t, '"arrow"', 2), 'set MENU')])
    case('a group not a list', lambda t: groups(t).append('lost'),
         expect=[('A9', lambda t: line_of(t, '"lost"'), None)])
    case('keywords without numbers', lambda t: (groups(t)[0].__setitem__(2, 'half'),
                                                groups(t)[1][2].__setitem__(2, 'one')),
         expect=[('A9', lambda t: line_of(t, '"DYNAMIC_WEIGHTS"'), 'menu_grp'),
                 ('A9', lambda t: line_of(t, '"DELAY_PLAY"'), 'chain')])
    case('PLAY_COUNT for the group', lambda t: groups(t)[0].__setitem__(slice(1, 1), ['PLAY_COUNT', 2]),
         expect=[('A10', lambda t: line_of(t, '"PLAY_COUNT"'), 'menu_grp')])
    case('two names', lambda t: groups(t)[0].insert(1, 'menu_group'),
         expect=[('A10', lambda t: line_of(t, '"menu_group"'), 'menu_group')])
    case('no name', lambda t: groups(t)[1].__delitem__(0),
         expect=[('A10', lambda t: line_of(t, '"PLAY_SOLO"') - 1, None)])
    case('sounds no set has', lambda t: (groups(t)[0].append(['missing']), groups(t)[1][2].append(['missing']),
                                         groups(t)[1][2].append(['gone'])),
         expect=[('A11', lambda t: line_of(t, '"missing"'), 'menu_grp: missing'),
                 ('A11', lambda t: line_of(t, '"gone"'), 'chain: gone')])
    case('a group twice', lambda t: groups(t).append(['chain', ['NULL']]),
         expect=[('A12', lambda t: line_of(t, '"chain"', 2) - 1, 'chain')])
    case('values of the wrong kind', lambda t: (at(sets(t), 'MENU')[1].__setitem__(3, 'loud'),
                                                at(sets(t), 'mech')[1].__setitem__(6, 5),
                                                at(sets(t), 'mech')[0][6].__setitem__(0, 5)),
         expect=[('F1', lambda t: line_of(t, '"VOLUME"'), 'set MENU: arrow'),
                 ('F1', lambda t: line_of(t, '"SUBTITLE"') + 1, 'set mech: mech_powerup'),
                 ('F1', lambda t: line_of(t, '"HIGH"', 2), 'set mech: wep_fire')])
    case('raw numbers', lambda t: (at(sets(t), 'mech')[1][4].__setitem__(0, 50), at(t, 'HIGH_DEFAULT').__setitem__(0, 22.05),
                                   at(sets(t), 'c1')[2][3].pop()),
         expect=[('F1', lambda t: line_of(t, '22.05'), 'HIGH_DEFAULT'),
                 ('F1', lambda t: line_of(t, '50', after='"RANGE"'), 'set mech: wep_fire'),
                 ('F2', lambda t: line_of(t, '"MINDELAY"') + 1, 'set c1: c1_line')])
    return out


MF, LF = 'mech_madcat.flt.json', 'mech_madcat_1.flt.json'


def part(name, *children, kind='Object3d'):
    return [name, list(children), kind]


def model_parts(hands=True, low=False):
    """hip and everything under it; fp1 and fp2 (base()'s firepoints) on the hands unless low."""
    fp = (lambda n: [part(n)]) if not low else (lambda n: [])
    rarm = part('rarm', part('rhand', *fp('fp1'))) if hands else part('rarm', *fp('fp1'))
    larm = part('larm', part('lhand', *fp('fp2'))) if hands else part('larm', *fp('fp2'))
    return part('hip', part('lfoot', part('ltoe01'), part('ltoe02')), part('rfoot', part('rtoe01'), part('rtoe02')),
                part('lthigh', part('lcalf')), part('rthigh', part('rcalf')), part('torso', rarm, larm, part('head')),
                part('butt'))


def model(spec):
    """unzbd's {"nodes": [...]} from nested [name, children, kind]."""
    nodes = []

    def add(n, parent):
        i = len(nodes)
        nodes.append({'name': n[0], 'parent_indices': [] if parent is None else [parent], 'child_indices': [],
                      'data': {n[2]: {}}})
        for c in n[1]:
            nodes[i]['child_indices'].append(add(c, i))
        return i
    add(spec, None)
    return json.dumps({'nodes': nodes}, indent=1)


def find_part(spec, name):
    if spec[0] == name:
        return spec
    for c in spec[1]:
        found = find_part(c, name)
        if found:
            return found
    return None


def drop(spec, name):
    """Takes the node called name out of the tree; returns it."""
    for i, c in enumerate(spec[1]):
        if c[0] == name:
            return spec[1].pop(i)
        found = drop(c, name)
        if found:
            return found
    return None


def model_cases():
    out = []

    def case(name, main=None, low=None, expect=(), extra=None, dfn=True, parts=None):
        """parts: {firepoint: its part in the dfn}."""
        m, lo = model_parts(), model_parts(low=True)
        if main:
            main(m)
        if low:
            low(lo)
        top = base()
        for fp, name_ in (parts or {}).items():
            at(top, 'firepoints', fp, 'part')[0] = name_
        t = text(top)
        fs = {MF: model(part('mech_madcat.flt', part('madcat', m))), LF: model(part('mech_madcat_1.flt',
                                                                                 part('madcat', lo)))}
        if dfn:
            fs[FILE] = t
        fs.update(extra or {})
        out.append({'name': 'models: ' + name, 'files': fs, 'rows': None,
                    'expected': [(c, f, line(t) if callable(line) else line, w) for c, f, line, w in expect]})

    case('clean')
    case('the cockpit model and other files are not mech models',
         extra={'mech_madcat_hud.flt.json': '{', 'lab.flt.json': '['})
    case('no hands is fine', main=lambda m: m.__setitem__(slice(0, 3), model_parts(hands=False)),
         low=lambda m: m.__setitem__(slice(0, 3), model_parts(hands=False, low=True)))
    case('a model alone', dfn=False)
    case('not JSON', extra={MF: '{"nodes": ['}, expect=[('L0', MF, None, 'madcat')])
    case('no nodes', extra={MF: '{"nodes": []}', LF: '[1]'},
         expect=[('L0', MF, None, 'madcat'), ('L0', LF, None, 'madcat')])
    case('nothing under the top node', extra={MF: model(part('mech_madcat.flt'))}, expect=[('L0', MF, None, 'madcat')])
    case('no left foot', main=lambda m: find_part(m, 'lfoot').__setitem__(0, 'lpaw'),
         expect=[('L1', MF, None, 'madcat')])
    case('a right foot that isn\'t an object3d', main=lambda m: find_part(m, 'rfoot').__setitem__(2, 'Empty'),
         expect=[('L1', MF, None, 'madcat')])
    case('no head', main=lambda m: drop(m, 'head'), expect=[('L2', MF, None, 'madcat')])
    case('a firepoint not in the model', main=lambda m: find_part(m, 'fp2').__setitem__(0, 'firepoint02'),
         expect=[('L3', FILE, lambda t: line_of(t, '"fp2"'), 'fp2')])
    case('a firepoint under no part',
         extra={MF: model(part('mech_madcat.flt', part('madcat', part('fp1'), (lambda m: (drop(m, 'fp1'), m)[1])(
             model_parts()))))},
         expect=[('L4', FILE, lambda t: line_of(t, '"fp1"'), 'fp1')])
    case('the low-detail model without a calf', low=lambda m: drop(m, 'rcalf'), expect=[('L5', LF, None, 'madcat')])
    case('toes numbered wrong', main=lambda m: find_part(m, 'ltoe02').__setitem__(0, 'ltoe03'),
         low=lambda m: find_part(m, 'rtoe01').__setitem__(0, 'rtoe_a'),
         expect=[('L6', MF, None, 'madcat'), ('L6', LF, None, 'madcat')])
    case('no butt', main=lambda m: drop(m, 'butt'), expect=[('L7', MF, None, 'madcat')])

    def to_torso(fp):
        return lambda m: find_part(m, 'torso')[1].append(drop(m, fp))
    case('the hand and its arm, the head and the torso agree', main=to_torso('fp2'), parts={'fp2': 'head'})
    case('a side-torso firepoint on a hand', parts={'fp1': 'rtorso'},
         expect=[('L8', FILE, lambda t: line_of(t, '"rtorso"'), 'fp1')])
    case('a side-torso firepoint on an arm', main=lambda m: find_part(m, 'rarm')[1].append(drop(m, 'fp1')),
         parts={'fp1': 'rtorso'}, expect=[('L8', FILE, lambda t: line_of(t, '"rtorso"'), 'fp1')])
    case('an arm firepoint on the torso', main=to_torso('fp2'),
         expect=[('L8', FILE, lambda t: line_of(t, '"larm"'), 'fp2')])
    case('one arm\'s firepoint on the other', parts={'fp1': 'larm'},
         expect=[('L8', FILE, lambda t: line_of(t, '"larm"'), 'fp1')])
    case('a leg firepoint on the torso', main=to_torso('fp2'), parts={'fp2': 'lthigh'},
         expect=[('L8', FILE, lambda t: line_of(t, '"lthigh"'), 'fp2')])
    return out


TG, AV, RG, DT, IP, AN = ('m1/targets.zrd.json', 'm1/aiv.zrd.json', 'm1/reg_a.zrd.json', 'reader/detail.zrd.json',
                          'interp.json', 'anim/metadata.json')


def targets_base():
    return ['satdish', [2, 'destroy_anim', ['dish_destroy'], 'target', ['satdish'], 'centroid', ['satdish', [0.0, 1.0, 0.0]],
                        'health', [35.0], 'name', ['MSG_DISH'], 'radar', ['true'], 'height', [4.0],
                        'health_below', ['dish_hit', 1, 35.0, 'dish_down', 1, 0.0], 'translate_to_anim_root'],
            'tower', [1, 'destroy_anim', ['tower_fall'], 'height', 12.0]]


def order(region='reg_a', valve='valve_a'):
    return [1, 0, 0.25, 0, 0, 0.999, 0, 0.8, 1, region, 0, 0.0, 0, 60.0, 1, valve, 0]


P8 = [1.0, 2.0, 3.0, 4.0, 5, 6.0, 7.0, 8.0, 9.0, 1, 0, 1.0, 2.0, 1, 0, 1, 0]


def aiv_base():
    return ['Enemy_01', [3, [1.0, 2.0, 3.0], 90.0, 2, 'params', [100.0, 1, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0],
                         'p2', [1, 0, 1, 0, 0.5, 0.5, 0.5, 0.5], 'p6', [1, 0.5, 2, 3], 'p8', P8,
                         'p9', [1.0, 2.0, 3.0, 1, 4.0], 'p10', [1.0, 2], 'p12', ['madcat', 0, 1], 'p13', [1],
                         'pilot', ['MSG_PILOT', 'can_configure', [1]], 'skin', [0], 'lancemate', ['off'],
                         'sound_tag', ['dom'], 'vlist', [order(), order(0, 'valve_b')]],
            'player', [0, [0.0, 0.0, 0.0], 0.0, 1]]


def detail_base():
    return ['VMode', [[['CPU_CLASS', '>=', 'CPU_CLASS_PENTIUM_PRO'], 'ZVID_640x480x16'], ['DEFAULT', 'ZVID_320x240x16']],
            'Lighting', [[['CPU_MHZ', '>', 200], 'TRUE'], ['DEFAULT', 'FALSE']]]


def interp_base():
    return [{'name': 'c1.gs', 'lines': ['set DB c1  # the world', 'source support\\common.gw', 'source support\\%DB%.gw',
                                        'ifdef HARDWARE', 'SetVertexShading on', 'endif', 'FindNode horscroll',
                                        'Object3DSetScrollAlways on 0.015 0.0', 'CameraSetFOV 90.0, 70.0',
                                        'SEQSetLoop 1', 'LensFlareTexture 0 lflare1', 'mkdir saves']},
            {'name': 'Support\\common.gw', 'lines': ['', '# a comment', 'Quit']}]


def mission_cases():
    out = []
    E7 = ('E7', DT, 1, 'detail.zrd')

    def case(name, edit=None, expect=(), raw=None, only=None):
        """edit(files) changes the base objects; raw gives a file's text as is; only keeps just those files."""
        objs = {TG: targets_base(), AV: aiv_base(), DT: detail_base(), IP: interp_base(),
                AN: {'anim_def_names': ['satdish-dish_destroy01', 'tower-tower_fall']}}
        if edit:
            edit(objs)
        texts = {f: json.dumps(v, indent=2) if f in (IP, AN) else text(v) for f, v in objs.items()}
        texts[RG] = '[]'
        texts.update(raw or {})
        if only:
            texts = {f: t for f, t in texts.items() if f in only}
        out.append({'name': 'missions: ' + name, 'files': texts, 'rows': None,
                    'expected': [(c, f, line(texts[f]) if callable(line) else line, w(texts[f]) if callable(w) else w)
                                 for c, f, line, w in expect]})

    def put(f, value):
        return lambda o: o.__setitem__(f, value)

    case('clean', expect=[E7])
    case('another reader file and the archive\'s list are not checked',
         raw={'m1/valves.zrd.json': '[5]', 'm1/manifest.json': '{', 'metadata.json': '{"mission": "x"}'},
         expect=[E7])
    case('targets: not JSON', raw={TG: text(targets_base())[:-2] + ',]'}, only=(TG,),
         expect=[('O0', TG, lambda t: t.count('\n') + 1, None)])
    case('targets: not a list of records', raw={TG: '[5]'}, only=(TG,), expect=[('O0', TG, 1, None)])
    case('targets: an empty file', raw={TG: '[\n  null\n]'}, only=(TG,))
    case('targets: twice, and a value that isn\'t a list',
         put(TG, targets_base() + ['tower', [1, 'destroy_anim', ['tower_fall']], 'x', 'oops']), only=(TG, AN),
         expect=[('O6', TG, lambda t: line_of(t, '"tower"', nth=2), 'tower'),
                 ('O1', TG, lambda t: line_of(t, '"oops"'), 'x')])
    case('targets: no side, nothing after a key, no destroy_anim',
         put(TG, ['x', ['destroy_anim', ['a']]]), only=(TG,),
         expect=[('O2', TG, lambda t: line_of(t, '"destroy_anim"'), 'x'),
                 ('O7', TG, lambda t: line_of(t, '"destroy_anim"') + 1, 'x'),
                 ('O4', TG, lambda t: line_of(t, '"x"') + 1, 'x')])
    case('targets: wrong forms, and an animation the world lacks',
         put(TG, ['bad', [2, 'helth', [5.0], 'height', ['tall'], 'name', [5], 'target', [3], 'centroid', ['c', [1.0]],
                          'radar', 'on', 'health_below', [77, 1, 2.0, 'v'], 'health', [35], 'destroy_anim', ['nope']]]),
         only=(TG, AN),
         expect=[('O7', TG, lambda t: line_of(t, '"helth"'), 'bad: helth'),
                 ('F1', TG, lambda t: line_of(t, '"height"'), 'bad'),
                 ('F1', TG, lambda t: line_of(t, '"name"') + 1, 'bad'),
                 ('F1', TG, lambda t: line_of(t, '"target"') + 1, 'bad'),
                 ('F1', TG, lambda t: line_of(t, '"c"') + 1, 'bad'),
                 ('O3', TG, lambda t: line_of(t, '"radar"'), 'bad'),
                 ('O7', TG, lambda t: line_of(t, '"on"'), 'bad: on'),
                 ('F2', TG, lambda t: line_of(t, '"health_below"') + 1, 'bad'),
                 ('F1', TG, lambda t: line_of(t, '77'), 'bad'),
                 ('F1', TG, lambda t: line_of(t, '35'), 'bad'),
                 ('O5', TG, lambda t: line_of(t, '"nope"'), 'bad')])
    case('targets: a value spelled like a key', put(TG, ['sh', [2, 'target', ['name'], 'name', ['MSG'],
                                                              'destroy_anim', ['a']]]), only=(TG,),
         expect=[('O8', TG, lambda t: line_of(t, '"name"'), 'sh')])
    case('aiv: not JSON', raw={AV: '[\n  ["x"'}, only=(AV,), expect=[('V0', AV, 2, None)])
    case('aiv: not a list of records', raw={AV: '[5]'}, only=(AV,), expect=[('V0', AV, 1, None)])
    case('aiv: a value that isn\'t a list, too short', put(AV, ['x', 'oops', 'y', [1, [0.0, 0.0, 0.0]]]), only=(AV,),
         expect=[('V1', AV, lambda t: line_of(t, '"oops"'), 'x'),
                 ('V2', AV, lambda t: line_of(t, '"y"') + 1, 'y')])
    case('aiv: no place, and a tag where the side goes', put(AV, ['x', [1, 5.5, 0.0, 'vlist', []]]), only=(AV,),
         expect=[('V2', AV, lambda t: line_of(t, '5.5'), 'x'),
                 ('V2', AV, lambda t: line_of(t, '"vlist"'), 'x'),
                 ('V7', AV, lambda t: line_of(t, '"vlist"') + 1, 'x')])
    case('aiv: tags', put(AV, ['Enemy_02', [3, [1.0, 2.0, 3.0], 90.0, 2, 'p99', [1], 'params', 55, 'p3', [1, 2, 3, 4, 5, 6],
                                            'p8', P8, 'pilot', [5, 'can_configure', ['maybe']],
                                            'lancemate', ['maybe'], 'p12', [0, 1, 1], 'p2', [1.5, 0, 1, 'x', 0.5]]]),
         only=(AV,),
         expect=[('V7', AV, lambda t: line_of(t, '"p99"'), 'Enemy_02: p99'),
                 ('V3', AV, lambda t: line_of(t, '"params"'), 'Enemy_02: params'),
                 ('V7', AV, lambda t: line_of(t, '55'), 'Enemy_02'),
                 ('V5', AV, lambda t: line_of(t, '"p3"'), 'Enemy_02: p3'),
                 ('F1', AV, lambda t: line_of(t, '"pilot"') + 1, 'Enemy_02'),
                 ('F1', AV, lambda t: line_of(t, '"can_configure"'), 'Enemy_02'),
                 ('F1', AV, lambda t: line_of(t, '"lancemate"') + 1, 'Enemy_02'),
                 ('V4', AV, lambda t: line_of(t, '"p12"') + 1, 'Enemy_02'),
                 ('F2', AV, lambda t: line_of(t, '"p2"') + 1, 'Enemy_02'),
                 ('V5', AV, lambda t: line_of(t, '"Enemy_02"') + 1, 'Enemy_02')])
    case('aiv: raw numbers', put(AV, ['x', [3.0, [1, 2.0, 3.0], 90, 2, 'params', [100, 1.5, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0,
                                                                                 8.0], 'p13', ['on']]]),
         only=(AV,),
         expect=[('F1', AV, lambda t: line_of(t, '3.0'), 'x'), ('F1', AV, lambda t: line_of(t, '1,'), 'x'),
                 ('F1', AV, lambda t: line_of(t, '90'), 'x'), ('F1', AV, lambda t: line_of(t, '100'), 'x'),
                 ('F1', AV, lambda t: line_of(t, '1.5'), 'x'), ('F1', AV, lambda t: line_of(t, '"on"'), 'x')])
    case('aiv: names', put(AV, ['Alan_Matila', [0, [0.0, 0.0, 0.0], 0.0, 1, 'p12', ['mech_x', 0, 0], 'skin', [0]],
                                'Epona_Rhi2', [0, [0.0, 0.0, 0.0], 0.0, 1, 'sound_tag', [5]],
                                'Dominic_Pain', [0, [0.0, 0.0, 0.0], 0.0, 1, 'sound_tag', 'dom'],
                                'Enemy_09', [3, [1.0, 2.0, 3.0], 90.0, 2, 'vlist', [order('reg_a', 'skin')], 'skin', [0]],
                                'Enemy_09', [0, [0.0, 0.0, 0.0], 0.0]]),
         only=(AV, RG),
         expect=[('V6', AV, lambda t: line_of(t, '"Enemy_09"', nth=2), 'Enemy_09'),
                 ('V4', AV, lambda t: line_of(t, '"mech_x"'), 'Alan_Matila'),
                 ('V9', AV, lambda t: line_of(t, '"Alan_Matila"') + 1, 'Alan_Matila'),
                 ('F1', AV, lambda t: line_of(t, '"sound_tag"') + 1, 'Epona_Rhi2'),
                 ('V10', AV, lambda t: line_of(t, '"skin"', nth=2), 'Enemy_09')])
    case('aiv: orders', put(AV, ['Enemy_03', [3, [1.0, 2.0, 3.0], 90.0, 2, 'vlist', [55, order('reg_zz'), order(7, 'v'),
                                                                                  order()[:10]]],
                                 'Enemy_04', [3, [1.0, 2.0, 3.0], 90.0, 2, 'p13', [1], order(), order()],
                                 'Enemy_05', [3, [1.0, 2.0, 3.0], 90.0, 2, 'vlist', [order()], order()]]),
         only=(AV, RG),
         expect=[('V3', AV, lambda t: line_of(t, '55'), 'Enemy_03'),
                 ('V11', AV, lambda t: line_of(t, '"reg_zz"'), 'Enemy_03: reg_zz'),
                 ('V3', AV, lambda t: line_of(t, '7'), lambda t: 'Enemy_03: order on line %d' % (line_of(t, '7') - 10)),
                 ('F2', AV, lambda t: line_of(t, '"reg_a"') - 10,
                  lambda t: 'Enemy_03: order on line %d' % (line_of(t, '"reg_a"') - 10)),
                 ('V8', AV, lambda t: line_of(t, '"p13"') + 4, 'Enemy_04'),
                 ('V8', AV, lambda t: line_of(t, '"reg_a"', nth=5) - 10, 'Enemy_05')])
    case('aiv: no region files, no region check', put(AV, ['x', [3, [1.0, 2.0, 3.0], 90.0, 2, 'vlist', [order('reg_zz')]]]),
         only=(AV,))
    case('detail: not a list of settings', raw={DT: '[5]'}, only=(DT,), expect=[('E0', DT, 1, None)])
    case('detail: not JSON', raw={DT: '['}, only=(DT,), expect=[('E0', DT, 1, None)])
    case('detail: settings', put(DT, ['VMode', [[['CPU_CLAS', '=>', 'BOGUS'], 'ZVID_9'], ['DEFAULT', 'ZVID_320x240x16'],
                                                ['DEFAULT', 'X']],
                                      'SoundAPI', [['DEFAULT', 'SOUND_API_DSOUND']], 'Lighting', 'TRUE',
                                      'Shadow', [55, ['DEFAULT'], ['ALWAYS', 'TRUE'], [['RAM_KB', '>'], 'TRUE'],
                                                 [['VIDEO_KB', '>', 100], ['TRUE']]],
                                      'VMode', [['DEFAULT', 'ZVID_320x240x16']]]),
         only=(DT,),
         expect=[('E4', DT, lambda t: line_of(t, '"CPU_CLAS"'), 'VMode'),
                 ('E4', DT, lambda t: line_of(t, '"=>"'), 'VMode'),
                 ('E5', DT, lambda t: line_of(t, '"BOGUS"'), 'VMode'),
                 ('E5', DT, lambda t: line_of(t, '"ZVID_9"'), 'VMode'),
                 ('E6', DT, lambda t: line_of(t, '"DEFAULT"', nth=2) - 1, 'VMode'),
                 ('E1', DT, lambda t: line_of(t, '"SoundAPI"'), 'SoundAPI'),
                 ('E2', DT, lambda t: line_of(t, '"TRUE"'), 'Lighting'),
                 ('E3', DT, lambda t: line_of(t, '55'), 'Shadow'),
                 ('E3', DT, lambda t: line_of(t, '"DEFAULT"', nth=4) - 1, 'Shadow'),
                 ('E4', DT, lambda t: line_of(t, '"ALWAYS"'), 'Shadow'),
                 ('E4', DT, lambda t: line_of(t, '"RAM_KB"') - 1, 'Shadow'),
                 ('E4', DT, lambda t: line_of(t, '"VIDEO_KB"'), 'Shadow'),
                 ('E5', DT, lambda t: line_of(t, '"TRUE"', nth=4) - 1, 'Shadow'),
                 ('E1', DT, lambda t: line_of(t, '"VMode"', nth=2), 'VMode'), E7])
    case('scripts: not the scripts', raw={IP: '{"x": 1}'}, only=(IP,), expect=[('I0', IP, None, None)])
    case('scripts: commands', put(IP, [{'name': 'c1.gs', 'lines': [
        'Object3DSetScrllAlways on 0.1 0.1', 'CameraSetFOVwide 90.0 70.0', 'SEQFoo', 'Idle 1', 'FindNode',
        'CameraSetFOV wide 70.0', 'SetVertexShading 1', 'source support\\missing.gw',
        'FindNode a b c d e f g h i j k l m n o p q', 'CameraSetFOVwide 1.0 1.0', 'ifdef X', 'ifndef Y', 'endif',
        'CameraSetRot 1.0 2.0 3.0', 'LoadGameGen x']}]), only=(IP,),
         expect=[('I3', IP, None, 'c1.gs line 5'), ('I4', IP, None, 'c1.gs line 6'), ('I4', IP, None, 'c1.gs line 7'),
                 ('I5', IP, None, 'c1.gs: support\\missing.gw'), ('I6', IP, None, 'c1.gs line 9'),
                 ('I1', IP, None, 'c1.gs: Object3DSetScrllAlways'), ('I2', IP, None, 'c1.gs: CameraSetFOVwide'),
                 ('I1', IP, None, 'c1.gs: SEQFoo'), ('I1', IP, None, 'c1.gs: Idle'),
                 ('I2', IP, None, 'c1.gs: CameraSetRot'), ('I1', IP, None, 'c1.gs: LoadGameGen'),
                 ('I7', IP, None, 'c1.gs line 11')])
    return out


# ---- aiTurrets.zrd ----

TU = 'aiTurrets.zrd.json'


def turrets_base():
    return ['GENERIC_DESTROY_ANIM', ['destroy_tur_generic'],
            'TURRET', ['tur_srm', ['PARTS', ['turret', 'gun', 'firepoint'], 'HEALTH', [20.0]],
                       'triturret', ['HEALTH', [40.0], 'LIMITS', ['YAW', [-30.0, 30.0]]]]]


def turret_cases():
    out = []

    def case(name, limits=None, expect=(), raw=None, top=None):
        """limits: tur_las's LIMITS list, added to the base; top: the whole file's list instead."""
        t = top if top is not None else turrets_base()
        if limits is not None:
            t[t.index('TURRET') + 1] += ['tur_las', ['HEALTH', [30.0], 'LIMITS', limits]]
        texts = {TU: raw if raw is not None else text(t)}
        out.append({'name': 'turrets: ' + name, 'files': texts, 'rows': None,
                    'expected': [(c, TU, line(texts[TU]) if callable(line) else line, w) for c, line, w in expect]})

    def at_(needle, nth=1):
        return lambda t: line_of(t, needle, nth)

    T5 = ('T5', at_('"PITCH"'), 'tur_las')
    case('clean, YAW alone')
    case('PITCH', ['YAW', [-30.0, 30.0], 'PITCH', [0.0, 60.0]], expect=[T5])
    case('PITCH in whole numbers', ['PITCH', [0, 60]], expect=[T5])
    case('PITCH not a list', ['PITCH', 5], expect=[('T1', at_('"PITCH"'), 'tur_las')])
    case('PITCH of one value', ['PITCH', [10.0]], expect=[('T1', at_('"PITCH"'), 'tur_las')])
    case('PITCH with a word', ['PITCH', ['low', 'high']],
         expect=[('T1', at_('"low"'), 'tur_las'), ('T1', at_('"high"'), 'tur_las')])
    case('PITCH of three values', ['PITCH', [0.0, 60.0, 7.5]], expect=[('T1', at_('7.5'), 'tur_las'), T5])
    case('PITCH low above high', ['PITCH', [45.0, -10.0]], expect=[('T2', at_('45.0'), 'tur_las'), T5])
    case('PITCH past straight up and down', ['PITCH', [-120.0, 100.0]],
         expect=[('T3', at_('-120.0'), 'tur_las'), ('T3', at_('100.0'), 'tur_las'), T5])
    case('PITCH past and reversed', ['PITCH', [95.0, 91]],
         expect=[('T3', at_('95.0'), 'tur_las'), ('T3', at_('91\n'), 'tur_las'), ('T2', at_('95.0'), 'tur_las'), T5])
    case('a key LIMITS lacks', ['YAW', [-30.0, 30.0], 'PICTH', [0.0, 60.0]],
         expect=[('T4', at_('"PICTH"'), 'tur_las')])
    case('PITCH found inside YAW\'s list first', ['YAW', [-30.0, 30.0, 'PITCH', [1]], 'PITCH', [0.0, 60.0]],
         expect=[('T1', at_('"PITCH"'), 'tur_las')])
    case('no TURRET', top=['GENERIC_DESTROY_ANIM', ['destroy_tur_generic']], expect=[('T0', 1, None)])
    case('TURRET not a list', top=['TURRET', 5], expect=[('T0', 1, None)])
    case('not JSON', raw='[["TURRET", [', expect=[('T0', 1, None)])
    return out


# ---- message names (Mech3Msg.dll) ----

SA = 'c1/sainfo.zrd.json'


def message_dll(names=(b'MSG_A', b'MSG_SA'), exports=True):
    """A small Mech3Msg.dll: its export ZLocGetID calls a search whose `mov ebx, table` and `cmp ebx, end` bound the
    8-byte {name, id} entries, as in the game's DLL (zutl_msgdll.cpp read_ids). Image base 0x10000000, .text at 0x1000,
    .data at 0x2000 (the export directory, the table, then the names)."""
    base, data_rva = 0x10000000, 0x2000
    table = data_rva + 0x80
    strings = table + 8 * len(names)
    data = bytearray(0x80)
    struct.pack_into('<IIIII', data, 0x14, 1, 1, data_rva + 0x40, data_rva + 0x48, data_rva + 0x50)  # 1 function, 1 name
    struct.pack_into('<IIIH', data, 0x40, 0x1000, 0, data_rva + 0x60, 0)  # functions, names, ordinals
    data[0x60:0x6a] = b'ZLocGetID\0'
    at = strings
    for i, n in enumerate(names):
        data += struct.pack('<II', base + at, 0x100 + i)
        at += len(n) + 1
    data += b''.join(n + b'\0' for n in names)
    data += bytes(-len(data) % 0x200)
    end = base + table + 8 * len(names)
    code = bytearray(0x200)
    code[0:5] = b'\xe8' + struct.pack('<i', 0x1010 - 0x1005)  # ZLocGetID: call the search
    code[0x10:0x1e] = b'\x53\xbb' + struct.pack('<I', base + table) + b'\x90\x81\xfb' + struct.pack('<I', end) + b'\xc3'
    head = bytearray(0x200)
    head[:2] = b'MZ'
    struct.pack_into('<I', head, 0x3c, 0x40)
    head[0x40:0x44] = b'PE\0\0'
    struct.pack_into('<HH', head, 0x44, 0x14c, 2)
    struct.pack_into('<H', head, 0x54, 0xe0)
    opt = 0x58
    struct.pack_into('<H', head, opt, 0x10b)
    struct.pack_into('<I', head, opt + 28, base)
    if exports:
        struct.pack_into('<II', head, opt + 96, data_rva, 0x80)
    for i, (name, va, blob, raw) in enumerate(((b'.text', 0x1000, code, 0x200), (b'.data', data_rva, data, 0x400))):
        o = opt + 0xe0 + 40 * i
        head[o:o + 8] = name.ljust(8, b'\0')
        struct.pack_into('<IIII', head, o + 8, len(blob), va, len(blob), raw)
    return bytes(head + code + data)


def message_cases():
    out = []

    def case(name, dll, edit=None, expect=(), sainfo=None):
        top = base()
        if edit:
            edit(top)
        t = text(top)
        sa = sainfo if isinstance(sainfo, str) else text(sainfo if sainfo is not None else ['mission_name', ['MSG_SA']])
        fs = {FILE: t, SA: sa, 'interp.json': json.dumps([{'name': 'c1.gs', 'lines': ['echo MSG_B']}])}  # scripts: not read
        out.append({'name': 'messages: ' + name, 'files': fs, 'rows': None, 'dll': base64.b64encode(dll).decode(),
                    'expected': [(c, f, line(t, sa) if callable(line) else line, w) for c, f, line, w in expect]})

    case('all in the DLL', message_dll())
    case('a name the DLL lacks', message_dll([b'MSG_SA']),
         expect=[('D3', FILE, lambda t, sa: line_of(t, '"MSG_A"'), 'MSG_A')])
    case('capitals differ', message_dll(), lambda t: at(t, 'configurations').__setitem__(0, 'MSG_a'),
         expect=[('D3', FILE, lambda t, sa: line_of(t, '"MSG_a"'), 'MSG_a')])
    case('lower-case msg_ counts', message_dll(), sainfo=['mission_name', ['msg_sa']],
         expect=[('D3', SA, lambda t, sa: line_of(sa, '"msg_sa"'), 'msg_sa')])
    case('one report for a name used twice', message_dll(), sainfo=['a', ['MSG_X'], 'b', ['MSG_SA'], 'c', ['MSG_X']],
         expect=[('D3', SA, lambda t, sa: line_of(sa, '"MSG_X"'), 'MSG_X')])
    case('in each file, in order', message_dll([b'MSG_Z']), expect=[('D3', SA, lambda t, sa: line_of(sa, '"MSG_SA"'), 'MSG_SA'),
                                                                   ('D3', FILE, lambda t, sa: line_of(t, '"MSG_A"'), 'MSG_A')])
    case('a broken reader file is passed over', message_dll(), sainfo='[["mission_name", ["MSG_Q"]]')
    case('a DLL with no names', message_dll([]), expect=[('D0', 'Mech3Msg.dll', None, None)])
    case('not a DLL', b'not a dll', expect=[('D0', 'Mech3Msg.dll', None, None)])
    case('a DLL without ZLocGetID', message_dll(exports=False), expect=[('D0', 'Mech3Msg.dll', None, None)])
    case('a DLL cut short', message_dll()[:0x420], expect=[('D0', 'Mech3Msg.dll', None, None)])
    return out


def load_python(path):
    spec = importlib.util.spec_from_file_location('check_mech_under_test', path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


NODE_RUN = r'''
const M = require(process.argv[1]);
const cases = JSON.parse(require('fs').readFileSync(0, 'utf8'));
process.stdout.write(JSON.stringify(cases.map((c) => M.check(c.files, c.rows,
  c.dll === undefined || c.dll === null ? null : Uint8Array.from(Buffer.from(c.dll, 'base64'))))));
'''


def run_js(path, all_cases):
    r = subprocess.run(['node', '-e', NODE_RUN, str(path)], input=json.dumps(all_cases), capture_output=True,
                       text=True, timeout=300)
    if r.returncode:
        raise RuntimeError(f'node failed: {r.stderr.strip()[:300]}')
    return json.loads(r.stdout)


def run_py(path, all_cases):
    m = load_python(path)
    out = []
    for c in all_cases:
        dll = c.get('dll')
        problems, summary = m.check(c['files'], c['rows'], None if dll is None else base64.b64decode(dll))
        out.append(json.loads(json.dumps({'problems': problems, 'summary': summary})))
    return out


def judge(all_cases, py, js):
    bad = []
    for c, p, j in zip(all_cases, py, js):
        got = [(x['code'], x['file'], x['line'], x['where']) for x in p['problems']]
        if got != [tuple(e) for e in c['expected']]:
            bad.append(f'{c["name"]}: python gave {got}, wanted {c["expected"]}')
        if p != j:
            bad.append(f'{c["name"]}: python and the page differ')
    return bad


# ---- the field table against the port ----

# The reference's paths, as the table's contexts (or its record names).
REFERENCE_PATHS = {
    '': ['top'], 'torso_shake': ['torso_shake'], 'firepoints/<node>, ammo': ['firepoint', 'ammo'],
    'firepoints/<node>': ['firepoint'], 'configurations/<name>': ['config'], 'configurations/<name>/engine': ['engine'],
    'configurations/<name>/armor': ['armor'], 'configurations/<name>/weapons/(...)': ['weapon'],
    'configurations/<name>/weapons/(...)/ammo': ['ammo'], 'camera': ['=views'], 'camera/<view>': ['view'],
    'camera/<view>/look_limits': ['look_limits'], 'animations': ['animations'], 'animations/canned': ['=canned'],
    'animations/canned/<effect>': ['canned'], 'animations/motion': ['=gaits'], 'animations/motion/<gait>': ['gait'],
}
# Where each context's keys are read: (file, the text it starts at, the text it ends before).
READERS = {
    'top': [('mech3/mech_reader.cpp', 'bool read_head(', 'void read_firepoints(')],
    'torso_shake': [('mech3/mech_reader.cpp', '"torso_shake"', 'lod_range')],
    'firepoint': [('mech3/mech_reader.cpp', 'void read_firepoints(', 'void read_part_slots(')],
    'config': [('mech3/mech_reader.cpp', 'void read_equipment(', 'void read_armor('),
               ('mech3/mech_reader.cpp', 'bool read_configurations(', 'LoadSaved g_load_saved')],
    'engine': [('mech3/mech_reader.cpp', 'bool read_configurations(', 'LoadSaved g_load_saved')],
    'armor': [('mech3/mech_reader.cpp', 'void read_armor(', 'void read_weapons(')],
    'weapon': [('mech3/mech_reader.cpp', 'void read_weapons(', '}  // namespace')],
    'ammo': [('mech3/mech_reader.cpp', 'void read_weapons(', '}  // namespace')],
    'view': [('mech3/player_view.cpp', 'bool MechCamera::read(', 'deg("down"')],
    'look_limits': [('mech3/player_view.cpp', '"look_limits"', 'deg("down", &look_down);\n')],
    'animations': [('mech3/mech_data.cpp', 'void load_animations(', 'for (int i = 0; i <= 6; ++i)')],
    'canned': [('mech3/mech_data.cpp', 'bool load_canned(', 'void make_cockpit(')],
    'gait': [('mech3/mech_data.cpp', 'bool load_gait(', 'bool load_action_motion(')],
}
# How a stretch of reader code takes its value, as the table's read kinds (a name kind is n).
READS = [('f', r'get_float\(|float_key\(|angle_key\(|reader_float\(|\bdeg\('), ('i', r'get_int\(|int_key\(|== zrdr::Int'),
         ('b', r'get_bool\('), ('c', r'get_i?vec[23]\(|reader_vec3\('),
         ('n', r'get_string\(|reader_string\(|list\[1\]\.type == zrdr::String')]
NAME_KINDS = {'part', 'node', 'anim', 'word', 'wep', 'fp', 'eqp'}


def region(file, start, end):
    t = (SRC / file).read_text()
    a = t.index(start)
    return t[a:t.index(end, a + len(start)) + (len(end) if end.endswith('\n') else 0)]


def against_sources():
    """The table's keys and record names are the modding reference's; each key's read kinds are the ones the ported
    readers use on it; the part, equipment, weapon and mech names are the game's tables (mech_names.cpp)."""
    bad = []
    fields = load_python(PY).FIELDS
    reference = set()
    for path, key in re.findall(r'^\s*\{("[^"]*"|C|A|Cam), "([^"]+)"',
                                (SRC / 'upgrades/reference/reference_dfn.cpp').read_text(), re.M):
        path = {'C': 'configurations/<name>', 'A': 'configurations/<name>/armor', 'Cam': 'camera/<view>'}.get(
            path, path.strip('"'))
        for ctx in REFERENCE_PATHS[path]:
            reference.add((ctx, key))
    table = {(ctx, key) for ctx, keys in fields['contexts'].items() for key, spec in keys.items()
             if not key.startswith('_') and not spec.get('unread', '').startswith('stock') and 'beside' not in spec and 'patch' not in spec}
    table |= {(ctx, 'hud') for ctx in ['top']}  # read for whether it is there
    table |= {('=' + kind, name) for kind, names in fields['names'].items() for name in names}
    for ctx, key in sorted(table - reference):
        bad.append(f'the table has {ctx} {key}, which the modding reference lacks')
    for ctx, key in sorted(reference - table):
        bad.append(f'the modding reference has {ctx} {key}, which the table lacks')
    every = {key for _, keys in fields['contexts'].items() for key in keys}
    for ctx, keys in fields['contexts'].items():
        code = [region(*r) for r in READERS[ctx]]
        for key, spec in keys.items():
            if 'v' not in spec:
                continue
            spans = []
            for t in code:
                lines = t.splitlines()
                for i, line in enumerate(lines):
                    if f'"{key}"' in line:
                        j = i + 1
                        while j < len(lines) and not any(f'"{k}"' in lines[j] for k in every if k != key):
                            j += 1
                        spans.append('\n'.join(lines[i:j]))
            if not spans:
                bad.append(f'{ctx} {key}: no reader reads it')
                continue
            got = {kind for kind, pattern in READS for span in spans if re.search(pattern, span)}
            want = {'n' if k in NAME_KINDS else k for k in spec['v']}
            if not want <= got:
                bad.append(f'{ctx} {key}: the table says {sorted(want)}, the readers read {sorted(got)}')
    names = (SRC / 'mech3/mech_names.cpp').read_text()
    parts = re.findall(r'\{"(\w+)", \d+\}', names[names.index('kIds[]'):names.index('const char* part_name')])
    if parts != fields['parts']:
        bad.append(f'the table\'s parts are not part_id\'s: {parts}')
    eq = re.findall(r'"(\w+)"', names[names.index('kEquipment[15]'):names.index('kWeapons[38]')])
    if eq != fields['equipment']:
        bad.append(f'the table\'s equipment is not the game\'s: {eq}')
    weapons = re.findall(r'"(\w+)"', names[names.index('kWeapons[38]'):names.index('};', names.index('kWeapons[38]'))])
    if weapons[:37] != fields['weapons']:
        bad.append(f'the table\'s weapons are not the game\'s 37: {weapons[:37]}')
    techs = re.search(r'kTech\[38\] = \{([\d,\s]+)\}', names[names.index('bool weapon_has_tech('):])
    if [int(x) for x in re.findall(r'\d+', techs.group(1))][:37] != fields['techs']:
        bad.append(f'the table\'s weapon techs are not the game\'s: {techs.group(1)}')
    m = load_python(PY)
    init = (SRC / 'gamez/zsound/zsnd_init.cpp').read_text()
    syntax2 = init[init.index('int32_t read_syntax2('):init.index('int32_t open_device(')]
    flags = tuple(re.findall(r'has\(node, "(\w+)"\)', syntax2))
    if flags != m.SOUND_FLAGS:
        bad.append(f'sounds: the flags {m.SOUND_FLAGS} are not read_syntax2\'s has(): {flags}')
    finds = {w for pair in re.findall(r'find\(node, (?:zfix::options\(\)\.fixed \? "(\w+)" : )?"(\w+)"\)', syntax2)
             for w in pair if w}
    finds |= set(re.findall(r'get_float\(node, "(\w+)"', syntax2))
    finds |= set(re.findall(r'find\(extra, "(\w+)"\)', (SRC / 'mech3/sound_extra.cpp').read_text()))
    mine = {'QUEUE', 'RANGE', 'MINDELAY', 'SUBTITLE', 'VOLUME', 'A3DDIST'} | set(m.SOUND_FORMATS)
    if finds != mine:
        bad.append(f'sounds: the valued words {sorted(mine)} are not the readers\' {sorted(finds)}')
    grp = (SRC / 'gamez/zsound/zsnd_grp.cpp').read_text()
    group = grp[grp.index('Group* read_group('):grp.index('void groups_update(')]
    entry = grp[grp.index('void read_entry('):grp.index('GroupEntry* pick(')]
    gwords = set(re.findall(r'strcmp\(s, "(\w+)"\)', group))
    if gwords != set(m.GROUP_VALUES) | {'PLAY_SOLO', 'EXTRA', 'PLAY_COUNT'}:
        bad.append(f'sounds: the group words are not read_group\'s: {sorted(gwords)}')
    ewords = set(re.findall(r'strcmp\(s, "(\w+)"\)', entry))
    if ewords != set(m.ENTRY_VALUES) | {'PLAY_SOLO'}:
        bad.append(f'sounds: the entry words are not read_entry\'s: {sorted(ewords)}')
    names = (SRC / 'mech3/mech_names.cpp').read_text()
    table = names[names.index('const char* part_name('):]
    table = re.findall(r'"(\w+)"', table[:table.index('}')])
    if tuple(table) != m.PART_NAMES:
        bad.append(f'models: PART_NAMES {m.PART_NAMES} are not part_name\'s {tuple(table)}')
    build = (SRC / 'mech3/mech_build.cpp').read_text()
    body = build[build.index('bool mech_parts(Mech& m) {'):]
    body = body[:body.index('h.part_setup(')]
    ids = {}
    for header in sorted((SRC / 'mech3').glob('*.h')):
        e = re.search(r'kTorso = 1,([^}]*)', header.read_text())
        if e:
            ids = {k: i for i, k in enumerate(['kTorso'] + re.findall(r'(k\w+)', e.group(1)), 1)}
            break
    order = tuple(m.PART_NAMES[ids[k] - 1] for k in re.findall(r'dfn\.parts\[(k\w+)\]', body))
    if order != m.BUILD_ORDER:
        bad.append(f'models: BUILD_ORDER {m.BUILD_ORDER} is not mech_parts\' {order}')
    if '"butt"' not in build or '"%ctoe%02d"' not in (SRC / 'mech3/mech_part_build.cpp').read_text():
        bad.append('models: the jump jets\' "butt" or the toes\' "%ctoe%02d" are no longer in the build')
    mechs = {m: 'clan' if t == '1' else 'sphere' for m, t in
             re.findall(r'\{"(\w+)", (\d)\}', names[names.index('kMechs[19]'):names.index('kEquipment[15]')])}
    if mechs != fields['mechs']:
        bad.append(f'the table\'s mechs are not the game\'s: {mechs}')
    return bad + against_mission_sources(fields)


def body_of(text, start, end):
    return text[text.index(start):text.index(end, text.index(start))]


def against_mission_sources(fields):
    """The targets keys and aiv tags are the ported readers' (zrdraiv.cpp), detail.zrd's names, conditions, operators
    and settings are the settings loader's (options.cpp), and the script commands, their matching lengths and order
    are the interpreter's (zinterp_parse.cpp), with an argument list for each from the modding reference."""
    bad = []
    aiv = (SRC / 'mech3/zrdraiv.cpp').read_text()
    target = aiv[aiv.index('"destroy_anim"') - 2000:aiv.index('"health_below"') + 200]
    target = target[target.index('auto find = [&]'):]
    tkeys = set(re.findall(r'find\((?:value, )?"(\w+)"\)', target))
    switches = re.findall(r'\{"(\w+)", 0x[0-9a-f]+\}', target)
    if tkeys | set(switches) != set(fields['targets']['keys']) or switches != fields['targets']['switches']:
        bad.append(f'targets: the keys are not the reader\'s: {sorted(tkeys)} and the switches {switches}')
    vehicle = aiv[aiv.index('find("params")') - 200:aiv.index('find("mech3")') + 20]
    tags = set(re.findall(r'find\((?:value, )?"(\w+)"\)', vehicle))
    a = fields['aiv']
    mine = set(a['tags']) | set(a['other']) | set(a['old'])
    if tags != mine:
        bad.append(f'aiv: the tags {sorted(mine)} are not the reader\'s {sorted(tags)}')
    known = re.findall(r'strcmp\(name, "(\w+)"\) == 0', aiv[aiv.index('find(value, "sound_tag")'):])[:5]
    if [n for n in known if n not in a['voices']] != a['misspelt']:
        bad.append(f'aiv: the misspelt voices {a["misspelt"]} are not the ones the rebuild knows: {known}')
    opts = (SRC / 'mech3/options.cpp').read_text()
    named = {k: int(v) for k, v in re.findall(r'\{"(\w+)", (\d+)\}', body_of(opts, 'kNamed[] = {', '};'))}
    d = fields['detail']
    if named != d['values']:
        bad.append(f'detail: the values are not kNamed: {named}')
    cond = body_of(opts, '"DEFAULT"', '\n}\n')
    if re.findall(r'strcmp\(name, "(\w+)"\)', cond) != d['conditions']:
        bad.append(f'detail: the conditions {d["conditions"]} are not the loader\'s')
    if re.findall(r'strcmp\(op, "([^"]+)"\)', body_of(opts, 'int32_t compare(', '\n}\n')) != d['ops']:
        bad.append(f'detail: the operators {d["ops"]} are not compare()\'s')
    reads = re.findall(r'\bd\((?:hw \? )?"(\w+)"(?: : "(\w+)")?', opts)
    reads = {w for pair in reads for w in pair if w}
    if reads != set(d['read']):
        bad.append(f'detail: the settings {sorted(d["read"])} are not the ones read: {sorted(reads)}')
    src = (SRC / 'gamez/zinterp/zinterp_parse.cpp').read_text()

    def names(text):  # [name, length], -1 for an exact match, in the order the interpreter tries them
        return [[m.group(1) or m.group(3), int(m.group(2), 0) if m.group(2) else -1] for m in
                re.finditer(r'\bis\(argv0, "(\w+)", (\w+)\)|\b(?:exact\(argv0|argv0_is\(in), "(\w+)"\)', text)]

    i = fields['interp']
    if names(body_of(src, 'bool preprocess(', '\n}\n')) != i['pre']:
        bad.append('interp: the preprocessor\'s words are not the table\'s')
    letters = {}
    for m in re.finditer(r'^Result letter_(\w+)\(Interp& in, const char\* argv0\) \{', src, re.M):
        letters[m.group(1).upper()] = names(body_of(src, m.group(0), '\n}\n'))
    disp = body_of(src, 'bool dispatch(', '\n}\n')
    for letter, call in re.findall(r"case '(\w)':(?: case '\w':)?\s*r = (is\(argv0[^)]*\))", disp):
        letters[letter] = names(call)
    if letters != i['letters']:
        diff = sorted(k for k in set(letters) | set(i['letters']) if letters.get(k) != i['letters'].get(k))
        bad.append(f'interp: the commands under {diff} are not the interpreter\'s')
    ref = (SRC / 'upgrades/reference/reference_interp.cpp').read_text()
    types = {n: k for n, k in re.findall(r'\{"(?:command|MW3)", "(\w+)", "([^"]*)"', ref) if n != 'SEQ'}
    if types != i['types']:
        bad.append(f'interp: the argument lists are not the modding reference\'s: '
                   f'{sorted(set(types.items()) ^ set(i["types"].items()))[:6]}')
    if 'argv0_is(in, "WorldSetGravity")' not in (SRC / 'mech3/mech3_interp.cpp').read_text():
        bad.append('interp: MW3\'s WorldSetGravity is no longer matched by its exact name')
    commands = {n for k, v in letters.items() for n, _ in v if n != 'SEQ'} | {'WorldSetGravity'}
    if set(types) - commands:
        bad.append(f'interp: the reference has commands the interpreter lacks: {sorted(set(types) - commands)}')
    return bad


def against_turret_source():
    """The turret check's LIMITS keys are the setup's (turret.cpp, YAW) and the TURRET PITCH upgrade's (PITCH)."""
    setup = region('mech3/turret.cpp', 'void Turret::setup(', '"BBOX"')
    limits = setup[setup.index('"LIMITS"'):]
    pitch = (SRC / 'upgrades' / 'mods' / 'turret_pitch.cpp').read_text()
    keys = set(re.findall(r'get_vec2\(\w+, "(\w+)"', limits)) | set(re.findall(r'get_vec2\(\w+, "(\w+)"', pitch))
    checked = set(re.findall(r"\('(\w+)', '(\w+)'\)", PY.read_text().split('class Turrets')[1].split('def pitch')[0])[0])
    return [] if keys == checked == {'YAW', 'PITCH'} else [f'turrets: the readers take {keys}, the check {checked}']


def against_wanted():
    """The page keeps the files the check reads from a dropped zip or folder and skips the rest: every reader file is
    read for its message names."""
    want = {'reader/dfn_madcat.zrd.json': 'reader', 'sounds.zrd.json': 'reader', 'm1/targets.zrd.json': 'reader',
            'm1/aiv.zrd.json': 'reader', 'm1/reg_inside_c4m7.zrd.json': 'reader', 'anim/metadata.json': 'reader',
            'reader/detail.zrd.json': 'reader', 'interp.json': 'reader', 'rows.txt': 'rows',
            'mech_madcat.flt.json': 'model', 'mech_madcat_hud.flt.json': None, 'm1/valves.zrd.json': 'reader',
            'reader/weapons.zrd.json': 'reader', 'Mech3Msg.dll': 'dll', 'game/Ir50_32.dll': 'dll',
            'm1/manifest.json': None, 'reg_x.json': None}
    r = subprocess.run(['node', '-e', 'const M = require(process.argv[1]); const names = JSON.parse(process.argv[2]);'
                        'process.stdout.write(JSON.stringify(names.map(n => M.wanted(n))))', str(JS),
                        json.dumps(list(want))], capture_output=True, text=True, timeout=60)
    got = dict(zip(want, json.loads(r.stdout))) if not r.returncode else r.stderr.strip()[:300]
    return [] if got == want else [f'wanted: got {got}']


def against_marks():
    """A note the game's own files raise is marked on both sides; the same fault a mod adds elsewhere isn't."""
    snd = sounds_base()
    mech = at(snd, 'SETS', 'mech')
    mech[0][0:3] = ['mech_heat_critical', '0001.wav', 'VOICE_QUEUE']
    mech.append(['snd_new', 'new.wav', 'VOICE_QUEUE'])
    dfn = base()
    at(dfn, 'recoil_slide')[0] = '1.5.0'
    c = [{'name': 'marks', 'files': {SND: text(snd), 'dfn_strider.zrd.json': text(dfn), FILE: text(dfn)},
          'rows': None, 'expected': []}]
    aiv = ['Alan_Matilla', [0, [0.0, 0.0, 0.0], 0.0, 1, 'skin', [0]], 'Alan_Matila', [0, [0.0, 0.0, 0.0], 0.0, 1, 'skin', [0]]]
    c[0]['files'].update({'c1/aiv.zrd.json': text(aiv)})
    py, js = run_py(PY, c), run_js(JS, c)
    got = sorted((p['code'], p['file'], p['where'], bool(p.get('stock')), p['severity']) for p in py[0]['problems'])
    want = [('A7', SND, 'set mech: mech_heat_critical', True, 'note'), ('A7', SND, 'set mech: snd_new', False, 'note'),
            ('M14', FILE, 'madcat', False, 'note'), ('M14', 'dfn_strider.zrd.json', 'strider', True, 'note'),
            ('V9', 'c1/aiv.zrd.json', 'Alan_Matila', False, 'warning'),
            ('V9', 'c1/aiv.zrd.json', 'Alan_Matilla', True, 'note')]
    bad = [] if got == want else [f'marks: got {got}, wanted {want}']
    if py != js:
        bad.append('marks: python and the page differ')
    return bad


def against_message_marks():
    """A missing name the game's own files have is marked on both sides; the same name in another file isn't."""
    dll = base64.b64encode(message_dll()).decode()
    c = [{'name': 'message marks', 'rows': None, 'expected': [], 'dll': dll,
          'files': {'c1/sainfo.zrd.json': text(['verbose', ['MSG_C1SA1_VERBOSE']]),
                    'c1/other.zrd.json': text(['verbose', ['MSG_C1SA1_VERBOSE']])}}]
    py, js = run_py(PY, c), run_js(JS, c)
    got = sorted((p['code'], p['file'], p['where'], bool(p.get('stock')), p['severity']) for p in py[0]['problems'])
    want = [('D3', 'c1/other.zrd.json', 'MSG_C1SA1_VERBOSE', False, 'warning'),
            ('D3', 'c1/sainfo.zrd.json', 'MSG_C1SA1_VERBOSE', True, 'note')]
    bad = [] if got == want else [f'message marks: got {got}, wanted {want}']
    if py != js:
        bad.append('message marks: python and the page differ')
    return bad


# Each game's message names the DLL it ships with lacks (docs/fixes.md), as reports (one per name and file), and the
# message names its reader files hold.
GAMES = {'mw3-1.2': (0, 2095), 'mw3-1.0': (2, 2071), 'pm': (58, 1956)}


def against_games(folder):
    """DIR/<game>/: every reader file of that game (unzbd's exports of each reader*.zbd, in any folders) and its
    Mech3Msg.dll, for mw3-1.2, mw3-1.0 and pm. Both sides agree; the only message reports are the game's own (MW3 1.0's
    two in c3 mission 6, Pirate's Moon's twenty names), all marked as also in the stock game."""
    bad = []
    for game, (reports, names) in GAMES.items():
        root = Path(folder) / game
        if not (root / 'Mech3Msg.dll').exists():
            bad.append(f'games: no {root / "Mech3Msg.dll"}')
            continue
        files = {str(p.relative_to(root)): p.read_text() for p in sorted(root.rglob('*.zrd.json'))}
        c = [{'name': game, 'files': files, 'rows': None, 'expected': [],
              'dll': base64.b64encode((root / 'Mech3Msg.dll').read_bytes()).decode()}]
        py, js = run_py(PY, c), run_js(JS, c)
        got = [p for p in py[0]['problems'] if p['code'] in ('D0', 'D3')]
        if (len(got), py[0]['summary']['messages']) != (reports, names):
            bad.append(f'games: {game} gave {len(got)} message reports and {py[0]["summary"]["messages"]} names, '
                       f'wanted {reports} and {names}')
        unmarked = [(p['file'], p['where']) for p in got if not p.get('stock')]
        if unmarked:
            bad.append(f'games: {game} not marked as also in the stock game: {unmarked}')
        if py != js:
            bad.append(f'games: {game}: python and the page differ')
    return bad


def against_stock(folder, mechlib=None):
    """Every stock dfn and sounds.zrd: both sides agree, and only the game's own known faults are reported, as notes:
    the Elemental's armor, the Strider's recoil_slide, the Sunder's extra; in sounds.zrd three VOICE_QUEUEs, the AMS's
    3D list, the six ammo groups' PLAY_COUNT and six names neither a sound nor a group (docs/discoveries.md); with the
    models, the Champion's two side-torso firepoints on its arms (docs/damage.md)."""
    files = {p.name: p.read_text() for p in sorted(Path(folder).glob('dfn_*.json'))}
    if len(files) != 19 or not (Path(folder) / SND).exists():
        return [f'stock: {len(files)} dfn files in {folder}, wanted 19, and {SND}']
    files[SND] = (Path(folder) / SND).read_text()
    if mechlib:
        models = {p.name: p.read_text() for p in sorted(Path(mechlib).glob('mech_*.flt.json'))}
        if len(models) != 56:  # 19 mechs, each with _1, and _hud but for the Elemental
            return [f'stock: {len(models)} mech models in {mechlib}, wanted 56']
        files.update(models)
    c = [{'name': 'stock', 'files': files, 'rows': None, 'expected': []}]
    py, js = run_py(PY, c), run_js(JS, c)
    got = sorted((x['code'], x['file'], x['severity']) for x in py[0]['problems'])
    want = sorted([('M3', 'dfn_elemental.zrd.json', 'note'), ('M14', 'dfn_strider.zrd.json', 'note'),
                   ('M11', 'dfn_sunder.zrd.json', 'note')] + [('A7', SND, 'note')] * 4 + [('A10', SND, 'note')] * 6 +
                  [('A11', SND, 'note')] * 6 +
                  [('L8', 'dfn_champion.zrd.json', 'note')] * (2 if mechlib else 0))  # side-torso firepoints on arms
    bad = [] if got == want else [f'stock: got {got}, wanted {want}']
    unmarked = [(p['code'], p['file'], p['where']) for p in py[0]['problems'] if not p.get('stock')]
    if unmarked:
        bad.append(f'stock: not marked as also in the stock game: {unmarked}')
    if mechlib and py[0]['summary']['models'] != 19:
        bad.append(f'stock: {py[0]["summary"]["models"]} models checked, wanted 19')
    if py != js:
        bad.append('stock: python and the page differ')
    return bad


def against_missions(folder):
    """Every stock mission reader (DIR/missions/<world>-reader*/, unzbd's exports), each world's anim names
    (DIR/anim-<world>/metadata.json), detail.zrd (DIR/reader/detail.zrd.json) and interp.zbd's scripts
    (DIR/interp.json): both sides agree, and only the game's own known faults are reported, all marked, as notes
    (docs/discoveries.md): c4's two Instant Action records with loose orders, c4b mission 6's two regions, the two
    misspelled Alan_Mattila records, four auxname keys in c4b mission 5, SoundAPI, and the script commands the exe
    lacks (LoadGameGen, GameGenSetWorld, SetModelDirectory) and c1's Object3DSetScrllAlways."""
    root = Path(folder)
    files = {}
    for d in sorted(root.glob('missions/*-reader*')):
        if d.is_dir():
            files.update({str(p.relative_to(root)): p.read_text() for p in sorted(d.glob('*.json'))})
    files.update({str(p.relative_to(root)): p.read_text() for p in sorted(root.glob('anim-*/metadata.json'))})
    for name in ('reader/detail.zrd.json', 'interp.json'):
        if (root / name).exists():
            files[name] = (root / name).read_text()
    c = [{'name': 'stock missions', 'files': files, 'rows': None, 'expected': []}]
    py, js = run_py(PY, c), run_js(JS, c)
    s = py[0]['summary']
    counts = (s['targets'], s['vehicles'], s['orders'], s['settings'], s['scripts'])
    bad = [] if counts == (127, 768, 2573, 26, 44) else [
        f'stock missions: {counts} targets, vehicles, orders, settings, scripts; wanted (127, 768, 2573, 26, 44)']
    got = sorted((x['code'], x['severity']) for x in py[0]['problems'])
    want = sorted([('I1', 'note')] * 21 + [('O7', 'note')] * 4 + [('V11', 'note')] * 3 + [('V9', 'note')] * 2 +
                  [('V8', 'note')] * 2 + [('E1', 'note'), ('E7', 'note')])
    if got != want:
        bad.append(f'stock missions: got {got}, wanted {want}')
    unmarked = [(p['code'], p['file'], p['where']) for p in py[0]['problems'] if not p.get('stock')]
    if unmarked:
        bad.append(f'stock missions: not marked as also in the stock game: {unmarked}')
    if py != js:
        bad.append('stock missions: python and the page differ')
    return bad


def tagged(path, marker):
    return [i for i, line in enumerate(path.read_text().splitlines()) if marker in line]


def broken_copy(path, index, folder):
    """The file with the report on line `index` switched off: the call stays, its problem goes nowhere."""
    lines = path.read_text().splitlines(keepends=True)
    if path.suffix == '.py':
        assert re.search(r'(self\.say|problem)\(', lines[index]), lines[index]
        lines[index] = re.sub(r'(self\.say|problem)\(', '(lambda *a, **k: None)(', lines[index], count=1)
    else:
        assert re.search(r'(self\.say|this\.say|problem)\(', lines[index]), lines[index]
        lines[index] = re.sub(r'(self\.say|this\.say|problem)\(', '(function () {})(', lines[index], count=1)
    folder = Path(tempfile.mkdtemp(dir=folder))  # its own folder: same size, same second, so a shared one reuses .pyc
    copy_ = folder / path.name
    copy_.write_text(''.join(lines))
    if path.suffix == '.py':
        (folder / 'web').mkdir()
        shutil.copy(JS, folder / 'web' / JS.name)  # the table check_mech.py reads
        shutil.copy(HERE / 'check_weapons.py', folder)
        shutil.copy(HERE / 'patch_weapons.py', folder)
        shutil.copy(HERE / 'web' / 'weapon-check.js', folder / 'web')
    else:
        shutil.copy(HERE / 'web' / 'weapon-check.js', folder)
    return copy_


def main(argv):
    all_cases = cases() + sound_cases() + model_cases() + mission_cases() + message_cases() + turret_cases()
    py, js = run_py(PY, all_cases), run_js(JS, all_cases)
    failures = (judge(all_cases, py, js) + against_sources() + against_marks() + against_message_marks() +
                against_wanted() + against_turret_source())
    if '--stock' in argv:
        failures += against_stock(argv[argv.index('--stock') + 1],
                                  argv[argv.index('--mechlib') + 1] if '--mechlib' in argv else None)
    if '--missions' in argv:
        failures += against_missions(argv[argv.index('--missions') + 1])
    if '--messages' in argv:
        failures += against_games(argv[argv.index('--messages') + 1])
    for f in failures:
        print('FAIL', f)
    rules = sorted({line.split('rule:')[1].split()[0] for line in PY.read_text().splitlines() if '# rule:' in line})
    print(f'{len(all_cases)} cases, {len(rules)} rules ({" ".join(rules)}): '
          f'{"all agree" if not failures else f"{len(failures)} failures"}')
    if failures or '--no-breaks' in argv:
        return 1 if failures else 0

    missed = []
    with tempfile.TemporaryDirectory() as tmp:
        for path, marker in ((PY, '# rule:'), (JS, '// rule:')):
            for index in tagged(path, marker):
                rule = path.read_text().splitlines()[index].split('rule:')[1].split()[0]
                copy_ = broken_copy(path, index, tmp)
                if path == PY:
                    caught = judge(all_cases, run_py(copy_, all_cases), js)
                else:
                    caught = judge(all_cases, py, run_js(copy_, all_cases))
                what = f'{path.name} line {index + 1} ({rule})'
                print(f'break {what}: {"caught, " + str(len(caught)) + " failing" if caught else "MISSED"}')
                if not caught:
                    missed.append(what)
    print(f'breaks: {"all caught" if not missed else "missed " + ", ".join(missed)}')
    return 1 if missed else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
