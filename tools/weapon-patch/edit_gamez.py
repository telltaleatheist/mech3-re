#!/usr/bin/env python3
"""Edits a world's gamez files (mech3ax's unzbd output of a gamez.zbd) for modders, and hands back files ready for
rezbd, with a plain list of what changed and what to put in weapons.json.

    edit_gamez.py gamez.zip -o out.zip look   WEAPON [--weapons weapons.json] [--name N] [--texture T] [--only IDX..]
    edit_gamez.py gamez.zip -o out.zip texture NODE TEXTURE [--only IDX..]
    edit_gamez.py gamez.zip -o out.zip copy    NODE NEW_NAME
    edit_gamez.py gamez.zip -o out.zip bullets

Four operations (the functions below; they take and change the five parsed JSON files and do no file reading or
writing, so the page's web/gamez-edit.js is the same code in JavaScript, held to the same output by
test_gamez_edit.py):

    own_texture   a model gets its own texture slot: a new texture entry, a copy of its material, a copy of the
                  model, the node pointed at the copy. Shared materials and models are never edited.
    copy_node     a node and everything under it, copied under a new name (railgun.flt from hvy_gauss.flt).
    weapon_look   a weapon's flyout node copied under a new name, with its own texture: both of the above.
    bigger_mg_bullets  the machine gun's tracer model replaced by a thin streak (mac_trc.flt's "tracer" from
                  ultra_trc.flt's "a").

The list starts with which of the game's worlds it was given (recognize, world_line; the table WORLDS is read from
web/gamez-edit.js), so an edit isn't put back in the wrong world's folder.

Each operation checks everything first and changes nothing when it refuses (EditError, in plain words). The free
chain of node slots is kept right when nodes are appended (docs/gamez.md, Adding nodes). Standard library only.
"""
import argparse
import copy
import json
import re
import sys
import zipfile
from pathlib import Path

import check_gamez

TABLE = check_gamez.TABLE
FILES = check_gamez.FILES
HERE = Path(__file__).resolve().parent


def load_worlds():
    """The game's worlds, from the table between /*WORLDS*/ and /*END*/ in web/gamez-edit.js."""
    js = (HERE / 'web' / 'gamez-edit.js').read_text()
    start = js.index('/*WORLDS*/') + len('/*WORLDS*/')
    return json.loads(js[start:js.index('/*END*/', start)])


WORLDS = load_worlds()
COPYABLE = ('Object3d', 'Lod')  # node classes whose data names no other node
STREAK = {'verts': [(0.0, 0.0, 0.0), (0.1, 0.0, -1.6), (-0.1, 0.0, -1.6), (0.0, -0.1, -1.6), (0.0, 0.1, -1.6)],
          'mid_z': -0.8, 'diag': 0.83}


class EditError(Exception):
    """A refusal, in plain words. `choices` (when set) lists the nodes the modder can pick from: [index, name, model]."""

    def __init__(self, what, choices=None):
        super().__init__(what)
        self.what, self.choices = what, choices


def ch(file, what, why, index=None, field=None, old=None, new=None, search=None):
    """One change, for the list the modder reads: what was done, where (file, entry number, field, old and new
    value, a search string from the data that finds it), and why in one plain sentence."""
    return {'file': file, 'what': what, 'why': why, 'index': index, 'field': field,
            'old': None if old is None else json.dumps(old), 'new': None if new is None else json.dumps(new),
            'search': search}


def cls_of(n):
    return check_gamez.node_class(n)


def stem(name):
    return name[:name.rindex('.')] if '.' in name else name


# ---- finding things ----

def where_is(world, i):
    n = world['nodes'][i]
    ps = ', '.join(f'{p} ({world["nodes"][p]["name"]})' for p in n['parent_indices'] if 0 <= p < len(world['nodes']))
    return f'node {i} ({n["name"]})' + (f', under {ps}' if ps else ', with no parent')


