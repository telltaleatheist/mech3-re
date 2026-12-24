#include "mech3/source_install.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <memory>

#include "mech3/disc_music.h"
#include "mech3/source_archive.h"
#include "rekit/cue_stream.h"
#include "rekit/files.h"

namespace fs = std::filesystem;

namespace mech3::source {

namespace {

std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

bool under(const fs::path& base, const fs::path& p) { return rekit::path_inside(base.string(), p.string()); }

struct Pass {
  const Found& f;
  const StageProgress& progress;
  Staged& s;
  ArchiveReader* top = nullptr;
  uint64_t top_size = 1;
  std::vector<uint8_t> buf = std::vector<uint8_t>(1 << 20);

  bool fail(Staged::Failure why, const std::string& what) {
    if (s.failure == Staged::kNone) s.failure = why, s.error = what;
    return false;
  }
  bool tick(const std::string& entry) {
    const double at = static_cast<double>(top->position()) / static_cast<double>(top_size);
    if (!progress || progress(std::min(1.0, at), entry)) return true;
    return fail(Staged::kCancelled, "cancelled");
  }
  bool room(const fs::path& dir, int64_t size) {
    uint64_t needed = 0, free = 0;
    if (rekit::has_room(dir.string(), size, &needed, &free)) return true;
    s.space_needed = needed, s.space_free = free, s.space_where = dir.string();
    return fail(Staged::kNoSpace, "not enough free space in " + dir.string() + ": " + std::to_string(needed >> 20) +
                                      " MB needed, " + std::to_string(free >> 20) + " MB free");
  }

  // The current entry of `r` to `rel`. Its size checked against the archive's.
  bool write(ArchiveReader& r, const ArchiveReader::Entry& e, const fs::path& base, const std::string& rel) {
    std::error_code ec;
    const fs::path to = base / rel;
    fs::create_directories(base, ec);
    if (rel.empty() || !under(base, to)) return fail(Staged::kUnsafePath, e.path + ": its path leaves " + base.string());
    fs::create_directories(to.parent_path(), ec);
    if (!room(to.parent_path(), e.size)) return false;
    std::FILE* o = std::fopen(to.string().c_str(), "wb");
    if (!o) return fail(Staged::kCannotWrite, "cannot write " + to.string());
    bool ok = true;
    uint64_t got = 0;
    int64_t n = 0;
    while (ok && (n = r.read(buf.data(), buf.size())) > 0) {
      got += static_cast<uint64_t>(n);
      ok = std::fwrite(buf.data(), 1, static_cast<size_t>(n), o) == static_cast<size_t>(n);
      if (ok && !tick(e.path)) break;
    }
    const bool closed = std::fclose(o) == 0;
    if (s.failure != Staged::kNone) return false;
    if (!ok || !closed) return fail(Staged::kCannotWrite, "cannot write " + to.string());
    if (n < 0 || (e.size >= 0 && got != static_cast<uint64_t>(e.size)))
      return fail(Staged::kDamaged, e.path + ": " + (n < 0 ? r.error() : "cut short"));
    s.bytes += got;
    return true;
  }

