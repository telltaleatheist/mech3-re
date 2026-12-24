#include "mech3/game_setup.h"
#include "mech3/compact.h"
#include "rekit/files.h"
#include "rekit/manifest.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <system_error>

#include "gamez/zutil/zutl_zar.h"
#include "mech3/data_version.h"
#include "mech3/disc_install.h"
#include "mech3/patch_import.h"
#include "mech3/source_install.h"
#include "mech3/disc_music.h"
#include "platform/cue_audio.h"
#include "gamez/zutil/zutl_path.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace mech3::setup {
namespace fs = std::filesystem;
namespace {

std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
  return s;
}

std::string mb(uint64_t bytes) { return std::to_string((bytes + (1u << 19)) >> 20) + " MB"; }
bool read_file(const std::string& path, std::vector<uint8_t>* out) {
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  out->clear();
  uint8_t buf[1 << 16];
  for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) out->insert(out->end(), buf, buf + n);
  const bool ok = !std::ferror(f);
  std::fclose(f);
  return ok;
}

bool slurp(const fs::path& p, std::vector<uint8_t>* out) {
  std::FILE* f = std::fopen(p.string().c_str(), "rb");
  if (!f) return false;
  out->clear();
  uint8_t buf[1 << 16];
  size_t got;
  while ((got = std::fread(buf, 1, sizeof buf, f)) > 0) out->insert(out->end(), buf, buf + got);
  std::fclose(f);
  return true;
}

// The 28 data files (data_version.h) in `overlay` (may be empty) before `dir`,
// each by size and CRC: "1.2", "1.0", "1.0 with 1.2 files" or "unknown".
std::string version_of(const std::string& dir, const std::string& overlay) {
  int n = 0, of_10 = 0, of_12 = 0, in_10 = 0, other = 0;
  const DataFile* files = data_files(&n);
  std::vector<uint8_t> d;
  for (int i = 0; i < n; ++i) {
    const DataFile& f = files[i];
    if (f.size_10) ++in_10;
    std::error_code ec;
    const fs::path in_overlay = fs::path(overlay) / f.path;
    const bool got = (!overlay.empty() && fs::exists(in_overlay, ec) && slurp(in_overlay, &d)) || slurp(fs::path(dir) / f.path, &d);
    if (!got) continue;
    const uint32_t crc = zutl_zar::crc32(0, d.data(), d.size());
    if (d.size() == f.size_12 && crc == f.crc_12) ++of_12;
    else if (f.size_10 && d.size() == f.size_10 && crc == f.crc_10) ++of_10;
    else ++other;
  }
  if (other) return "unknown";
  if (of_12 == n) return "1.2";
  if (of_10 == in_10 && of_12 == 0) return "1.0";
  if (of_10 + of_12 >= in_10) return "1.0 with 1.2 files";
  return "unknown";
}

std::string version_words(const std::string& v, bool pirates_moon = false) {
  if (pirates_moon) return v.empty() ? "MechWarrior 3: Pirate's Moon" : "MechWarrior 3: Pirate's Moon " + v;
  if (v == "1.2" || v == "1.0") return "MechWarrior 3 " + v;
  if (v == "1.0 with 1.2 files") return "MechWarrior 3 (partly patched to 1.2)";
  return "MechWarrior 3 (a version we don't know, perhaps modded)";
}

ProgressFn forward_only(const ProgressFn& p) { return p ? p : [](const Progress&) { return true; }; }

}  // namespace

Result install_from_disc(const std::string& source, const std::string& out_dir, const std::string& patch,
                         const std::string& music_dir, const ProgressFn& progress, const std::string& movies_from,
                         bool pirates_moon) {
  const ProgressFn p = forward_only(progress);
  const DiscInstall d = mech3::install_from_disc(
      source, out_dir, patch, music_dir,
      [&](const std::string& stage, double f, const std::string& msg) { return p(Progress{stage, f, msg}); }, movies_from,
      pirates_moon);
  Result r;
  r.pirates_moon = pirates_moon;
  r.ok = d.ok, r.cancelled = d.failure == DiscInstall::kCancelled;
  r.install_dir = out_dir, r.version = d.version;
  if (d.ok && d.version == "unknown" && !pirates_moon) r.version = version_of(out_dir, "");  // not the 1.0 disc's: by size and CRC
  r.files = d.files, r.movies = d.movies, r.music_tracks = d.music, r.bytes = d.bytes;
  for (const std::string& l : d.log) r.detail += l + "\n";
  if (d.ok) {
    // Ours: the record of the files the in-game menu's CHECK MY FILES reads (rekit/manifest.h), written once as the
    // kit's own installs write it (its setup_ops.cpp install(): the whole folder, nothing left out). --install-from is
    // this function's one caller and the one install that does not go through the kit. Not cancellable: the install
    // stands; without a record the menu uses own_check.
    std::string why;
    p(Progress{"Recording the files", 1.0, ""});
    if (!rekit::write_manifest(out_dir, {}, [&](int, int, const std::string& path) {
          p(Progress{"Recording the files", 1.0, path});
          return true;
        }, &why))
      r.warnings.push_back("The record of the files (for CHECK MY FILES) could not be written: " + why + ".");
    r.summary = version_words(r.version, pirates_moon) + " is installed in " + fs::path(out_dir).make_preferred().string() + " (" +
                std::to_string(d.files) + " files" + (pirates_moon ? "" : " and " + std::to_string(d.movies) + " movies") +
                ", " + mb(d.bytes) + ").";
    if (d.music)
      r.summary += d.music == 1 ? " The disc's music track was added too."
                                : " The disc's " + std::to_string(d.music) + " music tracks were added too.";
    if (r.version == "1.0" && !pirates_moon) r.warnings.push_back("This is version 1.0. Applying the official 1.2 patch is recommended.");
    if (r.version == "unknown")
      r.warnings.push_back(mod_note());
    for (const std::string& w : d.warnings)
      if (w.rfind("music: ", 0) == 0) r.warnings.push_back("The music could not be copied: " + w.substr(7) + ".");
    if (!d.music_left.empty()) r.warnings.push_back(d.music_left);
    return r;
  }
  r.detail += d.error + "\n";
  switch (d.failure) {
    case DiscInstall::kCancelled: r.summary = "The installation was cancelled. Nothing was changed."; break;
    case DiscInstall::kUnreadable:
      r.summary = "That could not be read as a disc, a disc image (.iso) or a cue sheet (.cue). Check that the disc "
                  "is in the drive, or that the image file is complete.";
      break;
    case DiscInstall::kNotMw3:
      r.summary = pirates_moon ? "That does not look like the Pirate's Moon disc: it has no Pirate's Moon installer data on it."
                               : "That does not look like the MechWarrior 3 disc: it has no MechWarrior 3 installer data on it.";
      break;
    case DiscInstall::kDamaged:
      r.summary = "Part of the disc could not be read correctly, so nothing was installed. Clean the disc and try "
                  "again, or make a new image of it.";
      break;
    case DiscInstall::kFolderInUse:
      r.summary = "The folder " + out_dir + " already has other files in it. Choose an empty folder.";
      break;
    case DiscInstall::kCannotWrite:
      r.summary = "The game could not be written to " + out_dir + ". Is the disk full, or the folder read-only?";
      break;
    case DiscInstall::kPatch:
      r.summary = "The game was not installed, because the 1.2 patch given with it is not the official patch or is "
                  "damaged. Try again without the patch, or with another copy of it.";
      break;
    case DiscInstall::kNone: r.summary = "The installation failed."; break;
  }
  return r;
}

