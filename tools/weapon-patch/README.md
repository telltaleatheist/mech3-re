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
| A decimal `FLYOUT_HEALTH` (`FLYOUT_HEALTH_DECIMALS`) | read | read as a whole number, as the original |
| More than 8 skins for the AI, Instant Action and the lobby (`MORE_SKINS`) | read | 8, as the original |
| A skin that takes critical slots in the mech lab (`SKIN_SLOTS`) | read | never, as the original |
| A voice that names the vehicle, turret or object you target (`vehicle_bulldog` in `sounds.zrd`) | played | never, as the original |
| The crash on a critical hit after an arm with hand weapons is lost | fixed | as in the original |
| The crash when a vehicle armed with a laser (a mod's `vehicle.zrd`) fires | fixed | as in the original |
| The crash when a TAG-type weapon (`DESIGNATE`) fires and its sound can't play | fixed | as in the original |
| Mission 1 without a mech when the Bushwacker has 16 or more skins ("Failed to create player") | fixed | as in the original |
| A weapon line's own tech in a mech's file (`"tech", ["clan"]`) | read | every weapon gets the mech's, as the original |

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

`install.cmd` needs nothing else installed. It renames the game's `IFORCE2.dll` to `IFORCE2o.dll`, and copies in the stand-in, from `install-files\`, `weapon-rows.txt` and `weapon-patch-settings.txt`. It stops if the folder has neither `Mech3.exe` nor `Mech3fixup.exe`, if `IFORCE2.dll` is missing, or if the
`IFORCE2.dll` there is already ours (any version) with no `IFORCE2o.dll`, which means the original was overwritten: put that back first. It keeps a `weapon-rows.txt` or `weapon-patch-settings.txt` that's already there, adding at the end of the settings file, behind a `#`, the section of each setting the file doesn't name anywhere (one file per setting in `install-files\settings\`); nothing already in it is changed. `restore.cmd` deletes only our own file, and only with `IFORCE2o.dll` there to put back.

**To update** from an older version, drop your game folder onto the new version's `install.cmd`, the same way. With `IFORCE2o.dll` there, it replaces `IFORCE2.dll` only when that is a stand-in an earlier release shipped (it knows each one's sha256), and keeps `IFORCE2o.dll`, `weapon-rows.txt` and `weapon-patch-settings.txt` (adding the settings file when it isn't there, and the settings it lacks to one that is). If `IFORCE2.dll` is already this version, it only adds any settings the file lacks, and says so. It stops, changing nothing, if `IFORCE2.dll` looks like the game's own (61,440 bytes) while `IFORCE2o.dll` is there too, or is something it doesn't recognize, such as another mod's.

**If the game says `IFORCE2o.dll` was not found,** the stand-in is in the game folder without the original beside it. Put the original `IFORCE2.dll` back, 61,440 bytes, then run `install.cmd`.

To change your rows, edit `weapon-rows.txt` in the game folder with any text editor. Each time the game starts, the stand-in writes thirteen lines to `weapon-patch.log` beside it: how many weapons it added or why it added none, such as
`weapon-rows.txt line 3: family is not 0..14`, then whether it reads the turrets' `PITCH`, then whether `ECM_HIDE` is on, then whether `FLYOUT_HEALTH_DECIMALS` is, then whether `FLYOUT_IGNORE_OWN` is, then whether `MORE_SKINS` is, then whether `SKIN_SLOTS` is, then whether the critical-hit crash fix is in, then whether the one for vehicles' lasers is, then whether the one for TAG-type weapons is, then whether the one for new campaigns is, then whether a weapon line's own tech is read, then whether the target voices are.

**A line in `weapon-patch-settings.txt` it doesn't know** (a setting from a newer version, or a misspelled one; the
names are in capitals) is skipped, and the log says so before the `ECM_HIDE` line, with its line number:
`weapon-patch-settings.txt line 13: not a setting this version knows, skipped: MORE_SKINS`. Every other setting still
applies. A known setting with a bad value (`ECM_HIDE 0`, or a line twice) is off by itself, and its own log line says
why; the others still apply. Only a file that isn't plain text turns every setting off. Versions before 1.6.1 turned
off every setting for any line they didn't know or didn't like, so update the patch before adding a new setting's
line. **Past that, it never stops the game:** a bad row, a missing file or an exe it doesn't recognize means no changes at all, and the game runs as usual.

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

### ECM that hides a mech from radar (ECM_HIDE)

In the original game ECM never hides a mech from radar. It scrambles the reticle and the lead circle of anyone aiming
at it, doubles their missile lock time, stops a Beagle from targeting it while it's powered down, and makes it immune to
NARC (`docs/discoveries.md`). With the stand-in installed, one line in `weapon-patch-settings.txt` in the game folder
hides a mech carrying ECM from its enemies beyond a range in metres:

    ECM_HIDE 400

Farther away than that, a mech with ECM is as if it were out of sensor range for its enemies: no blip on the radar, the
targeting keys skip it, and if it was the target it is dropped (the target goes to the nearest one left, as when a target
leaves the 1000 m sensor range). It works both ways: an enemy's ECM hides it from you, and yours hides you from the AI's
targeting. Allies always see each other. At the range or closer nothing changes. Without the line (the file as
installed has it behind a `#`), or without the file, ECM is as in the original. The number is whole metres, 1 to 50000.

What it doesn't change: a sleeping AI mech still wakes when you come within its sight range (the brain measures that
distance itself, `docs/ai.md` 0x4e9650 and the brain's frame), so scripted ambushes still spring; it just can't target
you until you are within `ECM_HIDE`. A C3 network still shares what an ally sees, so an ECM enemy within `ECM_HIDE` of a
lancemate on your C3 shows on your radar. The ECM's other effects stay as they were.

How: every sensor contact is made by 0x4a9530, from five calls (the player with each other, the lancemates under
orders, every other pair, both ways). The stand-in points those five calls at its own function, which answers no
contact when the seen vehicle is a mech whose ECM count (+0x3cc) is above 0, an enemy of the observer (the same team
test 0x4a9530 makes), and farther than `ECM_HIDE` (squared distance, as the sensors keep it); else it calls 0x4a9530 with
the same arguments. No contact is what the callers already get for one beyond range. Only with the line set are the calls
changed. It works on the exes it adds rows to, with or without weapon rows; on any other, or if any byte it relies on
differs, its log says so and ECM is as in the original. The patched copy doesn't read it.

### A decimal FLYOUT_HEALTH (FLYOUT_HEALTH_DECIMALS)

The game reads a weapon's `FLYOUT_HEALTH` (how much damage brings one of its shots down, below) as a whole number,
whatever the file says: a decimal such as `[0.5]` or `[1.0]` comes out as over a billion, and the shot can't be shot
down. So the lowest health that works is 1. That's one hit from a laser or a gun, but a pulse laser does its damage per
second while the beam stays on the shot (a Medium Pulse Laser 4 a second, about a tenth of a point a frame;
`docs/discoveries.md`), so swept across a missile it barely scratches it. With the stand-in installed, one line in
`weapon-patch-settings.txt` has a decimal read as a decimal:

    FLYOUT_HEALTH_DECIMALS

Then `FLYOUT_HEALTH [0.1]` is a tenth of a point, and one frame of any laser or gun brings the shot down. Whole numbers
read the same with the line or without. It also makes the game's own missile turrets' missiles (`LRM_BG`, written
`[1.0]`) shootable, as their file meant. Without the line (the file as installed has it behind a `#`), or without the
file, the game reads it as in the original. An update adds the line, behind a `#`, to a settings file that lacks it
(from the release after v1.4.0; with an earlier zip, add it by hand).

How: the weapon reader (0x583880) loads the value with `fild` at 0x5842cf, whatever its type; the game's own number
reader (0x556a60) checks the type first (+8: 1 a whole number, 2 a decimal). The stand-in puts a call to its own code
in place of the `mov eax, [ebx+0x100]` and the `fild` (0x5842c9, nine bytes: the call and four `nop`s). Its code loads a
decimal with `fld` and anything else with `fild` as before, then does the `mov`. Only with the line set is the code
changed. It works on the exes it adds rows to, with or without weapon rows; on any other, or if any byte it relies on
differs, its log says so and the reader is as in the original. The patched copy doesn't read it.

### Missiles that don't run into their own salvo (FLYOUT_IGNORE_OWN)

A weapon with `FLYOUT_HEALTH` gets shots that other shots can hit, its own included. A salvo leaves its launcher one
missile a frame from the same muzzle, and a missile starts at its shooter's speed before it speeds up, so each one is
fired into the one before it. The one that runs in explodes a metre or so out, splashing its own mech, and the one it
hit goes too. Later the rest of the salvo, flying bunched on one path, can catch each other as they slow in their turns.
Without `FLYOUT_HEALTH` a missile can't be hit, so missiles pass through each other. With the stand-in installed, one
line in `weapon-patch-settings.txt` stops it:

    FLYOUT_IGNORE_OWN

Then a mech's missiles and bullets never hit its own shootable shots, and a turret's never hit its own. Everyone else's
fire still does, and so do the mech's own lasers. Without the line (the file as installed has it behind a `#`), or
without the file, shots hit as in the original. An update adds the line, behind a `#`, to a settings file that lacks
it (from the release after v1.4.0; with an earlier zip, add it by hand).

How: before each shot's hit test, the shot frame (0x585710) calls 0x586160, which takes its shooter and, when it is
shootable, the shot itself out of the test; after it, 0x5861c0 puts them back. The stand-in points those two calls
(0x58584e, 0x585887) at its own pair. Its first calls the game's, then walks every weapon definition (500 bytes each at
[0x9a0eac], [0x9a0ea8] of them) that has `FLYOUT_HEALTH` (flag 8 at +0x6c) and its shots in flight (+0x7c, the next at
+0), and takes every other shot with the same shooter (+4) out of the test (its node, +0xc: bit 0x10 at +0x24 off),
1,024 at most. Its second walks the lists again and puts back those of them still listed (the hit test between can
end shots, and an ended shot's node is the game's to free), then calls the game's. Each walk looks at 65,536 shots at
most; should the second stop there, a shot it hadn't reached stays out of hit tests for the rest of its flight. Only
shots in flight are walked, and the game has a slot for each shot that can be in the air at once (per weapon, 1 plus
its range over its speed over its time between shots, 0x583880): 164 in the stock 1.2 game. Only with the line set are the calls changed.
It works on the exes it adds rows to, with or without weapon rows; on any other, or if any byte it relies on differs,
its log says so and shots hit as in the original. The patched copy doesn't read it.

### More than 8 skins (MORE_SKINS)

A mech's file (`dfn_<mech>.zrd`) can list more than 8 skins, and the mech lab offers them all, but the rest of the
game stops at 8: a mission's computer mech (its skin number in the mission's `aiv` file) gets the first skin if its
number is 8 or more, Instant Action puts the player's paint back to the 8th if it's past it, and the multiplayer
lobby offers 8 colours. With the stand-in installed, one line in `weapon-patch-settings.txt` raises all three to the
number of skins your mechs have, 9 to 26:

    MORE_SKINS 26

