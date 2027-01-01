"""install.cmd and restore.cmd on real Windows cmd, in a scratch folder with dummy game files. Needs Windows and an unzipped
release, as make_zip.py makes it, and the stand-in of each older release (install-files\IFORCE2-standin.dll in its zip;
1.0.0's is IFORCE2.dll) for the updates. No game file is touched, and the stand-in is never loaded.

    python test_install_cmd.py <unzipped release> <scratch folder> <older stand-in>...
"""
import os
import shutil
import stat
import subprocess
import sys
from pathlib import Path

ZIP, SCRATCH = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
OURS = (ZIP / 'install-files' / 'IFORCE2-standin.dll').read_bytes()
SHIPPED_ROWS = (ZIP / 'install-files' / 'weapon-rows.txt').read_bytes()
SHIPPED_SETTINGS = (ZIP / 'install-files' / 'weapon-patch-settings.txt').read_bytes()
SECTIONS = {p.stem: p.read_bytes() for p in sorted((ZIP / 'install-files' / 'settings').glob('*.txt'))}
WORDS = ', '.join(SECTIONS)
ORIGINAL = b'MZ' + bytes(61438)  # the game's is 61,440 bytes; this is a dummy
OLDER = {Path(a).resolve(): Path(a).read_bytes() for a in sys.argv[3:]}
failures = [] if OLDER else ['no older stand-in given, so no update was tried']
if sorted(SECTIONS) != ['ECM_HIDE', 'FLYOUT_HEALTH_DECIMALS', 'FLYOUT_IGNORE_OWN', 'MORE_SKINS', 'SKIN_SLOTS']:
    failures.append(f'install-files\\settings holds {sorted(SECTIONS)}')


def merged(text, *words):
    """A kept settings file as install.cmd leaves it: each section added, in name order, after a line end."""
    return text + b''.join(b'\r\n' + SECTIONS[w] for w in sorted(words))


def run(script, *args, folder=ZIP):
    """As Explorer runs a dropped folder: cmd /c ""script" "arg"". Stdin is empty, so pause returns at once."""
    words = ' '.join(f'"{a}"' for a in (folder / script, *args))
    r = subprocess.run(f'cmd /d /s /c "{words}"', stdin=subprocess.DEVNULL, capture_output=True, text=True, errors='replace')
    return r.returncode, r.stdout + r.stderr


def snapshot(game):
    return {p.name: p.read_bytes() for p in game.iterdir() if p.is_file()}


def fresh(name='game (x86) & co', exe='Mech3.exe'):
    game = SCRATCH / name
    shutil.rmtree(game, ignore_errors=True)
    game.mkdir(parents=True)
    if exe:
        (game / exe).write_bytes(b'dummy exe')
    (game / 'IFORCE2.dll').write_bytes(ORIGINAL)
    return game


def case(what, got, want_code, text, game=None, before=None, after=None):
    code, out = got
    problems = []
    if code != want_code:
        problems.append(f'exit {code}, want {want_code}')
    if text not in out:
        problems.append(f'no {text!r} in the output')
    if 'Press any key' not in out:
        problems.append('no pause, so a double-click would lose this text')
    if game is not None:
        state = snapshot(game)
        if before is not None and state != before:
            problems.append(f'files changed: {sorted(state)}')
        for name, data in (after or {}).items():
            if state.get(name) != data:
                problems.append(f'{name} is wrong, or missing')
    print(f'{"FAIL" if problems else "ok  "} {what}' + (f': {problems}\n{out}' if problems else ''))
    failures.extend(problems)


for name in ('install.cmd', 'restore.cmd', 'HOW-TO-INSTALL.txt', 'install-files/weapon-patch-settings.txt',
             *(f'install-files/settings/{w}.txt' for w in SECTIONS)):  # cmd can lose its labels in a file with bare LFs
    data = (ZIP / name).read_bytes()
    if data.count(b'\n') != data.count(b'\r\n'):
        failures.append(f'{name} is not all CRLF')
        print(f'FAIL {name} is not all CRLF')

game = fresh()
case('a fresh install', run('install.cmd', game), 0, f"the patch's settings: {WORDS}. All are off.", game,
     after={'IFORCE2o.dll': ORIGINAL, 'IFORCE2.dll': OURS, 'weapon-rows.txt': SHIPPED_ROWS,
            'weapon-patch-settings.txt': SHIPPED_SETTINGS, 'Mech3.exe': b'dummy exe'})
