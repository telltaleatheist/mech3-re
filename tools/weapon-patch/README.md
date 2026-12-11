# Add weapons to MechWarrior 3 1.2's mech lab

Two ways to add rows to the mech lab's weapon table, so weapons defined in `weapons.zrd` can be fitted to a mech.
The example, `rows-plain-ppc.txt`, adds the plain PPC, which the game defines and names but never offers. The stand-in
DLL also lets a turret in `aiTurrets.zrd` have limits on how far it aims up and down (A turret's up and down limits,
below).

This folder holds no game files and no built files. It stands apart from the rebuild in this repository; no game
build uses it.

Made with AI assistance, by Claude.

**Both routes have run on a real game with the plain PPC; large row lists are unproven.** See What was tested.

## Which route

| | Stand-in DLL (`proxy/`) | Patched copy (`patch_weapons.py`) |
|---|---|---|
| What it does | replaces `IFORCE2.dll` with a small DLL that adds the rows in memory when the game starts | writes a new exe with the rows in it |
| `Mech3.exe` | not touched | a changed copy, same size |
| Launchers | works without editing the exe, so a launcher's hash check still passes (run through a launcher that checks the exe's hash: works) | a launcher that verifies the exe's hash will refuse it, and that's for its author to allow |
| Weapons in all | 127 at most, unproven past the lab's lists (What was tested) | 49 |
| Exes | official 1.2, NOCD 1.2, and either with ZipperFixup: anything else is left alone | only the ones in `ACCEPTED` |
| Needs | nothing: the zip's `install.cmd` | Python |
| Antivirus | **may be flagged** | less likely |
| A turret's `PITCH` | read | ignored |

Use the stand-in unless you have a reason not to. Use the patched copy if your antivirus objects, or you want one file
you can start beside the original.

**Antivirus:** the stand-in replaces a DLL and changes game code in memory, which is what some malware does, so a
scanner may flag or quarantine it. You can read and build the source yourself. If `IFORCE2.dll` disappears, the game won't
start: restore it (below) or take it out of quarantine.

## The stand-in DLL

1. Unzip the whole release zip to its own folder. Don't paste its files into the game folder.
2. Drop your game folder onto `install.cmd`. It tells you what it did, or why it stopped.
3. Start the game the way you always do, and look for the plain PPC in the mech lab's weapon list.
4. If it isn't there, send `weapon-patch.log` from your game folder. `restore.cmd` undoes it all the same way.

`install.cmd` needs nothing else installed. It renames the game's `IFORCE2.dll` to `IFORCE2o.dll`, and copies in the stand-in, from `install-files\`, and `weapon-rows.txt`. It stops if the folder has neither `Mech3.exe` nor `Mech3fixup.exe`, if `IFORCE2.dll` is missing, or if the
`IFORCE2.dll` there is already ours (any version) with no `IFORCE2o.dll`, which means the original was overwritten: put that back first. It keeps a `weapon-rows.txt` that's already there. `restore.cmd` deletes only our own file, and only with `IFORCE2o.dll` there to put back.

**To update** from an older version, drop your game folder onto the new version's `install.cmd`, the same way. With `IFORCE2o.dll` there, it replaces `IFORCE2.dll` only when that is a stand-in an earlier release shipped (it knows each one's sha256), and keeps `IFORCE2o.dll` and `weapon-rows.txt`. If `IFORCE2.dll` is already this version, it says so and changes nothing. It stops, changing nothing, if `IFORCE2.dll` looks like the game's own (61,440 bytes) while `IFORCE2o.dll` is there too, or is something it doesn't recognize, such as another mod's.

**If the game says `IFORCE2o.dll` was not found,** the stand-in is in the game folder without the original beside it. Put the original `IFORCE2.dll` back, 61,440 bytes, then run `install.cmd`.

To change your rows, edit `weapon-rows.txt` in the game folder with any text editor. Each time the game starts, the stand-in writes two lines to `weapon-patch.log` beside it: how many weapons it added or why it added none, such as
`weapon-rows.txt line 3: family is not 0..14`, and then whether it reads the turrets' `PITCH`. **Past that, it never stops the game:** a bad row, a missing file or an exe it doesn't recognize means no changes at all, and the game runs as usual.

### A turret's up and down limits (PITCH)

In the original game every turret can aim from straight down to straight up: `aiTurrets.zrd` sets only how far one
turns side to side (`LIMITS` / `YAW`). With the stand-in installed, a turret's `LIMITS` may also hold `PITCH`, the
lowest and highest it aims, in degrees, from -90 (straight down) to 90 (straight up), the lower first:

    "tur_srm", [ ..., "LIMITS", ["YAW", [-30.0, 30.0], "PITCH", [0.0, 60.0]] ]