Then an `aiv` skin number from 0 to 25 picks that skin, Instant Action keeps paints up to the 26th, and the lobby
offers 26 colours (colour N is the mech's Nth skin, as before). A number past a mech's own skins still gives it its
first skin, as in the original. Instant Action's enemies take the skin before the player's (the last one when the
player has the first), as the original does with 8, so they can wear any of them and never the player's. Campaign
lancemates already took the player's paint, whatever it was.

The lobby names its colours from `Mech3Msg.dll`: colours 1 to 8 with the game's own names (messages 3543 to 3550),
colour 9 on with the messages from 4087 (4087 is colour 9's name, 4088 colour 10's, and so on). To use other
numbers for colour 9 on, put the first one after the count: `MORE_SKINS 26 5000`. Every name has to be there, or the
stand-in changes nothing and its log names the first missing one (the original would crash on a missing name). The
picture beside the list is colour N's `popup_boxN` in `rimage.zbd`; a missing one shows no picture. Up to 8 teams and
8 players, as before; a new team is named by its colour's letter, A to Z. Everyone in a multiplayer game needs the
same line, `Mech3Msg.dll` and mech files: nothing checks.

Without the line (the file as installed has it behind a `#`), or without the file, everything stops at 8 as in the
original. An update adds the line, behind a `#`, to a settings file that lacks it (from the release after v1.5.0;
with an earlier zip, add it by hand).

How: the `aiv` skin check (0x49fb1c, `cmp eax, 8`) and the lobby's colour list (0x49c3f1, `cmp edi, 8`) take the
count, and Instant Action's clamp (0x49df0b `cmp eax, 7` and its store at 0x49df13) the count less one. Instant Action's
enemies' paint (0x49df3e, `(p + 7) & 7`) becomes `p + count - 1`, less the count when that reaches it: the same
numbers as the original's at 8, in the same 18 bytes, leaving ECX and EDX as it did. The three
calls that name a colour (the players list 0x498857, the teams list 0x498e26, the colour list 0x49c3d8, each asking
message 0xdd6 + N) go to the stand-in, which moves N 9 and on to the line's ids and calls the game's own. The rest
was read to be safe past 8: the colour travels the network as a whole 32-bit number (0x499030, 0x499280, the launch
record), a mech's skin is checked against its file's count wherever it's used (0x49fb65, 0x414390, the network
launch), a team's colour is its team number and so a bit of a 32-bit mask, and the first-free colour on joining
(0x497824) only runs outside team play, where every colour is free, so it always takes 1. It works on the exes it
adds rows to, with or without weapon rows; on any other, or if any byte it relies on differs, its log says so and
skins work as in the original. The patched copy doesn't read it.

### A skin that takes critical slots (SKIN_SLOTS)

A skin can cost something. With the stand-in installed (from v1.9.0), one line in `weapon-patch-settings.txt` makes a
mech wearing the skin you name have fewer critical slots free in the mech lab, as endo steel and ferro-fibrous do:

    SKIN_SLOTS MSG_SKIN_VARIANTT 8

The first word is the skin's name exactly as the mechs' files (`dfn_<mech>.zrd`) have it, capitals too; the number is how
many slots it takes, 1 to 17 (what the emptiest mech with an XL engine, endo steel and ferro-fibrous has left). One
skin, one line. The slots come off the mech's total, not off any part (as in the original, every part shows as
full once the total is used up). A mech whose file doesn't list that skin loses nothing. If `Mech3Msg.dll` has a text for the name, two names with the same text
count as the same skin, because the game keeps only the text.

What the player sees in the lab:

- **Picking the skin:** the "Criticals Available" count drops by 8, and nothing that no longer fits can be put on.
- **Picking it with too little room:** the arrow does nothing, and the message line says why: `Annihilator: not enough
  criticals free for <skin> (need 8, have 3)`. The arrows go round, so the skins past it are reached with the other
  arrow.
- **The whole lance wears one skin,** the one picked in the lab whichever mech is shown, as in the original. So the skin
  is refused when any mech of the lance that would wear it has no room; the message names the mech.
- **Changing to another skin** always works, and gives the slots back.
- **Picking a full loadout or another mech while the skin is on:** it isn't refused. The count goes below zero
  ("-5 Criticals Available"), nothing more can be put on, and ACCEPT stays off, with the same message, until items come off
  or another skin is picked. ACCEPT is the lab's only way out. The same happens on entering the lab with a lance that is
  already over.

Where it doesn't count, because the original never looks at slots there: a saved loadout loads as before; a mission,
Instant Action or a multiplayer game started without going through the lab isn't checked; the computer's mechs aren't
touched. In a multiplayer game the skin is the color picked in the lobby: the lab counts it, but a color picked after the
lab isn't checked, and when the host has locked the loadouts the lab shows the lower count and keeps nobody in. Everyone
in the game should have the same line: nothing checks. The Elemental is left out, as the lab's own check leaves it out.

Without the line (the file as installed has it behind a `#`), or without the file, the lab is as in the original.

How: the lab asks 0x425d80 for a loadout's free slots in seven places (0x44d94e the XL engine, 0x453a98 and 0x453c6b
whether an item may go on, 0x453f6d the count shown, 0x455577 and 0x455c5f the parts' rows and bars, 0x4571ad endo
steel); each goes to the stand-in, which asks the game's own and takes the line's slots off when the mech's skin of lance
slot 0's number (+0x10) has the line's name. The skin list's step (its vtable's 0x5c14ec, 0x48b790) and ACCEPT's check
(the call at 0x44d3a1) go through it too. It works on the exes it adds rows to, with or without weapon rows; on any
other, or if any byte it relies on differs, its log says so and the lab is as in the original. The patched copy doesn't
read it.

### A voice that names the target (always on)

When you target a mech, the game plays the sound named after it in `sounds.zrd`, `mech_annihilator` for an Annihilator.
All of them ship as the same "targeting" voice, and a mod can give each its own. For anything that isn't a mech the
original looks for nothing. From v1.8.0 the stand-in looks for a sound named after it:

| You target | The sound it looks for | Examples |
|---|---|---|
| a vehicle | `vehicle_` and its type, the name it has in `vehicle.zrd` | `vehicle_bulldog`, `vehicle_apc`, `vehicle_ttruck`, `vehicle_harasser`, `vehicle_striker`, `vehicle_mobilehq` (a mobile field base), and a type a mod adds: `vehicle_myrmidon` |
| a turret | `turret_` and its name in the world, or the start of it | `turret_tur_srm` for every SRM turret, `turret_tur_srm02` for that one, `turret_choppr` for every helicopter (the game counts them as turrets) |
| a building or another object in `targets.zrd` | `object_` and its name in the world, or the start of it | `object_hex` for `hex02` to `hex05`, `object_hex02` for that one |

For turrets and objects the longest name that fits wins, so one sound can do for a whole kind and a single gun can still
have its own. The names in `aiTurrets.zrd` work that way too, so any name in its `TURRET` list, with `turret_` before it,
is a sound for all the turrets of that entry. A turret made with the page has the name the page gave it:
`turret_lastower01_t1`, or `turret_lastower` for both of c1's laser towers. (The tower itself is an object with its own
health: targeting it, not its gun, asks for `object_lastower01`.) A vehicle's type has to fit whole. Capitals count.

To add them:

1. Unpack `sounds.zrd` from the `reader.zbd` in the game's `zbd` folder, the way you did for the mechs' sounds.
2. In `SETS`, find the set `mech`, where `mech_annihilator` is, and add yours beside it. It has to be in that set, or
   another one the mission loads. An entry for a vehicle and one for a turret, whole:

       [
         "vehicle_bulldog",
         "targ2bulldog.wav",
         "VOICE",
         "QUEUE",
         null,
         "SUBTITLE",
         [
           "MSG_VEHICLE_BULLDOG"
         ]
       ],
       [
         "turret_lastower",
         "targ2lasertower.wav",
         "VOICE",
         "QUEUE",
         null,
         "SUBTITLE",
         [
           "MSG_TGT_LASER_TOWER"
         ]
       ]

   Mind the commas between entries. The subtitle is a name in `Mech3Msg.dll`; the game has `MSG_VEHICLE_BULLDOG`,
   `_APC`, `_TRUCK`, `_HARASSER` and `_STRIKER`. With no message for yours, leave out `"SUBTITLE"` and the list after it.
3. Put the .wav where your mechs' are: in the game's `zbd` folder as a loose file, or in `soundsH.zbd` and `soundsL.zbd`.
4. Pack `sounds.zrd` back into `reader.zbd`.

It plays just as a mech's does: only for your own new target, once, at the same volume, in the queue when the entry says
`QUEUE`. Targeting the same thing again plays nothing. With no entry for a target, or its .wav missing, nothing plays, as
in the original; the game's own `sounds.zrd` has no name that begins with `vehicle_`, `turret_` or `object_`. Mechs are as before.

**Multiplayer:** only your own game plays it, and nothing is sent. The game loads no turrets there, and its own
multiplayer maps have no vehicles but c1's two field bases, so there is little to hear. **Pirate's Moon** isn't supported (the
stand-in leaves its exe alone), and there the mechs can't have their own either: its program plays one sound,
`mech_targeting`, for every mech, so `mech_<name>` entries are never looked for.

How: the player's mech setting its target (0x41d890) turns the HUD's target on (0x441780, called at 0x41d906), then plays
the target's mech's sound. The stand-in redirects that call: the same function, then, for a target that is no mech, the
entity's class by the casts the game itself uses (vt+0x48 a turret, vt+0x40 then +0xec a vehicle, vt+0x60 then +0xdc a
target), its node's name, the game's lookup of a loaded sound (0x56f6f0) and the call the mech's sound goes through
(0x4e6d80). It looks each time, so nothing is kept from one mission to the next. It does so on any exe at 0x400000 whose
bytes there, and in what it uses, are as 1.2 has them; otherwise its log says so and the code is as in the original. The
patched copy doesn't have it.

### The crash on a critical hit after an arm is lost (always on)

The original game can crash under heavy fire, after a mech has lost an arm that carried weapons in its hand. When an arm
is destroyed, the game destroys its weapons and frees the hand, but the hand's weapons still point at it. A later
critical hit on a weapon of that mech reads the freed hand, and once Windows has reused that memory the game stops
with an access violation at `Mech3.exe+0xb0f6f`. 14 of the 19 stock mechs carry weapons in their hands.

From v1.5.0 the stand-in fixes it, always, with no setting: the critical hit passes over a destroyed weapon before it
reads that weapon's part. The original passes over destroyed weapons a few instructions later anyway, so which weapon
a critical hit takes is unchanged; only the crash is gone. It changes nothing on disk.

How: Weapons::CriticalPick (0x4b0de0), picking a weapon on one part (the call from 0x460fcb), reads each weapon's part
(+0x24), its node (+8) and the node's id (+0x28) before its destroyed test (0x4b3010, damage +0x70 against 1.0 at
0x5c8ff4). The stand-in replaces the 31 bytes from 0x4b0f5e with the same test first, then the same lookup:
`mov ecx,[esi]; cmp ebx,-1; je 0x4b0f7d; cmp dword [ecx+0x70],0x3f800000; je 0x4b0fe0; mov eax,[ecx+0x24];
mov eax,[eax+8]; test eax,eax; je 0x4b0fe0; cmp [eax+0x28],ebx; jne 0x4b0fe0`. It does so on any exe at 0x400000 whose
31 bytes and the code they lead to are as 1.2 has them, even one it adds no rows to; otherwise its log says so and the
code is as in the original. The exe's self-check (0x4854c0) covers only the mech roster and structure tables, not
this code. Not covered: a weapon not yet destroyed on a hand whose arm is gone, which happens only if a mech's file
lists a hand weapon under a part other than its arm or hand (no stock mech does). The patched copy doesn't have it.

### The crash when a vehicle fires a laser (always on)

No vehicle of the game carries a laser, but a mod can give it one in `vehicle.zrd`, such as a Bulldog with a
`Laser_Large`. The original then crashes with an access violation, at `Mech3.exe+0xb4067` when it fires or at
`Mech3.exe+0xb43bd` when it recharges: the laser code takes the shooter for a mech. A PPC or an autocannon on a vehicle
works in the original.

From v1.7.0 the stand-in fixes it, always, with no setting: a vehicle's laser fires as if it is not under water and
recharges as a cool mech's does. Mechs' and turrets' lasers are unchanged, and it changes nothing on disk.

How: the shot (0x4b3fc0) reads its part's in-water byte (weapon +0x24, then +0x49), and the recharge (0x4b4230) calls
its mech's heat (the manager's +0x80, then vt+0x9c). A vehicle has neither, so both pointers are 0. The stand-in replaces
the 25 bytes from 0x4b405f with `mov ecx,[esi+0x24]; mov [esp+0xf],bl; jecxz 0x4b4078; cmp byte [ecx+0x49],0;
je 0x4b4078; mov dword [0x9a17d4],0x3f000000` (bl is 1 there), and the 28 from 0x4b43b1 with `mov eax,[esi+0x94];
mov ecx,[eax+0x80]; jecxz 0x4b4412; mov edx,[ecx]; call [edx+0x9c]; fcom dword [0x5c9028]`, 0x4b4412 being where the
original goes on for a mech at or below half heat. As with the critical hits' fix, it does so on any exe at 0x400000
whose bytes there, and the code they lead to, are as 1.2 has them; otherwise its log says so and the code is as in the
original. The patched copy doesn't have it.

### The crash when a TAG-type weapon's sound can't play (always on)