installed = snapshot(game)
case('install twice', run('install.cmd', game), 0, 'already this version', game, before=installed)
case('a restore', run('restore.cmd', game), 0, 'Restored in', game,
     after={'IFORCE2.dll': ORIGINAL, 'weapon-rows.txt': SHIPPED_ROWS, 'weapon-patch-settings.txt': SHIPPED_SETTINGS})
if (game / 'IFORCE2o.dll').exists():
    failures.append('IFORCE2o.dll left after the restore')
restored = snapshot(game)
case('a restore with nothing installed', run('restore.cmd', game), 1, 'nothing to put back', game, before=restored)

(game / 'weapon-rows.txt').write_bytes(b'# my own rows\r\n')
(game / 'weapon-patch-settings.txt').write_bytes(b'ECM_HIDE 400\r\n')
case('an install over edited rows and settings keeps them, adding the settings they lack', run('install.cmd', game), 0,
     'off until you turn them on: FLYOUT_HEALTH_DECIMALS FLYOUT_IGNORE_OWN MORE_SKINS SKIN_SLOTS', game,
     after={'weapon-rows.txt': b'# my own rows\r\n', 'IFORCE2.dll': OURS,
            'weapon-patch-settings.txt': merged(b'ECM_HIDE 400\r\n', 'FLYOUT_HEALTH_DECIMALS', 'FLYOUT_IGNORE_OWN',
                                                'MORE_SKINS', 'SKIN_SLOTS')})
run('restore.cmd', game)


def kept_settings(what, text, want, older=None, code=0, said='', read_only=False):
    """An update from an older stand-in (or, with older None, an install of this one over itself) with text as the
    game's weapon-patch-settings.txt: it must end as want, and the output say said. Then again: nothing changes."""
    game = fresh('settings (x86) & co')
    (game / 'IFORCE2.dll').rename(game / 'IFORCE2o.dll')
    (game / 'IFORCE2.dll').write_bytes(older or OURS)
    path = game / 'weapon-patch-settings.txt'
    path.write_bytes(text)
    if read_only:
        os.chmod(path, stat.S_IREAD)
    try:
        case(what, run('install.cmd', game), code, said, game,
             after={'IFORCE2.dll': OURS, 'IFORCE2o.dll': ORIGINAL, 'weapon-patch-settings.txt': want})
        if not read_only:
            again = snapshot(game)
            case(f'{what}, then again', run('install.cmd', game), 0, 'already this version', game, before=again)
    finally:
        os.chmod(path, stat.S_IREAD | stat.S_IWRITE)


OLDEST = next(iter(OLDER.values()), None)
from_130 = SHIPPED_SETTINGS[:SHIPPED_SETTINGS.index(b'# FLYOUT_IGNORE_OWN:')]  # 1.3.0's file
from_150 = SHIPPED_SETTINGS[:SHIPPED_SETTINGS.index(b'#\r\n# MORE_SKINS:')]  # 1.4.0's and 1.5.0's file
from_160 = SHIPPED_SETTINGS[:SHIPPED_SETTINGS.index(b'#\r\n# SKIN_SLOTS:')]  # 1.6.0's to 1.8.0's file
kept_settings("an update with 1.3.0's settings", from_130, merged(from_130, 'FLYOUT_IGNORE_OWN', 'MORE_SKINS', 'SKIN_SLOTS'), OLDEST,
              said='off until you turn them on: FLYOUT_IGNORE_OWN MORE_SKINS SKIN_SLOTS')
kept_settings("an update with 1.5.0's settings", from_150, merged(from_150, 'MORE_SKINS', 'SKIN_SLOTS'), OLDEST,
              said='off until you turn them on: MORE_SKINS SKIN_SLOTS')
kept_settings("an update with 1.8.0's settings", from_160, merged(from_160, 'SKIN_SLOTS'), OLDEST,
              said='off until you turn them on: SKIN_SLOTS')
kept_settings('an update with every setting, written by hand',
              b'# ecm_hide 300\r\nFlyout_Health_Decimals\r\n#FLYOUT_IGNORE_OWN\r\nmore_skins 26\r\nskin_slots x 8',
              b'# ecm_hide 300\r\nFlyout_Health_Decimals\r\n#FLYOUT_IGNORE_OWN\r\nmore_skins 26\r\nskin_slots x 8', OLDEST,
              said='It has every setting.')
