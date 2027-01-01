#!/usr/bin/env python3
"""Builds the release zip from this source: the stand-in, built with mingw and checked against the hash that was tested
on real games, under a name a paste can't put over the game's own DLL.

    python tools/weapon-patch/package/make_zip.py <version> [--out DIR]
"""
import argparse
import hashlib
import re
import sys
import tempfile
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOOLS = HERE.parent
sys.path.insert(0, str(TOOLS))
import proxy_install as pi  # noqa: E402

# The DLL every real run has used. A different hash means a new DLL, whose testing starts again.
DLL_SHA256 = 'a3480d52401944e5737459b982bb59d6b42d6a62ac8f61976dedbe82c7cba4ee'
DLL_SIZE = 29696


def crlf(data):
    return data.replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')


def settings_sections(text):
    """The shipped settings file's sections, {word: its lines}: from '# WORD: ...' to the setting's own line, '# WORD'
    or '# WORD <value>'. install.cmd adds each to a kept file that lacks its word. The words must be the ones the
    stand-in knows, and none may hold another (install.cmd looks for each with findstr)."""
    lines = text.replace('\r\n', '\n').split('\n')
    sections, i = {}, 0
    while i < len(lines):
        start = re.fullmatch(r'# ([A-Z_]+): .*', lines[i])
        if not start:
            i += 1
            continue
        word = start.group(1)
        for j in range(i + 1, len(lines)):
            if re.fullmatch(rf'# {word}( .*)?', lines[j]):
                break
        else:
            raise SystemExit(f'weapon-patch-settings.txt: the {word} section has no "# {word}" line')
        if word in sections:
            raise SystemExit(f'weapon-patch-settings.txt: {word} is there twice')
        sections[word] = lines[i:j + 1]
        i = j + 1
    known = re.search(r'names\[SET_COUNT\] = \{([A-Z_",\s]+)\}', (TOOLS / 'proxy' / 'iforce2_proxy.c').read_text())
    known = known and [w.strip(' "\n') for w in known.group(1).split(',')]
    if not known or sorted(sections) != sorted(known):
        raise SystemExit(f'weapon-patch-settings.txt has sections for {sorted(sections)}, the stand-in knows {known}')
    for a in sections:
        for b in sections:
            if a != b and a in b:
                raise SystemExit(f'{a} is part of {b}, so install.cmd would take one for the other')
    return sections


def make(version, out_dir):
    with tempfile.TemporaryDirectory(dir=out_dir) as folder:
        dll_path = Path(folder) / 'IFORCE2.dll'
        pi.build(dll_path)
        dll = dll_path.read_bytes()
    digest = hashlib.sha256(dll).hexdigest()
    if digest != DLL_SHA256 or len(dll) != DLL_SIZE:
        raise SystemExit(f'the built DLL is {len(dll)} bytes, sha256 {digest}: not the tested one, {DLL_SHA256}')
    if digest not in (HERE / 'install.cmd').read_text():  # so the next release's install.cmd updates this one
        raise SystemExit(f'install.cmd does not list {digest} among the released stand-ins')
    files = {'HOW-TO-INSTALL.txt': crlf((HERE / 'HOW-TO-INSTALL.txt').read_bytes()),
             'install.cmd': crlf((HERE / 'install.cmd').read_bytes()),
             'restore.cmd': crlf((HERE / 'restore.cmd').read_bytes()),
             'install-files/IFORCE2-standin.dll': dll,
             'install-files/weapon-rows.txt': crlf((TOOLS / 'rows-plain-ppc.txt').read_bytes()),
             'install-files/weapon-patch-settings.txt': crlf((HERE / 'weapon-patch-settings.txt').read_bytes()),
             **{f'install-files/settings/{word}.txt': '\r\n'.join(lines + ['']).encode('ascii')
                for word, lines in settings_sections((HERE / 'weapon-patch-settings.txt').read_text()).items()},
             'README.md': (TOOLS / 'README.md').read_bytes(),
             'WRITEUP.md': (TOOLS / 'WRITEUP.md').read_bytes(),
             'tools/proxy_install.py': (TOOLS / 'proxy_install.py').read_bytes(),
             'tools/patch_weapons.py': (TOOLS / 'patch_weapons.py').read_bytes(),
             'tools/rows-plain-ppc.txt': (TOOLS / 'rows-plain-ppc.txt').read_bytes(),
             'tools/proxy/iforce2_proxy.c': (TOOLS / 'proxy' / 'iforce2_proxy.c').read_bytes(),
             'tools/proxy/iforce2_proxy.def': (TOOLS / 'proxy' / 'iforce2_proxy.def').read_bytes()}
    path = out_dir / f'mw3-weapon-patch-{version}.zip'
    with zipfile.ZipFile(path, 'x', zipfile.ZIP_DEFLATED) as z:
        for name, data in files.items():
            info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))  # the same zip from the same source
            info.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(info, data)
    return path


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('version')
    parser.add_argument('--out', type=Path, default=Path('.'))
    args = parser.parse_args()
    path = make(args.version, args.out)
    print(path, hashlib.sha256(path.read_bytes()).hexdigest())


if __name__ == '__main__':
    main()