namespace {

// The files of a staged folder into `to`, over the ones there; how many.
int move_files_in(const std::string& from, const fs::path& to) {
  int n = 0;
  if (from.empty()) return n;
  std::error_code ec;
  fs::create_directories(to, ec);
  for (const auto& e : fs::directory_iterator(from, ec)) {
    const fs::path dst = to / e.path().filename();
    std::error_code mv;
    fs::remove(dst, mv);
    fs::rename(e.path(), dst, mv);
    if (mv) fs::copy_file(e.path(), dst, fs::copy_options::overwrite_existing, mv);  // another volume
    n += !mv;
  }
  return n;
}

// A disc's music put in the music folder: what the player is told of the rest (`left`: the tracks left out, and why).
void say_music(const MusicPut& m, const std::string& left, std::vector<std::string>* warnings) {
  if (m.failed) warnings->push_back("Some of the music could not be copied.");
  if (!left.empty()) warnings->push_back(left);
  if (const std::string kept = kept_words(m.kept); !kept.empty()) warnings->push_back(kept);
}

}  // namespace

Result install_from_source(const source::Found& found, const std::string& out_dir, const std::string& patch,
                           const std::string& music_dir, const std::string& write_dir, const ProgressFn& progress) {
  using source::Found;
  using source::Staged;
  const ProgressFn p = forward_only(progress);
  Result r;
  r.detail = found.detail;
  const bool pm = found.game == Found::kPiratesMoon;
  if (found.game != Found::kMw3 && !pm) {
    r.summary = found.summary.empty() ? source::game_words(found) : found.summary;
    return r;
  }
  const std::string patch_for = pm ? std::string() : patch;
  const fs::path out(out_dir), staging = fs::path(write_dir) / "setup-staging";
  std::error_code ec;
  // An installed copy on disk is copied in like one in an archive (2026-11-21: once found, the original
  // may be deleted); only this folder's own copy is used where it is.
  const bool copy_folder = found.on_disk && found.kind == Found::kInstall;
  if (copy_folder && fs::equivalent(found.path, out, ec)) return check_install(found.path, write_dir, pm);
  if (found.on_disk && !copy_folder) return install_from_disc(found.path, out_dir, patch_for, music_dir, progress, "", pm);

  // Put together inside an install folder that is there (an all-users Setup's install\, the only part of {app} every
  // user may write: its rights kept), else beside it (rekit/files.h, A folder filled in place). A stopped run's stage
  // is cleared first, a stopped put in place finished.
  const std::string tmp = rekit::stage_folder(out_dir);
  if (fs::exists(out, ec) && !fs::exists(out / "mw3-install.txt", ec) && !fs::is_empty(out, ec)) {
    r.summary = "The folder " + out_dir + " already has other files in it. Choose an empty folder.";
    return r;
  }
  fs::remove_all(tmp, ec);
  fs::remove_all(staging, ec);
  // The read: most of the time for a disc image, all of it for a copy.
  const double share = found.kind == Found::kInstall ? 0.95 : 0.6;
  Staged s;
  if (copy_folder) {
    const rekit::CopyResult c = rekit::copy_folder(found.path, tmp, [&](uint64_t done, uint64_t total, const std::string& file) {
      return p(Progress{"Copying " + fs::path(found.path).filename().string(), total ? share * done / total : 0, file});
    });
    s.ok = c.ok, s.files = c.files, s.bytes = c.bytes, s.error = c.error;
    if (!c.ok) s.failure = c.cancelled ? Staged::kCancelled : c.no_space ? Staged::kNoSpace : Staged::kCannotWrite;
    s.space_needed = c.needed, s.space_free = c.free, s.space_where = out.parent_path().string();
    s.log.push_back("copied " + std::to_string(c.files) + " files from " + found.path);
  } else {
    s = source::stage_source(found, staging.string(), found.kind == Found::kInstall ? tmp : std::string(),
                             [&](double f, const std::string& entry) {
                               return p(Progress{"Reading " + fs::path(found.path).filename().string(), f * share, entry});
                             });
  }
  for (const std::string& l : s.log) r.detail += l + "\n";
  if (!s.ok) {
    r.detail += s.error + "\n";
    r.cancelled = s.failure == Staged::kCancelled;
    switch (s.failure) {
      case Staged::kCancelled: r.summary = "The installation was cancelled. Nothing was changed."; break;
      case Staged::kNoSpace: {
        const uint64_t more = s.space_needed > s.space_free ? s.space_needed - s.space_free : 0;
        r.summary = "There is not enough free space for the game: about " + mb(std::min<uint64_t>(more, uint64_t{1} << 50)) +
                    " more is needed on the disk that holds " + s.space_where + ". Free some space and try again.";
        break;
      }
      case Staged::kCannotWrite:
        r.summary = "The game could not be written: " + s.error + ". Is the disk full, or the folder read-only?";
        break;
      case Staged::kDamaged:
        r.summary = "Part of " + found.path + " could not be read, so nothing was installed. The file may be damaged or incomplete.";
        break;
      case Staged::kUnsafePath:
        r.summary = "Nothing was installed: a file in " + fs::path(found.path).filename().string() +
                    " is named to go outside the game's folder, so it is not trusted.";
        break;
      default: r.summary = "Nothing was installed: " + s.error + "."; break;
    }
    return r;
  }

  if (found.kind == Found::kInstall) {
    // The copy's files are in place: checked, marked complete, renamed in.
    auto abandon = [&](const std::string& summary) {
      fs::remove_all(tmp, ec);
      r.summary = summary;
      return r;
    };
    if (!fs::exists(fs::path(tmp) / "zbd" / "reader.zbd", ec))
      return abandon("Nothing was installed: the copy's zbd\\reader.zbd was not found again.");
    // A compact original (docs/compact.md): every file checked against its manifest, its music moved to the music
    // folder as a disc's is; its movies stay in video\ for the first start's import.
    compact::Manifest cm;
    const bool is_compact = fs::exists(fs::path(tmp) / compact::kManifest, ec);
    MusicPut compact_music;
    if (is_compact) {
      if (!p(Progress{"Checking the files", 0.95, ""})) {
        r.cancelled = true;
        return abandon("The installation was cancelled. Nothing was changed.");
      }
      std::string why;
      if (!compact::verify(tmp, pm ? "pm" : "mw3", &cm, &why)) return abandon("Nothing was installed: " + why);
      const fs::path music = fs::path(tmp) / "music";
      if (fs::is_directory(music, ec)) {
        if (!music_dir.empty()) compact_music = put_music(music.string(), music_dir);
        fs::remove_all(music, ec);
      }
    }
    const std::string note = "Installed by mw3 from " + found.path + " (docs/setup-sources.md).\nfiles=" +
                             std::to_string(s.files) + "\n" + (is_compact ? "compact=" + cm.name + "\n" : std::string());
    std::FILE* m = std::fopen((fs::path(tmp) / "mw3-install.txt").string().c_str(), "wb");
    const bool marked = m && std::fwrite(note.data(), 1, note.size(), m) == note.size();
    const bool closed = m && std::fclose(m) == 0;
    if (!marked || !closed) return abandon("The game could not be written to " + out_dir + ".");
    if (!p(Progress{"Finishing", 0.97, ""})) {
      r.cancelled = true;
      return abandon("The installation was cancelled. Nothing was changed.");
    }
    if (!swap_in_folder(tmp, out.string(), ec)) return abandon("The game could not be written to " + out_dir + ": " + ec.message() + ".");
    r = check_install(out_dir, write_dir, pm);
    r.detail = found.detail;
    for (const std::string& l : s.log) r.detail += l + "\n";
    r.files = s.files, r.bytes = s.bytes;
    if (r.ok) r.summary = version_words(r.version, pm) + " is installed in " + fs::path(out_dir).make_preferred().string() + " (" + std::to_string(s.files) +
                          " files, " + mb(s.bytes) + "), copied from " + fs::path(found.path).filename().string() + ".";
    if (r.ok && is_compact) {
      r.music_tracks = compact_music.put;
      say_music(compact_music, "", &r.warnings);
      r.summary = version_words(r.version, pm) + " is installed in " + fs::path(out_dir).make_preferred().string() + " from " + compact::words(cm) + ", every file checked." +
                  (compact_music.put ? " Its music was added too." : "") + " The movies are converted at the first start.";
    }
    p(Progress{"Done", 1, ""});
    return r;
  }

  // A disc: installed from the staged cabinet, then its movies and music moved in.
  r = install_from_disc((staging / "disc").string(), out_dir, patch_for, "",
                        [&](const Progress& q) { return p(Progress{q.stage, share + q.fraction * (0.97 - share), q.message}); },
                        s.video_dir, pm);
  r.detail = found.detail + r.detail;
  for (const std::string& l : s.log) r.detail += l + "\n";
  if (r.ok) {
    if (!music_dir.empty()) {
      const MusicPut m = put_music(s.music_dir, music_dir);
      r.music_tracks = m.put;
      say_music(m, s.music_left, &r.warnings);
    }
    r.summary = version_words(r.version, pm) + " is installed in " + fs::path(out_dir).make_preferred().string() + " (" + std::to_string(r.files) + " files" +
                (pm ? "" : " and " + std::to_string(r.movies) + " movies") + "), from " + fs::path(found.path).filename().string() + ".";
    if (r.music_tracks)
      r.summary += r.music_tracks == 1 ? " The disc's music track was added too."
                                       : " The disc's " + std::to_string(r.music_tracks) + " music tracks were added too.";
  }
  fs::remove_all(staging, ec);
  p(Progress{"Done", 1, ""});
  return r;
}

