#!/usr/bin/env python3
"""The world edit page (web/index.html with web/gamez-edit.js) in a headless Chrome, driven like a modder: files
dropped on it or chosen in its file box, an edit made, the edited gamez.zbd downloaded, then "Start over" and the next
run. After "Start over" the page must be exactly as a fresh one, and the next download the very bytes a fresh page gives:

  1. fresh: drop t1's gamez.zbd, copy gaus_trc.flt as twin_trc.flt, download;
  2. the report's run: drop a t1 that already has the bigger bullets edit (as a modder's game folder has after one
     round), make an edit, download, Start over, drop the stock t1, the same copy, download: the bullets must not come
     back, and the page after Start over and after the drop must be as in 1;
  3. the same with the file box: choose t1, bullets, download, Start over, choose t1 again, the copy, download.

Then each step of "Start over" is switched off in turn and the runs must catch it.

    python3 tools/weapon-patch/test_gamez_page.py [--game GAME] [--chrome PROGRAM] [--no-breaks] [--turrets | --skin]

--turrets runs the turret edit instead (BT-165), on c1's gamez.zbd and the game's reader.zbd: rbunk's ready-made guns,
rbunk01 with its slit table changed, and a refusal; both downloads must be the bytes the page's code gives straight in
Node, and the refusal shown in words. Its breaks switch off the form's steps.

--skin runs "Give a vehicle its own textures" (BT-292) on a c1 with a myrmidon copied from the bulldog: the boxes and the
beginning as they come, one texture more ticked, a beginning of one's own, and two refusals. The gamez.zbd and pictures.txt
must be the page's code's, and the steps and entries on the page those of pictures.txt.

GAME is the MW3 1.2 install (default: game/mw3-1.2 at the top of the repository); its zbd/t1/gamez.zbd is read, never
changed. Needs Google Chrome or Chromium (run headless, with a profile of its own in a temporary folder) and Node 20.10
or later. Without any of them it says so and passes. Every file it makes goes to a temporary folder.
"""
import functools
import hashlib
import http.server
import json
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
WEB = HERE / 'web'
PAGE_FILES = ('index.html', 'weapon-check.css', 'weapon-check.js', 'gamez-check.js', 'gamez-zbd.js', 'gamez-edit.js',
              'mech-check.js', 'mech3ax-gamez.wasm', 'mech3ax-LICENSE.txt')
CHROMES = ('/Applications/Google Chrome.app/Contents/MacOS/Google Chrome',
           '/Applications/Chromium.app/Contents/MacOS/Chromium', 'google-chrome', 'google-chrome-stable', 'chromium',
           'chromium-browser')
COPY = {'ge-node': 'gaus_trc.flt', 'ge-newname': 'twin_trc.flt'}
OTHER = {'ge-node': 'laser_red.flt', 'ge-newname': 'red2.flt'}

