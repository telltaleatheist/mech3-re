# Cutting a release

A checklist for the three platforms' packages. Every tag and
every GitHub release; nothing here publishes anything by itself. The
packages are built from one commit, so every platform's version is the same.

## MW3 v1.0: "done"

2026-10-31: MechWarrior 3 is declared done with the tag `v1.0`
before any Pirate's Moon work reaches `main`. Pirate's Moon lives on its own
branch, `pm`, which never merges to `main` (2026-11-04). `v1.0` is tagged when
every box here is ticked:

- [ ] Multiplayer ported (`docs/multiplayer-port.md`, every piece), with
      the two-process and soak tests passing.
- [x] The 1.2 patch rebuilt from 1.0 data (`docs/patch12.md`), and SETUP's
      patch button gone (shown only for data of an unknown version).
- [ ] The stealth object and BASIC ported as the original has them, its
      fly camera on Shift+F12 under --debug-camera (docs/editor.md S1-S4;
      F11 stays the lancemate command screen). The
      Battlesport editor's menus (the AI net editor, the vehicle editor) come
      after v1.0, with Pirate's Moon, whose net editor changed (
      2026-11-01).
- [x] SETUP takes any source foolproof: an install, a disc, .iso, .cue/.bin,
      .zip (nested too), .7z; maps it and installs without the player
      unpacking anything (`docs/setup-sources.md`; the packages carry
      libarchive, zlib and liblzma with their licences).
- [x] The software renderer no longer offered anywhere in the menus.
- [ ] Fully 16:9 at the desktop's resolution (2026-11-01): every
      screen widened (the multiplayer screens and the logo screens checked);
      the movies with black bars baked into their 4:3 frame (INTRO 640x320,
      C4WIN 640x240) shown without them, scaled to the screen's width, the
      whole picture kept; the 17 true-4:3 briefing movies centred with
      plain black sides.
      The movies and the logo screens done 2026-11-01 (fmv.md section 8:
      the shapes measured from the pictures; C4WIN is letterboxed but for
      its 4:3 ending, which is centred like the briefings).
- [ ] Moddable, simply (2026-11-01): players and hobbyists can add
      their own game data without any change to the exe later. A `mods/`
      folder in the settings folder (one folder per mod, a small manifest,
      mounted in front of the install in mw3.cfg's order, nothing written
      into the install); new worlds, Instant Action maps, multiplayer maps
      and a campaign declared by a mod (the 1.2 patch's add-on scan,
      extended); a plain-text string file over Mech3Msg.dll's; readers that
      refuse a broken file with a message, never crash; docs/modding.md and
      `mw3 --check-mod DIR`. Nothing changes with no mods installed.
- [x] Every row in `docs/playtest.md` closed: fixed, by design or the
      original's, none open.
- [x] The community-reported problems (`docs/community-issues.md`) each
      have a verdict (2026-10-31: items 9 and 12 kept as the original).
- The whole campaign on the release build: the automated 20-mission run
  (`sdl_program_campaign_by_objectives`) counts; a playthrough is a
  later playtest, not a gate (2026-10-31).
- [ ] Every check in sections 1-4 below passes on all three platforms.

## After Pirate's Moon: Rebuild Upgrades (planned for 1.1.0)

2026-11-05. Work starts when Pirate's Moon is finished. Today one switch,
bug fixes, covers every play change. After this:

- **The bug fixes switch goes away.**
- **Game-breaking bug fixes are always on,** with no switch.
- **Every other fix is an upgrade,** on the settings page (the UPGRADES page,
  from the options, holds the bug fixes and wide menus switches since
  2026-11-08: menus.md section 4), each with its own
  switch, all on by default, so a player can turn them off for the original
  experience. These include:
  - The mobile field bases regrouping as soon as a repair is done.
  - The improved AI (lancemates finding a way round walls, and so on).
  - The water movement.
  - Artemis FCS tracking.
- **In multiplayer the host's settings apply to everyone in the game.**

When the work starts: go through `fixes.md` and sort each fix into game-breaking
or upgrade, for a decision: approve.

## 1. Before