Result apply_patch(const std::string& source, const std::string& write_dir, const ProgressFn& progress) {
  const ProgressFn p = forward_only(progress);
  Result r;
  if (!p(Progress{"Reading the patch", 0, source})) {
    r.cancelled = true;
    r.summary = "Cancelled. Nothing was changed.";
    return r;
  }
  if (write_dir.empty()) {
    r.summary = "There is no settings folder to put the patch in.";
    return r;
  }
  const PatchImport i = import_patch_12(source, write_dir + "/patch12");
  for (const std::string& l : i.log) r.detail += l + "\n";
  r.files = i.found;
  if (i.ok) {
    p(Progress{"Done", 1, ""});
    r.ok = true, r.version = "1.2";
    r.summary = "The 1.2 patch is applied: " + std::to_string(i.found) +
                " of the game's files are now 1.2's. Your MechWarrior 3 folder itself was not changed.";
    return r;
  }
  r.detail += i.error + "\n";
  r.summary = i.found == 0
                  ? "That is not the official MechWarrior 3 1.2 patch (none of its files were found). Choose the "
                    "patch's .zip, or the folder you unpacked it into."
                  : "That patch is incomplete or damaged: " + std::to_string(i.found) +
                        " of its 28 files were found. Nothing was changed. Try another copy of the patch.";
  return r;
}