# The driver: Chrome's DevTools protocol over a WebSocket. Argv: the debugging port, the page's URL; stdin: the steps,
# [verb, ...args]; stdout: one result per step, or {"error": ...} at the first that fails.
DRIVER = r'''
const [port, url] = process.argv.slice(1);
const steps = JSON.parse(require('fs').readFileSync(0, 'utf8'));
const base = 'http://127.0.0.1:' + port;
(async () => {
  const target = await (await fetch(base + '/json/new?about:blank', { method: 'PUT' })).json();
  const ws = new WebSocket(target.webSocketDebuggerUrl);
  await new Promise((r, j) => { ws.onopen = r; ws.onerror = j; });
  let id = 0; const waiting = new Map();
  ws.onmessage = (e) => { const m = JSON.parse(e.data); if (m.id && waiting.has(m.id)) { waiting.get(m.id)(m); waiting.delete(m.id); } };
  const send = (method, params = {}) => new Promise((r) => { const i = ++id; waiting.set(i, r); ws.send(JSON.stringify({ id: i, method, params })); });
  async function js(expr, byValue = true) {
    const r = await send('Runtime.evaluate', { expression: expr, awaitPromise: true, returnByValue: byValue });
    if (r.error || r.result.exceptionDetails) throw new Error(JSON.stringify(r.error || r.result.exceptionDetails).slice(0, 400));
    return byValue ? r.result.result.value : r.result.result;
  }
  const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
  async function until(expr, what, secs = 120) {
    for (let t = 0; t < secs * 10; t++) { if (await js(expr)) return; await sleep(100); }
    throw new Error('timed out waiting for ' + what);
  }
  const hook = `(() => { window.__dl = []; window.__pending = 0;
    HTMLAnchorElement.prototype.click = function () {  // a download: keep its name and bytes instead of saving it
      if (!this.download) return;
      const name = this.download; window.__pending++;
      fetch(this.href).then((r) => r.arrayBuffer()).then((b) => { window.__dl.push({ name, blob: new Blob([b]) }); window.__pending--; });
    }; })()`;
  const button = (label) => `Array.from(document.querySelectorAll('#gamez-edit button')).find((b) => b.textContent === ${JSON.stringify(label)})`;
  const loaded = `!!document.querySelector('#gamez-edit .wc-drop') && !document.querySelector('#gamez-edit .ge-work').textContent.includes('Reading')`;
  const verbs = {
    async open() { await send('Page.navigate', { url }); await sleep(300); await until(`document.readyState === 'complete' && ${loaded}`, 'the page'); await js(hook); return 'opened'; },
    async drop(src, name) {
      await js(`(async () => { const b = await (await fetch(${JSON.stringify(src)})).blob(); const dt = new DataTransfer();
        dt.items.add(new File([b], ${JSON.stringify(name)}));
        document.getElementById('gamez-edit').dispatchEvent(new DragEvent('drop', { dataTransfer: dt, bubbles: true, cancelable: true })); })()`);
      await until(loaded, 'the files to be read');
      return 'dropped';
    },
    async pick(path) {
      const box = await js(`document.getElementById('ge-files')`, false);
      const r = await send('DOM.setFileInputFiles', { files: [path], objectId: box.objectId });
      if (r.error) throw new Error(JSON.stringify(r.error));
      await until(`${loaded} && !!document.getElementById('ge-op')`, 'the chosen file to be read (the file box fired no change)', 30);
      return 'picked';
    },
    async edit(op, fields) {
      await js(`(() => { const s = document.getElementById('ge-op'); s.value = ${JSON.stringify(op)}; s.dispatchEvent(new Event('change')); })()`);
      for (const [k, v] of Object.entries(fields || {})) await js(`document.getElementById(${JSON.stringify(k)}).value = ${JSON.stringify(v)}`);
      await js(`${button('Make this edit')}.click()`);
      const refused = await js(`(document.querySelector('#gamez-edit .ge-refused') || {}).textContent || ''`);
      if (refused) throw new Error('the edit was refused: ' + refused);
      return 'edited';
    },
    async download() {
      const n = await js('window.__dl.length');
      await js(`${button('Download the edited gamez.zbd')}.click()`);
      await until(`window.__dl.length > ${n} && !window.__pending`, 'the download');
      return await js(`window.__dl[${n}].blob.arrayBuffer().then(async (b) => ({ name: window.__dl[${n}].name, size: b.byteLength,
        sha256: Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256', b))).map((x) => x.toString(16).padStart(2, '0')).join('') }))`);
    },
    async last(label) {  // another download's text
      const n = await js('window.__dl.length');
      await js(`${button(label)}.click()`);
      await until(`window.__dl.length > ${n} && !window.__pending`, 'the download');
      return await js(`window.__dl[${n}].blob.text().then((t) => ({ name: window.__dl[${n}].name, text: t }))`);
    },
    async tick(name, on) {
      await js(`(() => { const b = document.querySelector('#gamez-edit .ge-choices input[value=${JSON.stringify(name)}]'); if (b.checked !== ${on}) b.click(); })()`);
      return 'ticked';
    },
    async skin() {  // the form: the vehicles, the beginning, and each box
      return await js(`(() => ({ vehicles: Array.from(document.getElementById('ge-vehicle').options).map((o) => o.value),
        vehicle: document.getElementById('ge-vehicle').value, start: document.getElementById('ge-start').value,
        boxes: Array.from(document.querySelectorAll('#gamez-edit .ge-choices input')).map((b) => [b.value, b.checked, b.disabled, b.parentNode.textContent]) }))()`);
    },
    async pictures() {
      return await js(`(() => { const g = document.querySelector('#gamez-edit .ge-pictures'); return g && { rows: document.getElementById('ge-rows').value,
        steps: Array.from(g.querySelectorAll('li')).map((x) => x.textContent), notes: Array.from(g.querySelectorAll('p')).map((x) => x.textContent) }; })()`);
    },
    async start_over() { await js(`${button('Start over')}.click()`); return 'started over'; },
    async set(id, value) {  // a box or list given a value, as typed or picked (its change event)
      await js(`(() => { const e = document.getElementById(${JSON.stringify(id)}); e.value = ${JSON.stringify(value)};
        e.dispatchEvent(new Event('input', { bubbles: true })); e.dispatchEvent(new Event('change', { bubbles: true })); })()`);
      return 'set';
    },
    async press(label, nth = 0) {
      await js(`Array.from(document.querySelectorAll('#gamez-edit button')).filter((b) => b.textContent === ${JSON.stringify(label)})[${nth}].click()`);
      return 'pressed';
    },
    async slits(rows) {  // the slit table's boxes, row by row (Facing, Turns, Height, Out); the rows must be there
      await js(`(() => { const t = document.querySelector('#gamez-edit .ge-slit-table'); const trs = t.querySelectorAll('tr');
        ${JSON.stringify(rows)}.forEach((r, k) => { const b = trs[k + 1].querySelectorAll('input'); r.forEach((v, i) => { b[i].value = String(v); }); }); })()`);
      return 'filled';
    },
    async go() {
      await js(`${button('Make this edit')}.click()`);
      return await js(`(document.querySelector('#gamez-edit .ge-refused') || {}).textContent || ''`);
    },
    async drop_reader(src) {  // reader.zbd on the guns' step: the page adds them and downloads it at once
      const n = await js('window.__dl.length');
      await js(`(async () => { const b = await (await fetch(${JSON.stringify(src)})).blob(); const dt = new DataTransfer();
        dt.items.add(new File([b], 'reader.zbd'));
        document.querySelector('#gamez-edit .ge-guns .wc-slot').dispatchEvent(new DragEvent('drop', { dataTransfer: dt, bubbles: true, cancelable: true })); })()`);
      await until(`window.__dl.length > ${n} && !window.__pending`, 'reader.zbd with the guns', 60);
      return await js(`window.__dl[${n}].blob.arrayBuffer().then(async (b) => ({ name: window.__dl[${n}].name, size: b.byteLength,
        sha256: Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256', b))).map((x) => x.toString(16).padStart(2, '0')).join('') }))`);
    },
    async arm(on) {  // the turret form's arm box: set, or as it stands
      return await js(`(() => { const b = document.getElementById('ge-arm'); if (${on !== undefined} && b.checked !== ${!!on}) b.click();
        return { on: b.checked, shown: b.offsetParent !== null, hint: b.closest('label').nextElementSibling.textContent }; })()`);
    },
    async guns() { return await js(`!!document.querySelector('#gamez-edit .ge-guns')`); },
    async snapshot() {
      return await js(`(() => ({ html: document.getElementById('gamez-edit').innerHTML,
        op: (document.getElementById('ge-op') || {}).value || null, input: document.getElementById('ge-files').value }))()`);
    },
  };
  const out = [];
  try {
    for (const [verb, ...args] of steps) out.push(await verbs[verb](...args));
  } catch (e) { out.push({ error: String(e.message || e) }); }
  await fetch(base + '/json/close/' + target.id);
  ws.close();
  process.stdout.write(JSON.stringify(out));
})().catch((e) => { console.error(e); process.exit(1); });
'''

