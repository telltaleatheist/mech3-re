"""The Windows packages and portable.txt (rekit/portable.h; docs/windows.md, Packaging): the usual zip, the one every
updater fetches, stays unmarked; <zip>-portable.zip, made from the same folder with portable.txt, is the portable one
for people; the Setup, made from the folder after, never has it. Released updaters fetch by exact name (games) or by a
name ending in -win64.zip (launchers up to 2.3.3, their own update), and none strips the mark, so the portable zip's
name must be neither. Read from the scripts as written; the PC build's zips and Setup are checked there.

    python3 -I tools/package/test_zip_portable.py
"""
import fnmatch
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
# This repo's scripts (the same test is in each repo, with its own paths).
PACKAGE = ROOT / 'tools' / 'windows' / 'package.cmd'
INSTALLER = ROOT / 'tools' / 'windows' / 'installer.iss'
MARK = ROOT / 'tools' / 'windows' / 'dist' / 'portable.txt'
MARK_SOURCE = r'tools\windows\dist\portable.txt'
BUILD = 'build-win'
SAMPLE_NAME = 'Mech3-v9.9.9-win64'  # %NAME% as a release names it
COMBINED = HERE / 'combined.cmd'  # None where there is none
OLD_NAMES = HERE / 'old_names.py'


def commands(path):
    """A .cmd file's lines that run, without rem lines and blank ones."""
    out = []
    for line in path.read_text(encoding='utf-8').splitlines():
        s = line.strip()
        if s and not re.match(r'(?i)rem(\s|$)', s) and not s.startswith('::'):
            out.append(s)
    return out


def inno_excluded(rel, patterns):
    """Inno Setup's Excludes on a path relative to the source folder: a pattern starting with a backslash matches the
    path's start, any other its end (whole parts, wildcards allowed); a matched folder takes all below it."""
    parts = rel.split('\\')
    for p in patterns:
        p = p.strip()
        if not p:
            continue
        anchored = p.startswith('\\')
        want = p.lstrip('\\').split('\\')
        spans = [0] if anchored else range(len(parts) - len(want) + 1)
        for at in spans:
            got = parts[at:at + len(want)]
            if len(got) == len(want) and all(fnmatch.fnmatch(g.lower(), w.lower()) for g, w in zip(got, want)):
                if anchored or at + len(want) == len(parts):
                    return True
    return False


def setup_files(iss, dist):
    """The package folder's files (relative, backslashed) the Setup installs from Source "{#Dist}\\*" lines."""
    took = set()
    for line in iss.read_text(encoding='utf-8').splitlines():
        m = re.match(r'\s*Source:\s*"\{#Dist\}\\\*"(.*)', line)
        if not m:
            one = re.match(r'\s*Source:\s*"\{#Dist\}\\([^"*]+)"; DestDir: "\{app\}"', line)  # the program's own line, last (BT-217)
            if one:
                took |= {f for f in dist if f in (('mw3.exe', 'mw3launcher.exe') if one.group(1) == '{#Program}' else (one.group(1),))}
            continue
        ex = re.search(r'Excludes:\s*"([^"]*)"', m.group(1))
        patterns = ex.group(1).split(',') if ex else []
        took |= {f for f in dist if not inno_excluded(f, patterns)}
    return took


def walk_package(cmd):
    """package.cmd in order: each zip made and whether the mark was in the folder then, and whether it was at ISCC."""
    marked, zips, at_setup = False, [], None
    copy_mark = re.compile(r'(?i)copy /y ' + re.escape(MARK_SOURCE) + r' "%DIST%\\portable\.txt" >nul \|\| exit /b 1')
    del_mark = re.compile(r'(?i)del "%DIST%\\portable\.txt" \|\| exit /b 1')
    make_zip = re.compile(r'(?i)tar -a -c -f "' + re.escape(BUILD) + r'\\dist\\([^"]+)"')
    for c in cmd:
        if copy_mark.fullmatch(c):
            marked = True
        elif del_mark.fullmatch(c):
            marked = False
        elif (m := make_zip.match(c)):
            zips.append((m.group(1), marked))
        elif '"%ISCC%"' in c and at_setup is None:
            at_setup = marked
    return zips, at_setup


def check_combined(bad):
    """Each usual zip combined.cmd copies has its portable zip copied from the same place, and no usual zip's pattern
    takes a portable one (Windows wildcards on long names)."""
    copies = [m.groups() for c in commands(COMBINED)
              for m in [re.search(r'(?i)copy /y "([^"]+)\\([^"\\]+)" "%OUT%\\"', c)] if m]
    usual = [(d, g) for d, g in copies if g.lower().endswith('-win64.zip')]
    portable = {(d, g) for d, g in copies if g.lower().endswith('-win64-portable.zip')}
    if not usual:
        bad.append('combined.cmd: no zip copied')
    for d, g in usual:
        if (d, g[:-len('.zip')] + '-portable.zip') not in portable:
            bad.append(f'combined.cmd: {g} is copied without its -portable.zip')
        sample = g.replace('*', 'v9.9.9')[:-len('.zip')] + '-portable.zip'
        if fnmatch.fnmatch(sample.lower(), g.lower()):
            bad.append(f'combined.cmd: {g} also takes the portable zip {sample}')


