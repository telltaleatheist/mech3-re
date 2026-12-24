#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "rekit/sources.h"

// Where the game is in whatever a player points SETUP at (ours, not original
// code; docs/setup-sources.md, the map): an installed copy (its folder or its
// Mech3.exe), the disc or its drive, a disc image (.iso, or a .cue with its
// .bin tracks), or any of those inside archives at any depth. Which game it
// is comes from its content: a disc's installer file list (DATA1.HDR), an
// installed copy's zbd/reader.zbd (its size, CRC and zArchive version); the
// disc's volume label is only a first guess, since other pressings and
// regions may label differently.
namespace mech3::source {

// One way into the next container (rekit/sources.h).
using Step = rekit::Step;

struct Found {
  enum Kind { kNothing, kInstall, kDisc } kind = kNothing;
  enum Game { kUnknown, kMw3, kPiratesMoon } game = kUnknown;
  std::string path;            // what was picked
  std::vector<Step> steps;     // from it to the container holding the game
  std::string root;            // the game's folder in that container ("" its top)
  bool on_disk = false;        // the game is in a plain folder or image file: no archive to stream
  std::string version;         // "1.0", "1.2" (by reader.zbd's bytes), else "" (unknown, MW3 still)
  std::string label;           // a disc's volume label
  std::vector<std::string> audio;  // a cue's AUDIO tracks' entries (or files), in track order
  std::vector<int> audio_track;    // their track numbers (the music's trackNN)
  std::vector<int64_t> audio_start;  // their INDEX 01, in bytes into their file (the pregap left out)
  std::vector<int64_t> audio_end;    // where each ends (rekit/sources.h)
  std::vector<int> audio_order;      // which byte the cue says is first
  std::vector<rekit::CueOther> audio_other;  // its tracks that aren't raw sound (an MP3, a FLAC)
  std::string data_track;      // a cue's data track's entry (or file)
  int raw_offset = 16;         // the data track's sectors (2352: 16 or 24; 2048: 0)
  bool raw = false;
  std::string compact;         // a compact original's words (its manifest: mech3/compact.h), else ""
  std::string summary;         // what to tell the player
  std::string detail;          // what was read, for the log
  bool cancelled = false;      // the look was stopped (MapProgress)
};

// The share of the picked file read so far (0..1, an archive's) and the
// entry being looked at; false stops the look (map_source then finds nothing,
// `cancelled` set).
using MapProgress = std::function<bool(double fraction, const std::string& entry)>;

// Walks `path` (a folder, a file, an archive) and says what it holds. Reads
// archives forward once; a disc image inside one is read up to its installer
// header (DATA1.HDR, about 200 MB in on the MW3 disc) and no further.
Found map_source(const std::string& path, const MapProgress& progress = nullptr);

// The rules map_source walks with (rekit/sources.h): the games "mw3" and "pm".
const rekit::SourceRules& source_rules();
// A walk's find with those rules as map_source's (its summary in the player's words).
Found from_kit(const rekit::Found& k);

// Plain words for a game found, for the player.
std::string game_words(const Found& f);
// The game on the disc in a drive (2026-11-27, --status's look at the drives): its DATA1.HDR's file list as
// map_source reads it (a few KB, nothing else); kUnknown without one or when it holds neither game.
Found::Game disc_game(const std::string& drive);

}  // namespace mech3::source