# Makes the edited t1 the report's run starts from: the stock t1 with the bigger bullets edit, by the page's own code.
EDITED = r'''
const fs = require('fs'), path = require('path');
const [web, src, dst] = process.argv.slice(1);
const Z = require(path.join(web, 'gamez-zbd.js')), E = require(path.join(web, 'gamez-edit.js'));
Z.load(fs.readFileSync(path.join(web, 'mech3ax-gamez.wasm'))).then((z) => {
  const w = E.worldFromFiles(z.unpack(new Uint8Array(fs.readFileSync(src))));
  E.biggerMgBullets(w);
  fs.writeFileSync(dst, z.pack(E.worldToFiles(w)));
}).catch((e) => { console.error(e); process.exit(1); });
'''


# The turret runs' downloads as the page's code gives them (gamez-edit.js, the wasm, turret-edit.js), straight in Node.
TURRET_WANT = r"""
const fs = require('fs'), path = require('path'), crypto = require('crypto');
const [web, c1, reader, spec, slits, marker, arm, dst] = process.argv.slice(1);
const Z = require(path.join(web, 'gamez-zbd.js')), E = require(path.join(web, 'gamez-edit.js')), T = require(path.join(web, 'turret-edit.js'));
Z.load(fs.readFileSync(path.join(web, 'mech3ax-gamez.wasm'))).then((z) => {
  const w = E.worldFromFiles(z.unpack(new Uint8Array(fs.readFileSync(c1))));
  const st = E.turretSettings(spec), given = JSON.parse(slits);
  const r = E.makeTurrets(w, spec, st.shape, given || st.slits, null, null, null, 1, st.at, JSON.parse(marker), arm === 'arm');
  if (dst) fs.writeFileSync(dst, z.pack(E.worldToFiles(w)));
  const entries = r.turrets.map((t) => E.turretEntry(t, st.weapon, st.fire_rate, st.fire_limits, null));
  const sum = (b) => ({ size: b.length, sha256: crypto.createHash('sha256').update(b).digest('hex') });
  // The heights as the game would read them from the packed file: 0.65 and 0.5 of the box's height over the gun.
  const back = E.worldFromFiles(z.unpack(z.pack(E.worldToFiles(w))));
  const heights = r.turrets.map((t) => {
    const n = back.nodes.find((x) => x.name === t.name), y = n.data.Object3d.transform.RotateTranslateScale.translate.y;
    if (arm === 'arm') {  // the raised arm's box, on the part under the turret's node
      const b = back.nodes[n.child_indices[0]].node_bbox;
      return [y + 0.65 * (b.b.y - b.a.y), y + 0.5 * (b.b.y - b.a.y)];
    }
    const tall = n.flags.bbox_model ? n.model_bbox.b.y - n.model_bbox.a.y : 8;
    return [y + 0.65 * tall, y + 0.5 * tall];
  });
  process.stdout.write(JSON.stringify({ heights, gamez: sum(z.pack(E.worldToFiles(w))),
    reader: sum(T.addToReader(new Uint8Array(fs.readFileSync(reader)), entries).bytes) }));
}).catch((e) => { console.error(e); process.exit(1); });
"""
MY_SLITS = [[180, 30, 3.4, 11.35], [90, 20, 2.5, 12]]  # the first row kept, the second changed, the third removed