def resolve_node(world, spec, what='node'):
    """The index of the node `spec` (an index, or a name). A name that several nodes have is a refusal that lists
    them, so the modder can give the index."""
    nodes = world['nodes']
    if isinstance(spec, int) and not isinstance(spec, bool):
        if not 0 <= spec < len(nodes) or cls_of(nodes[spec]) == 'Empty':
            raise EditError(f'There is no {what} number {spec} in this world.')
        return spec
    found = [i for i, n in enumerate(nodes) if n.get('name') == spec and cls_of(n) != 'Empty']
    if not found:
        raise EditError(f'This world has no {what} named "{spec}".')
    if len(found) > 1:
        raise EditError(f'{len(found)} nodes are named "{spec}": ' + '; '.join(where_is(world, i) for i in found[:8]) +
                        '. Give the number of the one you mean.')
    return found[0]


def child_named(world, root, name):
    nodes = world['nodes']
    got = [c for c in nodes[root]['child_indices'] if nodes[c]['name'] == name]
    if len(got) != 1:
        raise EditError(f'"{nodes[root]["name"]}" should have exactly one child named "{name}" and has {len(got)}.')
    return got[0]


def subtree(world, root):
    """The node and everything under it, parents before children, each once."""
    nodes, order, seen = world['nodes'], [], set()
    stack = [root]
    while stack:
        i = stack.pop()
        if i in seen:
            continue
        seen.add(i)
        order.append(i)
        stack.extend(reversed([c for c in nodes[i]['child_indices'] if 0 <= c < len(nodes)]))
    return order


def model_bearing(world, root):
    """The nodes at and under `root` that show a model (one with polygons), in tree order."""
    nodes, models = world['nodes'], world['models']
    out = []
    for i in subtree(world, root):
        m = nodes[i].get('model_index', -1)
        if isinstance(m, int) and 0 <= m < len(models) and models[m]['polygons']:
            out.append(i)
    return out


# ---- the free chain and the sizes ----

def chain_fix(world, old_nn):
    """After nodes were appended past old_nn: the place the chain of free slots must be changed so it goes on past
    the new nodes, as (what, current, new) or None. docs/gamez.md: the chain runs from node_last_free through the
    free slots (Empty nodes, each one's parent_indices holds the next) to the slots past the list."""
    nodes, meta = world['nodes'], world['metadata']
    new_nn = len(nodes)
    if 'node_last_free' not in meta:
        return None
    head, end = meta['node_last_free'], TABLE['chain_end']
    if head == -1:
        return None  # rezbd writes the list's length
    if head == old_nn:
        return ('head', None, old_nn, new_nn)
    i, seen, last = head, set(), None
    while 0 <= i < old_nn and i not in seen and cls_of(nodes[i]) == 'Empty' and len(nodes[i]['parent_indices']) == 1:
        seen.add(i)
        last, i = i, nodes[i]['parent_indices'][0]
    if last is not None and old_nn <= i < new_nn:
        return ('empty', last, i, new_nn)
    if last is None and old_nn <= i < new_nn:
        return ('head', None, i, new_nn)
    return None


def apply_chain(world, fix):
    if fix is None:
        return None
    kind, last, cur, new = fix
    if kind == 'head':
        world['metadata']['node_last_free'] = new
        return ch('metadata.json', 'Moved the start of the free slots past the new nodes',
                  'nodes.json keeps a chain of free slots that new things in a mission are put in; it began right '
                  'where the new nodes now are, so the game would have overwritten them.',
                  field='node_last_free', old=cur, new=new, search='"node_last_free"')
    world['nodes'][last]['parent_indices'] = [new]
    name = world['nodes'][last]['name']
    return ch('nodes.json', f'Pointed the last free slot ({name}) past the new nodes',
              'nodes.json keeps a chain of free slots that new things in a mission are put in; its last slot now '
              'points past the new nodes, so the game finds them where you put them and doesn\'t overwrite them.',
              index=last, field='parent_indices', old=[cur], new=[new], search=f'"name": "{name}"')