Result add_movies(const std::string& source, const std::string& video_dir, const ProgressFn& progress) {
  const ProgressFn p = forward_only(progress);
  Result r;
  Disc disc;
  std::string err;
  if (!disc.open(source, &err)) {
    r.detail = err;
    r.summary = "That could not be read as the MechWarrior 3 disc: a disc in a drive, a disc image (.cue or .iso) or "
                "the disc's folder.";
    return r;
  }
  std::vector<const Disc::File*> movies;
  uint64_t total = 0;
  for (const Disc::File& f : disc.files()) {
    std::string l = f.path;
    for (char& c : l) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (l.rfind("video/", 0) == 0 && l.find('/', 6) == std::string::npos && l.size() > 10 &&
        l.compare(l.size() - 4, 4, ".avi") == 0)
      movies.push_back(&f), total += f.size;
  }
  if (movies.empty()) {
    r.summary = "That has no VIDEO folder with the movies, so it is not the MechWarrior 3 disc.";
    return r;
  }
  const fs::path tmp = rekit::stage_folder(video_dir);  // inside video\ when it is there (a Setup's: its rights)
  std::error_code ec;
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp, ec);
  std::vector<uint8_t> buf(1 << 20);
  uint64_t done = 0;
  for (const Disc::File* f : movies) {
    const std::string name = fs::path(f->path).filename().string();
    std::FILE* out = std::fopen((tmp / name).string().c_str(), "wb");
    bool ok = out != nullptr;
    for (uint64_t at = 0; ok && at < f->size;) {
      const size_t n = static_cast<size_t>(std::min<uint64_t>(buf.size(), f->size - at));
      ok = disc.read(*f, at, n, buf.data()) && std::fwrite(buf.data(), 1, n, out) == n;
      at += n, done += n;
      if (ok && !p(Progress{"Copying the movies", total ? static_cast<double>(done) / static_cast<double>(total) : 0, name}))
        r.cancelled = true, ok = false;
    }
    if (out && std::fclose(out) != 0) ok = false;
    if (!ok) {
      fs::remove_all(tmp, ec);
      r.summary = r.cancelled ? "Cancelled. The movies were not changed."
                              : "The movie " + name + " could not be copied: the disc may be damaged, or the disk full.";
      return r;
    }
  }
  fs::create_directories(video_dir, ec);
  for (const auto& e : fs::directory_iterator(tmp, ec)) {
    const fs::path to = fs::path(video_dir) / e.path().filename();
    fs::remove(to, ec);
    fs::rename(e.path(), to, ec);
  }
  fs::remove_all(tmp, ec);
  p(Progress{"Done", 1, ""});
  r.ok = true, r.movies = static_cast<int>(movies.size()), r.bytes = total;
  r.summary = std::to_string(r.movies) + (r.movies == 1 ? " movie was" : " movies were") + " added.";
  return r;
}

namespace {

// ADD FROM MY DISC's pick (2026-11-24): a disc, an image or a folder of one as it is; a disc somewhere under a folder
// by its own path; an archive's disc unpacked into `staging` (the caller removes it). False with r.summary when there
// is none of this game's.
struct DiscPick {
  std::string source;      // what add_movies, add_pm_sounds and add_music read; "" a staged one's
  source::Staged staged;   // an archive's
};
bool disc_pick(const std::string& path, bool pm, const fs::path& staging, DiscPick* out, Result* r, const ProgressFn& p) {
  using source::Found;
  std::error_code ec;
  std::string ext = fs::path(path).extension().string();
  for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  out->source = path;
  const bool dir = fs::is_directory(path, ec);
  if (dir ? !zutl::any_case(path, "DATA1.HDR").empty() || !zutl::any_case(path, "video").empty()
          : ext == ".cue" || ext == ".iso" || ext == ".img" || !fs::is_regular_file(path, ec))
    return true;
  const Found f = source::map_source(path, [&](double at, const std::string& entry) {
    return p(Progress{"Looking in " + fs::path(path).filename().string(), at * 0.2, entry});
  });
  const std::string name = fs::path(path).filename().string();
  if (f.cancelled) return r->cancelled = true, r->summary = "Cancelled. Nothing was changed.", false;
  if (f.kind != Found::kDisc || f.game != (pm ? Found::kPiratesMoon : Found::kMw3)) {
    if (dir && f.kind != Found::kDisc) return true;  // as before: said by what reads it
    r->detail = f.detail;
    r->summary = f.kind == Found::kDisc ? name + (f.game == Found::kMw3 ? " holds MechWarrior 3's disc" : f.game == Found::kPiratesMoon ? " holds Pirate's Moon's disc" : " holds another disc") +
                                              (pm ? ", not Pirate's Moon's." : ", not MechWarrior 3's.")
                 : f.kind == Found::kInstall ? name + " is an installed copy, which has no disc's music or movies in it."
                                             : name + " has no disc of the game in it.";
    return false;
  }
  if (f.on_disk) return out->source = f.path, true;
  out->source.clear();
  fs::remove_all(staging, ec);
  out->staged = source::stage_source(f, staging.string(), "", [&](double at, const std::string& entry) {
    return p(Progress{"Reading " + name, 0.2 + at * 0.6, entry});
  });
  if (out->staged.ok) return true;
  r->detail = f.detail + out->staged.error + "\n";
  r->cancelled = out->staged.failure == source::Staged::kCancelled;
  r->summary = r->cancelled ? "Cancelled. Nothing was changed."
               : out->staged.failure == source::Staged::kNoSpace ? "There is not enough free space to unpack " + name + "."
                                                                 : name + " could not be read: it may be damaged or incomplete.";
  return false;
}

const char kNoDiscMusic[] = "There is no music in that: only a disc image that kept the CD audio (a .cue with its .bin files) has it.";

std::string tracks_words(int n) { return std::to_string(n) + (n == 1 ? " music track was" : " music tracks were") + " added."; }

// Why a disc gave none.
std::string no_music(const MusicPut& m, const std::string& left) {
  std::vector<std::string> why;
  say_music(m, left, &why);
  if (why.empty()) return kNoDiscMusic;
  std::string s = "No music was added.";
  for (const std::string& w : why) s += " " + w;
  return s;
}

}  // namespace