def turret_runs(node, port, url, game):
    """The turret edit on c1, as a modder does it: rbunk's ready-made guns, then rbunk01 with its slit table changed
    (one row removed, one changed), then a building that isn't there. Each download must be the bytes the page's code
    gives straight; the refusal must be shown in words, with "Nothing was changed"."""
    c1, reader = game / 'zbd' / 'c1' / 'gamez.zbd', game / 'zbd' / 'reader.zbd'
    preset = run(node, port, url, [['open'], ['drop', '/worlds/c1.zbd', 'gamez.zbd'], ['set', 'ge-op', 'turret'],
                                   ['set', 'ge-node', 'rbunk'], ['go'], ['download'], ['drop_reader', '/worlds/reader.zbd']])
    table = run(node, port, url, [['open'], ['drop', '/worlds/c1.zbd', 'gamez.zbd'], ['set', 'ge-op', 'turret'],
                                  ['set', 'ge-node', 'rbunk01'], ['press', 'Remove', 2], ['slits', MY_SLITS], ['go'],
                                  ['download'], ['drop_reader', '/worlds/reader.zbd']])
    refused = run(node, port, url, [['open'], ['drop', '/worlds/c1.zbd', 'gamez.zbd'], ['set', 'ge-op', 'turret'],
                                    ['set', 'ge-node', 'nothere'], ['go']])
    raised = run(node, port, url, [['open'], ['drop', '/worlds/c1.zbd', 'gamez.zbd'], ['set', 'ge-op', 'turret'],
                                   ['set', 'ge-node', 'rbunk'], ['set', 'ge-marker', '6'], ['go'], ['download'],
                                   ['drop_reader', '/worlds/reader.zbd']])
    low = run(node, port, url, [['open'], ['drop', '/worlds/c1.zbd', 'gamez.zbd'], ['set', 'ge-op', 'turret'],
                                ['set', 'ge-node', 'rbunk'], ['set', 'ge-marker', '1'], ['go']])
    # The laser towers: the arm's box is ticked for them alone; unticked, the towers stay as they were; and the edit for
    # towers made turrets before gives the very file the first run gave, with no reader.zbd step.
    tower = run(node, port, url, [['open'], ['drop', '/worlds/c1.zbd', 'gamez.zbd'], ['set', 'ge-op', 'turret'],
                                  ['set', 'ge-node', 'rbunk'], ['arm'], ['set', 'ge-node', 'lastower'], ['arm'], ['go'],
                                  ['download'], ['drop_reader', '/worlds/reader.zbd']])
    stiff = run(node, port, url, [['open'], ['drop', '/worlds/c1.zbd', 'gamez.zbd'], ['set', 'ge-op', 'turret'],
                                  ['set', 'ge-node', 'lastower'], ['arm', False], ['go'], ['download'],
                                  ['drop_reader', '/worlds/reader.zbd']])
    later = run(node, port, url, [['open'], ['drop', '/worlds/still.zbd', 'gamez.zbd'], ['set', 'ge-op', 'arm'], ['go'],
                                  ['guns'], ['download']])
    bad = []
    for name, got in (('lastower', tower), ('lastower, unticked', stiff), ('lastower, made before', later), ('rbunk',
        preset), ('rbunk01 with its table changed', table), ('a building not there', refused),
                      ('the marker raised', raised), ('the marker below the gun', low)):
        errors = [g['error'] for g in got if isinstance(g, dict) and 'error' in g]
        if errors:
            bad.append(f'turrets, {name}: {errors[0]}')
    if bad:
        return bad
    slits = [{'yaw': r[0], 'arc': r[1], 'height': r[2], 'out': r[3]} for r in MY_SLITS]
    if tower[4]['shown'] or tower[4]['on'] or not tower[6]['shown'] or not tower[6]['on']:
        bad.append(f'turrets: the arm\'s box is {tower[4]} for the bunkers and {tower[6]} for the towers')
    if 'Only the naval laser towers' not in tower[4]['hint'] or '54.4 m' not in tower[6]['hint'] or 'slowly' not in tower[6]['hint']:
        bad.append(f'turrets: the arm\'s hints are {tower[4]["hint"]!r} and {tower[6]["hint"]!r}')
    if later[-3] != '' or later[-2] or later[-1] != tower[-2]:
        bad.append(f'turrets, towers made before: refused {later[-3]!r}, a reader.zbd step {later[-2]}, {later[-1]} '
            f'wanted {tower[-2]}')
    for name, got, spec, given, marker, up in (
            ('lastower', tower, 'lastower', None, None, [54.406, 52.004]),
            ('lastower, unticked', stiff, 'lastower', None, None, [56.5, 56.385]),
            ('rbunk', preset, 'rbunk', None, None, [3.4, 3.4]),
            ('rbunk01 with its table changed', table, 'rbunk01', slits, None, None),
            ('the marker raised', raised, 'rbunk', None, 6, [6.0, 5.4])):
        r = subprocess.run(['node', '-e', TURRET_WANT, str(WEB), str(c1), str(reader), spec, json.dumps(given),
                            json.dumps(marker), 'arm' if name == 'lastower' else ''],
                           capture_output=True, text=True, timeout=600)
        if r.returncode:
            bad.append(f'turrets, {name}: the code failed: {r.stderr.strip()[-300:]}')
            continue
        want = json.loads(r.stdout)
        wants = [up] * len(want['heights']) if up else [[r[2], r[2]] for r in MY_SLITS]
        if len(wants) != len(want['heights']) or \
                any(abs(a - b) > 0.002 for h, w in zip(want['heights'], wants) for a, b in zip(h, w)):
            bad.append(f'turrets, {name}: the markers and centroids are {want["heights"]} m up, wanted {wants}')
        else:
            print(f'turrets, {name}: marker and centroid {want["heights"][0]} m up')
        if got[-3] != '':
            bad.append(f'turrets, {name}: refused: {got[-3]}')
        if {k: got[-2][k] for k in ('size', 'sha256')} != want['gamez'] or got[-2]['name'] != 'c1gamez.zbd':
            bad.append(f'turrets, {name}: the gamez.zbd download ({got[-2]}) isn\'t the code\'s ({want["gamez"]})')
        if {k: got[-1][k] for k in ('size', 'sha256')} != want['reader'] or got[-1]['name'] != 'reader.zbd':
            bad.append(f'turrets, {name}: the reader.zbd download ({got[-1]}) isn\'t the code\'s ({want["reader"]})')
    if 'can\'t go below its gun' not in low[-1] or not low[-1].endswith('Nothing was changed.'):
        bad.append(f'turrets, the marker below the gun: the page said {low[-1]!r}')
    said = refused[-1]
    if 'none named "nothere" and a number' not in said or not said.endswith('Nothing was changed.'):
        bad.append(f'turrets, a building not there: the page said {said!r}')
    return bad