def size_fix(world, key, count, spare):
    """Raise a metadata size the new count reaches; the text of what was done, or None."""
    meta = world['metadata']
    size = meta.get(key)
    need = count + spare
    if isinstance(size, int) and size < need:
        meta[key] = need
        return ch('metadata.json', f'Raised {key}',
                  'The game reserves room for this many entries, and the new total no longer fit.',
                  field=key, old=size, new=need, search=f'"{key}"')
    return None


def clean_name(world, name, what, taken):
    if not isinstance(name, str) or not name.strip():
        raise EditError(f'Give the {what} a name.')
    if not check_gamez.ascii_only(name):
        raise EditError(f'"{name}": the {what} name can only have plain ASCII letters (no accents or curly quotes).')
    if any(c in name for c in '"\\/ \t'):
        raise EditError(f'"{name}": the {what} name can\'t have spaces, slashes or quotes.')
    return name


# ---- operation 1: a model's own texture slot ----

def plan_texture(world, root, texture_name, only):
    """Everything own_texture will do, worked out first. Raises EditError."""
    nodes, models, mats, textures = world['nodes'], world['models'], world['materials'], world['textures']
    texture_name = clean_name(world, texture_name, 'texture', None)
    if '.' not in texture_name:
        texture_name += '.tif'
    s = stem(texture_name)
    if len(s) > TABLE['texture_name']:
        raise EditError(f'"{texture_name}" is too long: the world\'s file keeps {TABLE["texture_name"]} letters before '
                        'the ".", so use a shorter name.')
    if any(isinstance(t, dict) and str(t.get('name', '')).lower() == texture_name.lower() for t in textures):
        raise EditError(f'This world already has a texture named "{texture_name}". Pick another name; the new '
                        'entry must be its own, so nothing that uses the old one changes.')
    if len(textures) + 1 > TABLE['most_textures']:
        raise EditError(f'The world has {len(textures)} textures and the game takes at most {TABLE["most_textures"]}.')
    bearing = model_bearing(world, root)
    if not bearing:
        raise EditError(f'Nothing at or under {where_is(world, root)} shows a model, so there is no texture to '
                        'give.')
    if only is None:
        if len(bearing) > 1:
            raise EditError(f'{len(bearing)} nodes under "{nodes[root]["name"]}" show a model; choose which get the '
                            'new texture.',
                            [[i, nodes[i]['name'], nodes[i]['model_index']] for i in bearing])
        picked = bearing
    else:
        picked = list(dict.fromkeys(only))
        bad = [i for i in picked if i not in bearing]
        if bad or not picked:
            raise EditError(f'Node(s) {bad} aren\'t among the nodes at or under "{nodes[root]["name"]}" that show a '
                            'model.', [[i, nodes[i]['name'], nodes[i]['model_index']] for i in bearing])
    material_list = []  # source materials, in order of first use
    for i in picked:
        used = []
        for poly in models[nodes[i]['model_index']]['polygons']:
            for pm in poly['materials']:
                if pm['material_index'] not in used:
                    used.append(pm['material_index'])
        textured = 0
        for mi in used:
            kind, v = next(iter(mats[mi].items()))
            if kind != 'Textured':
                continue
            if isinstance(v.get('cycle'), dict):
                raise EditError(f'"{nodes[i]["name"]}" uses material {mi}, which cycles through several textures; '
                                'giving it one new texture would lose the cycle, so this tool leaves it alone.')
            textured += 1
            if mi not in material_list:
                material_list.append(mi)
        if not textured:
            raise EditError(f'"{nodes[i]["name"]}" (node {i}) has no textured material (it is plain colored), so '
                            'there is no texture to replace.')
    return texture_name, picked, material_list


def own_texture(world, node, texture_name, only=None):
    """Give the model of `node` (or of the nodes under it that show one) its own texture slot: a new texture entry
    `texture_name`, copies of the materials their polygons use, and a copy of each model, the node pointed at its
    copy. `only`: the node numbers to give it to when several qualify. Returns the report."""
    root = resolve_node(world, node)
    texture_name, picked, material_list = plan_texture(world, root, texture_name, only)
    return apply_texture(world, texture_name, picked, material_list)