kept_settings('an update with the last line not ended', b'ECM_HIDE 400', merged(b'ECM_HIDE 400', 'FLYOUT_HEALTH_DECIMALS',
              'FLYOUT_IGNORE_OWN', 'MORE_SKINS', 'SKIN_SLOTS'), OLDEST,
              said='FLYOUT_HEALTH_DECIMALS FLYOUT_IGNORE_OWN MORE_SKINS SKIN_SLOTS')
kept_settings('an empty settings file', b'', merged(b'', *SECTIONS), OLDEST,
              said='ECM_HIDE FLYOUT_HEALTH_DECIMALS FLYOUT_IGNORE_OWN MORE_SKINS SKIN_SLOTS')
kept_settings('this version already in, settings lacking one', from_160, merged(from_160, 'SKIN_SLOTS'),
              said='already this version of the weapon patch, so it was left as it is')
kept_settings('a read-only settings file lacking one', from_160, from_160, OLDEST, code=1,
              said='Not added: SKIN_SLOTS', read_only=True)

game = fresh()
(game / 'IFORCE2.dll').write_bytes(OURS)  # a paste, as the first tester's
before = snapshot(game)
case('the original already overwritten', run('install.cmd', game), 1, 'overwritten', game, before=before)
case('and restore there', run('restore.cmd', game), 1, 'nothing to put back', game, before=before)

game = fresh()
(game / 'IFORCE2.dll').unlink()
before = snapshot(game)
case('no IFORCE2.dll', run('install.cmd', game), 1, 'no IFORCE2.dll', game, before=before)
game = fresh(exe=None)
before = snapshot(game)
case('neither exe', run('install.cmd', game), 1, 'no Mech3.exe or Mech3fixup.exe', game, before=before)
game = fresh(exe='Mech3fixup.exe')
case('only Mech3fixup.exe', run('install.cmd', game), 0, 'Installed in', game,
     after={'IFORCE2o.dll': ORIGINAL, 'IFORCE2.dll': OURS, 'Mech3fixup.exe': b'dummy exe'})
case('only Mech3fixup.exe, restore', run('restore.cmd', game), 0, 'Restored in', game, after={'IFORCE2.dll': ORIGINAL})
game = fresh()
(game / 'IFORCE2o.dll').write_bytes(b'foreign')
before = snapshot(game)
case('a foreign IFORCE2o.dll, the original as IFORCE2.dll', run('install.cmd', game), 1, '61,440 bytes', game, before=before)
case('restore with a foreign IFORCE2.dll', run('restore.cmd', game), 1, "isn't this patch's file", game, before=before)
(game / 'IFORCE2.dll').unlink()
before = snapshot(game)
case('restore with IFORCE2.dll missing', run('restore.cmd', game), 1, 'by hand', game, before=before)
case('install with IFORCE2.dll missing', run('install.cmd', game), 1, 'Rename it to IFORCE2.dll', game, before=before)

game = fresh()
(game / 'IFORCE2.dll').rename(game / 'IFORCE2o.dll')
(game / 'IFORCE2.dll').write_bytes(ORIGINAL)  # the original put back by hand, IFORCE2o.dll left
before = snapshot(game)
case('the original back by hand, IFORCE2o.dll left', run('install.cmd', game), 1, "can't tell which one", game, before=before)
(game / 'IFORCE2.dll').write_bytes(b'MZ another mod')
before = snapshot(game)
case('IFORCE2.dll from something else', run('install.cmd', game), 1, 'any version of this patch', game, before=before)

