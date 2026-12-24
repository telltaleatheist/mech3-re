#include "mech3/disc_music.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "platform/cue_audio.h"

namespace fs = std::filesystem;

namespace mech3::setup {
namespace {

constexpr int64_t kFrame = 2352;  // of CD sound: 1/75 s

// The bytes of sound of a file with the setup's own header (44100 Hz, 16-bit, stereo, 44 bytes); -1 any other.
int64_t setup_wav(std::istream& in) {
  uint8_t h[44];
  if (!in.read(reinterpret_cast<char*>(h), sizeof h)) return -1;
  static constexpr char kFormat[] = "WAVEfmt \x10\0\0\0\x01\0\x02\0\x44\xac\0\0\x10\xb1\x02\0\x04\0\x10\0data";
  if (std::memcmp(h, "RIFF", 4) != 0 || std::memcmp(h + 8, kFormat, sizeof kFormat - 1) != 0) return -1;
  const int64_t n = h[40] | h[41] << 8 | h[42] << 16 | static_cast<int64_t>(h[43]) << 24;
  in.seekg(0, std::ios::end);
  return static_cast<int64_t>(in.tellg()) == n + 44 ? n : -1;
}

// trackNN.*: NN; -1 none.
int track_of(const fs::path& p) {
  std::string s = p.stem().string();
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s.size() == 7 && s.compare(0, 5, "track") == 0 && std::isdigit(static_cast<unsigned char>(s[5])) && std::isdigit(static_cast<unsigned char>(s[6])) ? std::atoi(s.c_str() + 5) : -1;
}

// Whether `old`, a file of the same track as `fresh`, is the setup's to replace.
bool setups_own(const fs::path& old, const fs::path& fresh) {
  std::error_code ec;
  std::ifstream in(old, std::ios::binary);
  const int64_t sound = setup_wav(in);
  if (sound < 0) return false;
  return static_cast<int64_t>(fs::file_size(fresh, ec)) == sound + 44 || setup_wrote_no_sound(old.string()) || joined_disc_tracks(old.string());
}

}  // namespace

std::vector<std::string>& music_plays() {
  static std::vector<std::string> kinds;
  return kinds;
}

MusicPut put_music(const std::string& from, const std::string& to) {
  MusicPut r;
  std::error_code ec;
  if (from.empty() || to.empty() || !fs::is_directory(from, ec)) return r;
  fs::create_directories(to, ec);
  std::vector<fs::path> fresh, there;
  for (const auto& e : fs::directory_iterator(from, ec)) fresh.push_back(e.path());
  for (const auto& e : fs::directory_iterator(to, ec))
    if (e.is_regular_file(ec)) there.push_back(e.path());
  std::sort(fresh.begin(), fresh.end());
  for (const fs::path& f : fresh) {
    const int track = track_of(f);
    if (track < 0) continue;
    std::vector<fs::path> old;
    for (const fs::path& t : there)
      if (track_of(t) == track) old.push_back(t);
    if (std::any_of(old.begin(), old.end(), [&](const fs::path& o) { return !setups_own(o, f); })) {
      r.kept.push_back(track);
      continue;
    }
    const fs::path dst = fs::path(to) / f.filename();
    std::error_code mv;
    fs::rename(f, dst, mv);
    if (mv) fs::copy_file(f, dst, fs::copy_options::overwrite_existing, mv);  // another volume
    if (mv) {
      r.failed = true;
      continue;
    }
    ++r.put;
    for (const fs::path& o : old)
      if (!fs::equivalent(o, dst, ec)) fs::remove(o, ec);
  }
  return r;
}

std::string kept_words(const std::vector<int>& kept) {
  if (kept.empty()) return {};
  std::string which;
  for (size_t i = 0; i < kept.size(); ++i) which += (i == 0 ? "" : i + 1 == kept.size() ? " and " : ", ") + std::to_string(kept[i]);
  return kept.size() == 1 ? "Your music folder already had a track " + which + ", which was left as it is."
                          : "Your music folder already had tracks " + which + ", which were left as they are.";
}

bool setup_wrote_no_sound(const std::string& wav) {
  std::ifstream in(wav, std::ios::binary);
  const int64_t sound = setup_wav(in);
  uint8_t b[4] = {};
  if (sound < 4 || !in.seekg(44) || !in.read(reinterpret_cast<char*>(b), sizeof b)) return false;
  for (const char* k : {"ID3\x02", "ID3\x03", "ID3\x04", "fLaC", "OggS", "RIFF", "FORM"})
    if (std::memcmp(b, k, 4) == 0) return true;
  return sound % kFrame != 0 && b[0] == 0xff && (b[1] & 0xe6) == 0xe2 && (b[2] >> 4) % 15 != 0 && (b[2] >> 2 & 3) != 3;  // an MP3 frame, no tag
}

bool joined_disc_tracks(const std::string& wav) {
  constexpr int64_t kTrack2 = 14394, kTrack3 = 13956, kGap = 150;  // frames; an image may pad or cut a 2 s gap
  std::ifstream in(wav, std::ios::binary);
  const int64_t sound = setup_wav(in), frames = sound / kFrame;
  if (sound % kFrame != 0 || std::llabs(frames - kTrack2 - kTrack3) > kGap) return false;
  const bool swapped = platform::cue_audio_file_swapped(wav);
  // Track 2 dies away, track 3 starts at full strength; a drive's offset and a gap move the place.
  constexpr int kQuiet = 5;
  int quiet = 0;
  std::vector<uint8_t> b(kFrame);
  in.clear(), in.seekg(44 + (kTrack2 - 75) * kFrame);
  for (int64_t i = 0; i < 75 + kGap + 75 && in.read(reinterpret_cast<char*>(b.data()), kFrame); ++i) {
    int peak = 0;
    for (size_t k = 0; k < b.size(); k += 2) peak = std::max(peak, std::abs(static_cast<int16_t>(b[k + swapped] | b[k + !swapped] << 8)));
    if (peak >= 15000 && quiet >= kQuiet) return true;
    quiet = peak < 200 ? quiet + 1 : 0;
  }
  return false;
}

}  // namespace mech3::setup
