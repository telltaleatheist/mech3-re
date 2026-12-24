MechWarrior 3 on its own. The BattleTech launcher installs and updates it from this page.

## Download

- **Windows:** `Mech3-Setup-v1.14.0.exe` (or `Mech3-v1.14.0-win64.zip`, or `Mech3-v1.14.0-win64-portable.zip` for a
  copy that keeps everything in its own folder)
- **Mac:** `Mech3-v1.14.0-mac.dmg`
- **Linux:** `Mech3-v1.14.0-x86_64.AppImage`

The `MW3-alone-*` files are the same files under their old names, for copies of 1.8.2 and earlier to update
themselves.

## What's new

- **Aim with a controller's motion sensor: GYRO AIM,** on the UPGRADES page and off to start. With a Switch Pro
  Controller, a DualShock 4 or a DualSense, turning or tilting the controller turns the torso by the same amount. GYRO
  SPEED scales it. I have tested it with a simulated controller, not yet by hand with a real one: please tell me how it
  feels.
- **GYRO PAUSE, a new command on the controls screen:** hold it to bring your hands back without moving the aim. GYRO
  AIM can also be set to WHILE HELD, so the controller aims only while that button is held.
- **Music from some disc images played as white noise** (mw3-re issue #29). It now plays as it should, also when it was
  already set up.
- **Music from a zipped disc image:** when the game and the music were in one `.bin` file, none was set up, and the game
  didn't say so; when only the music was in one file, its two tracks became one. Now every track is set up. If your copy
  has no music, or one long track, pick the same `.zip` with ADD FROM MY DISC: in the launcher it is under GAME FILES;
  if you start the game on its own, hold Shift while it starts.
- **Music in MP3, FLAC or Ogg files is used** when your disc image has it that way.
- **Windows Setup:** if Windows shuts down while the game is updating, the game still works afterwards and simply
  updates again.
- **I also fixed the installer deleting Pirate's Moon or MechWarrior 1 Remake** when you had installed one of them in
  the same folder.
- **Setting the game up again now keeps your own files:** one you added stays where it was, and a game file you changed
  goes to a "kept files" folder. Before, they were deleted.
- **CHECK MY FILES no longer adds its list of files to your own copy of the game:** it keeps the list in your data folder
  instead.
- **Choosing another copy of the game files no longer deletes what you had added to the earlier copy:** I move it to
  "kept files" first.
- **On a Mac, updates from 1.14.0 on keep files you put inside the app** the same way. The update to 1.14.0 itself may
  not do it yet, so copy them out first.
- **A long path to your game files no longer runs off the setup screen.**
- **A and B on a controller are the ones printed on it** in the setup and its menu, on a Nintendo controller too.
- **I fixed controllers that stayed dead during setup:** one that was connected or found while setup was already at work
  didn't respond until setup was over.
- **The UPGRADES page's switches stay inside their frame** and scroll, with the arrows at its edge or the mouse wheel.
- **Linux: without Vulkan, the game's own setup no longer leads to the BattleTech launcher's main screen.**
- **On Windows, the game's log now includes its error messages.** Before, they were lost in a normal start, so a log
  sent with a report could lack the reason for a problem.

Installing over an earlier version keeps your pilots, saves, settings and mods.

Full notes: [release-notes-1.14.0.md](https://github.com/telltaleatheist/mech3-re/blob/v1.14.0/docs/release-notes-1.14.0.md).
`SHA256SUMS` and `SHA256SUMS.sig` are under Assets.