def apply_texture(world, texture_name, picked, material_list):
    nodes, models, mats, textures = world['nodes'], world['models'], world['materials'], world['textures']
    changes, made = [], []
    nt = len(textures)
    textures.append({'name': texture_name})
    changes.append(ch('textures.json', f'Added a new texture named {texture_name}',
                      'A texture entry is only a name: the game looks the picture up by it. It is new, so nothing '
                      'that uses another texture changes.', index=nt, field='name', new=texture_name,
                      search=f'"name": "{texture_name}"'))
    made.append({'kind': 'texture', 'name': texture_name, 'index': nt})
    new_mat = {}
    for mi in material_list:
        m = copy.deepcopy(mats[mi])
        next(iter(m.values()))['texture_index'] = nt
        new_mat[mi] = len(mats)
        mats.append(m)
        changes.append(ch('materials.json', f'Copied material {mi} as material {new_mat[mi]}, using the new texture',
                          f'Material {mi} is shared with other models, so it was copied and only the copy now uses '
                          f'{texture_name}; the original is untouched.', index=new_mat[mi], field='texture_index',
                          old=next(iter(mats[mi].values()))['texture_index'], new=nt,
                          search=f'"texture_index": {nt}'))
        made.append({'kind': 'material', 'index': new_mat[mi], 'from': mi})
    new_model, users = {}, {}
    for i in picked:
        users.setdefault(nodes[i]['model_index'], []).append(i)
    for mo, who in users.items():
        c = copy.deepcopy(models[mo])
        for poly in c['polygons']:
            for pm in poly['materials']:
                if pm['material_index'] in new_mat:
                    pm['material_index'] = new_mat[pm['material_index']]
        c['parent_count'] = len(who)
        new_model[mo] = len(models)
        models.append(c)
        models[mo]['parent_count'] = max(0, models[mo]['parent_count'] - len(who))
        changes.append(ch('models.json', f'Copied model {mo} as model {new_model[mo]}, its polygons on the copied '
                          f'material{"s" if len(new_mat) > 1 else ""}',
                          f'Model {mo} may be used by other nodes, so it was copied and only the copy points at the '
                          'new material.', index=new_model[mo], field='material_index',
                          old=[x for x in new_mat], new=[new_mat[x] for x in new_mat],
                          search=f'"material_index": {new_mat[next(iter(new_mat))]}'))
        made.append({'kind': 'model', 'index': new_model[mo], 'from': mo})
    for i in picked:
        old = nodes[i]['model_index']
        nodes[i]['model_index'] = new_model[old]
        changes.append(ch('nodes.json', f'Pointed the node {nodes[i]["name"]} at the copied model',
                          'A node picks its model by number; this one now uses the copy, which has the new texture.',
                          index=i, field='model_index', old=old, new=new_model[old],
                          search=f'"model_index": {new_model[old]}'))
    for key, count, spare in (('material_array_size', len(mats), 1), ('model_array_size', len(models), 1)):
        t = size_fix(world, key, count, spare)
        if t:
            changes.append(t)
    return {'changes': changes, 'made': made, 'notes': []}


# ---- operation 2: copy a node ----

def plan_copy(world, root, new_name):
    nodes = world['nodes']
    new_name = clean_name(world, new_name, 'node', None)
    if len(new_name) > TABLE['node_name']:
        raise EditError(f'"{new_name}" is {len(new_name)} letters, and the file keeps {TABLE["node_name"]}: use a '
                        'shorter name.')
    if any(n.get('name') == new_name for n in nodes):
        raise EditError(f'A node named "{new_name}" already exists in this world: pick another name.')
    order = subtree(world, root)
    inside = set(order)
    for i in order:
        n = nodes[i]
        c = cls_of(n)
        if c not in COPYABLE:
            raise EditError(f'{where_is(world, i)} is a {c} node, which this tool can\'t copy (it holds lists that '
                            'belong to the whole world). Copy a weapon\'s model node instead.')
        if n.get('area_partition') is not None or n.get('virtual_partition') is not None:
            raise EditError(f'{where_is(world, i)} sits in a map partition (it is part of the map), which this tool '
                            'doesn\'t copy.')
        if i != root and any(p not in inside for p in n['parent_indices']):
            raise EditError(f'{where_is(world, i)} also belongs to a node outside the copied tree, so it can\'t be '
                            'copied on its own.')
    return new_name, order