A weapon whose `IMPACT` has `DESIGNATE` (of the game's own, only TAG) changes the pitch of its `FLYOUT` sound as it
fires. When that sound isn't playing, the original crashes with an access violation at `Mech3.exe+0x16f280`, the moment
the weapon fires, whoever fires it. TAG's own sound always plays, unless Windows gives the game no sound at all. In a
mod, any of these sets it off:

- the weapon's `FLYOUT` has no `SOUND`, or names one that isn't in `sounds.zrd` or whose .wav is missing;
- its sound is `3D` but not `LOOPED`, and the shot is farther from you than the sound's `RANGE`. So it may crash in one
  try and not in the next, by where a computer's mech is when it fires;
- its sound is a `QUEUE` one.

From v1.7.1 the stand-in fixes it, always, with no setting: the weapon fires without the pitch change. A sound that
plays is unchanged. If you can't use the stand-in, give the weapon a `LOOPED` sound that exists, such as TAG's
`wep_slaser_on`. It changes nothing on disk.

How: the beam's start (0x581230) keeps what 0x56e7e0 gives for its sound, 0 when nothing plays, and hands it to 0x56f280,
which reads its +4 without a test. The beam's frame (0x581ce1, 0x581d9c) does the same; its stop (0x581400) tests for 0
already. The stand-in replaces the 17 bytes from 0x56f280 with `push esi; push edi; jecxz 0x56f299; mov eax,[ecx+4];
test eax,eax; jne 0x56f299` and six `nop`s, 0x56f299 being where the function already gives up with -1; no caller reads
that. As with the other two fixes, it does so on any exe at 0x400000 whose bytes there, and the 16 after them, are as 1.2
has them; otherwise its log says so and the code is as in the original. The patched copy doesn't have it.

### Mission 1 without a mech, when the Bushwacker has 16 or more skins (always on)

In the original, a Bushwacker with 16 or more named skins (`MSG_SKIN_...` in `dfn_bushwacker.zrd`; the game's own has 8)
can leave mission 1 without a mech: after LAUNCH the game says "Failed to create player[ notmech ]" and the mission
doesn't start. It happens to the first pilot the game loads after it starts, so it can come when you play mission 1 again
and not with a new pilot. Only the Bushwacker counts, because it's the mech a new campaign gives you.

With fewer skins, but 16 or more `MSG_` names of skins and loadouts together, the same fault can give you the Bushwacker with
the parts of another of its loadouts.

From v1.9.1 the stand-in fixes both, always, with no setting. If you can't use the stand-in, keep the Bushwacker at 15
skins or fewer. It changes nothing on disk, and a campaign already past mission 1 isn't touched.

How: a new campaign (0x4345a0) asks for the text "Primary" (message 0xf20), then twice has the Bushwacker with the loadout of that
name put in its store, and takes one mech back. The game keeps only the last 16 texts it was asked for (0x576040). The
first use of a mech reads its file, which asks for the text of each of its skins and loadouts, so the 16th writes over
"Primary" before it's looked up: the first mech isn't added, the second is, and the one taken back is the last. The
stand-in sends the first call for the text (0x4346b0) through a few instructions of its own that have the file read
before it. The same read happened a moment later anyway. As with the other fixes, it does so on any exe at 0x400000 whose
bytes there, and in the two functions it calls, are as 1.2 has them; otherwise its log says so and the code is as in the
original. The patched copy doesn't have it.

### A mech with the other side's weapons (always on)

In the original, every weapon in a mech's file (`dfn_<mech>.zrd`) gets the mech's own tech, so an Inner Sphere mech's
loadout can't start with Clan weapons, or the other way round. From v1.10.0 a weapon's line can name its tech, beside its
`group`. In the JSON `unzbd` writes:

    ["ERLaser_Large", "firepoint03", "group", [1], "tech", ["clan"]],
    ["GaussRifle", "firepoint05", "group", [2], "tech", ["clan"], "ammo", [16, "part", ["rtorso"]]]

An Annihilator's four Clan UltraAC10s:

    "weapons", [
      ["UltraAC10", "firepoint01", "group", [1], "tech", ["clan"], "ammo", [20, "part", ["rtorso"]]],
      ["UltraAC10", "firepoint03", "group", [1], "tech", ["clan"], "ammo", [20, "part", ["ltorso"]]],
      ["UltraAC10", "firepoint07", "group", [1], "tech", ["clan"], "ammo", [20, "part", ["rtorso"]]],
      ["UltraAC10", "firepoint08", "group", [1], "tech", ["clan"], "ammo", [20, "part", ["ltorso"]]]
    ]

- **The word is `clan` or `sphere`,** in small letters. A line without `tech` is read as before.
- **Anything else, or a tech the weapon isn't made in, gives the mech's own tech.** Only Clan: the ER small and medium
  lasers, LB 2-X, 5-X and 20-X, Ultra AC/2, 10 and 20, Streak SRM 4 and 6. Only Inner Sphere: AC/2 to 20 and the standard
  lasers. The rest come in both, except TAG, which takes neither word.
- **Tech changes a weapon's tons and critical slots, and nothing else.** Damage, range and heat belong to the weapon's name:
  a Clan ER PPC weighs 6 tons and takes 2 slots, an Inner Sphere one 7 and 3, and both hit the same.
- **A Clan-only weapon on an Inner Sphere mech needs the line.** Without it, the original gives the weapon a tech it has no
  weight for, and it counts as 0 tons and 0 slots. The same goes for an Inner Sphere-only weapon on a Clan mech.
- The mech lab lists such a weapon with "(CLAN)", takes it off and puts it in the store as Clan, and saves it so. Salvage
  keeps it too. Keep the loadout within the mech's tonnage and slots, as for any other: the game doesn't check a mech's file for it as it reads it.
- **Equipment needs no patch.** The original reads a third word there: `["case", "rtorso", "clan"]`. The equipment lines
  after it in that loadout keep that tech until one names another, so give the next one its own word.
- Without the stand-in, the game reads past `tech` and gives the weapon the mech's own. In multiplayer every player needs
  the same files and the patch.

How: the mech's reader makes an item of each weapon line and writes the mech's tech into it (0x46c96d). The stand-in
replaces the 6 bytes after that (0x46c970, where the item's class is set) with a call to its own code, which does the same and
then looks along the line for `tech`. It asks the game whether the weapon comes in it (0x484940), so weapons added with
`weapon-rows.txt` count by their row. As with the other fixes, it does so on any exe at 0x400000 whose bytes there are as
1.2 has them; otherwise its log says so and the code is as in the original. The patched copy doesn't have it.

### Building it yourself

The zip's DLL is built from this source with mingw (`i686-w64-mingw32-gcc`), and Python runs the tools; neither is needed to install. In the zip the Python tools are under `tools\`; building needs this repository's layout. The command is in `proxy_install.py`, and the same source and compiler give the same file:

    python tools/weapon-patch/proxy_install.py build --out IFORCE2.dll
    python tools/weapon-patch/proxy_install.py install "<game folder>" IFORCE2.dll rows.txt
    python tools/weapon-patch/proxy_install.py restore "<game folder>"

To check a row file first, against your own `reader.zbd`, DLL and exe:

    python tools/weapon-patch/proxy_install.py check "<game folder>" rows.txt

`package/make_zip.py` makes the release zip, and refuses a DLL that isn't the tested one. `package/test_install_cmd.py` runs both scripts on Windows `cmd` with dummy files. A release goes up as `weapon-patch-vX.Y.Z` with `gh release create ... --latest=false`, so the MechWarrior 3 Rebuild's own release stays the repository's latest (the site's buttons for the game choose by tag, but other links to `releases/latest` don't).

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
    python tools/weapon-patch/edit_gamez.py gamez.zip -o out.zip turret rbunk
    python tools/weapon-patch/edit_gamez.py gamez.zip -o out.zip skin myrmidon

- `look WEAPON`: a weapon's own look. Copies the node its FLYOUT MODEL names (with the nodes under it) under a new name and gives
  the copy's model a texture of its own; the list ends with the line to change in `weapons.json`. A flyout several weapons share
  (all the red lasers fly as `laser_red.flt`) is never edited, only copied.
- `texture NODE TEXTURE`: a new texture entry, a copy of the material and a copy of the model, the node pointed at the copy. A node
  with no model of its own (a weapon's top node) uses the nodes under it that have one; with several it refuses and lists them, and
  `--only` takes the numbers to use.
- `copy NODE NEW_NAME`: the node and everything under it, with no parent (like the weapon nodes the game finds by name).
- `bullets`: the machine gun's tracer, one point of light, becomes the thin streak of the autocannon's (found by name).
- `turret BUILDING`: invisible guns on a building, below (Making a building shoot).
- `skin VEHICLE`: a vehicle's own textures, below (Giving a vehicle its own textures).

Each run first says which of the game's worlds (c1, c2, c3, c4, c4b, t1) the gamez is from, at the top of the list:
"This is c4's gamez (stock or edited from it). Put the result back in the c4 folder." Every world has its own node and
model numbers, so an edit made on one world's gamez and put in another's folder crashes that world. It is told by what
edits leave alone (the first texture names, a few nodes by number, and at least the stock counts of textures and nodes;
the table is `WORLDS` in `web/gamez-edit.js`), not by the whole file, so an edited world is still named. One that matches
none says "World not recognized" and is edited all the same. The page names its download after the world
(`c4gamez.zbd`, or `gamez.zbd` when not recognized): rename it to `gamez.zbd` when you put it in the game.

Nodes go at the end, so the chain of free node slots is moved past them (`docs/gamez.md`, Adding nodes: the last free slot's
`parent_indices`, or `node_last_free` when the chain starts at the list's end), and a model's `parent_count` stays the number of
nodes that use it. A model that only the changed nodes use is changed where it is, not copied: `unzbd` won't read a file with
a model no node uses. The page made such files before, when one of the game's own nodes got its own texture; the game loads them
as usual, and the page now reads them too (`unzbd` still doesn't: drop the file on the page, make an edit and use the
file it gives back). The sizes in `metadata.json` are raised when the new counts reach them. Every operation checks first and
changes nothing when it refuses. Numbers come from the real array lengths.

**A new texture name** is only a name in `textures.json`. At mission load the game looks for a picture of that name (without
the extension, capitals ignored) in its texture files; a name no file has gets the 8 by 8 red and green placeholder
(`zimg_texture.cpp`, `load_texture`), no crash. This tool doesn't add pictures; a new one goes in the `rtexture.zbd` of each world
that uses the name, with `unzbd` and `rezbd`, as below.

**Giving a vehicle its own textures.** A copied vehicle (Making a new vehicle) uses the materials of the one it came from, so
repainting a texture changes both. `skin VEHICLE [--textures bulldog01 bulldog03 ...] [--start NAME]` gives it new texture entries,
and copies of the materials and models that use them, on the vehicle and its wreck; nothing else in the world changes. Without
`--textures` it takes those named after the vehicle it was copied from (worked out from the textures its model shows). The new
names are the vehicle's name and two digits that depend only on the texture, the same in every world. A texture that is its own
already is refused, so running it twice does no harm. The result has `pictures.txt`: how to paint the pictures, how to add them to
the world's `rtexture.zbd` (`zbd/c1/rtexture.zbd`) with mech3ax, and the entries for its `manifest.json`. Every world the vehicle is
in needs them in its own `rtexture.zbd`; the pictures and the entries are the same in all of them. Start from your changed
`rtexture.zbd` if you have one. That file is for TEXTURES at 8 MB in the game's graphics and audio options; at 4 MB the game uses
`rtexture3.zbd` and at 2 MB `rtexture2.zbd`, in the same folder, and the same pictures and entries work there. In software it uses
`texture.zbd` and its like, whose pictures have palettes: the steps don't cover those. `docs/vehicles.md`, A vehicle's own
textures, says why, and why the steps no longer use `rimage.zbd`.

The page takes the world's `gamez.zbd` itself and gives back the edited `gamez.zbd` and `what-was-changed.txt` (the JSON files,
as `unzbd` writes them, go in and out too, as a zip). It reads and writes the `.zbd` with mech3ax's own gamez code compiled to
WebAssembly (`wasm/`, `web/mech3ax-gamez.wasm`, `web/gamez-zbd.js`): nothing is uploaded.

The page has it too (`web/gamez-edit.js`, below the world check): the operations are plain functions over the five parsed files
with no file access, so the code is the same in both. `test_gamez_edit.py` runs both twins on made-up worlds (counts, numbers,
the chain, shared things untouched, refusals changing nothing, the gamez check quiet on every result, the same files and list
from both, the world each made-up world is taken for and its line) and switches off each step in turn;
`test_gamez_edit.py --stock DIR --rezbd PROGRAM` runs every operation on the stock worlds (from `unzbd`) and writes each
result with `rezbd`; `test_gamez_edit.py --worlds [GAME]` has both twins name each stock world's `gamez.zbd` as unpacked by the
page's wasm (`--extra FILE=WORLD` adds an edited one). `test_gamez_edit.py --again [GAME]` gives the game's own nodes and
vehicles new textures on each world, and the page must be able to read each file it wrote.
`test_gamez_zbd.py` holds the wasm to `unzbd` and `rezbd` on the game's own worlds (`wasm/README.md`).
`test_gamez_page.py` runs the page itself in a headless Chrome on t1, files dropped and chosen as a modder does: after
"Start over" the page must be as a fresh one (no files, no edits) and the next download the bytes a fresh page gives,
also when the world dropped before it already held an edit.
The turrets: `test_gamez_edit.py` has made-up buildings (slits, a full circle, two firepoints, several buildings by the
start of their names, each refusal; the building's own healthy, target and centroid still found first), and
`--stock-turrets [GAME]` runs the ready-made settings on c1 with both twins, the check and a wasm round trip.
`test_turret_edit.py --only-add` adds guns to a made-up and the game's `reader.zbd` (names that start each other
refused). `test_gamez_page.py --turrets` makes the edits on the page and compares both downloads with the code's.
A vehicle's textures: `test_vehicle_skin.py` holds both twins together on made-up worlds and the game's six;
`test_vehicle_skin.py --load` (Python with unicorn, and `mw3tests`) has the original's loader and the rebuild's find the pictures in
the world's file at each detail, runs the original's code from the start-up through two missions, and plays c1m2 with the new tank, its wreck and the bulldogs;
`test_gamez_page.py --skin` makes the edit on the page.
`test_turret_load.py` has the rebuild load c1m1 with the bunkers' guns (`mission_c1_bunker_turrets_headless`): each gun a
turret with its own parts, centroid and target, marker and centroid at the gun, the player's mech able to see it, the
free slots intact, and the guns of a destroyed bunker quiet (`--tower`: the same for c1m4's laser towers; `--arm`: the
towers' arms turning at the player in c1m4, the towers destroyed, and an older save).

### Making a building shoot (turrets)

The page can give a building guns that fire while it stands and go quiet when it is destroyed. It is made for c1's
bunkers (`rbunk01` to `rbunk03`) and c1m4's naval laser towers (`lastower01` and `lastower02`), and works on other
buildings too. Two files change: the world's `gamez.zbd` (the guns) and the game's `reader.zbd` (the list of turrets).
Keep a copy of both before you start.

1. In the world edit, drop the world's `gamez.zbd` (for the bunkers and towers, the one in the game's `zbd/c1` folder).
2. Under "What to do", pick **Make a building shoot (a turret)**.
3. In **Building**, type or pick the building. `rbunk` does all three bunkers; `rbunk01` only the first. The list shows
   the ready-made ones first; picking one fills in everything below.
4. Check the settings, change them if you like, and press **Make this edit**:
   - **Guns:** *one gun turning all the way round* (the towers) or *one gun per slit* (the bunkers).
   - **The slit table** (one gun per slit): a row per slit. *Facing* is the way the slit looks, in degrees: 0 is the
     building's -z side, -90 its +x side, 90 its -x side, 180 its +z side (x and z as in `nodes.json`). *Turns* is how far
     the gun turns either side of that. *Height* and *Out* say where the gun sits: meters up from the ground and out from
     the building's middle, just outside the wall so it can see out. **Add a slit** adds a row; **Remove** takes one away.
   - **Weapon**, **Seconds between shots** and **Burst and pause**: what it fires, as `weapons.json` names it, and how
     often.
   - **The arm turns with the gun** (the laser towers only): ticked, the tower's arm follows the target (below).
   - **Target marker height** (optional): where guided missiles home, in meters above the building's ground. Empty is
     right for the ready-made buildings (below).
5. Press **Download the edited gamez.zbd**, rename it to `gamez.zbd` and put it in the world's folder.
6. Under **Last step: the guns in aiTurrets.zrd**, drop the game's `reader.zbd` (the one in the `zbd` folder itself, not
   in `c1`). The page adds the guns to it and downloads it; put it in the `zbd` folder in place of the old one. Nothing
   else in it changes. (Or download `turrets.txt` and add its lines to the `TURRET` list in `aiTurrets.zrd` yourself.)

The ready-made settings:

- **The bunkers:** a machine gun at each of the three slits, 3.4 m up, each turning 30 degrees either side. The bunker's
  model has three slits painted on it (the faces with the dark band); the other three faces are sloped armor.
- **The towers:** one ER large laser at the tip of the arm, 56 m up, turning all the way round, and the arm turns with
  it.

Where the target marker goes (missiles home on it; the gun's centroid, from which it looks out and by which others see
it, sits a little lower):

- **A slit's gun:** at the gun. Missiles hit the wall at the slit.
- **The towers with their arm turning:** 54.4 m up, a little below the arm's tip as it stands at rest.
- **A gun on an arm that stays still** (the towers with the box unticked, or `--at`): half a meter above the gun. Level
  with the top of the arm, nothing on the ground could see the gun, or target it.
- **A gun at the middle of a roof:** 5.2 m above it, as before; much lower and the roof hides the gun.
- **Your own height:** the **Target marker height** field, or `--marker-height`. It can't be below the gun.

A gun sees and is seen from its own height, so a hill between you and a slit now hides it where a marker above the roof
did not.

**If you added guns with an earlier version of this page** (missiles flew over the bunkers): do the world edit again on
your stock `gamez.zbd` (step 1 to 5) and put the new file in. Your `reader.zbd` stays as it is, your own changes to
its turrets included; skip step 6.

**The laser towers' turning arm.** Tick **The arm turns with the gun** and the page cuts the arm off the tower's model
and puts it on the gun. Until the gun first aims, the tower looks just as it did. What changes:

- **The arm follows the target**, slowly and in small steps: a quarter turn takes about seven seconds in c1m4. That is
  how the game turns every turret (one of them each frame), not a fault.
- **The tower is more dangerous close up.** With the arm still, the beam of a gun aimed at a mech near the foot mostly
  ends in the tower itself. With the arm turning, the gun reaches down and hits a mech 16 to 25 m away. If that is too
  hard, pick a weaker weapon, or untick the box.
- **The target marker sits lower**, 54.4 m up instead of 56.5.
- **The arm can be shot**, and that damages the tower as a hit on its foot does. When the tower goes, the arm goes with
  it.

Only the naval laser towers (`lastower01`, `lastower02`) can do this: the page knows which part of their model is the
arm. A bunker's slits are painted on, and other buildings keep their shape; the box isn't shown for them.

**If your towers are turrets already:**

1. Drop the `gamez.zbd` you use now, the one with the guns in it, in the world edit.
2. Pick **Make a laser tower's arm turn**. `lastower` in **Building** does both towers; `lastower01` only the first.
3. Press **Make this edit**, then **Download the edited gamez.zbd**, rename it to `gamez.zbd` and put it in the world's
   folder.

There is no `reader.zbd` step: your weapon and your own numbers in `aiTurrets.zrd` stay as they are, and so does a
target marker you raised above 54.4 m. If you moved the gun or its firepoint yourself, or changed the tower's model, the
page says so and changes nothing. Saved games made before the change still load.

Your guns' numbers in `aiTurrets.zrd`, if you tune them:

- `FIRE_RATE` is the **seconds between shots**: smaller is faster. (In `weapons.zrd` it is the opposite, shots per
  second.)
- `FIRE_LIMITS` is two times in seconds: how long a burst lasts, then the pause after it.
- The game gives one turret a turn each frame, and a turret fires only on its turn. With many turrets in a mission the
  turns are far apart, and a `FIRE_RATE` shorter than that wait does nothing.

What to know:

- **The gun can't be shot** (but a tower's turning arm can). It has no model; you destroy the building, and its guns go
  quiet.
- **Each gun is a turret of its own**, and the game aims one turret a frame, so many guns make every turret in the
  mission react a little slower. The page makes at most 9 guns on one building.
- **Do it once per building.** A building that already has guns from the page is refused: start again from the files
  you kept.
- The page refuses, changing nothing and saying why, a building with no `healthy` part right under it (the game shuts
  the guns down when that part goes), a name used by more than one node, and a name too long for its guns' names.
- The guns are built only from what the game's own turrets use (no new kind of part or setting), so the original game,
  with or without the weapons patch, reads them as it reads its own.

`edit_gamez.py turret` does the same: `--shape circle|slits`, `--slit YAW,ARC,HEIGHT,OUT` (once per slit), `--at X,Y,Z`,
`--weapon`, `--fire-rate`, `--fire-limits BURST,PAUSE`, `--detection-range`, `--firepoints 2`, `--marker-height M`. Its zip
holds `turrets.txt`. A laser tower's arm turns unless you add `--still-arm`; `edit_gamez.py arm lastower` is the edit for
towers that are turrets already.
How the guns are put together, and why that way: `docs/vehicles.md`, Turrets on a building.

### Making a new vehicle (a copy of one the game has)

The page copies the bulldog, harasser, striker, apc or ttruck under a new name, with its own health, shown name and
weapon, so a mission can have both. Making it doesn't take `unzbd` or `rezbd`; putting it in a mission does. Keep a copy of your `zbd` folder before you start.

1. Under **Make a new vehicle**, drop `gamez.zbd` and `anim.zbd` from one world's folder (`zbd/c1`), and `reader.zbd` from
   the `zbd` folder itself. If you changed them before, use your changed ones.
2. Pick the vehicle to copy and type the new name: small letters and digits, 16 at most (`myrmidon`). The name players
   see, the health and the weapon can stay empty: the copy then has a name made from the new one, and the original's
   health and weapon. The weapons are the ones in your `reader.zbd`, your own added ones too.
3. Press **Make this vehicle**. For another world, press **Make it in another world** and drop that world's `gamez.zbd`
   and `anim.zbd`; use the same name.
4. **Download the changed files** and unzip them. The zip is named after its worlds and its vehicle (`c2myrmidon.zip`;
   `c1c2myrmidon.zip` with two worlds in it), and its `zbd` folder is laid out like the game's.
5. To see it in the game, put it in a mission. Drop the mission's file from the same world's folder (`readerm1.zbd` is
   mission 1), pick the vehicle whose route and orders it takes, and the page writes the lines. Paste them in the
   mission's `aiv.zrd.json` (from `unzbd`), below the first of the three closing brackets at its end and a comma after it.

What to know:

- **The files belong together.** A new `gamez.zbd` without its `anim.zbd` and `reader.zbd`, or the other way round, gives a
  vehicle that doesn't work or a mission that doesn't load.
- **The wreck's parts get names of their own** (`destroyed_myrmidon`, `part01_myrmidon`, ...). Many of the game's animations
  look for a part named `destroyed` or `part01` in the whole world and take the newest one, so a copy that kept those names
  would have a building's explosion move the new vehicle's wreck. This is the trap in copying a vehicle by hand.
- **In a mission,** the lines put the new vehicle on the nearest free point of the same route, 30 m or more from every
  other. Closer, two vehicles can push each other off the route for good. The page doesn't write the mission file itself,
  because sharing a route didn't hold up everywhere: on some, one vehicle held another up. So play the mission through. The
  lines leave out the signals (`vlist`) a mission's goals and radio calls listen to, so the goals don't wait for the new
  one. The name must be the vehicle's name, `_` and a number (`myrmidon_01`).
- **A beam weapon** on a vehicle crashes the original game unless the weapon patch is 1.7.0 or later.
- **Old saved games** still load, and what was destroyed in them stays destroyed: the new animations and nodes come after the
  game's own, which keep their places. Checked in the rebuild, not in the original.
- It refuses, changing nothing and saying why: a name that is taken, a mech's, or the start of a turret's; `mobilehq` and
  `stealth` as the one to copy; a `gamez.zbd` and an `anim.zbd` of two worlds; a weapon that isn't in `weapons.zrd`.

`edit_vehicle.py --gamez gamez.zip --anim anim.zbd --reader reader.zbd -o DIR bulldog myrmidon [--shown NAME] [--health N]
[--weapon AC5]` does the same with `unzbd mw gamez`'s zip. `--mission readerm2.zbd --beside bulldog_01` also gives the
lines for a mission. The reasons, with the game's addresses: `docs/vehicles.md`, A new vehicle.

### Moving a mech's joints and firepoints (mechlib)

For a mech replacement, the page can move a node in a mech's model: an elbow, a knee, a shoulder, a foot's pivot, the
torso's pivot or a firepoint, to where the new model needs it. Keep a copy of `mechlib.zbd` before you start.

1. Under **Move a mech's joints and firepoints**, drop the game's `zbd/mechlib.zbd`.
2. Choose the mech. Its model shows as a tree: each node's place in its parent's frame, in meters (+x the mech's right,
   +y up, -z forward), and where it sits in the whole mech standing at rest.
3. Click a node. A joint is the pivot of the part below it: the elbow is the hand's (`lhand`), the knee the calf's
   (`lcalf`), the shoulder the arm's (`larm`).
4. Give the move **by** an amount or **to the place**, and how:
   - **with everything under it**: the node moves with its model and the nodes under it;
   - **only the pivot**: the point it turns about moves, and its model and the nodes under it move back by the same
     amount, so nothing is seen to move. This is the one for putting an elbow or knee where a new model bends.
5. Press **Move**. Each move shows what changed, in the full model and the low-detail one. Make as many as you like,
   then **Download mechlib.zbd** and put it in the `zbd` folder in place of the old one.

What to know:

- **The same move is made in the low-detail model** (`mech_<mech>_1`), which the game shows far off. It has no toes;
  the page says what it skipped there.
- **Knees bend where you put them.** The game measures the thigh and calf from the model when the mech is built and
  bends the knee so the foot lands where the walk puts it. Legs much longer or shorter than before straighten or fold
  deeper with the game's own walks; the page warns when a leg changes by more than a quarter.
- **The walk places the hip and the feet**, so moving them changes the mech at rest. The foot's place still sets the
  calf's length, and its sideways place (x) sets the stance width; the hip's height sets how deep the mech crouches
  when its file gives no crouch height.
- **Firepoints stay under their part.** The game reads them from the full model only, in their part's frame. The page
  never moves a node to another parent.
- **Shots hit what you see.** Where a mech can be hit moves with the models; a pivot-only move changes neither. The
  line between front and rear torso hits is centred on the torso's pivot, so a pivot-only move of `torso` moves it;
  moving `torso_polys` doesn't.
- **Every player in a multiplayer game needs the same `mechlib.zbd`.** Nothing compares it, and each machine draws and
  hits mechs with its own.
- The page refuses, changing nothing and saying why: a node that isn't there or whose name is used twice, the model's
  top, a move over 100 m, a thigh or calf shorter than 5 cm, a scaled node's pivot, and a firepoint that isn't directly
  under a part.

`edit_mechlib.py mechlib.zip tree MECH` lists the tree; `edit_mechlib.py mechlib.zip -o out.zip move MECH NODE --by
X,Y,Z` (or `--to X,Y,Z`, `--pivot-only`, `--dfn dfn_<mech>.zrd.json` to check its firepoints too) does a move on
`unzbd mw mechlib`'s zip, for `rezbd mw mechlib`. What the game does with a node's place, with its addresses:
`docs/mechlib.md`, Moving a node.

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
  block has, in groups 1 to 5, with a `tech` (the weapon patch's) the weapon is made in, and with `extra` inside `ammo` (the Sunder's own file has one beside it, which only this rebuild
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

### Looking inside a pilot file or a saved loadout (pilots\<name>.mw3, configs\<mech>.mw3)

    python tools/weapon-patch/read_pilot.py pilots/Name.mw3 [--rows weapon-rows.txt] [--out Name.json]

It gives the pilot as JSON: the training, multiplayer, Instant Action and mech lab records, then each saved campaign
game with the player's mech and loadout, the store, the salvage and the lancemates. Names stand beside the game's
numbers; `--rows` names the weapons a mod adds (numbered from 37 on, in the file's order). The page does the same (Look
inside a pilot file), and shows each saved game's mechs in a line. It only reads.

The layout is in `docs/pilot.md`, sections 2 and 3. A saved game's other file, `pilots\games\<name><op><mission>.mw3`,
holds only the state of the world's animations and isn't read. A Pirate's Moon pilot (version 62) isn't read either.

    python tools/weapon-patch/read_pilot.py configs/bushwacker.mw3

The same program and the same box on the page read the loadouts saved in the mech lab, `configs\<mech>.mw3` (version 15), and
one exported with Ctrl+X (`.m3c`); which kind a file is, is told from what's in it. Each loadout has its engine, armor, heat
sinks, weapons and equipment, each with its tech. The game leaves out a saved loadout whose checksum doesn't fit what it
holds: `checksum_right` says whether it does, and a note names those that don't. The layout is in `docs/mechdef-head.md`.
Pirate's Moon's aren't read.

**Clan equipment on an Inner Sphere mech, in a dfn** (from the game's code, 0x46c320 and 0x46c6bc; not tried in the game): an
equipment line takes a third word, `"clan"` or `"sphere"`, as in `("dsink" "rarm" "clan")`, and that tech holds for the
equipment lines after it. Weapons take the mech's own tech, which is built into the game and isn't in the dfn, unless the
weapon patch is in (1.10.0 or later) and the line names one: "A mech with the other side's weapons", above.

### Shootable missiles, and what's already changed (weapons.zrd, in reader.zbd)

The game can already shoot down a shot in flight: a weapon with `FLYOUT_HEALTH [n]` in `weapons.zrd` gets shots other
shots can hit (lasers, machine guns, shells, splash), each hit takes its damage off `n`, and at 0 the shot is destroyed
(docs/weapons.md: the spawn 0x585681, the hand-off 0x583480). The game reads `n` as a whole number (0x5842ad `fild`):
the one weapon that has it, the turrets' `LRM_BG`, writes `[1.0]`, which reads as 1,065,353,216, so its missiles never
come down to gunfire (AMS downs missiles another way). `[1]` makes one hit from a laser or a gun bring one down; a model
with several missiles in it (the LRM15's `miss_lo_4`) comes down all at once. Seen in the original game on 2026-12-13:
Medium Lasers and lancemates' machine guns brought shootable LRMs down, with AMS off. Pulse lasers barely scratch them
with `[1]`: they do their damage per second while on the shot. A decimal such as `[0.1]` fixes that, with the stand-in's
`FLYOUT_HEALTH_DECIMALS` (above). A shootable missile can also be hit by the other missiles of its own salvo, so whole
volleys blow up as they leave the mech: the stand-in's `FLYOUT_IGNORE_OWN` (above) stops that.

The weapons check page has a table for it (`web/index.html`, "Your reader.zbd"; nothing is uploaded):

1. Keep a copy of the game's `zbd/reader.zbd`, modded or not.
2. Drop it on the table. First it lists what in it differs from the English game's own (1.0 or 1.2): each file, the
   weapons and turrets added or changed, the shots already shootable, the turrets with `PITCH` (see "What's already
   changed" below).
3. Every weapon that fires a missile is in a row with its health in flight (tick the box above the table for every shot,
   not only missiles). Type a whole number, or a decimal if the stand-in's `FLYOUT_HEALTH_DECIMALS` is on (the box says
   so); empty a box for a shot that can't be shot down.
4. Click Download reader.zbd and put it in the game's `zbd` folder in place of the old one.

Only `weapons.zrd` changes, and in it only the weapons whose box changed: every other mod in the file is kept.
`test_missile_edit.py` holds `web/missile-edit.js` to a made-up `reader.zbd` and, when there, the game's own 1.0 and 1.2
files (a modded copy's changes kept through an edit), against `unzbd` and `rezbd`, and runs the page in a headless
Chrome.

### What's already changed (every section of the page)

Every section of the weapons check page lists what in the files given to it is already changed from the English game's
own, 1.0's or 1.2's, so a modder sees their mods before adding to them:

- weapons.json: the weapons added and the weapons changed (and how many are as they were);
- sounds.zrd.json, soils.zrd.json, and every `.zrd.json` the mech check is given: as in the game, changed, or not one of
  the game's files;
- Mech3Msg.dll: the 1.0 or 1.2 game's own, or not (changed, or another language's);
- the turret table: the turrets added or changed, each marked in its row;
- reader.zbd (the shootable missiles section): each file changed, added or missing, the weapons and turrets;
- a world's gamez (the world check and the world editor): each texture, material, model and node changed or added, and
  how many fewer there are. The world is found by its contents, so a renamed folder doesn't matter.

A reader file is compared by its bytes: a `.zrd.json` is read back the way `rezbd` reads it (a number with a point is
a decimal), so a file `unzbd` wrote and nobody changed reads as unchanged, re-spaced or not, and a whole number turned
into a decimal reads as changed (the game reads it differently). A world is compared item by item, as `mech3ax`'s
JSON. An Object3d node's `signs` is left out: `mech3ax` works it out again when it packs, and renaming one node moves
it in hundreds of others. A world's JSON written by a much older or newer `mech3ax` than the page's may read as changed
throughout. Models, scripts, anim and mechlib files aren't compared yet.

The page holds only checksums, never the game's data: `web/stock-diff.js` the crc32 of each reader file of every
`reader*.zbd`, each weapon and turret, and each `Mech3Msg.dll`; `web/stock-worlds.json` 3 bytes per world item, fetched
the first time a world is compared. `make_stock_sums.js GAME_1.0 GAME_1.2 --write` makes both from installed games.
`test_stock_diff.py` holds both to the generator and every section to the game's files, modded copies and an edited
world, in Node and in a headless Chrome.

## What it can't do

- Go past 127 weapons with the stand-in (itself unproven: see What was tested), or 49 with the patched copy, which is 12 new ones. The patched copy has to fit every row
  in free space inside the exe while the file stays the same size, and short names matter too, as they share that space: with 12 new
  rows they get 152 bytes, about 11 characters each. It says so if they don't fit.
- Insert or reorder rows.
- Add a new family.
- Add new models or sounds to a weapon: it uses what the game already has.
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
- **ECM_HIDE (2026-12-12), in the emulator with the built DLL:** the five contact calls go to the stand-in only with
  the line set, and nothing else in the exe changes; at each call, made-up mechs: an enemy with ECM beyond the range
  gets no contact, and one inside it, at it, without ECM, an ally, a vehicle that is no mech, or a NaN distance reaches
  the game's 0x4a9530 with the arguments as pushed and the stack and saved registers as the exe leaves them. Every bad
  settings line and every relied-on byte that differs leaves ECM as in the original. 19 deliberate breaks were all
  caught. Seen in a real game on 2026-12-12 by a player: a squad of ECM mechs stayed off the radar until close.
- **FLYOUT_HEALTH_DECIMALS (2026-12-13), in the emulator with the built DLL:** the reader's nine bytes become the call
  and four `nop`s only with the line set, and nothing else in the exe changes. The reader's own code, run from 0x5842c6
  to its next jump on made-up values: decimals (0.1, 1.0, 2.5, 0) are stored as themselves and whole numbers (1, 50, -1)
  as before, the model's pointer is in EAX and the flags as its `test` leaves them, and the stack and saved registers
  as the exe leaves them. Without the line, every value is stored as the original stores it. Every bad settings line
  and every relied-on byte that differs leaves the reader as in the original. 16 deliberate breaks were all caught.
  Seen in a real game on 2026-12-13 by a player: pulse lasers downed missiles with a decimal health. (Shootable missiles
  themselves were seen first with whole numbers: Medium Lasers and machine guns downed LRMs with `FLYOUT_HEALTH [1]`.)
- **FLYOUT_IGNORE_OWN (2026-12-14), in the emulator with the built DLL:** the shot frame's two calls go to the stand-in
  only with the line set, and nothing else in the exe changes. Each run as the frame makes it (ECX the definition, EDX
  the shot) on made-up definitions and shots: the game's own call is made once, before anything is taken out (the
  hide) or after all is back (the show); taken out are the shooter's other shots of weapons with `FLYOUT_HEALTH`,
  across weapons, to the last definition, only bit 0x10 of each; never the shot itself, other shooters' or unowned
  shots, weapons without `FLYOUT_HEALTH`, empty definitions, a missing node, or a node already out (left out after);
  past 1,024 the rest are left in and all of the 1,024 put back; a shot ended between the two (its node scribbled
  over) is left alone, one started between is left as it is, one moved in its list is still put back, and a list that
  loops ends; the stack and saved registers as the exe leaves them.
  Without the line both calls reach the game's own and nothing is taken out. Every bad settings line and every
  relied-on byte that differs leaves the frame as in the original. 28 deliberate breaks were all caught. In the
  rebuild, before the fix, a Mad Cat's LRM20s ran into their own salvo 0.7 to 8 m out of the launcher. Seen in a real
  game on 2026-12-14 by the player who reported it: the fix confirmed.
- **The critical-hit crash fix (2026-12-19), in the emulator with the built DLL:** the 31 bytes at 0x4b0f5e become
  the new ones, nothing else in the exe changes, and the code pages go back to read-and-execute. CriticalPick's part
  loop, run from 0x4b0f5e on made-up weapons for parts 2, 3, 9, 7, 0 and any part, takes on the same weapons as the
  unpatched exe's; with destroyed weapons whose part is freed (nothing mapped there), the unpatched exe crashes and the
  fixed one passes them over. Any one of the 31 bytes, or of the 23 it relies on past them, that differs leaves the
  code as in the original, with the weapons still added; on an exe whose weapon table differs the fix is in all the
  same; on a small image, an exe loaded elsewhere and Pirate's Moon's, it is not. 12 deliberate breaks were all caught,
  the four that change the new bytes by the loop runs too. Not yet run on a real game.
- **The vehicles' laser crash fix (2026-12-29), in the emulator with the built DLL:** the 53 bytes at 0x4b405f and
  0x4b43b1 become the new ones, nothing else in the exe changes, and the code pages go back to read-and-execute. The
  whole shot and recharge, run on a made-up laser: a mech's leave the same charge, flags, range and x87 stack as the
  unpatched exe's, dry and under water, at 12 heats and 4 frame times; a vehicle's crash the unpatched exe, and with
  the fix they are a dry, cold mech's. Any one of the 53 bytes, or of those it relies on past them, that differs leaves
  the code as in the original, with the weapons and the critical hits' fix still in. 16 deliberate breaks were all
  caught. Not yet run on a real game.
- **The TAG-type weapons' crash fix (2026-12-31), in the emulator with the built DLL:** the 17 bytes at 0x56f280 become
  the new ones, nothing else in the exe changes, and the code pages go back to read-and-execute. A made-up `DESIGNATE`
  beam's start and stop run whole, and its frame's two pitch changes, through the game's own sound code with a stand-in
  for Windows' sound buffer. With no sound, one not loaded, one queued, one not looped out of earshot, and no sound
  system, the unpatched exe crashes at 0x56f280 and the fixed one runs on to the stop; a beam whose sound plays, and
  the function alone over 90 cases, do as the unpatched exe's. Any one of the 17 bytes, or of the 16 after, that
  differs leaves the code as in the original, with the other fixes still in. 13 deliberate breaks were all caught, the
  five that change the new bytes by the runs too. Not yet run on a real game.
- **The target voices (2026-12-31), in the emulator with the built DLL:** the four bytes of the call at 0x41d906 change,
  nothing else in the exe does, and the code pages go back to read-and-execute. The game's own set-target function is run
  on made-up entities with the exe's own class tables: vehicles, field bases, turrets, `targets.zrd` objects, a command
  marker and a plain target, 36 names (a copied type, page-made turrets, the longest name a node takes, one with no end,
  none), in both of the game's sound systems. Each plays the sound it should, with the volume, place and subtitle call a
  mech's gets, and the unpatched exe plays nothing. A mech, another mech's target, no HUD, no target, the sound system
  closed and no such sounds do as in the unpatched exe. Any one of 55 bytes sampled from those it relies on that differs
  leaves the code as in the original, with the other fixes still in. 30 deliberate breaks were all caught. Not yet run on a real game.
- **Mission 1 without a mech (2027-01-01), in the emulator with the built DLL:** the four bytes of the call at 0x4346b0
  change, nothing else in the exe does, and the code pages go back to read-and-execute. The game's own new campaign, with
  its own 16 texts and its own reading of the Bushwacker's file, is run with 8, 15, 16, 19, 20 and 40 skins, and with 5 to 9
  named loadouts, the file read before and not (`test_new_campaign.py`; finding the file, its texts and the saved loadouts are
  made up). With the stand-in every one gives the store of the unchanged file: one Bushwacker, the parts of its "Primary"
  loadout, the starting ammunition. The unpatched exe with the file not read has no mech from 16 skins on, and another
  loadout's parts with 8 skins and 8 or 9 loadouts. Other missions start as before. Any byte of the code it replaces, or of
  those sampled in the two functions it calls, that differs leaves the code as in the original, with the other fixes still
  in. 14 deliberate breaks were all caught. Not yet run on a real game.
- **A weapon line's own tech (2027-01-01), in the emulator with the built DLL:** the six bytes at 0x46c970 change, nothing
  else in the exe does, and the code pages go back to read-and-execute. The game's own mech reader gives the same as the
  unpatched exe for all 19 of its mech files, and for 10 made-up loadouts (an Orion with Clan weapons, an Annihilator with
  four Clan UltraAC10s, a Mad Cat with Inner Sphere ones, wrong words, added weapons) each line's tech and no other
  difference. The tons and slots, the loadout's weapon tons, what the lab takes for the same item, and a save and reload
  follow the line's tech, in the game's own code; the unpatched exe reads the same files as if `tech` weren't there
  (`test_loadout_tech.py`; the weapons' tons and slots are put in from `weapons.zrd`). Any byte it relies on that differs
  leaves the code as in the original. 24 deliberate breaks were all caught. The equipment lines' third word was run too, by
  the unpatched exe. Not run: the lab's screens, a mission and salvage with such a mech. Not yet run on a real game.
- **SKIN_SLOTS (2026-12-31), in the emulator with the built DLL:** the exe's own mech lab is built whole from
  `dlgMechLabII.zrd`, its pictures, sounds, tonnage and campaign store made up, its slots really counted. With a skin that
  costs nothing, the same random presses give the same screens with the stand-in and without. With every mech wearing
  the skin, they give the screens of an exe whose own count is 8 lower, below zero too, but for ACCEPT and the message line;
  so does every answer to "may this go on" for the weapon, ammunition, equipment and armor lists on each part at three
  counts. 33 played-out cases hold what A skin that takes critical slots says: room and no room, from either side and
  round the ends, a lancemate without room, a mech without the skin, a full loadout after it, items taken off, a locked
  lab, the Elemental. Every bad settings line, and the first or last byte of each piece of code it relies on that
  differs, leaves the lab as in the original, with the rest still in. 39 deliberate breaks were all caught. What
  missions, saved loadouts and multiplayer do with a loadout short of slots was read in the exe's code, not run. Not yet
  run on a real game.
- **The settings file's lines (2026-12-20, 1.6.1), in the emulator with the built DLL:** a modder's real file
  (the ECM notes, then `ECM_HIDE 400`, `FLYOUT_HEALTH_DECIMALS`, `FLYOUT_IGNORE_OWN` and `MORE_SKINS 20`) turned
  every setting off with 1.5.0's released DLL (its log: line 13 is not a setting it knows), and keeps all four on
  with 1.6.0's and this one. With words it doesn't know before, between and after the settings, a long word, and
  eleven of them, every setting is on, and the log names each skipped line (the first 8, then how many more). A bad
  value of one setting (a bad `ECM_HIDE` before a good one or another bad one, `ECM_HIDE` twice, `MORE_SKINS 30`,
  or one bad line of each) turns off only that one, with its first bad line and why; a NUL in the file still turns
  all off. 8 deliberate breaks were all caught.
- **MORE_SKINS (2026-12-19), in the emulator with the built DLL:** with the line and every name in a made-up
  `Mech3Msg.dll`, the four counts and the three calls change, and nothing else in the exe does. The exe's own code
  run: the `aiv` check takes skin numbers up to the count less one, Instant Action keeps paints up to the count less
  one (more, put back to it; below 0, to 0) and gives its enemies the paint before the player's for every paint,
  the colour list holds every colour with its name's id and number, and
  the two lists name colours 1 to 8 with the game's ids and 9 on with the line's, for 9, 12 (at 5000) and 26 skins.
  Without the line each stops at 8 as the original. A bad line, a missing name (skin 3, 17 or 26), the shipped
  `Mech3Msg.dll`, and any of the 74 bytes it relies on that differs leave the skins as in the original, the weapons
  still added. 24 deliberate breaks were all caught. With a copy of a modder's real message ids, `MORE_SKINS 26` is
  in and names colours 9 to 26 from 4087 to 4104. Not yet run on a real game.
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
- **A new vehicle (2026-12-29):** the page and `edit_vehicle.py` give the same files in all six worlds, five vehicles in
  each, one of them a copy of a copy; everything the game had comes back byte for byte. In the rebuild, a myrmidon made from
  a bulldog drives, fires and is destroyed in c1's mission 2, and an older save loads. The original's own code, in the
  emulator, ties each copied animation to the copy and every one of the game's to what it had; with the parts' names kept,
  it ties the game's to the copy in 4 worlds. It works on a `gamez.zbd` the page's turret step or an older mech3ax changed.
  Not yet run on a real game.
- **Not tested:** `unzbd` and `rezbd` here, as we haven't run them on this. On a real game, rows beyond the plain PPC, and whether its line clamps went in (they can't be seen directly).
- **Not known:** whether a per-weapon array hides inside some object (the search only sees plain global arrays), and what caused the crash above.

## Running the checks

    pip install unicorn
    python tools/weapon-patch/test_weapon_patch.py
    python tools/weapon-patch/test_proxy.py
    python tools/weapon-patch/test_skin_slots.py
    python tools/weapon-patch/test_new_campaign.py
    python tools/weapon-patch/test_loadout_tech.py
    python tools/weapon-patch/test_new_weapon.py
    python tools/weapon-patch/test_weapon_check.py
    python tools/weapon-patch/test_gamez_check.py
    python tools/weapon-patch/test_gamez_edit.py
    python tools/weapon-patch/test_gamez_zbd.py --game GAME --unzbd P --rezbd P --weapons weapons.zrd.json
    python tools/weapon-patch/test_gamez_zbd.py --mechlib --game GAME --unzbd P --rezbd P
    python tools/weapon-patch/test_mechlib_edit.py [--page]
    python tools/weapon-patch/test_mechlib_load.py
    python tools/weapon-patch/test_gamez_page.py --game GAME
    python tools/weapon-patch/test_turret_edit.py [--game GAME --unzbd P --rezbd P] [--only-add]
    python tools/weapon-patch/test_gamez_page.py --game GAME --turrets
    python tools/weapon-patch/test_gamez_page.py --game GAME --skin
    python tools/weapon-patch/test_vehicle_skin.py [--load]
    python tools/weapon-patch/test_turret_load.py --game GAME --build BUILD
    python tools/weapon-patch/test_vehicle_edit.py [--extra C1_GAMEZ]
    python tools/weapon-patch/test_vehicle_mission.py [--unzbd P]
    python tools/weapon-patch/test_vehicle_page.py
    python tools/weapon-patch/test_vehicle_load.py [--build BUILD] [--gamez C1_GAMEZ]
    python tools/weapon-patch/test_vehicle_bind.py [--worlds c1,t1]
    python tools/weapon-patch/test_mech_check.py
    python tools/weapon-patch/test_stock_diff.py
    python tools/weapon-patch/test_pilot_read.py [PILOT.mw3 ...]

`test_skin_slots.py` runs the mech lab with `SKIN_SLOTS` on; it also needs the rebuild's probe library in `build/` and the exe's
disassembly, as `tests/differential/test_lab_screen.py` does.
`test_new_campaign.py` runs a new campaign with a made-up Bushwacker file; it needs the probe library and mingw.
`test_loadout_tech.py` runs the mech reader on made-up loadouts with `tech` in them; it needs the same.

`test_weapon_check.py` needs Node and no game files: it runs `check_weapons.py` and the page's `web/weapon-check.js` on the same
made-up files, wants the same output from both, and switches off each of their checks in turn to show the cases catch it. It
also holds the field table to the modding reference and to the readers in `src/` (zwep_init.cpp, weapon.cpp).
`test_gamez_check.py` does the same for `check_gamez.py` and `web/gamez-check.js` on made-up worlds with their animations and
weapons, checks the page's zip reading and sorting against Python's, and holds the whole-number keys to the game's JSON readers
(gamez_json.cpp, cls_mechlib_json.cpp) and the weapon keys read as animations and models to zwep_init.cpp.
`test_pilot_read.py` runs `read_pilot.py` and `web/pilot-read.js` on pilots and saved loadouts it writes itself, and the page in a headless Chrome;
no game files needed.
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