def check_old_names(bad):
    """old_names.py makes no old-name copy of a portable zip and its --check passes a release folder holding one."""
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        for n in ('Mech3-v9.9.9-win64.zip', 'Mech3-Setup-v9.9.9.exe', 'Mech3-v9.9.9-win64-portable.zip'):
            (folder / n).write_bytes(n.encode())
        run = lambda *a: subprocess.run([sys.executable, '-I', *map(str, a)], capture_output=True, text=True)
        made = run(OLD_NAMES, folder)
        sums = run(HERE / 'sums.py', folder)
        checked = run(OLD_NAMES, '--check', folder)
        names = sorted(p.name for p in folder.iterdir())
        if made.returncode or sums.returncode:
            bad.append(f'old_names.py/sums.py failed: {(made.stderr + sums.stderr).strip()[:200]}')
        if [n for n in names if 'portable' in n] != ['Mech3-v9.9.9-win64-portable.zip']:
            bad.append(f'old_names.py copied the portable zip: {names}')
        if checked.returncode:
            bad.append('old_names.py --check refuses a folder with the portable zip: ' + checked.stdout.strip()[-200:])
        listed = (folder / 'SHA256SUMS').read_text() if (folder / 'SHA256SUMS').exists() else ''
        if '  Mech3-v9.9.9-win64-portable.zip' not in listed:
            bad.append('sums.py does not list the portable zip')


def main():
    bad = []
    text = MARK.read_bytes() if MARK.exists() else b''
    if not text:
        bad.append(f'{MARK.relative_to(ROOT)} is missing or empty')
    elif not text.isascii() or text.rstrip(b'\n').count(b'\n') or b'Delete this file' not in text:
        bad.append('portable.txt should be one ASCII line saying how to turn it off')

    zips, at_setup = walk_package(commands(PACKAGE))
    usual = [m for z, m in zips if z == '%NAME%.zip']
    portable = [m for z, m in zips if z == '%NAME%-portable.zip']
    if usual != [False]:
        bad.append(f'package.cmd: the usual zip is made {len(usual)} times, marked {usual} (want once, unmarked)')
    if portable != [True]:
        bad.append(f'package.cmd: the portable zip is made {len(portable)} times, marked {portable} (want once, marked)')
    if len(zips) != 2:
        bad.append(f'package.cmd: {len(zips)} zips made: {[z for z, _ in zips]}')
    if at_setup is not False:
        bad.append('package.cmd: portable.txt is in the folder when the Setup is made' if at_setup else
                   'package.cmd: no Setup step found')
    for z, m in zips:  # every marked zip, as a release names it: never one a released updater would fetch
        name = z.replace('%NAME%', SAMPLE_NAME)
        if m and (name.lower().endswith('-win64.zip') or name == SAMPLE_NAME + '.zip'):
            bad.append(f'package.cmd: the marked zip {name} has a name released updaters fetch')

    dist = ['mw3.exe', 'mw3launcher.exe', 'portable.txt', 'README.txt', 'rebuild-files.sha256', 'user-data\\mw3.cfg',
            'assets\\launcher\\font.ttf', 'mods\\a mod\\portable.txt']
    took = setup_files(INSTALLER, dist)
    if not took:
        bad.append('installer.iss: no Source "{#Dist}\\*" line found')
    if 'portable.txt' in took:
        bad.append('installer.iss: the Setup installs portable.txt')
    if 'user-data\\mw3.cfg' in took:
        bad.append('installer.iss: the Setup installs a user-data folder')
    for keep in ('mw3.exe', 'README.txt', 'assets\\launcher\\font.ttf', 'mods\\a mod\\portable.txt'):
        if keep not in took:
            bad.append(f'installer.iss: the Setup leaves out {keep}')

    # BT-217: the program is the last file written, so a Setup stopped part way leaves the old game.
    into = re.findall(r'(?m)^Source: "([^"]+)"; DestDir: "\{app\}"', INSTALLER.read_text(encoding='utf-8'))
    if not into or into[-1] != r'{#Dist}\{#Program}':
        bad.append(f'installer.iss: the last file is {into[-1:]}, not the program')

    # BT-241: an uninstall deletes no folder whole, and its list isn't added to an earlier Setup's (Inno's default).
    text = INSTALLER.read_text(encoding='utf-8')
    if 'filesandordirs' in text.split('[UninstallDelete]')[1].split('\n[')[0]:
        bad.append('installer.iss: the uninstaller deletes a folder whole')
    if '\nUninstallLogMode=overwrite\n' not in text:
        bad.append('installer.iss: the uninstall list is added to the earlier one')

    if COMBINED and COMBINED.exists():
        check_combined(bad)
    if OLD_NAMES and OLD_NAMES.exists():
        check_old_names(bad)

    for b in bad:
        print('FAIL', b)
    print(f'zip portable: {"ok" if not bad else str(len(bad)) + " failed"}')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