TURRET_BREAKS = [
    "      inp.node.addEventListener('change', fromBuilding);\n",
    "          x.addEventListener('click', function () { inp.slits.splice(inp.slits.indexOf(row), 1); tr.remove(); });\n",
    "      if (guns.length) turretStep(out);\n",
    "      guns = guns.concat(report.turrets.map(function (t) { return turretEntry(t, weapon, rate, burst.length ? burst : null, null); }));\n",
    # the arm's box: not read, not ticked for the towers, offered for any building
    ("inp.at(), marker, inp.arm.checked);", "inp.at(), marker, false);"),
    ("arm.checked = known; armRow.hidden = !known;", "arm.checked = false; armRow.hidden = !known;"),
    ("arm.checked = known; armRow.hidden = !known;", "arm.checked = known; armRow.hidden = false;"),
    # the page's marker field not read
    ("      var marker = value(inp.marker) ? numberIn(inp.marker, 'Target marker height') : null;\n",
     "      var marker = null;\n"),
]


# c1 with a copied bulldog, by the page's code; then the --skin runs' downloads the same way.
SKIN_WANT = r"""
const fs = require('fs'), path = require('path'), crypto = require('crypto');
const [web, c1, mine, picks] = process.argv.slice(1);
const Z = require(path.join(web, 'gamez-zbd.js')), E = require(path.join(web, 'gamez-edit.js'));
Z.load(fs.readFileSync(path.join(web, 'mech3ax-gamez.wasm'))).then((z) => {
  const w = E.worldFromFiles(z.unpack(new Uint8Array(fs.readFileSync(c1))));
  E.copyNode(w, w.nodes.findIndex((n) => n.name === 'bulldog' && !n.parent_indices.length), 'myrmidon');
  fs.writeFileSync(mine, z.pack(E.worldToFiles(w)));
  process.stdout.write(JSON.stringify(JSON.parse(picks).map(([textures, start]) => {
    const v = E.worldFromFiles(z.unpack(new Uint8Array(fs.readFileSync(mine)))), known = E.recognize(v);
    const r = E.ownTextures(v, 'myrmidon', textures, start), b = z.pack(E.worldToFiles(v));
    return { gamez: { size: b.length, sha256: crypto.createHash('sha256').update(b).digest('hex') }, names: r.pictures.map((p) => p.new),
      text: E.picturesText(r.pictures, known), rows: E.manifestRows(r.pictures), steps: E.pictureSteps(r.pictures, known) };
  })));
}).catch((e) => { console.error(e); process.exit(1); });
"""


