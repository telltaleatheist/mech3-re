#!/usr/bin/env python3
"""The page's "Make a new vehicle" (web/index.html with web/vehicle-edit.js) in a headless Chrome, used as its how-to
says: c4b's gamez.zbd and anim.zbd and the game's reader.zbd dropped, a bulldog copied with its own name, health and
weapon, the same made in t1 with nothing but the name typed and the game's reader.zbd dropped once more by mistake,
the lines for t1's mission 4 read, and c4bt1myrmidon.zip downloaded (the zip is named after its worlds and vehicles). Every file in the zip must be the bytes edit_vehicle.py gives for the same (the gamez.zbd
packed by the page's wasm). Then what the form says: a refusal in words with nothing changed, no weapon box for an
unarmed vehicle, the warning at a beam weapon, and a page as new after "Start over".

    python3 tools/weapon-patch/test_vehicle_page.py [--game GAME] [--chrome PROGRAM] [--no-breaks]

Then steps of the page are switched off in turn and the run must catch each. Needs what test_gamez_page.py needs, and
says so and passes without it. Nothing is shown on the screen; every file goes to a temporary folder.
"""
import hashlib
import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE))
import check_gamez  # noqa: E402
import edit_gamez  # noqa: E402
import edit_vehicle as V  # noqa: E402
import test_gamez_page as P  # noqa: E402
from test_vehicle_bind import PACK  # noqa: E402
from test_vehicle_edit import UNPACK  # noqa: E402

# Argv: the debugging port, the page's URL; stdin: an async function's body, run in the page; stdout: its result.
DRIVER = r'''
const [port, url] = process.argv.slice(1), base = 'http://127.0.0.1:' + port;
(async () => {
  const target = await (await fetch(base + '/json/new?about:blank', { method: 'PUT' })).json();
  const ws = new WebSocket(target.webSocketDebuggerUrl);
  await new Promise((r, j) => { ws.onopen = r; ws.onerror = j; });
  let id = 0; const waiting = new Map();
  ws.onmessage = (e) => { const m = JSON.parse(e.data); if (waiting.has(m.id)) waiting.get(m.id)(m); };
  const send = (method, params = {}) => new Promise((r) => { waiting.set(++id, r); ws.send(JSON.stringify({ id, method, params })); });
  const js = async (e) => {
    const r = await send('Runtime.evaluate', { expression: e, awaitPromise: true, returnByValue: true });
    return r.result.exceptionDetails ? { error: JSON.stringify(r.result.exceptionDetails).slice(0, 600) } : r.result.result.value;
  };
  await send('Page.navigate', { url });
  for (let t = 0; t < 300 && !(await js(`document.readyState === 'complete' && !!document.getElementById('ve-files')`)); t++) await new Promise((r) => setTimeout(r, 100));
  const out = await js('(async () => {' + require('fs').readFileSync(0, 'utf8') + '})()');
  await fetch(base + '/json/close/' + target.id);
  ws.close();
  process.stdout.write(JSON.stringify(out));
})().catch((e) => { console.error(e); process.exit(1); });
'''

