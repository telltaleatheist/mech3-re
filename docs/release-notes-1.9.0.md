# MechWarrior 3 Rebuild 1.9.0 (2026-12-01)

A portable copy on Windows, and the Medium and Small Lasers' firing sounds.

## New

- **Windows: a portable zip.** `Mech3-v1.9.0-win64-portable.zip` is the
  usual zip with a `portable.txt` beside `mw3.exe`. A copy made from it keeps
  your pilots, saves, settings, mods and the game's log in `user-data` in its
  own folder, and writes nothing in `%APPDATA%` or the registry, so it can
  live on a USB stick or in any folder you like. The first start copies in
  your pilots, settings and key layouts from your usual folder, if there are
  any (copied, never moved: the usual folder keeps them too). Delete
  `portable.txt` to use the usual folder again, or put one (any text file of
  that name) beside `mw3.exe` in a copy from the usual zip to make it
  portable. If the copy's folder can't be written to, the game uses the usual
  folder and says why in the menu's corner. The usual zip and the Setup are
  not portable, and updating them never makes a copy portable. A portable
  copy updates itself from the menu like any other and stays portable.

## Fixed

- **The Medium and Small Lasers have their firing sounds.** Their weapon
  data named the sounds with two words swapped, so they fired with only the
  beam's hum. They now play the firing sounds recorded for them, which ship
  with the game. Always on.
- **Updates of zip and portable copies on Windows wait out a file the
  antivirus holds for a moment,** instead of giving up.

## For modders

- **A checker for weapon patches and worlds.** `tools/weapon-patch` in the
  source has `check_weapons.py` and a page you open in your browser, with
  nothing to install. They read a `weapons.json` field by field as the game
  does, and check a world's `gamez.zbd` and `anim.zbd` against it, including
  an `anim.zbd` paired with a `gamez.zbd` that lacks the parts it moves,
  which crashes the original.

## Versions

- MechWarrior 3: 1.9.0. Your pilots, saves, settings, mods and game files are
  kept.