def copy_node(world, node, new_name):
    """Copy `node` and everything under it, appended at the end under `new_name` (the copy of the node itself; the
    nodes under it keep their names). The copy has no parent, like the weapon nodes the game finds by name. Models
    stay shared (their parent_count goes up). Returns the report, with 'map' (old to new node number)."""
    root = resolve_node(world, node)
    new_name, order = plan_copy(world, root, new_name)
    return apply_copy(world, root, new_name, order)


def apply_copy(world, root, new_name, order):
    nodes, models = world['nodes'], world['models']
    old_nn = len(nodes)
    fix = None
    mapping = {old: old_nn + k for k, old in enumerate(order)}
    fix_after = None
    for old in order:
        c = copy.deepcopy(nodes[old])
        c['parent_indices'] = [] if old == root else [mapping[p] for p in c['parent_indices']]
        c['child_indices'] = [mapping[x] for x in c['child_indices'] if x in mapping]
        if old == root:
            c['name'] = new_name
        mo = c.get('model_index', -1)
        if isinstance(mo, int) and 0 <= mo < len(models):
            models[mo]['parent_count'] += 1
        nodes.append(c)
    new_nn = len(nodes)
    fix = chain_fix(world, old_nn)
    span = f'{old_nn} to {new_nn - 1}' if len(order) > 1 else f'{old_nn}'
    under = len(order) - 1
    changes = [ch('nodes.json', f'Copied the node {nodes[root]["name"]}' + (f' and the {under} node'
                  f'{"" if under == 1 else "s"} under it' if under else '') + f' as {new_name}',
                  f'The copy is a new node named {new_name} (node {span}) with no parent, like the other weapon '
                  f'nodes, so weapons.json can name it. The original {nodes[root]["name"]} is untouched.',
                  index=old_nn, field='name', old=nodes[root]['name'], new=new_name,
                  search=f'"name": "{new_name}"')]
    shared = sorted({nodes[o]['model_index'] for o in order if nodes[o].get('model_index', -1) >= 0})
    for mo in shared:
        users = sum(1 for o in order if nodes[o].get('model_index', -1) == mo)
        changes.append(ch('models.json', f'Counted the copy as another user of model {mo}',
                          'The copied nodes use the same models as the originals, and each model keeps a count of '
                          'the nodes that use it.', index=mo, field='parent_count',
                          old=models[mo]['parent_count'] - users, new=models[mo]['parent_count'],
                          search=None))
    t = apply_chain(world, fix)
    if t:
        changes.append(t)
    t = size_fix(world, 'node_array_size', new_nn, 1)
    if t:
        changes.append(t)
    made = [{'kind': 'node', 'name': new_name if k == 0 else nodes[mapping[o]]['name'], 'index': mapping[o],
             'from': o} for k, o in enumerate(order)]
    return {'changes': changes, 'made': made, 'notes': [], 'map': mapping}


# ---- operation 3: bigger machine-gun bullets ----