Result add_from_disc(const std::string& pick, const std::string& video_dir, const std::string& music_dir,
                     const ProgressFn& progress) {
  const ProgressFn p = forward_only(progress);
  if (video_dir.empty() && music_dir.empty()) return {};
  // Inside the folder it fills when that is there: its parent may be an all-users Setup's {app}, which no user writes.
  const fs::path staging = rekit::stage_folder(video_dir.empty() ? music_dir : video_dir);
  std::error_code ec;
  DiscPick d;
  Result a;
  if (!disc_pick(pick, false, staging, &d, &a, p)) return a;
  if (d.source.empty()) {  // an archive's, unpacked
    if (!video_dir.empty()) a.movies = move_files_in(d.staged.video_dir, video_dir);
    const MusicPut m = put_music(d.staged.music_dir, music_dir);
    a.music_tracks = m.put;
    const std::string none = no_music(m, d.staged.music_left);
    fs::remove_all(staging, ec);
    a.ok = a.movies > 0 || a.music_tracks > 0;
    if (a.movies) a.summary = std::to_string(a.movies) + (a.movies == 1 ? " movie was added." : " movies were added.");
    if (a.music_tracks) a.summary += (a.summary.empty() ? "" : " ") + tracks_words(a.music_tracks), say_music(m, d.staged.music_left, &a.warnings);
    else if (!music_dir.empty()) a.ok ? a.warnings.push_back(none) : void(a.summary = none);
    if (a.summary.empty()) a.summary = "That has no movies in it.";
    p(Progress{"Done", 1, ""});
    return a;
  }
  const std::string source = d.source;
  std::string ext = fs::path(source).extension().string();
  for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  const bool both = !video_dir.empty() && !music_dir.empty();
  Result r;
  if (!video_dir.empty()) {
    r = add_movies(source, video_dir, [&](const Progress& g) {
      return p(Progress{g.stage, both ? g.fraction * 0.6 : g.fraction, g.message});
    });
    if (!r.ok || music_dir.empty()) return r;
  }
  if (music_dir.empty()) return r;
  if (ext != ".cue") {  // a drive, a folder or an .iso: no CD audio to read
    const std::string why = kNoDiscMusic;
    if (r.ok) r.warnings.push_back(why);
    else r.summary = why;
    return r;
  }
  const Result m = add_music(source, music_dir, [&](const Progress& g) {
    return p(Progress{g.stage, both ? 0.6 + g.fraction * 0.4 : g.fraction, g.message});
  });
  if (video_dir.empty()) return m;
  r.music_tracks = m.music_tracks, r.cancelled = m.cancelled;
  if (m.ok) r.summary += " " + m.summary;
  else r.warnings.push_back(m.summary);
  r.warnings.insert(r.warnings.end(), m.warnings.begin(), m.warnings.end());
  if (!m.detail.empty()) r.detail += m.detail;
  return r;
}

Result add_music(const std::string& cue, const std::string& music_dir, const ProgressFn& progress) {
  const ProgressFn p = forward_only(progress);
  Result r;
  std::vector<platform::CueTrack> tracks;
  std::string err;
  if (!platform::read_cue(cue, &tracks, &err)) {
    r.detail = err;
    r.summary = "That file could not be read as a cue sheet (.cue).";
    return r;
  }
  const auto audio = std::count_if(tracks.begin(), tracks.end(), [](const platform::CueTrack& t) { return t.audio; });
  if (audio == 0) {
    r.summary = "That disc image has no CD audio tracks, so there is no music in it to add. (Only an image that kept "
                "the audio, such as a .cue with its .bin files, has the music.)";
    return r;
  }
  const std::string tmp = rekit::stage_folder(music_dir);  // inside music\ when it is there (a Setup's: its rights)
  std::error_code ec;
  fs::remove_all(tmp, ec);
  std::string left;
  const int32_t n = platform::write_cue_audio(cue, tmp, nullptr, &err, [&](uint64_t got, uint64_t all) {
    if (!p(Progress{"Writing the music", all ? static_cast<double>(got) / static_cast<double>(all) : 0, ""}))
      r.cancelled = true;
    return !r.cancelled;
  }, music_plays(), &left);
  if (r.cancelled || n <= 0) {
    fs::remove_all(tmp, ec);
    r.detail = err;
    r.summary = r.cancelled ? "Cancelled. The music was not changed."
                : !left.empty() ? no_music({}, left)
                            : "The music could not be copied from that disc image. Check that its .bin files are "
                              "beside the .cue.";
    return r;
  }
  const MusicPut m = put_music(tmp, music_dir);
  fs::remove_all(tmp, ec);
  p(Progress{"Done", 1, ""});
  if (m.put == 0) return r.detail = err, r.summary = no_music(m, left), r;
  r.ok = true, r.music_tracks = m.put;
  r.summary = tracks_words(m.put);
  say_music(m, left, &r.warnings);
  if (!err.empty()) r.warnings.push_back("Some of the tracks could not be copied."), r.detail = err;
  return r;
}

Result add_pm_from_disc(const std::string& pick, const std::string& music_dir, const std::string& write_dir,
                        const ProgressFn& progress) {
  const ProgressFn p = forward_only(progress);
  if (music_dir.empty() && write_dir.empty()) return {};
  const fs::path staging = music_dir.empty() ? fs::path(write_dir) / "setup-staging" : fs::path(rekit::stage_folder(music_dir));
  std::error_code ec;
  DiscPick d;
  Result a;
  a.pirates_moon = true;
  if (!disc_pick(pick, true, staging, &d, &a, p)) return a;
  if (d.source.empty()) {  // an archive's, unpacked: its cabinet's sounds, its cue's music
    bool sounds = false;
    if (!write_dir.empty()) {
      a = add_pm_sounds(d.staged.disc_dir, write_dir, [&](const Progress& g) {
        return p(Progress{g.stage, 0.8 + g.fraction * 0.15, g.message});
      });
      sounds = a.ok;
    }
    if (!music_dir.empty() && !a.cancelled) {
      const MusicPut m = put_music(d.staged.music_dir, music_dir);
      a.music_tracks = m.put;
      if (a.music_tracks) a.summary += (a.summary.empty() ? "" : " ") + tracks_words(a.music_tracks), a.ok = true, say_music(m, d.staged.music_left, &a.warnings);
      else if (sounds) a.warnings.push_back(no_music(m, d.staged.music_left));
      else a.summary += (a.summary.empty() ? "" : " ") + no_music(m, d.staged.music_left);
    }
    fs::remove_all(staging, ec);
    p(Progress{"Done", 1, ""});
    return a;
  }
  const std::string source = d.source;
  std::string ext = fs::path(source).extension().string();
  for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  const bool both = !music_dir.empty() && !write_dir.empty();
  Result r;
  r.pirates_moon = true;
  if (!write_dir.empty()) {
    r = add_pm_sounds(source, write_dir, [&](const Progress& g) {
      return p(Progress{g.stage, both ? g.fraction * 0.5 : g.fraction, g.message});
    });
    if (!r.ok || music_dir.empty()) return r;
  }
  if (music_dir.empty()) return r;
  if (ext != ".cue") {  // a drive, a folder or an .iso: no CD audio to read
    const std::string why = kNoDiscMusic;
    if (r.ok) r.warnings.push_back(why);
    else r.summary = why;
    return r;
  }
  const Result m = add_music(source, music_dir, [&](const Progress& g) {
    return p(Progress{g.stage, both ? 0.5 + g.fraction * 0.5 : g.fraction, g.message});
  });
  if (write_dir.empty()) return m;
  r.music_tracks = m.music_tracks, r.cancelled = m.cancelled;
  if (m.ok) r.summary += " " + m.summary;
  else r.warnings.push_back(m.summary);
  r.warnings.insert(r.warnings.end(), m.warnings.begin(), m.warnings.end());
  if (!m.detail.empty()) r.detail += m.detail;
  return r;
}