STEPS = r'''
const box = document.getElementById('vehicle-edit'), $ = (id) => document.getElementById(id), out = {};
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
let saved = null;
HTMLAnchorElement.prototype.click = function () { const name = this.download; fetch(this.href).then((r) => r.arrayBuffer()).then((b) => { saved = [name, new Uint8Array(b)]; }); };
const drop = async (...files) => {
  const dt = new DataTransfer();
  for (const [src, name] of files) dt.items.add(new File([await (await fetch('/worlds/' + src)).blob()], name));
  box.dispatchEvent(new DragEvent('drop', { dataTransfer: dt, bubbles: true, cancelable: true }));
  for (let t = 0; t < 600; t++) { await sleep(100); if (!/Reading/.test(box.querySelector('.wc-status').textContent)) return; }
};
const set = (id, v) => { $(id).value = v; $(id).dispatchEvent(new Event('input', { bubbles: true })); $(id).dispatchEvent(new Event('change', { bubbles: true })); };
const press = (label) => { const b = Array.from(box.querySelectorAll('button')).find((x) => x.textContent === label); if (!b) throw new Error('no button ' + label); b.click(); };
const refused = () => (box.querySelector('.ge-refused') || {}).textContent || '';
const hint = (id) => $(id).nextSibling.textContent;
out.fresh = box.innerHTML;
await drop(['c4b-gamez.zbd', 'gamez.zbd'], ['c4b-anim.zbd', 'anim.zbd']);
out.needed = box.querySelector('.ge-work').textContent;
await drop(['reader.zbd', 'reader.zbd']);
out.world = box.querySelector('.ge-world').textContent;
out.sources = Array.from($('ve-source').options).map((o) => o.value);
set('ve-source', 'ttruck'); out.unarmed = $('ve-weapon').parentNode.hidden && getComputedStyle($('ve-weapon').parentNode).display === 'none';
set('ve-source', 'bulldog'); out.armed = !$('ve-weapon').parentNode.hidden;
set('ve-weapon', 'ERLaser_Large'); out.beam = hint('ve-weapon');
set('ve-weapon', 'AC5'); out.nobeam = hint('ve-weapon');
set('ve-name', 'my_tank'); set('ve-shown', 'Myrmidon II'); set('ve-health', '44.5');
press('Make this vehicle'); out.refused = refused(); out.kept = $('ve-health').value;
set('ve-health', 'lots'); set('ve-name', 'myrmidon'); press('Make this vehicle'); out.nohealth = refused();
set('ve-health', '44.5'); press('Make this vehicle'); out.first = refused();
await drop(['c4b-readerm4.zbd', 'readerm4.zbd']); out.nospot = box.querySelector('.ve-mission').textContent;
const download = async () => {
  saved = null; press('Download the changed files');
  for (let t = 0; t < 600 && !saved; t++) await sleep(100);
  return saved && saved[0];
};
out.one = await download();
press('Make it in another world');
await drop(['t1-readerm4.zbd', 'readerm4.zbd']); out.early = box.querySelector('.wc-status').textContent;
await drop(['t1-gamez.zbd', 'gamez.zbd'], ['t1-anim.zbd', 'anim.zbd'], ['reader.zbd', 'reader.zbd']);
out.again = box.querySelector('.wc-status').textContent;
out.name = $('ve-name').value; out.stays = hint('ve-health');
press('Make this vehicle'); out.second = refused();
await drop(['t1-readerm4.zbd', 'readerm4.zbd']);
out.spots = Array.from($('ve-beside').options).map((o) => o.value); out.beside = $('ve-beside').value;
out.paste = [$('ve-paste').value]; set('ve-beside', 'apc_01'); out.paste.push($('ve-paste').value);
out.zip = await download();
if (saved) {
  const b = saved[1], v = new DataView(b.buffer); out.files = {};
  for (let at = 0; v.getUint32(at, true) === 0x04034b50;) {
    const n = v.getUint32(at + 22, true), k = v.getUint16(at + 26, true), name = new TextDecoder().decode(b.slice(at + 30, at + 30 + k));
    const data = b.slice(at + 30 + k, at + 30 + k + n);
    out.files[name] = Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256', data))).map((x) => x.toString(16).padStart(2, '0')).join('');
    if (/txt$/.test(name)) out.text = new TextDecoder().decode(data);
    at += 30 + k + n;
  }
}
set('ve-name', 'patton'); press('Make this vehicle'); out.third = refused(); out.two = await download();
press('Start over'); out.after = box.innerHTML;
await drop(['c4b-gamez.zbd', 'gamez.zbd'], ['c4b-anim.zbd', 'anim.zbd'], ['reader.zbd', 'reader.zbd']);
set('ve-name', 'patton'); press('Make this vehicle'); out.fourth = await download();
return out;
'''


