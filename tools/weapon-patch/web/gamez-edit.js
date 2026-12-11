/* MechWarrior 3 world (gamez) edits for modders: the operations of edit_gamez.py, in the browser.
 * The operations take and change the five parsed JSON files and do no reading or writing of files; the page around
 * them (further down) reads the files with FileReader, shows what was changed, and builds the zip for rezbd. Nothing
 * is sent anywhere or kept.
 * test_gamez_edit.py runs this file under Node beside edit_gamez.py and wants the same output from both. */
(function (root) {
  'use strict';

  var FILES = ['metadata.json', 'textures.json', 'materials.json', 'models.json', 'nodes.json'];
  var COPYABLE = ['Object3d', 'Lod'];  // node classes whose data names no other node
  var STREAK = { verts: [[0, 0, 0], [0.1, 0, -1.6], [-0.1, 0, -1.6], [0, -0.1, -1.6], [0, 0.1, -1.6]],
                 midZ: -0.8, diag: 0.83 };
  var Check = (typeof require !== 'undefined' && typeof module !== 'undefined') ? require('./gamez-check.js') : root.GamezCheck;
  var TABLE = Check.TABLE;
  // The game's worlds (MW3 1.2's zbd/<world>/gamez.zbd), told apart by what edits leave alone: the first texture names
  // and a few nodes by number (edits only add at the end), and at least the stock counts. edit_gamez.py reads this table.
  var WORLDS = /*WORLDS*/{
    "c1": {"textures": 553, "first_textures": ["rockblok.tif", "shadow.tif", "txwall09d.tif", "fish_boat05.tif"],
           "nodes": 9560, "named_nodes": {"4": "db", "5": "bchwal", "6": "bcwal01", "7": "bwg01"}},
    "c2": {"textures": 619, "first_textures": ["deck04.tif", "deck07.tif", "supp02.tif", "supp03.tif"],
           "nodes": 6065, "named_nodes": {"4": "cpit", "5": "l21", "6": "g109", "7": "m_tread01"}},
    "c3": {"textures": 555, "first_textures": ["c1hedge01.tif", "c1hedge02.tif", "thedude03.tif", "thedude04.tif"],
           "nodes": 8375, "named_nodes": {"4": "the_dude5005", "5": "g146", "6": "lthigh", "7": "g127"}},
    "c4": {"textures": 499, "first_textures": ["thedude03.tif", "thedude04.tif", "thedude07.tif", "thedude06.tif"],
           "nodes": 7963, "named_nodes": {"4": "dbase", "5": "cspan01", "6": "healthy", "7": "destroy"}},
    "c4b": {"textures": 403, "first_textures": ["northlite01.tif", "warehse16.tif", "shadow.tif", "bchall03.tif"],
            "nodes": 2898, "named_nodes": {"4": "dummy", "5": "fire_dummy05.flt", "6": "xplflare2.flt", "7": "tracer"}},
    "t1": {"textures": 344, "first_textures": ["c5strt12.tif", "c5strt15.tif", "c5strt17.tif", "c5strt04.tif"],
           "nodes": 1869, "named_nodes": {"4": "display", "5": "dummy", "6": "jumpy.flt", "7": "ltoe01"}}
  }/*END*/;

  function EditError(what, choices) { this.what = what; this.choices = choices || null; this.message = what; }
  EditError.prototype = Object.create(Error.prototype);

  // A deep copy of parsed JSON. (Not JSON.parse(JSON.stringify(v)): that turns -0 into 0, and unzbd's files hold -0.0
  // in thousands of places, where the sign is a bit of the file rezbd writes.)
  function clone(v) {
    if (Array.isArray(v)) return v.map(clone);
    if (v !== null && typeof v === 'object') {
      var o = {};
      Object.keys(v).forEach(function (k) { o[k] = clone(v[k]); });
      return o;
    }
    return v;
  }
  var NEG_ZERO = '\u0000-0.0';
  function negZero(k, v) { return v === 0 && 1 / v === -Infinity ? NEG_ZERO : v; }
  function toJson(v) {  // JSON.stringify's pretty form (like serde_json's), but -0 written as -0.0
    return JSON.stringify(v, negZero, 2).split('"\\u0000-0.0"').join('-0.0');
  }
  function isInt(v) { return typeof v === 'number' && Number.isInteger(v); }
  function dump(v) {  // json.dumps' text for a value: lists as [a, b]
    if (Array.isArray(v)) return '[' + v.map(dump).join(', ') + ']';
    return JSON.stringify(v);
  }
  function ch(file, what, why, index, field, old, nw, search) {
    return { file: file, what: what, why: why, index: index === undefined ? null : index,
             field: field === undefined ? null : field,
             old: old === undefined || old === null ? null : dump(old),
             'new': nw === undefined || nw === null ? null : dump(nw),
             search: search === undefined ? null : search };
  }
  function clsOf(n) {
    var d = n.data;
    if (typeof d === 'string') return d;
    if (d !== null && typeof d === 'object' && Object.keys(d).length === 1) return Object.keys(d)[0];
    return null;
  }
  function stem(name) { return name.indexOf('.') >= 0 ? name.slice(0, name.lastIndexOf('.')) : name; }
  function asciiOnly(s) { return /^[\x00-\x7f]*$/.test(s); }
  function has(a, x) { return a.indexOf(x) >= 0; }

  // ---- finding things ----

  function whereIs(world, i) {
    var n = world.nodes[i];
    var ps = n.parent_indices.filter(function (p) { return p >= 0 && p < world.nodes.length; })
      .map(function (p) { return p + ' (' + world.nodes[p].name + ')'; }).join(', ');
    return 'node ' + i + ' (' + n.name + ')' + (ps ? ', under ' + ps : ', with no parent');
  }

  function resolveNode(world, spec, what) {
    what = what || 'node';
    var nodes = world.nodes;
    if (isInt(spec)) {
      if (spec < 0 || spec >= nodes.length || clsOf(nodes[spec]) === 'Empty') {
        throw new EditError('There is no ' + what + ' number ' + spec + ' in this world.');
      }
      return spec;
    }
    var found = [];
    nodes.forEach(function (n, i) { if (n.name === spec && clsOf(n) !== 'Empty') found.push(i); });
    if (!found.length) throw new EditError('This world has no ' + what + ' named "' + spec + '".');
    if (found.length > 1) {
      throw new EditError(found.length + ' nodes are named "' + spec + '": ' +
        found.slice(0, 8).map(function (i) { return whereIs(world, i); }).join('; ') +
        '. Give the number of the one you mean.');
    }
    return found[0];
  }

  function childNamed(world, rootIdx, name) {
    var nodes = world.nodes;
    var got = nodes[rootIdx].child_indices.filter(function (c) { return nodes[c].name === name; });
    if (got.length !== 1) {
      throw new EditError('"' + nodes[rootIdx].name + '" should have exactly one child named "' + name + '" and has ' +
        got.length + '.');
    }
    return got[0];
  }

  function subtree(world, rootIdx) {  // the node and everything under it, parents before children, each once
    var nodes = world.nodes, order = [], seen = {}, stack = [rootIdx];
    while (stack.length) {
      var i = stack.pop();
      if (seen[i]) continue;
      seen[i] = true;
      order.push(i);
      var kids = nodes[i].child_indices.filter(function (c) { return c >= 0 && c < nodes.length; });
      for (var k = kids.length - 1; k >= 0; k--) stack.push(kids[k]);
    }
    return order;
  }

  function modelBearing(world, rootIdx) {
    var nodes = world.nodes, models = world.models;
    return subtree(world, rootIdx).filter(function (i) {
      var m = nodes[i].model_index;
      return isInt(m) && m >= 0 && m < models.length && models[m].polygons.length > 0;
    });
  }

  // ---- the free chain and the sizes ----

  function chainFix(world, oldNn) {
    var nodes = world.nodes, meta = world.metadata, newNn = nodes.length;
    if (!('node_last_free' in meta)) return null;
    var head = meta.node_last_free;
    if (head === -1) return null;
    if (head === oldNn) return ['head', null, oldNn, newNn];
    var i = head, seen = {}, last = null;
    while (i >= 0 && i < oldNn && !seen[i] && clsOf(nodes[i]) === 'Empty' && nodes[i].parent_indices.length === 1) {
      seen[i] = true;
      last = i;
      i = nodes[i].parent_indices[0];
    }
    if (last !== null && i >= oldNn && i < newNn) return ['empty', last, i, newNn];
    if (last === null && i >= oldNn && i < newNn) return ['head', null, i, newNn];
    return null;
  }

  function applyChain(world, fix) {
    if (!fix) return null;
    var kind = fix[0], last = fix[1], cur = fix[2], nw = fix[3];
    if (kind === 'head') {
      world.metadata.node_last_free = nw;
      return ch('metadata.json', 'Moved the start of the free slots past the new nodes',
        'nodes.json keeps a chain of free slots that new things in a mission are put in; it began right where the ' +
        'new nodes now are, so the game would have overwritten them.',
        undefined, 'node_last_free', cur, nw, '"node_last_free"');
    }
    world.nodes[last].parent_indices = [nw];
    var name = world.nodes[last].name;
    return ch('nodes.json', 'Pointed the last free slot (' + name + ') past the new nodes',
      'nodes.json keeps a chain of free slots that new things in a mission are put in; its last slot now points ' +
      'past the new nodes, so the game finds them where you put them and doesn\'t overwrite them.',
      last, 'parent_indices', [cur], [nw], '"name": "' + name + '"');
  }

  function sizeFix(world, key, count, spare) {
    var meta = world.metadata, size = meta[key], need = count + spare;
    if (isInt(size) && size < need) {
      meta[key] = need;
      return ch('metadata.json', 'Raised ' + key,
        'The game reserves room for this many entries, and the new total no longer fit.',
        undefined, key, size, need, '"' + key + '"');
    }
    return null;
  }

  function cleanName(name, what) {
    if (typeof name !== 'string' || !name.trim()) throw new EditError('Give the ' + what + ' a name.');
    if (!asciiOnly(name)) {
      throw new EditError('"' + name + '": the ' + what + ' name can only have plain ASCII letters (no accents or curly quotes).');
    }
    if (/["\\\/ \t]/.test(name)) throw new EditError('"' + name + '": the ' + what + ' name can\'t have spaces, slashes or quotes.');
    return name;
  }

  function choicesOf(world, list) {
    return list.map(function (i) { return [i, world.nodes[i].name, world.nodes[i].model_index]; });
  }

  // ---- operation 1: a model's own texture slot ----

  function planTexture(world, rootIdx, textureName, only) {
    var nodes = world.nodes, models = world.models, mats = world.materials, textures = world.textures;
    textureName = cleanName(textureName, 'texture');
    if (textureName.indexOf('.') < 0) textureName += '.tif';
    if (stem(textureName).length > TABLE.texture_name) {
      throw new EditError('"' + textureName + '" is too long: the world\'s file keeps ' + TABLE.texture_name +
        ' letters before the ".", so use a shorter name.');
    }
    if (textures.some(function (t) { return t && String(t.name === undefined ? '' : t.name).toLowerCase() === textureName.toLowerCase(); })) {
      throw new EditError('This world already has a texture named "' + textureName + '". Pick another name; the new ' +
        'entry must be its own, so nothing that uses the old one changes.');
    }
    if (textures.length + 1 > TABLE.most_textures) {
      throw new EditError('The world has ' + textures.length + ' textures and the game takes at most ' + TABLE.most_textures + '.');
    }
    var bearing = modelBearing(world, rootIdx);
    if (!bearing.length) {
      throw new EditError('Nothing at or under ' + whereIs(world, rootIdx) + ' shows a model, so there is no texture to give.');
    }
    var picked;
    if (only === null || only === undefined) {
      if (bearing.length > 1) {
        throw new EditError(bearing.length + ' nodes under "' + nodes[rootIdx].name + '" show a model; choose which get the new texture.',
          choicesOf(world, bearing));
      }
      picked = bearing;
    } else {
      picked = only.filter(function (x, k) { return only.indexOf(x) === k; });
      var bad = picked.filter(function (i) { return !has(bearing, i); });
      if (bad.length || !picked.length) {
        throw new EditError('Node(s) [' + bad.join(', ') + '] aren\'t among the nodes at or under "' + nodes[rootIdx].name +
          '" that show a model.', choicesOf(world, bearing));
      }
    }
    var materialList = [];
    picked.forEach(function (i) {
      var used = [];
      models[nodes[i].model_index].polygons.forEach(function (poly) {
        poly.materials.forEach(function (pm) { if (!has(used, pm.material_index)) used.push(pm.material_index); });
      });
      var textured = 0;
      used.forEach(function (mi) {
        var kind = Object.keys(mats[mi])[0], v = mats[mi][kind];
        if (kind !== 'Textured') return;
        if (v.cycle !== null && typeof v.cycle === 'object') {
          throw new EditError('"' + nodes[i].name + '" uses material ' + mi + ', which cycles through several textures; ' +
            'giving it one new texture would lose the cycle, so this tool leaves it alone.');
        }
        textured++;
        if (!has(materialList, mi)) materialList.push(mi);
      });
      if (!textured) {
        throw new EditError('"' + nodes[i].name + '" (node ' + i + ') has no textured material (it is plain colored), so ' +
          'there is no texture to replace.');
      }
    });
    return [textureName, picked, materialList];
  }

  function ownTexture(world, node, textureName, only) {
    var rootIdx = resolveNode(world, node);
    var plan = planTexture(world, rootIdx, textureName, only);
    return applyTexture(world, plan[0], plan[1], plan[2]);
  }

  function applyTexture(world, textureName, picked, materialList) {
    var nodes = world.nodes, models = world.models, mats = world.materials, textures = world.textures;
    var changes = [], made = [], nt = textures.length;
    textures.push({ name: textureName });
    changes.push(ch('textures.json', 'Added a new texture named ' + textureName,
      'A texture entry is only a name: the game looks the picture up by it. It is new, so nothing that uses another ' +
      'texture changes.', nt, 'name', null, textureName, '"name": "' + textureName + '"'));
    made.push({ kind: 'texture', name: textureName, index: nt });
    var newMat = {}, matKeys = [];
    materialList.forEach(function (mi) {
      var m = clone(mats[mi]), v = m[Object.keys(m)[0]];
      var was = mats[mi][Object.keys(mats[mi])[0]].texture_index;
      v.texture_index = nt;
      newMat[mi] = mats.length;
      matKeys.push(mi);
      mats.push(m);
      changes.push(ch('materials.json', 'Copied material ' + mi + ' as material ' + newMat[mi] + ', using the new texture',
        'Material ' + mi + ' is shared with other models, so it was copied and only the copy now uses ' + textureName +
        '; the original is untouched.', newMat[mi], 'texture_index', was, nt, '"texture_index": ' + nt));
      made.push({ kind: 'material', index: newMat[mi], from: mi });
    });
    var newModel = {}, users = {}, order = [];
    picked.forEach(function (i) {
      var mo = nodes[i].model_index;
      if (!(mo in users)) { users[mo] = []; order.push(mo); }
      users[mo].push(i);
    });
    order.forEach(function (mo) {
      var who = users[mo], c = clone(models[mo]);
      c.polygons.forEach(function (poly) {
        poly.materials.forEach(function (pm) {
          if (pm.material_index in newMat) pm.material_index = newMat[pm.material_index];
        });
      });
      c.parent_count = who.length;
      newModel[mo] = models.length;
      models.push(c);
      models[mo].parent_count = Math.max(0, models[mo].parent_count - who.length);
      changes.push(ch('models.json', 'Copied model ' + mo + ' as model ' + newModel[mo] + ', its polygons on the copied material' +
        (matKeys.length > 1 ? 's' : ''),
        'Model ' + mo + ' may be used by other nodes, so it was copied and only the copy points at the new material.',
        newModel[mo], 'material_index', matKeys, matKeys.map(function (x) { return newMat[x]; }),
        '"material_index": ' + newMat[matKeys[0]]));
      made.push({ kind: 'model', index: newModel[mo], from: mo });
    });
    picked.forEach(function (i) {
      var old = nodes[i].model_index;
      nodes[i].model_index = newModel[old];
      changes.push(ch('nodes.json', 'Pointed the node ' + nodes[i].name + ' at the copied model',
        'A node picks its model by number; this one now uses the copy, which has the new texture.',
        i, 'model_index', old, newModel[old], '"model_index": ' + newModel[old]));
    });
    [['material_array_size', mats.length, 1], ['model_array_size', models.length, 1]].forEach(function (a) {
      var t = sizeFix(world, a[0], a[1], a[2]);
      if (t) changes.push(t);
    });
    return { changes: changes, made: made, notes: [] };
  }

  // ---- operation 2: copy a node ----

  function planCopy(world, rootIdx, newName) {
    var nodes = world.nodes;
    newName = cleanName(newName, 'node');
    if (newName.length > TABLE.node_name) {
      throw new EditError('"' + newName + '" is ' + newName.length + ' letters, and the file keeps ' + TABLE.node_name +
        ': use a shorter name.');
    }
    if (nodes.some(function (n) { return n.name === newName; })) {
      throw new EditError('A node named "' + newName + '" already exists in this world: pick another name.');
    }
    var order = subtree(world, rootIdx), inside = {};
    order.forEach(function (i) { inside[i] = true; });
    order.forEach(function (i) {
      var n = nodes[i], c = clsOf(n);
      if (!has(COPYABLE, c)) {
        throw new EditError(whereIs(world, i) + ' is a ' + c + ' node, which this tool can\'t copy (it holds lists that ' +
          'belong to the whole world). Copy a weapon\'s model node instead.');
      }
      if ((n.area_partition !== null && n.area_partition !== undefined) ||
          (n.virtual_partition !== null && n.virtual_partition !== undefined)) {
        throw new EditError(whereIs(world, i) + ' sits in a map partition (it is part of the map), which this tool ' +
          'doesn\'t copy.');
      }
      if (i !== rootIdx && n.parent_indices.some(function (p) { return !inside[p]; })) {
        throw new EditError(whereIs(world, i) + ' also belongs to a node outside the copied tree, so it can\'t be ' +
          'copied on its own.');
      }
    });
    return [newName, order];
  }

  function copyNode(world, node, newName) {
    var rootIdx = resolveNode(world, node);
    var plan = planCopy(world, rootIdx, newName);
    return applyCopy(world, rootIdx, plan[0], plan[1]);
  }

  function applyCopy(world, rootIdx, newName, order) {
    var nodes = world.nodes, models = world.models, oldNn = nodes.length, mapping = {};
    order.forEach(function (o, k) { mapping[o] = oldNn + k; });
    order.forEach(function (old) {
      var c = clone(nodes[old]);
      c.parent_indices = old === rootIdx ? [] : c.parent_indices.map(function (p) { return mapping[p]; });
      c.child_indices = c.child_indices.filter(function (x) { return x in mapping; }).map(function (x) { return mapping[x]; });
      if (old === rootIdx) c.name = newName;
      var mo = c.model_index;
      if (isInt(mo) && mo >= 0 && mo < models.length) models[mo].parent_count += 1;
      nodes.push(c);
    });
    var newNn = nodes.length, fix = chainFix(world, oldNn);
    var span = order.length > 1 ? oldNn + ' to ' + (newNn - 1) : String(oldNn), under = order.length - 1;
    var changes = [ch('nodes.json', 'Copied the node ' + nodes[rootIdx].name +
      (under ? ' and the ' + under + ' node' + (under === 1 ? '' : 's') + ' under it' : '') + ' as ' + newName,
      'The copy is a new node named ' + newName + ' (node ' + span + ') with no parent, like the other weapon nodes, ' +
      'so weapons.json can name it. The original ' + nodes[rootIdx].name + ' is untouched.',
      oldNn, 'name', nodes[rootIdx].name, newName, '"name": "' + newName + '"')];
    var shared = [];
    order.forEach(function (o) {
      var m = nodes[o].model_index;
      if (isInt(m) && m >= 0 && !has(shared, m)) shared.push(m);
    });
    shared.sort(function (a, b) { return a - b; });
    shared.forEach(function (mo) {
      var users = order.filter(function (o) { return nodes[o].model_index === mo; }).length;
      changes.push(ch('models.json', 'Counted the copy as another user of model ' + mo,
        'The copied nodes use the same models as the originals, and each model keeps a count of the nodes that use it.',
        mo, 'parent_count', models[mo].parent_count - users, models[mo].parent_count, null));
    });
    var t = applyChain(world, fix);
    if (t) changes.push(t);
    t = sizeFix(world, 'node_array_size', newNn, 1);
    if (t) changes.push(t);
    var made = order.map(function (o, k) {
      return { kind: 'node', name: k === 0 ? newName : nodes[mapping[o]].name, index: mapping[o], from: o };
    });
    return { changes: changes, made: made, notes: [], map: mapping };
  }

  // ---- operation 3: bigger machine-gun bullets ----

  function biggerMgBullets(world) {
    var nodes = world.nodes, models = world.models;
    var mac = resolveNode(world, 'mac_trc.flt', 'machine-gun tracer');
    var ultra = resolveNode(world, 'ultra_trc.flt', 'tracer');
    var tracer = childNamed(world, mac, 'tracer'), a = childNamed(world, ultra, 'a');
    var tm = nodes[tracer].model_index, am = nodes[a].model_index;
    if (!(isInt(tm) && tm >= 0 && tm < models.length) || !(isInt(am) && am >= 0 && am < models.length)) {
      throw new EditError('The tracer or the ultra autocannon\'s "a" has no model to copy or replace.');
    }
    var src = models[am];
    if (src.vertices.length !== 5 || src.polygons.length !== 2) {
      throw new EditError('Model ' + am + ' (ultra_trc.flt\'s "a") isn\'t the 5-point, 2-polygon streak this edit expects.');
    }
    var users = 0;
    nodes.forEach(function (n) { if (clsOf(n) !== 'Empty' && n.model_index === tm) users++; });
    if (users !== 1) {
      throw new EditError('The tracer\'s model ' + tm + ' is used by ' + users + ' nodes, not one, so replacing it would ' +
        'change the others too.');
    }
    var c = clone(src);
    c.parent_count = models[tm].parent_count;
    c.vertices.forEach(function (v, k) { v.x = STREAK.verts[k][0]; v.y = STREAK.verts[k][1]; v.z = STREAK.verts[k][2]; });
    c.bbox_mid = { x: 0, y: 0, z: STREAK.midZ };
    c.bbox_diag = STREAK.diag;
    models[tm] = c;
    return { changes: [ch('models.json', 'Replaced the machine-gun bullet model ' + tm + ' with a thin streak',
      'The stock machine-gun tracer is a single point of light, which can\'t be made bigger; the streak is shaped like ' +
      'the autocannon tracer (model ' + am + ') but 0.2 by 1.6 meters, and it keeps the same number, so the node ' +
      nodes[tracer].name + ' (' + tracer + ') still points at it.', tm, 'vertices', '1 light, 0 polygons',
      '5 points, 2 polygons, 0.2 by 1.6 meters', null)], made: [], notes: [] };
  }

  // ---- operation 4: a weapon's own look ----

  function flyoutModels(w) {  // [weapon, model node name] for each weapon whose FLYOUT names a MODEL, in file order
    var top = Array.isArray(w) && w.length === 1 && Array.isArray(w[0]) ? w[0] : w;
    if (!Array.isArray(top) || top.indexOf('BALLISTICS') < 0) return null;
    var k = top.indexOf('BALLISTICS');
    var b = k + 1 < top.length && Array.isArray(top[k + 1]) ? top[k + 1] : [];
    var found = [];
    function walk(v, weapon) {
      for (var j = 0; j < v.length; j++) {
        var x = v[j];
        if (x === 'FLYOUT' && j + 1 < v.length && Array.isArray(v[j + 1])) {
          var body = v[j + 1];
          for (var q = 0; q < body.length; q++) {
            if (body[q] === 'MODEL' && q + 1 < body.length && Array.isArray(body[q + 1]) && body[q + 1].length &&
                typeof body[q + 1][0] === 'string') found.push([weapon, body[q + 1][0]]);
          }
        } else if (Array.isArray(x)) walk(x, weapon);
      }
    }
    for (var i = 0; i < b.length - 1; i++) {
      if (typeof b[i] === 'string' && Array.isArray(b[i + 1])) walk(b[i + 1], b[i]);
    }
    return found;
  }

  function weaponLook(world, weapons, weapon, newName, textureName, only) {
    var flies = flyoutModels(weapons);
    if (flies === null) throw new EditError('weapons.json should be the file unzbd writes: a list that holds BALLISTICS.');
    var mine = flies.filter(function (f) { return f[0] === weapon; });
    if (!mine.length) {
      var names = [];
      flies.forEach(function (f) { if (!has(names, f[0])) names.push(f[0]); });
      names.sort();
      throw new EditError('weapons.json has no weapon "' + weapon + '" with a FLYOUT MODEL. Some that do: ' +
        names.slice(0, 12).join(', ') + '.');
    }
    if (mine.length > 1) throw new EditError('"' + weapon + '" has ' + mine.length + ' FLYOUT MODEL entries; this tool needs exactly one.');
    var nodeName = mine[0][1];
    var base = weapon.toLowerCase().replace(/[^a-z0-9_]/g, '');
    newName = newName || (base.slice(0, TABLE.node_name - 4) + '.flt');
    textureName = textureName || (base.slice(0, TABLE.texture_name) + '.tif');
    var src = resolveNode(world, nodeName, 'flyout');
    planTexture(world, src, textureName, only);
    var cp = planCopy(world, src, newName);
    var copied = applyCopy(world, src, cp[0], cp[1]);
    var newRoot = copied.map[src];
    var mapped = only === null || only === undefined ? null : only.map(function (i) { return copied.map[i]; });
    var tp = planTexture(world, newRoot, textureName, mapped);
    var tex = applyTexture(world, tp[0], tp[1], tp[2]);
    var hint = ch('weapons.json', 'Change ' + weapon + '\'s flyout model to ' + cp[0] + '  (you make this edit)',
      'weapons.json must name the new node for ' + weapon + ' to use it. Find "' + weapon + '", then its "FLYOUT" block, ' +
      'then the "MODEL" line under it: only ' + weapon + ' gets the copy, every weapon still naming ' + nodeName +
      ' keeps the old look.', undefined, 'FLYOUT, MODEL', [nodeName], [cp[0]], '"' + weapon + '"');
    return { changes: copied.changes.concat(tex.changes, [hint]), made: copied.made.concat(tex.made), notes: [] };
  }

  // ---- which world it is ----

  function nameAt(list, i) {
    var x = i < list.length ? list[i] : null;
    return x !== null && typeof x === 'object' && typeof x.name === 'string' ? x.name : null;
  }

  function recognize(world) {  // the world's folder name ('c4'), or null when it matches none of them (or several)
    var found = Object.keys(WORLDS).filter(function (k) {
      var w = WORLDS[k];
      return world.textures.length >= w.textures && world.nodes.length >= w.nodes &&
        w.first_textures.every(function (t, i) { return nameAt(world.textures, i) === t; }) &&
        Object.keys(w.named_nodes).every(function (i) { return nameAt(world.nodes, parseInt(i, 10)) === w.named_nodes[i]; });
    });
    return found.length === 1 ? found[0] : null;
  }

  function worldLine(known) {
    if (known) return 'This is ' + known + '\'s gamez (stock or edited from it). Put the result back in the ' + known + ' folder.';
    return 'World not recognized: this gamez matches none of the game\'s worlds (' + Object.keys(WORLDS).join(', ') +
      '). Put the result back in the folder you took it from.';
  }

  // ---- the files ----

  function worldFromFiles(files) {  // the five parsed files from file texts (a name to its text)
    var w = {};
    FILES.forEach(function (name) {
      if (!(name in files)) throw new EditError(name + ' wasn\'t given.');
      w[name.replace('.json', '')] = JSON.parse(files[name].replace(/^﻿/, ''));
    });
    return w;
  }

  function worldToFiles(world) {
    var out = {};
    FILES.forEach(function (name) { out[name] = toJson(world[name.replace('.json', '')]) + '\n'; });
    return out;
  }

  function itemLines(text) {
    var lines = [], depth = 0, line = 1, re = /"(?:[^"\\\n]|\\.)*"|[\[\]{}]|\n/g, m;
    while ((m = re.exec(text)) !== null) {
      var t = m[0];
      if (t === '\n') line++;
      else if (t === '[' || t === '{') { if (depth === 1) lines.push(line); depth++; }
      else if (t === ']' || t === '}') depth--;
      else if (depth === 1) lines.push(line);
    }
    return lines;
  }

  function locate(report, texts) {  // each change's line, and which match of its search string is the entry's
    var cache = {};
    report.changes.forEach(function (c) {
      var text = texts[c.file];
      c.line = null; c.hit = null; c.of = null;
      if (text === undefined) return;
      if (!(c.file in cache)) cache[c.file] = [/^\s*\[/.test(text) ? itemLines(text) : null, text.split('\n')];
      var starts = cache[c.file][0], lines = cache[c.file][1], lo = null, hi = null;
      if (starts !== null && c.index !== null && c.index < starts.length) {
        lo = starts[c.index];
        hi = c.index + 1 < starts.length ? starts[c.index + 1] : lines.length + 1;
        c.line = lo;
      }
      if (c.search) {
        var marks = [];
        lines.forEach(function (ln, k) { if (ln.indexOf(c.search) >= 0) marks.push(k + 1); });
        c.of = marks.length;
        if (lo === null) {
          c.line = marks.length ? marks[0] : null;
          c.hit = marks.length ? 1 : null;
        } else {
          var inside = -1;
          for (var k = 0; k < marks.length; k++) if (marks[k] >= lo && marks[k] < hi) { inside = k; break; }
          c.hit = inside >= 0 ? inside + 1 : null;
        }
      }
    });
    return report;
  }

  function changeText(c) {
    var out = [c.what, '  File: ' + c.file + (c.index !== null ? ', entry ' + c.index : '') +
      (c.line ? ' (starts on line ' + c.line + ')' : '')];
    if (c.field) out.push('  Field: ' + c.field + (c.old !== null ? ', was ' + c.old : '') + (c['new'] !== null ? ', now ' + c['new'] : ''));
    if (c.search) {
      var where = '';
      if (c.of) where = c.hit ? ' (match ' + c.hit + ' of ' + c.of + ')' : ' (' + c.of + ' matches in the file)';
      out.push('  Search for: ' + c.search + where);
    }
    out.push('  Why: ' + c.why);
    return out.join('\n');
  }

  function reportText(report) {
    var order = [];
    report.changes.forEach(function (c) { if (!has(order, c.file)) order.push(c.file); });
    var parts = ['What was changed, where and why', ''];
    if (report.world) parts.push(report.world, '');
    order.forEach(function (f) {
      parts.push('== ' + f + ' ==');
      report.changes.forEach(function (c) { if (c.file === f) parts.push(changeText(c) + '\n'); });
    });
    return parts.concat(report.notes).join('\n');
  }

  // ---- a zip for rezbd (files stored, not compressed: the page needs no compressor) ----

  var CRC = null;
  function crc32(bytes) {
    if (!CRC) {
      CRC = new Int32Array(256);
      for (var n = 0; n < 256; n++) {
        var c = n;
        for (var k = 0; k < 8; k++) c = c & 1 ? (c >>> 1) ^ 0xedb88320 : c >>> 1;
        CRC[n] = c;
      }
    }
    var crc = -1;
    for (var i = 0; i < bytes.length; i++) crc = (crc >>> 8) ^ CRC[(crc ^ bytes[i]) & 255];
    return (crc ^ -1) >>> 0;
  }

  function makeZip(entries) {  // [[name, text]] to the bytes of a zip
    var enc = new TextEncoder(), parts = [], central = [], offset = 0;
    function le(n, bytes) { var a = []; for (var i = 0; i < bytes; i++) a.push((n >>> (8 * i)) & 255); return a; }
    entries.forEach(function (e) {
      var name = enc.encode(e[0]), data = enc.encode(e[1]), crc = crc32(data);
      var local = [].concat(le(0x04034b50, 4), le(20, 2), le(0x0800, 2), le(0, 2), le(0, 2), le(0x21, 2),
        le(crc, 4), le(data.length, 4), le(data.length, 4), le(name.length, 2), le(0, 2));
      parts.push(Uint8Array.from(local), name, data);
      central.push(Uint8Array.from([].concat(le(0x02014b50, 4), le(20, 2), le(20, 2), le(0x0800, 2), le(0, 2),
        le(0, 2), le(0x21, 2), le(crc, 4), le(data.length, 4), le(data.length, 4), le(name.length, 2), le(0, 2),
        le(0, 2), le(0, 2), le(0, 2), le(0, 4), le(offset, 4))), name);
      offset += local.length + name.length + data.length;
    });
    var size = 0;
    central.forEach(function (c) { size += c.length; });
    var end = Uint8Array.from([].concat(le(0x06054b50, 4), le(0, 2), le(0, 2), le(entries.length, 2),
      le(entries.length, 2), le(size, 4), le(offset, 4), le(0, 2)));
    var all = parts.concat(central, [end]), total = 0;
    all.forEach(function (p) { total += p.length; });
    var out = new Uint8Array(total), at = 0;
    all.forEach(function (p) { out.set(p, at); at += p.length; });
    return out;
  }

  var api = { EditError: EditError, ownTexture: ownTexture, copyNode: copyNode, biggerMgBullets: biggerMgBullets,
              weaponLook: weaponLook, flyoutModels: flyoutModels, worldFromFiles: worldFromFiles,
              worldToFiles: worldToFiles, makeZip: makeZip, locate: locate, reportText: reportText, changeText: changeText,
              resolveNode: resolveNode, recognize: recognize, worldLine: worldLine, WORLDS: WORLDS, FILES: FILES };
  if (typeof module !== 'undefined' && module.exports) { module.exports = api; return; }
  root.GamezEdit = api;
  if (typeof document === 'undefined') return;

  // ---- the page ----

  function el(tag, cls, text) {
    var e = document.createElement(tag);
    if (cls) e.className = cls;
    if (text !== undefined) e.textContent = text;
    return e;
  }

  var OPS = [
    ['look', 'Give a weapon its own look', 'Pick a weapon. Its flying model is copied under a new name and given a texture of its own, so only this weapon changes. Start here.'],
    ['texture', 'Give a model its own texture', 'For when you know the node. A new texture, a copy of its material and a copy of its model: the node you pick, and nothing else, uses them.'],
    ['copy', 'Copy a weapon model under a new name', 'A node and everything under it, copied under a name you choose (railgun.flt from hvy_gauss.flt), so weapons.json can name it.'],
    ['bullets', 'Bigger machine-gun bullets', 'The machine gun\'s bullet is one point of light and can\'t be made bigger. This swaps it for a thin streak like the autocannon\'s.']
  ];

  var SELF = document.currentScript ? document.currentScript.src : '';
  var WASM = SELF.replace(/[^\/]*$/, '') + 'mech3ax-gamez.wasm';
  var zbdTool = null;  // a promise of the gamez.zbd reader and writer, fetched the first time it is needed

  function zbd() {
    if (!zbdTool) {
      zbdTool = (typeof GamezZbd === 'undefined' ? Promise.reject(new Error('gamez-zbd.js isn\'t loaded')) :
        fetch(WASM).then(function (r) {
          if (!r.ok) throw new Error('mech3ax-gamez.wasm wasn\'t found');
          return r.arrayBuffer();
        }).then(function (b) { return GamezZbd.load(b); }));
      zbdTool.catch(function () { zbdTool = null; });
    }
    return zbdTool;
  }

  function download(name, bytes, type) {
    var url = URL.createObjectURL(new Blob([bytes], { type: type }));
    var a = el('a');
    a.href = url; a.download = name;
    document.body.appendChild(a);
    a.click();
    a.remove();
    setTimeout(function () { URL.revokeObjectURL(url); }, 10000);
  }

  function start(box) {
    var entries = [], files = {}, world = null, known = null, weapons = null, changes = [], busy = 0, said = '', lastOp = 'look', fromZbd = false;
    box.classList.add('wcheck');
    box.textContent = '';
    var input = el('input');
    input.type = 'file'; input.multiple = true; input.accept = '.zbd,.zip,.json'; input.id = 'ge-files'; input.className = 'wc-input';
    var drop = el('label', 'wc-drop');
    drop.htmlFor = input.id;
    drop.appendChild(el('span', 'wc-name display', 'A world\'s files'));
    drop.appendChild(el('span', 'wc-what', 'The world\'s gamez.zbd from the game\'s folder (or, if you use unzbd, its zip or five .json files), and weapons.json for the weapon edit'));
    var status = el('span', 'wc-status', 'Drop them here, or click to choose');
    drop.appendChild(status);
    var card = el('div', 'wc-slot');
    card.appendChild(input);
    card.appendChild(drop);
    var chips = el('p', 'gc-chips');
    card.appendChild(chips);
    box.appendChild(card);
    var work = el('div', 'ge-work');
    box.appendChild(work);
    box.appendChild(el('p', 'wc-private', 'Your files stay in your browser: nothing is uploaded or kept.'));

    input.addEventListener('change', function () { take(Array.prototype.slice.call(input.files)); input.value = ''; });
    ['dragenter', 'dragover'].forEach(function (t) { box.addEventListener(t, function (e) { e.preventDefault(); card.classList.add('wc-over'); }); });
    ['dragleave', 'drop'].forEach(function (t) { box.addEventListener(t, function () { card.classList.remove('wc-over'); }); });
    box.addEventListener('drop', function (e) { e.preventDefault(); take(Array.prototype.slice.call(e.dataTransfer.files)); });

    function take(list) {
      list = list.filter(function (f) { return /\.(zbd|zip|json)$/i.test(f.name); });
      if (!list.length) return;
      busy++;
      said = '';
      render();
      Promise.all(list.map(function (f) {
        return f.arrayBuffer().then(function (buf) {
          var bytes = new Uint8Array(buf);
          if (/\.zbd$/i.test(f.name)) {
            return zbd().then(function (z) {
              var unpacked = z.unpack(bytes);
              fromZbd = true;
              return FILES.map(function (n) { return [f.name + '/' + n, unpacked[n]]; });
            }).then(null, function (e) { said = f.name + ': ' + (e.message || e); return []; });
          }
          if (/\.zip$/i.test(f.name)) {
            return Check.readZip(bytes, f.name + '/').then(function (r) { if (r.why) said = f.name + ': ' + r.why; return r.entries; });
          }
          return [[f.name, new TextDecoder('utf-8').decode(bytes)]];
        });
      })).then(function (lists) {
        lists.forEach(function (l) { entries = entries.concat(l); });
        busy--;
        reset();
      }, function () { busy--; said = 'Couldn\'t read those files'; render(); });
    }

    function startOver() {  // the page as it was when opened: no files, no edits
      entries = []; said = ''; lastOp = 'look';
      reset();
    }

    function reset() {  // parse the files again: the world as given, no edits
      files = Check.classify(entries);
      world = null; known = null; weapons = null; changes = [];
      if (!entries.length) fromZbd = false;
      var have = FILES.every(function (f) { return f in files; });
      if (have) {
        try { world = worldFromFiles(files); known = recognize(world); } catch (e) {
          said = 'These aren\'t valid JSON: ' + (e.message || e) + ' Use the check above to find where.';
        }
      }
      if ('weapons.json' in files) {
        try { weapons = JSON.parse(files['weapons.json']); } catch (e) { said = 'weapons.json isn\'t valid JSON: use the check above to find where.'; }
      }
      render();
    }

    var ctl = null;
    function render() {
      chips.textContent = '';
      FILES.concat(['weapons.json']).forEach(function (k) { chips.appendChild(el('span', k in files ? 'gc-chip gc-on' : 'gc-chip', k)); });
      card.classList.toggle('wc-has', Object.keys(files).length > 0);
      work.textContent = '';
      status.textContent = said || (world ? 'Add more, or Start over' : 'Drop them here, or click to choose');
      if (busy) { work.appendChild(el('p', 'wc-hint', 'Reading…')); return; }
      if (!world) {
        work.appendChild(el('p', 'wc-hint', FILES.every(function (f) { return f in files; }) ? '' :
          'Give it the five files of one world (metadata, textures, materials, models and nodes) to choose an edit.'));
        return;
      }
      work.appendChild(el('p', 'wc-p ge-world', worldLine(known)));
      var form = el('div', 'ge-form');
      work.appendChild(form);
      buildForm(form);
      var out = el('div', 'ge-out');
      work.appendChild(out);
      ctl.out = out;
      showResult(out);
    }

    function field(form, label, id, value, hint, listId) {
      var row = el('label', 'ge-row');
      row.appendChild(el('span', 'ge-label', label));
      var inp = el('input', 'wc-paste ge-input');
      inp.type = 'text'; inp.id = id; inp.value = value || '';
      if (listId) inp.setAttribute('list', listId);
      row.appendChild(inp);
      if (hint) row.appendChild(el('span', 'wc-hint', hint));
      form.appendChild(row);
      return inp;
    }

    function weaponChoices() {  // weapons.json's weapons whose flying model is a node of this world
      var fl = weapons ? flyoutModels(weapons) : null;
      if (!fl) return [];
      var names = {};
      world.nodes.forEach(function (n) { names[n.name] = (names[n.name] || 0) + 1; });
      return fl.filter(function (f) { return names[f[1]] === 1; });
    }

    function buildForm(form) {
      var opSel = el('select', 'wc-paste ge-input');
      opSel.id = 'ge-op';
      OPS.forEach(function (o) { var op = el('option', '', o[1]); op.value = o[0]; opSel.appendChild(op); });
      opSel.value = lastOp;
      var wl = el('label', 'ge-row');
      wl.appendChild(el('span', 'ge-label', 'What to do'));
      wl.appendChild(opSel);
      form.appendChild(wl);
      var about = el('p', 'wc-hint');
      form.appendChild(about);
      var fields = el('div', 'ge-fields');
      form.appendChild(fields);
      var go = el('button', 'wc-btn', 'Make this edit');
      go.type = 'button';
      form.appendChild(go);
      var oops = el('div', 'ge-oops');
      form.appendChild(oops);
      ctl = { op: opSel, fields: fields, oops: oops, inputs: {}, out: null };

      var roots = el('datalist');
      roots.id = 'ge-nodes';
      world.nodes.forEach(function (n) { if (/\.flt$/i.test(n.name) && n.parent_indices.length === 0 && clsOf(n) !== 'Empty') { var o = el('option'); o.value = n.name; roots.appendChild(o); } });
      form.appendChild(roots);

      function fill() {
        fields.textContent = '';
        oops.textContent = '';
        var which = opSel.value, inp = ctl.inputs = {};
        about.textContent = OPS.filter(function (o) { return o[0] === which; })[0][2];
        if (which === 'look') {
          var ws = weaponChoices();
          if (!weapons) fields.appendChild(el('p', 'wc-hint', 'This edit needs weapons.json too: drop it with the world files.'));
          else if (!ws.length) fields.appendChild(el('p', 'wc-hint', 'None of the weapons in this weapons.json fly as a model this world has.'));
          var sel = el('select', 'wc-paste ge-input');
          sel.id = 'ge-weapon';
          ws.forEach(function (w) { var o = el('option', '', w[0] + '  (flies as ' + w[1] + ')'); o.value = w[0]; sel.appendChild(o); });
          var wr = el('label', 'ge-row');
          wr.appendChild(el('span', 'ge-label', 'Weapon'));
          wr.appendChild(sel);
          fields.appendChild(wr);
          inp.weapon = sel;
          inp.name = field(fields, 'New model name (optional)', 'ge-newname', '', 'Left empty, it is the weapon\'s name with .flt. This is the name you put in weapons.json.');
          inp.texture = field(fields, 'New texture name (optional)', 'ge-newtex', '', 'Left empty, it is the weapon\'s name with .tif. See "The texture\'s picture" below.');
        } else if (which === 'texture') {
          inp.node = field(fields, 'Node name or number', 'ge-node', '', 'The model node, for example laser_red.flt. If it has no model of its own, the nodes under it that have one are offered.', 'ge-nodes');
          inp.texture = field(fields, 'New texture name', 'ge-newtex', '', 'Letters, digits and _ (up to 19 before the dot); .tif is added if you leave the dot out.');
        } else if (which === 'copy') {
          inp.node = field(fields, 'Node name or number', 'ge-node', '', 'The node to copy, for example hvy_gauss.flt.', 'ge-nodes');
          inp.name = field(fields, 'Name for the copy', 'ge-newname', '', 'Up to ' + TABLE.node_name + ' letters; weapons.json names it.');
        }
      }
      opSel.addEventListener('change', function () { lastOp = opSel.value; fill(); });
      fill();
      go.addEventListener('click', function () { attempt(null); });
    }

    function value(inp) { return inp.value.trim(); }
    function nodeSpec(v) { return /^[0-9]+$/.test(v) ? parseInt(v, 10) : v; }

    function attempt(only) {
      var which = ctl.op.value, inp = ctl.inputs, report;
      ctl.oops.textContent = '';
      try {
        if (which === 'look') {
          if (!inp.weapon.value) throw new EditError('Pick a weapon.');
          report = weaponLook(world, weapons, inp.weapon.value, value(inp.name) || null, value(inp.texture) || null, only);
        } else if (which === 'texture') {
          if (!value(inp.node)) throw new EditError('Give the node\'s name or number.');
          report = ownTexture(world, nodeSpec(value(inp.node)), value(inp.texture), only);
        } else if (which === 'copy') {
          if (!value(inp.node)) throw new EditError('Give the node\'s name or number.');
          report = copyNode(world, nodeSpec(value(inp.node)), value(inp.name));
        } else report = biggerMgBullets(world);
      } catch (e) {
        if (!(e instanceof EditError)) throw e;
        ctl.oops.appendChild(el('p', 'wc-p ge-refused', e.what + ' Nothing was changed.'));
        if (e.choices) {
          var boxes = el('div', 'ge-choices');
          e.choices.forEach(function (c) {
            var l = el('label', 'ge-choice');
            var cb = el('input'); cb.type = 'checkbox'; cb.value = c[0]; cb.checked = true;
            l.appendChild(cb);
            l.appendChild(el('span', '', ' ' + c[1] + ' (node ' + c[0] + ', model ' + c[2] + ')'));
            boxes.appendChild(l);
          });
          ctl.oops.appendChild(boxes);
          var use = el('button', 'wc-btn', 'Use the ticked ones');
          use.type = 'button';
          use.addEventListener('click', function () {
            var picked = Array.prototype.filter.call(boxes.querySelectorAll('input'), function (c) { return c.checked; }).map(function (c) { return parseInt(c.value, 10); });
            attempt(picked);
          });
          ctl.oops.appendChild(use);
        }
        return;
      }
      changes = changes.concat(report.changes);
      render();
    }

    function showResult(out) {
      if (!changes.length) return;
      var texts = worldToFiles(world), all = { changes: changes, notes: [], world: worldLine(known) };
      locate(all, texts);
      out.appendChild(el('h3', 'display', 'What was changed, where and why'));
      out.appendChild(el('p', 'wc-p ge-world', all.world));
      var order = [];
      changes.forEach(function (c) { if (order.indexOf(c.file) < 0) order.push(c.file); });
      order.forEach(function (f) {
        var g = el('div', 'wc-group');
        g.appendChild(el('h3', '', f === 'weapons.json' ? 'weapons.json (you make this edit)' : f));
        changes.forEach(function (c) {
          if (c.file !== f) return;
          var p = el('div', 'wc-p ge-change');
          p.appendChild(el('strong', '', c.what));
          p.appendChild(el('div', 'wc-where', 'Where: ' + c.file + (c.index !== null ? ', entry ' + c.index : '') + (c.line ? ' (starts on line ' + c.line + ')' : '') +
            (c.field ? '. Field ' + c.field + (c.old !== null ? ', was ' + c.old : '') + (c['new'] !== null ? ', now ' + c['new'] : '') : '')));
          if (c.search) {
            var s = el('div', 'wc-where');
            s.appendChild(document.createTextNode('Search for: '));
            s.appendChild(el('code', '', c.search));
            if (c.of) s.appendChild(document.createTextNode(c.hit ? ' (match ' + c.hit + ' of ' + c.of + ')' : ' (' + c.of + ' matches in the file)'));
            p.appendChild(s);
          }
          p.appendChild(el('div', '', 'Why: ' + c.why));
          g.appendChild(p);
        });
        out.appendChild(g);
      });
      var checked = el('p', 'wc-hint', 'Checking the result with the world check above…');
      out.appendChild(checked);
      var merged = {};
      Object.keys(files).forEach(function (k) { merged[k] = files[k]; });
      Object.keys(texts).forEach(function (k) { merged[k] = texts[k]; });
      Check.runCheck(merged).then(function (r) {
        var errs = r.problems.filter(function (p) { return p.severity === 'error'; });
        checked.textContent = errs.length ? 'The world check found ' + errs.length + ' problem' + (errs.length === 1 ? '' : 's') + ' in the result: ' +
          errs.slice(0, 3).map(function (p) { return p.text; }).join(' ') : 'The world check found nothing wrong with the result.';
      }, function () { checked.textContent = 'The result wasn\'t checked (the check failed to run).'; });
      var note = el('p', 'wc-hint', '');
      function button(label, run) {
        var b = el('button', 'wc-btn', label);
        b.type = 'button';
        b.addEventListener('click', function () {
          note.textContent = '';
          try { run(); } catch (e) { note.textContent = 'That didn\'t work: ' + (e.message || e); }
        });
        return b;
      }
      var dlZbd = button('Download the edited gamez.zbd', function () {
        note.textContent = 'Writing gamez.zbd…';
        zbd().then(function (z) {
          download((known || '') + 'gamez.zbd', z.pack(texts), 'application/octet-stream');
          note.textContent = known ? 'Saved as ' + known + 'gamez.zbd, so you can see which world it is: rename it to gamez.zbd and put it in the ' +
            known + ' folder in the game (keep the original, renamed, to go back).' :
            'Put it in the world\'s folder in the game (keep the original, renamed, to go back).';
        }).then(null, function (e) { note.textContent = 'Couldn\'t write gamez.zbd: ' + (e.message || e); });
      });
      var dlTxt = button('Download what-was-changed.txt', function () {
        download('what-was-changed.txt', reportText(all), 'text/plain');
      });
      var dl = button('Download the edited JSON files (zip for rezbd)', function () {
        download((known || '') + 'gamez-edited.zip', makeZip(FILES.map(function (f) { return [f, texts[f]]; }).concat([['what-was-changed.txt', reportText(all)]])), 'application/zip');
      });
      var again = el('button', 'wc-btn', 'Start over');
      again.type = 'button';
      again.addEventListener('click', startOver);
      var bar = el('div', 'wc-bar');
      bar.appendChild(dlZbd);
      bar.appendChild(dlTxt);
      bar.appendChild(dl);
      bar.appendChild(again);
      out.appendChild(bar);
      out.appendChild(note);
      out.appendChild(el('p', 'wc-hint', 'Do this once for each world you give the edit to: each world has its own gamez.zbd, and the weapon model\'s name has to exist in every world a mission of yours plays in. The zip of JSON files is for people who use unzbd and rezbd (rezbd mw gamez ' + (known || '') + 'gamez-edited.zip gamez.zbd); it also holds what-was-changed.txt, the list above.'));
    }

    render();
  }

  function boot() {
    var box = document.getElementById('gamez-edit');
    if (box) start(box);
  }
  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', boot);
  else boot();
})(typeof self !== 'undefined' ? self : typeof window !== 'undefined' ? window : globalThis);