Result add_pm_sounds(const std::string& source, const std::string& write_dir, const ProgressFn& progress) {
  const ProgressFn p = forward_only(progress);
  Result r;
  r.pirates_moon = true;
  if (write_dir.empty()) {
    r.summary = "There is no settings folder to put the sounds in.";
    return r;
  }
  std::error_code ec;
  const fs::path to = fs::path(write_dir) / "zbd" / "soundsH.zbd";
  if (fs::is_regular_file(to, ec) && fs::file_size(to, ec) > 0) {  // the player's own, or ours from before
    r.ok = true;
    r.summary = "Your settings folder already has Pirate's Moon's sounds (" + to.string() + "): left as it is.";
    return r;
  }
  Disc disc;
  std::string err;
  const Disc::File* hdr = nullptr;
  if (disc.open(source, &err)) hdr = disc.find("DATA1.HDR");
  const Disc::File* cab = hdr ? disc.find("DATA1.CAB") : nullptr;
  std::vector<uint8_t> hdr_bytes(hdr ? static_cast<size_t>(hdr->size) : 0);
  if (!cab || !disc.read(*hdr, 0, hdr_bytes.size(), hdr_bytes.data())) {
    r.detail = err;
    r.summary = "That could not be read as the Pirate's Moon disc: a disc in a drive, a disc image (.cue or .iso) or "
                "the disc's folder.";
    return r;
  }
  std::vector<uint8_t> sounds;
  bool found = false, expansion = false;
  uint64_t done = 0;
  const bool read = each_installshield(
      hdr_bytes, cab->size,
      [&](uint64_t at, size_t n, uint8_t* out) {
        if (!disc.read(*cab, at, n, out)) return false;
        done += n;
        return true;
      },
      [&](PatchEntry&& e) {
        std::string l = e.path;
        for (char& c : l) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (l == "zbd/c1/readersa1.zbd") expansion = true;
        if (l == "zbd/soundsh.zbd") sounds = std::move(e.data), found = true;
        if (!p(Progress{"Reading the disc", static_cast<double>(done) / static_cast<double>(cab->size), e.path}))
          r.cancelled = true;
        return !r.cancelled;
      },
      &err);
  if (r.cancelled) {
    r.summary = "Cancelled. Nothing was changed.";
    return r;
  }
  if (!read || !expansion || !found || sounds.empty()) {
    r.detail = err;
    r.summary = !read ? "Part of the disc could not be read correctly. Clean the disc and try again, or make a new image of it."
                      : "That is not the Pirate's Moon disc: its sounds are not on it.";
    return r;
  }
  const fs::path tmp = to.string() + ".new";
  fs::create_directories(to.parent_path(), ec);
  std::FILE* f = std::fopen(tmp.string().c_str(), "wb");
  const bool wrote = f && std::fwrite(sounds.data(), 1, sounds.size(), f) == sounds.size();
  const bool closed = f && std::fclose(f) == 0;
  if (wrote && closed) fs::rename(tmp, to, ec);
  if (!wrote || !closed || ec) {
    fs::remove(tmp, ec);
    r.summary = "The sounds could not be written to " + to.parent_path().string() + ". Is the disk full?";
    return r;
  }
  p(Progress{"Done", 1, ""});
  r.ok = true, r.files = 1, r.bytes = sounds.size();
  r.summary = "Pirate's Moon's sounds were added from the disc (" + mb(sounds.size()) + ", in your settings folder).";
  return r;
}

// Pirate's Moon has one version, 1.0: its main files as the disc has them
// (branch pm's data_version.cpp kPmFiles, which mw3pm checks at its start).
struct PmFile {
  const char* path;
  uint32_t size, crc;
};
constexpr PmFile kPmFiles[] = {
    {"zbd/reader.zbd", 2626134, 0x28710a57},    {"zbd/interp.zbd", 85092, 0xb57a74c0},
    {"zbd/mechlib.zbd", 3073867, 0xfde62efe},   {"zbd/motion.zbd", 7618091, 0xf05a8c9f},
    {"zbd/c1/reader.zbd", 485505, 0x0acd7252},  {"zbd/c2/reader.zbd", 212199, 0x987e89b9},
    {"zbd/c3/reader.zbd", 226890, 0xfc6e555d},  {"zbd/c4/reader.zbd", 339727, 0x6edd9861},
    {"zbd/c1/gamez.zbd", 7050008, 0x88a2e151},  {"zbd/c2/gamez.zbd", 5659600, 0xcfa65b10},
    {"zbd/c3/gamez.zbd", 4294816, 0x2e9b5feb},  {"zbd/c4/gamez.zbd", 5936192, 0xb67263b3},
    {"Mech3Msg.dll", 143360, 0xb03b93b6},       {"force_eff.ifr", 2166, 0x136eae86},
};

