#include "frontend/sdl/mw3_recipe.h"

#include <SDL3/SDL_filesystem.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <utility>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "frontend/sdl/launcher_notes.h"
#include "frontend/sdl/movie_import.h"
#include "frontend/sdl/sdl_install.h"
#include "frontend/sdl/sdl_music.h"
#include "frontend/sdl/sdl_update.h"
#include "rekit/game_folder.h"
#include "rekit/hash.h"
#include "rekit/manifest.h"
#include "gamez/zutil/zutl_path.h"
#include "mech3/disc_music.h"
#include "mech3/game_setup.h"
#include "mech3/source_map.h"

namespace fs = std::filesystem;

namespace sdlfe {
namespace {

namespace src = mech3::source;

// The contract's names for what source_rules calls "mw3" and "pm".
constexpr const char* kId = "mech3";
constexpr const char* kPmId = "mech3-pm";

// Pirate's Moon judged in the last walk: the words for a pick of it (recognise is given only the path). Cleared by
// the words of a find; one look at a time (a served ask is one).
std::atomic<bool> pm_seen{false};

rekit::SourceRules contract_rules() {
  rekit::SourceRules r = src::source_rules();
  for (rekit::Clue& c : r.clues)
    c.judge = [judge = c.judge](const std::vector<uint8_t>& bytes) {
      rekit::Identity id = judge(bytes);
      if (id.game == "mw3") id.game = kId;
      if (id.game == "pm") id.game = kPmId, pm_seen = true;
      return id;
    };
  return r;
}

// The files MechWarrior 3 is downloaded as (Redump's zip and its data track, the common ISO-version zip and its .iso),
// for the look in Downloads (rekit::download_candidates): a name or a size fits.
rekit::SearchHints download_hints() {
  rekit::SearchHints h;
  h.known_files = {{"MechWarrior 3 (USA).zip", 624970304},
                   {"MechWarrior 3 (USA) (Track 1).bin", 626325840},
                   {"MechWarrior-3_Win_EN_ISO-Version.zip", 483852345},
                   {"Mechwarrior 3.iso", 545073152},
                   {"MechWarrior 3.zip", 0}};
  return h;
}

src::Found ours(rekit::Found k) {
  k.game = k.game == kId ? "mw3" : k.game == kPmId ? "pm" : k.game;
  return src::from_kit(k);
}

rekit::sdl::InstallResult from(const mech3::setup::Result& r) {
  rekit::sdl::InstallResult i;
  i.ok = r.ok, i.cancelled = r.cancelled, i.summary = r.summary, i.install_dir = r.install_dir;
  for (const std::string& w : r.warnings) i.summary += " " + w;
  return i;
}
mech3::setup::ProgressFn to_ours(const rekit::sdl::ProgressFn& p) {
  return [p](const mech3::setup::Progress& q) { return p(rekit::sdl::Progress{q.stage, q.fraction, q.message}); };
}

// have_music, but the setup's track 02 with tracks 2 and 3 in one (mech3/disc_music.h) is none: ADD FROM MY DISC puts it right.
bool joined_music(const fs::path& dir) {
  std::error_code ec;
  for (const char* t3 : {"track03.ogg", "track03.flac", "track03.wav", "track03.mp3"})
    if (fs::is_regular_file(dir / t3, ec)) return false;
  return mech3::setup::joined_disc_tracks((dir / "track02.wav").string());
}
bool music_in(const std::vector<std::string>& dirs) {
  return std::any_of(dirs.begin(), dirs.end(), [](const std::string& d) { return have_music({d}) && !joined_music(d); });
}
// The disc's tracks are in `music` now: such a file in the user folder's music\, looked in first, goes.
void drop_joined(const std::string& wd, const std::string& music) {
  std::error_code ec;
  const fs::path mine = fs::path(wd) / "music";
  if (!wd.empty() && !fs::equivalent(mine, music, ec) && joined_music(mine)) fs::remove(mine / "track02.wav", ec);
}

// What an install lacks, as the launcher's notes have it: music in the media folder, the install's own music\ or the
// user folder's (a rip put there still plays); movies in the install's or the media folder's video\.
struct Lacks {
  bool music = false, movies = false;
  std::string media, music_dir;
};
Lacks lacks(const std::string& install, const std::string& wd) {
  Lacks l;
  l.media = media_dir(install, wd);
  const fs::path music = l.media.empty() ? fs::path("music") : fs::path(l.media) / "music";
  const std::string own = zutl::any_case(install, "music");
  l.music = !music_in({music.string(), own.empty() ? (fs::path(install) / "music").string() : own,
                         wd.empty() ? std::string() : (fs::path(wd) / "music").string()});
  l.movies = !have_movies(install, l.media);
  l.music_dir = fs::path(music).make_preferred().string();
  return l;
}

// What copy `d` (data `version`) lacks and plays without, in a --copies row's words: its own music\, the media
// folder's or the user folder's (`media` of the copy in use; a rip put there plays with any copy), its movies.
std::vector<std::string> lacks_words(const std::string& d, const std::string& version, const Lacks& media, const std::string& wd) {
  std::vector<std::string> out;
  const std::string own = zutl::any_case(d, "music");
  std::vector<std::string> music = {own.empty() ? (fs::path(d) / "music").string() : own, media.music_dir};
  if (!wd.empty()) music.push_back((fs::path(wd) / "music").string());
  if (!music_in(music)) out.push_back("music");
  if (!have_movies(d, media.media)) out.push_back("movies");
  if (version == "1.0" || version == "1.0 with 1.2 files") out.push_back("the 1.2 patch");
  return out;
}

}  // namespace

std::vector<std::string> mw3_notes(const std::string& install, const std::string& version, const std::string& write_dir, int* once) {
  const Lacks l = lacks(install, write_dir);
  const mech3::setup::Result c = mech3::setup::start_check(install, write_dir, false);
  std::vector<std::string> notes = c.ok ? c.warnings : std::vector<std::string>{};
  if (once) *once = static_cast<int>(notes.size());
  for (const std::string& n : launcher_notes(version, !l.music, !l.movies, l.music_dir)) notes.push_back(n);
  return notes;
}

std::vector<std::string> mw3_lacks(const std::string& install, const std::string& version, const std::string& write_dir) {
  return lacks_words(install, version, lacks(install, write_dir), write_dir);
}

std::string mw3_install_gone(const std::string& cfg_install, const std::string& write_dir) {
  if (cfg_install.empty()) return {};
  std::error_code ec;
  const std::string shown = fs::path(cfg_install).make_preferred().string();
  if (!fs::is_directory(cfg_install, ec)) return "MechWarrior 3's game files are gone from " + shown + ".";
  if (!read_in_place(cfg_install)) return {};
  const mech3::setup::Result r = mech3::setup::check_install(cfg_install, write_dir);
  if (r.ok) return {};
  return "MechWarrior 3's game files in " + shown + " are no longer complete" + (r.summary.empty() ? "." : ": " + r.summary);
}

StatusFind mw3_status_find(const RecipePlaces& at) {
  StatusFind out;
  // The launcher's order (its find_install before b2): the game's own folder's copy (the card INSTALL's folder, then
  // the marked folder this program is in), mw3.cfg's, the user folder's, the installer's places, the development copy.
  std::vector<std::string> tries;
  size_t own_count = 0;
  if (!at.games_place.empty()) tries.push_back((fs::path(at.games_place) / "install").make_preferred().string()), ++own_count;
  if (const std::string mine = own_game_files("mw3"); !mine.empty()) tries.push_back(mine), ++own_count;
  const bool has_own = own_count > 0;
  if (!at.cfg_install.empty()) tries.push_back(at.cfg_install);
  if (!at.write_dir.empty()) tries.push_back((fs::path(at.write_dir) / "install").string());
  const size_t searched_from = tries.size();
  for (const std::string& c : install_candidates()) tries.push_back(c);
  const size_t searched_to = tries.size();
  for (const std::string& c : at.more) tries.push_back(c);
  for (size_t i = 0; i < tries.size(); ++i) {
    const std::string& d = tries[i];
    if (d.empty() || !install_valid(d)) continue;
    const mech3::setup::Result r = mech3::setup::check_install(d, at.write_dir);
    if (!r.ok) {
      if (out.dir.empty()) out.dir = d, out.summary = r.summary;  // incomplete, unless a later one is whole
      continue;
    }
    out.ok = true, out.dir = r.install_dir.empty() ? d : r.install_dir, out.version = r.version, out.summary = r.summary;
    // Offered, not taken: a find of the search, or any other copy while the game's own folder is set; but a player's
    // installed copy is read where it is (read_in_place, 2026-11-28), only a rebuild's own copy is copied in.
    out.offered = ((i >= searched_from && i < searched_to) || (has_own && i >= own_count && i < searched_to)) &&
                  !read_in_place(out.dir);
    out.own = i < own_count;
    return out;
  }
  return out;
}

namespace {
// The copy in use: the status's (b2), as the launcher shows it in use.
std::string in_use(const RecipePlaces& at) {
  const StatusFind f = mw3_status_find(at);
  return f.ok ? f.dir : std::string();
}
}  // namespace

rekit::sdl::Game mw3_recipe(const RecipePlaces& at) {
  const std::string write_dir = at.write_dir, cfg_install = at.cfg_install;
  const std::vector<std::string> more = at.more;
  mech3::setup::music_plays() = SdlMusicOutput::kinds();
  rekit::sdl::Game g;
  g.id = kId, g.title = "MechWarrior 3", g.folder_key = "mw3", g.folder_name = "MechWarrior 3", g.program = "Mech3.exe";
  g.rules = contract_rules();
  // As FIND THE GAME: an installed copy (mw3.cfg's, the start's places, the installer's), else a disc in a drive, else
  // a download of it (this search skips the kit's own look in Downloads, BT-103).
  g.search = [cfg_install, more, rules = g.rules] {
    bool searched = false;
    const std::string found = find_install(cfg_install, more, false, &searched);
    if (!found.empty()) return found;
    const std::vector<mech3::setup::DiscSource> discs = mech3::setup::find_discs();
    if (!discs.empty()) return discs.front().path;
    return rekit::find_download(download_hints(), [&](const std::string& p) {
      const rekit::Found f = rekit::find_source(p, rules);
      return f.kind != rekit::Found::kNothing && f.game == kId;
    });
  };
  g.describe = [](const rekit::Found& k) {
    pm_seen = false;
    return src::game_words(ours(k));
  };
  g.recognise = [](const std::string&) {
    const bool pm = pm_seen.exchange(false);
    src::Found f;
    f.game = src::Found::kPiratesMoon;
    return pm ? src::game_words(f) : std::string();
  };
  g.install = [write_dir](const rekit::Found& k, const std::string& out, const std::string& media, const rekit::sdl::ProgressFn& p) {
    const std::string music = disc_music_dir(media, write_dir);
    const mech3::setup::Result r = mech3::setup::install_from_source(ours(k), out, "", music, write_dir, to_ours(p));
    if (r.music_tracks) drop_joined(write_dir, music);
    return from(r);
  };
  // A player's installed copy is read where it is (read_in_place): never written, its movies converted into the user
  // folder (media_dir) and the 1.2 patch built in. A disc, an image or anything in an archive is copied.
  g.in_place = [](const rekit::Found& k) {
    const src::Found f = ours(k);
    return f.kind == src::Found::kInstall && f.on_disk && f.game != src::Found::kPiratesMoon && read_in_place(f.path) ? f.path
                                                                                                                  : std::string();
  };
  // GAME FILES' list (the launcher's find_copies): every copy where the start and the launcher look, each once, the one
  // in use first, with what the game would lack with it. Music or movies the media folder holds count for every copy.
  g.copies = [at](const rekit::sdl::SetupOptions&) {
    std::vector<rekit::sdl::CopyRow> rows;
    const std::string use = in_use(at);
    std::vector<std::string> tries;
    if (!use.empty()) tries.push_back(use);
    if (!at.games_place.empty()) tries.push_back((fs::path(at.games_place) / "install").make_preferred().string());
    if (!at.cfg_install.empty()) tries.push_back(at.cfg_install);
    if (!at.write_dir.empty()) tries.push_back((fs::path(at.write_dir) / "install").string());
    for (const std::string& c : install_candidates()) tries.push_back(c);
    for (const std::string& c : at.more) tries.push_back(c);
    const Lacks media = lacks(use, at.write_dir);  // the media folder's music, for every copy
    std::error_code ec;
    for (const std::string& d : tries) {
      if (d.empty() || !fs::is_directory(d, ec) || !install_valid(d)) continue;
      bool seen = false;
      for (const rekit::sdl::CopyRow& c : rows) seen = seen || fs::equivalent(c.path, d, ec);
      if (seen) continue;
      const mech3::setup::Result r = mech3::setup::check_install(d, at.write_dir);
      if (!r.ok) continue;
      rekit::sdl::CopyRow c;
      c.path = d, c.data = r.version == "unknown" ? std::string() : r.version;
      c.in_use = !use.empty() && fs::equivalent(d, use, ec);
      c.missing = lacks_words(d, r.version, media, at.write_dir);
      rows.push_back(std::move(c));
    }
    return rows;
  };
  // ADD FROM MY DISC: what the copy in use lacks (its movies, a cue's music) from a disc, its image or download; ""
  // asks for the disc in a drive.
  g.add = [at](const std::string& pick, const rekit::sdl::SetupOptions&, const rekit::sdl::ProgressFn& p) {
    const std::string use = in_use(at);
    if (use.empty()) throw std::runtime_error("MechWarrior 3 is not set up yet: there is nothing to add to.");
    std::string source = pick;
    if (source.empty()) {
      const std::vector<mech3::setup::DiscSource> discs = mech3::setup::find_discs();
      if (discs.empty()) throw std::runtime_error("No disc in a drive.");
      source = discs.front().path;
    }
    const Lacks l = lacks(use, at.write_dir);
    if (!l.music && !l.movies) {
      rekit::sdl::InstallResult r;
      r.ok = true, r.summary = "The game files in use lack nothing a disc has.";
      return r;
    }
    const std::string music = l.music ? (fs::path(l.media) / "music").string() : std::string();
    const mech3::setup::Result r = mech3::setup::add_from_disc(source, l.movies ? (fs::path(l.media) / "video").string() : std::string(), music, to_ours(p));
    if (r.music_tracks) drop_joined(at.write_dir, music);
    return from(r);
  };
  // The status's pending "movies" (the launcher's convert_movies): the AVIs of the copy in use, and of the media
  // folder's video\ (added from a disc), through mw3import into the media folder. Windows plays the AVIs as they are.
  g.first_run = [at](const std::string& step, const rekit::sdl::SetupOptions&, const rekit::sdl::ProgressFn& p) {
    if (step != "movies") throw std::runtime_error("There is no first-run step " + step + ".");
    rekit::sdl::InstallResult r;
#if defined(_WIN32)
    (void)p;
    r.ok = true, r.summary = "The movies play as they are on Windows.";
#else
    const std::string use = in_use(at);
    if (use.empty()) throw std::runtime_error("MechWarrior 3 is not set up yet: there are no movies to convert.");
    const std::string wd = media_dir(use, at.write_dir);
    std::error_code ec;
    const bool same = fs::equivalent(use, wd, ec);
    const int a = movies_missing(use, wd), b = same ? 0 : movies_missing(wd, wd), total = a + b;
    int base = 0, code = 0;
    for (const auto& [src, n] : {std::pair<std::string, int>{use, a}, std::pair<std::string, int>{wd, b}}) {
      if (n == 0) continue;
      code = run_importer(src, wd, [&](int done, int, const std::string& name) {
        return p(rekit::sdl::Progress{"Converting the movies (" + std::to_string(base + done) + " of " + std::to_string(total) + ")",
                                      total ? static_cast<double>(base + done) / total : 0, name});
      });
      if (code != 0) break;
      base += n;
    }
    r.ok = code == 0, r.cancelled = code == 1;
    r.summary = r.ok          ? std::to_string(total) + " movies converted for this computer."
                : r.cancelled ? "Converting the movies was stopped; the rest are done when the game starts."
                              : "Some movies could not be converted; the game plays without them.";
#endif
    return r;
  };
  return g;
}

rekit::GameLocation mw3_game_location(const std::string& program) {
  std::string self = program;
  if (self.empty()) self = own_appimage();  // the AppImage file, never one inherited from the launcher's
  if (self.empty())
    if (const char* base = SDL_GetBasePath()) self = base;  // the program's folder; inside a Mac app, the app is found
  rekit::GameLocation l = self.empty() ? rekit::GameLocation{} : rekit::game_location(self, "mw3", "MechWarrior 3", install_kind(),
                                                                                      install_kind() == rekit::InstallKind::kWindowsSetupMachine);
  if (self.empty()) l.why = "the program's place is unknown: the user folder is used";
  if (l.move_mac_app) l.folder.clear(), l.why += " (not moved yet: the user folder is used)";  // the Mac move is its own step
  return l;
}

std::string mw3_default_out(const std::string& write_dir, const std::string& program) {
  const std::string l = mw3_game_location(program).folder;
  if (!l.empty()) return (fs::path(l) / "install").make_preferred().string();
  return write_dir.empty() ? std::string() : (fs::path(write_dir) / "install").make_preferred().string();
}

namespace {
// An earlier game folder of ours that the program has left (docs/upgrade-audit.md, gap 6): a folder, not a link, not
// `l`, carrying this game's mark (game=<key>), and no program in it (an .exe, .app or AppImage, an uninstaller, or a
// rebuild's program without an extension): a copy still installed there is never touched.
bool left_game_folder(const fs::path& x, const std::string& l, const char* key) {
  std::error_code ec;
  if (x.empty() || fs::is_symlink(fs::symlink_status(x, ec)) || !fs::is_directory(x, ec)) return false;
  if (fs::exists(l, ec) && fs::equivalent(x, l, ec)) return false;
  bool marked = false;
  std::ifstream in(x / rekit::kGameFolderMark);
  for (std::string line; std::getline(in, line);) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line == std::string("game=") + key) marked = true;
  }
  if (!marked) return false;
  for (fs::directory_iterator it(x, ec), end; !ec && it != end; it.increment(ec)) {
    std::string n = it->path().filename().string(), ext = it->path().extension().string();
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (ext == ".exe" || ext == ".app" || ext == ".appimage" || n.rfind("unins", 0) == 0 || n == "mw3" || n == "mw3pm" ||
        n == "mw3launcher" || n == "mw1")
      return false;
  }
  return !ec;
}
// A symbolic link, or on Windows any reparse point (a junction MinGW takes for a plain folder): never removed through.
bool link_at(const fs::path& p) {
  std::error_code ec;
  if (fs::is_symlink(fs::symlink_status(p, ec))) return true;
#if defined(_WIN32)
  const DWORD a = GetFileAttributesW(p.wstring().c_str());
  return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
  return false;
#endif
}

