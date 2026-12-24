// Ours, not the exe's: MechWarrior 3's recipe for the setup kit (re-kit's rekit/sdl/setup_screen.h), so mw3
// answers a launcher's `--setup --describe | --search | --look | --install` itself (rekit/sdl/setup_serve.h;
// docs/launcher-split.md, a2). The finds are map_source's, the install install_from_source's, the search the start's.
// Its extras (a3): --copies (GAME FILES' list), --add <disc> (ADD FROM MY DISC), --first-run movies.
#pragma once

#include <string>
#include <vector>

#include "rekit/game_location.h"
#include "rekit/sdl/setup_screen.h"

namespace sdlfe {

struct RecipePlaces {
  std::string write_dir;          // the user folder (a disc's staging goes there)
  std::string cfg_install;        // mw3.cfg's install=
  std::vector<std::string> more;  // the start's other places (the development install, <write dir>/install)
  std::string games_place;        // mw3.cfg's games_mw3=: the folder the launcher's INSTALL put the game in
};
rekit::sdl::Game mw3_recipe(const RecipePlaces& places);
// The search past an installed copy, the recipe's and the game's own find screen's alike (BT-245): MechWarrior 3's disc in a
// drive, else a download of it in Downloads (rekit::find_download; on Windows and Linux the Desktop and Documents too).
// "": none. `progress` as rekit::find_source's, with the file's name for the entry; false stops the search. A zip of
// a disc image takes about a second to look into: the find screen runs this on its work thread.
std::string mw3_find_source(const rekit::SourceProgress& progress = {});

// What the player should know before playing with `install` (the status's notes): the start check's first, their
// count in `once` (the status's notes_once: a launcher shows those once until they change), then launcher_notes'
// (the data's version, the music, the movies), shown every time.
std::vector<std::string> mw3_notes(const std::string& install, const std::string& version, const std::string& write_dir,
                                   int* once = nullptr);
// What `install` lacks and plays without (the status's lacks), in the words of its --copies row's missing, from the
// same code.
std::vector<std::string> mw3_lacks(const std::string& install, const std::string& version, const std::string& write_dir);

// The copy the status reports (docs/launcher-split.md, b2), in the order the launcher looked before: the card
// INSTALL's folder's install/ and this program's own marked game folder's, mw3.cfg's install=, the user folder's
// install/, the installer's places, `more`. The first whole one (check_install) is taken; `offered` when it came
// from the installer's places, or is any other while the game's own folder is set: the launcher offers to copy it in.
struct StatusFind {
  bool ok = false, offered = false;
  bool own = false;  // from the game's own folders (the card INSTALL's, this program's): never saved as mw3.cfg's
  std::string dir, version, summary;  // dir and summary also when only an incomplete copy was found
};
StatusFind mw3_status_find(const RecipePlaces& places);
// A player's copy read in place (read_in_place) that mw3.cfg's install= names, since uninstalled or moved: the plain
// words for it ("MechWarrior 3's game files are gone from <it>.", or "... in <it> are no longer complete: <why>"),
// "" when it is whole, unnamed, or a rebuild's own copy (whose incomplete state the game's own box says, as before).
std::string mw3_install_gone(const std::string& cfg_install, const std::string& write_dir);

// MechWarrior 3's folder L (rekit::game_location; the kit's DESIGN.md, Where a game lives): its program beside
// L/install. `program` stands for this program in checks ("": its own: the Mac app, its own AppImage, the program's
// folder). folder "" means the user folder's install/ (a development build, a folder holding other files, a Mac app
// not yet moved into its folder), `why` saying so.
rekit::GameLocation mw3_game_location(const std::string& program = {});
// Where the setup copies a disc, image or download: L/install, else <user folder>/install.
std::string mw3_default_out(const std::string& write_dir, const std::string& program = {});
// On a start (2026-11-28; DESIGN.md, Existing installs): L found, it is marked (mark_game_folder), and the user
// folder's install/ moves into L/install once when it is MechWarrior 3's own copy (mw3-install.txt or the kit's
// manifest; never a player's copy, rekit::move_user_install); mw3.cfg's install= then names the new place when it
// named the old one (`install` the new place, else ""). `log` lines for the run's log.
// `waiting`: the moves' leftovers still there after this start's retry (tried again at each start).
struct GameFolderSettle {
  std::string folder;
  std::string install;
  std::vector<std::string> log;
  std::vector<std::string> waiting;
};
GameFolderSettle mw3_settle_game_folder(const std::string& write_dir, const std::string& cfg_install, const std::string& program = {});
// The words for the menu's corner (MenuHooks::start_note) about `waiting`: each said once (kept in the user folder's
// install-left-said.txt), then retried quietly; one no longer waiting leaves the file, which goes when empty. "" none.
std::string mw3_settle_note(const std::string& write_dir, const std::vector<std::string>& waiting);

// Where a disc's music is written by an install: "" (none) when the user folder's music/ already holds tracks (the
// player's own rips, read before L's; docs/upgrade-audit.md), else <media>/music.
std::string disc_music_dir(const std::string& media, const std::string& write_dir);

}  // namespace sdlfe