for path, older in OLDER.items():
    game = fresh('update (x86) & co')
    (game / 'IFORCE2.dll').rename(game / 'IFORCE2o.dll')
    (game / 'IFORCE2.dll').write_bytes(older)
    (game / 'weapon-rows.txt').write_bytes(b'# my own rows\r\n')
    (game / 'weapon-patch.log').write_bytes(b'an old log\r\n')
    before = snapshot(game)
    case(f'an update from {path.parent.name}', run('install.cmd', game), 0, 'Updated in', game,
         after={**before, 'IFORCE2.dll': OURS, 'weapon-patch-settings.txt': SHIPPED_SETTINGS})
    if set(snapshot(game)) != set(before) | {'weapon-patch-settings.txt'}:
        failures.append(f'the update left {sorted(snapshot(game))}')
    updated = snapshot(game)
    case('and again, already current', run('install.cmd', game), 0, 'already this version', game, before=updated)
    case('and a restore', run('restore.cmd', game), 0, 'Restored in', game, after={'IFORCE2.dll': ORIGINAL})

    game = fresh()
    (game / 'IFORCE2.dll').rename(game / 'IFORCE2o.dll')
    (game / 'IFORCE2.dll').write_bytes(older)
    case(f'an update from {path.parent.name}, no weapon-rows.txt', run('install.cmd', game), 0, 'Updated in', game,
         after={'IFORCE2.dll': OURS, 'IFORCE2o.dll': ORIGINAL, 'weapon-rows.txt': SHIPPED_ROWS,
                'weapon-patch-settings.txt': SHIPPED_SETTINGS})

    game = fresh()
    (game / 'IFORCE2.dll').rename(game / 'IFORCE2o.dll')
    (game / 'IFORCE2.dll').write_bytes(older)
    before = snapshot(game)
    with open(game / 'IFORCE2.dll', 'rb'):  # held open, as a running game holds it
        case(f'an update from {path.parent.name}, the DLL in use', run('install.cmd', game), 1, "couldn't update", game, before=before)

    game = fresh()
    (game / 'IFORCE2.dll').write_bytes(older)  # pasted over the original
    before = snapshot(game)
    case(f'{path.parent.name} pasted over the original', run('install.cmd', game), 1, 'overwritten', game, before=before)

game = fresh()
before = snapshot(game)
with open(game / 'IFORCE2.dll', 'rb'):  # held open, as a running game holds it: the rename fails
    case('the DLL in use', run('install.cmd', game), 1, "couldn't rename", game, before=before)

game = fresh('a plain game folder')
case('a trailing backslash', run('install.cmd', str(game) + '\\'), 0, 'Installed in', game, after={'IFORCE2.dll': OURS})
case('a trailing backslash, restore', run('restore.cmd', str(game) + '\\'), 0, 'Restored in', game, after={'IFORCE2.dll': ORIGINAL})

case('no folder given', run('install.cmd'), 1, 'Drop your game folder')
case('no folder given, restore', run('restore.cmd'), 1, 'Drop your game folder')
case('not a folder', run('install.cmd', SCRATCH / 'no such folder'), 1, 'no Mech3.exe')

game = fresh('unzipped into the game')
shutil.copytree(ZIP / 'install-files', game / 'install-files')
for name in ('install.cmd', 'restore.cmd'):
    shutil.copy(ZIP / name, game / name)
case('pasted in the game folder, double-clicked', run('install.cmd', folder=game), 0, f'Installed in "{game}":', after=None)
if (game / 'IFORCE2.dll').read_bytes() != OURS or (game / 'IFORCE2o.dll').read_bytes() != ORIGINAL:
    failures.append('the pasted install did the wrong thing')
case('pasted in the game folder, restore', run('restore.cmd', folder=game), 0, 'Restored in', game, after={'IFORCE2.dll': ORIGINAL})

for exe, code, text in (('Mech3fixup.exe', 0, 'Installed in'), (None, 1, 'Drop your game folder')):
    game = fresh('pasted, exe %s' % exe, exe=exe)
    shutil.copytree(ZIP / 'install-files', game / 'install-files')
    for name in ('install.cmd', 'restore.cmd'):
        shutil.copy(ZIP / name, game / name)
    case(f'pasted, double-clicked, with {exe}', run('install.cmd', folder=game), code, text)
    if code == 0:
        case(f'pasted, restore, with {exe}', run('restore.cmd', folder=game), 0, 'Restored in', game, after={'IFORCE2.dll': ORIGINAL})
    else:
        case(f'pasted, restore, with {exe}', run('restore.cmd', folder=game), 1, 'Drop your game folder')

alone = SCRATCH / 'scripts without their files'
shutil.rmtree(alone, ignore_errors=True)
alone.mkdir()
shutil.copy(ZIP / 'install.cmd', alone / 'install.cmd')
shutil.copy(ZIP / 'restore.cmd', alone / 'restore.cmd')
case('run from inside the zip, files missing', run('install.cmd', game, folder=alone), 1, 'Unzip the whole zip')
case('and restore', run('restore.cmd', game, folder=alone), 1, 'Unzip the whole zip')

print('FAILED' if failures else 'all good')
sys.exit(1 if failures else 0)