- [ ] `main` is the commit to release, with nothing uncommitted.
- [ ] The tests of what changed since the last release pass on that commit, not
      the whole suites (2026-11-05): each change's own tests and those of
      the code that uses it. A change to movement or collision runs the mission
      tests (`MW3_TEST=mission_`), a change to loading or play the campaign runs,
      a change to platform code its tests on that platform. The notes say which
      ran. Full runs when wanted: `tests/differential/run_all.sh` under
      `run_capped.py --secs 2400`; Linux one test at a time (docs/linux.md,
      Checking).
- [ ] `CHANGES.md` has a line for every change since the last release.
- [ ] The README's **What's new** has this release's section, its date, and an
      emptied "Coming in the next release". Fixes add a line there as they reach
      `main` (2026-11-04).
- [ ] The release notes are drafted (`docs/release-notes-<version>.md`) and
      they have been read.
- [ ] The players' read-mes match the build: `tools/windows/dist/README.txt`,
      `tools/macos/README.txt`, `tools/linux/README.txt`, the top-level `README.md`.
- [x] Open since 2026-11-01: the Mac `--deps` release form
      (`tools/macos/make_app.sh --deps`) not built since libarchive, zlib
      and liblzma arrived: rebuild build-deps/mac (`build_deps.sh mac`),
      build the app, and check it is universal, links them in, and carries
      their licences in Contents/Resources/licenses.

## 2. The version

The version is git's: `git describe --tags --match "v[0-9]*" --always --dirty`, so only game tags count (CMake reads it
into `MW3_VERSION`, which `mw3 --version`, the Windows version resource, the
Mac's Info.plist and every package's file name carry), and the commit count
into `MW3_BUILD_NUMBER`.

**Numbering (2026-11-24):** the second number is for features, the third for
bug fixes; a release with only fixes raises the third, past 9 if it comes to it
(1.3.9, 1.3.10).

- [ ] The commit is tagged (`git tag -a v0.1 -m ...`), or approves the tag.
      Until then the version is the commit's short hash.
- [ ] The version does not end in `-dirty`: every package script builds from
      scratch, and a dirty tree names every file.
- [ ] Each platform builds from the same tagged commit.

## 3. The packages

All three are configured with `-DMW3_PACKAGE=ON`, so no development copy of
the game's path is built into the programs.

### Windows (on the PC)