That turret then aims only from level to 60 degrees up. A target below or above that is outside its reach: the turret
stays where it points and doesn't fire. Without `PITCH` a turret is as in the original. A turret's record applies to
every turret whose name starts with it (`tur_srm` is `tur_srm01` to `tur_srm08` in Op 1), in every mission.

`aiTurrets.zrd` is in `zbd/reader.zbd`. The easy way to change it is the turret table on the weapons check page
(`web/index.html`, "Edit the turrets"; nothing is uploaded):

1. Keep a copy of the game's `zbd/reader.zbd` (rename it, for example to `reader-original.zbd`).
2. Drop `zbd/reader.zbd` on the table. Every turret shows in a row: its health, `YAW` low and high, `PITCH` low and high.
3. Type the numbers. For a turret that can't fire straight down, give it a `PITCH` low of, say, -10 (and a high of 60).
   Empty both boxes of a pair to take that limit away. A box marked in red says what's wrong right below its row.
4. Click Download reader.zbd and put it in the game's `zbd` folder in place of the old one.

Unchanged, the download is the very same file; changed, only `aiTurrets.zrd` in it differs. The other way: edit
`aiTurrets.zrd.json` in the zip `unzbd mw reader` writes, and put it back with `rezbd`, as for `weapons.zrd` (Adding a
definition).

How the table works: `web/reader-zbd.js` reads and writes the `reader.zbd` archive and its `.zrd` files in the browser, in
the formats mech3ax's `unzbd` and `rezbd` use (written again in JavaScript, about 150 lines, rather than added to the
gamez wasm: every other file and its table entry go back byte for byte, and a number keeps its bits unless its box
changed). `web/turret-edit.js` makes the table, finds each key the way the game does (depth first), and checks the edited
file with `web/mech-check.js`'s turret rules (T0 to T5) plus its own (a number in each box, a pair's two limits or
neither, health above 0, a `YAW` low below its high). `test_turret_edit.py` holds it to a made-up `reader.zbd` and, when
there, the game's own, against `unzbd` and `rezbd`, and runs the page in a headless Chrome (Running the checks).

The stand-in reads `PITCH` with or without weapon rows, but only on the exes it adds rows to (the table at the top); on any other its log says so and the turrets are as in the original.
The patched copy doesn't read `PITCH`: the exe has no room to spare for it beside the rows' names. This rebuild reads
the same key with TURRET PITCH on (`turretpitch=1` in `mw3.cfg`).

Check the file first (below): `python tools/weapon-patch/check_mech.py aiTurrets.zrd.json`.

### Building it yourself

The zip's DLL is built from this source with mingw (`i686-w64-mingw32-gcc`), and Python runs the tools; neither is needed to install. In the zip the Python tools are under `tools\`; building needs this repository's layout. The command is in `proxy_install.py`, and the same source and compiler give the same file:

    python tools/weapon-patch/proxy_install.py build --out IFORCE2.dll
    python tools/weapon-patch/proxy_install.py install "<game folder>" IFORCE2.dll rows.txt
    python tools/weapon-patch/proxy_install.py restore "<game folder>"

To check a row file first, against your own `reader.zbd`, DLL and exe:

    python tools/weapon-patch/proxy_install.py check "<game folder>" rows.txt

`package/make_zip.py` makes the release zip, and refuses a DLL that isn't the tested one. `package/test_install_cmd.py` runs both scripts on Windows `cmd` with dummy files.

## The patched copy

    python tools/weapon-patch/patch_weapons.py Mech3.exe rows-plain-ppc.txt Mech3-ppc.exe

Run it in your game folder, or give the folder with `--game-dir`, so it can read `zbd/reader.zbd`. It writes a new file, never
changes your exe, and refuses to write over a file that exists. Keep the patched exe beside the original and start it from there.

It takes one of the exes in `ACCEPTED` at the top of `patch_weapons.py`. Today that is the official 1.2, sha256
`95bc2c114c9b2e5c5ada8e40ca78cc79470f862e45313ffad0d1e8e6d4d916bf`, which also wants the disc in the drive or a mounted image.
Anything else is refused, including an exe already patched.

## Adding a row

One line for each weapon:

    # name  family  tech    ammo  label
    PPC     3       sphere  no    0x2fd

Any number of spaces or tabs goes between the columns, so you can line them up. A line starting with `#` is a note and is
not read: a row of your own must not start with one.

- `name`: the weapon's key under `BALLISTICS` in `weapons.zrd`, in exact case.
- `family`: 0 to 14. Copy a similar weapon's.
- `tech`: `clan`, `sphere`, `both` or `none`.
- `ammo`: `yes` or `no`.
- `label`: the lab's name, as a message id in your `Mech3Msg.dll`. A resource editor such as Resource Tuner shows the ids.
  Keep the `0x`: `0x307` and `0x00000307` are the same id, while `307` without it is a different one, read as a decimal number.

Always add at the end of your list and keep the order: saved loadouts hold a weapon's position.

