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
  // Ready-made turret settings for the game's own buildings (BT-165), by the start of their node names. The slits are
  // read off the stock model: rbunk is a six-sided bunker, and the three faces textured bunkr02.tif have a slit painted
  // 3.4 m up (the other three, bunkr01.tif, are sloped armor). "yaw" is the way a slit faces (0 is -z, -90 is +x), the
  // gun turns "arc" degrees either side, and it sits "height" up and "out" from the middle (the wall is at 10.75).
  // lastower's arm leans out over -z and ends 56 m up at (0, -8.3): "at" puts the gun there. edit_gamez.py reads this
  // table.
  var TURRETS = /*TURRETS*/{
    "rbunk": {"world": "c1", "what": "c1's bunkers (Op 1, missions 1 and 2): a machine gun at each of the three slits",
              "shape": "slits", "weapon": "MGUN", "fire_rate": 0.1, "fire_limits": [1.0, 3.0],
              "slits": [{"yaw": 180, "arc": 30, "height": 3.4, "out": 11.35},
                        {"yaw": -60, "arc": 30, "height": 3.4, "out": 11.35},
                        {"yaw": 60, "arc": 30, "height": 3.4, "out": 11.35}]},
    "lastower": {"world": "c1", "what": "c1m4's naval laser towers: one laser at the tip of the arm, turning all the way round",
                 "shape": "circle", "at": [0.0, 56.0, -8.3], "weapon": "ERLaser_Large", "fire_rate": 0.125,
                 "fire_limits": [0.125, 3.0], "arm": true}
  }/*END*/;

  // The arms the page can make turn (BT-293), by the start of the building's name: the model's counts, "base" its first
  // polygons that stay (the plinth and the stand; the rest, the head and barrel, share no vertex or normal with them),
  // "box" what the rest reaches, "pivot" the place on the stand they turn about, "tip" the barrel's end, where the
  // turret step puts the gun. The barrel is raised 45 degrees. docs/vehicles.md, A tower's arm; edit_gamez.py reads this.
  var ARMS = /*ARMS*/{
    "lastower": {"polygons": 56, "vertices": 60, "normals": 67, "base": 16, "pivot": [0.0, 44.0, 2.4],
                 "tip": [0.0, 56.0, -8.3], "box": [[-6.763635, 39.99394, -8.510903], [6.763635, 56.002514, 8.961225]]}
  }/*END*/;

  // The textures of the game's vehicles, alike in all six worlds: which each uses, what one is named after when not the
  // vehicle, their sizes (all without transparency), the ones in rmechtex.zbd and not the world's rtexture.zbd; and
  // what the names of all the game's pictures that end in two digits begin with. edit_gamez.py reads this table.
  var PICTURES = /*PICTURES*/{
    "vehicles": {
      "bulldog": [
        "bulldog01", "bulldog02", "bulldog03", "engineparts", "guntur01", "guntur09", "guntur11", "tanktrak",
        "tredtruck07", "tredtruck11"],
      "harasser": [
        "bulldog03", "engineparts", "harasser01", "harasser02", "harasser03", "harasser04", "harasser05",
        "harasser06", "harasser07", "harasser08", "mcat16", "mcat20", "mcat21", "tredtruck07", "tredtruck09",
        "tredtruck11"],
      "striker": [
        "engineparts", "missle_turret01", "missle_turret02", "missle_turret03", "missle_turret05", "missle_turret06",
        "striker01", "striker02", "striker03", "striker04", "striker06", "tredtruck04", "tredtruck09", "tredtruck10",
        "wheel"],
      "apc": [
        "apc01", "engineparts", "mcat20", "missle_turret01", "missle_turret02", "missle_turret04", "striker06",
        "tredtruck04", "tredtruck05", "tredtruck06", "tredtruck09", "tredtruck10", "tredtruck11", "wheel"],
      "ttruck": [
        "engineparts", "tanktrak", "tredtruck02", "tredtruck03", "tredtruck04", "tredtruck05", "tredtruck06",
        "tredtruck07", "tredtruck09", "tredtruck10", "tredtruck11"]},
    "named": {"ttruck": "tredtruck"},
    "sizes": {
      "apc01":[64,64], "bulldog01":[64,64], "bulldog02":[32,32], "bulldog03":[64,128], "engineparts":[64,64],
      "guntur01":[16,32], "guntur09":[64,16], "guntur11":[32,16], "harasser01":[64,64], "harasser02":[64,32],
      "harasser03":[64,64], "harasser04":[128,64], "harasser05":[64,64], "harasser06":[128,32], "harasser07":[32,32],
      "harasser08":[64,64], "mcat16":[64,128], "mcat20":[128,64], "mcat21":[128,128], "missle_turret01":[128,32],
      "missle_turret02":[128,32], "missle_turret03":[64,64], "missle_turret04":[128,128], "missle_turret05":[128,16],
      "missle_turret06":[64,64], "striker01":[256,64], "striker02":[128,64], "striker03":[128,32],
      "striker04":[128,64], "striker06":[64,64], "tanktrak":[64,16], "tredtruck02":[32,8], "tredtruck03":[32,8],
      "tredtruck04":[16,32], "tredtruck05":[64,64], "tredtruck06":[64,32], "tredtruck07":[32,16],
      "tredtruck09":[64,64], "tredtruck10":[64,64], "tredtruck11":[128,64], "wheel":[64,64]},
    "mech": ["mcat16", "mcat20", "mcat21"],
    "taken": [
      "airp", "annihi_d", "annihilator", "ant", "apc", "apt", "aptend", "autocan", "avatar", "avatar_d", "barrcade",
      "basefloor", "bchall", "bdg", "beach", "blackh_d", "blkhwk", "box", "branch", "bsplsh", "build", "bulldog",
      "bunkr", "bunkw", "bushwa_d", "bushwacker", "bwall", "c1conc", "c1dtl", "c1grhs", "c1grrf", "c1hedge", "c1hex",
      "c1hq", "c1opost", "c1river", "c1wrhs", "c2conc", "c2lite", "c2roof", "c3brg", "c3clst", "c3conc", "c3lite",
      "c3port", "c3trim", "c3wat", "c4_underground", "c4carve", "c4comm", "c4conc", "c4dtrim", "c4tank",
      "c5_clnbrdg", "c5strt", "canlwal", "cauldr_d", "cauldron", "cave", "cavflor", "chalet", "champi_d", "champion",
      "clifwall", "clst", "com", "comgrnd", "cpad", "cpit", "cpit_ani_a", "cpit_ani_b", "cpit_ani_c", "cpit_crack",
      "cpit_damage", "cpit_ding", "crate", "crevbrdg", "crevbrdgnw", "ctfount", "ctydok", "daishi", "daishi_d",
      "deck", "dome", "donar", "drop", "drytree", "dust", "edge", "eject", "elemental", "elhwy", "facade", "fact",
      "factdoor", "ffence", "fire_f", "firefl_d", "firefly", "fish_boat", "fishvill", "gate", "gfly", "gmoss",
      "gmud", "green_exp", "groad", "gsurf", "gter", "gull", "guntur", "gwall", "harasser", "hole_16x", "hole_32x",
      "holocycle", "hololaser", "holotwr", "hotel", "hwy", "impact", "iris0", "jeep", "jhroc", "jhwnd", "kickdust",
      "lasertur", "lava", "lavarock", "lighthouse", "lite", "lnflare", "lotek", "m1train", "m1village", "m2brg",
      "m2pier", "m2villbrg", "m3_supply", "m3brg", "m4brdg", "m4facb", "m4fact", "m4plnt", "m4rbrg", "m4ruin",
      "m4sbrg", "m4tmpl", "m5drop", "m5fact", "m5factrobot", "m5iceflow", "m6gate", "m6tank", "m7runway", "m_hq",
      "madcat_cpit", "mcat", "mcat_", "mcat_d", "mech", "mech_damage128x", "mech_damage128x1", "mech_damage16x",
      "mech_damage32x", "mech_damage32x1", "mech_damage64x", "mech_damage64x1", "mf", "mf30", "mfglow", "mflites",
      "mgun_impact", "minepit", "missil", "missle_turret", "mount", "nc3clst", "northlite", "noruff", "noruff_rail",
      "nuke", "opost", "orion", "orion_d", "outpost", "owens", "owens_d", "oxyend", "oxyside", "oxytop", "pave",
      "pbridge", "pine", "plaza", "plaza0", "plaza2", "plsbrn", "poolsc", "powerline", "ppc_turret", "pruins",
      "puma", "puma_d", "radar", "rail", "refwall", "river", "road", "roadfade", "rockcliff", "rockmono", "rocktop",
      "rocktrim", "rokt", "roof", "row", "ruin", "runway", "rvill0", "scrldirt", "sfoam", "shadow_d", "shadowcat",
      "shaft", "shkwave", "sky", "snowfoot", "sparkpuff", "spport", "sqr", "statn", "stnd", "stride_d", "strider",
      "striker", "sttn", "stump_damage", "sunder", "sunder_d", "supern_d", "supernova", "supp", "t1lite", "textbox",
      "textbox_1", "textbox_2", "thedude", "thor", "thor_d", "thrust", "tires", "togglebox_1", "togglebox_2", "top",
      "tpool", "tredtruck", "tri", "trt", "trunk", "tunnel", "tunred", "txdam", "txsurf", "txtrim", "txwall",
      "txwat", "undrwat", "undwat", "urb", "vapor", "vent", "ventfan", "vntop", "volcano", "vult", "vultur_d",
      "vulture_3", "wake", "wal", "wallface", "wallice", "warehse", "watrock", "wave", "wedcor", "wedtow", "wedwal",
      "yucca", "zergc"]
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
    return applyTextures(world, [textureName], picked, materialList.map(function (mi) { return [mi, textureName]; }));
  }

  // New texture entries `names`; materialList: [a material, the name its copy uses]; picked: the nodes whose models are
  // copied onto those materials.
  function applyTextures(world, names, picked, materialList) {
    var nodes = world.nodes, models = world.models, mats = world.materials, textures = world.textures;
    var changes = [], made = [], numbers = {};
    names.forEach(function (textureName) {
      var nt = numbers[textureName] = textures.length;
      textures.push({ name: textureName });
      changes.push(ch('textures.json', 'Added a new texture named ' + textureName,
        'A texture entry is only a name: the game looks the picture up by it. It is new, so nothing that uses another ' +
        'texture changes.', nt, 'name', null, textureName, '"name": "' + textureName + '"'));
      made.push({ kind: 'texture', name: textureName, index: nt });
    });
    var newMat = {}, matKeys = [];
    materialList.forEach(function (pair) {
      var mi = pair[0], textureName = pair[1], nt = numbers[textureName];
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
      // A model no node uses can't be read back from the .zbd: one only these nodes use is changed where it is.
      if (nodes.filter(function (n) { return n.model_index === mo; }).length === who.length) {
        models[mo] = c;
        changes.push(ch('models.json', 'Put model ' + mo + '\'s polygons on the copied material' + (matKeys.length > 1 ? 's' : ''),
          'No other node uses this model, so it needs no copy, and its node keeps its number.', mo, 'material_index', matKeys,
          matKeys.map(function (x) { return newMat[x]; }), '"material_index": ' + newMat[matKeys[0]]));
        return;
      }
      newModel[mo] = models.length;
      models.push(c);
      models[mo].parent_count = Math.max(1, models[mo].parent_count - who.length);
      changes.push(ch('models.json', 'Copied model ' + mo + ' as model ' + newModel[mo] + ', its polygons on the copied material' +
        (matKeys.length > 1 ? 's' : ''),
        'Model ' + mo + ' may be used by other nodes, so it was copied and only the copy points at the new material.',
        newModel[mo], 'material_index', matKeys, matKeys.map(function (x) { return newMat[x]; }),
        '"material_index": ' + newMat[matKeys[0]]));
      made.push({ kind: 'model', index: newModel[mo], from: mo });
    });
    picked.forEach(function (i) {
      var old = nodes[i].model_index;
      if (!(old in newModel)) return;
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

  // ---- a vehicle's own textures (docs/vehicles.md, A new vehicle's own textures) ----

  function fileStem(t) { return stem(t && t.name !== undefined ? String(t.name) : ''); }
  function isWreck(n) { return n.name === 'destroyed' || n.name.lastIndexOf('destroyed_', 0) === 0; }
  function owns(o, k) { return Object.prototype.hasOwnProperty.call(o, k); }
  function cycles(v) { return v.cycle !== null && v.cycle !== undefined && typeof v.cycle === 'object'; }

  function vehiclesIn(world) {  // by number: the models with no parent and a wreck of their own under them
    var out = [];
    world.nodes.forEach(function (n, i) {
      if (has(COPYABLE, clsOf(n)) && !n.parent_indices.length &&
          subtree(world, i).some(function (k) { return isWreck(world.nodes[k]); })) out.push(i);
    });
    return out;
  }

  function texturesOfModels(world) {  // for each model, the materials it uses that have a texture: [material, texture numbers]
    return world.models.map(function (m) {
      var used = [], seen = {};
      (m && m.polygons || []).forEach(function (poly) {
        poly.materials.forEach(function (pm) {
          var mi = pm.material_index, v = world.materials[mi].Textured;
          if (seen[mi] || !v) return;
          seen[mi] = true;
          used.push([mi, cycles(v) ? v.cycle.texture_indices.slice() : [v.texture_index]]);
        });
      });
      return used;
    });
  }

  // The textures the vehicle's model uses, by name: { root, source (the game's vehicle whose textures these are, or
  // null), textures: [{ name, healthy, wreck, others (what else uses it), cycles, tick }] }.
  function vehicleTextures(world, vehicle) {
    var nodes = world.nodes, textures = world.textures;
    var rootIdx = resolveNode(world, vehicle, 'vehicle');
    if (!has(vehiclesIn(world), rootIdx)) {
      throw new EditError(whereIs(world, rootIdx) + ' isn\'t a vehicle: a vehicle\'s model has no parent and has its wreck ' +
        'under it.');
    }
    var ofModel = texturesOfModels(world), found = {}, others = {}, mine = {}, wrecks = {};
    subtree(world, rootIdx).forEach(function (i) {
      mine[i] = true;
      if (isWreck(nodes[i])) subtree(world, i).forEach(function (k) { wrecks[k] = true; });
    });
    nodes.forEach(function (n, i) {
      var m = n.model_index;
      if (clsOf(n) === 'Empty' || !isInt(m) || m < 0 || m >= ofModel.length) return;
      var top = i, seen = {};
      if (!mine[i]) {
        while (nodes[top].parent_indices.length && !seen[top]) { seen[top] = true; top = nodes[top].parent_indices[0]; }
      }
      ofModel[m].forEach(function (u) {
        u[1].forEach(function (t) {
          var name = fileStem(textures[t]);
          if (mine[i]) {
            if (!owns(found, name)) found[name] = { name: name, healthy: false, wreck: false, cycles: false };
            found[name][wrecks[i] ? 'wreck' : 'healthy'] = true;
            found[name].cycles = found[name].cycles || cycles(world.materials[u[0]].Textured);
          } else {
            if (!owns(others, name)) others[name] = {};
            others[name][clsOf(nodes[top]) === 'World' ? 'the map' : nodes[top].name] = true;
          }
        });
      });
    });
    var source = sourceOf(world, rootIdx, found), vehicles = vehiclesIn(world).map(function (i) { return nodes[i].name; });
    return { root: rootIdx, source: source, textures: Object.keys(found).sort().map(function (name) {
      var f = found[name];
      f.others = Object.keys(others[name] || {}).sort();
      // A modder's own that only vehicles share: the copy of a vehicle that has its own already.
      var its = (source && ownNumber(source, name) !== null) ||
        (!owns(PICTURES.sizes, name) && f.others.every(function (o) { return has(vehicles, o); }));
      f.tick = !!(its && f.others.length && !f.cycles);
      return f;
    }) };
  }

  // The game's vehicle whose textures `found` are: all of its own; else (some replaced already) the one its model's top
  // part is named after, which a copy keeps; else the one with the most of its textures here, more than half.
  function sourceOf(world, rootIdx, found) {
    var all = Object.keys(PICTURES.vehicles), share = {}, source = null, best = 0.5;
    var under = world.nodes[rootIdx].child_indices.map(function (c) { return world.nodes[c].name; });
    all.forEach(function (v) {
      var its = PICTURES.vehicles[v];
      share[v] = its.filter(function (t) { return owns(found, t); }).length / its.length;
    });
    var whole = all.filter(function (v) { return share[v] === 1; });
    if (whole.length) return whole[0];
    var named = all.filter(function (v) { return has(under, 'veh_' + (PICTURES.named[v] || v)); });
    if (named.length) return named[0];
    all.forEach(function (v) { if (share[v] > best) { source = v; best = share[v]; } });
    return source;
  }

  function ownNumber(source, name) {  // the number of a texture named after the vehicle (bulldog02: 2), or null
    var s = PICTURES.named[source] || source, d = name.slice(s.length);
    return name.lastIndexOf(s, 0) === 0 && /^[0-9][0-9]$/.test(d) ? parseInt(d, 10) : null;
  }

  // What a vehicle's new textures' names begin with: its name, unless the game has pictures named that way.
  function namesStart(vehicle) { return has(PICTURES.taken, vehicle) ? vehicle + '_n' : vehicle; }

  // A name for each picked texture, [texture, name]: a number that depends on the texture alone, so every world gives
  // the same one.
  function newTextureNames(world, got, picked, start) {
    start = cleanName(start, 'texture');
    if (start.indexOf('.') >= 0) throw new EditError('"' + start + '": leave the "." out; the page adds the numbers and .tif.');
    if (has(PICTURES.taken, start.toLowerCase())) {
      throw new EditError('The game already has pictures named ' + start + ' and a number, and would show those. Let the new names ' +
        'begin with something else, for example ' + start + '_n.');
    }
    if (start.length + 2 > TABLE.texture_name) {
      throw new EditError('"' + start + '" is too long: with its two digits a texture\'s name can have ' + TABLE.texture_name +
        ' letters, so use a shorter beginning.');
    }
    var taken = {}, source = got.source;
    world.textures.forEach(function (t) { taken[fileStem(t).toLowerCase()] = true; });
    var rest = (PICTURES.vehicles[source] || []).filter(function (t) { return ownNumber(source, t) === null; });
    function named(n) { return start + (n < 10 ? '0' : '') + n; }
    return picked.map(function (t) {
      var n = source ? ownNumber(source, t) : null;
      if (n === null) n = has(rest, t) ? 21 + rest.indexOf(t) : 51;
      if (!owns(PICTURES.sizes, t) && /[0-9][0-9]$/.test(t)) n = Number(t.slice(-2));  // a modder's own: its number again
      while (owns(taken, named(n).toLowerCase())) n = n > 50 ? n + 1 : 51;
      if (n > 99) {
        throw new EditError('All the names from ' + start + '51 to ' + start + '99 are used in this world: let the new names begin ' +
          'with something else.');
      }
      taken[named(n).toLowerCase()] = true;
      return [t, named(n)];
    });
  }

  // Give the vehicle its own copies of the materials and models that show the `picked` textures (null: the ones named
  // after it), under new texture names that begin with `start` (null: the vehicle's name). The pictures themselves go in
  // the world's rtexture.zbd by hand: report.pictures says which, pictureSteps how.
  function ownTextures(world, vehicle, picked, start) {
    var nodes = world.nodes, textures = world.textures, got = vehicleTextures(world, vehicle);
    var name = nodes[got.root].name, byName = {};
    got.textures.forEach(function (t) { byName[t.name] = t; });
    if (picked === null || picked === undefined) {
      picked = got.textures.filter(function (t) { return t.tick; }).map(function (t) { return t.name; });
    }
    picked = picked.filter(function (t, k) { return picked.indexOf(t) === k; }).sort();
    if (!picked.length) throw new EditError('Pick at least one of ' + name + '\'s textures.');
    picked.forEach(function (t) {
      if (!owns(byName, t)) throw new EditError(name + ' has no texture named ' + t + '.');
      if (byName[t].cycles) {
        throw new EditError(t + ' is one of several pictures that ' + name + ' shows in turn; giving it one new picture would ' +
          'lose that, so this tool leaves it alone.');
      }
      if (!byName[t].others.length) {
        throw new EditError('Only ' + name + ' uses ' + t + ', so it is ' + name + '\'s own already: change that picture itself.');
      }
    });
    var list = newTextureNames(world, got, picked, start === null || start === undefined ? namesStart(name) : start), names = {};
    list.forEach(function (p) { names[p[0]] = p[1]; });
    if (textures.length + list.length > TABLE.most_textures) {
      throw new EditError('The world has ' + textures.length + ' textures and the game takes at most ' + TABLE.most_textures + '.');
    }
    var materials = [], done = {}, users = [], ofModel = texturesOfModels(world);
    modelBearing(world, got.root).forEach(function (i) {
      var its = ofModel[nodes[i].model_index].filter(function (u) { return owns(names, fileStem(textures[u[1][0]])); });
      if (its.length) users.push(i);
      its.forEach(function (u) {
        if (done[u[0]]) return;
        done[u[0]] = true;
        materials.push([u[0], names[fileStem(textures[u[1][0]])] + '.tif']);
      });
    });
    var report = applyTextures(world, list.map(function (p) { return p[1] + '.tif'; }), users, materials);
    report.pictures = list.map(function (p) {
      var known = owns(PICTURES.sizes, p[0]);
      return { old: p[0], 'new': p[1], size: known ? PICTURES.sizes[p[0]] : null,
               from: !known ? null : has(PICTURES.mech, p[0]) ? 'rmechtex.zbd' : 'rtexture.zbd' };
    });
    report.vehicle = name;
    return report;
  }

  // The pictures' entries for manifest.json, as unzbd writes them, each with the comma after it.
  function manifestRows(pictures) {
    return pictures.filter(function (p) { return p.size; }).map(function (p) {
      return JSON.stringify({ name: p['new'], alpha: 'None', width: p.size[0], height: p.size[1], stretch: 'None', image_loaded: false,
                              alpha_loaded: false, palette_loaded: false, palette: 'None' }, null, 2)
        .split('\n').map(function (x) { return '    ' + x; }).join('\n') + ',\n';
    }).join('');
  }

  // How the pictures get into the world's rtexture.zbd with unzbd and rezbd, a list of steps in plain words.
  function pictureSteps(pictures, known) {
    var folder = known ? 'zbd\\' + known + ' folder' : 'folder of the world this gamez.zbd is from (zbd\\c1, for example)';
    function from(f) {
      return pictures.filter(function (p) { return p.from === f; }).map(function (p) { return p.old + '.png as ' + p['new'] + '.png'; }).join(', ');
    }
    var own = from('rtexture.zbd'), mech = from('rmechtex.zbd'), odd = pictures.filter(function (p) { return !p.size; });
    var out = ['Put unzbd and rezbd in an empty folder, with a copy of rtexture.zbd from the game\'s ' + folder +
      (mech ? ', and rmechtex.zbd from the zbd folder' : '') + '. Every world has an rtexture.zbd of its own, so take that world\'s. ' +
      'If you have changed yours before, start from your changed one, or those changes are lost.',
      'Open a command prompt in that folder and run: unzbd mw textures rtexture.zbd rtexture.zip' +
      (mech ? ' and then: unzbd mw textures rmechtex.zbd rmechtex.zip. Unzip each into a folder of its own name.' :
        '. Unzip it into a folder named rtexture.')];
    if (own) out.push('In the rtexture folder, copy these pictures under the new names (keep the old ones): ' + own + '.');
    if (mech) out.push('Copy these pictures from the rmechtex folder into the rtexture folder, under the new names: ' + mech + '.');
    odd.forEach(function (p) {
      out.push(p.old + ' isn\'t one of the game\'s own vehicle pictures, so this page doesn\'t know its size. Find ' +
        p.old + '.png where you put it before (the rtexture folder has it, if you followed these steps) and copy it into the ' +
        'rtexture folder as ' + p['new'] + '.png. In the manifest.json beside it search for "name": "' + p.old + '", copy ' +
        'that whole entry, from its { to its } and the comma, and change the name in the copy to ' + p['new'] + '.');
    });
    out.push('Paint the new pictures. Save them as PNG with no transparency (24-bit); rezbd refuses one with transparency. ' +
      'Another size works too: each side 8, 16, 32, 64, 128 or 256, and the long side at most 8 times the short one.');
    if (odd.length < pictures.length) {
      out.push('Open manifest.json in the rtexture folder. Its second line is "texture_infos": [ and the entries below go ' +
        'right under that line, before everything else. A name can be in this file only once: if one of yours is there already ' +
        'from an earlier time, leave it out.');
    }
    out.push('If you changed a picture\'s size, change width and height in its entry too. rezbd doesn\'t compare them, and a ' +
      'wrong one spoils the whole file without a word.');
    out.push('Zip what is in the rtexture folder: select all the files in it, not the folder itself. Call the zip new.zip, put ' +
      'it beside rezbd and run: rezbd mw textures new.zip new.zbd');
    out.push('Check it: run unzbd mw textures new.zbd check.zip. An error means that a width or height doesn\'t match its ' +
      'picture. (Width and height the wrong way round give no error, but a scrambled picture.)');
    out.push('Rename new.zbd to rtexture.zbd and put it in the game\'s ' + folder + ' (keep the original, renamed, to go back).');
    out.push('Is the vehicle in other worlds too? Do these steps for each of them, with that world\'s own rtexture.zbd. The painted ' +
      'pictures and the entries are the same in every world, so use them again.');
    return out;
  }

  var SKIN_NOTES = ['A small red and green checkered square on the vehicle means the game didn\'t find the picture: this world\'s ' +
    'rtexture.zbd doesn\'t have it yet, its name is spelled another way, or the game is using one of the other two files below. ' +
    'Nothing crashes, so you can put the edited gamez.zbd and the new rtexture.zbd in the game in any order.',
    'The game picks the file by TEXTURES in its graphics and audio options: rtexture.zbd at 8 MB, rtexture3.zbd at 4 MB and ' +
    'rtexture2.zbd at 2 MB, all three in the world\'s folder. If someone will play your mod at 4 MB or 2 MB, add the pictures to that ' +
    'file too, in the same way: the same pictures and entries work in all three. With Software Render as the video device ' +
    'the game uses the files without the r (texture.zbd and so on). Their pictures are of another kind, and these steps don\'t cover them.',
    'The gamez.zbd is each world\'s own as well: do this edit again on each world the vehicle is in, with the same textures ' +
    'ticked, and it gives the same names.'];

  function picturesText(pictures, known) {  // pictures.txt: the steps, the entries to paste and what a missing picture looks like
    var parts = ['The pictures for the new textures', ''], rows = manifestRows(pictures);
    pictureSteps(pictures, known).forEach(function (s, k) { parts.push((k + 1) + '. ' + s); });
    if (rows) parts.push('', 'The entries for manifest.json:', '', rows.replace(/\n+$/, ''));
    return parts.concat([''], SKIN_NOTES).join('\n') + '\n';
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

  // ---- operation 5: make a building a turret (edit_gamez.py's make_turrets) ----

  var DIAG = 0.7071067811865476, MUZZLE = 0.3;
  // The game's markers by the node's box (edit_gamez.py says which): 0.65 of its height, 8 and 4 without one.
  var MARKER = 0.65, BOX_WIDTH = 8, NO_BOX_TALL = 8, AT_LIFT = 0.5;
  function mm(v) { return Math.floor(v * 1000 + 0.5) / 1000 + 0; }  // to the millimeter, as edit_gamez.py
  function plain(v) { return v; }
  function num(v) { return v === 0 ? '0' : String(v); }

  function turretTargets(world, spec) {
    var nodes = world.nodes;
    if (isInt(spec)) return [resolveNode(world, spec, 'building')];
    if (typeof spec !== 'string' || !spec.trim()) {
      throw new EditError('Give the building\'s node name (rbunk01), its number, or the start of its name (rbunk).');
    }
    if (nodes.some(function (n) { return n.name === spec && clsOf(n) !== 'Empty'; })) return [resolveNode(world, spec, 'building')];
    var pat = new RegExp('^' + spec.replace(/[.*+?^${}()|[\]\\]/g, '\\$&') + '[0-9]+$');
    var found = [];
    nodes.forEach(function (n, i) { if (clsOf(n) !== 'Empty' && typeof n.name === 'string' && pat.test(n.name)) found.push(i); });
    if (!found.length) throw new EditError('This world has no node named "' + spec + '", and none named "' + spec + '" and a number.');
    return found;
  }

  function firstNamed(world, rootIdx, name) {  // the game's first-to-last search (0x4eb0d0)
    var nodes = world.nodes;
    if (nodes[rootIdx].name === name) return rootIdx;
    var kids = nodes[rootIdx].child_indices;
    for (var k = 0; k < kids.length; k++) {
      if (kids[k] >= 0 && kids[k] < nodes.length) {
        var hit = firstNamed(world, kids[k], name);
        if (hit !== null) return hit;
      }
    }
    return null;
  }

  function translateOf(n) {
    var d = n.data !== null && typeof n.data === 'object' ? n.data.Object3d : null;
    var t = d && typeof d === 'object' ? d.transform : null;
    if (t !== null && typeof t === 'object' && t.RotateTranslateScale) {
      var v = t.RotateTranslateScale.translate;
      return [v.x, v.y, v.z];
    }
    return [0, 0, 0];
  }

  function wallAt(world, healthy, height) {
    var nodes = world.nodes, models = world.models, pts = [];
    function walk(i, off) {
      var n = nodes[i], t = translateOf(n);
      var o = [off[0] + t[0], off[1] + t[1], off[2] + t[2]];
      var m = n.model_index;
      if (isInt(m) && m >= 0 && m < models.length) {
        models[m].vertices.forEach(function (v) {
          var y = v.y + o[1];
          if (height - 1.0 <= y && y <= height + 1.0) pts.push([v.x + o[0], v.z + o[2]]);
        });
      }
      n.child_indices.forEach(function (c) { if (c >= 0 && c < nodes.length) walk(c, o); });
    }
    walk(healthy, [0, 0, 0]);
    if (!pts.length) return null;
    var dirs = [[1, 0], [-1, 0], [0, 1], [0, -1], [DIAG, DIAG], [DIAG, -DIAG], [-DIAG, DIAG], [-DIAG, -DIAG]];
    var reach = dirs.map(function (d) {
      var best = -Infinity;
      pts.forEach(function (p) { var r = p[0] * d[0] + p[1] * d[1]; if (r > best) best = r; });
      return best;
    });
    return [Math.min.apply(null, reach), Math.max.apply(null, reach)];
  }

  function turretNode(world, name, parent, zone, at, children, tall) {
    var t = world.nodes[parent];
    function zero() { return { a: { x: 0, y: 0, z: 0 }, b: { x: 0, y: 0, z: 0 } }; }
    var n = { name: name,
      flags: { active: true, altitude_surface: true, intersect_surface: true, intersect_bbox: false, proximity: false,
               landmark: false, bbox_node: false, bbox_model: false, bbox_child: false, terrain: false,
               can_modify: false, clip_to: false, tree_valid: true, override: false, id_zone_check: true,
               unk25: true, unk28: false },
      update_flags: 1, zone_id: zone, model_index: -1, area_partition: null, virtual_partition: null,
      parent_indices: [parent], child_indices: (children || []).slice(), active_bbox: 'Node',
      node_bbox: zero(), model_bbox: zero(), child_bbox: zero(),
      field192: 0, field196: 160, field200: 0, field204: 0 };
    if (tall !== null && tall !== undefined) {  // bbox_model too, or the game's box update takes the box off again
      n.flags.bbox_node = n.flags.bbox_model = true;
      ['node_bbox', 'model_bbox'].forEach(function (k) {
        n[k].a.x = -BOX_WIDTH / 2; n[k].b.x = BOX_WIDTH / 2; n[k].b.y = tall;
      });
    }
    if (at === null || at === undefined) {
      n.data = { Object3d: { opacity: null, color: null, unk: 0, transform: 'Initial', signs: 128 } };
    } else {
      n.data = { Object3d: { opacity: null, color: null, unk: 0, transform: { RotateTranslateScale: {
        rotate: { x: -0, y: 0, z: 0 }, translate: { x: at[0], y: at[1], z: at[2] },
        scale: { x: 1, y: 1, z: 1 }, original: null } }, signs: 4108 } };
    }
    n.data_ptr = t.data_ptr || 1;
    n.parent_array_ptr = t.parent_array_ptr || 1;
    n.child_array_ptr = n.child_indices.length ? (t.child_array_ptr || 1) : 0;
    n.index = 0;
    return n;
  }

  function slitAt(s) {
    if (s.at !== undefined && s.at !== null) return s.at.slice();
    var r = s.yaw * Math.PI / 180;
    return [mm(-Math.sin(r) * s.out), s.height, mm(-Math.cos(r) * s.out)];
  }

  function defaultShape(world, target) {
    var nodes = world.nodes, t = nodes[target];
    var healthy = t.child_indices.filter(function (c) { return c >= 0 && c < nodes.length && nodes[c].name === 'healthy'; });
    var box = t.node_bbox || {};
    var top = box.b !== null && typeof box.b === 'object' ? box.b.y : null;
    if (!healthy.length || typeof top !== 'number') return 'circle';
    var w = wallAt(world, healthy[0], top);
    return w === null || w[1] - w[0] + 0.5 <= 1.0 ? 'circle' : 'slits';
  }

  function turretPlan(world, target, shape, slits, height, fireHeight, reach, at, marker) {
    var nodes = world.nodes, t = nodes[target], tn = t.name;
    if (clsOf(t) !== 'Object3d') {
      throw new EditError(whereIs(world, target) + ' is a ' + clsOf(t) + ' node; only a building\'s own node (an Object3d, ' +
        'like rbunk01) can be made a turret.');
    }
    var healthy = t.child_indices.filter(function (c) { return c >= 0 && c < nodes.length && nodes[c].name === 'healthy'; });
    if (!healthy.length) {
      throw new EditError(tn + ' has no part named "healthy" right under it. The game shuts the gun down when that ' +
        'part is gone, so without it the gun would never stop. Pick the building\'s own node ' +
        '(the one with healthy, destroyed or dbase under it).');
    }
    if (firstNamed(world, target, 'healthy') !== healthy[0]) {
      throw new EditError('Another part named "healthy" is found under ' + tn + ' before its own, so the game would watch the ' +
        'wrong one. This building can\'t be made a turret by the page.');
    }
    if (nodes.filter(function (n) { return n.name === tn && clsOf(n) !== 'Empty'; }).length > 1) {
      throw new EditError('More than one node is named "' + tn + '", and the game finds the building by its name to know ' +
        'when it is destroyed. This one can\'t be made a turret by the page.');
    }
    var box = t.node_bbox || {};
    var top = box.b !== null && typeof box.b === 'object' ? box.b.y : null;
    if (typeof top !== 'number') top = 0;
    var plan = [], h, fy, r;
    if (shape === 'circle') {
      if (at !== null && at !== undefined) {
        h = at[1];
        fy = fireHeight === null || fireHeight === undefined ? h : fireHeight;
        r = reach === null || reach === undefined ? MUZZLE : reach;
        plan.push({ at: [at[0], at[1], at[2]], fire: [0, fy - h, -r], yaw: null, tall: mm(AT_LIFT / MARKER) });
      } else {
        h = height === null || height === undefined ? top : height;
        fy = fireHeight === null || fireHeight === undefined ? h : fireHeight;
        r = reach;
        if (r === null || r === undefined) {
          var w = wallAt(world, healthy[0], fy);
          r = (w ? w[1] : 0) + 0.5;
        }
        plan.push({ at: [0, h, 0], fire: [0, fy - h, -r], yaw: null, tall: null });  // (the roof would hide a lower one)
      }
    } else if (shape === 'slits') {
      if (!slits || !slits.length) throw new EditError('Give at least one slit: which way it faces and where it is.');
      slits.forEach(function (s) {
        var arc = s.arc === undefined ? 30 : s.arc;
        plan.push({ at: slitAt(s), fire: [0, 0, -MUZZLE], yaw: [s.yaw - arc, s.yaw + arc], tall: 0 });
      });
    } else throw new EditError('Pick a full circle or one gun per slit.');
    if (plan.length > 9) {
      throw new EditError(plan.length + ' guns on one building: the page makes 9 at most (and each one slows every turret ' +
        'in the mission a little, since they take turns to aim).');
    }
    if (marker !== null && marker !== undefined) {
      plan.forEach(function (g) {
        if (!(marker >= g.at[1] - 0.001)) {
          throw new EditError('The target marker can\'t go below its gun: ' + num(marker) + ' m up was asked for, and the ' +
            'gun on ' + tn + ' is ' + num(g.at[1]) + ' m up.');
        }
        g.tall = Math.max(mm((marker - g.at[1]) / MARKER), 0);
      });
    }
    plan.forEach(function (g, k) {
      g.name = tn + '_t' + (k + 1);
      if (g.name.length > TABLE.node_name) {
        throw new EditError('"' + g.name + '" is ' + g.name.length + ' letters, and the file keeps ' + TABLE.node_name + ': ' +
          tn + '\'s name is too long for its guns\' names.');
      }
      var clash = [];
      nodes.forEach(function (n, i) {
        if (clsOf(n) !== 'Empty' && typeof n.name === 'string' && n.name.indexOf(g.name) === 0) clash.push(i);
      });
      if (clash.length) {
        throw new EditError(whereIs(world, clash[0]) + ' already has a name starting "' + g.name + '": ' + tn + ' already has ' +
          'guns from this page. Start again from the stock gamez.zbd (or the one before you added them).' +
          (armFor(world, target) ? ' To make its arm turn, pick "Make a laser tower\'s arm turn" instead.' : ''));
      }
    });
    return plan;
  }

  // ---- a tower's arm turning with its gun (edit_gamez.py's turn_arms) ----

  function armFor(world, target) {
    var name = world.nodes[target].name, keys = Object.keys(ARMS);
    for (var k = 0; k < keys.length; k++) if (new RegExp('^' + keys[k] + '[0-9]+$').test(name)) return ARMS[keys[k]];
    return null;
  }

  function near(a, b) { return Math.abs(a - b) < 0.001; }
  function isVec(v, want) { return near(v[0], want[0]) && near(v[1], want[1]) && near(v[2], want[2]); }

  // A node's place, or null when it is also turned, scaled or has a matrix of its own.
  function placeOf(n) {
    var d = n.data !== null && typeof n.data === 'object' ? n.data.Object3d : null;
    if (!d || typeof d !== 'object') return null;
    if (d.transform === 'Initial') return [0, 0, 0];
    var t = d.transform && d.transform.RotateTranslateScale;
    if (!t || t.original || !isVec([t.rotate.x, t.rotate.y, t.rotate.z], [0, 0, 0]) ||
        !isVec([t.scale.x, t.scale.y, t.scale.z], [1, 1, 1])) return null;
    return [t.translate.x, t.translate.y, t.translate.z];
  }

  function used(polys, key) {
    var on = {};
    polys.forEach(function (q) { (q[key] || []).forEach(function (v) { on[v] = 1; }); });
    return Object.keys(on).map(Number).sort(function (a, b) { return a - b; });
  }

  function boxOf(vs) {
    var b = { a: {}, b: {} };
    ['x', 'y', 'z'].forEach(function (k) {
      b.a[k] = vs.reduce(function (m, v) { return v[k] < m ? v[k] : m; }, vs[0][k]);
      b.b[k] = vs.reduce(function (m, v) { return v[k] > m ? v[k] : m; }, vs[0][k]);
    });
    return b;
  }

  // The tower's healthy node and its model, with every refusal that isn't about a gun.
  function armModel(world, target) {
    var nodes = world.nodes, t = nodes[target], tn = t.name, arm = armFor(world, target);
    if (!arm) {
      throw new EditError('The page can only turn the arm of the naval laser towers (lastower01 and lastower02 in c1), and ' +
        tn + ' isn\'t one. Its gun works all the same: it aims without anything moving.');
    }
    var h = t.child_indices.filter(function (c) { return c >= 0 && c < nodes.length && nodes[c].name === 'healthy'; })[0];
    if (h === undefined) throw new EditError(tn + ' has no part named "healthy" right under it, so the page can\'t find its arm.');
    if (nodes[h].child_indices.length) {
      if (nodes[h].child_indices.some(function (c) { return c >= 0 && c < nodes.length && nodes[c].name === tn + '_t1'; })) {
        throw new EditError(tn + '\'s arm already turns with its gun.');
      }
      throw new EditError(tn + '\'s healthy part has other parts under it, unlike the game\'s, so the page leaves it alone.');
    }
    var place = placeOf(nodes[h]), m = world.models[nodes[h].model_index], ok = !!m && place !== null && isVec(place, [0, 0, 0]);
    ok = ok && m.polygons.length === arm.polygons && m.vertices.length === arm.vertices && m.normals.length === arm.normals &&
      !m.morphs.length && !m.lights.length;
    if (ok) {
      var top = m.polygons.slice(arm.base), base = m.polygons.slice(0, arm.base);
      ['vertex_indices', 'normal_indices'].forEach(function (k) {
        var low = used(base, k);
        if (used(top, k).some(function (v) { return low.indexOf(v) >= 0; })) ok = false;
      });
      var b = boxOf(used(top, 'vertex_indices').map(function (v) { return m.vertices[v]; }));
      ok = ok && isVec([b.a.x, b.a.y, b.a.z], arm.box[0]) && isVec([b.b.x, b.b.y, b.b.z], arm.box[1]);
    }
    if (!ok) {
      throw new EditError(tn + '\'s model isn\'t the game\'s own shape, so the page can\'t tell which part of it is the arm.');
    }
    return { arm: arm, healthy: h, model: nodes[h].model_index };
  }

  // The gun the turret step put on the tower, checked to be where it put it: its nodes, and the height of a marker
  // the modder chose (null: the page's own, or an older version's).
  function armGun(world, target, arm) {
    var nodes = world.nodes, t = nodes[target], tn = t.name;
    var guns = t.child_indices.filter(function (c) { return c >= 0 && c < nodes.length && nodes[c].name.indexOf(tn + '_t') === 0; });
    if (!guns.length) {
      throw new EditError(tn + ' has no gun from this page yet. Use "Make a building shoot (a turret)": it can turn the arm in the same go.');
    }
    if (guns.length > 1) throw new EditError(tn + ' has ' + guns.length + ' guns, and the arm can only follow one.');
    var moved = ' It was moved or changed after the page made it, and turning the arm would put it back at the arm\'s tip, so ' +
      'nothing was done. To turn the arm, make the turret again from the gamez.zbd you had before it.';
    var chain = [guns[0]], names = ['healthy', 'turret', 'gun'];
    names.forEach(function (nm) {
      var kids = nodes[chain[chain.length - 1]].child_indices;
      if (kids.length !== 1 || !nodes[kids[0]] || nodes[kids[0]].name !== nm) {
        throw new EditError(tn + '\'s gun isn\'t built the way the page builds it (' + nm + ' isn\'t where it should be).' + moved);
      }
      chain.push(kids[0]);
    });
    var fire = nodes[chain[3]].child_indices.slice(), two = fire.length === 2;
    if ((fire.length !== 1 && !two) || fire.some(function (c, k) {
      return !nodes[c] || nodes[c].name !== (two ? 'firepoint' + (k + 1) : 'firepoint') || nodes[c].child_indices.length;
    })) throw new EditError(tn + '\'s gun isn\'t built the way the page builds it (its firepoint isn\'t where it should be).' + moved);
    var at = placeOf(nodes[guns[0]]);
    if (at === null || !isVec(at, arm.tip)) throw new EditError(tn + '\'s gun isn\'t at the tip of the arm, where the page puts it.' + moved);
    if (chain.slice(1).some(function (c) { var q = placeOf(nodes[c]); return q === null || !isVec(q, [0, 0, 0]) || nodes[c].model_index !== -1; })) {
      throw new EditError(tn + '\'s gun has parts that were moved or given a model.' + moved);
    }
    if (nodes[guns[0]].model_index !== -1 || fire.some(function (c, k) {
      var q = placeOf(nodes[c]);
      return q === null || !isVec(q, [two ? k - 0.5 : 0, 0, -MUZZLE]) || nodes[c].model_index !== -1;
    })) throw new EditError(tn + '\'s firepoint isn\'t where the page puts it.' + moved);
    var g = nodes[guns[0]], marker = null;
    if (g.flags.bbox_model) {
      var tall = g.model_bbox.b.y - g.model_bbox.a.y;
      if (!near(tall, mm(AT_LIFT / MARKER))) marker = mm(at[1] + MARKER * tall);
    }
    return { chain: chain, fire: fire, marker: marker };
  }

  function partOf(m, polys, turn) {  // some of a model's polygons as a model of their own; `turn` moves its points
    var c = clone(m), vs = used(polys, 'vertex_indices'), ns = used(polys, 'normal_indices');
    c.polygons = clone(polys);
    c.polygons.forEach(function (q) {
      q.vertex_indices = q.vertex_indices.map(function (v) { return vs.indexOf(v); });
      if (q.normal_indices) q.normal_indices = q.normal_indices.map(function (v) { return ns.indexOf(v); });
    });
    c.vertices = vs.map(function (v) { return turn ? turn(m.vertices[v], true) : clone(m.vertices[v]); });
    c.normals = ns.map(function (v) { return turn ? turn(m.normals[v], false) : clone(m.normals[v]); });
    var b = boxOf(c.vertices), half = {};
    ['x', 'y', 'z'].forEach(function (k) { c.bbox_mid[k] = (b.a[k] + b.b[k]) / 2; half[k] = b.b[k] - c.bbox_mid[k]; });
    c.bbox_diag = Math.sqrt(half.x * half.x + half.y * half.y + half.z * half.z);
    c.parent_count = 1;
    return { model: c, box: b };
  }

  function putBox(n, box, own) {
    var zero = { a: { x: 0, y: 0, z: 0 }, b: { x: 0, y: 0, z: 0 } };
    n.flags.bbox_node = true; n.flags.bbox_model = own; n.flags.bbox_child = !own;
    n.node_bbox = clone(box); n.model_bbox = clone(own ? box : zero); n.child_bbox = clone(own ? zero : box);
  }

  function armBox(arm) {  // the raised arm's box about its pivot
    var p = arm.pivot, b = arm.box;
    return { a: { x: b[0][0] - p[0], y: b[0][1] - p[1], z: b[0][2] - p[2] }, b: { x: b[1][0] - p[0], y: b[1][1] - p[1], z: b[1][2] - p[2] } };
  }

  function armMarker(arm) { var b = armBox(arm); return mm(arm.pivot[1] + MARKER * (b.b.y - b.a.y)); }

  function turnArm(world, target) {
    var nodes = world.nodes, models = world.models, tn = nodes[target].name;
    var am = armModel(world, target), arm = am.arm, h = am.healthy, g = armGun(world, target, arm), p = arm.pivot;
    var src = models[am.model], changes = [], made = [], zone = nodes[target].zone_id;
    function turn(v, place) {  // from the tower's frame to the lowered gun's: 45 degrees down about x
      var x = place ? v.x - p[0] : v.x, y = place ? v.y - p[1] : v.y, z = place ? v.z - p[2] : v.z;
      return { x: x + 0, y: y * DIAG + z * DIAG + 0, z: z * DIAG - y * DIAG + 0 };
    }
    var base = partOf(src, src.polygons.slice(0, arm.base), null), top = partOf(src, src.polygons.slice(arm.base), turn);
    // The last node on the stock model keeps its number: a model no node uses can't be read back from the .zbd.
    var last = nodes.filter(function (n) { return n.model_index === am.model; }).length === 1;
    var bi = last ? am.model : models.length, ti = models.length + (last ? 0 : 1), gun = nodes[g.chain[3]], turret = nodes[g.chain[0]], raised = armBox(arm);
    if (last) models[bi] = base.model;
    else {
      models.push(base.model);
      src.parent_count = Math.max(1, src.parent_count - 1);
      made.push({ kind: 'model', index: bi, from: am.model });
    }
    models.push(top.model);
    made.push({ kind: 'model', index: ti, from: am.model });
    var hn = nodes[h];
    hn.model_index = bi; gun.model_index = ti;
    function place(n, at, tilt) {
      n.data.Object3d.transform = turretNode(world, '', target, zone, at).data.Object3d.transform;
      n.data.Object3d.signs = tilt ? 12 : 4108;
      if (tilt) n.data.Object3d.transform.RotateTranslateScale.rotate.x = Math.PI / 4;
    }
    place(turret, [p[0], p[1], p[2]], false);
    place(gun, [0, 0, 0], true);
    var tip = turn({ x: arm.tip[0], y: arm.tip[1], z: arm.tip[2] }, true);
    g.fire.forEach(function (c, k) {
      place(nodes[c], [mm(tip.x + (g.fire.length === 2 ? k - 0.5 : 0)), mm(tip.y), mm(tip.z - MUZZLE)], false);
    });
    putBox(gun, top.box, true);
    [2, 1, 0].forEach(function (k) { putBox(nodes[g.chain[k]], raised, false); });
    var tall = raised.b.y - raised.a.y, up = armMarker(arm);
    if (g.marker !== null && g.marker > up) {  // the modder's own marker: a box of the turret's own, up to it
      up = g.marker; tall = mm((up - p[1]) / MARKER);
      turret.flags.bbox_model = true;
      turret.model_bbox = { a: { x: raised.a.x, y: raised.a.y, z: 0 }, b: { x: raised.b.x, y: raised.a.y + tall, z: 0 } };
      turret.node_bbox.b.y = raised.a.y + tall;
    }
    var kids = nodes[target].child_indices.filter(function (c) { return c !== g.chain[0] && c !== h; });
    kids.push(h);
    nodes[target].child_indices = kids;
    hn.child_indices = [g.chain[0]];
    hn.child_array_ptr = nodes[target].child_array_ptr || 1;
    turret.parent_indices = [h];
    hn.flags.bbox_child = true;
    hn.model_bbox = clone(base.box);
    hn.child_bbox = { a: { x: arm.box[0][0], y: arm.box[0][1], z: arm.box[0][2] }, b: { x: arm.box[1][0], y: arm.box[1][1], z: arm.box[1][2] } };
    changes.push(ch('models.json', 'Cut ' + tn + '\'s model in two (models ' + bi + ' and ' + ti + ')',
      (last ? 'Model ' + bi + ' was the whole tower, and no other node uses it now. It keeps its' :
        'Model ' + am.model + ' is the whole tower. Model ' + bi + ' is a copy of its') +
      ' first ' + arm.base + ' polygons, the tower without its arm; model ' + ti + ' is a copy of the other ' + (arm.polygons - arm.base) + ', the arm, lowered from 45 degrees up to level, as a gun\'s model is.',
      bi, undefined, undefined, undefined, undefined));
    if (!last) changes.push(ch('nodes.json', 'Gave ' + tn + '\'s healthy part the tower without its arm',
      'The arm is on the gun now.', h, 'model_index', am.model, bi, '"model_index": ' + bi));
    changes.push(ch('nodes.json', 'Gave the gun of ' + tn + '_t1 the arm',
      'The game turns and tilts this part as the gun aims, so the arm turns with it. Until the gun first aims it stands as it always did.',
      g.chain[3], 'model_index', -1, ti, '"model_index": ' + ti));
    changes.push(ch('nodes.json', 'Moved the gun ' + tn + '_t1 under ' + tn + '\'s healthy part, to the top of the stand',
      'The arm turns about this place, ' + num(p[1]) + ' m up. Under the healthy part, a hit on the arm still damages the tower, and the arm ' +
      'goes when the tower is destroyed. The shots still leave from the arm\'s tip. The target marker (where missiles home) is now ' + num(up) + ' m up.',
      g.chain[0], 'parent_indices', undefined, undefined, '"name": "' + tn + '_t1"'));
    changes.push(ch('nodes.json', 'Listed ' + tn + '\'s healthy part last', 'So the game still finds ' + tn +
      '\'s own target and centroid parts before the gun\'s.', target, 'child_indices', undefined, undefined, '"name": "' + tn + '"'));
    return { changes: changes, made: made };
  }

  // The towers `spec` names, each with the gun the turret step gave it, get an arm that turns with the gun.
  function turnArms(world, spec) {
    var targets = turretTargets(world, spec), changes = [], made = [];
    targets.forEach(function (t) {  // every refusal before any change
      if (clsOf(world.nodes[t]) !== 'Object3d') throw new EditError(whereIs(world, t) + ' isn\'t a tower\'s own node (like lastower01).');
      var am = armModel(world, t); armGun(world, t, am.arm);
    });
    targets.forEach(function (t) { var r = turnArm(world, t); changes = changes.concat(r.changes); made = made.concat(r.made); });
    var c = sizeFix(world, 'model_array_size', world.models.length, 1);
    if (c) changes.push(c);
    return { changes: changes, made: made, notes: ['The gun\'s name and parts are the same, so aiTurrets.zrd (your reader.zbd) stays as it is, with the weapon and numbers you gave it.'] };
  }

  function makeTurrets(world, spec, shape, slits, height, fireHeight, reach, firepoints, at, marker, arm) {
    if (firepoints === undefined || firepoints === null) firepoints = 1;
    if (firepoints !== 1 && firepoints !== 2) {
      throw new EditError('A turret has one or two firepoints, and ' + firepoints + ' were asked for.');
    }
    var targets = turretTargets(world, spec);
    var plans = targets.map(function (t) { return [t, turretPlan(world, t, shape, slits, height, fireHeight, reach, at, marker)]; });
    if (arm) {
      targets.forEach(function (t) {
        var a = armModel(world, t).arm;
        if (shape !== 'circle' || !at || !isVec(at, a.tip) || (fireHeight !== null && fireHeight !== undefined) || (reach !== null && reach !== undefined)) {
          throw new EditError('The arm can only turn with a gun at its tip: use the ready-made settings (one gun turning all the way round), or leave the arm still.');
        }
      });
    }
    var nodes = world.nodes, oldNn = nodes.length, changes = [], made = [], turrets = [];
    plans.forEach(function (tp) {
      var t = tp[0], plan = tp[1], tn = nodes[t].name, zone = nodes[t].zone_id;
      plan.forEach(function (g) {
        var base = nodes.length;
        var names = ['healthy', 'turret', 'gun'].concat(firepoints === 1 ? ['firepoint'] : ['firepoint1', 'firepoint2']);
        var idx = [];
        for (var k = 0; k <= names.length; k++) idx.push(base + k);
        nodes.push(turretNode(world, g.name, t, zone, g.at, [idx[1]], g.tall));
        nodes.push(turretNode(world, 'healthy', idx[0], zone, null, [idx[2]]));
        nodes.push(turretNode(world, 'turret', idx[1], zone, null, [idx[3]]));
        nodes.push(turretNode(world, 'gun', idx[2], zone, null, idx.slice(4)));
        var f = g.fire;
        if (firepoints === 1) nodes.push(turretNode(world, 'firepoint', idx[3], zone, f));
        else {
          nodes.push(turretNode(world, 'firepoint1', idx[3], zone, [f[0] - 0.5, f[1], f[2]]));
          nodes.push(turretNode(world, 'firepoint2', idx[3], zone, [f[0] + 0.5, f[1], f[2]]));
        }
        nodes[t].child_indices.push(idx[0]);
        idx.forEach(function (i) { made.push({ kind: 'node', name: nodes[i].name, index: i, from: null }); });
        turrets.push({ name: g.name, building: tn, parts: names.slice(1), yaw: g.yaw });
        var where = g.yaw === null ? 'all the way round' : 'from ' + num(g.yaw[0]) + ' to ' + num(g.yaw[1]) + ' degrees';
        var a = g.at, up = mm(a[1] + MARKER * (g.tall === null ? NO_BOX_TALL : g.tall));
        changes.push(ch('nodes.json', 'Added the gun ' + g.name + ' to ' + tn + ' (nodes ' + idx[0] + ' to ' + idx[idx.length - 1] + ')',
          'An invisible gun that turns ' + where + ', ' + num(a[1]) + ' m up, at ' + num(a[0]) + ', ' + num(a[2]) + ' ' +
          'from ' + tn + '\'s middle. ' + (arm ? 'The arm is put on it below; it goes quiet when ' : 'It has no model, so nothing new is drawn or can be hit; it goes quiet when ') +
          tn + '\'s healthy part goes, as its aiTurrets.zrd entry says.' + (arm ? '' : ' Its target marker (where missiles home) is ' + num(up) + ' m up.'),
          idx[0], 'name', undefined, g.name, '"name": "' + g.name + '"'));
      });
      changes.push(ch('nodes.json', 'Listed the new guns under ' + tn, tn + ' holds its guns as its last ' +
        'children, after its own parts, so the game still finds its own healthy, target and centroid parts first.',
        t, 'child_indices', undefined, undefined, '"name": "' + tn + '"'));
    });
    var newNn = nodes.length;
    var c = applyChain(world, chainFix(world, oldNn));
    if (c) changes.push(c);
    c = sizeFix(world, 'node_array_size', newNn, 1);
    if (c) changes.push(c);
    if (arm) {
      targets.forEach(function (t) { var r = turnArm(world, t); changes = changes.concat(r.changes); made = made.concat(r.made); });
      c = sizeFix(world, 'model_array_size', world.models.length, 1);
      if (c) changes.push(c);
    }
    var notes = [turrets.length + ' gun' + (turrets.length === 1 ? '' : 's') + ' made. Each needs its entry in aiTurrets.zrd: ' +
      'add them with the turret table (the page does it), or paste them from turrets.txt.'];
    return { changes: changes, made: made, notes: notes, turrets: turrets };
  }

  function turretEntry(t, weapon, fireRate, fireLimits, detectionRange) {
    var body = ['PARTS', t.parts.slice()];
    var w = ['NAME', [weapon], 'FIRE_RATE', [fireRate]];
    if (fireLimits && fireLimits.length) w = w.concat(['FIRE_LIMITS', [fireLimits[0], fireLimits[1]]]);
    if (detectionRange !== null && detectionRange !== undefined) w = w.concat(['DETECTION_RANGE', [detectionRange]]);
    body = body.concat(['WEAPON', w]);
    if (t.yaw !== null) body = body.concat(['LIMITS', ['YAW', [t.yaw[0], t.yaw[1]]]]);
    body = body.concat(['DEACTIVATE', [t.building, 'healthy']]);
    return [t.name, body];
  }

  function zrdText(v) {
    if (Array.isArray(v)) return '(' + v.map(zrdText).join(' ') + ')';
    if (typeof v === 'number') return num(v);
    return String(v);
  }

  function presetFor(spec) {
    if (typeof spec !== 'string') return null;
    var keys = Object.keys(TURRETS);
    for (var k = 0; k < keys.length; k++) {
      if (spec === keys[k] || new RegExp('^' + keys[k] + '[0-9]+$').test(spec)) return TURRETS[keys[k]];
    }
    return null;
  }

  function turretSettings(spec, shape, slits, weapon, fireRate, fireLimits, at) {
    var p = presetFor(spec) || {};
    var given = shape;
    shape = shape || p.shape || 'circle';
    if (shape === 'slits' && (slits === null || slits === undefined)) slits = p.slits;
    if (shape === 'circle' && (at === null || at === undefined) && !given) at = p.at;
    var same = !weapon || weapon === p.weapon;
    return { shape: shape, slits: slits === undefined ? null : slits, weapon: weapon || p.weapon || 'ERLaser_Large',
             fire_rate: fireRate !== null && fireRate !== undefined ? fireRate : (same && p.fire_rate !== undefined ? p.fire_rate : 0.125),
             fire_limits: fireLimits !== null && fireLimits !== undefined ? fireLimits : (same && p.fire_limits ? p.fire_limits : null),
             at: at === undefined ? null : at, arm: !given && !!p.arm && !!at && at.every(function (v, i) { return v === p.at[i]; }) };
  }

  function turretsText(entries) {
    return entries.map(function (e) { return e[0] + ' ' + zrdText(e[1]); }).join('\n') + '\n';
  }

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

  function makeZip(entries) {  // [[name, text or bytes]] to the bytes of a zip
    var enc = new TextEncoder(), parts = [], central = [], offset = 0;
    function le(n, bytes) { var a = []; for (var i = 0; i < bytes; i++) a.push((n >>> (8 * i)) & 255); return a; }
    entries.forEach(function (e) {
      var name = enc.encode(e[0]), data = typeof e[1] === 'string' ? enc.encode(e[1]) : e[1], crc = crc32(data);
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

  var api = { EditError: EditError, ownTexture: ownTexture, copyNode: copyNode, planCopy: planCopy, applyCopy: applyCopy, clsOf: clsOf, TABLE: TABLE, biggerMgBullets: biggerMgBullets,
              weaponLook: weaponLook, flyoutModels: flyoutModels, worldFromFiles: worldFromFiles,
              worldToFiles: worldToFiles, makeZip: makeZip, locate: locate, reportText: reportText, changeText: changeText,
              resolveNode: resolveNode, recognize: recognize, worldLine: worldLine, WORLDS: WORLDS, FILES: FILES,
              makeTurrets: makeTurrets, turretEntry: turretEntry, turretsText: turretsText, turretSettings: turretSettings,
              presetFor: presetFor, wallAt: wallAt, TURRETS: TURRETS, defaultShape: defaultShape,
              turretTargets: turretTargets, slitAt: slitAt, turnArms: turnArms, armFor: armFor, ARMS: ARMS,
              vehiclesIn: vehiclesIn, vehicleTextures: vehicleTextures, ownTextures: ownTextures, namesStart: namesStart,
              manifestRows: manifestRows, pictureSteps: pictureSteps, picturesText: picturesText };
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
    ['skin', 'Give a vehicle its own textures', 'For a vehicle you made on this page (or one of the game\'s): new textures only it uses, on the vehicle and its wreck. You then paint the pictures and add them to the world\'s rtexture.zbd; the steps come after the edit.'],
    ['copy', 'Copy a weapon model under a new name', 'A node and everything under it, copied under a name you choose (railgun.flt from hvy_gauss.flt), so weapons.json can name it.'],
    ['bullets', 'Bigger machine-gun bullets', 'The machine gun\'s bullet is one point of light and can\'t be made bigger. This swaps it for a thin streak like the autocannon\'s.'],
    ['turret', 'Make a building shoot (a turret)', 'Invisible guns on a building: they fire while it stands and go quiet when it is destroyed. The gun itself can\'t be shot. Then add their entries to aiTurrets.zrd (below the result).'],
    ['arm', 'Make a laser tower\'s arm turn', 'For c1\'s naval laser towers you have already made turrets with this page: the arm turns and tilts as the gun aims. Your weapon and numbers in aiTurrets.zrd stay, and reader.zbd doesn\'t change. For a tower that isn\'t a turret yet, use the edit above.']
  ];
  var ARM_SAYS = 'The arm turns with the gun: it follows the target, slowly and in small steps, as the game\'s own turrets do. The target marker, where missiles home, sits lower: 54.4 m up instead of 56.5. The tower is more dangerous close up: it can hit a mech 16 to 25 m away, where a still arm mostly gets in its own way.';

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

  api.page = { el: el, download: download, zbd: zbd };  // for vehicle-edit.js

  function start(box) {
    var entries = [], files = {}, world = null, known = null, weapons = null, changes = [], busy = 0, said = '', lastOp = 'look', fromZbd = false;
    var guns = [];  // the aiTurrets.zrd entries of the guns made so far
    var pictures = [];  // the pictures the new textures of vehicles want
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
      world = null; known = null; weapons = null; changes = []; guns = []; pictures = []; already = null; compared++;
      if (!entries.length) fromZbd = false;
      var have = FILES.every(function (f) { return f in files; });
      if (have) {
        try { world = worldFromFiles(files); known = recognize(world); compareStock(world, known); } catch (e) {
          said = 'These aren\'t valid JSON: ' + (e.message || e) + ' Use the check above to find where.';
        }
      }
      if ('weapons.json' in files) {
        try { weapons = JSON.parse(files['weapons.json']); } catch (e) { said = 'weapons.json isn\'t valid JSON: use the check above to find where.'; }
      }
      render();
    }

    // What's already changed in the world as given, against the game's (stock-diff.js, when it is on the page).
    var already = null, compared = 0;
    function compareStock(w, name) {
      var sd = root.StockDiff, mine = ++compared;
      already = null;
      if (!sd) return;
      var hw = sd.hashWorld(w);
      sd.worlds().then(function (t) {
        if (mine !== compared) return;
        already = sd.worldGroups(sd.world(name, hw, t));
        render();
      }, function () {});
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
      if (already) work.appendChild(root.StockDiff.panel(already, 'Already changed in this world'));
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
        } else if (which === 'skin') skinFields(fields, inp);
        else if (which === 'turret') turretFields(fields, inp);
        else if (which === 'arm') {
          inp.node = field(fields, 'Laser tower', 'ge-node', 'lastower', 'Its node (lastower01), or lastower for both. Only these towers: the page knows which part of their model is the arm.');
          fields.appendChild(el('p', 'wc-hint', ARM_SAYS));
        }
      }
      opSel.addEventListener('change', function () { lastOp = opSel.value; fill(); });
      fill();
      go.addEventListener('click', function () { attempt(null); });
    }

    // ---- a vehicle's textures: the vehicle, what the new names begin with, and a tick for each texture ----

    function skinFields(fields, inp) {
      var sel = el('select', 'wc-paste ge-input'), names = vehiclesIn(world).map(function (i) { return world.nodes[i].name; });
      sel.id = 'ge-vehicle';
      names.forEach(function (n) { var o = el('option', '', n); o.value = n; sel.appendChild(o); });
      // The one made last on this page is the one it is for: the last in the file.
      if (names.length) sel.value = names[names.length - 1];
      var row = el('label', 'ge-row');
      row.appendChild(el('span', 'ge-label', 'Vehicle'));
      row.appendChild(sel);
      fields.appendChild(row);
      inp.vehicle = sel;
      inp.start = field(fields, 'New names begin with', 'ge-start', '', 'Each gets two digits after it: myrmidon01, myrmidon02. Use the same in every world.');
      var boxes = el('div', 'ge-choices');
      fields.appendChild(boxes);
      function fill() {
        boxes.textContent = '';
        inp.ticks = [];
        if (!sel.value) { boxes.appendChild(el('p', 'wc-hint', 'This world has no vehicle.')); return; }
        inp.start.value = namesStart(sel.value);
        var got;
        try { got = vehicleTextures(world, sel.value); } catch (e) {
          if (!(e instanceof EditError)) throw e;
          boxes.appendChild(el('p', 'wc-hint', e.what));
          return;
        }
        boxes.appendChild(el('p', 'wc-hint', 'Tick the ones you want to paint for ' + sel.value + '. The others stay shared, and stay as they are.'));
        got.textures.forEach(function (t) {
          var l = el('label', 'ge-choice'), cb = el('input'), n = t.others.length, size = PICTURES.sizes[t.name];
          cb.type = 'checkbox'; cb.value = t.name; cb.checked = t.tick; cb.disabled = !n || t.cycles;
          l.appendChild(cb);
          l.appendChild(el('span', '', ' ' + t.name + (size ? ', ' + size[0] + ' by ' + size[1] : '') +
            (t.healthy ? t.wreck ? ', on the vehicle and its wreck' : ', not on the wreck' : ', on the wreck only') +
            (t.cycles ? '. One of several shown in turn, so it stays shared' : !n ? '. Already its own: change that picture itself' :
              '. Also on ' + t.others.slice(0, 4).join(', ') + (n > 4 ? ' and ' + (n - 4) + ' more' : ''))));
          boxes.appendChild(l);
          inp.ticks.push(cb);
        });
      }
      sel.addEventListener('change', fill);
      fill();
    }

    function skinStep(out) {  // after the result: the pictures, added to rtexture.zbd with unzbd and rezbd
      var g = el('div', 'wc-group ge-pictures'), rows = manifestRows(pictures), list = el('ol', 'wc-p');
      g.appendChild(el('h3', 'display', 'Next: paint the pictures and add them to rtexture.zbd'));
      pictureSteps(pictures, known).forEach(function (s) { list.appendChild(el('li', '', s)); });
      g.appendChild(list);
      if (rows) {
        g.appendChild(el('p', 'wc-p', 'The entries for manifest.json:'));
        var t = el('textarea', 'wc-paste');
        t.id = 'ge-rows'; t.readOnly = true; t.rows = 11; t.value = rows;
        g.appendChild(t);
      }
      SKIN_NOTES.forEach(function (n) { g.appendChild(el('p', 'wc-p', n)); });
      var b = el('button', 'wc-btn', 'Download pictures.txt'), bar = el('div', 'wc-bar');
      b.type = 'button';
      b.addEventListener('click', function () { download('pictures.txt', picturesText(pictures, known), 'text/plain'); });
      bar.appendChild(b);
      bar.appendChild(el('span', 'wc-hint', 'These steps and the entries, to keep.'));
      g.appendChild(bar);
      out.appendChild(g);
    }

    // ---- the turret form: the building, its shape, its slits (a table rows can be added to) and its gun ----

    function turretFields(fields, inp) {
      var bl = el('datalist');
      bl.id = 'ge-buildings';
      var seen = {};
      Object.keys(TURRETS).forEach(function (k) { var o = el('option', '', TURRETS[k].what); o.value = k; bl.appendChild(o); seen[k] = 1; });
      world.nodes.forEach(function (n) {
        if (clsOf(n) !== 'Object3d' || seen[n.name] || bl.children.length > 300) return;
        if (n.child_indices.some(function (c) { return c >= 0 && c < world.nodes.length && world.nodes[c].name === 'healthy'; })) {
          var o = el('option'); o.value = n.name; bl.appendChild(o); seen[n.name] = 1;
        }
      });
      fields.appendChild(bl);
      inp.node = field(fields, 'Building', 'ge-node', '', 'Its node (rbunk01), or the start of the names to do them all (rbunk is rbunk01, rbunk02 and rbunk03). The list has the ready-made ones first.', 'ge-buildings');
      var preset = el('p', 'wc-hint ge-preset');
      fields.appendChild(preset);
      var shape = el('select', 'wc-paste ge-input');
      shape.id = 'ge-shape';
      [['circle', 'One gun turning all the way round'], ['slits', 'One gun per slit (each turns only so far)']].forEach(function (o) {
        var op = el('option', '', o[1]); op.value = o[0]; shape.appendChild(op);
      });
      var sr = el('label', 'ge-row');
      sr.appendChild(el('span', 'ge-label', 'Guns'));
      sr.appendChild(shape);
      fields.appendChild(sr);
      inp.shape = shape;
      var slitBox = el('div', 'ge-slits');
      fields.appendChild(slitBox);
      inp.slits = [];
      inp.weapon = field(fields, 'Weapon', 'ge-gunweapon', '', 'Its name as weapons.json has it, for example MGUN or ERLaser_Large.');
      inp.rate = field(fields, 'Seconds between shots', 'ge-rate', '', 'FIRE_RATE: 0.1 is ten shots a second.');
      inp.burst = field(fields, 'Burst and pause (optional)', 'ge-burst', '', 'FIRE_LIMITS: seconds of firing, then seconds of rest, for example 1 3. Empty: it fires without stopping.');
      inp.marker = field(fields, 'Target marker height (optional)', 'ge-marker', '', 'Where missiles home: meters above the building\'s ground. Empty: at a slit\'s gun, half a meter above a gun on an arm (lastower\'s), 5.2 m above a gun at the middle of a roof. It can\'t be below the gun; much lower than the empty setting and the building hides the gun.');
      var at = null, armRow = el('label', 'ge-choice'), arm = el('input'), armHint = el('p', 'wc-hint', '');
      arm.type = 'checkbox'; arm.id = 'ge-arm';
      armRow.appendChild(arm);
      armRow.appendChild(el('span', '', ' The arm turns with the gun'));
      fields.appendChild(armRow);
      fields.appendChild(armHint);
      inp.arm = arm;

      function armChoice() {  // on for the towers whose arm the page knows; no choice for anything else
        var spec = nodeSpec(value(inp.node)), known = false;
        try { known = turretTargets(world, spec).every(function (t) { return !!armFor(world, t); }); } catch (e) { /* said when the edit is tried */ }
        known = known && at !== null;
        arm.checked = known; armRow.hidden = !known;
        armHint.textContent = known ? ARM_SAYS + ' Untick it to leave the tower as it looks now.' :
          'Nothing on the building moves as the gun aims. Only the naval laser towers (lastower) have a part the page can turn.';
      }

      function slitTable(rows) {
        slitBox.textContent = '';
        inp.slits = [];
        if (shape.value !== 'slits') return;
        slitBox.appendChild(el('p', 'wc-hint', 'One row per slit. Facing: the way the slit looks, in degrees: 0 is the building\'s -z side, -90 its +x side, 90 its -x side, 180 its +z side (x and z as in nodes.json). Turns: how far the gun turns either side of that. Height and Out: where the gun sits, in meters up from the ground and out from the building\'s middle (just outside the wall, so it can see out). Each gun is a turret of its own, and the game aims one turret a frame, so many guns make every turret in the mission react a little slower.'));
        var t = el('table', 'te-table ge-slit-table'), head = el('tr');
        ['Facing', 'Turns', 'Height', 'Out', ''].forEach(function (h) { head.appendChild(el('th', '', h)); });
        t.appendChild(head);
        slitBox.appendChild(t);
        function addRow(r) {
          var tr = el('tr'), row = {};
          ['yaw', 'arc', 'height', 'out'].forEach(function (k) {
            var td = el('td'), b = el('input', 'te-box');
            b.type = 'text'; b.inputMode = 'decimal'; b.value = r[k] === undefined ? '' : String(r[k]);
            b.setAttribute('aria-label', 'Slit ' + (inp.slits.length + 1) + ' ' + k);
            td.appendChild(b); tr.appendChild(td); row[k] = b;
          });
          var td = el('td'), x = el('button', 'wc-btn', 'Remove');
          x.type = 'button';
          x.addEventListener('click', function () { inp.slits.splice(inp.slits.indexOf(row), 1); tr.remove(); });
          td.appendChild(x); tr.appendChild(td);
          t.appendChild(tr);
          inp.slits.push(row);
        }
        rows.forEach(addRow);
        var add = el('button', 'wc-btn', 'Add a slit');
        add.type = 'button';
        add.addEventListener('click', function () { addRow({ arc: 30 }); });
        slitBox.appendChild(add);
      }

      function fromBuilding() {  // the ready-made settings, or a guess from the building's shape
        var spec = nodeSpec(value(inp.node)), p = presetFor(spec);
        at = p && p.at ? p.at : null;
        if (p) {
          preset.textContent = 'Ready-made: ' + p.what + '. You can change any of it.';
          shape.value = p.shape;
          inp.weapon.value = p.weapon; inp.rate.value = String(p.fire_rate);
          inp.burst.value = p.fire_limits ? p.fire_limits.join(' ') : '';
          slitTable(p.slits || []);
          armChoice();
          return;
        }
        preset.textContent = '';
        var t = null;
        try { t = turretTargets(world, spec)[0]; } catch (e) { /* said when the edit is tried */ }
        if (t !== null && t !== undefined) {
          shape.value = defaultShape(world, t);
          preset.textContent = shape.value === 'circle' ? 'No ready-made settings for this one. It is round enough for one gun at the middle of its top.' :
            'No ready-made settings for this one. It isn\'t round, so a gun at its middle would fire from well inside or outside its walls: add a row for each slit.';
        }
        if (!inp.weapon.value) { inp.weapon.value = 'ERLaser_Large'; inp.rate.value = '0.125'; inp.burst.value = '0.125 3'; }
        slitTable([]);
        armChoice();
      }
      inp.node.addEventListener('change', fromBuilding);
      shape.addEventListener('change', function () {
        var p = presetFor(nodeSpec(value(inp.node)));
        at = p && p.at && shape.value === p.shape ? p.at : null;
        slitTable(p && p.slits ? p.slits : []);
        armChoice();
      });
      armChoice();
      inp.at = function () { return at; };
    }

    function numberIn(b, what) {
      var v = b.value.trim();
      if (!/^[+-]?(\d+\.?\d*|\.\d+)$/.test(v)) throw new EditError(what + ': "' + v + '" isn\'t a number.');
      return Number(v);
    }

    function turretAttempt(inp) {
      if (!value(inp.node)) throw new EditError('Give the building\'s node name, or the start of the names.');
      var slits = null;
      if (inp.shape.value === 'slits') {
        slits = inp.slits.map(function (r, k) {
          var n = 'Slit ' + (k + 1);
          var s = { yaw: numberIn(r.yaw, n + ', Facing'), arc: numberIn(r.arc, n + ', Turns'),
                    height: numberIn(r.height, n + ', Height'), out: numberIn(r.out, n + ', Out') };
          if (!(s.arc > 0 && s.arc < 180)) throw new EditError(n + ': Turns must be more than 0 and less than 180 degrees.');
          return s;
        });
      }
      var weapon = value(inp.weapon);
      if (!/^[A-Za-z0-9_]+$/.test(weapon)) throw new EditError('Give the weapon\'s name as weapons.json has it (letters, digits and _).');
      var rate = numberIn(inp.rate, 'Seconds between shots');
      if (!(rate > 0)) throw new EditError('Seconds between shots must be more than 0.');
      var burst = value(inp.burst) ? value(inp.burst).split(/[\s,]+/) : [];
      if (burst.length && burst.length !== 2) throw new EditError('Burst and pause: two numbers, seconds of firing and seconds of rest, or leave it empty.');
      burst = burst.map(function (x) { return numberIn({ value: x }, 'Burst and pause'); });
      var marker = value(inp.marker) ? numberIn(inp.marker, 'Target marker height') : null;
      var report = makeTurrets(world, nodeSpec(value(inp.node)), inp.shape.value, slits, null, null, null, 1, inp.at(), marker, inp.arm.checked);
      guns = guns.concat(report.turrets.map(function (t) { return turretEntry(t, weapon, rate, burst.length ? burst : null, null); }));
      return report;
    }

    function turretStep(out) {  // after the result: the guns' aiTurrets.zrd entries, pasted or added to reader.zbd
      var g = el('div', 'wc-group ge-guns');
      g.appendChild(el('h3', 'display', 'Last step: the guns in aiTurrets.zrd'));
      g.appendChild(el('p', 'wc-p', 'The game makes a gun only for a node named in aiTurrets.zrd, in the reader.zbd in the game\'s zbd folder. Drop that reader.zbd here and the page adds the ' +
        guns.length + ' gun' + (guns.length === 1 ? '' : 's') + ' to it (nothing else in it changes); or download turrets.txt and add the lines to the TURRET list yourself.'));
      var input = el('input');
      input.type = 'file'; input.accept = '.zbd'; input.id = 'ge-reader'; input.className = 'wc-input';
      var drop = el('label', 'wc-drop');
      drop.htmlFor = input.id;
      drop.appendChild(el('span', 'wc-name display', 'reader.zbd'));
      drop.appendChild(el('span', 'wc-what', 'From the game\'s zbd folder itself (not a world\'s folder). Keep a copy of the original.'));
      var st = el('span', 'wc-status', 'Drop it here, or click to choose');
      drop.appendChild(st);
      var card = el('div', 'wc-slot');
      card.appendChild(input);
      card.appendChild(drop);
      g.appendChild(card);
      function take(f) {
        f.arrayBuffer().then(function (buf) {
          try {
            var r = root.TurretEdit.addToReader(new Uint8Array(buf), guns);
            download('reader.zbd', r.bytes, 'application/octet-stream');
            st.textContent = 'Added ' + r.added + ' gun' + (r.added === 1 ? '' : 's') + ' and saved as reader.zbd. Put it in the game\'s zbd folder in place of the old one (keep the original, renamed, to go back).';
          } catch (e) { st.textContent = f.name + ': ' + (e.message || e) + (/Nothing was added/.test(e.message || '') ? '' : ' Nothing was added.'); }
        }, function () { st.textContent = 'Couldn\'t read ' + f.name + '.'; });
      }
      input.addEventListener('change', function () { if (input.files.length) take(input.files[0]); input.value = ''; });
      card.addEventListener('dragover', function (e) { e.preventDefault(); e.stopPropagation(); });
      card.addEventListener('drop', function (e) {
        e.preventDefault(); e.stopPropagation();
        var f = Array.prototype.filter.call(e.dataTransfer.files, function (x) { return /\.zbd$/i.test(x.name); })[0];
        if (f) take(f);
      });
      if (!root.TurretEdit) { card.hidden = true; }
      var b = el('button', 'wc-btn', 'Download turrets.txt');
      b.type = 'button';
      b.addEventListener('click', function () { download('turrets.txt', turretsText(guns), 'text/plain'); });
      var bar = el('div', 'wc-bar');
      bar.appendChild(b);
      g.appendChild(bar);
      out.appendChild(g);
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
        } else if (which === 'skin') {
          if (!inp.vehicle.value) throw new EditError('This world has no vehicle.');
          report = ownTextures(world, inp.vehicle.value, inp.ticks.filter(function (c) { return c.checked; }).map(function (c) { return c.value; }), value(inp.start));
          pictures = pictures.concat(report.pictures);
        } else if (which === 'turret') {
          report = turretAttempt(inp);
        } else if (which === 'arm') {
          if (!value(inp.node)) throw new EditError('Give the tower\'s node name, or lastower for both.');
          report = turnArms(world, nodeSpec(value(inp.node)));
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
        download((known || '') + 'gamez-edited.zip', makeZip(FILES.map(function (f) { return [f, texts[f]]; }).concat([['what-was-changed.txt', reportText(all)]])
          .concat(guns.length ? [['turrets.txt', turretsText(guns)]] : []).concat(pictures.length ? [['pictures.txt', picturesText(pictures, known)]] : [])), 'application/zip');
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
      if (guns.length) turretStep(out);
      if (pictures.length) skinStep(out);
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