`tools\windows\package.cmd` (docs/windows.md, Packaging) makes
`build-win\dist\mw3-<version>-win64\`, its `.zip`, and
`MW3-Rebuild-Setup-<version>.exe` (Inno Setup).

- [ ] `mw3.exe --version` names the version (and `mw3launcher.exe --version`, `mw3pm.exe --version` in the
      combined package).
- [x] The folder has `mw3.exe`, `mw3indeo.exe`, `mw3import.exe`, the SDL and
      FFmpeg DLLs, the Visual C++ runtime, `README.txt`, `THIRD-PARTY.txt`,
      `licenses\`, `assets\launcher\`.
- [ ] On a clean user: the installer installs, the launcher finds the
      install (or SETUP does), a mission plays, the intro movie plays through
      `mw3indeo.exe`, and with the helper renamed `mw3import.exe` converts
      the movies instead.
- [ ] The uninstaller removes the program and keeps
      `%APPDATA%\BattleTech\MechWarrior 3\`.

### Mac

`tools/deps/build_deps.sh mac`, then `tools/macos/make_app.sh --deps`
(docs/macos.md) makes `build-mac/dist/MW3-Rebuild-<version>-mac.dmg`.

- [x] Every binary in the bundle is x86_64 and arm64 (`lipo -archs`), with
      minimum macOS 12.0, and loads only system libraries and the bundle's
      own (`otool -L`: no `/opt/homebrew`).
- [x] `codesign -dv` on the app: `Signature=adhoc`, `TeamIdentifier=not set`.
- [ ] Opened from the DMG on a Mac that has not seen it: Gatekeeper's
      first-open steps in the README work.
- [ ] It starts and plays a mission natively and under Rosetta
      (`arch -x86_64`).

### Linux

Both lines in the setup kit's Ubuntu 22.04 base (docs/linux.md, The system it is built on):
`tools/deps/build_deps.sh linux` (JOBS=6 under WSL), then
`tools/linux/make-appimage.sh build-deps/linux/prefix <tools dir>`
(docs/linux.md) makes `build-linux-pkg/dist/MW3-Rebuild-<version>-x86_64.AppImage`.
PREFIX must be build_deps.sh's own prefix, which has FFmpeg as well as SDL: a
prefix with SDL alone made v1.0.5's AppImage without `mw3import`. The script
now refuses such a prefix.

- [x] `AppDir/usr/lib` has SDL3, SDL3_ttf, SDL3_sound and the four FFmpeg
      libraries; `ldd` on `mw3` and `mw3import` finds them there, and nothing
      else from the build prefix.
- [ ] The launcher shows its text; with an install, a mission plays.
- [ ] `--import --movie INTRO` converts the movies and plays the intro.
- [x] `AppDir/usr/share/doc/mw3/licenses` has every bundled library's
      licence files.

### Packages with Pirate's Moon

`main` builds no `mw3pm`; main's package scripts take one built on `pm`
(`MW3_PKG_PM_BIN`): `tools/macos/make_app.sh` copies it to Contents/MacOS, adds
it to the library walk and signs it as `mw3`; `tools/linux/make-appimage.sh`
copies it to usr/bin and gives it to linuxdeploy with `-e`;
`tools/windows/package.cmd` copies it beside `mw3.exe` and `check_dist.ps1 -Pm`
requires it and checks its DLLs. Each checks every program is there.

## The combined package (1.1.0 on)

From 1.1.0 every release is one package per platform holding the launcher,
MechWarrior 3 and Pirate's Moon (2026-11-09), plus each game alone, all on
one GitHub release. The launcher's updater takes only the combined package's
name (launcher.md, Updates).

MechWarrior 1 Remake joins the combined package (2026-11-17): built
from the branch `mw1`, `mw1` and its `mw1data/` go beside the launcher, whose
MECHWARRIOR 1 entry starts it (launcher.md, MechWarrior 1). One launcher, three
games. MW3 alone and PM alone never carry it. On Windows `combined.cmd` takes
the mw1 ref third; the Mac's and Linux's `combined.sh` take `--mw1 <ref>`
(below). `mw1` finds its data at SDL's base path: `mw1data\` beside `mw1.exe`,
`Contents/Resources/mw1data/` in the .app (`mw1` in `Contents/MacOS` beside the
launcher), `usr/bin/mw1data/` in the AppImage. MW1's version is its own
`mw1-vX.Y.Z` tag on `mw1`, shown on its launcher line (launcher.md). Its own `README-MW1.txt` and `THIRD-PARTY-MW1.txt` (`mw1/dist` on its
branch) go beside `mw1.exe`, in the .app's Resources and in the AppImage's
`usr/share/doc/mw3`; a build without them warns, and is not for release.

**No launcher here (2026-11-29).** The launcher is the hub's (mw3-re) and
only the hub's release carries it, with its `MW3-Rebuild-*` copies.
Launchers inside MechWarrior 3 1.8.x look for updates on this repo as well,
so a launcher on a release here could be taken for theirs: `combined.sh` and
`combined.cmd` build no launcher, and `old_names.py --check` fails a release
folder holding any `BattleTech-Launcher-*` or `MW3-Rebuild-*` file. The
table's combined column is history (1.1.0 to 1.8.2).

| Platform | Combined (the updater's) | MechWarrior 3 alone | Pirate's Moon alone |
|---|---|---|---|
| Windows | `MW3-Rebuild-Setup-<v>.exe`, `MW3-Rebuild-<v>-win64.zip` | `Mech3-Setup-<v>.exe`, `Mech3-<v>-win64.zip` | `Mech3-PM-Setup-<pm v>.exe`, `Mech3-PM-<pm v>-win64.zip` |
| Mac | `MW3-Rebuild-<v>-mac.dmg` | `Mech3-<v>-mac.dmg` | `Mech3-PM-<pm v>-mac.dmg` |
| Linux | `MW3-Rebuild-<v>-x86_64.AppImage` | `Mech3-<v>-x86_64.AppImage` | `Mech3-PM-<pm v>-x86_64.AppImage` |

**Old names (2026-11-28).** MechWarrior 3 alone was `MW3-alone-*` up to
1.8.2, and every released copy asks its update for that exact name. So each
release also carries byte copies of its files under the old names:
`tools/package/old_names.txt` lists them (`Mech3- MW3-alone-`),
`old_names.py` makes the copies before `sums.py`, and `old_names.py --check`
after it fails the build unless every new name has its same-bytes old copy,
both in SHA256SUMS. The Mac image is the exception: from 1.8.3 `Mech3-*-mac.dmg`
holds the game's folder (`MechWarrior 3/MechWarrior 3.app`), which released
kits' updates can't take (they want an app at the image's root), so
`make_app.sh` builds `MW3-alone-*-mac.dmg` as its own flat image of the same
signed app; `old_names.py` keeps it (no copy) and the check asks only that it
is there and listed. The line goes when the download counts show the old names
are no longer fetched. From 1.8.3 a copy reads its file name from the signed
catalog's `files` first (the setup kit's DESIGN.md, Release file names), so a
later rename needs no copies. Pirate's Moon alone did the same at pm-v1.4.3: `<pm v>` in its new names is the tag
without its `pm-` (`Mech3-PM-v1.4.3-win64.zip`, `Mech3-PM-Setup-v1.4.3.exe`), and its old names are
`mw3pm-<tag>-win64.zip`, `PM-Rebuild-Setup-<tag>.exe` and `PM-Rebuild-<tag>-mac.dmg` / `-x86_64.AppImage`
(`PM-Rebuild-pm-v1.4.3-…`): one old_names.txt line per kind of file (a line may end with the suffix it is for), the
longest matching new prefix taken, so `Mech3- MW3-alone-` never copies a `Mech3-PM-` file. Its old-name Mac image is
its own flat build too (pm's `make_app.sh`). The names it updates from: `sdlfe::kReleaseFiles`, checked against the
packaging scripts by `sdl_pm_update_files_are_what_packaging_makes` (on pm). The MechWarrior 1 Remake alone the same
from mw1-v1.2.1: `Mech1-Remake-v1.2.1-win64.zip`, `Mech1-Remake-Setup-v1.2.1.exe`, `-mac.dmg` and `-x86_64.AppImage`,
its old names `MW1-Remake-<tag>-…` and `MW1-Remake-Setup-<tag>.exe`, its old-name Mac image its own flat build
(`mw1/tools/package/make_app.sh`); its names are `mw1::kReleaseFiles`, checked by `mw1_update_files_are_what_packaging_makes`
(on mech1-remake-re). Its own release folder takes `old_names.py` from here, as the combined build does.

The combined and MechWarrior 3 alone Windows installers share 1.0's AppId, so either
upgrades an existing install in place (MW3 alone removes a combined install's
`mw3pm.exe`, and MW1's `mw1.exe` and `mw1data\`); PM alone has its own. The Mac apps are "MechWarrior 3.app"
(combined and MW3 alone, one bundle id, replacing 1.0's) and "Pirate's
Moon.app".

### Versions and tags

- [ ] `main` and `pm` each pass section 1 on their release commits.
- [ ] The package's version is main's tag, a bare `vX.Y.Z` (1.1.0 first); the
      launcher shows it on its footer and the updater compares it. Pirate's
      Moon keeps its own `pm-vX.Y.Z` tag, shown on its line (launcher.md,
      Versions).
- [ ] `pm` has `main` merged before its tag, so mw3pm carries the version tag
      the launcher reads (`mw3_version_tag`) and the shared mods code
      (`mods_game` "mw3pm" as its default); otherwise its line says "modified
      (program)".
- [ ] With MW1 in the package, `mw1` has `pm` merged before its `mw1-vX.Y.Z`
      tag.
- [ ] The commits are tagged, or the tags approved.

### Building

- [ ] Each platform from the two tags, in clean worktrees of their own:
      `tools/package/combined.sh mac v1.1.0 pm-v1.0.2 --deps --mw1 <mw1 ref>` on the Mac,
      `tools/package/combined.sh linux v1.1.0 pm-v1.0.2 PREFIX TOOLS --mw1 <mw1 ref>` in WSL,
      in the Ubuntu 22.04 base (docs/linux.md, The system it is built on)
      (PREFIX: `build-deps/linux/prefix`, the one with FFmpeg),
      `tools\package\combined.cmd v1.1.0 pm-v1.0.2 <mw1 ref>` on the PC (the mw1
      ref builds MW1 into the combined package; without it, none). Each makes the
      three packages in `build-pkg/dist/<platform>/` with their SHA256SUMS and
      runs the platform's own checks (section 3) on each.
- [ ] The deps prefix (the Mac's `build-deps/mac/prefix` with `--deps`, Linux's
      PREFIX) is checked first by `tools/package/check_deps.py`, and the run
      stops when one is not fit: nothing in it may be read-only (its licenses
      are copied into the app with their modes, and a read-only folder there
      stops the smoke's clean-up and an update's removal of the old copy),
      and its pkg-config files must name the folder it is in (a prefix moved
      after its build names the old one, and CMake refuses it). A reused
      prefix that fails: `chmod -R u+w` it, and rebuild it in place or point
      its .pc files' prefix, libdir and includedir lines at it.
- [ ] No version ends in `-dirty`, and the combined package's file names carry
      main's version, PM alone's pm's.
- [ ] Every platform's files gathered in one folder and
      `MW3_SIGNING_KEY=<key file> python3 -I tools/package/sums.py <folder>`
      run over all of them: that SHA256SUMS and its SHA256SUMS.sig go up
      with the release (SHA256SUMS **required**: the updater installs nothing
      without its line; the .sig lets a launcher take it from the mirror).

### Checking

- [ ] On each platform, the combined package installed over the last release
      (1.0.x's Setup, its app, its AppImage) with a pilot, a save, a mod and a
      data folder moved by MY DATA FOLDER present: every one of them unchanged
      by hash after the install and after a game of each, and the uninstaller
      (Windows) leaves them (the hard rule; `sdl_program_package_upgrade_keeps_the_players_files`
      checks the launcher's side).
- [ ] The launcher shows both games, "official" with their own versions, and
      starts each; each game starts alone too.
- [ ] MW3 alone and PM alone each install and start on their own.
- [ ] The updater: a release's UPDATES from the last package finds this one
      (once published, from a copy of the last release).

### The notes

- [ ] One GitHub release per package version, named for it ("MechWarrior 3
      Rebuild 1.1.0"). Its page is short (2026-11-12: "just put the
      installers there at the very top and only the text that's necessary"):
      the three combined installers as links first, then only what a player
      needs before installing (your own game, upgrading keeps your files, the
      Mac's first open, the Linux AppImage), a few lines of what's new, and a
      link to the full notes (`docs/release-notes-<version>.md` at the tag).
      Each game alone, the zips and `SHA256SUMS` stay under Assets. The page's
      text is kept as `docs/release-page-<version>.md`. The launcher's UPDATE
      screen shows it as written (headings, `- ` items, links as their names).
- [ ] Not a draft and not a prerelease once published (the updater skips both).

## 4. Privacy

Every file that leaves the machine (the packages, the read-mes, the release
notes, the README) is checked before it goes up.

- [ ] **No legal name.** Search each package's text and binaries (LICENSE,
      the README, `THIRD-PARTY.txt`, the installer, the Info.plist, the
      release notes) for the author's legal name and email addresses (`strings -a`, `grep -ri`); there must
      be no match outside the Mac code signature (next item).
- [x] **The signing identity only in the signature** (2026-11-26). The Mac packages are Developer ID signed
      (macos.md, Signing): the legal name and team ID appear only in the Developer ID signature of the Mac
      packages; nowhere else, never in the repo's text, docs, commits or READMEs. The Windows files carry no
      certificate.
- [x] **No local paths.** No machine's folders in the binaries or the text:
      `strings -a <each binary> | grep -E '/Users/|/Volumes/|/home/|C:\\Users\\|E:\\'`
      must print nothing. (`MW3_PACKAGE=ON` keeps the game folder out; the
      compilers' own `__FILE__` strings must be relative or absent.
      The package scripts check this themselves (`check_paths.py`,
      `check_dist.ps1`).)
- [x] **No game files.** No `.zbd`, `.avi`, `.wav`, `.zrd` or other MicroProse
      data in any package; only our own launcher art (`assets/launcher`).
- [x] **No logs or settings.** No `mw3.log`, `mw3.cfg`, `settings.reg`,
      pilots or saves in any package.
- [ ] The release notes and the README name no machine, folder or private
      service.

### Status of the checks (2026-11-02, packages from 19a68f71)

Ticked above: what passed on the Mac DMG, the Windows folder and zip, and
the Linux AppDir. Left, and why:

- **Local paths: fixed (2026-11-02).** FFmpeg keeps its configure line in
  each library (`avutil_configuration()`), and build_deps.sh's real
  `--prefix` put the build folder and user name into the Mac and Linux
  FFmpeg. It is configured with `/ffbuild` now. make_app.sh and
  make-appimage.sh run `tools/deps/check_paths.py` on what they ship, and
  check_dist.ps1 does the same on Windows: any `/Volumes/`, `/Users/`,
  `/home/`, `C:\Users\` or the building user's name fails the package.
  Rebuilt and checked clean on the Mac and Linux.
- Windows `--version` says `unknown` and the package `dev`: the PC copy it
  was built in is not a git checkout. The release build comes from a clone
  at the tag. The installer was built (Inno Setup 7 is on the PC); its
  payload is the checked folder.
- The tests at 19a68f71 on Windows: the file-leak crash and the drive-path
  fix are on lead/b26, not main yet; v1.0 needs them.
- At release: the tag and the version (section 2), the release notes, a clean
  Windows user (install, uninstall), Gatekeeper on a fresh Mac, play under
  Rosetta, and the Linux launcher, mission and movie runs (WSLg windows
  appear on his desktop).

## 5. Publishing

- [ ] The tag pushed (a package's: a bare `vX.Y.Z` on `main`), the GitHub
      release made with the notes, and the three platforms' files uploaded,
      with a `SHA256SUMS` of them. **Required on every release**: the
      launcher's UPDATES installs nothing without its line (docs/launcher.md,
      Updates). `shasum -a 256 <files> > SHA256SUMS` (or `sha256sum`), one
      `<hash>  <name>` line each. The packages' names stay
      `MW3-Rebuild-Setup-<version>.exe`, `MW3-Rebuild-<version>-mac.dmg`,
      `MW3-Rebuild-<version>-x86_64.AppImage`, which the updater looks for; the games' own downloads may go on the same release
      as extra assets. Not a draft and not a prerelease once published (the
      updater skips both); the Latest flag does not matter to it.
- [ ] Each upload downloaded again and its checksum checked.
- [ ] **The download page** (owenmorgan.com/battletech, 2026-11-23): it asks
      GitHub for each repo's latest release on every visit (the static links
      are only its fallback), so a release shows there by itself. Open it
      after publishing: each game's button names the new version and
      downloads. Its asset patterns (`game(id, repo, pattern)` in the page)
      change only when a package is renamed or a game is added; then its
      source is edited and copied up (outside the repos; the lead's notes).

### The deploy, start to finish (2026-11-24)

The order every release follows (DEPLOY.md, Deploying a release, has the
why of each):

1. Each repo's main ready: the change, its tests passing (run the tests of
   what changed, read every result line), `CHANGES.md`, the release notes
   and page (`docs/release-notes-<v>.md`, `docs/release-page-<v>.md`), the
   README's What's new.
2. Pirate's Moon and MW1 Remake: a new tag only when they changed; an
   unchanged game's assets come from its last release.
3. Tags made locally, not pushed.
4. Built on all three platforms from the tags: the Mac here, Windows on the
   PC (a git bundle of the tags), Linux in WSL after Windows.
5. Every file in one folder, checked against its platform's sums, then
   `MW3_SIGNING_KEY=<key file> python3 -I tools/package/sums.py <folder>`
   (SHA256SUMS and SHA256SUMS.sig).
6. Tags pushed; each game's own release published first, its files live
   (the catalog may only name files that are there). Then the signed catalog
   (`publish_catalog`, a new revision), and its `games.json` copied into the
   hub's `src/upgrades/update/games.json` before the hub's tag; then the hub's
   build and release last (2026-11-29, the release gate's order; it was hub
   first).
7. Every asset downloaded again and checked; the previous launcher's update
   check finds the new release; the download page shows it.
8. Replies and announcements wait for the project owner.
