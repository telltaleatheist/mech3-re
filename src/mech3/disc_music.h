#pragma once
#include <string>
#include <vector>

// Ours: a disc's music in the player's music folder (docs/fmv.md, Music).
namespace mech3::setup {

// The kinds of file (rekit::CueOther::kind) this build's player decodes: the SDL front end's (SdlMusicOutput::kinds). None:
// only sound that becomes a WAV is taken from a disc.
std::vector<std::string>& music_plays();

struct MusicPut {
  int put = 0;             // the tracks now in the folder
  std::vector<int> kept;   // tracks the folder had a file for already, not the setup's: left as they are
  bool failed = false;     // a file could not be written
};
// The tracks in `from` (trackNN.*) into `to`, moved. A track's file there stays unless the setup wrote it: the same track from
// before, or one that never played (setup_wrote_no_sound, joined_disc_tracks). In its place under another ending too.
MusicPut put_music(const std::string& from, const std::string& to);
std::string kept_words(const std::vector<int>& kept);  // for the player; "" none

// A trackNN.wav by the header the setup writes (rekit write_cue_audio), its data another kind of file: an MP3, FLAC, Ogg or WAV
// copied as samples (BT-229), noise.
bool setup_wrote_no_sound(const std::string& wav);

// A track02.wav the setup wrote with MechWarrior 3's tracks 2 and 3 in one, up to 1.14.0 (BT-240: a zipped image with its
// music in one .bin). By the setup's header, the length of the two, and track 2's end with track 3's start at its place.
bool joined_disc_tracks(const std::string& wav);

}  // namespace mech3::setup