  // A disc's files from `r`, under `root`: DATA1.HDR, DATA1.CAB, VIDEO\, and
  // a loose MECH3.EXE (Pirate's Moon's is beside its cabinet, not in it).
  bool disc_files(ArchiveReader& r, const std::string& root, const fs::path& disc, const fs::path& video) {
    ArchiveReader::Entry e;
    const std::string lroot = lower(root);
    while (r.next(&e)) {
      if (e.dir) continue;
      const std::string l = lower(e.path);
      if (l.compare(0, lroot.size(), lroot) != 0) continue;
      const std::string rel = l.substr(lroot.size());
      if (rel == "data1.hdr" || rel == "data1.cab" || rel == "mech3.exe") {
        if (!write(r, e, disc, rel == "data1.hdr" ? "DATA1.HDR" : rel == "data1.cab" ? "DATA1.CAB" : "MECH3.EXE"))
          return false;
        ++s.files;
      } else if (rel.rfind("video/", 0) == 0 && rel.find('/', 6) == std::string::npos) {
        const std::string name = safe_relative(e.path.substr(e.path.rfind('/') + 1));
        if (name.empty()) continue;
        if (!write(r, e, video, name)) return false;
        ++s.movies;
      } else if (!tick(e.path)) {
        return false;
      }
    }
    if (!r.error().empty()) return fail(Staged::kDamaged, r.error());
    return true;
  }
};

}  // namespace

namespace {

Staged stage_inner(const Found& f, const std::string& staging, const std::string& install_to,
                   const StageProgress& progress) {
  Staged s;
  Pass pass{f, progress, s};
  std::error_code ec;
  if (f.kind == Found::kNothing || f.on_disk) {
    s.failure = Staged::kUnreadable, s.error = "nothing to read from an archive";
    return s;
  }
  // Down the steps to the container holding the game (or its image).
  std::vector<std::unique_ptr<ArchiveReader>> chain;
  chain.push_back(std::make_unique<ArchiveReader>());
  if (!chain.back()->open_file(f.path)) {
    s.failure = Staged::kUnreadable, s.error = f.path + ": " + chain.back()->error();
    return s;
  }
  pass.top = chain.front().get();
  pass.top_size = std::max<uint64_t>(1, fs::file_size(f.path, ec));
  // Before anything is written: at least the source's own size free (what
  // is unpacked from it is no smaller, but for what is passed over).
  const fs::path into = f.kind == Found::kInstall ? fs::path(install_to) : fs::path(staging);
  fs::create_directories(into, ec);
  if (!pass.room(into, static_cast<int64_t>(pass.top_size))) return s;
  const Step* image = !f.steps.empty() && f.steps.back().kind != Step::kArchive ? &f.steps.back() : nullptr;
  for (const Step& st : f.steps) {
    if (&st == image) break;
    ArchiveReader::Entry e;
    bool found = false;
    while (!found && chain.back()->next(&e)) found = e.path == st.entry;
    auto inner = std::make_unique<ArchiveReader>();
    if (!found || !inner->open_stream(chain.back()->entry_stream())) {
      s.failure = Staged::kUnreadable, s.error = st.entry + ": " + (found ? inner->error() : "not found again");
      return s;
    }
    chain.push_back(std::move(inner));
  }
  ArchiveReader& r = *chain.back();
  const fs::path disc = fs::path(staging) / "disc", video = fs::path(staging) / "video", music = fs::path(staging) / "music";

  if (f.kind == Found::kInstall) {
    // Every file under the copy's folder, straight into install_to.
    ArchiveReader::Entry e;
    while (r.next(&e)) {
      if (e.dir || e.path.compare(0, f.root.size(), f.root) != 0) {
        if (!pass.tick(e.path)) return s;
        continue;
      }
      const std::string rel = safe_relative(e.path.substr(f.root.size()));
      if (!pass.write(r, e, install_to, rel)) return s;
      ++s.files;
    }
    if (!r.error().empty()) {
      pass.fail(Staged::kDamaged, r.error());
      return s;
    }
    s.log.push_back(std::to_string(s.files) + " files, " + std::to_string(s.bytes >> 20) + " MB from " + f.path);
    s.ok = true;
    return s;
  }

  s.disc_dir = disc.string(), s.video_dir = video.string();
  if (!image) {
    // A disc's files in an archive, as on the disc.
    if (!pass.disc_files(r, f.root, disc, video)) return s;
  } else {
    // An image, with the cue's audio tracks in it or beside it in the same container.
    rekit::Found cue;
    cue.audio = f.audio, cue.audio_track = f.audio_track, cue.audio_start = f.audio_start, cue.audio_end = f.audio_end;
    cue.audio_order = f.audio_order, cue.audio_other = f.audio_other;
    rekit::CueStream tracks(cue, music.string(), setup::music_plays());
    bool read_image = false;
    ArchiveReader::Entry e;
    while (r.next(&e)) {
      const uint64_t sound = tracks.bytes(e.path, e.size);
      if (e.path != image->entry && !sound) {
        if (!pass.tick(e.path)) return s;
        continue;
      }
      ArchiveReader::ReadFn sectors = r.entry_stream();
      if (sound) {
        fs::create_directories(music, ec);
        if (!pass.room(music, static_cast<int64_t>(sound))) return s;
        sectors = tracks.watch(e.path, sectors);
      }
      if (e.path == image->entry) {
        ArchiveReader iso;
        if (image->kind == Step::kRawImage) sectors = cooked_sectors(sectors, image->raw_offset);
        if (!iso.open_iso_stream(sectors)) {
          pass.fail(Staged::kDamaged, e.path + ": " + iso.error());
          return s;
        }
        if (!pass.disc_files(iso, "", disc, video)) return s;
        read_image = true;
      }
      if (sound && !tracks.finish([&] { return pass.tick(e.path); })) {
        pass.fail(tracks.cannot_write() ? Staged::kCannotWrite : Staged::kDamaged, tracks.cannot_write() ? tracks.error() : e.path + ": " + tracks.error());
        return s;
      }
    }
    if (!r.error().empty() || !read_image) {
      pass.fail(Staged::kDamaged, read_image ? r.error() : image->entry + ": not found again");
      return s;
    }
    s.music = tracks.written(), s.bytes += tracks.written_bytes(), s.music_left = tracks.left();
    if (s.music) s.music_dir = music.string();
  }
  if (!fs::exists(disc / "DATA1.HDR", ec) || !fs::exists(disc / "DATA1.CAB", ec)) {
    pass.fail(Staged::kDamaged, f.path + ": DATA1.HDR or DATA1.CAB was not found again");
    return s;
  }
  s.log.push_back("staged DATA1.HDR, DATA1.CAB, " + std::to_string(s.movies) + " movies, " + std::to_string(s.music) +
                  " music tracks (" + std::to_string(s.bytes >> 20) + " MB) from " + f.path);
  s.ok = true;
  return s;
}

}  // namespace

Staged stage_source(const Found& f, const std::string& staging, const std::string& install_to,
                    const StageProgress& progress) {
  Staged s = stage_inner(f, staging, install_to, progress);
  if (!s.ok) {  // nothing half-staged left to look like a good copy
    std::error_code ec;
    fs::remove_all(staging, ec);
    if (!install_to.empty()) fs::remove_all(install_to, ec);
    s.disc_dir.clear(), s.video_dir.clear(), s.music_dir.clear();
  }
  return s;
}

}  // namespace mech3::source