def wanted(game, tmp):
    """The zip's files as edit_vehicle.py gives them: {name: sha256}, and the words."""
    reader, out, words = (game / 'zbd' / 'reader.zbd').read_bytes(), {}, []
    for w, more in (('c4b', ('Myrmidon II', 44.5, 'AC5')), ('t1', (None, None, None))):
        d = tmp / f'want-{w}'
        subprocess.run(['node', '-e', UNPACK, str(HERE / 'web'), str(game / 'zbd' / w / 'gamez.zbd'), str(d)], check=True)
        world = edit_gamez.world_from_files(check_gamez.read_files(d))
        r = V.make_vehicle(world, w, (game / 'zbd' / w / 'anim.zbd').read_bytes(), reader, 'bulldog', 'myrmidon', *more)
        reader = r['reader']
        words.append(r['text'])
        for f, text in edit_gamez.world_to_files(world).items():
            (d / f).write_text(text)
        subprocess.run(['node', '-e', PACK, str(HERE / 'web'), str(d), str(d / 'gamez.zbd')], check=True)
        out[f'zbd/{w}/gamez.zbd'], out[f'zbd/{w}/anim.zbd'] = (d / 'gamez.zbd').read_bytes(), r['anim']
    m = (game / 'zbd' / 't1' / 'readerm4.zbd').read_bytes()
    paste = [V.mission_entry(m, reader, 'myrmidon', v)['paste'] for v in ('bulldog_01', 'apc_01')]
    out['zbd/reader.zbd'] = reader
    out['what-was-changed.txt'] = '\n'.join(words).encode()
    return {k: hashlib.sha256(v).hexdigest() for k, v in out.items()}, paste


def judge(got, want, paste):
    if not isinstance(got, dict) or 'error' in got:
        return [f'the page failed: {got}']
    bad = []

    def need(ok, what):
        if not ok:
            bad.append(what)
    need('Still needed: reader.zbd.' in got['needed'], f'with two files it said {got["needed"]!r}')
    need(got['world'] == 'This is the c4b world.', f'the world: {got["world"]}')
    need(got['sources'] == ['ttruck', 'bulldog', 'harasser', 'striker', 'apc'], f'to copy: {got["sources"]}')
    need(got['unarmed'] and got['armed'], 'the weapon box for a ttruck or a bulldog')
    need('weapon patch 1.7.0' in got['beam'] and not got['nobeam'], f'the beam warning: {got["beam"]!r}, {got["nobeam"]!r}')
    need('nothing was changed' in got['refused'] and 'no _' in got['refused'] and got['kept'] == '44.5',
         f'my_tank: {got["refused"]!r}, the health box then {got["kept"]!r}')
    need('health is a number' in got['nohealth'], f'a health of "lots": {got["nohealth"]!r}')
    need(not got['first'] and not got['second'], f'refused: {got["first"]} {got["second"]}')
    need('already has your changed reader.zbd' in got['again'], f'the game\'s reader.zbd again: {got["again"]!r}')
    need(got['name'] == 'myrmidon' and '44.5' in got['stays'], f'in t1: {got["name"]!r}, {got["stays"]!r}')
    need('no vehicle whose route' in got['nospot'], f'a mission with no vehicles: {got["nospot"]!r}')
    need('Make the vehicle first' in got['early'], f'a mission before the vehicle: {got["early"]!r}')
    need(got['spots'] == ['apc_01', 'bulldog_01'] and got['beside'] == 'bulldog_01', f'beside: {got["spots"]}, {got["beside"]}')
    need(got['paste'] == paste, f'the lines to paste: {[x[:80] for x in got["paste"]]}')
    zips = [got.get(k) for k in ('one', 'zip', 'two', 'fourth')]
    need(zips == ['c4bmyrmidon.zip', 'c4bt1myrmidon.zip', 'c4bt1myrmidon-patton.zip', 'c4bpatton.zip'] and not got['third'],
         f'the downloads: {zips} {got["third"]}')
    files = got.get('files', {})
    need(files == want, 'the zip isn\'t edit_vehicle.py\'s: ' + ', '.join(sorted(k for k in set(files) | set(want)
                                                                               if files.get(k) != want.get(k))))
    need(got['fresh'] == got['after'], 'after Start over the page isn\'t as new')
    return bad