def bigger_mg_bullets(world):
    """mac_trc.flt's "tracer" model (a point of light: no polygons) replaced by a thin streak: the shape of
    ultra_trc.flt's "a" model, 0.2 by 1.6 meters. Found by name; no node or model is added."""
    nodes, models = world['nodes'], world['models']
    mac = resolve_node(world, 'mac_trc.flt', 'machine-gun tracer')
    ultra = resolve_node(world, 'ultra_trc.flt', 'tracer')
    tracer, a = child_named(world, mac, 'tracer'), child_named(world, ultra, 'a')
    tm, am = nodes[tracer].get('model_index', -1), nodes[a].get('model_index', -1)
    if not (isinstance(tm, int) and 0 <= tm < len(models)) or not (isinstance(am, int) and 0 <= am < len(models)):
        raise EditError('The tracer or the ultra autocannon\'s "a" has no model to copy or replace.')
    src = models[am]
    if len(src['vertices']) != 5 or len(src['polygons']) != 2:
        raise EditError(f'Model {am} (ultra_trc.flt\'s "a") isn\'t the 5-point, 2-polygon streak this edit expects.')
    users = [i for i, n in enumerate(nodes) if cls_of(n) != 'Empty' and n.get('model_index') == tm]
    if len(users) != 1:
        raise EditError(f'The tracer\'s model {tm} is used by {len(users)} nodes, not one, so replacing it would '
                        'change the others too.')
    c = copy.deepcopy(src)
    c['parent_count'] = models[tm]['parent_count']
    for v, (x, y, z) in zip(c['vertices'], STREAK['verts']):
        v['x'], v['y'], v['z'] = x, y, z
    c['bbox_mid'] = {'x': 0.0, 'y': 0.0, 'z': STREAK['mid_z']}
    c['bbox_diag'] = STREAK['diag']
    models[tm] = c
    return {'changes': [ch('models.json', f'Replaced the machine-gun bullet model {tm} with a thin streak',
                           'The stock machine-gun tracer is a single point of light, which can\'t be made bigger; '
                           f'the streak is shaped like the autocannon tracer (model {am}) but 0.2 by 1.6 meters, '
                           f'and it keeps the same number, so the node {nodes[tracer]["name"]} ({tracer}) still '
                           'points at it.', index=tm, field='vertices', old='1 light, 0 polygons',
                           new='5 points, 2 polygons, 0.2 by 1.6 meters', search=None)],
            'made': [], 'notes': []}


# ---- operation 4: a weapon's own look ----

def flyout_models(w):
    """From weapons.json: [weapon, model node name] for each weapon whose FLYOUT names a MODEL, in file order."""
    top = w[0] if isinstance(w, list) and len(w) == 1 and isinstance(w[0], list) else w
    if not isinstance(top, list) or 'BALLISTICS' not in top:
        return None
    k = top.index('BALLISTICS')
    b = top[k + 1] if k + 1 < len(top) and isinstance(top[k + 1], list) else []
    found = []

    def walk(v, weapon):
        for j, x in enumerate(v):
            if x == 'FLYOUT' and j + 1 < len(v) and isinstance(v[j + 1], list):
                body = v[j + 1]
                for q, y in enumerate(body):
                    if y == 'MODEL' and q + 1 < len(body) and isinstance(body[q + 1], list) and \
                            body[q + 1] and isinstance(body[q + 1][0], str):
                        found.append([weapon, body[q + 1][0]])
            elif isinstance(x, list):
                walk(x, weapon)

    for i in range(len(b) - 1):
        if isinstance(b[i], str) and isinstance(b[i + 1], list):
            walk(b[i + 1], b[i])
    return found