def skin_runs(node, port, url, want):
    """The textures' edit as a modder does it; `want` is SKIN_WANT's, from the untouched code."""
    start = [['open'], ['drop', '/worlds/myrmidon.zbd', 'gamez.zbd'], ['set', 'ge-op', 'skin']]
    end = [['go'], ['pictures'], ['last', 'Download pictures.txt'], ['download']]
    plain = run(node, port, url, start + [['skin'], ['set', 'ge-vehicle', 'apc'], ['skin'], ['set', 'ge-vehicle', 'myrmidon'], ['skin']] + end +
                [['set', 'ge-op', 'skin'], ['set', 'ge-vehicle', 'myrmidon'], ['skin'], ['start_over'], ['drop', '/worlds/myrmidon.zbd', 'gamez.zbd'], ['edit', 'copy', OTHER], ['pictures']])
    more = run(node, port, url, start + [['tick', 'tanktrak', 'true'], ['tick', 'bulldog02', 'false'], ['set', 'ge-start', 'desert_']] + end)
    refused = run(node, port, url, start + [['set', 'ge-start', 'rockcliff'], ['go'], ['set', 'ge-start', 'myrmidon']] +
                  [['tick', t, 'false'] for t in ('bulldog01', 'bulldog02', 'bulldog03')] + [['go'], ['pictures']])
    bad = [f'skin: {g["error"]}' for got in (plain, more, refused) for g in got if isinstance(g, dict) and 'error' in g]
    if bad:
        return bad

    def need(ok, what):
        if not ok:
            bad.append('skin: ' + what)
    form, apc, again = plain[3], plain[5], plain[7]
    ticked = [b[0] for b in form['boxes'] if b[1]]
    need(form['vehicle'] == 'myrmidon' and form['start'] == 'myrmidon' and 'bulldog' in form['vehicles'], f'the form starts as {form}')
    need(ticked == ['bulldog01', 'bulldog02', 'bulldog03'] and form == again, f'ticked at the start: {ticked}')
    need(form['boxes'][1][3] == ' bulldog02, 32 by 32, on the vehicle and its wreck. Also on bulldog', f'a box says {form["boxes"][1][3]!r}')
    need(apc['start'] == 'apc_n' and [b[0] for b in apc['boxes'] if b[1]] == ['apc01'], f'the apc picked: {apc}')
    own = [b for b in plain[14]['boxes'] if b[0].startswith('myrmidon')]
    need(len(own) == 3 and all(b[2] and not b[1] and 'Already its own' in b[3] for b in own), f'the boxes after the edit: {own}')
    need(plain[18] is None, 'the pictures\' steps are back after Start over and another edit')
    for name, got, w in (('as it comes', plain[8:12], want[0]), ('with its own picks', more[6:10], want[1])):
        said, page, text, zbd = got
        need(not said, f'{name}: refused: {said}')
        need({k: zbd[k] for k in ('size', 'sha256')} == w['gamez'], f'{name}: the gamez.zbd isn\'t the code\'s')
        need(text == {'name': 'pictures.txt', 'text': w['text']}, f'{name}: pictures.txt isn\'t the code\'s')
        need(page and page['rows'].strip() == w['rows'].strip() and page['steps'] == w['steps'] and
             any('red and green' in n for n in page['notes']), f'{name}: the steps on the page aren\'t the code\'s')
    need('already has pictures named rockcliff' in refused[4] and refused[4].endswith('Nothing was changed.'), f'rockcliff: {refused[4]!r}')
    need('Pick at least one' in refused[9] and refused[9].endswith('Nothing was changed.') and refused[10] is None, f'nothing ticked: {refused[9]!r}')
    return bad


SKIN_BREAKS = [
    ("      if (names.length) sel.value = names[names.length - 1];\n", "\n"),
    ("      sel.addEventListener('change', fill);\n      fill();\n    }\n\n    function skinStep", "      fill();\n    }\n\n    function skinStep"),
    ("cb.checked = t.tick;", "cb.checked = false;"),
    ("cb.disabled = !n || t.cycles;", ""),
    ("inp.ticks.filter(function (c) { return c.checked; })", "inp.ticks.filter(function (c) { return !c.disabled; })"),
    (", value(inp.start));\n          pictures", ", null);\n          pictures"),
    ("      if (pictures.length) skinStep(out);\n", "\n"),
    ("guns = []; pictures = [];", "guns = [];"),
]


def find_chrome(given):
    for c in ([given] if given else []) + list(CHROMES):
        p = shutil.which(c) or (c if Path(c).is_file() else None)
        if p:
            return p
    return None


def find_node():
    """A node command that has WebSocket (Node 22, or 20.10 with its flag), or None."""
    for cmd in (['node'], ['node', '--experimental-websocket']):
        try:
            r = subprocess.run(cmd + ['-e', 'process.exit(typeof WebSocket === "function" ? 0 : 1)'],
                               capture_output=True, timeout=60)
        except OSError:
            return None
        if r.returncode == 0:
            return cmd
    return None


class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *a):
        pass