A row needs a definition in `weapons.zrd`. The game has 12 without a row, most not meant to be mounted (`LANDMINE`, `NUKE`,
`lb2xburst`); of those, only the PPC has been tried. A brand-new weapon works too: a player added one with its own definition and
label, and its damage, range, weight and slots all came out right in the game. `ammo` has to match the definition: in every row the game has, `yes` means its `MASS` has an `ammo` entry, so the tools refuse
a mismatch, and each tech in the row needs its own `MASS` entry.

### Adding a definition

Use [mech3ax](https://github.com/TerranMechworks/mech3ax)'s `unzbd` and `rezbd`, which read and write reader archives. Keep a copy of the
original `zbd/reader.zbd`:

    unzbd mw reader "zbd/reader.zbd" reader.zip
    (in reader.zip, edit weapons.json: add your weapon's name and list at the end of BALLISTICS)
    rezbd mw reader reader.zip "zbd/reader.zbd"

Copy a similar weapon's list and change what you want: `DAMAGE`, `MASS` (tons and slots, for `clan` and `sphere`), and so on. It reuses that weapon's model and sounds. Keep whole numbers and decimals as the
original has them, as the game tells them apart. Leave out `DESC` and the HUD shows your weapon's name as you spelled it; or give a `DESC` your DLL knows. Then add its row, and try it with `proxy_install.py check`.

### Checking weapons.json

`check_weapons.py` reads the `weapons.json` you edited, before `rezbd`, and lists every problem with its line and what it means in the
game. Add your rows and the `Mech3Msg.dll` you play with to check those too, and `sounds.zrd.json` (from the same `reader.zbd`)
to check the sound names. `--soils soils.zrd.json` is for a mod that changes the ground types:

    python tools/weapon-patch/check_weapons.py weapons.json --rows weapon-rows.txt --msg-dll Mech3Msg.dll --sounds sounds.zrd.json

Valid JSON isn't enough. A pasted line with one `]` too many closes the weapons list (`BALLISTICS`) early: every weapon after it
lands outside the list, the game never reads them, and their rows show 0 tons in the lab. The check says where the list closes and
which weapons fell out. It also checks that each entry is a name and its list of fields, that no weapon or field is there twice, the
rows' own rules (above), and every `DESC` and `MILITARY_NAME` against the DLL.

It also reads each field as the game does. Some numbers the game takes as the four bytes they are, without asking which kind was
typed: `VELOCITY [900]` reads as almost 0 (write `900.0`), `FLYOUT_HEALTH [1.0]` as over a billion. Others it ignores unless they are
the right kind (`MASS` `ammo [2.5]` is skipped). It flags fields the game never reads, a field it finds first inside an earlier
block (a weapon's `HEAT` after its `IMPACT` takes `IMPACT`'s), ground types under `IMPACT` the game doesn't know, `BURST` and
`U_DESIGNATE_AIRSTRIKE` names missing from the list, a weapon named earlier inside another (the game finds that one first), a
missing or zero `FIRE_RATE`, lists longer than the game has room for, and sound names `sounds.zrd` lacks. The field table it works
from sits in `web/weapon-check.js` and is the modding reference's (`docs/modding-reference.md`); the test holds it to that and to
the ported readers. Animation, model and effect names aren't checked yet: they live in each mission's own files.

`web/` is the same check as a page that runs in the browser and sends nothing anywhere: open `web/index.html`. `proxy_install.py check
<game folder> rows.txt --weapons weapons.json` runs it in place of reading `zbd/reader.zbd`, then checks the names against your exe.

### Checking a world (gamez and anim)

`check_gamez.py` reads the zips `unzbd` writes for a world's `gamez.zbd` and `anim.zbd` (or their folders, or one folder
holding them), and `weapons.json` if given, before `rezbd`, and checks what `rezbd` doesn't:

    python tools/weapon-patch/check_gamez.py gamez.zip anim.zip weapons.json

- every index points at something that exists: a material's texture, a polygon's material and points, a node's model, every
  node a node names (parents, children, the world's lights and partitions, the camera's world and window);
- each link between nodes is written in both of them, and every child of the world is in its child list or a partition (the
  game draws the world by going down those, so a node neither reaches isn't drawn);
- the chain of free node slots, from `node_last_free` in `metadata.json` through each free (`Empty`) node's `parent_indices`,
  never reaches a node in use. Nodes added past the end of the list need it: the game hands free slots out without looking,
  so one it reaches is wiped in play and the world crashes. Point the last free node's `parent_indices` at the new length of
  the list (`docs/gamez.md`, Adding nodes);
- decimals where the game needs whole numbers, names longer than the file keeps (`rezbd` cuts them without a word), more
  materials, models or nodes than `metadata.json`'s arrays hold, and as many vertex colors as points;
- every node an animation names is in the world beside it: its node, its root, its objects and nodes (or a light or sound
  node an animation before it made). As the mission loads, the game stops reading the animations at the first name it
  can't find, and the mission crashes as it starts, so an `anim.zbd` only works beside the `gamez.zbd` it was made for
  (`docs/anim.md`, the fixup pass). Activation prerequisites naming a missing node are a warning: the game drops all of
  that animation's prerequisites;
- `anim_def_names` (and `script_names`) in step with the files, the animations connectors draw, and names past the 31
  characters the file keeps;
- every animation and model a weapon names in `weapons.json` is in this world: `weapons.zrd` is shared by every world, so
  each world's files need them all. The game's own files miss four (`docs/fixes.md`, Candidates: effects no world has).

Calls from one animation to another by name aren't checked: the game's own files name dozens per world that don't
exist, which does nothing.

The page has it too (`web/gamez-check.js`, below the weapons check). It takes zips, `.json` files and whole folders, and runs in a
Web Worker: a whole world with its animations takes about two seconds there.

### Editing a world's models (gamez)

`edit_gamez.py` makes the model edits modders have been doing by hand in `nodes.json`, `models.json`, `materials.json` and
`textures.json`, from the zip `unzbd` writes for a world's `gamez.zbd`, and writes a zip for `rezbd` plus a plain list of what it
changed, where and why (`what-was-changed.txt`, also in the zip):

    python tools/weapon-patch/edit_gamez.py gamez.zip -o out.zip look Laser_Large --weapons weapons.json
    python tools/weapon-patch/edit_gamez.py gamez.zip -o out.zip texture laser_red.flt my_texture
    python tools/weapon-patch/edit_gamez.py gamez.zip -o out.zip copy hvy_gauss.flt railgun.flt
    python tools/weapon-patch/edit_gamez.py gamez.zip -o out.zip bullets

- `look WEAPON`: a weapon's own look. Copies the node its FLYOUT MODEL names (with the nodes under it) under a new name and gives
  the copy's model a texture of its own; the list ends with the line to change in `weapons.json`. A flyout several weapons share
  (all the red lasers fly as `laser_red.flt`) is never edited, only copied.
- `texture NODE TEXTURE`: a new texture entry, a copy of the material and a copy of the model, the node pointed at the copy. A node
  with no model of its own (a weapon's top node) uses the nodes under it that have one; with several it refuses and lists them, and
  `--only` takes the numbers to use.
- `copy NODE NEW_NAME`: the node and everything under it, with no parent (like the weapon nodes the game finds by name).
- `bullets`: the machine gun's tracer, one point of light, becomes the thin streak of the autocannon's (found by name).

Each run first says which of the game's worlds (c1, c2, c3, c4, c4b, t1) the gamez is from, at the top of the list:
"This is c4's gamez (stock or edited from it). Put the result back in the c4 folder." Every world has its own node and
model numbers, so an edit made on one world's gamez and put in another's folder crashes that world. It is told by what
edits leave alone (the first texture names, a few nodes by number, and at least the stock counts of textures and nodes;
the table is `WORLDS` in `web/gamez-edit.js`), not by the whole file, so an edited world is still named. One that matches
none says "World not recognized" and is edited all the same. The page names its download after the world
(`c4gamez.zbd`, or `gamez.zbd` when not recognized): rename it to `gamez.zbd` when you put it in the game.

Nodes go at the end, so the chain of free node slots is moved past them (`docs/gamez.md`, Adding nodes: the last free slot's
`parent_indices`, or `node_last_free` when the chain starts at the list's end), and a model's `parent_count` stays the number of
nodes that use it. The sizes in `metadata.json` are raised when the new counts reach them. Every operation checks first and
changes nothing when it refuses. Numbers come from the real array lengths.

**A new texture name** is only a name in `textures.json`. At mission load the game looks for a picture of that name (without
the extension, capitals ignored) in its texture files; a name no file has gets the 8 by 8 red and green placeholder
(`zimg_texture.cpp`, `load_texture`), no crash. Adding a picture is not done by this tool.

The page takes the world's `gamez.zbd` itself and gives back the edited `gamez.zbd` and `what-was-changed.txt` (the JSON files,
as `unzbd` writes them, go in and out too, as a zip). It reads and writes the `.zbd` with mech3ax's own gamez code compiled to
WebAssembly (`wasm/`, `web/mech3ax-gamez.wasm`, `web/gamez-zbd.js`): nothing is uploaded.

The page has it too (`web/gamez-edit.js`, below the world check): the operations are plain functions over the five parsed files
with no file access, so the code is the same in both. `test_gamez_edit.py` runs both twins on made-up worlds (counts, numbers,
the chain, shared things untouched, refusals changing nothing, the gamez check quiet on every result, the same files and list
from both, the world each made-up world is taken for and its line) and switches off each step in turn;
`test_gamez_edit.py --stock DIR --rezbd PROGRAM` runs every operation on the stock worlds (from `unzbd`) and writes each
result with `rezbd`; `test_gamez_edit.py --worlds [GAME]` has both twins name each stock world's `gamez.zbd` as unpacked by the
page's wasm (`--extra FILE=WORLD` adds an edited one).
`test_gamez_zbd.py` holds the wasm to `unzbd` and `rezbd` on the game's own worlds (`wasm/README.md`).
`test_gamez_page.py` runs the page itself in a headless Chrome on t1, files dropped and chosen as a modder does: after
"Start over" the page must be as a fresh one (no files, no edits) and the next download the bytes a fresh page gives,
also when the world dropped before it already held an edit.

### Checking a mech (dfn_<mech>.zrd)

`check_mech.py` reads the `dfn_<mech>.zrd.json` files `unzbd` writes from `reader.zbd` (a mod's new mech too), and
`weapon-rows.txt` if your mod adds weapons:

    python tools/weapon-patch/check_mech.py dfn_madcat.zrd.json --rows weapon-rows.txt

It reads each field as the game does (the same kinds of mistakes as the weapons check: the wrong kind of number, a short
list, a field the game never reads or finds first inside an earlier block) and checks what the mech reader acts on:

- `version` must be 2 and `configurations` must be there: the game refuses the mech otherwise, and the original crashes
  later when it frees it;
- each loadout's armor adds up to what its tonnage gives (16 points a ton, ferro-fibrous 19.2 for Clan mechs and 17.92 for
  Inner Sphere ones; the game only logs a mismatch, as with the Elemental's own file);
- weapons the game knows (its 37 and your rows', capitals don't count), at most 16, each on a firepoint the `firepoints`
  block has, in groups 1 to 5, with `extra` inside `ammo` (the Sunder's own file has one beside it, which only this rebuild
  loads);
- part names (`firepoints`, `ammo`, `equipment`), equipment names (exact, capitals too), `endosteel`, and the camera
  views, canned effects and gaits the game looks up.

The page has it too (`web/mech-check.js`). The game's own files give three notes: the Elemental's armor, the Strider's
`recoil_slide` written as text, and the Sunder's `extra`. Skins aren't checked yet.

### Checking a mech's model (mechlib)

Give `check_mech.py` the mech's models from `unzbd mw mechlib mechlib.zbd mechlib.zip` too, `mech_<mech>.flt.json` and
the low-detail `mech_<mech>_1.flt.json`, beside its `dfn_<mech>.zrd.json` (the cockpit's `_hud` model and other models
are skipped):

    python tools/weapon-patch/check_mech.py dfn_madcat.zrd.json mech_madcat.flt.json mech_madcat_1.flt.json

It checks what the mech's build looks up in the tree: the feet (the original crashes without them), the other parts
(`hip`, `torso`, `head`, the arms, thighs and calves; hands are optional, four stock mechs have none), the same parts in
the low-detail model, toes numbered from `01` (`ltoe01`, `ltoe02`...), the `butt` node the jump jets' flame comes from,
and each of the definition's firepoints: in the tree and under one of the parts (the original crashes otherwise).

A firepoint's `part` in the definition and the part the model puts it under do different jobs. The definition's part
is the mech lab's location and decides which part's loss destroys the weapon, and which arm fires in the side views.
The model's part is where the weapon fires from and where weapon critical hits look for it. Most stock arm weapons sit
under the hand while the definition says the arm, which is fine, as the hand goes with its arm. A note marks a firepoint
the two put on different limbs (an arm, a leg, or the body). Such a weapon outlives the model's arm and fires from
where that arm was; under a hand, it stays on the mech but never fires again. The stock models give two such notes,
both the Champion's (`firepoint05` and `firepoint06`, side torso in the lab, on the arms in the model). The rules are
in `docs/damage.md`, Which part a weapon belongs to.

### Checking the sounds (sounds.zrd)

Give `check_mech.py` the `sounds.zrd.json` file too (any file whose name starts with `sounds` is checked as one):

    python tools/weapon-patch/check_mech.py sounds.zrd.json

It checks what the sound reader acts on: `SYNTAX` 2 (anything else makes the game read the file the older way), the
`SETS` pairs, each sound starting with its name and its file, the words a sound takes and the values after them (`RANGE`
and `QUEUE` take decimals, `VOLUME` goes from 0 to 1, a word by itself such as `3D` takes no list), a `SUB_SET` naming
only sets written above it, a sound name twice in one set, and in `SOUND_GROUPS` each group's one name (a second word
that isn't a keyword renames the group), its keywords' numbers, a group name twice, and entries naming a sound or group
that doesn't exist. The game's own file gives notes only: three `VOICE_QUEUE`s, the AMS's `3D` list, the six ammo groups'
`PLAY_COUNT`, and six names that point nowhere (`docs/discoveries.md`, Sound).

### Checking a mission's files (targets, aiv, detail.zrd, aiTurrets, the scripts)

The same tool checks the files modders reach less often. Each mission's reader archive (`unzbd mw reader
"zbd/c1/reader1.zbd" c1-reader1.zip`, one per mission) holds `targets.zrd.json`, `aiv.zrd.json` and the regions
`reg_*.zrd.json`; the world's `anim.zbd` (`unzbd mw anim`) gives `metadata.json` with its animations' names; the main
`reader.zbd` holds `detail.zrd.json`; and `unzbd mw interp "zbd/interp.zbd" interp.json` writes the scripts:

    python tools/weapon-patch/check_mech.py c1-reader1/targets.zrd.json c1-reader1/aiv.zrd.json c1-reader1/reg_*.zrd.json anim-c1/metadata.json
    python tools/weapon-patch/check_mech.py detail.zrd.json interp.json

- `targets.zrd`: each target's side first, its keys and their lists, `health_below` in threes, and a `destroy_anim`
  the world's animations have (an animation of that node whose name starts that way): without one the game makes no
  target, and a target with no `destroy_anim` at all keeps none of its health, name or switches.
- `aiv.zrd`: each vehicle's kind, place, facing and side, its tags and their numbers (the game copies each number's
  bytes as they are, so a whole number where a decimal goes reads as almost 0, and the other way round as a huge
  wrong number), `p12`'s mech, orders inside `vlist` (one left loose outside it is skipped by the original), each
  order's 17 items and its region (one with no `reg_<name>.zrd` beside the file acts as if it had none), and the three
  lancemates' names, which get their radio voices only spelled exactly.
- `detail.zrd`: the settings the game reads, each a list of ( condition value ) pairs, the conditions' names and
  operators, the value names (exact, capitals too), and pairs after a `DEFAULT`, which the game never reaches. It sets
  the options only on a first start.
- `aiTurrets.zrd` (in the main `reader.zbd`): the `TURRET` records, the keys inside `LIMITS` (`YAW` and `PITCH`; any
  other is ignored), and a `PITCH` of two numbers, each from -90 to 90, the lower first. A number past 90 folds back
  (the game takes its sine), a low above the high makes the turret refuse every target, a word in place of a number is
  read as -90 or 90, and a `PITCH` without two numbers is ignored. Every `PITCH` gets a note that the original game ignores it. The shipped file checks clean.
- The scripts: every command as the interpreter matches it (by its first letter, then by name or by its first few
  letters), so it names words the game skips and words it runs as another command, missing or wrong arguments,
  `source` naming no script, more than 16 words on a line, and an `ifdef` with no `endif`.

A record's value spelled like one of its keys is reported too: the game looks a key up anywhere in the record, so it
takes the first match.

The shipped files give notes only: the scripts' commands the exe lacks (`LoadGameGen`, `GameGenSetWorld`,
`SetModelDirectory`) and c1's `Object3DSetScrllAlways`, four `auxname` keys in c4b mission 5, two Instant Action records
with orders outside `vlist`, three regions c4b mission 6 lacks, two misspelled `Alan_Mattila` records, `SoundAPI` in
`detail.zrd`, and a note that `detail.zrd` counts only on a first start (`docs/discoveries.md`).

Each report the game's own files raise too (the 19 above and these 33) is marked "also in the stock game" and shown as a
note, so a mod's checks show which faults came with the game; the list is `stock_notes` in `web/mech-check.js`'s table.

### Checking the message names (Mech3Msg.dll)

The game's files name their text by message name (`MSG_CONFIG_PRIMARY`, `MSG_TGT_CLAN_FORTRESS`), and the game finds each
name's text in `Mech3Msg.dll`. A name the DLL lacks shows on screen as the name itself. Give the check the DLL you play
with, and every reader file is checked, the ones above and any other (`weapons.zrd`, a dialog's, a mission's
`sainfo.zrd` or waynet), with one warning per missing name and file:

    python tools/weapon-patch/check_mech.py reader/*.zrd.json --msg-dll Mech3Msg.dll

The game matches a name's capitals exactly, so `MSG_Config_Primary` is missing too; the warning names the DLL's spelling.
The page takes the DLL among the other files (from a zip or folder it picks `Mech3Msg.dll`).

MW3 1.2's files and DLL match. MW3 1.0's c3 mission 6 names two targets its DLL lacks, and Pirate's Moon has twenty names
its own DLL lacks: three weapon names in `weapons.zrd`, four loadout names in a dozen mechs, the eleven standalone
missions' descriptions, a line of the win dialog (`dlgWin.zrd`) and a waypoint in c3's fourth Instant Action map. These are marked
"also in the stock game".

### Picking a message id

The name is yours to add: put a message in your own edited `Mech3Msg.dll`, at an id its message
table doesn't use. 0x2ee is free in the shipped DLL. Ids 0x2d7 to 0x2fd are the game's weapon
names, and 0x2fd is the plain PPC's. Ids must be below 0x10000.

The stand-in reads the `Mech3Msg.dll` beside it and takes no rows if an id is missing. The patched copy's tool checks the game folder's, or
one you pass:

    python patch_weapons.py Mech3.exe rows.txt Mech3-new.exe --msg-dll MyMech3Msg.dll

A row whose id isn't in the DLL it checks is refused. If it finds no DLL at all, it prints a warning and goes on, and checks neither the ids
nor `DESC`.

**A missing message id may crash the lab, so edit the DLL first.** The name comes back null (seen in
the emulator). From reading the code, a weapon then shows as "(null)", but its ammo item passes the null
on to the lab's list. Neither has been run.

## What it can't do

- Go past 127 weapons with the stand-in (itself unproven: see What was tested), or 49 with the patched copy, which is 12 new ones. The patched copy has to fit every row
  in free space inside the exe while the file stays the same size, and short names matter too, as they share that space: with 12 new
  rows they get 152 bytes, about 11 characters each. It says so if they don't fit.
- Insert or reorder rows.
- Add a new family.
- Add new models or sounds: a weapon uses what the game already has.
- Use a `DESC` or `MILITARY_NAME` that `Mech3Msg.dll` doesn't know: the patcher, `install` and `check` refuse it, because the game would read
  it as a null name. Leave `DESC` out and the HUD shows the key.

**ZipperFixup:** the patched copy keeps the exe's size, and the stand-in leaves the exe alone, because
[ZipperFixup](https://github.com/TerranMechworks/ZipperFixup)'s DLL checks it: version 0.1.1 installs
its line clamps only for an exe of exactly 2,384,384 bytes. Nothing is taken from ZipperFixup, and
neither route uses NOP padding or anything else its fixes use. A later version of the DLL may differ;
development has moved off GitHub, and only the public source and 0.1.1 were checked.

## Warnings

These apply to both routes.

**Multiplayer:** every player needs the same rows, the same `weapons.zrd` and the same names.
Nothing checks this and nothing warns you. Someone without them makes no weapon for a new
row, so that mech's later weapons shift by one, and a shot can fire a different weapon on their
screen. This comes from reading the code; it has not been run.

**A save with a new weapon, opened without the rows** (an unpatched exe, or the stand-in removed): the game drops the weapon with no
message. In a real run the loadout stayed, with no row or name for the weapon, and the mech's weight no longer counted it. So keep a copy of
your `pilots` and `configs` folders. Both exes use the same ones, and the game may run from its registered install folder, even if you start the copy
from somewhere else.

## What was tested

As of 2026-11-05:

- **In an emulator (Unicorn), one function at a time, against the unpatched exe:** every original weapon and equipment row reads the same,
  new rows read as listed, the exe's self-check still passes, all nine count checks, the lab's full weapon store, a loadout's save, checksum and
  reload. This passed on the official exe and, with the hash list extended by hand for the patched copy, on a NOCD 1.2 exe and on the same exe
  with ZipperFixup's import change.
- **The patched copy:** nothing writes to the moved table, and the refusals work. 21 deliberate breaks of the patcher were all caught.
- **The stand-in, with the built DLL mapped in the emulator and kernel32 stubbed:** the code pages go back to read-and-execute and the table is
  read-only, and with those really enforced nothing writes to either. It changes nothing on Pirate's Moon's exe, an on-disk patched exe, or an exe that
  differs at any one site, or for an empty or bad row file. Its exports forward to the original. 37 deliberate breaks of its source were all caught. The
  store held 394 items with 127 weapons.
- **On a real game, the patched copy with the plain PPC** (Windows 11 with DDrawCompat): on the official exe with a mounted disc image, and on a NOCD exe with
  ZipperFixup 0.1.1's DLL, the PPC is in the lab, last in the list, at 7 tons and 3 slots. It saves, reloads and fires.
- **On a real game, the stand-in with the plain PPC:** on the same two exes, 38 weapons, and the PPC fits, saves, reloads and fires. A bad row leaves the game running as usual with a clear
  log line, and `restore` puts the original back.
- **127 weapons, unproven.** With 90 made-up rows, 394 store items, the lab's weapon and ammo lists opened and scrolled to the end on a real game. Then, after Accept on the lab and the next click, the game crashed
  once (0xc0000005 at `Mech3.exe+0x89d19`, on the Instant Action screen's enemy list). That code uses the screen's wave numbers, not the weapon table, and reading finds no limit on row count, so the cause is not known. The original
  also crashes easily on Windows 11. Two later full runs at 127 weapons, with both lists scrolled and the enemy list used, did not crash, and neither did one run each at 38, 49 and
  without the stand-in. So the crash hasn't been reproduced, and that doesn't clear it: nothing was fitted or saved at 127. Treat large lists as a risk.
- **On a real game, through a launcher that checks the exe's hash:** the stand-in works, with the PPC fitted, saved, restarted, fired and damaging a target. A patched copy is refused there.
- **A new definition, in the emulator:** one added to `weapons.zrd`, copied from the PPC with its own weight and damage, is read by the game's own code on both routes. Its name, HUD text, weight, slots, ammo, damage and place in the store all line up, and no other
  definition changes. 5 deliberate breaks were caught. On an exe without its row, it's only one more definition.
- **A turret's `PITCH`, in the emulator only (2026-12-11):** the stand-in mapped as above, the game's own turret
  constructor and setup run on made-up definitions: with `PITCH` the turret's limits are the ones the game makes for
  those angles, side to side as before; without it, or with a bad one or one outside `LIMITS`, nothing changes, and
  an exe that differs at any of the 30 places it checks keeps its turrets as they were (the rows still go in). 12
  deliberate breaks of the turret part were caught (49 in all). Not yet run on a real game.
- **The turret table (2026-12-11):** the game's `reader.zbd` unpacked and downloaded unchanged is the same file, byte
  for byte; the JSON the page makes of each of its 178 files is `unzbd`'s; four edits read back right through `unzbd`, and
  `rezbd` on the same edits of `unzbd`'s JSON gives the page's very bytes. 19 deliberate breaks were caught. Not yet run on
  a real game.
- **Not tested:** `unzbd` and `rezbd` here, as we haven't run them on this. On a real game, rows beyond the plain PPC, and whether its line clamps went in (they can't be seen directly).
- **Not known:** whether a per-weapon array hides inside some object (the search only sees plain global arrays), and what caused the crash above.

## Running the checks

    pip install unicorn
    python tools/weapon-patch/test_weapon_patch.py
    python tools/weapon-patch/test_proxy.py
    python tools/weapon-patch/test_new_weapon.py
    python tools/weapon-patch/test_weapon_check.py
    python tools/weapon-patch/test_gamez_check.py
    python tools/weapon-patch/test_gamez_edit.py
    python tools/weapon-patch/test_gamez_zbd.py --game GAME --unzbd P --rezbd P --weapons weapons.zrd.json
    python tools/weapon-patch/test_gamez_page.py --game GAME
    python tools/weapon-patch/test_turret_edit.py [--game GAME --unzbd P --rezbd P]
    python tools/weapon-patch/test_mech_check.py

`test_weapon_check.py` needs Node and no game files: it runs `check_weapons.py` and the page's `web/weapon-check.js` on the same
made-up files, wants the same output from both, and switches off each of their checks in turn to show the cases catch it. It
also holds the field table to the modding reference and to the readers in `src/` (zwep_init.cpp, weapon.cpp).
`test_gamez_check.py` does the same for `check_gamez.py` and `web/gamez-check.js` on made-up worlds with their animations and
weapons, checks the page's zip reading and sorting against Python's, and holds the whole-number keys to the game's JSON readers
(gamez_json.cpp, cls_mechlib_json.cpp) and the weapon keys read as animations and models to zwep_init.cpp.
`test_mech_check.py` does the same for `check_mech.py` and `web/mech-check.js` on made-up mechs and turrets, holds their field table to the
modding reference's dfn registry and the mech readers (mech_reader.cpp, player_view.cpp, mech_data.cpp) and their names to
mech_names.cpp, its sound words to the sound readers (zsnd_init.cpp, zsnd_grp.cpp, sound_extra.cpp) and its part names
and build order to mech_names.cpp and mech_build.cpp, and with `--stock DIR` (a folder of `unzbd`'s reader files) checks
the 19 shipped mechs and `sounds.zrd` give only the notes above; `--mechlib DIR` adds the shipped mech models.
`--missions DIR` checks every shipped mission's reader files (`DIR/missions/<world>-reader*/`), each world's
`DIR/anim-<world>/metadata.json`, `DIR/reader/detail.zrd.json` and `DIR/interp.json` the same way, and the targets keys,
vehicle tags, detail.zrd's names and the script commands are held to zrdraiv.cpp, options.cpp, zinterp_parse.cpp and the
modding reference.
`--messages DIR` checks each game's reader files with its own DLL (`DIR/mw3-1.2/`, `DIR/mw3-1.0/`, `DIR/pm/`, each
holding `unzbd`'s exports of every `reader*.zbd` and the game's `Mech3Msg.dll`): only the game's own missing names above,
all marked.

Run from the top of this repository, with the official 1.2 install at `game/mw3-1.2/` (`Mech3.exe`, `Mech3Msg.dll`, `IFORCE2.dll`,
`zbd/reader.zbd`). They use `tests/differential/original.py`, the repository's emulator harness; `test_proxy.py` also needs mingw and takes about
four minutes. Anything built goes in a temporary folder under `build/` and is deleted. `--base OTHER.exe` runs either on another exe of the same layout.

WRITEUP.md has how it works, the addresses and what was measured.