def weapon_look(world, weapons, weapon, new_name=None, texture_name=None, only=None):
    """Give `weapon` (a name in weapons.json) its own look: its FLYOUT MODEL node copied under `new_name` (with the
    nodes under it) and the copy's model given its own texture `texture_name`. Returns the report, with the line
    to change in weapons.json."""
    flies = flyout_models(weapons)
    if flies is None:
        raise EditError('weapons.json should be the file unzbd writes: a list that holds BALLISTICS.')
    mine = [f for f in flies if f[0] == weapon]
    if not mine:
        names = ', '.join(sorted({f[0] for f in flies})[:12])
        raise EditError(f'weapons.json has no weapon "{weapon}" with a FLYOUT MODEL. Some that do: {names}.')
    if len(mine) > 1:
        raise EditError(f'"{weapon}" has {len(mine)} FLYOUT MODEL entries; this tool needs exactly one.')
    node_name = mine[0][1]
    base = re.sub(r'[^a-z0-9_]', '', weapon.lower())
    new_name = new_name or (base[:TABLE['node_name'] - 4] + '.flt')
    texture_name = texture_name or (base[:TABLE['texture_name']] + '.tif')
    src = resolve_node(world, node_name, 'flyout')
    # check the texture step on the original before copying anything
    plan_texture(world, src, texture_name, only)
    nn, order = plan_copy(world, src, new_name)
    copied = apply_copy(world, src, nn, order)
    new_root = copied['map'][src]
    mapped = None if only is None else [copied['map'][i] for i in only]
    tex = apply_texture(world, *plan_texture(world, new_root, texture_name, mapped))
    hint = ch('weapons.json', f'Change {weapon}\'s flyout model to {nn}  (you make this edit)',
              f'weapons.json must name the new node for {weapon} to use it. Find "{weapon}", then its "FLYOUT" '
              f'block, then the "MODEL" line under it: only {weapon} gets the copy, every weapon still naming '
              f'{node_name} keeps the old look.', field='FLYOUT, MODEL', old=[node_name], new=[nn],
              search=f'"{weapon}"')
    return {'changes': copied['changes'] + tex['changes'] + [hint], 'made': copied['made'] + tex['made'],
            'notes': []}


# ---- which world it is ----

def name_at(items, i):
    x = items[i] if i < len(items) else None
    return x['name'] if isinstance(x, dict) and isinstance(x.get('name'), str) else None


def recognize(world):
    """The world's folder name ('c4'), or None when it matches none of the game's worlds (or several). By what edits
    leave alone: the first texture names and a few nodes by number (edits only add at the end), and at least the stock
    counts."""
    found = [k for k, w in WORLDS.items()
             if len(world['textures']) >= w['textures'] and len(world['nodes']) >= w['nodes']
             and all(name_at(world['textures'], i) == t for i, t in enumerate(w['first_textures']))
             and all(name_at(world['nodes'], int(i)) == n for i, n in w['named_nodes'].items())]
    return found[0] if len(found) == 1 else None


def world_line(known):
    if known:
        return f"This is {known}'s gamez (stock or edited from it). Put the result back in the {known} folder."
    return (f"World not recognized: this gamez matches none of the game's worlds ({', '.join(WORLDS)}). Put the "
            'result back in the folder you took it from.')


# ---- the files ----

def world_from_files(files):
    """The five parsed files from check_gamez's file texts."""
    w = {}
    for name in FILES:
        if name not in files:
            raise EditError(f'{name} wasn\'t given.')
        w[name.replace('.json', '')] = check_gamez.parse(files[name].lstrip('﻿'))
    return w


def world_to_files(world):
    return {name: json.dumps(world[name.replace('.json', '')], indent=2, ensure_ascii=False) + '\n' for name in FILES}


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    p.add_argument('gamez', type=Path, help='the zip unzbd wrote for a world\'s gamez.zbd, or a folder of its files')
    p.add_argument('-o', '--out', type=Path, required=True, help='the zip to write (for rezbd)')
    sub = p.add_subparsers(dest='op', required=True)
    s = sub.add_parser('look')
    s.add_argument('weapon')
    s.add_argument('--weapons', type=Path, required=True)
    s.add_argument('--name')
    s.add_argument('--texture')
    s.add_argument('--only', type=int, nargs='*')
    s = sub.add_parser('texture')
    s.add_argument('node')
    s.add_argument('texture')
    s.add_argument('--only', type=int, nargs='*')
    s = sub.add_parser('copy')
    s.add_argument('node')
    s.add_argument('new_name')
    sub.add_parser('bullets')
    args = p.parse_args(argv)

    def node_arg(v):
        return int(v) if re.fullmatch(r'[0-9]+', v) else v
    line = None
    try:
        files = check_gamez.read_files(args.gamez)
        world = world_from_files(files)
        line = world_line(recognize(world))
        if args.op == 'look':
            weapons = check_gamez.parse(args.weapons.read_text(encoding='utf-8-sig'))
            report = weapon_look(world, weapons, args.weapon, args.name, args.texture, args.only)
        elif args.op == 'texture':
            report = own_texture(world, node_arg(args.node), args.texture, args.only)
        elif args.op == 'copy':
            report = copy_node(world, node_arg(args.node), args.new_name)
        else:
            report = bigger_mg_bullets(world)
    except EditError as e:
        if line:
            print(line, file=sys.stderr)
        print(f'refused: {e.what}', file=sys.stderr)
        for c in e.choices or []:
            print(f'  node {c[0]}  {c[1]}  (model {c[2]})', file=sys.stderr)
        return 1
    except (OSError, zipfile.BadZipFile, check_gamez.JsonError) as e:
        print(f'refused: {e}', file=sys.stderr)
        return 2
    report['world'] = line
    out = world_to_files(world)
    locate(report, out)
    with zipfile.ZipFile(args.out, 'w', zipfile.ZIP_DEFLATED) as z:
        for name, text in out.items():
            z.writestr(name, text)
        z.writestr('what-was-changed.txt', report_text(report))
    print(report_text(report))
    problems, _ = check_gamez.check(out)
    for q in problems:
        print(f'{q["severity"]} {q["code"]} {q["file"]}: {q["text"]}')
    return 1 if any(q['severity'] == 'error' for q in problems) else 0


