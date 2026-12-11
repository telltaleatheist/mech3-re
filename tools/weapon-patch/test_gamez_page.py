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

    python3 tools/weapon-patch/test_gamez_page.py [--game GAME] [--chrome PROGRAM] [--no-breaks]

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
    async start_over() { await js(`${button('Start over')}.click()`); return 'started over'; },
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


def main(argv):
    def arg(name, default=None):
        return argv[argv.index(name) + 1] if name in argv else default
    game = Path(arg('--game', str(HERE.parents[1] / 'game' / 'mw3-1.2')))
    t1 = game / 'zbd' / 't1' / 'gamez.zbd'
    chrome, node = find_chrome(arg('--chrome')), find_node()
    for missing, what in ((not t1.is_file(), f'no {t1}'), (not chrome, 'no Chrome or Chromium'),
                          (not node, 'no Node with WebSocket (20.10 or later)')):
        if missing:
            print(f'{what}: the page test was skipped')
            return 0
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        (tmp / 'worlds').mkdir()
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