BREAKS = [
    ('the game\'s reader.zbd replaces the changed one', "if (kind === 'reader' && texts.length) {", 'if (false) {'),
    ('the health isn\'t given on', "health: keep.health === '' ? null : Number(keep.health)", 'health: null'),
    ('the lines don\'t follow the vehicle picked', "beside.addEventListener('change', show);", ''),
    ('the weapon box stays', 'gun.parentNode.hidden = !t.weapon;', ''),
    ('Start over keeps what was made', 'made = {}; texts = []; names = []; keep = {};', ''),
    ('Start over keeps the zip\'s vehicle', 'names = []; keep = {}; }', 'keep = {}; }'),
    ('the zip named after its last world', ".sort().join('') + names", ".sort().slice(-1).join('') + names"),
]


def main(argv):
    def arg(name):
        return argv[argv.index(name) + 1] if name in argv else None
    game = Path(arg('--game') or HERE.parents[1] / 'game' / 'mw3-1.2')
    chrome, node = P.find_chrome(arg('--chrome')), P.find_node()
    for missing, what in ((not (game / 'zbd' / 't1' / 'gamez.zbd').is_file(), f'no {game}'), (not chrome, 'no Chrome'),
                          (not node, 'no Node with WebSocket')):
        if missing:
            print(f'{what}: skipped')
            return 0
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        tmp = Path(tmp)
        want, paste = wanted(game, tmp)
        root = tmp / 'root'
        shutil.copytree(HERE / 'web', root, ignore=shutil.ignore_patterns('site'))
        (root / 'worlds').mkdir()
        for w in ('c4b', 't1'):
            for f in ('gamez', 'anim'):
                shutil.copyfile(game / 'zbd' / w / f'{f}.zbd', root / 'worlds' / f'{w}-{f}.zbd')
        for w in ('c4b', 't1'):
            shutil.copyfile(game / 'zbd' / w / 'readerm4.zbd', root / 'worlds' / f'{w}-readerm4.zbd')
        shutil.copyfile(game / 'zbd' / 'reader.zbd', root / 'worlds' / 'reader.zbd')
        server = P.serve(root)
        proc, port = P.start_chrome(chrome, tmp / 'profile')
        try:
            def go(query):
                r = subprocess.run(node + ['-e', DRIVER, port, f'http://127.0.0.1:{server.server_address[1]}/index.html?{query}'],
                                   input=STEPS, capture_output=True, text=True, timeout=600)
                return json.loads(r.stdout) if r.returncode == 0 else {'error': r.stderr[-400:]}
            got = go('right')
            bad = judge(got, want, paste)
            for x in bad:
                print('FAIL', x)
            print(got.get('text', '') if isinstance(got, dict) else '')
            print(f'the page, {len(want)} files as the tool\'s: {"FAILED" if bad else "pass"}')
            if bad or '--no-breaks' in argv:
                return 1 if bad else 0
            js, missed = (HERE / 'web' / 'vehicle-edit.js').read_text(), 0
            for k, (what, a, b) in enumerate(BREAKS):
                assert js.count(a) == 1, a
                page = (HERE / 'web' / 'index.html').read_text()
                (root / f'broken{k}.js').write_text(js.replace(a, b))
                (root / 'index.html').write_text(page.replace('"vehicle-edit.js"', f'"broken{k}.js"'))
                bad = judge(go(f'break{k}'), want, paste)
                print(f'break, {what}: {"caught: " + bad[0][:160] if bad else "MISSED"}')
                missed += not bad
            return 1 if missed else 0
        finally:
            proc.terminate()
            proc.wait()
            server.shutdown()


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