// Either game before a start (docs/launcher.md, Pirate's Moon, sitting 3; measured on copies of both installs
// with a file gone): only what stops it starting refuses (no reader.zbd, no Mech3Msg.dll); what stops its
// missions loading and an empty soundsH.zbd (soundsL's 11 kHz sounds then) are notes. A file in the settings
// folder counts: it is searched before the install.
Result start_check(const std::string& dir, const std::string& write_dir, bool pirates_moon) {
  Result r;
  r.install_dir = dir, r.pirates_moon = pirates_moon;
  std::error_code ec;
  auto size_of = [&](const std::string& rel) -> int64_t {  // -1 when not there
    for (const std::string& d : {write_dir, dir}) {
      if (d.empty()) continue;
      const std::string f = zutl::any_case(d, rel);
      if (!f.empty() && fs::is_regular_file(f, ec)) return static_cast<int64_t>(fs::file_size(f, ec));
    }
    return -1;
  };
  const std::string name = pirates_moon ? version_words("", true) : "MechWarrior 3";
  if (size_of("zbd/reader.zbd") <= 0 || zutl::any_case(dir, "Mech3Msg.dll").empty()) {
    const char* what = size_of("zbd/reader.zbd") <= 0 ? "an empty or missing zbd\\reader.zbd (its menus and words)"
                                                        : "no Mech3Msg.dll (its messages)";
    r.summary = name + " cannot start: " + dir + " has " + what + ". Reinstall it from its disc, or pick another copy.";
    return r;
  }
  r.ok = true;
  r.summary = "Found " + name + " at " + fs::path(dir).make_preferred().string() + ".";  // native separators
  std::string core;
  for (const char* f : {"zbd/interp.zbd", "zbd/mechlib.zbd", "zbd/motion.zbd"})
    if (size_of(f) <= 0) core += std::string(core.empty() ? "" : ", ") + "zbd\\" + (f + 4);
  if (!core.empty())
    r.warnings.push_back("Its missions will not load: " + core + (core.find(',') == std::string::npos ? " is" : " are") +
                         " missing or empty. Reinstall " + name + " from its disc.");
  // Each world folder with its world and its reader: PM's four operations; MW3's, its training and Op 4's second.
  // The operations by number ("operations 2 and 4"), then MW3's Op 4 second part and its training.
  const auto lost = [&](const char* folder) {
    const std::string op = std::string("zbd/") + folder + "/";
    return size_of(op + "gamez.zbd") <= 0 || size_of(op + "reader.zbd") <= 0;
  };
  const auto join = [](const std::vector<std::string>& v) {  // "a", "a and b", "a, b and c"
    std::string s;
    for (size_t i = 0; i < v.size(); ++i) s += (i == 0 ? "" : i + 1 == v.size() ? " and " : ", ") + v[i];
    return s;
  };
  std::vector<std::string> nums, parts;
  for (const char* c : {"c1", "c2", "c3", "c4"})
    if (lost(c)) nums.push_back(c + 1);
  if (!nums.empty()) parts.push_back((nums.size() == 1 ? "operation " : "operations ") + join(nums));
  if (!pirates_moon && lost("c4b")) parts.push_back("operation 4's second part");
  if (!pirates_moon && lost("t1")) parts.push_back("training");
  if (!parts.empty())
    r.warnings.push_back("The missions of " + join(parts) + " are missing or empty, so " +
                         (nums.size() + parts.size() - !nums.empty() > 1 ? "they" : "it") + " cannot be played.");
  if (size_of("zbd/soundsH.zbd") <= 0)
    r.warnings.push_back("Its zbd\\soundsH.zbd is " + std::string(size_of("zbd/soundsH.zbd") < 0 ? "missing" : "empty") +
                         ", so the game plays its lower-quality sounds. " +
                         (pirates_moon ? "ADD FROM MY DISC puts the disc's copy in your settings folder (your install is not changed)."
                                       : "Reinstall MechWarrior 3 from its disc to have them back."));
  return r;
}

namespace {
// Pirate's Moon's install: the start check, then its data's version as mw3pm measures it, the settings folder's
// files first.
Result check_pm(const std::string& dir, const std::string& write_dir) {
  Result r = start_check(dir, write_dir, true);
  if (!r.ok) return r;
  int same = 0, missing = 0;
  std::vector<uint8_t> bytes;
  for (const PmFile& k : kPmFiles) {
    std::string f;
    for (const std::string& d : {write_dir, dir})
      if (f.empty() && !d.empty()) f = zutl::any_case(d, k.path);
    if (f.empty() || !read_file(f, &bytes)) ++missing;
    else if (bytes.size() == k.size && zutl_zar::crc32(0, bytes.data(), bytes.size()) == k.crc) ++same;
  }
  r.version = same == static_cast<int>(std::size(kPmFiles)) ? "1.0" : missing ? "incomplete" : "unknown";
  return r;
}
}  // namespace

std::string game_version_words(const std::string& version, bool pirates_moon) { return version_words(version, pirates_moon); }

std::vector<std::string> own_check(const std::string& dir, const std::string& write_dir) {
  std::vector<std::string> out;
  const Result r = start_check(dir, write_dir, false);
  if (!r.ok) return {r.summary};
  out = r.warnings;
  int n = 0;
  const DataFile* files = data_files(&n);
  const fs::path overlay = write_dir.empty() ? fs::path() : fs::path(write_dir) / "patch12";
  std::vector<uint8_t> d;
  std::error_code ec;
  for (int i = 0; i < n; ++i) {
    const DataFile& f = files[i];
    const fs::path in_overlay = overlay.empty() ? fs::path() : overlay / f.path;
    std::string at = !overlay.empty() && fs::exists(in_overlay, ec) ? in_overlay.string() : zutl::any_case(dir, f.path);
    std::string shown = f.path;
    std::replace(shown.begin(), shown.end(), '/', '\\');
    if (at.empty() || !slurp(at, &d)) {
      if (f.size_10) out.push_back(shown + " is missing.");  // a 1.0 install lacks the patch's own files
      continue;
    }
    const uint32_t crc = zutl_zar::crc32(0, d.data(), d.size());
    const bool known = (d.size() == f.size_12 && crc == f.crc_12) || (f.size_10 && d.size() == f.size_10 && crc == f.crc_10);
    if (!known) out.push_back(shown + " is not as MechWarrior 3 1.0 or 1.2 has it (damaged, or changed by a mod).");
  }
  return out;
}