// Whether `inner` is `outer` or inside it: by the file system's identity at each level up (any spelling, case or
// link), and by the names of the canonical paths, case-insensitive on Windows and the Mac, where they don't exist.
bool holds(const fs::path& outer, const fs::path& inner) {
  std::error_code ec;
  if (fs::exists(outer, ec))
    for (fs::path p = inner; !p.empty(); p = p.parent_path()) {
      std::error_code e;
      if (fs::exists(p, e) && fs::equivalent(p, outer, e)) return true;
      if (p == p.parent_path()) break;
    }
  const auto norm = [](const fs::path& x) {
    std::error_code e;
    fs::path c = fs::weakly_canonical(x, e);
    if (e) c = fs::absolute(x, e);
    c = c.lexically_normal();
    return c.filename().empty() && c.has_relative_path() ? c.parent_path() : c;
  };
  const auto same_name = [](std::string a, std::string b) {
#if defined(_WIN32) || defined(__APPLE__)
    for (std::string* t : {&a, &b})
      for (char& ch : *t) ch = (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch;
#endif
    return a == b;
  };
  const fs::path o = norm(outer), i = norm(inner);
  auto ii = i.begin();
  for (auto oi = o.begin(); oi != o.end(); ++oi, ++ii)
    if (ii == i.end() || !same_name(oi->string(), ii->string())) return false;
  return true;
}
// One folder, or one holding the other (review, 2026-11-29): never moved into, nor cleared against, itself.
bool same_or_nested(const fs::path& a, const fs::path& b) { return holds(a, b) || holds(b, a); }

// What a move left behind: its copy checked whole into `to` (the kit's copy, verify, then remove), the source not all
// removed (a file held open, or no right to delete it). Recorded in the user folder and retried at each start; only a
// file whose copy at `to` is the same (relative path, size and SHA-256) goes, then the folders left empty; anything
// else stays, said. Never a link, nor through one.
constexpr const char* kLeftBehind = "install-left-behind.txt";
bool clear_left(const fs::path& left, const fs::path& to, std::string* kept) {
  std::error_code ec;
  if (!fs::exists(fs::symlink_status(left, ec))) return true;
  if (link_at(left)) return *kept = left.string() + " (a link)", false;
  // Every file would match itself: the game files gone (review, 2026-11-29).
  if (!fs::is_directory(to, ec)) return *kept = "its files (the copy's folder " + to.string() + " is not there)", false;
  if (same_or_nested(left, to)) return *kept = "its files (the same folder as the copy's, " + to.string() + ", or one holds the other)", false;
  std::vector<fs::path> dirs;
  bool all = true;
  for (fs::recursive_directory_iterator it(left, ec), end; !ec && it != end; it.increment(ec)) {
    const fs::path p = it->path(), rel = p.lexically_relative(left);
    std::error_code e;
    if (link_at(p)) {
      it.disable_recursion_pending();
      if (kept->empty()) *kept = p.string();
      all = false;
    } else if (it->is_directory(e)) {
      dirs.push_back(p);
    } else if (fs::is_regular_file(to / rel, e) && fs::file_size(to / rel, e) == fs::file_size(p, e) && !e &&
               !rekit::sha256_path_hex(p).empty() && rekit::sha256_path_hex(p) == rekit::sha256_path_hex(to / rel)) {
      fs::permissions(p, fs::perms::owner_write, fs::perm_options::add, e);
      if (!fs::remove(p, e)) {
        if (kept->empty()) *kept = p.string();
        all = false;
      }
    } else {
      if (kept->empty()) *kept = p.string();
      all = false;
    }
  }
  if (ec) return *kept = left.string() + " (" + ec.message() + ")", false;
  for (auto d = dirs.rbegin(); d != dirs.rend(); ++d) fs::remove(*d, ec);  // deepest first; only empty ones go
  fs::remove(left, ec);
  return all && !fs::exists(left, ec);
}

// Moves' leftovers (`add`, and the record's "<left>\t<to>" lines) retried: those cleared dropped and returned, the rest
// kept in the record for the next start.
// The record is a file anyone can edit: a line is acted on only when `trusted` takes it (the caller's own places);
// any other is said and dropped, nothing deleted.
std::vector<fs::path> retry_left(const std::string& write_dir, const std::vector<std::pair<fs::path, fs::path>>& add,
                                 const std::function<bool(const fs::path&, const fs::path&)>& trusted, std::vector<std::string>* log) {
  std::vector<fs::path> cleared;
  const fs::path rec = fs::path(write_dir) / kLeftBehind;
  std::vector<std::pair<fs::path, fs::path>> lines = add;
  {
    std::ifstream in(rec);
    for (std::string line; std::getline(in, line);) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (const size_t tab = line.find('\t'); tab != std::string::npos && tab > 0)
        lines.push_back({zutl::path_from_config(line.substr(0, tab)), zutl::path_from_config(line.substr(tab + 1))});
    }
  }
  std::string text;
  std::error_code ec;
  for (const auto& [left, to] : lines) {
    if (text.find(left.string() + "\t") != std::string::npos) continue;  // once
    if (!trusted(left, to)) {
      log->push_back("a left-behind line not for this game's places, dropped (nothing removed): " + left.string() + " -> " + to.string());
      continue;
    }
    if (same_or_nested(left, to)) {  // never clearable: said and dropped (clear_left refuses it too)
      log->push_back("a left-behind line whose two folders are one, or one holds the other, dropped (nothing removed): " +
                     left.string() + " -> " + to.string());
      continue;
    }
    std::string kept;
    if (clear_left(left, to, &kept)) {
      log->push_back("left behind by a move, now removed: " + left.string());
      cleared.push_back(left);
      continue;
    }
    log->push_back("left behind by a move: " + left.string() + " still holds " + kept + ": tried again at the next start");
    text += left.string() + "\t" + to.string() + "\n";
  }
  if (text.empty()) fs::remove(rec, ec);
  else std::ofstream(rec, std::ios::binary) << text;
  return cleared;
}