def serve(root):
    server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(Quiet, directory=str(root)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server


def start_chrome(chrome, profile):
    """A headless Chrome with its own profile; (process, its debugging port)."""
    proc = subprocess.Popen([chrome, '--headless=new', '--disable-gpu', '--mute-audio', '--no-first-run',
                             '--no-default-browser-check', '--disable-extensions', '--remote-debugging-port=0',
                             f'--user-data-dir={profile}', 'about:blank'],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    port_file = Path(profile) / 'DevToolsActivePort'
    for _ in range(300):
        if port_file.is_file() and port_file.read_text().strip():
            return proc, port_file.read_text().split()[0]
        if proc.poll() is not None:
            break
        time.sleep(0.1)
    proc.terminate()
    raise RuntimeError('Chrome didn\'t start')


def run(node, port, url, steps):
    r = subprocess.run(node + ['-e', DRIVER, port, url], input=json.dumps(steps), capture_output=True, text=True,
                       timeout=900)
    if r.returncode:
        raise RuntimeError(f'the driver failed: {r.stderr.strip()[-400:]}')
    return json.loads(r.stdout)


def runs(node, port, url, t1_path):
    """The three runs on the page at `url`; the failures, as a list, and the downloads."""
    fresh = run(node, port, url, [['open'], ['snapshot'], ['drop', '/worlds/t1.zbd', 'gamez.zbd'], ['snapshot'],
                                  ['edit', 'copy', COPY], ['download']])
    report = run(node, port, url, [['open'], ['drop', '/worlds/t1-bullets.zbd', 'gamez.zbd'], ['edit', 'copy', OTHER],
                                   ['download'], ['start_over'], ['snapshot'], ['drop', '/worlds/t1.zbd', 'gamez.zbd'],
                                   ['snapshot'], ['edit', 'copy', COPY], ['download']])
    box = run(node, port, url, [['open'], ['pick', str(t1_path)], ['snapshot'], ['edit', 'bullets'], ['download'],
                                ['start_over'], ['snapshot'], ['pick', str(t1_path)], ['snapshot'],
                                ['edit', 'copy', COPY], ['download']])
    bad = []
    for name, got in (('fresh', fresh), ('after an edited t1', report), ('with the file box', box)):
        errors = [g['error'] for g in got if isinstance(g, dict) and 'error' in g]
        if errors:
            bad.append(f'{name}: {errors[0]}')
    if bad:
        return bad, {}
    opened, loaded, want = fresh[1], fresh[3], fresh[5]
    if want['name'] != 't1gamez.zbd':
        bad.append(f'fresh: the download is named {want["name"]}, wanted t1gamez.zbd')

    def same_page(run_name, what, got, wanted):
        for k in ('html', 'op', 'input'):
            a, b = str(got[k]), str(wanted[k])
            if a != b:
                at = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
                bad.append(f'{run_name}: the page {what} isn\'t as a fresh one ({k}: '
                           f'{a[max(0, at - 30):at + 50]!r} against {b[max(0, at - 30):at + 50]!r})')
                return

    same_page('after an edited t1', 'after Start over', report[5], opened)
    same_page('after an edited t1', 'with t1 dropped after Start over', report[7], loaded)
    same_page('with the file box', 'with t1 chosen', box[2], loaded)
    same_page('with the file box', 'after Start over', box[6], opened)
    same_page('with the file box', 'with t1 chosen again', box[8], loaded)
    for run_name, got in (('after an edited t1', report[9]), ('with the file box', box[10])):
        if got != want:
            bad.append(f'{run_name}: the download after Start over is {got["size"]} bytes, sha256 '
                       f'{got["sha256"][:16]}, and a fresh page\'s {want["size"]}, {want["sha256"][:16]}')
    return bad, {'fresh': want, 'after an edited t1': report[9], 'with the file box': box[10],
                 'before Start over (edited t1)': report[3], 'before Start over (file box)': box[4]}


BREAKS = [
    ("      entries = []; said = ''; lastOp = 'look';\n      reset();", "      reset();"),
    ("lastOp = 'look';\n", "\n"),
    ("take(Array.prototype.slice.call(input.files)); input.value = '';", "take(Array.prototype.slice.call(input.files));"),
]


def turret_main(argv, game, chrome, node, tmp):
    shutil.copyfile(game / 'zbd' / 'c1' / 'gamez.zbd', tmp / 'worlds' / 'c1.zbd')
    shutil.copyfile(game / 'zbd' / 'reader.zbd', tmp / 'worlds' / 'reader.zbd')
    skin = '--skin' in argv
    if not skin:  # the towers already made turrets, their arms still
        subprocess.run(['node', '-e', TURRET_WANT, str(WEB), str(tmp / 'worlds' / 'c1.zbd'), str(tmp / 'worlds' /
            'reader.zbd'),
                        'lastower', 'null', 'null', '', str(tmp / 'worlds' / 'still.zbd')], check=True,
                            capture_output=True, timeout=600)
    if skin:
        r = subprocess.run(['node', '-e', SKIN_WANT, str(WEB), str(tmp / 'worlds' / 'c1.zbd'), str(tmp / 'worlds' / 'myrmidon.zbd'),
                            json.dumps([[None, None], [['bulldog01', 'bulldog03', 'tanktrak'], 'desert_']])],
                           capture_output=True, text=True, timeout=600)
        if r.returncode:
            print(f'FAIL the page\'s code: {r.stderr.strip()[-300:]}')
            return 1
        want = json.loads(r.stdout)
    server = serve(tmp)
    proc, port = start_chrome(chrome, tmp / 'profile')
    try:
        def page(folder, src=None):
            d = tmp / folder
            d.mkdir()
            for f in PAGE_FILES + ('reader-zbd.js', 'stock-diff.js', 'turret-edit.js'):
                shutil.copyfile(WEB / f, d / f)
            if src is not None:
                (d / 'gamez-edit.js').write_text(src)
            return f'http://127.0.0.1:{server.server_address[1]}/{folder}/index.html'

        def go(url):
            return skin_runs(node, port, url, want) if skin else turret_runs(node, port, url, game)

        bad = go(page('web'))
        for f in bad:
            print('FAIL', f)
        ok = 'rbunk, a changed slit table, a raised marker, the towers with and without their arms and two refusals: the downloads are the code\'s'
        if skin:
            ok = f'{want[0]["names"]} and {want[1]["names"]}, two refusals: the downloads are the code\'s'
        print(f'{"skin" if skin else "turrets"}: {ok if not bad else f"{len(bad)} failures"}')
        if bad or '--no-breaks' in argv:
            return 1 if bad else 0
        missed, src = [], (WEB / 'gamez-edit.js').read_text()
        for k, old in enumerate(SKIN_BREAKS if skin else TURRET_BREAKS):
            old, new = old if isinstance(old, tuple) else (old, '\n')
            assert src.count(old) == 1, old
            caught = go(page(f'tbreak{k}', src.replace(old, new)))
            print(f'break {old.strip()[:60]!r}: {"caught, " + str(len(caught)) + " failing" if caught else "MISSED"}')
            if not caught:
                missed.append(old.strip()[:60])
        print(f'breaks: {"all caught" if not missed else "missed " + "; ".join(missed)}')
        return 1 if missed else 0
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=20)
        except subprocess.TimeoutExpired:
            proc.kill()
        server.shutdown()


def main(argv):
    def arg(name, default=None):
        return argv[argv.index(name) + 1] if name in argv else default
    game = Path(arg('--game', str(HERE.parents[1] / 'game' / 'mw3-1.2')))
    t1 = game / 'zbd' / 't1' / 'gamez.zbd'
    if '--turrets' in argv or '--skin' in argv:
        t1 = game / 'zbd' / 'c1' / 'gamez.zbd'
    chrome, node = find_chrome(arg('--chrome')), find_node()
    for missing, what in ((not t1.is_file(), f'no {t1}'), (not chrome, 'no Chrome or Chromium'),
                          (not node, 'no Node with WebSocket (20.10 or later)')):
        if missing:
            print(f'{what}: the page test was skipped')
            return 0
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        (tmp / 'worlds').mkdir()
        if '--turrets' in argv or '--skin' in argv:
            return turret_main(argv, game, chrome, node, tmp)
        shutil.copyfile(t1, tmp / 'worlds' / 't1.zbd')
        r = subprocess.run(['node', '-e', EDITED, str(WEB), str(t1), str(tmp / 'worlds' / 't1-bullets.zbd')],
                           capture_output=True, text=True, timeout=600)
        if r.returncode:
            print(f'FAIL the edited t1 couldn\'t be made: {r.stderr.strip()[-300:]}')
            return 1
        server = serve(tmp)
        proc, port = start_chrome(chrome, tmp / 'profile')
        try:
            def page(folder):
                return f'http://127.0.0.1:{server.server_address[1]}/{folder}/index.html'

            def copy_web(folder, src=None):
                d = tmp / folder
                d.mkdir()
                for f in PAGE_FILES:
                    shutil.copyfile(WEB / f, d / f)
                if src is not None:
                    (d / 'gamez-edit.js').write_text(src)

            copy_web('web')
            bad, got = runs(node, port, page('web'), tmp / 'worlds' / 't1.zbd')
            for k, v in got.items():
                print(f'{k}: {v["name"]}, {v["size"]} bytes, sha256 {v["sha256"][:16]}')
            for f in bad:
                print('FAIL', f)
            print(f'3 runs: {"all pass, Start over gives a fresh page" if not bad else f"{len(bad)} failures"}')
            if bad or '--no-breaks' in argv:
                return 1 if bad else 0
            missed = []
            src = (WEB / 'gamez-edit.js').read_text()
            for k, (old, new) in enumerate(BREAKS):
                assert src.count(old) == 1, old
                copy_web(f'break{k}', src.replace(old, new))
                caught, _ = runs(node, port, page(f'break{k}'), tmp / 'worlds' / 't1.zbd')
                print(f'break {old.strip()[:60]!r}: {"caught, " + str(len(caught)) + " failing" if caught else "MISSED"}')
                for f in caught:
                    print('   ', f[:300])
                if not caught:
                    missed.append(old.strip()[:60])
            print(f'breaks: {"all caught" if not missed else "missed " + "; ".join(missed)}')
            return 1 if missed else 0
        finally:
            proc.terminate()
            try:
                proc.wait(timeout=20)
            except subprocess.TimeoutExpired:
                proc.kill()
            server.shutdown()


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
