// The SDL front end's pieces that run without a window (docs/program.md):
// the DirectInput stand-in and the GDI text on SDL3_ttf.
#include <sstream>
#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <functional>
#include <cctype>
#include <cmath>
#include <chrono>
#include <csignal>
#include <thread>
#if !defined(_WIN32)
#include <fcntl.h>
#include <atomic>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#else
#include <cstdlib>
#include <process.h>
namespace {
int setenv(const char* name, const char* value, int) { return _putenv_s(name, value); }
int unsetenv(const char* name) { return _putenv_s(name, ""); }
}  // namespace
#endif
#include <set>
#include <string>
#include <vector>

#include "check.h"
#include "own_home.h"  // before the archive block's #undef far: its Windows headers use FAR (BT-119)
// A test's own user folders (the kit's own_home.h, BT-119): refused, nothing written, unless the kit's resolve inside.
#define OWN_HOME(var, path)                                                                                       \
  const rekit_test::UserFolders var(path);                                                                        \
  if (!var.ok()) {                                                                                                \
    std::printf("  FAILED %s:%d: %s: nothing written\n", __FILE__, __LINE__, var.why().c_str());                 \
    ++check::failures;                                                                                            \
    return;                                                                                                       \
  }
#if MW3_HAVE_LIBARCHIVE
#if defined(_WIN32)  // archive_entry.h brings in <windows.h>: none of its macros (max, near, small) past here
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>  // count_server.h's, before <windows.h> and the #undef far below (BT-58)
#include <ws2tcpip.h>
#endif
#include <archive.h>
#include <archive_entry.h>
#if defined(_WIN32)
#undef near
#undef far
#undef small
#endif
#endif
#include "mech3/source_map.h"
#include "mech3/patch_import.h"
#include "frontend/sdl/sdl_games.h"
#include "frontend/sdl/sdl_update.h"
#include "frontend/sdl/sdl_restart.h"
#include "gamez/zutil/zutl_zar.h"
#include "upgrades/mods/ia_mods.h"
#include "upgrades/mods/entry_archives.h"
#include "upgrades/mods/campaign_entries.h"
#include "mech3/mods.h"
#include "mech3/data_folder.h"
#include "frontend/sdl/editor_imgui.h"
#include "upgrades/editor/form.h"
#include "imgui.h"
#include "frontend/sdl/gdi_font_size.h"
#include "frontend/sdl/sdl_fit.h"
#include "frontend/sdl/font_search.h"
#include "frontend/sdl/launcher.h"
#include "count_server.h"  // the kit's stand-in counts server
#include "rekit/update.h"
#include "rekit/hash.h"
#include "test_keys.h"
#include "frontend/sdl/movie_import.h"
#include "frontend/sdl/vulkan_check.h"
#include "frontend/sdl/launcher_notes.h"
#include "frontend/sdl/log_start.h"
#include "frontend/sdl/text_fit.h"
#include <SDL3_ttf/SDL_ttf.h>
#include "frontend/sdl/sdl_force.h"
#include "frontend/sdl/sdl_input.h"
#include "mech3/controls_cfg.h"
#include "frontend/sdl/sdl_install.h"
#include "frontend/sdl/mw3_old_installs.h"
#include "frontend/sdl/mw3_recipe.h"
#include "frontend/sdl/launcher_own.h"
#include "mech3/game_setup.h"
#include "rekit/game_folder.h"
#include "rekit/status.h"
#include "rekit/manifest.h"
#include "upgrades/settings/rumble.h"
#include "upgrades/settings/upgrades.h"
#include "frontend/sdl/sdl_platform.h"
#include "frontend/sdl/sdl_sound.h"
#include "frontend/sdl/sdl_twod_host.h"
#include "frontend/sdl/sdl_vfw.h"
#include "mech3/app_movie.h"
#include "mech3/movie_shape.h"
#include "gamez/zmodel/gmod_fog.h"
#include "gamez/zinterp/zinterp.h"
#include "gamez/zimage/zimg_library.h"
#include "gamez/zutil/zfix.h"
#include "gamez/zutil/zutl_path.h"
#include "gamez/zrender/zrndr_blit.h"
#include "gamez/zrender/zrndr_tint.h"
#include "gamez/zvideo/zvid_format.h"
#include "gamez/ztwod/twod_host.h"
#include "gamez/zreader/zreader.h"
#include "gamez/zinput/zinput.h"
#include "gamez/zsound/zsnd.h"
#include "mech3/app.h"
#include "mech3/app_engine.h"
#include "mech3/app_hud.h"
#include "mech3/app_mech.h"
#include "mech3/app_states.h"
#include "mech3/hud.h"
#include "mech3/mech_control.h"
#include "mech3/mission.h"
#include "mech3/options.h"
#include "mech3/pilot.h"
#include "frontend/sdl/system_pickers.h"
#include "platform/pointer_hands_off.h"
#include "platform/platform.h"
#include "platform/render3d.h"
#include "platform/silent_sound.h"
#include "mech3/hud.h"

#include <cstdio>
#include <map>

// The Upgrades page's settings (ours, upgrades/settings; docs/upgrades-sort.md):
// mw3.cfg's five keys, 1.0.x's bugfixes= read once as all five and replaced by
// them, --original all five off with nothing saved and the always-on fixes
// kept, and the lobby's word a joiner takes and gives back.
TEST(upgrades_settings_keys_migration_original_and_the_host_word) {
  const zfix::Options saved = zfix::options();
  auto cfg_of = [](const std::vector<std::string>& lines) {
    upgrades::Config c;
    for (const std::string& l : lines) upgrades::read_line(l, c);
    return c;
  };
  const std::string dir = std::string(MW3_TEST_TMP) + "/upgrades_cfg";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir, ec);
  auto write = [&](const char* text) {
    if (std::FILE* f = std::fopen((dir + "/mw3.cfg").c_str(), "w")) std::fputs(text, f), std::fclose(f);
  };
  auto text = [&] {
    std::ifstream f(dir + "/mw3.cfg");
    std::stringstream b;
    b << f.rdbuf();
    return b.str();
  };
  // No key: all on.
  zfix::set_all(false);
  sdlfe::apply_upgrades_config(dir, cfg_of({}), false);
  EXPECT(upgrades::bits() == 0x1f);
  // Each key its own; unknown values are not keys.
  upgrades::Config c = cfg_of({"upgrade_water=0", "upgrade_artemis=0", "upgrade_small_fixes=2"});
  EXPECT(!upgrades::read_line("upgrade_small_fixes=2", c) && !upgrades::read_line("upgrade_water=", c));
  sdlfe::apply_upgrades_config(dir, c, false);
  EXPECT(!zfix::options().water && zfix::options().mfb_regroup && zfix::options().improved_ai && !zfix::options().artemis &&
         zfix::options().small_fixes && upgrades::bits() == 0x16);
  // 1.0.x's bugfixes=0: all five off, written as the five keys, bugfixes= gone, the rest kept.
  write("install=X\nbugfixes=0\nwidemenus=1\n");
  c = cfg_of({"install=X", "bugfixes=0", "widemenus=1"});
  EXPECT(upgrades::needs_migrating(c));
  sdlfe::apply_upgrades_config(dir, c, false);
  const std::string after = text();
  EXPECT(upgrades::bits() == 0 && after.find("bugfixes=") == std::string::npos && after.find("install=X") != std::string::npos &&
         after.find("widemenus=1") != std::string::npos);
  for (const upgrades::Switch& sw : upgrades::switches())
    EXPECT(after.find(std::string("upgrade_") + sw.key + "=0\n") != std::string::npos);
  // Read back: the keys now, no migration again.
  std::vector<std::string> lines;
  {
    std::istringstream in(after);
    for (std::string l; std::getline(in, l);) lines.push_back(l);
  }
  c = cfg_of(lines);
  EXPECT(!upgrades::needs_migrating(c));
  // A key wins over a bugfixes= left beside it.
  c = cfg_of({"bugfixes=0", "upgrade_water=1"});
  EXPECT(!upgrades::needs_migrating(c));
  sdlfe::apply_upgrades_config("", c, false);
  EXPECT(upgrades::bits() == 0x1);
  // --original: all five off whatever the file says, the always-on fixes kept, nothing written.
  write("upgrade_water=1\n");
  zfix::set_all(true);
  sdlfe::apply_upgrades_config(dir, cfg_of({"upgrade_water=1"}), true);
  EXPECT(upgrades::bits() == 0 && zfix::options().fixed && text() == "upgrade_water=1\n");
  // The host's word: taken, the page's state says so, given back once.
  zfix::set_upgrades(true);
  upgrades::take_hosts(0xf);
  EXPECT(upgrades::hosts() && upgrades::bits() == 0xf && !zfix::options().small_fixes);
  upgrades::take_hosts(0x3);  // a second word keeps the first own set
  upgrades::give_back();
  EXPECT(!upgrades::hosts() && upgrades::bits() == 0x1f);
  upgrades::give_back();
  EXPECT(upgrades::bits() == 0x1f);
  // The Small fixes list: plain lines that fit the page's list (59 of its letters).
  EXPECT(!upgrades::small_fixes_list().empty());
  for (const char* l : upgrades::small_fixes_list()) EXPECT(std::strlen(l) <= 59);
  zfix::options() = saved;
  std::filesystem::remove_all(dir, ec);
}

// mw3.cfg keeps each line's own ending when a key is saved or removed (a CRLF
// file stays CRLF, a mixed one mixed); a new line takes the file's first.
TEST(config_value_keeps_line_endings) {
  const std::string dir = std::string(MW3_TEST_TMP) + "/cfg_eol";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir, ec);
  auto write = [&](const std::string& text) { std::ofstream(dir + "/mw3.cfg", std::ios::binary) << text; };
  auto text = [&] {
    std::ifstream f(dir + "/mw3.cfg", std::ios::binary);
    std::stringstream b;
    b << f.rdbuf();
    return b.str();
  };
  write("install=X\r\nwidemenus=1\r\nmod=a\r\n");  // CRLF
  EXPECT(sdlfe::save_config_value(dir, "widemenus", "0") && text() == "widemenus=0\r\ninstall=X\r\nmod=a\r\n");
  EXPECT(sdlfe::save_config_value(dir, "upgrade_water", "1") && text() == "upgrade_water=1\r\nwidemenus=0\r\ninstall=X\r\nmod=a\r\n");
  EXPECT(sdlfe::remove_config_value(dir, "install") && text() == "upgrade_water=1\r\nwidemenus=0\r\nmod=a\r\n");
  write("install=X\nwidemenus=1\n");  // LF
  EXPECT(sdlfe::save_config_value(dir, "mod", "b") && text() == "mod=b\ninstall=X\nwidemenus=1\n");
  write("a=1\r\nb=2\nc=3\r\nd=4");  // mixed, the last line without an ending
  EXPECT(sdlfe::save_config_value(dir, "b", "5") && text() == "b=5\r\na=1\r\nc=3\r\nd=4\r\n");
  write("a=1\r\nb=2\nc=3\r\n");
  EXPECT(sdlfe::remove_config_value(dir, "a") && text() == "b=2\nc=3\r\n");
  EXPECT(sdlfe::remove_config_value(dir, "nokey") && text() == "b=2\nc=3\r\n");  // nothing to remove: untouched
  EXPECT(sdlfe::save_config_value(dir, "z", "1") && text() == "z=1\nb=2\nc=3\r\n");  // the file's first ending
  std::filesystem::remove(dir + "/mw3.cfg", ec);  // no file: made, with the system's ending
  EXPECT(sdlfe::save_config_value(dir, "k", "v"));
#if defined(_WIN32)
  EXPECT(text() == "k=v\r\n");
#else
  EXPECT(text() == "k=v\n");
#endif
  std::filesystem::remove_all(dir, ec);
}

// The launcher's own copies (launcher_own.h, launcher split b1) do what the game's do: mw3.cfg's line editor byte for
// byte on the same files, crc32 on the same bytes, any_case on the same tree, path_from_config on the same lines.
TEST(launcher_own_copies_do_as_the_games) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher_own";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir + "/a", ec), fs::create_directories(dir + "/b", ec);
  auto text = [](const std::string& d) {
    std::ifstream f(d + "/mw3.cfg", std::ios::binary);
    std::stringstream b;
    b << f.rdbuf();
    return b.str();
  };
  const char* const starts[] = {"install=X\r\nwidemenus=1\r\nmod=a\r\n", "install=X\nwidemenus=1\n", "a=1\r\nb=2\nc=3\r\nd=4", "", nullptr};
  int same = 0, cases = 0;
  for (const char* start : starts) {
    for (const auto& [k, v] : std::vector<std::pair<std::string, std::string>>{{"widemenus", "0"}, {"b", "5"}, {"new", "1"}, {"install", ""}}) {
      for (const char* d : {"/a", "/b"}) {
        fs::remove(dir + d + "/mw3.cfg", ec);
        if (start) std::ofstream(dir + d + "/mw3.cfg", std::ios::binary) << start;
      }
      const bool ra = sdlfe::save_config_value(dir + "/a", k, v), rb = sdlfe::own::save_config_value(dir + "/b", k, v);
      ++cases, same += ra == rb && text(dir + "/a") == text(dir + "/b");
    }
  }
  for (const char* in : {"rel/game", "/abs/../game", ""}) {
    for (const char* d : {"/a", "/b"}) std::ofstream(dir + d + "/mw3.cfg", std::ios::binary) << "x=1\n";
    const bool ra = sdlfe::save_install(dir + "/a", in), rb = sdlfe::own::save_install(dir + "/b", in);
    ++cases, same += ra == rb && text(dir + "/a") == text(dir + "/b");
  }
  ++cases, same += sdlfe::own::save_config_value("", "k", "v") == sdlfe::save_config_value("", "k", "v");
  std::printf("  mw3.cfg: %d of %d the same\n", same, cases);
  EXPECT(same == cases);
  // crc32: the notes' seen-once text and bytes of every value, from 0 and chained.
  std::string bytes;
  for (int i = 0; i < 4096; ++i) bytes.push_back(static_cast<char>((i * 131 + 7) & 0xff));
  bool crc_same = true;
  for (size_t n : {size_t(0), size_t(1), size_t(17), bytes.size()})
    crc_same = crc_same && sdlfe::own::crc32(0, bytes.data(), n) == zutl_zar::crc32(0, bytes.data(), n) &&
               sdlfe::own::crc32(0x12345678u, bytes.data(), n) == zutl_zar::crc32(0x12345678u, bytes.data(), n);
  EXPECT(crc_same && sdlfe::own::crc32(0xffffffffu, "123456789", 9) == 0x0376e6e7u);  // CRC-32/MPEG-2's check value
  // any_case: by its own name, by its letters, a root by its letters, none.
  fs::create_directories(dir + "/game/ZBD/c1", ec), fs::create_directories(dir + "/game/Music", ec);
  std::ofstream(dir + "/game/ZBD/SoundsL.zbd") << "x";
  int found = 0, asked = 0;
  for (const auto& [root, rel] : std::vector<std::pair<std::string, std::string>>{
           {dir + "/game", "zbd/soundsl.zbd"}, {dir + "/game", "music"}, {dir + "/game", "MUSIC"}, {dir + "/game/zbd", "C1"},
           {dir + "/game", "zbd/c2"}, {dir + "/game", ""}, {dir + "/GAME", "zbd"}, {dir + "/none", "zbd"}, {"", dir + "/game"}}) {
    const std::string mine = sdlfe::own::any_case(root, rel), theirs = zutl::any_case(root, rel);
    ++asked, found += mine == theirs;
    if (mine != theirs) std::printf("  any_case %s + %s: %s, the game's %s\n", root.c_str(), rel.c_str(), mine.c_str(), theirs.c_str());
  }
  EXPECT(found == asked && !sdlfe::own::any_case(dir + "/game", "zbd/soundsl.zbd").empty());
  for (const char* line : {"C:/Games/MW3", "/Users/x/Spiel \xc3\xa4", "\xe4\xf6", ""})
    EXPECT(sdlfe::own::path_from_config(line) == zutl::path_from_config(line));
  EXPECT(sdlfe::own::narrow_paths_utf8() == zutl::narrow_paths_utf8());
  if (!check::failures) fs::remove_all(dir, ec);
}

TEST(sdl_input_scancodes_map_to_dik_codes) {
  using sdlfe::dik_from_scancode;
  EXPECT(dik_from_scancode(SDL_SCANCODE_ESCAPE) == 0x01);
  EXPECT(dik_from_scancode(SDL_SCANCODE_1) == 0x02 && dik_from_scancode(SDL_SCANCODE_0) == 0x0b);
  EXPECT(dik_from_scancode(SDL_SCANCODE_Q) == 0x10 && dik_from_scancode(SDL_SCANCODE_P) == 0x19);
  EXPECT(dik_from_scancode(SDL_SCANCODE_A) == 0x1e && dik_from_scancode(SDL_SCANCODE_L) == 0x26);
  EXPECT(dik_from_scancode(SDL_SCANCODE_Z) == 0x2c && dik_from_scancode(SDL_SCANCODE_M) == 0x32);
  EXPECT(dik_from_scancode(SDL_SCANCODE_W) == 0x11 && dik_from_scancode(SDL_SCANCODE_S) == 0x1f);
  EXPECT(dik_from_scancode(SDL_SCANCODE_F1) == 0x3b && dik_from_scancode(SDL_SCANCODE_F10) == 0x44);
  EXPECT(dik_from_scancode(SDL_SCANCODE_F11) == 0x57 && dik_from_scancode(SDL_SCANCODE_F12) == 0x58);
  EXPECT(dik_from_scancode(SDL_SCANCODE_SPACE) == 0x39 && dik_from_scancode(SDL_SCANCODE_RETURN) == 0x1c);
  EXPECT(dik_from_scancode(SDL_SCANCODE_LCTRL) == 0x1d && dik_from_scancode(SDL_SCANCODE_RCTRL) == 0x9d);
  EXPECT(dik_from_scancode(SDL_SCANCODE_LALT) == 0x38 && dik_from_scancode(SDL_SCANCODE_RALT) == 0xb8);
  EXPECT(dik_from_scancode(SDL_SCANCODE_LSHIFT) == 0x2a && dik_from_scancode(SDL_SCANCODE_RSHIFT) == 0x36);
  EXPECT(dik_from_scancode(SDL_SCANCODE_UP) == 0xc8 && dik_from_scancode(SDL_SCANCODE_DOWN) == 0xd0);
  EXPECT(dik_from_scancode(SDL_SCANCODE_LEFT) == 0xcb && dik_from_scancode(SDL_SCANCODE_RIGHT) == 0xcd);
  EXPECT(dik_from_scancode(SDL_SCANCODE_KP_ENTER) == 0x9c && dik_from_scancode(SDL_SCANCODE_KP_5) == 0x4c);
  EXPECT(dik_from_scancode(SDL_SCANCODE_PAGEUP) == 0xc9 && dik_from_scancode(SDL_SCANCODE_DELETE) == 0xd3);
  // No two keys share a code (bar the ISO # key, where the US backslash is).
  int seen[256] = {};
  for (int s = 0; s < SDL_SCANCODE_COUNT; ++s)
    if (const uint8_t d = dik_from_scancode(static_cast<SDL_Scancode>(s))) ++seen[d];
  int dup = 0;
  for (int d = 0; d < 256; ++d) dup += seen[d] > 1 && d != 0x2b;
  EXPECT(dup == 0);
  EXPECT(dik_from_scancode(SDL_SCANCODE_F20) == 0);
}

namespace {
SDL_Event key(SDL_Scancode s, bool down, bool repeat = false) {
  SDL_Event e{};
  e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
  e.key.scancode = s, e.key.down = down, e.key.repeat = repeat;
  return e;
}
}  // namespace

// The joystick as zInput's setup sets it (0x0051d700: every axis
// -1000..1000, dead zones 10% on X and Y, none on Z, 25% on the rotations),
// on SDL's virtual devices (docs/input.md section 5): a flight stick read
// raw, its axes, dead zones, hat and buttons as DirectInput gave them; a
// gamepad in DirectInput's XInput layout (FIX (A)): the left stick X, Y, the
// triggers on one centred Z, the right stick RX, RY, no RZ, A..RS buttons
// 0..9, the d-pad the hat.
namespace {
void joy_setup_as_zinput(sdlfe::SdlInput& in) {
  for (uint32_t i = 0; i < 6; ++i) {
    char name[64];
    if (in.joystick_object_name(4 * i, name, sizeof name) != 0) continue;
    in.joystick_set_range(4 * i, -1000, 1000);
    in.joystick_set_deadzone(4 * i, i < 2 ? 1000 : i == 2 ? 0 : 2500);
  }
}
}  // namespace

TEST(sdl_input_virtual_stick_reads_as_directinput) {
  EXPECT(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD));
  SDL_VirtualJoystickDesc d;
  SDL_INIT_INTERFACE(&d);
  d.type = SDL_JOYSTICK_TYPE_FLIGHT_STICK, d.naxes = 6, d.nbuttons = 12, d.nhats = 1, d.name = "mw3 test stick";
  const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
  EXPECT(id != 0);
  SDL_Joystick* v = SDL_OpenJoystick(id);  // the test's handle, to move it
  {
    sdlfe::SdlInput in;
    EXPECT(in.open(platform::Input::kJoystick));
    uint32_t flags = 1, axes = 0;
    in.joystick_caps(&flags, &axes);
    EXPECT(axes == 6);
    joy_setup_as_zinput(in);
    in.set_cooperative_level(platform::Input::kJoystick, 9);
    EXPECT(in.acquire(platform::Input::kJoystick) == 0);
    platform::JoyState st;
    // X a little off centre (inside 10%), Y full forward, Z (the throttle)
    // three quarters, RZ (the twist) inside 25%; the hat right; button 1.
    SDL_SetJoystickVirtualAxis(v, 0, 2000);
    SDL_SetJoystickVirtualAxis(v, 1, -32768);
    SDL_SetJoystickVirtualAxis(v, 2, 16384);
    SDL_SetJoystickVirtualAxis(v, 5, -6000);
    SDL_SetJoystickVirtualHat(v, 0, SDL_HAT_RIGHT);
    SDL_SetJoystickVirtualButton(v, 1, true);
    SDL_UpdateJoysticks();
    EXPECT(in.joystick_state(&st) == 0);
    std::printf("  stick: x %d y %d z %d rz %d pov %u buttons %x %x\n", st.x, st.y, st.z, st.rz, st.pov[0], st.buttons[0],
                st.buttons[1]);
    EXPECT(st.x == 0);                       // inside X's dead zone
    EXPECT(st.y == -1000);                   // full
    EXPECT(st.z >= 495 && st.z <= 505);      // no dead zone: 16384/32767 of the half range
    EXPECT(st.rz == 0);                      // inside 25%
    EXPECT(st.pov[0] == 9000 && st.pov[1] == 0xffffffffu);
    EXPECT(st.buttons[0] == 0 && st.buttons[1] == 0x80);
    // Past a dead zone the rest of the travel is scaled to the full range.
    SDL_SetJoystickVirtualAxis(v, 0, 32767);
    SDL_SetJoystickVirtualAxis(v, 5, 32767);
    SDL_UpdateJoysticks();
    in.joystick_state(&st);
    EXPECT(st.x == 1000 && st.rz == 1000);
    in.close(platform::Input::kJoystick);
  }
  SDL_CloseJoystick(v);
  SDL_DetachVirtualJoystick(id);
}

// W54 (Reddit, v1.0: "I can't aim with my joystick (Thrustmaster T.16000m)"):
// SDL packs a raw stick's axes; the T.16000M's (X, Y, Rz twist, slider
// throttle) gave the twist as Z, the game's throttle, and no torso twist (Rz).
// Its descriptor as Windows reads it (ivyl/input-db,
// USB-0x044F_0xB10A-Thrustmaster-T.16000M.md).
namespace {
const uint8_t kT16000m[] = {
    0x05, 0x01, 0x09, 0x04, 0xa1, 0x01, 0x05, 0x09, 0x19, 0x01, 0x29, 0x10, 0x15, 0x00, 0x25, 0x01, 0x35, 0x00, 0x45,
    0x01, 0x75, 0x01, 0x95, 0x10, 0x81, 0x02, 0x05, 0x01, 0x09, 0x39, 0x15, 0x00, 0x25, 0x07, 0x35, 0x00, 0x46, 0x3b,
    0x01, 0x65, 0x14, 0x75, 0x04, 0x95, 0x01, 0x81, 0x42, 0x81, 0x01, 0x09, 0x30, 0x15, 0x00, 0x26, 0xff, 0x3f, 0x35,
    0x00, 0x46, 0xff, 0x3f, 0x65, 0x00, 0x75, 0x0e, 0x95, 0x01, 0x81, 0x02, 0x75, 0x02, 0x95, 0x01, 0x81, 0x01, 0x09,
    0x31, 0x75, 0x0e, 0x95, 0x01, 0x81, 0x02, 0x75, 0x02, 0x95, 0x01, 0x81, 0x01, 0x09, 0x35, 0x09, 0x36, 0x15, 0x00,
    0x26, 0xff, 0x00, 0x35, 0x00, 0x46, 0xff, 0x00, 0x65, 0x00, 0x75, 0x08, 0x95, 0x02, 0x81, 0x02, 0x75, 0x08, 0x95,
    0x37, 0x81, 0x01, 0x06, 0x00, 0xff, 0x27, 0xff, 0xff, 0x00, 0x00, 0x09, 0x01, 0x75, 0x08, 0x95, 0x04, 0xb1, 0xa2,
    0xc0};
SDL_JoystickID attach_stick(const char* name, int axes, int buttons, int hats, uint16_t vendor = 0, uint16_t product = 0) {
  SDL_VirtualJoystickDesc d;
  SDL_INIT_INTERFACE(&d);
  d.type = SDL_JOYSTICK_TYPE_FLIGHT_STICK, d.naxes = static_cast<Uint16>(axes), d.nbuttons = static_cast<Uint16>(buttons);
  d.nhats = static_cast<Uint16>(hats), d.name = name, d.vendor_id = vendor, d.product_id = product;
  return SDL_AttachVirtualJoystick(&d);
}
void pump(sdlfe::SdlInput& in) {
  SDL_PumpEvents();
  SDL_Event e;
  while (SDL_PollEvent(&e)) in.on_event(e);
}
}  // namespace

TEST(sdl_joystick_axes_from_the_t16000m_descriptor) {
  const std::vector<uint16_t> u = sdlfe::hid_axis_usages(kT16000m, sizeof kT16000m);
  EXPECT((u == std::vector<uint16_t>{0x30, 0x31, 0x35, 0x36}));  // the hat (0x39) and the vendor page left out
  int s[8];
  EXPECT(sdlfe::axis_slots_from_usages(u, 4, s));
  EXPECT(s[0] == 0 && s[1] == 1 && s[2] == -1 && s[3] == -1 && s[4] == -1 && s[5] == 2 && s[6] == 3 && s[7] == -1);
  EXPECT(sdlfe::axis_slots_text(s, 4) == "X,Y,Rz,S0");
  EXPECT(!sdlfe::axis_slots_from_usages(u, 5, s));  // SDL counting otherwise: not trusted
  int t[8];
  EXPECT(sdlfe::axis_slots_from_text(" x, y ,RZ,s0", 4, t) && std::equal(s, s + 8, t));
  EXPECT(sdlfe::axis_slots_from_text("X,-,Z", 3, t) && t[0] == 0 && t[1] == -1 && t[2] == 2);
  EXPECT(!sdlfe::axis_slots_from_text("X,X", 2, t) && !sdlfe::axis_slots_from_text("X,Q", 2, t));
  // A Dial and a Wheel after a Slider: the second slider, then none.
  EXPECT(sdlfe::axis_slots_from_usages({0x30, 0x31, 0x36, 0x37, 0x38}, 5, s) && s[6] == 2 && s[7] == 3);
  EXPECT(sdlfe::joystick_rank(true, 6, 15) > sdlfe::joystick_rank(false, 4, 12) &&
         sdlfe::joystick_rank(false, 4, 12) > sdlfe::joystick_rank(false, 1, 2));
}

TEST(sdl_input_t16000m_twist_reaches_rz) {
  EXPECT(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD));
  const SDL_JoystickID id = attach_stick("T.16000M", 4, 16, 1, 0x044f, 0xb10a);
  SDL_Joystick* v = SDL_OpenJoystick(id);
  // From its descriptor, from the table (no descriptor read), from mw3.cfg.
  for (int how = 0; how < 3; ++how) {
    sdlfe::SdlInput in;
    in.hid_usages = [how](SDL_Joystick*) {
      return how == 0 ? sdlfe::hid_axis_usages(kT16000m, sizeof kT16000m) : std::vector<uint16_t>{};
    };
    if (how == 2) in.joystick_axes = "X,Y,Z,S1";  // a player's own map wins
    EXPECT(in.open(platform::Input::kJoystick));
    std::printf("  T.16000M: axes from %s\n", in.axis_source());
    static const char* const kFrom[3] = {"its HID descriptor", "the known sticks' table", "mw3.cfg's joystick_axes="};
    EXPECT(std::string(in.axis_source()) == kFrom[how]);  // The log's word for it, each in its turn
    uint32_t flags = 0, axes = 0;
    in.joystick_caps(&flags, &axes);
    EXPECT(axes == 4);
    joy_setup_as_zinput(in);
    in.joystick_set_range(0x18, -1000, 1000), in.joystick_set_range(0x1c, -1000, 1000);
    EXPECT(in.acquire(platform::Input::kJoystick) == 0);
    SDL_SetJoystickVirtualAxis(v, 2, 32767);   // the twist full right
    SDL_SetJoystickVirtualAxis(v, 3, -32768);  // the throttle lever at one end
    SDL_UpdateJoysticks();
    platform::JoyState st;
    EXPECT(in.joystick_state(&st) == 0);
    std::printf("  T.16000M: z %d rz %d slider %d %d\n", st.z, st.rz, st.slider[0], st.slider[1]);
    if (how < 2) {
      EXPECT(st.rz == 1000 && st.z == 0);  // the twist on Rz, the game's torso twist; nothing on Z
      EXPECT(st.slider[0] == -1000 && st.slider[1] == 0);
      char name[32];
      EXPECT(in.joystick_object_name(0x08, name, sizeof name) != 0);  // no Z
      EXPECT(in.joystick_object_name(0x14, name, sizeof name) == 0);  // Rz
    } else {
      EXPECT(st.z == 1000 && st.rz == 0 && st.slider[1] == -1000);
    }
    in.close(platform::Input::kJoystick);
  }
  SDL_CloseJoystick(v);
  SDL_DetachVirtualJoystick(id);
}

// A T.16000M's lever through its map and the popup's binding (Invert as
// shown): the low end, its top, full ahead, the high end full reverse; a
// slider stays in DirectInput's default 0..65535 (zInput sets none on them).
TEST(sdl_input_t16000m_lever_up_is_ahead) {
  EXPECT(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD));
  const SDL_JoystickID id = attach_stick("T.16000M", 4, 16, 1, 0x044f, 0xb10a);
  SDL_Joystick* v = SDL_OpenJoystick(id);
  sdlfe::SdlInput in;
  in.hid_usages = [](SDL_Joystick*) { return sdlfe::hid_axis_usages(kT16000m, sizeof kT16000m); };
  EXPECT(in.open(platform::Input::kJoystick));
  joy_setup_as_zinput(in);
  EXPECT(in.acquire(platform::Input::kJoystick) == 0);
  const mech3::AxisBinding lever{7, -0.5f / 32767.5f, 1.0f, 0.0f};
  float at[2] = {};
  for (int k = 0; k < 2; ++k) {
    SDL_SetJoystickVirtualAxis(v, 3, k == 0 ? -32768 : 32767);
    SDL_UpdateJoysticks();
    platform::JoyState st;
    EXPECT(in.joystick_state(&st) == 0);
    EXPECT(st.slider[0] == (k == 0 ? 0 : 65535));
    at[k] = mech3::lever_throttle(lever, &st);
  }
  std::printf("  T.16000M lever: low end %.2f, high end %.2f\n", at[0], at[1]);
  EXPECT(at[0] == 1.0f && at[1] == -1.0f);
  in.close(platform::Input::kJoystick);
  SDL_CloseJoystick(v);
  SDL_DetachVirtualJoystick(id);
}

TEST(sdl_input_picks_the_stick_over_an_odd_device) {
  EXPECT(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD));
  const SDL_JoystickID odd = attach_stick("mw3 test RGB keyboard", 1, 2, 0);  // first, as EnumDevices took
  const SDL_JoystickID stick = attach_stick("mw3 test flight stick", 4, 12, 1);
  for (const char* want : {"", "rgb KEY"}) {
    sdlfe::SdlInput in;
    in.hid_usages = [](SDL_Joystick*) { return std::vector<uint16_t>{}; };
    in.joystick_want = want;
    EXPECT(in.open(platform::Input::kJoystick));
    const char* name = SDL_GetJoystickName(in.joystick());
    std::printf("  joystick=%s: %s\n", want, name ? name : "?");
    EXPECT(name && std::string(name) == (*want ? "mw3 test RGB keyboard" : "mw3 test flight stick"));
    in.close(platform::Input::kJoystick);
  }
  SDL_DetachVirtualJoystick(odd);
  SDL_DetachVirtualJoystick(stick);
}

TEST(sdl_input_stick_taken_out_reads_centred) {
  EXPECT(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD));
  SDL_JoystickID id = attach_stick("mw3 test unplugged stick", 8, 12, 1);
  SDL_Joystick* v = SDL_OpenJoystick(id);
  sdlfe::SdlInput in;
  in.hid_usages = [](SDL_Joystick*) { return std::vector<uint16_t>{}; };
  EXPECT(in.open(platform::Input::kJoystick));
  joy_setup_as_zinput(in);
  EXPECT(in.acquire(platform::Input::kJoystick) == 0);
  pump(in);
  SDL_SetJoystickVirtualAxis(v, 0, 32767);   // turning hard
  SDL_SetJoystickVirtualAxis(v, 2, -16384);  // the throttle
  SDL_SetJoystickVirtualAxis(v, 6, 16384);   // a throttle bound to the slider
  SDL_SetJoystickVirtualButton(v, 0, true);  // firing
  SDL_UpdateJoysticks();
  platform::JoyState st;
  EXPECT(in.joystick_state(&st) == 0 && st.x == 1000 && st.buttons[0] == 0x80);
  const int32_t z = st.z, slider = st.slider[0];
  SDL_CloseJoystick(v);
  SDL_DetachVirtualJoystick(id);  // taken out mid-mission
  pump(in);
  EXPECT(in.unplugged() && !in.joystick());
  EXPECT(in.joystick_state(&st) == 0);
  std::printf("  taken out: x %d z %d (was %d) button %x\n", st.x, st.z, z, st.buttons[0]);
  EXPECT(st.slider[0] == slider);  // a slider-bound throttle or the lever: no new reading, so no new speed
  EXPECT(st.x == 0 && st.z == z && st.buttons[0] == 0);  // no held turn or fire; the throttle where it was
  id = attach_stick("mw3 test unplugged stick", 8, 12, 1);  // back
  pump(in);
  EXPECT(!in.unplugged() && in.joystick());
  v = SDL_OpenJoystick(id);
  SDL_SetJoystickVirtualAxis(v, 1, 32767);
  SDL_UpdateJoysticks();
  EXPECT(in.joystick_state(&st) == 0 && st.y == 1000);
  in.close(platform::Input::kJoystick);
  SDL_CloseJoystick(v);
  SDL_DetachVirtualJoystick(id);
}

// FIX (B) (2026-11-20, for MW1's remake too): a stick plugged in after the
// start is opened by zInput's poll with the users asked for meanwhile, the
// arrival taken once; its buttons 11..15 read and bind as 1..10 do (the
// original stops at 10, which the probes' path keeps).
TEST(sdl_input_stick_plugged_in_later_and_its_high_buttons) {
  EXPECT(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD));
  const zfix::Options saved = zfix::options();
  zfix::options().fixed = true;
  sdlfe::SdlInput in;
  in.hid_usages = [](SDL_Joystick*) { return std::vector<uint16_t>{}; };
  zin::State& s = zin::state();
  platform::Input* was = s.di;
  s.di = &in;
  s.started = 1, s.joy_flags = 0, s.joy_users = 0, s.joy_wanted = 0, s.joy_arrived = false;
  EXPECT(zin::joy_init(0) == 0);  // the start: no stick
  zin::joy_use();                 // the start's own use
  zin::joy_use(), zin::joy_unuse();  // a screen's, given back
  zin::poll(false);
  EXPECT(!zin::joy_present() && !zin::joy_take_arrival());
  const SDL_JoystickID id = attach_stick("mw3 test late stick", 4, 15, 1);
  pump(in);
  zin::poll(false);
  std::printf("  plugged in: present %d, flags %d, users %d\n", zin::joy_present(), s.joy_flags, s.joy_users);
  EXPECT(zin::joy_present() && s.joy_flags == 1 && s.joy_users == 1);
  EXPECT(zin::joy_take_arrival() && !zin::joy_take_arrival());
  SDL_Joystick* v = SDL_OpenJoystick(id);
  SDL_SetJoystickVirtualButton(v, 12, true);  // button 13
  SDL_UpdateJoysticks();
  zin::poll(false);
  EXPECT(zin::joy_button(13) == zin::kPressed && zin::joy_wait_button(false) == 13);
  char name[64] = {};
  zin::make_joy_names();
  EXPECT(std::strcmp(zin::joy_button_name(15, name, sizeof name), "Button 15") == 0);
  SDL_SetJoystickVirtualButton(v, 12, false);
  SDL_UpdateJoysticks();
  zin::poll(false);
  zfix::options().fixed = false;  // the original: 1..10 only
  SDL_SetJoystickVirtualButton(v, 12, true);
  SDL_UpdateJoysticks();
  zin::poll(false);
  EXPECT(zin::joy_button(13) == zin::kPressed && zin::joy_wait_button(false) == 0);
  zin::joy_close();
  s.di = was;
  s.started = 0, s.joy_flags = 0, s.joy_users = 0;
  zfix::options() = saved;
  SDL_CloseJoystick(v);
  SDL_DetachVirtualJoystick(id);
}

TEST(sdl_input_virtual_gamepad_reads_as_directinput_xinput) {
  EXPECT(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD));
  SDL_VirtualJoystickDesc d;
  SDL_INIT_INTERFACE(&d);
  d.type = SDL_JOYSTICK_TYPE_GAMEPAD, d.naxes = SDL_GAMEPAD_AXIS_COUNT, d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
  d.name = "mw3 test pad";
  const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
  EXPECT(id != 0 && SDL_IsGamepad(id));
  SDL_Joystick* v = SDL_OpenJoystick(id);
  {
    sdlfe::SdlInput in;
    EXPECT(in.open(platform::Input::kJoystick));
    uint32_t flags = 1, axes = 0;
    in.joystick_caps(&flags, &axes);
    char name[64];
    const bool has_rz = in.joystick_object_name(0x14, name, sizeof name) == 0;
    std::printf("  pad: %u axes, RZ %s\n", axes, has_rz ? "present" : "absent");
    EXPECT(axes == 5 && !has_rz);
    joy_setup_as_zinput(in);
    in.set_cooperative_level(platform::Input::kJoystick, 9);
    EXPECT(in.acquire(platform::Input::kJoystick) == 0);
    platform::JoyState st;
    // At rest (the triggers released): every axis centred.
    SDL_SetJoystickVirtualAxis(v, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768);
    SDL_SetJoystickVirtualAxis(v, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768);
    SDL_UpdateJoysticks();
    in.joystick_state(&st);
    std::printf("  pad at rest: x %d y %d z %d rx %d ry %d rz %d\n", st.x, st.y, st.z, st.rx, st.ry, st.rz);
    EXPECT(st.x == 0 && st.y == 0 && st.z == 0 && st.rx == 0 && st.ry == 0 && st.rz == 0);
    // The right trigger down: Z to its low end (the default throttle, Z x
    // -0.5 + 0.5, full); the left stick right; the right stick up.
    SDL_SetJoystickVirtualAxis(v, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767);
    SDL_SetJoystickVirtualAxis(v, SDL_GAMEPAD_AXIS_LEFTX, 32767);
    SDL_SetJoystickVirtualAxis(v, SDL_GAMEPAD_AXIS_RIGHTY, -32768);
    SDL_SetJoystickVirtualButton(v, SDL_GAMEPAD_BUTTON_SOUTH, true);
    SDL_SetJoystickVirtualButton(v, SDL_GAMEPAD_BUTTON_START, true);
    SDL_SetJoystickVirtualButton(v, SDL_GAMEPAD_BUTTON_DPAD_DOWN, true);
    SDL_SetJoystickVirtualButton(v, SDL_GAMEPAD_BUTTON_DPAD_LEFT, true);
    SDL_UpdateJoysticks();
    in.joystick_state(&st);
    std::printf("  pad: x %d z %d ry %d pov %u buttons A %x Start %x\n", st.x, st.z, st.ry, st.pov[0], st.buttons[0],
                st.buttons[7]);
    EXPECT(st.x == 1000 && st.z == -1000 && st.ry == -1000);
    EXPECT(st.buttons[0] == 0x80 && st.buttons[7] == 0x80 && st.buttons[1] == 0);
    EXPECT(st.pov[0] == 22500);  // down and left
    in.close(platform::Input::kJoystick);
  }
  SDL_CloseJoystick(v);
  SDL_DetachVirtualJoystick(id);
}

// BT-26: the tests see SDL's virtual pads only (tests/main.cpp turns the real backends off), whatever is plugged in.
TEST(sdl_tests_see_virtual_pads_only) {
  EXPECT(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD));
  SDL_UpdateJoysticks();
  int n = 0;
  SDL_JoystickID* ids = SDL_GetJoysticks(&n);
  int real = 0;
  for (int i = 0; i < n; ++i)
    if (!SDL_IsJoystickVirtual(ids[i])) {
      const char* name = SDL_GetJoystickNameForID(ids[i]);
      std::printf("  a real device listed: \"%s\"\n", name ? name : "");
      ++real;
    }
  SDL_free(ids);
  std::printf("  %d device(s), %d real\n", n, real);
  EXPECT(real == 0);
}

// GYRO AIM (BT-26; input.md section 17): a virtual pad with a gyro and an accelerometer at 200 Hz. On, SdlInput turns
// its sensors on, learns the bias from a second at rest, and gives a one-second turn (0.5 rad/s left, 0.2 up) as 0.5
// and 0.2 rad, integrated by the samples' own clock (they all arrive at once here). Off, or outside a mission, nothing.
namespace {
bool g_gyro_sensors_on = false;
bool gyro_sensors_enabled(void*, bool on) { return g_gyro_sensors_on = on, true; }
void gyro_send(SDL_Joystick* v, sdlfe::SdlInput& in, uint64_t& t, int n, float gx, float gy) {
  for (int i = 0; i < n; ++i, t += 5000000) {
    const float g[3] = {gx, gy, 0.003f}, a[3] = {0.0f, 9.81f, 0.0f};
    SDL_SendJoystickVirtualSensorData(v, SDL_SENSOR_ACCEL, t, a, 3);
    SDL_SendJoystickVirtualSensorData(v, SDL_SENSOR_GYRO, t, g, 3);
    if (i % 20 == 19) {  // a frame's worth at a time
      SDL_UpdateJoysticks();
      SDL_Event e;
      while (SDL_PollEvent(&e)) in.on_event(e);
    }
  }
}
}  // namespace

TEST(sdl_input_virtual_pad_gyro_turns_by_its_own_clock) {
  EXPECT(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD));
  const zfix::Options was = zfix::options();
  zfix::options().fixed = true, zfix::options().gyro_aim = 1;
  const SDL_VirtualJoystickSensorDesc sensors[2] = {{SDL_SENSOR_GYRO, 200.0f}, {SDL_SENSOR_ACCEL, 200.0f}};
  SDL_VirtualJoystickDesc d;
  SDL_INIT_INTERFACE(&d);
  d.type = SDL_JOYSTICK_TYPE_GAMEPAD, d.naxes = SDL_GAMEPAD_AXIS_COUNT, d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
  d.nsensors = 2, d.sensors = sensors, d.SetSensorsEnabled = gyro_sensors_enabled;
  d.name = "mw3 test gyro pad";
  const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
  EXPECT(id != 0 && SDL_IsGamepad(id));
  SDL_Joystick* v = SDL_OpenJoystick(id);
  SDL_Event e;
  while (SDL_PollEvent(&e)) {
  }
  float y = 0, p = 0;
  {
    sdlfe::SdlInput in;
    in.joystick_want = "mw3 test gyro pad";  // this one, never a real pad plugged in beside it
    bool mission = true;
    in.in_mission = [&] { return mission; };
    EXPECT(in.open(platform::Input::kJoystick));
    in.refresh();
    std::printf("  gyro: on %d, sensors told %d\n", in.gyro_active(), g_gyro_sensors_on);
    EXPECT(in.gyro_active() && g_gyro_sensors_on);
    uint64_t t = 7000000000ull;
    gyro_send(v, in, t, 240, -0.02f, 0.01f);  // 1.2 s at rest, the bias 0.01 yaw and -0.02 pitch
    in.gyro_take(&y, &p);
    EXPECT(in.gyro_filter().calibrated());
    gyro_send(v, in, t, 200, 0.2f - 0.02f, 0.5f + 0.01f);  // the turn
    const bool got = in.gyro_take(&y, &p);
    std::printf("  gyro turn: yaw %.4f, pitch %.4f, %llu samples\n", y, p,
                static_cast<unsigned long long>(in.gyro_filter().samples()));
    EXPECT(got && std::fabs(y - 0.5f) < 0.005f && std::fabs(p - 0.2f) < 0.005f);
    // Outside a mission: the samples dropped.
    mission = false;
    in.refresh();
    gyro_send(v, in, t, 40, 0.0f, 0.5f);
    EXPECT(!in.gyro_take(&y, &p) && y == 0.0f);
    mission = true;
    in.refresh();
    // Off: the sensors told off and nothing taken.
    zfix::options().gyro_aim = 0;
    in.refresh();
    gyro_send(v, in, t, 40, 0.0f, 0.5f);
    std::printf("  gyro off: on %d, sensors told %d\n", in.gyro_active(), g_gyro_sensors_on);
    EXPECT(!in.gyro_active() && !g_gyro_sensors_on && !in.gyro_take(&y, &p));
    in.close(platform::Input::kJoystick);
  }
  zfix::options() = was;
  SDL_CloseJoystick(v);
  SDL_DetachVirtualJoystick(id);
}

// GYRO PAUSE (BT-167; controls.md, "Ours: GYRO PAUSE"): the same pad, its d-pad up (button 11) bound to
// CMD_GYRO_PAUSE in the controls setup. Held, the pad's turn adds nothing to the torso's twist; let go, the aim goes
// on from there (what came in while held is gone). GYRO AIM WHILE HELD: the other way round.
TEST(sdl_input_virtual_pad_gyro_pause_button_holds_the_aim) {
  EXPECT(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD));
  const zfix::Options was = zfix::options();
  zfix::options().fixed = true, zfix::options().gyro_aim = 1;
  const SDL_VirtualJoystickSensorDesc sensors[2] = {{SDL_SENSOR_GYRO, 200.0f}, {SDL_SENSOR_ACCEL, 200.0f}};
  SDL_VirtualJoystickDesc d;
  SDL_INIT_INTERFACE(&d);
  d.type = SDL_JOYSTICK_TYPE_GAMEPAD, d.naxes = SDL_GAMEPAD_AXIS_COUNT, d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
  d.nsensors = 2, d.sensors = sensors, d.SetSensorsEnabled = gyro_sensors_enabled;
  d.name = "mw3 test gyro pad";
  const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
  SDL_Joystick* v = SDL_OpenJoystick(id);
  SDL_Event e;
  while (SDL_PollEvent(&e)) {
  }
  zin::init(mech3::kCommandCount, "DefaultCmdMap");
  mech3::controls_setup() = mech3::ControlsSetup{};
  mech3::controls_set_defaults();
  const int32_t cmd = mech3::controls_command("CMD_GYRO_PAUSE");
  float twist[7] = {};
  {
    sdlfe::SdlInput in;
    in.joystick_want = "mw3 test gyro pad";
    in.in_mission = [] { return true; };
    platform::Input* di_was = zin::state().di;
    zin::state().di = &in;
    EXPECT(zin::joy_init(0) == 1);
    in.refresh();
    zin::bind_joy(11, cmd);
    uint64_t t = 7000000000ull;
    gyro_send(v, in, t, 240, -0.02f, 0.01f);  // at rest: the bias learned
    float y = 0, p = 0;
    in.gyro_take(&y, &p);
    mech3::PlayerControls c;
    c.view = 0;
    // One frame: the button, 0.1 s of the pad turning left at `rate` rad/s, the controls' gyro step; the twist the
    // gyro left over the frame's own (0 here).
    auto frame = [&](bool held, float rate) {
      SDL_SetJoystickVirtualButton(v, SDL_GAMEPAD_BUTTON_DPAD_UP, held);
      SDL_UpdateJoysticks();
      zin::joy_read(false);
      gyro_send(v, in, t, 20, -0.02f, rate + 0.01f);
      c.gyro_unadd();
      c.gyro_add(0.1f);
      return c.twist;
    };
    twist[0] = frame(false, 0.5f);  // aims
    twist[1] = frame(true, 0.5f);   // pressed: dropped
    twist[2] = frame(true, 0.5f);   // held: dropped
    twist[3] = frame(false, 0.0f);  // let go at rest: nothing saved up from the hold
    twist[4] = frame(false, 0.5f);  // aims again
    zfix::options().gyro_aim = 2;   // WHILE HELD
    twist[5] = frame(false, 0.5f);
    twist[6] = frame(true, 0.5f);
    zin::joy_close();
    zin::state().di = di_was;
    in.close(platform::Input::kJoystick);
  }
  std::printf("  CMD_GYRO_PAUSE %#x; twist: on %.3f, pressed %.3f, held %.3f, let go at rest %.3f, again %.3f; "
              "while held: up %.3f, down %.3f\n", cmd, twist[0], twist[1], twist[2], twist[3], twist[4], twist[5], twist[6]);
  EXPECT(cmd == mech3::kGyroPause);
  EXPECT(std::fabs(twist[0]) > 0.45f && std::fabs(twist[0]) < 0.55f);
  EXPECT(twist[1] == 0.0f && twist[2] == 0.0f && std::fabs(twist[3]) < 0.02f);
  EXPECT(std::fabs(twist[4] - twist[0]) < 0.02f);
  EXPECT(twist[5] == 0.0f && std::fabs(twist[6] - twist[0]) < 0.02f);
  zfix::options() = was;
  SDL_CloseJoystick(v);
  SDL_DetachVirtualJoystick(id);
}

// The same pad through zInput's own joystick (0x0051d520's setup, 0x0051dc20's
// read) and the controls' axis table (0x0042fe10 on its default throttle,
// Z x -0.5 + 0.5): at rest half (it counts only once moved), the right
// trigger full, the left trigger stopped; the turn (X x -1) and pitch (Y).
TEST(sdl_input_virtual_gamepad_through_zinput_drives_the_axes) {
  EXPECT(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD));
  SDL_VirtualJoystickDesc d;
  SDL_INIT_INTERFACE(&d);
  d.type = SDL_JOYSTICK_TYPE_GAMEPAD, d.naxes = SDL_GAMEPAD_AXIS_COUNT, d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
  d.name = "mw3 test pad";
  const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
  SDL_Joystick* v = SDL_OpenJoystick(id);
  sdlfe::SdlInput in;
  platform::Input* was = zin::state().di;
  zin::state().di = &in;
  EXPECT(zin::joy_init(0) == 1 && zin::joy_present());
  const mech3::AxisTable t;  // the defaults (0x00410950)
  float values[3][4] = {};
  const int16_t lt[3] = {-32768, -32768, 32767}, rt[3] = {-32768, 32767, -32768};
  for (int k = 0; k < 3; ++k) {
    SDL_SetJoystickVirtualAxis(v, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, lt[k]);
    SDL_SetJoystickVirtualAxis(v, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, rt[k]);
    SDL_SetJoystickVirtualAxis(v, SDL_GAMEPAD_AXIS_LEFTX, k == 1 ? 32767 : 0);
    SDL_SetJoystickVirtualAxis(v, SDL_GAMEPAD_AXIS_LEFTY, k == 2 ? -32768 : 0);
    SDL_UpdateJoysticks();
    const platform::JoyState* j = zin::joy_read(false);
    EXPECT(j != nullptr);
    for (int a = 0; a < 4; ++a) values[k][a] = t.axes[a].value(j, nullptr);
  }
  std::printf("  throttle %.2f %.2f %.2f; twist %.2f; pitch %.2f; turn %.2f\n", values[0][0], values[1][0],
              values[2][0], values[0][1], values[2][2], values[1][3]);
  EXPECT(std::fabs(values[0][0] - 0.5f) < 0.01f);  // at rest: half
  EXPECT(std::fabs(values[1][0] - 1.0f) < 0.01f);  // the right trigger: full
  EXPECT(std::fabs(values[2][0] - 0.0f) < 0.01f);  // the left trigger: stopped
  EXPECT(values[0][1] == 0.0f);                    // no RZ: the twist still
  EXPECT(values[2][2] < -0.99f);                   // the stick forward: pitch -1
  EXPECT(values[1][3] < -0.99f);                   // the stick right: the turn x -1
  zin::joy_close();
  zin::state().di = was;
  SDL_CloseJoystick(v);
  SDL_DetachVirtualJoystick(id);
}

// mw3-re #14: a pad's d-pad and triggers are buttons 11..16 (up, right,
// down, left, left trigger, right trigger); the controls screen's wait
// (0x0051dd20) finds them, and they get their names. A bound direction leaves
// the hat (the free look) and a bound trigger the Z axis; unbound, both work
// as before. With the fixes off (the original's path) only 1..10 count.
TEST(sdl_input_issue14_pad_dpad_and_triggers_are_buttons) {
  EXPECT(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD));
  SDL_VirtualJoystickDesc d;
  SDL_INIT_INTERFACE(&d);
  d.type = SDL_JOYSTICK_TYPE_GAMEPAD, d.naxes = SDL_GAMEPAD_AXIS_COUNT, d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
  d.name = "mw3 test pad";
  const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
  SDL_Joystick* v = SDL_OpenJoystick(id);
  const zfix::Options saved = zfix::options();
  zfix::options().fixed = true;
  zin::init(0xa7, "DefaultCmdMap");
  zin::make_joy_names();
  sdlfe::SdlInput in;
  platform::Input* was = zin::state().di;
  zin::state().di = &in;
  EXPECT(zin::joy_init(0) == 1 && zin::joy_gamepad());
  const int16_t kRest = -32768, kThird = -10923;  // a virtual pad's trigger: -32768 released, 32767 down
  auto set = [&](bool up, bool right, int16_t lt, int16_t rt) {
    SDL_SetJoystickVirtualButton(v, SDL_GAMEPAD_BUTTON_DPAD_UP, up);
    SDL_SetJoystickVirtualButton(v, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, right);
    SDL_SetJoystickVirtualAxis(v, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, lt);
    SDL_SetJoystickVirtualAxis(v, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, rt);
    SDL_UpdateJoysticks();
    return zin::joy_read(false);
  };
  set(false, false, kRest, kRest);
  const platform::JoyState* j = set(true, true, kThird, 32767);  // the left trigger a third down
  EXPECT(j != nullptr);
  const int32_t z_both = j ? j->z : 0;
  std::printf("  unbound: pov %u, z %d, buttons 11..16 %x %x %x %x %x %x\n", j ? j->pov[0] : 0, z_both,
              j ? j->buttons[10] : 0, j ? j->buttons[11] : 0, j ? j->buttons[12] : 0, j ? j->buttons[13] : 0,
              j ? j->buttons[14] : 0, j ? j->buttons[15] : 0);
  EXPECT(j && j->pov[0] == 4500 && z_both < -400);  // up-right on the hat; the right trigger pulls Z down
  EXPECT(zin::joy_button(11) == zin::kPressed && zin::joy_button(12) == zin::kPressed);
  EXPECT(zin::joy_button(13) == 0 && zin::joy_button(14) == 0);
  EXPECT(zin::joy_button(15) == 0 && zin::joy_button(16) == zin::kPressed);  // a third is not a press
  char name[64] = {};
  EXPECT(std::strcmp(zin::joy_button_name(11, name, sizeof name), "D-pad Up") == 0);
  EXPECT(std::strcmp(zin::joy_button_name(16, name, sizeof name), "Right Trigger") == 0);
  EXPECT(std::strcmp(zin::joy_button_name(3, name, sizeof name), "Button 3") == 0);
  set(false, false, kRest, kRest);
  set(false, false, kRest, 32767);
  EXPECT(zin::joy_wait_button(false) == 16);  // the controls screen binds the right trigger
  zin::bind_joy(11, 0x27);  // the d-pad's up: Next weapon
  zin::bind_joy(16, 0x3d);  // the right trigger: fire
  set(false, false, kRest, kRest);
  j = set(true, true, kThird, 32767);
  std::printf("  bound up and the right trigger: pov %u, z %d (unbound %d)\n", j ? j->pov[0] : 0, j ? j->z : 0, z_both);
  EXPECT(j && j->pov[0] == 9000);  // right only: up is a button now
  EXPECT(j && j->z > 250 && j->z < 400);  // the left trigger alone, a third up
  EXPECT(zin::joy_button(11) == zin::kPressed && zin::command(0x27) == zin::kPressed &&
         zin::command(0x3d) == zin::kPressed);
  j = set(false, false, kRest, 32767);
  EXPECT(j && j->pov[0] == 0xffffffffu && j->z == 0);  // the bound trigger moves nothing
  zfix::options().fixed = false;  // the original: buttons 1..10, the hat and Z as they were
  set(false, false, kRest, kRest);
  j = set(true, true, kThird, 32767);
  EXPECT(j && j->pov[0] == 4500 && j->z == z_both);
  EXPECT(zin::joy_wait_button(false) == 0);
  zfix::options() = saved;
  zin::joy_close();
  zin::state().di = was;
  SDL_CloseJoystick(v);
  SDL_DetachVirtualJoystick(id);
}

// A HOTAS that SDL maps as a gamepad: its mapping names 15 raw buttons, the
// device has 120. Raw button i is also button 17+i (up to 128), so an unmapped
// one binds and fires a command; a mapped one still reads, and is captured
// by the controls screen (0x0051dd20, then bind_joy), as its 1..16 number.
// With the fixes off only 1..10 count.
TEST(sdl_input_pad_unmapped_raw_buttons_are_17_up) {
  EXPECT(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD));
  SDL_VirtualJoystickDesc d;
  SDL_INIT_INTERFACE(&d);
  d.type = SDL_JOYSTICK_TYPE_GAMEPAD, d.naxes = SDL_GAMEPAD_AXIS_COUNT, d.nbuttons = 120;
  d.button_mask = (1u << (SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1)) - 1;  // raw 0..14: South .. D-pad Right
  d.name = "mw3 test hotas pad";
  const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
  EXPECT(id != 0 && SDL_IsGamepad(id));
  SDL_Joystick* v = SDL_OpenJoystick(id);
  const zfix::Options saved = zfix::options();
  zfix::options().fixed = true;
  zin::init(0xa7, "DefaultCmdMap");
  zin::make_joy_names();
  sdlfe::SdlInput in;
  platform::Input* was = zin::state().di;
  zin::state().di = &in;
  EXPECT(zin::joy_init(0) == 1 && zin::joy_gamepad());
  auto press = [&](int raw, bool down) {
    SDL_SetJoystickVirtualButton(v, raw, down);
    SDL_UpdateJoysticks();
    return zin::joy_read(false);
  };
  // Unmapped raw 20: button 37, captured, bound, its command fires.
  const platform::JoyState* j = press(20, true);
  std::printf("  raw 20: buttons 37 %x, 1..16 %d pressed\n", j ? j->buttons[36] : 0,
              j ? static_cast<int>(std::count(j->buttons, j->buttons + 16, 0x80)) : -1);
  EXPECT(j && j->buttons[36] == 0x80 && std::count(j->buttons, j->buttons + 16, 0x80) == 0);
  EXPECT(zin::joy_button(37) == zin::kPressed && zin::joy_wait_button(false) == 37);
  char name[64] = {};
  EXPECT(std::strcmp(zin::joy_button_name(37, name, sizeof name), "Button 37") == 0);
  zin::bind_joy(37, 0x3d);  // fire
  press(20, false);
  press(20, true);
  EXPECT(zin::command(0x3d) == zin::kPressed);
  press(20, false);
  // The last raw button copied, 111, is 128; raw 112 would be 129 and is
  // left out (DIJOYSTATE2 has 128).
  EXPECT(SDL_GetNumJoystickButtons(v) == 120);
  j = press(111, true);
  EXPECT(j && j->buttons[127] == 0x80 && zin::joy_wait_button(false) == 128);
  press(111, false);
  j = press(112, true);
  EXPECT(j && zin::joy_wait_button(false) == 0);
  press(112, false);
  // Mapped: South is button 1 (raw 0 is also 17), the scan finds 1 first.
  j = press(SDL_GAMEPAD_BUTTON_SOUTH, true);
  EXPECT(j && j->buttons[0] == 0x80 && j->buttons[16] == 0x80);
  const int32_t b = zin::joy_wait_button(false);  // the controls screen's capture (controls_menu)
  std::printf("  South: captured as %d\n", b);
  EXPECT(b == 1);
  zin::bind_joy(static_cast<uint32_t>(b), 0x27);  // Next weapon
  EXPECT(zin::state().map->joy_cmd(1) == 0x27 && zin::state().map->joy_cmd(17) == 0);
  press(SDL_GAMEPAD_BUTTON_SOUTH, false);
  press(SDL_GAMEPAD_BUTTON_SOUTH, true);
  EXPECT(zin::command(0x27) == zin::kPressed);
  press(SDL_GAMEPAD_BUTTON_SOUTH, false);
  // A mapped d-pad button: 11 first, and still the hat while unbound.
  j = press(SDL_GAMEPAD_BUTTON_DPAD_UP, true);
  EXPECT(j && j->pov[0] == 0 && zin::joy_wait_button(false) == 11);
  press(SDL_GAMEPAD_BUTTON_DPAD_UP, false);
  zfix::options().fixed = false;  // the original: 1..10 only
  press(20, true);
  EXPECT(zin::joy_wait_button(false) == 0);
  zfix::options() = saved;
  zin::joy_close();
  zin::state().di = was;
  SDL_CloseJoystick(v);
  SDL_DetachVirtualJoystick(id);
}

// BT-41: a stick with more than 63 buttons (a VKB Gladiator with two add-on
// modules), not a gamepad. SDL reports all 130; buttons 1..128 read, are
// captured, named, bound and fire; 129 and up are left out (DIJOYSTATE2's
// 128), and the reset's byte past each button stops at the array's end.
// With the fixes off only 1..10 count.
TEST(sdl_input_stick_buttons_to_128_bind) {
  EXPECT(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD));
  const SDL_JoystickID id = attach_stick("mw3 test 130 button stick", 4, 130, 1);
  EXPECT(id != 0 && !SDL_IsGamepad(id));
  SDL_Joystick* v = SDL_OpenJoystick(id);
  std::printf("  SDL reports %d buttons\n", v ? SDL_GetNumJoystickButtons(v) : -1);
  EXPECT(v && SDL_GetNumJoystickButtons(v) == 130);
  const zfix::Options saved = zfix::options();
  zfix::options().fixed = true;
  zin::init(0xa7, "DefaultCmdMap");
  zin::make_joy_names();
  sdlfe::SdlInput in;
  in.hid_usages = [](SDL_Joystick*) { return std::vector<uint16_t>{}; };
  platform::Input* was = zin::state().di;
  zin::state().di = &in;
  EXPECT(zin::joy_init(0) == 1 && !zin::joy_gamepad());
  auto press = [&](int raw, bool down) {
    SDL_SetJoystickVirtualButton(v, raw, down);
    SDL_UpdateJoysticks();
    return zin::joy_read(false);
  };
  // Button 128 is raw 127: read, captured (the reset leaves the bytes past
  // the buttons alone), named, bound, and its command fires.
  const platform::JoyState* j = press(127, true);
  EXPECT(j && j->buttons[127] == 0x80 && zin::joy_button(128) == zin::kPressed);
  zin::state().joy.rest[0] = zin::state().joy_prev.rest[0] = 0x5a5a5a5a;
  const int32_t b = zin::joy_wait_button(false);
  std::printf("  raw 127: captured as %d, past the buttons %#x %#x\n", b, zin::state().joy.rest[0],
              zin::state().joy_prev.rest[0]);
  EXPECT(b == 128 && zin::state().joy.rest[0] == 0x5a5a5a5a && zin::state().joy_prev.rest[0] == 0x5a5a5a5a);
  char name[64] = {};
  EXPECT(std::strcmp(zin::joy_button_name(128, name, sizeof name), "Button 128") == 0);
  zin::bind_joy(128, 0x3d);  // fire
  EXPECT(zin::joy_of(0x3d) == 128 && zin::joy_command(128) == 0x3d);
  press(127, false);
  press(127, true);
  EXPECT(zin::command(0x3d) == zin::kPressed);
  press(127, false);
  // Button 100 (raw 99), between the 63 limit and 128.
  press(99, true);
  EXPECT(zin::joy_wait_button(false) == 100);
  press(99, false);
  // Raw 128, button 129: SDL has it, the game does not.
  j = press(128, true);
  EXPECT(j && zin::joy_wait_button(false) == 0);
  press(128, false);
  zfix::options().fixed = false;  // the original: 1..10 only
  press(127, true);
  EXPECT(zin::joy_wait_button(false) == 0);
  zfix::options() = saved;
  zin::joy_close();
  zin::state().di = was;
  SDL_CloseJoystick(v);
  SDL_DetachVirtualJoystick(id);
}

// Issue #16 (a DualSense on the Mac, a DualSense and an XInput pad on
// Windows: "rumble works but I can't bind any controls"): a pad that rumbles
// is taken exclusive and foreground (cooperative level 5, as zInput asks for
// a force-feedback stick). Refused at the start because the window had not
// the focus yet, or taken away at a focus loss, it read "not acquired" for
// good: zInput takes it again only on "input lost" (0x0051dc20). Here the
// pad is refused, then the focus comes; then a focus loss and its return;
// each time a button reaches zInput.
namespace {
bool g_pad16_focus = false;
}
TEST(sdl_input_issue16_a_rumble_pad_comes_back_with_the_focus) {
  EXPECT(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD));
  SDL_VirtualJoystickDesc d;
  SDL_INIT_INTERFACE(&d);
  d.type = SDL_JOYSTICK_TYPE_GAMEPAD, d.naxes = SDL_GAMEPAD_AXIS_COUNT, d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
  d.name = "mw3 issue16 pad";
  d.Rumble = [](void*, Uint16, Uint16) { return true; };
  const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
  SDL_Joystick* v = SDL_OpenJoystick(id);
  {
    sdlfe::SdlInput in;
    in.has_focus = [] { return g_pad16_focus; };
    g_pad16_focus = false;
    zin::State& s = zin::state();
    platform::Input* was = s.di;
    s.di = &in;
    s.started = 1, s.joy_flags = 0, s.joy_users = 0, s.joy_wanted = 0, s.joy_arrived = false;
    s.joy_flags = zin::joy_init(0) != 0 ? 1 : 0;
    zin::joy_use();
    EXPECT(zin::joy_present() && zin::force_feedback() != 0);
    auto press = [&](int frames_after) {  // button 1 (south) pressed, read after `frames_after` polls
      for (int i = 0; i < frames_after; ++i) zin::poll(false);
      SDL_SetJoystickVirtualButton(v, SDL_GAMEPAD_BUTTON_SOUTH, true);
      SDL_UpdateJoysticks();
      zin::poll(false);
      const int32_t b = zin::joy_wait_button(false);
      SDL_SetJoystickVirtualButton(v, SDL_GAMEPAD_BUTTON_SOUTH, false);
      SDL_UpdateJoysticks();
      zin::poll(false);
      return b;
    };
    const int32_t unfocused = press(2);
    g_pad16_focus = true;
    const int32_t focused = press(2);
    SDL_Event ev{};
    ev.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    in.on_event(ev);
    g_pad16_focus = false;
    const int32_t away = press(2);
    g_pad16_focus = true;
    ev.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    in.on_event(ev);
    const int32_t back = press(2);
    std::printf("  issue 16 pad: unfocused %d, focus came %d, away %d, back %d\n", unfocused, focused, away, back);
    EXPECT(unfocused == 0 && focused == 1 && away == 0 && back == 1);
    zin::joy_close();
    s.di = was;
    s.started = 0, s.joy_flags = 0, s.joy_users = 0;
  }
  SDL_CloseJoystick(v);
  SDL_DetachVirtualJoystick(id);
}

// Force feedback as rumble (FIX (A), sdl_force.h): the shipped force_eff.ifr
// read as IFORCE2 reads it (18 records), the exe's names found with '_' for
// ' ' ("i_fall" names nothing), a compound as its parts; a part on the slow
// or the fast motor by its kind and period, at Magnitude x gain, for its
// Duration; on SDL's virtual stick, whose Rumble the device drives.
namespace {
struct Rumbled {
  int calls = 0;
  uint16_t low = 0, high = 0;
} g_rumbled;
uint64_t g_ms = 1000;
}  // namespace
TEST(sdl_force_device_plays_the_ifr_effects_as_rumble) {
  if (!std::filesystem::exists(std::string(MW3_GAME_DIR) + "/force_eff.ifr")) return;
  EXPECT(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD));
  SDL_VirtualJoystickDesc d;
  SDL_INIT_INTERFACE(&d);
  d.type = SDL_JOYSTICK_TYPE_GAMEPAD, d.naxes = SDL_GAMEPAD_AXIS_COUNT, d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
  d.name = "mw3 rumble pad";
  d.Rumble = [](void*, Uint16 low, Uint16 high) {
    ++g_rumbled.calls, g_rumbled.low = low, g_rumbled.high = high;
    return true;
  };
  const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
  SDL_Joystick* j = SDL_OpenJoystick(id);
  {
    sdlfe::SdlInput in;
    EXPECT(in.open(platform::Input::kJoystick));
    uint32_t flags = 0, axes = 0;
    in.joystick_caps(&flags, &axes);
    EXPECT(flags & 0x100);  // DIDC_FORCEFEEDBACK: it rumbles
    const zutl::Mounts kept = zutl::mounts();
    zutl::mounts() = zutl::Mounts{};
    zutl::mount(MW3_GAME_DIR);
    sdlfe::SdlForceDevice dev([&in] { return in.joystick(); });
    dev.now_ms = [] { return g_ms; };
    EXPECT(dev.load("force_eff.ifr"));
    std::vector<uint8_t> raw;
    {
      std::FILE* f = std::fopen((std::string(MW3_GAME_DIR) + "/force_eff.ifr").c_str(), "rb");
      uint8_t b[4096];
      for (size_t n; f && (n = std::fread(b, 1, sizeof b, f)) > 0;) raw.insert(raw.end(), b, b + n);
      if (f) std::fclose(f);
    }
    std::vector<sdlfe::SdlForceDevice::Record> recs;
    EXPECT(sdlfe::SdlForceDevice::parse(raw, &recs) && recs.size() == 18);
    const auto recoil = dev.create("Recoil"), spin = dev.create("Spin_Move"), jets = dev.create("jets1");
    const auto buzz = dev.create("laser_buzz"), fall = dev.create("i_fall"), spring = dev.create("Spring");
    std::printf("  parts: Recoil %zu, Spin_Move %zu, jets1 %zu, laser_buzz %zu, i_fall %zu, Spring %zu\n", recoil.size(),
                spin.size(), jets.size(), buzz.size(), fall.size(), spring.size());
    EXPECT(recoil.size() == 1 && spin.size() == 2 && jets.size() == 1 && buzz.size() == 1 && fall.empty() &&
           spring.size() == 1);
    // The fall's effect as the file names it (FIX (bug), force_feedback.cpp). 1.0's file has
    // one of that name too: its landing bump.
    EXPECT(dev.create("impact_fall").size() == 1);
    // Recoil (a vector force, 9874) at gain 60: the slow motor, 200 ms.
    g_rumbled = {};
    dev.set_gain(recoil[0], 6000);
    dev.start(recoil[0]);
    sdlfe::SdlForceDevice::Rumble r = dev.last();
    std::printf("  Recoil: low %u high %u for %u ms (the stick asked %d time(s): %u %u)\n", r.low, r.high, r.ms,
                g_rumbled.calls, g_rumbled.low, g_rumbled.high);
    EXPECT(r.low == 9874u * 6000 / 10000 * 0xffff / 10000 && r.high == 0 && r.ms == 200);
    EXPECT(g_rumbled.calls >= 1 && g_rumbled.low == r.low);
    // laser_buzz (periodic, 50 ms period, 5000) at full gain: the fast motor
    // with it; then 300 ms on, both over: nothing.
    dev.set_gain(buzz[0], 10000);
    dev.start(buzz[0]);
    r = dev.last();
    EXPECT(r.low > 0 && r.high == 5000u * 0xffff / 10000 && r.ms == 200);
    g_ms += 300;
    dev.stop(spin[0]);  // any change looks again
    r = dev.last();
    EXPECT(r.low == 0 && r.high == 0 && r.ms == 0);
    // jets1 (infinite): on until stopped; the Spring (a condition) never rumbles.
    dev.start(spring[0]);
    EXPECT(dev.last().low == 0 && dev.last().high == 0);
    dev.start(jets[0]);
    EXPECT(dev.last().high > 0 && dev.last().ms == 0xffffffffu);
    g_ms += 60000;
    dev.stop(spring[0]);
    EXPECT(dev.last().high > 0);
    dev.stop(jets[0]);
    EXPECT(dev.last().high == 0 && dev.last().low == 0);
    zutl::mounts() = kept;
    in.close(platform::Input::kJoystick);
  }
  SDL_CloseJoystick(j);
  SDL_DetachVirtualJoystick(id);
}

// Ours (issue #22): RUMBLE off plays no effect at all, and switching it off stops one that is playing (the pad
// told 0 at once); on again, what is still playing comes back.
TEST(sdl_force_device_rumble_switch_off_plays_nothing) {
  if (!std::filesystem::exists(std::string(MW3_GAME_DIR) + "/force_eff.ifr")) return;
  EXPECT(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD));
  SDL_VirtualJoystickDesc d;
  SDL_INIT_INTERFACE(&d);
  d.type = SDL_JOYSTICK_TYPE_GAMEPAD, d.naxes = SDL_GAMEPAD_AXIS_COUNT, d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
  d.name = "mw3 rumble switch pad";
  d.Rumble = [](void*, Uint16 low, Uint16 high) {
    ++g_rumbled.calls, g_rumbled.low = low, g_rumbled.high = high;
    return true;
  };
  const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
  SDL_Joystick* j = SDL_OpenJoystick(id);
  const bool was = upgrades::rumble::on();
  {
    sdlfe::SdlInput in;
    EXPECT(in.open(platform::Input::kJoystick));
    const zutl::Mounts kept = zutl::mounts();
    zutl::mounts() = zutl::Mounts{};
    zutl::mount(MW3_GAME_DIR);
    sdlfe::SdlForceDevice dev([&in] { return in.joystick(); });
    dev.now_ms = [] { return g_ms; };
    EXPECT(dev.load("force_eff.ifr"));
    upgrades::rumble::set(true);
    upgrades::rumble::changed() = [&dev] { dev.refresh(); };
    const auto jets = dev.create("jets1"), recoil = dev.create("Recoil");
    EXPECT(jets.size() == 1 && recoil.size() == 1);
    g_rumbled = {};
    dev.start(jets[0]);  // infinite: on until stopped
    const uint16_t jets_high = dev.last().high;
    EXPECT(jets_high > 0 && g_rumbled.high == jets_high);
    upgrades::rumble::set(false);  // the options' ACCEPT with RUMBLE off: stopped at once
    sdlfe::SdlForceDevice::Rumble r = dev.last();
    std::printf("  off: low %u high %u ms %u, the pad told %u %u\n", r.low, r.high, r.ms, g_rumbled.low, g_rumbled.high);
    EXPECT(r.low == 0 && r.high == 0 && r.ms == 0 && g_rumbled.low == 0 && g_rumbled.high == 0);
    dev.set_gain(recoil[0], 10000);
    dev.start(recoil[0]);  // a new effect while off: nothing
    EXPECT(dev.last().low == 0 && dev.last().high == 0 && g_rumbled.low == 0 && g_rumbled.high == 0);
    g_ms += 1000;  // the recoil over; the jets still on
    upgrades::rumble::set(true);  // on again: the jets come back, the recoil does not
    r = dev.last();
    std::printf("  on again: low %u high %u ms %u\n", r.low, r.high, r.ms);
    EXPECT(r.high == jets_high && r.low == 0 && r.ms == 0xffffffffu && g_rumbled.high == jets_high);
    dev.stop(jets[0]);
    EXPECT(dev.last().high == 0 && dev.last().low == 0);
    upgrades::rumble::changed() = nullptr;
    zutl::mounts() = kept;
    in.close(platform::Input::kJoystick);
  }
  upgrades::rumble::set(was);
  SDL_CloseJoystick(j);
  SDL_DetachVirtualJoystick(id);
}

TEST(sdl_input_keyboard_buffers_like_getdevicedata) {
  sdlfe::SdlInput in;
  platform::KeyEvent ev[200];
  uint32_t n = 200;
  EXPECT(in.keyboard_data(ev, &n) == platform::Input::kNotAcquired && n == 0);
  EXPECT(in.open(platform::Input::kKeyboard) && in.acquire(platform::Input::kKeyboard) == 0);
  in.on_event(key(SDL_SCANCODE_W, true));
  in.on_event(key(SDL_SCANCODE_W, true, true));  // auto-repeat: not a new press
  in.on_event(key(SDL_SCANCODE_W, false));
  in.on_event(key(SDL_SCANCODE_F20, true));        // no DIK code: dropped
  n = 1;
  EXPECT(in.keyboard_data(ev, &n) == 0 && n == 1 && ev[0].ofs == 0x11 && ev[0].data == 0x80);
  n = 200;
  EXPECT(in.keyboard_data(ev, &n) == 0 && n == 1 && ev[0].ofs == 0x11 && ev[0].data == 0);
  // 0x80 events fit; the rest overflow, as with DIPROP_BUFFERSIZE 0x80.
  for (int i = 0; i < 70; ++i) in.on_event(key(SDL_SCANCODE_A, true)), in.on_event(key(SDL_SCANCODE_A, false));
  n = 200;
  EXPECT(in.keyboard_data(ev, &n) == platform::Input::kBufferOverflow && n == 0x80);
  EXPECT(ev[0].sequence < ev[1].sequence);
  in.unacquire(platform::Input::kKeyboard);
  in.on_event(key(SDL_SCANCODE_A, true));
  EXPECT(in.key_down(0x1e));  // the held state follows even when not acquired
  in.acquire(platform::Input::kKeyboard);
  n = 200;
  EXPECT(in.keyboard_data(ev, &n) == 0 && n == 0);
}

TEST(sdl_input_mouse_counts_relative_motion) {
  sdlfe::SdlInput in;
  EXPECT(in.open(platform::Input::kMouse) && in.acquire(platform::Input::kMouse) == 0);
  SDL_Event m{};
  m.type = SDL_EVENT_MOUSE_MOTION;
  m.motion.xrel = 2.5f, m.motion.yrel = -1.0f, m.motion.x = 100, m.motion.y = 50;
  in.on_event(m);
  in.on_event(m);
  SDL_Event b{};
  b.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
  b.button.button = SDL_BUTTON_RIGHT;
  in.on_event(b);
  platform::MouseState s;
  EXPECT(in.mouse_state(&s) == 0 && s.x == 5 && s.y == -2 && s.buttons[1] == 0x80 && s.buttons[0] == 0);
  EXPECT(in.mouse_state(&s) == 0 && s.x == 0 && s.y == 0);  // counts since the last read
  EXPECT(in.mouse_buttons == 2);
  in.unacquire(platform::Input::kMouse);
  EXPECT(in.mouse_state(&s) == platform::Input::kNotAcquired);
}

// FIX (A), playtest W4 (sdl_focus.h; docs/input.md, The focus is checked): the window's real focus is asked,
// so a game that comes up without it (the launcher still in front) does not hold a mouse that gives no motion:
// a foreground device is not acquired and the mouse not taken until the focus is really the window's, whatever
// events came; then it is taken with no event at all. A held mouse that has given no motion is let go and taken
// again at a key or button press, at most once a second and eight times, and never once motion has come.
TEST(sdl_input_mouse_waits_for_the_real_focus_and_heals) {
  bool focus = false;
  uint64_t t = 1000000000ull;
  auto make = [&](sdlfe::SdlInput& in, uint32_t coop) {
    in.has_focus = [&] { return focus; };
    in.now_ns = [&] { return t; };
    in.set_cooperative_level(platform::Input::kMouse, coop);
    return in.open(platform::Input::kMouse);
  };
  SDL_Event gained{}, key{}, button{}, motion{};
  gained.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
  key.type = SDL_EVENT_KEY_DOWN, key.key.scancode = SDL_SCANCODE_ESCAPE;
  button.type = SDL_EVENT_MOUSE_BUTTON_DOWN, button.button.button = SDL_BUTTON_LEFT;
  motion.type = SDL_EVENT_MOUSE_MOTION, motion.motion.xrel = 3.0f;
  platform::MouseState s;
  {  // exclusive and foreground (DISCL_EXCLUSIVE | DISCL_FOREGROUND): not acquired without the focus
    sdlfe::SdlInput in;
    EXPECT(make(in, 5));
    EXPECT(in.acquire(platform::Input::kMouse) == platform::Input::kNotAcquired && !in.captured() && !in.focused());
    in.on_event(gained);  // an event while the window is not really in front: not believed
    EXPECT(in.acquire(platform::Input::kMouse) == platform::Input::kNotAcquired && !in.captured());
    focus = true;  // really ours now, and no event says so
    EXPECT(in.acquire(platform::Input::kMouse) == 0 && in.captured() && in.focused());
    focus = false;  // and gone with no event: let go, the device lost as at a real loss
    EXPECT(in.mouse_state(&s) == platform::Input::kInputLost && !in.captured());
  }
  {  // exclusive, not foreground: acquired, the mouse taken only with the focus
    sdlfe::SdlInput in;
    focus = false;
    EXPECT(make(in, 1));
    EXPECT(in.acquire(platform::Input::kMouse) == 0 && !in.captured());
    EXPECT(in.mouse_state(&s) == 0 && !in.captured());
    focus = true;
    EXPECT(in.mouse_state(&s) == 0 && in.captured() && in.heals() == 0);
    // No motion yet: a key press in the first three seconds is left alone (a key held as a mission starts);
    // after them it lets go and takes again; once a second; a button press at any time.
    in.on_event(key);
    EXPECT(in.heals() == 0);
    t += sdlfe::SdlInput::kQuietNs;
    in.on_event(key);
    EXPECT(in.heals() == 1 && in.captured());
    in.on_event(key);
    EXPECT(in.heals() == 1);
    t += sdlfe::SdlInput::kHealGapNs;
    in.on_event(button);
    EXPECT(in.heals() == 2);
    // The game sees the press as ever.
    EXPECT(in.mouse_state(&s) == 0 && s.buttons[0] == 0x80);
    // Motion came: it works, nothing more is done.
    in.on_event(motion);
    t += sdlfe::SdlInput::kHealGapNs;
    in.on_event(key);
    EXPECT(in.heals() == 2 && in.mouse_state(&s) == 0 && s.x == 3);
  }
  {  // never more than kHeals a capture; a new capture starts again
    sdlfe::SdlInput in;
    focus = true;
    EXPECT(make(in, 1) && in.acquire(platform::Input::kMouse) == 0 && in.captured());
    in.on_event(button);  // a button at once
    EXPECT(in.heals() == 1);
    for (int i = 0; i < 20; ++i) t += sdlfe::SdlInput::kHealGapNs, in.on_event(key);
    EXPECT(in.heals() == sdlfe::SdlInput::kHeals);
    in.unacquire(platform::Input::kMouse);
    EXPECT(!in.captured() && in.acquire(platform::Input::kMouse) == 0 && in.captured());
    t += sdlfe::SdlInput::kHealGapNs, in.on_event(button);
    EXPECT(in.heals() == sdlfe::SdlInput::kHeals + 1);
  }
  {  // SDL shown a window it has not noted: once a second, kNudges times running, whatever has_focus says
    sdlfe::SdlInput in;
    focus = true;  // the system's word taken (FocusWatch's two seconds)
    int asked = 0;
    in.nudge_focus = [&] { return ++asked, true; };
    EXPECT(make(in, 1) && in.acquire(platform::Input::kMouse) == 0 && asked == 1);
    EXPECT(in.mouse_state(&s) == 0 && asked == 1);  // not twice in a second
    for (int i = 0; i < 30; ++i) t += sdlfe::SdlInput::kHealGapNs, in.mouse_state(&s);
    EXPECT(asked == sdlfe::SdlInput::kNudges);
  }
  {  // no probe (tests, a hidden window): SDL's events alone, focused from the start, and no heal without a capture
    sdlfe::SdlInput in;
    in.set_cooperative_level(platform::Input::kMouse, 5);
    EXPECT(in.open(platform::Input::kMouse) && in.acquire(platform::Input::kMouse) == 0 && in.captured());
    in.unacquire(platform::Input::kMouse);
    in.on_event(key);
    EXPECT(in.heals() == 0);
  }
}

// Ours, for playing fullscreen (FIX (A)): Alt+Enter toggles and the game never
// sees that Enter; a captured mouse moves at the desktop's speed at any
// screen size (the system pointer's motion over the frame); leaving the window lets go of
// what was held, and the game's sounds play on silent.
TEST(sdl_fullscreen_keys_focus_and_mickeys) {
  sdlfe::SdlInput in;
  in.set_cooperative_level(platform::Input::kKeyboard, 10);
  EXPECT(in.open(platform::Input::kKeyboard) && in.acquire(platform::Input::kKeyboard) == 0);
  sdlfe::SdlPump pump(&in, nullptr);
  int toggles = 0, focus_lost = 0;
  pump.toggle_fullscreen = [&] { ++toggles; };
  pump.focus_changed = [&](bool on) { focus_lost += !on; };
  auto key = [&](bool down, SDL_Keymod mod, bool repeat = false) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = SDL_SCANCODE_RETURN, e.key.mod = mod, e.key.repeat = repeat;
    pump.handle(e);
  };
  key(true, SDL_KMOD_LALT);
  key(true, SDL_KMOD_LALT, true);  // held: no second toggle
  key(false, SDL_KMOD_NONE);       // Alt let go first: the Enter's release goes too
  platform::KeyEvent k[8];
  uint32_t n = 8;
  in.keyboard_data(k, &n);
  EXPECT(toggles == 1 && n == 0);
  key(true, SDL_KMOD_NONE);  // a plain Enter is the game's
  key(false, SDL_KMOD_NONE);
  n = 8;
  in.keyboard_data(k, &n);
  EXPECT(toggles == 1 && n == 2 && k[0].ofs == 0x1c && k[0].data == 0x80 && k[1].data == 0);

  // The mouse as the game holds it (DISCL_EXCLUSIVE | DISCL_FOREGROUND):
  // FIX (A), a desktop pixel of the system pointer's motion is a frame
  // pixel's share of the screen (docs/input.md, The mouse's speed), as
  // DDrawCompat's default moves the original's. The cursor (and the aim, the
  // same counts) crosses the same share of the screen in a 640x480 window
  // and full screen at 3840x2160, the frame pillarboxed there (2880 wide).
  sdlfe::FrameShape shape{640, 480, true};
  in.shape = &shape;
  int win_w = 640, win_h = 480;
  in.window_size = [&](int* w, int* h) { *w = win_w, *h = win_h; };
  in.set_cooperative_level(platform::Input::kMouse, 5);
  EXPECT(in.open(platform::Input::kMouse) && in.acquire(platform::Input::kMouse) == 0 && in.captured());
  const char* scaled = SDL_GetHint(SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE);  // the system's speed, not raw counts
  EXPECT(scaled && std::strcmp(scaled, "1") == 0);
  SDL_Event m{};
  m.type = SDL_EVENT_MOUSE_MOTION;
  m.motion.xrel = 96, m.motion.yrel = -48;
  pump.handle(m);
  SDL_Event b{};
  b.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
  b.button.button = SDL_BUTTON_LEFT;
  pump.handle(b);
  platform::MouseState ms;
  EXPECT(in.mouse_state(&ms) == 0 && ms.x == 96 && ms.y == -48 && ms.buttons[0] == 0x80);
  win_w = 3840, win_h = 2160;
  m.motion.xrel = 432, m.motion.yrel = -216;  // the same share of the frame: 96 x 2880 / 640
  pump.handle(m);
  EXPECT(in.mouse_state(&ms) == 0 && ms.x == 96 && ms.y == -48);
  for (int i = 0; i < 10; ++i) {  // slow motion is not lost: the fractions carry
    m.motion.xrel = 1, m.motion.yrel = 0;
    pump.handle(m);
  }
  EXPECT(in.mouse_state(&ms) == 0 && ms.x == 2);
  // Stretched (no any_resolution): the window's width over the game's 640.
  shape.fit = false;
  m.motion.xrel = 600, m.motion.yrel = 0;
  pump.handle(m);
  EXPECT(in.mouse_state(&ms) == 0 && ms.x == 100);
  shape.fit = true;
  win_w = 640, win_h = 480;
  pump.handle(b);  // held down when the player switches away; let go outside
  SDL_Event f{};
  f.type = SDL_EVENT_WINDOW_FOCUS_LOST;
  pump.handle(f);
  EXPECT(focus_lost == 1 && !in.captured() && in.mouse_state(&ms) == platform::Input::kInputLost);
  f.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
  pump.handle(f);
  EXPECT(in.acquire(platform::Input::kMouse) == 0);
  EXPECT(in.mouse_state(&ms) == 0 && ms.buttons[0] == 0 && in.mouse_buttons == 0);  // not stuck down

  // A buffer the game made (no DSBCAPS_GLOBALFOCUS) is silent without the
  // focus and plays on meanwhile; one with it is heard.
  sdlfe::SdlSoundOutput out;
  platform::WaveFormat wf{1, 1, 44100, 88200, 2, 16};
  std::vector<int16_t> pcm(64, 16384);
  platform::SoundBuffer quiet = 0, global = 0;
  EXPECT(out.create_buffer({0x80, 128, &wf}, &quiet) == 0 && out.create_buffer({0x8080, 128, &wf}, &global) == 0);
  for (platform::SoundBuffer sb : {quiet, global}) {
    void *p1 = nullptr, *p2 = nullptr;
    uint32_t n1 = 0, n2 = 0;
    out.lock(sb, 0, 128, &p1, &n1, &p2, &n2);
    std::memcpy(p1, pcm.data(), n1);
    out.unlock(sb, p1, n1, p2, n2);
  }
  float mix[16] = {};
  out.play(quiet, 0);
  out.mix(mix, 8);
  EXPECT(mix[0] > 0.4f);
  out.set_focused(false);
  std::fill(std::begin(mix), std::end(mix), 0.0f);
  out.mix(mix, 8);
  uint32_t at = 0;
  out.get_current_position(quiet, &at, nullptr);
  EXPECT(mix[0] == 0.0f && mix[15] == 0.0f && at == 32);  // 16 frames played, 8 of them silent
  out.play(global, 0);
  out.mix(mix, 8);
  EXPECT(mix[0] > 0.4f);
}

// A test's hidden window and its graphics device. False, with why: no device here. That fails the test unless the video
// driver is SDL's dummy one, which has none (BT-242).
bool test_window(sdlfe::SdlWindow& w) {
  if (w.init(true)) return true;
  const std::string why = SDL_GetError(), driver = SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "none";
  std::printf("  no graphics device (video driver %s: %s): skipped\n", driver.c_str(), why.c_str());
  EXPECT(driver == "dummy");
  return false;
}

// FIX (A), the mouse in a window (sdl_input.h, docs/input.md): the menus
// never capture and put zInput's mouse at the cursor; a mission captures;
// Ctrl+Alt alone lets go (the game then sees no motion or buttons), a click
// inside takes it back unseen; the pause lets go and its end takes it back;
// the focus lost lets go until a click. Fullscreen holds it as before.
// Playtest W19: "the mouse cursor sits in the centre of the screen" in a
// fullscreen mission, the aim working. SdlInput asked SDL for the relative
// mouse only when its own flag changed; one SDL refused or let go was never
// asked for again, so the system's cursor showed where the game puts it each
// frame (SetCursorPos, the centre) while the motion still aimed. Each read
// now asks SDL for its state: held means relative and no cursor, in the
// menus too (the game draws its own); let go in a window, the cursor shows.
TEST(sdl_held_mouse_keeps_the_cursor_hidden) {
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return;
  sdlfe::SdlWindow w;
  if (!test_window(w)) return;
  w.create("mw3 cursor test", 640, 480);
  sdlfe::SdlInput in;
  sdlfe::SdlPump pump(&in, nullptr);
  in.window = w.sdl();
  bool windowed = false, mission = true;
  in.windowed = [&] { return windowed; };
  in.in_mission = [&] { return mission; };
  in.set_cooperative_level(platform::Input::kMouse, 5);
  EXPECT(in.open(platform::Input::kMouse) && in.acquire(platform::Input::kMouse) == 0);
  platform::MouseState ms;
  in.mouse_state(&ms);
  if (!SDL_GetWindowRelativeMouseMode(w.sdl())) {
    std::printf("no relative mouse for a hidden window here: not checked\n");
    return;
  }
  EXPECT(in.captured() && !SDL_CursorVisible());
  // Fullscreen, a mission: SDL lets go behind SdlInput's back.
  SDL_SetWindowRelativeMouseMode(w.sdl(), false);
  SDL_ShowCursor();
  in.mouse_state(&ms);
  std::printf("after SDL let go: relative %d, cursor %d\n", SDL_GetWindowRelativeMouseMode(w.sdl()), SDL_CursorVisible());
  EXPECT(SDL_GetWindowRelativeMouseMode(w.sdl()) && !SDL_CursorVisible());
  // Fullscreen menus: still held, no system cursor.
  mission = false;
  in.mouse_state(&ms);
  EXPECT(in.captured() && !SDL_CursorVisible());
  // A window, a mission, the focus lost: let go, the system's cursor shown.
  windowed = true, mission = true;
  SDL_Event f{};
  f.type = SDL_EVENT_WINDOW_FOCUS_LOST;
  pump.handle(f);
  EXPECT(!in.captured() && !SDL_GetWindowRelativeMouseMode(w.sdl()) && SDL_CursorVisible());
  SDL_ShowCursor();
}

// Playtest W30: "as soon as it started, a bunch of lasers fired ... I
// hadn't fired anything" (c2m3, from the briefing's LAUNCH). A click from
// the screen before the mission, still latched or still held, read as the
// mission's first fire. Into the mission, a latched press is dropped and a
// held button is the game's only after it is let go; the next click fires.
TEST(sdl_mission_start_drops_the_launch_click) {
  sdlfe::SdlInput in;
  sdlfe::SdlPump pump(&in, nullptr);
  bool mission = false;
  in.windowed = [] { return false; };
  in.in_mission = [&] { return mission; };
  in.set_cooperative_level(platform::Input::kMouse, 5);
  EXPECT(in.open(platform::Input::kMouse) && in.acquire(platform::Input::kMouse) == 0);
  platform::MouseState ms;
  auto button = [&](bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.button = SDL_BUTTON_LEFT;
    pump.handle(e);
  };
  // A click on LAUNCH within one frame: latched, unread.
  button(true), button(false);
  mission = true;
  EXPECT(in.mouse_state(&ms) == 0 && !ms.buttons[0]);
  // LAUNCH pressed and still held as the mission starts.
  mission = false;
  in.mouse_state(&ms);
  button(true);
  mission = true;
  EXPECT(in.mouse_state(&ms) == 0 && !ms.buttons[0]);
  EXPECT(in.mouse_state(&ms) == 0 && !ms.buttons[0]);
  button(false);
  EXPECT(in.mouse_state(&ms) == 0 && !ms.buttons[0]);
  button(true);  // the next click is the game's
  EXPECT(in.mouse_state(&ms) == 0 && ms.buttons[0]);
  button(false);
}

// Issue #15 ("it's stuck at the middle and had to move it very far, only then
// the reticle respond"): the mission's mouse line in mw3.log says how much
// motion SDL gave, how many counts reached zInput and how many were left after
// MOUSE SENSITIVITY. Slow motion here (0.4 px an event, every event under a
// pixel, a 1280-wide window: half a count each, sensitivity 0.5) is all kept.
TEST(sdl_issue15_mission_mouse_line_counts_slow_motion) {
  sdlfe::SdlInput in;
  sdlfe::SdlPump pump(&in, nullptr);
  bool mission = false;
  in.windowed = [] { return false; };
  in.in_mission = [&] { return mission; };
  in.window_size = [](int* w, int* h) { *w = 1280, *h = 960; };
  in.set_cooperative_level(platform::Input::kMouse, 5);
  EXPECT(in.open(platform::Input::kMouse) && in.acquire(platform::Input::kMouse) == 0);
  zin::State& z = zin::state();
  platform::Input* const di_was = z.di;
  const bool open_was = z.mouse_open;
  const uint32_t acq_was = z.mouse_acquired;
  const float ax = z.accel_x, ay = z.accel_y;
  const int32_t sw = z.width, sh = z.height;
  z.di = &in, z.mouse_open = true, z.mouse_acquired = 1, z.accel_x = z.accel_y = 0.5f, z.frac_x = z.frac_y = 0.0f;
  zin::mouse_set_screen(640, 480);
  platform::MouseState ms;
  in.mouse_state(&ms);
  mission = true;
  zin::mouse_read(false);  // the mission's first frame
  for (int i = 0; i < 400; ++i) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.xrel = 0.4f;
    pump.handle(e);
    zin::mouse_read(false);
  }
  mission = false;
  z.accel_x = z.accel_y = 1.3f;  // CoreState::leave's, before the line
  in.mouse_state(&ms);  // out of the mission: the line is said
  const sdlfe::SdlInput::MotionStats& st = in.motion_stats();
  const double moved = z.moved - st.moved_at_start;
  std::printf("  issue 15: %llu events (%llu under a pixel), %.1f px, %.0f counts, %.0f after the sensitivity\n",
              static_cast<unsigned long long>(st.events), static_cast<unsigned long long>(st.small), st.sdl, st.counts, moved);
  EXPECT(st.events == 400 && st.small == 400);
  EXPECT(std::fabs(st.sdl - 160.0) < 0.01);
  EXPECT(std::fabs(st.counts - 80.0) <= 1.0);  // 400 x 0.4 x 640 / 1280
  EXPECT(std::fabs(moved - 40.0) <= 1.0);      // x 0.5
  EXPECT(st.accel_x == 0.5f && st.accel_y == 0.5f);  // the mission's own in the line, not the menus' 1.3
  z.di = di_was, z.mouse_open = open_was, z.mouse_acquired = acq_was, z.accel_x = ax, z.accel_y = ay;
  z.frac_x = z.frac_y = 0.0f;
  if (sw > 0 && sh > 0) zin::mouse_set_screen(sw, sh);
}

// Issue #10, PRECISE MOUSE (2026-11-28; input.md section 15): a slow diagonal, 0.3 px right and 0.1 px down an
// event on a 1280-wide window (0.15 and 0.05 counts a read, sensitivity 0.5). On, every read moves the aim along the
// diagonal (3 to 1) and the reads add up to the whole motion; the pointer (view 2's place) moves each read. Off, the
// original's: the same whole counts, the scaled motion and place from them (whole-pixel steps, one axis at a time).
TEST(sdl_issue10_precise_mouse_slow_diagonal) {
  struct Run {
    std::vector<int32_t> dx, dy;
    std::vector<float> fdx, fdy, fx;
    bool original = true;  // fdx, fdy, fx as the original makes them from the whole counts
  };
  auto run = [](bool precise, bool fixed) {
    Run r;
    sdlfe::SdlInput in;
    sdlfe::SdlPump pump(&in, nullptr);
    bool mission = false;
    in.windowed = [] { return false; };
    in.in_mission = [&] { return mission; };
    in.window_size = [](int* w, int* h) { *w = 1280, *h = 960; };
    in.set_cooperative_level(platform::Input::kMouse, 5);
    EXPECT(in.open(platform::Input::kMouse) && in.acquire(platform::Input::kMouse) == 0);
    const zfix::Options fix_was = zfix::options();
    zfix::options().fixed = fixed, zfix::options().precise_mouse = precise;
    zin::State& z = zin::state();
    platform::Input* const di_was = z.di;
    const bool open_was = z.mouse_open;
    const uint32_t acq_was = z.mouse_acquired;
    const float ax = z.accel_x, ay = z.accel_y;
    const int32_t sw = z.width, sh = z.height;
    z.di = &in, z.mouse_open = true, z.mouse_acquired = 1, z.accel_x = z.accel_y = 0.5f, z.frac_x = z.frac_y = 0.0f;
    zin::mouse_set_screen(640, 480);
    zin::mouse_centre();
    platform::MouseState ms;
    in.mouse_state(&ms);
    mission = true;
    zin::mouse_read(false);
    for (int i = 0; i < 400; ++i) {
      SDL_Event e{};
      e.type = SDL_EVENT_MOUSE_MOTION;
      e.motion.xrel = 0.3f, e.motion.yrel = 0.1f;
      pump.handle(e);
      zin::mouse_read(false);
      const zin::MouseInfo& m = z.mouse;
      r.dx.push_back(m.dx), r.dy.push_back(m.dy), r.fdx.push_back(m.fdx), r.fdy.push_back(m.fdy), r.fx.push_back(m.fx);
      r.original = r.original && m.fdx == static_cast<float>(m.dx) * z.scale_x &&
                   m.fdy == static_cast<float>(m.dy) * z.scale_y &&
                   m.fx == static_cast<float>(m.x - z.centre_x) * z.scale_x;
    }
    mission = false;
    in.mouse_state(&ms);
    z.di = di_was, z.mouse_open = open_was, z.mouse_acquired = acq_was, z.accel_x = ax, z.accel_y = ay;
    z.frac_x = z.frac_y = 0.0f, z.pos_frac_x = z.pos_frac_y = 0.0f, z.exact = false;
    if (sw > 0 && sh > 0) zin::mouse_set_screen(sw, sh);
    zfix::options() = fix_was;
    return r;
  };
  const Run on = run(true, true), off = run(false, true), probe = run(true, false), plain = run(false, false);
  const float sx = 1.0f / 320, sy = 1.0f / 240;  // mouse_set_screen(640, 480)'s scales
  double sum_x = 0, sum_y = 0;
  bool diagonal = true, pointer_moves = true;
  for (size_t i = 0; i < on.fdx.size(); ++i) {
    sum_x += on.fdx[i] / sx, sum_y += on.fdy[i] / sy;
    diagonal = diagonal && std::fabs(on.fdx[i] / sx - 0.075f) < 1e-4f && std::fabs(on.fdy[i] / sy - 0.025f) < 1e-4f;
    if (i > 0) pointer_moves = pointer_moves && on.fx[i] > on.fx[i - 1];
  }
  size_t off_still = 0, off_one_axis = 0;
  for (size_t i = 0; i < off.fdx.size(); ++i) {
    off_still += off.fdx[i] == 0 && off.fdy[i] == 0;
    off_one_axis += (off.fdx[i] == 0) != (off.fdy[i] == 0);
  }
  std::printf("  precise: every read along the diagonal %d, sums %.2f, %.2f px; pointer moves each read %d\n", diagonal,
              sum_x, sum_y, pointer_moves);
  std::printf("  off: %zu of 400 reads still, %zu on one axis; original %d; probe original %d\n", off_still, off_one_axis,
              off.original, probe.original);
  EXPECT(diagonal && pointer_moves);
  EXPECT(std::fabs(sum_x - 30.0) < 0.05 && std::fabs(sum_y - 10.0) < 0.05);  // 400 x 0.3 x 640/1280 x 0.5
  EXPECT(on.dx == off.dx && on.dy == off.dy);  // the whole counts the original reads, untouched
  EXPECT(!on.original && off.original && probe.original);
  EXPECT(probe.dx == plain.dx && probe.fdx == plain.fdx && probe.fx == plain.fx);  // the probes: the switch unread
  EXPECT(off_still > 200 && off_one_axis > 0);
  int32_t off_x = 0;
  for (const int32_t d : off.dx) off_x += d;
  EXPECT(std::abs(off_x - 30) <= 1);  // the same distance, in whole steps
}

// Issue #15, RAW MOUSE (2026-11-21; input.md section 14): on, a held
// mouse asks SDL for the counts (the system scale hint "0"), off for the
// system's speed ("1"), switched at once. With a raw source (the Mac's
// GCMouse) its counts are the motion and SDL's (the system's curve) dropped;
// while it is silent SDL's are taken past 16 frame pixels, none lost.
TEST(sdl_issue15_raw_mouse) {
  const char* hint_was = SDL_GetHint(SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE);
  const std::string keep = hint_was ? hint_was : "";
  sdlfe::SdlInput in;
  sdlfe::SdlPump pump(&in, nullptr);
  bool raw = true;
  float qx = 0, qy = 0;
  int takes = 0;
  in.windowed = [] { return false; };
  in.in_mission = [] { return true; };
  in.window_size = [](int* w, int* h) { *w = 1280, *h = 960; };  // half a frame pixel a window pixel
  in.raw_mouse = [&] { return raw; };
  in.set_cooperative_level(platform::Input::kMouse, 5);
  EXPECT(in.open(platform::Input::kMouse) && in.acquire(platform::Input::kMouse) == 0);
  platform::MouseState ms;
  auto hint = [] {
    const char* h = SDL_GetHint(SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE);
    return std::string(h ? h : "");
  };
  auto motion = [&](float x, float y) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.xrel = x, e.motion.yrel = y;
    pump.handle(e);
  };
  in.mouse_state(&ms);
  EXPECT(in.captured() && hint() == "0");
  raw = false;
  in.mouse_state(&ms);
  EXPECT(hint() == "1");  // off: the system's speed, at once
  motion(10, -4);
  EXPECT(in.mouse_state(&ms) == 0 && ms.x == 5 && ms.y == -2);  // no source: SDL's
  raw = true;
  in.mouse_state(&ms);
  EXPECT(hint() == "0");
  motion(10, -4);
  EXPECT(in.mouse_state(&ms) == 0 && ms.x == 5 && ms.y == -2);  // on, no source (Windows, Linux): SDL's counts
  in.raw_counts = [&](float* x, float* y) {
    ++takes;
    *x = qx, *y = qy, qx = qy = 0;
    return *x != 0 || *y != 0;
  };
  int sx = 0, sy = 0;
  for (int i = 0; i < 10; ++i) {  // the source's counts; SDL's accelerated motion dropped
    motion(30, 12);
    qx = 4, qy = -2;
    EXPECT(in.mouse_state(&ms) == 0);
    sx += ms.x, sy += ms.y;
  }
  std::printf("  raw source: %d, %d (40 x 0.5, -20 x 0.5)\n", sx, sy);
  EXPECT(sx == 20 && sy == -10);
  sx = sy = 0;
  for (int i = 0; i < 100; ++i) {  // silent (a trackpad): SDL's slow motion, all of it
    motion(0.4f, 0.2f);
    EXPECT(in.mouse_state(&ms) == 0);
    sx += ms.x, sy += ms.y;
  }
  std::printf("  source silent: %d, %d of SDL's 20, 10\n", sx, sy);
  EXPECT(sx >= 19 && sx <= 20 && sy >= 9 && sy <= 10);
  motion(50, 50);
  qx = 6;
  EXPECT(in.mouse_state(&ms) == 0 && ms.x == 3 && ms.y == 0);  // back: SDL's dropped again
  raw = false;
  const int before = takes;
  motion(8, 8);
  EXPECT(in.mouse_state(&ms) == 0 && ms.x == 4 && ms.y == 4 && takes == before);  // off: the source not read
  SDL_SetHint(SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE, hint_was ? keep.c_str() : nullptr);
}

// Playtest (1.1.0): "there's no cursor when I edit [in the] Battlesport editor
// ... I expected to be able to click the buttons." The game editor up in a
// mission lets the mouse go, fullscreen too, and zInput's mouse is put where
// the cursor is; its clicks are the game's. Out of the editor it is held again.
TEST(sdl_editor_frees_the_mouse) {
  sdlfe::SdlInput in;
  sdlfe::SdlPump pump(&in, nullptr);
  bool mission = true, editor = false;
  float cx = -1, cy = -1;
  int puts = 0;
  in.windowed = [] { return false; };
  in.in_mission = [&] { return mission; };
  in.pointer_free = [&] { return editor; };
  in.absolute_cursor = [&](float x, float y) { cx = x, cy = y, ++puts; };
  in.set_cooperative_level(platform::Input::kMouse, 5);
  EXPECT(in.open(platform::Input::kMouse) && in.acquire(platform::Input::kMouse) == 0);
  platform::MouseState ms;
  auto move = [&](float x, float y, float dx, float dy) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = x, e.motion.y = y, e.motion.xrel = dx, e.motion.yrel = dy;
    pump.handle(e);
  };
  auto button = [&](bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.button = SDL_BUTTON_LEFT;
    pump.handle(e);
  };
  // The mission: held, the motion as counts.
  move(300, 200, 7, 5);
  EXPECT(in.mouse_state(&ms) == 0 && in.captured() && !in.pointer_is_free() && ms.x == 7 && ms.y == 5 && puts == 0);
  // The editor up: let go; nothing is put until the mouse moves, then the cursor's point, no counts.
  editor = true;
  EXPECT(in.mouse_state(&ms) == 0 && !in.captured() && in.pointer_is_free() && puts == 0);
  move(100, 230, 9, 9);
  EXPECT(in.mouse_state(&ms) == 0 && puts == 1 && cx == 100 && cy == 230 && ms.x == 0 && ms.y == 0);
  button(true);
  EXPECT(in.mouse_state(&ms) == 0 && ms.buttons[0]);  // The click is the game's (the panel's pick)
  button(false);
  in.mouse_state(&ms);
  // The pause over the editor: not the mission, the menus' rules (fullscreen: held).
  mission = false;
  EXPECT(in.mouse_state(&ms) == 0 && in.captured() && !in.pointer_is_free());
  mission = true;
  EXPECT(in.mouse_state(&ms) == 0 && !in.captured() && in.pointer_is_free());
  // The editor closed: held again, counts again.
  editor = false;
  const int before = puts;
  move(120, 240, 3, -2);
  EXPECT(in.mouse_state(&ms) == 0 && in.captured() && !in.pointer_is_free() && ms.x == 3 && ms.y == -2 && puts == before);
  // In a window, let go by the chord's rule or not, the editor's mouse is never muted.
  bool windowed = true;
  in.windowed = [&] { return windowed; };
  editor = true;
  in.mouse_state(&ms);
  move(50, 112, 1, 1);
  EXPECT(in.mouse_state(&ms) == 0 && !in.captured() && cx == 50 && cy == 112);
  button(true);
  EXPECT(in.mouse_state(&ms) == 0 && ms.buttons[0]);
  button(false);
}

TEST(sdl_window_lets_the_mouse_go) {
  sdlfe::SdlInput in;
  sdlfe::SdlPump pump(&in, nullptr);
  bool windowed = true, mission = false;
  float cx = -1, cy = -1;
  in.windowed = [&] { return windowed; };
  in.in_mission = [&] { return mission; };
  in.absolute_cursor = [&](float x, float y) { cx = x, cy = y; };
  in.set_cooperative_level(platform::Input::kMouse, 5);  // DISCL_EXCLUSIVE | DISCL_FOREGROUND, as zInput
  in.set_cooperative_level(platform::Input::kKeyboard, 10);
  EXPECT(in.open(platform::Input::kKeyboard) && in.acquire(platform::Input::kKeyboard) == 0);
  EXPECT(in.open(platform::Input::kMouse) && in.acquire(platform::Input::kMouse) == 0);
  platform::MouseState ms;
  auto move = [&](float x, float y, float dx, float dy) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = x, e.motion.y = y, e.motion.xrel = dx, e.motion.yrel = dy;
    pump.handle(e);
  };
  auto button = [&](bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.button = SDL_BUTTON_LEFT, e.button.x = in.mouse_x, e.button.y = in.mouse_y;  // where the cursor is
    pump.handle(e);
  };
  auto key = [&](SDL_Scancode sc, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = sc;
    pump.handle(e);
  };
  auto focus = [&](bool on) {
    SDL_Event e{};
    e.type = on ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
    pump.handle(e);
  };
  // 1) The menus: free, absolute; the clicks are the game's.
  EXPECT(in.mouse_state(&ms) == 0 && !in.captured() && cx < 0);  // not moved yet: zInput's place stays
  move(410, 250, 30, 20);
  button(true);
  EXPECT(in.mouse_state(&ms) == 0 && !in.captured() && cx == 410 && cy == 250 && ms.x == 0 && ms.buttons[0]);
  button(false);
  // 2) A mission: held; Ctrl+Alt alone lets go.
  mission = true;
  EXPECT(in.mouse_state(&ms) == 0 && in.captured() && !in.released());
  move(0, 0, 12, -5);
  EXPECT(in.mouse_state(&ms) == 0 && ms.x == 12 && ms.y == -5);
  key(SDL_SCANCODE_LCTRL, true), key(SDL_SCANCODE_LALT, true), key(SDL_SCANCODE_W, true);  // another key between
  key(SDL_SCANCODE_W, false), key(SDL_SCANCODE_LALT, false), key(SDL_SCANCODE_LCTRL, false);
  EXPECT(in.captured() && !in.released());
  key(SDL_SCANCODE_LCTRL, true), key(SDL_SCANCODE_RALT, true), key(SDL_SCANCODE_RALT, false);
  EXPECT(!in.captured() && in.released());
  key(SDL_SCANCODE_LCTRL, false);
  move(500, 300, 40, 40);
  SDL_Event wheel{};
  wheel.type = SDL_EVENT_MOUSE_WHEEL, wheel.wheel.y = 1;
  pump.handle(wheel);
  EXPECT(in.mouse_state(&ms) == 0 && ms.x == 0 && ms.y == 0 && ms.z == 0 && !ms.buttons[0]);
  // A click inside takes it back; the game sees neither its press nor its release.
  button(true);
  EXPECT(in.captured() && !in.released() && in.mouse_state(&ms) == 0 && !ms.buttons[0]);
  button(false);
  EXPECT(in.mouse_state(&ms) == 0 && !ms.buttons[0]);
  button(true);  // the next click is the game's (fire)
  EXPECT(in.mouse_state(&ms) == 0 && ms.buttons[0]);
  button(false);
  // 3) The pause lets go (a menu: absolute); its end takes it back.
  mission = false;
  EXPECT(in.mouse_state(&ms) == 0 && !in.captured());
  move(320, 240, 1, 1);
  EXPECT(in.mouse_state(&ms) == 0 && cx == 320 && cy == 240);
  mission = true;
  EXPECT(in.mouse_state(&ms) == 0 && in.captured());
  // 4) The focus lost lets go; back (ours), a held mission takes it again at
  // once, no click needed. The click that brought it back is not the game's.
  auto focus_at = [&](bool on, uint64_t ms_at) {
    SDL_Event e{};
    e.type = on ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
    e.common.timestamp = ms_at * 1000000ull;
    pump.handle(e);
  };
  auto button_at = [&](bool down, uint64_t ms_at) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.button = SDL_BUTTON_LEFT, e.button.timestamp = ms_at * 1000000ull;
    pump.handle(e);
  };
  focus_at(false, 1000);
  EXPECT(!in.captured() && in.mouse_state(&ms) == platform::Input::kInputLost);
  focus_at(true, 5000);
  EXPECT(in.acquire(platform::Input::kMouse) == 0 && in.captured() && !in.released());
  move(10, 10, 9, 9);
  EXPECT(in.mouse_state(&ms) == 0 && ms.x == 9);  // aims at once
  button_at(true, 5010);  // the activating click (the system's click-through)
  EXPECT(in.mouse_state(&ms) == 0 && !ms.buttons[0]);
  button_at(false, 5100);
  EXPECT(in.mouse_state(&ms) == 0 && !ms.buttons[0]);
  button_at(true, 6000);  // the next is the game's
  EXPECT(in.mouse_state(&ms) == 0 && ms.buttons[0]);
  button_at(false, 6100);
  // Back by Cmd+Tab, no click: the first click after is the game's.
  focus_at(false, 7000), focus_at(true, 8000);
  EXPECT(in.acquire(platform::Input::kMouse) == 0 && in.captured());
  button_at(true, 9000);
  EXPECT(in.mouse_state(&ms) == 0 && ms.buttons[0]);
  button_at(false, 9100);
  in.mouse_state(&ms);
  // Let go by Ctrl+Alt before the focus left: back, it stays let go until a click.
  key(SDL_SCANCODE_LCTRL, true), key(SDL_SCANCODE_LALT, true), key(SDL_SCANCODE_LALT, false), key(SDL_SCANCODE_LCTRL, false);
  EXPECT(!in.captured() && in.released());
  focus_at(false, 10000), focus_at(true, 11000);
  EXPECT(in.acquire(platform::Input::kMouse) == 0 && !in.captured() && in.released());
  button_at(true, 12000);
  EXPECT(in.captured() && in.mouse_state(&ms) == 0 && !ms.buttons[0]);
  button_at(false, 12100);
  // Fullscreen: held in the menus too, Ctrl+Alt does nothing, back from
  // away it is held again at once (as before).
  windowed = false, mission = false;
  EXPECT(in.mouse_state(&ms) == 0 && in.captured());
  mission = true;
  key(SDL_SCANCODE_LCTRL, true), key(SDL_SCANCODE_LALT, true), key(SDL_SCANCODE_LALT, false), key(SDL_SCANCODE_LCTRL, false);
  EXPECT(in.captured() && !in.released());
  focus(false), focus(true);
  EXPECT(in.acquire(platform::Input::kMouse) == 0 && in.captured());
}

// High DPI: the window's coordinates (the mouse's) and its pixels (the frame's
// draw) differ by the density (2 on a Retina Mac; 1 on Windows, where SDL3 is
// per-monitor DPI aware and 150% is only the display's scale). The frame's
// rect is the same fraction of either, so a click lands on the pixel drawn.
TEST(sdl_frame_maps_alike_in_points_and_pixels) {
  const sdlfe::FrameShape shapes[] = {{640, 480, true}, {1280, 720, true}, {640, 480, true, 960, 540}};
  for (const sdlfe::FrameShape& s : shapes)
    for (float density : {1.0f, 1.5f, 2.0f}) {
      const float pw = 2560, ph = 1440, ww = pw / density, wh = ph / density;  // fullscreen, 2560x1440 pixels
      const sdlfe::FitRect rp = sdlfe::fit_rect(pw, ph, s), rw = sdlfe::fit_rect(ww, wh, s);
      for (float fx : {0.0f, 100.5f, static_cast<float>(s.client_w()) - 1}) {
        float wx = 0, wy = 0, px = 0, py = 0;
        sdlfe::frame_to_window(fx, 40.0f, ww, wh, s, &wx, &wy);
        sdlfe::frame_to_window(fx, 40.0f, pw, ph, s, &px, &py);
        EXPECT(std::fabs(wx * density - px) < density + 0.5f && std::fabs(wy * density - py) < density + 0.5f);
      }
      EXPECT(std::fabs(rw.w * density - rp.w) <= density + 0.5f);
    }
}

// The overlay's empty test (performance.md): an unlock whose layer is all key
// draws nothing. Every pixel of every row counts, the row's padding does not.
TEST(sdl_layer_empty_sees_any_drawn_pixel) {
  const uint16_t key = 0xf81f;
  for (int w : {1, 3, 4, 7, 960}) {
    const int pitch_px = w + 3, h = 3;  // three pixels of padding a row
    std::vector<uint16_t> px(static_cast<size_t>(pitch_px) * h, key);
    for (int y = 0; y < h; ++y) px[static_cast<size_t>(y) * pitch_px + w] = 0x1234;  // padding, not the layer
    EXPECT(sdlfe::SdlScreen2D::layer_empty(px.data(), w, h, pitch_px * 2, key));
    for (int at : {0, w - 1, (h - 1) * pitch_px + w - 1, pitch_px + w / 2}) {
      px[static_cast<size_t>(at)] = 0;
      EXPECT(!sdlfe::SdlScreen2D::layer_empty(px.data(), w, h, pitch_px * 2, key));
      px[static_cast<size_t>(at)] = key;
    }
  }
}

// The layer's 16-bit to RGBA8 table (performance.md): every value of both
// formats, each channel widened by repeating its top bits, alpha opaque.
// The 2D layer onto a larger frame (resolution.md step 4, the art's scale):
// sharp bilinear, so at a whole scale every frame pixel is one texel's own
// colour (nearest), a lone texel beside the key keeps its colour (the layer
// is premultiplied), and at 1.5 a texel's first pixel is still its own.
TEST(sdl_layer_scales_sharp) {
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return;
  sdlfe::SdlWindow w;
  if (!test_window(w)) return;
  std::vector<uint16_t> px(640 * 480, 0xf81f);
  for (int y = 100; y < 104; ++y)
    for (int x = 100; x < 104; ++x) px[y * 640 + x] = (x & 1) ? 0xf800 : 0xffff;  // red and white columns
  px[300 * 640 + 300] = 0xffff;                                                 // alone in the key
  auto shot = [&](int fw, int fh, std::vector<uint32_t>* argb) {
    w.create("mw3 layer test", fw, fh);
    w.frame_size(fw, fh, 640, 480);
    sdlfe::SdlScreen2D screen(w.render());
    w.render()->set_viewport(0, 0, fw, fh);
    w.render()->clear(true, 0, 0, 0);
    screen.overlay_16(px.data(), 640, 480, 640 * 2, true, 0xf81f, nullptr, nullptr);
    int rw = 0, rh = 0;
    return w.render()->read_back(argb, &rw, &rh) && rw == fw && rh == fh;
  };
  std::vector<uint32_t> f;
  if (!shot(1280, 960, &f)) return;  // a hidden window of that size (none on a headless runner)
  int mixed = 0;
  for (int y = 200; y < 208; ++y)
    for (int x = 200; x < 208; ++x) mixed += f[y * 1280 + x] != ((x / 2) & 1 ? 0xffff0000u : 0xffffffffu);
  std::printf("layer at 2x: %d of 64 pixels not their texel's; the lone texel %08x\n", mixed, f[600 * 1280 + 600]);
  EXPECT(mixed == 0);
  EXPECT(f[600 * 1280 + 600] == 0xffffffffu && f[601 * 1280 + 601] == 0xffffffffu && f[602 * 1280 + 602] == 0xff000000u);
  EXPECT(shot(960, 720, &f));
  const uint32_t first = f[450 * 960 + 450];
  std::printf("layer at 1.5x: the lone texel's first pixel %08x\n", first);
  EXPECT((first & 0xff) >= 0xf8 && (first >> 8 & 0xff) >= 0xf8 && (first >> 16 & 0xff) >= 0xf8);
}

// Playtest W22: the menus' whole-screen layer (present_16, the pause screen)
// on a 16:9 canvas set the 3D's viewport to the canvas and left it there;
// the mission resumed (the same mode: nothing set it again) drew its
// 1920x1080 frame's top-left 853x480 over the whole window. The 3D's
// viewport is the frame's again after either layer.
TEST(sdl_layers_keep_the_3d_viewport) {
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return;
  sdlfe::SdlWindow w;
  if (!test_window(w)) return;
  w.create("mw3 viewport test", 1920, 1080);
  w.frame_size(1920, 1080, 853, 480);
  sdlfe::SdlScreen2D screen(w.render());
  std::vector<uint16_t> px(853 * 480, 0x1234);
  int v[4] = {};
  auto read = [&] { w.render()->viewport(&v[0], &v[1], &v[2], &v[3]); };
  w.render()->set_viewport(0, 0, 1920, 1080);
  screen.present_16(px.data(), 853, 480, 853 * 2, true);
  read();
  std::printf("after the whole-screen layer: %d %d %d %d\n", v[0], v[1], v[2], v[3]);
  EXPECT(v[0] == 0 && v[1] == 0 && v[2] == 1920 && v[3] == 1080);
  screen.overlay_16(px.data(), 853, 480, 853 * 2, true, 0xf81f, nullptr, nullptr);
  read();
  EXPECT(v[0] == 0 && v[1] == 0 && v[2] == 1920 && v[3] == 1080);
}


// W20 (FIX (A)): FOGCOLOR applies per draw, as in Direct3D. A saturated
// point light (the jump jets' flicker lights) sets the device fog colour for
// its polygons and the world's fog colour is set again for the next fogged
// ones; the GPU layer used the frame's last colour for every fogged draw,
// tinting the whole scene. Two fully fogged quads in red and blue, then green
// set with nothing drawn: red and blue they stay.
TEST(sdl_render3d_fog_colour_is_per_draw) {
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return;
  sdlfe::SdlWindow w;
  if (!test_window(w)) return;
  w.create("mw3 fog test", 640, 480);
  w.frame_size(640, 480, 640, 480);
  platform::Render3D* r = w.render();
  r->set_viewport(0, 0, 640, 480);
  r->clear(true, 0, 0, 0);
  r->begin_scene();
  platform::DrawState st;
  st.fog = true;
  auto quad = [&](float x0, float x1) {
    const uint32_t white = 0xffffffffu, fogged = 0x00000000u;  // specular alpha 0: all fog
    const platform::TLVertex v[4] = {{x0, 100, 0.5f, 1, white, fogged, 0, 0}, {x1, 100, 0.5f, 1, white, fogged, 0, 0},
                                     {x1, 380, 0.5f, 1, white, fogged, 0, 0}, {x0, 380, 0.5f, 1, white, fogged, 0, 0}};
    r->draw(platform::Primitive::kFan, v, 4, st);
  };
  r->set_fog_color(255, 0, 0);
  quad(40, 280);
  r->set_fog_color(0, 0, 255);
  quad(360, 600);
  r->set_fog_color(0, 255, 0);  // the frame's last colour, on no draw
  r->end_scene();
  std::vector<uint32_t> f;
  int rw = 0, rh = 0;
  if (!r->read_back(&f, &rw, &rh) || rw != 640 || rh != 480) return;  // no window here (a headless runner)
  const uint32_t left = f[240 * 640 + 160], right = f[240 * 640 + 480];
  std::printf("fogged quads: left %08x, right %08x\n", left, right);
  EXPECT((left & 0xffffff) == 0xff0000u && (right & 0xffffff) == 0x0000ffu);
}
// Playtest W25: a message box over the lab's (or a mission's) GPU frame at
// 16:9 showed over the 16-bit buffer's 640x480 copy of it, low-res until
// answered. The frame shown is kept at its own size (hold_frame) and put
// back under each of the box's frames (restore_frame): after another frame
// drawn over, the kept one returns pixel for pixel at the frame's size.
TEST(sdl_render_keeps_a_shown_frame) {
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return;
  sdlfe::SdlWindow w;
  if (!test_window(w)) return;
  w.create("mw3 hold test", 1280, 720);
  w.frame_size(1280, 720, 853, 480);
  sdlfe::SdlRender3D* r = w.render();
  auto frame = [&](uint8_t red) {
    r->set_viewport(0, 0, 1280, 720);
    r->clear(true, red, 40, 200);
    r->begin_scene();
    r->end_scene();
    r->present();
  };
  frame(10);
  std::vector<uint32_t> a, b, c;
  int aw = 0, ah = 0, bw = 0, bh = 0, cw = 0, ch = 0;
  if (!r->read_back(&a, &aw, &ah)) return;  // no GPU on this runner
  EXPECT(r->hold_frame());
  frame(250);
  EXPECT(r->read_back(&b, &bw, &bh) && b != a);
  EXPECT(r->restore_frame());
  EXPECT(r->read_back(&c, &cw, &ch));
  std::printf("kept %dx%d, back %dx%d, same %d\n", aw, ah, cw, ch, c == a);
  EXPECT(cw == aw && ch == ah && c == a);
  r->drop_frame();
  EXPECT(!r->restore_frame());
}

// FIX (A), BT-53: a lost graphics device (the probe's fence no longer signalled) is said once, with a reason,
// and nothing is drawn after it: SDL 3.4's next uniform push would read a null (docs/fixes.md).
TEST(sdl_render_stops_drawing_once_the_gpu_is_lost) {
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return;
  sdlfe::SdlWindow w;
  if (!test_window(w)) return;
  w.create("mw3 lost device test", 640, 480);
  w.frame_size(640, 480, 640, 480);
  sdlfe::SdlRender3D* r = w.render();
  auto frame = [&](uint8_t red) {
    r->set_viewport(0, 0, 640, 480);
    r->clear(true, red, 40, 200);
    r->begin_scene();
    r->end_scene();
    r->present();
  };
  int said = 0;
  std::string why;
  r->on_gpu_lost = [&](const std::string& reason) { ++said, why = reason; };
  frame(10);
  std::vector<uint32_t> before, after;
  int bw = 0, bh = 0, aw = 0, ah = 0;
  if (!r->read_back(&before, &bw, &bh)) return;  // no GPU on this runner
  EXPECT(!r->gpu_lost() && said == 0);
  r->query_fence = [](SDL_GPUDevice*, SDL_GPUFence*) { return false; };
  frame(250);
  frame(120);
  EXPECT(r->gpu_lost());
  EXPECT(said == 1 && !why.empty());
  EXPECT(r->read_back(&after, &aw, &ah) && aw == bw && ah == bh);
  std::printf("lost: said %d (%s), frame kept %d\n", said, why.c_str(), after == before);
  EXPECT(after == before);
  r->on_gpu_lost = nullptr;
}

// A mission's colour clear is off (start_mission): a new back buffer, at the first frame or after
// a size change, still starts a defined black where no draw reaches. Metal's undefined memory
// happened to be magenta; anything but the defined colour fails here.
// FIX (bug), 2026-11-04: what no draw covers in a mission takes the fog's colour; black with fog off.
TEST(mission_frame_fill_is_the_fogs_colour) {
  const zmod::Fog kept = zmod::fog();
  const float tan[3] = {0.8f, 0.5f, 0.25f};
  zmod::fog().on = 1;
  for (int i = 0; i < 3; ++i) zmod::fog().color[i] = tan[i];
  uint8_t r = 1, g = 1, b = 1;
  zmod::fog_frame_fill(&r, &g, &b);
  EXPECT(r == 204 && g == 127 && b == 63);
  zmod::fog().on = 0;
  zmod::fog_frame_fill(&r, &g, &b);
  EXPECT(r == 0 && g == 0 && b == 0);
  zmod::fog() = kept;
}

TEST(sdl_render_new_frame_is_defined_with_the_colour_clear_off) {
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return;
  sdlfe::SdlWindow w;
  if (!test_window(w)) return;
  w.create("mw3 new frame test", 640, 480);
  w.frame_size(640, 480, 640, 480);
  sdlfe::SdlRender3D* r = w.render();
  auto scene = [&](bool colour, uint8_t red, bool quad) {
    r->set_viewport(0, 0, 640, 480);
    r->clear(colour, red, 0, 0);
    r->begin_scene();
    if (quad) {
      const uint32_t white = 0xffffffffu;
      const platform::TLVertex v[4] = {{0, 0, 0.5f, 1, white, white, 0, 0}, {320, 0, 0.5f, 1, white, white, 0, 0},
                                       {320, 480, 0.5f, 1, white, white, 0, 0}, {0, 480, 0.5f, 1, white, white, 0, 0}};
      r->draw(platform::Primitive::kFan, v, 4, platform::DrawState{});
    }
    r->end_scene();
  };
  auto resize = [&](int width, int height) {
    SDL_SetWindowSize(w.sdl(), width, height);
    SDL_SyncWindow(w.sdl());
  };
  // Every pixel of the frame's right half is `want`, the left half white when `quad`.
  auto check = [&](const char* what, uint32_t want, bool quad) {
    std::vector<uint32_t> f;
    int rw = 0, rh = 0;
    EXPECT(r->read_back(&f, &rw, &rh));
    int bad = 0;
    for (int y = 0; y < rh; ++y)
      for (int x = 0; x < rw; ++x) {
        if (x >= rw / 2 - 2 && x <= rw / 2 + 2) continue;  // the quad's edge
        bad += (f[y * rw + x] & 0xffffffu) != (quad && x < rw / 2 ? 0xffffffu : want);
      }
    std::printf("%s: %dx%d, %d wrong\n", what, rw, rh, bad);
    EXPECT(bad == 0);
  };
  scene(false, 200, true);
  std::vector<uint32_t> probe;
  int pw = 0, ph = 0;
  if (!r->read_back(&probe, &pw, &ph)) return;  // no GPU on this runner
  check("first frame, clear off", 0, true);
  scene(false, 0, false);
  check("second frame keeps it", 0, true);

  resize(800, 600);
  scene(false, 200, true);  // a colour asked with the clear off is not used
  check("size change, clear off", 0, true);
  resize(640, 480);
  scene(true, 90, false);
  check("size change, clear on: the colour asked", 90u << 16, false);

  // A restored frame is not cleared over, though the size change made a new texture for it.
  scene(true, 0, true);
  std::vector<uint32_t> held, back;
  int hw = 0, hh = 0;
  EXPECT(r->read_back(&held, &hw, &hh) && r->hold_frame());
  resize(800, 600);
  scene(true, 40, false);
  resize(640, 480);
  EXPECT(r->restore_frame());
  scene(false, 0, false);
  int bw = 0, bh = 0;
  EXPECT(r->read_back(&back, &bw, &bh));
  std::printf("restored: %dx%d, same %d\n", bw, bh, back == held);
  EXPECT(bw == hw && bh == hh && back == held);
  r->drop_frame();
}

// An opaque draw whose diffuse alpha is 0 (Pirate's Moon's untextured batches, 0x005984e0
// packs the material's colour with no alpha: harmless on the exe's 16-bit target) shows its colour in the window,
// so a shot (--shot, "the window as shown") is opaque there too. It was saved with the frame's alpha 0: viewers laid
// it over white, the "white band" at the horizon of MW3's worlds converted for PM (their horizon's fog-coloured ring; MW1, 2026-11-18).
TEST(sdl_render_shot_is_opaque_where_a_draw_left_alpha_0) {
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return;
  sdlfe::SdlWindow w;
  if (!test_window(w)) return;
  w.create("mw3 shot alpha test", 640, 480);
  sdlfe::SdlRender3D* r = w.render();
  r->set_viewport(0, 0, 640, 480);
  r->clear(true, 20, 40, 60);
  r->begin_scene();
  const auto v = [](float x, float y) {
    platform::TLVertex t{};
    t.sx = x, t.sy = y, t.sz = 0.5f, t.rhw = 1.0f, t.diffuse = 0x00767f77u, t.specular = 0xff000000u;
    return t;
  };
  platform::DrawState s;  // opaque, untextured: indexed_flat's (0x005a0ea0)
  const platform::TLVertex band[4] = {v(0, 200), v(640, 200), v(640, 280), v(0, 280)};
  r->draw(platform::Primitive::kFan, band, 4, s);
  r->end_scene();
  const std::string bmp = std::string(MW3_TEST_TMP_ROOT) + "/sdl_shot_alpha.bmp";
  std::remove(bmp.c_str());
  r->capture_next(bmp.c_str());
  r->present();
  SDL_Surface* got = SDL_LoadBMP(bmp.c_str());
  if (!got) return;  // no GPU on this runner
  Uint8 cr = 0, cg = 0, cb = 0, ca = 0, kr = 0, kg = 0, kb = 0, ka = 0;
  SDL_ReadSurfacePixel(got, got->w / 2, got->h / 2, &cr, &cg, &cb, &ca);  // the band
  SDL_ReadSurfacePixel(got, got->w / 2, got->h / 8, &kr, &kg, &kb, &ka);  // the clear
  std::printf("band %d %d %d alpha %d, clear %d %d %d alpha %d\n", cr, cg, cb, ca, kr, kg, kb, ka);
  EXPECT(cr == 0x76 && cg == 0x7f && cb == 0x77);  // its colour, as the window shows it
  EXPECT(ca == 255 && ka == 255);                   // and opaque in the file
  SDL_DestroySurface(got);
}

TEST(sdl_layer_rgba_table_matches_the_bits) {
  int bad = 0;
  for (int f = 0; f < 2; ++f)
    for (uint32_t p = 0; p < 65536; ++p) {
      const bool rgb565 = f == 1;
      const uint32_t r5 = rgb565 ? p >> 11 : (p >> 10) & 31, b5 = p & 31;
      const uint32_t g6 = rgb565 ? (p >> 5) & 63 : ((p >> 5) & 31) << 1;
      const uint32_t want = (r5 << 3 | r5 >> 2) | (g6 << 2 | g6 >> 4) << 8 | (b5 << 3 | b5 >> 2) << 16 | 0xff000000u;
      bad += sdlfe::SdlScreen2D::rgba(static_cast<uint16_t>(p), rgb565) != want;
    }
  EXPECT(bad == 0);
}

namespace {
struct Mounted {
  zutl::Mounts saved = zutl::mounts();
  Mounted() {
    zutl::mounts() = zutl::Mounts{};
    zutl::mount(MW3_GAME_DIR);
  }
  ~Mounted() { zutl::mounts() = saved; }
};
// An install without the fonts: the system's, not blank text (font_path, FIX (A)).
TEST(sdl_fonts_from_the_system) {
  zutl::Mounts held = zutl::mounts();
  zutl::mounts() = zutl::Mounts{};
  const std::string got = sdlfe::SdlTwodHost::font_path("arial.ttf");
  zutl::mounts() = held;
#if defined(__APPLE__) || defined(_WIN32)
  EXPECT(!got.empty());
#endif
  EXPECT(got.empty() || std::filesystem::exists(got));
}

// The package's stand-ins (assets/fonts) in the game's place keep its layout:
// the same line height (a pixel at most) and widths close, at the menus' sizes.
TEST(sdl_stand_in_fonts_keep_the_layout) {
  if (!std::filesystem::exists(std::string(MW3_GAME_DIR) + "/arial.ttf") || !TTF_Init()) return;
  const char* lines[] = {"LAUNCH MISSION", "Mech Lab", "Instant Action", "Multiplayer Options", "Heat Sinks 12 Tons",
                         "Armor: 100%", "Madcat Mk II", "The quick brown fox jumps over 0123456789"};
  auto load = [](const std::string& path) {
    std::vector<uint8_t> bytes;
    std::ifstream f(path, std::ios::binary);
    bytes.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return bytes;
  };
  for (const char* file : {"arial.ttf", "impact.ttf", "lucon.ttf"}) {
    const std::string real = std::string(MW3_GAME_DIR) + "/" + file, stand = sdlfe::SdlTwodHost::shipped_font(file);
    EXPECT(!stand.empty());
    if (stand.empty()) continue;
    sdlfe::GdiFaceMetrics a, b;
    EXPECT(sdlfe::gdi_face_metrics(load(real), &a) && sdlfe::gdi_face_metrics(load(stand), &b));
    sdlfe::stand_in_metrics(file, std::filesystem::path(stand).filename().string(), &b);
    double worst = 0.0;
    int worst_cell = 0;
    for (int height : {-11, -12, -14, -16, -20, -24, 12, 14, 16, 18, 20, 24, 30}) {
      const sdlfe::GdiSize x = sdlfe::gdi_font_size(a, height), y = sdlfe::gdi_font_size(b, height);
      worst_cell = std::max(worst_cell, std::abs(x.ascent + x.descent - y.ascent - y.descent));
      TTF_Font* fx = TTF_OpenFont(real.c_str(), static_cast<float>(x.ppem));
      TTF_Font* fy = TTF_OpenFont(stand.c_str(), static_cast<float>(y.ppem));
      EXPECT(fx && fy);
      if (!fx || !fy) continue;
      for (TTF_Font* f : {fx, fy}) TTF_SetFontHinting(f, TTF_HINTING_MONO), TTF_SetFontKerning(f, false);
      for (const char* s : lines) {
        int wx = 0, wy = 0;
        TTF_GetStringSize(fx, s, 0, &wx, nullptr);
        TTF_GetStringSize(fy, s, 0, &wy, nullptr);
        worst = std::max(worst, std::abs(wy - wx) / static_cast<double>(wx));
      }
      TTF_CloseFont(fx), TTF_CloseFont(fy);
    }
    std::printf("%s: cell within %d px, widths within %.1f%%\n", file, worst_cell, worst * 100.0);
    EXPECT(worst_cell <= 1);
    EXPECT(worst < 0.12);
  }
  TTF_Quit();
}

bool have_fonts() { return std::filesystem::exists(std::string(MW3_GAME_DIR) + "/arial.ttf"); }
}  // namespace

TEST(sdl_host_faces_use_the_games_ttf_files) {
  EXPECT(sdlfe::SdlTwodHost::font_file("Arial") == "arial.ttf");
  EXPECT(sdlfe::SdlTwodHost::font_file("Lucida Console") == "lucon.ttf");
  EXPECT(sdlfe::SdlTwodHost::font_file("Impact") == "impact.ttf");
  EXPECT(sdlfe::SdlTwodHost::font_file("Times New Roman") == "arial.ttf");
}

TEST(sdl_host_gdi_text_measures_and_draws) {
  if (!have_fonts()) return;
  Mounted m;
  zvid::set_pixel_format(5, 6, 5);
  sdlfe::SdlTwodHost h(nullptr, nullptr, nullptr);
  const zgame::Handle f = h.CreateFontA(-16, 0, 0, 0, 400, 0, 0, 0, 0, 4, 0, 1, 0, "Arial");
  EXPECT(f != 0);
  const zgame::Handle dc = h.CreateCompatibleDC(0);
  EXPECT(h.SelectObject(dc, f) == 0);
  int32_t w1 = 0, hh = 0, w2 = 0;
  EXPECT(h.GetTextExtentPoint32A(dc, "MECH", 4, &w1, &hh) == 1);
  EXPECT(h.GetTextExtentPoint32A(dc, "MECHMECH", 8, &w2, &hh) == 1);
  EXPECT(w1 > 20 && w2 > w1 * 3 / 2 && hh >= 16 && hh <= 22);
  ztwod::TextMetrics tm;
  EXPECT(h.GetTextMetricsA(dc, &tm) == 1 && tm.height == hh && tm.ascent > 0 && tm.ascent < tm.height);
  ztwod::Rect r{};
  EXPECT(h.DrawTextA(dc, "MECH\nWARRIOR", -1, &r, 0x400) == 2 * hh);  // DT_CALCRECT
  EXPECT(r.bottom == 2 * hh && r.right > w1);
  // Drawn into a 16-bit image in the text colour, nothing else touched.
  zimg::Texture img{};
  img.flags = zimg::kTwoBytes;
  img.width = static_cast<int16_t>(r.right), img.height = static_cast<int16_t>(r.bottom);
  std::vector<uint16_t> px(static_cast<size_t>(r.right) * r.bottom, 0);
  img.pixels = px.data();
  const zgame::Handle idc = h.image_dc(&img);
  h.SelectObject(idc, f);
  h.SetTextColor(idc, 0x0000ff);  // COLORREF red
  h.SetBkMode(idc, 1);            // TRANSPARENT
  h.DrawTextA(idc, "MECH\nWARRIOR", -1, &r, 0);
  const uint16_t red = zvid::pack_bytes(255, 0, 0);
  int lit = 0, other = 0, top = 0;
  for (size_t i = 0; i < px.size(); ++i) {
    lit += px[i] == red, other += px[i] != red && px[i] != 0;
    top += px[i] == red && i < px.size() / 2;
  }
  EXPECT(lit > 50 && other == 0);  // no antialiasing: the key-colour blit keeps clean edges
  EXPECT(top > 0 && top < lit);    // two lines
  h.image_dc_release(&img, idc);
  // Opaque mode fills the text's cells with the background colour first.
  std::fill(px.begin(), px.end(), uint16_t{0});
  const zgame::Handle idc2 = h.image_dc(&img);
  h.SelectObject(idc2, f);
  h.SetTextColor(idc2, 0x0000ff);
  h.SetBkMode(idc2, 2);
  h.SetBkColor(idc2, 0x00ff00);
  h.DrawTextA(idc2, "MECH", -1, &r, 0);
  const uint16_t green = zvid::pack_bytes(0, 255, 0);
  int greens = 0;
  for (uint16_t p : px) greens += p == green;
  EXPECT(greens > 50 && px[px.size() - 1] == 0);  // the first line's cells only
  h.DeleteDC(idc2);
  // A positive height is the cell height, as GDI's.
  const zgame::Handle cell = h.CreateFontA(20, 0, 0, 0, 400, 0, 0, 0, 0, 4, 0, 1, 0, "Arial");
  h.SelectObject(dc, cell);
  EXPECT(h.GetTextMetricsA(dc, &tm) == 1 && tm.height >= 19 && tm.height <= 21);
  h.DeleteDC(dc);
  h.DeleteObject(f);
  h.DeleteObject(cell);
}

// GDI's font sizes and widths (twod.md section 6, Text widths): a cell
// height takes the largest VDMX size that fits (else the win metrics
// scaled), the ascent and descent its record's; the advances are the
// hinted ones the fonts' hdmx tables record for GDI, and nothing is kerned.
TEST(sdl_host_fonts_take_gdis_sizes_and_widths) {
  sdlfe::GdiFaceMetrics m;
  m.upem = 2048, m.win_ascent = 1854, m.win_descent = 434;  // Arial's
  m.vdmx = {{9, 9, -3}, {10, 10, -3}, {11, 11, -3}, {12, 12, -3}, {13, 13, -3}, {14, 13, -3}, {15, 14, -3}};
  auto size = [&](int h) { return sdlfe::gdi_font_size(m, h); };
  // 16: 13 and 14 both have a 16 cell; the first that matches (Wine's load_VDMX).
  EXPECT(size(16).ppem == 13 && size(16).ascent == 13 && size(16).descent == 3);
  EXPECT(size(12).ppem == 9 && size(12).ascent == 9 && size(12).descent == 3);  // as Windows (Wine's tests)
  EXPECT(size(-10).ppem == 10 && size(-10).ascent == 10 && size(-10).descent == 3);
  EXPECT(size(30).ppem == 27);  // past the table: scaled (30 x 2048 / 2288, rounded)
  EXPECT(size(-40).ppem == 40 && size(-40).ascent == 36 && size(-40).descent == 8);
  m.vdmx.clear();
  EXPECT(size(16).ppem == 14 && size(12).ppem == 11);  // 12: 10.74 rounds to 11, 11's cell 12.3 -> 12
  m.upem = 1000, m.win_ascent = 1150, m.win_descent = 350;
  EXPECT(size(7).ppem == 4);  // 4.67 rounds to 5, whose cell (7.5 -> 8) is over 7: one less
  if (!have_fonts()) return;
  Mounted mnt;
  zvid::set_pixel_format(5, 6, 5);
  sdlfe::SdlTwodHost h(nullptr, nullptr, nullptr);
  const zgame::Handle dc = h.CreateCompatibleDC(0);
  auto extent = [&](int32_t height, const char* face, const char* text, int32_t* cy = nullptr) {
    const zgame::Handle f = h.CreateFontA(height, 0, 0, 0, 400, 0, 0, 0, 0, 4, 0, 1, 0, face);
    h.SelectObject(dc, f);
    int32_t w = 0, hh = 0;
    h.GetTextExtentPoint32A(dc, text, static_cast<int32_t>(std::strlen(text)), &w, &hh);
    if (cy) *cy = hh;
    h.SelectObject(dc, 0);
    h.DeleteObject(f);
    return w;
  };
  // Arial's hdmx at 11, 13, 15 and 16 pixels: "Current Tonnage" 81, 95, 110, 116.
  EXPECT(extent(-11, "Arial", "Current Tonnage") == 81);
  EXPECT(extent(-13, "Arial", "Current Tonnage") == 95);
  EXPECT(extent(-15, "Arial", "Current Tonnage") == 110);
  EXPECT(extent(-16, "Arial", "Current Tonnage") == 116);
  EXPECT(extent(-16, "Arial", "AVATAR") == extent(-16, "Arial", "A") * 3 + extent(-16, "Arial", "V") +
                                              extent(-16, "Arial", "T") + extent(-16, "Arial", "R"));  // no kerning
  int32_t cy = 0;
  extent(16, "Arial", "x", &cy);
  EXPECT(cy == 16);  // the salvage screen's lab_large fonts: 13 pixels, a 16 cell
  extent(12, "Arial", "x", &cy);
  EXPECT(cy == 12);
  extent(12, "Lucida Console", "x", &cy);
  EXPECT(cy == 12);  // no VDMX: 1616 + 432 units scaled
  h.DeleteDC(dc);
}

TEST(sdl_host_word_break_wraps_in_the_box) {
  if (!have_fonts()) return;
  Mounted m;
  sdlfe::SdlTwodHost h(nullptr, nullptr, nullptr);
  const zgame::Handle f = h.CreateFontA(-12, 0, 0, 0, 400, 0, 0, 0, 0, 4, 0, 1, 0, "Arial");
  const zgame::Handle dc = h.CreateCompatibleDC(0);
  h.SelectObject(dc, f);
  ztwod::Rect r{0, 0, 80, 0};
  const int32_t one = h.DrawTextA(dc, "A", -1, &r, 0x400);
  r = {0, 0, 80, 0};
  const int32_t many = h.DrawTextA(dc, "THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG", -1, &r, 0x410);
  EXPECT(many >= 3 * one && r.right <= 80);
  r = {0, 0, 0, 0};
  int32_t w_amp = 0, w_plain = 0, hh = 0;
  h.DrawTextA(dc, "Save &As", -1, &r, 0x400);
  w_amp = r.right;
  h.GetTextExtentPoint32A(dc, "Save As", 7, &w_plain, &hh);
  EXPECT(w_amp == w_plain);  // the & prefix is not drawn
  h.DeleteDC(dc);
  h.DeleteObject(f);
}

// The main menu's ripple (0x00558dd0, zrndr::ripple) through the SDL host:
// on the finish target the program's buffer stands for, the ring's pixels
// move, the inside and everything past the square stay, and the clip holds.
TEST(sdl_host_ripple_moves_the_ring_on_the_screen) {
  const int w = 640, h = 480;
  std::vector<uint16_t> screen(static_cast<size_t>(w) * h);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) screen[static_cast<size_t>(y) * w + x] = static_cast<uint16_t>(x * 7 + y * 13);
  const std::vector<uint16_t> before = screen;
  zrndr::set_finish_target(screen.data(), w, h, w * 2);
  sdlfe::SdlTwodHost host(nullptr, nullptr, nullptr);
  host.ripple(320, 240, 64, 100, 7, 12.0f, 0.0f, nullptr);  // a menu ring: 3 waves of 12 inside 100
  int moved = 0, inside_moved = 0, outside_moved = 0;
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const size_t i = static_cast<size_t>(y) * w + x;
      const int d2 = (x - 320) * (x - 320) + (y - 240) * (y - 240);
      const bool changed = screen[i] != before[i];
      if (d2 < 60 * 60) inside_moved += changed;
      else if (std::abs(x - 320) > 100 || std::abs(y - 240) > 100) outside_moved += changed;
      else moved += changed;
    }
  EXPECT(moved > 5000);
  EXPECT(inside_moved == 0);
  EXPECT(outside_moved == 0);

  // Clipped to the left half: nothing right of the clip changes.
  screen = before;
  const ztwod::Rect clip{0, 0, 300, h - 1};
  host.ripple(320, 240, 64, 100, 7, 12.0f, 0.0f, &clip);
  int right = 0, left = 0;
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const size_t i = static_cast<size_t>(y) * w + x;
      (x >= 300 ? right : left) += screen[i] != before[i];
    }
  EXPECT(right == 0);
  EXPECT(left > 1000);
  zrndr::set_finish_target(nullptr, 0, 0, 0);
}

// zImage's release (0x00517b10) as the host does it: a named image is shared
// and counted, a fresh copy read once the count is back to 0; a grab is
// freed on its release, and a second release of it is caught (FIX (bug))
// instead of freeing it twice.
TEST(sdl_host_image_release_counts_and_frees) {
  if (!std::filesystem::exists(std::string(MW3_GAME_DIR) + "/zbd/rimage.zbd")) return;
  zutl::Mounts saved = zutl::mounts();
  zutl::mounts() = zutl::Mounts{};
  zutl::mount(std::string(MW3_GAME_DIR) + "/zbd");
  for (int l = 0; l < 2; ++l) zimg::library_list(l).clear();
  zimg::register_image_library(1);
  {
    sdlfe::SdlTwodHost h(nullptr, nullptr, nullptr);
    zimg::Texture* a = h.image_get("dmg_head_blue");
    zimg::Texture* b = h.image_get("dmg_head_blue");
    EXPECT(a && a == b);  // one image, counted twice
    EXPECT(h.image_release(a) == nullptr);
    EXPECT(h.image_get("dmg_head_blue") == a);  // still held once: the same
    h.image_release(a);
    h.image_release(a);  // the count at 0: freed
    zimg::Texture* c = h.image_get("dmg_head_blue");
    EXPECT(c && c->width > 0 && c->pixels);  // a fresh copy, readable
    h.image_release(c);

    std::vector<uint16_t> buf(8 * 4, 0x1234);
    zrndr::Target2D& t = zrndr::target2d();
    const zrndr::Target2D keep = t;
    t.base = reinterpret_cast<uint8_t*>(buf.data()), t.width = 8, t.height = 4, t.pitch = 16;
    zimg::Texture* g = h.screen_grab(1);
    EXPECT(g && g->width == 8 && static_cast<uint16_t*>(g->pixels)[5] == 0x1234);
    h.image_release(g);  // a grab: freed now
    h.image_release(g);  // again: reported, not freed twice
    t = keep;
  }
  for (int l = 0; l < 2; ++l) zimg::library_list(l).clear();
  zutl::mounts() = saved;
}

// The MFD's damage diagram (mode 2) with the shipped silhouettes, drawn into
// the program's keyed layer as the HUD draws it: each part's pixels show
// opaque by the overlay's rule (app_engine, sdl_platform's upload) at every
// level, full health blue (hud.md section 16). Seven parts' blue outlines are
// the colour of the translucent blue fill under them (0x001f); drawn
// see-through until opaque writes ended the fill's record (the playtest:
// only the right arm, 0x003f, showed).
TEST(sdl_host_damage_diagram_shows_every_part) {
  if (!std::filesystem::exists(std::string(MW3_GAME_DIR) + "/zbd/rimage.zbd")) return;
  zutl::Mounts saved = zutl::mounts();
  zutl::mounts() = zutl::Mounts{};
  zutl::mount(std::string(MW3_GAME_DIR) + "/zbd");
  for (int l = 0; l < 2; ++l) zimg::library_list(l).clear();
  zimg::register_image_library(1);
  zvid::set_pixel_format(5, 6, 5);
  struct Levels : mech3::HudHooks {
    float level[8] = {1, 1, 1, 1, 1, 1, 1, 1};  // by the view's parts' order (0x00447a50)
    float part_internal(void*, uint32_t part, int32_t section) override {
      const int i = part == 0x3a4 ? 0 : part == 0x39c ? (section == 1 ? 1 : section == 2 ? 2 : 3)
                  : part == 0x394 ? 4 : part == 0x398 ? 5 : part == 0x38c ? 6 : 7;
      return level[i];
    }
  } levels;
  const mech3::DamageSet kept = mech3::damage_set();
  mech3::damage_set() = mech3::DamageSet{};
  {
    sdlfe::SdlTwodHost h(nullptr, nullptr, nullptr);
    ztwod::set_host(&h);
    mech3::set_hud_hooks(&levels);
    mech3::HudDamageView view(0, 0, false);
    view.bg.set_image(mech3::damage_set().bg[0]);  // the MFD's (0x00442060)
    view.bg.show_for(-1.0f);
    static int fake_mech;
    view.set_mech(&fake_mech);
    const uint16_t key = mech3::GameEngine::kLayerKey;
    const int w = 80, hgt = 100;
    std::vector<uint16_t> layer(w * hgt);
    std::vector<uint8_t> cover_a(w * hgt);
    std::vector<uint16_t> cover_c(w * hgt);
    zrndr::Target2D& t = zrndr::target2d();
    const zrndr::Target2D keep = t;
    t.base = reinterpret_cast<uint8_t*>(layer.data()), t.width = w, t.height = hgt, t.pitch = w * 2, t.format = 6;
    // Full health, then every part at each damaged band: its outline's
    // texels opaque in the layer, in the image's colour.
    const float bands[] = {1.0f, 0.8f, 0.5f, 0.3f, 0.1f};
    for (float b : bands)
      for (int p = 0; p < 8; ++p) {
        for (float& l : levels.level) l = 1.0f;
        levels.level[p] = b;
        view.update_levels();
        std::fill(layer.begin(), layer.end(), key);
        std::fill(cover_a.begin(), cover_a.end(), 0);
        zrndr::layer_cover() = {cover_a.data(), cover_c.data(), key};
        view.update(0.0f);
        zrndr::layer_cover() = {};
        for (int q = 0; q < 8; ++q) {
          const mech3::HudDamagePart& part = view.parts[q];
          const zimg::Texture* img = part.image;
          int texels = 0, opaque = 0;
          if (img)
            for (int y = 0; y < img->height; ++y)
              for (int x = 0; x < img->width; ++x) {
                const uint16_t c = static_cast<const uint16_t*>(img->pixels)[y * img->width_again + x];
                if (!c) continue;  // keyed (black)
                ++texels;
                const int at = (part.y + y) * w + part.x + x;
                const bool shown = layer[at] == c && !(cover_a[at] && cover_c[at] == layer[at]);
                opaque += shown;
              }
          if (!img || opaque != texels)
            std::printf("  level %.1f on part %d: part %d shows %d of %d texels opaque\n", b, p, q, opaque, texels);
          EXPECT(img && texels > 0 && opaque == texels);
        }
      }
    t = keep;
    mech3::set_hud_hooks(nullptr);
    ztwod::set_host(nullptr);
  }
  mech3::damage_set() = kept;
  for (int l = 0; l < 2; ++l) zimg::library_list(l).clear();
  zutl::mounts() = saved;
}

// Playtest #8: a HUD weapon line through the SDL host with the game's fonts.
// Half recharged, the bar's left half is the name in wepstring_green and the
// right half the name in wepstring_red (hud.md section 13).
TEST(sdl_host_hud_weapon_line_shows_the_recharge) {
  if (!have_fonts()) return;
  Mounted m;
  zvid::set_pixel_format(5, 6, 5);
  zrdr::init();
  EXPECT(zrdr::open_archive("zbd\\reader.zbd", true));  // fonts.zrd
  sdlfe::SdlTwodHost h(nullptr, nullptr, nullptr);
  ztwod::set_host(&h);
  {
    mech3::HudWeaponLine line;
    line.red = 0;
    EXPECT(line.set_look(true, false));  // live with ammo: the name red, the rest green
    line.name.set_text_plain("ER LARGE LASER");
    line.text2.set_text_plain("ER LARGE LASER");
    line.set_pos(100, 100);
    line.show_for(-1.0f);
    line.update(0.0f);
    EXPECT(line.fill != nullptr && line.empty != nullptr);
    std::vector<uint16_t> buf(640 * 480, 0);
    zrndr::Target2D& t = zrndr::target2d();
    const zrndr::Target2D saved = t;
    t.base = reinterpret_cast<uint8_t*>(buf.data()), t.width = 640, t.height = 480, t.pitch = 1280;
    if (line.fill && line.empty) {
      line.set_value(0.5f);
      line.draw();
      const int cut = 100 + line.fill_src.right;
      std::map<uint16_t, int> left, right;
      for (int y = 100; y < 100 + line.fill->height; ++y)
        for (int x = 100; x < 100 + line.empty->width; ++x)
          if (uint16_t p = buf[static_cast<size_t>(y) * 640 + x]) ++(x < cut ? left : right)[p];
      auto top = [](const std::map<uint16_t, int>& c) {
        uint16_t best = 0;
        int n = 0;
        for (auto [p, k] : c)
          if (k > n) best = p, n = k;
        return best;
      };
      std::printf("weapon line: fill %dx%d cut %d, left %04x x%zu, right %04x x%zu\n", line.fill->width,
                  line.fill->height, line.fill_src.right, top(left), left.size(), top(right), right.size());
      EXPECT(!left.empty() && !right.empty());
      EXPECT(top(left) != top(right));  // green filled, red still to fill
    }
    t = saved;
  }
  ztwod::set_host(nullptr);
  zrdr::close_archives(true);
}

namespace {
// The program's platform without a window (test_program.cpp's fakes), the
// presented 16-bit frame kept.
struct NoWindow : platform::Window {
  uint32_t create(const std::string&, int, int) override { return 0x1234; }
  void set_title(const std::string&) override {}
  void show() override {}
  void client_size(int* w, int* h) override { *w = 640, *h = 480; }
};
struct NoAlert : platform::Alert {
  void abort_message(const std::string&) override {}
};
struct StepClock : platform::Clock {
  uint32_t now = 0;
  uint32_t ticks_ms() override { return now += 16; }
};
// zFMV's clock: a second a call, so the Intro's SPLASH wait passes in a few frames.
struct MovieClock : platform::Clock {
  uint32_t now = 0;
  uint32_t ticks_ms() override { return now += 1000; }
};
platform::Clock& fast_movie_clock() {
  static MovieClock c;
  return c;
}
struct KeepScreen : platform::Screen2D {
  std::vector<uint16_t> last;  // the 2D frame shown, or the layer laid over the 3D frame
  void keep(const uint16_t* px, int w, int h, int pitch) {
    if (w != 640 || h != 480) return;
    last.resize(640 * 480);
    for (int y = 0; y < h; ++y) std::copy(px + y * (pitch / 2), px + y * (pitch / 2) + w, last.begin() + y * w);
  }
  void present_16(const uint16_t* px, int w, int h, int pitch, bool) override { keep(px, w, h, pitch); }
  void overlay_16(const uint16_t* px, int w, int h, int pitch, bool, uint16_t, const uint8_t*,
                  const uint16_t*) override {
    keep(px, w, h, pitch);
  }
};
// A Direct3D device that draws nothing (test_program's pause test).
struct NoGpu : platform::Render3D {
  int32_t create_texture(int, int, const uint8_t*, uint8_t) override { return 1; }
  void release_texture(int32_t) override {}
  void update_texture(int32_t, int, int, const uint8_t*) override {}
  void set_viewport(int, int, int, int) override {}
  void clear(bool, uint8_t, uint8_t, uint8_t) override {}
  void begin_scene() override {}
  void end_scene() override {}
  void draw(platform::Primitive, const platform::TLVertex*, int, const platform::DrawState&) override {}
  void set_fog_color(uint8_t, uint8_t, uint8_t) override {}
  void present() override {}
  bool read_back(std::vector<uint32_t>* argb, int* w, int* h) override {
    argb->assign(320 * 240, 0xff000000u);
    *w = 320, *h = 240;
    return true;
  }
};
struct Passes : platform::MessagePump {
  int passes = 0, limit = 200;
  bool peek() override { return ++passes > limit; }
  bool pump() override { return mech3::missions().cleanup(false), false; }
  void wait(uint32_t) override {}
  void post_quit() override {}
};
struct FireKey : platform::Input {
  std::vector<platform::KeyEvent> queue;
  uint32_t t = 0;
  void key(uint32_t dik, bool down) { queue.push_back({dik, down ? 0x80u : 0u, ++t, t}); }
  bool open(Device d) override { return d == kKeyboard; }
  void close(Device) override {}
  int32_t acquire(Device) override { return 0; }
  int32_t unacquire(Device) override { return 0; }
  int32_t keyboard_data(platform::KeyEvent* out, uint32_t* count) override {
    const uint32_t n = std::min<uint32_t>(*count, static_cast<uint32_t>(queue.size()));
    std::copy(queue.begin(), queue.begin() + n, out);
    queue.erase(queue.begin(), queue.begin() + n);
    *count = n;
    return 0;
  }
  int32_t mouse_state(platform::MouseState*) override { return kNotAcquired; }
  int32_t joystick_state(platform::JoyState*) override { return kNotAcquired; }
};
}  // namespace

// Playtest #8 end to end: c1m1 with the SDL host's 2D (no window; the
// software path, or a Direct3D device that draws nothing with the layer laid
// over it), fire, and the weapon list shows red (the bars still to refill)
// for a while, then all green again.
struct BarRun {
  int max_red = 0, red_frames = 0, green_before = 0, red_before = 0, red_end = -1;
};
void weapon_list_run(bool d3d, BarRun& out) {
  Mounted m;
  zutl::set_write_dir(std::string(MW3_TEST_TMP) + "/sdl_bars_write");
  mech3::reset_states();
  if (!zsnd::state().open) zsnd::state() = zsnd::State{};
  for (int l = 0; l < 2; ++l) zimg::library_list(l).clear();
  mech3::damage_set() = mech3::DamageSet{};
  mech3::weapon_set() = mech3::WeaponSet{};  // its fonts are the host's handles: a new host each run
  mech3::missions() = mech3::Missions{};
  mech3::mech_types_forget();
  mech3::player_controls_instance() = nullptr;
  mech3::options() = mech3::Options{};
  FireKey keys;
  NoWindow window;
  NoAlert alert;
  StepClock clock;
  KeepScreen screen;
  platform::SilentSoundOutput sound;
  mech3::MountFiles files;
  mech3::Platform p;
  p.window = &window, p.alert = &alert, p.clock = &clock, p.movie_clock = &fast_movie_clock(), p.screen = &screen, p.sound = &sound, p.files = &files;
  p.input = &keys;
  NoGpu gpu;
  if (d3d) p.render = &gpu;
  int& max_red = out.max_red;
  int& red_frames = out.red_frames;
  int& green_before = out.green_before;
  int& red_before = out.red_before;
  int& red_end = out.red_end;
  {
    mech3::GameEngine engine(p, "mech3.exe -nofmv");
    engine.quiet = true;
    sdlfe::SdlTwodHost host(&engine, nullptr, &window);
    ztwod::set_host(&host);
    mech3::Mech3App app(&engine);
    mech3::set_app(&app);
    EXPECT(app.init_instance());
    mech3::GameEngine::Launch l;
    engine.set_launch(l);
    app.post_intro_ = &mech3::states().load;
    const uint16_t red = zvid::pack_bytes(235, 0, 0), green = zvid::pack_bytes(0, 235, 0);
    int frames = 0;
    uint32_t fire = 0;
    engine.on_present = [&](int) {
      if (app.current() != &mech3::states().core || screen.last.empty()) return;
      ++frames;
      int r = 0, g = 0;
      for (int y = 28; y < 130; ++y)  // the weapon list's ten lines: (530, 30), 10 pixels a line
        for (int x = 500; x < 640; ++x) {
          const uint16_t px = screen.last[static_cast<size_t>(y) * 640 + x];
          r += px == red, g += px == green;
        }
      if (frames == 9) green_before = g, red_before = r;
      if (frames == 10) fire = zin::key1_of(0x3d) & 0xff, keys.key(fire, true);
      if (frames == 13) keys.key(fire, false);
      if (frames > 10) max_red = std::max(max_red, r), red_frames += r > 0;
      if (frames == 120) red_end = r;
    };
    Passes pump;
    pump.limit = 300;
    app.run(pump);
    std::printf("weapon list (%s): before %d green %d red; after firing red up to %d px over %d frames; at the end "
                "%d red\n",
                d3d ? "Direct3D" : "software", green_before, red_before, max_red, red_frames, red_end);
    mech3::missions().cleanup(false);
    app.stop_game();
    app.exit_instance();
    mech3::set_app(nullptr);
    ztwod::set_host(nullptr);
  }
  zrdr::close_archives(true);
  mech3::reset_states();
  mech3::options() = mech3::Options{};
  // The interp's scroll list, which the world's unload (0x005964c0(1)) would
  // empty: the next run's set-up resets its nodes (0x005964c0(0)).
  zint::scroll_list_init();
}

TEST(sdl_program_weapon_list_shows_the_recharge) {
  if (!have_fonts()) return;
  for (bool d3d : {false, true}) {
    BarRun r;
    weapon_list_run(d3d, r);
    EXPECT(r.green_before > 100 && r.red_before == 0);  // full bars: green
    EXPECT(r.max_red > 20 && r.red_frames >= 5);        // firing: the bars empty to red and refill
    EXPECT(r.red_end == 0);                             // full again
  }
}

// Playtest #23/#24 reopened, through the SDL mouse: c1m1's Mad Cat at full
// throttle (THROTTLE0's key), its medium lasers selected and charged, the
// left button clicked as a player does (down, then up three frames later, as
// SDL events through SdlInput, read by zInput's mouse at each frame's poll).
// Logged per frame: the manager's trigger, the beam's state, how far the
// beam's origin is from the firepoint's place now. The laser fires on the
// press's frame; the beam fires on after the release until its charge is
// spent, and with the fix (bugs) it leaves from the arm all the while; the
// original's path leaves it at the last held frame's muzzle, behind.
struct ClickRun {
  int press_frame = -1, fire_frame = -1, firing_frames = 0;
  float max_stale = 0;  // the beam's origin off the firepoint while the beam shows
  std::string log;
};
static ClickRun click_run(int hold_frames, bool bugs) {
  ClickRun out;
  Mounted m;
  zutl::set_write_dir(std::string(MW3_TEST_TMP) + "/sdl_click_write");
  mech3::reset_states();
  if (!zsnd::state().open) zsnd::state() = zsnd::State{};
  for (int l = 0; l < 2; ++l) zimg::library_list(l).clear();
  mech3::damage_set() = mech3::DamageSet{};
  mech3::weapon_set() = mech3::WeaponSet{};
  mech3::missions() = mech3::Missions{};
  mech3::mech_types_forget();
  mech3::player_controls_instance() = nullptr;
  mech3::options() = mech3::Options{};
  zin::state().joy_ready = 0;  // no stick (an earlier test's left zInput's flag set, 0x0063c4a4)
  const zfix::Options keep_fix = zfix::options();
  sdlfe::SdlInput input;
  NoWindow window;
  NoAlert alert;
  StepClock clock;
  KeepScreen screen;
  platform::SilentSoundOutput sound;
  mech3::MountFiles files;
  mech3::Platform p;
  p.window = &window, p.alert = &alert, p.clock = &clock, p.movie_clock = &fast_movie_clock(), p.screen = &screen, p.sound = &sound, p.files = &files;
  p.input = &input;
  auto key = [&](uint8_t dik, bool down) {
    for (int sc = 0; sc < SDL_SCANCODE_COUNT; ++sc)
      if (sdlfe::dik_from_scancode(static_cast<SDL_Scancode>(sc)) == dik) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.scancode = static_cast<SDL_Scancode>(sc);
        e.key.down = down;
        input.on_event(e);
        return;
      }
  };
  auto button = [&](bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.down = down;
    input.on_event(e);
  };
  {
    mech3::GameEngine engine(p, "mech3.exe -nofmv");
    engine.quiet = true;
    sdlfe::SdlTwodHost host(&engine, nullptr, &window);
    ztwod::set_host(&host);
    mech3::Mech3App app(&engine);
    mech3::set_app(&app);
    EXPECT(app.init_instance());
    mech3::GameEngine::Launch l;  // c1m1, the Mad Cat
    engine.set_launch(l);
    app.post_intro_ = &mech3::states().load;
    int frames = 0, group = -1;
    void* player = nullptr;
    engine.on_present = [&](int) {
      if (app.current() != &mech3::states().core) return;
      ++frames;
      if (frames == 3) {
        // The original's path for the beam only once the mission is up (its
        // load needs the HUD constructor's fix, hud.md section 3).
        zfix::set_all(bugs);
        player = engine.object_of(engine.field32(engine.pilot(), 0x14));
        for (int32_t g = 0; g < 5 && group < 0; ++g)
          if (mech3::mech_group_names(player, g).find("ERLaser_Medium") != std::string::npos) group = g;
        if (group >= 0) mech3::mech_select_group(player, group);
        key(static_cast<uint8_t>(zin::key1_of(0x24) & 0xff), true);  // THROTTLE0: 100%
      }
      if (frames == 5) key(static_cast<uint8_t>(zin::key1_of(0x24) & 0xff), false);
      if (!player || group < 0) return;
      // The click, as the frame's events (seen by the next frame's poll).
      constexpr int kClick = 150;  // at speed
      if (frames == kClick) button(true), out.press_frame = frames + 1;
      if (frames == kClick + hold_frames) button(false);
      if (frames > kClick && frames <= kClick + 40) {
        mech3::BeamProbe b;
        mech3::mech_group_beam(player, group, &b);
        if (b.firing && out.fire_frame < 0) out.fire_frame = frames;
        out.firing_frames += b.firing;
        float off = 0;
        if (b.beam_active)
          off = std::sqrt((b.origin[0] - b.live[0]) * (b.origin[0] - b.live[0]) +
                          (b.origin[1] - b.live[1]) * (b.origin[1] - b.live[1]) +
                          (b.origin[2] - b.live[2]) * (b.origin[2] - b.live[2]));
        if (b.beam_active) out.max_stale = std::max(out.max_stale, off);
        char line[160];
        std::snprintf(line, sizeof line, "    %d: trigger %d/%d state %d, firing %d beam %d, ready %.2f, origin off %.2f m\n",
                      frames, b.trigger_down, b.trigger_was, b.state, b.firing, b.beam_active, b.ready, off);
        if (std::getenv("MW3_CLICK_LOG")) out.log += line;
      }
    };
    Passes pump;
    pump.limit = 600;
    app.run(pump);
    zfix::options() = keep_fix;
    mech3::missions().cleanup(false);
    app.stop_game();
    app.exit_instance();
    mech3::set_app(nullptr);
    ztwod::set_host(nullptr);
  }
  zfix::options() = keep_fix;
  zrdr::close_archives(true);
  mech3::reset_states();
  mech3::options() = mech3::Options{};
  zint::scroll_list_init();  // as the weapon list's run
  return out;
}
TEST(sdl_program_mouse_click_fires_the_laser) {
  if (!have_fonts()) return;
  const ClickRun r = click_run(3, true), o = click_run(3, false);
  for (const ClickRun* x : {&r, &o})
    std::printf("click (3 frames, %s): pressed for frame %d, fired on %d, %d frames firing, the beam's origin up to "
                "%.2f m off the firepoint\n%s",
                x == &r ? "fixed" : "the original", x->press_frame, x->fire_frame, x->firing_frames, x->max_stale,
                x->log.c_str());
  EXPECT(r.fire_frame == r.press_frame && o.fire_frame == o.press_frame);
  EXPECT(r.firing_frames > 3 && o.firing_frames > 3);  // on after the release
  EXPECT(r.max_stale < 0.05f);  // from the arm
  EXPECT(o.max_stale > 0.3f);   // the original's: left behind
}

// Finding the install at start (ours, FIX (A); sdl_install.h): a folder with
// zbd/reader.zbd; a picked Mech3.exe or reader.zbd stands for its install;
// the installer's "Program" value is a folder or the exe's path; mw3.cfg's
// install= replaced with the other lines kept; mw3.cfg's own first, then the
// search, and nothing asked when asking is not allowed.
// An install in any case (FIX (A), zutl::any_case): lower, upper and mixed, each
// part found by its letters. On a case-insensitive disk the exact name answers,
// and only the "none" lines test anything: docs/linux.md, Checking runs it on Linux.
TEST(sdl_install_any_case_finds_the_files) {
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_any_case";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  auto file = [&](const std::string& rel) {
    std::filesystem::create_directories(std::filesystem::path(dir + "/" + rel).parent_path(), ec);
    std::ofstream(dir + "/" + rel) << "x";
  };
  file("low/zbd/reader.zbd"), file("low/mech3msg.dll");
  file("UP/ZBD/READER.ZBD"), file("UP/VIDEO/INTRO.AVI");
  file("Mix/Zbd/Reader.zbd");
  EXPECT(sdlfe::install_valid(dir + "/low"));
  EXPECT(sdlfe::install_valid(dir + "/UP"));
  EXPECT(sdlfe::install_valid(dir + "/Mix"));
  EXPECT(!zutl::any_case(dir + "/low", "Mech3Msg.dll").empty());
  EXPECT(!zutl::any_case(dir + "/UP", "video/intro.avi").empty());
  EXPECT(!zutl::any_case(dir + "/UP", "video").empty());
  EXPECT(zutl::any_case(dir + "/low", "Mech3.exe").empty());
  EXPECT(zutl::any_case(dir + "/low", "zbd/none/reader.zbd").empty());
  // Through the mounts, each folder keeping its order: an earlier mount's copy in another case wins.
  file("a/ZBD/One.zbd"), file("b/zbd/one.zbd");
  const zutl::Mounts saved = zutl::mounts();
  zutl::mounts() = {};
  zutl::mount(dir + "/a"), zutl::mount(dir + "/b");
  zutl::mount(dir + "/UP/zbd");  // a mount named by the game, in the install's other case
  const bool in_named_mount = !zutl::find("reader.zbd").empty();
  const std::string found = zutl::find("zbd\\one.zbd");
  const bool other_missing = zutl::find("zbd\\two.zbd").empty();
  zutl::mounts() = saved;
  EXPECT(found.find("/a/") != std::string::npos);
  EXPECT(other_missing);
  EXPECT(in_named_mount);
}

// Issue #10: mw3 started on its own finds its game folder's files first (the mark above its program).
TEST(sdl_install_own_game_files_from_the_program) {
  namespace fs = std::filesystem;
  const std::string g = std::string(MW3_TEST_TMP) + "/own_files/MechWarrior 3", bin = g + "/mw3/mw3.app/Contents/Resources";
  std::error_code ec;
  fs::remove_all(std::string(MW3_TEST_TMP) + "/own_files", ec);
  fs::create_directories(bin, ec);
  EXPECT(sdlfe::own_game_files("mw3", bin).empty());  // no mark
  std::ofstream(g + "/rebuild-game-folder.txt") << "# a game's folder\ngame=mw3\n";
  EXPECT(sdlfe::own_game_files("mw3", bin).empty());  // no install/ yet
  fs::create_directories(g + "/install", ec);
  EXPECT(fs::path(sdlfe::own_game_files("mw3", bin)) == fs::path(g + "/install").make_preferred());
  EXPECT(sdlfe::own_game_files("pm", bin).empty());  // another game's folder
  fs::remove_all(std::string(MW3_TEST_TMP) + "/own_files", ec);
}

TEST(sdl_install_is_found_and_saved) {
  namespace fs = std::filesystem;
  const std::string game = MW3_GAME_DIR, tmp = std::string(MW3_TEST_TMP) + "/sdl_install";
  fs::remove_all(tmp);
  fs::create_directories(tmp + "/half/zbd");
  std::string missing;
  // The search tries this machine's own candidates first, so one with MW3
  // installed (the registry, the default folders) finds that one here.
  std::string installed;
  for (const std::string& d : sdlfe::install_candidates())
    if (installed.empty() && sdlfe::install_valid(d)) installed = d;
  if (!installed.empty()) std::printf("  (MW3 is installed here: the search finds %s)\n", installed.c_str());
  if (fs::exists(game + "/zbd/reader.zbd")) {
    EXPECT(sdlfe::install_valid(game));
    EXPECT(sdlfe::install_of_pick(game + "/Mech3.exe") == game);
    EXPECT(sdlfe::install_of_pick(game + "/zbd/reader.zbd") == game);  // the zbd folder's file: the folder above
    EXPECT(sdlfe::install_of_pick(game) == game);                        // a folder: itself
    bool searched = true;
    EXPECT(sdlfe::find_install(game, {}, false, &searched) == game && !searched);  // mw3.cfg's, still there
    EXPECT(sdlfe::find_install(tmp + "/gone", {game}, false, &searched) == (installed.empty() ? game : installed) &&
           searched);
  }
  EXPECT(!sdlfe::install_valid(tmp, &missing) && missing == "zbd\\ and video\\");
  EXPECT(!sdlfe::install_valid(tmp + "/half", &missing) && missing == "zbd\\reader.zbd and video\\");
  EXPECT(sdlfe::find_install(tmp + "/gone", {tmp + "/half"}, false, nullptr) == installed);  // else none, no dialog
#if defined(_WIN32)
  EXPECT(sdlfe::install_of_program_value("\"C:\\Games\\MW3\\MECH3.EXE\"") == "C:\\Games\\MW3");
  EXPECT(sdlfe::install_of_program_value("C:\\Games\\MW3\\") == "C:\\Games\\MW3");
#else
  EXPECT(sdlfe::install_of_program_value("\"/g/MW3/MECH3.EXE\"") == "/g/MW3");
  EXPECT(sdlfe::install_of_program_value("/g/MW3/") == "/g/MW3");
#endif
  if (std::FILE* f = std::fopen((tmp + "/mw3.cfg").c_str(), "wb")) {  // byte for byte on Windows too
    std::fputs("assets=/a\r\ninstall=/old\nwindowed=1\n", f);
    std::fclose(f);
  }
  EXPECT(sdlfe::save_install(tmp, "/new"));
  std::string cfg;
  if (std::FILE* f = std::fopen((tmp + "/mw3.cfg").c_str(), "rb")) {
    char buf[256];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) cfg.append(buf, n);
    std::fclose(f);
  }
  // Each line keeps its own ending and the new one takes the file's first (save_config_value, since 1.1.0).
  EXPECT(cfg == "install=/new\r\nassets=/a\r\nwindowed=1\n");
  // A relative folder is saved absolute: the app starts elsewhere (PR #1, dj0nes).
  EXPECT(sdlfe::save_install(tmp, "rel/./mw3"));
  cfg.clear();
  if (std::FILE* f = std::fopen((tmp + "/mw3.cfg").c_str(), "rb")) {
    char buf[256];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) cfg.append(buf, n);
    std::fclose(f);
  }
  const std::string want = "install=" + (fs::current_path() / "rel" / "mw3").string();
  EXPECT(cfg.rfind(want, 0) == 0 && cfg.size() > want.size() && (cfg[want.size()] == '\r' || cfg[want.size()] == '\n'));
  fs::remove_all(tmp);
}

#if defined(_WIN32)
// BT-56: a Windows crash names the module and offset, the access and a stack
// (crash_report.cpp), so a player's log can be traced. Forced by a null write
// in the child (MW3_CRASH_TEST); no box, no window.
TEST(sdl_program_crash_names_module_offset_and_stack) {
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_crash_report_win";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir, ec);
  _putenv_s("MW3_CRASH_TEST", "1");
  const std::string exe = MW3_BIN, wd = "\"" + dir + "\"";
  const intptr_t code = _spawnl(_P_WAIT, exe.c_str(), ("\"" + exe + "\"").c_str(), "--nosound", "--write-dir", wd.c_str(), nullptr);
  _putenv_s("MW3_CRASH_TEST", "");
  EXPECT(code == 70);
  std::ifstream in(dir + "/mw3.log");
  const std::string log((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  EXPECT(log.find("mw3: crashed: exception 0xc0000005") != std::string::npos);
  EXPECT(log.find("mw3:   at mw3.exe+0x") != std::string::npos);
  EXPECT(log.find("mw3:   write to address 0000000000000000") != std::string::npos);
  EXPECT(log.find("mw3:   #1 ") != std::string::npos);
}
#endif

#if !defined(_WIN32)  // posix_spawn (ours, not on Windows)
extern char** environ;

// Ours (lead, 2026-11-10): the MODS screen's BACK hits where it is drawn,
// its ring and knob and its label. SlideButton's own test (0x004855f0) took
// its 82x82 image with the label's height below and the label's end beside,
// reaching over the tab row (MODS FOLDER at 388,438), so a click on MODS
// FOLDER's right edge left the screen as well. The program, MODS clicked,
// then one point each run, --verbose naming each state and MW3_NO_OPEN_FOLDER
// saying the folder instead of opening it.
TEST(sdl_program_mods_back_hits_where_drawn) {
  if (!have_fonts()) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_mods_back_hits";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir + "/wd");
  setenv("MW3_NO_OPEN_FOLDER", "1", 1);
  struct Point {
    const char* where;
    const char* at;
    bool folder, back;  // a folder opened (no tab is there since the six buttons: never), back at the main menu
  };
  const Point points[] = {{"left of BACK, where MODS FOLDER's right edge was", "460,446", false, false},
                          {"beside it", "470,446", false, false},
                          {"just under BACK's ring", "490,438", false, false},
                          {"BACK's knob", "493,407", false, true},
                          {"BACK's label", "530,408", false, true}};
  for (const Point& pt : points) {
    const std::string out = dir + "/run.log";
    std::vector<std::string> args = {MW3_BIN, "--verbose", "--nosound", "--hidden", "--write-dir", dir + "/wd", "--install", MW3_GAME_DIR,
                                     "--click-at", "112,415@40", "--click-at", std::string(pt.at) + "@100", "--shot", dir + "/x.bmp",
                                     "--shot-frame", "140"};
    std::vector<char*> argv;
    for (std::string& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, out.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid = 0;
    const int err = posix_spawn(&pid, MW3_BIN, &fa, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&fa);
    EXPECT(err == 0);
    if (err) continue;
    int status = 0;
    bool quit = false;
    const auto start = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - start < std::chrono::seconds(60)) {
      if (waitpid(pid, &status, WNOHANG) == pid) {
        quit = true;
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    if (!quit) kill(pid, SIGKILL), waitpid(pid, &status, 0);
    std::string log;
    if (FILE* f = std::fopen(out.c_str(), "r")) {
      char buf[4096];
      for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) log.append(buf, n);
      std::fclose(f);
    }
    const size_t mods = log.find("mw3: state Mods State");
    const bool folder = log.find("mw3: open folder ") != std::string::npos;
    const bool back = mods != std::string::npos && log.find("mw3: state Main State", mods) != std::string::npos;
    std::printf("  %s (%s): MODS %d, folder %d, back %d\n", pt.where, pt.at, mods != std::string::npos, folder, back);
    EXPECT(quit && mods != std::string::npos && folder == pt.folder && back == pt.back);
  }
  unsetenv("MW3_NO_OPEN_FOLDER");
  std::filesystem::remove_all(dir);
}

// --frames through the pause (mission-plan item 22): a launched mission's
// frames counted only those that drew the scene, so Escape's pause screen
// stopped the count and the run never ended. The program itself, Escape at
// frame 900 (the Core state's: the timed fade has taken 99 to 576) and --frames 1200,
// must quit on its own (90 s allowed).
TEST(sdl_program_frames_end_a_paused_mission) {
  if (!have_fonts()) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_frames_pause_write";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  const std::string out = dir + "/mw3.log";
  // --frame-ms: frame 900 is the same game time however fast frames are drawn
  // (a faster build was still in the loading fade at 900 without it).
  std::vector<std::string> args = {MW3_BIN, "--mission", "c1m1", "--tap", "0x01@900", "--frames", "1200", "--frame-ms",
                                   "33", "--verbose", "--nosound", "--hidden", "--write-dir", dir};
  std::vector<char*> argv;
  for (std::string& a : args) argv.push_back(a.data());
  argv.push_back(nullptr);
  posix_spawn_file_actions_t fa;
  posix_spawn_file_actions_init(&fa);
  posix_spawn_file_actions_addopen(&fa, 1, out.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  posix_spawn_file_actions_adddup2(&fa, 1, 2);
  pid_t pid = 0;
  const int err = posix_spawn(&pid, MW3_BIN, &fa, nullptr, argv.data(), environ);
  posix_spawn_file_actions_destroy(&fa);
  EXPECT(err == 0);
  if (err) return;
  int status = 0;
  bool quit = false;
  const auto start = std::chrono::steady_clock::now();
  while (std::chrono::steady_clock::now() - start < std::chrono::seconds(90)) {
    if (waitpid(pid, &status, WNOHANG) == pid) {
      quit = true;
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }
  if (!quit) kill(pid, SIGKILL), waitpid(pid, &status, 0);
  std::string log;
  if (FILE* f = std::fopen(out.c_str(), "r")) {
    char buf[4096];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) log.append(buf, n);
    std::fclose(f);
  }
  const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  std::printf("mw3 --mission c1m1 --tap 0x01@900 --frames 1200: %s after %.0f s, exit %d\n", quit ? "quit" : "killed",
              secs, quit && WIFEXITED(status) ? WEXITSTATUS(status) : -1);
  EXPECT(quit && WIFEXITED(status) && WEXITSTATUS(status) == 0);
  EXPECT(log.find("Pause State") != std::string::npos);  // Escape reached the pause
}

// A check run (--hidden --frames) with mw3.cfg's install gone and the search
// finding none (MW3_FIND_INSTALL=1: not the development copy) quits with the
// report, never a dialog; with the development copy it starts.
// A crash says why in the log (crash_report.h), for a player's report. The
// test's run stops at the log line, with no box and no real crash.
TEST(sdl_program_crash_says_why_in_the_log) {
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_crash_report";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir, ec);
  setenv("MW3_CRASH_TEST", "1", 1);
  std::vector<std::string> args = {MW3_BIN, "--nosound", "--write-dir", dir};
  std::vector<char*> argv;
  for (std::string& a : args) argv.push_back(a.data());
  argv.push_back(nullptr);
  pid_t pid = 0;
  const int spawned = posix_spawn(&pid, MW3_BIN, nullptr, nullptr, argv.data(), environ);
  unsetenv("MW3_CRASH_TEST");
  EXPECT(spawned == 0);
  int status = 0;
  EXPECT(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 70);
  std::ifstream in(dir + "/mw3.log");
  const std::string log((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  EXPECT(log.find("mw3: crashed: segmentation fault") != std::string::npos);
}

TEST(sdl_program_check_runs_never_ask_for_the_install) {
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_find_install_write";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  if (std::FILE* f = std::fopen((dir + "/mw3.cfg").c_str(), "w")) {
    std::fputs("install=/no/such/mw3\n", f);
    std::fclose(f);
  }
  auto run = [&](bool search_only, std::string* log) {
    const std::string out = dir + "/mw3.log";
    std::vector<std::string> args = {MW3_BIN, "--frames", "5", "--nosound", "--hidden", "--write-dir", dir};
    std::vector<char*> argv;
    for (std::string& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    std::vector<std::string> env_s;
    for (char** e = environ; *e; ++e)
      if (std::strncmp(*e, "MW3_FIND_INSTALL=", 17) != 0) env_s.push_back(*e);
    if (search_only) env_s.push_back("MW3_FIND_INSTALL=1");
    std::vector<char*> env;
    for (std::string& e : env_s) env.push_back(e.data());
    env.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, out.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid = 0;
    const int err = posix_spawn(&pid, MW3_BIN, &fa, nullptr, argv.data(), env.data());
    posix_spawn_file_actions_destroy(&fa);
    if (err) return -1;
    int status = 0;
    bool quit = false;
    const auto start = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - start < std::chrono::seconds(60)) {
      if (waitpid(pid, &status, WNOHANG) == pid) {
        quit = true;
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    if (!quit) kill(pid, SIGKILL), waitpid(pid, &status, 0);
    log->clear();
    if (FILE* f = std::fopen(out.c_str(), "r")) {
      char buf[4096];
      for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) log->append(buf, n);
      std::fclose(f);
    }
    return quit && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  };
  std::string log;
  const int none = run(true, &log);
  std::printf("  search only: exit %d\n", none);
  EXPECT(none == 1 && log.find("No MechWarrior 3 install found") != std::string::npos);
  if (!have_fonts()) return;
  const int dev = run(false, &log);
  std::printf("  with the development copy: exit %d\n", dev);
  EXPECT(dev == 0 && log.find("mw3: install " MW3_GAME_DIR) != std::string::npos);
  EXPECT(log.find("saved to mw3.cfg") == std::string::npos);  // the development copy is not saved
}
#endif

// The window's shape (resolution.md step 2, any_resolution): the frame keeps
// its aspect in the window, pillarboxed where they differ, and the cursor
// and the relative mouse map through that rect, not through 640.
// The 1.2 read-me's "you can now enter IP addresses using the numeric
// keypad" (14c's checks): through the SDL host, zInput's characters for the
// keypad's 1..9, 0 and '.' (DIK 0x4f..0x53). On a Mac (no Num Lock; SDL
// reports it off) the host takes it as on, FIX (A); elsewhere they follow
// the lock, as on Windows.
TEST(sdl_keypad_types_an_address) {
  sdlfe::SdlZinHost host(nullptr);
  zin::set_host(&host);
  static const uint32_t kPad[11] = {0x4f, 0x50, 0x51, 0x4b, 0x4c, 0x4d, 0x47, 0x48, 0x49, 0x52, 0x53};
  std::string typed;
  for (uint32_t k : kPad) {
    const uint32_t c = zin::key_char(k);
    typed += c >= 0x20 && c < 0x7f ? static_cast<char>(c) : '#';
  }
  zin::set_host(nullptr);
  std::printf("keypad 1..9, 0, '.': \"%s\"\n", typed.c_str());
#if defined(__APPLE__)
  EXPECT(typed == "1234567890.");
#else
  EXPECT(typed == "1234567890." || (SDL_GetModState() & SDL_KMOD_NUM) == 0);
#endif
}

// A run no player is at (pointer_hands_off.h) types the same whatever the real keyboard is doing. With the host's
// Caps Lock on (faked: SDL_SetModState), zInput's 'b' is 'b' hands-off (the tests, hidden and scripted runs), and 'B'
// in a player's run, as before. (The lobby tests typed their pilots "BEST" and "TEST" with the Mac's Caps Lock on.)
TEST(sdl_hands_off_runs_ignore_the_host_caps_lock) {
  sdlfe::SdlZinHost host(nullptr);
  zin::set_host(&host);
  const SDL_Keymod was = SDL_GetModState();
  const bool hands_off = platform::pointer_hands_off();
  SDL_SetModState(SDL_KMOD_CAPS);
  platform::set_pointer_hands_off(true);
  const uint32_t off = zin::key_char(0x30);  // DIK_B
  platform::set_pointer_hands_off(false);
  const uint32_t player = zin::key_char(0x30);
  platform::set_pointer_hands_off(hands_off);
  SDL_SetModState(was);  // the state it found: the next tests type as before
  zin::set_host(nullptr);
  std::printf("  Caps Lock on: hands-off '%c', a player's '%c'\n", static_cast<char>(off), static_cast<char>(player));
  EXPECT(off == 'b' && player == 'B' && SDL_GetModState() == was);
}

// No system picker opens in a run no player is at (system_pickers.h): every ask answered at once as cancelled
// (SDL's: a list whose first is null), the opener never reached; in a player's run the opener is. SDL's own opener is
// swapped for a stand-in first, so this test can never put a picker on the screen, whatever the guard does.
TEST(sdl_no_picker_opens_in_a_hands_off_run) {
  auto& opener = sdlfe::picker_opener();
  const auto real = opener;
  int opened = 0;
  opener = [&](const sdlfe::PickerAsk&) { ++opened; };
  struct Got {
    int calls = 0;
    bool cancelled = false;
  };
  auto done = [](void* user, const char* const* list, int) {
    auto* g = static_cast<Got*>(user);
    ++g->calls;
    g->cancelled = list && !list[0];
  };
  const bool hands_off = platform::pointer_hands_off();
  platform::set_pointer_hands_off(true);
  Got g;
  int refused = 0;
  for (sdlfe::PickerKind k : {sdlfe::PickerKind::kOpenFile, sdlfe::PickerKind::kOpenFolder, sdlfe::PickerKind::kSaveFile})
    refused += !sdlfe::open_picker({k, done, &g});
  const int opened_off = opened;
  platform::set_pointer_hands_off(false);
  Got p;
  const bool asked = sdlfe::open_picker({sdlfe::PickerKind::kOpenFile, done, &p});
  platform::set_pointer_hands_off(hands_off);
  opener = real;
  std::printf("  hands-off: %d of 3 refused, %d answered cancelled, %d opened; a player's: opened %d\n", refused, g.calls,
              opened_off, opened - opened_off);
  EXPECT(refused == 3 && g.calls == 3 && g.cancelled && opened_off == 0);
  EXPECT(asked && opened == 1 && p.calls == 0);
}

TEST(sdl_window_shape_maps_the_mouse_through_the_frame) {
  auto near = [](float a, float b) { return std::fabs(a - b) < 0.01f; };
  float x = 0, y = 0;
  // 4:3 in 4:3: the whole window, as without the fix.
  const sdlfe::FrameShape v640{640, 480, true};
  const sdlfe::FitRect r43 = sdlfe::fit_rect(1280, 960, v640);
  EXPECT(r43.x == 0 && r43.y == 0 && r43.w == 1280 && r43.h == 960);
  // Fixed 16:9 modes still pillarbox on wider screens. Native custom modes
  // instead use their full shape (resolution_ultrawide_hud_and_pointer_share_the_frame).
  const sdlfe::FitRect r219 = sdlfe::fit_rect(3440, 1440, sdlfe::FrameShape{2560, 1440, true, 853, 480});
  EXPECT(r219.x == 440 && r219.y == 0 && r219.w == 2560 && r219.h == 1440);
  const sdlfe::FitRect r329 = sdlfe::fit_rect(3840, 1080, sdlfe::FrameShape{1920, 1080, true, 853, 480});
  EXPECT(r329.x == 960 && r329.y == 0 && r329.w == 1920 && r329.h == 1080);
  sdlfe::window_to_frame(640, 480, 1280, 960, v640, &x, &y);
  EXPECT(near(x, 320) && near(y, 240));
  EXPECT(near(sdlfe::mickey_scale(1280, 960, v640), 0.5f));
  // 16:9 in 16:9 (mode 11, 1280x720, in a 1920x1080 window).
  const sdlfe::FrameShape v720{1280, 720, true};
  const sdlfe::FitRect r169 = sdlfe::fit_rect(1920, 1080, v720);
  EXPECT(r169.x == 0 && r169.y == 0 && r169.w == 1920 && r169.h == 1080);
  sdlfe::window_to_frame(960, 540, 1920, 1080, v720, &x, &y);
  EXPECT(near(x, 640) && near(y, 360));
  EXPECT(near(sdlfe::mickey_scale(1920, 1080, v720), 1280.0f / 1920.0f));
  // 4:3 in 16:9: pillarboxed, 960x720 at x 160; the bars map outside the frame.
  const sdlfe::FitRect rp = sdlfe::fit_rect(1280, 720, v640);
  EXPECT(rp.x == 160 && rp.y == 0 && rp.w == 960 && rp.h == 720);
  sdlfe::window_to_frame(160, 0, 1280, 720, v640, &x, &y);
  EXPECT(near(x, 0) && near(y, 0));
  sdlfe::window_to_frame(1120, 720, 1280, 720, v640, &x, &y);
  EXPECT(near(x, 640) && near(y, 480));
  sdlfe::window_to_frame(100, 360, 1280, 720, v640, &x, &y);
  EXPECT(x < 0);
  sdlfe::frame_to_window(320, 240, 1280, 720, v640, &x, &y);
  EXPECT(near(x, 640) && near(y, 360));
  EXPECT(near(sdlfe::mickey_scale(1280, 720, v640), 640.0f / 960.0f));
  // 16:9 in 4:3: letterboxed.
  const sdlfe::FitRect rl = sdlfe::fit_rect(1280, 960, v720);
  EXPECT(rl.x == 0 && rl.y == 120 && rl.w == 1280 && rl.h == 720);
  // Without the fix: stretched over the window, the old 640 / width.
  const sdlfe::FrameShape off{640, 480, false};
  const sdlfe::FitRect ro = sdlfe::fit_rect(1280, 720, off);
  EXPECT(ro.x == 0 && ro.w == 1280 && ro.h == 720);
  EXPECT(near(sdlfe::mickey_scale(1280, 720, off), 0.5f));
  // The windows a frame opens: 640x480 at 1280x960 (as before), 1280x720 itself.
  int w = 0, h = 0;
  sdlfe::default_window(v640, &w, &h);
  EXPECT(w == 1280 && h == 960);
  sdlfe::default_window(v720, &w, &h);
  EXPECT(w == 1280 && h == 720);

  // Through the program's own pieces, in a hidden 1280x720 window: zInput's
  // client mapping (SdlZinHost) and the relative mouse (SdlInput).
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return;
  SDL_Window* win = SDL_CreateWindow("mw3 shape test", 1280, 720, SDL_WINDOW_HIDDEN);
  EXPECT(win != nullptr);
  if (!win) return;
  int ww = 0, wh = 0;
  SDL_GetWindowSize(win, &ww, &wh);
  if (ww == 1280 && wh == 720) {
    sdlfe::FrameShape shape{640, 480, true};
    sdlfe::SdlInput input;
    input.window = win;
    input.shape = &shape;
    sdlfe::SdlZinHost host(&input);
    int32_t cx = 1120, cy = 720;
    host.screen_to_client(&cx, &cy);
    EXPECT(cx == 640 && cy == 480);
    cx = 0, cy = 0;
    host.client_to_screen(&cx, &cy);
    EXPECT(cx == 160 && cy == 0);
    int32_t fw = 0, fh = 0;
    host.client_size(&fw, &fh);
    EXPECT(fw == 640 && fh == 480);
    EXPECT(input.open(platform::Input::kMouse));
    input.acquire(platform::Input::kMouse);
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.xrel = 96, e.motion.yrel = 48;
    input.on_event(e);
    platform::MouseState ms;
    input.mouse_state(&ms);
    std::printf("window shape: 96 x 48 window points of motion are %d x %d mickeys (pillarboxed 960 wide)\n", ms.x, ms.y);
    EXPECT(ms.x == 64 && ms.y == 32);  // 640 / 960 of the motion
    input.unacquire(platform::Input::kMouse);
    input.close(platform::Input::kMouse);
    shape = sdlfe::FrameShape{1280, 720, true, 853, 480};  // a mission past mode 10: the 853x480 canvas
    cx = 1280, cy = 720;
    host.screen_to_client(&cx, &cy);
    EXPECT(cx == 853 && cy == 480);
    cx = 640, cy = 360;
    host.screen_to_client(&cx, &cy);
    EXPECT(std::abs(cx - 426) <= 1 && cy == 240);
    host.client_size(&fw, &fh);
    EXPECT(fw == 853 && fh == 480);
    shape = sdlfe::FrameShape{640, 480, true};
    shape.fit = false;  // the fix off: 640 stretched over the window, the old mapping
    cx = 1280, cy = 720;
    host.screen_to_client(&cx, &cy);
    EXPECT(cx == 640 && cy == 480);
  }
  SDL_DestroyWindow(win);
}


// The front end at a 16:9 or 4K window (resolution.md step 5): the menus run
// at mode 5, a 640x480 frame pillarboxed in the window (step 2's fit), so a
// click on each main-menu button's window point lands on that button's
// 640x480 pixel, as in a 640x480 window.
TEST(sdl_menu_clicks_land_on_the_same_buttons_at_any_window) {
  const sdlfe::FrameShape menus{640, 480, true};
  const int32_t buttons[][2] = {{60, 60}, {132, 135}, {60, 210}, {132, 285}, {60, 360}, {400, 360}, {470, 435}};
  const int32_t windows[][2] = {{640, 480}, {1920, 1080}, {3840, 2160}, {2560, 1080}};
  int hits = 0;
  for (const auto& w : windows)
    for (const auto& b : buttons) {
      float wx = 0, wy = 0, fx = 0, fy = 0;
      sdlfe::frame_to_window(b[0] + 0.5f, b[1] + 0.5f, w[0], w[1], menus, &wx, &wy);
      sdlfe::window_to_frame(wx, wy, w[0], w[1], menus, &fx, &fy);
      if (static_cast<int32_t>(fx) == b[0] && static_cast<int32_t>(fy) == b[1]) ++hits;
    }
  std::printf("menu clicks: %d of %d land on their 640x480 buttons\n", hits, 28);
  EXPECT(hits == 28);
  // At 1920x1080 the frame is 1440x1080 at x 240: CAMPAIGN's 60,60 is the window's 375,135.
  float wx = 0, wy = 0;
  sdlfe::frame_to_window(60, 60, 1920, 1080, menus, &wx, &wy);
  EXPECT(std::fabs(wx - 375) < 0.01f && std::fabs(wy - 135) < 0.01f);
}

#if !defined(_WIN32)  // posix_spawn (ours, not on Windows)
// No screen goes black unseen (after item 21's lab, resolution.md section 9):
// the program itself, one run a screen, all at once, each shot through the
// capture path the shots use (--shot). Each shot's share of lit pixels must be
// over a floor, and where a screen has a known colour (the lab's and the
// debriefing's green), that share too. About 20 s.
namespace {
struct ScreenShot {
  const char* name;
  std::vector<std::string> args;
  bool vmode13 = false;
  double lit_floor = 0.3, green_floor = 0.0;
  int width = 1280, height = 960;
};
// The share of lit pixels (any channel over 24) and of green ones (G 40 over
// R and B) in a 32-bit BMP, every 37th pixel; false when it cannot be read.
bool bmp_shares(const std::string& path, int* w, int* h, double* lit, double* green) {
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  std::vector<uint8_t> d;
  uint8_t buf[65536];
  for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) d.insert(d.end(), buf, buf + n);
  std::fclose(f);
  if (d.size() < 54 || d[0] != 'B' || d[1] != 'M') return false;
  auto u32 = [&](size_t at) { return static_cast<uint32_t>(d[at] | d[at + 1] << 8 | d[at + 2] << 16 | d[at + 3] << 24); };
  const uint32_t off = u32(10);
  *w = static_cast<int32_t>(u32(18)), *h = std::abs(static_cast<int32_t>(u32(22)));
  if (d[28] != 32 || off >= d.size()) return false;
  size_t n = 0, l = 0, g = 0;
  for (size_t i = off; i + 3 < d.size(); i += 4 * 37) {
    const int b = d[i], gr = d[i + 1], r = d[i + 2];
    ++n;
    if (std::max({r, gr, b}) > 24) ++l;
    if (gr > r + 40 && gr > b + 40) ++g;
  }
  if (!n) return false;
  *lit = static_cast<double>(l) / n, *green = static_cast<double>(g) / n;
  return true;
}
pid_t spawn_bin(const char* bin, const std::vector<std::string>& args, const std::string& log) {
  std::vector<std::string> a = {bin};
  a.insert(a.end(), args.begin(), args.end());
  std::vector<char*> argv;
  for (std::string& s : a) argv.push_back(s.data());
  argv.push_back(nullptr);
  posix_spawn_file_actions_t fa;
  posix_spawn_file_actions_init(&fa);
  posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  posix_spawn_file_actions_adddup2(&fa, 1, 2);
  pid_t pid = 0;
  const int err = posix_spawn(&pid, bin, &fa, nullptr, argv.data(), environ);
  posix_spawn_file_actions_destroy(&fa);
  return err == 0 ? pid : -1;
}
pid_t spawn_mw3(const std::vector<std::string>& args, const std::string& log) { return spawn_bin(MW3_BIN, args, log); }
// A stand-in mw3's first line: the launcher's asks, its --status (b2: MechWarrior 3's panel) and its --setup (b3: GAME
// FILES' look, install, copies and add), answered by the real mw3, so the stand-in's own steps (its log, its args.txt)
// are only a start's. Its last line is our program version (kVersionLine), without which the launcher never runs a
// program for its status.
const std::string kAsksAsMw3 = std::string("case \"$1\" in --status|--setup) exec \"") + MW3_BIN + "\" \"$@\";; esac\n";
const std::string kVersionLine = std::string("# MW3-PROGRAM") + "-VERSION:v0.0.0-test" + std::string(1, '\0') + "\n";
// mw3launcher, the launcher's own program (docs/launcher.md, The two programs).
// A stale mw3pm beside the build's launcher would make PIRATE'S MOON a live
// entry and move every key walk: none, unless a test names its stand-in.
pid_t spawn_launcher(const std::vector<std::string>& args, const std::string& log) {
  const bool named = std::getenv("MW3_PM_BIN") != nullptr;
  if (!named) setenv("MW3_PM_BIN", "", 1);
  const pid_t pid = spawn_bin(MW3_LAUNCHER_BIN, args, log);
  if (!named) unsetenv("MW3_PM_BIN");
  return pid;
}
// The games' own find screen (launcher split b6): launcher.cpp's older path is built into mw3 and mw3pm only
// (MW3_GAME_FIND_SCREEN), so its checks run through the game's program, its --launcher-shot drawn once.
// MechWarrior 3's here; Pirate's Moon's (MW3PM_BIN, the pm branch's suite) through spawn_bin, as this is MW3's only there.
pid_t spawn_find_screen(const char* bin, const std::vector<std::string>& args, const std::string& log) {
  std::vector<std::string> a = {"--nosound"};
  a.insert(a.end(), args.begin(), args.end());
  return spawn_bin(bin, a, log);
}
// waitpid with a limit: a launcher that never quits is killed and fails its
// test, where a bare wait would hang the whole run.
bool waited(pid_t pid, int* status, int seconds = 120) {
  if (pid <= 0) return false;
  for (int i = 0; i < seconds * 20; ++i) {
    const pid_t got = waitpid(pid, status, WNOHANG);
    if (got == pid) return true;
    if (got < 0) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  std::printf("the launcher ran past %d s: killed\n", seconds);
  kill(pid, SIGKILL);
  waitpid(pid, status, 0);
  return false;
}
}  // namespace

// BT-47 (docs/fixed-clock.md): under the fixed clock the game is the same at any frame rate. c1m1 from its start
// with the controls scripted by step (--step-state: throttle, turns, jump jets, fire, twist), drawn at 15, 30, 59 and
// 143 frames a second (--frame-ms 67: two steps a frame; 7: a step every four or five frames): after 600 steps (20
// s) every mech's matrix, velocity, heat, fuel, coolant, throttle, parts and reloads, the mission clock and the
// game's random seed are the same to the bit. The control: the switch off, 33 and 7 end apart.
TEST(sdl_program_fixed_clock_same_state_at_any_rate) {
  if (!have_fonts()) return;
  const auto run = [](const char* ms, bool on, std::string* digest) {
    const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_fixed_clock_" + ms + (on ? "" : "_off");
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const std::string log = dir + "/out.txt";  // not mw3.log: the program's own log in its write dir
    int status = 0;
    const bool ended = waited(spawn_mw3({"--mission", "c1m1", on ? "--fixed-clock" : "--no-fixed-clock", "--step-state",
                                         "600", "--frame-ms", ms, "--seed", "1999", "--frames", "1000000", "--nosound",
                                         "--hidden", "--write-dir", dir},
                                        log),
                              &status, 180);
    std::string text;
    if (FILE* f = std::fopen(log.c_str(), "r")) {
      char buf[4096];
      for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
      std::fclose(f);
    }
    const size_t at = text.find("mw3: state after 600 steps\n");
    *digest = at == std::string::npos ? std::string() : text.substr(at);
    digest->resize(std::min(digest->size(), digest->find('\n', digest->find("hash ")) + 1));  // BT-51: to the hash line
    const size_t hash = digest->find("hash ");
    std::printf("--frame-ms %s, clock %s: %s (status %d)\n", ms, on ? "on" : "off",
                hash == std::string::npos ? "no state" : digest->substr(hash, 21).c_str(), status);
    if (hash == std::string::npos) std::printf("%s\n", text.substr(text.size() > 1500 ? text.size() - 1500 : 0).c_str());
    return ended && WIFEXITED(status) && WEXITSTATUS(status) == 0 && hash != std::string::npos;
  };
  std::string d33, d67, d17, d7, off33, off7;
  EXPECT(run("33", true, &d33));
  EXPECT(d33.find("mech 1:") != std::string::npos);  // the player and the mission's other mechs
  EXPECT(run("67", true, &d67));
  EXPECT(run("17", true, &d17));
  EXPECT(run("7", true, &d7));
  EXPECT(d67 == d33);
  EXPECT(d17 == d33);
  EXPECT(d7 == d33);
  EXPECT(run("33", false, &off33));
  EXPECT(run("7", false, &off7));
  EXPECT(off33 != off7);
}

// BT-50: the fixed clock is on by default; a test run starts with MW3_CLOCK_DEFAULT=0 (tests/main.cpp), so the tests
// written before keep their path, and what a test names wins: the command line, then mw3.cfg, then the variable.
TEST(sdl_program_clock_default_and_what_names_it) {
  if (!have_fonts()) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_clock_default";
  const auto run = [&](std::vector<std::string> flags, const char* cfg, const char* env) {
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    if (cfg)
      if (std::FILE* f = std::fopen((dir + "/mw3.cfg").c_str(), "w")) std::fputs(cfg, f), std::fclose(f);
    std::vector<std::string> args = {MW3_BIN, "--frames", "5", "--nosound", "--hidden", "--write-dir", dir};
    args.insert(args.end(), flags.begin(), flags.end());
    std::vector<char*> argv;
    for (std::string& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    std::vector<std::string> env_s;
    for (char** e = environ; *e; ++e)
      if (std::strncmp(*e, "MW3_CLOCK_DEFAULT=", 18) != 0) env_s.push_back(*e);
    if (env) env_s.push_back(std::string("MW3_CLOCK_DEFAULT=") + env);
    std::vector<char*> envp;
    for (std::string& e : env_s) envp.push_back(e.data());
    envp.push_back(nullptr);
    const std::string out = dir + "/out.txt";
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, out.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid = 0;
    const int err = posix_spawn(&pid, MW3_BIN, &fa, nullptr, argv.data(), envp.data());
    posix_spawn_file_actions_destroy(&fa);
    int status = 0;
    if (err || !waited(pid, &status, 60)) return std::string("no run");
    std::ifstream in(out);
    const std::string text((std::istreambuf_iterator<char>(in)), {});
    std::string lines;  // every clock line: one per start, so a flag cannot land twice unseen
    for (size_t at = 0; (at = text.find("mw3: game clock: ", at)) != std::string::npos; ++at)
      lines += text.substr(at + 17, text.find('\n', at) - at - 17) + ";";
    std::printf("  %s\n", lines.c_str());
    return lines;
  };
  EXPECT(std::string(std::getenv("MW3_CLOCK_DEFAULT") ? std::getenv("MW3_CLOCK_DEFAULT") : "") == "0");
  EXPECT(run({}, nullptr, "0") == "a step a frame (MW3_CLOCK_DEFAULT);");
  EXPECT(run({}, nullptr, nullptr) == "fixed, 1/30 s steps (default);");
  EXPECT(run({"--fixed-clock"}, nullptr, "0") == "fixed, 1/30 s steps (command line);");
  EXPECT(run({"--no-fixed-clock"}, nullptr, nullptr) == "a step a frame (command line);");
  EXPECT(run({}, "fixedclock=1\n", "0") == "fixed, 1/30 s steps (mw3.cfg);");
  EXPECT(run({}, "fixedclock=0\n", nullptr) == "a step a frame (mw3.cfg);");
  EXPECT(run({"--no-fixed-clock"}, "fixedclock=1\n", nullptr) == "a step a frame (command line);");
}

// BT-50 (docs/fixed-clock.md): the aim preview draws the mouse's motion since the last step (the reticle in mouse
// mode 2, the torso and camera in mode 0 with PRECISE MOUSE) and never takes it: --step-state's script moves the mouse
// in both modes, and the state after 600 steps is the same with the preview on and off, at 4 and at 2 drawings a step.
TEST(sdl_program_aim_preview_never_changes_the_step) {
  if (!have_fonts()) return;
  const auto run = [](const char* ms, bool preview, std::string* digest, long* previews) {
    const std::string dir =
        std::string(MW3_TEST_TMP) + "/sdl_aim_preview_" + ms + (preview ? "" : "_off");
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const std::string log = dir + "/out.txt";
    std::vector<std::string> args = {"--mission", "c1m1", "--fixed-clock", "--precise-mouse", "--step-state", "600",
                                     "--frame-ms", ms, "--seed", "1999", "--frames", "1000000", "--nosound",
                                     "--hidden", "--write-dir", dir};
    if (!preview) args.push_back("--no-aim-preview");
    int status = 0;
    const bool ended = waited(spawn_mw3(args, log), &status, 180);
    std::string text;
    if (FILE* f = std::fopen(log.c_str(), "r")) {
      char buf[4096];
      for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
      std::fclose(f);
    }
    const size_t p = text.find("mw3: aim previews ");
    *previews = p == std::string::npos ? -1 : std::atol(text.c_str() + p + 18);
    const size_t at = text.find("mw3: state after 600 steps\n");
    *digest = at == std::string::npos ? std::string() : text.substr(at);
    digest->resize(std::min(digest->size(), digest->find('\n', digest->find("hash ")) + 1));  // BT-51: to the hash line
    const size_t hash = digest->find("hash ");
    std::printf("--frame-ms %s, preview %s: %s, %ld previewed (status %d)\n", ms, preview ? "on" : "off",
                hash == std::string::npos ? "no state" : digest->substr(hash, 21).c_str(), *previews, status);
    return ended && WIFEXITED(status) && WEXITSTATUS(status) == 0 && hash != std::string::npos;
  };
  std::string on7, off7, on17, off17;
  long n_on7 = 0, n_off7 = 0, n_on17 = 0, n_off17 = 0;
  EXPECT(run("7", true, &on7, &n_on7));
  EXPECT(run("7", false, &off7, &n_off7));
  EXPECT(run("17", true, &on17, &n_on17));
  EXPECT(run("17", false, &off17, &n_off17));
  EXPECT(n_on7 > 100 && n_on17 > 50);  // it drew the motion
  EXPECT(n_off7 == 0 && n_off17 == 0);
  EXPECT(on7 == off7);
  EXPECT(on17 == off17);
  EXPECT(on7 == on17);
}

// The program confines its names (zutl::Mounts::confined): a dialog named
// "..\\secret.zrd" is refused though the file sits beside the write dir, and
// The log says so; a dialog the game has still loads.
TEST(sdl_program_names_stay_inside_the_game_folders) {
  if (!have_fonts()) return;
  const std::string root = std::string(MW3_TEST_TMP) + "/sdl_confined";
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root + "/wd");
  if (std::FILE* f = std::fopen((root + "/secret.zrd").c_str(), "w")) std::fputs("(MAINMENU ())\n", f), std::fclose(f);
  // The dialog start runs until Escape, so each run is stopped once its
  // answer (the dialog bound, or not found) is in the log, or after 60 s.
  auto run = [&](const char* file, const char* name) {
    const std::string log = root + "/mw3.log";
    const pid_t pid = spawn_mw3({"--dialog", file, name, "--nosound", "--hidden", "--write-dir", root + "/wd"}, log);
    std::string out;
    for (int i = 0; pid > 0 && i < 600; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      std::ifstream in(log);
      out.assign(std::istreambuf_iterator<char>(in), {});
      if (out.find("not found") != std::string::npos || out.find("objects bound") != std::string::npos) break;
    }
    int status = 0;
    if (pid > 0) kill(pid, SIGKILL), waitpid(pid, &status, 0);
    return out;
  };
  const std::string out = run("..\\secret.zrd", "MAINMENU");
  EXPECT(out.find("../secret.zrd is outside the game's folders, not opened") != std::string::npos);
  EXPECT(out.find("not found") != std::string::npos);
  const std::string ok = run("dialog.zrd", "MAINMENU");
  EXPECT(ok.find("outside the game's folders") == std::string::npos && ok.find("objects bound") != std::string::npos);
}

TEST(sdl_program_screens_are_not_blank) {
  if (!have_fonts()) return;
  const std::vector<std::string> ia = {"--click-at", "60,210@40", "--tap", "0x14@70", "--tap", "0x12@74", "--tap",
                                       "0x1f@78",    "--tap",     "0x14@82", "--click-at", "470,320@100"};
  auto with = [](std::vector<std::string> a, std::initializer_list<const char*> more) {
    for (const char* m : more) a.push_back(m);
    return a;
  };
  std::vector<ScreenShot> shots = {
      {"main menu", {"--shot-frame", "300"}},
      {"pilot", {"--click-at", "60,60@40", "--shot-frame", "200"}},
      {"briefing", {"--briefing", "c1m1", "--shot-frame", "2500"}, false, 0.3, 0.3},
      {"lab chassis", {"--lab-mech", "9", "--shot-frame", "2720"}, false, 0.3, 0.2},
      {"lab criticals", {"--lab-mech", "9", "--click-at", "150,450@2700", "--shot-frame", "2900"}, false, 0.3, 0.2},
      {"lab groups", {"--lab-mech", "9", "--click-at", "265,450@2700", "--shot-frame", "2900"}, false, 0.3, 0.2},
      {"action", with(ia, {"--shot-frame", "300"})},
      // The missions' frames at 33 ms of game time each, whatever the build's speed.
      {"mission", {"--mission", "c1m1", "--frame-ms", "33", "--shot-frame", "700"}},
      {"mission mode 13", {"--mission", "c1m1", "--frame-ms", "33", "--shot-frame", "700"}, true, 0.3, 0.0, 1920, 1080},
      {"pause", {"--mission", "c1m1", "--frame-ms", "33", "--tap", "0x01@750", "--shot-frame", "800"}},
      {"debriefing", {"--briefing", "c1m1", "--frame-ms", "33", "--click-at", "556,435@2600", "--win", "60", "--shot-frame", "4200"},
       false, 0.3, 0.3},
  };
  const std::string root = std::string(MW3_TEST_TMP) + "/sdl_screens";
  std::filesystem::remove_all(root);
  std::vector<pid_t> pids;
  for (size_t i = 0; i < shots.size(); ++i) {
    const std::string dir = root + "/" + std::to_string(i);
    std::filesystem::create_directories(dir);
    if (shots[i].vmode13)  // the mission's screen mode 13 (1920x1080), as the graphics options save it
      if (std::FILE* f = std::fopen((dir + "/settings.reg").c_str(), "w")) {
        std::fputs("Windows Registry Editor Version 5.00\n\n[HKEY_CURRENT_USER\\SOFTWARE\\MicroProse\\MechWarrior 3\\1.0]\n"
                   "\"InGameVMode\"=dword:0000000d\n", f);
        std::fclose(f);
      }
    std::vector<std::string> a = shots[i].args;
    for (const char* x : {"--shot", "", "--nosound", "--hidden", "--write-dir", ""}) a.push_back(x);
    a[a.size() - 5] = dir + "/shot.bmp";
    a.back() = dir;
    pids.push_back(spawn_mw3(a, dir + "/mw3.log"));
  }
  const auto start = std::chrono::steady_clock::now();
  for (pid_t& pid : pids) {
    if (pid <= 0) continue;
    int status = 0;
    while (waitpid(pid, &status, WNOHANG) != pid) {
      if (std::chrono::steady_clock::now() - start > std::chrono::seconds(180)) {
        kill(pid, SIGKILL), waitpid(pid, &status, 0);
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
  }
  for (size_t i = 0; i < shots.size(); ++i) {
    const ScreenShot& s = shots[i];
    int w = 0, h = 0;
    double lit = 0, green = 0;
    const bool read = pids[i] > 0 && bmp_shares(root + "/" + std::to_string(i) + "/shot.bmp", &w, &h, &lit, &green);
    std::printf("screen %-16s %dx%d lit %.3f green %.3f\n", s.name, w, h, lit, green);
    EXPECT(read && w == s.width && h == s.height);
    EXPECT(lit > s.lit_floor);
    EXPECT(green >= s.green_floor);
  }
  std::printf("screens: %zu shot in %.0f s\n", shots.size(),
              std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
}

// The campaign as a player plays it (--campaign-chain, campaign_chain.h;
// MW3_CAMPAIGN=1, about 2 minutes). A new pilot through Op 1 then, after
// the app's quit, the same write dir resumed to the end; and a new pilot
// through all 20 missions in one session. Every briefing the two reach must
// read the same (the store, the salvage, the slot, the lance, the bases);
// the resume starts where the first half ended; each run's census is 0
// outside the known table; both end through the win movie, the credits
// pressed once by the main menu and back to a main menu that works; every
// briefing and debriefing shot is lit, and green. A third run wins Op 1 by
// kills, its salvage followed into the store and the lab (below).
static void campaign_chain_run(bool clock) {
  if (!have_fonts() || !std::getenv("MW3_CAMPAIGN")) return;
  const std::string root = std::string(MW3_TEST_TMP) + "/sdl_campaign_chain" + (clock ? "_fixed_clock" : "");
  std::filesystem::remove_all(root);
  const std::string split = root + "/split", single = root + "/single", kills = root + "/kills", retry = root + "/retry";
  const std::string fast = root + "/fast";  // FastMenu (-seasick): the salvage screen's still picture
  std::filesystem::create_directories(retry);
  std::filesystem::create_directories(split);
  std::filesystem::create_directories(single);
  std::filesystem::create_directories(kills);
  std::filesystem::create_directories(fast);
  // Every run on a 33 ms frame clock with a fixed seed (--seed, ours): each
  // mission's start reseeds rand (0x00501ab0, 0x00508fc0), so a mission plays
  // the same in the split and the whole run.
  auto args = [clock](const std::string& chain, const std::string& dir) {
    std::vector<std::string> v{"--campaign-chain", chain, "--verbose", "--nosound", "--hidden", "--write-dir", dir,
                               "--frame-ms", "33", "--seed", "1999"};
    if (clock) v.push_back("--fixed-clock");
    return v;
  };
  auto wait = [](pid_t pid) {
    int status = 0;
    const auto start = std::chrono::steady_clock::now();
    while (pid > 0 && waitpid(pid, &status, WNOHANG) != pid) {
      if (std::chrono::steady_clock::now() - start > std::chrono::seconds(900)) {
        kill(pid, SIGKILL), waitpid(pid, &status, 0);
        return false;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    return pid > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0;
  };
  const auto start = std::chrono::steady_clock::now();
  const pid_t whole = spawn_mw3(args("new:20", single), single + "/run.log");
  // c1m3's bases drive about 2.5 km to Charlie; unseeded, their wander made
  // its win frame vary from 7k to over 40k.
  const pid_t by_kills = spawn_mw3(args("kills:4", kills), kills + "/run.log");
  // Op 1 with each mission failed once first (the pause's REPLAY), then won.
  const pid_t by_retry = spawn_mw3(args("retry:4", retry), retry + "/run.log");
  std::vector<std::string> fast_args = args("kills:2", fast);
  fast_args.push_back("-seasick");
  const pid_t by_fast = spawn_mw3(fast_args, fast + "/run.log");
  const bool first_ok = wait(spawn_mw3(args("new:4", split), split + "/run1.log"));
  const bool second_ok = wait(spawn_mw3(args("resume:16", split), split + "/run2.log"));
  const bool whole_ok = wait(whole);
  const bool kills_ok = wait(by_kills);
  const bool retry_ok = wait(by_retry);
  const bool fast_ok = wait(by_fast);
  EXPECT(first_ok && second_ok && whole_ok && kills_ok && retry_ok && fast_ok);
  auto read = [](const std::string& path) {
    std::string t;
    if (std::FILE* f = std::fopen(path.c_str(), "r")) {
      char buf[4096];
      for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) t.append(buf, n);
      std::fclose(f);
    }
    return t;
  };
  // "mw3: chain briefing <mission>: <state>, wins N": by mission, in order.
  auto briefings = [](const std::string& log) {
    std::vector<std::pair<std::string, std::string>> out;
    size_t at = 0;
    while ((at = log.find("mw3: chain briefing ", at)) != std::string::npos) {
      const size_t end = log.find('\n', at), colon = log.find(": ", at + 20);
      const size_t wins = log.rfind(", wins ", end);
      if (end == std::string::npos || colon == std::string::npos || wins == std::string::npos || colon > end) break;
      out.push_back({log.substr(at + 20, colon - at - 20), log.substr(colon + 2, wins - colon - 2)});
      at = end;
    }
    return out;
  };
  const std::string l1 = read(split + "/run1.log"), l2 = read(split + "/run2.log"), lw = read(single + "/run.log");
  const auto b1 = briefings(l1), b2 = briefings(l2), bw = briefings(lw);
  std::printf("campaign chain: %zu + %zu briefings split, %zu in one session, in %.0f s\n", b1.size(), b2.size(),
              bw.size(), std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
  EXPECT(b1.size() == 5 && b2.size() == 16 && bw.size() == 20);  // the resume's first is the first run's last
  // The resume starts at the mission and with the game the first run ended on.
  EXPECT(!b1.empty() && !b2.empty() && b1.back() == b2.front());
  if (!b2.empty()) std::printf("  resumed at %s: %s\n", b2.front().first.c_str(), b2.front().second.c_str());
  // Every mission reads the same split and whole, the stores' unit totals
  // included: seeded on the frame clock, a mission spends the same ammunition
  // either way (on the real clock 10 rounds of weapon 17's in c4m2 could go
  // in one run and not the other).
  std::vector<std::pair<std::string, std::string>> joined(b1.begin(), b1.end());
  if (!b2.empty()) joined.insert(joined.end(), b2.begin() + 1, b2.end());
  int same = 0;
  for (size_t i = 0; i < joined.size() && i < bw.size(); ++i) {
    if (joined[i] == bw[i]) ++same;
    else std::printf("  differs at %s:\n    split %s\n    whole %s\n", bw[i].first.c_str(), joined[i].second.c_str(), bw[i].second.c_str());
  }
  EXPECT(same == 20);
  for (const std::string* l : {&l1, &l2, &lw}) EXPECT(l->find("mw3: 0 original functions reached that are not ported") != std::string::npos);
  EXPECT(l2.find("mw3: chain credits after 16 wins (entered 1)") != std::string::npos);
  EXPECT(lw.find("mw3: chain credits after 20 wins (entered 1)") != std::string::npos);
  // The campaign's end, state by state as the app entered them after c4bm6's
  // CONTINUE: the win movie (none is played yet, so it lasts its one
  // update), the main menu, whose enter presses CREDITS by the flag the
  // movie set, the credits once; their CANCEL back to the main menu, whose
  // NEW CAMPAIGN reaches the pilot screen.
  auto end_states = [](const std::string& log) {
    std::string out;
    size_t at = log.rfind("CONTINUE (wins ");
    while (at != std::string::npos && (at = log.find("mw3: chain state ", at)) != std::string::npos) {
      at += 17;
      out += (out.empty() ? "" : ", ") + log.substr(at, log.find(" (frame", at) - at);
    }
    return out;
  };
  const std::string end_seq = "Win Movie State, Main State, Credits State, Main State, Campaign State, Pilot State";
  for (const std::string* l : {&l2, &lw}) {
    std::printf("  the end: %s\n", end_states(*l).c_str());
    EXPECT(end_states(*l) == end_seq);
    EXPECT(l->find("mw3: chain pilot screen again after the credits (credits entered 1)") != std::string::npos);
  }
  // Op 1 won by kills (campaign.md section 14): every enemy shot through
  // zWeapon's impact until it dies, then the places the objectives' valves
  // name, the MFB command (c1m3's bases to Charlie), Exit Mission once won. Each debriefing's salvage is the mission's
  // store, traced to the kills (each mech's and vehicle's its own weapons),
  // the objectives and the win's lance; SALVAGE moves its weapons into the
  // store; the lab fits one, and the next mission's mech carries it.
  const std::string lk = read(kills + "/run.log");
  auto core_frame_of = [](const std::string& log, const char* what) {
    const size_t at = log.find(what), f = at == std::string::npos ? at : log.find("core frame ", at);
    return f == std::string::npos ? std::string("?") : log.substr(f + 11, log.find(')', f) - f - 11);
  };
  auto count = [](const std::string& log, const char* what) {
    int n = 0;
    for (size_t at = 0; (at = log.find(what, at)) != std::string::npos; ++at) ++n;
    return n;
  };
  const int won = count(lk, "mw3: chain won op 1 mission "), by_win = count(lk, "not won by its kills");
  const int matches = count(lk, "the win's lance"), matched = count(lk, "}: matches");
  const int moved = count(lk, "mw3: chain salvage weapons moved"), moved_ok = count(lk, "}: moved\n");
  const int fitted = count(lk, "mw3: chain lab: salvaged weapon"), carried = count(lk, "): fitted\n");
  std::printf("  by kills: %d won by their objectives, %d as --win (c1m3 at core frame %s); %d of %d debriefings' salvage matched, %d of %d "
              "SALVAGE moved, %d fitted, %d carried; %d kills (%d not their weapons)\n",
              won, by_win, core_frame_of(lk, "mw3: chain won op 1 mission 3 by ").c_str(), matched, matches, moved_ok, moved, fitted, carried, count(lk, "mw3: chain killed "),
              count(lk, "NOT its weapons"));
  EXPECT(won == 4 && by_win == 0);
  EXPECT(lk.find("mw3: chain won op 1 mission 3 by ") != std::string::npos);
  EXPECT(matches == 4 && matched == 4);
  EXPECT(moved == 3 && moved_ok == 3 && fitted == 3 && carried == 3);
  EXPECT(count(lk, "NOT its weapons") == 0 && count(lk, "mw3: chain killed mech ") >= 10);
  // The vehicles carry their weapons (0x004b4660, weapons.md): an armed one's
  // salvage is all of them or, on the coin, none; the trucks carry nothing.
  int veh_weapons = 0, veh_coin = 0, veh_unarmed = 0;
  for (size_t at = 0; (at = lk.find("mw3: chain killed vehicle ", at)) != std::string::npos; ++at) {
    const std::string l = lk.substr(at, lk.find('\n', at) - at);
    auto ends = [&](const std::string& e) { return l.size() >= e.size() && l.compare(l.size() - e.size(), e.size(), e) == 0; };
    veh_weapons += ends(", its weapons"), veh_coin += ends(", none (the coin)"), veh_unarmed += ends(", unarmed");
  }
  std::printf("  vehicles killed: %d salvaged their weapons, %d none on the coin, %d unarmed\n", veh_weapons, veh_coin, veh_unarmed);
  EXPECT(veh_weapons >= 5 && veh_weapons + veh_coin > veh_unarmed);
  EXPECT(lk.find("mw3: chain done at op 2 mission 1 after 4 wins") != std::string::npos);
  // The debriefing's rows are the mission's objectives, scored (campaign.md section 3).
  EXPECT(lk.find("rows after op 1 mission 1: Primary Objectives | Take Com. Center Offline | 2500 | ") != std::string::npos);
  EXPECT(lk.find("Secondary Objectives | Destroy Smoke Jaguar Forces | ") != std::string::npos);
  EXPECT(lk.find("mw3: 0 original functions reached that are not ported") != std::string::npos);
  // The retries (campaign.md section 14, The retry): a lost mission is
  // briefed again (0x0047ac20 reads the loss), its animations reset
  // (0x0050ad60), and each is then won by its objectives; c1m3's buildings
  // stood again for it.
  const std::string lr = read(retry + "/run.log");
  const int failed = count(lr, "on purpose (");
  const int retried_won = count(lr, "mw3: chain won op 1 mission "), retried_by_win = count(lr, "not won by its kills");
  std::printf("  retries: %d failed on purpose, then %d won by their objectives, %d as --win (c1m3 at core frame %s)\n",
              failed, retried_won, retried_by_win, core_frame_of(lr, "mw3: chain won op 1 mission 3 by ").c_str());
  EXPECT(failed == 4 && retried_won == 4 && retried_by_win == 0);
  EXPECT(lr.find("mw3: chain done at op 2 mission 1 after 4 wins") != std::string::npos);
  EXPECT(lr.find("mw3: 0 original functions reached that are not ported") != std::string::npos);
  int shots = 0, lit_ok = 0;
  for (const std::string& dir : {split, single, kills})
    for (const auto& f : std::filesystem::directory_iterator(dir)) {
      const std::string name = f.path().filename().string();
      if (name.rfind("chain_", 0) != 0 || name.find("_salvage") != std::string::npos) continue;  // below
      int w = 0, h = 0;
      double lit = 0, green = 0;
      ++shots;
      // A briefing is its map: some are dark (c1m4's water) or grey-green
      // (c3m6's); the debriefing is the green panels.
      const bool debrief = name.find("debriefing") != std::string::npos;
      if (bmp_shares(f.path().string(), &w, &h, &lit, &green) && lit > (debrief ? 0.3 : 0.15) &&
          (!debrief || green > 0.3))
        ++lit_ok;
      else std::printf("  shot %s: lit %.3f green %.3f\n", name.c_str(), lit, green);
    }
  std::printf("  %d of %d briefing and debriefing shots lit\n", lit_ok, shots);
  EXPECT(shots == 90 && lit_ok == shots);  // 81, and the kills run's 5 briefings and 4 debriefings
  // The salvage screen, shot the first time each run reaches it: lit green panels; with FastMenu on (its still
  // picture, 0x00486ed0's bake) the same picture as the kills run's without it (both op 1 mission 2, seeded).
  int salvage = 0, salvage_lit = 0;
  std::string kills_shot, fast_shot;
  for (const std::string& dir : {split, single, kills, fast})
    for (const auto& f : std::filesystem::directory_iterator(dir)) {
      const std::string name = f.path().filename().string();
      if (name.rfind("chain_", 0) != 0 || name.find("_salvage") == std::string::npos) continue;
      int w = 0, h = 0;
      double lit = 0, green = 0;
      ++salvage;
      if (bmp_shares(f.path().string(), &w, &h, &lit, &green) && lit > 0.3 && green > 0.3) ++salvage_lit;
      else std::printf("  shot %s: lit %.3f green %.3f\n", name.c_str(), lit, green);
      if (dir == kills) kills_shot = read(f.path().string());
      if (dir == fast) fast_shot = read(f.path().string());
    }
  const std::string lf = read(fast + "/run.log");
  std::printf("  salvage screens: %d shot, %d lit; FastMenu on %d, its shot the same as without %d\n", salvage, salvage_lit,
              lf.find("mw3: chain salvage screen, FastMenu on") != std::string::npos, !fast_shot.empty() && fast_shot == kills_shot);
  EXPECT(salvage >= 2 && salvage_lit == salvage && lf.find("mw3: chain salvage screen, FastMenu on") != std::string::npos);
  EXPECT(lk.find("mw3: chain salvage screen, FastMenu off") != std::string::npos);
  EXPECT(!fast_shot.empty() && fast_shot == kills_shot);
}
// The same under the fixed clock (BT-51, docs/fixed-clock.md): --fixed-clock at the same 33 ms frame, about a step a
// frame, so the waits counted in frames shown hold.
TEST(sdl_program_campaign_chain) { campaign_chain_run(false); }
TEST(sdl_program_campaign_chain_fixed_clock) { campaign_chain_run(true); }

// The whole campaign by its own objectives (MW3_CAMPAIGN_ALL=1, about 5
// minutes): a new pilot's kills chain through all 20 missions, seeded on the
// 33 ms clock. Each is won by its objectives (campaign.md section 14: the
// shooting, the reach_area walks, the valves' regions, the MFB command from
// a valve's net link), never by the chain's --win fallback; the census 0;
// the credits at the end. The frames are printed, not pinned: the check to
// run after a change to the AI, the objectives, the scripts or the nets
// (program.md).
TEST(sdl_program_campaign_by_objectives) {
  if (!have_fonts() || !std::getenv("MW3_CAMPAIGN_ALL")) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_campaign_objectives";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  const auto start = std::chrono::steady_clock::now();
  const pid_t pid = spawn_mw3({"--campaign-chain", "kills:20", "--verbose", "--nosound", "--hidden", "--write-dir", dir,
                               "--frame-ms", "33", "--seed", "1999"},
                              dir + "/run.log");
  int status = 0;
  bool done = pid > 0;
  while (done && waitpid(pid, &status, WNOHANG) != pid) {
    // a mission that misses its objectives runs to the chain's 40000-frame guard, about 5 minutes more each
    if (std::chrono::steady_clock::now() - start > std::chrono::seconds(3600)) {
      kill(pid, SIGKILL), waitpid(pid, &status, 0);
      done = false;
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
  }
  EXPECT(done && WIFEXITED(status) && WEXITSTATUS(status) == 0);
  std::string log;
  if (std::FILE* f = std::fopen((dir + "/run.log").c_str(), "r")) {
    char buf[4096];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) log.append(buf, n);
    std::fclose(f);
  }
  // "mw3: chain won op O mission M by K kills (H hits, core frame F)": by mission, in order.
  int won = 0;
  std::string frames;
  for (size_t at = 0; (at = log.find("mw3: chain won op ", at)) != std::string::npos; ++at) {
    const size_t by = log.find(" by ", at), f = log.find("core frame ", at), end = log.find('\n', at);
    if (by == std::string::npos || f == std::string::npos || f > end) break;
    ++won;
    frames += "  " + log.substr(at + 15, by - at - 15) + " at core frame " + log.substr(f + 11, log.find(')', f) - f - 11) + "\n";
  }
  int by_win = 0;
  for (size_t at = 0; (at = log.find("not won by its kills", at)) != std::string::npos; ++at) {
    const size_t b = log.rfind("mw3: chain ", at);
    std::printf("  NOT by its objectives: %s\n", log.substr(b + 11, at - b - 11).c_str());
    ++by_win;
  }
  std::printf("campaign by objectives: %d of 20 won, %d as --win, in %.0f s\n%s", won, by_win,
              std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), frames.c_str());
  EXPECT(won == 20 && by_win == 0);
  EXPECT(log.find("mw3: chain credits after 20 wins (entered 1)") != std::string::npos);
  EXPECT(log.find("mw3: 0 original functions reached that are not ported") != std::string::npos);
}
// Instant Action played through (MW3_CAMPAIGN=1, about 2 minutes;
// --action-chain, modes_chain.h, campaign.md section 15): a new pilot from
// the main menu's INSTANT ACTION, each of the Action screen's 4 worlds and 5
// scenarios with a line-up, ACCEPT, LAUNCH. A round is won (the enemies shot
// until the objectives end it; Battle Waves and Progression two waves
// cleared, then the pause's QUIT) or lost (the pause's REPLAY); CONTINUE
// plays the next round the other way, ABORT tallies it through the IA Dummy
// State back to the Action screen. Every case tallied as the exe tallies
// (Attack's and Defend's wins and losses), the census 0.
static void action_chain_run(bool clock) {
  if (!have_fonts() || !std::getenv("MW3_CAMPAIGN")) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_action_chain" + (clock ? "_fixed_clock" : "");
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  const auto start = std::chrono::steady_clock::now();
  std::vector<std::string> args{"--action-chain", "all", "--verbose", "--nosound", "--hidden", "--write-dir", dir,
                                "--frame-ms", "33", "--seed", "1999"};
  if (clock) args.push_back("--fixed-clock");
  const pid_t pid = spawn_mw3(args, dir + "/run.log");
  int status = 0;
  bool done = pid > 0;
  while (done && waitpid(pid, &status, WNOHANG) != pid) {
    if (std::chrono::steady_clock::now() - start > std::chrono::seconds(900)) {
      kill(pid, SIGKILL), waitpid(pid, &status, 0);
      done = false;
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
  }
  EXPECT(done && WIFEXITED(status) && WEXITSTATUS(status) == 0);
  std::string log;
  if (std::FILE* f = std::fopen((dir + "/run.log").c_str(), "r")) {
    char buf[4096];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) log.append(buf, n);
    std::fclose(f);
  }
  auto count = [&](const char* what) {
    int n = 0;
    for (size_t at = 0; (at = log.find(what, at)) != std::string::npos; ++at) ++n;
    return n;
  };
  const int won = count("won by its objectives at core frame"), cleared = count("cleared at core frame");
  const int lost = count(" lost at core frame"), not_won = count("NOT won by its objectives");
  std::printf("action chain: %d rounds won by their objectives, %d by two waves cleared, %d lost, %d not won, in %.0f s\n",
              won, cleared, lost, not_won, std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
  for (size_t at = 0; (at = log.find("mw3: modes case ", at)) != std::string::npos; ++at)
    if (log.compare(log.find(':', at + 16), 7, ": world") != 0) std::printf("  %s\n", log.substr(at + 11, log.find('\n', at) - at - 11).c_str());
  EXPECT(won == 12 && cleared == 8 && lost == 20 && not_won == 0);  // 12 cases end on their objectives, 8 on waves
  // A round of waves left by QUIT (not ended, so a round less): 1000 a wave
  // and a hundred for each round left at each, by the wave it stopped on.
  int wave_scores = 0, wave_scores_ok = 0;
  for (size_t at = 0; (at = log.find(" cleared at core frame", at)) != std::string::npos; ++at) {
    const size_t start = log.rfind("waves ", at), rows = log.find("debriefing rows", at), eol = log.find('\n', rows);
    int first = 0, defeated = 0, total = -1;
    std::sscanf(log.c_str() + start, "waves %d", &first);
    const std::string line = log.substr(rows, eol - rows);
    if (const size_t m = line.find("Mechs Defeated | "); m != std::string::npos) defeated = std::atoi(line.c_str() + m + 17);
    if (const size_t m = line.find("Mission Total | "); m != std::string::npos) total = std::atoi(line.c_str() + m + 16);
    ++wave_scores;
    wave_scores_ok += total == 2000 + (first + 1) * 100 + first * 100 + defeated;
  }
  std::printf("  %d rounds of waves, %d scored by their waves\n", wave_scores, wave_scores_ok);
  EXPECT(wave_scores == 8 && wave_scores_ok == 8);
  EXPECT(log.find("mw3: modes done: 20 cases, 20 tallied as expected, 0 not") != std::string::npos);
  EXPECT(log.find("mw3: 0 original functions reached that are not ported") != std::string::npos);
}
// The same under the fixed clock (BT-51, docs/fixed-clock.md): --fixed-clock at the same 33 ms frame, about a step a
// frame, so the waits counted in frames shown hold.
TEST(sdl_program_action_chain) { action_chain_run(false); }
TEST(sdl_program_action_chain_fixed_clock) { action_chain_run(true); }

// Training played through (MW3_CAMPAIGN=1, about a minute; --action-chain
// training, modes_chain.h, campaign.md section 16): a new pilot from the main
// menu's TRAINING, t1's four missions as the pilot screen offers them, each
// lesson's primary objectives met as a player meets them (the commands'
// keys with their modifiers, the throttle held, facing and aiming, the
// weapons, the valves' regions and the AI records' triggers). All four
// passed by their lessons, none stuck, the program's exit clean (m4's
// pocket mode left at the mission's end crashed it), the census 0.
static void training_chain_run(bool clock) {
  if (!have_fonts() || !std::getenv("MW3_CAMPAIGN")) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_training_chain" + (clock ? "_fixed_clock" : "");
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  const auto start = std::chrono::steady_clock::now();
  std::vector<std::string> args{"--action-chain", "training", "--verbose", "--nosound", "--hidden", "--write-dir", dir,
                                "--frame-ms", "33", "--seed", "1999"};
  if (clock) args.push_back("--fixed-clock");
  const pid_t pid = spawn_mw3(args, dir + "/run.log");
  int status = 0;
  bool done = pid > 0;
  while (done && waitpid(pid, &status, WNOHANG) != pid) {
    if (std::chrono::steady_clock::now() - start > std::chrono::seconds(900)) {
      kill(pid, SIGKILL), waitpid(pid, &status, 0);
      done = false;
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
  }
  const bool clean = done && WIFEXITED(status) && WEXITSTATUS(status) == 0;
  std::string log;
  if (std::FILE* f = std::fopen((dir + "/run.log").c_str(), "r")) {
    char buf[4096];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) log.append(buf, n);
    std::fclose(f);
  }
  auto count = [&](const char* what) {
    int n = 0;
    for (size_t at = 0; (at = log.find(what, at)) != std::string::npos; ++at) ++n;
    return n;
  };
  const int won = count("won by its lessons"), lessons = count(" done at core frame"), stuck = count("NOT met after");
  std::printf("training chain: %d missions won by their lessons, %d lessons met, %d stuck, exit %s, in %.0f s\n", won,
              lessons, stuck, clean ? "clean" : "NOT clean",
              std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
  EXPECT(clean);
  EXPECT(won == 4 && stuck == 0 && lessons >= 40);
  EXPECT(log.find("mw3: modes training done: 4 missions passed by their lessons") != std::string::npos);
  EXPECT(log.find("mw3: 0 original functions reached that are not ported") != std::string::npos);
}
// The same under the fixed clock (BT-51, docs/fixed-clock.md): --fixed-clock at the same 33 ms frame, about a step a
// frame, so the waits counted in frames shown hold.
TEST(sdl_program_training_chain) { training_chain_run(false); }
TEST(sdl_program_training_chain_fixed_clock) { training_chain_run(true); }
#endif

#if !defined(_WIN32)  // posix_spawn (ours, not on Windows)
// The movies through the Indeo helper's pipe (ours; fmv.md, The Indeo
// helper), its stand-in answering from one imported movie: the client's
// calls give what the imported stream gives in-process, and mw3 plays the
// movie through the pipe as through the files (the same frames drawn, the
// same picture); a helper that does not start falls back to the files.
TEST(sdl_movies_through_the_indeo_helper_pipe) {
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!std::filesystem::exists(MW3_IMPORT_BIN, ec) || !std::filesystem::exists(install + "/video/C1M2.AVI", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_indeo";
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir, ec);
  auto run = [&](std::vector<std::string> args, const std::string& name) {
    std::vector<char*> argv;
    for (std::string& s : args) argv.push_back(s.data());
    argv.push_back(nullptr);
    const std::string log = dir + "/" + name + ".log";
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid = 0;
    int status = -1;
    if (posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), environ) == 0) waitpid(pid, &status, 0);
    posix_spawn_file_actions_destroy(&fa);
    std::string text;
    if (std::FILE* f = std::fopen(log.c_str(), "r")) {
      char buf[4096];
      for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
      std::fclose(f);
    }
    return text;
  };
  run({MW3_IMPORT_BIN, "--install", install, "--write-dir", dir, "--only", "c1m2"}, "import");
  if (!std::filesystem::exists(dir + "/video/c1m2.fmv", ec)) return;  // no FFmpeg in this importer
  setenv("MW3_FAKE_INDEO_DIR", (dir + "/video").c_str(), 1);
  SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "MW3_FAKE_INDEO_DIR", (dir + "/video").c_str(), true);

  // The client against the stream it stands for.
  {
    sdlfe::SdlVfwHelper h(MW3_FAKE_INDEO, "Ir50_32.dll");
    EXPECT(h.ready());
    std::printf("  helper: %s\n", h.hello().c_str());
    auto local = mech3::MovieStream::open(dir + "/video/c1m2", 0x73646976);
    auto local_a = mech3::MovieStream::open(dir + "/video/c1m2", 0x73647561);
    uint32_t v = 0, s = 0;
    EXPECT(h.open(install + "/video/C1M2.AVI", 0x73646976, &v) == 0 && v != 0);
    EXPECT(h.open(install + "/video/C1M2.AVI", 0x73647561, &s) == 0 && s != 0 && s != v);
    if (local && local_a && v && s) {
      std::vector<uint8_t> f;
      EXPECT(h.format(v, &f) == 0 && f == local->info().video_format);
      zfmv::AviStreamInfo info;
      EXPECT(h.info(v, &info) == 0 && std::memcmp(&info, &local->info().video, sizeof info) == 0);
      EXPECT(h.length(v) == static_cast<int32_t>(local->info().video.length) && h.length(v) == 475);
      EXPECT(h.find_sample(v, 100, 0x14) == local->find_sample(100, 0x14));
      std::vector<uint8_t> sound(22054), sound_local(22054);
      EXPECT(h.read(s, 1000, 22054, sound.data(), 22054) == 0);
      local_a->read(1000, 22054, sound_local.data(), 22054);
      EXPECT(sound == sound_local);
      // Frame 30 as the movie player asks it: 640x480, 16 bits, 565 masks, top down.
      uint8_t bih[52] = {};
      const uint32_t words[] = {40, 640, static_cast<uint32_t>(-480)};
      std::memcpy(bih, words, 12);
      bih[12] = 1, bih[14] = 16, bih[16] = 3;
      const uint32_t masks[3] = {0xf800, 0x07e0, 0x001f};
      std::memcpy(bih + 40, masks, 12);
      std::vector<uint16_t> img(640 * 480), img_local(640 * 480);
      EXPECT(h.read(v, 30, 1, nullptr, 0) == 0);
      EXPECT(h.decompress(v, 0, bih, sizeof bih, img.data(), img.size() * 2) == 0);
      local->read(30, 1, nullptr, 0);
      local->decompress(img_local.data(), 640, 480, 1280, masks[0], masks[1], masks[2]);
      EXPECT(img == img_local);
      size_t lit = 0;
      for (uint16_t p : img) lit += p != 0;
      EXPECT(lit > img.size() / 4);
      h.release(v), h.release(s);
    }
  }
  // mw3 plays the movie through the pipe as through the files.
  auto play = [&](const std::string& helper, const std::string& name) {
    std::vector<std::string> a = {MW3_BIN, "--install", install, "--write-dir", dir, "--movie", "c1m2", "--nosound", "--hidden"};
    if (helper.empty()) a.push_back("--no-vfw-helper");
    else a.push_back("--vfw-helper"), a.push_back(helper);
    std::vector<std::string> b = a;
    for (const std::string& x : {std::string("--shot"), dir + "/" + name + ".bmp", std::string("--shot-frame"), std::string("200")})
      a.push_back(x);
    const std::string shot = run(a, name + "-shot");
    return std::make_pair(shot, run(b, name));
  };
  auto movie_line = [](const std::string& log) {
    const size_t at = log.find("mw3: movie c1m2:");
    return at == std::string::npos ? std::string() : log.substr(at, log.find('\n', at) - at);
  };
  auto bytes = [](const std::string& path) {
    std::vector<uint8_t> d;
    if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
      uint8_t buf[1 << 16];
      for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) d.insert(d.end(), buf, buf + n);
      std::fclose(f);
    }
    return d;
  };
  const auto files = play("", "files");
  const auto pipe = play(MW3_FAKE_INDEO, "pipe");
  const auto broken = play(dir + "/no-such-helper", "broken");
  std::printf("  files:  %s\n  pipe:   %s\n  broken: %s\n", movie_line(files.second).c_str(), movie_line(pipe.second).c_str(),
              movie_line(broken.second).c_str());
  EXPECT(pipe.second.find("mw3: movies through the Indeo helper (the test helper on") != std::string::npos);
  EXPECT(broken.second.find("mw3: movies not through the Indeo helper") != std::string::npos);
  EXPECT(!movie_line(files.second).empty() && movie_line(files.second).find("475 drawn") != std::string::npos);
  EXPECT(movie_line(pipe.second) == movie_line(files.second) && movie_line(broken.second) == movie_line(files.second));
  const std::vector<uint8_t> shot_files = bytes(dir + "/files.bmp"), shot_pipe = bytes(dir + "/pipe.bmp");
  EXPECT(shot_files.size() > 100000 && shot_files == shot_pipe);
}

// The intro's picture follows its sound without a beat (fmv.md section 5):
// with the sound's play cursor moving in WASAPI's 10 ms periods (SDL's dummy
// driver at 441 frames: no sound out, the callback on its schedule), the
// exe's way, asking for the sound's frame only when the movie's own 15 fps
// clock changes, repeats or skips a frame every few; with the bug fixes each
// frame shows once (one repeat at the start, the first two steps).
TEST(sdl_intro_follows_its_sound_without_a_beat) {
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!std::filesystem::exists(MW3_IMPORT_BIN, ec) || !std::filesystem::exists(install + "/video/INTRO.AVI", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_intro_beat";
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir, ec);
  auto run = [&](std::vector<std::string> args, const std::string& name) {
    std::vector<char*> argv;
    for (std::string& s : args) argv.push_back(s.data());
    argv.push_back(nullptr);
    const std::string log = dir + "/" + name + ".log";
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid = 0;
    int status = -1;
    if (posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), environ) == 0) waitpid(pid, &status, 0);
    posix_spawn_file_actions_destroy(&fa);
    std::string text;
    if (std::FILE* f = std::fopen(log.c_str(), "r")) {
      char buf[4096];
      for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
      std::fclose(f);
    }
    return text;
  };
  run({MW3_IMPORT_BIN, "--install", install, "--write-dir", dir, "--only", "intro"}, "import");
  if (!std::filesystem::exists(dir + "/video/intro.fmv", ec)) return;  // no FFmpeg in this importer
  const char* const kEnv[][2] = {{"SDL_AUDIO_DRIVER", "dummy"}, {"SDL_AUDIO_DEVICE_SAMPLE_FRAMES", "441"}, {"MW3_MOVIE_TRACE", "1"}};
  for (const auto& e : kEnv) setenv(e[0], e[1], 1);
  struct Beat {
    int steps = 0, repeats = 0, skipped = 0;
    bool device = false;
  };
  auto play = [&](bool original) {
    std::vector<std::string> a = {MW3_BIN, "--install", install, "--write-dir", dir, "--no-launcher", "--frames", "200", "--hidden"};
    // The exe's own path: the always-on fixes too (the movie's step is one).
    if (original) setenv("MW3_EXE_PATHS", "1", 1);
    const std::string log = run(a, original ? "original" : "fixed");
    unsetenv("MW3_EXE_PATHS");
    Beat b;
    b.device = log.find("sound device 44100 Hz, 2 channels, 441 sample frames") != std::string::npos;
    int last = -1;
    for (size_t at = 0; (at = log.find("clock frame ", at)) != std::string::npos; ++at) {
      const size_t s = log.find("shown ", at);
      if (s == std::string::npos) break;
      const int shown = std::atoi(log.c_str() + s + 6);
      if (b.steps++ > 0) {
        if (shown == last) ++b.repeats;
        if (shown > last + 1) b.skipped += shown - last - 1;
      }
      last = shown;
    }
    return b;
  };
  const Beat fixed = play(false), original = play(true);
  for (const auto& e : kEnv) unsetenv(e[0]);
  std::printf("  the intro, 10 ms sound periods: fixed %d steps, %d repeated, %d skipped; the exe's %d steps, %d repeated, %d skipped\n",
              fixed.steps, fixed.repeats, fixed.skipped, original.steps, original.repeats, original.skipped);
  EXPECT(fixed.device && original.device);
  EXPECT(fixed.steps >= 150 && fixed.repeats <= 1 && fixed.skipped == 0);
  EXPECT(original.steps >= 150 && original.repeats + original.skipped >= 10);
}

// Two mw3 processes in a session (docs/multiplayer-port.md, piece 4): the
// host on 127.0.0.1 and a port the system picks (parallel runs never meet,
// loopback: no firewall prompt), its port read from its log; a joiner says
// a line. Both see each other, the joiner learns the host from its 0xd, and
// the host's leaving makes the joiner the host.
TEST(sdl_two_processes_host_and_join) {
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!std::filesystem::exists(install + "/zbd/mechlib.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_net_two";
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir + "/host", ec);
  std::filesystem::create_directories(dir + "/join", ec);
  auto spawn = [&](std::vector<std::string> args, const std::string& log) {
    std::vector<char*> argv;
    for (std::string& s : args) argv.push_back(s.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid = 0;
    if (posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), environ) != 0) pid = -1;
    posix_spawn_file_actions_destroy(&fa);
    return pid;
  };
  auto read = [](const std::string& path) {
    std::string text;
    if (std::FILE* f = std::fopen(path.c_str(), "r")) {
      char buf[4096];
      for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
      std::fclose(f);
    }
    return text;
  };
  const std::vector<std::string> common = {"--install", install, "--no-launcher", "--hidden", "--nosound", "--net-bind", "127.0.0.1"};
  std::vector<std::string> h = {MW3_BIN, "--write-dir", dir + "/host", "--frames", "900", "--host", "--net-port", "0", "--net-name", "Ann"};
  h.insert(h.end(), common.begin(), common.end());
  const pid_t host = spawn(h, dir + "/host.log");
  EXPECT(host > 0);
  std::string port;
  for (int i = 0; i < 200 && port.empty(); ++i) {
    const std::string log = read(dir + "/host.log");
    const size_t at = log.find("hosting on port ");
    if (at != std::string::npos) port = log.substr(at + 16, log.find(' ', at + 16) - at - 16);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  EXPECT(!port.empty());
  std::vector<std::string> j = {MW3_BIN, "--write-dir", dir + "/join", "--frames", "300", "--join", "127.0.0.1:" + port,
                                "--net-name", "Bob", "--net-say", "hello from Bob@60"};
  j.insert(j.end(), common.begin(), common.end());
  const pid_t joiner = spawn(j, dir + "/join.log");
  int status = 0;
  if (joiner > 0) waitpid(joiner, &status, 0);
  if (host > 0) waitpid(host, &status, 0);
  const std::string hl = read(dir + "/host.log"), jl = read(dir + "/join.log");
  auto has = [](const std::string& s, const char* what) { return s.find(what) != std::string::npos; };
  std::printf("  host: %s, joiner: %s\n", has(hl, "player 2 (Bob) joined") ? "saw Bob" : "no Bob",
              has(jl, "as player 2 (Bob)") ? "player 2" : "not joined");
  // The joiner's own line comes as its player is made, before or after the
  // host's 0xd: its "is the host" line says it either way.
  const bool all = has(hl, "as player 1 (Ann), the host 1") && has(jl, "as player 2 (Bob)") &&
                   has(jl, "player 1 (Ann) is the host") && has(hl, "player 2 (Bob) joined") &&
                   has(hl, "player 2 (Bob) says \"hello from Bob\"");
  if (!all)  // what each saw, for the failure
    for (const std::string* l : {&hl, &jl})
      for (size_t at = 0; (at = l->find("mw3: network", at)) != std::string::npos; ++at)
        std::printf("  %s: %s\n", l == &hl ? "host" : "join", l->substr(at, l->find('\n', at) - at).c_str());
  EXPECT(all);
  // Whoever leaves first, the other sees it; the host gone, Bob hosts (the
  // lowest id left, DPSYS_HOST, his 0xd to himself).
  EXPECT(has(hl, "player 2 (Bob) left") || (has(jl, "player 1 (Ann) left") && has(jl, "player 2 (Bob) is the host")));
}
#endif

#if !defined(_WIN32)  // posix_spawn, waitpid
// The connection screen (multiplayer-port.md, piece 9b), two mw3 through the
// menus on loopback: each goes MULTIPLAYER, makes a pilot, and lands on the
// connection screen, connected and searching (ours: the LAN searched at
// once). A clicks HOST; B's search finds A's game in its SESSIONS (the LAN's
// probe to A's discovery port: no broadcast on loopback), B chooses it and
// clicks JOIN. Both reach the lobby's page.
TEST(sdl_two_processes_host_and_join_from_the_screens) {
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!std::filesystem::exists(install + "/zbd/mechlib.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_net_screens";
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir + "/a", ec);
  std::filesystem::create_directories(dir + "/b", ec);
  auto spawn = [&](std::vector<std::string> args, const std::string& log) {
    std::vector<std::string> v = {MW3_BIN};
    v.insert(v.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (std::string& x : v) argv.push_back(x.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid = 0;
    if (posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), environ) != 0) pid = -1;
    posix_spawn_file_actions_destroy(&fa);
    return pid;
  };
  auto read = [](const std::string& path) {
    std::string text;
    if (std::FILE* f = std::fopen(path.c_str(), "r")) {
      char buf[4096];
      for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
      std::fclose(f);
    }
    return text;
  };
  // Ports of their own (parallel runs and a real game here never meet).
  const int base = 30000 + static_cast<int>(getpid() % 2000) * 3;
  const std::string game = std::to_string(base), lan = std::to_string(base + 1);
  // MULTIPLAYER, a new pilot's name typed, ACCEPT (as the Instant Action check's).
  auto menus = [](std::vector<std::string> v, std::initializer_list<const char*> name) {
    std::vector<std::string> m = {"--click-at", "132,285@40"};
    int at = 70;
    for (const char* k : name) m.insert(m.end(), {"--tap", std::string(k) + "@" + std::to_string(at)}), at += 4;
    m.insert(m.end(), {"--click-at", "470,320@100"});
    v.insert(v.end(), m.begin(), m.end());
    return v;
  };
  const std::vector<std::string> common = {"--install", install, "--no-launcher", "--hidden", "--nosound", "--net-bind",
                                           "127.0.0.1", "--frame-ms", "33"};
  std::vector<std::string> va = menus({"--write-dir", dir + "/a", "--net-port", game, "--net-discovery", lan,
                                       "--click-at", "421,406@180", "--frames", "100000"}, {"0x14", "0x12", "0x1f", "0x14"});
  va.insert(va.end(), common.begin(), common.end());
  std::vector<std::string> vb = menus({"--write-dir", dir + "/b", "--net-port", "0", "--net-lan", "127.0.0.1:" + lan,
                                       "--click-sessions", "100,143@10/1", "--click-sessions", "240,406@40/1", "--frames", "600"},
                                      {"0x30", "0x12", "0x1f", "0x14"});
  vb.insert(vb.end(), common.begin(), common.end());
  const pid_t a = spawn(va, dir + "/a.log");
  for (int i = 0; i < 400 && read(dir + "/a.log").find("multiplayer page 2") == std::string::npos; ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  const pid_t b = spawn(vb, dir + "/b.log");
  int st = 0;
  if (b > 0) waitpid(b, &st, 0);
  if (a > 0) kill(a, SIGTERM), waitpid(a, &st, 0);  // A hosts until B is done
  const std::string la = read(dir + "/a.log"), lb = read(dir + "/b.log");
  auto has = [](const std::string& t, const char* w) { return t.find(w) != std::string::npos; };
  std::printf("  A: %s; B: %s\n", has(la, "multiplayer page 2") ? "hosting, in the lobby" : "not hosting",
              has(lb, "multiplayer page 2") ? "joined, in the lobby" : "not joined");
  EXPECT(has(la, "multiplayer page 1") && has(la, "multiplayer page 2"));
  EXPECT(has(lb, "multiplayer page 1") && has(lb, "multiplayer page 2"));
}
#endif

#if !defined(_WIN32)  // posix_spawn, waitpid
// --click-sessions (ours, for the checks): a click N frames after the connection screen first lists a game. A LAN
// answer comes in real time and the hidden runs outpace it, so a click at a fixed frame could come before the game
// was listed and never again (pm_net_overtime_ends_on_a_kill, pm-tests.md). Here B is on the connection screen
// first, with nothing to find; seconds later A hosts; B's clicks wait for the list, and B joins.
TEST(sdl_two_processes_a_late_session_is_still_clicked) {
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!std::filesystem::exists(install + "/zbd/mechlib.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_net_late";
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir + "/a", ec);
  std::filesystem::create_directories(dir + "/b", ec);
  auto spawn = [&](std::vector<std::string> args, const std::string& log) {
    std::vector<std::string> v = {MW3_BIN};
    v.insert(v.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (std::string& x : v) argv.push_back(x.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid = 0;
    if (posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), environ) != 0) pid = -1;
    posix_spawn_file_actions_destroy(&fa);
    return pid;
  };
  auto read = [](const std::string& path) {
    std::ifstream f(path);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  auto has = [](const std::string& t, const char* w) { return t.find(w) != std::string::npos; };
  const int base = 33000 + static_cast<int>(getpid() % 2000) * 3;
  const std::string game = std::to_string(base), lan = std::to_string(base + 1);
  auto menus = [](std::vector<std::string> v, std::initializer_list<const char*> name) {
    std::vector<std::string> m = {"--click-at", "132,285@40"};
    int at = 70;
    for (const char* k : name) m.insert(m.end(), {"--tap", std::string(k) + "@" + std::to_string(at)}), at += 4;
    m.insert(m.end(), {"--click-at", "470,320@100"});
    v.insert(v.end(), m.begin(), m.end());
    return v;
  };
  const std::vector<std::string> common = {"--install", install, "--no-launcher", "--hidden", "--nosound", "--net-bind",
                                           "127.0.0.1", "--frame-ms", "33", "--frames", "100000"};
  std::vector<std::string> vb = menus({"--write-dir", dir + "/b", "--net-port", "0", "--net-lan", "127.0.0.1:" + lan,
                                       "--click-sessions", "100,143@10/1", "--click-sessions", "240,406@40/1"},
                                      {"0x30", "0x12", "0x1f", "0x14"});
  vb.insert(vb.end(), common.begin(), common.end());
  std::vector<std::string> va = menus({"--write-dir", dir + "/a", "--net-port", game, "--net-discovery", lan, "--click-at", "421,406@180"},
                                      {"0x14", "0x12", "0x1f", "0x14"});
  va.insert(va.end(), common.begin(), common.end());
  const pid_t b = spawn(vb, dir + "/b.log");
  for (int i = 0; i < 400 && !has(read(dir + "/b.log"), "multiplayer page 1"); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  std::this_thread::sleep_for(std::chrono::seconds(5));  // B on the connection screen for some hundreds of frames
  const std::string before = read(dir + "/b.log");
  const pid_t a = spawn(va, dir + "/a.log");
  for (int i = 0; i < 1200 && !has(read(dir + "/b.log"), "multiplayer page 2"); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  int st = 0;
  for (pid_t p : {b, a})
    if (p > 0) kill(p, SIGTERM), waitpid(p, &st, 0);
  const std::string lb = read(dir + "/b.log");
  const size_t listed = lb.find("mw3: multiplayer: sessions listed 1");
  std::printf("  B waited on the screen %d, nothing listed then %d; listed after %d, joined %d\n", has(before, "multiplayer page 1"),
              !has(before, "sessions listed"), listed != std::string::npos, has(lb, "multiplayer page 2"));
  EXPECT(has(before, "multiplayer page 1") && !has(before, "mw3: multiplayer: sessions listed"));
  EXPECT(listed != std::string::npos && lb.find("multiplayer page 2", listed) != std::string::npos);
}
#endif

#if !defined(_WIN32)  // posix_spawn, waitpid
// The multiplayer screen's MODS button in the real program: MULTIPLAYER, a new pilot, the screen says "MODS:
// off"; MODS opens the tick screen, the mod's row chosen and ON/OFF, ACCEPT: the program starts again into the
// entry mp, the mod mounted, its multiplayer screen made saying "MODS: 1 on" (the start then waits on the
// entry's pilot screen: sdl_two_processes_multiplayer_mods_match_or_turn_back goes on through it). The ticks
// are kept: a later plain start mounts nothing and says "MODS: off" again (multiplayer from the main menu is
// the original's files).
TEST(sdl_program_multiplayer_mods_button_ticks_and_starts_again) {
  namespace fs = std::filesystem;
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!fs::exists(install + "/zbd/mechlib.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/mp mods button";  // a space in the path
  fs::remove_all(dir, ec);
  fs::create_directories(dir + "/wd/mods/guns/zbd", ec);
  std::ofstream(dir + "/wd/mods/guns/mod.txt") << "name=Big Guns\n";
  std::ofstream(dir + "/wd/mods/guns/zbd/thing.dat") << "x";
  auto run = [&](const std::vector<std::string>& extra, const char* name) {
    std::vector<std::string> args = {"--install", install, "-nofmv", "--write-dir", dir + "/wd", "--no-launcher", "--hidden", "--nosound",
                                     "--frame-ms", "33", "--seed", "1", "--frames", "700", "--net-bind", "127.0.0.1", "--net-port", "0",
                                     "--click-at", "135,285@130", "--tap", "30@200", "--tap", "48@215", "--click-at", "420,320@260"};
    args.insert(args.end(), extra.begin(), extra.end());
    const std::string log = dir + "/" + name + ".log";
    int status = 0;
    const pid_t pid = spawn_mw3(args, log);
    EXPECT(waited(pid, &status, 240) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  auto at = [](const std::string& t, const char* what, size_t from = 0) { return t.find(what, from); };
  const size_t none = std::string::npos;
  const std::string a = run({"--click-at", "540,236@520", "--click-at", "470,47@560", "--click-at", "410,254@580", "--click-at", "420,320@600"}, "a");
  const size_t off = at(a, "mw3: multiplayer screen made, MODS: off"), again = at(a, "mw3: multiplayer's MODS: starting again into entry mp");
  const size_t entered = at(a, "mw3: entry mp (Multiplayer): 1 mods"), on = at(a, "mw3: multiplayer screen made, MODS: 1 on");
  std::printf("  off %d, started again %d, entered %d, on %d\n", off != none, again != none, entered != none, on != none);
  EXPECT(off != none && again != none && entered != none && on != none && off < again && again < entered && entered < on);
  EXPECT(at(a, "mw3: mod guns (Big Guns) mounted", entered) != none);
  // The pilot goes along: the entry's multiplayer screen opens with it, not on the entry's pilot screen.
  const size_t with = at(a, "mw3: multiplayer's MODS: starting again into entry mp, pilot "), picked = at(a, "s pilot ", entered);
  const size_t opened = at(a, "mw3: multiplayer opens with the pilot ", entered);
  std::printf("  pilot named %d, picked %d, opened with it %d\n", with != none, picked != none, opened != none);
  EXPECT(with != none && opened != none && at(a, ": picked", entered) != none && at(a, "the pilot screen", entered) == none);
  std::ifstream t(dir + "/wd/campaigns/mp/mods.txt");
  EXPECT(std::string((std::istreambuf_iterator<char>(t)), std::istreambuf_iterator<char>()) == "mod=guns\n");
  // A plain start after it: nothing mounted, the ticks still kept.
  const std::string b = run({"--hover-at", "540,236@480"}, "b");
  EXPECT(at(b, "mw3: multiplayer screen made, MODS: off") != none && at(b, "mounted") == none && at(b, "mw3: entry") == none);
  // The mouse over the MODS tab says what a press does.
  EXPECT(at(b, "mw3: multiplayer: hover: Play multiplayer with mods. The game starts again to load them. Everyone needs the same mods.") != none);
  std::ifstream t2(dir + "/wd/campaigns/mp/mods.txt");
  EXPECT(std::string((std::istreambuf_iterator<char>(t2)), std::istreambuf_iterator<char>()) == "mod=guns\n");
  fs::remove_all(dir, ec);
}
#endif

#if !defined(_WIN32)  // posix_spawn, waitpid
// Mods in multiplayer (2026-11-11; upgrades/mods/ia_mods.h, mp_mods.h), the real program on loopback. A
// hosts from multiplayer's entry (--entry mp --entry-mp: the main menu opens MULTIPLAYER itself) with the mod
// Big Guns ticked. Three joiners in turn, through the screens: one on a plain start (no mods) is turned back and
// told it does not have Big Guns; one in the entry with another copy of the mod is told its copy differs; one in
// the entry with the same files stays in the lobby. (A peer that sends no per-mod block: net_lobby_mods_check_headless.)
TEST(sdl_two_processes_multiplayer_mods_match_or_turn_back) {
  namespace fs = std::filesystem;
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!fs::exists(install + "/zbd/mechlib.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_net_mp_mods";
  fs::remove_all(dir, ec);
  auto put = [&](const std::string& rel, const std::string& text) {
    fs::create_directories(fs::path(dir + "/" + rel).parent_path(), ec);
    std::ofstream(dir + "/" + rel, std::ios::binary) << text;
  };
  // Each side's write dir: the mod, and the entry's ticks as its MODS screen saves them.
  auto side = [&](const char* name, const char* bytes, bool ticked) {
    fs::create_directories(dir + "/" + name, ec);
    if (!bytes) return;
    put(std::string(name) + "/mods/guns/mod.txt", "name=Big Guns\n");
    put(std::string(name) + "/mods/guns/zbd/thing.dat", bytes);
    if (!ticked) return;
    const std::string wd = dir + "/" + name;  // the entry's folder made by the game's own code (its marker), the tick in it
    const std::vector<mech3::CampaignEntry> all = mech3::campaign_entries(wd);
    const mech3::CampaignEntry* mp = mech3::find_entry(all, mech3::kMpEntry);
    EXPECT(mp && mech3::entry_save_ticks(wd, *mp, {"guns"}));
  };
  side("a", "the host's bytes", true);
  side("none", nullptr, false);
  side("other", "another copy", true);
  side("same", "the host's bytes", true);
  auto spawn = [&](std::vector<std::string> args, const std::string& log) {
    std::vector<std::string> v = {MW3_BIN};
    v.insert(v.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (std::string& x : v) argv.push_back(x.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid = 0;
    if (posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), environ) != 0) pid = -1;
    posix_spawn_file_actions_destroy(&fa);
    return pid;
  };
  auto read = [](const std::string& path) {
    std::ifstream f(path);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  auto has = [](const std::string& t, const char* w) { return t.find(w) != std::string::npos; };
  const int base = 36000 + static_cast<int>(getpid() % 2000) * 3;
  const std::string game = std::to_string(base), lan = std::to_string(base + 1);
  // A new pilot's name typed and ACCEPT; a plain start clicks MULTIPLAYER first (an entry's start opens it).
  auto menus = [](std::vector<std::string> v, bool entry, std::initializer_list<const char*> name) {
    if (entry) v.insert(v.end(), {"--entry", "mp", "--entry-mp"});
    else v.insert(v.end(), {"--click-at", "132,285@40"});
    int at = 70;
    for (const char* k : name) v.insert(v.end(), {"--tap", std::string(k) + "@" + std::to_string(at)}), at += 4;
    v.insert(v.end(), {"--click-at", "470,320@100"});
    return v;
  };
  const std::vector<std::string> common = {"--install", install, "-nofmv", "--no-launcher", "--hidden", "--nosound", "--net-bind",
                                           "127.0.0.1", "--frame-ms", "33"};
  std::vector<std::string> va = menus({"--write-dir", dir + "/a", "--net-port", game, "--net-discovery", lan, "--click-at", "421,406@180",
                                       "--frames", "100000"}, true, {"0x14", "0x12", "0x1f", "0x14"});
  va.insert(va.end(), common.begin(), common.end());
  const pid_t a = spawn(va, dir + "/a.log");
  for (int i = 0; i < 400 && !has(read(dir + "/a.log"), "multiplayer page 2"); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  const std::string la0 = read(dir + "/a.log");
  EXPECT(has(la0, "mw3: entry mp (Multiplayer): 1 mods") && has(la0, "multiplayer screen made, MODS: 1 on") && has(la0, "multiplayer page 2"));
  struct Join {
    const char* name;
    bool entry;
    const char* want;  // in its log
    const char* never;
  };
  const Join joins[] = {
      {"none", false, "mw3: multiplayer: turned back: Your mods don't match the host's. You do not have: Big Guns.", "mods the host's"},
      {"other", true, "mw3: multiplayer: turned back: Your mods don't match the host's. Your copy of Big Guns differs from the host's.", "mods the host's"},
      {"same", true, "mw3: multiplayer: mods the host's (Big Guns)", "turned back"},
  };
  for (const Join& j : joins) {
    std::vector<std::string> vb = menus({"--write-dir", dir + "/" + j.name, "--net-port", "0", "--net-lan", "127.0.0.1:" + lan, "--click-sessions",
                                         "100,143@10/1", "--click-sessions", "240,406@40/1", "--frames", "600"}, j.entry, {"0x30", "0x12", "0x1f", "0x14"});
    vb.insert(vb.end(), common.begin(), common.end());
    const pid_t b = spawn(vb, dir + "/" + j.name + ".log");
    int st = 0;
    if (b > 0) waitpid(b, &st, 0);
    const std::string lb = read(dir + "/" + j.name + ".log");
    std::printf("  %s: lobby %d, %s\n", j.name, has(lb, "multiplayer page 2"), has(lb, j.want) ? "as wanted" : "NOT as wanted");
    EXPECT(has(lb, "multiplayer page 2") && has(lb, j.want) && !has(lb, j.never));
    if (!has(lb, j.want))
      for (size_t at = 0; (at = lb.find("mw3: m", at)) != std::string::npos; ++at) std::printf("    %s\n", lb.substr(at, lb.find('\n', at) - at).c_str());
  }
  int st = 0;
  if (a > 0) kill(a, SIGTERM), waitpid(a, &st, 0);
  fs::remove_all(dir, ec);
}
#endif

#if !defined(_WIN32)  // posix_spawn, waitpid
// 2026-11-11: "we use the original for the assets only": which version of the original a player's files
// are never keeps two players apart; both play 1.2 as the rebuild makes it (mech3/patch12.h). The real program
// on loopback, a host on 1.0's files and a joiner on 1.2's, then the other way round: the joiner gets into the
// lobby (the session's version word is the rebuild's, the same on both; nothing compares the data), is not
// turned back, and the host's LOCK OPTIONS locks with both in. Each side's own c3 maps: 1.0's player has the
// two 1.2 adds in its write dir (patch12::provide_files), so neither is marked as lacking a world.
TEST(sdl_two_processes_10_and_12_files_share_a_lobby) {
  namespace fs = std::filesystem;
  const std::string root = fs::path(MW3_GAME_DIR).parent_path().string(), v10 = root + "/mw3-1.0", v12 = root + "/mw3-1.2";  // game/
  std::error_code ec;
  if (!fs::exists(v10 + "/zbd/mechlib.zbd", ec) || !fs::exists(v12 + "/zbd/mechlib.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_net_10_12";
  auto spawn = [&](std::vector<std::string> args, const std::string& log) {
    std::vector<std::string> v = {MW3_BIN};
    v.insert(v.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (std::string& x : v) argv.push_back(x.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid = 0;
    if (posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), environ) != 0) pid = -1;
    posix_spawn_file_actions_destroy(&fa);
    return pid;
  };
  auto read = [](const std::string& path) {
    std::ifstream f(path);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  auto has = [](const std::string& t, const char* w) { return t.find(w) != std::string::npos; };
  int round = 0;
  for (const auto& [host, join] : {std::make_pair(v10, v12), std::make_pair(v12, v10)}) {
    fs::remove_all(dir, ec);
    fs::create_directories(dir + "/a", ec), fs::create_directories(dir + "/b", ec);
    const int base = 39000 + static_cast<int>(getpid() % 2000) * 3 + round++ * 2;
    const std::string game = std::to_string(base), lan = std::to_string(base + 1);
    auto menus = [](std::vector<std::string> v, std::initializer_list<const char*> name) {
      v.insert(v.end(), {"--click-at", "132,285@40"});
      int at = 70;
      for (const char* k : name) v.insert(v.end(), {"--tap", std::string(k) + "@" + std::to_string(at)}), at += 4;
      v.insert(v.end(), {"--click-at", "470,320@100", "-nofmv", "--no-launcher", "--hidden", "--nosound", "--net-bind", "127.0.0.1", "--frame-ms", "33"});
      return v;
    };
    // A: HOST; with B in: LOCK OPTIONS and its OK.
    const pid_t a = spawn(menus({"--install", host, "--write-dir", dir + "/a", "--net-port", game, "--net-discovery", lan, "--click-at", "421,406@180",
                                 "--click-players", "183,430@60/2", "--click-players", "246,290@100/2", "--frames", "1500"},
                                {"0x14", "0x12", "0x1f", "0x14"}), dir + "/a.log");
    for (int i = 0; i < 400 && !has(read(dir + "/a.log"), "multiplayer page 2"); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    const pid_t b = spawn(menus({"--install", join, "--write-dir", dir + "/b", "--net-port", "0", "--net-lan", "127.0.0.1:" + lan, "--click-sessions",
                                 "100,143@10/1", "--click-sessions", "240,406@40/1", "--frames", "1100"},
                                {"0x30", "0x12", "0x1f", "0x14"}), dir + "/b.log");
    int st = 0;
    if (b > 0) waitpid(b, &st, 0);
    if (a > 0) waitpid(a, &st, 0);
    const std::string la = read(dir + "/a.log"), lb = read(dir + "/b.log");
    const bool ten_hosts = host == v10;
    std::printf("  host on %s, joiner on %s: host in the lobby %d, joiner in the lobby %d, locked %d\n", ten_hosts ? "1.0" : "1.2", ten_hosts ? "1.2" : "1.0",
                has(la, "multiplayer page 2"), has(lb, "multiplayer page 2"), has(la, "mw3: multiplayer: locked with 2 players"));
    EXPECT(has(la, ten_hosts ? "mw3: data version 1.0" : "mw3: data version 1.2") && has(lb, ten_hosts ? "mw3: data version 1.2" : "mw3: data version 1.0"));
    EXPECT(has(la, "multiplayer page 2") && has(lb, "multiplayer page 2"));
    EXPECT(!has(lb, "join refused") && !has(lb, "turned back") && !has(la, "not locked"));
    EXPECT(has(la, "mw3: multiplayer: locked with 2 players"));
    if (!has(la, "locked with 2"))
      for (size_t at = 0; (at = la.find("mw3: m", at)) != std::string::npos; ++at) std::printf("    %s\n", la.substr(at, la.find('\n', at) - at).c_str());
  }
  fs::remove_all(dir, ec);
}
#endif

#if !defined(_WIN32)  // posix_spawn, waitpid
// W11 (playtest 1.1.0): a joiner whose pilot has the host's pilot's name. The original refuses it at JOIN
// (0x00495490 asks 0x00589600, then message 0x2a9) and so does the port; the box's words go to the log. Then the
// same joiner, its pilot list no longer empty, clicks PILOT ENTRY, types another name (the original's pilot screen
// gives typing to that bar only when it has the focus) and gets into the lobby with it.
TEST(sdl_two_processes_same_name_refused_then_new_name_joins) {
  namespace fs = std::filesystem;
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!fs::exists(install + "/zbd/mechlib.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_net_same_name";
  fs::remove_all(dir, ec);
  fs::create_directories(dir + "/a", ec), fs::create_directories(dir + "/b", ec);
  auto spawn = [&](std::vector<std::string> args, const std::string& log) {
    std::vector<std::string> v = {MW3_BIN};
    v.insert(v.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (std::string& x : v) argv.push_back(x.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid = 0;
    if (posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), environ) != 0) pid = -1;
    posix_spawn_file_actions_destroy(&fa);
    return pid;
  };
  auto read = [](const std::string& path) {
    std::ifstream f(path);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  auto has = [](const std::string& t, const char* w) { return t.find(w) != std::string::npos; };
  const int base = 42000 + static_cast<int>(getpid() % 2000) * 3;
  const std::string game = std::to_string(base), lan = std::to_string(base + 1);
  // MULTIPLAYER, then (when asked) a click on PILOT ENTRY, the name typed, ACCEPT.
  auto menus = [&](std::vector<std::string> v, bool click_bar, std::initializer_list<const char*> name) {
    v.insert(v.end(), {"--install", install, "--click-at", "132,285@40"});
    if (click_bar) v.insert(v.end(), {"--click-at", "150,52@60"});
    int at = 70;
    for (const char* k : name) v.insert(v.end(), {"--tap", std::string(k) + "@" + std::to_string(at)}), at += 4;
    v.insert(v.end(), {"--click-at", "470,320@100", "-nofmv", "--no-launcher", "--hidden", "--nosound", "--net-bind", "127.0.0.1", "--frame-ms", "33"});
    return v;
  };
  const pid_t a = spawn(menus({"--write-dir", dir + "/a", "--net-port", game, "--net-discovery", lan, "--click-at", "421,406@180", "--frames", "2200"},
                              false, {"0x14", "0x12", "0x1f", "0x14"}), dir + "/a.log");
  for (int i = 0; i < 400 && !has(read(dir + "/a.log"), "multiplayer page 2"); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  const std::vector<std::string> join = {"--write-dir", dir + "/b", "--net-port", "0", "--net-lan", "127.0.0.1:" + lan, "--click-sessions",
                                         "100,143@10/1", "--click-sessions", "240,406@40/1", "--frames", "700"};
  int st = 0;
  const pid_t b1 = spawn(menus(join, false, {"0x14", "0x12", "0x1f", "0x14"}), dir + "/b1.log");  // "test", as the host
  if (b1 > 0) waitpid(b1, &st, 0);
  const pid_t b2 = spawn(menus(join, true, {"0x30", "0x12", "0x1f", "0x14"}), dir + "/b2.log");  // "best", its bar clicked first
  if (b2 > 0) waitpid(b2, &st, 0);
  if (a > 0) waitpid(a, &st, 0);
  const std::string la = read(dir + "/a.log"), l1 = read(dir + "/b1.log"), l2 = read(dir + "/b2.log");
  const bool refused = has(l1, "mw3: message box: [Network Problem] Your name is already in use. Pick a different player name.");
  std::printf("  host in the lobby %d; same name: refused with the box's words logged %d, in the lobby %d; new name: made %d, in the lobby %d\n",
              has(la, "multiplayer page 2"), refused, has(l1, "multiplayer page 2"), fs::exists(dir + "/b/pilots/best.mw3", ec),
              has(l2, "multiplayer page 2"));
  EXPECT(has(la, "multiplayer page 2"));
  EXPECT(refused && !has(l1, "multiplayer page 2"));
  EXPECT(fs::exists(dir + "/b/pilots/test.mw3", ec) && fs::exists(dir + "/b/pilots/best.mw3", ec));
  EXPECT(has(l2, "multiplayer page 2") && !has(l2, "already in use"));
  fs::remove_all(dir, ec);
}
#endif

#if !defined(_WIN32)  // posix_spawn, waitpid
// Two mw3 from the menus through the lobby into one game (the lead's check
// after piece 11c): A hosts, B finds and joins it; once both are in the
// lobby (--click-players: counted from the second player's arrival) A locks
// and readies, B readies, A starts. Both load the lobby's world (c1) and
// reach play; each sees the other's mech where the other says it is.
TEST(sdl_two_processes_from_the_lobby_into_a_game) {
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!std::filesystem::exists(install + "/zbd/mechlib.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_net_lobby_game";
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir + "/a", ec);
  std::filesystem::create_directories(dir + "/b", ec);
  // The host plays with Small fixes off: the joiner's game takes the host's five.
  if (std::FILE* f = std::fopen((dir + "/a/mw3.cfg").c_str(), "w")) std::fputs("upgrade_small_fixes=0\n", f), std::fclose(f);
  auto spawn = [&](std::vector<std::string> args, const std::string& log) {
    std::vector<std::string> v = {MW3_BIN};
    v.insert(v.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (std::string& x : v) argv.push_back(x.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid = 0;
    if (posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), environ) != 0) pid = -1;
    posix_spawn_file_actions_destroy(&fa);
    return pid;
  };
  auto read = [](const std::string& path) {
    std::string text;
    if (std::FILE* f = std::fopen(path.c_str(), "r")) {
      char buf[4096];
      for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
      std::fclose(f);
    }
    return text;
  };
  const int base = 34000 + static_cast<int>(getpid() % 2000) * 3;
  const std::string game = std::to_string(base), lan = std::to_string(base + 1);
  auto menus = [](std::vector<std::string> v, std::initializer_list<const char*> name) {
    std::vector<std::string> m = {"--click-at", "132,285@40"};
    int at = 70;
    for (const char* k : name) m.insert(m.end(), {"--tap", std::string(k) + "@" + std::to_string(at)}), at += 4;
    m.insert(m.end(), {"--click-at", "470,320@100"});
    v.insert(v.end(), m.begin(), m.end());
    return v;
  };
  const std::vector<std::string> common = {"--install", install, "--no-launcher", "--hidden", "--nosound", "--net-bind",
                                           "127.0.0.1", "--frame-ms", "33", "--net-soak"};
  // A: HOST; with B in: LOCK OPTIONS, its OK, I AM READY, then START.
  std::vector<std::string> va = menus({"--write-dir", dir + "/a", "--net-port", game, "--net-discovery", lan,
                                       "--click-at", "421,406@180", "--click-players", "183,430@60/2",
                                       "--click-players", "246,290@100/2", "--click-players", "515,446@140/2",
                                       "--click-players", "585,418@600/2", "--frames", "2600"},
                                      {"0x14", "0x12", "0x1f", "0x14"});
  va.insert(va.end(), common.begin(), common.end());
  // B: the game found, JOIN; in the lobby I AM READY (after A's lock).
  std::vector<std::string> vb = menus({"--write-dir", dir + "/b", "--net-port", "0", "--net-lan", "127.0.0.1:" + lan,
                                       "--click-sessions", "100,143@10/1", "--click-sessions", "240,406@40/1",
                                       "--click-players", "515,446@300/2", "--frames", "2400"},
                                      {"0x30", "0x12", "0x1f", "0x14"});
  vb.insert(vb.end(), common.begin(), common.end());
  const pid_t a = spawn(va, dir + "/a.log");
  for (int i = 0; i < 400 && read(dir + "/a.log").find("multiplayer page 2") == std::string::npos; ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  const pid_t b = spawn(vb, dir + "/b.log");
  int st = 0;
  if (b > 0) waitpid(b, &st, 0);
  if (a > 0) waitpid(a, &st, 0);
  const std::string la = read(dir + "/a.log"), lb = read(dir + "/b.log");
  auto has = [](const std::string& t, const char* w) { return t.find(w) != std::string::npos; };
  // Each "soak menus" line: our own place, then each one we see.
  struct Seen {
    int lines = 0, saw = 0;
    float me[3] = {}, them[3] = {};
  };
  auto scan = [](const std::string& t, uint32_t other) {
    Seen s;
    size_t at = 0;
    while ((at = t.find("mw3: soak menus", at)) != std::string::npos) {
      const size_t end = t.find('\n', at);
      const std::string line = t.substr(at, end - at);
      at = end;
      ++s.lines;
      const size_t me = line.find(" me ");
      unsigned id = 0;
      if (me != std::string::npos) std::sscanf(line.c_str() + me, " me %u %f %f %f", &id, &s.me[0], &s.me[1], &s.me[2]);
      const std::string key = "; sees " + std::to_string(other) + " ";
      const size_t sees = line.find(key);
      if (sees != std::string::npos) {
        ++s.saw;
        std::sscanf(line.c_str() + sees + key.size(), "%f %f %f", &s.them[0], &s.them[1], &s.them[2]);
      }
    }
    return s;
  };
  const Seen sa = scan(la, 2), sb = scan(lb, 1);
  std::printf("  A: %d lines in play, B seen in %d; B: %d lines, A seen in %d\n", sa.lines, sa.saw, sb.lines, sb.saw);
  EXPECT(has(la, "multiplayer page 2") && has(lb, "multiplayer page 2"));
  EXPECT(has(la, "Loading [ c1 ]") && has(lb, "Loading [ c1 ]") && has(la, "Ready To Launch") && has(lb, "Ready To Launch"));
  EXPECT(sa.lines > 3 && sb.lines > 3 && sa.saw > 3 && sb.saw > 3);
  EXPECT(has(lb, "mw3: upgrades: the host's switches 0xf (ours 0x1f)") && !has(la, "mw3: upgrades: the host's"));
  // Standing still, each one's own place is where the other sees it.
  EXPECT(std::fabs(sa.them[0] - sb.me[0]) < 2.0f && std::fabs(sa.them[2] - sb.me[2]) < 2.0f);
  EXPECT(std::fabs(sb.them[0] - sa.me[0]) < 2.0f && std::fabs(sb.them[2] - sa.me[2]) < 2.0f);
}
#endif

#if !defined(_WIN32)  // posix_spawn, waitpid
// The 1.2 read-me's "your arms no longer flail" and "no longer run in place
// on other players' screens" (14c's checks), between two mw3 from the menus:
// in a game of 30 s A walks from 5 s to 15 s (--net-walk, ours: the throttle
// up held), then lets go and slows to a stop. On B's screen A stands, walks,
// slows and stands again: never a walking gait for long while A's place holds, and
// A's arms never jerk (with the ping's latency read unsigned, 2^32 ms, its
// aim's extrapolation threw them between their limits as A slowed).
TEST(sdl_two_processes_a_walk_seen_from_the_other) {
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!std::filesystem::exists(install + "/zbd/mechlib.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_net_walk";
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir + "/a", ec);
  std::filesystem::create_directories(dir + "/b", ec);
  auto spawn = [&](std::vector<std::string> args, const std::string& log) {
    std::vector<std::string> v = {MW3_BIN};
    v.insert(v.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (std::string& x : v) argv.push_back(x.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid = 0;
    if (posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), environ) != 0) pid = -1;
    posix_spawn_file_actions_destroy(&fa);
    return pid;
  };
  auto read = [](const std::string& path) {
    std::string text;
    if (std::FILE* f = std::fopen(path.c_str(), "r")) {
      char buf[4096];
      for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
      std::fclose(f);
    }
    return text;
  };
  const int base = 40000 + static_cast<int>(getpid() % 2000) * 3;
  const std::string game = std::to_string(base), lan = std::to_string(base + 1);
  auto menus = [](std::vector<std::string> v, std::initializer_list<const char*> name) {
    std::vector<std::string> m = {"--click-at", "132,285@40"};
    int at = 70;
    for (const char* k : name) m.insert(m.end(), {"--tap", std::string(k) + "@" + std::to_string(at)}), at += 4;
    m.insert(m.end(), {"--click-at", "470,320@100"});
    v.insert(v.end(), m.begin(), m.end());
    return v;
  };
  const std::vector<std::string> common = {"--install", install, "--no-launcher", "--hidden", "--nosound", "--net-bind",
                                           "127.0.0.1", "--frame-ms", "33", "--net-soak", "--net-seconds", "30"};
  std::vector<std::string> va = menus({"--write-dir", dir + "/a", "--net-port", game, "--net-discovery", lan,
                                       "--click-at", "421,406@180", "--click-players", "183,430@60/2",
                                       "--click-players", "246,290@100/2", "--click-players", "515,446@140/2",
                                       "--click-players", "585,418@600/2", "--net-walk", "5,15", "--frames", "2400"},
                                      {"0x14", "0x12", "0x1f", "0x14"});
  va.insert(va.end(), common.begin(), common.end());
  std::vector<std::string> vb = menus({"--write-dir", dir + "/b", "--net-port", "0", "--net-lan", "127.0.0.1:" + lan,
                                       "--click-sessions", "100,143@10/1", "--click-sessions", "240,406@40/1",
                                       "--click-players", "515,446@300/2", "--frames", "2400"},
                                      {"0x30", "0x12", "0x1f", "0x14"});
  vb.insert(vb.end(), common.begin(), common.end());
  const pid_t a = spawn(va, dir + "/a.log");
  for (int i = 0; i < 400 && read(dir + "/a.log").find("multiplayer page 2") == std::string::npos; ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  const pid_t b = spawn(vb, dir + "/b.log");
  int st = 0;
  if (b > 0) waitpid(b, &st, 0);
  if (a > 0) waitpid(a, &st, 0);
  // B's lines (each half second of play): A's place, gait and arms' aims.
  struct Seen {
    float z = 0;
    int gait = -1;
    float arms[4] = {};
  };
  std::vector<Seen> seen;
  const std::string lb = read(dir + "/b.log");
  for (size_t at = 0; (at = lb.find("mw3: soak menus clock", at)) != std::string::npos;) {
    const size_t end = lb.find('\n', at);
    const std::string line = lb.substr(at, end - at);
    at = end;
    const size_t p = line.find("; sees 1 ");
    Seen s;
    float x, y, hp;
    int on;
    if (p != std::string::npos && std::sscanf(line.c_str() + p, "; sees 1 %f %f %f %d health %f gait %d arms %f %f %f %f", &x, &y,
                                              &s.z, &on, &hp, &s.gait, &s.arms[0], &s.arms[1], &s.arms[2], &s.arms[3]) == 10)
      seen.push_back(s);
  }
  // Walking in place: a walking gait through three lines (1.5 s) or more
  // while A's place holds. (A's start, on its own screen too, is a step or
  // two before it gets going: one or two lines.)
  int walking = 0, in_place = 0, jerks = 0, run = 0;
  float worst = 0;
  for (size_t i = 7; i < seen.size(); ++i) {  // the first lines: the start's placing and the aim's slerp in
    const bool still = std::fabs(seen[i].z - seen[i - 1].z) < 0.05f;
    walking += seen[i].gait != 2;
    run = still && seen[i].gait != 2 ? run + 1 : 0;
    in_place += run >= 3;
    for (int k = 0; k < 4; ++k) {
      const float d = std::fabs(seen[i].arms[k] - seen[i - 1].arms[k]);
      worst = std::max(worst, d);
      jerks += d > 0.2f;
    }
  }
  std::printf("  B's lines %zu: A walking in %d, walking in place in %d; A's arms' largest change between lines %.3f, %d over 0.2\n",
              seen.size(), walking, in_place, worst, jerks);
  EXPECT(seen.size() > 40 && walking > 10 && seen.back().gait == 2);
  EXPECT(in_place == 0 && jerks == 0);
}
#endif

#if !defined(_WIN32)  // posix_spawn, waitpid
// Playtest W45: a network game runs on while its window is inactive (FIX (A);
// the original waits, frozen, and the others fight a statue). B walks and is
// deactivated for 3 s (--blur-ingame, ours: as a lost focus, the focus back
// by a timer); B's frames go on and A sees B walk through it.
TEST(sdl_two_processes_an_inactive_window_plays_on) {
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!std::filesystem::exists(install + "/zbd/mechlib.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_net_blur";
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir + "/a", ec);
  std::filesystem::create_directories(dir + "/b", ec);
  auto spawn = [&](std::vector<std::string> args, const std::string& log) {
    std::vector<std::string> v = {MW3_BIN};
    v.insert(v.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (std::string& x : v) argv.push_back(x.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid = 0;
    if (posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), environ) != 0) pid = -1;
    posix_spawn_file_actions_destroy(&fa);
    return pid;
  };
  auto read = [](const std::string& path) {
    std::string text;
    if (std::FILE* f = std::fopen(path.c_str(), "r")) {
      char buf[4096];
      for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
      std::fclose(f);
    }
    return text;
  };
  const int base = 42000 + static_cast<int>(getpid() % 2000) * 3;
  const std::string game = std::to_string(base), lan = std::to_string(base + 1);
  auto menus = [](std::vector<std::string> v, std::initializer_list<const char*> name) {
    std::vector<std::string> m = {"--click-at", "132,285@40"};
    int at = 70;
    for (const char* k : name) m.insert(m.end(), {"--tap", std::string(k) + "@" + std::to_string(at)}), at += 4;
    m.insert(m.end(), {"--click-at", "470,320@100"});
    v.insert(v.end(), m.begin(), m.end());
    return v;
  };
  const std::vector<std::string> common = {"--install", install, "--no-launcher", "--hidden", "--nosound", "--net-bind",
                                           "127.0.0.1", "--frame-ms", "33", "--net-soak", "--net-seconds", "60"};
  std::vector<std::string> va = menus({"--write-dir", dir + "/a", "--net-port", game, "--net-discovery", lan,
                                       "--click-at", "421,406@180", "--click-players", "183,430@60/2",
                                       "--click-players", "246,290@100/2", "--click-players", "515,446@140/2",
                                       "--click-players", "585,418@600/2", "--frames", "2400"},
                                      {"0x14", "0x12", "0x1f", "0x14"});
  va.insert(va.end(), common.begin(), common.end());
  std::vector<std::string> vb = menus({"--write-dir", dir + "/b", "--net-port", "0", "--net-lan", "127.0.0.1:" + lan,
                                       "--click-sessions", "100,143@10/1", "--click-sessions", "240,406@40/1",
                                       "--click-players", "515,446@300/2", "--net-walk", "3,60",
                                       "--blur-ingame", "200:3000", "--frames", "2400"},
                                      {"0x30", "0x12", "0x1f", "0x14"});
  vb.insert(vb.end(), common.begin(), common.end());
  const pid_t a = spawn(va, dir + "/a.log");
  for (int i = 0; i < 400 && read(dir + "/a.log").find("multiplayer page 2") == std::string::npos; ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  const pid_t b = spawn(vb, dir + "/b.log");
  int st = 0;
  if (b > 0) waitpid(b, &st, 0);
  if (a > 0) waitpid(a, &st, 0);
  // B inactive for 3 s from the wall time it logs: its own lines go on (its
  // frames run), and A sees B walk on through it.
  const std::string la = read(dir + "/a.log"), lb = read(dir + "/b.log");
  long long blur = -1;
  if (const size_t p = lb.find("mw3: blur at wall "); p != std::string::npos) blur = std::atoll(lb.c_str() + p + 18);
  auto lines = [](const std::string& t, auto&& each) {
    for (size_t at = 0; (at = t.find("mw3: soak menus clock", at)) != std::string::npos;) {
      const size_t end = t.find('\n', at);
      const std::string line = t.substr(at, end - at);
      at = end;
      long long wall = 0, heard = -1;
      float z = 0;
      if (const size_t w = line.find(" wall "); w != std::string::npos) wall = std::atoll(line.c_str() + w + 6);
      if (const size_t h = line.find(" heard "); h != std::string::npos) heard = std::atoll(line.c_str() + h + 7);
      if (const size_t q = line.find("; sees "); q != std::string::npos) {
        unsigned id;
        float x, y;
        std::sscanf(line.c_str() + q, "; sees %u %f %f %f", &id, &x, &y, &z);
      }
      each(wall, z, heard);
    }
  };
  int b_during = 0;
  lines(lb, [&](long long w, float, long long) { b_during += blur > 0 && w >= blur + 300 && w <= blur + 2700; });
  // A's dead reckoning carries B on either way: what A last heard from B
  // (ms) is what shows the states coming.
  // A's clock is the stepped one (--frame-ms, faster than the wall's), so the
  // ages are against the same span before the blur.
  float first = 0, last = 0;
  long long oldest = -1, before = -1;
  bool seen = false;
  lines(la, [&](long long w, float z, long long heard) {
    if (blur > 0 && w >= blur - 2700 && w <= blur - 300) before = std::max(before, heard);
    if (blur <= 0 || w < blur + 300 || w > blur + 2700) return;
    if (!seen) first = z, seen = true;
    last = z;
    oldest = std::max(oldest, heard);
  });
  std::printf("  B inactive at %lld: its lines meanwhile %d; A saw B move %.1f m, B's last state at most %lld ms old (%lld before)\n",
              blur, b_during, std::fabs(last - first), oldest, before);
  EXPECT(blur > 0 && b_during >= 3);
  EXPECT(seen && std::fabs(last - first) > 5.0f && before >= 0 && oldest >= 0 && oldest <= 3 * before + 300);
}
#endif

#if !defined(_WIN32)  // posix_spawn, waitpid
// Playtest W46 (and W44): Escape in a network match shows the quit box over
// the cockpit and the match goes on under it (bug fixes on): moving and the
// mouse's fire as normal; Escape again or N closes it, Y leaves to the main
// menu, and the others drop the player at once (ENet's disconnect sent now).
TEST(sdl_two_processes_leave_box_keeps_play_and_leaves) {
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!std::filesystem::exists(install + "/zbd/mechlib.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_net_leave";
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir + "/a", ec);
  std::filesystem::create_directories(dir + "/b", ec);
  auto spawn = [&](std::vector<std::string> args, const std::string& log) {
    std::vector<std::string> v = {MW3_BIN};
    v.insert(v.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (std::string& x : v) argv.push_back(x.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid = 0;
    if (posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), environ) != 0) pid = -1;
    posix_spawn_file_actions_destroy(&fa);
    return pid;
  };
  auto read = [](const std::string& path) {
    std::string text;
    if (std::FILE* f = std::fopen(path.c_str(), "r")) {
      char buf[4096];
      for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
      std::fclose(f);
    }
    return text;
  };
  const int base = 46000 + static_cast<int>(getpid() % 2000) * 3;
  const std::string game = std::to_string(base), lan = std::to_string(base + 1);
  auto menus = [](std::vector<std::string> v, std::initializer_list<const char*> name) {
    std::vector<std::string> m = {"--click-at", "132,285@40"};
    int at = 70;
    for (const char* k : name) m.insert(m.end(), {"--tap", std::string(k) + "@" + std::to_string(at)}), at += 4;
    m.insert(m.end(), {"--click-at", "470,320@100"});
    v.insert(v.end(), m.begin(), m.end());
    return v;
  };
  // A plays on after B leaves until its own cap: the lobby's waits run in real time while a hidden run's frames go
  // faster, so a loaded machine left A 4 lines after B went (more than 5 wanted); 3600 frames give it room.
  const std::vector<std::string> common = {"--install", install, "--no-launcher", "--hidden", "--nosound", "--net-bind",
                                           "127.0.0.1", "--frame-ms", "33", "--net-soak", "--net-seconds", "60"};
  std::vector<std::string> va = menus({"--write-dir", dir + "/a", "--net-port", game, "--net-discovery", lan,
                                       "--click-at", "421,406@180", "--click-players", "183,430@60/2",
                                       "--click-players", "246,290@100/2", "--click-players", "515,446@140/2",
                                       "--click-players", "585,418@600/2", "--frames", "3600"},
                                      {"0x14", "0x12", "0x1f", "0x14"});
  va.insert(va.end(), common.begin(), common.end());
  std::vector<std::string> vb = menus({"--write-dir", dir + "/b", "--net-port", "0", "--net-lan", "127.0.0.1:" + lan,
                                       "--click-sessions", "100,143@10/1", "--click-sessions", "240,406@40/1",
                                       "--click-players", "515,446@300/2", "--net-walk", "3,60",
                                       "--tap-ingame", "0x01@200:203", "--hold-ingame", "260:290", "--tap-ingame", "0x01@330:333",
                                       "--tap-ingame", "0x01@400:403", "--tap-ingame", "0x31@430:433",
                                       "--tap-ingame", "0x01@500:503", "--tap-ingame", "0x15@530:533", "--fire-probe",
                                       "--verbose", "--frames", "2400"},
                                      {"0x30", "0x12", "0x1f", "0x14"});
  vb.insert(vb.end(), common.begin(), common.end());
  const pid_t a = spawn(va, dir + "/a.log");
  for (int i = 0; i < 400 && read(dir + "/a.log").find("multiplayer page 2") == std::string::npos; ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  const pid_t b = spawn(vb, dir + "/b.log");
  int st = 0;
  if (b > 0) waitpid(b, &st, 0);
  if (a > 0) waitpid(a, &st, 0);
  const std::string la = read(dir + "/a.log"), lb = read(dir + "/b.log");
  auto count = [](const std::string& t, const char* w) {
    int n = 0;
    for (size_t at = 0; (at = t.find(w, at)) != std::string::npos; ++at) ++n;
    return n;
  };
  // B's box: up at 200 (Escape), down at 330 (Escape again), up at 400, down
  // at 430 (N), up at 500, down at 530 (Y: the match left, the main menu).
  const int ups = count(lb, "mw3: quit box up"), downs = count(lb, "mw3: quit box down");
  const size_t core = lb.find("state Core State"), menu = core == std::string::npos ? core : lb.find("state Main State", core);
  // With the box up (frames 200..330) B's mouse fires (the probe's trigger
  // from 260) and B walks on.
  int first = -1, fired_at = -1;
  float z_up = 0, z_down = 0;
  for (size_t at = 0; (at = lb.find("mw3: fire probe frame ", at)) != std::string::npos;) {
    const size_t end = lb.find('\n', at);
    int f = 0, trig = 0;
    unsigned buttons = 0;
    unsigned long long ms = 0;
    float reload = 0;
    std::sscanf(lb.c_str() + at, "mw3: fire probe frame %d ms %llu buttons %u trigger %d reload %f", &f, &ms, &buttons, &trig, &reload);
    at = end;
    if (first < 0) first = f;
    if (fired_at < 0 && f - first >= 260 && f - first < 330 && trig && reload >= 100.0f) fired_at = f - first;
  }
  int line = 0;
  for (size_t at = 0; (at = lb.find("mw3: soak menus clock", at)) != std::string::npos;) {
    const size_t end = lb.find('\n', at);
    const std::string l = lb.substr(at, end - at);
    at = end;
    float x, y, z;
    unsigned id;
    const size_t me = l.find(" me ");
    if (me == std::string::npos || std::sscanf(l.c_str() + me, " me %u %f %f %f", &id, &x, &y, &z) != 4) continue;
    ++line;  // a line each 15 frames from the game's first
    if (line == 15) z_up = z;    // frame 210: the box up
    if (line == 21) z_down = z;  // frame 300: still up
  }
  // A: B's mech gone from A's lines soon after B's Y (the disconnect at once),
  // and A playing on.
  int with_b = 0, after = 0;
  bool gone = false;
  for (size_t at = 0; (at = la.find("mw3: soak menus clock", at)) != std::string::npos;) {
    const size_t end = la.find('\n', at);
    const bool sees = la.substr(at, end - at).find("; sees 2 ") != std::string::npos;
    at = end;
    if (sees) ++with_b, gone = false;
    else if (with_b > 0) gone = true, ++after;
  }
  std::printf("  B's box up %d, down %d; fired at %d with it up; walked %.1f m under it; on the main menu %d; A saw B in %d lines, "
              "then %d without\n", ups, downs, fired_at, std::fabs(z_down - z_up), menu != std::string::npos, with_b, after);
  EXPECT(ups == 3 && downs == 3 && menu != std::string::npos);
  EXPECT(fired_at >= 260 && fired_at < 300 && std::fabs(z_down - z_up) > 5.0f);
  EXPECT(with_b > 5 && gone && after > 5);
}
#endif

#if !defined(_WIN32)  // posix_spawn, waitpid
// The whole menu path twice over (piece 14c, the lead's check): A hosts, B
// joins; each game lasts 20 s (--net-seconds, ours), A is held 50 m from B
// and wrecked 8 s in (B's kill); its end goes through the Multi-Exit State
// and the main menu back to the lobby (page 2), which shows the game's
// scores the same on both machines; there (--click-return, from each
// return) A locks, says OK and readies, B readies, A starts, and they play
// again. Three games, two returns.
TEST(sdl_two_processes_lobby_game_and_back_twice) {
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!std::filesystem::exists(install + "/zbd/mechlib.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_net_rounds";
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir + "/a", ec);
  std::filesystem::create_directories(dir + "/b", ec);
  auto spawn = [&](std::vector<std::string> args, const std::string& log) {
    std::vector<std::string> v = {MW3_BIN};
    v.insert(v.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (std::string& x : v) argv.push_back(x.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid = 0;
    if (posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), environ) != 0) pid = -1;
    posix_spawn_file_actions_destroy(&fa);
    return pid;
  };
  auto read = [](const std::string& path) {
    std::string text;
    if (std::FILE* f = std::fopen(path.c_str(), "r")) {
      char buf[4096];
      for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
      std::fclose(f);
    }
    return text;
  };
  const int base = 38000 + static_cast<int>(getpid() % 2000) * 3;
  const std::string game = std::to_string(base), lan = std::to_string(base + 1);
  auto menus = [](std::vector<std::string> v, std::initializer_list<const char*> name) {
    std::vector<std::string> m = {"--click-at", "132,285@40"};
    int at = 70;
    for (const char* k : name) m.insert(m.end(), {"--tap", std::string(k) + "@" + std::to_string(at)}), at += 4;
    m.insert(m.end(), {"--click-at", "470,320@100"});
    v.insert(v.end(), m.begin(), m.end());
    return v;
  };
  const std::vector<std::string> common = {"--install", install, "--no-launcher", "--hidden", "--nosound", "--net-bind",
                                           "127.0.0.1", "--frame-ms", "33", "--net-soak", "--net-seconds", "20"};
  // The frames are wall time (--frame-ms 33 paced, network on): three games of
  // 20 s and two returns of about 29 s reach the third game near frame 4300.
  // A: HOST; with B in, and again after each game: LOCK OPTIONS, its OK, I AM READY, START.
  std::vector<std::string> va = menus({"--write-dir", dir + "/a", "--net-port", game, "--net-discovery", lan,
                                       "--click-at", "421,406@180", "--click-players", "183,430@60/2",
                                       "--click-players", "246,290@100/2", "--click-players", "515,446@140/2",
                                       "--click-players", "585,418@600/2", "--click-return", "183,430@100",
                                       "--click-return", "246,290@160", "--click-return", "515,446@220",
                                       "--click-return", "585,418@650", "--net-ahead", "50", "--net-kill-at", "8",
                                       "--tap-ingame", "0x58@400:402",
                                       "--frames", "5200"},
                                      {"0x14", "0x12", "0x1f", "0x14"});
  va.insert(va.end(), common.begin(), common.end());
  // B: JOIN; I AM READY in the lobby, and again after each game.
  std::vector<std::string> vb = menus({"--write-dir", dir + "/b", "--net-port", "0", "--net-lan", "127.0.0.1:" + lan,
                                       "--click-sessions", "100,143@10/1", "--click-sessions", "240,406@40/1",
                                       "--click-players", "515,446@300/2", "--click-return", "515,446@400",
                                       "--frames", "5200"},
                                      {"0x30", "0x12", "0x1f", "0x14"});
  vb.insert(vb.end(), common.begin(), common.end());
  const pid_t a = spawn(va, dir + "/a.log");
  for (int i = 0; i < 400 && read(dir + "/a.log").find("multiplayer page 2") == std::string::npos; ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  const pid_t b = spawn(vb, dir + "/b.log");
  int st = 0;
  if (b > 0) waitpid(b, &st, 0);
  if (a > 0) waitpid(a, &st, 0);
  const std::string la = read(dir + "/a.log"), lb = read(dir + "/b.log");
  auto count = [](const std::string& t, const char* w) {
    int n = 0;
    for (size_t at = 0; (at = t.find(w, at)) != std::string::npos; ++at) ++n;
    return n;
  };
  // "lobby entered N, scores: <line> | <line>": the scores the return shows.
  auto scores = [](const std::string& t, int n) {
    const std::string key = "lobby entered " + std::to_string(n) + ", scores: ";
    const size_t at = t.find(key);
    if (at == std::string::npos) return std::string("(none)");
    return t.substr(at + key.size(), t.find('\n', at) - at - key.size());
  };
  const std::string a2 = scores(la, 2), b2 = scores(lb, 2), a3 = scores(la, 3), b3 = scores(lb, 3);
  std::printf("  games: A %d, B %d; ended: A %d, B %d\n  after 1: %s\n  after 2: %s\n", count(la, "soak menus game in"),
              count(lb, "soak menus game in"), count(la, "soak menus game over"), count(lb, "soak menus game over"),
              a2.c_str(), a3.c_str());
  EXPECT(count(la, "soak menus game in") == 3 && count(lb, "soak menus game in") == 3);
  EXPECT(count(la, "soak menus game over") >= 2 && count(lb, "soak menus game over") >= 2);
  EXPECT(count(la, "Loading [ c1 ]") == 3 && count(lb, "Loading [ c1 ]") == 3);
  // Each game's scores, the same on both: B's kill of A (score, kills, suicides), A's nothing.
  char n1[32] = {}, n2[32] = {};
  int s1 = -1, k1 = -1, d1 = -1, s2 = -1, k2 = -1, d2 = -1;
  std::sscanf(a2.c_str(), "%31s %d %d %d | %31s %d %d %d", n1, &s1, &k1, &d1, n2, &s2, &k2, &d2);
  EXPECT(a2 == b2 && a3 == b3 && a2 == a3);
  EXPECT(std::string(n1) == "best" && s1 == 1 && k1 == 1 && d1 == 0);
  EXPECT(std::string(n2) == "test" && s2 == 0 && k2 == 0 && d2 == 0);
  // W43: F12 in the game shows the network scores (0xdd5, its columns, a line
  // each player), not the campaign's MISSION COMPLETE.
  const size_t box = la.find("mw3: soak menus box: ");
  const std::string boxed = box == std::string::npos ? "" : la.substr(box + 21, la.find('\n', box) - box - 21);
  std::printf("  A's F12 box: %s\n", boxed.c_str());
  EXPECT(boxed.rfind("Network Game Scores | ", 0) == 0 && boxed.find("best") != std::string::npos &&
         boxed.find("test") != std::string::npos && boxed.find("C O M P L E T E") == std::string::npos);
}
#endif

#if !defined(_WIN32)  // posix_spawn, waitpid
// Playtest W42: the mech lab from the lobby listed no mechs (the lab's slots
// had no network game's, 0x004a5270 / 0x00437800). One mw3 hosting through
// the menus: LOCK OPTIONS and its OK, MECHLAB (the Lab State), Avatar from
// the stockpile, ACCEPT; back in the lobby the game's slot holds the Avatar
// (mech 1), not the stock Bushwacker (3).
TEST(sdl_lobby_mech_lab_picks_a_mech) {
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!std::filesystem::exists(install + "/zbd/mechlib.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_lobby_lab";
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir, ec);
  const int base = 44000 + static_cast<int>(getpid() % 2000) * 3;
  std::vector<std::string> v = {MW3_BIN, "--install", install, "--no-launcher", "--hidden", "--nosound",
                                "--net-bind", "127.0.0.1", "--frame-ms", "33", "--write-dir", dir, "--verbose",
                                "--net-port", std::to_string(base), "--net-discovery", std::to_string(base + 1),
                                "--click-at", "132,285@40", "--tap", "0x14@70", "--tap", "0x12@74", "--tap", "0x1f@78",
                                "--tap", "0x14@82", "--click-at", "470,320@100", "--click-at", "421,406@180",
                                "--click-at", "183,430@260", "--click-at", "246,290@320", "--click-at", "329,440@380",
                                "--click-at", "470,93@560", "--click-at", "595,460@640", "--frames", "760"};
  std::vector<char*> argv;
  for (std::string& x : v) argv.push_back(x.data());
  argv.push_back(nullptr);
  const std::string log = dir + "/out.log";
  posix_spawn_file_actions_t fa;
  posix_spawn_file_actions_init(&fa);
  posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  posix_spawn_file_actions_adddup2(&fa, 1, 2);
  pid_t pid = 0;
  if (posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), environ) != 0) pid = -1;
  posix_spawn_file_actions_destroy(&fa);
  int st = 0;
  if (pid > 0) waitpid(pid, &st, 0);
  std::string text;
  if (std::FILE* f = std::fopen(log.c_str(), "r")) {
    char buf[4096];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
    std::fclose(f);
  }
  auto has = [&](const char* w) { return text.find(w) != std::string::npos; };
  std::printf("  the lab %s; back with %s\n", has("state Lab State") ? "opened" : "not opened",
              has("lobby back from the lab, mech 1\n") ? "the Avatar" : "not the Avatar");
  EXPECT(has("state Lab State") && has("lobby back from the lab, mech 1\n"));
}
#endif

#if !defined(_WIN32)  // posix_spawn, waitpid
// The lobby's whole way to a game (multiplayer-port.md, piece 11c), one mw3
// hosting alone through the menus: MULTIPLAYER, a pilot, HOST; in the
// lobby LOCK OPTIONS and its OK, I AM READY, START; the Load state loads the
// lobby's world (Beachhead, c1) and is ready to launch.
TEST(sdl_lobby_host_alone_starts_a_game) {
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!std::filesystem::exists(install + "/zbd/mechlib.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_lobby_start";
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir, ec);
  const int base = 32000 + static_cast<int>(getpid() % 2000) * 3;
  std::vector<std::string> v = {MW3_BIN, "--install", install, "--no-launcher", "--hidden", "--nosound",
                                "--net-bind", "127.0.0.1", "--frame-ms", "33", "--write-dir", dir,
                                "--net-port", std::to_string(base), "--net-discovery", std::to_string(base + 1),
                                "--click-at", "132,285@40", "--tap", "0x14@70", "--tap", "0x12@74", "--tap", "0x1f@78",
                                "--tap", "0x14@82", "--click-at", "470,320@100", "--click-at", "421,406@180",
                                "--click-at", "183,430@260", "--click-at", "246,290@320", "--click-at", "515,446@380",
                                "--click-at", "585,418@440", "--frames", "1400"};
  std::vector<char*> argv;
  for (std::string& x : v) argv.push_back(x.data());
  argv.push_back(nullptr);
  const std::string log = dir + "/out.log";
  posix_spawn_file_actions_t fa;
  posix_spawn_file_actions_init(&fa);
  posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  posix_spawn_file_actions_adddup2(&fa, 1, 2);
  pid_t pid = 0;
  if (posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), environ) != 0) pid = -1;
  posix_spawn_file_actions_destroy(&fa);
  int st = 0;
  if (pid > 0) waitpid(pid, &st, 0);
  std::string text;
  if (std::FILE* f = std::fopen(log.c_str(), "r")) {
    char buf[4096];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
    std::fclose(f);
  }
  auto has = [&](const char* w) { return text.find(w) != std::string::npos; };
  std::printf("  lobby %s, world %s, %s\n", has("multiplayer page 2") ? "reached" : "not reached",
              has("Loading [ c1 ]") ? "c1 loading" : "not loading", has("Ready To Launch") ? "ready to launch" : "not ready");
  EXPECT(has("multiplayer page 2") && has("Loading [ c1 ]") && has("Ready To Launch"));
  EXPECT(!has("the Load state of this game"));
}
#endif

#if !defined(_WIN32)  // posix_spawn, waitpid
// Damage in a network game at a known range (multiplayer-port.md, piece 8d's
// check of the soak's little damage): two mw3 on loopback in c1mp1, B
// standing still, A held 40 m off facing it and firing (2 s in 7). Each
// machine decides hits on its own mech: B's own health falls, and A's view
// of B (its states' damaged parts) agrees with it.
TEST(sdl_network_damage_point_blank) {
  const int failures_before = check::failures;
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!std::filesystem::exists(install + "/zbd/mechlib.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_net_damage";
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir + "/a", ec);
  std::filesystem::create_directories(dir + "/b", ec);
  auto spawn = [&](std::vector<std::string> args, const std::string& log) {
    std::vector<std::string> a = {"/usr/bin/nice", "-n", "10", MW3_BIN};
    a.insert(a.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (std::string& x : a) argv.push_back(x.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid = 0;
    if (posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), environ) != 0) pid = -1;
    posix_spawn_file_actions_destroy(&fa);
    return pid;
  };
  auto read = [](const std::string& path) {
    std::string text;
    if (std::FILE* f = std::fopen(path.c_str(), "r")) {
      char buf[4096];
      for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
      std::fclose(f);
    }
    return text;
  };
  const std::vector<std::string> common = {"--install", install, "--no-launcher", "--hidden", "--nosound", "--net-bind",
                                           "127.0.0.1", "--mission", "c1mp1", "--net-wait", "2", "--net-minutes", "1",
                                           "--net-soak"};
  std::vector<std::string> ha = {"--write-dir", dir + "/a", "--host", "--net-port", "0", "--net-name", "A", "--net-drive",
                                 "1", "--net-staged", "0", "--net-ahead", "40"};
  ha.insert(ha.end(), common.begin(), common.end());
  const pid_t a = spawn(ha, dir + "/a.log");
  std::string port;
  for (int i = 0; i < 400 && port.empty(); ++i) {
    const std::string log = read(dir + "/a.log");
    const size_t at = log.find("hosting on port ");
    if (at != std::string::npos) port = log.substr(at + 16, log.find(' ', at + 16) - at - 16);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  EXPECT(!port.empty());
  std::vector<std::string> hb = {"--write-dir", dir + "/b", "--join", "127.0.0.1:" + port, "--net-name", "B"};
  hb.insert(hb.end(), common.begin(), common.end());
  const pid_t b = port.empty() ? -1 : spawn(hb, dir + "/b.log");
  int st = 0;
  if (b > 0) waitpid(b, &st, 0);
  if (a > 0) waitpid(a, &st, 0);
  // The last line with 2 s left on each: B's own health, and A's view of it.
  auto last = [&](const std::string& text, float* own, float* seen) {
    *own = *seen = -1;
    for (size_t at = 0; (at = text.find("mw3: soak 1", at)) != std::string::npos;) {
      const size_t end = text.find('\n', at);
      const std::string line = text.substr(at, end - at);
      at = end;
      float clock = 0;
      if (std::sscanf(line.c_str(), "mw3: soak %*lld rss %*zu clock %f", &clock) != 1 || clock < 2.0f) continue;
      const size_t h = line.find(" health ");
      if (h != std::string::npos) *own = std::strtof(line.c_str() + h + 8, nullptr);
      const size_t s2 = line.find("; sees ");
      const size_t h2 = s2 == std::string::npos ? s2 : line.find(" health ", s2);
      if (h2 != std::string::npos) *seen = std::strtof(line.c_str() + h2 + 8, nullptr);
    }
  };
  float a_own, a_sees_b, b_own, b_sees_a;
  last(read(dir + "/a.log"), &a_own, &a_sees_b);
  last(read(dir + "/b.log"), &b_own, &b_sees_a);
  std::printf("  B's health: its own %.3f, as A sees it %.3f; A's own %.3f\n", b_own, a_sees_b, a_own);
  EXPECT(b_own >= 0 && b_own < 0.95f);                 // A's shots hit B on B's machine
  EXPECT(a_sees_b >= 0 && std::fabs(a_sees_b - b_own) < 0.02f);  // and A's view of B carries it
  EXPECT(a_own > 0.999f);                              // B never fired
  // A failure says what each machine saw (2026-11-29: one under a loaded night's suites left nothing to read): its
  // network lines (the join, the players in), and its soak lines every 10 s of the clock, the last with 2 s left and
  // the game's end: shots, positions, health.
  if (check::failures > failures_before)
    for (const char* who : {"a", "b"}) {
      const std::string text = read(dir + "/" + who + ".log");
      std::vector<std::string> said;
      std::string last_live;
      bool first = true;
      for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find('\n', at), text.size());
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        float clock = -1;
        const bool soak = std::sscanf(line.c_str(), "mw3: soak %*lld rss %*zu clock %f", &clock) == 1;
        if (soak && clock >= 2.0f) last_live = line;
        if (line.find("mw3: network:") == 0 || line.find("mw3: soak game over") == 0 ||
            (soak && (first || (clock >= 0 && std::fmod(clock, 10.0f) < 0.25f))))
          said.push_back(line);
        if (soak) first = false;
      }
      if (!last_live.empty()) said.push_back("(the last with 2 s left) " + last_live);
      std::printf("  %s.log:\n", who);
      for (size_t i = 0; i < said.size() && i < 40; ++i) std::printf("    %s\n", said[i].substr(0, 240).c_str());
    }
}
#endif

#if !defined(_WIN32)  // posix_spawn, waitpid, kill
// The soak test (docs/multiplayer-port.md, piece 8b), MW3_SOAK=1 only: four
// hidden mw3 under nice on loopback in a network game on c1mp1, a host and
// three joiners, each driving its mech (walk, turn, fire), under 5% loss and
// 80 ms each way, for MW3_SOAK_MINUTES (30) on the game's clock. Each prints
// where its own mech and every remote one are each half second. Checked: no
// crash and a clean game over on the clock in all four; memory not growing
// (the last tenth's against the second's); every remote mech tracked within
// a few metres of its owner's own track at the same time; the four score
// tables alike, with the staged kills in them.
TEST(sdl_network_soak_four_players) {
  const char* on = std::getenv("MW3_SOAK");
  if (!on || std::strcmp(on, "1") != 0) return;
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!std::filesystem::exists(install + "/zbd/mechlib.zbd", ec)) return;
  const int minutes = std::getenv("MW3_SOAK_MINUTES") ? std::atoi(std::getenv("MW3_SOAK_MINUTES")) : 30;
  // MW3_SOAK_DIR keeps the four logs there (the test's own folder goes at its end).
  const std::string dir = std::getenv("MW3_SOAK_DIR") ? std::getenv("MW3_SOAK_DIR") : std::string(MW3_TEST_TMP) + "/sdl_net_soak";
  std::filesystem::remove_all(dir, ec);
  auto spawn = [&](std::vector<std::string> args, const std::string& log) {
    std::vector<std::string> a = {"/usr/bin/nice", "-n", "15", MW3_BIN};
    a.insert(a.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (std::string& x : a) argv.push_back(x.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid = 0;
    if (posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), environ) != 0) pid = -1;
    posix_spawn_file_actions_destroy(&fa);
    return pid;
  };
  auto read = [](const std::string& path) {
    std::string text;
    if (std::FILE* f = std::fopen(path.c_str(), "r")) {
      char buf[4096];
      for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
      std::fclose(f);
    }
    return text;
  };
  constexpr int kDelayMs = 80;  // each way
  setenv("MW3_NET_LOSS", "0.05", 1);
  setenv("MW3_NET_DELAY", std::to_string(kDelayMs).c_str(), 1);
  auto args = [&](int n, const std::string& net) {
    std::filesystem::create_directories(dir + "/p" + std::to_string(n), ec);
    std::vector<std::string> v = {"--install", install, "--no-launcher", "--hidden", "--nosound", "--net-bind", "127.0.0.1",
                                  "--write-dir", dir + "/p" + std::to_string(n), "--mission", "c1mp1", "--net-wait", "4",
                                  "--net-minutes", std::to_string(minutes), "--net-drive", std::to_string(n), "--net-soak",
                                  "--net-name", "P" + std::to_string(n)};
    if (net.empty()) v.insert(v.end(), {"--host", "--net-port", "0"});
    else v.insert(v.end(), {"--join", net});
    return v;
  };
  std::vector<pid_t> pids = {spawn(args(1, ""), dir + "/p1.log")};
  std::string port;
  for (int i = 0; i < 400 && port.empty(); ++i) {
    const std::string log = read(dir + "/p1.log");
    const size_t at = log.find("hosting on port ");
    if (at != std::string::npos) port = log.substr(at + 16, log.find(' ', at + 16) - at - 16);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  EXPECT(!port.empty());
  for (int n = 2; n <= 4 && !port.empty(); ++n) pids.push_back(spawn(args(n, "127.0.0.1:" + port), dir + "/p" + std::to_string(n) + ".log"));
  unsetenv("MW3_NET_LOSS");
  unsetenv("MW3_NET_DELAY");
  // All four to their end, the game's clock and five minutes more at most.
  std::vector<int> status(pids.size(), -1);
  const auto until = std::chrono::steady_clock::now() + std::chrono::minutes(minutes + 5);
  for (size_t left = pids.size(); left > 0 && std::chrono::steady_clock::now() < until;) {
    left = 0;
    for (size_t i = 0; i < pids.size(); ++i) {
      if (pids[i] <= 0 || status[i] != -1) continue;
      int st = 0;
      if (waitpid(pids[i], &st, WNOHANG) == pids[i]) status[i] = st;
      else ++left;
    }
    if (left) std::this_thread::sleep_for(std::chrono::seconds(1));
  }
  for (size_t i = 0; i < pids.size(); ++i)
    if (pids[i] > 0 && status[i] == -1) {
      kill(pids[i], SIGKILL);
      waitpid(pids[i], &status[i], 0);
      std::printf("  player %zu still running at the end: killed\n", i + 1);
    }
  // Each one's lines: its own place by time, what it saw of the others, its
  // memory, its scores.
  struct Seen { long long t; uint32_t id; float x, z, top; };
  struct Own { long long t; float x, z; int alive; };
  struct Log { uint32_t id = 0; float top = -1; std::vector<Own> own; std::vector<Seen> seen; std::vector<size_t> rss; std::string scores; std::set<uint32_t> last_seen; };
  // A part's " top S": the mech's loadout's top speed (m/s), -1 without one.
  auto top_in = [](const std::string& line, size_t from, size_t to) {
    const size_t k = line.find(" top ", from);
    return k == std::string::npos || k >= to ? -1.0f : std::strtof(line.c_str() + k + 5, nullptr);
  };
  std::vector<Log> logs(pids.size());
  for (size_t i = 0; i < pids.size(); ++i) {
    const std::string text = read(dir + "/p" + std::to_string(i + 1) + ".log");
    Log& L = logs[i];
    for (size_t at = 0; (at = text.find("mw3: soak ", at)) != std::string::npos;) {
      const size_t end = text.find('\n', at);
      const std::string line = text.substr(at, end - at);
      at = end;
      if (line.rfind("mw3: soak game over, scores ", 0) == 0) {
        L.scores = line.substr(28);
        continue;
      }
      long long t = 0;
      size_t kb = 0;
      float clock = 0, x, y, z;
      unsigned id;
      int alive, used = 0;
      if (std::sscanf(line.c_str(), "mw3: soak %lld rss %zu clock %f shots %*d me %u %f %f %f %d%n", &t, &kb, &clock, &id, &x, &y,
                      &z, &alive, &used) < 8)
        continue;
      L.id = id, L.rss.push_back(kb), L.own.push_back({t, x, z, alive});
      L.top = top_in(line, used, line.find("; sees ", used));
      // The others seen at the end: the last line with 2 s left (in the last
      // seconds the end's unload takes the mechs).
      const bool counted = clock >= 2.0f;
      if (counted) L.last_seen.clear();
      for (size_t p = line.find("; sees ", used); p != std::string::npos; p = line.find("; sees ", p + 1)) {
        unsigned who;
        int active;
        if (std::sscanf(line.c_str() + p, "; sees %u %f %f %f %d", &who, &x, &y, &z, &active) != 5) continue;
        if (counted) L.last_seen.insert(who);
        if (active) L.seen.push_back({t, who, x, z, top_in(line, p + 7, line.find("; sees ", p + 7))});
      }
    }
  }
  // The owner's place at time t, between its two lines (null: none, or a
  // death or respawn within a second of it).
  auto owner_at = [&](uint32_t id, long long t, float out[2]) {
    for (const Log& L : logs) {
      if (L.id != id) continue;
      for (size_t k = 1; k < L.own.size(); ++k) {
        const Own &a = L.own[k - 1], &b = L.own[k];
        if (b.t < t) continue;
        if (a.t > t || !a.alive || !b.alive || std::hypot(b.x - a.x, b.z - a.z) > 30.0f) return false;
        if (k < 3 || k + 2 >= L.own.size() || !L.own[k - 2].alive || !L.own[k + 1].alive) return false;
        const float f = b.t == a.t ? 0.0f : static_cast<float>(t - a.t) / static_cast<float>(b.t - a.t);
        out[0] = a.x + (b.x - a.x) * f, out[1] = a.z + (b.z - a.z) * f;
        return true;
      }
    }
    return false;
  };
  // The tracking limit from the run's own numbers: the remote mech is where its last state put it, moved on by
  // its controls (the state's throttle and turn) and pulled to the state's place, so it is behind its owner by
  // at most the top speed times one way's delay, a send period (net_send_period at four players, the lobby's
  // rate 0: 1/7 s, 0x00470b40) and a frame (30 fps), with half a metre over. The top speed is measured: each
  // owner's 95th-percentile speed between its own lines, the fastest of the four.
  float v_top = 0;
  for (const Log& L : logs) {
    std::vector<float> v;
    for (size_t k = 1; k < L.own.size(); ++k) {
      const Own &a = L.own[k - 1], &b = L.own[k];
      const float d = std::hypot(b.x - a.x, b.z - a.z);
      if (a.alive && b.alive && b.t > a.t && d < 30.0f) v.push_back(d * 1000.0f / static_cast<float>(b.t - a.t));
    }
    std::sort(v.begin(), v.end());
    if (!v.empty()) v_top = std::max(v_top, v[v.size() * 95 / 100]);
  }
  const float limit = v_top * (kDelayMs / 1000.0f + 1.0f / 7.0f + 1.0f / 30.0f) + 0.5f;
  std::printf("  tracking limit %.2f m (top speed %.1f m/s)\n", limit, v_top);
  // Each remote mech as fast as its owner's own (its loadout came over whole): a remote too slow is pulled along
  // by every state, its tracking error no more than lag's, so only this catches it (pm-tests 34: PM's engine read
  // from MW3's bits, 6.3 m/s against 22.5).
  int speeds_off = 0;
  for (const Log& L : logs)
    for (const Seen& s : L.seen)
      for (const Log& O : logs)
        if (O.id == s.id && (O.top < 0 || s.top < 0 || std::fabs(s.top - O.top) > 0.01f * O.top + 0.01f)) {
          if (speeds_off++ < 3) std::printf("  player %u sees %u at top speed %.2f, its own %.2f\n", L.id, s.id, s.top, O.top);
        }
  bool clean = true, over = true, tracked = true, memory = true;
  for (size_t i = 0; i < pids.size(); ++i) {
    Log& L = logs[i];
    const bool exited = WIFEXITED(status[i]) && WEXITSTATUS(status[i]) == 0;
    clean &= exited;
    over &= !L.scores.empty();
    std::vector<float> err;
    for (const Seen& s : L.seen) {
      float o[2];
      if (owner_at(s.id, s.t, o)) err.push_back(std::hypot(s.x - o[0], s.z - o[1]));
    }
    std::sort(err.begin(), err.end());
    const float p95 = err.empty() ? 1e9f : err[std::min(err.size() - 1, err.size() * 95 / 100)];
    const float median = err.empty() ? 1e9f : err[err.size() / 2];
    // Memory: the median of the last tenth's lines against the second tenth's (the first: the load).
    float growth = 1e9f;
    const size_t n = L.rss.size();
    if (n >= 20) {
      auto med = [&](size_t from, size_t to) {
        std::vector<size_t> v(L.rss.begin() + static_cast<long>(from), L.rss.begin() + static_cast<long>(to));
        std::sort(v.begin(), v.end());
        return static_cast<float>(v[v.size() / 2]);
      };
      growth = med(n * 9 / 10, n) / med(n / 10, n * 2 / 10) - 1.0f;
    }
    std::printf("  player %zu (id %u): %s, %zu lines, sees %zu others at the end, tracking median %.2f m p95 %.2f m over %zu, "
                "memory %+.1f%% (%zu KB at the end), scores \"%s\"\n",
                i + 1, L.id, exited ? "exited" : "did not exit cleanly", n, L.last_seen.size(), median, p95, err.size(),
                growth * 100.0f, n ? L.rss.back() : 0, L.scores.c_str());
    tracked &= L.last_seen.size() == pids.size() - 1 && err.size() >= 20 && p95 < limit;
    memory &= growth < 0.10f;
  }
  EXPECT(clean);
  EXPECT(over);
  EXPECT(tracked);
  EXPECT(speeds_off == 0);
  EXPECT(memory);
  bool alike = !logs.empty();
  for (const Log& L : logs) alike &= L.scores == logs[0].scores;
  EXPECT(alike);
  // The staged kills (one each two minutes) reached the table: some kill or death in it.
  int tally = 0;
  for (size_t at = 0; !logs.empty() && (at = logs[0].scores.find(':', at)) != std::string::npos; ++at) {
    int k = 0, d = 0;
    if (std::sscanf(logs[0].scores.c_str() + at, ":%d/%d", &k, &d) == 2) tally += k + d;
  }
  EXPECT(tally > 0);
}
#endif

#if !defined(_WIN32)  // posix_spawn (ours, not on Windows)
// The bug fixes switch (ours; fixes.md, The bug fixes switch): --original or
// bugfixes=0 in mw3.cfg turn every play-changing fix off, said at the start;
// bugfixes=1 and no line leave them on.
TEST(sdl_program_bugfixes_switch) {
  // The Upgrades page's five (upgrades-sort.md): 1.0.x's bugfixes= becomes
  // the five keys at the first start; --original turns the five off for the
  // run and saves nothing.
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_bugfixes";
  std::error_code ec;
  std::string cfg_after;
  auto run = [&](const char* cfg, bool original) {
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    if (cfg)
      if (std::FILE* f = std::fopen((dir + "/mw3.cfg").c_str(), "w")) std::fputs(cfg, f), std::fclose(f);
    std::vector<std::string> a = {"--write-dir", dir, "--nosound", "--hidden", "--frames", "3"};
    if (original) a.push_back("--original");
    const std::string log = dir + "/../sdl_bugfixes.log";
    const pid_t pid = spawn_mw3(a, log);
    int status = 0;
    if (pid > 0) waitpid(pid, &status, 0);
    auto read = [](const std::string& p) {
      std::string text;
      if (std::FILE* f = std::fopen(p.c_str(), "r")) {
        char buf[4096];
        for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
        std::fclose(f);
      }
      return text;
    };
    cfg_after = read(dir + "/mw3.cfg");
    return read(log).find("mw3: --original: the five upgrades off") != std::string::npos;
  };
  auto has = [&](const char* k) { return cfg_after.find(k) != std::string::npos; };
  EXPECT(!run(nullptr, false));
  EXPECT(!run("bugfixes=0\n", false));
  EXPECT(!has("bugfixes=") && has("upgrade_water=0") && has("upgrade_mfb_regroup=0") && has("upgrade_improved_ai=0") &&
         has("upgrade_artemis=0") && has("upgrade_small_fixes=0"));
  EXPECT(!run("bugfixes=1\n", false));
  EXPECT(!has("bugfixes=") && has("upgrade_water=1") && has("upgrade_small_fixes=1"));
  EXPECT(run(nullptr, true));
  EXPECT(run("upgrade_water=1\n", true) && cfg_after == "upgrade_water=1\n");  // --original wins, saves nothing
}
#endif

#if !defined(_WIN32)
// The launcher's first-start notes (lead's launcher list, item 5): the
// data's version and the music, in the launcher's words (SETUP's buttons);
// nothing to say for 1.2 data with music. 1.0's data and a mix need no note
// either: they load as 1.2 (docs/patch12.md); only data of an unknown
// version is told about the patch. The music is any CD track's file.
// The launcher's window is 16:9 unless --window gave a size (2026-11-10):
// the game's own 1280x960 default is not handed to it.
TEST(launcher_window_is_16_9_by_default) {
  sdlfe::LauncherOptions lo;
  EXPECT(lo.win_w == 1280 && lo.win_h == 720);
  lo.window_from(false, 1280, 960);  // the program's default, no --window
  EXPECT(lo.win_w * 9 == lo.win_h * 16 && lo.win_w == 1280 && lo.win_h == 720);
  lo.window_from(true, 800, 600);  // --window 800x600
  EXPECT(lo.win_w == 800 && lo.win_h == 600);
  lo.window_from(true, 0, 0);  // a size that did not parse: kept
  EXPECT(lo.win_w == 800 && lo.win_h == 600);
}

TEST(launcher_first_start_notes) {
  const std::vector<std::string> none = sdlfe::launcher_notes("1.2", true, true, "M");
  const std::vector<std::string> v10 = sdlfe::launcher_notes("1.0", false, true, "M");
  const std::vector<std::string> mix = sdlfe::launcher_notes("1.0 with 1.2 files", true, true, "M");
  const std::vector<std::string> odd = sdlfe::launcher_notes("unknown", true, true, "M");
  const std::vector<std::string> cd = sdlfe::launcher_notes("1.2", true, false, "M");   // movies left on the CD
  const std::vector<std::string> both = sdlfe::launcher_notes("1.2", false, false, "M");
  const bool counts = none.empty() && v10.size() == 1 && mix.empty() && odd.size() == 1 && cd.size() == 1 && both.size() == 1;
  EXPECT(counts);
  if (counts) {
    EXPECT(v10[0].find("No music yet") != std::string::npos && v10[0].find("ADD FROM MY DISC") != std::string::npos &&
           v10[0].find("in M as track02") != std::string::npos && v10[0].find("movies") == std::string::npos);
    EXPECT(odd[0].find("modded") != std::string::npos && odd[0].find("data mods") != std::string::npos &&
           odd[0].find("Mech3.exe") != std::string::npos && odd[0].find("1.2") == std::string::npos &&
           odd[0].find("SETUP") == std::string::npos);  // the 1.2 patch is built in now
    EXPECT(cd[0].find("no movies") != std::string::npos && cd[0].find("ADD FROM MY DISC") != std::string::npos &&
           cd[0].find("music") == std::string::npos);
    EXPECT(both[0].find("no movies") != std::string::npos && both[0].find("no music") != std::string::npos &&
           both[0].find(".cue") != std::string::npos);
  }
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher_music";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir, ec);
  EXPECT(!sdlfe::have_music({dir, ""}));
  std::ofstream(dir + "/track01.ogg") << "x";  // the data track's number: not music
  EXPECT(!sdlfe::have_music({dir}));
  std::ofstream(dir + "/track07.flac") << "x";
  EXPECT(sdlfe::have_music({"", dir}));
}

// The launcher's MW3 line with a long install folder (lead, after the PC's
// shot: it ran past the button's sides): shortened from the middle to the
// width, "Ready, official: data 1.2, program v1.1.0, " kept whole, the folder's end kept longer.
TEST(launcher_long_path_fits_the_button) {
  auto chars = [](const std::string& t) { return static_cast<int>(t.size()); };  // a width per character
  const std::string ready = "Ready, official: data 1.2, program v1.1.0, ";
  const std::string path = "C:\\Users\\SomebodyWithALongName\\Documents\\My Games\\MicroProse\\game\\mw3-1.2";
  const std::string fit = sdlfe::fit_middle(ready + path, ready.size(), 70, chars);  // about the plate's 500 px at 12 px
  std::printf("  %s\n", fit.c_str());
  EXPECT(static_cast<int>(fit.size()) <= 70 && fit.rfind(ready, 0) == 0 && fit.find("...") != std::string::npos);
  EXPECT(fit.size() > 64 && fit.compare(fit.size() - 7, 7, "mw3-1.2") == 0);  // its name, and as much as fits
  EXPECT(sdlfe::fit_middle("short", 0, 50, chars) == "short");
  EXPECT(sdlfe::fit_middle(ready + path, ready.size(), 10, chars) == ready + "...");  // too narrow: the words alone
}

// The launcher's one picker (2026-11-02: one option): an image or a
// download is itself the source; any other file stands for its folder
// (Mech3.exe or any file of an installed copy, zbd\ and video\ up one, or a
// disc's folder); a .bin with its .cue beside it is the .cue.
TEST(launcher_one_picker_takes_a_file_for_its_folder) {
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher_pick";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir + "/mw3/zbd", ec);
  std::filesystem::create_directories(dir + "/disc/VIDEO", ec);
  for (const char* f : {"/mw3/Mech3.exe", "/mw3/readme.txt", "/mw3/zbd/reader.zbd", "/disc/VIDEO/C1.AVI", "/disc/DATA1.HDR",
                        "/game.zip", "/disc.cue", "/disc.bin", "/lone.bin", "/disc.iso"})
    std::ofstream(dir + f) << "x";
  const std::vector<std::string> kinds = {"iso", "cue", "img", "zip", "7z", "rar"};
  EXPECT(sdlfe::pick_source(dir + "/mw3/Mech3.exe", kinds) == dir + "/mw3");
  EXPECT(sdlfe::pick_source(dir + "/mw3/readme.txt", kinds) == dir + "/mw3");
  EXPECT(sdlfe::pick_source(dir + "/mw3/zbd/reader.zbd", kinds) == dir + "/mw3");  // a valid install: zbd\ is not it
  EXPECT(sdlfe::pick_source(dir + "/disc/VIDEO/C1.AVI", kinds) == dir + "/disc");  // video\ up one
  EXPECT(sdlfe::pick_source(dir + "/disc/DATA1.HDR", kinds) == dir + "/disc");
  EXPECT(sdlfe::pick_source(dir + "/game.zip", kinds) == dir + "/game.zip");
  EXPECT(sdlfe::pick_source(dir + "/disc.iso", kinds) == dir + "/disc.iso");
  EXPECT(sdlfe::pick_source(dir + "/disc.bin", kinds) == dir + "/disc.cue");  // its sheet
  EXPECT(sdlfe::pick_source(dir + "/lone.bin", kinds) == dir);                // no sheet: a file, its folder
  EXPECT(sdlfe::pick_source(dir + "/disc", kinds) == dir + "/disc");          // a folder as it is
}

// The launcher's narrow spaces (lead, setup.png: "No MechWarrior 3was
// found"): DIN Condensed's space is 2 pixels at 13 and its digits draw a
// pixel past their advance, so the space after a digit vanished. A space
// under a fifth of the size is doubled; with the Mac's font, the blank gap
// after "3" is then as wide as the font's own between "a" and "g".
// An Arch install's launcher had none of the fixed paths: empty buttons. The
// package's font is drawn from; without it, a walk finds what the system has.
TEST(launcher_font_search_finds_any_system_face) {
  const std::string root = std::string(MW3_TEST_TMP) + "/font_search";
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root + "/noto/deep");
  std::filesystem::create_directories(root + "/misc");
  auto touch = [&](const char* f) { std::ofstream(root + f) << "x"; };
  for (const char* f : {"/noto/NotoColorEmoji.ttf", "/noto/NotoSans-Italic.ttf", "/noto/deep/NotoSans-Regular.ttf", "/misc/readme.txt",
                        "/misc/AAA-Symbols-Bold.ttf"})
    touch(f);
  const std::vector<std::string> files = sdlfe::scan_fonts({root, root + "/absent"});
  EXPECT(files.size() == 4);
  EXPECT(sdlfe::pick_font(files, {"Liberation.ttf"}) == root + "/noto/deep/NotoSans-Regular.ttf");  // upright text
  touch("/noto/deep/NotoSans-Bold.ttf");
  const std::vector<std::string> more = sdlfe::scan_fonts({root});
  EXPECT(sdlfe::pick_font(more, {"Liberation.ttf"}) == root + "/noto/deep/NotoSans-Bold.ttf");  // bold before upright
  EXPECT(sdlfe::pick_font(more, {"Liberation.ttf", "notosans-regular.TTF"}) == root + "/noto/deep/NotoSans-Regular.ttf");  // named first
  EXPECT(sdlfe::pick_font({root + "/noto/NotoColorEmoji.ttf"}, {}).empty());
  EXPECT(sdlfe::pick_font({}, {"x.ttf"}).empty());
  // A script's own face has no letters of ours: passed over (NotoSansArabic-Bold sorts first).
  const std::vector<std::string> faces = {"/f/NotoSansArabic-Bold.ttf", "/f/NotoSansArabic-Regular.ttf", "/f/Noto-Regular.ttf", "/f/Text-Bold.ttf"};
  auto latin = [](const std::string& f) { return f.find("Arabic") == std::string::npos; };
  EXPECT(sdlfe::pick_font(faces, {}) == "/f/NotoSansArabic-Bold.ttf");
  EXPECT(sdlfe::pick_font(faces, {}, latin) == "/f/Text-Bold.ttf");
  EXPECT(sdlfe::has_latin(std::string(MW3_ASSETS_FOR_TESTS) + "/launcher/font.ttf"));
  EXPECT(!sdlfe::has_latin(root + "/noto/NotoColorEmoji.ttf"));  // not a font at all
  EXPECT(!sdlfe::font_folders().empty() && sdlfe::font_folders().back() == "/usr/share/fonts");
  std::filesystem::remove_all(root);
}

TEST(launcher_narrow_spaces_widen) {
  EXPECT(sdlfe::widen_spaces("MechWarrior 3 was", 2, 13) == "MechWarrior  3  was");
  EXPECT(sdlfe::widen_spaces("MechWarrior 3 was", 3, 13) == "MechWarrior 3 was");  // wide enough: as is
  EXPECT(sdlfe::widen_spaces("none", 1, 13) == "none");
  const char* din = "/System/Library/Fonts/Supplemental/DIN Condensed Bold.ttf";
  if (!std::filesystem::exists(din) || !TTF_Init()) return;
  TTF_Font* f = TTF_OpenFont(din, 13.0f);
  EXPECT(f != nullptr);
  if (!f) return;
  auto gap = [&](const std::string& s) {  // blank columns between the first two inked runs
    SDL_Surface* t = TTF_RenderText_Blended(f, s.c_str(), 0, SDL_Color{255, 255, 255, 255});
    SDL_Surface* c = t ? SDL_ConvertSurface(t, SDL_PIXELFORMAT_ARGB8888) : nullptr;
    int blank = 0, best = -1;
    bool run = false;
    for (int x = 0; c && x < c->w && best < 0; ++x) {
      bool ink = false;
      for (int y = 0; y < c->h; ++y) ink |= (static_cast<const uint32_t*>(c->pixels)[y * (c->pitch / 4) + x] >> 24) > 32;
      if (ink && run && blank) best = blank;
      else if (ink) run = true, blank = 0;
      else if (run) ++blank;
    }
    if (c) SDL_DestroySurface(c);
    if (t) SDL_DestroySurface(t);
    return best;
  };
  int adv = 0;
  TTF_GetGlyphMetrics(f, ' ', nullptr, nullptr, nullptr, nullptr, &adv);
  const int before = gap("3 w"), after = gap(sdlfe::widen_spaces("3 w", adv, 13)), word = gap("a g");
  std::printf("  DIN 13: space %d px; the gap after 3 %d, widened %d, a to g %d\n", adv, before, after, word);
  EXPECT(adv * 5 < 13 && after > before && after >= word - 1);
  TTF_CloseFont(f);
  TTF_Quit();
}

// The launcher (ours, docs/launcher.md), drawn once into a BMP: with the
// development copy found, the games' screen; with none (MW3_FIND_INSTALL=1,
// an empty write dir), the setup screen; the progress screen. Each a
// lit 854x480 canvas (16:9), and the log says what it found.
TEST(sdl_program_launcher_screens) {
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir + "/wd", ec);
  std::filesystem::create_directories(dir + "/wd2", ec);
  // The first entry hovered (the PC's fresh install): a square plate lights its edge (at edge_x, edge_y,
  // the plate's top, the 640 block 107 in) in amber. The main screen's panels (2026-11-24): MW3's PLAY, at the
  // right of the first, lights too, no ripple.
  struct Shot {
    const char* screen;
    bool none;
    const char* says;
    const char* hover;
    int edge_x, edge_y;
  };
  for (const Shot& s : {Shot{"main", false, "screen main: MECHWARRIOR 3, MECHWARRIOR 3 SETTINGS, PIRATE'S MOON, PIRATE'S MOON SETTINGS, MECHWARRIOR 1 ORIGINAL, MECHWARRIOR 1 ORIGINAL SETTINGS, MECHWARRIOR 1, MECHWARRIOR 1 SETTINGS, INCEPTION ORIGINAL, INCEPTION ORIGINAL SETTINGS, CHECK FOR UPDATES, QUIT\n", "hover MECHWARRIOR 3: edge\n", 712, 110},
                        Shot{"setup", true, "screen find: FIND THE GAME, PICK A FILE, PICK A FOLDER, BACK\n", "hover FIND THE GAME: edge\n", 427, 222},
                        Shot{"pick", true, "screen find: FIND THE GAME, PICK A FILE, PICK A FOLDER, BACK\n", "hover FIND THE GAME: edge\n", 427, 222},
                        Shot{"work", false, "launcher: Found MechWarrior 3", "hover CANCEL: edge\n", 427, 372},
                        Shot{"notes", false, "screen notes: ADD FROM MY DISC, OK\n", "hover ADD FROM MY DISC: edge\n", 427, 318},
                        Shot{"disc", false, "screen notes: ADD FROM MY DISC, OK\n", "hover ADD FROM MY DISC: edge\n", 427, 318}}) {
    const std::string bmp = dir + "/" + s.screen + ".bmp", log = dir + "/" + s.screen + ".log";
    if (s.none) setenv("MW3_FIND_INSTALL", "1", 1);
    const pid_t pid = spawn_launcher({"--write-dir", dir + (s.none ? "/wd2" : "/wd"), "--launcher-shot", bmp, "--launcher-screen", s.screen}, log);
    if (s.none) unsetenv("MW3_FIND_INSTALL");
    int status = 0;
    EXPECT(waited(pid, &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    EXPECT(text.find("/launcher/font.ttf\n") != std::string::npos);  // the package's font, no system one asked
    SDL_Surface* img = SDL_LoadBMP(bmp.c_str());
    int lit = 0, n = 0;
    bool edge = s.edge_x < 0;
    if (img) {
      SDL_Surface* c = SDL_ConvertSurface(img, SDL_PIXELFORMAT_ARGB8888);
      if (c && s.edge_x >= 0) {
        const uint32_t p = static_cast<const uint32_t*>(c->pixels)[s.edge_y * (c->pitch / 4) + s.edge_x];
        edge = (p >> 16 & 0xff) > 230 && (p >> 8 & 0xff) > 150 && (p >> 8 & 0xff) < 200 && (p & 0xff) < 100;  // amber
      }
      for (int y = 0; c && y < c->h; y += 7)
        for (int x = 0; x < c->w; x += 7) {
          const uint32_t p = static_cast<const uint32_t*>(c->pixels)[y * (c->pitch / 4) + x];
          ++n, lit += std::max({p >> 16 & 0xff, p >> 8 & 0xff, p & 0xff}) > 40;
        }
      std::printf("launcher %s: %dx%d, %d of %d lit, says \"%s\" %d\n", s.screen, img->w, img->h, lit, n, s.says,
                  text.find(s.says) != std::string::npos);
      if (c) SDL_DestroySurface(c);
    }
    EXPECT(img && img->w == 854 && img->h == 480 && lit > n / 5);  // 16:9 (2026-11-08): more dark sky, 24% lit at least
    EXPECT(text.find(s.says) != std::string::npos);
    EXPECT(text.find(s.hover) != std::string::npos && edge);
    // The setup screens name the game they set up, not the launcher (2026-11-22: the kit names no game); the cards keep its title.
    EXPECT((text.find("launcher: header MECHWARRIOR 3\n") != std::string::npos) == (std::string(s.screen) != "main"));
    if (img) SDL_DestroySurface(img);
  }
}

// The mouse on the launcher (2026-11-24): the panels scroll under it with the wheel and by the scrollbar, the button
// it is over follows the list, a click opens a game's page and its BACK comes back to the list as it was scrolled, and
// a scrollbar drag let go over PLAY starts nothing.
TEST(sdl_program_launcher_follows_the_mouse) {
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher_mouse";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir + "/wd", ec);
  setenv("MW3_LAUNCHER_FRAMES", "400", 1);
  // A step prints what it found under the mouse as it came; the moves by a pixel let the list settle (it scrolls smoothly).
  const std::string settle = "move 712,130;move 712,131;move 712,132;move 712,133;";
  setenv("MW3_LAUNCHER_MOUSE",
         ("click 427,395;" + settle + "move 1,1;"                     // BEFORE YOU PLAY's OK; over MW3's PLAY
          "move 712,130;wheel -3;" + settle + "move 2,2;"                           // scrolled: another game's button
          "move 712,130;wheel 20;" + settle + "move 3,3;"                           // back at the top
          "down 808,130;move 808,131;up 712,130;" + settle + "move 4,4;"  // the scrollbar taken, let go over PLAY: no press
          "down 808,130;move 808,260;up 808,260;" + settle + "move 5,5;"  // dragged down
          "click 577,345;move 427,400;click 427,400;" + settle + "move 6,6")  // a gear, its page's BACK
             .c_str(),
         1);
  const pid_t pid = spawn_launcher({"--write-dir", dir + "/wd", "--window", "854x480", "--nosound", "--hidden"}, dir + "/launcher.log");
  unsetenv("MW3_LAUNCHER_MOUSE"), unsetenv("MW3_LAUNCHER_FRAMES");
  int status = 0;
  EXPECT(waited(pid, &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
  std::ifstream f(dir + "/launcher.log");
  std::vector<std::string> over;  // what each step found under the mouse as it came, and the screens between
  for (std::string line; std::getline(f, line);) {
    if (const size_t at = line.find("mouse: "); at != std::string::npos) over.push_back(line.substr(at + 7));
    else if (line.find("launcher: screen ") != std::string::npos) over.push_back(line.substr(line.find("screen "), 11));
  }
  for (const std::string& o : over) std::printf("  %s\n", o.c_str());
  const auto at = [&](const char* step) {
    for (const std::string& o : over)
      if (o.rfind(std::string("move ") + step + ", ", 0) == 0) return o.substr(o.find("over ") + 5);
    return std::string("no step");
  };
  EXPECT(at("1,1") == "MECHWARRIOR 3" && at("3,3") == "MECHWARRIOR 3" && at("4,4") == "MECHWARRIOR 3");
  for (const char* scrolled : {"2,2", "5,5"}) EXPECT(at(scrolled) != "MECHWARRIOR 3" && at(scrolled) != "nothing" && at(scrolled) != "no step");
  EXPECT(at("6,6") == at("5,5"));
  EXPECT(std::count(over.begin(), over.end(), "screen game") == 1 && std::count(over.begin(), over.end(), "screen main") == 2);
  EXPECT(std::none_of(over.begin(), over.end(), [](const std::string& o) { return o.rfind("screen work", 0) == 0; }));
}

// BEFORE YOU PLAY by measure (the playtest, W3): an install with no movies, no music and an empty
// soundsH.zbd under a long settings folder (a long user name), ADD FROM MY DISC having answered "No disc in a
// drive ...". The status line is under the notes and all of it above the button, at a size still read; before,
// it was drawn at a fixed place over the notes' last lines. Two cases: those two notes; a third with them
// (two operations' missions gone). Drawn by mw3's own find screen (b6); Pirate's Moon's own notes, the reported
// case, by mw3pm's (sdl_pm_find_screen_notes_fit_above_the_buttons, the pm branch).
void notes_fit_case(const char* bin, const char* name, const std::vector<std::string>& without, const char* screen, int want,
                    const char* says);
TEST(sdl_program_launcher_notes_fit_above_the_buttons) {
  if (!std::filesystem::exists(std::string(MW3_GAME_DIR) + "/zbd/reader.zbd")) return;
  notes_fit_case(MW3_BIN, "two notes", {}, "disc", 2, "no movies (they stayed on the CD) and no music");
  notes_fit_case(MW3_BIN, "three notes", {"c3", "c4"}, "disc", 3, "The missions of operations 3 and 4 are missing or empty");
}

// A plain mw3 start (docs/games-layout.md): straight into the game when an
// install is found, no launcher; with none, the find screen alone, and once
// POINT TO YOUR GAME's pick is installed, on into the game (MW3_START_ONLY
// stops each where it would go on; MW3_LAUNCHER_PICK stands for the dialog);
// --launcher shows the launcher's main screen.
TEST(sdl_program_plain_start_goes_straight_in_or_to_setup) {
  const std::string dir = std::string(MW3_TEST_TMP) + "/plain_start";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  for (const char* d : {"/wd", "/wd2", "/wd3", "/wd4", "/wd5", "/disc"}) std::filesystem::create_directories(dir + d, ec);
  auto run = [&](const std::vector<std::string>& args, const std::string& log, bool launcher = false) {
    const pid_t pid = launcher ? spawn_launcher(args, log) : spawn_mw3(args, log);
    int status = 0;
    const bool ok = waited(pid, &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0;
    std::ifstream f(log);
    return ok ? std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()) : std::string("(failed)");
  };
  setenv("MW3_START_ONLY", "1", 1);
  setenv("MW3_LAUNCHER_FRAMES", "20", 1);
  // An install found: straight in.
  const std::string a = run({"--write-dir", dir + "/wd", "--window", "640x480", "--nosound"}, dir + "/a.log");
  EXPECT(a.find("mw3: start only: install ") != std::string::npos && a.find("(none yet)") == std::string::npos &&
         a.find("launcher:") == std::string::npos);
  // A first start's copy taken at once is a fresh setup, noted for the start check's count (the kit's docs/counts.md).
  const std::string note = std::string("/") + rekit::kFirstSetupName;
  EXPECT(std::filesystem::exists(dir + "/wd" + note));
  // The launcher's main screen is mw3launcher's (quit after 20 frames), and
  // mw3 knows no --launcher any more.
  const std::string b = run({"--write-dir", dir + "/wd2", "--window", "640x480", "--nosound"}, dir + "/b.log", true);
  EXPECT(run({"--launcher", "--write-dir", dir + "/wd2"}, dir + "/b2.log") == "(failed)");
  EXPECT(b.find("launcher: Found MechWarrior 3") != std::string::npos && b.find("start only") == std::string::npos);
  // None: the find screen alone (QUIT after 20 frames: no game). No catalog asked (the original files' check below).
  setenv("MW3_FIND_INSTALL", "1", 1);
  setenv("MW3_ORIGINAL_CATALOG", "", 1);
  const std::string c = run({"--write-dir", dir + "/wd3", "--window", "640x480", "--nosound"}, dir + "/c.log");
  unsetenv("MW3_ORIGINAL_CATALOG");
  EXPECT(c.find("no install found: the find screen") != std::string::npos && c.find("start only") == std::string::npos);
  EXPECT(c.find("original: not asked (MW3_ORIGINAL_CATALOG)") != std::string::npos);
  EXPECT(!std::filesystem::exists(dir + "/wd3" + note));  // quit with no files: nothing set up
  // None, and a disc's files picked: looked at, installed, on into the game.
  const std::string patch = std::string(MW3_GAME_DIR) + "/../patch-1.2/MechWarrior-3_Patch_Win_EN_Patch-12-US";
  if (std::filesystem::exists(patch + "/data1.cab")) {
    std::filesystem::copy_file(patch + "/data1.hdr", dir + "/disc/DATA1.HDR", ec);
    std::filesystem::copy_file(patch + "/data1.cab", dir + "/disc/DATA1.CAB", ec);
    setenv("MW3_LAUNCHER_FRAMES", "1800", 1);  // about 30 s: a launcher that never goes on quits and fails, not hangs
    setenv("MW3_LAUNCHER_PICK", (dir + "/disc").c_str(), 1);
    const std::string d = run({"--write-dir", dir + "/wd4", "--window", "640x480", "--nosound"}, dir + "/d.log");
    unsetenv("MW3_LAUNCHER_PICK");
    std::printf("plain start, picked: %s\n", d.substr(d.find("is installed in") == std::string::npos ? 0 : d.find("is installed in"), 120).c_str());
    EXPECT(d.find("no install found: the find screen") != std::string::npos && d.find("is installed in") != std::string::npos &&
           d.find("mw3: start only: install " + dir + "/wd4/install") != std::string::npos &&
           std::filesystem::exists(dir + "/wd4/install/mw3-install.txt"));
    EXPECT(std::filesystem::exists(dir + "/wd4" + note));  // the find screen's pick: a fresh setup
    // The next start, mw3.cfg naming the pick now: nothing noted.
    std::filesystem::remove(dir + "/wd4" + note, ec);
    const std::string d2 = run({"--write-dir", dir + "/wd4", "--window", "640x480", "--nosound"}, dir + "/d2.log");
    EXPECT(d2.find("mw3: start only: install " + dir + "/wd4/install") != std::string::npos && !std::filesystem::exists(dir + "/wd4" + note));
    // mw3.cfg's copy gone: the find screen again and the pick installed, but mw3.cfg named one before: nothing noted.
    std::ofstream(dir + "/wd5/mw3.cfg") << "install=" << dir << "/gone\n";
    setenv("MW3_LAUNCHER_PICK", (dir + "/disc").c_str(), 1);
    const std::string e = run({"--write-dir", dir + "/wd5", "--window", "640x480", "--nosound"}, dir + "/e.log");
    unsetenv("MW3_LAUNCHER_PICK");
    EXPECT(e.find("The find screen.") != std::string::npos && e.find("mw3: start only: install " + dir + "/wd5/install") != std::string::npos &&
           !std::filesystem::exists(dir + "/wd5" + note));
    std::ifstream cfg(dir + "/wd4/mw3.cfg");
    const std::string text((std::istreambuf_iterator<char>(cfg)), std::istreambuf_iterator<char>());
    EXPECT(text.find("install=" + dir + "/wd4/install") != std::string::npos);
  }
  unsetenv("MW3_FIND_INSTALL");
  unsetenv("MW3_LAUNCHER_FRAMES");
  unsetenv("MW3_START_ONLY");
}

#if MW3_HAVE_LIBARCHIVE
// A made-up disc's data track (MODE1/2352 sectors): the 1.2 patch's cabinet and a movie. `file`: its image, written on the way.
std::string made_up_disc(const std::string& patch, const std::string& file) {
  const auto text = [](const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  struct archive* a = archive_write_new();
  archive_write_set_format_iso9660(a);
  EXPECT(archive_write_open_filename(a, file.c_str()) == ARCHIVE_OK);
  for (const auto& [name, bytes] : std::vector<std::pair<std::string, std::string>>{
           {"DATA1.CAB", text(patch + "/data1.cab")}, {"DATA1.HDR", text(patch + "/data1.hdr")}, {"VIDEO/INTRO.AVI", std::string(6000, 'i')}}) {
    struct archive_entry* e = archive_entry_new();
    archive_entry_set_pathname(e, name.c_str());
    archive_entry_set_size(e, static_cast<la_int64_t>(bytes.size()));
    archive_entry_set_filetype(e, AE_IFREG);
    archive_entry_set_perm(e, 0644);
    archive_write_header(a, e);
    archive_write_data(a, bytes.data(), bytes.size());
    archive_entry_free(e);
  }
  archive_write_close(a);
  archive_write_free(a);
  const std::string iso = text(file);
  std::string raw;
  for (size_t at = 0; at < iso.size(); at += 2048) {
    std::string s(2352, '\0');
    for (size_t i = 1; i < 11; ++i) s[i] = static_cast<char>(0xff);
    s[15] = 1;
    s.replace(16, 2048, iso.substr(at, 2048) + std::string(2048 - std::min<size_t>(2048, iso.size() - at), '\0'));
    raw += s;
  }
  return raw;
}

// BT-244: a first setup that leaves music tracks out says which on BEFORE YOU PLAY, once, then goes on into the game;
// nothing left out, nothing said of it. The disc: a made-up image of the 1.2 patch's cabinet (so the notes always have
// what it lacks) with a cue's tracks beside it.
TEST(sdl_program_plain_start_says_which_tracks_the_setup_left_out) {
  namespace fs = std::filesystem;
  const std::string patch = std::string(MW3_GAME_DIR) + "/../patch-1.2/MechWarrior-3_Patch_Win_EN_Patch-12-US";
  if (!fs::exists(patch + "/data1.cab")) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/plain_music";
  std::error_code ec;
  fs::remove_all(dir, ec);
  OWN_HOME(own, dir + "/home");
  const auto text = [](const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  const auto put = [](const std::string& path, const std::string& bytes) {
    fs::create_directories(fs::path(path).parent_path());
    std::ofstream(path, std::ios::binary) << bytes;
  };
  put(dir + "/disc/x", "");
  const std::string raw = made_up_disc(patch, dir + "/disc/data.iso");
  put(dir + "/disc/d.bin", raw), put(dir + "/disc/t2.flac", "fLaC" + std::string(4000, 'x'));
  put(dir + "/disc/t3.ape", "MAC " + std::string(4000, 'x'));
  const std::string two = "FILE \"d.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\nFILE \"t2.flac\" WAVE\n  TRACK 02 AUDIO\n    INDEX 01 00:00:00\n";
  put(dir + "/disc/whole.cue", two), put(dir + "/disc/left.cue", two + "FILE \"t3.ape\" WAVE\n  TRACK 03 AUDIO\n    INDEX 01 00:00:00\n");
  const std::vector<std::pair<const char*, std::string>> env = {{"MW3_START_ONLY", "1"}, {"MW3_FIND_INSTALL", "1"}, {"MW3_ORIGINAL_CATALOG", ""},
                                                                {"MW3_LAUNCHER_FRAMES", "1800"}, {"MW3_NO_IMPORT", "1"},
                                                                {"MW3_CATALOG_URL", "file://" + dir + "/none.json"}};
  for (const auto& [k, v] : env) setenv(k, v.c_str(), 1);
  const auto run = [&](const std::string& wd, const char* cue) {
    if (cue) setenv("MW3_LAUNCHER_PICK", (dir + "/disc/" + cue).c_str(), 1);
    const std::string log = dir + "/run.log";
    int status = 0;
    const bool ok = waited(spawn_mw3({"--write-dir", wd, "--window", "640x480", "--nosound"}, log), &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0;
    unsetenv("MW3_LAUNCHER_PICK");
    return ok ? text(log) : "(failed)";
  };
  const std::string said = "note: Music track 3 is an APE file, which this game can't play. It was left out.\n", in = "mw3: start only: install ";
  for (const bool left : {true, false}) {
    const std::string wd = dir + (left ? "/wd" : "/wd2"), log = run(wd, left ? "left.cue" : "whole.cue");
    const size_t at = log.find(said), notes = log.find("launcher: screen notes: OK");
    std::printf("  %s: said %d, BEFORE YOU PLAY %d, in the game %d\n", left ? "a track left out" : "all taken", at != std::string::npos,
                notes != std::string::npos, log.find(in + wd + "/install") != std::string::npos);
    EXPECT((at != std::string::npos) == left && notes != std::string::npos && log.find(in + wd + "/install") != std::string::npos);
    EXPECT(!left || (at < notes && log.find(said, at + 1) == std::string::npos && notes < log.find(in)));
    EXPECT(fs::is_regular_file(wd + "/music/track02.flac", ec) && !fs::exists(wd + "/music/track03.ape", ec));
    const std::string again = run(wd, nullptr);  // its next start: straight in
    EXPECT(again.find(in + wd + "/install") != std::string::npos && again.find("left out") == std::string::npos && again.find("screen notes") == std::string::npos);
    if (check::failures) std::printf("%s----\n%s", log.c_str(), again.c_str());
  }
  for (const auto& [k, v] : env) unsetenv(k);
  if (!check::failures) fs::remove_all(dir, ec);
}
#endif

// A player's own start without game files (ours, 2026-11-27; docs/launcher.md, The original game files): the search
// first; nothing found, the find screen asks about the original game files the launcher's signed catalog lists, and
// DOWNLOAD fetches them (size and SHA-256 checked), installs them as a pick, plays, and deletes the download. A local
// catalog stands in (MW3_ORIGINAL_CATALOG, file:///, signed by a test key); the 1.2 patch's disc files, zipped, for
// the original.
TEST(sdl_program_plain_start_downloads_the_original_files) {
  const std::string patch = std::string(MW3_GAME_DIR) + "/../patch-1.2/MechWarrior-3_Patch_Win_EN_Patch-12-US";
  if (!std::filesystem::exists(patch + "/data1.cab")) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/plain_download";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir + "/wd", ec);
  std::filesystem::create_directories(dir + "/served", ec);
  const std::string zip = dir + "/served/MW3-disc.zip";
  {
    struct archive* a = archive_write_new();
    archive_write_set_format_zip(a);
    EXPECT(archive_write_open_filename(a, zip.c_str()) == ARCHIVE_OK);
    for (const char* n : {"data1.hdr", "data1.cab"}) {
      std::ifstream in(patch + "/" + n, std::ios::binary);
      const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
      struct archive_entry* e = archive_entry_new();
      std::string upper = n;
      for (char& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
      archive_entry_set_pathname(e, upper.c_str());
      archive_entry_set_size(e, static_cast<la_int64_t>(bytes.size()));
      archive_entry_set_filetype(e, AE_IFREG);
      archive_entry_set_perm(e, 0644);
      archive_write_header(a, e);
      archive_write_data(a, bytes.data(), bytes.size());
      archive_entry_free(e);
    }
    archive_write_close(a);
    archive_write_free(a);
  }
  const std::string sum = rekit::sha256_path_hex(zip);
  const std::string text = "{\"revision\": 1, \"games\": [{\"key\": \"mw3\", \"original\": [{\"url\": \"file://" + zip +
                           "\", \"sha256\": \"" + sum + "\", \"size\": " + std::to_string(std::filesystem::file_size(zip)) +
                           ", \"name\": \"MW3-disc.zip\", \"note\": \"a check\"}]}]}";
  const std::string cat = dir + "/catalog.json";
  std::ofstream(cat, std::ios::binary) << text;
  std::ofstream(cat + ".sig", std::ios::binary) << test_keys::sign(text, 1);
  setenv("MW3_START_ONLY", "1", 1);
  setenv("MW3_FIND_INSTALL", "1", 1);
  setenv("MW3_LAUNCHER_FRAMES", "1800", 1);  // about 30 s: a launcher that never goes on quits and fails, not hangs
  setenv("MW3_ORIGINAL_CATALOG", ("file://" + cat).c_str(), 1);
  setenv("MW3_ORIGINAL_KEY", test_keys::public_key(1).c_str(), 1);
  setenv("MW3_LAUNCHER_DOWNLOAD", "1", 1);
  const std::string log = dir + "/run.log";
  const pid_t pid = spawn_mw3({"--write-dir", dir + "/wd", "--window", "640x480", "--nosound"}, log);
  for (const char* v : {"MW3_START_ONLY", "MW3_FIND_INSTALL", "MW3_LAUNCHER_FRAMES", "MW3_ORIGINAL_CATALOG", "MW3_ORIGINAL_KEY", "MW3_LAUNCHER_DOWNLOAD"})
    unsetenv(v);
  int status = 0;
  EXPECT(waited(pid, &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
  std::ifstream f(log);
  const std::string t((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  const auto has = [&t](const std::string& w) { return t.find(w) != std::string::npos; };
  EXPECT(has("no install found: the find screen") && has("original: 1 sources offered") && has("original: no copy found on this computer"));
  EXPECT(has("original: downloaded MW3-disc.zip") && has("original: MW3-disc.zip deleted"));
  EXPECT(has("mw3: start only: install " + dir + "/wd/install") && std::filesystem::exists(dir + "/wd/install/mw3-install.txt"));
  EXPECT(!std::filesystem::exists(std::filesystem::temp_directory_path() / "rekit-original-mech3"));  // the kit's folder gone
  if (!has("mw3: start only: install ")) std::printf("%s\n", t.substr(t.size() > 3000 ? t.size() - 3000 : 0).c_str());
}

#if !defined(_WIN32) && MW3_HAVE_LIBARCHIVE
// A plain start with no copy (BT-245): the find screen's own search looks where the served --search does, a disc in a
// drive first, then a download in Downloads (a made-up home), on the work thread; Pirate's Moon's file under the download's name is passed over.
TEST(sdl_program_plain_start_finds_a_download) {
  namespace fs = std::filesystem;
  const std::string mine = std::string(MW3_GAME_DIR) + "/../patch-1.2/MechWarrior-3_Patch_Win_EN_Patch-12-US/data1.hdr", other = std::string(MW3_GAME_DIR) + "/../pm-disc/iso/DATA1.HDR";
  if (!fs::exists(mine) || !fs::exists(other)) return (void)std::printf("  no disc headers in game/: skipped\n");
  const std::string dir = std::string(MW3_TEST_TMP) + "/plain_find_download", name = "MechWarrior 3.zip", zip = dir + "/home/Downloads/" + name;
  std::error_code ec;
  fs::remove_all(dir, ec);
  OWN_HOME(own, dir + "/own");
  fs::create_directories(dir + "/home/Downloads", ec), fs::create_directories(dir + "/drives", ec);
  const auto zipped = [&](const std::string& hdr) {
    std::ifstream in(hdr, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    struct archive* a = archive_write_new();
    archive_write_set_format_zip(a);
    EXPECT(archive_write_open_filename(a, zip.c_str()) == ARCHIVE_OK);
    struct archive_entry* e = archive_entry_new();
    archive_entry_set_pathname(e, "DATA1.HDR"), archive_entry_set_filetype(e, AE_IFREG), archive_entry_set_perm(e, 0644);
    archive_entry_set_size(e, static_cast<la_int64_t>(bytes.size()));
    archive_write_header(a, e), archive_write_data(a, bytes.data(), bytes.size());
    archive_entry_free(e), archive_write_close(a), archive_write_free(a);
  };
  const char* had = std::getenv("SDL_VIDEO_DRIVER");
  const std::string video = had ? had : "", search_home = std::getenv("REKIT_SEARCH_HOME") ? std::getenv("REKIT_SEARCH_HOME") : "";
  const std::vector<std::pair<const char*, std::string>> env = {{"SDL_VIDEO_DRIVER", "dummy"}, {"REKIT_SEARCH_HOME", dir + "/home"},
      {"MW3_DISC_DRIVES", dir + "/drives"}, {"MW3_FIND_INSTALL", "1"}, {"MW3_START_ONLY", "1"}, {"MW3_ORIGINAL_CATALOG", ""},
      {"MW3_LAUNCHER_FRAMES", "60"}, {"MW3_LAUNCHER_PICKER", "cancel"}, {"MW3_CATALOG_URL", "file://" + dir + "/none.json"}};
  for (const auto& [k, v] : env) setenv(k, v.c_str(), 1);
  int runs = 0;
  const auto start = [&] {
    const std::string n = std::to_string(++runs), log = dir + "/run" + n + ".log";
    int status = 0;
    EXPECT(waited(spawn_bin(MW3_BIN, {"--write-dir", dir + "/wd" + n, "--window", "640x480", "--nosound"}, log), &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  const auto has = [](const std::string& log, const std::string& w) { return log.find(w) != std::string::npos; };
  const std::string plate = "launcher: found plate: ", picker = "the file picker asked for";
  zipped(other);
  const std::string wrong = start();
  zipped(mine);
  const std::string found = start();
  fs::create_directories(dir + "/drives/THE DISC", ec);
  fs::copy_file(mine, dir + "/drives/THE DISC/DATA1.HDR", ec);
  const std::string disc = start();
  for (const auto& [k, v] : env) unsetenv(k);
  if (had) setenv("SDL_VIDEO_DRIVER", video.c_str(), 1);
  if (!search_home.empty()) setenv("REKIT_SEARCH_HOME", search_home.c_str(), 1);
  std::printf("  another game's: offered %d; its own: offered %d; with a disc in a drive: the disc %d\n", has(wrong, plate),
              has(found, plate + name + " ("), has(disc, plate + "THE DISC ("));
  EXPECT(has(wrong, "install found: the find screen") && !has(wrong, plate) && has(wrong, picker));
  EXPECT(has(wrong, "launcher: work: LOOKING AT YOUR GAME"));  // the window goes on while it looks
  EXPECT(has(found, plate + name + " (") && !has(found, picker));
  EXPECT(has(disc, plate + "THE DISC (") && !has(disc, picker));
  if (check::failures) std::printf("%s----\n%s----\n%s", wrong.c_str(), found.c_str(), disc.c_str());
  else fs::remove_all(dir, ec);
}
#endif

// Launcher split b6 piece 2 (decided 2026-11-26): a start with no copy named takes the copy the launcher's panel shows
// (the status's where, mw3_status_find), not mw3.cfg's first. The launcher's games place (games_mw3=, its INSTALL's
// folder) holds a copy and mw3.cfg names another: --status and a plain start both take the place's, and mw3.cfg keeps
// its own (a copy of the game's own folders is never saved over it, issue #10).
TEST(sdl_program_plain_start_takes_the_copy_the_status_shows) {
  namespace fs = std::filesystem;
  const fs::path mw10 = fs::path(MW3_GAME_DIR).parent_path() / "mw3-1.0";
  std::error_code ec;
  if (!fs::is_directory(mw10 / "zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/plain_start_status", wd = dir + "/wd", place = dir + "/games/MechWarrior 3";
  fs::remove_all(dir, ec);
  fs::create_directories(wd, ec), fs::create_directories(place, ec);
  fs::create_directory_symlink(MW3_GAME_DIR, place + "/install", ec);
  const std::string cfg = "install=" + mw10.string() + "\ngames_mw3=" + place + "\n";
  std::ofstream(wd + "/mw3.cfg") << cfg;
  auto run = [&](const std::vector<std::string>& args, const std::string& log) {
    int status = 0;
    const bool ok = waited(spawn_mw3(args, log), &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0;
    std::ifstream f(log);
    return ok ? std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()) : std::string("(failed)");
  };
  setenv("MW3_FIND_INSTALL", "1", 1);  // no development copy: the two copies only
  setenv("MW3_START_ONLY", "1", 1);
  const std::string where = place + "/install";
  const std::string st = run({"--status", "--write-dir", wd}, dir + "/status.json");
  const std::string start = run({"--write-dir", wd, "--window", "640x480", "--nosound"}, dir + "/start.log");
  unsetenv("MW3_START_ONLY");
  unsetenv("MW3_FIND_INSTALL");
  std::ifstream cf(wd + "/mw3.cfg");
  const std::string after((std::istreambuf_iterator<char>(cf)), std::istreambuf_iterator<char>());
  std::printf("plain start and status: status %d, start %d, mw3.cfg kept %d\n", st.find("\"where\": \"" + where + "\"") != std::string::npos,
              start.find("mw3: start only: install " + where + "\n") != std::string::npos, after == cfg);
  EXPECT(st.find("\"where\": \"" + where + "\"") != std::string::npos && st.find("\"state\": \"ready\"") != std::string::npos);
  EXPECT(start.find("mw3: start only: install " + where + "\n") != std::string::npos && start.find("screen find") == std::string::npos);
  EXPECT(after == cfg);
  if (!check::failures) fs::remove_all(dir, ec);
}

// The launcher contract (re-kit's DESIGN.md): --status prints one JSON
// line and exits 0 without a window or a log; --setup shows the find screen
// alone whatever is found, exits 0 once a pick is installed (saved to
// mw3.cfg), 1 when the player quits it.
// A game's own folder (2026-11-22, the launcher's CHANGE FOLDER): <folder>/install its game files, its music in
// <folder>/music beside them, found by the game (no "No music yet" note); the same layout without the folder's
// mark is someone's folder, not looked in.
TEST(sdl_program_finds_music_in_its_own_folder) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/own_folder_music";
  std::error_code ec;
  fs::remove_all(dir, ec);
  for (const char* g : {"/ours", "/theirs"}) {
    fs::create_directories(dir + g + "/music", ec);
    fs::create_directory_symlink(MW3_GAME_DIR, dir + g + "/install", ec);
    std::ofstream(dir + g + "/music/track02.wav") << "x";
  }
  std::ofstream(dir + "/ours/rebuild-game-folder.txt") << "# x\ngame=mw3\n";
  fs::create_directories(dir + "/wd", ec);
  setenv("MW3_FIND_INSTALL", "1", 1);
  auto run = [&](const std::string& g) {
    int status = 0;
    const std::string log = dir + g + ".log";
    EXPECT(waited(spawn_mw3({"--install", dir + g + "/install", "--write-dir", dir + "/wd", "--hidden", "--nosound", "--frames", "10"}, log), &status) &&
           WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  const std::string ours = run("/ours"), theirs = run("/theirs");
  unsetenv("MW3_FIND_INSTALL");
  std::printf("music in its own folder: found %d; without the mark, not looked in %d\n", ours.find("note: No music:") == std::string::npos,
              theirs.find("note: No music:") != std::string::npos);
  EXPECT(ours.find("note: No music:") == std::string::npos && theirs.find("note: No music:") != std::string::npos);
  fs::remove_all(dir, ec);
}

// Track 02 as a .wav: frames 0 to `loud` silent, one loud, the rest silent (a sparse file). 28350 and 14390: the disc's
// tracks 2 and 3 in one, as setup wrote them; a loud frame elsewhere: a player's own long track.
void long_track(const std::filesystem::path& p, int64_t frames, int64_t loud) {
  namespace fs = std::filesystem;
  std::error_code ec;
  fs::create_directories(p.parent_path(), ec);
  const auto n = static_cast<uint32_t>(frames * 2352);
  std::string h = "RIFF----WAVEfmt " + std::string("\x10\0\0\0\x01\0\x02\0\x44\xac\0\0\x10\xb1\x02\0\x04\0\x10\0data----", 28);
  for (int i = 0; i < 4; ++i) h[4 + static_cast<size_t>(i)] = static_cast<char>((n + 36) >> 8 * i), h[40 + static_cast<size_t>(i)] = static_cast<char>(n >> 8 * i);
  std::ofstream o(p, std::ios::binary);
  o << h, o.seekp(44 + loud * 2352), o << std::string(2352, '\x60'), o.seekp(44 + frames * 2352 - 1), o.put('\0');
}

// BT-240: tracks 2 and 3 in one, as setup wrote them from some zips, count as no music, and ADD FROM MY DISC puts the
// disc's in their place, in the user folder's music\ too. A player's own long track 2 is music.
TEST(sdl_setup_puts_right_two_disc_tracks_in_one) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::path(MW3_TEST_TMP) / "joined_music", l = dir / "MechWarrior 3", wd = dir / "wd";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(l, ec), fs::create_directories(dir / "disc", ec);
  fs::create_directory_symlink(MW3_GAME_DIR, l / "install", ec);
  std::ofstream(l / "rebuild-game-folder.txt") << "# x\ngame=mw3\n";
  const std::string bin(2352 * 160, '\x11');
  std::ofstream(dir / "disc" / "d.bin", std::ios::binary) << std::string(2352 * 30, '\0') << bin << bin;
  std::ofstream(dir / "disc" / "x.cue") << "FILE \"d.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n"
                                           "  TRACK 02 AUDIO\n    INDEX 01 00:00:30\n  TRACK 03 AUDIO\n    INDEX 01 00:02:40\n";
  const auto lacks = [&] {
    const std::vector<std::string> v = sdlfe::mw3_lacks((l / "install").string(), "1.2", wd.string());
    return std::count(v.begin(), v.end(), "music") == 1;
  };
  sdlfe::RecipePlaces at;
  at.write_dir = wd.string(), at.games_place = l.string(), at.cfg_install = (l / "install").string();
  for (const fs::path& music : {l / "music", wd / "music"}) {
    fs::remove_all(l / "music", ec), fs::remove_all(wd / "music", ec);
    long_track(music / "track02.wav", 28350, 9000);  // theirs
    EXPECT(!lacks());
    long_track(music / "track02.wav", 28350, 14390);
    EXPECT(lacks() && sdlfe::disc_music_dir(l.string(), wd.string()) == (l / "music").string());
    const rekit::sdl::Game g = sdlfe::mw3_recipe(at);
    const rekit::sdl::InstallResult r = g.add((dir / "disc" / "x.cue").string(), {}, [](const rekit::sdl::Progress&) { return true; });
    std::printf("  %s\n", r.summary.c_str());
    EXPECT(r.ok && r.summary == "2 music tracks were added." && !lacks());
    EXPECT(fs::file_size(l / "music" / "track02.wav", ec) == bin.size() + 44 && fs::exists(l / "music" / "track03.wav") && !fs::exists(wd / "music" / "track02.wav"));
    long_track(music / "track02.wav", 28350, 14390);  // with a track 3 beside it, or the disc's in the other folder
    EXPECT(!lacks());
  }
  fs::remove_all(dir, ec);
}

#if MW3_HAVE_LIBARCHIVE
// BT-240, the game's own find screen (a start with no launcher), as the served setup above: a new install from the disc
// removes the two tracks in one from the user folder's music\, looked in first; ADD FROM MY DISC is offered over them and
// puts the disc's in. A player's own long track 2 is music and stays.
TEST(sdl_program_find_screen_puts_right_two_disc_tracks_in_one) {
  namespace fs = std::filesystem;
  const std::string patch = std::string(MW3_GAME_DIR) + "/../patch-1.2/MechWarrior-3_Patch_Win_EN_Patch-12-US";
  if (!fs::exists(patch + "/data1.cab")) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/find_joined", cue = dir + "/disc/x.cue";
  std::error_code ec;
  fs::remove_all(dir, ec);
  OWN_HOME(own, dir + "/home");
  fs::create_directories(dir + "/disc", ec);
  std::ofstream(dir + "/disc/d.bin", std::ios::binary) << made_up_disc(patch, dir + "/disc/data.iso");
  for (const char* t : {"/disc/t2.flac", "/disc/t3.flac"}) std::ofstream(dir + t) << "fLaC" << std::string(4000, 'x');
  std::ofstream(cue) << "FILE \"d.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\nFILE \"t2.flac\" WAVE\n  TRACK 02 AUDIO\n    INDEX 01 00:00:00\n"
                        "FILE \"t3.flac\" WAVE\n  TRACK 03 AUDIO\n    INDEX 01 00:00:00\n";
  const std::vector<std::pair<const char*, std::string>> env = {{"MW3_START_ONLY", "1"}, {"MW3_FIND_INSTALL", "1"}, {"MW3_ORIGINAL_CATALOG", ""},
                                                                {"MW3_NO_IMPORT", "1"}, {"MW3_DISC_DRIVES", dir + "/home"},
                                                                {"MW3_CATALOG_URL", "file://" + dir + "/none.json"}};
  for (const auto& [k, v] : env) setenv(k, v.c_str(), 1);
  const auto run = [&](std::vector<std::string> args, const std::string& wd, const std::vector<std::pair<const char*, std::string>>& how) {
    for (const auto& [k, v] : how) setenv(k, v.c_str(), 1);
    for (const std::string& a : {std::string("--write-dir"), wd, std::string("--window"), std::string("640x480"), std::string("--nosound")}) args.push_back(a);
    const std::string log = dir + "/run.log";
    int status = 0;
    const bool ok = waited(spawn_mw3(args, log), &status) && WIFEXITED(status);
    for (const auto& [k, v] : how) unsetenv(k);
    std::ifstream f(log);
    return ok ? std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()) : "(failed)";
  };
  for (const bool theirs : {false, true}) {
    // A new install into another folder (CHANGE FOLDER), the file in the user folder.
    const std::string at = dir + (theirs ? "/theirs" : "/ours"), wd = at + "/wd", l = at + "/MechWarrior 3", old = wd + "/music/track02.wav";
    const auto tracks = [&] { return fs::exists(l + "/music/track02.flac", ec) && fs::exists(l + "/music/track03.flac", ec); };
    long_track(old, 28350, theirs ? 9000 : 14390);
    fs::create_directories(l, ec);
    std::string log = run({}, wd, {{"MW3_LAUNCHER_FRAMES", "1800"}, {"MW3_LAUNCHER_PICK", cue}, {"MW3_LAUNCHER_FILES_TO", l}});
    std::printf("  %s: installed %d, the disc's tracks %d, the long one left %d\n", theirs ? "a player's own" : "two in one",
                fs::exists(l + "/install/mw3-install.txt", ec), tracks(), fs::exists(old, ec));
    EXPECT(log.find("mw3: start only: install " + l + "/install") != std::string::npos && tracks() && fs::exists(old, ec) == theirs);
    // ADD FROM MY DISC: offered and taken over the two in one, in the user folder; not over the player's own.
    fs::remove_all(l + "/music", ec);
    long_track(old, 28350, theirs ? 9000 : 14390);
    log = run({"--choose-files"}, wd, {{"MW3_LAUNCHER_FRAMES", "5"}});
    const bool offered = log.find("lacks music") != std::string::npos || log.find("note: No music") != std::string::npos;
    log = run({"--choose-files"}, wd, {{"MW3_LAUNCHER_FRAMES", "300"}, {"MW3_LAUNCHER_ADD", cue}});
    std::printf("  no music said %d, then added: %d, the long one left %d\n", offered, tracks(), fs::exists(old, ec));
    EXPECT(offered != theirs && tracks() != theirs && fs::exists(old, ec) == theirs);
    if (check::failures) std::printf("%s", log.c_str());
  }
  for (const auto& [k, v] : env) unsetenv(k);
  if (!check::failures) fs::remove_all(dir, ec);
}
#endif

TEST(sdl_program_status_and_setup_answer_the_launcher) {
  const std::string dir = std::string(MW3_TEST_TMP) + "/status_setup";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  OWN_HOME(own, dir + "/home");
  for (const char* d : {"/wd", "/wd2", "/wd3", "/wd4", "/disc"}) std::filesystem::create_directories(dir + d, ec);
  auto run = [&](const std::vector<std::string>& args, const std::string& log, int* code) {
    int status = 0;
    *code = waited(spawn_mw3(args, log), &status) && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  int code = -1;
  rekit::Status st;
  const std::string a = run({"--status", "--write-dir", dir + "/wd"}, dir + "/a.log", &code);
  std::printf("  status: %s", a.c_str());
  EXPECT(code == 0 && rekit::parse_status(a, &st) && st.game == "mech3" && st.state == rekit::Status::kReady &&
         !st.where.empty() && st.data == "1.2");
  EXPECT(!std::filesystem::exists(dir + "/wd/mw3.log") && !std::filesystem::exists(dir + "/wd/mw3.cfg"));
  setenv("MW3_FIND_INSTALL", "1", 1);
  std::filesystem::create_directories(dir + "/drives/empty", ec);
  setenv("MW3_DISC_DRIVES", (dir + "/drives").c_str(), 1);  // no drive holds the disc
  const std::string b = run({"--status", "--write-dir", dir + "/wd2"}, dir + "/b.log", &code);
  EXPECT(code == 0 && rekit::parse_status(b, &st) && st.state == rekit::Status::kMissing && st.where.empty());
  // A disc in a drive (2026-11-27): this game's (by its DATA1.HDR's list) offered, not taken (ready, the search's note),
  // looked at no further; Pirate's Moon's disc there is not MechWarrior 3's.
  const std::string mw3_hdr = std::string(MW3_GAME_DIR) + "/../patch-1.2/MechWarrior-3_Patch_Win_EN_Patch-12-US/data1.hdr";
  const std::string pm_hdr = std::string(MW3_GAME_DIR) + "/../pm-disc/iso/DATA1.HDR";
  if (std::filesystem::exists(mw3_hdr) && std::filesystem::exists(pm_hdr)) {
    std::filesystem::create_directories(dir + "/drives/PM", ec);
    std::filesystem::copy_file(pm_hdr, dir + "/drives/PM/DATA1.HDR", ec);
    const std::string pm_only = run({"--status", "--write-dir", dir + "/wd2"}, dir + "/pm-disc.log", &code);
    EXPECT(code == 0 && rekit::parse_status(pm_only, &st) && st.state == rekit::Status::kMissing && st.where.empty());
    std::filesystem::create_directories(dir + "/drives/MW3", ec);
    std::filesystem::copy_file(mw3_hdr, dir + "/drives/MW3/DATA1.HDR", ec);
    const std::string disc = run({"--status", "--write-dir", dir + "/wd2"}, dir + "/disc.log", &code);
    std::printf("  a disc in a drive: %s", disc.c_str());
    EXPECT(code == 0 && rekit::parse_status(disc, &st) && st.state == rekit::Status::kReady && st.where == dir + "/drives/MW3" &&
           st.note == "found by the search, not set up yet" && st.data.empty());
    EXPECT(!std::filesystem::exists(dir + "/wd2/mw3.cfg"));  // nothing saved
  } else {
    std::printf("  a disc in a drive: no disc headers in game/: skipped\n");
  }
  unsetenv("MW3_DISC_DRIVES");
  // --setup, quit after 20 frames: cancelled, even with the game found.
  setenv("MW3_LAUNCHER_FRAMES", "20", 1);
  unsetenv("MW3_FIND_INSTALL");
  const std::string c = run({"--setup", "--write-dir", dir + "/wd3", "--window", "640x480", "--nosound", "--hidden"}, dir + "/c.log", &code);
  EXPECT(code == 1 && c.find("mw3: --setup: cancelled") != std::string::npos && c.find("its window is hidden") != std::string::npos);
  setenv("MW3_FIND_INSTALL", "1", 1);
  const std::string patch = std::string(MW3_GAME_DIR) + "/../patch-1.2/MechWarrior-3_Patch_Win_EN_Patch-12-US";
  if (std::filesystem::exists(patch + "/data1.cab")) {
    std::filesystem::copy_file(patch + "/data1.hdr", dir + "/disc/DATA1.HDR", ec);
    std::filesystem::copy_file(patch + "/data1.cab", dir + "/disc/DATA1.CAB", ec);
    setenv("MW3_LAUNCHER_FRAMES", "1800", 1);
    setenv("MW3_LAUNCHER_PICK", (dir + "/disc").c_str(), 1);
    const std::string d = run({"--setup", "--write-dir", dir + "/wd4", "--window", "640x480", "--nosound", "--hidden"}, dir + "/d.log", &code);
    unsetenv("MW3_LAUNCHER_PICK");
    std::printf("  setup from a disc: exit %d\n", code);
    EXPECT(code == 0 && d.find("mw3: --setup: " + dir + "/wd4/install") != std::string::npos && d.find("start only") == std::string::npos && d.find("its window is hidden") != std::string::npos);
    std::ifstream cfg(dir + "/wd4/mw3.cfg");
    const std::string text((std::istreambuf_iterator<char>(cfg)), std::istreambuf_iterator<char>());
    EXPECT(text.find("install=" + dir + "/wd4/install") != std::string::npos);
    const std::string e = run({"--status", "--write-dir", dir + "/wd4"}, dir + "/e.log", &code);
    EXPECT(code == 0 && rekit::parse_status(e, &st) && st.state == rekit::Status::kReady && st.where == dir + "/wd4/install");
  }
  unsetenv("MW3_FIND_INSTALL");
  unsetenv("MW3_LAUNCHER_FRAMES");
  // The asks a launcher serves through mw3 itself (2026-11-25; rekit/sdl/setup_serve.h): no window, JSON lines, the
  // last one done; nothing written but by an install (and its install=).
  EXPECT(rekit::parse_status(a, &st) && st.setup == rekit::kServedSetup);
  auto said = [](const std::string& log) {
    rekit::SetupMessage m, line;
    for (size_t at = 0; at < log.size();) {
      const size_t end = std::min(log.find('\n', at), log.size());
      if (rekit::parse_setup_message(log.substr(at, end - at), &line) && line.done) m = line;
      at = end + 1;
    }
    return m;
  };
  namespace fs = std::filesystem;
  const std::string wd = dir + "/wd5", into = (fs::path(wd) / "install").make_preferred().string(), game = MW3_GAME_DIR;
  auto ask = [&](std::vector<std::string> what, const char* name) {
    what.insert(what.begin(), "--setup");
    for (const char* x : {"--write-dir", wd.c_str()}) what.push_back(x);
    return said(run(what, dir + "/" + name + ".log", &code));
  };
  rekit::SetupMessage m = ask({"--describe"}, "describe");
  EXPECT(code == rekit::kSetupReady && m.ok && m.title == "MechWarrior 3" && m.into == into && m.pick_words.find("Mech3.exe") != std::string::npos);
  // No data folder from the system (XDG_DATA_HOME set but empty on Linux, no HOME; 2026-11-29): the platform's
  // default made and used, said; refused only when that cannot be made or written either, the folder named, never
  // served with an empty folder (the install would go to ".new" in the working folder) or played with nothing saved.
  {
    const char* had_home = std::getenv("HOME");
    const char* had_xdg = std::getenv("XDG_DATA_HOME");
    const std::string old_home = had_home ? had_home : "", old_xdg = had_xdg ? had_xdg : "", home = dir + "/no_folder_home";
#if defined(__APPLE__)
    const std::string base = home + "/Library/Application Support";
#else
    const std::string base = home + "/.local/share";
#endif
    const std::string fallback = (fs::path(base) / "BattleTech" / "MechWarrior 3").string();
    fs::remove_all(home, ec);
    fs::create_directories(home, ec);
    setenv("HOME", home.c_str(), 1);
    setenv("XDG_DATA_HOME", "", 1);
    setenv("MW3_USUAL_FOLDER", "", 1);
    m = said(run({"--setup", "--describe"}, dir + "/no_data_folder.log", &code));
    EXPECT(code == rekit::kSetupReady && m.ok && m.into == (fs::path(fallback) / "install").make_preferred().string());
    const std::string start = run({"--install", game, "--hidden", "--nosound", "--frames", "1"}, dir + "/fallback_start.log", &code);
    // The game itself needs a graphics device: SDL's dummy video driver has none, and it ends saying so (BT-242).
    const char* driver = std::getenv("SDL_VIDEO_DRIVER");
    const bool no_device = driver && std::string(driver) == "dummy" && code == 1 && start.find("SDL_CreateGPUDevice") != std::string::npos;
    if (no_device) std::printf("  no graphics device (video driver dummy): the start's exit code is not checked\n");
    EXPECT((code == 0 || no_device) && start.find("using " + fallback) != std::string::npos && fs::is_directory(fallback, ec));
    fs::remove_all(home, ec);
    fs::create_directories(home, ec);
    fs::permissions(home, fs::perms::owner_read | fs::perms::owner_exec, ec);  // nothing can be made there
    m = said(run({"--setup", "--describe"}, dir + "/no_data_folder_ro.log", &code));
    EXPECT(code == rekit::kSetupFailed && m.done && !m.ok && m.summary == "The data folder cannot be used.");
    const std::string no_folder = run({"--hidden", "--nosound", "--frames", "1"}, dir + "/no_data_folder_start.log", &code);
    EXPECT(code == 1 && no_folder.find(fallback + " cannot be made or written") != std::string::npos);
    fs::permissions(home, fs::perms::owner_all, ec);
    unsetenv("MW3_USUAL_FOLDER");
    if (had_xdg) setenv("XDG_DATA_HOME", old_xdg.c_str(), 1);
    else unsetenv("XDG_DATA_HOME");
    if (had_home) setenv("HOME", old_home.c_str(), 1);
    else unsetenv("HOME");
  }
  // A verb this game does not know (a newer launcher's): the kit's refusal, never the find screen (2026-11-28).
  m = ask({"--a-later-verb"}, "later_verb");
  EXPECT(code == rekit::kSetupFailed && m.done && !m.ok && m.summary == "not a setup this game answers");
  m = ask({"--search"}, "search");  // the start's places: the development copy here
  EXPECT(code == rekit::kSetupReady && m.ok && fs::equivalent(m.path, game, ec));
  // A player's installed copy (2026-11-28): read where it is, set up by the look itself (the kit's contract).
  m = ask({"--look", game + "/Mech3.exe"}, "look");
  EXPECT(code == rekit::kSetupReady && m.ok && m.in_place && m.words.find("An installed copy of MechWarrior 3") == 0 &&
         fs::equivalent(m.where, game, ec) && m.into.empty());
  m = ask({"--install", game}, "in_place");
  EXPECT(code == rekit::kSetupReady && m.ok && fs::equivalent(m.where, game, ec) && m.summary.find("played where it is") != std::string::npos &&
         !fs::exists(into, ec));
  fs::remove_all(wd, ec);
  // An older rebuild's copy (its mw3-install.txt): offered, then copied in.
  const std::string old = dir + "/old";
  fs::create_directories(old, ec);
  for (const auto& e : fs::directory_iterator(game, ec)) fs::create_symlink(e.path(), old + "/" + e.path().filename().string(), ec);
  std::ofstream(old + "/mw3-install.txt") << "x";
  m = ask({"--look", old}, "look_old");
  EXPECT(code == rekit::kSetupReady && m.ok && !m.in_place && m.into == into && !fs::exists(wd, ec));
  m = ask({"--look", dir + "/wd"}, "nothing");
  EXPECT(code == rekit::kSetupFailed && !m.ok && m.summary.find("No copy of MechWarrior 3 was found in wd.") == 0);
  if (fs::exists(game + "/../pm/zbd/reader.zbd")) {
    m = ask({"--install", game + "/../pm"}, "pm");
    EXPECT(code == rekit::kSetupFailed && !m.ok && m.summary.find("This is MechWarrior 3: Pirate's Moon, a game of its own") == 0 && !fs::exists(wd, ec));
  }
  m = ask({"--install", old}, "install");
  std::printf("  served install: exit %d, %s\n", code, m.summary.c_str());
  EXPECT(code == rekit::kSetupReady && m.ok && m.where == into && fs::is_regular_file(into + "/zbd/reader.zbd"));
  std::ifstream saved(wd + "/mw3.cfg");
  EXPECT(std::string((std::istreambuf_iterator<char>(saved)), std::istreambuf_iterator<char>()).find("install=" + into + "\n") != std::string::npos);
  m = ask({"--look", into}, "own");
  EXPECT(code == rekit::kSetupReady && m.ok && m.in_place && m.where == into);
  setenv("MW3_FIND_INSTALL", "1", 1);
  const std::string f = run({"--status", "--write-dir", wd}, dir + "/f.log", &code);
  unsetenv("MW3_FIND_INSTALL");
  EXPECT(code == 0 && rekit::parse_status(f, &st) && st.state == rekit::Status::kReady && st.where == into);
  std::filesystem::remove_all(dir, ec);
}

// The status looks where the launcher looked (2026-11-26, docs/launcher-split.md b2): the start check's notes first
// (notes_once), what the copy lacks as its --copies row says it, a copy offered rather than taken noted, the card
// INSTALL's folder and this program's own marked game folder ahead of mw3.cfg's; and a --status with --setup beside
// it answers the status alone (a launcher's child never reaches a screen or a served ask).
TEST(sdl_program_status_finds_as_the_launcher) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/status_finds", game = MW3_GAME_DIR;
  std::error_code ec;
  fs::remove_all(dir, ec);
  auto run = [&](const std::string& bin, const std::vector<std::string>& args, const std::string& name, int* code) {
    int status = 0;
    const std::string log = dir + "/" + name + ".log";
    *code = waited(spawn_bin(bin.c_str(), args, log), &status) && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  // A copy without its zbd\soundsH.zbd: the start check's one warning.
  const std::string x = dir + "/x";
  fs::create_directories(x + "/zbd", ec);
  for (const auto& e : fs::directory_iterator(game, ec)) {
    const std::string n = e.path().filename().string();
    if (n != "zbd" && n != "video") fs::create_symlink(e.path(), x + "/" + n, ec);
  }
  for (const auto& e : fs::directory_iterator(game + "/zbd", ec)) {
    std::string n = e.path().filename().string(), low = n;
    for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (low != "soundsh.zbd") fs::create_symlink(e.path(), x + "/zbd/" + n, ec);
  }
  fs::create_directories(dir + "/wd", ec);
  std::ofstream(dir + "/wd/mw3.cfg") << "install=" << x << "\n";
  setenv("MW3_FIND_INSTALL", "1", 1);
  int code = -1;
  rekit::Status st;
  const std::string a = run(MW3_BIN, {"--status", "--write-dir", dir + "/wd"}, "a", &code);
  std::printf("  status: %s", a.c_str());
  EXPECT(code == 0 && rekit::parse_status(a, &st) && st.where == x && st.note.empty() && st.notes_once == 1 && st.notes.size() == 2);
  if (st.notes.size() == 2) EXPECT(st.notes[0].find("Its zbd\\soundsH.zbd is missing") == 0 && st.notes[1].find("Your install has no movies") == 0);
  EXPECT(st.lacks == std::vector<std::string>({"music", "movies"}) && st.missing.empty());
  {  // the same words as its --copies row, from the same code
    rekit::SetupMessage m, row;
    const std::string c = run(MW3_BIN, {"--setup", "--copies", "--write-dir", dir + "/wd"}, "copies", &code);
    for (size_t at = 0; at < c.size();) {
      const size_t end = std::min(c.find('\n', at), c.size());
      if (rekit::parse_setup_message(c.substr(at, end - at), &m) && !m.done && m.copy == x) row = m;
      at = end + 1;
    }
    EXPECT(row.copy == x && row.copy_missing == st.lacks);
  }
  // The card INSTALL's folder set but empty: mw3.cfg's copy, a player's own, read where it is (2026-11-28); an older
  // rebuild's copy (its mw3-install.txt) offered, not taken (issue #10); with the folder's install/, that one.
  fs::create_directories(dir + "/g", ec);
  std::ofstream(dir + "/wd/mw3.cfg") << "install=" << x << "\ngames_mw3=" << dir << "/g\n";
  EXPECT(rekit::parse_status(run(MW3_BIN, {"--status", "--write-dir", dir + "/wd"}, "b", &code), &st) && st.where == x && st.note.empty());
  std::ofstream(x + "/mw3-install.txt") << "x";
  EXPECT(rekit::parse_status(run(MW3_BIN, {"--status", "--write-dir", dir + "/wd"}, "b2", &code), &st) && st.where == x &&
         st.note == "found by the search, not set up yet");
  fs::remove(x + "/mw3-install.txt", ec);
  fs::create_directory_symlink(game, dir + "/g/install", ec);
  EXPECT(rekit::parse_status(run(MW3_BIN, {"--status", "--write-dir", dir + "/wd"}, "c", &code), &st) &&
         st.where == dir + "/g/install" && st.note.empty() && st.notes_once == 0);
  // This program in a marked game folder: its install/ first, ahead of mw3.cfg's; another game's mark, not.
  const std::string own = dir + "/games/MechWarrior 3", bin = own + "/mw3-status-own";
  fs::create_directories(own, ec);
  fs::copy_file(MW3_BIN, bin, ec);
  fs::permissions(bin, fs::perms::owner_all, ec);
  fs::create_directory_symlink(game, own + "/install", ec);
  std::ofstream(dir + "/wd/mw3.cfg") << "install=" << x << "\n";
  std::ofstream(own + "/" + sdlfe::kGameFolderMark) << "game=mw3\n";
  EXPECT(rekit::parse_status(run(bin, {"--status", "--write-dir", dir + "/wd"}, "d", &code), &st) && fs::equivalent(st.where, own + "/install", ec) &&
         st.note.empty());
  std::ofstream(own + "/" + sdlfe::kGameFolderMark) << "game=pm\n";
  EXPECT(rekit::parse_status(run(bin, {"--status", "--write-dir", dir + "/wd"}, "e", &code), &st) && st.where == x);
  fs::remove(own + "/" + sdlfe::kGameFolderMark, ec);
  EXPECT(rekit::parse_status(run(bin, {"--status", "--write-dir", dir + "/wd"}, "f", &code), &st) && st.where == x);
  // --status beside --setup, either order: the status line alone, nothing opened or written.
  for (const auto& args : {std::vector<std::string>{"--status", "--setup", "--write-dir", dir + "/wd2"},
                           std::vector<std::string>{"--setup", "--search", "--status", "--write-dir", dir + "/wd2"}}) {
    const std::string s = run(MW3_BIN, args, "g", &code);
    EXPECT(code == 0 && rekit::parse_status(s, &st) && st.game == "mech3" && s.find("\"done\"") == std::string::npos &&
           !fs::exists(dir + "/wd2", ec));
  }
  unsetenv("MW3_FIND_INSTALL");
  if (!check::failures) fs::remove_all(dir, ec);
}

// A launcher's extras served by mw3 (2026-11-25, docs/launcher-split.md a3): the status's notes, user and play; GAME
// FILES' copies; ADD FROM MY DISC from a cue sheet (the music); the movies converted as a first-run step through the
// importer's stand-in (MW3_IMPORTER); an unknown step refused.
TEST(sdl_program_serves_the_launchers_extras) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/served_extras";
  std::error_code ec;
  fs::remove_all(dir, ec);
  auto run = [&](const std::vector<std::string>& args, const std::string& name, int* code) {
    int status = 0;
    const std::string log = dir + "/" + name + ".log";
    *code = waited(spawn_mw3(args, log), &status) && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  struct Said {
    rekit::SetupMessage done;
    std::vector<rekit::SetupMessage> rows, steps;
  };
  auto said = [](const std::string& log) {
    Said s;
    rekit::SetupMessage m;
    for (size_t at = 0; at < log.size();) {
      const size_t end = std::min(log.find('\n', at), log.size());
      if (rekit::parse_setup_message(log.substr(at, end - at), &m)) {
        if (m.done) s.done = m;
        else (m.copy.empty() ? s.steps : s.rows).push_back(m);
      }
      at = end + 1;
    }
    return s;
  };
  // A cd folder as the converter test has it: the game's zbd, two AVIs.
  fs::create_directories(dir + "/cd/video", ec);
  fs::create_directory_symlink(std::string(MW3_GAME_DIR) + "/zbd", dir + "/cd/zbd", ec);
  for (const char* m : {"/cd/video/C1.AVI", "/cd/video/INTRO.AVI"}) std::ofstream(dir + m) << "x";
  fs::create_directories(dir + "/wd", ec);
  // The launcher's card INSTALL's folder holds the cd as its own install/, in use (b2: the launcher's order); mw3.cfg's
  // install= another copy.
  fs::create_directories(dir + "/games", ec);
  fs::create_directory_symlink(dir + "/cd", dir + "/games/install", ec);
  fs::create_directory_symlink(MW3_GAME_DIR, dir + "/other", ec);
  std::ofstream(dir + "/wd/mw3.cfg") << "install=" << dir << "/other\ngames_mw3=" << dir << "/games\n";
  const std::string cd = dir + "/games/install";
  setenv("MW3_FIND_INSTALL", "1", 1);
  int code = -1;
  rekit::Status st;
  const std::string importer = dir + "/mw3import";
  std::ofstream(importer) << "#!/bin/sh\nS=; W=\nwhile [ $# -gt 0 ]; do case \"$1\" in --install) S=$2; shift;; --write-dir) W=$2; shift;; esac; shift; done\n"
                             "mkdir -p \"$W/video\"; echo progress 0 2; K=0\nfor F in \"$S\"/video/*.AVI; do N=$(basename \"$F\" .AVI | tr A-Z a-z); "
                             ": > \"$W/video/$N.fmv\"; K=$((K+1)); echo progress $K 2 $N; done\n";
  fs::permissions(importer, fs::perms::owner_all, ec);
  // No importer beside the program: nothing pending (b4: the launcher's own count had it so).
  setenv("MW3_IMPORTER", "", 1);
  EXPECT(rekit::parse_status(run({"--status", "--write-dir", dir + "/wd"}, "status none", &code), &st) && code == 0 && st.pending.empty());
  setenv("MW3_IMPORTER", importer.c_str(), 1);
  EXPECT(rekit::parse_status(run({"--status", "--write-dir", dir + "/wd"}, "status", &code), &st) && code == 0);
  unsetenv("MW3_IMPORTER");
  std::printf("  notes %zu, user %d, play %d, pending %zu\n", st.notes.size(), st.user == dir + "/wd", st.play, st.pending.size());
  EXPECT(st.play == rekit::kPlayOptions && st.user == dir + "/wd" && !st.notes.empty() && st.notes[0].find("No music yet") == 0);
  EXPECT(st.pending == std::vector<std::string>({"movies"}));
  EXPECT(!fs::exists(dir + "/wd/mw3.log"));
  // The copies: the one in use first, what it lacks.
  Said c = said(run({"--setup", "--copies", "--write-dir", dir + "/wd"}, "copies", &code));
  EXPECT(code == rekit::kSetupReady && c.done.ok && !c.rows.empty());
  if (!c.rows.empty())
    EXPECT(c.rows[0].copy == cd && c.rows[0].copy_in_use && c.rows[0].copy_missing == std::vector<std::string>({"music", "the 1.2 patch"}) &&
           c.rows[0].copy_missing == st.lacks);
  EXPECT(c.rows.size() == 2 && c.rows.back().copy == dir + "/other" && !c.rows.back().copy_in_use && c.rows.back().copy_data == "1.2");
  // ADD FROM MY DISC: a cue sheet's audio track as the music; asked again, nothing is lacking.
  fs::create_directories(dir + "/disc", ec);
  {
    std::string audio(2352 * 160, '\0');
    for (size_t i = 0; i < audio.size(); ++i) audio[i] = static_cast<char>(i * 7);
    std::ofstream(dir + "/disc/t1.bin", std::ios::binary) << std::string(2352 * 30, '\0');
    std::ofstream(dir + "/disc/t2.bin", std::ios::binary) << audio;
    std::ofstream(dir + "/disc/disc.cue") << "FILE \"t1.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n"
                                             "FILE \"t2.bin\" BINARY\n  TRACK 02 AUDIO\n    INDEX 01 00:00:00\n";
  }
  Said a = said(run({"--setup", "--add", dir + "/disc/disc.cue", "--write-dir", dir + "/wd"}, "add", &code));
  std::printf("  add: exit %d, %s\n", code, a.done.summary.c_str());
  EXPECT(code == rekit::kSetupReady && a.done.ok && a.done.summary == "1 music track was added." && fs::is_regular_file(dir + "/wd/music/track02.wav"));
  a = said(run({"--setup", "--add", dir + "/disc/disc.cue", "--write-dir", dir + "/wd"}, "add2", &code));
  EXPECT(code == rekit::kSetupReady && a.done.ok && a.done.summary == "The game files in use lack nothing a disc has.");
  c = said(run({"--setup", "--copies", "--write-dir", dir + "/wd"}, "copies2", &code));
  EXPECT(!c.rows.empty() && c.rows[0].copy_missing == std::vector<std::string>({"the 1.2 patch"}));  // the music added counts
  // The movies, through the importer's stand-in, as the launcher's convert_movies does.
  setenv("MW3_IMPORTER", importer.c_str(), 1);
  const Said f = said(run({"--setup", "--first-run", "movies", "--write-dir", dir + "/wd"}, "movies", &code));
  unsetenv("MW3_IMPORTER");
  EXPECT(code == rekit::kSetupReady && f.done.ok && f.done.summary == "2 movies converted for this computer." && !f.steps.empty() &&
         f.steps.back().stage == "Converting the movies (2 of 2)");
  EXPECT(fs::exists(dir + "/wd/video/c1.fmv") && fs::exists(dir + "/wd/video/intro.fmv"));
  EXPECT(rekit::parse_status(run({"--status", "--write-dir", dir + "/wd"}, "status2", &code), &st) && st.pending.empty() && st.notes.empty());
  // A movie ADD FROM MY DISC put in the user folder's video\ (b4: as the launcher counted them): pending again, then
  // converted by the same step.
  std::ofstream(dir + "/wd/video/C2.AVI") << "x";
  setenv("MW3_IMPORTER", importer.c_str(), 1);
  EXPECT(rekit::parse_status(run({"--status", "--write-dir", dir + "/wd"}, "status3", &code), &st) && st.pending == std::vector<std::string>({"movies"}));
  const Said f2 = said(run({"--setup", "--first-run", "movies", "--write-dir", dir + "/wd"}, "movies2", &code));
  EXPECT(f2.done.ok && fs::exists(dir + "/wd/video/c2.fmv") &&
         rekit::parse_status(run({"--status", "--write-dir", dir + "/wd"}, "status4", &code), &st) && st.pending.empty());
  unsetenv("MW3_IMPORTER");
  const Said bad = said(run({"--setup", "--first-run", "maps", "--write-dir", dir + "/wd"}, "maps", &code));
  EXPECT(code == rekit::kSetupFailed && !bad.done.ok && bad.done.summary == "There is no first-run step maps.");
  // Nothing set up: nothing to add to, said.
  const Said none = said(run({"--setup", "--add", dir + "/disc/disc.cue", "--write-dir", dir + "/wd3"}, "none", &code));
  EXPECT(code == rekit::kSetupFailed && none.done.summary.find("not set up yet") != std::string::npos && !fs::exists(dir + "/wd3/music"));
  unsetenv("MW3_FIND_INSTALL");
  if (!check::failures) fs::remove_all(dir, ec);
}

// Mods by campaign, step 1 (upgrades/mods/campaign_entries.h): a start moves
// mw3.cfg's mod= lines to the campaign entries once, and --entry mounts an
// entry's mods (its campaign mod, what that needs, then its ticks); an entry
// that is not there is said and the game's own start goes on.
TEST(sdl_program_entry_mounts_its_mods) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/entry start";  // a space in the path
  std::error_code ec;
  fs::remove_all(dir, ec);
  auto put = [&](const std::string& rel, const std::string& text) {
    fs::create_directories(fs::path(dir + "/" + rel).parent_path(), ec);
    std::ofstream(dir + "/" + rel) << text;
  };
  put("wd/mods/weps/mod.txt", "name=Weps\nweapon=GAUSS2 ammo=yes tech=sphere\n");
  put("wd/mods/camp/mod.txt", "name=Camp\ncampaign=night.txt\nneeds=weps\n");
  put("wd/mods/camp/night.txt", "name=Long Night\nop=Op 1\nmission=c1 1\n");
  put("wd/mw3.cfg", "mod=weps\n");
  setenv("MW3_START_ONLY", "1", 1);
  auto run = [&](const std::vector<std::string>& extra, const char* name) {
    std::vector<std::string> args = {"--write-dir", dir + "/wd", "--window", "640x480", "--nosound"};
    args.insert(args.end(), extra.begin(), extra.end());
    const std::string log = dir + "/" + name + ".log";
    int status = 0;
    EXPECT(waited(spawn_mw3(args, log), &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  const std::string a = run({"--entry", "camp~night"}, "a");
  const std::string b = run({"--entry", "nosuch"}, "b");
  unsetenv("MW3_START_ONLY");
  std::ifstream cfg(dir + "/wd/mw3.cfg");
  const std::string text((std::istreambuf_iterator<char>(cfg)), std::istreambuf_iterator<char>());
  std::printf("  entry: %d, moved %d, unknown said %d\n", a.find("mw3: entry camp~night (Long Night): 2 mods") != std::string::npos,
              a.find("mods: moved to their campaigns") != std::string::npos, b.find("mw3: entry nosuch: there is no such campaign") != std::string::npos);
  EXPECT(a.find("mods: mw3 takes the 1 mods mw3.cfg had on") != std::string::npos && a.find("mods: moved to their campaigns") != std::string::npos);
  EXPECT(a.find("mw3: entry camp~night (Long Night): 2 mods") != std::string::npos);
  EXPECT(fs::is_regular_file(dir + "/wd/campaigns/camp~night/mw3-campaign.txt"));
  EXPECT(b.find("mw3: entry nosuch: there is no such campaign; the game's own start instead") != std::string::npos &&
         b.find("mods: moved") == std::string::npos);  // once
  EXPECT(text.find("mod=weps\nmods_moved=1\n") != std::string::npos);  // its line kept, the key after it (install= the start's own)
  fs::remove_all(dir, ec);
}

// Mods by campaign, step 2a (sdl_restart.h): the next start's arguments are
// this start's, what a start into an entry adds taken out and `to`'s put in.
TEST(sdl_restart_args_are_the_starts_own) {
  using V = std::vector<std::string>;
  const V start = {"--write-dir", "C:/my games/mw3", "--windowed", "--mod", "weps", "--click-at", "1,2@3", "--tap", "28@9", "--no-mods", "-nofmv"};
  sdlfe::RestartTo ia;
  ia.entry = "ia", ia.screen = sdlfe::RestartTo::kInstantAction;
  const V in = sdlfe::restart_args(start, ia);
  EXPECT((in == V{"--write-dir", "C:/my games/mw3", "--windowed", "-nofmv", "--entry", "ia", "--entry-ia", "--restarted"}));
  sdlfe::RestartTo camp;
  camp.entry = "camp~night", camp.screen = sdlfe::RestartTo::kPlay;
  EXPECT((sdlfe::restart_args(in, camp) ==
          V{"--write-dir", "C:/my games/mw3", "--windowed", "-nofmv", "--entry", "camp~night", "--entry-play", "--restarted"}));
  sdlfe::RestartTo out;
  out.open_mods = true;
  const V back = sdlfe::restart_args(in, out);
  EXPECT((back == V{"--write-dir", "C:/my games/mw3", "--windowed", "-nofmv", "--open-mods", "--restarted"}));
  EXPECT((sdlfe::restart_args(back, sdlfe::RestartTo{}) == V{"--write-dir", "C:/my games/mw3", "--windowed", "-nofmv", "--restarted"}));
  // Multiplayer's entry and its plain start (upgrades/mods/ia_mods.h, kMpEntry); a start's own --entry-mp and --open-mp go.
  sdlfe::RestartTo mp;
  mp.entry = "mp", mp.screen = sdlfe::RestartTo::kMultiplayer;
  const V in_mp = sdlfe::restart_args(start, mp);
  EXPECT((in_mp == V{"--write-dir", "C:/my games/mw3", "--windowed", "-nofmv", "--entry", "mp", "--entry-mp", "--restarted"}));
  sdlfe::RestartTo plain_mp;
  plain_mp.open_mp = true;
  const V out_mp = sdlfe::restart_args(in_mp, plain_mp);
  EXPECT((out_mp == V{"--write-dir", "C:/my games/mw3", "--windowed", "-nofmv", "--open-mp", "--restarted"}));
  EXPECT((sdlfe::restart_args(out_mp, sdlfe::RestartTo{}) == V{"--write-dir", "C:/my games/mw3", "--windowed", "-nofmv", "--restarted"}));
  // A check's script: its own run's is dropped, the part after --then goes to the next run, a second --then's to the one after.
  const V script = {"--hidden", "--click-at", "1,2@3", "--mouse-at", "4,5@6c", "--then", "--click-at", "7,8@9", "--tap", "1@2", "--then", "--tap", "3@4"};
  const V second = sdlfe::restart_args(script, out);
  EXPECT((second == V{"--hidden", "--click-at", "7,8@9", "--tap", "1@2", "--then", "--tap", "3@4", "--open-mods", "--restarted"}));
  EXPECT((sdlfe::restart_args(second, sdlfe::RestartTo{}) == V{"--hidden", "--tap", "3@4", "--restarted"}));
  sdlfe::RestartTo plain_ia;
  plain_ia.open_ia = true;
  EXPECT((sdlfe::restart_args(in, plain_ia) == V{"--write-dir", "C:/my games/mw3", "--windowed", "-nofmv", "--open-ia", "--restarted"}));
  EXPECT((sdlfe::restart_args({"--open-ia", "--restarted"}, ia) == V{"--entry", "ia", "--entry-ia", "--restarted"}));
  // Instant Action's pilot goes along, whatever is in its name (the Windows quoting is win_cmdline's), and only to Instant Action.
  sdlfe::RestartTo with_pilot = ia;
  with_pilot.pilot = "Bo \"The Hammer\" Lee";
  const V piloted = sdlfe::restart_args(in, with_pilot);
  EXPECT((piloted == V{"--write-dir", "C:/my games/mw3", "--windowed", "-nofmv", "--entry", "ia", "--entry-ia", "--entry-pilot",
                       "Bo \"The Hammer\" Lee", "--restarted"}));
  plain_ia.pilot = "a b";
  EXPECT((sdlfe::restart_args(piloted, plain_ia) == V{"--write-dir", "C:/my games/mw3", "--windowed", "-nofmv", "--open-ia", "--entry-pilot", "a b", "--restarted"}));
  camp.pilot = "x";
  EXPECT((sdlfe::restart_args(piloted, camp) ==
          V{"--write-dir", "C:/my games/mw3", "--windowed", "-nofmv", "--entry", "camp~night", "--entry-play", "--restarted"}));
  camp.pilot.clear();
  // TEST through an entry: the mission goes along; leaving a campaign names it for MODS; both are taken out again.
  sdlfe::RestartTo test;
  test.entry = "camp~night", test.screen = sdlfe::RestartTo::kTest, test.test_world = "c2", test.test_number = 3;
  const V tested = sdlfe::restart_args(in, test);
  EXPECT((tested == V{"--write-dir", "C:/my games/mw3", "--windowed", "-nofmv", "--entry", "camp~night", "--entry-mission", "c2", "3", "--restarted"}));
  sdlfe::RestartTo back_to;
  back_to.open_mods = true, back_to.mods_entry = "camp~night";
  const V on_mods = sdlfe::restart_args(tested, back_to);
  EXPECT((on_mods == V{"--write-dir", "C:/my games/mw3", "--windowed", "-nofmv", "--open-mods", "--mods-entry", "camp~night", "--restarted"}));
  EXPECT((sdlfe::restart_args(on_mods, sdlfe::RestartTo{}) == V{"--write-dir", "C:/my games/mw3", "--windowed", "-nofmv", "--restarted"}));
  sdlfe::RestartTo edit = test;
  edit.screen = sdlfe::RestartTo::kEdit;
  const V edited = sdlfe::restart_args(tested, edit);
  EXPECT((edited == V{"--write-dir", "C:/my games/mw3", "--windowed", "-nofmv", "--entry", "camp~night", "--entry-mission", "c2", "3", "--edit", "--restarted"}));
  EXPECT((sdlfe::restart_args(edited, sdlfe::RestartTo{}) == V{"--write-dir", "C:/my games/mw3", "--windowed", "-nofmv", "--restarted"}));
  EXPECT((sdlfe::restart_args({"--entry-test", "c1"}, sdlfe::RestartTo{}) == V{"--restarted"}));  // cut short: nothing read past the end
  EXPECT((sdlfe::restart_args({"--entry"}, sdlfe::RestartTo{}) == V{"--restarted"}));  // a flag cut short: nothing read past the end
  // The request is taken once.
  sdlfe::RestartTo got;
  EXPECT(!sdlfe::restart_asked(&got));
  sdlfe::restart_ask(camp);
  EXPECT(sdlfe::restart_asked(&got) && got.entry == "camp~night" && got.screen == sdlfe::RestartTo::kPlay && !sdlfe::restart_asked(&got));
  EXPECT(!sdlfe::restart_own_path().empty());
}

// The whole way, in one process (the same PID: execv): a start into the
// Instant Action entry opens its screen with the entry's own (empty) pilots,
// not the main menu; CANCEL there closes the game and starts it again plain,
// on the main menu (Instant Action is entered from there; a campaign's entry goes back to MODS); nothing of ours is still open at the exec, and the main menu's
// pilots folder is not made by the run inside the entry. An entry that is not
// there puts the player on MODS.
TEST(sdl_program_restarts_into_and_out_of_an_entry) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/entry restart";  // a space in the path
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir + "/wd", ec);
  const std::string log = dir + "/run.log";
  int status = 0;
  const pid_t pid = spawn_mw3({"--install", MW3_GAME_DIR, "--write-dir", dir + "/wd", "--hidden", "--nosound", "--frame-ms", "33", "--seed", "1",
                               "--frames", "300", "--click-at", "495,405@150", "--entry", "ia", "--entry-ia"}, log);
  EXPECT(waited(pid, &status, 240) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
  std::ifstream f(log);
  const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  auto at = [&](const char* what, size_t from = 0) { return text.find(what, from); };
  const size_t entered = at("mw3: entry ia (Instant Action): 0 mods"), left = at("mw3: entry ia left: starting again on the main menu"),
               closed = at("mw3: closed, result 0"), mods = closed == std::string::npos ? closed : at("mw3: install ", closed);  // the second run
  std::printf("  entered %d, left %d, closed %d, started again %d\n", entered != std::string::npos, left != std::string::npos,
              closed != std::string::npos, mods != std::string::npos);
  EXPECT(entered != std::string::npos && left != std::string::npos && closed != std::string::npos && mods != std::string::npos);
  EXPECT(entered < left && left < closed && closed < mods);
  EXPECT(mods != std::string::npos && at("mw3: closed, result 0", mods) != std::string::npos);  // the second run, to its end
  EXPECT(at("mw3: entry", mods == std::string::npos ? 0 : mods) == std::string::npos);  // plain: no entry
  EXPECT(at("opens on MODS") == std::string::npos && at("opens on Instant Action") == std::string::npos);  // Instant Action came from the main menu
  EXPECT(at("could not start again") == std::string::npos);
  // What was still open at the exec is the system's or the install's, never the write dir's (the log, pilots, settings).
  for (size_t i = at("still open: "); i != std::string::npos; i = at("still open: ", i + 1)) {
    const std::string line = text.substr(i, text.find('\n', i) - i);
    std::printf("  %s\n", line.c_str());
    EXPECT(line.find(dir) == std::string::npos);
  }
  EXPECT(fs::is_regular_file(dir + "/wd/campaigns/ia/mw3-campaign.txt") && fs::is_directory(dir + "/wd/campaigns/ia/configs") &&
         fs::is_directory(dir + "/wd/campaigns/ia/pilots"));
  // The entry's run is the old log now: it never named the main menu's pilots.
  std::ifstream o(dir + "/wd/mw3.old.log");
  const std::string old((std::istreambuf_iterator<char>(o)), std::istreambuf_iterator<char>());
  EXPECT(old.find("mw3: entry ia left") != std::string::npos);
  // One that is not there: the game's own start, on MODS.
  setenv("MW3_START_ONLY", "1", 1);
  const std::string log2 = dir + "/b.log";
  EXPECT(waited(spawn_mw3({"--write-dir", dir + "/wd", "--window", "640x480", "--nosound", "--entry", "nosuch", "--entry-play"}, log2), &status) &&
         WIFEXITED(status) && WEXITSTATUS(status) == 0);
  unsetenv("MW3_START_ONLY");
  std::ifstream g(log2);
  const std::string b((std::istreambuf_iterator<char>(g)), std::istreambuf_iterator<char>());
  EXPECT(b.find("mw3: entry nosuch: there is no such campaign") != std::string::npos &&
         b.find("mw3: the main menu opens on MODS") != std::string::npos);
  fs::remove_all(dir, ec);
}

// IMPORT's outcome on the screen, in the real program with its real fonts: a mod with one faulty file is added
// and the two lines under MODS say so with the warnings' count and REPORT (before, an import from an installer
// showed only what it took, and the warnings were in the log alone); a name too long for the line is left to
// DETAILS, and its row in the list ends "...". The lines are the log's "on the screen:" line.
TEST(sdl_program_mods_import_says_the_warnings_on_the_screen) {
  namespace fs = std::filesystem;
  const std::string game = MW3_GAME_DIR;
  std::error_code ec;
  if (!fs::exists(game + "/zbd/reader.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/import words";
  fs::remove_all(dir, ec);
  auto put = [&](const std::string& rel, const std::string& text) {
    fs::create_directories(fs::path(dir + "/" + rel).parent_path(), ec);
    std::ofstream(dir + "/" + rel, std::ios::binary) << text;
  };
  auto import = [&](const std::string& pick, const char* name) {
    const std::string log = dir + "/" + name + ".log";
    int status = 0;
    const pid_t pid = spawn_mw3({"--install", game, "-nofmv", "--write-dir", dir + "/wd", "--hidden", "--nosound", "--frame-ms", "33", "--seed", "1",
                                 "--frames", "260", "--open-mods", "--pick", dir + "/pick/" + pick, "--click-at", "150,344@150"}, log);
    EXPECT(waited(pid, &status, 240) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const size_t at = text.find("mw3: mods: on the screen: ");
    const std::string line = at == std::string::npos ? std::string() : text.substr(at + 26, text.find('\n', at) - at - 26);
    std::printf("  %s: %s\n", name, line.empty() ? "(no line)" : line.c_str());
    return line;
  };
  put("pick/faulty/mod.txt", "name=Faulty\n");
  put("pick/faulty/zbd/fmv.zrd", "(INTRO (PLAYAVI intro))\n");
  put("pick/faulty/zbd/broken.zbd", "not an archive");
  EXPECT(import("faulty", "a") == "Added Faulty: 1 warning: INFO shows it. | Tick it for a campaign, then PLAY.");
  put("pick/long/mod.txt", "name=A Weapons Mod With A Very Long Name v 2.48.32 And More\n");
  put("pick/long/zbd/fmv.zrd", "(INTRO (PLAYAVI intro))\n");
  put("pick/long/zbd/broken.zbd", "not an archive");
  EXPECT(import("long", "b") == "Added. 1 warning: INFO shows it. | Tick it for a campaign, then PLAY.");
  put("pick/good/mod.txt", "name=Good\n");
  put("pick/good/zbd/fmv.zrd", "(INTRO (PLAYAVI intro))\n");
  EXPECT(import("good", "c") == "Added Good: tick it for a campaign, then PLAY. | ");
  fs::remove_all(dir, ec);
}

// DELETE on the MODS screen asks once. DELETE and RESET are two tabs in one place; after a mod was deleted the
// game's own campaign is chosen and RESET shown, and the click just answered reached that tab too: "Reset
// MechWarrior 3 to the original?" came up straight after the delete's OK. In the real program, by clicks: a mod
// imported (its row chosen), DELETE, OK in the box; the log has one question and the mod's folder is gone.
TEST(sdl_program_mods_delete_asks_once) {
  namespace fs = std::filesystem;
  const std::string game = MW3_GAME_DIR;
  std::error_code ec;
  if (!fs::exists(game + "/zbd/reader.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/delete once";
  fs::remove_all(dir, ec);
  fs::create_directories(dir + "/pick/good/zbd", ec);
  std::ofstream(dir + "/pick/good/mod.txt") << "name=Good\n";
  std::ofstream(dir + "/pick/good/zbd/fmv.zrd") << "(INTRO (PLAYAVI intro))\n";
  const std::string log = dir + "/run.log";
  int status = 0;
  // IMPORT (148,438), then DELETE (28,353) with the new mod's row chosen, then the box's OK.
  const pid_t pid = spawn_mw3({"--install", game, "-nofmv", "--write-dir", dir + "/wd", "--hidden", "--nosound", "--frame-ms", "33", "--seed", "1",
                               "--frames", "330", "--open-mods", "--pick", dir + "/pick/good", "--click-at", "150,344@150", "--click-at", "50,361@220",
                               "--click-at", "247,288@260"}, log);
  EXPECT(waited(pid, &status, 240) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
  std::ifstream f(log);
  const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  int asks = 0;
  for (size_t i = text.find("mw3: mods: asks: "); i != std::string::npos; i = text.find("mw3: mods: asks: ", i + 1)) {
    ++asks;
    std::printf("  %s\n", text.substr(i, text.find('\n', i) - i).c_str());
  }
  EXPECT(asks == 1 && text.find("mw3: mods: asks: Delete Good?") != std::string::npos);
  EXPECT(text.find("mw3: mods: delete mods/Good : done") != std::string::npos && text.find("mods: reset") == std::string::npos);
  EXPECT(!fs::exists(dir + "/wd/mods/Good", ec));
  fs::remove_all(dir, ec);
}

// The same in the real program: a campaign's mission opened in the editor
// (--entry-edit), the system's mouse moved over the panel's rows (--mouse-at:
// SDL's events through SdlInput, not the game's mouse set) lights the row
// under it, the mouse let go and the cursor shown, and a click on EDIT AI NETS
// opens its dialog. Before, the mouse was held and the cursor hidden: the row
// followed an unseen point. 4:3 and 16:9.
TEST(sdl_program_editor_pointer_points_and_clicks) {
  namespace fs = std::filesystem;
  const std::string game = MW3_GAME_DIR;
  std::error_code ec;
  if (!fs::exists(game + "/zbd/reader.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/editor pointer";
  struct Shape { const char* window; bool wide; const char *over2, *over1; int x2, x1; };
  for (const Shape& sh : {Shape{"1280x960", false, "100,250@230", "100,225@320c", 50, 50}, Shape{"1280x720", true, "75,190@230", "75,168@320c", 49, 49}}) {
    fs::remove_all(dir, ec);
    fs::create_directories(dir + "/wd", ec);
    if (sh.wide) std::ofstream(dir + "/wd/settings.reg") << "Windows Registry Editor Version 5.00\n\n[HKEY_CURRENT_USER\\SOFTWARE\\MicroProse\\MechWarrior 3\\1.0]\n\"InGameVMode\"=dword:0000000b\n";
    const std::string log = dir + "/run.log";
    int status = 0;
    std::vector<std::string> args = {"--install", game, "-nofmv", "--write-dir", dir + "/wd", "--hidden", "--nosound", "--frame-ms", "33", "--seed", "1",
                                     "--frames", "360", "--window", sh.window, "--entry", "mw3", "--entry-edit", "c1", "1",
                                     "--mouse-at", sh.over2, "--mouse-at", sh.over1};
    if (sh.wide) args.push_back("--wide-menus");
    const pid_t pid = spawn_mw3(args, log);
    EXPECT(waited(pid, &status, 240) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    for (size_t i = text.find("mw3: editor: "); i != std::string::npos; i = text.find("mw3: editor: ", i + 1))
      std::printf("  %s: %s\n", sh.window, text.substr(i, text.find('\n', i) - i).c_str());
    EXPECT(text.find("row 2 under the mouse") != std::string::npos);
    EXPECT(text.find("row 1 under the mouse") != std::string::npos);
    EXPECT(text.find("row 1 under the mouse (" + std::to_string(sh.x1) + ", 112), 1 dialogs, the mouse free, the system's cursor shown") != std::string::npos);
    EXPECT(text.find(", 0 dialogs, the mouse free, the system's cursor shown") != std::string::npos);
  }
  fs::remove_all(dir, ec);
}

// Playtest (1.1.0), W2: "I hit Escape and then I hit EDITOR and it closed and took me to the MODS screen and
// now none of the buttons are working." The pause's button is a switch now (PLAY MISSION with the editor up,
// EDIT MISSION in play) and never leaves the mission; MODS comes back only when the mission is left, and takes
// clicks. The real program: a mission opened in the editor, Escape and the switch (the editor down, the mission
// on), Escape and the switch (up again), Escape and QUIT: the game starts again on MODS,
// where MISSIONS' click (the next run's script, --then) puts the missions in the left box.
// The mission that ends by itself (won): the debriefing's CONTINUE, and in a third run its ABORT, leave it for
// MODS the same way. Before 2026-11-11 neither button did anything there (the stand-in pilot has no game, so
// the debriefing knew no way on) and the player stood on the debriefing.
TEST(sdl_program_mission_switch_stays_and_mods_comes_back_alive) {
  namespace fs = std::filesystem;
  const std::string game = MW3_GAME_DIR;
  std::error_code ec;
  if (!fs::exists(game + "/zbd/reader.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/mission switch";
  for (const int way : {0, 1, 2}) {  // QUIT; won and CONTINUE; won and ABORT
    const bool won = way != 0;
    fs::remove_all(dir, ec);
    fs::create_directories(dir + "/wd", ec);
    const std::string log = dir + "/run.log";
    int status = 0;
    std::vector<std::string> args = {"--install", game, "-nofmv", "--write-dir", dir + "/wd", "--hidden", "--nosound", "--frame-ms", "33", "--seed", "1",
                                     "--frames", "480", "--entry", "mw3", "--entry-edit", "c1", "1", "--mouse-at", "1,1@100",
                                     "--tap", "1@150", "--click-at", "60,380@200", "--tap", "1@260", "--click-at", "60,380@300"};
    // Back in play, then won 300 frames into play; the debriefing's CONTINUE (the tick at the right) or ABORT (the list at the left).
    if (won) args.insert(args.end(), {"--tap", "1@350", "--click-at", "60,380@380", "--win", "300", "--click-at", way == 1 ? "595,450@900" : "57,440@900", "--frames", "1100"});
    else args.insert(args.end(), {"--tap", "1@350", "--click-at", "130,140@400"});  // QUIT
    args.insert(args.end(), {"--then", "--click-at", "70,344@330"});
    const pid_t pid = spawn_mw3(args, log);
    EXPECT(waited(pid, &status, 400) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    for (const char* line : {"mw3: editor: ", "mw3: debriefing of a MODS mission:", "mw3: entry mw3 left", "mw3: mods: the left box shows MISSIONS"})
      for (size_t i = text.find(line); i != std::string::npos; i = text.find(line, i + 1))
        std::printf("  %s: %s\n", way == 0 ? "quit" : way == 1 ? "won, CONTINUE" : "won, ABORT", text.substr(i, text.find('\n', i) - i).c_str());
    const size_t down = text.find(": down, row");
    const size_t up = down == std::string::npos ? down : text.find(": up, row", down);
    const size_t left = text.find("mw3: entry mw3 left: starting again on MODS");
    EXPECT(down != std::string::npos && up != std::string::npos);  // the switch both ways, in the mission
    const size_t pl = text.find("mw3: pause: the switch is PLAYMISSION");  // its label what a press does: in the editor PLAY, in play EDIT
    EXPECT(pl != std::string::npos && pl < down && text.find("mw3: pause: the switch is EDITMISSION") > down && text.find("mw3: pause: the switch is EDITMISSION") != std::string::npos);
    EXPECT(left != std::string::npos && up < left);                // MODS only after the mission was left
    const size_t said = text.find(way == 2 ? "mw3: debriefing of a MODS mission: ABORT, back to MODS" : "mw3: debriefing of a MODS mission: CONTINUE, back to MODS");
    EXPECT(won ? said != std::string::npos && said < left : text.find("mw3: debriefing of a MODS mission:") == std::string::npos);
    EXPECT(text.find("mw3: mods: the left box shows MISSIONS", left == std::string::npos ? 0 : left) != std::string::npos);  // and alive
  }
  fs::remove_all(dir, ec);
}

// The MODS screen's six buttons (the playtest, W5), in the real program at 4:3 and 16:9: the mouse over
// IMPORT says its line in the two note lines; a click on a mod's name chooses it and changes no tick; a click
// on its box ticks it for the campaign (written to that campaign's mods.txt); MISSIONS puts the campaign's
// missions in the left box, BACK the campaigns again, INFO the campaign's info.
TEST(sdl_program_mods_six_buttons) {
  namespace fs = std::filesystem;
  const std::string game = MW3_GAME_DIR;
  std::error_code ec;
  if (!fs::exists(game + "/zbd/reader.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/six buttons";
  for (const bool wide : {false, true}) {
    fs::remove_all(dir, ec);
    fs::create_directories(dir + "/wd/mods/one/zbd", ec);
    std::ofstream(dir + "/wd/mods/one/mod.txt") << "name=One\n";
    std::ofstream(dir + "/wd/mods/one/zbd/fmv.zrd") << "(INTRO (PLAYAVI intro))\n";
    if (wide) std::ofstream(dir + "/wd/settings.reg") << "Windows Registry Editor Version 5.00\n\n[HKEY_CURRENT_USER\\SOFTWARE\\MicroProse\\MechWarrior 3\\1.0]\n\"InGameVMode\"=dword:0000000b\n";
    const std::string log = dir + "/run.log";
    const int r = wide ? 213 : 0;  // the right group's shift in the wide canvas (853)
    const auto at = [&](int x, int y, int frame) { return std::to_string(x) + "," + std::to_string(y) + "@" + std::to_string(frame); };
    std::vector<std::string> args = {"--install", game, "-nofmv", "--write-dir", dir + "/wd", "--hidden", "--nosound", "--frame-ms", "33", "--seed", "1",
                                     "--frames", "420", "--window", wide ? "1280x720" : "1280x960", "--open-mods",
                                     "--hover-at", at(150, 344, 100),                      // over IMPORT
                                     "--click-at", at(460 + r, 47, 140),                   // the mod's name
                                     "--click-at", at(413 + r, 47, 180),                   // its box
                                     "--click-at", at(70, 344, 220),                       // MISSIONS
                                     "--click-at", at(495 + r, 405, 260),                  // BACK
                                     "--click-at", at(220, 344, 300),                      // INFO
                                     "--click-at", at(495 + r, 405, 340)};                 // BACK
    if (wide) args.push_back("--wide-menus");
    int status = 0;
    const pid_t pid = spawn_mw3(args, log);
    EXPECT(waited(pid, &status, 240) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    for (size_t i = text.find("mw3: mods: "); i != std::string::npos; i = text.find("mw3: mods: ", i + 1))
      std::printf("  %s: %s\n", wide ? "16:9" : "4:3", text.substr(i, text.find('\n', i) - i).c_str());
    const size_t hover = text.find("mw3: mods: hover: Pick a mod's .zip, its installer (.exe) or a file in its");
    EXPECT(hover != std::string::npos && text.find("Don't run the installer: IMPORT reads it.", hover) != std::string::npos);
    // No hover line of the run is cut (the names here are short).
    for (size_t i = text.find("mw3: mods: hover: "); i != std::string::npos; i = text.find("mw3: mods: hover: ", i + 1))
      EXPECT(text.substr(i, text.find('\n', i) - i).find("...") == std::string::npos);
    const std::string hover_line = hover == std::string::npos ? std::string() : text.substr(hover, text.find('\n', hover) - hover);
    EXPECT(hover_line.find("...") == std::string::npos);  // whole, in two lines
    size_t ticks = 0;
    for (size_t i = text.find("mw3: mods: ticks for mw3: "); i != std::string::npos; i = text.find("mw3: mods: ticks for mw3: ", i + 1)) ++ticks;
    EXPECT(ticks == 1 && text.find("mw3: mods: ticks for mw3: one") != std::string::npos);  // the name's click flips nothing, the box's once
    std::ifstream m(dir + "/wd/campaigns/mw3/mods.txt");
    const std::string saved((std::istreambuf_iterator<char>(m)), std::istreambuf_iterator<char>());
    EXPECT(saved.find("one") != std::string::npos);
    const size_t missions = text.find("mw3: mods: the left box shows MISSIONS");
    const size_t back = missions == std::string::npos ? missions : text.find("mw3: mods: the left box shows CAMPAIGNS", missions);
    const size_t info = back == std::string::npos ? back : text.find("mw3: mods: the left box shows INFO", back);
    EXPECT(missions != std::string::npos && back != std::string::npos && info != std::string::npos);
    EXPECT(info != std::string::npos && text.find("mw3: mods: the left box shows CAMPAIGNS", info) != std::string::npos);
  }
  fs::remove_all(dir, ec);
}

// mw3launcher --version (found missing by a package dry run): the build's version on one line, exit 0, with no
// window and nothing made, wherever it stands among the arguments; mw3's and the launcher's are the same build.
TEST(sdl_program_launcher_says_its_version) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher version";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir, ec);
  auto out_of = [&](const pid_t pid, const std::string& log, int* code) {
    int status = 0;
    EXPECT(waited(pid, &status, 60) && WIFEXITED(status));
    *code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  int code = -1;
  const std::string a = out_of(spawn_launcher({"--version"}, dir + "/a.log"), dir + "/a.log", &code);
  std::printf("  %s", a.c_str());
  const std::string head = "mw3launcher (MechWarrior 3 rebuild) ";
  EXPECT(code == 0 && a.rfind(head, 0) == 0 && a.size() > head.size() + 1 && a.back() == '\n' && a.find('\n') == a.size() - 1);
  const std::string b = out_of(spawn_launcher({"--write-dir", dir + "/wd", "--version"}, dir + "/b.log"), dir + "/b.log", &code);
  EXPECT(code == 0 && b == a && !fs::exists(dir + "/wd", ec));
  const std::string g = out_of(spawn_mw3({"--version"}, dir + "/g.log"), dir + "/g.log", &code);
  EXPECT(code == 0 && g.rfind("mw3 (MechWarrior 3 rebuild) ", 0) == 0 && a.substr(head.size()) == g.substr(std::strlen("mw3 (MechWarrior 3 rebuild) ")));
  fs::remove_all(dir, ec);
}

// IMPORT on the MODS screen, in the real program, of a folder mod holding a reader archive: the program confines
// its names to its folders (zutl::Mounts::confined), and IMPORT's check reads the staged copy by its host path.
// The check ran confined, so inside the game (and only there) every archive of a mod read as "not an archive" and
// was left out (found by a package dry run, 2026-11-11). The archive must be in the added mod, with no warning.
TEST(sdl_program_mods_import_keeps_a_mods_archives) {
  namespace fs = std::filesystem;
  const std::string game = MW3_GAME_DIR;
  std::error_code ec;
  if (!fs::exists(game + "/zbd/reader.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/import archive";  // a space in the path
  fs::remove_all(dir, ec);
  fs::create_directories(dir + "/pick/arch/zbd", ec);
  std::ofstream(dir + "/pick/arch/mod.txt") << "name=Arch\n";
  {  // a small reader archive of our own making: three of the game's entries
    zutl_zar::Archive in, out;
    zutl_zar::init(in), zutl_zar::init(out);
    EXPECT(zutl_zar::open(in, (game + "/zbd/reader.zbd").c_str()));
    zutl_zar::create(out, (dir + "/pick/arch/zbd/reader.zbd").c_str());
    for (int i = 0; i < 3 && i < in.count; ++i) {
      std::vector<uint8_t> data(in.entries[i].length);
      uint32_t size = in.entries[i].length;
      EXPECT(zutl_zar::read(in, i, data.data(), &size) == 0);
      zutl_zar::add(out, in.entries[i].name, data.data(), size);
      if (i == 0) zutl_zar::add(out, "zz_arch_new.zrd", data.data(), size);  // and one entry the game does not have
    }
    zutl_zar::close(out), zutl_zar::close(in);
    zutl_zar::destroy(out), zutl_zar::destroy(in);
  }
  const std::string log = dir + "/run.log";
  int status = 0;
  const pid_t pid = spawn_mw3({"--install", game, "-nofmv", "--write-dir", dir + "/wd", "--hidden", "--nosound", "--frame-ms", "33", "--seed", "1",
                               "--frames", "260", "--open-mods", "--pick", dir + "/pick/arch", "--click-at", "150,344@150"}, log);
  EXPECT(waited(pid, &status, 240) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
  std::ifstream f(log);
  const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  EXPECT(text.find("is outside the game's folders") == std::string::npos);
  // Kept as the one entry it adds to the game's reader.zbd (upgrades/mods/entry_archives.h), read in the program.
  EXPECT(mech3::archive_entry_names(dir + "/wd/mods/Arch/zbd/reader.zbd.entries") == std::vector<std::string>{"zz_arch_new.zrd"});
  EXPECT(!fs::exists(dir + "/wd/mods/Arch/zbd/reader.zbd", ec) && text.find("reader archives: 1 kept as the entries it changes (1 in all)") != std::string::npos);
  EXPECT(!fs::exists(dir + "/wd/mods/Arch/mw3-mod-left-out.txt", ec));  // IMPORT's record of what it left out: none
  fs::remove_all(dir, ec);
}

// A MODS TEST mission's debriefing names its mission: the test is played by a stand-in pilot with no game of its
// own, and the title read the dialog's unfilled message ("Operation !d!, Mission !d!", seen on the screen
// 2026-11-11). The real program, hidden: --entry mw3 --entry-test c2 3, the mission lost by the script.
// And its CONTINUE leaves it (before, no button of that debriefing did anything): the entry's own list of
// missions comes up, in the same process, for the next one.
TEST(sdl_program_test_mission_debriefing_names_its_mission) {
  namespace fs = std::filesystem;
  std::error_code ec;
  if (!fs::exists(std::string(MW3_GAME_DIR) + "/zbd/c2/readerm3.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/test debrief";
  fs::remove_all(dir, ec);
  fs::create_directories(dir, ec);
  for (const char* end : {"--lose", "--win"}) {
    const std::string log = dir + "/run" + end + ".log";
    int status = 0;
    const pid_t pid = spawn_mw3({"--install", MW3_GAME_DIR, "-nofmv", "--write-dir", dir + "/wd", "--hidden", "--nosound", "--frame-ms", "33", "--seed", "1",
                                 "--frames", "700", "--entry", "mw3", "--entry-test", "c2", "3", end, "120", "--click-at", "595,450@450"}, log);
    EXPECT(waited(pid, &status, 240) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    EXPECT(text.find("mw3: debriefing of a MODS test mission: Operation 2, Mission 3\n") != std::string::npos && text.find("!d!") == std::string::npos);
    const size_t on = text.find("mw3: debriefing of a MODS mission: CONTINUE, back to MODS");
    std::printf("  %s: CONTINUE left the debriefing %d, the missions' list after it %d\n", end, on != std::string::npos,
                on != std::string::npos && text.find("mw3: mods: the left box shows MISSIONS", on) != std::string::npos);
    EXPECT(on != std::string::npos && text.find("mw3: mods: the left box shows MISSIONS", on) != std::string::npos);
    EXPECT(text.find("mw3: entry mw3 left") == std::string::npos);  // still inside the campaign: its list plays the next in place
  }
  fs::remove_all(dir, ec);
}

// Mods by campaign, step 2b: a plain start mounts no mods, whatever mw3.cfg's
// mod= lines say (they were moved to the campaign entries); MODS's ENTER on a
// custom campaign closes the game and starts it again into that campaign's
// entry, its mods mounted, in the same process. Then a start into the entry
// with a pilot of its own loaded: CANCEL on its pilot screen leaves to MODS,
// the pilot's file closed before the exec and left as it was, the main
// menu's pilots never made.
TEST(sdl_program_mods_enter_plays_an_entry_and_back) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/entry play";  // a space in the path
  std::error_code ec;
  fs::remove_all(dir, ec);
  auto put = [&](const std::string& rel, const std::string& text) {
    fs::create_directories(fs::path(dir + "/" + rel).parent_path(), ec);
    std::ofstream(dir + "/" + rel) << text;
  };
  put("wd/mods/weps/mod.txt", "name=Weps\nweapon=GAUSS2 ammo=yes tech=sphere\n");
  put("wd/mods/camp/mod.txt", "name=Camp\ncampaign=night.txt\n");
  put("wd/mods/camp/night.txt", "name=Long Night\nop=Op 1\nmission=c1 1\n");
  put("wd/mw3.cfg", "mod=weps\n");
  auto run = [&](const std::vector<std::string>& extra, const char* name) {
    std::vector<std::string> args = {"--install", MW3_GAME_DIR, "-nofmv", "--write-dir", dir + "/wd", "--hidden", "--nosound",
                                     "--frame-ms", "33", "--seed", "1", "--frames", "400"};
    args.insert(args.end(), extra.begin(), extra.end());
    const std::string log = dir + "/" + name + ".log";
    int status = 0;
    EXPECT(waited(spawn_mw3(args, log), &status, 240) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  auto has = [](const std::string& text, const char* what, size_t from = 0) { return text.find(what, from); };
  const size_t none = std::string::npos;
  // MODS (the main menu), the campaign's row (CAMPAIGNS' second: the game's own is first), then PLAY.
  const std::string a = run({"--click-at", "135,435@130", "--click-at", "90,141@170", "--click-at", "420,320@200"}, "a");
  const size_t asked = has(a, "mw3: MODS: starting again into entry camp~night"), entered = has(a, "mw3: entry camp~night (Long Night): 1 mods");
  std::printf("  moved %d, ENTER asked %d, entered %d\n", has(a, "mods: moved to their campaigns") != none, asked != none, entered != none);
  EXPECT(has(a, "mods: mw3 takes the 1 mods mw3.cfg had on") != none && has(a, "mods: moved to their campaigns") != none);
  EXPECT(asked != none && entered != none && asked < entered);
  // The plain run is the original: weps, on in mw3.cfg, is named only by the move, never mounted.
  EXPECT(a.substr(0, asked).find("mw3: entry") == none && a.substr(0, asked).find("mod weps") == none && a.substr(0, asked).find("Weps") == none);
  EXPECT(has(a, "Camp", entered == none ? 0 : entered) != none);  // the entry's run mounts its mod
  EXPECT(entered != none && has(a, "mw3: closed, result 0", entered) != none && has(a, "could not start again") == none);
  EXPECT(fs::is_regular_file(dir + "/wd/campaigns/camp~night/mw3-campaign.txt"));
  // A pilot of the entry's own, made as the game makes one.
  {
    const zutl::Mounts before = zutl::mounts();
    zutl::mounts() = zutl::Mounts{};
    zutl::set_write_dir(dir + "/wd");
    mech3::set_pilots_folder(mech3::entry_pilots_folder("camp~night"));
    mech3::Pilot* p = mech3::create_pilot("Stepper");
    EXPECT(p && p->save());
    for (mech3::Pilot* q : mech3::pilots()) delete q;
    mech3::pilots().clear();
    mech3::current_pilot() = nullptr;
    mech3::set_pilots_folder("");
    zutl::mounts() = before;
  }
  const fs::path pilot = fs::path(dir) / "wd/campaigns/camp~night/pilots/Stepper.mw3";
  EXPECT(fs::is_regular_file(pilot));
  fs::remove_all(dir + "/wd/pilots", ec);
  const std::string b = run({"--entry", "camp~night", "--entry-play", "--click-at", "495,405@150"}, "b");
  const size_t left = has(b, "mw3: entry camp~night left: starting again on MODS"), mods = has(b, "mw3: the main menu opens on MODS (--open-mods)");
  EXPECT(left != none && mods != none && left < mods && has(b, "mw3: closed, result 0", mods) != none);
  EXPECT(has(b, "mw3: MODS opens with the campaign camp~night chosen (--mods-entry)", left) != none);  // back where the player was
  for (size_t i = has(b, "still open: "); i != none; i = has(b, "still open: ", i + 1)) {
    const std::string line = b.substr(i, b.find('\n', i) - i);
    EXPECT(line.find(dir) == none);  // the pilot's file is not among them
  }
  EXPECT(fs::is_regular_file(pilot) && fs::file_size(pilot) > 0);
  std::printf("  left %d, on MODS %d, the pilot kept %d\n", left != none, mods != none, fs::is_regular_file(pilot));
  // The game's own campaign with a mod ticked on the screen: MODS, the second row of its mods (Green HUD; Weps,
  // moved from mw3.cfg, is the first), a click on its box, PLAY: its mods.txt written, the entry's run mounts both.
  put("wd/mods/hud/mod.txt", "name=Green HUD\n");
  put("wd/mods/hud/zbd/c1/notes.txt", "laid over one of the game's own worlds: an asset mod all the same, a tick for the campaign\n");
  const std::string c = run({"--click-at", "135,435@130", "--click-at", "413,61@170", "--click-at", "420,320@220"}, "c");
  const size_t own = has(c, "mw3: MODS: starting again into entry mw3"), in = has(c, "mw3: entry mw3 (MechWarrior 3): 2 mods");
  std::printf("  the game's own with a tick: asked %d, entered with both %d\n", own != none, in != none);
  // TEST through the entry (step 4a): MODS, TEST (the game's own campaign's missions, the first chosen), PLAY:
  // the game starts again into the campaign with its ticks and straight into the mission, no pilot screen.
  const std::string t = run({"--click-at", "135,435@130", "--click-at", "70,344@170", "--click-at", "420,320@220"}, "t");
  const size_t test_asked = has(t, "mw3: MODS: starting again into entry mw3 to play c1 mission 1"),
               test_in = has(t, "mw3: entry mw3 (MechWarrior 3): 2 mods"), loading = has(t, "mw3: load: Loading [ c1 ]");
  std::printf("  MISSIONS: asked %d, entered %d, the mission loading %d\n", test_asked != none, test_in != none, loading != none);
  EXPECT(test_asked != none && test_in != none && loading != none && test_asked < test_in && test_in < loading);
  EXPECT(has(t, "mw3: closed, result 0", loading == none ? 0 : loading) != none && has(t, "mission load failed") == none);
  // The editor through the entry (step 4b; the screen has no EDITOR since the six buttons): --entry-mission with
  // --edit, as a restart writes it: into the campaign, the mission loading with the editor up.
  const std::string ed = run({"--entry", "mw3", "--entry-mission", "c1", "1", "--edit"}, "ed");
  const size_t edit_asked = has(ed, "mw3: entry mw3 (MechWarrior 3): 2 mods"),
               edit_loading = edit_asked == none ? none : has(ed, "mw3: load: Loading [ c1 ]", edit_asked);
  std::printf("  EDITOR: asked %d, the mission loading %d\n", edit_asked != none, edit_loading != none);
  EXPECT(edit_asked != none && edit_loading != none && has(ed, "mw3: closed, result 0", edit_loading == none ? 0 : edit_loading) != none);
  EXPECT(!fs::exists(dir + "/wd/mods/MechWarrior 3, my edit"));  // nothing saved: no copy made by opening the editor
  // The same with a save (MW3_EDIT_SAVE_AT: net_01 saved at the editor's 20th frame, the Save as box answered
  // with its default): the copy made, the save in it, the editor left for the mission in play; the pause's QUIT,
  // and MODS again with the copy chosen.
  setenv("MW3_EDIT_SAVE_AT", "20", 1);
  const std::string sv = run({"--frames", "1200", "--entry", "mw3", "--entry-mission", "c1", "1", "--edit", "--tap", "1@400", "--click-at", "130,140@450"}, "sv");
  unsetenv("MW3_EDIT_SAVE_AT");
  const size_t named = has(sv, "mw3: Save as answered with \"MechWarrior 3, my edit\""), saved_at = has(sv, "mw3: editor: Saved to mods\\MechWarrior 3, my edit\\zbd\\c1\\readerm1.zbd"),
               chosen = has(sv, "mw3: MODS opens with the campaign MechWarrior 3, my edit chosen (--mods-entry)");
  std::printf("  Save as in the window: named %d, saved %d, MODS on the copy %d\n", named != none, saved_at != none, chosen != none);
  EXPECT(named != none && saved_at != none && chosen != none && named < saved_at && saved_at < chosen);
  EXPECT(fs::is_regular_file(dir + "/wd/mods/MechWarrior 3, my edit/mw3-editor.txt") && fs::is_regular_file(dir + "/wd/mods/MechWarrior 3, my edit/zbd/c1/readerm1.zbd"));
  EXPECT(own != none && in != none && own < in && has(c, "mod hud (Green HUD) mounted", in) != none && has(c, "mod weps (Weps) mounted", in) != none);
  {
    std::ifstream t(dir + "/wd/campaigns/mw3/mods.txt");
    const std::string ticks((std::istreambuf_iterator<char>(t)), std::istreambuf_iterator<char>());
    EXPECT(ticks == "mod=weps\nmod=hud\n");
  }
  fs::remove_all(dir, ec);
}

// Instant Action's own MODS (upgrades/mods/ia_mods_menu.h), each run one
// process. A: a plain run, Instant Action (a pilot made), the MODS tab, a mod
// ticked, ACCEPT: the game starts again into the entry ia with that mod
// mounted, the pilot brought across quietly (no box) and picked, so it lands
// on Instant Action's screen; the main menu's pilot is as it was.
// B: inside the entry, the MODS tab and ALL OFF: it starts again plain, on
// Instant Action. C: inside the entry, CANCEL on its pilot screen: it starts
// again on the main menu, not on MODS.
TEST(sdl_program_instant_action_mods) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/ia mods";  // a space in the path
  std::error_code ec;
  fs::remove_all(dir, ec);
  auto put = [&](const std::string& rel, const std::string& text) {
    fs::create_directories(fs::path(dir + "/" + rel).parent_path(), ec);
    std::ofstream(dir + "/" + rel) << text;
  };
  put("wd/mods/hud/mod.txt", "name=Green HUD\n");
  put("wd/mods/hud/zbd/c1/notes.txt", "laid over one of the game's own worlds: an asset mod all the same, ticked here for Instant Action\n");
  put("wd/mods/weps/mod.txt", "name=Weps\nweapon=GAUSS2 ammo=yes tech=sphere\n");
  setenv("MW3_BOX_ANSWER", "2", 1);  // no box is expected: one that came would be answered and said, and fail below
  auto run = [&](const std::vector<std::string>& extra, const char* name) {
    std::vector<std::string> args = {"--install", MW3_GAME_DIR, "-nofmv", "--write-dir", dir + "/wd", "--hidden", "--nosound",
                                     "--frame-ms", "33", "--seed", "1", "--frames", "500"};
    args.insert(args.end(), extra.begin(), extra.end());
    const std::string log = dir + "/" + name + ".log";
    int status = 0;
    EXPECT(waited(spawn_mw3(args, log), &status, 240) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  auto text_of = [&](const std::string& rel) {
    std::ifstream f(dir + "/" + rel);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  const size_t none = std::string::npos;
  // INSTANT ACTION, a pilot "a" typed and ACCEPTed, the MODS tab, ON/OFF on the first row (Green HUD), ACCEPT.
  const std::string a = run({"--click-at", "60,210@120", "--tap", "30@170", "--click-at", "420,320@200", "--click-at", "440,180@300",
                             "--click-at", "425,255@340", "--click-at", "420,320@380"}, "a");
  const size_t asked = a.find("mw3: Instant Action's MODS: starting again into entry ia"), entered = a.find("mw3: entry ia (Instant Action): 1 mods");
  std::printf("  A: asked %d, entered %d, mounted %d\n", asked != none, entered != none, a.find("mod hud (Green HUD) mounted") != none);
  EXPECT(asked != none && entered != none && asked < entered && a.find("mod hud (Green HUD) mounted", entered) != none);
  EXPECT(a.substr(0, asked == none ? 0 : asked).find("mounted") == none);  // the first run was the original
  EXPECT(entered != none && a.find("mw3: closed, result 0", entered) != none && a.find("could not start again") == none);
  EXPECT(text_of("wd/campaigns/ia/mods.txt") == "mod=hud\n");
  // The pilot: carried by name, brought into the entry without saved games, picked; nothing asked, no note file.
  const size_t brought = a.find("mw3: pilot a brought into ia from the main game (without saved games");
  EXPECT(a.find("starting again into entry ia, pilot a") != none && brought != none && entered < brought);
  EXPECT(a.find("mw3: Instant Action's pilot a: picked", brought) != none && a.find("mw3: Instant Action open, MODS: 1 on", brought) != none);
  EXPECT(a.find("mw3: box answered") == none && !fs::exists(dir + "/wd/campaigns/ia/pilots-not-copied.txt"));
  EXPECT(fs::is_regular_file(dir + "/wd/pilots/a.mw3") && fs::is_regular_file(dir + "/wd/campaigns/ia/pilots/a.mw3"));
  // Inside the entry (its pilot screen first: a pilot "a" of its own), the MODS tab, ALL OFF.
  const std::string b = run({"--entry", "ia", "--entry-ia", "--tap", "30@120", "--click-at", "420,320@160", "--click-at", "440,180@260",
                             "--click-at", "120,63@300"}, "b");
  const size_t off = b.find("mw3: Instant Action's MODS: starting again plain, on Instant Action"), ia = b.find("mw3: the main menu opens on Instant Action (--open-ia)");
  std::printf("  B: all off asked %d, plain on Instant Action %d\n", off != none, ia != none);
  EXPECT(off != none && ia != none && off < ia && b.find("mw3: entry", ia) == none && b.find("mounted", ia) == none);
  EXPECT(text_of("wd/campaigns/ia/mods.txt").empty() && fs::is_regular_file(dir + "/wd/campaigns/ia/pilots/a.mw3"));
  // Inside the entry, CANCEL on the pilot screen: the main menu of a plain run.
  const std::string c = run({"--entry", "ia", "--entry-ia", "--click-at", "495,405@150"}, "c");
  const size_t left = c.find("mw3: entry ia left: starting again on the main menu");
  EXPECT(left != none && c.find("--open-mods", left) == none && c.find("--open-ia", left) == none && c.find("mw3: closed, result 0", left + 60) != none);
  std::printf("  C: left to the main menu %d\n", left != none);
  unsetenv("MW3_BOX_ANSWER");
  fs::remove_all(dir, ec);
}

// The second part. D: the pilot and the saved mechs are brought into the
// entry quietly at the restart (no box), the main menu's left byte for byte,
// and the start lands past the pilot screen with that pilot. E: with the mods ticked,
// a plain run's INSTANT ACTION is still the original; its MODS screen has them ticked and ACCEPT starts
// again with them. F: a ticked mod gone: INSTANT ACTION stays the original, nothing starts again.
TEST(sdl_program_instant_action_mods_pilot_and_straight_in) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/ia mods 2";
  std::error_code ec;
  fs::remove_all(dir, ec);
  auto put = [&](const std::string& rel, const std::string& text) {
    fs::create_directories(fs::path(dir + "/" + rel).parent_path(), ec);
    std::ofstream(dir + "/" + rel) << text;
  };
  put("wd/mods/hud/mod.txt", "name=Green HUD\n");
  // A mod that is only a campaign (its campaign= lines, nothing to lay over a game): not a row of Instant Action's list.
  put("wd/mods/acamp/mod.txt", "name=A Campaign\ncampaign=night.txt\n");
  put("wd/mods/acamp/night.txt", "name=Long Night\nop=Op 1\nmission=c1 1\n");
  put("wd/configs/keep.mw3", "a saved mech");
  auto run = [&](const std::vector<std::string>& extra, const char* name) {
    std::vector<std::string> args = {"--install", MW3_GAME_DIR, "-nofmv", "--write-dir", dir + "/wd", "--hidden", "--nosound",
                                     "--frame-ms", "33", "--seed", "1", "--frames", "500"};
    args.insert(args.end(), extra.begin(), extra.end());
    const std::string log = dir + "/" + name + ".log";
    int status = 0;
    EXPECT(waited(spawn_mw3(args, log), &status, 240) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  auto bytes = [&](const std::string& rel) {
    std::ifstream f(dir + "/" + rel, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  const size_t none = std::string::npos;
  setenv("MW3_BOX_ANSWER", "2", 1);  // no box is expected: one that came would be said in the log
  const std::string d = run({"--click-at", "60,210@120", "--tap", "30@170", "--click-at", "420,320@200", "--click-at", "440,180@300",
                             "--click-at", "425,255@340", "--click-at", "420,320@380"}, "d");
  unsetenv("MW3_BOX_ANSWER");
  const size_t asked = d.find("mw3: Instant Action's MODS: starting again into entry ia, pilot a"), picked = d.find("mw3: Instant Action's pilot a: picked");
  const size_t brought = d.find("mw3: pilot a brought into ia from the main game (without saved games");
  std::printf("  D: brought quietly %d, restarted with the pilot %d, picked %d\n", brought != none && d.find("mw3: box answered") == none, asked != none, picked != none);
  EXPECT(brought != none && asked < brought && brought < picked && d.find("mw3: box answered") == none);
  // The list on that screen: the asset mod alone (the campaign-only one, first by its name, would have taken the tick).
  EXPECT(d.find("mw3: Instant Action's MODS lists: Green HUD\n") != none && d.find("A Campaign", d.find("mw3: Instant Action's MODS lists:")) == none);
  EXPECT(asked != none && picked != none && asked < picked && d.find("mw3: closed, result 0", picked) != none);
  EXPECT(picked != none && d.find("mw3: Instant Action open, MODS: 1 on, 4 maps", picked) != none);  // past the pilot screen, the mod on
  EXPECT(!bytes("wd/pilots/a.mw3").empty() && fs::is_regular_file(dir + "/wd/campaigns/ia/pilots/a.mw3"));
  EXPECT(bytes("wd/campaigns/ia/configs/keep.mw3") == "a saved mech" && bytes("wd/configs/keep.mw3") == "a saved mech");
  EXPECT(!fs::exists(dir + "/wd/campaigns/ia/pilots-not-copied.txt"));
  const std::string main_pilot = bytes("wd/pilots/a.mw3");
  // E (playtest W9: "mods should be disabled when you open the game"): the ticks are remembered, but a plain
  // start's INSTANT ACTION is the original: no start again, nothing mounted, "MODS: off". Its MODS screen has
  // the mod ticked and says so; ACCEPT there starts the game again with it.
  const std::string e = run({"--click-at", "60,210@120"}, "e");
  std::printf("  E: a plain start stays the original %d\n", e.find("starting again") == none);
  EXPECT(e.find("starting again") == none && e.find("mw3: entry") == none && e.find("mounted") == none && e.find("mw3: closed, result 0") != none);
  const std::string e2 = run({"--click-at", "60,210@120", "--click-at", "100,135@170", "--click-at", "420,320@200", "--hover-at", "440,180@270",
                              "--click-at", "440,180@300", "--click-at", "420,320@380"}, "e2");
  // The MODS tab under the mouse says what a press does.
  EXPECT(e2.find("mw3: Instant Action: hover: Play Instant Action with mods. The game starts | again to load them.") != none);
  const size_t off = e2.find("mw3: Instant Action open, MODS: off, 4 maps"), last = e2.find("mw3: Instant Action's MODS says: Ticked last time. ACCEPT starts the game again with them.");
  const size_t again = e2.find("mw3: Instant Action's MODS: starting again into entry ia"), in = e2.find("mw3: entry ia (Instant Action): 1 mods");
  std::printf("  E: opened off %d, ticked last time %d, ACCEPT starts again %d, with the mod %d\n", off != none, last != none, again != none, in != none);
  EXPECT(off != none && last != none && again != none && in != none && off < last && last < again && again < in);
  EXPECT(e2.substr(0, again == none ? 0 : again).find("mounted") == none);
  EXPECT(bytes("wd/pilots/a.mw3") == main_pilot);  // the main menu's pilot as it was
  // F: its mod gone: the original Instant Action, no start again.
  fs::rename(dir + "/wd/mods/hud", dir + "/wd/hud away", ec);
  const std::string f = run({"--click-at", "60,210@120"}, "f");
  std::printf("  F: stayed the original %d\n", f.find("starting again") == none);
  EXPECT(f.find("starting again") == none && f.find("mw3: entry") == none && f.find("mw3: closed, result 0") != none);
  // G: a ticked mod's own map (ia_world=; the c1 world's files linked, as mod_world_plays_in_instant_action_headless
  // builds it) is in the modded Instant Action's map list; then the MODS tab and ALL OFF: back out with the pilot's
  // name, the main menu's pilot of that name picked, the original's four maps.
  fs::rename(dir + "/wd/hud away", dir + "/wd/mods/hud", ec);
  fs::create_directories(dir + "/wd/mods/mymap/zbd/mymap", ec);
  for (fs::directory_iterator it(fs::path(MW3_GAME_DIR) / "zbd" / "c1", ec), end; !ec && it != end; it.increment(ec))
    fs::create_symlink(fs::absolute(it->path()), dir + "/wd/mods/mymap/zbd/mymap/" + it->path().filename().string(), ec);
  put("wd/mods/mymap/mod.txt", "name=My Map\nworld=mymap\nia_world=mymap My Map\nworld=c1\n");
  put("wd/mods/mymap/mymap.gs", "source c1.gs\n");
  put("wd/campaigns/ia/mods.txt", "mod=mymap\n");
  const std::string g = run({"--entry", "ia", "--entry-ia", "--entry-pilot", "a", "--click-at", "440,180@120", "--click-at", "120,63@160"}, "g");
  const size_t modded = g.find("mw3: Instant Action open, MODS: 1 on, 5 maps"), out = g.find("mw3: Instant Action's MODS: starting again plain, on Instant Action, pilot a");
  const size_t back = out == none ? none : g.find("mw3: Instant Action's pilot a: picked", out);
  std::printf("  G: the mod's map listed %d, out with the pilot %d, the original's maps %d\n", modded != none, back != none,
              back != none && g.find("mw3: Instant Action open, MODS: off, 4 maps", back) != none);
  EXPECT(modded != none && out != none && modded < out && back != none);
  EXPECT(back != none && g.find("mw3: Instant Action open, MODS: off, 4 maps", back) != none && g.find("mw3: entry", back) == none);
  fs::remove_all(dir, ec);
}

// Playtest W6 (dev 4's steps, the picture): Instant Action at 16:9, its MODS tab, BACK. The box's lines and the
// map and scenario bars are one image the wide layout stretches; the button's own looks kept the 640 one, and its
// refresh as the screen came back put it on, drawn at the 640 places (the labels stayed right). The screen logs the
// width its images show: the same after MODS > BACK as before, with no mods (the empty tick screen) and with one, and
// the screen alive after (the MODS tab's hover line).
TEST(sdl_program_instant_action_mods_back_keeps_its_wide_pictures) {
  namespace fs = std::filesystem;
  const size_t none = std::string::npos;
  for (const bool with_mod : {false, true}) {
    const std::string dir = std::string(MW3_TEST_TMP) + "/ia mods back";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir + "/wd", ec);
    if (with_mod) fs::create_directories(dir + "/wd/mods/hud", ec), std::ofstream(dir + "/wd/mods/hud/mod.txt") << "name=Green HUD\n";
    std::ofstream(dir + "/wd/settings.reg") << "Windows Registry Editor Version 5.00\n\n[HKEY_CURRENT_USER\\SOFTWARE\\MicroProse\\MechWarrior 3\\1.0]\n\"InGameVMode\"=dword:0000000b\n";
    const std::string log = dir + "/run.log";
    std::vector<std::string> args = {"--install", MW3_GAME_DIR, "-nofmv", "--write-dir", dir + "/wd", "--hidden", "--nosound", "--frame-ms", "33",
                                     "--seed", "1", "--frames", "460", "--window", "1280x720", "--wide-menus",
                                     "--click-at", "60,210@120", "--tap", "30@170", "--click-at", "633,320@200",  // INSTANT ACTION, pilot "a", ACCEPT
                                     "--click-at", "653,180@300", "--click-at", "708,405@340",                    // MODS, BACK
                                     "--hover-at", "653,180@400"};                                               // over MODS again
    int status = 0;
    EXPECT(waited(spawn_mw3(args, log), &status, 240) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::vector<std::string> pictures;
    for (size_t i = text.find("mw3: Instant Action's pictures: "); i != none; i = text.find("mw3: Instant Action's pictures: ", i + 1))
      pictures.push_back(text.substr(i, text.find('\n', i) - i));
    const size_t mods = text.find("mw3: Instant Action's MODS says: "), hover = mods == none ? none : text.find("mw3: Instant Action: hover: ", mods);
    std::printf("  %s: %zu picture lines (%s), MODS %d, back and alive %d\n", with_mod ? "a mod" : "no mods", pictures.size(),
                pictures.empty() ? "-" : pictures.back().c_str(), mods != none, hover != none);
    EXPECT(mods != none && hover != none);
    EXPECT(pictures.size() == 1);  // the same width through MODS > BACK
    EXPECT(with_mod || text.find("mw3: Instant Action's MODS says: No mods yet.") != none);
    fs::remove_all(dir, ec);
  }
}

// Pilots inside an entry (upgrades/mods/entry_pilots.h), by the mouse, as a
// player does it: a start into the game's own campaign entry shows the main
// menu's pilot on the pilot screen; nothing is brought until the player
// clicks its name; the click brings it (its file, into the entry) and lists
// its games; the main menu's pilot file is unchanged to the byte.
TEST(sdl_program_entry_pilot_brought_by_a_click_on_its_name) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/entry pilot click";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir + "/wd", ec);
  {  // the main menu's pilot, made as the game makes one
    const zutl::Mounts before = zutl::mounts();
    zutl::mounts() = zutl::Mounts{};
    zutl::set_write_dir(dir + "/wd");
    mech3::Pilot* p = mech3::create_pilot("Stepper");
    EXPECT(p && p->save());
    for (mech3::Pilot* q : mech3::pilots()) delete q;
    mech3::pilots().clear();
    mech3::current_pilot() = nullptr;
    zutl::mounts() = before;
  }
  auto bytes = [&](const std::string& rel) {
    std::ifstream f(dir + "/" + rel, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  const std::string main_pilot = bytes("wd/pilots/Stepper.mw3");
  EXPECT(!main_pilot.empty());
  auto run = [&](const std::vector<std::string>& extra, const char* name) {
    std::vector<std::string> args = {"--install", MW3_GAME_DIR, "-nofmv", "--write-dir", dir + "/wd", "--hidden", "--nosound",
                                     "--frame-ms", "33", "--seed", "1", "--frames", "300", "--entry", "mw3", "--entry-play"};
    args.insert(args.end(), extra.begin(), extra.end());
    const std::string log = dir + "/" + name + ".log";
    int status = 0;
    EXPECT(waited(spawn_mw3(args, log), &status, 240) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  const size_t none = std::string::npos;
  // No click: listed only, nothing brought.
  const std::string a = run({}, "a");
  EXPECT(a.find("brought into") == none && !fs::exists(dir + "/wd/campaigns/mw3/pilots/Stepper.mw3"));
  // A click on its name (the row's hit area is the name's own width).
  const std::string b = run({"--click-at", "95,135@200"}, "b");
  const size_t brought = b.find("mw3: pilot Stepper brought into mw3 from the main game (with its saved games"),
               listed = b.find("mw3: pilot Stepper picked on the pilot screen: 1 games listed");
  std::printf("  no click brought nothing %d; the click brought %d, its games listed %d\n", a.find("brought into") == none, brought != none, listed != none);
  EXPECT(brought != none && listed != none && brought < listed);
  EXPECT(fs::is_regular_file(dir + "/wd/campaigns/mw3/pilots/Stepper.mw3") && bytes("wd/pilots/Stepper.mw3") == main_pilot);
  fs::remove_all(dir, ec);
}

// One window from the find screen into the game: a plain mw3 start with no
// install found (MW3_FIND_INSTALL), an installed copy picked
// (MW3_LAUNCHER_PICK), hands its window over, its renderer freed, and the
// game claims it for its GPU device instead of opening a second window and
// shows a frame in it (--ready-file's line); then stopped.
TEST(sdl_program_launcher_window_goes_on_to_the_game) {
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher_play";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir + "/wd/music", ec);
  std::ofstream(dir + "/wd/music/track02.wav") << "x";  // music there: no first-start notes box (modal) before the window
  const std::string log = dir + "/play.log";
  setenv("MW3_FIND_INSTALL", "1", 1);
  setenv("MW3_LAUNCHER_PICK", MW3_GAME_DIR, 1);
  const pid_t pid = spawn_mw3({"--write-dir", dir + "/wd", "--window", "1280x960", "--nosound", "--no-import", "--ready-file", dir + "/ready"}, log);
  unsetenv("MW3_LAUNCHER_PICK");
  unsetenv("MW3_FIND_INSTALL");
  std::string text;
  for (int i = 0; i < 600 && pid > 0; ++i) {  // up to a minute for the game's first frame
    std::ifstream f(log);
    text.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (text.find("(the launcher told)") != std::string::npos || waitpid(pid, nullptr, WNOHANG) == pid) break;
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  if (pid > 0) kill(pid, SIGKILL), waitpid(pid, nullptr, 0);  // SDL makes SIGTERM a quit event a modal box ignores
  const bool handed = text.find("launcher: its window goes on to the game") != std::string::npos;
  const bool took = text.find("the game took the launcher's window") != std::string::npos;
  const bool shown = text.find("(the launcher told)") != std::string::npos && std::filesystem::exists(dir + "/ready");
  std::printf("setup into the game: handed %d, taken %d, a frame shown %d\n", handed, took, shown);
  if (!(handed && took && shown)) std::printf("%s\n", text.substr(text.size() > 1500 ? text.size() - 1500 : 0).c_str());
  EXPECT(handed && took && shown);
  EXPECT(text.find("the menu's sounds") == std::string::npos);  // --nosound: none
}

// mw3launcher starts the game as its own program (docs/launcher.md, The two
// programs): MECHWARRIOR 3 (--launcher-play) runs MW3_GAME_BIN, here a
// stand-in with the install and this start's options, as `script` says
// (it keeps its arguments; READY writes the ready file, DONE its end's
// mark, which it also writes when it reaches the script's end). The launcher ends at
// the game's first frame and leaves it running (2026-11-01); a game
// that ends first or is slow leaves it up. Hidden, without sound.
namespace {
struct LauncherRun {
  std::string log;
  std::vector<std::string> args;
  bool exited = false;      // the launcher's process ended, with 0
  bool game_alive = false;  // the stand-in had not finished when it did
  bool game_finished = false;  // and finished on its own after
};
// `env` set for the launcher's run only; `before` gets the test's folder
// (its write dir is <dir>/wd) to lay out files first.
LauncherRun run_launcher_with(const std::string& name, const std::string& script, const char* ready_ms = nullptr,
                              const std::vector<std::pair<std::string, std::string>>& env = {},
                              const std::function<void(const std::string&)>& before = nullptr, bool play = true) {
  LauncherRun out;
  const std::string dir = std::string(MW3_TEST_TMP) + "/" + name;
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir + "/wd", ec);
  if (before) before(dir);
  const std::string game = dir + "/mw3", done = dir + "/done";
  {
    std::ofstream sh(game);
    std::string body = script;
    for (size_t at; (at = body.find("READY")) != std::string::npos;)
      body.replace(at, 5, "while [ $# -gt 0 ]; do if [ \"$1\" = --ready-file ]; then : > \"$2\"; fi; shift; done");
    for (size_t at; (at = body.find("DONE")) != std::string::npos;) body.replace(at, 4, ": > \"" + done + "\"");
    for (size_t at; (at = body.find("STATUS")) != std::string::npos;)  // the game's status line, beside the ready file
      body.replace(at, 6, "R=; P=; for A in \"$@\"; do [ \"$P\" = --ready-file ] && R=$A; P=$A; done; "
                          "printf 'Importing your movies (first start only): 3 of 19...' > \"$R.status\"");
    sh << "#!/bin/sh\n" << kAsksAsMw3 << "printf '%s\\n' \"$@\" > \"" << dir << "/args.txt\"\n" << body << "\n: > \"" << done << "\"\n" << kVersionLine;
  }
  std::filesystem::permissions(game, std::filesystem::perms::owner_all, ec);
  setenv("MW3_GAME_BIN", game.c_str(), 1);
  if (ready_ms) setenv("MW3_LAUNCHER_READY_MS", ready_ms, 1);
  bool importer = false;
  for (const auto& [k, v] : env) setenv(k.c_str(), v.c_str(), 1), importer = importer || k == "MW3_IMPORTER";
  if (!importer) setenv("MW3_NO_IMPORT", "1", 1);  // no movie conversion in the launcher unless a stand-in is given
  std::vector<std::string> args = {"--write-dir", dir + "/wd", "--window", "640x480", "--nosound", "--hidden"};
  if (play) args.insert(args.begin() + 2, "--launcher-play");
  const pid_t pid = spawn_launcher(args, dir + "/launcher.log");
  for (const auto& [k, v] : env) unsetenv(k.c_str());
  unsetenv("MW3_NO_IMPORT");
  unsetenv("MW3_LAUNCHER_READY_MS");
  unsetenv("MW3_GAME_BIN");
  int status = 0;
  out.exited = waited(pid, &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0;
  out.game_alive = !std::filesystem::exists(done, ec);
  for (int i = 0; i < 100 && !std::filesystem::exists(done, ec); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
  out.game_finished = std::filesystem::exists(done, ec);
  std::ifstream f(dir + "/launcher.log");
  out.log.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  std::ifstream af(dir + "/args.txt");
  for (std::string l; std::getline(af, l);) out.args.push_back(l);
  return out;
}
bool has(const std::string& text, const char* what) { return text.find(what) != std::string::npos; }
// b6 piece 2 (2026-11-26): PLAY passes a game serving its setup no copy (the game finds its status's itself): started
// with options only, and `dir` the copy in use, as the panel shows it.
bool started_on(const LauncherRun& r, const std::string& dir) {
  return !r.args.empty() && r.args[0].rfind("--", 0) == 0 && has(r.log, ("launcher: Found MechWarrior 3 at " + dir + ".\n").c_str());
}
}  // namespace

TEST(sdl_program_launcher_starts_mw3_as_its_own_program) {
  // The first frame at once, then 3 s of play: the launcher has gone by then.
  const LauncherRun r = run_launcher_with("launcher_game", "READY\nsleep 3");
  std::printf("launcher -> game: %zu arguments; the launcher ended %d with the game still running %d, the game ended later %d\n",
              r.args.size(), r.exited, r.game_alive, r.game_finished);
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher_game";
  // No copy passed (b6 piece 2, 2026-11-26): the game finds the one its status shows itself.
  EXPECT(r.args.size() == 8 && r.args[0] == "--write-dir" && r.args[1] == dir + "/wd" && r.args[2] == "--window" &&
         r.args[3] == "640x480" && r.args[4] == "--nosound" && r.args[5] == "--hidden" && r.args[6] == "--ready-file");
  EXPECT(r.exited && r.game_alive && r.game_finished);
  EXPECT(has(r.log, "the game's first frame") && has(r.log, "the launcher closes") && !has(r.log, "MechWarrior 3 exited"));
}

// The mouse's settings across starts (2026-11-25: a player's settings stay as set): MOUSE SENSITIVITY, RAW MOUSE and
// INVERT MOUSE set on the real screens, each step its own program, the folder the usual one (MW3_USUAL_FOLDER).
// A: the menus' options, then a battle (Instant Action), left by the pause's QUIT. B: a new start, another pilot, the
// battle plays with A's. C: a third pilot, the pause's options changed, resumed, quit. D: both DEFAULT buttons of the
// controls screen ACCEPTed, then a battle with C's. E: a start and an end with nothing touched, by itself and through
// the launcher. After each, the two saved files hold them; CoreState::leave's 1.3 for the menus never reaches them.
// The folder starts with an older version's rawmouse=1, which the Mac ignores (its own key, rawmouse_mac=).
TEST(sdl_program_mouse_settings_stay_across_starts) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/mouse settings", wd = dir + "/usual";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(wd, ec);
  setenv("MW3_USUAL_FOLDER", wd.c_str(), 1);
  auto text_of = [&](const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::string t((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    t.erase(std::remove(t.begin(), t.end(), '\0'), t.end());  // settings.reg may be UTF-16
    return t;
  };
  auto saved = [&](const char* name) -> std::string {  // settings.reg's value
    const std::string t = text_of(wd + "/settings.reg"), key = std::string("\"") + name + "\"=hex:";
    const size_t at = t.find(key);
    return at == std::string::npos ? "" : t.substr(at + key.size(), 11);
  };
  auto click = [](int x, int y, int frame) {
    return std::vector<std::string>{"--click-at", std::to_string(x) + "," + std::to_string(y) + "@" + std::to_string(frame)};
  };
  auto tap = [](int dik, int frame) { return std::vector<std::string>{"--tap", std::to_string(dik) + "@" + std::to_string(frame)}; };
  using Steps = std::vector<std::vector<std::string>>;
  // Instant Action from the main menu at `at`: a new pilot of one letter, ACCEPT twice, LAUNCH; in the battle by at + 1000.
  auto battle = [&](Steps* v, int at, int letter) {
    v->insert(v->end(), {click(60, 210, at), tap(letter, at + 50), click(420, 320, at + 80), click(420, 320, at + 180), click(570, 435, at + 700)});
  };
  // The game options' rows: the slider pressed `pixel` along its bar, INVERT MOUSE and RAW MOUSE turned over, ACCEPT.
  auto set_rows = [&](Steps* v, int at, int pixel) {
    v->insert(v->end(), {click(250 + pixel, 369, at), click(338, 310, at + 30), click(331, 399, at + 60), click(425, 320, at + 100)});
  };
  auto run = [&](const char* name, int frames, const Steps& steps) {
    std::vector<std::string> args = {"--install", MW3_GAME_DIR, "-nofmv", "--hidden", "--nosound", "--no-import", "--frame-ms", "33",
                                     "--seed", "1", "--frames", std::to_string(frames)};
    for (const auto& st : steps) args.insert(args.end(), st.begin(), st.end());
    const std::string log = dir + "/" + name + ".log";
    int status = 0;
    EXPECT(waited(spawn_mw3(args, log), &status, 240) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    return text_of(log);
  };
  auto said = [](const std::string& log, const char* what) {  // the last mission line's
    const size_t at = log.rfind("mw3: mouse over the mission:");
    return at != std::string::npos && log.find(what, at) < log.find('\n', at);
  };
  const bool raw0 = zfix::kRawMouseDefault;
  const char* const raw_a = raw0 ? "raw mouse off" : "raw mouse on";
  const char* const raw_c = raw0 ? "raw mouse on" : "raw mouse off";
  const std::string key = zfix::kRawMouseKey;
  const std::string cfg_a = key + (raw0 ? "=0" : "=1"), cfg_c = key + (raw0 ? "=1" : "=0");
  auto files = [&](const char* what, const char* x, const char* y, const std::string& cfg) {
    const bool ok = saved("MouseAccelX") == x && saved("MouseAccelY") == y && has(text_of(wd + "/mw3.cfg"), cfg.c_str());
    std::printf("  %s: saved X %s Y %s, %s%s\n", what, saved("MouseAccelX").c_str(), saved("MouseAccelY").c_str(), cfg.c_str(), ok ? "" : " NOT AS SET");
    return ok;
  };
  const char *const kTenth = "cd,cc,cc,3d", *const kMinusTenth = "cd,cc,cc,bd", *const k24 = "9a,99,19,40";

  // An older version's file: ACCEPT saved rawmouse=1 for players who never chose it. The Mac starts from its
  // default, off, so A's turn sets it on (and B keeps it on); elsewhere rawmouse=1 is read, so A's turn sets it off.
  std::ofstream(wd + "/mw3.cfg") << "rawmouse=1\n";
  auto old_line_kept = [&] { return !zfix::kRawMouseMac || text_of(wd + "/mw3.cfg").find("\nrawmouse=1\n") != std::string::npos; };
  // A
  Steps a = {click(60, 360, 60)};
  set_rows(&a, 150, 2);
  battle(&a, 400, 30);
  a.insert(a.end(), {tap(1, 1400), click(133, 141, 1480)});
  const std::string la = run("a", 1700, a);
  EXPECT(said(la, "SENSITIVITY 0.10/-0.10") && said(la, raw_a));
  EXPECT(files("A, the menus' options", kTenth, kMinusTenth, cfg_a));
  // B
  Steps b;
  battle(&b, 120, 48);
  b.insert(b.end(), {tap(1, 1120), click(133, 141, 1200)});
  const std::string lb = run("b", 1400, b);
  EXPECT(said(lb, "SENSITIVITY 0.10/-0.10") && said(lb, raw_a));
  EXPECT(files("B, a new start, another pilot", kTenth, kMinusTenth, cfg_a));
  // C
  Steps c;
  battle(&c, 120, 46);
  c.insert(c.end(), {tap(1, 1120), click(133, 310, 1200)});  // the pause, OPTIONS
  set_rows(&c, 1300, 94);                                    // 2.4, not inverted, RAW MOUSE back
  c.insert(c.end(), {click(65, 57, 1500), tap(1, 1650), click(133, 141, 1730)});  // RESUME, the pause again, QUIT
  const std::string lc = run("c", 1900, c);
  const size_t first = lc.find("mw3: mouse over the mission:");  // into the pause: still A's
  EXPECT(first != std::string::npos && lc.find("SENSITIVITY 0.10/-0.10", first) < lc.find('\n', first));
  EXPECT(said(lc, "SENSITIVITY 2.40/2.40") && said(lc, raw_c));
  EXPECT(files("C, the pause's options", k24, k24, cfg_c));
  // D
  Steps d = {click(60, 360, 60), click(420, 140, 150), click(44, 441, 260), click(423, 340, 320),   // CONTROLS, MOUSE DEFAULT, ACCEPT
             click(420, 140, 440), click(200, 441, 550), click(423, 340, 610), click(493, 406, 730)};  // again, JOYSTICK DEFAULT; BACK
  battle(&d, 850, 32);
  d.insert(d.end(), {tap(1, 1850), click(133, 141, 1930)});
  const std::string ld = run("d", 2100, d);
  EXPECT(said(ld, "SENSITIVITY 2.40/2.40") && said(ld, raw_c));
  EXPECT(files("D, the controls' defaults", k24, k24, cfg_c));
  // E
  run("e", 200, {});
  EXPECT(files("E, nothing touched", k24, k24, cfg_c));
  const std::string game = dir + "/game.sh", elog = dir + "/launched.log", end = dir + "/launched.done";
  std::ofstream(game) << "#!/bin/sh\n" << kAsksAsMw3 << "\"" << MW3_BIN << "\" \"$@\" -nofmv --frame-ms 33 --frames 200 > \"" << elog << "\" 2>&1\n: > \"" << end << "\"\n" << kVersionLine;
  fs::permissions(game, fs::perms::owner_all, ec);
  setenv("MW3_GAME_BIN", game.c_str(), 1);
  setenv("MW3_NO_IMPORT", "1", 1);
  int status = 0;
  EXPECT(waited(spawn_launcher({"--hidden", "--nosound", "--window", "640x480", "--launcher-play"}, dir + "/launcher.log"), &status, 120));
  for (int i = 0; i < 300 && !fs::exists(end, ec); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
  unsetenv("MW3_GAME_BIN");
  unsetenv("MW3_NO_IMPORT");
  EXPECT(fs::exists(end, ec) && has(text_of(elog), "mw3: closed, result 0"));
  EXPECT(has(text_of(elog), ("write dir " + wd + "\n").c_str()));  // the folder a direct start used
  EXPECT(files("E, through the launcher", k24, k24, cfg_c));
  EXPECT(old_line_kept());  // the Mac leaves the old line as it was
  unsetenv("MW3_USUAL_FOLDER");
  fs::remove_all(dir, ec);
}

// In an AppImage the launcher waits for the game: its end would unmount what the game is running from (docs/linux.md,
// Packaging). Only its own AppImage's mount counts (own_appimage: /proc/self/exe inside $APPDIR, 2026-11-28), so on
// Linux the stand-in mount is the build folder, which holds the launcher and the stand-in game; elsewhere an APPIMAGE
// in the environment is never this program's, and the launcher closes at the game's first frame as usual. The image's
// folder is the test's own: the search reads the folder an AppImage is in, and at "/" it read the whole root (on the
// Mac /home is the automounter's; a stuck one hung the status, 2026-11-29).
TEST(sdl_program_launcher_waits_for_the_game_in_an_appimage) {
  const std::string image_dir = std::string(MW3_TEST_TMP) + "/launcher_game_image_dir";
  std::error_code ec;
  std::filesystem::create_directories(image_dir, ec);
  const std::string mount = std::filesystem::path(MW3_LAUNCHER_BIN).parent_path().string();
  const LauncherRun r = run_launcher_with("launcher_game_image", "READY\nsleep 2", nullptr,
                                          {{"APPIMAGE", image_dir + "/x.AppImage"}, {"APPDIR", mount}});
#if defined(__linux__)
  EXPECT(r.exited && !r.game_alive && r.game_finished);
  EXPECT(has(r.log, "the game's first frame") && has(r.log, "MechWarrior 3 exited (0)"));
#else
  EXPECT(r.exited && r.game_alive && r.game_finished);  // closed while the game ran on
  EXPECT(has(r.log, "the game's first frame") && !has(r.log, "MechWarrior 3 exited ("));
#endif
}

// The data folder elsewhere (docs/program.md): the three programs' starts with
// a pointer. The launcher's move, end to end, hidden.
TEST(sdl_program_data_folder_pointer_and_move) {
  const std::string dir = std::string(MW3_TEST_TMP) + "/data_folder_program";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  const std::string usual = dir + "/usual", gone = dir + "/gone/mine", to = dir + "/drive/mine";
  std::filesystem::create_directories(usual, ec);
  setenv("MW3_USUAL_FOLDER", usual.c_str(), 1);
  auto wait = [](pid_t pid) {
    int status = 0;
    return waited(pid, &status) && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  };
  auto text = [](const std::string& path) {
    std::ifstream in(path);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  };
  // A pointer to a missing drive: said, no fresh folder, not the usual one in its place.
  std::ofstream(usual + "/" + mech3::data_folder::kPointer) << gone << "\n";
  const std::string log = dir + "/out.log";
  EXPECT(wait(spawn_bin(MW3_BIN, {"--hidden", "--nosound"}, log)) == 1);
  EXPECT(has(text(log), "data folder is not there") && !std::filesystem::exists(dir + "/gone"));
  EXPECT(wait(spawn_launcher({"--hidden", "--nosound", "--window", "640x480"}, log)) == 1);
  EXPECT(!std::filesystem::exists(dir + "/gone") && !std::filesystem::exists(usual + "/mw3launcher.log"));
  // --write-dir wins over it.
  setenv("MW3_START_ONLY", "1", 1);
  const std::string named = dir + "/named";
  EXPECT(wait(spawn_bin(MW3_BIN, {"--hidden", "--nosound", "--write-dir", named}, log)) == 0);
  unsetenv("MW3_START_ONLY");
  EXPECT(std::filesystem::exists(named + "/mw3.log") && !std::filesystem::exists(dir + "/gone"));
  // No pointer, the launcher's move and its remove: the folder switched, the old copy gone.
  std::filesystem::remove(usual + "/" + mech3::data_folder::kPointer, ec);
  std::ofstream(usual + "/mw3.cfg") << "install=" << MW3_GAME_DIR << "\n";
  std::filesystem::create_directories(usual + "/pilots", ec);
  std::ofstream(usual + "/pilots/a.pil") << "pilot";
  setenv("MW3_LAUNCHER_MOVE_TO", to.c_str(), 1);
  setenv("MW3_LAUNCHER_MOVE_OLD", "remove", 1);
  setenv("MW3_LAUNCHER_FRAMES", "90", 1);
  EXPECT(wait(spawn_launcher({"--hidden", "--nosound", "--window", "640x480"}, log)) == 0);
  unsetenv("MW3_LAUNCHER_MOVE_TO");
  unsetenv("MW3_LAUNCHER_MOVE_OLD");
  unsetenv("MW3_LAUNCHER_FRAMES");
  EXPECT(text(usual + "/" + mech3::data_folder::kPointer) == to + "\n");
  EXPECT(text(to + "/pilots/a.pil") == "pilot" && !std::filesystem::exists(usual + "/pilots"));
  // The next launcher reads the pointer and passes the folder to the game.
  const std::string game = dir + "/game.sh", args = dir + "/args.txt";
  std::ofstream(game) << "#!/bin/sh\n" << kAsksAsMw3 << "echo \"$@\" > " << args << "\nexit 0\n" << kVersionLine;
  std::filesystem::permissions(game, std::filesystem::perms::owner_all, ec);
  setenv("MW3_GAME_BIN", game.c_str(), 1);
  setenv("MW3_NO_IMPORT", "1", 1);
  EXPECT(wait(spawn_launcher({"--hidden", "--nosound", "--window", "640x480", "--launcher-play"}, log)) == 0);
  unsetenv("MW3_GAME_BIN");
  unsetenv("MW3_NO_IMPORT");
  EXPECT(text(args).find("--write-dir " + to) != std::string::npos);
  EXPECT(std::filesystem::exists(to + "/mw3launcher.log"));
  unsetenv("MW3_USUAL_FOLDER");
}

TEST(sdl_program_launcher_stays_when_the_game_fails_or_is_slow) {
  // An error before any frame: the launcher up with its status line, until
  // the game's end (and, with --launcher-play, quits then).
  const LauncherRun bad = run_launcher_with("launcher_game_bad", "sleep 1\nDONE\nexit 3");
  std::printf("a failed start: the launcher saw the exit %d, stayed %d\n", has(bad.log, "MechWarrior 3 exited (3)"),
              !has(bad.log, "the launcher closes"));
  EXPECT(bad.exited && has(bad.log, "MechWarrior 3 exited (3)") && !has(bad.log, "the game's first frame"));
  // No frame within the wait (0.5 s here, 20 s in play): said, still up;
  // the frame after it closes the launcher all the same.
  const LauncherRun slow = run_launcher_with("launcher_game_slow", "sleep 2\nREADY\nsleep 2", "500");
  std::printf("a slow start: said %d, then closed at the first frame %d with the game running %d\n",
              has(slow.log, "no first frame from the game after"), has(slow.log, "the launcher closes"), slow.game_alive);
  EXPECT(slow.exited && slow.game_alive);
  EXPECT(has(slow.log, "no first frame from the game after") && has(slow.log, "the launcher closes"));
  // A game the launcher is still watching (it never saw a first frame) that ends by starting itself again as a
  // new process (Windows' restart, log_start.h's exit code): the game goes on, so the launcher closes without
  // a word of an error and does not come back.
  const LauncherRun again = run_launcher_with("launcher_game_again", "sleep 1\nDONE\nexit " + std::to_string(sdlfe::kStartedAgainExit));
  std::printf("a game that started itself again: said %d, no error %d\n", has(again.log, "started itself again"),
              !has(again.log, "exited (93)"));
  EXPECT(again.exited && has(again.log, "MechWarrior 3 started itself again") && has(again.log, "the launcher closes"));
  EXPECT(!has(again.log, "exited (93)") && !has(again.log, "closed with an error"));
}

// The launcher for v1.0 (2026-11-02; docs/launcher.md):
// the games and QUIT only; MECHWARRIOR 3 without its files opens the find
// screen (FIND THE GAME, BACK; no Setup, Search, Folder or Patch); a game
// found there starts at once, through the notes when the install lacks
// movies or music (their ADD FROM MY DISC), the notes' OK the start.
// Issue #10 (2026-11-23): the game installed on another drive (its card's folder, games_mw3=), mw3.cfg's install=
// still naming an older rebuild's copy (left on C:). The game folder's own install/ is used first; without one,
// the older copy is offered and copied in (MW3_LAUNCHER_GO presses INSTALL), never used in place or touched.
TEST(sdl_program_launcher_takes_the_game_folders_own_files_first) {
  namespace fs = std::filesystem;
  auto setup = [](bool own) {
    return [own](const std::string& d) {
      const std::string g = d + "/drive/MechWarrior 3";
      std::error_code ec;
      fs::create_directories(g, ec);
      std::ofstream(g + "/rebuild-game-folder.txt") << "# a game's folder\ngame=mw3\n";
      if (own) fs::create_directory_symlink(MW3_GAME_DIR, g + "/install", ec);
      // The older rebuild's copy: the game's files linked in, with the mark its copying left (mw3-install.txt).
      const std::string old = d + "/old/install";
      fs::create_directories(old, ec);
      for (const auto& e : fs::directory_iterator(MW3_GAME_DIR, ec))
        fs::create_symlink(e.path(), old + "/" + e.path().filename().string(), ec);
      std::ofstream(old + "/mw3-install.txt") << "x";
      std::ofstream(d + "/wd/mw3.cfg") << "install=" << old << "\ngames_mw3=" << g << "\n";
    };
  };
  const auto env = std::vector<std::pair<std::string, std::string>>{{"MW3_FIND_INSTALL", "1"}, {"MW3_LAUNCHER_GO", "1"},
                                                                  {"MW3_LAUNCHER_FRAMES", "1800"}};
  const LauncherRun a = run_launcher_with("launcher_own_files", "READY\nsleep 2", nullptr, env, setup(true));
  const std::string ga = std::string(MW3_TEST_TMP) + "/launcher_own_files/drive/MechWarrior 3";
  std::printf("own files: started with %s\n", a.args.empty() ? "-" : a.args[0].c_str());
  EXPECT(a.exited && started_on(a, fs::path(ga + "/install").make_preferred().string()));
  EXPECT(!has(a.log, "offered to copy them in") && !has(a.log, "copied from"));
  const LauncherRun b = run_launcher_with("launcher_own_files_old", "READY\nsleep 2", nullptr, env, setup(false));
  const std::string gb = std::string(MW3_TEST_TMP) + "/launcher_own_files_old/drive/MechWarrior 3";
  std::error_code ec;
  const std::string in_use = "Found MechWarrior 3 1.2 at " + fs::path(gb + "/install").make_preferred().string() + ".";
  std::printf("old copy only: offered %d, copied %d, in use after %d\n", has(b.log, "offered to copy them in"),
              has(b.log, "copied from"), has(b.log, in_use.c_str()));
  // The copy's notes (no music yet) end on the games, as a player's pick does (W13): nothing started.
  EXPECT(b.exited && has(b.log, "offered to copy them in") && has(b.log, "copied from") && has(b.log, in_use.c_str()));
  EXPECT(fs::exists(gb + "/install/mw3-install.txt", ec) && fs::is_directory(std::string(MW3_GAME_DIR) + "/zbd", ec));
  std::ifstream cfg(std::string(MW3_TEST_TMP) + "/launcher_own_files_old/wd/mw3.cfg");
  const std::string cfg_text((std::istreambuf_iterator<char>(cfg)), std::istreambuf_iterator<char>());
  EXPECT(cfg_text.find("install=" + gb + "/install") != std::string::npos);
}

TEST(sdl_program_launcher_finds_the_game_then_plays) {
  auto screen = [](const std::string& log, const char* line) { return log.find(line) != std::string::npos; };
  const auto none = std::vector<std::pair<std::string, std::string>>{{"MW3_FIND_INSTALL", "1"}, {"MW3_LAUNCHER_FRAMES", "20"}};
  // No install: the games, then the find screen; nothing started.
  const LauncherRun a = run_launcher_with("launcher_v1_none", "READY\nsleep 1", nullptr, none);
  std::printf("no install: main %d, find %d, game started %d\n", screen(a.log, "screen main: MECHWARRIOR 3, MECHWARRIOR 3 SETTINGS, PIRATE'S MOON, PIRATE'S MOON SETTINGS, MECHWARRIOR 1 ORIGINAL, MECHWARRIOR 1 ORIGINAL SETTINGS, MECHWARRIOR 1, MECHWARRIOR 1 SETTINGS, INCEPTION ORIGINAL, INCEPTION ORIGINAL SETTINGS, CHECK FOR UPDATES, QUIT\n"),
              screen(a.log, "screen find: FIND THE GAME, PICK A FILE, PICK A FOLDER, BACK\n"), !a.args.empty());
  EXPECT(a.exited && a.args.empty());
  EXPECT(screen(a.log, "screen main: MECHWARRIOR 3, MECHWARRIOR 3 SETTINGS, PIRATE'S MOON, PIRATE'S MOON SETTINGS, MECHWARRIOR 1 ORIGINAL, MECHWARRIOR 1 ORIGINAL SETTINGS, MECHWARRIOR 1, MECHWARRIOR 1 SETTINGS, INCEPTION ORIGINAL, INCEPTION ORIGINAL SETTINGS, CHECK FOR UPDATES, QUIT\n") && screen(a.log, "screen find: FIND THE GAME, PICK A FILE, PICK A FOLDER, BACK\n"));
  for (const char* gone : {"SETUP", "SEARCH AGAIN", "A FOLDER INSTEAD", "APPLY THE 1.2 PATCH", "POINT TO YOUR GAME",
                           "A DISC IMAGE OR DOWNLOAD", ", A FOLDER,", "THE DISC'S FOLDER"})
    EXPECT(!screen(a.log, gone));
  // Found (an installed copy picked, played where it is: 2026-11-28, was copied in), music there: straight
  // into the game.
  auto copied = [](const char* name) { return std::string(MW3_TEST_TMP) + "/" + name + "/wd/install"; };
  // An older rebuild's copy (the game's files linked in, its copying's mw3-install.txt): copied in, never read in place.
  auto rebuild_copy = [](const std::string& at) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::remove_all(at, ec);
    fs::create_directories(at, ec);
    for (const auto& e : fs::directory_iterator(MW3_GAME_DIR, ec)) fs::create_symlink(e.path(), at + "/" + e.path().filename().string(), ec);
    std::ofstream(at + "/mw3-install.txt") << "x";
    return at;
  };
  const auto pick = std::vector<std::pair<std::string, std::string>>{{"MW3_FIND_INSTALL", "1"}, {"MW3_LAUNCHER_PICK", MW3_GAME_DIR},
                                                                   {"MW3_LAUNCHER_FRAMES", "1800"}};
  const LauncherRun b = run_launcher_with("launcher_v1_music", "READY\nsleep 2", nullptr, pick, [](const std::string& d) {
    std::filesystem::create_directories(d + "/wd/music");
    std::ofstream(d + "/wd/music/track02.wav") << "x";
  });
  EXPECT(b.exited && started_on(b, MW3_GAME_DIR) && screen(b.log, "the game's first frame"));
  EXPECT(!screen(b.log, "copied from") && !std::filesystem::exists(copied("launcher_v1_music")));
  EXPECT(!screen(b.log, "screen notes:"));
  // The game's own folder (2026-11-22; picked at its card's first DOWNLOAD since CHANGE FOLDER left the find screen
  // 2026-11-28, MW3_LAUNCHER_FILES_TO standing in): a folder holding someone's file gets a "MechWarrior 3" folder of
  // the game's own inside it, a copy made there (an older rebuild's), its mark, the user folder's mw3.cfg naming it;
  // someone's file untouched. A "MechWarrior 3" folder that is not ours: refused.
  {
    namespace fs = std::filesystem;
    const std::string to = std::string(MW3_TEST_TMP) + "/launcher_v1_to_drive", game = to + "/MechWarrior 3";
    std::error_code ec;
    fs::remove_all(to, ec);
    fs::create_directories(to, ec);
    std::ofstream(to + "/someone.txt") << "theirs";
    auto into = pick;
    into[1].second = rebuild_copy(std::string(MW3_TEST_TMP) + "/launcher_v1_old_copy");  // MW3_LAUNCHER_PICK
    into.push_back({"MW3_LAUNCHER_FILES_TO", to});
    const LauncherRun e = run_launcher_with("launcher_v1_to", "READY\nsleep 2", nullptr, into, [](const std::string& d) {
      std::filesystem::create_directories(d + "/wd/music");
      std::ofstream(d + "/wd/music/track02.wav") << "x";
    });
    std::ifstream cfg(std::string(MW3_TEST_TMP) + "/launcher_v1_to/wd/mw3.cfg");
    const std::string cfg_text((std::istreambuf_iterator<char>(cfg)), std::istreambuf_iterator<char>());
    std::printf("game folder: started from %s, marked %d, cfg %d\n", e.args.empty() ? "-" : e.args[0].c_str(),
                fs::exists(game + "/rebuild-game-folder.txt", ec), cfg_text.find("install=" + game + "/install") != std::string::npos);
    EXPECT(e.exited && started_on(e, game + "/install") && screen(e.log, "the game's first frame"));
    EXPECT(fs::exists(game + "/install/mw3-install.txt", ec) && fs::exists(game + "/rebuild-game-folder.txt", ec));
    EXPECT(cfg_text.find("install=" + game + "/install") != std::string::npos);
    EXPECT(!fs::exists(std::string(MW3_TEST_TMP) + "/launcher_v1_to/wd/install", ec));  // nothing in the user folder
    std::ifstream theirs(to + "/someone.txt");
    std::string word;
    theirs >> word;
    EXPECT(word == "theirs");
    // Someone's own "MechWarrior 3" folder in the picked one: refused, nothing copied, nothing started.
    fs::remove_all(to, ec);
    fs::create_directories(game, ec);
    std::ofstream(game + "/notes.txt") << "theirs";
    auto refuse = into;
    refuse[2].second = "300";  // MW3_LAUNCHER_FRAMES
    const LauncherRun f = run_launcher_with("launcher_v1_to_theirs", "READY\nsleep 2", nullptr, refuse);
    EXPECT(f.exited && f.args.empty() && screen(f.log, "Nothing was copied") && !fs::exists(game + "/install", ec) &&
           fs::exists(game + "/notes.txt", ec) && !fs::exists(game + "/rebuild-game-folder.txt", ec));
    fs::remove_all(to, ec);
  }
  // Found, no music: the notes first (ADD FROM MY DISC, OK), their OK the start.
  const LauncherRun c = run_launcher_with("launcher_v1_notes", "READY\nsleep 2", nullptr, pick);
  EXPECT(c.exited && started_on(c, MW3_GAME_DIR) && screen(c.log, "the game's first frame"));
  EXPECT(screen(c.log, "screen notes: ADD FROM MY DISC, OK\n") && screen(c.log, "note: No music yet"));
  EXPECT(c.log.find("screen notes:") < c.log.find("the game's first frame"));
  // W13 (2026-11-12): a player's pick (no check's click on MECHWARRIOR 3 after it) ends on the games,
  // with nothing started, so Pirate's Moon can be added first; the notes' OK goes back to them too.
  auto stay = pick;
  stay.push_back({"MW3_LAUNCHER_NO_PLAY", "1"});
  // MW3_LAUNCHER_FRAMES: pick's own 1800, as the install takes them (its record of the files hashes all 700 MB) before
  // the notes and the games; then QUIT.
  const LauncherRun w = run_launcher_with("launcher_v1_w13_stays", "READY\nsleep 2", nullptr, stay);
  const size_t notes = w.log.find("screen notes:");
  const size_t main_after = notes == std::string::npos ? notes : w.log.find("screen main: MECHWARRIOR 3", notes);
  std::printf("W13: notes %d, the games after them %d, started %d\n", notes != std::string::npos, main_after != std::string::npos,
              !w.args.empty());
  EXPECT(w.exited && w.args.empty() && !screen(w.log, "the game's first frame"));
  EXPECT(notes != std::string::npos && main_after != std::string::npos);
  // A CD-type install (its video folder empty, the movies left on the disc):
  // the notes say both are missing.
  const std::string cd = std::string(MW3_TEST_TMP) + "/launcher_v1_cd_install";
  std::error_code ec;
  std::filesystem::remove_all(cd, ec);
  std::filesystem::create_directories(cd + "/video", ec);
  std::filesystem::create_directory_symlink(std::string(MW3_GAME_DIR) + "/zbd", cd + "/zbd", ec);
  const auto pick_cd = std::vector<std::pair<std::string, std::string>>{{"MW3_FIND_INSTALL", "1"}, {"MW3_LAUNCHER_PICK", cd},
                                                                      {"MW3_LAUNCHER_FRAMES", "1800"}};
  const LauncherRun d = run_launcher_with("launcher_v1_cd", "READY\nsleep 2", nullptr, pick_cd);
  std::printf("a CD-type install: notes %d, both missing %d, started %d\n", screen(d.log, "screen notes: ADD FROM MY DISC, OK\n"),
              screen(d.log, "no movies (they stayed on the CD) and no music"), !d.args.empty());
  EXPECT(d.exited && started_on(d, cd));  // played where it is, as any installed copy
  EXPECT(screen(d.log, "screen notes: ADD FROM MY DISC, OK\n") && screen(d.log, "no movies (they stayed on the CD) and no music"));
  std::filesystem::remove_all(cd, ec);
}

// A game with a newer release splits its card's button (2026-11-22: "the main button can be play, and there
// can be a divider on the end"): PLAY, then that game's UPDATE as the next button, its end. Pirate's Moon and MW1
// Remake installed older, their releases newer.
TEST(sdl_program_launcher_splits_play_with_its_update) {
  const auto lay = [](const std::string& d) {
    namespace fs = std::filesystem;
    for (const auto& [key, prog, tag] : {std::tuple<std::string, std::string, std::string>{"pm", "mw3pm", "pm-v1.2.3"},
                                        {"mw1", "mw1", "mw1-v1.0.7"}}) {
      fs::create_directories(d + "/games/" + key);
      std::ofstream(d + "/games/" + key + "/" + prog) << "#!/bin/sh\nexit 0\n";
      fs::permissions(d + "/games/" + key + "/" + prog, fs::perms::owner_all);
      std::ofstream(d + "/games/" + key + "/rebuild-game.txt") << "# x\ngame=" << key << "\ntag=" << tag << "\nfile=x\nsha256=x\nfrom=github\n";
    }
    fs::create_directories(d + "/api");
    fs::create_directories(d + "/wd/music");  // music there: no notes screen before the cards
    std::ofstream(d + "/wd/music/track02.wav") << "x";
#if defined(__APPLE__)
    const std::string tail = "-mac.dmg";
#else
    const std::string tail = "-x86_64.AppImage";
#endif
    for (const auto& [repo, tag, stem] : {std::tuple<std::string, std::string, std::string>{"mech3-pm-re", "pm-v1.2.5", "PM-Rebuild-"},
                                         {"mech1-remake-re", "mw1-v1.0.9", "MW1-Remake-"}})
      std::ofstream(d + "/api/" + repo + ".json") << "[{\"tag_name\": \"" << tag << "\", \"draft\": false, \"prerelease\": false, \"body\": \"x\", "
                                                  << "\"assets\": [{\"name\": \"" << stem << tag << tail << "\", \"size\": 1000, \"browser_download_url\": \"file://" << d
                                                  << "/x\"}, {\"name\": \"SHA256SUMS\", \"size\": 10, \"browser_download_url\": \"file://" << d << "/s\"}]}]";
  };
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher_split";
  const LauncherRun r = run_launcher_with("launcher_split", "exit 0", nullptr,
                                          {{"MW3_GAMES_API", "file://" + dir + "/api/{repo}.json"}, {"MW3_GAMES_DIR", dir + "/games"},
                                           {"MW3_LAUNCHER_FRAMES", "240"}},
                                          lay, false);
  const size_t at = r.log.rfind("screen main: ");
  const std::string line = at == std::string::npos ? std::string() : r.log.substr(at, r.log.find('\n', at) - at);
  std::printf("split: %s\n", line.c_str());
  EXPECT(line.find("PIRATE'S MOON, PIRATE'S MOON UPDATE, ") != std::string::npos);
  EXPECT(line.find("PIRATE'S MOON UPDATE, PIRATE'S MOON SETTINGS, MECHWARRIOR 1 ORIGINAL, MECHWARRIOR 1 ORIGINAL SETTINGS, MECHWARRIOR 1, MECHWARRIOR 1 UPDATE, MECHWARRIOR 1 SETTINGS, ") != std::string::npos);
  EXPECT(line.find("MECHWARRIOR 3 UPDATE") == std::string::npos);  // beside this program: no update of its own
}

// CHECK FOR UPDATES on a launcher left open (2026-11-24): everything asked again in place. The launcher's and Pirate's
// Moon's lists have nothing new at the start, then (before the press) something: the start finds nothing, the button finds both, the panel gets its UPDATE, and the box offers the launcher or all of it. UPDATE ALL
// takes the games first (here a download that is not there: it stops, the launcher not touched).
TEST(sdl_program_launcher_rechecks_while_open) {
  namespace fs = std::filesystem;
  std::error_code ec;
#if defined(__APPLE__)
  const std::string tail = "-mac.dmg";
#else
  const std::string tail = "-x86_64.AppImage";
#endif
  auto rel = [&](const std::string& tag, const std::string& stem) {
    return "[{\"tag_name\": \"" + tag + "\", \"draft\": false, \"prerelease\": false, \"body\": \"x\", \"assets\": [{\"name\": \"" + stem + tail +
           "\", \"size\": 1000, \"browser_download_url\": \"file:///nowhere/x\"}, {\"name\": \"SHA256SUMS\", \"size\": 10, \"browser_download_url\": \"file:///nowhere/s\"}]}]";
  };
  struct Case {
    const char* name;
    bool launcher, game, all;
  };
  for (const Case& c : {Case{"both", true, true, false}, Case{"all", true, true, true}, Case{"game", false, true, false}, Case{"none", false, false, false}}) {
    const std::string name = std::string("launcher_recheck_") + c.name, d = std::string(MW3_TEST_TMP) + "/" + name;
    std::vector<std::thread> feeds;
    std::vector<std::pair<std::string, std::string>> env = {{"MW3_GAMES_API", "file://" + d + "/api/{repo}.json"}, {"MW3_GAMES_DIR", d + "/games"},
                                                            {"MW3_UPDATE_API", "file://" + d + "/api/launcher.json"}, {"MW3_LAUNCHER_FRAMES", "400"},
                                                            {"MW3_LAUNCHER_FRAMES_HOLD", "checks"},  // the answers read below
                                                            {"MW3_LAUNCHER_NAV", "next,prev,prev,press"}, {"MW3_LAUNCHER_NAV_LATE", d + "/go"}};
    if (c.all) env.push_back({"MW3_LAUNCHER_UPDATE_ALL", "1"});
    const LauncherRun r = run_launcher_with(
        name, "exit 0", nullptr, env,
        [&](const std::string& dir) {
          fs::create_directories(dir + "/games/pm"), fs::create_directories(dir + "/api"), fs::create_directories(dir + "/wd/music");
          std::ofstream(dir + "/wd/music/track02.wav") << "x";
          std::ofstream(dir + "/games/pm/mw3pm") << "#!/bin/sh\nexit 0\n";
          fs::permissions(dir + "/games/pm/mw3pm", fs::perms::owner_all);
          std::ofstream(dir + "/games/pm/rebuild-game.txt") << "# x\ngame=pm\ntag=pm-v1.2.3\nfile=x\nsha256=x\nfrom=github\n";
          std::ofstream(dir + "/games/rebuild-games.txt") << "# x\n";
          for (const char* repo : {"mech3-re", "mech1-remake-re", "mech1-re", "inception-re", "inception-remake-re"}) std::ofstream(dir + "/api/" + repo + ".json") << "[]";
          std::ofstream(dir + "/api/mech3-pm-re.json") << rel("pm-v1.2.3", "PM-Rebuild-pm-v1.2.3");
          std::ofstream(dir + "/api/launcher.json") << rel("v0.0.1", "MW3-Rebuild-0.0.1");
          feeds.emplace_back([dir, c, rel] {  // once the start has had its answers: the new releases, then the press
            for (int i = 0; i < 400; ++i) {
              std::ifstream f(dir + "/launcher.log");
              const std::string log((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
              if (has(log, "Pirate's Moon 1.2.3 is the newest") && has(log, "update check at the start: ")) break;
              std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
            if (c.game) std::ofstream(dir + "/api/mech3-pm-re.json") << rel("pm-v1.2.5", "PM-Rebuild-pm-v1.2.5");
            if (c.launcher) std::ofstream(dir + "/api/launcher.json") << rel("v98.1.0", "MW3-Rebuild-98.1.0");
            std::ofstream(dir + "/go") << "x";
          });
        },
        false);
    for (std::thread& t : feeds) t.join();
    const size_t pressed = r.log.find("launcher: update check at the start");
    const std::string before = r.log.substr(0, std::min(pressed, r.log.size())), after = r.log.substr(std::min(pressed, r.log.size()));
    const size_t at = r.log.find("launcher: updates: ");
    std::printf("  %s: %s\n", c.name, at == std::string::npos ? "(nothing said)" : r.log.substr(at + 19, r.log.find('\n', at) - at - 19).c_str());
    EXPECT(r.exited && has(before, "launcher: ") && !has(before, "PIRATE'S MOON UPDATE") && has(after, "CHECK FOR UPDATES, QUIT\n"));
    EXPECT(has(after, "PIRATE'S MOON UPDATE, ") == c.game && has(after, "UPDATE AVAILABLE 98.1.0") == c.launcher);
    EXPECT(has(after, "launcher: updates: Ready to update: Pirate's Moon 1.2.5.\n") == c.game);
    EXPECT(has(after, "launcher: updates: Everything is up to date.\n") == (!c.game && !c.launcher));
    EXPECT(has(after, "UPDATE AVAILABLE 98.1.0, UPDATE ALL, UPDATE LAUNCHER, NOT NOW\n") == c.launcher);
    EXPECT(has(after, "screen work") == c.all && !has(r.log, "Downloaded and checked") && !has(after, "launcher: update: Could not"));
    if (c.all) {  // Pirate's Moon's failed download ended it, on the games, the launcher not asked for
      const size_t work = std::min(after.find("screen work"), after.size());  // none: the check below fails, the run goes on
      std::printf("    %s\n", after.substr(work, 600).c_str());
      EXPECT(work < after.size() && has(after.substr(work), "screen main: "));
    }
    if (!check::failures) fs::remove_all(d, ec);
  }
}

// GAME FILES' list (2026-11-24, docs/launcher.md, The copies on this computer): every copy found, the one in use
// first and marked, each with what the game would lack with it. MW3: mw3.cfg's 1.0 copy in use (it lacks the 1.2
// patch) and the development 1.2 copy found beside it. The games' own find screen's (b6): mw3's here, mw3pm's
// in sdl_pm_find_screen_lists_its_copy (the pm branch).
TEST(sdl_program_launcher_lists_the_copies) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher_copies";
  const fs::path mw10 = fs::path(MW3_GAME_DIR).parent_path() / "mw3-1.0";
  std::error_code ec;
  if (!fs::is_directory(mw10 / "zbd", ec)) {
    std::printf("launcher copies: no game/mw3-1.0: skipped\n");
    return;
  }
  fs::remove_all(dir, ec);
  fs::create_directories(dir + "/wd", ec);
  std::ofstream(dir + "/wd/mw3.cfg") << "install=" << mw10.string() << "\n";
  auto shot = [&](const char* bin, const std::string& wd, const char* screen) {
    const std::string log = dir + "/" + screen + ".log";
    const pid_t pid = spawn_find_screen(bin, {"--write-dir", wd, "--launcher-shot", dir + "/" + screen + ".bmp", "--launcher-screen", screen}, log);
    int status = 0;
    EXPECT(waited(pid, &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  const std::string mw3 = shot(MW3_BIN, dir + "/wd", "copies");
  const std::string in_use = "copy " + mw10.string() + ": 1.0, in use, missing ";
  std::printf("launcher copies: MW3 in use listed %d (the 1.2 patch %d), the other %d\n", has(mw3, in_use.c_str()),
              has(mw3, "the 1.2 patch\n"), has(mw3, ("copy " + std::string(MW3_GAME_DIR) + ": 1.2").c_str()));
  EXPECT(has(mw3, in_use.c_str()) && has(mw3, "the 1.2 patch\n"));
  EXPECT(has(mw3, ("copy " + std::string(MW3_GAME_DIR) + ": 1.2").c_str()));
  EXPECT(has(mw3, "screen copies: IN USE, COPY 2, PICK A FILE, PICK A FOLDER, BACK\n"));
  if (!check::failures) fs::remove_all(dir, ec);
}

// The launcher alone and an older MechWarrior 3 or Pirate's Moon (launcher split b6, docs/launcher-split.md): one whose
// program does not serve its setup ("setup": 1) has its files found, checked and copied in by itself, after its update;
// the launcher no longer does that. Untagged stand-ins of both (MW3's --status without "setup", PM's none): mw3.cfg's
// install= (a 1.0 copy, which a check would say lacks the 1.2 patch) and pm_install= taken unchecked, no notes, PLAY
// starting the game with that copy; GAME FILES, and PLAY with no copy named, say to update it (no repo asked here).
TEST(sdl_program_launcher_takes_older_games_unchecked) {
  namespace fs = std::filesystem;
  const fs::path mw10 = fs::path(MW3_GAME_DIR).parent_path() / "mw3-1.0", pm = fs::path(MW3_GAME_DIR).parent_path() / "pm";
  std::error_code ec;
  if (!fs::is_directory(mw10 / "zbd", ec) || !fs::is_regular_file(pm / "Mech3.exe", ec)) {
    std::printf("older games: no game/mw3-1.0 or game/pm: skipped\n");
    return;
  }
  auto older = [](const std::string& path, const std::string& body) {
    std::ofstream(path, std::ios::binary) << "#!/bin/sh\n" << body << "exit 0\n" << kVersionLine;
    fs::permissions(path, fs::perms::owner_all);
  };
  auto run = [&](const char* name, bool named, const std::string& nav, bool play) {
    const std::string d = std::string(MW3_TEST_TMP) + "/" + name;
    const std::vector<std::pair<std::string, std::string>> env = {
        {"MW3_GAME_BIN", d + "/older-mw3"}, {"MW3_PM_BIN", d + "/older-pm"}, {"MW3_PM_WRITE_DIR", d + "/pmwd"},
        {"MW3_LAUNCHER_FRAMES", "240"}, {"MW3_LAUNCHER_NAV", nav}};
    return run_launcher_with(name, "exit 0", nullptr, env, [&](const std::string& at) {
      older(at + "/older-mw3", "[ \"$1\" = --status ] && echo '{\"kit\": 1, \"game\": \"mech3\", \"version\": \"v1.5.0\", "
                               "\"files\": {\"state\": \"missing\"}}' && exit 0\nprintf '%s\\n' \"$@\" > '" + at + "/args.txt'\n");
      older(at + "/older-pm", "");
      if (named) std::ofstream(at + "/wd/mw3.cfg") << "install=" << mw10.string() << "\npm_install=" << pm.string() << "\n";
    }, play);
  };
  // Named: taken as they are; MW3's page's GAME FILES (its gear, then the page's first) says to update it.
  const LauncherRun a = run("launcher_older_a", true, "next,next,press,next,press", false);
  const bool took = has(a.log, ("MechWarrior 3 at " + mw10.string() + " (an older program: not checked)").c_str()) &&
                    has(a.log, ("Pirate's Moon at " + pm.string() + " (not checked here)").c_str());
  std::printf("older games: taken %d, notes %d, GAME FILES said %d\n", took, has(a.log, "launcher: note: "),
              has(a.log, "MechWarrior 3 does not set up its game files here: said"));
  EXPECT(a.exited && took && !has(a.log, "launcher: note: ") && !has(a.log, "the 1.2 patch") && !has(a.log, "Found MechWarrior 3 1.0"));
  EXPECT(has(a.log, "MechWarrior 3 does not set up its game files here: said") && !has(a.log, "screen setup"));
  // PLAY: the game started with that copy.
  const LauncherRun p = run("launcher_older_p", true, "", true);
  std::printf("older games: PLAY started with %s\n", p.args.empty() ? "nothing" : p.args.front().c_str());
  EXPECT(p.exited && !p.args.empty() && p.args.front() == mw10.string());
  // None named: PLAY says to update it, no find screen and nothing searched.
  const LauncherRun n = run("launcher_older_n", false, "next,press", false);
  EXPECT(n.exited && has(n.log, "no MechWarrior 3 install found") && has(n.log, "MechWarrior 3 does not set up its game files here: said"));
  EXPECT(!has(n.log, "screen setup") && !has(n.log, "copy "));
  // And Pirate's Moon's PLAY (MW3's PLAY and gear, then its PLAY): the same.
  const LauncherRun m = run("launcher_older_m", false, "next,next,next,press", false);
  EXPECT(m.exited && has(m.log, "no Pirate's Moon install found") && has(m.log, "Pirate's Moon does not set up its game files here: said"));
  if (!check::failures)
    for (const char* name : {"launcher_older_a", "launcher_older_p", "launcher_older_n", "launcher_older_m"})
      fs::remove_all(std::string(MW3_TEST_TMP) + "/" + name, ec);
}

// Copies installed without the launcher (2026-11-24, docs/launcher.md): Pirate's Moon's own record in its user folder
// links it at the start (a development build's never); its gear's page links another by hand, unlinks one (not
// linked again by itself) and uninstalls the launcher's copy, with its game files only when asked and only a folder
// our copying made (here the files are links to game/pm, which stays whole).
// INSTALL FROM A DOWNLOADED FILE's check (sdlfe::games::check_file, rekit's SHA-256 since b6): the file's sum, and
// the SHA256SUMS beside it matched, mismatched or missing.
TEST(sdl_games_check_file_reads_its_sums) {
  namespace fs = std::filesystem;
  using FC = sdlfe::games::FileCheck;
  const std::string dir = std::string(MW3_TEST_TMP) + "/games_check_file";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir, ec);
  const std::string file = dir + "/Game-x.zip", abc = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
  std::ofstream(file, std::ios::binary) << "abc";
  const FC none = sdlfe::games::check_file(file);
  EXPECT(none.kind == FC::kNoSums && none.sha256 == abc && none.words.find("no SHA256SUMS") != std::string::npos);
  std::ofstream(dir + "/SHA256SUMS") << abc << "  Game-x.zip\n";
  const FC ok = sdlfe::games::check_file(file);
  EXPECT(ok.kind == FC::kMatches && ok.sha256 == abc);
  std::ofstream(dir + "/SHA256SUMS") << std::string(64, '0') << "  Game-x.zip\n";
  EXPECT(sdlfe::games::check_file(file).kind == FC::kMismatch);
  std::ofstream(dir + "/SHA256SUMS") << abc << "  Other.zip\n";
  EXPECT(sdlfe::games::check_file(file).kind == FC::kNoSums);
  if (!check::failures) fs::remove_all(dir, ec);
}

TEST(sdl_program_launcher_links_and_uninstalls) {
  namespace fs = std::filesystem;
  const std::string pm_files = (fs::path(MW3_GAME_DIR).parent_path() / "pm").string();
  std::error_code ec;
  if (!fs::is_regular_file(pm_files + "/Mech3.exe", ec)) {
    std::printf("links: no game/pm: skipped\n");
    return;
  }
  auto fake = [](const std::string& path, const std::string& stamp) {
    fs::create_directories(fs::path(path).parent_path());
    std::ofstream(path, std::ios::binary) << "#!/bin/sh\nexit 0\n" << std::string(1, '\0') << "MW3-PROGRAM-" << "VERSION:" << stamp << std::string(1, '\0');
    fs::permissions(path, fs::perms::owner_all);
  };
  auto lay = [&](const std::string& d, const std::string& record, const std::string& cfg) {
    fs::create_directories(d + "/api"), fs::create_directories(d + "/games"), fs::create_directories(d + "/pmwd");
    fs::create_directories(d + "/wd/music");
    std::ofstream(d + "/wd/music/track02.wav") << "x";
    for (const char* repo : {"mech3-re", "mech3-pm-re", "mech1-remake-re", "mech1-re", "inception-re", "inception-remake-re"})
      std::ofstream(d + "/api/" + repo + ".json") << "[]";
    fake(d + "/elsewhere/mw3pm", "pm-v1.2.6"), fake(d + "/later/mw3pm", "pm-v1.2.7"), fake(d + "/dev/mw3pm", "pm-v1.2.7-3-gabc");
    if (!record.empty()) std::ofstream(d + "/pmwd/rebuild-program.txt") << "# x\ngame=pm\nprogram=" << d << record << "\nversion=x\n";
    fake(d + "/mw1home/mw1", "mw1-v1.1.0");  // MechWarrior 1 Remake's record, in BattleTech/MechWarrior 1 Remake beside MW3's
    fs::create_directories(d + "/usual/MechWarrior 1 Remake");
    std::ofstream(d + "/usual/MechWarrior 1 Remake/rebuild-program.txt") << "# x\ngame=mw1\nprogram=" << d << "/mw1home/mw1\nversion=x\n";
    fake(d + "/mw1rhome/mw1r", "mw1r-v1.0.0");  // MechWarrior 1 Rebuild's (2026-11-25)
    fs::create_directories(d + "/usual/MechWarrior 1 Rebuild");
    std::ofstream(d + "/usual/MechWarrior 1 Rebuild/rebuild-program.txt") << "# x\ngame=mw1r\nprogram=" << d << "/mw1rhome/mw1r\nversion=x\n";
    std::ofstream(d + "/wd/mw3.cfg") << cfg;
  };
  auto env = [](const std::string& d, const std::string& nav, const std::string& pick, bool asked = true) {
    std::vector<std::pair<std::string, std::string>> e = {{"MW3_GAMES_DIR", d + "/games"},
                                                          {"MW3_PM_WRITE_DIR", d + "/pmwd"}, {"MW3_USUAL_FOLDER", d + "/usual/MechWarrior 3"},
                                                          {"MW3_LAUNCHER_FRAMES", "240"}, {"MW3_LAUNCHER_NAV", nav}};
    if (!pick.empty()) e.push_back({"MW3_LAUNCHER_PICKER", "path:" + pick});
    if (asked) e.push_back({"MW3_GAMES_API", "file://" + d + "/api/{repo}.json"});  // else not set at all: no repo asked
    return e;
  };
  auto cfg = [](const std::string& d) {
    std::ifstream f(d + "/wd/mw3.cfg");
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  const std::string gear = "next,next,next,next,press";  // MW3's PLAY and gear, Pirate's Moon's PLAY, its gear
  // Its record: linked at the start; the gear's LINK ANOTHER COPY takes the newer one picked.
  const std::string a = std::string(MW3_TEST_TMP) + "/launcher_links_a";
  const LauncherRun ra = run_launcher_with("launcher_links_a", "exit 0", nullptr, env(a, gear + ",next,next,next,press", a + "/later"),
                                           [&](const std::string& d) { lay(d, "/elsewhere/mw3pm", ""); }, false);
  std::printf("links: found %d, page %d, picked %d\n", has(ra.log, "games: pm: found "), has(ra.log, "screen game: GAME FILES, UNLINK, LINK ANOTHER COPY, INSTALL FROM A DOWNLOADED FILE, BACK"),
              has(ra.log, ("link " + a + "/later: " + a + "/later/mw3pm pm-v1.2.7").c_str()));
  EXPECT(ra.exited && has(ra.log, ("games: pm: found " + a + "/elsewhere/mw3pm (its record), linked").c_str()));
  EXPECT(has(ra.log, ("games: mw1: found " + a + "/mw1home/mw1 (its record), linked").c_str()));
  EXPECT(has(ra.log, ("games: mw1r: found " + a + "/mw1rhome/mw1r (its record), linked").c_str()));
  EXPECT(has(ra.log, "PIRATE'S MOON, PIRATE'S MOON SETTINGS, ") && has(ra.log, "screen game: GAME FILES, UNLINK, LINK ANOTHER COPY, INSTALL FROM A DOWNLOADED FILE, BACK\n"));
  EXPECT(has(ra.log, ("games: pm: link " + a + "/later: " + a + "/later/mw3pm pm-v1.2.7").c_str()));
  EXPECT(has(cfg(a), ("link_pm=" + a + "/later/mw3pm").c_str()));
  // A development build's record links nothing; a pick that is not the game links nothing. No repo asked (as offline):
  // a game not here has its gear at once (while its repo is asked it waits, in case it is COMING SOON).
  const std::string b = std::string(MW3_TEST_TMP) + "/launcher_links_b";
  const LauncherRun rb = run_launcher_with("launcher_links_b", "exit 0", nullptr, env(b, "next,next,next,press,next,press", b + "/api/mech3-re.json", false),
                                           [&](const std::string& d) { lay(d, "/dev/mw3pm", ""); }, false);
  std::printf("links: development build %d, a wrong pick %d\n", has(rb.log, "games: pm: not installed"), has(rb.log, ": not this game"));
  EXPECT(rb.exited && has(rb.log, "games: pm: not installed") && has(rb.log, "screen game: LINK A COPY ALREADY INSTALLED, INSTALL FROM A DOWNLOADED FILE, BACK\n"));
  EXPECT(has(rb.log, "/api/mech3-re.json: not this game") && !has(cfg(b), "link_pm=/"));
  // An AppImage carries its version packed: it is asked (--status). The launcher in MW3 alone's hands that to its game.
  const std::string i = std::string(MW3_TEST_TMP) + "/launcher_links_i";
  const LauncherRun ri = run_launcher_with("launcher_links_i", "exit 0", nullptr, env(i, "", ""),
                                           [&](const std::string& d) {
                                             lay(d, "/elsewhere/PM.AppImage", "");
                                             std::ofstream(d + "/elsewhere/PM.AppImage")
                                                 << "#!/bin/sh\n[ \"$1\" = --status ] || exit 2\necho '{\"kit\": 1, \"game\": \"mech3-pm\", \"version\": "
                                                    "\"pm-v1.2.7\", \"files\": {\"state\": \"ready\"}}'\n";
                                             fs::permissions(d + "/elsewhere/PM.AppImage", fs::perms::owner_all);
                                           }, false);
  EXPECT(ri.exited && has(ri.log, ("games: pm: found " + i + "/elsewhere/PM.AppImage (its record), linked").c_str()));
  {
    const std::string game = i + "/game.sh", out = i + "/handed.txt";
    // Not kAsksAsMw3: this game records what it is handed, --status included (the launcher passes it on).
    std::ofstream(game) << "#!/bin/sh\n" << "echo \"$@\" > '" << out << "'\n" << kVersionLine;
    fs::permissions(game, fs::perms::owner_all);
    setenv("MW3_GAME_BIN", game.c_str(), 1);
    for (const char* args : {"--status", "/x/install --write-dir /x/wd --ready-file /x/r"}) {
      fs::remove(out, ec);
      const int rc = std::system(("'" + std::string(MW3_LAUNCHER_BIN) + "' " + args + " > /dev/null 2>&1").c_str());
      std::ifstream f(out);
      std::string line;
      std::getline(f, line);
      EXPECT(rc == 0 && line == args);
    }
    unsetenv("MW3_GAME_BIN");
  }
  // UNLINK: forgotten, and its record no longer links it.
  const std::string c = std::string(MW3_TEST_TMP) + "/launcher_links_c";
  const LauncherRun rc = run_launcher_with("launcher_links_c", "exit 0", nullptr, env(c, gear + ",next,next,press", ""),
                                           [&](const std::string& d) { lay(d, "/elsewhere/mw3pm", "link_pm=" + d + "/elsewhere/mw3pm\n"); }, false);
  std::printf("links: unlinked %d, kept %d\n", has(rc.log, "games: pm: unlinked "), fs::is_regular_file(c + "/elsewhere/mw3pm", ec));
  EXPECT(rc.exited && has(rc.log, ("games: pm: unlinked " + c + "/elsewhere/mw3pm").c_str()) && fs::is_regular_file(c + "/elsewhere/mw3pm", ec));
  EXPECT(has(cfg(c), ("unlinked_pm=" + c + "/elsewhere/mw3pm").c_str()) && !has(cfg(c), "link_pm=/"));
  EXPECT(has(rc.log.substr(rc.log.find("games: pm: unlinked ")), "games: pm: not installed"));
  // UNINSTALL, the program only: the launcher's copy goes, its game files stay.
  auto installed = [&](const std::string& d) {
    lay(d, "", "pm_install=" + d + "/pmwd/install\n");
    fs::remove(d + "/usual/MechWarrior 1 Remake/rebuild-program.txt");  // no MechWarrior 1 Remake here (it plays PM's files)
    fake(d + "/games/pm/mw3pm", "pm-v1.2.6");
    std::ofstream(d + "/games/pm/rebuild-game.txt") << "# x\ngame=pm\ntag=pm-v1.2.6\nfile=x\nsha256=x\nfrom=github\n";
    std::ofstream(d + "/games/rebuild-games.txt") << "# x\n";
    // A record naming the launcher's own copy (a 1.3.5 game it started): never linked as one installed without it.
    std::ofstream(d + "/pmwd/rebuild-program.txt") << "# x\ngame=pm\nprogram=" << d << "/games/pm/mw3pm\nversion=pm-v1.2.6\n";
    fs::create_directories(d + "/pmwd/install");  // the game files as our copying leaves them (links to game/pm here)
    for (const auto& e : fs::directory_iterator(pm_files)) fs::create_symlink(e.path(), d + "/pmwd/install/" + e.path().filename().string());
    std::ofstream(d + "/pmwd/install/mw3-install.txt") << "x\n";
  };
  const std::string e = std::string(MW3_TEST_TMP) + "/launcher_links_e";
  const LauncherRun re = run_launcher_with("launcher_links_e", "exit 0", nullptr, env(e, gear + ",next,next,press,next,press", ""), installed, false);
  std::printf("uninstall: confirm %d, done %d, program gone %d, files kept %d\n",
              has(re.log, "screen game: UNINSTALL, UNINSTALL AND REMOVE GAME FILES, KEEP IT"), has(re.log, "Pirate's Moon was uninstalled. "),
              !fs::exists(e + "/games/pm", ec), fs::is_regular_file(e + "/pmwd/install/mw3-install.txt", ec));
  EXPECT(re.exited && has(re.log, "screen game: GAME FILES, UNINSTALL, LINK A COPY ALREADY INSTALLED, INSTALL FROM A DOWNLOADED FILE, BACK\n"));
  EXPECT(has(re.log, "screen game: UNINSTALL, UNINSTALL AND REMOVE GAME FILES, KEEP IT\n") && has(re.log, "Pirate's Moon was uninstalled. "));
  EXPECT(!fs::exists(e + "/games/pm", ec) && !fs::exists(e + "/games/.pm.old", ec) && fs::is_regular_file(e + "/pmwd/install/mw3-install.txt", ec));
  // ... and with its game files: the folder of links goes, game/pm stays whole.
  const std::string f = std::string(MW3_TEST_TMP) + "/launcher_links_f";
  const LauncherRun rf = run_launcher_with("launcher_links_f", "exit 0", nullptr, env(f, gear + ",next,next,press,next,next,press", ""), installed, false);
  std::printf("uninstall with files: done %d, files gone %d, game/pm whole %d\n", has(rf.log, "uninstalled, with its game files"),
              !fs::exists(f + "/pmwd/install", ec), fs::is_regular_file(pm_files + "/Mech3.exe", ec));
  EXPECT(rf.exited && has(rf.log, "Pirate's Moon was uninstalled, with its game files.") && !fs::exists(f + "/games/pm", ec));
  EXPECT(!fs::exists(f + "/pmwd/install", ec) && !fs::exists(f + "/pmwd/.install.removing", ec) && fs::is_regular_file(pm_files + "/Mech3.exe", ec));
  EXPECT(!has(cfg(f), "pm_install=/"));
  EXPECT(!has(re.log, "games: pm: found") && has(re.log, "games: pm: installed pm-v1.2.6"));
  // One the player unlinked, still there, plays the same files: they are not offered.
  const std::string g = std::string(MW3_TEST_TMP) + "/launcher_links_g";
  const LauncherRun rg = run_launcher_with("launcher_links_g", "exit 0", nullptr, env(g, gear + ",next,next,press", ""),
                                           [&](const std::string& d) {
                                             installed(d);
                                             std::ofstream(d + "/wd/mw3.cfg", std::ios::app) << "unlinked_pm=" << d << "/elsewhere/mw3pm\n";
                                           }, false);
  EXPECT(rg.exited && has(rg.log, "screen game: UNINSTALL, KEEP IT\n"));
  // A linked copy uninstalled (2026-11-24): an AppImage goes to the trash (a check's here), its link with it, its game
  // files kept; KEEP IT keeps it all.
  for (const bool go : {true, false}) {
    const std::string h = std::string(MW3_TEST_TMP) + (go ? "/launcher_links_h" : "/launcher_links_k");
    const std::string app = h + "/elsewhere/PM.AppImage";
    auto e2 = env(h, gear + ",next,next,next,press," + (go ? "next,press" : "prev,press"), "");
    e2.push_back({"MW3_LAUNCHER_TRASH", h + "/trash"});
    const LauncherRun rh = run_launcher_with(go ? "launcher_links_h" : "launcher_links_k", "exit 0", nullptr, e2,
                                             [&](const std::string& d) {
                                               installed(d);
                                               fs::remove_all(d + "/games/pm"), fs::create_directories(d + "/trash");
                                               std::ofstream(app) << "#!/bin/sh\n[ \"$1\" = --status ] || exit 2\necho '{\"kit\": 1, \"game\": \"mech3-pm\", \"version\": "
                                                                     "\"pm-v1.2.7\", \"files\": {\"state\": \"ready\"}}'\n";
                                               fs::permissions(app, fs::perms::owner_all);
                                               std::ofstream(d + "/wd/mw3.cfg", std::ios::app) << "link_pm=" << app << "\n";
                                             }, false);
    std::printf("uninstall a linked copy: gone %d, in the trash %d\n", !fs::exists(app, ec), fs::exists(h + "/trash/PM.AppImage", ec));
    EXPECT(rh.exited && has(rh.log, "screen game: GAME FILES, UNLINK, UNINSTALL LINKED, LINK ANOTHER COPY, INSTALL FROM A DOWNLOADED FILE, BACK\n"));
    EXPECT(has(rh.log, "screen game: UNINSTALL, UNINSTALL AND REMOVE GAME FILES, KEEP IT\n") && fs::exists(h + "/pmwd/install/mw3-install.txt", ec));
    EXPECT(fs::exists(app, ec) == !go && fs::exists(h + "/trash/PM.AppImage", ec) == go && has(cfg(h), "link_pm=/") == !go);
    if (go) EXPECT(has(rh.log, "Pirate's Moon was uninstalled. ") && has(rh.log.substr(rh.log.find("screen game: UNINSTALL, ")), "games: pm: not installed"));
  }
  {  // how a copy would go: its whole package, its own uninstaller, or not from here
    using Rm = sdlfe::games::Removal;
    const auto kPm = upgrades::update::Game::kPm;
    const std::string w = std::string(MW3_TEST_TMP) + "/launcher_removal";
    fs::remove_all(w, ec);
    auto put = [&](const std::string& f) { fs::create_directories(fs::path(w + "/" + f).parent_path()), std::ofstream(w + "/" + f) << "x"; return w + "/" + f; };
#if defined(_WIN32)
    const std::string pm = "mw3pm.exe", mw3 = "mw3.exe";
#else
    const std::string pm = "mw3pm", mw3 = "mw3";
#endif
    const std::string in_app = put("P.app/Contents/MacOS/" + pm), loose = put("loose/" + pm), setup = put("setup/" + pm);
    const Rm a1 = sdlfe::games::removal_of(in_app, kPm);
    EXPECT(a1.how == Rm::kTrash && fs::path(a1.path).filename() == "P.app");
    put("P.app/Contents/MacOS/" + mw3);  // an older launcher's package: MechWarrior 3 in it too
    EXPECT(sdlfe::games::removal_of(in_app, kPm).how == Rm::kNone && has(sdlfe::games::removal_of(in_app, kPm).why, "MechWarrior 3"));
    put("loose/unins000.exe");  // no .dat: not a Setup's
    EXPECT(sdlfe::games::removal_of(loose, kPm).how == Rm::kNone && !sdlfe::games::removal_of(loose, kPm).why.empty());
    put("setup/unins000.exe"), put("setup/unins000.dat");
    const Rm a2 = sdlfe::games::removal_of(setup, kPm);
    EXPECT(a2.how == Rm::kSetup && fs::path(a2.path).filename() == "unins000.exe");
    put("setup/rebuild-game.txt");  // the launcher's own folder: its UNINSTALL's, not this
    EXPECT(sdlfe::games::removal_of(setup, kPm).how == Rm::kNone);
    std::string err;
    EXPECT(!sdlfe::games::remove_linked(setup, kPm, a2, &err) && fs::exists(setup, ec));  // asked again: not what it was
    if (!check::failures) fs::remove_all(w, ec);
  }
  // A program's record: a released build's only.
  const std::string r = std::string(MW3_TEST_TMP) + "/launcher_links_r", rec = r + "/rebuild-program.txt";
  fs::create_directories(r);
  sdlfe::games::record_self(r, upgrades::update::Game::kPm, "pm-v1.2.7-3-gabc");
  EXPECT(!fs::exists(rec, ec));
  sdlfe::games::record_self(r, upgrades::update::Game::kPm, "pm-v1.2.7");
  std::ifstream rf2(rec);
  const std::string said((std::istreambuf_iterator<char>(rf2)), std::istreambuf_iterator<char>());
  EXPECT(has(said, "game=pm\n") && has(said, ("program=" + sdlfe::games::self_path() + "\n").c_str()) && has(said, "version=pm-v1.2.7\n"));
}

// The panels (2026-11-24, docs/launcher.md): a game whose repo has no release says COMING SOON (MW1's ORIGINAL
// here), one whose repo has one offers DOWNLOAD (Inception Remake, its own panel once it has a release), and a game
// on the setup kit's contract beside the launcher (Inception Rebuild, a stand-in) shows its --status; its PLAY starts
// it plain.
TEST(sdl_program_launcher_family_cards) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher_families";
  const auto lay = [](const std::string& d) {
    fs::create_directories(d + "/api");
    fs::create_directories(d + "/games");
    fs::create_directories(d + "/wd/music");  // music there: no notes screen before the cards
    std::ofstream(d + "/wd/music/track02.wav") << "x";
#if defined(__APPLE__)
    const std::string tail = "-mac.dmg";
#else
    const std::string tail = "-x86_64.AppImage";
#endif
    for (const char* repo : {"mech3-pm-re", "mech1-remake-re", "mech1-re", "inception-re"}) std::ofstream(d + "/api/" + repo + ".json") << "[]";
    std::ofstream(d + "/api/inception-remake-re.json")
        << "[{\"tag_name\": \"chirm-v0.1.0\", \"draft\": false, \"prerelease\": false, \"body\": \"x\", \"assets\": [{\"name\": "
        << "\"CHI-Remake-chirm-v0.1.0" << tail << "\", \"size\": 1000, \"browser_download_url\": \"file://" << d << "/x\"}, "
        << "{\"name\": \"SHA256SUMS\", \"size\": 10, \"browser_download_url\": \"file://" << d << "/s\"}]}]";
    std::ofstream sh(d + "/chi");
    sh << "#!/bin/sh\nif [ \"$1\" = --status ]; then echo '{\"kit\": 1, \"game\": \"inception\", \"version\": \"0.1.0\", "
          "\"files\": {\"state\": \"ready\", \"where\": \"/games/chi\"}, \"first_run\": {\"pending\": []}, \"needs\": []}'; exit 0; fi\n"
       << "printf '%s\\n' \"$#\" > \"" << d << "/chi-ran\"\nexit 0\n";
    sh.close();
    fs::permissions(d + "/chi", fs::perms::owner_all);
  };
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir + "/wd", ec);
  lay(dir);
  // Drawn once (its repos asked first): each game's line.
  setenv("MW3_GAMES_API", ("file://" + dir + "/api/{repo}.json").c_str(), 1), setenv("MW3_GAMES_DIR", (dir + "/games").c_str(), 1);
  setenv("MW3_CHI_BIN", (dir + "/chi").c_str(), 1);
  const pid_t pid = spawn_launcher({"--write-dir", dir + "/wd", "--launcher-shot", dir + "/main.bmp", "--launcher-screen", "main"}, dir + "/shot.log");
  for (const char* v : {"MW3_GAMES_API", "MW3_GAMES_DIR", "MW3_CHI_BIN"}) unsetenv(v);
  int status = 0;
  EXPECT(waited(pid, &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
  std::ifstream sf(dir + "/shot.log");
  const std::string shot((std::istreambuf_iterator<char>(sf)), std::istreambuf_iterator<char>());
  auto entry = [&](const std::string& name) {
    const size_t at = shot.find("entry " + name + ": ");
    return at == std::string::npos ? std::string() : shot.substr(at, shot.find('\n', at) - at);
  };
  std::printf("families:\n  %s\n  %s\n  %s\n", entry("MECHWARRIOR 1 ORIGINAL").c_str(), entry("INCEPTION ORIGINAL").c_str(),
              entry("INCEPTION REMAKE").c_str());
  EXPECT(entry("MECHWARRIOR 1 ORIGINAL") == "entry MECHWARRIOR 1 ORIGINAL: Coming soon");
  EXPECT(entry("INCEPTION ORIGINAL") == "entry INCEPTION ORIGINAL: Ready \xc2\xb7 0.1.0: /games/chi");
  EXPECT(entry("INCEPTION REMAKE").rfind("entry INCEPTION REMAKE: Not installed: DOWNLOAD gets 0.1.0", 0) == 0);
  EXPECT(has(shot, "games: chi: status ready"));
  EXPECT(has(shot, "INCEPTION ORIGINAL, INCEPTION ORIGINAL SETTINGS, INCEPTION REMAKE, INCEPTION REMAKE SETTINGS, CHECK FOR UPDATES"));  // the remake's panel, its release out
  // Run: Inception's PLAY (MW3's PLAY, then it: the games with no release greyed and skipped) starts the stand-in
  // plain. (The remake's own panel comes when its repo answers, on a thread: the shot above checks it.)
  const LauncherRun r = run_launcher_with("launcher_families_run", "exit 0", nullptr,
                                          {{"MW3_GAMES_API", "file://" + dir + "/api/{repo}.json"}, {"MW3_GAMES_DIR", dir + "/games"},
                                           {"MW3_CHI_BIN", dir + "/chi"}, {"MW3_LAUNCHER_FRAMES", "240"},
                                           {"MW3_LAUNCHER_NAV", "next,next,next,press"}},  // MW3, its gear, Inception
                                          [&](const std::string& d) { fs::create_directories(d + "/wd/music"), std::ofstream(d + "/wd/music/track02.wav") << "x"; },
                                          false);
  std::ifstream ran(dir + "/chi-ran");
  std::string args;
  std::getline(ran, args);
  std::printf("  started %d with %s arguments\n", fs::exists(dir + "/chi-ran"), args.c_str());
  EXPECT(r.exited && has(r.log, "focus INCEPTION ORIGINAL\n") && has(r.log, "Inception Rebuild exited (0)"));
  EXPECT(args == "0");  // plain: its own setup opens when its game files are missing
}

// The games catalog fetched (b7, docs/launcher.md, The games catalog): a stand-in's catalog adds a game (its badge
// fetched beside it), flips Inception's remake to released and removes MechWarrior 1 Rebuild (not installed: gone)
// and Inception (installed: shown, and it still plays); an entry under another owner and one for a newer launcher
// left out. Then offline with that cache, and offline with none (the built-in catalog).
TEST(sdl_program_launcher_takes_a_fetched_catalog) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher_catalog";
  std::error_code ec;
  fs::remove_all(dir, ec);
  for (const char* d : {"/api", "/games", "/cat/art", "/wd/music", "/wd2/music"}) fs::create_directories(dir + d, ec);
  for (const char* w : {"/wd", "/wd2"}) std::ofstream(dir + w + "/music/track02.wav") << "x";
#if defined(__APPLE__)
  const std::string tail = "-mac.dmg";
#else
  const std::string tail = "-x86_64.AppImage";
#endif
  for (const char* repo : {"mech3-pm-re", "mech1-remake-re", "mech1-re", "inception-re", "inception-remake-re"}) std::ofstream(dir + "/api/" + repo + ".json") << "[]";
  std::ofstream(dir + "/api/battletech-re.json")
      << "[{\"tag_name\": \"btech-v0.1.0\", \"draft\": false, \"prerelease\": false, \"body\": \"x\", \"assets\": [{\"name\": "
      << "\"BT-btech-v0.1.0" << tail << "\", \"size\": 1000, \"browser_download_url\": \"file://" << dir << "/x\"}, "
      << "{\"name\": \"SHA256SUMS\", \"size\": 10, \"browser_download_url\": \"file://" << dir << "/s\"}]}]";
  fs::copy_file(std::string(MW3_ASSETS_FOR_TESTS) + "/launcher/badge_mw3.png", dir + "/cat/art/badge_bt.png", ec);
  auto entry = [](const std::string& key, const std::string& family, int order, const std::string& state, const std::string& name,
                  const std::string& title, const std::string& button, const std::string& repo, const std::string& prefix,
                  const std::string& program, const std::string& stem, const std::string& badge, const std::string& min = "1.5.2") {
    return "{\"key\": \"" + key + "\", \"family\": \"" + family + "\", \"order\": " + std::to_string(order) + ", \"state\": \"" + state +
           "\", \"name\": \"" + name + "\", \"title\": \"" + title + "\", \"heading\": \"" + title + "\", \"button\": \"" + button +
           "\", \"description\": \"A line.\", \"repo\": \"" + repo + "\", \"tag_prefix\": \"" + prefix + "\", \"program\": \"" + program +
           "\", \"assets\": {\"windows\": \"" + stem + "-{tag}-win64.zip\", \"mac\": \"" + stem + "-{tag}-mac.dmg\", \"linux\": \"" + stem +
           "-{tag}-x86_64.AppImage\"}, \"badge\": \"" + badge + "\", \"min_launcher\": \"" + min + "\"}";
  };
  std::ofstream(dir + "/cat/games.json")
      << "{\"catalog\": 1, \"revision\": 2, \"families\": [{\"key\": \"bt\", \"name\": \"BattleTech\", \"order\": 4}], \"games\": ["
      << entry("mw1r", "mw1", 3, "removed", "MechWarrior 1 Rebuild", "MECHWARRIOR 1: REVERSE ENGINEERED", "MECHWARRIOR 1 ORIGINAL", "mech1-re",
               "mw1r-v", "mw1r", "MW1-Rebuild", "badge_mw1o.png")
      << ", " << entry("chi", "inception", 5, "removed", "Inception Rebuild", "THE CRESCENT HAWK'S INCEPTION", "INCEPTION ORIGINAL",
                       "inception-re", "chi-v", "chi", "CHI-Rebuild", "badge_inception.png")
      << ", {\"panel_before_release\": false, " << entry("chirm", "inception", 6, "released", "Inception Remake", "INCEPTION REMAKE", "INCEPTION REMAKE",
                                                           "inception-remake-re", "chirm-v", "chirm", "CHI-Remake", "badge_inception.png").substr(1)
      << ", " << entry("btech", "bt", 7, "released", "BattleTech Rebuild", "BATTLETECH", "BATTLETECH", "battletech-re", "btech-v", "btech", "BT", "badge_bt.png")
      << ", " << entry("evil", "bt", 8, "released", "E", "E", "EVIL", "someoneelse/evil-re", "e-v", "e", "E", "badge_bt.png")
      << ", " << entry("future", "bt", 9, "released", "F", "F", "FUTURE", "future-re", "f-v", "f", "F", "badge_bt.png", "99.0.0") << "]}";
  {
    std::ofstream sh(dir + "/chi");
    sh << "#!/bin/sh\nif [ \"$1\" = --status ]; then echo '{\"kit\": 1, \"game\": \"inception\", \"version\": \"0.1.0\", "
          "\"files\": {\"state\": \"ready\", \"where\": \"/games/chi\"}, \"first_run\": {\"pending\": []}, \"needs\": []}'; exit 0; fi\n"
       << "printf '%s\\n' \"$#\" > \"" << dir << "/chi-ran\"\nexit 0\n";
  }
  fs::permissions(dir + "/chi", fs::perms::owner_all);
  auto read = [](const std::string& f) {
    std::ifstream in(f);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  };
  // The others' programs not taken from beside the launcher (a build folder may hold them).
  static const char* const kOthers[] = {"MW3_PM_BIN", "MW3_MW1_BIN", "MW3_MW1R_BIN", "MW3_CHIRM_BIN"};
  auto shot = [&](const std::string& wd, const std::string& url, const std::string& name) {
    setenv("MW3_GAMES_API", ("file://" + dir + "/api/{repo}.json").c_str(), 1), setenv("MW3_GAMES_DIR", (dir + "/games").c_str(), 1);
    setenv("MW3_CHI_BIN", (dir + "/chi").c_str(), 1), setenv("MW3_CATALOG_URL", url.c_str(), 1);
    for (const char* v : kOthers) setenv(v, "", 1);
    const pid_t pid = spawn_launcher({"--write-dir", wd, "--launcher-shot", dir + "/" + name + ".bmp", "--launcher-screen", "main"}, dir + "/" + name + ".log");
    for (const char* v : {"MW3_GAMES_API", "MW3_GAMES_DIR", "MW3_CHI_BIN", "MW3_CATALOG_URL"}) unsetenv(v);
    for (const char* v : kOthers) unsetenv(v);
    int status = 0;
    EXPECT(waited(pid, &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    return read(dir + "/" + name + ".log");
  };
  auto line = [](const std::string& log, const std::string& head) {
    const size_t at = log.find(head);
    return at == std::string::npos ? std::string() : log.substr(at, log.find('\n', at) - at);
  };
  const std::string fetched = shot(dir + "/wd", "file://" + dir + "/cat/games.json", "fetched");
  std::printf("fetched catalog:\n  %s\n  %s\n  %s\n  %s\n", line(fetched, "catalog: revision").c_str(), line(fetched, "entry BATTLETECH").c_str(),
              line(fetched, "entry INCEPTION ORIGINAL").c_str(), line(fetched, "entry INCEPTION REMAKE").c_str());
  EXPECT(has(fetched, "catalog: revision 2 cached") && has(fetched, "catalog: revision 2, fetched (7 games)"));
  EXPECT(has(fetched, "left out: games (evil): its repo someoneelse/evil-re is not under telltaleatheist"));
  EXPECT(has(fetched, "left out: games (future): it needs launcher 99.0.0 or newer"));
  EXPECT(line(fetched, "entry BATTLETECH").rfind("entry BATTLETECH: Not installed: DOWNLOAD gets 0.1.0", 0) == 0);
  EXPECT(line(fetched, "entry INCEPTION REMAKE") == "entry INCEPTION REMAKE: Coming soon");  // released in the catalog, its repo has none yet
  EXPECT(line(fetched, "entry INCEPTION ORIGINAL") == "entry INCEPTION ORIGINAL: Ready \xc2\xb7 0.1.0: /games/chi");
  const std::string main_screen = line(fetched, "screen main: ");
  std::printf("  %s\n", main_screen.c_str());
  EXPECT(has(main_screen, "INCEPTION ORIGINAL, INCEPTION ORIGINAL SETTINGS, INCEPTION REMAKE, BATTLETECH, BATTLETECH SETTINGS, CHECK FOR UPDATES"));
  EXPECT(!main_screen.empty() && !has(main_screen, "MECHWARRIOR 1 ORIGINAL"));  // removed, not installed: no panel
  EXPECT(fs::exists(dir + "/wd/catalog/games.json") && fs::exists(dir + "/wd/catalog/badge_bt.png"));
  EXPECT(!has(fetched, "not found\n"));  // its badge drawn from the cache
  // Offline with that cache: the same.
  const std::string cached = shot(dir + "/wd", "file://" + dir + "/missing.json", "cached");
  EXPECT(has(cached, "missing.json: ") && has(cached, "catalog: revision 2, fetched (7 games)") && line(cached, "screen main: ") == main_screen);
  // Offline with none: the built-in one, as before.
  const std::string none = shot(dir + "/wd2", "file://" + dir + "/missing.json", "builtin");
  std::printf("  offline, no cache: %s\n", line(none, "catalog: the built-in").c_str());
  std::printf("  %s\n", line(none, "screen main: ").c_str());
  EXPECT(has(none, "catalog: the built-in one (revision 1)") && has(line(none, "screen main: "), "MECHWARRIOR 1 ORIGINAL, MECHWARRIOR 1, INCEPTION ORIGINAL, INCEPTION ORIGINAL SETTINGS, CHECK FOR UPDATES"));
  EXPECT(!has(none, "BATTLETECH") && !has(line(none, "screen main: "), "INCEPTION REMAKE"));  // coming_soon, no release: no panel
  // Inception, removed but installed, still plays: its PLAY (MW3's PLAY, its gear, then Inception: the others greyed).
  const LauncherRun r = run_launcher_with("launcher_catalog_run", "exit 0", nullptr,
                                          {{"MW3_GAMES_API", "file://" + dir + "/api/{repo}.json"}, {"MW3_GAMES_DIR", dir + "/games"},
                                           {"MW3_CHI_BIN", dir + "/chi"}, {"MW3_CATALOG_URL", "file://" + dir + "/cat/games.json"},
                                           {"MW3_LAUNCHER_FRAMES", "240"}, {"MW3_LAUNCHER_NAV", "next,next,next,press"}, {"MW3_PM_BIN", ""},
                                           {"MW3_MW1_BIN", ""}, {"MW3_MW1R_BIN", ""}, {"MW3_CHIRM_BIN", ""}},
                                          [&](const std::string& d) { fs::create_directories(d + "/wd/music"), std::ofstream(d + "/wd/music/track02.wav") << "x"; },
                                          false);
  std::printf("  removed, installed: started %d\n", static_cast<int>(fs::exists(dir + "/chi-ran")));
  for (size_t at = 0; (at = r.log.find("focus ", at)) != std::string::npos; ++at) std::printf("    %s\n", r.log.substr(at, r.log.find('\n', at) - at).c_str());
  EXPECT(r.exited && has(r.log, "catalog: revision 2, fetched (7 games)") && has(r.log, "focus INCEPTION ORIGINAL\n") && has(r.log, "Inception Rebuild exited (0)"));
  if (!check::failures) fs::remove_all(dir, ec);
}

// A kit game that serves its setup (its status says `"setup": 1`; re-kit's rekit/sdl/setup_serve.h) has its game
// files found and copied in on the launcher's own screens; its own setup window never opens. A stand-in answers.
TEST(sdl_program_launcher_sets_a_kit_game_up) {
  namespace fs = std::filesystem;
  std::error_code ec;
  auto stand_in = [](const std::string& root, const char* found, const char* look, const char* key = "chi", const char* id = "inception") {
    std::error_code err;
    fs::remove_all(root, err);
    fs::create_directories(root + "/api"), fs::create_directories(root + "/games");
    for (const char* repo : {"mech3-re", "mech3-pm-re", "mech1-remake-re", "mech1-re", "inception-re", "inception-remake-re"})
      std::ofstream(root + "/api/" + repo + ".json") << "[]";
    std::ofstream sh(root + "/" + key);
    sh << "#!/bin/sh\nR='" << root << "'\necho \"$*\" >> \"$R/asked\"\n"
       << "case \"$1 $2\" in\n"
          "'--status ') NOTE=; if [ -f \"$R/done\" ]; then ST=ready; elif [ -f \"$R/searched\" ]; then ST=ready; NOTE='found by the search, not set up yet'; else ST=missing; fi\n"
          "  echo '{\"kit\": 1, \"game\": \"" << id << "\", \"version\": \"0.2.0\", \"files\": {\"state\": \"'$ST'\"}, \"first_run\": "
          "{\"pending\": []}, \"needs\": [], \"note\": \"'\"$NOTE\"'\", \"setup\": 1}';;\n"
          "'--setup --describe') echo '{\"done\": true, \"ok\": true, \"title\": \"T\", \"pick_words\": \"a download\", \"find_sub\": "
          "\"A download (.zip)\", \"find_words\": \"Show us your own copy.\"}';;\n"
          "'--setup --search') echo '{\"done\": true, \"ok\": true" << found << "}';;\n"
          "'--setup --look') echo 'a log line'; echo '{\"done\": false, \"at\": 500000, \"stage\": \"Looking\", \"message\": \"\"}'\n"
          "  echo '{\"done\": true, " << look << "}';;\n"
          "'--setup --install') echo '{\"done\": false, \"at\": 250000, \"stage\": \"Copying\", \"message\": \"x\"}'; : > \"$R/done\"\n"
          "  echo '{\"done\": true, \"ok\": true, \"where\": \"/user/install\", \"summary\": \"Inception is set up.\"}';;\n"
          "*) echo \"plain $#\" >> \"$R/started\";;\nesac\nexit 0\n";
    sh.close();
    fs::permissions(root + "/" + key, fs::perms::owner_all);
  };
  auto run = [](const std::string& root, const char* name, const std::string& nav, std::vector<std::pair<std::string, std::string>> more) {
    std::vector<std::pair<std::string, std::string>> env{{"MW3_GAMES_API", "file://" + root + "/api/{repo}.json"}, {"MW3_GAMES_DIR", root + "/games"},
                                                         {"MW3_LAUNCHER_FRAMES", "400"}, {"MW3_LAUNCHER_NAV", nav}};
    if (!std::filesystem::exists(root + "/games/chi")) env.push_back({"MW3_CHI_BIN", root + "/chi"});  // else the launcher's own copy
    for (auto& e : more) env.push_back(e);
    return run_launcher_with(name, "exit 0", nullptr, env, [](const std::string& d) {
      fs::create_directories(d + "/wd/music"), std::ofstream(d + "/wd/music/track02.wav") << "x";
    }, false);
  };
  auto read = [](const std::string& f) {
    std::ifstream in(f);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  };
  const std::string found = ", \"path\": \"/copy/CHI.zip\"", look = "\"ok\": true, \"words\": \"A download of Inception.\", \"into\": \"/user/install\"";
  // PLAY, FIND THE GAME (the first button): its search's find on the plate, INSTALL, then the game, plain.
  const std::string a = std::string(MW3_TEST_TMP) + "/launcher_kit_a";
  stand_in(a, found.c_str(), look.c_str());
  const LauncherRun r = run(a, "launcher_kit_a_run", "next,next,next,press,next,press", {{"MW3_LAUNCHER_GO", "1"}});
  const std::string asked = read(a + "/asked"), started = read(a + "/started");
  std::printf("kit setup: asked %d lines, started \"%s\"\n", static_cast<int>(std::count(asked.begin(), asked.end(), '\n')), started.c_str());
  EXPECT(r.exited && has(r.log, "screen find: FIND THE GAME, PICK A FILE, PICK A FOLDER, BACK") && has(r.log, "found plate: CHI.zip (A download of Inception.)"));
  EXPECT(has(r.log, "game files into /user/install") && has(r.log, "work: INSTALLING INCEPTION REBUILD") && has(r.log, "Inception is set up."));
  EXPECT(asked.find("--setup --search\n--setup --look /copy/CHI.zip\n--setup --install /copy/CHI.zip\n--status\n") != std::string::npos);
  EXPECT(started == "plain 0\n");
  // Nothing found: the picker, whose file goes to the game as it is (no folder taken for it); CHANGE FOLDER's folder asked for.
  const std::string b = std::string(MW3_TEST_TMP) + "/launcher_kit_b", to = b + "/drive";
  stand_in(b, "", look.c_str());
  fs::create_directories(to);
  std::ofstream(b + "/BTECH.EXE") << "x";
  const LauncherRun p = run(b, "launcher_kit_b_run", "next,next,next,press,next,press",
                            {{"MW3_LAUNCHER_GO", "1"}, {"MW3_LAUNCHER_PICKER", "path:" + b + "/BTECH.EXE"}, {"MW3_LAUNCHER_FILES_TO", to}});
  const std::string asked_b = read(b + "/asked");
  EXPECT(p.exited && has(p.log, "picker asked for") && has(asked_b, ("--setup --look " + b + "/BTECH.EXE\n").c_str()));
  EXPECT(has(asked_b, ("--setup --install " + b + "/BTECH.EXE --folder " + to + "\n").c_str()));  // empty: the game's as it is
  // Refused: why on the find screen; nothing installed or started.
  const std::string c = std::string(MW3_TEST_TMP) + "/launcher_kit_c";
  stand_in(c, found.c_str(), "\"ok\": false, \"summary\": \"No copy of it there.\"");
  const LauncherRun n = run(c, "launcher_kit_c_run", "next,next,next,press,next,press", {{"MW3_LAUNCHER_GO", "1"}});
  EXPECT(n.exited && has(n.log, "No copy of it there.") && !has(read(c + "/asked"), "--install") && read(c + "/started").empty());
  // Its files in already (2026-11-24): the gear's GAME FILES opens a picker, never the search, which finds the copy in
  // use and goes home; the pick, a .zip, is copied in. The same .zip given to LINK A COPY is game files too.
  const std::string in_use = ", \"path\": \"/user/install\"";
  std::string gone[2];
  int which = 0;
  for (const char* nav : {"next,next,next,next,press,next,press,next,press", "next,next,next,next,press,next,next,next,press"}) {
    const std::string e = gone[which] = std::string(MW3_TEST_TMP) + "/launcher_kit_ready" + std::to_string(which);
    stand_in(e, in_use.c_str(), look.c_str());
    std::ofstream(e + "/done") << "x";
    std::ofstream(e + "/CHI.zip") << "x";
    if (which == 1) {  // installed by the launcher: LINK A COPY is there
      fs::create_directories(e + "/games/chi");
      fs::rename(e + "/chi", e + "/games/chi/chi");
      std::ofstream(e + "/games/chi/rebuild-game.txt") << "# x\ngame=chi\ntag=chi-v1.0.0\nfile=x\nsha256=x\nfrom=github\n";
      std::ofstream(e + "/games/rebuild-games.txt") << "# x\n";
    }
    const LauncherRun g = run(e, ("launcher_kit_ready_run" + std::to_string(which)).c_str(), nav,
                              {{"MW3_LAUNCHER_GO", "1"}, {"MW3_LAUNCHER_PICKER", "path:" + e + "/CHI.zip"}});
    const std::string asked_e = read(e + "/asked");
    EXPECT(g.exited && has(g.log, which ? "screen game: GAME FILES, UNINSTALL, LINK A COPY ALREADY INSTALLED, INSTALL FROM A DOWNLOADED FILE, BACK\n" : "screen game: GAME FILES, BACK\n") && has(g.log, "screen find: PICK A FILE, PICK A FOLDER, BACK\n"));
    EXPECT(has(g.log, "the file picker asked for") && !has(asked_e, "--search") && has(asked_e, ("--setup --install " + e + "/CHI.zip\n").c_str()));
    EXPECT(has(g.log, "Inception is set up."));
    ++which;
  }
  // Found by its own search, not set up (2026-11-25): MechWarrior 1 Rebuild says ready with that note, and PLAY goes
  // through the launcher's screens all the same; set up after, it starts.
  const std::string s = std::string(MW3_TEST_TMP) + "/launcher_kit_searched";
  stand_in(s, found.c_str(), look.c_str(), "mw1r", "mech1");
  std::ofstream(s + "/searched") << "x";
  const LauncherRun q = run(s, "launcher_kit_searched_run", "next,next,next,press,next,press", {{"MW3_LAUNCHER_GO", "1"}, {"MW3_CHI_BIN", ""}, {"MW3_MW1R_BIN", s + "/mw1r"}});
  const std::string asked_s = read(s + "/asked"), started_s = read(s + "/started");
  std::printf("kit setup, found by its search: started \"%s\"\n%s", started_s.c_str(), asked_s.c_str());
  EXPECT(q.exited && has(q.log, "Game files found, not set up yet") && has(q.log, "screen find: FIND THE GAME, PICK A FILE, PICK A FOLDER, BACK"));
  EXPECT(has(q.log, "work: INSTALLING MECHWARRIOR 1 REBUILD") && has(asked_s, "--setup --install /copy/CHI.zip\n--status\n") && started_s == "plain 0\n");
  // A program is a game's own by its --status: Inception's is not MechWarrior 1 Rebuild's, whatever mw3.cfg says.
  const std::string w = std::string(MW3_TEST_TMP) + "/launcher_kit_wrong";
  stand_in(w, found.c_str(), look.c_str());
  for (const char* game : {"mw1r", "chi"}) {
    const LauncherRun l = run_launcher_with("launcher_kit_wrong_run", "exit 0", nullptr,
                                            {{"MW3_GAMES_API", "file://" + w + "/api/{repo}.json"}, {"MW3_GAMES_DIR", w + "/games"}, {"MW3_LAUNCHER_FRAMES", "60"}},
                                            [&](const std::string& d) {
                                              fs::create_directories(d + "/wd/music"), std::ofstream(d + "/wd/music/track02.wav") << "x";
                                              std::ofstream(d + "/wd/mw3.cfg") << "link_" << game << "=" << w << "/chi\n";
                                            }, false);
    const bool refused = has(l.log, ("the linked " + w + "/chi is gone or not this game's now").c_str());
    std::printf("kit setup: Inception linked as %s: refused %d\n", game, refused);
    EXPECT(l.exited && refused == !std::strcmp(game, "mw1r"));
  }
  for (const std::string& d : {a, b, c, gone[0], gone[1], s, w})
    if (!check::failures) fs::remove_all(d, ec);
}

// A present that does not wait for the display (macOS: a window not on screen) does not run away: 1.5.0 drew some 950
// frames a second behind a fullscreen game, and its drawables took tens of gigabytes. MW3_LAUNCHER_UNPACED stands in.
TEST(sdl_program_launcher_never_runs_away) {
  const LauncherRun r = run_launcher_with("launcher_unpaced", "exit 0", nullptr, {{"MW3_LAUNCHER_UNPACED", "1"}, {"MW3_LAUNCHER_FRAMES", "600"}},
                                          [](const std::string& d) {
                                            std::filesystem::create_directories(d + "/wd/music");
                                            std::ofstream(d + "/wd/music/track02.wav") << "x";
                                          }, false);
  const size_t at = r.log.find("600 frames, ");
  const double fps = at == std::string::npos ? -1 : std::atof(r.log.c_str() + at + 12);
  std::printf("unpaced: %.1f frames a second\n", fps);
  EXPECT(r.exited && fps > 10 && fps < 600);  // a tenth over the display's, at most a 500 Hz one's
}

// The movies converted in the launcher (a first start sat 44 s on
// "Starting MechWarrior 3..." while mw3 did it): a found install's AVIs go
// through the importer (here a stand-in, MW3_IMPORTER, as mw3import: its
// "progress K N name" lines, the .fmv files) on the work screen before the
// game starts; with them done, a later start goes straight in.
TEST(sdl_program_launcher_converts_the_movies_before_the_game) {
  auto seen = [](const std::string& log, const std::string& line) { return log.find(line) != std::string::npos; };
  const std::string root = std::string(MW3_TEST_TMP) + "/launcher_convert";
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
  std::filesystem::create_directories(root + "/cd/video", ec);
  std::filesystem::create_directory_symlink(std::string(MW3_GAME_DIR) + "/zbd", root + "/cd/zbd", ec);
  for (const char* m : {"/cd/video/C1.AVI", "/cd/video/INTRO.AVI"}) std::ofstream(root + m) << "x";
  const std::string importer = root + "/mw3import";
  {
    std::ofstream sh(importer);
    sh << "#!/bin/sh\nS=; W=\nwhile [ $# -gt 0 ]; do case \"$1\" in --install) S=$2; shift;; --write-dir) W=$2; shift;; esac; shift; done\n"
          "mkdir -p \"$W/video\"; echo progress 0 2; K=0\nfor F in \"$S\"/video/*.AVI; do N=$(basename \"$F\" .AVI | tr A-Z a-z); "
          ": > \"$W/video/$N.fmv\"; K=$((K+1)); echo progress $K 2 $N; done\n";
  }
  std::filesystem::permissions(importer, std::filesystem::perms::owner_all, ec);
  const auto env = std::vector<std::pair<std::string, std::string>>{{"MW3_FIND_INSTALL", "1"}, {"MW3_LAUNCHER_PICK", root + "/cd"},
                                                                  {"MW3_LAUNCHER_FRAMES", "1800"}, {"MW3_IMPORTER", importer}};
  auto music = [](const std::string& d) {
    std::filesystem::create_directories(d + "/wd/music");
    std::ofstream(d + "/wd/music/track02.wav") << "x";
  };
  const LauncherRun r = run_launcher_with("launcher_convert_run", "READY\nsleep 1", nullptr, env, music);
  const std::string wd = std::string(MW3_TEST_TMP) + "/launcher_convert_run/wd";
  std::printf("convert: work %d, both .fmv %d, before the game %d, started %d\n", seen(r.log, "work: CONVERTING THE MOVIES"),
              std::filesystem::exists(wd + "/video/c1.fmv") && std::filesystem::exists(wd + "/video/intro.fmv"),
              r.log.find("work: CONVERTING THE MOVIES") < r.log.find("the game's first frame"), !r.args.empty());
  EXPECT(r.exited && !r.args.empty() && seen(r.log, "work: CONVERTING THE MOVIES") && seen(r.log, "the game's first frame"));
  EXPECT(r.log.find("work: CONVERTING THE MOVIES") < r.log.find("the game's first frame"));
  EXPECT(std::filesystem::exists(wd + "/video/c1.fmv") && std::filesystem::exists(wd + "/video/intro.fmv"));
  // b4: through mw3's --setup --first-run movies, its stages as the launcher's own convert said them.
  EXPECT(seen(r.log, "games: mw3: --setup --first-run") && seen(r.log, "work stage: Converting the movies (2 of 2)\n") &&
         seen(r.log, "2 movies converted for this computer."));
  // Told not to (MW3_NO_IMPORT, as --no-import): the status's pending movies left alone, the game started.
  auto plain = env;
  plain.push_back({"MW3_NO_IMPORT", "1"});
  const LauncherRun n = run_launcher_with("launcher_convert_none", "READY\nsleep 1", nullptr, plain, music);
  const std::string nwd = std::string(MW3_TEST_TMP) + "/launcher_convert_none/wd";
  EXPECT(n.exited && !n.args.empty() && !seen(n.log, "work: CONVERTING THE MOVIES") && !seen(n.log, "--setup --first-run") &&
         !std::filesystem::exists(nwd + "/video/c1.fmv"));
  // The game files in a folder of the game's own (2026-11-22; MW3_LAUNCHER_FILES_TO standing in for its card's first
  // DOWNLOAD, the pick an older rebuild's copy so it is copied there): the converted movies there too, beside
  // install/, none in the user folder; the music looked for there as well (a track there: no notes).
  std::ofstream(root + "/cd/mw3-install.txt") << "x";
  const std::string to = root + "/drive", game = to + "/MechWarrior 3";
  auto into = env;
  into.push_back({"MW3_LAUNCHER_FILES_TO", to});
  const LauncherRun g = run_launcher_with("launcher_convert_to", "READY\nsleep 1", nullptr, into, [game](const std::string&) {
    std::filesystem::create_directories(game + "/music");  // the game's folder as its card's INSTALL left it: ours, marked
    std::ofstream(game + "/rebuild-games.txt") << "# x\n";
    std::ofstream(game + "/rebuild-game-folder.txt") << "# x\ngame=mw3\n";
    std::ofstream(game + "/music/track02.wav") << "x";
  });
  const std::string wd2 = std::string(MW3_TEST_TMP) + "/launcher_convert_to/wd";
  std::printf("convert into the game's folder: .fmv there %d, none in the user folder %d, no music note %d\n",
              std::filesystem::exists(game + "/video/c1.fmv") && std::filesystem::exists(game + "/video/intro.fmv"),
              !std::filesystem::exists(wd2 + "/video", ec), !seen(g.log, "note: No music yet"));
  EXPECT(g.exited && !g.args.empty() && seen(g.log, "work: CONVERTING THE MOVIES") && seen(g.log, "the game's first frame"));
  EXPECT(std::filesystem::exists(game + "/video/c1.fmv") && std::filesystem::exists(game + "/video/intro.fmv"));
  EXPECT(!std::filesystem::exists(wd2 + "/video", ec) && !seen(g.log, "note: No music yet"));
  std::filesystem::remove_all(root, ec);
}

// The importer's progress as it comes (seen on Arch Linux, 1.1.1: "converting movies kinda gets
// stuck"): SDL's process pipes are non-blocking, and the reader took the first empty read for the
// end, then waited for the importer to finish with the bar where it stood and CANCEL deaf. A
// stand-in importer pausing between its lines: every line heard; a stop at the first movie kills
// it before the last is made.
TEST(sdl_importer_progress_is_followed_while_it_pauses) {
  const std::string root = std::string(MW3_TEST_TMP) + "/importer_pauses";
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
  std::filesystem::create_directories(root + "/cd/VIDEO", ec);
  std::filesystem::create_directories(root + "/wd", ec);
  for (const char* m : {"A.AVI", "B.AVI", "C.AVI"}) std::ofstream(root + "/cd/VIDEO/" + m) << "x";
  const std::string importer = root + "/mw3import";
  {
    std::ofstream sh(importer);
    sh << "#!/bin/sh\nS=; W=\nwhile [ $# -gt 0 ]; do case \"$1\" in --install) S=$2; shift;; --write-dir) W=$2; shift;; esac; shift; done\n"
          "mkdir -p \"$W/video\"; : > \"$W/stand-in-ran\"; sleep 0.3; echo progress 0 3; K=0\nfor N in a b c; do sleep 0.3; : > \"$W/video/$N.fmv\"; "
          "K=$((K+1)); echo progress $K 3 $N; done\n";
  }
  std::filesystem::permissions(importer, std::filesystem::perms::owner_all, ec);
  // In SDL's own environment: importer_path reads SDL_getenv, whose copy an earlier test in the same
  // process has already made (a setenv then goes unseen, and build/mw3import ran on the fake AVIs).
  SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "MW3_IMPORTER", importer.c_str(), true);
  std::vector<std::string> heard;
  EXPECT(sdlfe::movies_missing(root + "/cd", root + "/wd") == 3);
  const int all = sdlfe::run_importer(root + "/cd", root + "/wd", [&](int done, int total, const std::string& name) {
    heard.push_back(std::to_string(done) + "/" + std::to_string(total) + (name.empty() ? "" : " " + name));
    return true;
  });
  std::string said;
  for (const std::string& h : heard) said += (said.empty() ? "" : ", ") + h;
  std::printf("  the whole import: %d, heard %s\n", all, said.c_str());
  EXPECT(std::filesystem::exists(root + "/wd/stand-in-ran"));  // the stand-in, not a real mw3import
  EXPECT(all == 0 && heard == (std::vector<std::string>{"0/3", "1/3 a", "2/3 b", "3/3 c"}));
  EXPECT(sdlfe::movies_missing(root + "/cd", root + "/wd") == 0);
  std::filesystem::remove_all(root + "/wd/video", ec);
  heard.clear();
  const uint64_t t0 = SDL_GetTicks();
  const int stopped = sdlfe::run_importer(root + "/cd", root + "/wd", [&](int done, int, const std::string&) {
    heard.push_back(std::to_string(done));
    return done < 1;  // CANCEL as the first movie is done
  });
  const uint64_t took = SDL_GetTicks() - t0;
  const bool c_made = std::filesystem::exists(root + "/wd/video/c.fmv");
  std::printf("  stopped at the first: %d, heard %zu, %llu ms, the last made %d\n", stopped, heard.size(),
              static_cast<unsigned long long>(took), c_made);
  EXPECT(stopped == 1 && heard.size() == 2 && !c_made && took < 2000);  // (the stand-in shell's sleep holds the pipe a moment)
  SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "MW3_IMPORTER");
  std::filesystem::remove_all(root, ec);
}

// An install's VIDEO beside the converted movies' video on a case-sensitive disk (the install and
// the data in one folder): every case of the folder is read, by the launcher's count and by
// mw3import, so a movie left over after a stopped or failed run is still found (zutl::any_case
// took the exact "video", the converted ones, and the AVIs were never seen again).
// A compact original's movie (docs/compact.md): <name>.webm beside its .flac and .fmvh counts as one to convert until
// its .fmv is made, as an .avi does.
TEST(sdl_compact_movies_count_as_missing) {
  const std::string root = std::string(MW3_TEST_TMP) + "/compact_movies";
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
  std::filesystem::create_directories(root + "/video", ec);
  for (const char* m : {"c1.webm", "c1.flac", "c1.fmvh", "c2.webm", "c2.flac", "c2.fmvh"}) std::ofstream(root + "/video/" + m) << "x";
  EXPECT(sdlfe::movies_missing(root, root) == 2);
  std::ofstream(root + "/video/c1.fmv") << "x";
  EXPECT(sdlfe::movies_missing(root, root) == 1);
  std::filesystem::remove_all(root, ec);
}

TEST(sdl_movies_found_in_every_case_of_the_video_folder) {
  const char* cs = SDL_getenv("MW3_CASE_TMP");  // a case-sensitive folder (a disk image on the Mac)
  const std::string root = (cs ? std::string(cs) : std::string(MW3_TEST_TMP)) + "/video_cases";
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
  std::filesystem::create_directories(root + "/VIDEO", ec);
  std::filesystem::create_directories(root + "/video", ec);
  for (const char* m : {"A.AVI", "B.AVI"}) std::ofstream(root + "/VIDEO/" + m) << "not an avi";
  std::ofstream(root + "/video/a.fmv") << "x";
  const bool two = std::filesystem::exists(root + "/VIDEO/A.AVI") && std::filesystem::exists(root + "/video/a.fmv") &&
                   !std::filesystem::equivalent(root + "/VIDEO", root + "/video", ec);
  if (!two) {  // a case-insensitive disk (the Mac's usual): one folder, nothing to check
    std::printf("  this disk folds case: skipped\n");
    std::filesystem::remove_all(root, ec);
    return;
  }
  const int missing = sdlfe::movies_missing(root, root);
  std::printf("  folders %zu, missing %d\n", sdlfe::video_dirs(root).size(), missing);
  EXPECT(sdlfe::video_dirs(root).size() == 2 && missing == 1);
#ifdef MW3_IMPORT_BIN
  const std::string cmd = std::string(MW3_IMPORT_BIN) + " --install '" + root + "' --write-dir '" + root + "' --missing 2>/dev/null";
  std::string out;
  if (FILE* p = popen(cmd.c_str(), "r")) {
    char line[256];
    while (std::fgets(line, sizeof line, p)) out += line;
    pclose(p);
  }
  std::printf("  mw3import: %s", out.substr(0, out.find('\n') + 1).c_str());
  EXPECT(out.rfind("progress 0 1\n", 0) == 0);  // b alone (it fails to convert: not an AVI)
#endif
  std::filesystem::remove_all(root, ec);
}

// No Vulkan on Linux (a player on Arch, 1.1.1: the game's fatal box, "No supported SDL_GPU backend
// found!", until lib32-vulkan-intel brought the 64-bit driver along): the launcher, whose window needs
// no Vulkan, says what to install at its start and on PLAY, and never starts the game without it;
// TRY AGAIN checks again. MW3_VULKAN_CHECK answers for the checks (any system).
TEST(sdl_vulkan_help_names_the_packages) {
  const std::string none = sdlfe::vulkan_help(sdlfe::Vulkan::kOk);
  const std::string loader = sdlfe::vulkan_help(sdlfe::Vulkan::kNoLoader), driver = sdlfe::vulkan_help(sdlfe::Vulkan::kNoDriver);
  auto has = [](const std::string& t, const char* w) { return t.find(w) != std::string::npos; };
  EXPECT(none.empty());
  for (const std::string* t : {&loader, &driver})
    for (const char* w : {"64-bit", "not the lib32", "vulkan-icd-loader", "vulkan-intel", "vulkan-radeon", "nvidia-utils",
                          "libvulkan1", "mesa-vulkan-drivers", "vulkan-loader"})
      EXPECT(has(*t, w));
  EXPECT(has(loader, "no Vulkan library") && has(driver, "no Vulkan driver"));
  setenv("MW3_VULKAN_CHECK", "noloader", 1);
  EXPECT(sdlfe::vulkan_check() == sdlfe::Vulkan::kNoLoader);
  setenv("MW3_VULKAN_CHECK", "nodriver", 1);
  EXPECT(sdlfe::vulkan_check() == sdlfe::Vulkan::kNoDriver);
  unsetenv("MW3_VULKAN_CHECK");
#if !defined(__linux__)
  EXPECT(sdlfe::vulkan_check() == sdlfe::Vulkan::kOk);  // only Linux draws through Vulkan
#endif
}

TEST(sdl_program_launcher_says_what_vulkan_needs_and_holds_play) {
  auto count = [](const std::string& log, const std::string& w) {
    int n = 0;
    for (size_t at = 0; (at = log.find(w, at)) != std::string::npos; ++at) ++n;
    return n;
  };
  const auto env = std::vector<std::pair<std::string, std::string>>{
      {"MW3_VULKAN_CHECK", "nodriver"}, {"MW3_LAUNCHER_FRAMES", "60"}, {"MW3_LAUNCHER_NAV", "next,press"}};
  const LauncherRun r = run_launcher_with("launcher_vulkan", "READY\nsleep 1", nullptr, env);
  const int said = count(r.log, "needs Vulkan graphics"), again = count(r.log, "Vulkan checked again: still missing");
  std::printf("  said %d times, checked again %d, the game started %d, exited %d\n", said, again, !r.args.empty(), r.exited);
  EXPECT(r.exited && r.args.empty() && !r.game_finished);  // the game never started
  EXPECT(said >= 2 && again == 1);                           // at the start, on PLAY and on TRY AGAIN
}

// The system's picker blocks while it comes up (about a second on the Mac, 9 s
// seen on a cold start; docs/launcher.md, The picker's wait): the launcher
// shows a frame that says so first, then asks. MW3_LAUNCHER_PICKER=cancel
// answers the ask without a window; the frame at the ask is saved.
TEST(sdl_program_launcher_says_the_picker_is_opening_before_it_asks) {
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher_picker_notice";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir + "/wd", ec);
  const std::string shot = dir + "/ask.bmp";
  // INSTALL FROM A DOWNLOADED FILE pressed on the main screen (b5: before, the raw port's PLAY ORIGINAL asked for its
  // folder here); music there, so no first notes come before it.
  std::filesystem::create_directories(dir + "/wd/music", ec);
  std::ofstream(dir + "/wd/music/track02.wav") << "x";
  setenv("MW3_LAUNCHER_INSTALL_FILE", "1", 1);
  setenv("MW3_GAMES_DIR", (dir + "/games").c_str(), 1);  // never this computer's own games folder
  setenv("MW3_LAUNCHER_PICKER", "cancel", 1);
  setenv("MW3_LAUNCHER_PICKER_SHOT", shot.c_str(), 1);
  setenv("MW3_LAUNCHER_FRAMES", "20", 1);
  const pid_t pid = spawn_launcher({"--write-dir", dir + "/wd", "--window", "640x480", "--nosound", "--hidden"}, dir + "/launcher.log");
  unsetenv("MW3_LAUNCHER_FRAMES");
  unsetenv("MW3_LAUNCHER_PICKER_SHOT");
  unsetenv("MW3_LAUNCHER_PICKER");
  unsetenv("MW3_GAMES_DIR"), unsetenv("MW3_LAUNCHER_INSTALL_FILE");
  int status = 0;
  const bool exited = waited(pid, &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0;
  std::ifstream f(dir + "/launcher.log");
  const std::string log((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  const size_t frame = log.find("first frame shown"), notice = log.find("the picker's notice shown"),
               asked = log.find("the file picker asked for"), answered = log.find("the picker answered (cancelled)");
  std::printf("the picker's notice: exited %d, first frame %d, notice %d, asked %d, answered %d\n", exited, frame != std::string::npos,
              notice != std::string::npos, asked != std::string::npos, answered != std::string::npos);
  EXPECT(exited);
  EXPECT(frame != std::string::npos && notice != std::string::npos && asked != std::string::npos && answered != std::string::npos);
  EXPECT(frame < notice && notice < asked && asked < answered);  // a frame on screen before the blocking call
  EXPECT(log.find("frames, ") != std::string::npos);            // and the launcher draws on after the answer
  // The frame at the ask carries the notice: its box's amber edge and dark inside, low in the middle.
  SDL_Surface* bmp = SDL_LoadBMP(shot.c_str());
  EXPECT(bmp != nullptr);
  if (bmp) {
    Uint8 r = 0, g = 0, b = 0, a = 0;
    EXPECT(bmp->w == 854 && bmp->h == 480);
    SDL_ReadSurfacePixel(bmp, 854 / 2 - 151, 480 - 26, &r, &g, &b, &a);
    std::printf("the notice's edge %d %d %d\n", r, g, b);
    EXPECT(r > 120 && r < 160 && g > 85 && g < 115 && b > 35 && b < 65);
    SDL_ReadSurfacePixel(bmp, 854 / 2 - 145, 480 - 38, &r, &g, &b, &a);
    EXPECT(r < 30 && g < 30 && b < 30);
    SDL_DestroySurface(bmp);
  }
  std::filesystem::remove_all(dir, ec);
}

// The movies' Indeo codec loaded safely (2026-11-28; Windows' helper loads it): a private copy in the user folder is
// what is loaded; the build MW3 shipped from anywhere; another build from a player's own copy, but never from an

// all-users family folder every user can write (refused, said, no copy left).
TEST(sdl_indeo_codec_is_a_checked_private_copy) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/indeo_codec";
  std::error_code ec;
  fs::remove_all(dir, ec);
  const std::string shared = dir + "/Program Files/BattleTech", wd = dir + "/user";
  const std::string family = shared + "/MechWarrior 3/install", own = dir + "/MicroProse/MechWarrior 3";
  for (const std::string& d : {family, own, wd}) fs::create_directories(d, ec);
  const std::string shipped = std::string(MW3_GAME_DIR) + "/Ir50_32.dll";
  if (!fs::exists(shipped, ec)) return;
  std::string why;
  // The shipped build, in the shared family folder (named in lower case there): its private copy.
  fs::copy_file(shipped, family + "/ir50_32.dll", ec);
  std::string got = sdlfe::safe_codec(family, wd, {shared}, &why);
  EXPECT(got == wd + "/codec/Ir50_32.dll" && why.empty() && rekit::sha256_path_hex(got) == sdlfe::kIndeoSha256);
  // Another build there: refused, said, the copy gone.
  std::ofstream(family + "/ir50_32.dll", std::ios::trunc) << "planted";
  got = sdlfe::safe_codec(family, wd, {shared}, &why);
  std::printf("  planted: %s\n", why.c_str());
  EXPECT(got.empty() && why.find("is not the one MechWarrior 3 shipped") != std::string::npos && !fs::exists(wd + "/codec/Ir50_32.dll", ec));
  // Another build in a player's own copy (outside every shared folder): loaded from its private copy, as before.
  std::ofstream(own + "/Ir50_32.dll") << "another country's";
  got = sdlfe::safe_codec(own, wd, {shared}, &why);
  std::ifstream f(got);
  const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  EXPECT(got == wd + "/codec/Ir50_32.dll" && why.empty() && text == "another country's");
  // None in the install, or no user folder: nothing.
  EXPECT(sdlfe::safe_codec(wd, wd, {shared}, &why).empty() && sdlfe::safe_codec(own, "", {shared}, &why).empty());
  auto u8p = [](const std::string& x) { return fs::u8path(x); };
  // A user folder and an install named outside ASCII (a player Jörg; UTF-8 throughout, never the ANSI code page): the
  // codec is found, copied, checked and its path given back in UTF-8 as it is on disk.
  const std::string named = dir + "/J\xc3\xb6rg \xc3\x9cmlaut \xe6\x97\xa5\xe6\x9c\xac";
  const std::string named_install = named + "/MechWarrior 3", named_wd = named + "/AppData/BattleTech/MechWarrior 3";
  for (const std::string& d : {named_install, named_wd})
    fs::create_directories(u8p(d), ec);
  fs::copy_file(shipped, u8p(named_install) / "Ir50_32.dll", ec);
  got = sdlfe::safe_codec(named_install, named_wd, {shared}, &why);
  std::printf("  named: %s\n", got.c_str());
  EXPECT(got == named_wd + "/codec/Ir50_32.dll" && why.empty() &&
         fs::is_regular_file(u8p(got), ec));
  // Planted there, inside an all-users family folder named outside ASCII: refused all the same.
  std::ofstream(u8p(named_install) / "Ir50_32.dll", std::ios::trunc) << "planted";
  got = sdlfe::safe_codec(named_install, named_wd, {named}, &why);
  EXPECT(got.empty() && why.find(named_install) != std::string::npos);
  fs::remove_all(dir, ec);
}

// One variable set for a test's spawned programs, put back as it was after.
struct ProcessEnvVar {
  std::string name, old;
  bool had = false;
  ProcessEnvVar(const char* n, const char* v) : name(n) {
    if (const char* o = std::getenv(n)) had = true, old = o;
    setenv(n, v, 1);
  }
  ~ProcessEnvVar() { had ? (void)setenv(name.c_str(), old.c_str(), 1) : (void)unsetenv(name.c_str()); }
};

// An AppImage's variables inherited (2026-11-28): the launcher's AppImage starts a copy of MW3 from a tarball, which
// gets its APPIMAGE and APPDIR. That copy is no AppImage: not its install kind, its in-game UPDATE's target, its
// program_dir or its mount (own_appimage, as the kit's self_path). Only a program inside $APPDIR runs from $APPIMAGE.
TEST(sdl_own_appimage_never_an_inherited_one) {
  const char* launcher = "/home/p/Applications/BattleTech-x86_64.AppImage";
  // A tarball copy started by the launcher's AppImage: not one.
  EXPECT(sdlfe::own_appimage("/home/p/Games/MechWarrior 3/mw3", launcher, "/tmp/.mount_BattlaBc12").empty());
  // MW3's own AppImage: its program inside its mount.
  EXPECT(sdlfe::own_appimage("/tmp/.mount_Mech3xY9/usr/bin/mw3", "/home/p/Mech3-x86_64.AppImage", "/tmp/.mount_Mech3xY9") ==
         "/home/p/Mech3-x86_64.AppImage");
  EXPECT(sdlfe::own_appimage("/tmp/.mount_Mech3xY9/usr/bin/mw3", "/home/p/Mech3-x86_64.AppImage", "/tmp/.mount_Mech3xY9/") ==
         "/home/p/Mech3-x86_64.AppImage");
  // A mount whose name only begins like the program's folder: not its own.
  EXPECT(sdlfe::own_appimage("/tmp/.mount_Mech3xY9/usr/bin/mw3", launcher, "/tmp/.mount_Mech3").empty());
  // Half the variables, or none: not one.
  EXPECT(sdlfe::own_appimage("/tmp/.mount_Mech3xY9/usr/bin/mw3", nullptr, "/tmp/.mount_Mech3xY9").empty());
  EXPECT(sdlfe::own_appimage("/tmp/.mount_Mech3xY9/usr/bin/mw3", launcher, nullptr).empty());
  // This test program, with the launcher's variables inherited: none of its own (on Linux through /proc/self/exe).
  ProcessEnvVar ai("APPIMAGE", launcher), ad("APPDIR", "/tmp/.mount_BattlaBc12");
  EXPECT(sdlfe::own_appimage().empty());
}

// The game's folder L (2026-11-28; the kit's DESIGN.md, Where a game lives, and Existing installs): a folder package's
// L marked on a start, the user folder's install/ (MW3's own copy) moved into L/install once and mw3.cfg following;
// a player's copy, a folder holding other files and a development build never touched.
// The game the launcher starts sees MW3_LAUNCHER_WATCHES only when the launcher shows its crash box (a mount's game);
// otherwise not at all, so the game shows its own (an empty value had turned it off, and no box showed).
TEST(sdl_launcher_watch_reaches_the_game_only_when_watching) {
  auto child_env = [] {
#if defined(_WIN32)
    const char* args[] = {"cmd.exe", "/c", "set", nullptr};
#else
    const char* args[] = {"/usr/bin/env", nullptr};
#endif
    std::string out;
    if (SDL_Process* p = SDL_CreateProcess(args, true)) {
      size_t n = 0;
      int code = -1;
      if (void* d = SDL_ReadProcess(p, &n, &code)) out.assign(static_cast<const char*>(d), n), SDL_free(d);
      SDL_DestroyProcess(p);
    }
    return out;
  };
  const bool had = SDL_GetEnvironmentVariable(SDL_GetEnvironment(), "MW3_LAUNCHER_WATCHES") != nullptr;
  const std::string was = had ? SDL_GetEnvironmentVariable(SDL_GetEnvironment(), "MW3_LAUNCHER_WATCHES") : "";
  SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "MW3_LAUNCHER_WATCHES", "1", true);  // a watched game started before
  sdlfe::games::tell_game_watched(false);
  const std::string unwatched = child_env();
  EXPECT(unwatched.find("PATH") != std::string::npos);  // the child ran and printed its environment
  EXPECT(unwatched.find("MW3_LAUNCHER_WATCHES") == std::string::npos);
  sdlfe::games::tell_game_watched(true);
  const std::string watched = child_env();
  EXPECT(watched.find("MW3_LAUNCHER_WATCHES=1") != std::string::npos);
  std::printf("  unwatched child: %s; watched child: %s\n",
              unwatched.find("MW3_LAUNCHER_WATCHES") == std::string::npos ? "no variable" : "has it",
              watched.find("MW3_LAUNCHER_WATCHES=1") != std::string::npos ? "=1" : "missing");
  if (had) SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "MW3_LAUNCHER_WATCHES", was.c_str(), true);
  else SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "MW3_LAUNCHER_WATCHES");
}

// The game's files left in an earlier game folder X of ours (docs/upgrade-audit.md, gap 6): an older update installed
// the program in place in its old default (Program Files, or the user's Programs folder), the game moved its files
// there, the next update moved the program into the family folder. They follow into L's (Setup-made, empty) install/,
// the movies too, music/ never; X goes once empty. Not: L's install/ holding its own, a program still in X, another
// game's mark.
TEST(sdl_game_folder_takes_an_earlier_game_folders_install) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::path(MW3_TEST_TMP) / "game_folder_earlier";
  std::error_code ec;
  fs::remove_all(dir, ec);
  auto put = [](const fs::path& p, const std::string& t) { fs::create_directories(p.parent_path()), std::ofstream(p, std::ios::binary) << t; };
  auto text = [](const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  ProcessEnvVar kind("MW3_INSTALL_KIND", "folder");
  // X in the old default under `programs`, L in the family folder beside it, the user folder with a pilot and
  // install= naming X's copy.
  struct Layout { fs::path x, l, wd; };
  auto layout = [&](const std::string& name, const char* programs, const char* key) {
    const fs::path top = dir / name / programs;
    Layout o{top / "MechWarrior 3 Rebuild", top / "BattleTech" / "MechWarrior 3", dir / name / "user"};
    put(o.x / "rebuild-game-folder.txt", std::string("# ours\ngame=") + key + "\n");
    put(o.x / "install" / "mw3-install.txt", "ours\n"), put(o.x / "install" / "zbd" / "c1" / "gamez.zbd", "z");
    put(o.x / "video" / "intro.fmv", "converted"), fs::create_directories(o.x / "music");
    put(o.l / "mw3", "program");
    put(o.l / "rebuild-files.sha256", rekit::sha256_path_hex(o.l / "mw3") + "  mw3\n");
    put(o.l / "rebuild-game-folder.txt", "game=mw3\n");
    fs::create_directories(o.l / "install"), fs::create_directories(o.l / "video");  // the Setup's [Dirs]
    put(o.wd / "pilots" / "Deathstalker.mw3", "pilot");
    sdlfe::save_install(o.wd.string(), (o.x / "install").string());
    return o;
  };
  auto settle = [&](const Layout& o, const char* tag) {
    const sdlfe::GameFolderSettle g = sdlfe::mw3_settle_game_folder(o.wd.string(), (o.x / "install").string(), o.l.string());
    for (const std::string& line : g.log) std::printf("  %s: %s\n", tag, line.c_str());
    return g;
  };
  for (const char* programs : {"Program Files", "Local/Programs"}) {
    const Layout o = layout(std::string("a-") + (programs[0] == 'P' ? "pf" : "local"), programs, "mw3");
    const sdlfe::GameFolderSettle g = settle(o, programs);
    EXPECT(text(o.l / "install" / "zbd" / "c1" / "gamez.zbd") == "z" && text(o.l / "video" / "intro.fmv") == "converted");
    EXPECT(!fs::exists(o.x) && g.install == (o.l / "install").make_preferred().string() &&
           text(o.wd / "mw3.cfg").find("install=" + g.install) != std::string::npos);
    EXPECT(text(o.wd / "pilots" / "Deathstalker.mw3") == "pilot");
    EXPECT(settle(o, "again").install.empty());  // nothing more
  }
  // X's music holding tracks: never moved, X and its mark stay with it.
  {
    const Layout o = layout("b", "Program Files", "mw3");
    put(o.x / "music" / "track02.ogg", "disc");
    settle(o, "b");
    EXPECT(text(o.l / "install" / "zbd" / "c1" / "gamez.zbd") == "z" && text(o.x / "music" / "track02.ogg") == "disc" &&
           fs::exists(o.x / "rebuild-game-folder.txt") && !fs::exists(o.x / "install") && !fs::exists(o.x / "video"));
  }
  // L's install/ holding files of its own: no merge, both kept, install= unchanged.
  {
    const Layout o = layout("c", "Program Files", "mw3");
    put(o.l / "install" / "mw3-install.txt", "L's own\n");
    const sdlfe::GameFolderSettle g = settle(o, "c");
    EXPECT(g.install.empty() && text(o.x / "install" / "zbd" / "c1" / "gamez.zbd") == "z" &&
           text(o.l / "install" / "mw3-install.txt") == "L's own\n" &&
           text(o.wd / "mw3.cfg").find("install=" + (o.x / "install").string()) != std::string::npos);
  }
  // A program still in X (a copy installed there), or another game's mark: nothing touched.
  for (const char* what : {"program", "mark"}) {
    const Layout o = layout(std::string("d-") + what, "Program Files", what[0] == 'm' ? "pm" : "mw3");
    if (what[0] == 'p') put(o.x / "mw3.exe", "an installed copy");
    const sdlfe::GameFolderSettle g = settle(o, what);
    EXPECT(g.install.empty() && text(o.x / "install" / "zbd" / "c1" / "gamez.zbd") == "z" && fs::is_empty(o.l / "install"));
  }
  fs::remove_all(dir, ec);
}

#if defined(__APPLE__)
// A move whose checked copy is in L but whose source could not all be removed (on Windows a file held open, or no
// right to delete; here an immutable file stands in): install= names L's copy at once, the leftover is recorded in the
// user folder and retried at each start, only files whose checked copy is in L removed; the earlier game folder goes
// once its leftovers do. A file of someone else's in the leftover stays, and the record with it.
TEST(sdl_game_folder_retries_what_a_move_left_behind) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::path(MW3_TEST_TMP) / "game_folder_left_behind";
  std::error_code ec;
  fs::remove_all(dir, ec);
  auto put = [](const fs::path& p, const std::string& t) { fs::create_directories(p.parent_path()), std::ofstream(p, std::ios::binary) << t; };
  auto text = [](const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  ProcessEnvVar kind("MW3_INSTALL_KIND", "folder");
  const fs::path top = dir / "Program Files", x = top / "MechWarrior 3 Rebuild", l = top / "BattleTech" / "MechWarrior 3",
                 wd = dir / "user", held = x / "install" / "zbd" / "c1" / "gamez.zbd";
  put(x / "rebuild-game-folder.txt", "game=mw3\n");
  put(x / "install" / "mw3-install.txt", "ours\n"), put(held, "z"), put(x / "install" / "Mech3.exe.dat", "e");
  put(l / "mw3", "program");
  put(l / "rebuild-files.sha256", rekit::sha256_path_hex(l / "mw3") + "  mw3\n");
  put(l / "rebuild-game-folder.txt", "game=mw3\n"), fs::create_directories(l / "install");
  put(wd / "pilots" / "Deathstalker.mw3", "pilot");
  sdlfe::save_install(wd.string(), (x / "install").string());
  EXPECT(::chflags(held.c_str(), UF_IMMUTABLE) == 0);
  auto settle = [&](const char* tag) {
    const sdlfe::GameFolderSettle g = sdlfe::mw3_settle_game_folder(wd.string(), text(wd / "mw3.cfg").find("install=" + (x / "install").string()) !=
                                                                                         std::string::npos ? (x / "install").string() : (l / "install").string(),
                                                                    l.string());
    for (const std::string& line : g.log) std::printf("  %s: %s\n", tag, line.c_str());
    return g;
  };
  const sdlfe::GameFolderSettle first = settle("held");
  bool by_hand = false, retried = false;
  for (const std::string& line : first.log)
    by_hand = by_hand || line.find("by hand") != std::string::npos, retried = retried || line.find("tried again at each start") != std::string::npos;
  EXPECT(!by_hand && retried);  // one word for it: the game tries again, not the player by hand
  EXPECT(text(l / "install" / "zbd" / "c1" / "gamez.zbd") == "z" &&
         text(wd / "mw3.cfg").find("install=" + (l / "install").make_preferred().string()) != std::string::npos);
  EXPECT(fs::exists(held) && fs::exists(wd / "install-left-behind.txt") && fs::exists(x / "rebuild-game-folder.txt"));
  // Said once in the corner (MenuHooks::start_note), then retried quietly.
  EXPECT(first.waiting.size() == 1 && first.waiting[0] == (x / "install").string());
  const std::string said = sdlfe::mw3_settle_note(wd.string(), first.waiting);
  EXPECT(said.find((x / "install").string()) != std::string::npos && said.find("tried again at the next start") != std::string::npos);
  const sdlfe::GameFolderSettle again = settle("still held");  // tried again, still there: the record stays
  EXPECT(fs::exists(held) && fs::exists(wd / "install-left-behind.txt"));
  EXPECT(again.waiting == first.waiting && sdlfe::mw3_settle_note(wd.string(), again.waiting).empty());
  // Released (the file closed): removed at the next start, the earlier game folder with it, the record gone.
  ::chflags(held.c_str(), 0);
  put(x / "install" / "zbd" / "c1" / "mine.txt", "someone's");  // nothing of L's: kept
  put(x / "install" / "zbd" / "c1" / "same.txt", "AB"), put(l / "install" / "zbd" / "c1" / "same.txt", "CD");  // L's differs
  settle("released");
  EXPECT(!fs::exists(held) && text(x / "install" / "zbd" / "c1" / "mine.txt") == "someone's" &&
         text(x / "install" / "zbd" / "c1" / "same.txt") == "AB" && fs::exists(wd / "install-left-behind.txt") && fs::exists(x));
  fs::remove(x / "install" / "zbd" / "c1" / "mine.txt"), fs::remove(x / "install" / "zbd" / "c1" / "same.txt");
  const sdlfe::GameFolderSettle cleared = settle("cleared");
  EXPECT(!fs::exists(x) && !fs::exists(wd / "install-left-behind.txt") && text(wd / "pilots" / "Deathstalker.mw3") == "pilot");
  EXPECT(cleared.waiting.empty() && sdlfe::mw3_settle_note(wd.string(), cleared.waiting).empty() &&
         !fs::exists(wd / "install-left-said.txt"));
  // A record line for any other place (the record is a file anyone can edit), even one holding exactly L's files:
  // dropped, nothing removed. Also one into another folder than L's.
  const fs::path elsewhere = dir / "Documents" / "install", other_x = dir / "Somewhere" / "MechWarrior 3 Rebuild" / "install";
  put(elsewhere / "zbd" / "c1" / "gamez.zbd", "z"), put(elsewhere / "mw3-install.txt", "ours\n");
  put(other_x / "zbd" / "c1" / "gamez.zbd", "z"), put(other_x.parent_path() / "rebuild-game-folder.txt", "game=mw3\n");
  put(wd / "install-left-behind.txt", elsewhere.string() + "\t" + (l / "install").string() + "\n" + other_x.string() + "\t" +
                                          (dir / "Documents").string() + "\n" + (wd / "pilots").string() + "\t" + (l / "install").string() + "\n");
  settle("untrusted");
  EXPECT(text(elsewhere / "zbd" / "c1" / "gamez.zbd") == "z" && text(other_x / "zbd" / "c1" / "gamez.zbd") == "z" &&
         text(wd / "pilots" / "Deathstalker.mw3") == "pilot" && !fs::exists(wd / "install-left-behind.txt"));
  ::chflags(held.c_str(), 0);
  fs::remove_all(dir, ec);
}
#endif

#endif  // !_WIN32 (the old-installs tests run on Windows too: the PC run)
// The old-installs tests' environment (ProcessEnvVar is the POSIX block's): set for the test, put back after.
struct OldInstallsEnv {
  std::string name, old;
  bool had = false;
  OldInstallsEnv(const char* n, const char* v) : name(n) {
    if (const char* o = std::getenv(n)) had = true, old = o;
    setenv(n, v, 1);
  }
  ~OldInstallsEnv() { had ? (void)setenv(name.c_str(), old.c_str(), 1) : (void)unsetenv(name.c_str()); }
};

// Old installs no uninstaller points to (ours, 2026-11-29; mw3_old_installs.h): under a check the machine's folders
// come only from MW3_OLD_INSTALLS_ROOT (none without it); the built-in table is tools/package/known-files.txt and the
// kit takes it; at a start an earlier Setup's folder loses only what is ours, a registered one, the launcher's (no
// unins000.*) and this install's own stay, and what stayed is said once.
TEST(sdl_old_installs_at_the_start) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::path(MW3_TEST_TMP) / "old_installs";
  std::error_code ec;
  fs::remove_all(dir, ec);
  auto put = [](const fs::path& p, const std::string& t) { fs::create_directories(p.parent_path()), std::ofstream(p, std::ios::binary) << t; };
  auto text = [](const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  EXPECT(std::getenv("RE_KIT_TEST") != nullptr);
  unsetenv("MW3_OLD_INSTALLS_ROOT");
  {
    const sdlfe::OldInstallPlaces none = sdlfe::mw3_old_install_places();
    EXPECT(none.programs.empty() && none.roots.empty());  // a check never looks at the machine's own folders
  }
  const fs::path root = dir / "machine", wd = dir / "user", own = dir / "own" / "MechWarrior 3";
  OldInstallsEnv stand_in("MW3_OLD_INSTALLS_ROOT", root.string().c_str());
  const sdlfe::OldInstallPlaces places = sdlfe::mw3_old_install_places();
  EXPECT(places.programs == (std::vector<std::string>{(root / "pf64").string(), (root / "pf32").string(), (root / "userpf").string()}));
  EXPECT(places.roots == (std::vector<std::string>{(root / "pf64" / "BattleTech").string(), (root / "userpf" / "BattleTech").string()}));
  // The table built in is the file beside known_files.py, and the kit takes it whole.
  std::string table_file = text(fs::path(MW3_ASSETS_FOR_TESTS).parent_path() / "tools" / "package" / "known-files.txt");
  table_file.erase(std::remove(table_file.begin(), table_file.end(), '\r'), table_file.end());  // a CRLF checkout (core.autocrlf): the built-in text is LF
  EXPECT(std::string(sdlfe::mw3_known_files_text()) == table_file);
  rekit::OldInstallGame game;
  std::string why;
  EXPECT(sdlfe::mw3_old_install_game(places, wd.string(), &game, &why));
  EXPECT(why.empty() && game.known_files.size() > 300 && game.key == "mw3" && game.app_ids.size() == 2 && game.folders.size() == 5);
  EXPECT(game.players == (std::vector<std::string>{"music", "video"}) && game.user_folder == wd.string());
  // An earlier Setup's folders: one whole, one with a file changed and a save, one registered, the launcher's.
  auto setup_folder = [&](const fs::path& d, bool unins) {
    put(d / "mw3.exe", "program"), put(d / "data" / "a.txt", "alpha");
    put(d / "rebuild-files.sha256", rekit::sha256_path_hex(d / "mw3.exe") + "  mw3.exe\n" + rekit::sha256_path_hex(d / "data" / "a.txt") + "  data/a.txt\n");
    put(d / "rebuild-game-folder.txt", "game=mw3\n");
    if (unins) put(d / "unins000.dat", "dat"), put(d / "unins000.exe", "exe");
  };
  const fs::path whole = root / "pf64" / "MechWarrior 3 Rebuild", changed = root / "pf32" / "MechWarrior 3 Rebuild",
                 registered = root / "userpf" / "MechWarrior 3 Rebuild", launcher = root / "userpf" / "BattleTech" / "MechWarrior 3";
  setup_folder(whole, true), setup_folder(changed, true), setup_folder(registered, true), setup_folder(launcher, false);
  setup_folder(own, true);
#if !defined(_WIN32)
  // One this user can't write (an all-users folder): left whole, said once, retried quietly after. (Windows: an ACL,
  // not these bits; the kit's Windows run and the Setup twins cover it.)
  const fs::path locked = root / "pf64" / "BattleTech" / "MechWarrior 3";
  setup_folder(locked, true);
  fs::permissions(locked / "data", fs::perms::owner_write, fs::perm_options::remove);
  fs::permissions(locked, fs::perms::owner_write, fs::perm_options::remove);
#endif
  put(changed / "data" / "a.txt", "alpha, edited"), put(changed / "music" / "track02.ogg", "rip");
  game.registered = [&] { return std::vector<fs::path>{registered}; };
  const sdlfe::OldInstallsStart first = sdlfe::mw3_clear_old_installs(game, own.string(), wd.string());
  for (const std::string& line : first.log) std::printf("  %s\n", line.c_str());
  EXPECT(!fs::exists(whole));
  EXPECT(text(changed / "data" / "a.txt") == "alpha, edited" && text(changed / "music" / "track02.ogg") == "rip" &&
         !fs::exists(changed / "mw3.exe") && !fs::exists(changed / "unins000.exe"));
  EXPECT(fs::exists(registered / "mw3.exe") && fs::exists(launcher / "mw3.exe") && fs::exists(own / "mw3.exe") && fs::exists(own / "unins000.exe"));
  EXPECT(first.note.find(changed.string()) != std::string::npos && first.note.find(whole.string()) == std::string::npos);
#if !defined(_WIN32)
  EXPECT(fs::exists(locked / "mw3.exe") && fs::exists(locked / "unins000.exe") && first.note.find(locked.string()) != std::string::npos);
#endif
  const sdlfe::OldInstallsStart second = sdlfe::mw3_clear_old_installs(game, own.string(), wd.string());
  for (const std::string& line : second.log) std::printf("  again: %s\n", line.c_str());
  EXPECT(second.note.empty() && fs::exists(registered / "mw3.exe"));
#if !defined(_WIN32)
  EXPECT(fs::exists(locked / "mw3.exe") && fs::exists(wd / rekit::kOldInstallsSaid));
  fs::permissions(locked, fs::perms::owner_write, fs::perm_options::add);
  fs::permissions(locked / "data", fs::perms::owner_write, fs::perm_options::add);
#endif
  fs::remove_all(dir, ec);
}

// The places check for a Windows run (2026-11-29): what the real lookups name, the real folders only read and never
// handed to clear_old_installs. Each candidate printed with what is in it (unins000.*, the record, the mark). On the
// Mac and Linux the lookups name nothing; on Windows the three program folders and the roots, five folders a root.
TEST(sdl_old_installs_real_places_listed) {
  namespace fs = std::filesystem;
  const char* kit = std::getenv("RE_KIT_TEST");
  const std::string kept = kit ? kit : "";
  unsetenv("RE_KIT_TEST");  // the real lookups: read here, nothing cleared
  const sdlfe::OldInstallPlaces places = sdlfe::mw3_old_install_places();
  if (kit) setenv("RE_KIT_TEST", kept.c_str(), 1);
  EXPECT(std::getenv("RE_KIT_TEST") != nullptr || !kit);
  rekit::OldInstallGame game;
  std::string why;
  EXPECT(sdlfe::mw3_old_install_game(places, MW3_TEST_TMP, &game, &why));
  std::error_code ec;
  for (const std::string& p : places.programs) std::printf("  program folder: %s\n", p.c_str());
  for (const std::string& r : places.roots) std::printf("  family root: %s\n", r.c_str());
  for (const std::string& f : game.folders) {
    const fs::path d(f);
    std::printf("  candidate: %s: %s%s%s%s\n", f.c_str(), fs::is_directory(d, ec) ? "there" : "none",
                fs::exists(d / "unins000.exe", ec) || fs::exists(d / "unins000.dat", ec) ? ", unins000" : "",
                fs::exists(d / "rebuild-files.sha256", ec) ? ", record" : "", fs::exists(d / rekit::kGameFolderMark, ec) ? ", mark" : "");
  }
#if defined(_WIN32)
  EXPECT(places.programs.size() >= 2 && !places.roots.empty());
  EXPECT(game.folders.size() == places.programs.size() + places.roots.size());
#else
  EXPECT(places.programs.empty() && places.roots.empty() && game.folders.empty());
#endif
}
#if !defined(_WIN32)

// A second user of an all-users install (docs/upgrade-audit.md): the first user's start filled L's install/ and video/;
// the second user's has nothing of its own to move, reads L's copy in place (the game folder's own, ahead of anything
// else) and its converted movies, and nothing is imported or written to mw3.cfg.
TEST(sdl_game_folder_second_user_reads_l_in_place) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::path(MW3_TEST_TMP) / "game_folder_second_user";
  std::error_code ec;
  fs::remove_all(dir, ec);
  auto put = [](const fs::path& p, const std::string& t) { fs::create_directories(p.parent_path()), std::ofstream(p, std::ios::binary) << t; };
  ProcessEnvVar kind("MW3_INSTALL_KIND", "folder");
  const fs::path l = dir / "Program Files" / "BattleTech" / "MechWarrior 3", wd2 = dir / "user2";
  put(l / "mw3", "program");
  put(l / "rebuild-files.sha256", rekit::sha256_path_hex(l / "mw3") + "  mw3\n");
  put(l / "rebuild-game-folder.txt", "game=mw3\n");
  put(l / "install" / "mw3-install.txt", "ours\n"), put(l / "install" / "zbd" / "c1" / "gamez.zbd", "z");
  put(l / "install" / "video" / "intro.avi", "the original's movie"), put(l / "video" / "intro.fmv", "converted");
  fs::create_directories(wd2);
  const sdlfe::GameFolderSettle g = sdlfe::mw3_settle_game_folder(wd2.string(), "", (l / "mw3").string());
  for (const std::string& line : g.log) std::printf("  user 2: %s\n", line.c_str());
  EXPECT(g.install.empty() && !fs::exists(wd2 / "install") && !fs::exists(wd2 / "video") && !fs::exists(wd2 / "mw3.cfg"));
  const std::string own = sdlfe::own_game_files("mw3", (l / "mw3").string());
  EXPECT(fs::path(own) == (l / "install").make_preferred());
  const std::string media = sdlfe::media_dir(own, wd2.string());
  EXPECT(fs::path(media) == l && sdlfe::movies_missing(own, media) == 0);
  fs::remove_all(dir, ec);
}

// Never a folder into itself (review, 2026-11-29): a record line or a move whose two ends are one folder (a portable
// copy, its user folder L; or the same folder spelled another way) or one inside the other removes nothing. Each start
// on its own layout; the game files stay whole.
TEST(sdl_game_folder_never_clears_or_moves_a_folder_into_itself) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::path(MW3_TEST_TMP) / "game_folder_into_itself";
  std::error_code ec;
  fs::remove_all(dir, ec);
  auto put = [](const fs::path& p, const std::string& t) { fs::create_directories(p.parent_path()), std::ofstream(p, std::ios::binary) << t; };
  auto text = [](const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  ProcessEnvVar kind("MW3_INSTALL_KIND", "folder");
  const auto make_l = [&](const fs::path& l, bool files) {
    put(l / "mw3", "program");
    put(l / "rebuild-files.sha256", rekit::sha256_path_hex(l / "mw3") + "  mw3\n");
    put(l / "rebuild-game-folder.txt", "game=mw3\n"), fs::create_directories(l / "install");
    if (files) put(l / "install" / "mw3-install.txt", "ours\n"), put(l / "install" / "zbd" / "c1" / "gamez.zbd", "z");
  };
  const auto settle = [&](const char* tag, const fs::path& wd, const fs::path& cfg, const fs::path& l) {
    const sdlfe::GameFolderSettle g = sdlfe::mw3_settle_game_folder(wd.string(), cfg.string(), l.string());
    for (const std::string& line : g.log) std::printf("  %s: %s\n", tag, line.c_str());
  };
  // A: a portable copy, its user folder L: "L/install -> L/install" in the record.
  const fs::path la = dir / "a" / "BattleTech" / "MechWarrior 3";
  make_l(la, true);
  sdlfe::save_install(la.string(), (la / "install").string());
  put(la / "install-left-behind.txt", (la / "install").string() + "\t" + (la / "install").string() + "\n");
  settle("same", la, la / "install", la);
  EXPECT(text(la / "install" / "zbd" / "c1" / "gamez.zbd") == "z" && text(la / "install" / "mw3-install.txt") == "ours\n");
  EXPECT(!fs::exists(la / "install-left-behind.txt"));  // never clearable: dropped
  // B: the same folder spelled another way (a file system that ignores case: the Mac's, Windows').
  put(dir / "case" / "Aa", "");
  if (fs::exists(dir / "case" / "aA", ec)) {
    const fs::path lb = dir / "b" / "BattleTech" / "MechWarrior 3", wb = dir / "b" / "battletech" / "mechwarrior 3";
    make_l(lb, true);
    sdlfe::save_install(wb.string(), (wb / "install").string());
    put(wb / "install-left-behind.txt", (wb / "install").string() + "\t" + (lb / "install").string() + "\n");
    settle("two spellings", wb, wb / "install", lb);
    EXPECT(text(lb / "install" / "zbd" / "c1" / "gamez.zbd") == "z" && text(lb / "install" / "mw3-install.txt") == "ours\n");
  }
  // C: L inside the user folder's install/, the same file in both: the record's line removes neither.
  const fs::path wc = dir / "c" / "user", lc = wc / "install" / "BattleTech" / "MechWarrior 3";
  put(wc / "install" / "mw3-install.txt", "ours\n"), put(wc / "install" / "zbd" / "c1" / "gamez.zbd", "z");
  make_l(lc, true);
  sdlfe::save_install(wc.string(), (wc / "install").string());
  put(wc / "install-left-behind.txt", (wc / "install").string() + "\t" + (lc / "install").string() + "\n");
  settle("nested", wc, wc / "install", lc);
  EXPECT(text(wc / "install" / "zbd" / "c1" / "gamez.zbd") == "z" && text(lc / "install" / "zbd" / "c1" / "gamez.zbd") == "z" &&
         text(lc / "mw3") == "program");
  // D: the same with L's install/ empty: the move would fill it and then remove its source, L with it.
  const fs::path wd = dir / "d" / "user", ld = wd / "install" / "BattleTech" / "MechWarrior 3";
  put(wd / "install" / "mw3-install.txt", "ours\n"), put(wd / "install" / "zbd" / "c1" / "gamez.zbd", "z");
  make_l(ld, false);
  sdlfe::save_install(wd.string(), (wd / "install").string());
  settle("nested move", wd, wd / "install", ld);
  EXPECT(text(wd / "install" / "zbd" / "c1" / "gamez.zbd") == "z" && text(ld / "mw3") == "program" && fs::is_empty(ld / "install"));
  fs::remove_all(dir, ec);
}

TEST(sdl_game_folder_takes_the_user_folders_install) {  // and its movies and music (upgrade-audit.md)
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/game_folder_settle";
  std::error_code ec;
  fs::remove_all(dir, ec);
  auto put = [](const fs::path& p, const std::string& t) { fs::create_directories(p.parent_path()), std::ofstream(p, std::ios::binary) << t; };
  auto text = [](const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  auto package = [&](const fs::path& l) {  // a tarball's folder: its program and its own record
    put(l / "mw3", "program");
    put(l / "rebuild-files.sha256", rekit::sha256_path_hex(l / "mw3") + "  mw3\n");
  };
  auto user_copy = [&](const fs::path& wd) {
    put(wd / "install" / "mw3-install.txt", "ours\n");
    put(wd / "install" / "zbd" / "c1" / "gamez.zbd", "z");
  };
  ProcessEnvVar kind("MW3_INSTALL_KIND", "folder");
  // A folder package: marked, the copy moved, mw3.cfg following; the movies an earlier version converted follow the
  // game's files (media_dir is L now), never converted again (docs/upgrade-audit.md, gap 1). The user folder's music/
  // stays: players put their own rips there, and it is read before L's.
  fs::path l = fs::path(dir) / "a" / "MechWarrior 3", wd = fs::path(dir) / "a" / "user";
  package(l), user_copy(wd);
  put(wd / "install" / "video" / "intro.avi", "the original's movie");
  put(wd / "video" / "intro.fmv", "converted"), put(wd / "music" / "track02.ogg", "music");
  put(wd / "pilots" / "Deathstalker.mw3", "pilot");
  EXPECT(sdlfe::movies_missing((wd / "install").string(), wd.string()) == 0);
  sdlfe::save_install(wd.string(), (wd / "install").string());
  sdlfe::GameFolderSettle g = sdlfe::mw3_settle_game_folder(wd.string(), (wd / "install").string(), l.string());
  for (const std::string& line : g.log) std::printf("  a: %s\n", line.c_str());
  EXPECT(g.folder == l.string() && text(l / "rebuild-game-folder.txt").find("game=mw3\n") != std::string::npos);
  EXPECT(text(l / "install" / "zbd" / "c1" / "gamez.zbd") == "z" && !fs::exists(wd / "install"));
  EXPECT(text(l / "video" / "intro.fmv") == "converted" && !fs::exists(wd / "video"));
  EXPECT(text(wd / "music" / "track02.ogg") == "music" && !fs::exists(l / "music"));
  EXPECT(sdlfe::media_dir((l / "install").string(), wd.string()) == l.string() &&
         sdlfe::movies_missing((l / "install").string(), sdlfe::media_dir((l / "install").string(), wd.string())) == 0);
  EXPECT(text(wd / "pilots" / "Deathstalker.mw3") == "pilot");  // the user folder's own stay
  // The game's files already in L (an earlier start), the movies still in the user folder: they follow now. L's own
  // movies already there: both stay, read where they are, nothing removed.
  {
    const fs::path l2 = fs::path(dir) / "a2" / "MechWarrior 3", wd2 = fs::path(dir) / "a2" / "user";
    package(l2), put(l2 / "rebuild-game-folder.txt", "game=mw3\n"), put(l2 / "install" / "mw3-install.txt", "ours\n");
    put(wd2 / "video" / "intro.fmv", "converted"), put(wd2 / "music" / "track02.ogg", "mine"), put(l2 / "music" / "track03.ogg", "L's");
    sdlfe::save_install(wd2.string(), (l2 / "install").string());
    const sdlfe::GameFolderSettle g2 = sdlfe::mw3_settle_game_folder(wd2.string(), (l2 / "install").string(), l2.string());
    for (const std::string& line : g2.log) std::printf("  a2: %s\n", line.c_str());
    EXPECT(text(l2 / "video" / "intro.fmv") == "converted" && !fs::exists(wd2 / "video"));
    EXPECT(text(wd2 / "music" / "track02.ogg") == "mine" && text(l2 / "music" / "track03.ogg") == "L's");
    // L's video already holding movies: the user folder's stay, nothing removed on either side.
    put(wd2 / "video" / "c1.fmv", "the user folder's");
    sdlfe::mw3_settle_game_folder(wd2.string(), (l2 / "install").string(), l2.string());
    EXPECT(text(wd2 / "video" / "c1.fmv") == "the user folder's" && text(l2 / "video" / "intro.fmv") == "converted");
    // Both read in play, the user folder's first on a clash (the player's own); the music a disc install writes goes
    // to L only while the user folder has none.
    put(l2 / "music" / "track02.ogg", "L's 2");
    const zutl::Mounts kept = zutl::mounts();
    zutl::mounts() = zutl::Mounts{};
    zutl::mount((l2 / "install").string()), zutl::mount(l2.string()), zutl::set_write_dir(wd2.string());
    std::printf("  a2: track02 %s, track03 %s\n", zutl::find("music/track02.ogg").c_str(), zutl::find("music/track03.ogg").c_str());
    EXPECT(text(zutl::find("music/track02.ogg")) == "mine" && text(zutl::find("music/track03.ogg")) == "L's");
    EXPECT(sdlfe::disc_music_dir(l2.string(), wd2.string()).empty());
    fs::remove_all(wd2 / "music");
    EXPECT(sdlfe::disc_music_dir(l2.string(), wd2.string()) == (l2 / "music").string());
    zutl::mounts() = kept;
  }
  EXPECT(g.install == (l / "install").make_preferred().string() && text(wd / "mw3.cfg").find("install=" + g.install) != std::string::npos);
  EXPECT(sdlfe::mw3_default_out(wd.string(), l.string()) == (l / "install").make_preferred().string());
  // Again: nothing more.
  g = sdlfe::mw3_settle_game_folder(wd.string(), g.install, l.string());
  EXPECT(g.install.empty() && fs::exists(l / "install" / "mw3-install.txt"));
  // mw3.cfg naming a player's copy elsewhere (chosen since): nothing behind their back, the user folder's stays, mw3.cfg too.
  l = fs::path(dir) / "b" / "MechWarrior 3", wd = fs::path(dir) / "b" / "user";
  package(l), user_copy(wd);
  const std::string players = (fs::path(dir) / "b" / "MicroProse" / "MechWarrior 3").string();
  sdlfe::save_install(wd.string(), players);
  g = sdlfe::mw3_settle_game_folder(wd.string(), players, l.string());
  EXPECT(fs::exists(wd / "install" / "mw3-install.txt") && !fs::exists(l / "install") && g.install.empty() &&
         text(wd / "mw3.cfg").find("install=" + players) != std::string::npos);
  // The user folder's install/ without MW3's mark: not moved.
  l = fs::path(dir) / "c" / "MechWarrior 3", wd = fs::path(dir) / "c" / "user";
  package(l), user_copy(wd), fs::remove(wd / "install" / "mw3-install.txt");
  g = sdlfe::mw3_settle_game_folder(wd.string(), "", l.string());
  EXPECT(fs::exists(wd / "install" / "zbd" / "c1" / "gamez.zbd") && !fs::exists(l / "install"));
  // A folder holding other files (unpacked into the original's folder): the user folder, nothing moved or marked.
  l = fs::path(dir) / "d" / "MechWarrior 3", wd = fs::path(dir) / "d" / "user";
  package(l), user_copy(wd), put(l / "Mech3.exe", "the original");
  g = sdlfe::mw3_settle_game_folder(wd.string(), "", l.string());
  for (const std::string& line : g.log) std::printf("  d: %s\n", line.c_str());
  EXPECT(g.folder.empty() && fs::exists(wd / "install" / "mw3-install.txt") && !fs::exists(l / "rebuild-game-folder.txt") &&
         sdlfe::mw3_default_out(wd.string(), l.string()) == (wd / "install").make_preferred().string());
  // A development build: nothing.
  {
    ProcessEnvVar dev("MW3_INSTALL_KIND", "dev");
    l = fs::path(dir) / "e" / "MechWarrior 3", wd = fs::path(dir) / "e" / "user";
    package(l), user_copy(wd);
    g = sdlfe::mw3_settle_game_folder(wd.string(), "", l.string());
    EXPECT(g.folder.empty() && fs::exists(wd / "install" / "mw3-install.txt"));
  }
  fs::remove_all(dir, ec);
}


// 2026-11-28 (was 11-21's copy first): an installed copy the search finds (here a folder dropped beside the program)
// is played where it is, nothing copied or written into it; mw3launcher's MECHWARRIOR 3 takes it the same way. An
// older rebuild's own copy (its mw3-install.txt) is still offered to be copied into <write dir>/install first; once
// copied, a plain start goes straight in, and its plate, clicked, picks other files instead.
TEST(sdl_program_a_found_install_is_read_in_place) {
  // A player's start (no --hidden): its find screen drawn offscreen, never a window on the desktop.
  ProcessEnvVar no_window("SDL_VIDEO_DRIVER", "dummy");
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/found_copy";
  std::error_code ec;
  fs::remove_all(dir, ec);
  const std::string drop = dir + "/My MW3 Copy";
  for (const char* d : {"/bin", "/wd", "/My MW3 Copy/video"}) fs::create_directories(dir + d, ec);
  fs::create_directory_symlink(std::string(MW3_GAME_DIR) + "/zbd", drop + "/zbd", ec);
  fs::copy_file(std::string(MW3_GAME_DIR) + "/Mech3Msg.dll", drop + "/Mech3Msg.dll", ec);
  auto run = [&](const std::vector<std::string>& args, const std::string& log, int* code) {
    int status = 0;
    *code = waited(spawn_mw3(args, log), &status, 300) && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  setenv("MW3_FIND_INSTALL", "1", 1);
  setenv("MW3_SEARCH_PROGRAM_DIR", (dir + "/bin/").c_str(), 1);
  setenv("MW3_START_ONLY", "1", 1);
  setenv("MW3_LAUNCHER_FRAMES", "3600", 1);
  setenv("MW3_LAUNCHER_GO", "1", 1);
  auto listing = [](const std::string& d) {
    std::vector<std::string> names;
    std::error_code e;
    for (const auto& x : fs::directory_iterator(d, e)) names.push_back(x.path().filename().string());
    std::sort(names.begin(), names.end());
    return names;
  };
  const std::vector<std::string> before = listing(drop);
  int code = -1;
  const std::string p = run({"--write-dir", dir + "/wdp", "--window", "640x480", "--nosound"}, dir + "/p.log", &code);
  std::printf("  a player's copy: offered %d, copied %d, started where it is %d, written into %d\n",
              p.find("offers to copy it in") != std::string::npos, p.find("copied from") != std::string::npos,
              p.find("start only: install " + drop) != std::string::npos, listing(drop) != before);
  EXPECT(code == 0 && p.find("offers to copy it in") == std::string::npos && p.find("copied from") == std::string::npos);
  EXPECT(p.find("mw3: start only: install " + drop) != std::string::npos && !fs::exists(dir + "/wdp/install", ec) &&
         listing(drop) == before);
  // An older rebuild's copy: offered and copied in.
  std::ofstream(drop + "/mw3-install.txt") << "x";
  const std::string a = run({"--write-dir", dir + "/wd", "--window", "640x480", "--nosound"}, dir + "/a.log", &code);
  std::printf("  a rebuild's copy: offered %d, copied %d, started from the copy %d\n", a.find("offers to copy it in") != std::string::npos,
              a.find("copied from") != std::string::npos, a.find("start only: install " + dir + "/wd/install") != std::string::npos);
  EXPECT(code == 0 && a.find("mw3: found " + drop + ": the find screen offers to copy it in") != std::string::npos);
  EXPECT(a.find("copied from") != std::string::npos && a.find("mw3: start only: install " + dir + "/wd/install") != std::string::npos);
  EXPECT(fs::exists(dir + "/wd/install/zbd/reader.zbd") && !fs::is_symlink(dir + "/wd/install/zbd"));
  // The original deleted: the copy stands, a plain start goes straight in.
  fs::remove_all(drop, ec);
  const std::string b = run({"--write-dir", dir + "/wd", "--window", "640x480", "--nosound"}, dir + "/b.log", &code);
  EXPECT(code == 0 && b.find("offers to copy") == std::string::npos &&
         b.find("mw3: start only: install " + dir + "/wd/install") != std::string::npos);
  // The player's choice wins (2026-11-21): the find's plate clicked, another copy picked, that one played where it is.
  const std::string other = dir + "/Other Copy";
  fs::create_directories(other + "/video", ec);
  fs::create_directory_symlink(std::string(MW3_GAME_DIR) + "/zbd", other + "/zbd", ec);
  fs::copy_file(std::string(MW3_GAME_DIR) + "/Mech3Msg.dll", other + "/Mech3Msg.dll", ec);
  fs::create_directories(drop + "/video", ec);
  fs::create_directory_symlink(std::string(MW3_GAME_DIR) + "/zbd", drop + "/zbd", ec);
  std::ofstream(drop + "/mw3-install.txt") << "x";
  setenv("MW3_LAUNCHER_PICK_OTHER", "1", 1);
  setenv("MW3_LAUNCHER_PICKER", ("path:" + other + "/Mech3Msg.dll").c_str(), 1);
  const std::string d = run({"--write-dir", dir + "/wd2", "--window", "640x480", "--nosound"}, dir + "/d.log", &code);
  unsetenv("MW3_LAUNCHER_PICK_OTHER");
  unsetenv("MW3_LAUNCHER_PICKER");
  std::printf("  plate clicked: picker %d, the pick copied %d, played where it is %d\n", d.find("picker asked for") != std::string::npos,
              d.find("copied from Other Copy") != std::string::npos, d.find("start only: install " + other) != std::string::npos);
  EXPECT(code == 0 && d.find("found plate: My MW3 Copy") != std::string::npos && d.find("picker asked for") != std::string::npos);
  EXPECT(d.find("copied from") == std::string::npos && d.find("mw3: start only: install " + other) != std::string::npos);
  fs::remove_all(drop, ec);
  unsetenv("MW3_START_ONLY");
  // mw3launcher: MECHWARRIOR 3 with a player's copy elsewhere takes it where it is, then back to the games.
  fs::create_directories(drop + "/video", ec);
  fs::create_directory_symlink(std::string(MW3_GAME_DIR) + "/zbd", drop + "/zbd", ec);
  fs::copy_file(std::string(MW3_GAME_DIR) + "/Mech3Msg.dll", drop + "/Mech3Msg.dll", ec);
  const auto env = std::vector<std::pair<std::string, std::string>>{{"MW3_FIND_INSTALL", "1"}, {"MW3_SEARCH_PROGRAM_DIR", dir + "/bin/"},
                                                                  {"MW3_LAUNCHER_FRAMES", "1800"}, {"MW3_LAUNCHER_GO", "1"},
                                                                  {"MW3_LAUNCHER_NAV", "next,press"}};
  unsetenv("MW3_FIND_INSTALL");
  unsetenv("MW3_SEARCH_PROGRAM_DIR");
  unsetenv("MW3_LAUNCHER_FRAMES");
  unsetenv("MW3_LAUNCHER_GO");
  const LauncherRun c = run_launcher_with("found_copy_launcher", "READY", nullptr, env, nullptr, false);
  const std::string cwd = std::string(MW3_TEST_TMP) + "/found_copy_launcher/wd";
  const std::string at = " at " + fs::path(drop).make_preferred().string() + ".";  // "Found MechWarrior 3 (...) at <it>."
  std::printf("  launcher: copied %d, in use where it is %d\n", c.log.find("copied from") != std::string::npos,
              c.log.find(at) != std::string::npos);
  EXPECT(c.exited && c.log.find("copied from") == std::string::npos && c.log.find(at) != std::string::npos &&
         !fs::exists(cwd + "/install", ec));
  fs::remove_all(dir, ec);
}

// A player's copy read in place, then uninstalled or moved (2026-11-28): mw3.cfg's install= names nothing, or a
// folder no longer whole. A plain start says so in plain words on the find screen (its search, then the picker),
// never starts the game on it; --status carries the same words for the launcher. A rebuild's own copy left
// incomplete is the game's own box's, as before.
TEST(sdl_program_a_copy_read_in_place_gone_opens_the_find_screen) {
  // A player's start (no --hidden): its find screen drawn offscreen, never a window on the desktop.
  ProcessEnvVar no_window("SDL_VIDEO_DRIVER", "dummy");
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/copy_gone";
  std::error_code ec;
  fs::remove_all(dir, ec);
  const std::string copy = dir + "/My MW3 Copy";
  for (const char* d : {"/bin", "/wd", "/My MW3 Copy/video"}) fs::create_directories(dir + d, ec);
  fs::create_directory_symlink(std::string(MW3_GAME_DIR) + "/zbd", copy + "/zbd", ec);
  fs::copy_file(std::string(MW3_GAME_DIR) + "/Mech3Msg.dll", copy + "/Mech3Msg.dll", ec);
  auto run = [&](const std::vector<std::string>& args, const std::string& log, int* code) {
    int status = 0;
    *code = waited(spawn_mw3(args, log), &status, 300) && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  const std::vector<std::string> args = {"--write-dir", dir + "/wd", "--window", "640x480", "--nosound", "--no-import"};
  setenv("MW3_FIND_INSTALL", "1", 1);
  setenv("MW3_SEARCH_PROGRAM_DIR", (dir + "/bin/").c_str(), 1);
  setenv("MW3_START_ONLY", "1", 1);
  setenv("MW3_LAUNCHER_FRAMES", "600", 1);
  setenv("MW3_ORIGINAL_CATALOG", "", 1);  // the download not asked: the search, then the picker
  setenv("MW3_LAUNCHER_PICKER", "cancel", 1);
  EXPECT(sdlfe::save_install(dir + "/wd", copy));
  int code = -1;
  const std::string set = run(args, dir + "/set.log", &code);  // set up: played where it is
  EXPECT(code == 0 && set.find("mw3: start only: install " + copy) != std::string::npos);
  const std::string shown = fs::path(copy).make_preferred().string();
  // Gone: the plain words, the find screen, nothing started.
  fs::remove_all(copy, ec);
  const std::string gone = "MechWarrior 3's game files are gone from " + shown + ".";
  const std::string a = run(args, dir + "/gone.log", &code);
  std::printf("  gone: said %d, on the find screen %d, started %d\n", a.find("mw3: " + gone + " The find screen.") != std::string::npos,
              a.find("mw3: launcher: status " + gone + " Find it, or pick another copy.") != std::string::npos,
              a.find("start only: install") != std::string::npos);
  EXPECT(code == 0 && a.find("mw3: " + gone + " The find screen.") != std::string::npos);
  EXPECT(a.find("mw3: launcher: status " + gone + " Find it, or pick another copy.") != std::string::npos &&
         a.find("start only: install") == std::string::npos);
  rekit::Status st;
  const std::string sa = run({"--status", "--write-dir", dir + "/wd"}, dir + "/status.log", &code);
  EXPECT(code == 0 && rekit::parse_status(sa, &st) && st.state != rekit::Status::kReady && st.note == gone);
  // Partly gone (its zbd removed): "no longer complete", the same screen.
  fs::create_directories(copy + "/video", ec);
  fs::copy_file(std::string(MW3_GAME_DIR) + "/Mech3Msg.dll", copy + "/Mech3Msg.dll", ec);
  const std::string b = run(args, dir + "/partly.log", &code);
  const std::string partly = "mw3: MechWarrior 3's game files in " + shown + " are no longer complete";
  std::printf("  partly: said %d, started %d\n", b.find(partly) != std::string::npos, b.find("start only: install") != std::string::npos);
  EXPECT(code == 0 && b.find(partly) != std::string::npos && b.find("start only: install") == std::string::npos);
  // A rebuild's own copy left incomplete: not these words (the game's own box, as before).
  std::ofstream(copy + "/mw3-install.txt") << "x";
  const std::string c = run(args, dir + "/own.log", &code);
  EXPECT(c.find("no longer complete") == std::string::npos && c.find("are gone from") == std::string::npos);
  for (const char* v : {"MW3_FIND_INSTALL", "MW3_SEARCH_PROGRAM_DIR", "MW3_START_ONLY", "MW3_LAUNCHER_FRAMES", "MW3_ORIGINAL_CATALOG",
                        "MW3_LAUNCHER_PICKER"})
    unsetenv(v);
  if (!check::failures) fs::remove_all(dir, ec);
}

// Shift held at a plain start (2026-11-21): the find screen with the files in use said and PLAY to go on
// with them; FIND THE GAME opens the picker (the copy in use is no answer), and the pick is played where it is.
TEST(sdl_program_shift_at_start_chooses_the_files_again) {
  // A player's start (no --hidden): its find screen drawn offscreen, never a window on the desktop.
  ProcessEnvVar no_window("SDL_VIDEO_DRIVER", "dummy");
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/shift_start";
  std::error_code ec;
  fs::remove_all(dir, ec);
  const std::string other = dir + "/Other Copy";
  fs::create_directories(other + "/video", ec);
  fs::create_directories(dir + "/wd", ec);
  fs::create_directory_symlink(std::string(MW3_GAME_DIR) + "/zbd", other + "/zbd", ec);
  fs::copy_file(std::string(MW3_GAME_DIR) + "/Mech3Msg.dll", other + "/Mech3Msg.dll", ec);
  EXPECT(sdlfe::save_install(dir + "/wd", MW3_GAME_DIR));
  auto run = [&](const std::vector<std::string>& args, const std::string& log, int* code) {
    int status = 0;
    *code = waited(spawn_mw3(args, log), &status, 300) && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  const std::vector<std::string> args = {"--write-dir", dir + "/wd", "--window", "640x480", "--nosound", "--no-import"};
  setenv("MW3_START_ONLY", "1", 1);
  setenv("MW3_LAUNCHER_FRAMES", "3600", 1);
  int code = -1;
  const std::string plain = run(args, dir + "/plain.log", &code);  // no Shift: straight in
  EXPECT(code == 0 && plain.find("screen find:") == std::string::npos && plain.find("Shift held") == std::string::npos);
  setenv("MW3_SHIFT_HELD", "1", 1);
  setenv("MW3_LAUNCHER_NAV", "prev,press", 1);  // PLAY: on with the files in use
  const std::string a = run(args, dir + "/a.log", &code);
  EXPECT(code == 0 && a.find("Shift held at the start") != std::string::npos && a.find("FIND THE GAME, PICK A FILE, PICK A FOLDER, ADD FROM MY DISC, PLAY") != std::string::npos);
  EXPECT(a.find(std::string("mw3: start only: install ") + MW3_GAME_DIR) != std::string::npos);
  // FIND THE GAME: the copies on this computer (2026-11-24), their PICK A FILE (before BACK, the last), the picker,
  // another copy, played where it is (2026-11-28; was INSTALL, copied in).
  setenv("MW3_LAUNCHER_NAV", "next,press,prev,prev,prev,press", 1);
  setenv("MW3_LAUNCHER_PICKER", ("path:" + other + "/Mech3Msg.dll").c_str(), 1);
  setenv("MW3_LAUNCHER_GO", "1", 1);
  const std::string b = run(args, dir + "/b.log", &code);
  for (const char* v : {"MW3_SHIFT_HELD", "MW3_LAUNCHER_NAV", "MW3_LAUNCHER_PICKER", "MW3_LAUNCHER_GO", "MW3_START_ONLY", "MW3_LAUNCHER_FRAMES"})
    unsetenv(v);
  std::printf("  shift: play on %d; find: picker %d, copied %d, started where it is %d\n",
              a.find(std::string("start only: install ") + MW3_GAME_DIR) != std::string::npos, b.find("picker asked for") != std::string::npos,
              b.find("copied from Other Copy") != std::string::npos, b.find("start only: install " + other) != std::string::npos);
  EXPECT(b.find("screen copies: IN USE") != std::string::npos && b.find("focus PICK A FILE") != std::string::npos);
  EXPECT(code == 0 && b.find("picker asked for") != std::string::npos && b.find("copied from") == std::string::npos);
  EXPECT(b.find("mw3: start only: install " + other) != std::string::npos && !fs::exists(dir + "/wd/install", ec));
  if (!check::failures) fs::remove_all(dir, ec);
}

// GAME FILES (2026-11-02): the find screen at any time, by keys or a
// pad as by the mouse (MW3_LAUNCHER_NAV); with the install in use lacking
// its music, ADD FROM MY DISC there too. A repick of an installed copy:
// played where it is (2026-11-28, was copied in), mw3.cfg pointing there,
// the launcher's own earlier copy (<write dir>/install, its marker) removed,
// back to the games.
TEST(sdl_program_launcher_game_files_repicks) {
  auto seen = [](const std::string& log, const std::string& line) { return log.find(line) != std::string::npos; };
  const auto keys = std::vector<std::pair<std::string, std::string>>{
      {"MW3_FIND_INSTALL", "1"}, {"MW3_LAUNCHER_FRAMES", "20"}, {"MW3_LAUNCHER_NAV", "next,next,press,next,press"}};  // MW3's PLAY, its gear, its page's GAME FILES
  // The launcher's own copy in use: its data linked from the development copy.
  auto own_copy = [](const std::string& d) {
    std::error_code ec;
    std::filesystem::create_directories(d + "/wd/install/video", ec);
    std::filesystem::create_directory_symlink(std::string(MW3_GAME_DIR) + "/zbd", d + "/wd/install/zbd", ec);
    std::ofstream(d + "/wd/install/mw3-install.txt") << "test\n";
    std::ofstream(d + "/wd/install/video/intro.avi") << "x";
    std::ofstream(d + "/wd/mw3.cfg") << "install=" << d << "/wd/install\n";
    std::string why;
    rekit::write_manifest(d + "/wd/install", {}, nullptr, &why);  // what tells which files are the game's (BT-200)
  };
  const LauncherRun a = run_launcher_with("launcher_files_keys", "READY", nullptr, keys, own_copy, false);
  std::printf("GAME FILES by keys: focus %d, find screen %d\n", seen(a.log, "focus GAME FILES"),
              seen(a.log, "screen find: FIND THE GAME, PICK A FILE, PICK A FOLDER, ADD FROM MY DISC, BACK\n"));
  EXPECT(a.exited && a.args.empty());
  EXPECT(seen(a.log, "screen main: MECHWARRIOR 3, MECHWARRIOR 3 SETTINGS, PIRATE'S MOON, PIRATE'S MOON SETTINGS, MECHWARRIOR 1 ORIGINAL, MECHWARRIOR 1 ORIGINAL SETTINGS, MECHWARRIOR 1, MECHWARRIOR 1 SETTINGS, INCEPTION ORIGINAL, INCEPTION ORIGINAL SETTINGS, CHECK FOR UPDATES, QUIT\n") && seen(a.log, "focus MECHWARRIOR 3\n") &&
         seen(a.log, "focus GAME FILES\n") && seen(a.log, "screen find: FIND THE GAME, PICK A FILE, PICK A FOLDER, ADD FROM MY DISC, BACK\n"));
  // GAME FILES, then the development copy picked (played where it is).
  const auto repick = std::vector<std::pair<std::string, std::string>>{{"MW3_FIND_INSTALL", "1"},
                                                                     {"MW3_LAUNCHER_FRAMES", "1800"},
                                                                     {"MW3_LAUNCHER_NAV", "next,next,press,next,press"},
                                                                     {"MW3_LAUNCHER_PICK", MW3_GAME_DIR}};
  const LauncherRun b = run_launcher_with("launcher_files_repick", "READY", nullptr, repick, own_copy, false);
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher_files_repick";
  std::ifstream cfg(dir + "/wd/mw3.cfg");
  const std::string text((std::istreambuf_iterator<char>(cfg)), std::istreambuf_iterator<char>());
  const std::string after = b.log.substr(std::min(b.log.find("is no longer used: removed"), b.log.size()));
  std::printf("repick: copied %d, cfg %d, earlier copy removed %d, back to the games %d\n", seen(b.log, "copied from"),
              seen(text, std::string("install=") + MW3_GAME_DIR), !std::filesystem::exists(dir + "/wd/install"), seen(after, "screen main:"));
  EXPECT(b.exited && b.args.empty() && !seen(b.log, "copied from") && !std::filesystem::exists(dir + "/wd/install"));
  EXPECT(seen(text, std::string("install=") + MW3_GAME_DIR) && std::filesystem::exists(std::string(MW3_GAME_DIR) + "/zbd/reader.zbd"));
  EXPECT(seen(after, "screen main:"));
}

// The launcher's earlier copy that is a link (2026-11-28 review): its mark is the target's, so nothing is removed through
// it; the target survives and the log says "left: it is a link".
TEST(sdl_program_launcher_never_removes_through_a_link) {
  auto seen = [](const std::string& log, const std::string& line) { return log.find(line) != std::string::npos; };
  auto linked_copy = [](const std::string& d) {
    std::error_code ec;
    std::filesystem::create_directories(d + "/elsewhere/video", ec);
    std::filesystem::create_directories(d + "/wd", ec);
    std::filesystem::create_directory_symlink(std::string(MW3_GAME_DIR) + "/zbd", d + "/elsewhere/zbd", ec);
    std::ofstream(d + "/elsewhere/mw3-install.txt") << "test\n";
    std::ofstream(d + "/elsewhere/video/intro.avi") << "x";
    std::filesystem::create_directory_symlink(d + "/elsewhere", d + "/wd/install", ec);
    std::ofstream(d + "/wd/mw3.cfg") << "install=" << d << "/wd/install\n";
  };
  const auto repick = std::vector<std::pair<std::string, std::string>>{{"MW3_FIND_INSTALL", "1"},
                                                                     {"MW3_LAUNCHER_FRAMES", "1800"},
                                                                     {"MW3_LAUNCHER_NAV", "next,next,press,next,press"},
                                                                     {"MW3_LAUNCHER_PICK", MW3_GAME_DIR}};
  const LauncherRun r = run_launcher_with("launcher_files_link", "READY", nullptr, repick, linked_copy, false);
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher_files_link";
  std::printf("a linked earlier copy: left %d, target whole %d, link kept %d\n", seen(r.log, "is no longer used: left: it is a link"),
              std::filesystem::exists(dir + "/elsewhere/video/intro.avi"), std::filesystem::is_symlink(dir + "/wd/install"));
  EXPECT(r.exited && seen(r.log, "is no longer used: left: it is a link") && !seen(r.log, "is no longer used: removed"));
  EXPECT(std::filesystem::exists(dir + "/elsewhere/mw3-install.txt") && std::filesystem::exists(dir + "/elsewhere/video/intro.avi"));
  EXPECT(std::filesystem::exists(std::string(MW3_GAME_DIR) + "/zbd/reader.zbd"));
}

// The game's own status before its first frame (its first start's movie
// import, sdl_child.h set_ready_status): on the launcher's status line in
// place of the wait's "not shown a picture yet".
TEST(sdl_program_launcher_shows_the_games_status) {
  const LauncherRun r = run_launcher_with("launcher_game_status", "STATUS\nsleep 2\nREADY\nsleep 1", "500");
  std::printf("a game importing: said %d, waited quietly %d, closed %d\n",
              has(r.log, "the game says: Importing your movies (first start only): 3 of 19..."),
              !has(r.log, "no first frame from the game after"), has(r.log, "the launcher closes"));
  EXPECT(r.exited && has(r.log, "the game says: Importing your movies (first start only): 3 of 19...") &&
         !has(r.log, "no first frame from the game after") && has(r.log, "the launcher closes"));
}

// The launcher's sounds (lead's launcher list, item 4; docs/launcher.md): its own rollover and select since b6
// (assets/launcher's hover.wav and click.wav, 2026-11-26; before, the game's sfx_button2 and sfx_button6 from the
// install's sound archive), with no install found. Skipped where the machine has no audio device.
TEST(sdl_program_launcher_plays_the_menus_sounds) {
  if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return;
  const bool device = SDL_GetNumAudioDrivers() > 0 && std::string(SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "") != "dummy";
  SDL_QuitSubSystem(SDL_INIT_AUDIO);
  if (!device) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher_sounds";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  OWN_HOME(own, dir + "/home");
  std::filesystem::create_directories(dir + "/wd", ec);
  const std::string log = dir + "/sounds.log";
  setenv("MW3_LAUNCHER_MUTE", "1", 1);  // played at no volume (the machine may be streaming)
  setenv("MW3_LAUNCHER_FRAMES", "5", 1);
  setenv("MW3_FIND_INSTALL", "1", 1);  // no game files: the sounds need none
  const std::string home_was = std::getenv("HOME") ? std::getenv("HOME") : "";
  std::filesystem::create_directories(dir + "/home", ec);
  setenv("HOME", (dir + "/home").c_str(), 1);  // nothing of this computer's for a search to find
  const pid_t pid = spawn_launcher({"--write-dir", dir + "/wd", "--window", "640x480", "--hidden"}, log);
  setenv("HOME", home_was.c_str(), 1);
  unsetenv("MW3_FIND_INSTALL");
  unsetenv("MW3_LAUNCHER_FRAMES");
  unsetenv("MW3_LAUNCHER_MUTE");
  int status = 0;
  EXPECT(pid > 0 && waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
  std::ifstream f(log);
  const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  const size_t at = text.find("the menu's sounds from ");
  std::printf("launcher sounds: %s\n", at == std::string::npos ? "none" : text.substr(at, text.find('\n', at) - at).c_str());
  const size_t eol = at == std::string::npos ? at : text.find('\n', at);
  EXPECT(at != std::string::npos && text.substr(at, eol - at).find("assets/launcher (2 of 2)") != std::string::npos);
  EXPECT(text.find("Found MechWarrior 3 at") == std::string::npos);  // and no game files were found
}

// A check that loses its window's focus still runs to its end (lead, after
// the launcher hand-over test hung 28 min on a Mac with another app in front,
// and a scheduled --shot run on the PC the same way): the original pauses on
// deactivation (0x00590c00) and waits for the window again, which a run
// that ends by itself never gets. MW3_FOCUS_LOST_AT puts the focus loss in
// at a pass of the pump; --frames must still end the run.
TEST(sdl_program_check_runs_on_without_focus) {
  const std::string dir = std::string(MW3_TEST_TMP) + "/focus_lost";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir + "/wd", ec);
  const std::string log = dir + "/run.log";
  setenv("MW3_FOCUS_LOST_AT", "30", 1);
  const pid_t pid = spawn_mw3({"--no-launcher", "--write-dir", dir + "/wd", "--window", "640x480", "--nosound", "--frames", "150"}, log);
  unsetenv("MW3_FOCUS_LOST_AT");
  int status = 0;
  bool ended = false;
  const auto start = std::chrono::steady_clock::now();
  while (pid > 0) {
    if (waitpid(pid, &status, WNOHANG) == pid) {
      ended = true;
      break;
    }
    if (std::chrono::steady_clock::now() - start > std::chrono::seconds(90)) {
      kill(pid, SIGKILL);
      waitpid(pid, &status, 0);
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  std::ifstream f(log);
  const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  const bool lost = text.find("focus lost (MW3_FOCUS_LOST_AT)") != std::string::npos;
  std::printf("focus lost at pass 30: %s; the run %s\n", lost ? "yes" : "no", ended ? "ended by itself" : "hung (killed)");
  EXPECT(lost && ended && WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

// Playtest W4 in the real program (hidden: fullscreen's rules, the menus hold the mouse): the window without
// the focus until the pump's 60th pass (MW3_FOCUS_AT). The mouse is not taken before, and is taken when the
// focus comes, with no focus event.
TEST(sdl_program_mouse_waits_for_the_focus) {
  const std::string dir = std::string(MW3_TEST_TMP) + "/focus_wait";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir + "/wd", ec);
  auto run = [&](const char* at, const char* name) {
    const std::string log = dir + "/" + name + ".log";
    if (at) setenv("MW3_FOCUS_AT", at, 1);
    const pid_t pid = spawn_mw3({"--no-launcher", "--write-dir", dir + "/wd", "--hidden", "--nosound", "-nofmv", "--frames", "150"}, log);
    unsetenv("MW3_FOCUS_AT");
    int status = 0;
    EXPECT(waited(pid, &status, 120) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  const size_t none = std::string::npos;
  const std::string a = run("60", "a");
  const size_t waits = a.find("mw3: focus: the window does not have the focus"), given = a.find("mw3: focus given (MW3_FOCUS_AT)");
  const size_t now = a.find("mw3: focus: the window has the focus: the mouse is taken now"), taken = a.find("mw3: mouse: taken (");
  std::printf("  waits %d, given %d, has it %d, taken %d\n", waits != none, given != none, now != none, taken != none);
  EXPECT(waits != none && given != none && now != none && taken != none && waits < given && given < now && given < taken);
  EXPECT(a.find("mw3: mouse: taken (", taken + 1) == none);  // once
  // With the focus from the start (pass 0): taken at once, nothing waited for.
  const std::string b = run("0", "b");
  EXPECT(b.find("mw3: mouse: taken (") != none && b.find("does not have the focus") == none);
}

#if !defined(_WIN32)
// MECHWARRIOR 1 (MechWarrior 1 Remake's `mw1` beside the launcher, here a stand-in script by MW3_MW1_BIN; docs/launcher.md,
// MechWarrior 1). It needs MW3 and Pirate's Moon, as the launcher sees them (greyed and said otherwise), and the 1989
// game. A Remake that serves its setup (its status says setup 1, launcher split b5) has its MechWarrior (1989) found
// and copied in on the launcher's screens through its own setup, and is started with the others' copies (--with). An
// older one is started with the three installs as before, mw3.cfg's mw1_game= taken as it is; without one, its PLAY
// offers its update (the finder that gave it one went with the raw port in b5), or says so. Nothing else is started.
TEST(sdl_program_launcher_starts_mechwarrior_1) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher_mw1";
  const std::string mw3 = MW3_GAME_DIR, pm = (fs::path(MW3_GAME_DIR).parent_path() / "pm").string();
  std::error_code ec;
  if (!fs::is_regular_file(pm + "/Mech3.exe", ec)) {
    std::printf("launcher mw1: no game/pm: skipped\n");
    return;
  }
  fs::remove_all(dir, ec);
  fs::create_directories(dir + "/wd", ec);
  fs::create_directories(dir + "/game", ec);
  std::ofstream(dir + "/game/BTECH.EXE") << "x";
  const std::string mw1 = dir + "/mw1", pm_bin = dir + "/mw3pm";
  // The stand-in: its status (only with `served` there: an older Remake answers none), its served setup's asks, and a
  // plain start's arguments, each logged.
  {
    std::ofstream sh(mw1);
    sh << "#!/bin/sh\nR='" << dir << "'\n"
       << "case \"$1\" in\n"
          "--status) echo \"$*\" >> \"$R/asked\"; [ -f \"$R/served\" ] || exit 0\n"
          "  if [ -f \"$R/has1989\" ]; then F='{\"state\": \"ready\", \"where\": \"'$R'/game\"}'; "
          "else F='{\"state\": \"missing\", \"missing\": [\"MechWarrior (1989)\"]}'; fi\n"
          "  echo '{\"kit\": 1, \"game\": \"mech1-remake\", \"version\": \"mw1-v1.2.0\", \"files\": '\"$F\"', \"first_run\": {\"pending\": []}, "
          "\"needs\": [\"mech3-pm\", \"mech3\"], \"setup\": 1, \"play\": 1}'; exit 0;;\n"
          "--setup) echo \"$*\" >> \"$R/asked\"; case \"$2\" in\n"
          "  --describe) echo '{\"done\": true, \"ok\": true, \"title\": \"MechWarrior (1989)\", \"pick_words\": \"its folder or a download\", "
          "\"find_sub\": \"A download (.zip)\", \"find_words\": \"Show us your MechWarrior (1989).\"}';;\n"
          "  --search) echo '{\"done\": true, \"ok\": true}';;\n"
          "  --look) echo '{\"done\": true, \"ok\": true, \"words\": \"MechWarrior (1989) folder.\", \"into\": \"'$R'/game\"}';;\n"
          "  --install) : > \"$R/has1989\"; echo '{\"done\": true, \"ok\": true, \"where\": \"'$R'/game\", \"summary\": \"MechWarrior (1989) is set up.\"}';;\n"
          "  esac; exit 0;;\nesac\necho \"$*\" > \"$R/args.txt\"\nexit 0\n";
    sh << "MW3-PROGRAM" << "-VERSION:mw1-v1.0.0" << '\0';  // its version as a build holds it, read by the launcher
  }
  std::ofstream(pm_bin) << "#!/bin/sh\nexit 0\n";
  fs::permissions(mw1, fs::perms::owner_all, ec);
  fs::permissions(pm_bin, fs::perms::owner_all, ec);
  setenv("MW3_PM_WRITE_DIR", (dir + "/pmwd").c_str(), 1);  // never the player's own
  auto read = [](const std::string& f) {
    std::ifstream in(f);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  };
  auto seen = [](const std::string& log, const std::string& w) { return log.find(w) != std::string::npos; };
  // --launcher-mw1: MECHWARRIOR 1 pressed once. `served`: the stand-in answers as a b5 Remake; `extra`: more env.
  auto run = [&](bool installs, const char* name, bool mw1_set, bool served, std::vector<std::pair<std::string, std::string>> extra = {}) {
    {
      std::ofstream cfg(dir + "/wd/mw3.cfg", std::ios::trunc);
      if (mw1_set) cfg << "mw1_game=" << dir << "/game\n";
      if (installs) cfg << "install=" << mw3 << "\npm_install=" << pm << "\n";
    }
    for (const char* f : {"/args.txt", "/asked", "/served"}) fs::remove(dir + f, ec);
    if (served) std::ofstream(dir + "/served") << "x";
    std::vector<std::pair<std::string, std::string>> env{{"MW3_MW1_BIN", mw1}, {"MW3_PM_BIN", pm_bin}, {"MW3_FIND_INSTALL", "1"}};
    for (auto& e : extra) env.push_back(e);
    for (auto& [k, v] : env) setenv(k.c_str(), v.c_str(), 1);
    const std::string log = dir + "/" + name + ".log";
    const pid_t pid = spawn_launcher({"--write-dir", dir + "/wd", "--launcher-mw1", "--window", "640x480", "--nosound", "--hidden"}, log);
    for (auto& e : env) unsetenv(e.first.c_str());
    int status = 0;
    EXPECT(waited(pid, &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    return read(log);
  };
  // An older Remake (no status answer), the three there: started with them, as before.
  {
    const std::string text = run(true, "ready", true, false);
    const std::string args = read(dir + "/args.txt");
    std::printf("launcher mw1 older: given \"%s\"\n", args.substr(0, args.find('\n')).c_str());
    EXPECT(seen(text, "MechWarrior 1 at " + mw1) && seen(text, "entry MECHWARRIOR 1: Ready, mw1-v1.0.0: " + dir + "/game"));
    EXPECT(seen(text, ", MechWarrior 1 mw1-v1.0.0\n") && seen(text, "MechWarrior 1 exited (0)"));
    // No MW1 Rebuild: its INSTALL (greyed here: a check run asks no server).
    EXPECT(seen(text, "entry MECHWARRIOR 1 ORIGINAL: Not installed: Can't reach the server: the gear"));
    EXPECT(args.rfind("--install " + pm + " --mw3-install ", 0) == 0 && seen(args, " --mw1-game " + dir + "/game --no-launcher"));
  }
  // No MW3 named (Pirate's Moon may still be found on this machine): said on its line, and a press starts nothing.
  {
    const std::string text = run(false, "needs", true, false);
    EXPECT(seen(text, "entry MECHWARRIOR 1: Not ready: needs MechWarrior 3") && !seen(text, "MechWarrior 1 started"));
    EXPECT(!fs::exists(dir + "/args.txt"));
  }
  // The three there but no MechWarrior (1989) kept: an older Remake can't be given one now. Said on its line and on
  // PLAY (no update known in a check run: no server), nothing started.
  {
    const std::string text = run(true, "too_old", false, false);
    EXPECT(seen(text, "entry MECHWARRIOR 1: Not set up: update MechWarrior 1 Remake to find your MechWarrior (1989)"));
    EXPECT(seen(text, "MechWarrior 1 Remake mw1-v1.0.0 cannot be given its MechWarrior (1989): said"));
    EXPECT(!seen(text, "MechWarrior 1 started") && !fs::exists(dir + "/args.txt"));
  }
  // A Remake that serves its setup, its 1989 game in: its status asked with the others' copies, started with them;
  // no install of the launcher's own given.
  {
    std::ofstream(dir + "/has1989") << "x";
    const std::string text = run(true, "served", false, true);
    const std::string args = read(dir + "/args.txt"), asked = read(dir + "/asked");
    std::printf("launcher mw1 served: asked \"%s\", given \"%s\"\n", asked.substr(0, asked.find('\n')).c_str(), args.substr(0, args.find('\n')).c_str());
    EXPECT(seen(asked, "--status --with mech3=") && seen(asked, " --with mech3-pm=" + pm + "\n"));
    EXPECT(seen(text, "entry MECHWARRIOR 1: Ready, mw1-v1.0.0: " + dir + "/game") && seen(text, "MechWarrior 1 exited (0)"));
    EXPECT(args.rfind("--with mech3=", 0) == 0 && seen(args, " --with mech3-pm=" + pm + " --no-launcher --window 640x480 --nosound --hidden"));
    EXPECT(!seen(args, "--mw1-game") && !seen(args, "--mw3-install") && !seen(asked, "--setup"));
    // Without MW3 the launcher's own view says what it needs, whatever the Remake's status says of its own files.
    const std::string none = run(false, "served_needs", false, true);
    EXPECT(seen(none, "entry MECHWARRIOR 1: Not ready: needs MechWarrior 3") && !fs::exists(dir + "/args.txt"));
  }
  // Its 1989 game not in yet: PLAY opens its own setup on the launcher's screens; the pick (MW3_LAUNCHER_PICK) looked
  // at and installed by the Remake itself, then the game started.
  {
    fs::remove(dir + "/has1989", ec);
    const std::string text = run(true, "served_setup", false, true, {{"MW3_LAUNCHER_PICK", dir + "/game"}});
    const std::string asked = read(dir + "/asked"), args = read(dir + "/args.txt");
    EXPECT(seen(text, "entry MECHWARRIOR 1: Not found yet: click to find your MechWarrior (1989)"));
    EXPECT(seen(text, "games: mw1: its game files, on the launcher's screens") && seen(text, "work: INSTALLING MECHWARRIOR 1 REMAKE"));
    EXPECT(seen(asked, "--setup --describe\n") && seen(asked, "--setup --look " + dir + "/game\n") && seen(asked, "--setup --install " + dir + "/game"));
    EXPECT(seen(text, "MechWarrior (1989) is set up.") && seen(args, "--with mech3-pm=" + pm));
  }
  // GAME FILES (MW3_LAUNCHER_FILES=mw1) on a Remake that serves its setup: its own setup, on the launcher's screens.
  {
    const std::string text = run(true, "served_files", false, true, {{"MW3_LAUNCHER_FILES", "mw1"}, {"MW3_LAUNCHER_FRAMES", "30"}});
    EXPECT(seen(text, "games: mw1: its game files, on the launcher's screens"));
  }
  unsetenv("MW3_PM_WRITE_DIR");
}

// An older Remake without its MechWarrior (1989) and a newer release out (here a stand-in list, MW3_GAMES_API): its
// PLAY starts its update, not a dead end (b5).
TEST(sdl_program_launcher_offers_an_older_remake_its_update) {
  namespace fs = std::filesystem;
  const std::string mw3 = MW3_GAME_DIR, pm = (fs::path(MW3_GAME_DIR).parent_path() / "pm").string();
  std::error_code ec;
  if (!fs::is_regular_file(pm + "/Mech3.exe", ec)) {
    std::printf("launcher mw1 update: no game/pm: skipped\n");
    return;
  }
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher_mw1_update";
  const auto lay = [&](const std::string& d) {
    fs::create_directories(d + "/games/mw1");
    std::ofstream(d + "/games/mw1/mw1") << "#!/bin/sh\necho \"$*\" >> \"" << d << "/mw1-ran\"\nexit 0\n";
    fs::permissions(d + "/games/mw1/mw1", fs::perms::owner_all);
    std::ofstream(d + "/games/mw1/rebuild-game.txt") << "# x\ngame=mw1\ntag=mw1-v1.0.7\nfile=x\nsha256=x\nfrom=github\n";
    fs::create_directories(d + "/api");
    for (const char* repo : {"mech3-re", "mech3-pm-re", "mech1-re", "inception-re", "inception-remake-re"}) std::ofstream(d + "/api/" + repo + ".json") << "[]";
#if defined(__APPLE__)
    const std::string tail = "-mac.dmg";
#else
    const std::string tail = "-x86_64.AppImage";
#endif
    std::ofstream(d + "/api/mech1-remake-re.json") << "[{\"tag_name\": \"mw1-v1.0.9\", \"draft\": false, \"prerelease\": false, \"body\": \"x\", "
                                                   << "\"assets\": [{\"name\": \"MW1-Remake-mw1-v1.0.9" << tail << "\", \"size\": 1000, \"browser_download_url\": \"file://" << d
                                                   << "/x\"}, {\"name\": \"SHA256SUMS\", \"size\": 10, \"browser_download_url\": \"file://" << d << "/s\"}]}]";
    fs::create_directories(d + "/wd/music");
    std::ofstream(d + "/wd/music/track02.wav") << "x";
    std::ofstream(d + "/wd/mw3.cfg") << "install=" << mw3 << "\npm_install=" << pm << "\n";
  };
  const std::string pm_bin = dir + "-pm";
  std::ofstream(pm_bin) << "#!/bin/sh\nexit 0\n";
  fs::permissions(pm_bin, fs::perms::owner_all, ec);
  const LauncherRun r = run_launcher_with("launcher_mw1_update", "exit 0", nullptr,
                                          {{"MW3_GAMES_API", "file://" + dir + "/api/{repo}.json"}, {"MW3_GAMES_DIR", dir + "/games"},
                                           {"MW3_PM_BIN", pm_bin}, {"MW3_PM_WRITE_DIR", dir + "/pmwd"}, {"MW3_MW1_BIN", ""},
                                           {"MW3_FIND_INSTALL", "1"}, {"MW3_LAUNCHER_FRAMES", "300"}, {"MW3_LAUNCHER_NAV_LATE", "1"},
                                           {"MW3_LAUNCHER_NAV", "next,next,next,next,next,press"}},  // MW1 ORIGINAL greyed: passed over
                                          lay, false);
  for (size_t at = 0; (at = r.log.find("focus ", at)) != std::string::npos; ++at) std::printf("    %s\n", r.log.substr(at, r.log.find('\n', at) - at).c_str());
  EXPECT(r.exited && r.log.find("focus MECHWARRIOR 1\n") != std::string::npos);
  EXPECT(r.log.find("cannot be given its MechWarrior (1989): its update offered") != std::string::npos);
  EXPECT(r.log.find("work: UPDATING MECHWARRIOR 1 REMAKE") != std::string::npos && !fs::exists(dir + "/mw1-ran"));
}
#endif

#if !defined(_WIN32)  // posix_spawn (ours, not on Windows)
// PIRATE'S MOON (docs/launcher.md): "Coming later" with no mw3pm beside the
// launcher; with one, started on the folder pm_install= keeps, with nothing of
// MW3's, in a folder any player might pick; a pm_install= that no longer holds
// the game: not started, the setting stays (an older program, b6: not looked for elsewhere).
TEST(sdl_program_launcher_starts_pirates_moon) {
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher pm's caf\xc3\xa9";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  OWN_HOME(own, dir + "/home");
  std::filesystem::create_directories(dir + "/wd", ec);
  setenv("MW3_PM_WRITE_DIR", (dir + "/pmwd").c_str(), 1);  // never the player's own
  std::filesystem::path install = std::filesystem::path(MW3_GAME_DIR).parent_path() / "pm";
  const bool have_pm = std::filesystem::is_regular_file(install / "Mech3.exe", ec);
  if (!have_pm) {
    std::printf("launcher pm: no game/pm: skipped\n");
    return;
  }
  auto cfg = [&](const std::string& folder) {
    std::ofstream c(dir + "/wd/mw3.cfg");
    c << "pm_install=" << folder << "\n";
  };
  auto run = [&](const char* name) {
    const std::string log = dir + "/" + name + ".log";
    const pid_t pid = spawn_launcher({"--write-dir", dir + "/wd", "--launcher-pm", "--window", "640x480", "--hidden", "--nosound"}, log);
    int status = 0;
    EXPECT(pid > 0 && waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  // Without mw3pm: the entry does nothing.
  cfg(install.string());
  unsetenv("MW3_PM_BIN");
  std::string text = run("none");
  EXPECT(text.find("Pirate's Moon") == std::string::npos);

  // With it.
  const std::string pm = dir + "/mw3pm";
  {
    std::ofstream sh(pm);
    sh << "#!/bin/sh\nfor a in \"$@\"; do echo \"$a\"; done > \"" << dir << "/args.txt\"\nexit 0\n";
  }
  std::filesystem::permissions(pm, std::filesystem::perms::owner_all, ec);
  setenv("MW3_PM_BIN", pm.c_str(), 1);
  text = run("with");
  std::vector<std::string> args;
  {
    std::ifstream af(dir + "/args.txt");
    for (std::string a; std::getline(af, a);) args.push_back(a);
  }
  std::printf("launcher pm: %zu arguments, ended \"%s\"\n", args.size(), text.find("Pirate's Moon exited (0)") != std::string::npos ? "exited 0" : "?");
  EXPECT(text.find("Pirate's Moon exited (0)") != std::string::npos);
  EXPECT(args.size() >= 3 && args[0] == "--install" && args[1] == install.string() && args[2] == "--no-launcher");
  // Its own folder, the one this launcher was given (MW3_PM_WRITE_DIR), never MW3's.
  EXPECT(args.size() >= 5 && args[3] == "--write-dir" && args[4] == dir + "/pmwd");
  // MW3's folder only as the other game's, where a mod imported for MW3 is handed (W15), never as its own.
  for (size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--other-write-dir" || args[i] == "--other-install") {
      ++i;
      continue;
    }
    EXPECT(args[i].find(dir + "/wd") == std::string::npos);
  }

  // A folder that is not there: no start, the setting left alone (with no
  // Pirate's Moon anywhere the search looks: an empty HOME).
  std::filesystem::remove(dir + "/args.txt", ec);
  cfg(dir + "/gone");
  const std::string home_was = std::getenv("HOME") ? std::getenv("HOME") : "";
  std::filesystem::create_directories(dir + "/emptyhome", ec);
  setenv("HOME", (dir + "/emptyhome").c_str(), 1);
  EXPECT(run("gone").find("no Pirate's Moon install found") != std::string::npos);
  setenv("HOME", home_was.c_str(), 1);
  EXPECT(!std::filesystem::exists(dir + "/args.txt", ec));
  std::ifstream kept(dir + "/wd/mw3.cfg");
  std::string line;
  std::getline(kept, line);
  EXPECT(line == "pm_install=" + dir + "/gone");
  // Our own copy first (2026-11-24, issue #10's rule): with the game in Pirate's Moon's own folder (its install), an
  // older pm_install= elsewhere that still holds it is passed over, and mw3.cfg follows ours.
  std::filesystem::remove(dir + "/args.txt", ec);
  std::filesystem::create_directories(dir + "/pmwd/install", ec);  // a folder of its own, its contents linked
  for (const auto& e : std::filesystem::directory_iterator(install, ec))
    std::filesystem::create_symlink(e.path(), dir + "/pmwd/install/" + e.path().filename().string(), ec);
  cfg(install.string());
  text = run("own");
  args.clear();
  {
    std::ifstream af(dir + "/args.txt");
    for (std::string a; std::getline(af, a);) args.push_back(a);
  }
  std::ifstream after(dir + "/wd/mw3.cfg");
  const std::string after_cfg((std::istreambuf_iterator<char>(after)), std::istreambuf_iterator<char>());
  std::printf("launcher pm own copy first: started on %s\n", args.size() > 1 ? args[1].c_str() : "?");
  EXPECT(args.size() >= 2 && args[0] == "--install" && args[1] == dir + "/pmwd/install");
  EXPECT(text.find("Pirate's Moon in our folder " + dir + "/pmwd/install, not " + install.string() + ": ours in use") != std::string::npos);
  EXPECT(after_cfg.find("pm_install=" + dir + "/pmwd/install\n") != std::string::npos);
  unsetenv("MW3_PM_BIN");
  unsetenv("MW3_PM_WRITE_DIR");
}
#endif

#if !defined(_WIN32)  // posix_spawn (ours, not on Windows)
// Pirate's Moon found by itself (docs/launcher.md, Pirate's Moon as MechWarrior
// 3, sitting 1): a HOME with a Wine prefix holding MechWarrior 3 and, under
// Pirate's Moon's folder name, MechWarrior 3's data again (searched first),
// and a Mac CrossOver bottle holding Pirate's Moon. Each game's search lists its own places; read by
// map_source, Pirate's Moon is the bottle's and never the MW3 copy. Since b6 the launcher does not search for an
// older Pirate's Moon (no "setup": 1): with no pm_install= it says to update it, nothing copied or started.
TEST(sdl_program_launcher_finds_pirates_moon) {
  namespace fs = std::filesystem;
  const fs::path mw3 = fs::path(MW3_GAME_DIR), pmdir = mw3.parent_path() / "pm";
  std::error_code ec;
  if (!fs::is_regular_file(pmdir / "Mech3.exe", ec)) {
    std::printf("launcher finds pm: no game/pm: skipped\n");
    return;
  }
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher finds pm", home = dir + "/home";
  fs::remove_all(dir, ec);
  OWN_HOME(own, dir + "/home");
  const fs::path wine = fs::path(home) / ".wine/drive_c/Program Files/MicroProse/MechWarrior 3";
  const fs::path bottle = fs::path(home) / "Library/Application Support/CrossOver/Bottles/Games/drive_c/Program Files/MicroProse/MechWarrior 3 Pirate's Moon";
  // MW3's data under a PM name, in the prefix searched first: never taken.
  const fs::path decoy = fs::path(home) / ".wine/drive_c/Program Files/MicroProse/MechWarrior 3 Pirate's Moon";
  for (const fs::path& p : {wine, bottle, decoy}) fs::create_directories(p.parent_path(), ec);
  fs::create_directory_symlink(fs::canonical(mw3, ec), wine, ec);
  fs::create_directory_symlink(fs::canonical(pmdir, ec), bottle, ec);
  fs::create_directory_symlink(fs::canonical(mw3, ec), decoy, ec);
  const std::string home_was = std::getenv("HOME") ? std::getenv("HOME") : "";
  setenv("HOME", home.c_str(), 1);
  const std::vector<std::string> pm_places = sdlfe::install_candidates(true), mw3_places = sdlfe::install_candidates(false);
  auto has = [](const std::vector<std::string>& v, const fs::path& p) { return std::find(v.begin(), v.end(), p.string()) != v.end(); };
  EXPECT(has(pm_places, bottle) && has(pm_places, decoy) && !has(pm_places, wine));
  EXPECT(has(mw3_places, wine) && !has(mw3_places, bottle));
  std::string found;
  for (const std::string& d : pm_places) {
    const mech3::source::Found f = mech3::source::map_source(d);
    if (found.empty() && f.kind == mech3::source::Found::kInstall && f.game == mech3::source::Found::kPiratesMoon && f.on_disk)
      found = d;
  }
  std::printf("launcher finds pm: %zu places for PM, %zu for MW3; PM read in %s\n", pm_places.size(), mw3_places.size(), found.c_str());
  EXPECT(found == bottle.string());
  // The launcher, mw3.cfg without pm_install=: found, saved, started there.
  fs::create_directories(dir + "/wd", ec);
  const std::string pm = dir + "/mw3pm";
  {
    std::ofstream sh(pm);
    sh << "#!/bin/sh\nfor a in \"$@\"; do echo \"$a\"; done > \"" << dir << "/args.txt\"\nexit 0\n";
  }
  fs::permissions(pm, fs::perms::owner_all, ec);
  setenv("MW3_PM_BIN", pm.c_str(), 1);
  setenv("MW3_PM_WRITE_DIR", (dir + "/pmwd").c_str(), 1);
  setenv("MW3_LAUNCHER_GO", "1", 1);
  const std::string log = dir + "/launcher.log";
  const pid_t pid = spawn_launcher({"--write-dir", dir + "/wd", "--launcher-pm", "--window", "640x480", "--hidden", "--nosound"}, log);
  int status = 0;
  EXPECT(pid > 0 && waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
  unsetenv("MW3_PM_BIN");
  unsetenv("MW3_PM_WRITE_DIR");
  unsetenv("MW3_LAUNCHER_GO");
  setenv("HOME", home_was.c_str(), 1);
  std::ifstream lf(log);
  const std::string text((std::istreambuf_iterator<char>(lf)), std::istreambuf_iterator<char>());
  std::ifstream cf(dir + "/wd/mw3.cfg");
  const std::string cfg((std::istreambuf_iterator<char>(cf)), std::istreambuf_iterator<char>());
  std::vector<std::string> args;
  {
    std::ifstream af(dir + "/args.txt");
    for (std::string a; std::getline(af, a);) args.push_back(a);
  }
  const std::string copy = dir + "/pmwd/install";
  std::printf("launcher finds pm: searched %d, copied %d, started %d\n", text.find("Pirate's Moon found at ") != std::string::npos,
              fs::exists(copy, ec), !args.empty());
  EXPECT(text.find("no Pirate's Moon install found") != std::string::npos);
  EXPECT(text.find("Pirate's Moon found at ") == std::string::npos && text.find("found plate: ") == std::string::npos);
  EXPECT(cfg.find("pm_install=") == std::string::npos && !fs::exists(copy, ec) && args.empty());
}
#endif

#if !defined(_WIN32)  // posix_spawn (ours, not on Windows)
// MechWarrior 3's PLAY checked before it starts, as Pirate's Moon's (lead 2026-11-10): an install without
// Mech3Msg.dll is logged and handed to mw3, which says so in its own box; one missing a world shows its note once
// (its OK pressed by --launcher-play) and starts, the next start only logging it. An older program (no "setup": 1)
// is not checked by the launcher since b6: mw3.cfg's copy is handed over as it is, its own start says what is wrong.
TEST(sdl_program_launcher_checks_mechwarrior3) {
  namespace fs = std::filesystem;
  std::error_code ec;
  if (!fs::is_regular_file(std::string(MW3_GAME_DIR) + "/Mech3Msg.dll", ec)) {  // a checkout without game/ linked in
    std::printf("launcher mw3 checks: no game/mw3-1.2: skipped\n");
    return;
  }
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher mw3 checks";
  fs::remove_all(dir, ec);
  fs::create_directories(dir + "/wd", ec);
  auto copy = [&](const std::string& name, const std::string& gone) {
    const fs::path to = fs::path(dir) / name;
    fs::create_directories(to);
    for (const auto& e : fs::recursive_directory_iterator(MW3_GAME_DIR)) {
      const std::string rel = fs::relative(e.path(), MW3_GAME_DIR).generic_string();
      if (rel == gone) continue;
      if (e.is_directory()) fs::create_directories(to / rel);
      else fs::create_symlink(e.path(), to / rel);
    }
    return to.string();
  };
  const std::string game = dir + "/mw3";
  auto stand_in = [&](bool ours) {  // ours: answers its status as mw3 (b2); else an older program, checked as before
    std::ofstream(game) << "#!/bin/sh\n" << (ours ? kAsksAsMw3 : "") << "echo started >> \"" << dir << "/started.txt\"\nexit 0\n"
                        << (ours ? kVersionLine : "");
    fs::permissions(game, fs::perms::owner_all, ec);
  };
  stand_in(false);
  setenv("MW3_GAME_BIN", game.c_str(), 1);
  setenv("MW3_NO_IMPORT", "1", 1);
  setenv("MW3_LAUNCHER_FRAMES", "300", 1);  // a refused start ends here
  auto starts = [&]() {
    std::ifstream f(dir + "/started.txt");
    int n = 0;
    for (std::string l; std::getline(f, l);) ++n;
    return n;
  };
  auto run = [&](const std::string& install, const char* name) {
    std::ofstream(dir + "/wd/mw3.cfg", std::ios::app) << "install=" << install << "\n";
    const std::string log = dir + "/" + name + ".log";
    const pid_t pid = spawn_launcher({"--write-dir", dir + "/wd", "--launcher-play", "--window", "640x480", "--hidden", "--nosound"}, log);
    int status = 0;
    EXPECT(pid > 0 && waitpid(pid, &status, 0) == pid && WIFEXITED(status));
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  const std::string nomsg = copy("nomsg", "Mech3Msg.dll");
  std::string text = run(nomsg, "nomsg");
  EXPECT(text.find("(an older program: not checked)") != std::string::npos && text.find("cannot start") == std::string::npos &&
         starts() == 1);  // mw3's own box says it
  // From its status (b2): its find takes the copy, its start check's refusal is mw3's own to say; started, no notes.
  stand_in(true);
  text = run(nomsg, "nomsg status");
  EXPECT(text.find("games: mw3: status ready") != std::string::npos && text.find("Found MechWarrior 3 at " + nomsg + ".") != std::string::npos &&
         text.find("notes shown") == std::string::npos && starts() == 2);
  const std::string noc2 = copy("noc2", "zbd/c2/gamez.zbd");
  text = run(noc2, "first");
  EXPECT(text.find("note: The missions of operation 2 are missing") != std::string::npos &&
         text.find("MechWarrior 3's notes shown") != std::string::npos && starts() == 3);
  text = run(noc2, "second");
  EXPECT(text.find("note: The missions of operation 2") != std::string::npos && text.find("notes shown") == std::string::npos && starts() == 4);
  for (const char* k : {"MW3_GAME_BIN", "MW3_NO_IMPORT", "MW3_LAUNCHER_FRAMES"}) unsetenv(k);
  fs::remove_all(dir, ec);
}
#endif
#endif  // !_WIN32: the updater's own tests, from here to the Mac's install, run on Windows too (curl.exe, file://)

// The updater's fetch (docs/launcher.md, Updates, sitting 1): the system's curl as a child, its arguments an array.
// A file:// fixture read only when allowed (checks), a missing one said in curl's words, an http address refused.
// 2026-11-23: the launcher's checks flashed a console for each curl on Windows. A helper program starts
// quietly (on Windows SDL's background flag, CREATE_NO_WINDOW) and its real exit code still comes back (the flag
// alone reports 0, and curl's code is how a failed check is told).
TEST(sdl_update_helpers_start_quietly_with_their_exit_code) {
#if defined(_WIN32)
  const char* comspec = std::getenv("ComSpec");
  const std::string shell = comspec ? comspec : "C:\\Windows\\System32\\cmd.exe";
  const char* args[] = {shell.c_str(), "/c", "exit 3", nullptr};
#else
  const char* args[] = {"/bin/sh", "-c", "exit 3", nullptr};
#endif
  const SDL_PropertiesID props = SDL_CreateProperties();
  SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, const_cast<char**>(args));
  SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
  SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
  SDL_Process* p = sdlfe::start_quiet(props);
  SDL_DestroyProperties(props);
  EXPECT(p != nullptr);
  if (!p) return;
#if defined(_WIN32)
  EXPECT(SDL_GetBooleanProperty(SDL_GetProcessProperties(p), SDL_PROP_PROCESS_BACKGROUND_BOOLEAN, false));  // no console
#endif
  int code = -1;
  EXPECT(sdlfe::wait_quiet(p, true, &code));
  std::printf("  exit code %d\n", code);
  EXPECT(code == 3);
  SDL_DestroyProcess(p);
}

TEST(sdl_update_fetch_by_curl) {
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path dir = fs::path(MW3_TEST_TMP) / "update_fetch";
  fs::create_directories(dir, ec);
  std::ofstream(dir / "releases.json") << "[{\"tag_name\":\"v9.9.9\",\"draft\":false,\"prerelease\":false,\"body\":\"New.\",\"assets\":[]}]";
  std::string out, error;
  const std::string url = "file://" + (dir / "releases.json").string();
  EXPECT(sdlfe::curl_get(url, 10, &out, &error, true) && out.find("v9.9.9") != std::string::npos);
  EXPECT(!sdlfe::curl_get(url, 10, &out, &error, false) && error == "not an https address");
  EXPECT(!sdlfe::curl_get("file://" + (dir / "gone.json").string(), 10, &out, &error, true) && !error.empty() && out.empty());
  std::printf("  a missing file: %s\n", error.c_str());
  EXPECT(!sdlfe::curl_get("http://localhost:9/x", 10, &out, &error, false) && !error.empty());  // https only
  std::printf("  http: %s\n", error.c_str());
  fs::remove_all(dir, ec);
}

// The updater's download (sitting 3) on file:// fixtures: this platform's package and the release's SHA256SUMS
// fetched, the package checked against its line; a wrong sum, no sums, no line, no package and a cancel each
// install nothing, leave nothing behind, and say why.
TEST(sdl_update_download_and_its_check) {
  namespace fs = std::filesystem;
  namespace u = upgrades::update;
  std::error_code ec;
  const fs::path dir = fs::path(MW3_TEST_TMP) / "update_download";
  fs::remove_all(dir, ec);
  fs::create_directories(dir / "release", ec);
  const char* names[] = {"MW3-Rebuild-Setup-9.0.0.exe", "MW3-Rebuild-9.0.0-mac.dmg", "MW3-Rebuild-9.0.0-x86_64.AppImage"};
  const std::string ours = names[u::this_platform() == u::Platform::kWindows ? 0 : u::this_platform() == u::Platform::kMac ? 1 : 2];
  const std::string bytes(300000, 'p');
  std::ofstream(dir / "release" / ours, std::ios::binary) << bytes;
  const std::string sum = mech3::sha256_hex(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size());
  const auto sums = [&](const std::string& text) { std::ofstream(dir / "release" / "SHA256SUMS") << text; };
  const auto url = [&](const std::string& n) { return "file://" + (dir / "release" / n).string(); };
  u::Release r;
  r.tag = "v9.0.0";
  r.assets = {{"mw3-9.0.0-win64.zip", url("nothing"), 1}, {ours, url(ours), bytes.size()}, {"SHA256SUMS", url("SHA256SUMS"), 0}};
  setenv("MW3_UPDATE_API", "file:///fixture", 1);  // checks: file:// assets allowed
  const std::string to = (dir / "download").string();
  const auto leftovers = [&]() {
    int n = 0;
    for (const auto& e : fs::directory_iterator(to, ec)) ++n, (void)e;
    return n;
  };
  // Good.
  sums(sum + "  " + ours + "\n");
  int calls = 0;
  sdlfe::Downloaded d = sdlfe::download_update(r, to, [&](double) { return ++calls, true; });
  std::printf("  good: %s (%d progress calls)\n", d.words.c_str(), calls);
  EXPECT(d.ok && d.path == (fs::path(to) / ours).string() && fs::file_size(d.path, ec) == bytes.size() && calls > 0 && leftovers() == 1);
  // A wrong sum: removed.
  sums(std::string(64, 'f') + "  " + ours + "\n");
  d = sdlfe::download_update(r, to, nullptr);
  EXPECT(!d.ok && d.words.find("did not match its checksum") != std::string::npos && leftovers() == 0);
  // SHA256SUMS without its line; no SHA256SUMS on the release; no package for this platform.
  sums(sum + "  other.dmg\n");
  d = sdlfe::download_update(r, to, nullptr);
  EXPECT(!d.ok && d.words.find("has no line for " + ours) != std::string::npos && leftovers() == 0);
  u::Release no_sums = r;
  no_sums.assets.pop_back();
  EXPECT(sdlfe::download_update(no_sums, to, nullptr).words.find("no SHA256SUMS") != std::string::npos);
  u::Release no_package = r;
  no_package.assets.erase(no_package.assets.begin() + 1);
  EXPECT(sdlfe::download_update(no_package, to, nullptr).words.rfind("This release has no ", 0) == 0);
  // Cancelled at once: nothing kept, said so.
  sums(sum + "  " + ours + "\n");
  d = sdlfe::download_update(r, to, [](double) { return false; });
  std::printf("  cancelled: %s\n", d.words.c_str());
  EXPECT(!d.ok && d.cancelled && d.words.find("cancelled") != std::string::npos && leftovers() == 0);
  // The package gone from the release's place: curl's reason.
  fs::remove(dir / "release" / ours, ec);
  d = sdlfe::download_update(r, to, nullptr);
  std::printf("  gone: %s\n", d.words.c_str());
  EXPECT(!d.ok && d.words.rfind("The download stopped: ", 0) == 0 && leftovers() == 0);
  unsetenv("MW3_UPDATE_API");
  fs::remove_all(dir, ec);
}

// The lists asked for a repo (2026-11-22): git.owenmorgan.com's Forgejo (limit=) then GitHub (per_page=, the
// home downloads come from first); in checks MW3_UPDATE_API / MW3_GAMES_API name one list (GitHub's) or two.
TEST(sdl_release_lists_both_homes) {
  const auto l = sdlfe::release_lists(nullptr, "mech3-pm-re", 20);
  EXPECT(l.size() == 2 && l[0].url == "https://git.owenmorgan.com/api/v1/repos/telltaleatheist/mech3-pm-re/releases?limit=40" &&
         !l[0].download_first && l[1].url == "https://api.github.com/repos/telltaleatheist/mech3-pm-re/releases?per_page=20" &&
         l[1].download_first);
  const auto one = sdlfe::release_lists("file:///t/{repo}.json", "mech1-re", 20);
  EXPECT(one.size() == 1 && one[0].url == "file:///t/mech1-re.json" && one[0].download_first);
  const auto two = sdlfe::release_lists("file:///b/{repo}.json|file:///g/{repo}.json", "mech1-re", 20);
  EXPECT(two.size() == 2 && two[0].url == "file:///b/mech1-re.json" && !two[0].download_first && two[1].url == "file:///g/mech1-re.json" &&
         two[1].download_first);
}

// Both homes (2026-11-22): a release in both downloads from GitHub's copy (here gh/) and falls back to the
// backup's (bk/, git.owenmorgan.com) only when GitHub's fails: its file gone, or not its checksum; GitHub's
// SHA256SUMS missing, the backup's line used for GitHub's file; the homes' lines disagreeing, nothing taken; a cancel
// never tries the other home.
TEST(sdl_update_download_falls_back_to_the_backup) {
  namespace fs = std::filesystem;
  namespace u = upgrades::update;
  std::error_code ec;
  const fs::path dir = fs::path(MW3_TEST_TMP) / "update_download_homes";
  fs::remove_all(dir, ec);
  const char* names[] = {"MW3-Rebuild-Setup-9.0.0.exe", "MW3-Rebuild-9.0.0-mac.dmg", "MW3-Rebuild-9.0.0-x86_64.AppImage"};
  const std::string ours = names[u::this_platform() == u::Platform::kWindows ? 0 : u::this_platform() == u::Platform::kMac ? 1 : 2];
  const std::string bytes(200000, 'q');
  const std::string sum = mech3::sha256_hex(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size());
  const auto put = [&](const char* home, const std::string& name, const std::string& text) {
    fs::create_directories(dir / home, ec);
    std::ofstream(dir / home / name, std::ios::binary) << text;
  };
  const auto url = [&](const char* home, const std::string& n) { return "file://" + (dir / home / n).string(); };
  const auto lay = [&]() {
    fs::remove_all(dir, ec);
    for (const char* home : {"gh", "bk"}) put(home, ours, bytes), put(home, "SHA256SUMS", sum + "  " + ours + "\n");
  };
  u::Release r;
  r.tag = "v9.0.0";
  r.assets = {{ours, url("gh", ours), bytes.size()}, {"SHA256SUMS", url("gh", "SHA256SUMS"), 0}};
  r.other_homes = {{{ours, url("bk", ours), bytes.size()}, {"SHA256SUMS", url("bk", "SHA256SUMS"), 0}}};
  setenv("MW3_UPDATE_API", "file:///fixture", 1);
  const std::string to = (dir / "download").string();
  // Both there: GitHub's (the backup's file removed afterwards would not matter; its copy is never read).
  lay();
  fs::remove(dir / "bk" / ours, ec);
  sdlfe::Downloaded d = sdlfe::download_update(r, to, nullptr);
  EXPECT(d.ok);
  // GitHub's file gone: the backup's.
  lay();
  fs::remove(dir / "gh" / ours, ec);
  d = sdlfe::download_update(r, to, nullptr);
  std::printf("  github's gone: %s\n", d.words.c_str());
  EXPECT(d.ok && fs::file_size(d.path, ec) == bytes.size());
  // GitHub's file damaged: not its checksum, the backup's taken.
  lay();
  put("gh", ours, std::string(200000, 'x'));
  d = sdlfe::download_update(r, to, nullptr);
  EXPECT(d.ok && mech3::sha256_path_hex(d.path) == sum);
  // GitHub without SHA256SUMS: its file checked against the backup's line (the backup's file gone, so GitHub's served).
  lay();
  fs::remove(dir / "gh" / "SHA256SUMS", ec), fs::remove(dir / "bk" / ours, ec);
  d = sdlfe::download_update(r, to, nullptr);
  EXPECT(d.ok);
  // No line for it anywhere (GitHub's SHA256SUMS listed but gone, the backup's without the file): nothing taken,
  // GitHub's reason said.
  lay();
  fs::remove(dir / "gh" / "SHA256SUMS", ec), put("bk", "SHA256SUMS", sum + "  other.dmg\n");
  d = sdlfe::download_update(r, to, nullptr);
  std::printf("  no line: %s\n", d.words.c_str());
  EXPECT(!d.ok && d.words.rfind("Could not download the release's SHA256SUMS: ", 0) == 0 && !fs::exists(fs::path(to) / ours));
  // Neither home lists a SHA256SUMS: nothing downloaded.
  u::Release no_sums = r;
  no_sums.assets.pop_back(), no_sums.other_homes[0].pop_back();
  d = sdlfe::download_update(no_sums, to, nullptr);
  EXPECT(!d.ok && d.words.find("no SHA256SUMS") != std::string::npos && !fs::exists(fs::path(to) / ours));
  // Both files gone: GitHub's reason.
  lay();
  fs::remove(dir / "gh" / ours, ec), fs::remove(dir / "bk" / ours, ec);
  d = sdlfe::download_update(r, to, nullptr);
  EXPECT(!d.ok && d.words.rfind("The download stopped: ", 0) == 0 && !fs::exists(fs::path(to) / ours));
  // Cancelled on GitHub's: the backup is not tried.
  lay();
  int calls = 0;
  d = sdlfe::download_update(r, to, [&](double) { return ++calls, false; });
  EXPECT(!d.ok && d.cancelled && calls == 1);
  unsetenv("MW3_UPDATE_API");
  fs::remove_all(dir, ec);
}

#if !defined(_WIN32)  // the rest of the launcher's tests: posix_spawn, FIFOs
#if defined(__APPLE__)
// The Mac's install (sitting 4): a real DMG holding a new app, attached read-only, its app swapped in for the old
// one (MW3_UPDATE_TARGET in place of the running app), detached; a target that is not our app, or a DMG without one,
// changes nothing. The settings folder beside it untouched.
TEST(sdl_update_installs_the_mac_app) {
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path root = fs::path(MW3_TEST_TMP) / "update_mac";
  fs::remove_all(root, ec);
  const auto put = [&](const fs::path& p, const std::string& t) {
    fs::create_directories(p.parent_path(), ec);
    std::ofstream(p) << t;
  };
  const auto text = [](const fs::path& p) {
    std::ifstream f(p);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  const fs::path old_app = root / "Applications" / "MW3 Rebuild.app";
  put(old_app / "Contents" / "MacOS" / "mw3launcher", "#!/bin/sh\necho old\n");
  put(root / "Library" / "MicroProse" / "MechWarrior 3" / "mw3.cfg", "mod=one\n");
  put(root / "dmg-src" / "MW3 Rebuild.app" / "Contents" / "MacOS" / "mw3launcher", "#!/bin/sh\necho new\n");
  put(root / "dmg-src" / "MW3 Rebuild.app" / "Contents" / "Info.plist", "<plist/>\n");
  const std::string dmg = (root / "MW3-Rebuild-9.0.0-mac.dmg").string();
  const std::string make = "/usr/bin/hdiutil create -quiet -fs HFS+ -volname 'MW3 Rebuild' -srcfolder '" + (root / "dmg-src").string() +
                           "' -format UDZO '" + dmg + "'";
  if (std::system(make.c_str()) != 0) {
    std::printf("  no hdiutil here: skipped\n");
    return;
  }
  // Not our app: refused, nothing changed.
  put(root / "Elsewhere" / "Other.app" / "Contents" / "MacOS" / "other", "theirs");
  setenv("MW3_UPDATE_TARGET", (root / "Elsewhere" / "Other.app").c_str(), 1);
  sdlfe::Installed in = sdlfe::install_update(dmg);
  EXPECT(!in.ok && in.words.find("cannot replace itself") != std::string::npos && text(root / "Elsewhere" / "Other.app" / "Contents" / "MacOS" / "other") == "theirs");
  // Ours: swapped, detached, the DMG gone, the settings untouched.
  setenv("MW3_UPDATE_TARGET", old_app.c_str(), 1);
  in = sdlfe::install_update(dmg);
  std::printf("  mac install: %s (restart %s)\n", in.words.c_str(), in.restart.c_str());
  EXPECT(in.ok && text(old_app / "Contents" / "MacOS" / "mw3launcher") == "#!/bin/sh\necho new\n" && fs::exists(old_app / "Contents" / "Info.plist"));
  EXPECT(in.restart == (old_app / "Contents" / "MacOS" / "mw3launcher").string() && !fs::exists(dmg) &&
         !fs::exists(root / "Applications" / "MW3 Rebuild.app.old") && !fs::exists(root / "Applications" / "MW3 Rebuild.app.new"));
  EXPECT(text(root / "Library" / "MicroProse" / "MechWarrior 3" / "mw3.cfg") == "mod=one\n");
  std::string mounted;
  {
    FILE* p = popen("/sbin/mount", "r");
    char buf[512];
    while (p && std::fgets(buf, sizeof buf, p)) mounted += buf;
    if (p) pclose(p);
  }
  EXPECT(mounted.find("MW3-Rebuild-update-mount") == std::string::npos);  // detached
  // A DMG without our app: nothing installed.
  fs::remove_all(root / "dmg-src" / "MW3 Rebuild.app", ec);
  put(root / "dmg-src" / "readme.txt", "no app");
  std::system(make.c_str());
  in = sdlfe::install_update(dmg);
  EXPECT(!in.ok && in.words.find("holds no MW3 Rebuild app") != std::string::npos && text(old_app / "Contents" / "MacOS" / "mw3launcher") == "#!/bin/sh\necho new\n");
  unsetenv("MW3_UPDATE_TARGET");
  fs::remove_all(root, ec);
}
#endif

#if !defined(_WIN32)  // posix_spawn (ours, not on Windows)
// CHECK FOR UPDATES on the main screen (sitting 1; in place since 2026-11-24): the releases list asked
// (MW3_UPDATE_API, a fixture), its verdict in a box when newer, else on the status line: a newer package release, none newer, an answer that isn't one; PM's releases and drafts left out.
TEST(sdl_program_launcher_checks_for_updates) {
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path dir = fs::path(MW3_TEST_TMP) / "launcher_updates";
  fs::remove_all(dir, ec);
  fs::create_directories(dir / "wd", ec);
  std::ofstream(dir / "wd" / "mw3.cfg") << "install=" << MW3_GAME_DIR << "\n";
  const auto rel = [](const char* tag, bool draft) {
    return std::string("{\"tag_name\":\"") + tag + "\",\"draft\":" + (draft ? "true" : "false") +
           ",\"prerelease\":false,\"body\":\"## Fixes\\r\\n- **Lasers** hit again\\n- The `c1m2` crash\",\"assets\":[]}";
  };
  // The newer release with this platform's package and its SHA256SUMS (sitting 3: DOWNLOAD AND UPDATE pressed).
  namespace u = upgrades::update;
  const char* names[] = {"MW3-Rebuild-Setup-98.1.0.exe", "MW3-Rebuild-98.1.0-mac.dmg", "MW3-Rebuild-98.1.0-x86_64.AppImage"};
  const std::string ours = names[u::this_platform() == u::Platform::kWindows ? 0 : u::this_platform() == u::Platform::kMac ? 1 : 2];
  const std::string bytes(5000, 'n');
  std::ofstream(dir / ours, std::ios::binary) << bytes;
  std::ofstream(dir / "SHA256SUMS") << mech3::sha256_hex(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size()) << "  " << ours << "\n";
  std::string newest = rel("v98.1.0", false);
  newest.replace(newest.find("\"assets\":[]"), 11, "\"assets\":[{\"name\":\"" + ours + "\",\"size\":5000,\"browser_download_url\":\"file://" +
                                                   (dir / ours).string() + "\"},{\"name\":\"SHA256SUMS\",\"browser_download_url\":\"file://" +
                                                   (dir / "SHA256SUMS").string() + "\"}]");
  std::ofstream(dir / "newer.json") << "[" << rel("pm-v99.0.0", false) << "," << rel("v99.0.0", true) << "," << newest << "]";
  std::string older = newest;  // an older release with its bundle (one without is never the update)
  older.replace(older.find("v98.1.0"), 7, "v0.0.1");
  std::ofstream(dir / "older.json") << "[" << older << "]";
  std::ofstream(dir / "broken.json") << "<html>API rate limit exceeded</html>";
  setenv("MW3_LAUNCHER_FRAMES", "240", 1);
  setenv("MW3_LAUNCHER_FRAMES_HOLD", "checks", 1);  // the answers read below, however long a loaded machine takes
  setenv("MW3_LAUNCHER_NAV", "next,prev,prev,press", 1);  // MECHWARRIOR 3, then back round: QUIT, UPDATES
  unsetenv("MW3_PM_BIN");
  // `name`: one list, or two as the backup's and GitHub's ("older|newer"; "missing" answers nothing).
  auto run = [&](const char* spec) {
    std::string api, name = spec;
    for (size_t at = 0, bar; at <= name.size(); at = bar + 1) {
      bar = name.find('|', at);
      if (bar == std::string::npos) bar = name.size();
      api += (at ? "|" : "") + ("file://" + (dir / (name.substr(at, bar - at) + ".json")).string());
    }
    std::replace(name.begin(), name.end(), '|', '_');
    const bool is_newer = name.find("newer") != std::string::npos;  // 98.1.0 on either home
    setenv("MW3_UPDATE_API", api.c_str(), 1);
    if (is_newer) setenv("MW3_LAUNCHER_UPDATE_GO", "1", 1);
    else unsetenv("MW3_LAUNCHER_UPDATE_GO");
    const std::string tmp_was = std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "";
    fs::create_directories(dir / "tmp", ec);
    setenv("TMPDIR", (dir / "tmp").c_str(), 1);  // the download's folder in the test's own place
    const std::string log = (dir / (std::string(name) + ".log")).string();
    const pid_t pid = spawn_launcher({"--write-dir", (dir / "wd").string(), "--window", "640x480", "--hidden", "--nosound"}, log);
    int status = 0;
    EXPECT(pid > 0 && waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    if (tmp_was.empty()) unsetenv("TMPDIR");
    else setenv("TMPDIR", tmp_was.c_str(), 1);
    if (is_newer) {
      EXPECT(fs::exists(dir / "tmp" / "MW3-Rebuild-update" / ours, ec));
      fs::remove(dir / "tmp" / "MW3-Rebuild-update" / ours, ec);
    }
    std::ifstream f(log);
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (text.find("launcher: update: ") == std::string::npos)  // where the steps went
      for (size_t a = text.find("focus "); a != std::string::npos; a = text.find("focus ", a + 1))
        std::printf("    %s\n", text.substr(a, text.find('\n', a) - a).c_str());
    const size_t at = text.find("launcher: update: ");
    const std::string said = at == std::string::npos ? "(none)" : text.substr(at + 18, text.find('\n', at) - at - 18);
    std::printf("  %s: %s\n", spec, said.c_str());
    if (is_newer)  // sitting 2: the notes and the question
      EXPECT(text.find("QUIT, UPDATE AVAILABLE 98.1.0, UPDATE LAUNCHER, NOT NOW\n") != std::string::npos &&  // the box over the games
             text.find("update notes: Fixes\n") != std::string::npos && text.find("update notes: \xe2\x80\xa2 Lasers hit again\n") != std::string::npos &&
             text.find("update notes: \xe2\x80\xa2 The c1m2 crash\n") != std::string::npos &&
             text.find("launcher: update: Downloaded and checked: " + ours + ".\n") != std::string::npos &&
             text.find("cannot replace itself") != std::string::npos);  // run from the build, not an app or an AppImage: refused
    else
      EXPECT(text.find("UPDATE LAUNCHER") == std::string::npos && text.find("screen update:") == std::string::npos);
    return said;
  };
  EXPECT(run("newer").rfind("MechWarrior 3 Rebuild 98.1.0 is out (this is ", 0) == 0);
  EXPECT(run("older").rfind("This is the newest MechWarrior 3 Rebuild (", 0) == 0);
  EXPECT(run("broken").find("the releases list could not be read") != std::string::npos);
  // Both homes (2026-11-22), the backup's list then GitHub's: the newest on either; one home down is fine.
  EXPECT(run("older|newer").rfind("MechWarrior 3 Rebuild 98.1.0 is out (this is ", 0) == 0);  // newest on GitHub only
  EXPECT(run("newer|older").rfind("MechWarrior 3 Rebuild 98.1.0 is out (this is ", 0) == 0);  // on the backup only
  EXPECT(run("newer|missing").rfind("MechWarrior 3 Rebuild 98.1.0 is out (this is ", 0) == 0);  // GitHub down
  EXPECT(run("missing|older").rfind("This is the newest MechWarrior 3 Rebuild (", 0) == 0);  // the backup down
  EXPECT(run("missing|broken").find("Could not check for updates") == 0);
  for (const char* k : {"MW3_LAUNCHER_FRAMES", "MW3_LAUNCHER_FRAMES_HOLD", "MW3_LAUNCHER_NAV", "MW3_UPDATE_API", "MW3_LAUNCHER_UPDATE_GO"}) unsetenv(k);
  fs::remove_all(dir, ec);
}

// MW3_LAUNCHER_FRAMES_HOLD=checks (2026-11-28): a check that answers after the frames run out. The update list is a
// FIFO written 5 s after the start, the run 60 frames: held, the run waits and logs the verdict; unset, it quits
// first with none (the "older" intermittent on a loaded machine). POSIX only (mkfifo), as this section is.
TEST(sdl_program_launcher_frames_hold_waits_for_a_late_check) {
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path dir = fs::path(MW3_TEST_TMP) / "launcher_frames_hold";
  fs::remove_all(dir, ec);
  fs::create_directories(dir / "wd", ec);
  std::ofstream(dir / "wd" / "mw3.cfg") << "install=" << MW3_GAME_DIR << "\n";
  const fs::path fifo = dir / "list.json";
  auto run = [&](bool hold) {
    fs::remove(fifo, ec);
    EXPECT(mkfifo(fifo.c_str(), 0600) == 0);
    std::atomic<bool> stop{false};
    std::thread late([&] {  // the answer, 5 s on, only to a reader still there (never blocks on one gone)
      for (int i = 0; i < 100 && !stop; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
      const int fd = open(fifo.c_str(), O_WRONLY | O_NONBLOCK);
      if (fd >= 0) (void)!write(fd, "[]", 2), close(fd);
    });
    setenv("MW3_UPDATE_API", ("file://" + fifo.string()).c_str(), 1);
    setenv("MW3_LAUNCHER_FRAMES", "60", 1);
    if (hold) setenv("MW3_LAUNCHER_FRAMES_HOLD", "checks", 1);
    else unsetenv("MW3_LAUNCHER_FRAMES_HOLD");
    const std::string log = (dir / (hold ? "held.log" : "unheld.log")).string();
    const auto t0 = std::chrono::steady_clock::now();
    const pid_t pid = spawn_launcher({"--write-dir", (dir / "wd").string(), "--window", "640x480", "--hidden", "--nosound"}, log);
    int status = 0;
    EXPECT(pid > 0 && waited(pid, &status, 60) && WIFEXITED(status));
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    stop = true;
    late.join();
    { const int fd = open(fifo.c_str(), O_RDONLY | O_NONBLOCK); if (fd >= 0) close(fd); }  // a check thread's open let go
    std::ifstream f(log);
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const bool verdict = text.find("update check at the start: ") != std::string::npos;
    std::printf("  %s: %.1f s, verdict %s\n", hold ? "held" : "unheld", secs, verdict ? "logged" : "none");
    return std::make_pair(verdict, secs);
  };
  const auto held = run(true);
  EXPECT(held.first && held.second >= 4.5);  // waited for the answer
  const auto unheld = run(false);
  EXPECT(!unheld.first && unheld.second < 4.5);  // the plain quit, before it
  for (const char* k : {"MW3_UPDATE_API", "MW3_LAUNCHER_FRAMES", "MW3_LAUNCHER_FRAMES_HOLD"}) unsetenv(k);
  fs::remove_all(dir, ec);
}

// The launcher's own update asked at every start (2026-11-23), on a thread, never a prompt: a newer release
// shows an amber UPDATE AVAILABLE <v> in the header's top right, reached by the keys after QUIT
// and opening the UPDATE screen; the same version, or a failed check, leaves the footer as it is (a failure in the
// log only). A hidden run without MW3_UPDATE_API asks nothing.
TEST(sdl_program_launcher_offers_its_own_update_at_start) {
  namespace fs = std::filesystem;
  namespace u = upgrades::update;
  std::error_code ec;
  const fs::path dir = fs::path(MW3_TEST_TMP) / "launcher_self_update";
  fs::remove_all(dir, ec);
  fs::create_directories(dir / "wd", ec);
  std::ofstream(dir / "wd" / "mw3.cfg") << "install=" << MW3_GAME_DIR << "\n";
  // This build's own version, as the footer says it: the release "the same" carries it (a build between releases
  // counts as its last release).
  std::string version;
  if (FILE* p = popen((std::string("'") + MW3_LAUNCHER_BIN + "' --version").c_str(), "r")) {
    char buf[256] = {};
    if (std::fgets(buf, sizeof buf, p)) version = buf;
    pclose(p);
  }
  while (!version.empty() && (version.back() == '\n' || version.back() == '\r')) version.pop_back();
  version = version.substr(version.rfind(' ') + 1);
  std::string same_tag = version.substr(0, version.find('-'));
  if (same_tag.empty() || same_tag[0] != 'v') same_tag = "v" + same_tag;
  const char* names[] = {"MW3-Rebuild-Setup-%s.exe", "MW3-Rebuild-%s-mac.dmg", "MW3-Rebuild-%s-x86_64.AppImage"};
  const char* name_f = names[u::this_platform() == u::Platform::kWindows ? 0 : u::this_platform() == u::Platform::kMac ? 1 : 2];
  const auto rel = [&](const std::string& tag) {
    char name[128];
    std::snprintf(name, sizeof name, name_f, u::plain_version(tag).c_str());
    return "[{\"tag_name\":\"" + tag + "\",\"draft\":false,\"prerelease\":false,\"body\":\"## New\\n- A new card\",\"assets\":[{\"name\":\"" +
           name + "\",\"size\":10,\"browser_download_url\":\"file:///nowhere/" + name + "\"}]}]";
  };
  std::ofstream(dir / "newer.json") << rel("v98.1.0");
  std::ofstream(dir / "same.json") << rel(same_tag);
  const auto slurp = [](const fs::path& p) {
    std::ifstream f(p);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  const auto line_of = [](const std::string& text, const std::string& head) {
    const size_t at = text.rfind(head);
    return at == std::string::npos ? std::string() : text.substr(at, text.find('\n', at) - at);
  };
  unsetenv("MW3_PM_BIN");
  // A run: the list (or none: "-"), the steps once the check has answered, its log.
  const auto run = [&](const std::string& name, const std::string& list, const std::string& steps) {
    if (list == "-") unsetenv("MW3_UPDATE_API");
    else setenv("MW3_UPDATE_API", ("file://" + (dir / (list + ".json")).string()).c_str(), 1);
    setenv("MW3_LAUNCHER_FRAMES", "400", 1);
    setenv("MW3_LAUNCHER_FRAMES_HOLD", "checks", 1);  // the check's answer read below, however long a loaded machine takes
    if (steps.empty()) unsetenv("MW3_LAUNCHER_NAV"), unsetenv("MW3_LAUNCHER_NAV_LATE");
    else setenv("MW3_LAUNCHER_NAV", steps.c_str(), 1), setenv("MW3_LAUNCHER_NAV_LATE", "1", 1);
    const std::string log = (dir / (name + ".log")).string();
    const pid_t pid = spawn_launcher({"--write-dir", (dir / "wd").string(), "--window", "640x480", "--hidden", "--nosound"}, log);
    int status = 0;
    EXPECT(pid > 0 && waited(pid, &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    for (const char* k : {"MW3_UPDATE_API", "MW3_LAUNCHER_FRAMES", "MW3_LAUNCHER_FRAMES_HOLD", "MW3_LAUNCHER_NAV", "MW3_LAUNCHER_NAV_LATE"}) unsetenv(k);
    return slurp(log);
  };
  // Newer: the footer is the button, in the main screen's list after QUIT; the keys reach it.
  std::string steps;
  for (int i = 0; i < 16; ++i) steps += i ? ",next" : "next";
  const std::string newer = run("newer", "newer", steps);
  const std::string main_list = line_of(newer, "screen main: ");
  std::printf("  newer: %s\n  %s\n", line_of(newer, "update check at the start: ").c_str(), main_list.c_str());
  EXPECT(has(newer, "launcher: update check at the start: MechWarrior 3 Rebuild 98.1.0 is out"));
  EXPECT(has(newer, "launcher: header UPDATE AVAILABLE 98.1.0\n"));
  EXPECT(has(main_list, "QUIT, UPDATE AVAILABLE 98.1.0"));
  int k = 0, reached = 0;
  for (size_t at = newer.find("launcher: focus "); at != std::string::npos; at = newer.find("launcher: focus ", at + 1)) {
    ++k;
    if (newer.compare(at, 32, "launcher: focus UPDATE AVAILABLE") == 0) {
      reached = k;
      break;
    }
  }
  std::printf("  reached by the keys after %d steps\n", reached);
  EXPECT(reached > 0);
  EXPECT(!has(newer, "screen update:"));  // never opened by itself
  // Pressed: the UPDATE screen with the release's notes.
  std::string press;
  for (int i = 0; i < reached; ++i) press += "next,";
  const std::string pressed = run("pressed", "newer", press + "press");
  EXPECT(has(pressed, "screen update: UPDATE, BACK\n") && has(pressed, "update notes: \xe2\x80\xa2 A new card\n"));
  EXPECT(!has(pressed, "launcher: update: Downloaded"));  // nothing downloaded until the player says so
  // The same version, and a failed check: the footer stays the version; the failure only in the log.
  for (const char* list : {"same", "missing"}) {
    const std::string text = run(list, list, "");
    std::printf("  %s: %s\n", list, line_of(text, "update check at the start: ").c_str());
    EXPECT(has(text, "launcher: update check at the start: "));
    EXPECT(!has(text, "UPDATE AVAILABLE") && has(text, "launcher: footer BattleTech launcher"));
  }
  EXPECT(has(slurp(dir / "same.log"), "This is the newest MechWarrior 3 Rebuild ("));
  EXPECT(has(slurp(dir / "missing.log"), "update check at the start: Could not check for updates"));
  // A check run with no stand-in: nothing asked.
  const std::string quiet = run("quiet", "-", "");
  EXPECT(has(quiet, "update check at the start: not asked in a check run") && !has(quiet, "update check at file") &&
         !has(quiet, "api.github.com") && !has(quiet, "git.owenmorgan.com"));
  // A shot is a check run too (found when the screens' shot asked GitHub and drew the footer button).
  {
    const std::string log = (dir / "shot.log").string();
    const pid_t pid = spawn_launcher({"--write-dir", (dir / "wd").string(), "--launcher-shot", (dir / "main.bmp").string(), "--launcher-screen", "main"}, log);
    int status = 0;
    EXPECT(pid > 0 && waited(pid, &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    const std::string shot = slurp(log);
    // (Its games' check still asks the network in a shot: that gate is the games', on --hidden only.)
    EXPECT(has(shot, "update check at the start: not asked in a check run") && !has(shot, "UPDATE AVAILABLE") &&
           !has(shot, "update check at https"));
  }
  fs::remove_all(dir, ec);
}

// A quit never waits on the network (lead 2026-11-23): with both start checks stuck on a list that never answers
// (a FIFO nobody writes, so curl waits in its open for good), the launcher quits in moments, not after the curl
// timeouts (20 s for its own check, 15 s for each game's), the stuck curls stopped (stop_asking).
TEST(sdl_program_launcher_quits_without_waiting_on_the_network) {
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path dir = fs::path(MW3_TEST_TMP) / "launcher_quit_stalled";
  fs::remove_all(dir, ec);
  fs::create_directories(dir / "wd", ec);
  std::ofstream(dir / "wd" / "mw3.cfg") << "install=" << MW3_GAME_DIR << "\n";
  const fs::path fifo = dir / "never.json";
  EXPECT(::mkfifo(fifo.c_str(), 0600) == 0);
  setenv("MW3_UPDATE_API", ("file://" + fifo.string()).c_str(), 1);
  setenv("MW3_GAMES_API", ("file://" + fifo.string()).c_str(), 1);
  setenv("MW3_GAMES_DIR", (dir / "games").c_str(), 1);
  setenv("MW3_LAUNCHER_FRAMES", "30", 1);  // quit about half a second in, both checks still waiting
  unsetenv("MW3_PM_BIN");
  const std::string log = (dir / "quit.log").string();
  const auto t0 = std::chrono::steady_clock::now();
  const pid_t pid = spawn_launcher({"--write-dir", (dir / "wd").string(), "--window", "640x480", "--hidden", "--nosound"}, log);
  int status = 0;
  const bool ended = pid > 0 && waited(pid, &status, 60);
  const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  for (const char* k : {"MW3_UPDATE_API", "MW3_GAMES_API", "MW3_GAMES_DIR", "MW3_LAUNCHER_FRAMES"}) unsetenv(k);
  std::ifstream f(log);
  const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  std::printf("  quit after %.1f s; stopped: %d\n", s, has(text, "the launcher is closing"));
  EXPECT(ended && WIFEXITED(status) && WEXITSTATUS(status) == 0);
  EXPECT(s < 5.0);
  EXPECT(has(text, "update check at file://") && has(text, "the launcher is closing"));  // its own check: stopped
  fs::remove_all(dir, ec);
}
#endif

#if !defined(_WIN32)  // posix_spawn (ours, not on Windows)
// The combined package's layouts (release.md, Packages with Pirate's Moon): the launcher with mw3 and mw3pm beside it
// in a program folder (Windows' and a zip's), a Mac app's Contents/MacOS (with its Info.plist; SDL's base path is
// Resources there, the launcher looks beside its own executable), and an AppImage's usr/bin. Each shows both games
// with their programs' versions (read from the files) and their data (from their status: since b6 the launcher reads
// no game files, so the stand-ins serve their setup as the games do) and starts each.
TEST(sdl_program_package_layouts_find_both_games) {
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path pm_game = fs::path(MW3_GAME_DIR).parent_path() / "pm";
  if (!fs::is_regular_file(pm_game / "Mech3.exe", ec)) return;
  const fs::path root = fs::path(MW3_TEST_TMP) / "package layouts";
  fs::remove_all(root, ec);
  fs::create_directories(root / "wd", ec);
  std::ofstream(root / "wd" / "mw3.cfg") << "install=" << MW3_GAME_DIR << "\npm_install=" << pm_game.string() << "\n";
  const std::string tag = std::string("MW3-PROGRAM") + "-VERSION:";
  unsetenv("MW3_PM_BIN");
  unsetenv("MW3_GAME_BIN");
  setenv("MW3_PM_WRITE_DIR", (root / "pmwd").c_str(), 1);
  setenv("MW3_NO_IMPORT", "1", 1);
  struct Layout {
    const char* name;
    fs::path bin;  // where the three programs go
  };
  const Layout layouts[] = {{"program folder", root / "MW3 Rebuild"},
                            {"Mac app", root / "MW3 Rebuild.app" / "Contents" / "MacOS"},
                            {"AppImage", root / "AppDir" / "usr" / "bin"}};
  for (const Layout& l : layouts) {
    fs::create_directories(l.bin, ec);
    if (std::string(l.name) == "Mac app") {
      fs::create_directories(l.bin.parent_path() / "Resources", ec);
      std::ofstream(l.bin.parent_path() / "Info.plist") << "<?xml version=\"1.0\"?><plist version=\"1.0\"><dict>"
                                                           "<key>CFBundleExecutable</key><string>mw3launcher</string></dict></plist>\n";
    }
    fs::copy_file(MW3_LAUNCHER_BIN, l.bin / "mw3launcher", fs::copy_options::overwrite_existing, ec);
    struct Stand {
      const char *game, *version, *id, *data;
      fs::path install;
    };
    for (const Stand& g : {Stand{"mw3", "v1.1.0", "mech3", "1.2", MW3_GAME_DIR}, Stand{"mw3pm", "pm-v1.0.1", "mech3-pm", "1.0", pm_game}}) {
      // A script that answers its status (ready, its data) and says when it was started, its file carrying the
      // version tag after a comment.
      std::ofstream(l.bin / g.game, std::ios::binary)
          << "#!/bin/sh\nif [ \"$1\" = --status ]; then echo '{\"kit\": 1, \"game\": \"" << g.id << "\", \"version\": \"" << g.version
          << "\", \"files\": {\"state\": \"ready\", \"where\": \"" << g.install.string() << "\", \"data\": \"" << g.data
          << "\"}, \"first_run\": {\"pending\": []}, \"needs\": [], \"setup\": 1, \"play\": 1}'; exit 0; fi\n"
          << "echo " << g.game << " >> \"" << (l.bin / "started.txt").string() << "\"\nexit 0\n# " << tag << g.version << std::string(1, '\0') << "\n";
      const char* game = g.game;
      fs::permissions(l.bin / game, fs::perms::owner_all, ec);
    }
    std::string text;
    for (const char* flag : {"--launcher-play", "--launcher-pm"}) {
      const std::string log = (root / (std::string(l.name) + flag + ".log")).string();
      const pid_t pid = spawn_bin((l.bin / "mw3launcher").c_str(), {"--write-dir", (root / "wd").string(), flag, "--window", "640x480", "--hidden", "--nosound"}, log);
      int status = 0;
      EXPECT(pid > 0 && waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
      std::ifstream f(log);
      text += std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }
    std::ifstream sf(l.bin / "started.txt");
    const std::string started((std::istreambuf_iterator<char>(sf)), std::istreambuf_iterator<char>());
    const bool mw3_line = text.find("entry MECHWARRIOR 3: Ready, official: data 1.2, program v1.1.0, ") != std::string::npos;
    const bool pm_line = text.find("entry PIRATE'S MOON: Ready, official: data 1.0, program pm-v1.0.1, ") != std::string::npos;
    std::printf("  %s: both lines %d %d, started %s\n", l.name, mw3_line, pm_line, started == "mw3\nmw3pm\n" ? "both" : started.c_str());
    EXPECT(mw3_line && pm_line && started == "mw3\nmw3pm\n");
  }
  unsetenv("MW3_PM_WRITE_DIR");
  unsetenv("MW3_NO_IMPORT");
  fs::remove_all(root, ec);
}
#endif

#if !defined(_WIN32)  // posix_spawn (ours, not on Windows)
// The hard rule for the combined package (2026-11-09): reinstalling never touches a player's mods, pilots, saves,
// settings or imported data. A package's program folder (launcher, mw3, mw3pm) used, then replaced by a new one through
// the updater's own swap (upgrades::update::swap_in, as its install does), and both games started from each through PLAY: MechWarrior 3's data folder (moved
// elsewhere by its pointer, MY DATA FOLDER) and Pirate's Moon's settings folder keep every file byte for byte, and
// every mw3.cfg line; only logs and the launcher's own new keys are added.
TEST(sdl_program_package_upgrade_keeps_the_players_files) {
  namespace fs = std::filesystem;
  std::error_code ec;
  if (!fs::is_regular_file(fs::path(MW3_GAME_DIR).parent_path() / "pm" / "Mech3.exe", ec)) return;
  const fs::path root = fs::path(MW3_TEST_TMP) / "package upgrade";
  fs::remove_all(root, ec);
  const fs::path usual = root / "MicroProse" / "MechWarrior 3", pm_wd = root / "MicroProse" / "Pirate's Moon", data = root / "My MW3 Data";
  const auto put = [&](const fs::path& p, const std::string& bytes) {
    fs::create_directories(p.parent_path(), ec);
    std::ofstream(p, std::ios::binary) << bytes;
  };
  put(usual / mech3::data_folder::kPointer, data.string() + "\n");
  put(data / mech3::data_folder::kMarker, "moved here by MY DATA FOLDER\n");
  put(data / "mw3.cfg", "install=" + std::string(MW3_GAME_DIR) + "\npm_install=" + (fs::path(MW3_GAME_DIR).parent_path() / "pm").string() +
                            "\nmod=one\nmouse=2.5\n");
  put(data / "pilots" / "Ace.pil", std::string(400, 'p'));
  put(data / "configs" / "madcat.mw3", "a loadout");
  put(data / "mods" / "one" / "mod.txt", "name=One\n");
  put(data / "video" / "c1.fmv", std::string(1000, 'v'));
  put(data / "music" / "track02.wav", std::string(800, 'm'));
  put(pm_wd / "mw3.cfg", "mod=pmmod\nsound=0.8\n");
  put(pm_wd / "pilots" / "Corsair.pil", std::string(300, 'c'));
  put(pm_wd / "mods" / "pmmod" / "mod.txt", "name=PM mod\nfor=mw3pm\n");
  put(pm_wd / "zbd" / "soundsH.zbd", "the disc's, added from it");
  // Every file the player has now, by its bytes.
  const auto snapshot = [&]() {
    std::map<std::string, std::string> m;
    for (const fs::path& top : {usual, pm_wd, data})
      for (const auto& e : fs::recursive_directory_iterator(top, ec))
        if (e.is_regular_file()) {
          std::ifstream f(e.path(), std::ios::binary);
          m[e.path().string()] = std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        }
    return m;
  };
  const std::map<std::string, std::string> before = snapshot();
  const auto make_app = [&](const char* version) {  // a package's program folder: the launcher and two games
    // The old one made in place; the new one built beside and put in by the updater's own swap (sitting 5).
    const bool fresh = std::string(version) == "new";
    const fs::path app = fresh ? root / "Download" / "Program" : root / "Program";
    fs::remove_all(app, ec);
    fs::create_directories(app, ec);
    fs::copy_file(MW3_LAUNCHER_BIN, app / "mw3launcher", ec);
    for (const char* game : {"mw3", "mw3pm"}) {
      std::ofstream(app / game) << "#!/bin/sh\necho " << version << " " << game << " >> \"" << (root / "started.txt").string() << "\"\nexit 0\n";
      fs::permissions(app / game, fs::perms::owner_all, ec);
    }
    if (!fresh) return app;
    std::string error;
    EXPECT(upgrades::update::swap_in(app.string(), (root / "Program").string(), &error));
    fs::remove_all(root / "Download", ec);
    return root / "Program";
  };
  setenv("MW3_USUAL_FOLDER", usual.c_str(), 1);
  setenv("MW3_NO_IMPORT", "1", 1);
  unsetenv("MW3_PM_BIN");
  unsetenv("MW3_GAME_BIN");
  unsetenv("MW3_PM_WRITE_DIR");
  int runs = 0;
  for (const char* version : {"old", "new"}) {
    const fs::path app = make_app(version);  // the old folder gone, the new one in its place
    for (const char* flag : {"--launcher-play", "--launcher-pm"}) {
      const pid_t pid = spawn_bin((app / "mw3launcher").c_str(), {flag, "--window", "640x480", "--hidden", "--nosound"},
                                  (root / ("run" + std::to_string(++runs) + ".log")).string());
      int status = 0;
      const bool ok = pid > 0 && waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
      if (!ok) {  // what it said
        std::ifstream lf(root / ("run" + std::to_string(runs) + ".log"));
        std::printf("  run %d (%s %s) ended %d:\n%s\n", runs, version, flag, status,
                    std::string((std::istreambuf_iterator<char>(lf)), std::istreambuf_iterator<char>()).substr(0, 1500).c_str());
      }
      EXPECT(ok);
    }
  }
  unsetenv("MW3_USUAL_FOLDER");
  unsetenv("MW3_NO_IMPORT");
  std::ifstream sf(root / "started.txt");
  const std::string started((std::istreambuf_iterator<char>(sf)), std::istreambuf_iterator<char>());
  std::printf("  started: %s", started.c_str());
  EXPECT(started == "old mw3\nold mw3pm\nnew mw3\nnew mw3pm\n");
  const std::map<std::string, std::string> after = snapshot();
  int same = 0, changed = 0, gone = 0;
  for (const auto& [path, bytes] : before) {
    const auto it = after.find(path);
    if (it == after.end()) {
      ++gone, std::printf("  gone: %s\n", path.c_str());
    } else if (it->second == bytes) {
      ++same;
    } else if (fs::path(path).filename() == "mw3.cfg") {  // each line kept; the launcher's own keys may be added
      std::istringstream was(bytes);
      for (std::string l; std::getline(was, l);)
        if (it->second.find(l + "\n") == std::string::npos) ++changed, std::printf("  %s lost \"%s\"\n", path.c_str(), l.c_str());
      ++same;
    } else {
      ++changed, std::printf("  changed: %s\n", path.c_str());
    }
  }
  for (const auto& [path, bytes] : after)
    if (!before.count(path) && fs::path(path).extension() != ".log")
      std::printf("  added: %s\n", path.c_str());
  std::printf("  the player's files: %d kept, %d changed, %d gone\n", same, changed, gone);
  EXPECT(same == static_cast<int>(before.size()) && changed == 0 && gone == 0);
  if (!std::getenv("MW3_KEEP")) fs::remove_all(root, ec);
}
#endif

#if !defined(_WIN32)  // posix_spawn (ours, not on Windows)
// Each game's line with its data's version and its program's (docs/launcher.md,
// Pirate's Moon, sitting 5): each program's version read from its file
// (mw3_version_tag), never by running it; a file without one left out. A tag
// across the read's 1 MB chunks is found, and the real mw3's is its --version's. The stand-ins answer no --status
// (older programs): since b6 their data is not read here, so their lines name the program alone; the real mw3's
// status names its data.
TEST(sdl_program_launcher_shows_each_games_versions) {
  namespace fs = std::filesystem;
  const fs::path pm_game = fs::path(MW3_GAME_DIR).parent_path() / "pm";
  std::error_code ec;
  if (!fs::is_regular_file(pm_game / "Mech3.exe", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher versions";
  fs::remove_all(dir, ec);
  fs::create_directories(dir + "/wd", ec);
  std::ofstream(dir + "/wd/mw3.cfg") << "install=" << MW3_GAME_DIR << "\npm_install=" << pm_game.string() << "\n";
  auto program = [&](const char* name, const std::string& bytes) {
    const std::string p = dir + "/" + name;
    std::ofstream(p, std::ios::binary) << bytes;
    fs::permissions(p, fs::perms::owner_all, ec);
    return p;
  };
  const std::string tag = std::string("MW3-PROGRAM") + "-VERSION:";
  setenv("MW3_GAME_BIN", program("mw3", "MZ" + std::string(5000, 'x') + tag + std::string(1, '\0') + "junk" + tag + "v9.9.9" + std::string(1, '\0')).c_str(), 1);
  setenv("MW3_PM_BIN", program("mw3pm", std::string((1 << 20) - 10, 'p') + tag + "pm-v8.8.8" + std::string(1, '\0') + "end").c_str(), 1);
  setenv("MW3_PM_WRITE_DIR", (dir + "/pmwd").c_str(), 1);
  setenv("MW3_LAUNCHER_FRAMES", "10", 1);
  auto run = [&](const char* name) {
    const std::string log = dir + "/" + name + ".log";
    int status = 0;
    const pid_t pid = spawn_launcher({"--write-dir", dir + "/wd", "--window", "640x480", "--hidden", "--nosound"}, log);
    EXPECT(pid > 0 && waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  std::string text = run("both");
  const std::string mw3_line = "entry MECHWARRIOR 3: Ready, official: program v9.9.9, " + std::string(MW3_GAME_DIR);
  const std::string pm_line = "entry PIRATE'S MOON: Ready, official: program pm-v8.8.8, " + pm_game.string();
  std::printf("  %s\n  %s\n", mw3_line.c_str(), pm_line.c_str());
  EXPECT(text.find(mw3_line) != std::string::npos && text.find(pm_line) != std::string::npos);
  // The package's own version on the footer: the launcher's tag (its log's first line) without its "v".
  {
    const std::string head = "mw3launcher (MechWarrior 3 rebuild) ";
    const size_t at = text.find(head);
    std::string v = at == std::string::npos ? std::string() : text.substr(at + head.size(), text.find(',', at) - at - head.size());
    if (v.size() > 1 && v[0] == 'v') v.erase(0, 1);
    std::printf("  footer: BattleTech launcher %s\n", v.c_str());
    EXPECT(!v.empty() && text.find("footer BattleTech launcher " + v + "\n") != std::string::npos);
  }
  // A program file without one (a script, an older build): left out, and never run.
  setenv("MW3_PM_BIN", program("mw3pm", "#!/bin/sh\necho ran > \"" + dir + "/ran.txt\"\n").c_str(), 1);
  text = run("none");
  EXPECT(text.find("entry PIRATE'S MOON: Ready, modified (program): " + pm_game.string()) != std::string::npos &&
         text.find("Pirate's Moon unknown") != std::string::npos && !fs::exists(dir + "/ran.txt", ec));
  // The real mw3: its file's version is its --version's.
  setenv("MW3_GAME_BIN", MW3_BIN, 1);
  text = run("real");
  const std::string out = dir + "/version.txt";
  EXPECT(std::system(("\"" + std::string(MW3_BIN) + "\" --version > \"" + out + "\"").c_str()) == 0);
  std::ifstream vf(out);
  std::string line;
  std::getline(vf, line);
  const std::string real = line.substr(line.find_last_of(' ') + 1);
  std::printf("  real mw3: %s\n", real.c_str());
  // A release's tag is official; a build between them (v1.0.5-243-gHASH) is not.
  const bool release = real.find('-') == std::string::npos;
  EXPECT(!real.empty() && text.find(std::string("entry MECHWARRIOR 3: Ready, ") + (release ? "official" : "modified (program)") +
                                    ": data 1.2, program " + real + ", ") != std::string::npos);
  // mod= lines left in mw3.cfg are not spoken of (a start from here is the original: mods by campaign);
  // an older Pirate's Moon's changed data is not read here (b6: its own status names it, sdl_pm_status_checks_its_copy).
  std::ofstream(dir + "/wd/mw3.cfg", std::ios::app) << "mod=one\nmod=two\n";
  setenv("MW3_GAME_BIN", program("mw3", tag + "v9.9.9" + std::string(1, '\0')).c_str(), 1);
  const fs::path changed = fs::path(dir) / "pm changed";
  for (const auto& e : fs::recursive_directory_iterator(pm_game)) {
    const fs::path to = changed / fs::relative(e.path(), pm_game);
    if (e.is_directory()) fs::create_directories(to, ec);
    else if (e.path().filename() == "force_eff.ifr") std::ofstream(to) << "changed";
    else fs::create_directories(to.parent_path(), ec), fs::create_symlink(e.path(), to, ec);
  }
  std::ofstream(dir + "/wd/mw3.cfg", std::ios::app) << "pm_install=" << changed.string() << "\n";
  setenv("MW3_PM_BIN", program("mw3pm", tag + "pm-v8.8.8" + std::string(1, '\0')).c_str(), 1);
  text = run("mods");
  EXPECT(text.find("entry MECHWARRIOR 3: Ready, official: program v9.9.9, " + std::string(MW3_GAME_DIR)) != std::string::npos);
  EXPECT(text.find("mods on") == std::string::npos && text.find("mod on") == std::string::npos);
  EXPECT(text.find("entry PIRATE'S MOON: Ready, official: program pm-v8.8.8, " + changed.string()) != std::string::npos);
  for (const char* k : {"MW3_GAME_BIN", "MW3_PM_BIN", "MW3_PM_WRITE_DIR", "MW3_LAUNCHER_FRAMES"}) unsetenv(k);
  fs::remove_all(dir, ec);
}
#endif

#if !defined(_WIN32)  // posix_spawn (ours, not on Windows)
// GAME FILES for Pirate's Moon (docs/launcher.md, Pirate's Moon, sitting 4), on PM's own folder (beside the usual
// MechWarrior 3 folder), MechWarrior 3's settings and install untouched. An older Pirate's Moon (no "setup": 1, b6):
// PIRATE'S MOON with none found, and its GAME FILES, say to update it, nothing installed; MY DATA FOLDER (the
// launcher's own) moves PM's folder, its install with it, and PLAY starts it from there. Installing from the disc
// image, MechWarrior 3 refused, ADD FROM MY DISC and the no-music question are mw3pm's own find screen's
// (sdl_pm_find_screen_game_files, MW3PM_BIN).
TEST(sdl_program_launcher_game_files_pirates_moon) {
  namespace fs = std::filesystem;
  const fs::path game = fs::path(MW3_GAME_DIR).parent_path();
  const std::string cue = (game / "pm-disc" / "MechWarrior 3 - Pirate's Moon (Expansion Pack) (USA).cue").string();
  std::error_code ec;
  if (!fs::is_regular_file(cue, ec) || !fs::is_regular_file(game / "pm" / "zbd" / "soundsH.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher pm files";
  fs::remove_all(dir, ec);
  OWN_HOME(own, dir + "/home");
  const std::string wd = dir + "/wd", usual = dir + "/usual/MechWarrior 3", pmwd = dir + "/usual/Pirate's Moon";
  for (const std::string& d : {wd, usual, dir + "/home"}) fs::create_directories(d, ec);
  std::ofstream(wd + "/mw3.cfg") << "install=" << MW3_GAME_DIR << "\n";
  const std::string pm = dir + "/mw3pm";
  std::ofstream(pm) << "#!/bin/sh\nfor a in \"$@\"; do echo \"$a\"; done > \"" << dir << "/args.txt\"\nexit 0\n";
  fs::permissions(pm, fs::perms::owner_all, ec);
  const std::string home_was = std::getenv("HOME") ? std::getenv("HOME") : "";
  setenv("HOME", (dir + "/home").c_str(), 1);  // no Pirate's Moon for the search to find
  setenv("MW3_USUAL_FOLDER", usual.c_str(), 1);
  setenv("MW3_PM_BIN", pm.c_str(), 1);
  setenv("MW3_NO_IMPORT", "1", 1);
  auto text = [](const std::string& path) {
    std::ifstream in(path);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  };
  auto run = [&](const char* name, const std::vector<std::pair<const char*, std::string>>& env, bool play) {
    for (const auto& [k, v] : env) setenv(k, v.c_str(), 1);
    std::vector<std::string> args = {"--write-dir", wd, "--window", "640x480", "--hidden", "--nosound"};
    if (play) args.push_back("--launcher-pm");
    const std::string log = dir + "/" + name + ".log";
    int status = 0;
    const pid_t pid = spawn_launcher(args, log);
    EXPECT(pid > 0 && waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    for (const auto& [k, v] : env) unsetenv(k);
    return text(log);
  };
  auto args = [&]() {
    std::vector<std::string> a;
    std::ifstream af(dir + "/args.txt");
    for (std::string l; std::getline(af, l);) a.push_back(l);
    return a;
  };
  const std::string install = pmwd + "/install";

  // PIRATE'S MOON, none found: said to update it; nothing installed or started.
  std::string log = run("install", {{"MW3_LAUNCHER_PICK", cue}, {"MW3_LAUNCHER_FRAMES", "300"}}, true);
  EXPECT(log.find("Pirate's Moon does not set up its game files here: said") != std::string::npos);
  EXPECT(!fs::exists(install, ec) && args().empty() && text(wd + "/mw3.cfg").find("pm_install=") == std::string::npos);
  EXPECT(!fs::exists(wd + "/install", ec) && !fs::exists(wd + "/music", ec) && !fs::exists(usual + "/install", ec));

  // A copy in its own folder (as mw3pm's own find screen leaves one), with its music: taken unchecked. Hard links of
  // game/pm's files (MY DATA FOLDER moves only real files; removing a link leaves game/pm whole); copies if the
  // test folder is on another volume.
  fs::create_directories(pmwd + "/music", ec);
  for (const auto& e : fs::recursive_directory_iterator(fs::canonical(game / "pm", ec), ec)) {
    const fs::path to = fs::path(install) / fs::relative(e.path(), fs::canonical(game / "pm", ec));
    if (e.is_directory()) fs::create_directories(to, ec);
    else if (std::error_code h; fs::create_hard_link(e.path(), to, h), h) fs::copy_file(e.path(), to, ec);
  }
  std::ofstream(install + "/mw3-install.txt") << "pm\n";
  std::ofstream(pmwd + "/music/track02.wav") << "x";
  std::ofstream(wd + "/mw3.cfg", std::ios::app) << "pm_install=" << install << "\n";
  // Its GAME FILES: said to update it, pm_install= kept.
  log = run("files", {{"MW3_LAUNCHER_FILES", "pm"}, {"MW3_LAUNCHER_PICK", MW3_GAME_DIR}, {"MW3_LAUNCHER_FRAMES", "60"}}, false);
  EXPECT(log.find("Pirate's Moon does not set up its game files here: said") != std::string::npos &&
         log.find("This is MechWarrior 3") == std::string::npos && text(wd + "/mw3.cfg").find("pm_install=" + install) != std::string::npos);

  // MY DATA FOLDER is on its GAME FILES screen, which only a Pirate's Moon serving its setup opens: from here a
  // stand-in answering its status from the user folder it is asked with (its copy in that folder's install/).
  rekit::Status served;
  served.game = "mech3-pm", served.version = "pm-v9.9.9", served.state = rekit::Status::kReady, served.where = "@W@/install";
  served.data = "1.0", served.setup = rekit::kServedSetup, served.play = rekit::kPlayOptions, served.user = "@W@";
  std::ofstream(dir + "/status.json") << rekit::status_json(served) << "\n";
  std::ofstream(pm) << "#!/bin/sh\nW=; P=; for A in \"$@\"; do [ \"$P\" = --write-dir ] && W=$A; P=$A; done\n"
                    << "if [ \"$1\" = --status ]; then sed \"s#@W@#$W#g\" '" << dir << "/status.json'; exit 0; fi\n"
                    << "for a in \"$@\"; do echo \"$a\"; done > \"" << dir << "/args.txt\"\nexit 0\n" << kVersionLine;
  // MY DATA FOLDER: Pirate's Moon's moved, its install with it; MechWarrior 3's left where it is.
  const std::string to = dir + "/drive/pm";
  log = run("move", {{"MW3_LAUNCHER_FILES", "pm"}, {"MW3_LAUNCHER_MOVE_TO", to}, {"MW3_LAUNCHER_MOVE_OLD", "remove"},
                     {"MW3_LAUNCHER_FRAMES", "600"}}, false);
  EXPECT(text(pmwd + "/" + mech3::data_folder::kPointer) == to + "\n");
  EXPECT(fs::exists(to + "/install/mw3-install.txt", ec) && fs::exists(to + "/music/track02.wav", ec) && !fs::exists(install, ec));
  EXPECT(text(wd + "/mw3.cfg").find("pm_install=" + to + "/install") != std::string::npos);
  EXPECT(!fs::exists(usual + "/" + mech3::data_folder::kPointer, ec) &&
         text(wd + "/mw3.cfg").find("install=" + std::string(MW3_GAME_DIR)) != std::string::npos);
  // And started from there, its notes none (not checked here).
  fs::remove(dir + "/args.txt", ec);
  log = run("after", {}, true);
  // No copy passed (b6 piece 2): it finds the one its status shows, the moved install.
  const std::vector<std::string> av = args();
  EXPECT(av.size() >= 1 && av[0] == "--no-launcher" && std::find(av.begin(), av.end(), "--install") == av.end());
  EXPECT(log.find("Pirate's Moon at " + to + "/install: ready") != std::string::npos && log.find("note: Its zbd") == std::string::npos);
  // Its own folder handed on: the moved one, by its pointer (mw3pm alone fell back to the usual).
  EXPECT(av.size() >= 3 && av[1] == "--write-dir" && av[2] == to);

  setenv("HOME", home_was.c_str(), 1);
  unsetenv("MW3_USUAL_FOLDER");
  unsetenv("MW3_PM_BIN");
  unsetenv("MW3_NO_IMPORT");
  fs::remove_all(dir, ec);
}
#endif

#if !defined(_WIN32)  // posix_spawn (ours, not on Windows)
// Pirate's Moon checked before it starts (docs/launcher.md, Pirate's Moon, sitting 3), each case game/pm by links
// with a file gone or emptied. Since b6 an older Pirate's Moon (no "setup": 1) is not checked by the launcher: each
// copy is started as it is, no notes, neither the install nor its folder written. The checks themselves (what stops
// it said, notes once, the disc's soundsH.zbd counted) are mw3pm's own find screen's (sdl_pm_find_screen_checks).
TEST(sdl_program_launcher_checks_pirates_moon) {
  namespace fs = std::filesystem;
  const fs::path game = fs::path(MW3_GAME_DIR).parent_path() / "pm";
  std::error_code ec;
  if (!fs::is_regular_file(game / "Mech3.exe", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher pm checks";
  fs::remove_all(dir, ec);
  fs::create_directories(dir + "/wd", ec);
  auto copy = [&](const std::string& name, const std::string& gone, const std::string& empty) {
    const fs::path to = fs::path(dir) / name;
    fs::create_directories(to);
    for (const auto& e : fs::recursive_directory_iterator(game)) {
      const std::string rel = fs::relative(e.path(), game).generic_string();
      if (rel == gone) continue;
      if (e.is_directory()) fs::create_directories(to / rel);
      else if (rel == empty) std::fclose(std::fopen((to / rel).string().c_str(), "wb"));
      else fs::create_symlink(e.path(), to / rel);
    }
    return to.string();
  };
  const std::string pm = dir + "/mw3pm";
  {
    std::ofstream sh(pm);
    sh << "#!/bin/sh\necho started >> \"" << dir << "/started.txt\"\nexit 0\n";
  }
  fs::permissions(pm, fs::perms::owner_all, ec);
  setenv("MW3_PM_BIN", pm.c_str(), 1);
  setenv("MW3_PM_WRITE_DIR", (dir + "/pmwd").c_str(), 1);
  auto starts = [&]() {
    std::ifstream f(dir + "/started.txt");
    int n = 0;
    for (std::string l; std::getline(f, l);) ++n;
    return n;
  };
  auto run = [&](const std::string& install, const char* name) {
    {
      std::ofstream c(dir + "/wd/mw3.cfg", std::ios::app);
      c << "pm_install=" << install << "\n";
    }
    const std::string log = dir + "/" + name + ".log";
    const pid_t pid = spawn_launcher({"--write-dir", dir + "/wd", "--launcher-pm", "--window", "640x480", "--hidden", "--nosound"}, log);
    int status = 0;
    EXPECT(pid > 0 && waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  auto listing = [&](const std::string& d) {
    std::string out;
    for (const auto& e : fs::recursive_directory_iterator(d, ec)) out += e.path().string() + "\n";
    return out;
  };

  // No Mech3Msg.dll, an empty soundsH.zbd, a missing world: each started as it is, nothing said or noted.
  std::string text = run(copy("nomsg", "Mech3Msg.dll", ""), "nomsg");
  EXPECT(text.find("(not checked here)") != std::string::npos && text.find("cannot start") == std::string::npos && starts() == 1);
  const std::string quiet = copy("quiet", "", "zbd/soundsH.zbd"), before = listing(quiet);
  text = run(quiet, "first");
  // (MechWarrior 3's own status may note its music: the real mw3 beside the launcher, not this check's.)
  EXPECT(text.find("soundsH") == std::string::npos && text.find("Pirate's Moon's notes shown") == std::string::npos && starts() == 2);
  text = run(copy("noop", "zbd/c3/gamez.zbd", "zbd/soundsH.zbd"), "noop");
  EXPECT(text.find("The missions of operation 3") == std::string::npos && starts() == 3);
  std::ifstream cf(dir + "/wd/mw3.cfg");
  const std::string cfg((std::istreambuf_iterator<char>(cf)), std::istreambuf_iterator<char>());
  EXPECT(cfg.find("pm_notes=") == std::string::npos && !fs::exists(dir + "/pmwd", ec));  // nothing written by the launcher
  EXPECT(listing(quiet) == before && fs::file_size(quiet + "/zbd/soundsH.zbd", ec) == 0);
  unsetenv("MW3_PM_BIN");
  unsetenv("MW3_PM_WRITE_DIR");
  fs::remove_all(dir, ec);
}
#endif

#if !defined(_WIN32)  // posix_spawn (ours, not on Windows)
// MechWarrior 3's and Pirate's Moon's panels from their --status (b2, docs/launcher-split.md): stand-ins answering
// "setup": 1 with what the real games say. Pirate's Moon's notes shown once under the same pm_notes= hash the
// launcher's own check gave (saved hashes stay valid), the copy and what it lacks as reported, ours followed in
// mw3.cfg; MechWarrior 3's copy offered when its note says its search found it, its notes in the order before (the
// start check's last). An answer without "setup": 1 (an older program) is not checked by the launcher since b6 (no
// notes); that its own check's pm_notes= hash equals the status's is mw3pm's find screen's (sdl_pm_find_screen_checks).
TEST(sdl_program_launcher_panels_from_the_status) {
  namespace fs = std::filesystem;
  const fs::path game = fs::path(MW3_GAME_DIR).parent_path() / "pm";
  std::error_code ec;
  if (!fs::is_regular_file(game / "Mech3.exe", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher status panels", wd = dir + "/wd", pmwd = dir + "/pmwd";
  fs::remove_all(dir, ec);
  fs::create_directories(wd, ec);
  const std::string quiet = dir + "/quiet";  // Pirate's Moon with its soundsH.zbd emptied
  fs::create_directories(quiet, ec);
  for (const auto& e : fs::recursive_directory_iterator(game)) {
    const std::string rel = fs::relative(e.path(), game).generic_string();
    if (e.is_directory()) fs::create_directories(fs::path(quiet) / rel);
    else if (rel == "zbd/soundsH.zbd") std::fclose(std::fopen((fs::path(quiet) / rel).string().c_str(), "wb"));
    else fs::create_symlink(e.path(), fs::path(quiet) / rel);
  }
  auto stand_in = [&](const std::string& name) {  // its status from <name>.json, a start counted in started.txt
    const std::string bin = dir + "/" + name;
    std::ofstream(bin) << "#!/bin/sh\nif [ \"$1\" = --status ]; then cat \"" << dir << "/" << name << ".json\"; exit 0; fi\n"
                       << "echo " << name << " >> \"" << dir << "/started.txt\"\nexit 0\n" << kVersionLine;
    fs::permissions(bin, fs::perms::owner_all, ec);
    return bin;
  };
  auto answer = [&](const std::string& name, const rekit::Status& st) { std::ofstream(dir + "/" + name + ".json") << rekit::status_json(st) << "\n"; };
  auto starts = [&]() {
    std::ifstream f(dir + "/started.txt");
    int n = 0;
    for (std::string l; std::getline(f, l);) ++n;
    return n;
  };
  auto run = [&](std::vector<std::string> args, const char* name) {
    args.insert(args.begin(), {"--write-dir", wd});
    const std::string log = dir + "/" + name + ".log";
    const pid_t pid = spawn_launcher(args, log);
    int status = 0;
    EXPECT(pid > 0 && waited(pid, &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(log);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  auto cfg = [&](const std::string& key) {
    std::ifstream f(wd + "/mw3.cfg");
    for (std::string l; std::getline(f, l);)
      if (l.rfind(key + "=", 0) == 0) return l.substr(key.size() + 1);
    return std::string();
  };
  const std::vector<std::string> pm_play = {"--launcher-pm", "--window", "640x480", "--hidden", "--nosound"};
  setenv("MW3_PM_BIN", stand_in("mw3pm").c_str(), 1);
  setenv("MW3_PM_WRITE_DIR", pmwd.c_str(), 1);
  setenv("MW3_FIND_INSTALL", "1", 1);
  // What the real mw3pm says of it: check_install's warning and the music's note, all shown once; what it lacks.
  rekit::Status pm;
  pm.game = "mech3-pm", pm.version = "pm-v9.9.9", pm.state = rekit::Status::kReady, pm.where = quiet, pm.data = "1.0";
  pm.setup = rekit::kServedSetup, pm.play = rekit::kPlayOptions, pm.user = pmwd;
  pm.notes = mech3::setup::check_install(quiet, pmwd, true).warnings;
  for (const std::string& n : sdlfe::launcher_notes("", false, true, (fs::path(pmwd) / "music").make_preferred().string())) pm.notes.push_back(n);
  pm.notes_once = static_cast<int>(pm.notes.size()), pm.lacks = {"music", "full-quality sounds"};
  // An older mw3pm: no "setup": 1, its files not found; mw3.cfg's pm_install= taken unchecked (b6), no notes.
  rekit::Status older;
  older.game = "mech3-pm", older.version = "pm-v1.2.10";
  answer("mw3pm", older);
  std::ofstream(wd + "/mw3.cfg") << "pm_install=" << quiet << "\n";
  std::string text = run(pm_play, "older");
  EXPECT(text.find("notes shown") == std::string::npos && starts() == 1 && cfg("pm_notes").empty() &&
         text.find("games: pm: lacks") == std::string::npos);
  // Its status: its notes shown once, under pm_notes=; the next start only logs them.
  answer("mw3pm", pm);
  text = run(pm_play, "status");
  const std::string hash = cfg("pm_notes");
  EXPECT(text.find("games: pm: status ready") != std::string::npos && text.find("games: pm: lacks music, full-quality sounds") != std::string::npos &&
         text.find("note: Its zbd\\soundsH.zbd is empty") != std::string::npos && text.find("Pirate's Moon's notes shown") != std::string::npos &&
         starts() == 2 && !hash.empty());
  text = run(pm_play, "status again");
  std::printf("  pm_notes= %s from the status, %s the next start\n", hash.c_str(), cfg("pm_notes").c_str());
  EXPECT(text.find("notes shown") == std::string::npos && starts() == 3 && cfg("pm_notes") == hash);
  // Where its status says, with no pm_install=: in use, and mw3.cfg follows it; found by its search: offered.
  std::ofstream(wd + "/mw3.cfg") << "";
  text = run({"--launcher-shot", dir + "/main.bmp", "--launcher-screen", "main"}, "where");
  EXPECT(text.find("Pirate's Moon at " + quiet + ": ready") != std::string::npos &&
         text.find("entry PIRATE'S MOON: Ready") != std::string::npos && cfg("pm_install") == quiet);
  rekit::Status found = pm;
  found.note = "found by the search, not set up yet";
  answer("mw3pm", found);
  std::ofstream(wd + "/mw3.cfg") << "";
  text = run({"--launcher-shot", dir + "/main.bmp", "--launcher-screen", "main"}, "found");
  EXPECT(text.find("Pirate's Moon found at " + quiet + ": offered, not taken") != std::string::npos && cfg("pm_install").empty());
  unsetenv("MW3_PM_BIN");
  // MechWarrior 3: its copy as reported (offered by its note), its notes screen in the order before, the check's last.
  rekit::Status mw3;
  mw3.game = "mech3", mw3.version = "v9.9.9", mw3.state = rekit::Status::kReady, mw3.where = MW3_GAME_DIR, mw3.data = "1.2";
  mw3.setup = rekit::kServedSetup, mw3.play = rekit::kPlayOptions, mw3.user = wd, mw3.lacks = {"music"};
  mw3.notes = {"A start check's note."};
  for (const std::string& n : sdlfe::launcher_notes("1.2", false, true, (fs::path(wd) / "music").make_preferred().string())) mw3.notes.push_back(n);
  mw3.notes_once = 1;
  answer("mw3", mw3);
  setenv("MW3_GAME_BIN", stand_in("mw3").c_str(), 1);
  text = run({"--launcher-shot", dir + "/notes.bmp", "--launcher-screen", "notes"}, "mw3 notes");
  const size_t music = text.find("note: No music yet"), check = text.find("note: A start check's note.");
  EXPECT(text.find("games: mw3: status ready") != std::string::npos && text.find("games: mw3: lacks music") != std::string::npos &&
         text.find(std::string("Found MechWarrior 3 1.2 at ") + MW3_GAME_DIR + ".") != std::string::npos &&
         music != std::string::npos && check != std::string::npos && music < check);
  mw3.note = "found by the search, not set up yet";
  answer("mw3", mw3);
  text = run({"--launcher-shot", dir + "/main.bmp", "--launcher-screen", "main"}, "mw3 found");
  EXPECT(text.find(std::string("the game files at ") + MW3_GAME_DIR + ": offered to copy them in") != std::string::npos);
  EXPECT(starts() == 3);  // no stand-in started by a status or a shot
  for (const char* k : {"MW3_GAME_BIN", "MW3_PM_WRITE_DIR", "MW3_FIND_INSTALL"}) unsetenv(k);
  if (!check::failures) fs::remove_all(dir, ec);
}
#endif

#if !defined(_WIN32)  // posix_spawn (ours, not on Windows)
// GAME FILES through the game (b3, docs/launcher-split.md): MechWarrior 3's ADD FROM MY DISC by the real mw3 (its
// --setup --add, the launcher's own screens): a cue sheet's music added; a data-only image, no audio tracks: NO MUSIC
// ADDED asked, the status still wanting the music; a stopped add: never asked. Pirate's Moon by a scripted mw3pm
// (its answers files the test writes): a look, then GO: its --install with its own user folder, pm_install= after;
// MechWarrior 3 shown there: its sentence, nothing installed; its --copies on the list; an add whose disc has no
// music: asked; a stopped one: not.
TEST(sdl_program_launcher_game_files_through_the_game) {
  namespace fs = std::filesystem;
  std::error_code ec;
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher files served", wd = dir + "/wd", pmwd = dir + "/pmwd";
  fs::remove_all(dir, ec);
  OWN_HOME(own, dir + "/home");
  for (const std::string& d : {wd, pmwd, dir + "/disc", dir + "/home"}) fs::create_directories(d, ec);
  auto text = [](const std::string& path) {
    std::ifstream in(path);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  };
  auto run = [&](const char* name, const std::vector<std::pair<const char*, std::string>>& env, std::vector<std::string> more = {}) {
    for (const auto& [k, v] : env) setenv(k, v.c_str(), 1);
    std::vector<std::string> args = {"--write-dir", wd, "--window", "640x480", "--hidden", "--nosound"};
    args.insert(args.end(), more.begin(), more.end());
    const std::string log = dir + "/" + name + ".log";
    int status = 0;
    EXPECT(waited(spawn_launcher(args, log), &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    for (const auto& [k, v] : env) unsetenv(k);
    return text(log);
  };
  const std::string home_was = std::getenv("HOME") ? std::getenv("HOME") : "";
  setenv("HOME", (dir + "/home").c_str(), 1);  // nothing of this computer's for a search to find
  setenv("MW3_NO_IMPORT", "1", 1);
  std::ofstream(wd + "/mw3.cfg") << "install=" << MW3_GAME_DIR << "\n";

  // MechWarrior 3 through the real mw3: no music anywhere, so ADD FROM MY DISC wants it.
  {
    std::string audio(2352 * 160, '\0');
    for (size_t i = 0; i < audio.size(); ++i) audio[i] = static_cast<char>(i * 7);
    std::ofstream(dir + "/disc/t1.bin", std::ios::binary) << std::string(2352 * 30, '\0');
    std::ofstream(dir + "/disc/t2.bin", std::ios::binary) << audio;
    std::ofstream(dir + "/disc/music.cue") << "FILE \"t1.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n"
                                              "FILE \"t2.bin\" BINARY\n  TRACK 02 AUDIO\n    INDEX 01 00:00:00\n";
    std::ofstream(dir + "/disc/data.cue") << "FILE \"t1.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n";
  }
  const std::string mw3 = dir + "/mw3", stopped = dir + "/mw3-stopped";
  std::ofstream(mw3) << "#!/bin/sh\n" << kAsksAsMw3 << "exit 0\n" << kVersionLine;
  rekit::SetupMessage stop;
  stop.done = true, stop.cancelled = true, stop.summary = "Stopped.";
  std::ofstream(stopped) << "#!/bin/sh\n[ \"$1 $2\" = \"--setup --add\" ] && { echo '" << rekit::setup_message_json(stop) << "'; exit 1; }\n"
                         << kAsksAsMw3 << "exit 0\n" << kVersionLine;
  for (const std::string& b : {mw3, stopped}) fs::permissions(b, fs::perms::owner_all, ec);
  setenv("MW3_GAME_BIN", mw3.c_str(), 1);
  std::string log = run("mw3 data only", {{"MW3_LAUNCHER_ADD", dir + "/disc/data.cue"}, {"MW3_LAUNCHER_FRAMES", "600"}});
  std::printf("  mw3 data-only disc: asked %d\n", log.find("no music added:") != std::string::npos);
  EXPECT(log.find("games: mw3: --setup --add") != std::string::npos && log.find("no music added:") != std::string::npos &&
         log.find("screen confirm: PLAY WITHOUT MUSIC") != std::string::npos && !fs::exists(wd + "/music", ec));
  setenv("MW3_GAME_BIN", stopped.c_str(), 1);
  log = run("mw3 stopped", {{"MW3_LAUNCHER_ADD", dir + "/disc/music.cue"}, {"MW3_LAUNCHER_FRAMES", "600"}});
  EXPECT(log.find("games: mw3: --setup --add") != std::string::npos && log.find("no music added:") == std::string::npos &&
         log.find("PLAY WITHOUT MUSIC") == std::string::npos && !fs::exists(wd + "/music", ec));
  setenv("MW3_GAME_BIN", mw3.c_str(), 1);
  log = run("mw3 music", {{"MW3_LAUNCHER_ADD", dir + "/disc/music.cue"}, {"MW3_LAUNCHER_FRAMES", "600"}});
  std::printf("  mw3 cue's music: added %d\n", log.find("1 music track was added.") != std::string::npos);
  EXPECT(log.find("1 music track was added.") != std::string::npos && log.find("no music added:") == std::string::npos &&
         fs::is_regular_file(wd + "/music/track02.wav", ec) && log.find("games: mw3: status ready") != std::string::npos);
  unsetenv("MW3_GAME_BIN");

  // Pirate's Moon through a scripted mw3pm: each ask's answer from <verb>.json, its asks in asks.txt; a <verb>.after
  // becomes its status once it answers (an install sets it up).
  const std::string pm = dir + "/mw3pm", picked = dir + "/pm-pick", where = dir + "/pm-installed";
  fs::create_directories(picked, ec), fs::create_directories(where, ec);  // where its status says: there (b6: a status's
                                                                          // copy is matched on disk)
  std::ofstream(pm) << "#!/bin/sh\nD='" << dir << "'\n"
                    << "if [ \"$1\" = --status ]; then cat \"$D/status.json\"; exit 0; fi\n"
                    << "if [ \"$1\" = --setup ]; then shift; echo \"$@\" >> \"$D/asks.txt\"; v=${1#--}\n"
                    << "  [ -f \"$D/$v.after\" ] && cp \"$D/$v.after\" \"$D/status.json\"; cat \"$D/$v.json\"; exit 0; fi\n"
                    << "echo \"$@\" > \"$D/started.txt\"\nexit 0\n" << kVersionLine;
  fs::permissions(pm, fs::perms::owner_all, ec);
  auto put = [&](const std::string& name, const std::string& json) { std::ofstream(dir + "/" + name) << json << "\n"; };
  rekit::Status none;
  none.game = "mech3-pm", none.version = "pm-v9.9.9", none.state = rekit::Status::kMissing, none.setup = rekit::kServedSetup;
  none.play = rekit::kPlayOptions, none.user = pmwd;
  rekit::Status ready = none;
  ready.state = rekit::Status::kReady, ready.where = where, ready.data = "1.0", ready.lacks = {"music"};
  put("status.json", rekit::status_json(none));
  put("install.after", rekit::status_json(ready));
  rekit::SetupMessage look, install;
  look.done = look.ok = true, look.words = "The Pirate's Moon disc.", look.path = picked, look.into = pmwd + "/install";
  install.done = install.ok = true, install.words = look.words, install.where = where;
  install.summary = "MechWarrior 3: Pirate's Moon 1.0 is installed in " + where + ".";
  put("look.json", rekit::setup_message_json(look));
  put("install.json", rekit::setup_message_json(install));
  setenv("MW3_PM_BIN", pm.c_str(), 1);
  setenv("MW3_PM_WRITE_DIR", pmwd.c_str(), 1);
  log = run("pm install", {{"MW3_LAUNCHER_FILES", "pm"}, {"MW3_LAUNCHER_PICK", picked}, {"MW3_LAUNCHER_GO", "1"}, {"MW3_LAUNCHER_NO_PLAY", "1"},
                           {"MW3_LAUNCHER_FRAMES", "600"}});
  const std::string asks = text(dir + "/asks.txt");
  std::printf("  pm asks: %s", asks.c_str());
  EXPECT(asks == "--look " + picked + " --write-dir " + pmwd + "\n--install " + picked + " --write-dir " + pmwd + "\n");
  EXPECT(log.find("found plate: pm-pick (The Pirate's Moon disc.)") != std::string::npos &&
         log.find(install.summary) != std::string::npos && text(wd + "/mw3.cfg").find("pm_install=" + where + "\n") != std::string::npos &&
         !fs::exists(dir + "/started.txt", ec));
  // MechWarrior 3 shown in Pirate's Moon's GAME FILES: its own sentence, nothing installed.
  fs::remove(dir + "/asks.txt", ec);
  rekit::SetupMessage other;
  other.done = true, other.summary = "This is MechWarrior 3, not Pirate's Moon: give it under MECHWARRIOR 3's GAME FILES.";
  put("look.json", rekit::setup_message_json(other));
  log = run("pm other", {{"MW3_LAUNCHER_FILES", "pm"}, {"MW3_LAUNCHER_PICK", MW3_GAME_DIR}, {"MW3_LAUNCHER_GO", "1"}, {"MW3_LAUNCHER_FRAMES", "300"}});
  EXPECT(log.find(other.summary) != std::string::npos && text(dir + "/asks.txt").find("--install") == std::string::npos);
  // Its copies on GAME FILES' list.
  rekit::SetupMessage row, end;
  row.copy = where, row.copy_data = "1.0", row.copy_in_use = true, row.copy_missing = {"music"};
  end.done = end.ok = true;
  put("copies.json", rekit::setup_message_json(row) + "\n" + rekit::setup_message_json(end));
  log = run("pm copies", {}, {"--launcher-shot", dir + "/copies.bmp", "--launcher-screen", "pmcopies"});
  EXPECT(log.find("copy " + where + ": 1.0, in use, missing music") != std::string::npos);
  // ADD FROM MY DISC: a disc with no music, asked; a stopped add, not.
  rekit::SetupMessage added;
  added.done = added.ok = true, added.summary = "There is no music on that disc.";
  put("add.json", rekit::setup_message_json(added));
  log = run("pm add", {{"MW3_LAUNCHER_FILES", "pm"}, {"MW3_LAUNCHER_ADD", picked}, {"MW3_LAUNCHER_FRAMES", "300"}});
  EXPECT(log.find("games: pm: --setup --add") != std::string::npos && log.find("no music added: There is no music on that disc.") != std::string::npos);
  put("add.json", rekit::setup_message_json(stop));
  log = run("pm add stopped", {{"MW3_LAUNCHER_FILES", "pm"}, {"MW3_LAUNCHER_ADD", picked}, {"MW3_LAUNCHER_FRAMES", "300"}});
  EXPECT(log.find("games: pm: --setup --add") != std::string::npos && log.find("no music added:") == std::string::npos);
  for (const char* k : {"MW3_PM_BIN", "MW3_PM_WRITE_DIR", "MW3_NO_IMPORT"}) unsetenv(k);
  setenv("HOME", home_was.c_str(), 1);
  if (!check::failures) fs::remove_all(dir, ec);
}
#endif

#if !defined(_WIN32)  // posix_spawn (ours, not on Windows)
// Installed anywhere (docs/launcher.md): the launcher in a folder with a space,
// an apostrophe and letters outside ASCII finds mw3 and mw3pm beside itself with
// no variable naming them, and again once the folder is moved; the settings
// stay as they were, since nothing keeps where the programs were.
TEST(sdl_program_launcher_follows_a_moved_folder) {
  const std::filesystem::path install = std::filesystem::path(MW3_GAME_DIR).parent_path() / "pm";
  std::error_code ec;
  if (!std::filesystem::is_regular_file(install / "Mech3.exe", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher_moved";
  std::filesystem::remove_all(dir, ec);
  const std::string before = dir + "/Pilot's caf\xc3\xa9 \xd0\x96", after = dir + "/moved it's \xc3\xa9/again";
  std::filesystem::create_directories(before, ec);
  std::filesystem::create_directories(dir + "/wd", ec);
  std::filesystem::create_directories(std::filesystem::path(after).parent_path(), ec);
  const std::string cfg_text = "install=" + std::string(MW3_GAME_DIR) + "\npm_install=" + install.string() + "\n";
  std::ofstream(dir + "/wd/mw3.cfg") << cfg_text;
  std::filesystem::copy_file(MW3_LAUNCHER_BIN, before + "/mw3launcher", ec);
  EXPECT(!ec);
  for (const char* name : {"mw3", "mw3pm"}) {
    const std::string p = before + "/" + name;
    std::ofstream(p) << "#!/bin/sh\n{ echo \"$0\"; for a in \"$@\"; do echo \"$a\"; done; } > \"" << dir << "/" << name << ".txt\"\nexit 0\n";
    std::filesystem::permissions(p, std::filesystem::perms::owner_all, ec);
  }
  auto first_two = [&](const char* name) {
    std::ifstream f(dir + "/" + name + ".txt");
    std::string a, b;
    std::getline(f, a), std::getline(f, b);
    return a + "|" + b;
  };
  auto run = [&](const std::string& at, const char* flag) {
    const std::string bin = at + "/mw3launcher", log = dir + "/run.log";
    const pid_t pid = spawn_bin(bin.c_str(), {"--write-dir", dir + "/wd", flag, "--window", "640x480", "--hidden", "--nosound"}, log);
    int status = 0;
    EXPECT(pid > 0 && waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
  };
  unsetenv("MW3_PM_BIN");
  unsetenv("MW3_GAME_BIN");
  setenv("MW3_PM_WRITE_DIR", (dir + "/pmwd").c_str(), 1);  // never the player's own
  for (const std::string& at : {before, after}) {
    if (at == after) std::filesystem::rename(before, after, ec);
    EXPECT(!ec);
    run(at, "--launcher-pm");
    EXPECT(first_two("mw3pm") == at + "/mw3pm|--install");
    run(at, "--launcher-play");
    EXPECT(first_two("mw3") == at + "/mw3|" + MW3_GAME_DIR);
    std::filesystem::remove(dir + "/mw3.txt", ec), std::filesystem::remove(dir + "/mw3pm.txt", ec);
  }
  unsetenv("MW3_PM_WRITE_DIR");
  std::ifstream c(dir + "/wd/mw3.cfg");
  std::string kept;  // pm_notes= (the PM notes last shown) is not where anything is
  for (std::string l; std::getline(c, l);)
    if (l.rfind("pm_notes=", 0) != 0) kept += l + "\n";
  std::printf("launcher moved: settings %s\n", kept == cfg_text ? "as they were" : "changed");
  EXPECT(kept == cfg_text);
}
#endif

#if !defined(_WIN32)  // posix_spawn (ours, not on Windows)
// The movies on a wide screen (W1, docs/fmv.md section 8): INTRO, C4WIN and
// a 4:3 briefing imported (mw3import, FFmpeg), their shapes measured from the
// pictures (INTRO letterboxed throughout; C4WIN letterboxed, then its 4:3
// ending; C1M1 4:3), then hidden 1920x1080 shots on a 16:9 screen mode:
// INTRO across the whole width with bars above and below, C1M1 at the
// screen's height with black sides. Skipped without FFmpeg in the importer.
namespace {
// The lit box (any channel over 24) of a 32-bit BMP: left, top, right, bottom.
bool bmp_lit_box(const std::string& path, int* w, int* h, int box[4]) {
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  std::vector<uint8_t> d;
  uint8_t buf[65536];
  for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) d.insert(d.end(), buf, buf + n);
  std::fclose(f);
  if (d.size() < 54 || d[0] != 'B' || d[1] != 'M' || d[28] != 32) return false;
  auto u32 = [&](size_t at) { return static_cast<uint32_t>(d[at] | d[at + 1] << 8 | d[at + 2] << 16 | d[at + 3] << 24); };
  const uint32_t off = u32(10);
  *w = static_cast<int32_t>(u32(18));
  const int32_t sh = static_cast<int32_t>(u32(22));
  *h = std::abs(sh);
  if (static_cast<size_t>(off) + static_cast<size_t>(*w) * *h * 4 > d.size()) return false;
  box[0] = *w, box[1] = *h, box[2] = -1, box[3] = -1;
  for (int y = 0; y < *h; ++y)
    for (int x = 0; x < *w; ++x) {
      const size_t i = off + (static_cast<size_t>(y) * *w + x) * 4;
      if (std::max({d[i], d[i + 1], d[i + 2]}) <= 24) continue;
      const int row = sh > 0 ? *h - 1 - y : y;  // bottom up unless the height is negative
      box[0] = std::min(box[0], x), box[2] = std::max(box[2], x);
      box[1] = std::min(box[1], row), box[3] = std::max(box[3], row);
    }
  return true;
}
}  // namespace

TEST(sdl_program_movies_keep_their_shape_on_a_wide_screen) {
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!std::filesystem::exists(MW3_IMPORT_BIN, ec) || !std::filesystem::exists(install + "/video/INTRO.AVI", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/wide_movies";
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir, ec);
  for (const char* name : {"intro", "c4win", "c1m1", "c1"}) {  // c1m1's block plays c1 first
    const pid_t pid = spawn_bin(MW3_IMPORT_BIN, {"--install", install, "--write-dir", dir, "--only", name},
                                dir + "/import-" + name + ".log");
    int status = 0;
    if (pid > 0) waitpid(pid, &status, 0);
  }
  if (!std::filesystem::exists(dir + "/video/intro.fmv", ec)) return;  // no FFmpeg in this importer
  // The shapes, measured.
  auto runs_of = [&](const char* name) {
    std::vector<mech3::MovieFrameScan> f;
    int32_t w = 0, h = 0;
    if (!mech3::scan_imported_movie(dir + "/video/" + name, &f, &w, &h)) return std::vector<mech3::MovieShapeRun>{};
    return mech3::movie_shape_runs(f, w, h, 15);
  };
  const auto intro = runs_of("intro"), c4win = runs_of("c4win"), c1m1 = runs_of("c1m1");
  std::printf("shapes: %s | %s | %s\n", mech3::movie_shape_line("intro", intro).c_str(),
              mech3::movie_shape_line("c4win", c4win).c_str(), mech3::movie_shape_line("c1m1", c1m1).c_str());
  // INTRO: 640x320 inside its frame (rows 80..400, give or take the
  // pictures' own edges), the whole movie one run.
  EXPECT(intro.size() == 1 && !intro[0].whole && intro[0].top >= 70 && intro[0].top <= 90 && intro[0].bottom >= 395 &&
         intro[0].bottom <= 410);
  // C4WIN: letterboxed (its 640x240 picture and the taller shots beside it),
  // then the 4:3 ending from a cut about 68 s in (frame 1020 at 15 a second).
  EXPECT(c4win.size() == 2 && !c4win[0].whole && c4win[0].top >= 90 && c4win[0].top <= 125 && c4win[0].bottom >= 355 &&
         c4win[0].bottom <= 385 && c4win[1].whole && c4win[1].start >= 990 && c4win[1].start <= 1050);
  // C1M1: a 4:3 briefing, left alone.
  EXPECT(c1m1.size() == 1 && c1m1[0].whole);
  // The shots on a 16:9 mode (13, 1920x1080, as the graphics options save it).
  if (std::FILE* f = std::fopen((dir + "/settings.reg").c_str(), "w")) {
    std::fputs("Windows Registry Editor Version 5.00\n\n[HKEY_CURRENT_USER\\SOFTWARE\\MicroProse\\MechWarrior 3\\1.0]\n"
               "\"InGameVMode\"=dword:0000000d\n", f);
    std::fclose(f);
  }
  auto shot = [&](const char* movie, const char* frame, int box[4]) {
    const std::string bmp = dir + "/" + movie + ".bmp";
    const pid_t pid = spawn_mw3({"--write-dir", dir, "--movie", movie, "--window", "1920x1080", "--nosound", "--hidden",
                                 "--shot", bmp, "--shot-frame", frame},
                                dir + "/" + movie + ".log");
    int status = 0;
    if (pid > 0) waitpid(pid, &status, 0);
    int w = 0, h = 0;
    return bmp_lit_box(bmp, &w, &h, box) && w == 1920 && h == 1080;
  };
  int a[4] = {}, b[4] = {};
  const bool sa = shot("INTRO", "300", a), sb = shot("c1m1", "100", b);
  std::printf("1920x1080: INTRO lit %d..%d x %d..%d, C1M1 lit %d..%d x %d..%d\n", a[0], a[2], a[1], a[3], b[0], b[2], b[1], b[3]);
  // INTRO across the width, black bars above and below (its 322 rows at 3x: 966 of 1080).
  EXPECT(sa && a[0] <= 8 && a[2] >= 1911 && a[1] >= 40 && a[3] <= 1040);
  // C1M1 at the screen's height, 1440 wide in the middle: black sides.
  EXPECT(sb && b[0] >= 230 && b[2] <= 1690 && b[1] <= 30 && b[3] >= 1050);
  // The shipped movies' shapes are the table's: none measured, none written.
  std::ifstream cache(dir + "/movie-shapes.txt");
  const std::string text((std::istreambuf_iterator<char>(cache)), std::istreambuf_iterator<char>());
  EXPECT(text.find("intro/") == std::string::npos && text.find("c1/") == std::string::npos);
}

// The opening's still (SPLASH's mech3splash, after INTRO) on a 16:9 mode, with
// the wide menus and without: 4:3 at the screen's height, black sides, never
// stretched (pm-tests.md front-end item 2). No movies needed (-nofmv).
TEST(sdl_program_splash_keeps_its_shape_on_a_wide_screen) {
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!std::filesystem::exists(install + "/zbd/mechlib.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/wide_splash";
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir, ec);
  for (const char* wide : {"--wide-menus", "--no-wide-menus"}) {
    if (std::FILE* f = std::fopen((dir + "/settings.reg").c_str(), "w")) {
      std::fputs("Windows Registry Editor Version 5.00\n\n[HKEY_CURRENT_USER\\SOFTWARE\\MicroProse\\MechWarrior 3\\1.0]\n"
                 "\"InGameVMode\"=dword:0000000d\n", f);
      std::fclose(f);
    }
    const std::string bmp = dir + "/splash" + wide + ".bmp";
    const pid_t pid = spawn_mw3({"--install", install, "--write-dir", dir, "--no-launcher", "-nofmv", wide, "--window",
                                 "1920x1080", "--nosound", "--hidden", "--shot", bmp, "--shot-any", "--shot-frame", "2"},
                                dir + "/splash" + wide + ".log");
    int status = 0;
    if (pid > 0) waitpid(pid, &status, 0);
    int w = 0, h = 0, b[4] = {};
    const bool ok = bmp_lit_box(bmp, &w, &h, b) && w == 1920 && h == 1080;
    std::printf("%s: splash lit %d..%d x %d..%d\n", wide, b[0], b[2], b[1], b[3]);
    EXPECT(ok && b[0] >= 230 && b[2] <= 1690 && b[1] <= 30 && b[3] >= 1050);  // 1440 wide in the middle
  }
}
#endif
#endif

#if !defined(_WIN32)  // posix_spawn
// The notes test's one case (above), on `bin`'s own find screen: shared by both games' suites, Pirate's Moon's with
// its own folder and its mw3.cfg's install= (screen "pmdisc").
void notes_fit_case(const char* bin, const char* name, const std::vector<std::string>& without, const char* screen, int want,
                    const char* says) {
  namespace fs = std::filesystem;
  std::error_code ec;
  const std::string dir = std::string(MW3_TEST_TMP) + "/launcher notes";
  const std::string wd = dir + "/A Player With A Rather Long Name/AppData/Roaming/MicroProse/MechWarrior 3";
  const fs::path pm_game = fs::path(MW3_GAME_DIR).parent_path() / "pm";
  const bool pm = std::string(screen) == "pmdisc";
  // An install of links to `from`, without its movies, its soundsH.zbd empty, and without the zbd folders named.
  auto stage = [&](const fs::path& from, const std::string& to, const std::vector<std::string>& gone) {
    fs::create_directories(to + "/zbd", ec);
    for (fs::directory_iterator it(from, ec), end; !ec && it != end; it.increment(ec)) {
      std::string n = it->path().filename().string();
      for (char& ch : n) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
      if (n != "zbd" && n != "video") fs::create_symlink(fs::absolute(it->path()), to + "/" + it->path().filename().string(), ec);
    }
    for (fs::directory_iterator it(from / "zbd", ec), end; !ec && it != end; it.increment(ec)) {
      const std::string n = it->path().filename().string();
      if (n != "soundsH.zbd" && std::find(gone.begin(), gone.end(), n) == gone.end())
        fs::create_symlink(fs::absolute(it->path()), to + "/zbd/" + n, ec);
    }
    std::ofstream(to + "/zbd/soundsH.zbd") << "";
  };
  fs::remove_all(dir, ec);
  if (!pm) stage(MW3_GAME_DIR, wd + "/install", without);
  std::string own_wd = wd;
  if (pm) {  // mw3pm's own folder and its mw3.cfg's install=
    stage(pm_game, dir + "/pm game", {});
    own_wd = wd + "/Pirate's Moon";
    fs::create_directories(own_wd, ec);
    std::ofstream(own_wd + "/mw3.cfg") << "install=" << dir << "/pm game\n";
  }
  const std::string bmp = dir + "/notes.bmp", log = dir + "/notes.log";
  int status = 0;
  const pid_t pid = spawn_bin(bin, {"--nosound", "--write-dir", own_wd, "--launcher-shot", bmp, "--launcher-screen", screen}, log);
  EXPECT(waited(pid, &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
  std::ifstream f(log);
  const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  const size_t at = text.find("mw3: launcher: notes: ");
  const std::string line = at == std::string::npos ? std::string() : text.substr(at, text.find('\n', at) - at);
  int notes = 0, size = 0, width = 0, status_y = 0, add_y = 0, ok_y = 0;
  const int got = std::sscanf(line.c_str(), "mw3: launcher: notes: %d at size %d and width %d, the status line at y %d, ADD FROM MY DISC at %d, OK at %d",
                              &notes, &size, &width, &status_y, &add_y, &ok_y);
  std::printf("  %s: %s\n", name, line.c_str());
  EXPECT(text.find(says) != std::string::npos && text.find("soundsH.zbd is empty") != std::string::npos);
  EXPECT(got == 6 && notes == want && line.find("above the buttons") != std::string::npos);
  EXPECT(size >= 12 && add_y == 318 && ok_y == 384);          // read without effort, the buttons where they were
  EXPECT(status_y > 162 + 4 * size && status_y + 14 <= 312);  // under the notes' lines, above ADD FROM MY DISC
  // Drawn: the status line's amber is on its own rows, under the notes (the picture behind has warm pixels
  // of its own, so the rows above are not counted).
  SDL_Surface* img = SDL_LoadBMP(bmp.c_str());
  SDL_Surface* cs = img ? SDL_ConvertSurface(img, SDL_PIXELFORMAT_ARGB8888) : nullptr;
  int on_row = 0;
  auto amberish = [](uint32_t p) {  // the status line's colour, not the notes' white
    const int r = p >> 16 & 0xff, g = p >> 8 & 0xff, b = p & 0xff;
    return r > 190 && g > 130 && r - g > 25 && r - b > 35;
  };
  for (int y = status_y; cs && y < status_y + 16; ++y)
    for (int x = 200; x < 654; ++x) on_row += amberish(static_cast<const uint32_t*>(cs->pixels)[y * (cs->pitch / 4) + x]);
  std::printf("  %s: the status line's colour: %d pixels on its rows\n", name, on_row);
  EXPECT(cs && on_row > 100);
  if (cs) SDL_DestroySurface(cs);
  if (img) SDL_DestroySurface(img);
  fs::remove_all(dir, ec);
}
// The player's own files among the game's (BT-200, the kit's): a second setup keeps an added file where it is and a
// changed one in "kept files"; another copy chosen (CHANGE, or Shift at a start) takes the rebuild's own earlier copy
// away, never what the player put in it. Made-up files, read by mw3 itself.
namespace own_files {
std::string slurp_file(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
void put(const std::string& p, const std::string& text) {
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(p).parent_path(), ec);
  std::ofstream(p, std::ios::binary) << text;
}
// A small copy an older rebuild made (its mark: copied in, never read in place). Its reader.zbd ends as the game's own
// (source_map.cpp, reader_info): MechWarrior 3's version 1 eight bytes before the end, Pirate's Moon's 2 twelve before.
#if defined(MW3_PM_SUITE)
const std::string kReader = std::string("the game's reader") + std::string("\x02\0\0\0\0\0\0\0\0\0\0\0", 12);
#else
const std::string kReader = std::string("the game's reader") + std::string("\0\0\0\0\x01\0\0\0\0\0\0\0", 12);
#endif
void made_up_copy(const std::string& at) {
  for (const char* n : {"zbd/interp.zbd", "Mech3.exe", "Mech3Msg.dll", "video/intro.avi"}) put(at + "/" + n, std::string("the game's ") + n);
  put(at + "/zbd/reader.zbd", kReader);
  put(at + "/mw3-install.txt", "x\n");
}
int run_mw3(const std::vector<std::string>& args, const std::string& log) {
  int status = 0;
  return waited(spawn_mw3(args, log), &status, 120) && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
}  // namespace own_files

TEST(sdl_program_setup_again_keeps_the_players_own_files) {
  using namespace own_files;
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/setup_again", src = dir + "/old copy", out = dir + "/wd/install";
  std::error_code ec;
  fs::remove_all(dir, ec);
  OWN_HOME(own, dir + "/home");
  made_up_copy(src);
  fs::create_directories(dir + "/drives", ec);
  setenv("MW3_FIND_INSTALL", "1", 1);  // no look for a copy on this computer, nor in its drives
  setenv("MW3_DISC_DRIVES", (dir + "/drives").c_str(), 1);
  const std::vector<std::string> ask = {"--setup", "--install", src, "--write-dir", dir + "/wd"};
  EXPECT(run_mw3(ask, dir + "/first.log") == 0 && slurp_file(out + "/zbd/reader.zbd") == kReader);
  EXPECT(fs::exists(out + "/rebuild-files.sha256", ec));
  put(out + "/zbd/mine/skin.png", "my skin");
  put(out + "/zbd/interp.zbd", "my own interp");
  for (const char* round : {"second", "third"}) {
    EXPECT(run_mw3(ask, dir + "/" + round + ".log") == 0);
    const std::string kept = out + "/kept files/zbd/interp.zbd";
    std::printf("  %s setup: added kept %d, changed kept %d\n", round, slurp_file(out + "/zbd/mine/skin.png") == "my skin", slurp_file(kept) == "my own interp");
    EXPECT(slurp_file(out + "/zbd/mine/skin.png") == "my skin" && slurp_file(kept) == "my own interp");
    EXPECT(slurp_file(out + "/zbd/interp.zbd") == "the game's zbd/interp.zbd");
    const std::string list = slurp_file(out + "/rebuild-files.sha256");
    EXPECT(list.find("reader.zbd") != std::string::npos && list.find("skin.png") == std::string::npos && list.find("kept files") == std::string::npos);
  }
  EXPECT(slurp_file(dir + "/second.log").find("kept in") != std::string::npos);  // said in its answer
  // The game's own find screen's INSTALL writes the list too, for the next setup to tell the player's files by.
  setenv("MW3_LAUNCHER_FRAMES", "900", 1);
  setenv("MW3_CATALOG_URL", ("file://" + dir + "/none.json").c_str(), 1);  // nothing asked online
  setenv("MW3_LAUNCHER_PICK", src.c_str(), 1);
  run_mw3({"--setup", "--write-dir", dir + "/wd2", "--window", "640x480", "--nosound", "--no-import", "--hidden"}, dir + "/find.log");
  std::printf("  the find screen's install: %d, its list %d\n", fs::exists(dir + "/wd2/install/zbd/reader.zbd", ec), fs::exists(dir + "/wd2/install/rebuild-files.sha256", ec));
  EXPECT(fs::exists(dir + "/wd2/install/zbd/reader.zbd", ec) && fs::exists(dir + "/wd2/install/rebuild-files.sha256", ec));
  for (const char* v : {"MW3_FIND_INSTALL", "MW3_DISC_DRIVES", "MW3_LAUNCHER_FRAMES", "MW3_CATALOG_URL", "MW3_LAUNCHER_PICK"}) unsetenv(v);
  if (!check::failures) fs::remove_all(dir, ec);
}

TEST(sdl_program_choosing_another_copy_keeps_the_players_own_files) {
  using namespace own_files;
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/choose_again", other = dir + "/Other Copy", install = dir + "/wd/install";
  std::error_code ec;
  fs::remove_all(dir, ec);
  OWN_HOME(own, dir + "/home");
  setenv("MW3_FIND_INSTALL", "1", 1);
  setenv("MW3_START_ONLY", "1", 1);
  setenv("MW3_LAUNCHER_FRAMES", "900", 1);
  setenv("MW3_CATALOG_URL", ("file://" + dir + "/none.json").c_str(), 1);  // nothing asked online
  setenv("MW3_LAUNCHER_PICK", other.c_str(), 1);
  setenv("MW3_LAUNCHER_GO", "1", 1);
  const auto again = [&](const char* log) {
    const int code = run_mw3({"--choose-files", "--write-dir", dir + "/wd", "--window", "640x480", "--nosound", "--no-import", "--hidden"}, dir + "/" + log);
    return code == 0 && slurp_file(dir + "/" + log).find("start only: install " + other) != std::string::npos;
  };
  made_up_copy(other);
  fs::remove(other + "/mw3-install.txt", ec);  // the player's own: played where it is
  const auto in_use = [&] {
    made_up_copy(install);
    put(dir + "/wd/mw3.cfg", "install=" + install + "\n");
  };
  // No list of which are the game's (an older rebuild's): left whole.
  in_use();
  put(install + "/zbd/mine/skin.png", "my skin");
  EXPECT(again("no_list.log") && slurp_file(install + "/zbd/mine/skin.png") == "my skin" && fs::exists(install + "/Mech3.exe", ec));
  EXPECT(slurp_file(dir + "/no_list.log").find("is no longer used: left: ") != std::string::npos);
  // With one: the game's go, an added file and a changed one stay in "kept files".
  fs::remove_all(install, ec);
  in_use();
  std::string why;
  EXPECT(rekit::write_manifest(install, {}, nullptr, &why));
  put(install + "/zbd/mine/skin.png", "my skin");
  put(install + "/zbd/interp.zbd", "my own interp");
  EXPECT(again("listed.log") && !fs::exists(install, ec));
  const std::string kept = dir + "/wd/kept files/install/zbd/";
  std::printf("  another copy: added kept %d, changed kept %d\n", slurp_file(kept + "mine/skin.png") == "my skin", slurp_file(kept + "interp.zbd") == "my own interp");
  EXPECT(slurp_file(kept + "mine/skin.png") == "my skin" && slurp_file(kept + "interp.zbd") == "my own interp");
  EXPECT(slurp_file(dir + "/listed.log").find("is no longer used: removed, 2 of the player's kept") != std::string::npos);
  for (const char* v : {"MW3_FIND_INSTALL", "MW3_START_ONLY", "MW3_LAUNCHER_FRAMES", "MW3_LAUNCHER_PICK", "MW3_LAUNCHER_GO", "MW3_CATALOG_URL"}) unsetenv(v);
  if (!check::failures) fs::remove_all(dir, ec);
}

// The game's own find screen never goes on to the launcher's main screen (every game, the launcher's own update): the
// Vulkan words' BACK and TRY AGAIN did (Linux). BT-200.
TEST(sdl_program_find_screen_stays_the_games_after_the_vulkan_words) {
  using namespace own_files;
  const std::string dir = std::string(MW3_TEST_TMP) + "/vulkan_find";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  OWN_HOME(own, dir + "/home");
  std::filesystem::create_directories(dir + "/wd", ec);
  setenv("MW3_FIND_INSTALL", "1", 1);
  setenv("MW3_VULKAN_CHECK", "nodriver", 1);
  setenv("MW3_LAUNCHER_FRAMES", "30", 1);
  setenv("MW3_LAUNCHER_NAV", "back", 1);
  setenv("MW3_CATALOG_URL", ("file://" + dir + "/none.json").c_str(), 1);
  run_mw3({"--setup", "--write-dir", dir + "/wd", "--window", "640x480", "--nosound", "--hidden"}, dir + "/a.log");
  for (const char* v : {"MW3_FIND_INSTALL", "MW3_VULKAN_CHECK", "MW3_LAUNCHER_FRAMES", "MW3_LAUNCHER_NAV", "MW3_CATALOG_URL"}) unsetenv(v);
  const std::string log = slurp_file(dir + "/a.log");
  const size_t said = log.find("needs Vulkan graphics");
  std::printf("  Vulkan said %d, the find screen after BACK %d, the launcher's main screen %d\n", said != std::string::npos,
              log.find("screen find:", said) != std::string::npos, log.find("screen main:") != std::string::npos);
  EXPECT(said != std::string::npos && log.find("screen find:", said) != std::string::npos);
  EXPECT(log.find("screen main:") == std::string::npos && log.find("update check at the start") == std::string::npos);
}

// A controller connected while the find screen works (a look at a copy, an install, the picker) is taken at once, not lost
// with the other events left out then: its first press after moves the focus. BT-235; SDL's virtual one, in the program.
TEST(sdl_program_find_screen_takes_a_controller_connected_while_it_works) {
  using namespace own_files;
  const std::string dir = std::string(MW3_TEST_TMP) + "/late_pad";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  OWN_HOME(own, dir + "/home");
  std::filesystem::create_directories(dir + "/wd", ec);
  put(dir + "/not the game/readme.txt", "x");
  const std::vector<std::pair<const char*, std::string>> env = {
      {"MW3_FIND_INSTALL", "1"}, {"MW3_LAUNCHER_FRAMES", "60"}, {"MW3_LAUNCHER_FRAMES_HOLD", "checks"}, {"MW3_LAUNCHER_PAD", "1"},
      {"MW3_LAUNCHER_PICK", dir + "/not the game"}, {"MW3_CATALOG_URL", "file://" + dir + "/none.json"},
      {"SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS", "1"}};  // a hidden window never has the focus
  for (const auto& [k, v] : env) setenv(k, v.c_str(), 1);
  run_mw3({"--setup", "--write-dir", dir + "/wd", "--window", "640x480", "--nosound", "--hidden"}, dir + "/a.log");
  for (const auto& [k, v] : env) unsetenv(k);
  const std::string log = slurp_file(dir + "/a.log");
  const size_t at = log.find("pad: connected while it works"), pressed = log.find("pad: pressed down, focus ", at);
  std::printf("  connected while it works %d; %s\n", at != std::string::npos,
              pressed == std::string::npos ? "never pressed" : log.substr(pressed, log.find('\n', pressed) - pressed).c_str());
  EXPECT(at != std::string::npos && pressed != std::string::npos);
  EXPECT(log.find("pad: pressed down, focus nothing") == std::string::npos);
}

#if defined(MW3PM_BIN)
// Pirate's Moon's own find screen and checks (launcher split b6): what the launcher did for Pirate's Moon before
// b6 is mw3pm's now, so these run against mw3pm (MW3PM_BIN, which the pm branch's suite defines), each with its own
// user folder (--write-dir) and an empty HOME, so no install of the machine's is found or touched.
namespace pmbin {
std::string read(const std::string& path) {
  std::ifstream in(path);
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
bool in(const std::string& text, const std::string& what) { return text.find(what) != std::string::npos; }
// mw3pm with `args`, the env's pairs set for the run; its log, and its exit in *code (-1: did not end).
std::string run(const std::string& log, const std::vector<std::string>& args,
                const std::vector<std::pair<const char*, std::string>>& env, int* code, int seconds = 120) {
  for (const auto& [k, v] : env) setenv(k, v.c_str(), 1);
  int status = 0;
  const bool ended = waited(spawn_bin(MW3PM_BIN, args, log), &status, seconds) && WIFEXITED(status);
  *code = ended ? WEXITSTATUS(status) : -1;
  for (const auto& [k, v] : env) unsetenv(k);
  return read(log);
}
}  // namespace pmbin

// BEFORE YOU PLAY's notes on mw3pm's own find screen: its empty soundsH.zbd and no music, the folder in the music note
// longer still (the reported case); above the buttons, as MechWarrior 3's (sdl_program_launcher_notes_fit_above_the_buttons).
TEST(sdl_pm_find_screen_notes_fit_above_the_buttons) {
  if (!std::filesystem::is_regular_file(std::filesystem::path(MW3_GAME_DIR).parent_path() / "pm" / "Mech3.exe")) return;
  notes_fit_case(MW3PM_BIN, "Pirate's Moon", {}, "pmdisc", 2, "ADD FROM MY DISC puts the disc's copy in your settings folder");
}

// mw3pm's list of the copies (docs/launcher.md, The copies on this computer): its own mw3.cfg's install=, in use.
TEST(sdl_pm_find_screen_lists_its_copy) {
  namespace fs = std::filesystem;
  const fs::path pm = fs::path(MW3_GAME_DIR).parent_path() / "pm";
  std::error_code ec;
  if (!fs::is_regular_file(pm / "Mech3.exe", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/pm_copies";
  fs::remove_all(dir, ec);
  OWN_HOME(own, dir + "/home");
  fs::create_directories(dir + "/pmwd", ec), fs::create_directories(dir + "/home", ec);
  std::ofstream(dir + "/pmwd/mw3.cfg") << "install=" << pm.string() << "\n";
  int code = -1;
  const std::string log = pmbin::run(dir + "/pmcopies.log", {"--nosound", "--write-dir", dir + "/pmwd", "--launcher-shot",
                                                              dir + "/pmcopies.bmp", "--launcher-screen", "pmcopies"},
                                     {{"HOME", dir + "/home"}, {"MW3_FIND_INSTALL", "1"}}, &code);
  std::printf("  pm copies: listed in use %d\n", pmbin::in(log, "copy " + pm.string() + ": 1.0, in use"));
  EXPECT(code == 0 && pmbin::in(log, "copy " + pm.string() + ": 1.0, in use") &&
         pmbin::in(log, "screen copies: IN USE, PICK A FILE, PICK A FOLDER, BACK\n"));
  if (!check::failures) fs::remove_all(dir, ec);
}

// Pirate's Moon checks its own copy and says so in its --status (the launcher contract; before b6 the launcher's
// own checks, sdl_program_launcher_checks_pirates_moon): no Mech3Msg.dll stops it (files incomplete, its words);
// an empty soundsH.zbd and a missing world are notes, the launcher's to show once (notes_once;
// sdl_program_launcher_panels_from_the_status); the disc's soundsH.zbd in its own folder counts; a changed file
// makes its data "unknown". Each copy game/pm by links, a file gone, emptied or changed; none of them written.
TEST(sdl_pm_status_checks_its_copy) {
  namespace fs = std::filesystem;
  const fs::path game = fs::path(MW3_GAME_DIR).parent_path() / "pm";
  std::error_code ec;
  if (!fs::is_regular_file(game / "Mech3.exe", ec) || !fs::is_regular_file(game / "zbd" / "soundsH.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/pm status checks";
  fs::remove_all(dir, ec);
  OWN_HOME(own, dir + "/home");
  fs::create_directories(dir + "/home", ec);
  auto copy = [&](const std::string& name, const std::string& gone, const std::string& empty, const std::string& changed) {
    const fs::path to = fs::path(dir) / name;
    fs::create_directories(to, ec);
    for (const auto& e : fs::recursive_directory_iterator(game, ec)) {
      const std::string rel = fs::relative(e.path(), game).generic_string();
      if (rel == gone) continue;
      if (e.is_directory()) fs::create_directories(to / rel, ec);
      else if (rel == empty) std::ofstream(to / rel) << "";
      else if (rel == changed) std::ofstream(to / rel) << "changed";
      else fs::create_symlink(e.path(), to / rel, ec);
    }
    return to.string();
  };
  auto listing = [&](const std::string& d) {
    std::string out;
    for (const auto& e : fs::recursive_directory_iterator(d, ec)) out += e.path().string() + "\n";
    return out;
  };
  // Its --status with `install` as its mw3.cfg's (and `wd` set up by `prepare`).
  auto status = [&](const std::string& install, const std::string& name, const std::function<void(const std::string&)>& prepare = {}) {
    const std::string wd = dir + "/wd " + name;
    fs::create_directories(wd, ec);
    std::ofstream(wd + "/mw3.cfg") << "install=" << install << "\n";
    if (prepare) prepare(wd);
    int code = -1;
    const std::string out = pmbin::run(dir + "/" + name + ".json", {"--status", "--write-dir", wd},
                                       {{"HOME", dir + "/home"}, {"MW3_FIND_INSTALL", "1"}}, &code);
    EXPECT(code == 0 && pmbin::in(out, "\"game\": \"mech3-pm\""));
    return out;
  };
  const std::string nomsg = status(copy("nomsg", "Mech3Msg.dll", "", ""), "nomsg");
  EXPECT(pmbin::in(nomsg, "\"state\": \"incomplete\"") && pmbin::in(nomsg, "Pirate's Moon cannot start"));
  const std::string quiet = copy("quiet", "", "zbd/soundsH.zbd", ""), before = listing(quiet);
  const std::string q = status(quiet, "quiet");
  std::printf("  pm status: no dll stops it %d; empty sounds noted %d\n", pmbin::in(nomsg, "cannot start"), pmbin::in(q, "soundsH.zbd is empty"));
  EXPECT(pmbin::in(q, "\"state\": \"ready\"") && pmbin::in(q, "\"data\": \"1.0\"") && pmbin::in(q, "soundsH.zbd is empty") &&
         pmbin::in(q, "\"notes_once\": "));
  const std::string noop = status(copy("noop", "zbd/c3/gamez.zbd", "zbd/soundsH.zbd", ""), "noop");
  EXPECT(pmbin::in(noop, "The missions of operation 3"));
  // The disc's soundsH.zbd in its own folder (ADD FROM MY DISC's): no note of it.
  const std::string disc = status(quiet, "disc", [&](const std::string& wd) {
    fs::create_directories(wd + "/zbd", ec);
    fs::create_symlink(game / "zbd" / "soundsH.zbd", wd + "/zbd/soundsH.zbd", ec);
  });
  EXPECT(pmbin::in(disc, "\"state\": \"ready\"") && !pmbin::in(disc, "soundsH.zbd is empty"));
  const std::string changed = status(copy("changed", "", "", "force_eff.ifr"), "changed");
  // A changed file: ready, its data's version unknown, which a status leaves out (the kit's "" is unknown).
  EXPECT(pmbin::in(changed, "\"state\": \"ready\"") && !pmbin::in(changed, "\"data\": "));
  EXPECT(listing(quiet) == before && fs::file_size(quiet + "/zbd/soundsH.zbd", ec) == 0);
  if (!check::failures) fs::remove_all(dir, ec);
}

// Pirate's Moon's GAME FILES are its own find screen's (mw3pm --setup; before b6 the launcher's,
// sdl_program_launcher_game_files_pirates_moon): MechWarrior 3 picked there is said, not taken; the picked disc image
// installed into its own folder (its music beside it, mw3.cfg's install=, its --status's copy); ADD FROM MY DISC
// brings back the music and the sounds, into its folder, the install untouched; a pick with no music asks, and PLAY
// WITHOUT MUSIC goes on with the install.
TEST(sdl_pm_find_screen_game_files) {
  namespace fs = std::filesystem;
  const fs::path game = fs::path(MW3_GAME_DIR).parent_path();
  const std::string cue = (game / "pm-disc" / "MechWarrior 3 - Pirate's Moon (Expansion Pack) (USA).cue").string();
  const std::string iso = (game / "pm-disc" / "pm.iso").string();
  std::error_code ec;
  if (!fs::is_regular_file(cue, ec) || !fs::is_regular_file(iso, ec) || !fs::is_regular_file(game / "pm" / "zbd" / "soundsH.zbd", ec))
    return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/pm find files", wd = dir + "/wd", install = wd + "/install";
  fs::remove_all(dir, ec);
  OWN_HOME(own, dir + "/home");
  fs::create_directories(wd, ec), fs::create_directories(dir + "/home", ec);
  auto setup = [&](const char* name, std::vector<std::pair<const char*, std::string>> env, int* code) {
    env.push_back({"HOME", dir + "/home"}), env.push_back({"MW3_FIND_INSTALL", "1"}), env.push_back({"MW3_NO_IMPORT", "1"});
    return pmbin::run(dir + "/" + name + ".log", {"--setup", "--write-dir", wd, "--window", "640x480", "--hidden", "--nosound"}, env,
                      code, 600);
  };
  int code = -1;
  // MechWarrior 3 picked: said, not taken.
  if (fs::is_directory(game / "mw3-1.2" / "zbd", ec)) {
    const std::string log = setup("mw3", {{"MW3_LAUNCHER_PICK", (game / "mw3-1.2").string()}, {"MW3_LAUNCHER_FRAMES", "120"}}, &code);
    EXPECT(code == rekit::kSetupCancelled && pmbin::in(log, "This is MechWarrior 3, not Pirate's Moon"));
    EXPECT(!pmbin::in(pmbin::read(wd + "/mw3.cfg"), "install=") && !fs::exists(install, ec));
  }
  // The image installed into its own folder, under its own header.
  std::string log = setup("install", {{"MW3_LAUNCHER_PICK", cue}, {"MW3_LAUNCHER_FRAMES", "7200"}}, &code);
  std::printf("  pm install: %s\n", pmbin::in(log, "Pirate's Moon 1.0 is installed") ? "installed" : "?");
  EXPECT(code == rekit::kSetupReady && pmbin::in(log, "MechWarrior 3: Pirate's Moon 1.0 is installed in " + install) &&
         pmbin::in(log, "mw3: --setup: " + install + "\n"));
  EXPECT(pmbin::in(log, "launcher: header MECHWARRIOR 3: PIRATE'S MOON\n") && !pmbin::in(log, "launcher: header MECHWARRIOR 3\n"));
  EXPECT(fs::exists(install + "/mw3-install.txt", ec) && fs::exists(wd + "/music/track02.wav", ec));
  EXPECT(pmbin::in(pmbin::read(wd + "/mw3.cfg"), "install=" + install + "\n"));
  const std::string st = pmbin::run(dir + "/status.json", {"--status", "--write-dir", wd}, {{"HOME", dir + "/home"}, {"MW3_FIND_INSTALL", "1"}}, &code);
  EXPECT(code == 0 && pmbin::in(st, "\"state\": \"ready\", \"where\": \"" + install + "\"") && pmbin::in(st, "\"user\": \"" + wd + "\""));
  // ADD FROM MY DISC: no music and an empty soundsH.zbd in the install; both from the image, the install untouched.
  fs::remove_all(wd + "/music", ec);
  fs::remove(install + "/zbd/soundsH.zbd", ec);
  std::ofstream(install + "/zbd/soundsH.zbd") << "";
  log = setup("add", {{"MW3_LAUNCHER_ADD", cue}, {"MW3_LAUNCHER_FRAMES", "2400"}}, &code);
  std::printf("  pm add: %s\n", pmbin::in(log, "sounds were added") ? "sounds added" : "?");
  EXPECT(pmbin::in(log, "Pirate's Moon's sounds were added from the disc"));
  EXPECT(fs::exists(wd + "/music/track02.wav", ec) && fs::file_size(install + "/zbd/soundsH.zbd", ec) == 0 &&
         fs::file_size(wd + "/zbd/soundsH.zbd", ec) == fs::file_size(game / "pm" / "zbd" / "soundsH.zbd", ec));
  // No music in a pick: a question, never an error; PLAY WITHOUT MUSIC goes on with the install (2026-11-24).
  fs::rename(wd + "/music", wd + "/music-away", ec);
  log = setup("nomusic", {{"MW3_LAUNCHER_ADD", iso}, {"MW3_LAUNCHER_NAV_DIALOG", "press"}, {"MW3_LAUNCHER_FRAMES", "600"}}, &code);
  std::printf("  pm no music: asked %d\n", pmbin::in(log, "no music added: There is no music in that"));
  EXPECT(pmbin::in(log, "screen confirm: PLAY WITHOUT MUSIC, PICK A FILE, PICK A FOLDER, BACK"));
  EXPECT(code == rekit::kSetupReady && pmbin::in(log, "mw3: --setup: " + install + "\n") && !fs::exists(wd + "/music", ec));
  if (!check::failures) fs::remove_all(dir, ec);
}
#endif  // MW3PM_BIN
#endif

#if !defined(_WIN32)  // posix_spawn's std::system
// A first start (no InGameVMode saved) plays 16:9, or the screen's own shape, at the desktop's size: mode 16
// with the desktop's width and height saved (FIX (B), resolution.md; pm-tests.md front-end item 1). Checks keep
// it off; MW3_FIRST_START=1 keeps it on in this one. The size saved is the frame the program opened.
TEST(sdl_first_start_takes_the_desktop) {
  const std::string install = MW3_GAME_DIR;
  if (!std::filesystem::exists(install + "/zbd/mechlib.zbd")) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_first_start";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir, ec);
  const std::string line = "MW3_FIRST_START=1 \"" + std::string(MW3_BIN) + "\" --install \"" + install + "\" --write-dir \"" + dir +
                           "\" --no-launcher --hidden --nosound --frames 60 > \"" + dir + "/out.log\" 2>&1";
  EXPECT(std::system(line.c_str()) == 0);
  auto text = [](const std::string& path) {
    std::ifstream in(path);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  };
  const std::string out = text(dir + "/out.log"), reg = text(dir + "/settings.reg");
  int fw = 0, fh = 0, cw = 0, ch = 0;
  const size_t at = out.find("mw3: screen: frame ");
  if (at != std::string::npos) std::sscanf(out.c_str() + at, "mw3: screen: frame %d x %d, canvas %d x %d", &fw, &fh, &cw, &ch);
  auto dword = [&](const char* key) {
    const size_t k = reg.find(std::string("\"") + key + "\"=dword:");
    return k == std::string::npos ? -1 : static_cast<int>(std::strtol(reg.c_str() + k + std::strlen(key) + 9, nullptr, 16));
  };
  std::printf("  frame %d x %d, canvas %d x %d; saved mode %d, %d x %d\n", fw, fh, cw, ch, dword("InGameVMode"),
              dword("ScreenWidth"), dword("ScreenHeight"));
  EXPECT(dword("InGameVMode") == 16 && dword("ScreenWidth") == fw && dword("ScreenHeight") == fh);
  EXPECT(fw > 0 && fh > 0 && fw * 3 != fh * 4);  // the desktop's shape, not the 4:3 of a check
}
#endif

// Ours (docs/editor.md, Dear ImGui for the editor's dialogs): while the game
// editor is up, its ImGui sees each event first. A mouse event goes on to
// zInput only when ImGui does not want the mouse, a key only when it wants
// neither the keyboard nor text. With the editor down, ImGui is never made and
// every event is the game's.
TEST(sdl_editor_imgui_routes_input) {
  SDL_Event m{};
  m.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
  SDL_Event k{};
  k.type = SDL_EVENT_KEY_DOWN;
  SDL_Event q{};
  q.type = SDL_EVENT_WINDOW_FOCUS_LOST;
  EXPECT(sdlfe::editor_event_to_game(m, false, true, true) && !sdlfe::editor_event_to_game(m, true, false, false));
  EXPECT(sdlfe::editor_event_to_game(k, true, false, false) && !sdlfe::editor_event_to_game(k, false, true, false) &&
         !sdlfe::editor_event_to_game(k, false, false, true));
  EXPECT(sdlfe::editor_event_to_game(q, true, true, true));

  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return;
  sdlfe::SdlWindow w;
  if (!test_window(w)) return;
  w.create("mw3 editor ui test", 640, 480);
  bool up = false;
  sdlfe::EditorUi ui(w.sdl(), w.device(), [&] { return up; });
  bool field = false;
  ui.draw = [&] {
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(200, 100));
    ImGui::Begin("test");
    static char text[32];
    if (field) {
      ImGui::SetKeyboardFocusHere();
      ImGui::InputText("name", text, sizeof text);
    }
    ImGui::End();
  };
  sdlfe::SdlInput in;
  in.set_cooperative_level(platform::Input::kKeyboard, 10);
  EXPECT(in.open(platform::Input::kKeyboard) && in.acquire(platform::Input::kKeyboard) == 0);
  sdlfe::SdlPump pump(&in, nullptr);
  pump.overlay_event = [&](const SDL_Event& e) { return ui.event(e); };
  const Uint32 id = SDL_GetWindowID(w.sdl());
  const auto move = [&](float x, float y) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION, e.motion.windowID = id, e.motion.x = x, e.motion.y = y;
    return ui.event(e);
  };
  const auto press = [&](SDL_Scancode sc) {
    SDL_Event e{};
    e.key.windowID = id, e.key.scancode = sc, e.key.key = SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, false);
    e.type = SDL_EVENT_KEY_DOWN, e.key.down = true;
    pump.handle(e);
    e.type = SDL_EVENT_KEY_UP, e.key.down = false;
    pump.handle(e);
    platform::KeyEvent got[8];
    uint32_t n = 8;
    in.keyboard_data(got, &n);
    return n;
  };
  const auto frames = [&](int n) {
    for (int i = 0; i < n; ++i) ui.step();
  };
  // Down: nothing of ImGui, the key is the game's.
  EXPECT(!move(50, 50) && press(SDL_SCANCODE_W) == 2 && !ui.started());
  up = true;
  move(50, 50);
  frames(2);
  SDL_Event b{};
  b.type = SDL_EVENT_MOUSE_BUTTON_DOWN, b.button.windowID = id, b.button.button = SDL_BUTTON_LEFT, b.button.down = true;
  b.button.x = 50, b.button.y = 50;
  const bool over = ui.event(b);  // over the window: ImGui's
  b.type = SDL_EVENT_MOUSE_BUTTON_UP, b.button.down = false;
  ui.event(b);
  frames(2);
  move(500, 400);
  frames(2);
  b.type = SDL_EVENT_MOUSE_BUTTON_DOWN, b.button.down = true, b.button.x = 500, b.button.y = 400;
  const bool away = ui.event(b);  // off every window: the game's (the reticle's pick)
  b.type = SDL_EVENT_MOUSE_BUTTON_UP, b.button.down = false;
  ui.event(b);
  frames(2);
  const uint32_t keys_no_field = press(SDL_SCANCODE_W);
  field = true;
  frames(3);
  const uint32_t keys_field = press(SDL_SCANCODE_W);  // typed into the field, not flying the stealth
  std::printf("editor ui: click over %d, away %d; keys to the game %u without a field, %u with one\n", over, away,
              keys_no_field, keys_field);
  EXPECT(ui.started() && over && !away && keys_no_field == 2 && keys_field == 0);
}

// Ours (docs/editor.md, S7b): the editor's forms (upgrades/editor/form.h) as
// ImGui draws them, clicked through SDL's mouse events on a hidden window. A
// check box writes its field at once and posts its `changed`; a button's
// press is posted too, and both run only at the editor's next frame
// (form_run_posted), not while the view draws. A modal form takes every
// click until it is answered.
TEST(sdl_editor_forms_click_through_imgui) {
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return;
  sdlfe::SdlWindow w;
  if (!test_window(w)) return;
  w.create("mw3 editor forms test", 640, 480);
  sdlfe::EditorUi ui(w.sdl(), w.device(), [] { return true; });
  const Uint32 id = SDL_GetWindowID(w.sdl());
  int applied = 0, changed = 0, asked = 0;
  uint8_t on = 0;
  int32_t pick = 0;
  std::string name = "a";
  mech3::EditorForm f;
  f.title = "View test";
  mech3::FormField flag{"on", mech3::FormField::kFlag};
  flag.flag = &on, flag.changed = [&] { ++changed; };
  mech3::FormField text{"name", mech3::FormField::kText};
  text.text = &name;
  mech3::FormField list{"list", mech3::FormField::kChoice};
  list.i = &pick, list.choices = {"one", "two", "three"};
  f.fields = {flag, text, list};
  f.buttons = {{"Apply", [&] { ++applied; }}};
  mech3::form_show(&f);
  const auto frames = [&](int n) {
    for (int i = 0; i < n; ++i) ui.step();
  };
  const auto click = [&](const mech3::EditorForm& form, const char* label) {
    float r[4];
    if (!sdlfe::editor_item_rect(&form, label, r)) return false;
    const float x = (r[0] + r[2]) / 2, y = (r[1] + r[3]) / 2;
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION, e.motion.windowID = id, e.motion.x = x, e.motion.y = y;
    ui.event(e);
    frames(1);
    SDL_Event b{};
    b.type = SDL_EVENT_MOUSE_BUTTON_DOWN, b.button.windowID = id, b.button.button = SDL_BUTTON_LEFT, b.button.down = true;
    b.button.x = x, b.button.y = y;
    ui.event(b);
    frames(1);
    b.type = SDL_EVENT_MOUSE_BUTTON_UP, b.button.down = false;
    ui.event(b);
    frames(1);
    return true;
  };
  frames(2);
  EXPECT(click(f, "Apply"));
  const int before_run = applied;
  mech3::form_run_posted();
  EXPECT(before_run == 0 && applied == 1);
  EXPECT(click(f, "on"));
  const bool written = on == 1 && changed == 0;
  mech3::form_run_posted();
  EXPECT(written && changed == 1);
  // A modal question: a click on the form under it does nothing; its OK answers.
  mech3::EditorForm m;
  m.title = "Question";
  m.modal = true;
  m.fields = {{"Sure?", mech3::FormField::kLabel}};
  m.buttons = {{"OK", [&] { ++asked, mech3::form_hide(&m); }}};
  mech3::form_show(&m);
  frames(3);
  click(f, "Apply");
  mech3::form_run_posted();
  const int applied_under_modal = applied;
  EXPECT(click(m, "OK"));
  mech3::form_run_posted();
  std::printf("editor forms: applied %d (under the modal %d), changed %d, asked %d, shown %zu\n", applied,
              applied_under_modal, changed, asked, mech3::editor_forms().size());
  EXPECT(applied_under_modal == 1 && asked == 1 && !mech3::form_shown(&m));
  mech3::form_hide(&f);
}

#if !defined(_WIN32) && !defined(MW3_PM_SUITE)  // posix_spawn, waitpid; MechWarrior 3's c1 pages (not Pirate's Moon's suite)
// The valve map (ours, upgrades/valve_map; docs/valves/README.md): the real program on c1 mission 1 and
// mission 3, hidden, writes each page at the mission's first frame and ends. Its counts, a link of each
// kind (a target's health_below, an objective, an animation's callback, a delayed update, the player's
// region trigger, a net's valve_assign, an AI record's health trigger, a valve's condition), no game text
// (objectives by their message ids), and c1m1's page as committed in docs/valves (made by this tool).
TEST(sdl_program_valve_map_c1m1_and_c1m3) {
  namespace fs = std::filesystem;
  const std::string install = MW3_GAME_DIR;
  std::error_code ec;
  if (!fs::exists(install + "/zbd/mechlib.zbd", ec)) return;
  const std::string dir = std::string(MW3_TEST_TMP) + "/valve map";
  fs::remove_all(dir, ec);
  fs::create_directories(dir + "/wd", ec);
  auto make = [&](const char* mission) {
    int status = 0;
    const pid_t pid = spawn_mw3({"--install", install, "-nofmv", "--write-dir", dir + "/wd", "--no-launcher", "--hidden", "--nosound",
                                 "--frame-ms", "33", "--mission", mission, "--valve-map", dir + "/out"},
                                dir + "/" + mission + ".log");
    EXPECT(waited(pid, &status, 240) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(dir + "/out/" + mission + ".md", std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  auto has = [](const std::string& t, const char* w) { return t.find(w) != std::string::npos; };
  // The section of one valve: from its heading to the next.
  auto section = [](const std::string& t, const char* id) {
    const size_t a = t.find(std::string("<a id=\"") + id + "\">");
    if (a == std::string::npos) return std::string();
    const size_t b = t.find("\n### ", a);
    return t.substr(a, b == std::string::npos ? std::string::npos : b - a);
  };
  const std::string m1 = make("c1m1");
  std::printf("  c1m1: %zu bytes\n", m1.size());
  EXPECT(has(m1, "62 valves; 21 valves.zrd records, 37 vlist entries, 2 target triggers, 26 net links, 3 objective links, 20 animation links."));
  const std::string down = section(m1, "v-comcntr-down");
  EXPECT(has(down, "targets.zrd `satdish`: to 1 when its health falls below 0 (destroyed)"));
  EXPECT(has(down, "objectives.zrd `m1` primary > `valve_change` (`MSG_OBJ_0xA00`, nav `Able`): done when the valve is 1"));
  EXPECT(has(section(m1, "v-bramp"), "anim.zbd `call_ramp` at node `bramp`: to 1 by its callback event"));
  EXPECT(has(section(m1, "v-bramp"), "to 1: wakes (powers up) `owens_01`"));
  EXPECT(has(section(m1, "v-c1m1dialogue1"), "10 s after [dialogue_trigger](#v-dialogue-trigger) changes"));
  EXPECT(has(section(m1, "v-outside-c1m1"), "aiv.zrd `player` vlist #31: to 1 when outside `reg_outside_c1m1`"));
  EXPECT(has(section(m1, "v-destroy-truck-01"), "`net_01 node_17`: to 1 when a pilot takes its links (valve_assign)"));
  EXPECT(has(section(m1, "v-reach-mfb"), "objectives.zrd `m1` final > `valve_change` (`MSG_OBJ_0xA03`, nav `Baker`)"));
  // No objective's or briefing's words: the ids only.
  EXPECT(!has(m1, "desc") && !has(m1, "MSG_AIV"));
  const std::string m3 = make("c1m3");
  const std::string strider = section(m3, "v-strider-defeated");
  EXPECT(has(strider, "aiv.zrd `strider_01` vlist #1: to 1 when health <= 0 (items 5, 6)"));
  EXPECT(has(strider, "valves.zrd: [cross_river](#v-cross-river)'s condition (any member nonzero)"));
  // The page committed in the repository is this tool's (regenerate it, never edit it by hand).
  const fs::path repo = fs::path(__FILE__).parent_path().parent_path();  // this checkout (MW3_GAME_DIR may be another's)
  std::ifstream c(repo / "docs/valves/c1m1.md", std::ios::binary);
  const std::string committed((std::istreambuf_iterator<char>(c)), std::istreambuf_iterator<char>());
  std::printf("  docs/valves/c1m1.md as made: %d\n", committed == m1);
  EXPECT(committed == m1);
  fs::remove_all(dir, ec);
}
#endif

#if !defined(_WIN32)  // posix_spawn (ours, not on Windows)
// Issue #19 (ours, under SMALL FIXES): the briefing's, pause's and salvage's
// buttons sound; with --original they are silent as the exe's (menus.md section 14).
TEST(sdl_program_issue19_menu_sounds) {
  if (!have_fonts()) return;
  const auto run = [](const char* name, std::vector<std::string> more) {
    const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_issue19_" + name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    std::vector<std::string> args = {MW3_BIN, "--install", MW3_GAME_DIR, "--no-launcher", "--hidden", "--no-mods", "--no-wide-menus",
                                     "-nofmv", "--verbose", "--seed", "3", "--frame-ms", "33", "--write-dir", dir};
    args.insert(args.end(), more.begin(), more.end());
    std::vector<char*> argv;
    for (std::string& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    std::vector<std::string> env_s = {"SDL_AUDIODRIVER=dummy", "SDL_MAC_BACKGROUND_APP=1", "MW3_SOUND_LOG=1"};
    for (char** e = environ; *e; ++e)
      if (std::strncmp(*e, "SDL_AUDIODRIVER=", 16) != 0 && std::strncmp(*e, "MW3_SOUND_LOG=", 14) != 0) env_s.push_back(*e);
    std::vector<char*> envp;
    for (std::string& e : env_s) envp.push_back(e.data());
    envp.push_back(nullptr);
    const std::string out = dir + "/run.log";
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, out.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid = 0;
    const int err = posix_spawn(&pid, MW3_BIN, &fa, nullptr, argv.data(), envp.data());
    posix_spawn_file_actions_destroy(&fa);
    EXPECT(err == 0);
    if (err) return std::string();
    int status = 0;
    bool quit = false;
    const auto start = std::chrono::steady_clock::now();
    while (!quit && std::chrono::steady_clock::now() - start < std::chrono::seconds(120)) {
      quit = waitpid(pid, &status, WNOHANG) == pid;
      if (!quit) std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    if (!quit) kill(pid, SIGKILL), waitpid(pid, &status, 0);
    EXPECT(quit && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream f(out);
    return std::string(std::istreambuf_iterator<char>(f), {});
  };
  // The sounds a menu asked for between two lines of the log.
  const auto between = [](const std::string& log, const char* from, const char* to) {
    const size_t a = log.find(from);
    EXPECT(a != std::string::npos);
    if (a == std::string::npos) return std::vector<std::string>();
    const size_t b = to ? log.find(to, a) : std::string::npos;
    std::vector<std::string> l;
    std::istringstream s(log.substr(a, b == std::string::npos ? b : b - a));
    for (std::string line; std::getline(s, line);)
      if (line.rfind("mw3: menu sound ", 0) == 0) l.push_back(line.substr(16));
    return l;
  };
  const auto has = [](const std::vector<std::string>& l, const char* s) { return std::find(l.begin(), l.end(), s) != l.end(); };
  const std::vector<std::string> mission = {"--briefing", "c1m1", "--hover-at", "150,435@2450", "--click-at", "556,435@2600",
                                            "--tap", "0x01@3000:3003", "--hover-at", "300,300@3100", "--hover-at", "58,63@3130",
                                            "--click-at", "58,63@3200", "--frames", "3300"};
  const std::vector<std::string> salvage = {"--briefing", "c1m2", "--click-at", "430,435@2600", "--hover-at", "60,130@2700",
                                            "--click-at", "60,152@2760", "--click-at", "565,435@2900", "--frames", "3000"};
  const std::string on = run("on", mission);
  const auto brief = between(on, "state Load State", "state Core State"), pause = between(on, "state Pause State", nullptr);
  std::printf("  briefing %zu sounds, pause %zu\n", brief.size(), pause.size());
  EXPECT(has(brief, "menu_rollover plays") && has(brief, "menu_select plays"));
  EXPECT(has(pause, "menu_rollover plays") && has(pause, "menu_select plays"));
  const std::string sal = run("salvage", salvage);
  const auto picked = between(sal, "state Salvage State", nullptr);
  for (const std::string& s : picked) std::printf("  salvage: %s\n", s.c_str());
  EXPECT(has(picked, "box_rollover plays"));
  EXPECT(has(picked, "icon_select plays"));
  std::vector<std::string> off = mission;
  off.push_back("--original");
  const std::string log_off = run("off", off);
  EXPECT(between(log_off, "state Load State", "state Core State").empty());
#if defined(MW3_PM_SUITE)
  EXPECT(has(between(log_off, "state Pause State", nullptr), "menu_rollover plays"));  // PM's exe loads MENU for its pause (0x0049600b)
#else
  EXPECT(between(log_off, "state Pause State", nullptr).empty());
#endif
  off = salvage, off.push_back("--original");
  EXPECT(between(run("salvage_off", off), "state Salvage State", nullptr).empty());
}
#endif

#if !defined(_WIN32)  // the in-game menu's runs: posix_spawn, setenv, waitpid (ours, not on Windows)
// The setup menu inside the game (kit step 5; rekit/sdl/game_menu.h, docs/in-game-menu.md): opened over MechWarrior
// 3's own frames by the checks' MW3_MENU_AT (mw3_main.cpp, MenuPause), keys pressed in it, a shot of it, then closed.
namespace ingame {
std::string read(const std::string& path) {
  std::ifstream in(path);
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
bool in(const std::string& text, const std::string& what) { return text.find(what) != std::string::npos; }
const std::string kUnset = "\x01unset";  // run's env: the variable taken away for the run
// mw3 with `args`, the env's pairs set (or kUnset: unset) for the run and put back after; its log, and its exit in
// *code (-1: did not end).
std::string run(const std::string& log, const std::vector<std::string>& args,
                const std::vector<std::pair<const char*, std::string>>& env, int* code, int seconds = 240,
                const char* bin = MW3_BIN) {
  std::vector<std::pair<const char*, std::optional<std::string>>> was;
  for (const auto& [k, v] : env) {
    const char* old = std::getenv(k);
    was.push_back({k, old ? std::optional<std::string>(old) : std::nullopt});
    if (v == kUnset) unsetenv(k);
    else setenv(k, v.c_str(), 1);
  }
  const pid_t pid = spawn_bin(bin, args, log);
  for (const auto& [k, v] : was) v ? (void)setenv(k, v->c_str(), 1) : (void)unsetenv(k);
  int status = 0;
  *code = waited(pid, &status, seconds) && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  return read(log);
}
// A 32-bit BMP's pixel at (x, y) from the top as 0xRRGGBB; -1 when it cannot be read.
long bmp_pixel_in(const std::string& d, int x, int y);
long bmp_pixel(const std::string& path, int x, int y) { return bmp_pixel_in(read(path), x, y); }
// A pixel of a BMP already read (bmp_pixel reads the file for each).
long bmp_pixel_in(const std::string& d, int x, int y) {
  if (d.size() < 54 || d[0] != 'B' || d[1] != 'M' || static_cast<uint8_t>(d[28]) != 32) return -1;
  auto u32 = [&](size_t at) {
    return static_cast<uint32_t>(static_cast<uint8_t>(d[at]) | static_cast<uint8_t>(d[at + 1]) << 8 |
                                 static_cast<uint8_t>(d[at + 2]) << 16 | static_cast<uint8_t>(d[at + 3]) << 24);
  };
  const int32_t w = static_cast<int32_t>(u32(18)), h = static_cast<int32_t>(u32(22));
  if (x < 0 || y < 0 || x >= w || y >= std::abs(h)) return -1;
  const size_t at = u32(10) + (static_cast<size_t>(h > 0 ? h - 1 - y : y) * w + x) * 4;
  if (at + 3 > d.size()) return -1;
  return static_cast<long>(static_cast<uint8_t>(d[at + 2])) << 16 | static_cast<uint8_t>(d[at + 1]) << 8 | static_cast<uint8_t>(d[at]);
}
// The menu drawn in a 1280x960 shot: its page panel's inside (the kit's panel color, #141920) where the game has
// none of its own.
bool menu_in_shot(const std::string& path) {
  const long p = bmp_pixel(path, 760, 650);
  const int r = static_cast<int>(p >> 16 & 0xff), g = static_cast<int>(p >> 8 & 0xff), b = static_cast<int>(p & 0xff);
  std::printf("  %s at the panel: %06lx\n", path.substr(path.rfind('/') + 1).c_str(), p);
  return p >= 0 && std::abs(r - 20) <= 6 && std::abs(g - 25) <= 6 && std::abs(b - 32) <= 6;
}
// The game's badge in the header (menu_theme, badge_mw3.png beside the program), in a 1280x960 shot (the kit's
// 1280x720 frame centred 120 lower): the medallion fills its 40-unit box at 204,206, and the title moves 54 to the
// right of it, so the amber SETUP line under the title starts past x 252. Without the badge the title starts at 204
// (measured 2026-11-28: amber left of 252 138 pixels without, 2 with; the box 764 pixels off the band without, 1220).
bool badge_in_shot(const std::string& path) {
  const std::string shot = read(path);
  int left = 0, right = 0, box = 0;
  for (int y = 200; y < 260; ++y)
    for (int x = 196; x < 420; ++x) {
      const long p = bmp_pixel_in(shot, x, y);
      if (p < 0) continue;
      const int r = static_cast<int>(p >> 16 & 0xff), g = static_cast<int>(p >> 8 & 0xff), b = static_cast<int>(p & 0xff);
      if (r > 200 && g > 130 && b < 90) ++(x < 252 ? left : right);  // the accent's amber
      if (x >= 204 && x < 244 && y >= 206 && y < 246 && (std::abs(r - 17) >= 10 || std::abs(g - 21) >= 10 || std::abs(b - 28) >= 10))
        ++box;  // off the header band
    }
  std::printf("  %s at the badge: amber left %d, right %d; box %d of 1600 off the band\n",
              path.substr(path.rfind('/') + 1).c_str(), left, right, box);
  return left <= 10 && right > 100 && box > 1000;
}
// MW3_MENU_SHOTS_TO=DIR: the test's shots copied there before its folder goes (to look at them).
void keep_shots(const std::string& dir) {
  const char* to = std::getenv("MW3_MENU_SHOTS_TO");
  if (!to || !*to) return;
  std::error_code ec;
  std::filesystem::create_directories(to, ec);
  for (const auto& f : std::filesystem::directory_iterator(dir, ec))
    if (f.path().extension() == ".bmp")
      std::filesystem::copy_file(f.path(), std::filesystem::path(to) / (std::filesystem::path(dir).filename().string() + "-" + f.path().filename().string()),
                                 std::filesystem::copy_options::overwrite_existing, ec);
}
// The number after `what` in the log ("" when it is not there: NaN).
double after(const std::string& log, const std::string& what) {
  const size_t at = log.find(what);
  return at == std::string::npos ? std::nan("") : std::atof(log.c_str() + at + what.size());
}
}  // namespace ingame

// In the main menu: RESET SETTINGS asked and confirmed, the header showing the game's badge. MechWarrior 3's options are back to the loader's defaults at
// once (settings.reg written by the game's own writer), the rebuild's keys in mw3.cfg gone and its install= kept, the
// old ones copied to Backups first; the game held while the menu was up, and drawn under it.
TEST(sdl_menu_in_game_main_menu_reset_settings) {
  if (!have_fonts()) return;
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_menu_in_game_main", wd = dir + "/wd";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(wd);
  std::ofstream(wd + "/settings.reg") << "Windows Registry Editor Version 5.00\n\n"
                                         "[HKEY_CURRENT_USER\\SOFTWARE\\MicroProse\\MechWarrior 3\\1.0]\n"
                                         "\"GameIntensity\"=dword:00000002\n\"SoundVolume\"=hex:00,00,80,3e\n";
  std::ofstream(wd + "/mw3.cfg") << "install=" << MW3_GAME_DIR << "\nwidemenus=0\nupgrade_water=0\nrumble=0\n";
  int code = 0;
  const std::string log = ingame::run(dir + "/run.log", {"--write-dir", wd, "--frames", "200", "-nofmv", "--hidden", "--nosound"},
                                      {{"RE_KIT_TEST", "1"}, {"MW3_MENU_AT", "60:ddddreue"}, {"MW3_MENU_SHOT", dir + "/menu.bmp"},
                                       {"MW3_MENU_SHOT_AFTER", "20"}, {"MW3_MENU_CLOSE", "1"}},
                                      &code);
  const std::string reg = ingame::read(wd + "/settings.reg"), cfg = ingame::read(wd + "/mw3.cfg");
  std::printf("  exit %d, reset %d, intensity 1 %d, volume 0.5 %d, cfg [%s]\n", code,
              ingame::in(log, "mw3: menu: settings reset to their defaults\n"), ingame::in(reg, "\"GameIntensity\"=dword:00000001"),
              ingame::in(reg, "\"SoundVolume\"=hex:00,00,00,3f"), cfg.c_str());
  EXPECT(code == 0);
  EXPECT(ingame::in(log, "mw3: menu: opened at game frame 60") && ingame::in(log, "mw3: menu: settings reset to their defaults\n"));
  EXPECT(ingame::in(log, "mw3: menu: the game resumed: 0 game frames"));
  EXPECT(ingame::in(reg, "\"GameIntensity\"=dword:00000001") && ingame::in(reg, "\"SoundVolume\"=hex:00,00,00,3f"));
  EXPECT(ingame::in(reg, "\"ActiveCtlCfg\""));  // the controls written too (the default map)
  EXPECT(ingame::in(cfg, std::string("install=") + MW3_GAME_DIR) && !ingame::in(cfg, "widemenus") &&
         !ingame::in(cfg, "upgrade_water") && !ingame::in(cfg, "rumble"));
  bool backed_up = false;
  for (const auto& d : fs::directory_iterator(wd + "/Backups", ec))
    backed_up = backed_up || ingame::in(ingame::read((d.path() / "settings.reg").string()), "dword:00000002");
  EXPECT(backed_up);
  EXPECT(ingame::menu_in_shot(dir + "/menu.bmp"));
  EXPECT(ingame::in(log, "mw3: menu: badge badge_mw3.png\n") && ingame::badge_in_shot(dir + "/menu.bmp"));
  ingame::keep_shots(dir);
  fs::remove_all(dir, ec);
}

// In a campaign mission (the Core State, reached as a player does: --campaign-chain): the menu holds the game by the
// window's own deactivation, so no frame runs and the mission's clock does not move while it is up, and the first
// frame after it steps a frame's time, not the time away. The campaign then plays on to its wins.
TEST(sdl_menu_in_game_mission_holds_the_clock) {
  if (!have_fonts()) return;
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_menu_in_game_mission", wd = dir + "/wd";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(wd);
  int code = 0;
  const std::string log =
      ingame::run(dir + "/run.log", {"--campaign-chain", "1", "--nosound", "--hidden", "--write-dir", wd, "--seed", "1999"},
                  {{"RE_KIT_TEST", "1"}, {"MW3_MENU_IN_MISSION", "1"}, {"MW3_MENU_AT", "90"},
                   {"MW3_MENU_SHOT", dir + "/menu.bmp"}, {"MW3_MENU_SHOT_AFTER", "120"}, {"MW3_MENU_CLOSE", "1"}},
                  &code, 600);
  const double mission = ingame::after(log, "of mission time while it was up (mission time ");
  const double step = ingame::after(log, "mw3: menu: the first frame after it: a step of ");
  const double away = ingame::after(log, "s; the timer's total ");
  std::printf("  exit %d, mission time %.3f s, the timer %.3f s on while up, first step %.3f s, chain done %d\n", code, mission,
              away, step, ingame::in(log, "mw3: chain done at"));
  EXPECT(code == 0);
  EXPECT(ingame::in(log, "mw3: menu: the game resumed: 0 game frames and 0.000 s of mission time while it was up"));
  EXPECT(mission > 0 && away > 0.5);  // in the mission, and the menu up for a while (120 of its frames at about 60 a second)
  EXPECT(step >= 0 && step < 0.2);    // the time away not caught up (the timer's clamp is 0.125 s)
  EXPECT(ingame::in(log, "mw3: chain done at"));
  EXPECT(ingame::menu_in_shot(dir + "/menu.bmp"));
  fs::remove_all(dir, ec);
}

// CHECK MY FILES on an install with no record of its files: MechWarrior 3's own check (game_setup.h own_check), the
// 28 data files against 1.0's and 1.2's sizes and CRCs. The install as found has none; a copy (its files linked, one
// damaged, one gone) has those two, in plain words.
TEST(sdl_menu_in_game_own_check) {
  namespace fs = std::filesystem;
  if (!fs::exists(std::string(MW3_GAME_DIR) + "/zbd/c3/anim.zbd")) return;
  const std::vector<std::string> clean = mech3::setup::own_check(MW3_GAME_DIR, "");
  for (const auto& p : clean) std::printf("  as found: %s\n", p.c_str());
  EXPECT(clean.empty());
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_menu_in_game_own_check";
  std::error_code ec;
  fs::remove_all(dir, ec);
  for (const auto& f : fs::recursive_directory_iterator(MW3_GAME_DIR, ec)) {
    const fs::path to = dir / fs::relative(f.path(), MW3_GAME_DIR);
    if (f.is_directory()) fs::create_directories(to, ec);
    else if (f.is_regular_file()) fs::create_symlink(f.path(), to, ec);
  }
  const fs::path anim = fs::path(dir) / "zbd/c3/anim.zbd";
  fs::remove(anim, ec);
  fs::copy_file(fs::path(MW3_GAME_DIR) / "zbd/c3/anim.zbd", anim, ec);
  {
    std::fstream f(anim, std::ios::in | std::ios::out | std::ios::binary);
    f.seekp(100);
    f.put('\x5a');
  }
  fs::remove(fs::path(dir) / "zbd/c3/readerm2.zbd", ec);  // in 1.0 and 1.2; not one start_check needs
  const std::vector<std::string> bad = mech3::setup::own_check(dir, "");
  for (const auto& p : bad) std::printf("  damaged: %s\n", p.c_str());
  EXPECT(bad.size() == 2);
  EXPECT(std::find(bad.begin(), bad.end(), "zbd\\c3\\anim.zbd is not as MechWarrior 3 1.0 or 1.2 has it (damaged, or changed by a mod).") != bad.end());
  EXPECT(std::find(bad.begin(), bad.end(), "zbd\\c3\\readerm2.zbd is missing.") != bad.end());
  // A file the game cannot start without: that alone, as its start says it.
  fs::remove(fs::path(dir) / "Mech3Msg.dll", ec);
  const std::vector<std::string> cannot = mech3::setup::own_check(dir, "");
  EXPECT(cannot.size() == 1 && cannot[0].find("Mech3Msg.dll") != std::string::npos);
  fs::remove_all(dir, ec);
}

// The menu's CHANGE restarts on the find screen and then plays (--choose-files), never into --setup's find-and-exit.
TEST(sdl_menu_in_game_change_restarts_to_choose) {
  using V = std::vector<std::string>;
  sdlfe::RestartTo to;
  to.choose_files = true;
  const V first = sdlfe::restart_args({"--write-dir", "w", "--windowed", "-nofmv"}, to);
  EXPECT((first == V{"--write-dir", "w", "--windowed", "-nofmv", "--choose-files", "--restarted"}));
  EXPECT((sdlfe::restart_args(first, sdlfe::RestartTo{}) == V{"--write-dir", "w", "--windowed", "-nofmv", "--restarted"}));
}

// UPDATES on the kit's engine (docs/in-game-menu.md, UPDATES): a stand-in world of file:/// addresses, a catalog and
// a MechWarrior 3 v9.9.0 release whose SHA256SUMS is signed with the kit's test key 1 (MW3_UPDATE_WORLD), only its
// DIR/install replaceable (an unpacked folder, MW3_INSTALL_KIND=folder).
namespace ingame {
std::string make_update_world(const std::string& root) {
  namespace fs = std::filesystem;
  std::error_code ec;
  fs::remove_all(root, ec);
  auto put = [](const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
  };
  auto url = [](const fs::path& p) { return "file://" + p.generic_string(); };
  const fs::path r(root);
  const std::string cat = "{\"catalog\": 1, \"counts\": \"\", \"homes\": [{\"key\": \"github\", \"releases\": \"" +
                          url(r / "github" / "{repo}.json") + "\", \"order\": 1}], \"games\": []}";
  put(r / "catalog.json", cat), put(r / "catalog.json.sig", test_keys::sign(cat, 1));
  // The release's file by its own name (as the packaging names it), so a wrong name in update_file is caught.
#if defined(_WIN32)
  const std::string named = "Mech3-v9.9.0-win64.zip";
#elif defined(__APPLE__)
  const std::string named = "Mech3-v9.9.0-mac.dmg";
#else
  const std::string named = "Mech3-v9.9.0-x86_64.AppImage";
#endif
  const std::string payload = "the new MechWarrior 3", sums = rekit::sha256_hex(reinterpret_cast<const uint8_t*>(payload.data()), payload.size()) + "  " + named + "\n";
  const fs::path d = r / "github" / "v9.9.0";
  put(d / named, payload), put(d / "SHA256SUMS", sums), put(d / "SHA256SUMS.sig", test_keys::sign(sums, 1));
  std::string assets;
  for (const std::string& f : {named, std::string("SHA256SUMS"), std::string("SHA256SUMS.sig")})
    assets += std::string(assets.empty() ? "" : ",") + "{\"name\": \"" + f + "\", \"size\": " + std::to_string(fs::file_size(d / f)) +
              ", \"browser_download_url\": \"" + url(d / f) + "\"}";
  put(r / "github" / "mech3-re.json", "[{\"tag_name\": \"v9.9.0\", \"body\": \"## Fixes\\n- The stand-in's one note.\", "
                                      "\"html_url\": \"https://example.org/v9.9.0\", \"assets\": [" + assets + "]}]");
  put(r / "install" / "mw3", "the installed program");
  return test_keys::public_key(1);
}
}  // namespace ingame

// Started alone (no RE_LAUNCHER, not a kit test run): the kit's start-up check finds v9.9.0 and says so in the corner
// (the update notice, kit d094522), the game running on; the menu's keys then open the prompt over the main menu, the
// game held; the prompt's UPDATE NOW reaches the page's close question (CLOSE AND UPDATE), which is left unanswered,
// so nothing is downloaded or replaced.
TEST(sdl_menu_in_game_update_prompt_when_started_alone) {
  if (!have_fonts()) return;
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_menu_in_game_update_alone", wd = dir + "/wd";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(wd);
  const std::string key = ingame::make_update_world(dir + "/world");
  int code = 0;
  const std::string log = ingame::run(
      dir + "/run.log", {"--write-dir", wd, "--frames", "200", "-nofmv", "--hidden", "--nosound"},
      {{"RE_KIT_TEST", ingame::kUnset}, {"RE_LAUNCHER", ingame::kUnset}, {"MW3_UPDATE_WORLD", dir + "/world"}, {"MW3_UPDATE_KEY", key},
       {"MW3_INSTALL_KIND", "folder"}, {"MW3_MENU_AT", "notice"}, {"MW3_MENU_KEYS", "e@30"},
       {"MW3_MENU_SHOT", dir + "/prompt.bmp@20;" + dir + "/close.bmp@45"}, {"MW3_MENU_CLOSE", "1"}},
      &code);
  const size_t notice = log.find("mw3: menu: the update notice: MechWarrior 3 9.9.0 ("),
               pressed = log.find("mw3: menu: its keys pressed at the update notice"),
               prompt = log.find("mw3: menu: the update prompt: MechWarrior 3 9.9.0");
  std::printf("  exit %d, notice %d, keys %d, prompt %d, update now %d, held %d\n", code, notice != std::string::npos,
              pressed != std::string::npos, prompt != std::string::npos, ingame::in(log, "mw3: menu: the update prompt: UPDATE NOW"),
              ingame::in(log, "mw3: menu: the game resumed: 0 game frames"));
  EXPECT(code == 0);
  EXPECT(notice != std::string::npos && pressed != std::string::npos && prompt != std::string::npos);
  EXPECT(notice < pressed && pressed < prompt);  // the prompt waits for the keys, never over the game by itself
  EXPECT(ingame::in(log, "mw3: menu: the update prompt: UPDATE NOW") && !ingame::in(log, "mw3: menu: UPDATE NOW:"));
  EXPECT(ingame::in(log, "mw3: menu: the game resumed: 0 game frames"));
  EXPECT(ingame::read(dir + "/world/install/mw3") == "the installed program" && !fs::exists(wd + "/Backups"));
  EXPECT(fs::file_size(dir + "/prompt.bmp", ec) > 1000000 && fs::file_size(dir + "/close.bmp", ec) > 1000000);
  ingame::keep_shots(dir);
  fs::remove_all(dir, ec);
}

// Counts (the kit's docs/counts.md; docs/in-game-menu.md, Counts): a fresh setup's install sent once by the start check,
// to a stand-in server (MW3_COUNTS_TO; a stand-in world never counts at the site), with every field; a second start
// sends nothing; mw3.cfg's send_counts=0 sends nothing and says so.
TEST(sdl_program_counts_install_once_and_the_switch) {
  if (!have_fonts()) return;
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_program_counts", wd = dir + "/wd", off = dir + "/wd-off";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(wd), fs::create_directories(off);
  const std::string key = ingame::make_update_world(dir + "/world");
  count_server::Server site(count_server::Server::kAnswer);
  std::ofstream(off + "/mw3.cfg") << "send_counts=0\n";
  auto start = [&](const std::string& w, const std::string& name) {
    int code = 0;
    const std::string log = ingame::run(
        // 600 frames: a quick hidden run's quit stops a count still in flight (the record is kept, the count lost)
        dir + "/" + name + ".log", {"--write-dir", w, "--frames", "600", "-nofmv", "--hidden", "--nosound"},
        {{"RE_KIT_TEST", ingame::kUnset}, {"RE_LAUNCHER", ingame::kUnset}, {"MW3_UPDATE_WORLD", dir + "/world"}, {"MW3_UPDATE_KEY", key},
         {"MW3_INSTALL_KIND", "folder"}, {"MW3_COUNTS_TO", site.url()}, {"REKIT_LOCAL_HTTP", "1"}},
        &code);
    EXPECT(code == 0);
    for (size_t at = 0; (at = log.find("rekit: ", at)) != std::string::npos; ++at)  // the kit's lines: the check and the count
      std::printf("    %s: %s\n", name.c_str(), log.substr(at, log.find('\n', at) - at).c_str());
    return log;
  };
  // The start-up check off (the update check would come first and a quick run's quit stop it, the count with it):
  // the start check goes straight to the count.
  for (const std::string& w : {wd, off}) {
    rekit::UpdatePrefs p;
    p.ask_at_start = false;
    rekit::write_update_prefs(w, p);
  }
  rekit::note_first_setup(wd);
  start(wd, "first");
  const std::string version = rekit::read_update_prefs(wd).last_version;
  auto asked = site.asked();
  std::printf("  version %s, %zu request(s)%s%s\n", version.c_str(), asked.size(), asked.empty() ? "" : ": ", asked.empty() ? "" : asked[0].c_str());
  EXPECT(!version.empty() && !fs::exists(wd + "/" + rekit::kFirstSetupName));
  EXPECT(asked.size() == 1 && !asked.empty() &&
         asked[0] == "GET /launcher/hit?kind=install&game=mw3&from=&to=" + version + "&launcher=game&via=game&src=none HTTP/1.1");
  start(wd, "second");
  EXPECT(site.asked().size() == 1);
  rekit::note_first_setup(off);
  const std::string said = start(off, "off");
  EXPECT(site.asked().size() == 1 && ingame::in(said, "rekit: count: the install not sent (the counts are off)"));
  EXPECT(rekit::read_update_prefs(off).last_version == version);
  fs::remove_all(dir, ec);
}

// Started by the launcher (RE_LAUNCHER): no prompt of the game's own (the launcher updates it). The UPDATES page's
// CHECK NOW finds v9.9.0 and shows it with its notes.
TEST(sdl_menu_in_game_update_page_under_the_launcher) {
  if (!have_fonts()) return;
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_menu_in_game_update_launcher", wd = dir + "/wd";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(wd);
  const std::string key = ingame::make_update_world(dir + "/world");
  int code = 0;
  const std::string log = ingame::run(
      dir + "/run.log", {"--write-dir", wd, "--frames", "200", "-nofmv", "--hidden", "--nosound"},
      {{"RE_KIT_TEST", ingame::kUnset}, {"RE_LAUNCHER", "2.2.0"}, {"MW3_UPDATE_WORLD", dir + "/world"}, {"MW3_UPDATE_KEY", key},
       {"MW3_INSTALL_KIND", "folder"}, {"MW3_MENU_AT", "90:drde"}, {"MW3_MENU_SHOT", dir + "/page.bmp@150"}, {"MW3_MENU_CLOSE", "1"}},
      &code);
  const size_t checked = log.find("mw3: menu: checked: ");
  const std::string said = checked == std::string::npos ? "" : log.substr(checked, log.find('\n', checked) - checked);
  std::printf("  exit %d, [%s], prompt %d\n", code, said.c_str(), ingame::in(log, "update prompt"));
  EXPECT(code == 0);
  EXPECT(!ingame::in(log, "the update prompt") && !ingame::in(log, "the update notice"));
  EXPECT(ingame::in(log, "mw3: menu: CHECK NOW") && ingame::in(said, "9.9.0"));
  EXPECT(fs::file_size(dir + "/page.bmp", ec) > 1000000);
  ingame::keep_shots(dir);
  fs::remove_all(dir, ec);
}

// UPGRADES where the game has no way to it yet (its first frame, before the main menu's options page exists): the entry
// dimmed with its note, and Enter on it leaves the menu open with nothing pushed.
TEST(sdl_menu_in_game_upgrades_unavailable_at_the_start) {
  if (!have_fonts()) return;
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_menu_in_game_upgrades_unavailable", wd = dir + "/wd";  // (the start)
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(wd);
  int code = 0;
  const std::string log = ingame::run(
      dir + "/run.log", {"-nofmv", "--frames", "60", "--nosound", "--hidden", "--write-dir", wd},
      {{"RE_KIT_TEST", "1"}, {"MW3_MENU_AT", "1:dddddde"}, {"MW3_MENU_SHOT", dir + "/menu.bmp@10"}, {"MW3_MENU_CLOSE", "1"}},
      &code, 300);
  std::printf("  exit %d, not available %d, picked %d\n", code,
              ingame::in(log, "mw3: menu: the game's UPGRADES is not available: In the main menu or a mission"),
              ingame::in(log, "mw3: menu: UPGRADES:"));
  EXPECT(code == 0);
  EXPECT(ingame::in(log, "mw3: menu: the game's UPGRADES is not available: In the main menu or a mission"));
  EXPECT(!ingame::in(log, "mw3: menu: UPGRADES:") && !ingame::in(log, "mw3: menu: the game's UPGRADES\n"));
  EXPECT(ingame::menu_in_shot(dir + "/menu.bmp"));
  ingame::keep_shots(dir);
  fs::remove_all(dir, ec);
}

// The setup kit's settings file (rekit/settings.h; docs/in-game-menu.md, The kit's settings file): REPORT A PROBLEM's
// page comes from the file beside the program, not the compiled fallback. A release-like copy (the program in a folder of its own with the file beside it, as each package has it, its report_url changed) opens the file's address; the build's own copy (beside the build's program, from assets/) is read by a development run and names the game's issues.
TEST(sdl_menu_in_game_report_page_from_the_shipped_settings) {
  if (!have_fonts()) return;
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_menu_in_game_report_shipped", prog = dir + "/prog";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(prog);
  fs::create_directories(dir + "/wd1");
  fs::create_directories(dir + "/wd2");
  // The shipped file as assets/ has it, its report page changed (a fresh name: a copied program is a new path).
  std::string shipped = ingame::read(std::string(MW3_ASSETS_FOR_TESTS) + "/setup-kit-settings.json");
#if defined(MW3_PM_SUITE)
  const std::string ours = "https://github.com/telltaleatheist/mech3-pm-re/issues";  // Pirate's Moon's own
#else
  const std::string ours = "https://github.com/telltaleatheist/mech3-re/issues";
#endif
  const std::string theirs = "https://example.com/shipped-report";
  EXPECT(shipped.find("\"report_url\": \"" + ours + "\"") != std::string::npos);
  shipped.replace(shipped.find(ours), ours.size(), theirs);
  std::ofstream(prog + "/setup-kit-settings.json") << shipped;
  const std::string bin = prog + "/" + fs::path(MW3_BIN).filename().string();  // mw3, or Pirate's Moon's mw3pm
  fs::copy_file(MW3_BIN, bin, ec);
  EXPECT(!ec);
  const std::vector<std::pair<const char*, std::string>> env = {{"RE_KIT_TEST", "1"}, {"MW3_MENU_AT", "60:ddrdde"},
                                                                {"MW3_MENU_SHOT", dir + "/report.bmp@20"}, {"MW3_MENU_CLOSE", "1"}};
  int code = 0, built = 0;
  const std::string log = ingame::run(dir + "/run.log", {"-nofmv", "--frames", "200", "--nosound", "--hidden", "--write-dir", dir + "/wd1"},
                                      env, &code, 300, bin.c_str());
  const std::string dev = ingame::run(dir + "/dev.log", {"-nofmv", "--frames", "200", "--nosound", "--hidden", "--write-dir", dir + "/wd2"},
                                      env, &built, 300);
  const std::string build_file = (fs::path(MW3_BIN).parent_path() / "setup-kit-settings.json").string();
  std::printf("  release-like: exit %d, read %d, opened theirs %d | development: exit %d, read %d, opened ours %d\n", code,
              ingame::in(log, "mw3: settings: read " + prog + "/setup-kit-settings.json"),
              ingame::in(log, "mw3: menu: open the report page: " + theirs + "\n"), built,
              ingame::in(dev, "mw3: settings: read " + build_file), ingame::in(dev, "mw3: menu: open the report page: " + ours + "\n"));
  EXPECT(code == 0 && built == 0);
  EXPECT(ingame::in(log, "mw3: settings: read " + prog + "/setup-kit-settings.json"));
  EXPECT(ingame::in(log, "mw3: menu: open the report page: " + theirs + "\n"));
  EXPECT(ingame::in(log, "mw3: menu: (a check) not opened: " + theirs + "\n"));  // no browser in a check
  EXPECT(ingame::in(dev, "mw3: settings: read " + build_file));
  EXPECT(ingame::in(dev, "mw3: menu: open the report page: " + ours + "\n"));
  EXPECT(ingame::menu_in_shot(dir + "/report.bmp"));
  ingame::keep_shots(dir);
  fs::remove_all(dir, ec);
}

// A player's own setup-kit-settings.json in the write dir (the data folder) is read after the shipped one and wins:
// its report_url is the page REPORT A PROBLEM opens; the shipped file's other values stand.
TEST(sdl_menu_in_game_player_settings_override_the_shipped) {
  if (!have_fonts()) return;
  namespace fs = std::filesystem;
  const std::string dir = std::string(MW3_TEST_TMP) + "/sdl_menu_in_game_player_settings", wd = dir + "/wd";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(wd);
  const std::string mine = "https://example.com/player-report";
  std::ofstream(wd + "/setup-kit-settings.json") << "{\n  \"version\": 1,\n  \"report_url\": \"" << mine << "\"\n}\n";
  int code = 0;
  const std::string log = ingame::run(dir + "/run.log", {"-nofmv", "--frames", "200", "--nosound", "--hidden", "--write-dir", wd},
                                      {{"RE_KIT_TEST", "1"}, {"MW3_MENU_AT", "60:ddrdde"}, {"MW3_MENU_SHOT", dir + "/report.bmp@20"},
                                       {"MW3_MENU_CLOSE", "1"}},  // (the menu closes after its last shot)
                                      &code, 300);
  const std::string build_file = (fs::path(MW3_BIN).parent_path() / "setup-kit-settings.json").string();
  const size_t shipped_at = log.find("mw3: settings: read " + build_file), player_at = log.find("mw3: settings: read " + wd + "/setup-kit-settings.json");
  std::printf("  exit %d, shipped read %d, player's read after it %d, opened the player's %d\n", code, shipped_at != std::string::npos,
              player_at != std::string::npos && player_at > shipped_at, ingame::in(log, "mw3: menu: open the report page: " + mine + "\n"));
  EXPECT(code == 0);
  EXPECT(shipped_at != std::string::npos && player_at != std::string::npos && player_at > shipped_at);
  EXPECT(ingame::in(log, "mw3: menu: open the report page: " + mine + "\n"));
  EXPECT(!ingame::in(log, "mw3: menu: open the report page: https://github.com/"));
  fs::remove_all(dir, ec);
}
#endif  // !_WIN32 (the in-game menu)

// Portable (rekit/portable.h, 2026-11-30; the Mac reads the mark through the kit's test build): a copy with
// portable.txt beside its program keeps its files in <program folder>/user-data. Its first start copies in, never moves,
// the player's pilots, saved controls, key bindings and settings.reg from the usual folder (mw3.cfg stays out: it holds
// paths), says so once, and writes nothing in the usual folder. A pointer there (MY DATA FOLDER) is followed, read
// only. A copy whose folder can't be written uses the usual folder and says why in the corner once.
#include "frontend/sdl/data_folder_start.h"
#include "rekit/portable.h"
TEST(mw3_portable_start_copies_the_saves_in_once) {
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path top = fs::path(MW3_TEST_TMP) / "mw3_portable", L = top / "MechWarrior 3", home = top / "home";
  fs::remove_all(top, ec);
  std::vector<std::pair<std::string, std::string>> was;
  for (const char* n : {"REKIT_PORTABLE_ANY_SYSTEM", "MW3_USUAL_FOLDER", "HOME", "XDG_DATA_HOME", "APPDATA"})
    was.push_back({n, std::getenv(n) ? std::getenv(n) : "\x01"});
  setenv("REKIT_PORTABLE_ANY_SYSTEM", "1", 1), setenv("HOME", home.string().c_str(), 1);
  setenv("XDG_DATA_HOME", (home / "share").string().c_str(), 1);
  setenv("APPDATA", (home / "AppData").string().c_str(), 1);  // Windows' user_data_base (BT-58: HOME alone reached the real one)
  unsetenv("MW3_USUAL_FOLDER");
  auto env_back = [&] {
    for (const auto& [n, v] : was) v == "\x01" ? unsetenv(n.c_str()) : setenv(n.c_str(), v.c_str(), 1);
  };
  sdlfe::portable_at_start();  // this binary's own folder, unmarked: off; the test's copy is set below
  const fs::path usual = fs::path(rekit::user_data_base()) / "BattleTech" / "MechWarrior 3";
  // Nothing is written in a usual folder outside the test's own.
  EXPECT(usual.string().rfind(home.string(), 0) == 0);
  if (usual.string().rfind(home.string(), 0) != 0) {
    std::printf("the usual folder %s is not the test's: nothing written\n", usual.string().c_str());
    env_back();
    return;
  }
  auto put = [&](const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path(), ec);
    std::ofstream(p, std::ios::binary) << text;
  };
  put(usual / "pilots" / "Jose.mw3", "a pilot");
  put(usual / "configs" / "Mad Cat.mw3", "a saved loadout");
  put(usual / "keys" / "mine.zrd", "key bindings");
  put(usual / "settings.reg", "options");
  put(usual / "mw3.cfg", "install=" + (usual / "install").string() + "\n");
  put(L / "mw3", "the program");
  put(L / rekit::kPortableMark, "keeps this copy's files in its folder\n");
  auto listing = [&](const fs::path& d) {
    std::string s;
    for (fs::recursive_directory_iterator it(d, ec), end; !ec && it != end; it.increment(ec)) s += it->path().string() + "\n";
    return s;
  };
  const std::string usual_before = listing(usual);
  rekit::use_portable(rekit::portable_mode(L.string()));
  std::string dir;
  EXPECT(sdlfe::data_folder_at_start(&dir, false));
  const std::string note = sdlfe::portable_start_note();
  std::printf("write dir %s\nnote: %s\n", dir.c_str(), note.c_str());
  EXPECT(fs::path(dir) == L / rekit::kPortableData);
  // Nothing past here with a folder outside the test's (a broken portable branch gives SDL's real pref path, which
  // ignores HOME; a launcher test's break once wrote mw3.cfg into it, 2026-11-30).
  if (dir.rfind(top.string(), 0) != 0) {
    rekit::use_portable(rekit::Portable{});
    env_back();
    return;
  }
  for (const char* f : {"pilots/Jose.mw3", "configs/Mad Cat.mw3", "keys/mine.zrd", "settings.reg"}) EXPECT(fs::is_regular_file(L / rekit::kPortableData / f, ec));
  EXPECT(!fs::exists(L / rekit::kPortableData / "mw3.cfg", ec));
  EXPECT(note.find("copied here from " + usual.string()) != std::string::npos);
  EXPECT(listing(usual) == usual_before && fs::is_regular_file(usual / "pilots" / "Jose.mw3", ec));  // copied, never moved
  // Once: the next start says nothing and copies nothing.
  fs::remove(L / rekit::kPortableData / "settings.reg", ec);
  EXPECT(sdlfe::data_folder_at_start(&dir, false) && sdlfe::portable_start_note().empty() && !fs::exists(L / rekit::kPortableData / "settings.reg", ec));
  // A pointer in the usual folder: its folder's saves come in (read only).
  const fs::path L2 = top / "second" / "MechWarrior 3", moved = top / "D" / "MechWarrior 3 Data";
  put(L2 / rekit::kPortableMark, "portable\n");
  put(moved / mech3::data_folder::kMarker, "ours\n");
  put(moved / "pilots" / "Elsewhere.mw3", "a moved pilot");
  put(usual / mech3::data_folder::kPointer, moved.string() + "\n");
  const std::string usual_before2 = listing(usual), moved_before = listing(moved);
  rekit::use_portable(rekit::portable_mode(L2.string()));
  EXPECT(sdlfe::data_folder_at_start(&dir, false));
  std::printf("note with a pointer: %s\n", sdlfe::portable_start_note().c_str());
  EXPECT(fs::is_regular_file(L2 / rekit::kPortableData / "pilots" / "Elsewhere.mw3", ec) && !fs::exists(L2 / rekit::kPortableData / "pilots" / "Jose.mw3", ec));
  EXPECT(listing(usual) == usual_before2 && listing(moved) == moved_before);
  // Can't be written: the usual folder (MW3_USUAL_FOLDER stands in), the note in the corner once for this copy.
  const fs::path L3 = top / "locked" / "MechWarrior 3", stand_in = top / "usual";
  put(L3 / rekit::kPortableMark, "portable\n");
  fs::create_directories(stand_in, ec);
#if defined(_WIN32)  // a folder's read-only mark doesn't stop writes there: a file where user-data would go
  put(L3 / rekit::kPortableData, "not a folder");
#else
  fs::permissions(L3, fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write, fs::perm_options::remove, ec);
#endif
  setenv("MW3_USUAL_FOLDER", stand_in.string().c_str(), 1);
  rekit::use_portable(rekit::portable_mode(L3.string()));
  sdlfe::portable_start_note().clear();
  EXPECT(sdlfe::data_folder_at_start(&dir, false) && fs::path(dir) == stand_in);
  std::printf("note when locked: %s\n", sdlfe::portable_start_note().c_str());
  EXPECT(sdlfe::portable_start_note().find("can't be written") != std::string::npos);
  sdlfe::portable_start_note().clear();
  EXPECT(sdlfe::data_folder_at_start(&dir, false) && sdlfe::portable_start_note().empty());
  fs::permissions(L3, fs::perms::owner_write, fs::perm_options::add, ec);
  rekit::use_portable(rekit::Portable{});
  env_back();
  fs::remove_all(top, ec);
}
