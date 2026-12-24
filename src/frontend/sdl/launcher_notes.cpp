#include "frontend/sdl/launcher_notes.h"
#include "gamez/zutil/zutl_path.h"
#include "mech3/data_version.h"
#include "mech3/disc_music.h"

#include <cstdio>
#include <filesystem>

namespace sdlfe {

std::vector<std::string> launcher_notes(const std::string& version, bool music, bool movies, const std::string& music_dir) {
  std::vector<std::string> out;
  // 1.0's data and a mix need no note: they load as 1.2 (docs/patch12.md).
  if (version == "unknown")
    out.push_back(mech3::mod_note());
  const std::string rip = "or put your own rip of the music in " + music_dir + " as track02.ogg, track03.ogg and so on.";
  if (!movies && !music)
    out.push_back("Your install has no movies (they stayed on the CD) and no music (the original played it from the "
                  "CD's audio tracks). ADD FROM MY DISC takes them from your disc in a drive, a disc image, "
                  "a download (.zip) or the disc's folder (the music only from a .cue image and its .bin), " + rip);
  else if (!movies)
    out.push_back("Your install has no movies: they stayed on the CD. ADD FROM MY DISC takes them from your disc in a "
                  "drive, a disc image (.cue or .iso), a download (.zip) or the disc's folder.");
  else if (!music)
    out.push_back("No music yet: the original played it from the CD's audio tracks, which an install does not have. "
                  "ADD FROM MY DISC takes it from your disc image (a .cue and its .bin, also in a .zip), " + rip);
  return out;
}

bool have_movies(const std::string& install, const std::string& write_dir) {
  std::error_code ec;
  for (const std::string& d : {install, write_dir}) {
    if (d.empty()) continue;
    for (const auto& e : std::filesystem::directory_iterator(zutl::any_case(d, "video"), ec)) {
      std::string x = e.path().extension().string();
      for (char& c : x) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
      if (x == ".avi" || x == ".fmv" || x == ".webm") return true;  // .webm: a compact original's (docs/compact.md)
    }
  }
  return false;
}

namespace {
bool joined_music(const std::filesystem::path& dir) {
  std::error_code ec;
  for (const char* t3 : {"track03.ogg", "track03.flac", "track03.wav", "track03.mp3"})
    if (std::filesystem::is_regular_file(dir / t3, ec)) return false;
  return mech3::setup::joined_disc_tracks((dir / "track02.wav").string());
}
}  // namespace

void drop_joined_music(const std::string& write_dir, const std::string& music) {
  std::error_code ec;
  const std::filesystem::path mine = std::filesystem::path(write_dir) / "music";
  if (!write_dir.empty() && !std::filesystem::equivalent(mine, music, ec) && joined_music(mine)) std::filesystem::remove(mine / "track02.wav", ec);
}

bool have_music(const std::vector<std::string>& dirs) {
  std::error_code ec;
  for (const std::string& d : dirs) {
    if (d.empty() || joined_music(d)) continue;
    for (int t = 2; t <= 20; ++t)
      for (const char* ext : {"ogg", "flac", "wav", "mp3"}) {
        char name[32];
        std::snprintf(name, sizeof name, "track%02d.%s", t, ext);
        if (std::filesystem::is_regular_file(std::filesystem::path(d) / name, ec)) return true;
      }
  }
  return false;
}

}  // namespace sdlfe