// The left folder's empty folders removed, then its mark and the folder itself when nothing else is left; anything
// else keeps it (and its mark). An all-users one may refuse a user: its Setup clears it at the next run.
void tidy_left_folder(const fs::path& x, std::vector<std::string>* log) {
  std::error_code ec;
  std::vector<fs::path> entries;
  for (fs::directory_iterator it(x, ec), end; !ec && it != end; it.increment(ec)) entries.push_back(it->path());
  std::string kept;
  for (const fs::path& e : entries) {
    std::error_code e2;
    if (e.filename() == rekit::kGameFolderMark) continue;
    if (!fs::is_symlink(fs::symlink_status(e, e2)) && fs::is_directory(e, e2) && fs::is_empty(e, e2) && fs::remove(e, e2)) continue;
    if (kept.empty()) kept = e.filename().string();
  }
  if (!kept.empty()) return log->push_back("the earlier game folder " + x.string() + " still holds " + kept + ": left there");
  if (fs::remove(x / rekit::kGameFolderMark, ec) && fs::remove(x, ec)) return log->push_back("the earlier game folder removed: " + x.string());
  log->push_back("the earlier game folder " + x.string() + " is empty but could not be removed (" + ec.message() + "): its Setup clears it");
}
}  // namespace

GameFolderSettle mw3_settle_game_folder(const std::string& write_dir, const std::string& cfg_install, const std::string& program) {
  GameFolderSettle out;
  const rekit::GameLocation l = mw3_game_location(program);
  out.log.push_back("game folder: " + (l.folder.empty() ? std::string("the user folder") : l.folder) + " (" + l.why + ")");
  if (l.folder.empty() || write_dir.empty()) return out;
  out.folder = l.folder;
  std::error_code ec;
  if (!fs::is_regular_file(fs::path(l.folder) / rekit::kGameFolderMark, ec)) {
    std::string error;
    if (rekit::mark_game_folder(l.folder, "mw3", {"install", "music", "video", "rebuild-game-folder.txt", "rebuild-games.txt"}, &error, program))
      out.log.push_back("game folder marked: " + l.folder);
    else
      out.log.push_back("game folder not marked: " + error);
  }
  const fs::path from = fs::path(write_dir) / "install", to = fs::path(l.folder) / "install";
  std::vector<std::pair<fs::path, fs::path>> left;  // moved, checked, but the source not all removed
  // Recorded, and said as retried: the kit's "delete ... by hand" is the game's to do now (bt dev 2, case 11h).
  const auto note_left = [&](const rekit::InstallMove& m, const fs::path& f, const fs::path& t) {
    std::error_code e;
    if (!m.moved || !fs::exists(fs::symlink_status(f, e))) return m.why;
    left.push_back({f, t});
    const std::string hand = ", but the old copy could not be removed: delete " + f.string() + " by hand";
    const size_t at = m.why.find(hand);
    return (at == std::string::npos ? m.why : m.why.substr(0, at)) + ", but the old copy could not all be removed: tried again at each start";
  };
  // The kit refuses one folder into itself and `from` inside a non-empty `to`, not an empty `to` inside `from` (filled,
  // then `from` removed with it): any overlap refused here (review, 2026-11-29).
  const auto move = [](const fs::path& f, const fs::path& t, const std::function<bool(const std::string&)>& own,
                       const std::string& remembered) {
    if (same_or_nested(f, t)) {
      rekit::InstallMove r;
      r.why = f.string() + " and " + t.string() + " are one folder, or one holds the other: nothing moved";
      return r;
    }
    return rekit::move_user_install(f.string(), t.string(), own, remembered);
  };
  const auto owned = [](const std::string& d) {
    std::error_code e;
    return fs::is_regular_file(fs::path(d) / "mw3-install.txt", e) || fs::is_regular_file(fs::path(d) / rekit::kFilesManifest, e);
  };
  // Nothing to move, unless a stopped move's mark in L/install is left to clear (the kit finishes it).
  bool in_l = !cfg_install.empty() && fs::equivalent(cfg_install, to, ec);
  if (fs::exists(from, ec) || fs::exists(to / rekit::kMovePartMark, ec)) {
    // Moved only while mw3.cfg names it (or nothing): a copy the player chose since stays theirs.
    const rekit::InstallMove m = move(from, to, owned, cfg_install);
    out.log.push_back(note_left(m, from, to));
    if (m.moved && save_install(write_dir, fs::path(to).make_preferred().string())) {
      out.install = fs::path(to).make_preferred().string();
      out.log.push_back("install " + out.install + " saved to mw3.cfg");
    }
    in_l = in_l || m.moved;
  }
  // The game's files in an earlier game folder X of ours (install= names X/install: an older update installed the
  // program in place in its old default, the next one moved the program here; docs/upgrade-audit.md, gap 6): its
  // install/ and video/ follow into L by the same move, only into a missing or empty folder (L/install holding files of
  // its own keeps both, logged); its music/ never moves; X goes only once nothing else is left.
  fs::path ci = cfg_install.empty() ? fs::path() : fs::path(cfg_install).lexically_normal();
  if (!ci.empty() && ci.filename().empty()) ci = ci.parent_path();
  if (!in_l && !ci.empty() && ci.filename() == "install" && left_game_folder(ci.parent_path(), l.folder, "mw3")) {
    const fs::path x = ci.parent_path();
    out.log.push_back("the game files are in an earlier game folder of ours: " + x.string());
    const rekit::InstallMove m = move(ci, to, owned, cfg_install);
    out.log.push_back("from " + x.string() + ": " + note_left(m, ci, to));
    if (m.moved) {
      if (save_install(write_dir, fs::path(to).make_preferred().string())) {
        out.install = fs::path(to).make_preferred().string();
        out.log.push_back("install " + out.install + " saved to mw3.cfg");
      }
      const fs::path xv = x / "video", lv = fs::path(l.folder) / "video";
      if (fs::exists(xv, ec) && !fs::is_empty(xv, ec)) {
        const rekit::InstallMove mv = move(xv, lv, [](const std::string&) { return true; }, "");
        out.log.push_back("video from " + x.string() + ": " + note_left(mv, xv, lv));
      }
      if (left.empty()) tidy_left_folder(x, &out.log);  // else once the leftovers are cleared
      in_l = true;
    }
  }
  // The game's files in L: its converted movies are looked for there now (media_dir), so the user folder's follow
  // them, by the same move (a rename, or copied, checked and then removed), only into a missing or empty folder; else
  // both stay and are read where they are (docs/upgrade-audit.md, gap 1: every movie made again, the old ones left
  // behind). The user folder's music/ never moves: it is where players put their own rips (read before L's).
  if (in_l) {
    const fs::path mf = fs::path(write_dir) / "video", mt = fs::path(l.folder) / "video";
    if (fs::exists(mf, ec) || fs::exists(mt / rekit::kMovePartMark, ec)) {
      const rekit::InstallMove mm = move(mf, mt, [](const std::string&) { return true; }, "");
      out.log.push_back("video: " + note_left(mm, mf, mt));
    }
  }
  // Leftovers of this start's moves and earlier ones' retried; an earlier game folder they leave empty goes with them.
  // Only this game's places: the user folder's install/ or video/, or one inside an earlier game folder of ours, into
  // L's of the same name.
  const auto same = [](const fs::path& a, const fs::path& b) { return a.lexically_normal() == b.lexically_normal(); };
  const auto trusted = [&](const fs::path& lf, const fs::path& lt) {
    const fs::path name = lf.lexically_normal().filename();
    if ((name != "install" && name != "video") || !same(lt, fs::path(l.folder) / name)) return false;
    return same(lf, fs::path(write_dir) / name) || left_game_folder(lf.lexically_normal().parent_path(), l.folder, "mw3");
  };
  for (const fs::path& gone : retry_left(write_dir, left, trusted, &out.log))
    if (left_game_folder(gone.parent_path(), l.folder, "mw3")) tidy_left_folder(gone.parent_path(), &out.log);
  std::ifstream rec(fs::path(write_dir) / kLeftBehind);
  for (std::string line; std::getline(rec, line);) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (const size_t tab = line.find('\t'); tab != std::string::npos && tab > 0) out.waiting.push_back(line.substr(0, tab));
  }
  return out;
}

std::string mw3_settle_note(const std::string& write_dir, const std::vector<std::string>& waiting) {
  if (write_dir.empty()) return {};
  const fs::path said = fs::path(write_dir) / "install-left-said.txt";
  std::vector<std::string> before;
  {
    std::ifstream in(said);
    for (std::string line; std::getline(in, line);) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (!line.empty()) before.push_back(line);
    }
  }
  std::string words, text, was;
  for (const std::string& b : before) was += b + "\n";
  for (const std::string& w : waiting) {
    text += w + "\n";
    if (std::find(before.begin(), before.end(), w) != before.end()) continue;
    words += (words.empty() ? "" : " ") + std::string("Some of MechWarrior 3's earlier files in ") + w +
             " could not be removed yet; they will be tried again at the next start.";
  }
  std::error_code ec;
  if (text.empty()) fs::remove(said, ec);
  else if (text != was) std::ofstream(said, std::ios::binary) << text;
  return words;
}

std::string disc_music_dir(const std::string& media, const std::string& write_dir) {
  if (!write_dir.empty() && music_in({(fs::path(write_dir) / "music").string()})) return {};
  return (fs::path(media.empty() ? write_dir : media) / "music").string();
}

}  // namespace sdlfe