Result check_install(const std::string& dir, const std::string& write_dir, bool pirates_moon) {
  Result r;
  r.install_dir = dir, r.pirates_moon = pirates_moon;
  std::error_code ec;
  rekit::finish_fill(dir);  // a put in place stopped part way (its stage was whole): finished
  if (rekit::filling(dir)) {
    r.summary = "The game's files in " + dir + " were being put in place and could not be finished: set the game up again.";
    return r;
  }
  if (zutl::any_case(dir, "zbd/reader.zbd").empty()) {
    r.summary = std::string("No ") + (pirates_moon ? "Pirate's Moon" : "MechWarrior 3") + " was found in " + dir + ": it has no zbd folder with the game's data.";
    return r;
  }
  if (pirates_moon) return check_pm(dir, write_dir);
  const std::string overlay = write_dir.empty() ? std::string() : write_dir + "/patch12";
  r.version = version_of(dir, fs::is_directory(overlay, ec) ? overlay : std::string());
  r.ok = true;
  r.summary = "Found " + version_words(r.version) + " at " + fs::path(dir).make_preferred().string() + ".";
  if (r.version == "1.0" || r.version == "1.0 with 1.2 files")
    r.warnings.push_back("Applying the official 1.2 patch is recommended.");
  if (zutl::any_case(dir, "video").empty())
    r.warnings.push_back("It has no video folder, so the game will play without its movies.");
  return r;
}

Result probe_source(const std::string& path) {
  Result r;
  std::error_code ec;
  // An installed copy, not a disc.
  if (fs::is_directory(path, ec) && !zutl::any_case(path, "zbd/reader.zbd").empty()) {
    r = check_install(path, "");
    if (r.ok) r.summary = "This is an installed copy of " + version_words(r.version) + ", not a disc. Use it as your install instead.";
    return r;
  }
  Disc disc;
  std::string err;
  if (!disc.open(path, &err)) {
    r.detail = err;
    r.summary = "That could not be read as a disc, a disc image (.iso) or a cue sheet (.cue).";
    return r;
  }
  const Disc::File* hdr = disc.find("DATA1.HDR");
  if (!hdr) {
    r.summary = "That does not look like the MechWarrior 3 disc: it has no MechWarrior 3 installer data on it.";
    return r;
  }
  std::vector<uint8_t> h(static_cast<size_t>(hdr->size));
  std::vector<std::pair<std::string, uint64_t>> files;
  if (!disc.read(*hdr, 0, h.size(), h.data()) || !list_installshield(h, &files, &err)) {
    r.detail = err;
    r.summary = "The disc's installer data could not be read. The disc or image may be damaged.";
    return r;
  }
  uint64_t reader = 0;
  bool expansion = false;
  for (const auto& [p, size] : files) {
    const std::string l = lower(p);
    if (l == "zbd/reader.zbd") reader = size;
    if (l.find("readersa1.zbd") != std::string::npos) expansion = true;  // Pirate's Moon's standalone missions
  }
  if (expansion) {
    r.summary = "This is the Pirate's Moon expansion disc. Pirate's Moon is not supported yet: use the MechWarrior 3 disc.";
    return r;
  }
  if (!reader) {
    r.summary = "That does not look like the MechWarrior 3 disc: its installer has no game data.";
    return r;
  }
  int n = 0;
  const DataFile* d = data_files(&n);
  r.version = reader == d[0].size_10 ? "1.0" : reader == d[0].size_12 ? "1.2" : "unknown";  // d[0]: zbd/reader.zbd
  for (const Disc::File& f : disc.files()) {
    const std::string l = lower(f.path);
    if (l.rfind("video/", 0) == 0 && l.find('/', 6) == std::string::npos) ++r.movies, r.bytes += f.size;
  }
  for (const auto& f : files) r.bytes += f.second;
  r.files = static_cast<int>(files.size());
  if (!disc.cue.empty()) {
    std::vector<platform::CueTrack> tracks;
    if (platform::read_cue(disc.cue, &tracks, &err))
      for (const platform::CueTrack& t : tracks) r.music_tracks += t.audio;
  }
  r.ok = true;
  const std::string kind = !disc.cue.empty() ? "disc image (.cue)" : disc.kind() == "folder" ? "disc" : "disc image";
  r.summary = version_words(r.version) + " " + kind;
  if (r.music_tracks)
    r.summary += ", with " + std::to_string(r.music_tracks) + (r.music_tracks == 1 ? " music track" : " music tracks");
  r.summary += ": about " + mb(r.bytes) + " to install.";
  if (disc.cue.empty() && kind != "disc")
    r.warnings.push_back("An .iso image has no CD audio, so the game's music is not in it.");
  return r;
}

std::vector<DiscSource> find_discs() {
  std::vector<DiscSource> out;
  auto has_disc = [](const fs::path& root) {
    std::error_code ec;
    return fs::exists(root / "DATA1.HDR", ec) || fs::exists(root / "data1.hdr", ec);
  };
  if (const char* at = std::getenv("MW3_DISC_DRIVES")) {  // checks: stand-in drives
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(fs::path(at), ec))
      if (e.is_directory(ec) && has_disc(e.path())) out.push_back({e.path().string(), e.path().filename().string()});
    return out;
  }
#if defined(_WIN32)
  const DWORD drives = GetLogicalDrives();
  for (int i = 0; i < 26; ++i) {
    if (!(drives & (1u << i))) continue;
    const char root[4] = {static_cast<char>('A' + i), ':', '\\', 0};
    if (GetDriveTypeA(root) != DRIVE_CDROM) continue;
    char label[MAX_PATH + 1] = {};
    // An empty drive fails here (no disc), and is skipped.
    if (!GetVolumeInformationA(root, label, sizeof label, nullptr, nullptr, nullptr, nullptr, 0)) continue;
    if (has_disc(root)) out.push_back({root, label[0] ? label : root});
  }
#else
  std::vector<fs::path> parents;
#if defined(__APPLE__)
  parents.push_back("/Volumes");
#else
  if (const char* user = std::getenv("USER")) {
    parents.push_back(fs::path("/media") / user);
    parents.push_back(fs::path("/run/media") / user);
  }
  parents.push_back("/media");
  parents.push_back("/mnt");
#endif
  std::error_code ec;
  for (const fs::path& parent : parents)
    for (const auto& e : fs::directory_iterator(parent, fs::directory_options::skip_permission_denied, ec))
      if (e.is_directory(ec) && has_disc(e.path())) {
        const std::string p = e.path().string();
        if (std::none_of(out.begin(), out.end(), [&](const DiscSource& s) { return s.path == p; }))
          out.push_back({p, e.path().filename().string()});
      }
#endif
  return out;
}

}  // namespace mech3::setup