def locate(report, texts):
    """Adds to each change the line its entry starts on in the file the modder will open (`line`), and, when it has
    a search string, which match of it is the entry's (`hit`, of `of` matches in the file). `texts`: each file as
    world_to_files wrote it."""
    cache = {}
    for c in report['changes']:
        text = texts.get(c['file'])
        c['line'], c['hit'], c['of'] = None, None, None
        if text is None:
            continue
        if c['file'] not in cache:
            cache[c['file']] = (check_gamez.item_lines(text) if text.lstrip().startswith('[') else None,
                                text.split('\n'))
        starts, lines = cache[c['file']]
        lo = hi = None
        if starts is not None and c['index'] is not None and c['index'] < len(starts):
            lo = starts[c['index']]
            hi = starts[c['index'] + 1] if c['index'] + 1 < len(starts) else len(lines) + 1
            c['line'] = lo
        s = c['search']
        if s:
            marks = [k + 1 for k, ln in enumerate(lines) if s in ln]
            c['of'] = len(marks)
            if lo is None:
                c['line'] = marks[0] if marks else None
                c['hit'] = 1 if marks else None
            else:
                inside = [k for k, m in enumerate(marks) if lo <= m < hi]
                c['hit'] = inside[0] + 1 if inside else None
    return report


def change_text(c):
    """One change as the modder reads it, in plain text."""
    out = [c['what'], f'  File: {c["file"]}' + (f', entry {c["index"]}' if c['index'] is not None else '')
           + (f' (starts on line {c["line"]})' if c.get('line') else '')]
    if c['field']:
        out.append(f'  Field: {c["field"]}' + (f', was {c["old"]}' if c['old'] is not None else '') +
                   (f', now {c["new"]}' if c['new'] is not None else ''))
    if c['search']:
        where = ''
        if c.get('of'):
            where = f' (match {c["hit"]} of {c["of"]})' if c.get('hit') else f' ({c["of"]} matches in the file)'
        out.append(f'  Search for: {c["search"]}{where}')
    out.append(f'  Why: {c["why"]}')
    return '\n'.join(out)


def report_text(report):
    """The whole list, grouped by file in the order the files were first changed, each file's changes in the order
    they were made."""
    order = []
    for c in report['changes']:
        if c['file'] not in order:
            order.append(c['file'])
    parts = ['What was changed, where and why', '']
    if report.get('world'):
        parts += [report['world'], '']
    for f in order:
        parts.append(f'== {f} ==')
        parts += [change_text(c) + '\n' for c in report['changes'] if c['file'] == f]
    parts += report['notes']
    return '\n'.join(parts)


if __name__ == '__main__':
    sys.exit(main())
