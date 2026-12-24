# Building and running on Windows

The same code as on the Mac, built with clang-cl (the Mac's compiler family,
so the floats round alike: `-ffp-contract=off` under both) and Ninja against
Visual Studio's headers and libraries.

## What it needs

- Visual Studio (2022 or later) with the C++ tools; its Windows SDK brings
  `dxc`, which compiles the Direct3D 12 shaders.
- LLVM's clang-cl on the PATH (`scoop install llvm`, or Visual Studio's
  "C++ Clang tools" component).
- SDL3 and SDL3_ttf: their `-VC.zip` development releases unpacked into
  `deps\` (git-ignored), e.g. `deps\SDL3-3.4.20`, `deps\SDL3_ttf-3.2.2`.
  Then `tools\windows\build_deps_ttf.cmd` builds SDL3_ttf 3.2.2 with
  FreeType 2.14.3 (as on the Mac and Linux) into `deps\ttf`, which
  package.cmd requires and build.cmd prefers: the `-VC.zip` DLL's FreeType
  2.13.2 draws TTF text a few pixels apart (docs/deps.md).
- Optional, for .ogg, .flac and .mp3 music (without it the music plays
  `.wav` tracks only): SDL3_sound's `SDL3_sound-devel-3.2.0-VC.zip`
  (github.com/icculus/SDL_sound, releases) unpacked into `deps\` as
  `deps\SDL3_sound-3.2.0`; build.cmd hands it to CMake as
  `SDL3_sound_ROOT`, which an existing `build-win\` also picks up on its
  next configure. Its decoders are built in (stb_vorbis, dr_flac, dr_mp3).
- For the movies' importer only: our minimal LGPL 2.1 FFmpeg 8.1.2, the
  same configure line as the Mac's and Linux's (docs/deps.md), cross-built
  on a Mac (or Linux) with mingw-w64: `tools/deps/build_deps.sh win`, then
  `build-deps/win/prefix` copied to the PC as
  `deps\ffmpeg-8.1.2-win64-lgpl-shared` (its `include\`, `lib\*.lib`,
  `bin\*.dll` and licence files; CMake takes the first
  `deps\ffmpeg-*shared*`, or `-DFFMPEG_DIR`). Four DLLs that load only
  Windows' own. Without it `mw3import` is not built; the game is. (Until
  2026-11-02 this was BtbN's "latest" LGPL build: not pinned, LGPL v3,
  some fifty libraries built in, zvbi's GPL-2 files among them; not used
  any more.)

## Building

`tools\windows\build.cmd` finds Visual Studio (vswhere), configures
`build-win\` once and builds `mw3` (or the targets given). The build copies
the DLLs mw3.exe links (`SDL3.dll`, `SDL3_ttf.dll`, `SDL3_sound.dll`) next
to it. `mw3soundcheck --music FILE` plays a music file through the game's
music player for 3 s and says whether this build decodes it.
`tools\windows\build.cmd mw3 mw3import` also builds the importer, and its
build copies FFmpeg's DLLs next to `mw3import.exe`; give a player the two
exes and all the DLLs in one folder (FFmpeg's are four). On the reference PC
(2026-10-30): the 19 movies in 29 s; their `.wav` and `.fmv` files are
The Mac's byte for byte, the `.m1v` differ by FFmpeg build but play either
way; `--cue` on his MW3 disc image gives track02 (191.9 s) and track03
(186.1 s).

## The Indeo helper

`tools\windows\build_indeo.cmd` builds `build-win\mw3indeo.exe`, the
32-bit helper that plays the movies through the install's own Indeo 5
codec (fmv.md, The Indeo helper): `clang-cl -m32` under `vcvarsall x86`,
one file, Windows' own libraries, the CRT linked in, a GUI program (no
console when mw3 starts it). With it beside `mw3.exe` the movies need no
FFmpeg and no import. It does that one job, and its version details say so
(`tools\indeo\mw3indeo.rc`, BT-226: a player's virus scanners guessed at
1.13.0's package, where it was the one program without any). Its version is
its own, not the release's: raise it with a change to its code only. The
build leaves out times and paths (`/Brepro`), so the same code and the same
Visual Studio, SDK and LLVM give the same file in any folder and any release.

Its development check is a program of its own, `mw3indeo_check.exe`
(`tools\windows\build_indeo.cmd build-win check`), never in a package: the
same codec code (`tools\indeo\indeo_codec.h`), from the repo, with the install at
`C:\Games\MW3` (any 1.0 or 1.2 install; the reference frame from any
full `ffmpeg` with the Indeo 5 decoder, as the package's DLLs come
without `ffmpeg.exe`):

    ffmpeg -i C:\Games\MW3\video\C1M1.AVI -vf "fps=15,select=eq(n\,100)" -frames:v 1 -f rawvideo -pix_fmt rgb565le ref100.565
    build-win\mw3indeo_check.exe C:\Games\MW3\Ir50_32.dll C:\Games\MW3\video\C1M1.AVI 100 c1m1-100 ref100.565 > check.txt

`check.txt` says whether the codec loaded and ICOpen gave its driver (its
name and description), the movie's size and frames, every frame decoded in
order (key frames and the frames between, as the player decodes them) with
the time a frame, frame 100 written as `c1m1-100.bmp` and `c1m1-100.565`,
its PSNR against FFmpeg's decode of the same frame (the optional last
argument; `fps=15` keeps FFmpeg's frame n the AVI's sample n, repeating the
picture for the packets Indeo gives none for, 105 of C1M1's 690;
FFmpeg's Indeo 5 is its own decoder, so close, not equal), and
which `ir50*`, AVIFile and VfW DLLs the process loaded.

## Packaging

`tools\windows\package.cmd` makes the package for other players:
`build-win\dist\mw3-<git describe>-win64\` and its `.zip`. It configures
its own tree, `build-win-pkg\`, from scratch with `-DMW3_PACKAGE=ON` (mw3 and
mw3import then carry no development copy of the game: only the player's
install, through the finder or mw3.cfg's `install=`, which `mw3import`
reads too), builds `mw3` and `mw3import`, then the 32-bit Indeo helper
(`build_indeo.cmd build-win-pkg`, in a child shell for its x86 vcvars), and
collects:

- `mw3.exe`, `mw3indeo.exe` (the movies through the install's own codec;
  mw3 starts it when it is beside it), `mw3import.exe` (the fall-back:
  the movies converted when the helper cannot play them, and a disc
  image's music) and the DLLs their builds copied beside them
  (SDL3, SDL3_ttf, SDL3_sound, FFmpeg's nine), plus the Visual C++
  runtime from Visual Studio's redist folder (app-local);
- `README.txt` and `THIRD-PARTY.txt` (`tools\windows\dist\`), each
  `deps\*` folder's own `LICENSE*`/`COPYING*` files under `licenses\`,
  pl_mpeg's, miniz's, and `licenses\ffmpeg-configuration.txt` (`mw3import
  --version`: FFmpeg's version and configure line, naming the libraries
  built into its DLLs);
- `portable.txt` (`tools\windows\dist\`), in the portable zip only. After the usual zip, the same folder with
  `portable.txt` (rekit/portable.h: a copy keeps the player's files in `user-data` beside the programs) becomes
  `<zip>-portable.zip`, and the mark is deleted again before the Setup is made from the folder (`installer.iss`'s
  `Excludes` leaves it out too). The usual zip stays unmarked because it is the one every updater fetches: released
  kits' in-game updates (the catalog's `files.windows`, else the recipe) and launchers' game installs (the catalog's
  `files`, then `assets`) by exact name, and launchers up to 2.3.3 their own update from any `BattleTech-Launcher-*`
  ending in `-win64.zip`. None of them strips the mark, so a marked updater zip would turn every copy portable. The
  portable zip has no catalog, recipe or old-names entry, and its name never ends in `-win64.zip`.
  `tools/package/test_zip_portable.py` holds `package.cmd`, `installer.iss`, `combined.cmd` and `old_names.py` to that.

**The installer**: then `MW3-Rebuild-Setup-<git describe>.exe` beside the
zip, made by Inno Setup's compiler from `tools\windows\installer.iss`
(`iscc /DAppVersion=... /DDist=<the folder> /O<out>`). It installs the
package folder to `Program Files\MechWarrior 3 Rebuild` (or, for a player
without administrator rights, "only for me" in the user's Programs folder),
with a Start-menu shortcut to the launcher, mw3launcher.exe ("MechWarrior
3"), one straight to the game, mw3.exe ("MechWarrior 3 (no launcher)"), one
to the read-me, a desktop shortcut to the launcher, "MechWarrior 3" (ticked
by default), the rebuild's `LICENSE.txt` as its licence page, and
an uninstaller. The game writes nothing in that folder, so the uninstaller
leaves `%APPDATA%\BattleTech\MechWarrior 3` (settings, pilots, saves, the
imported movies and music, a disc install) and says so. The same AppId
every version: a new installer upgrades in place. Without Inno Setup
`package.cmd` still makes the folder and zip and says no installer was
made.

MechWarrior 3 alone's Setup (`/DStem=Mech3`, 2026-11-28, the kit's DESIGN.md,
Where a game lives) installs into the family folder instead:
`<root>\MechWarrior 3`, the root being `battletech-root.txt`'s when it is this
install mode's, else `{autopf}\BattleTech` (only for me by default:
`PrivilegesRequired=lowest`; all users an option). It writes the folder's mark
(`rebuild-game-folder.txt`, `game=mw3`), makes `install\` writable by every
user for an all-users install, and records the folder above as the family
root (`by=mw3`). The folder page refuses a folder holding anything that is
not this game's. An earlier MechWarrior 3 alone (the launcher's AppId, all
users) keeps its scope (found from an only-for-me run, the Setup starts
again with `/ALLUSERS`). It is installed in place when the Setup runs
silently with no `/DIR` (an earlier kit's update, which restarts the old
path) or when it is in a folder the player picked. In its old default,
`Program Files\MechWarrior 3 Rebuild` (or Program Files (x86), or the user's
Programs, as the kit's `old_defaults` counts them), it moves: this install
goes in first, then the old uninstaller removes its own files, the shortcuts
it took are made again and exact-target taskbar pins are repointed. A copy of
this AppId left in an old default that way (installed in place by an earlier
kit's update) moves at its next update, whose Setup gets `/DIR=<family
root>\MechWarrior 3`: its own uninstaller is now this install's, so the old
folder loses only the files its `rebuild-files.sha256` names and its old
`unins000.*`, then the folders left empty; `install\` and anything else stay. The uninstaller
removes the mark and the folder only when nothing else is left in it.

**A Setup stopped part way.** Windows shutting down ends a Setup where it is,
and nothing is taken back. So:

- `mw3.exe` is the last file written. Until then the old game is there, with
  some of the new version's files beside it, and updates again.
- Nothing is removed before that, and `assets` and `licenses` are never
  emptied: a player's file may be in them. **A file a version no longer ships
  must be added, by its exact name, to `RemoveEarlierNames`** in
  `installer.iss`. Every release from 1.2.3 to 1.13.0 was compared:
  `assets\launcher\plate.png` and SDL's old notice are on it. Pirate's Moon's
  and MechWarrior 1 Remake's programs, which a combined package once put in
  the same folder, go only when their sum is one of ours (`known-files.txt`)
  and no copy of that game is installed there: by its own Setup for one user
  or all, by the launcher (`rebuild-game.txt`), or unpacked there and started
  (its `rebuild-program.txt`). When unsure, they stay.
- The next Setup, and the uninstaller, remove the half-written files
  (`is-*.tmp`) a stopped one left in the program's own folders, never in
  `install`, `video` or `music`. The next Setup also removes a stopped first
  install's uninstaller, which has an empty list and can't run.
- The folder gets the game's mark before the first file, once the Setup's own
  check has passed it, so a first install that was stopped can be finished.
  The mark only names the game; a copy counts as installed by its program. A
  Setup that fails and takes its files back takes the mark too.
- One update still removes the old game first: a MechWarrior 3 alone of 1.8.2
  or before, updated in place, whose own uninstaller must run before the first
  new file. A stop just after leaves no game; the saves and the copied game
  files stay, and running the Setup again installs it.
- re-kit's `tools/windows/stopped_setup_cases.ps1` stops a stand-in Setup
  after its first, middle, last but one and last file and checks all of this,
  with the Setup before it as the break.

**Uninstalling** removes what the packages brought and keeps a player's
file, with its folder:

- Nothing is deleted whole. Inno removes the files the last Setup installed,
  `[Code]` the ones earlier versions had (`RemoveEarlierNames`) and the
  folders in `assets` and `licenses` left empty.
  A shortcut that gets another name must be removed there by its old one.
- `install`, `video` and `music` are the player's: removed only when empty.
- `UninstallLogMode=overwrite` must stay: Inno would otherwise add an update's
  list to the one before.
- With a player's file left in the folder its mark stays too: the folder is
  still this game's. With none, the mark and the folder go.

Inno Setup without administrator rights, through scoop (its extras
bucket unpacks it into the user's folder, `iscc` on the PATH):

    scoop bucket add extras
    scoop install extras/inno-setup
    iscc /?

**The package exe is a GUI program**: `-DMW3_PACKAGE=ON` on Windows links
`mw3.exe` for the Windows subsystem (`/SUBSYSTEM:WINDOWS
/ENTRY:mainCRTStartup`, so `main` stays the entry), and no console window
opens beside the game. With no console, its output goes to `mw3.log` in
the write dir, the start before's kept as `mw3.old.log`
(`sdlfe::log_to_file`), and the helpers it starts (mw3import, the Video for
Windows helper; console programs) start without a window of their own
(`sdlfe::start_child`: SDL's background process, `CREATE_NO_WINDOW`). The
development build stays a console program. `mw3import.exe` stays one too,
for `mw3import --cue` from a prompt.

The package's FFmpeg is FFmpeg's own code only (LGPL v2.1+, no other
library inside), so its notice is FFmpeg's licence and configure line
(`licenses\ffmpeg-configuration.txt`, from `mw3import --version`).

`check_dist.ps1` then checks with `dumpbin /dependents` that every DLL the
exes and DLLs import is in the folder or Windows' own (System32 or an
`api-ms-win-*` set; the VC++ runtime must be in the folder), and that no game
file is in it. `mw3.exe` has a version resource (ProductName "MechWarrior 3
rebuild", the version from `git describe`, the commit count as the build
number; `tools\windows\version.rc.in`) and our placeholder icon
(`tools\windows\mw3.ico`, a green reticle drawn by `make_icon.py`;
nothing of the game's or MicroProse's). `mw3 --version` and `mw3import
--version` print the version and need no window, so they show over ssh
that the programs and every DLL load.


- The install: `mw3.exe C:\path\to\MechWarrior3`, or an `install=` line in
  `mw3.cfg` in the write dir (`%APPDATA%\BattleTech\MechWarrior 3\`).
- Any version's data runs (assets.md, Data versions); `mw3` prints which at
  start ("data version 1.2", "1.0", "1.0 with 1.2 files" with the counts, or
  the files that are neither). An install with the 1.2 `Mech3.exe` copied
  over older data (seen on one PC) is older data: 1.0's `reader.zbd` lacks
  hud.zrd's 1152x864, 1280x1024 and 1600x1200 blocks (it has 800x600 and
  1024x768), and its `interp.zbd` and campaign 3's missions differ.
- The movies: through `mw3indeo.exe` beside `mw3.exe` and the install's
  Ir50_32.dll (The Indeo helper), with nothing imported. Without the helper
  (or when it fails), on a player's first plain start, when the write dir's
  `video\` lacks the install's movies and `mw3import.exe` is beside
  `mw3.exe`, mw3 runs it for the missing ones with a small progress window
  (about a minute for the 19; fmv.md section 6). Without the importer the
  game plays without movies, as before; `--import` runs it again after a
  failed try, `--no-import` skips it. A set made on another machine can be
  copied into `video\` instead.
- The music: `mw3import --cue "D:\path\disc.cue" --music-only` writes a
  disc image's audio tracks as `music\trackNN.wav` in the write dir
  (fmv.md section 6, Music).
- Fullscreen by default (borderless, the desktop's size, the frame fitted);
  `--windowed`, `--window WxH` or `windowed=1` in `mw3.cfg` keep a window.
- It must run in a desktop session: over ssh there is no swapchain
  (`SDL_ClaimWindowForGPUDevice` fails with 0x887A0022).

## A crash

Windows' event log (Application, event 1000) gives the exception code and
the fault offset in mw3.exe. The build keeps symbols (mw3.pdb beside the
exe), so `llvm-symbolizer --obj=build-win\mw3.exe --inlining
--relative-address 0x<offset>` names the function and line.

## The renderer

`sdl_render3d.hlsl` is the Direct3D 12 twin of `sdl_render3d.cpp`'s Metal
shaders; CMake runs `dxc` on it for each entry point and the renderer takes
DXIL when the device offers it. The viewer (`tools/viewer`) is Metal only.

`sdl_render3d.glsl` is the Vulkan twin (Linux, and anywhere
`glslangValidator` is found): the same maths in GLSL 450, compiled per
stage (`-DVS`, `-DFS_TEX`, `-DFS_FLAT`) to SPIR-V headers in
`build/spirv/`, with SDL GPU's Vulkan sets (vertex uniforms 1, fragment
combined image-samplers 2, fragment uniforms 3). GLSL rather than the HLSL
through glslang because SDL's Vulkan backend wants combined image-samplers,
which HLSL's separate texture and sampler do not give. The renderer takes
DXIL, then SPIR-V, then MSL, whichever the device accepts. Checked on the
Mac through MoltenVK (`brew install molten-vk`;
`SDL_GPU_DRIVER=vulkan SDL_VULKAN_LIBRARY=/opt/homebrew/lib/libMoltenVK.dylib`):
c1m1's frame 60 identical to Metal's, every pixel.

## Not yet built on Windows

The tests (`mw3tests`, `mw3sdltests`; several use POSIX process calls,
guarded), `mw3import` (FFmpeg), the viewer's shaders.
