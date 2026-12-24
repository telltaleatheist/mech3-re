#pragma once

#include <cstdint>
#include <string_view>

// The rebuild's switches for fixes that change play against the original
// (docs/fixes.md). Not original code. The probes turn them off, so the
// differential tests check the original path.
namespace zfix {

// The frame the original's per-frame steps were tuned at (2026-10-20):
// a step of x a frame becomes x * 30 a second.
constexpr float kReferenceFps = 30.0f;

// RAW MOUSE's default (issue #15): mw3.cfg's line, else this. Off on the Mac: a Magic Mouse's counts are
// several times the system pointer's pixels (2026-11-25, docs/input.md section 14).
#if defined(__APPLE__)
constexpr bool kRawMouseMac = true;
#else
constexpr bool kRawMouseMac = false;
#endif
constexpr bool kRawMouseDefault = !kRawMouseMac;
// mw3.cfg's RAW MOUSE key. The Mac's is its own (2026-11-25): ACCEPT on the options had saved rawmouse=1 for
// Mac players who never chose it, so each starts once from the default; rawmouse= stays, read elsewhere only.
constexpr const char* raw_mouse_key(bool mac) { return mac ? "rawmouse_mac" : "rawmouse"; }
constexpr const char* kRawMouseKey = raw_mouse_key(kRawMouseMac);
// A mw3.cfg line's RAW MOUSE: 0 or 1, -1 when it is not the system's key's.
constexpr int raw_mouse_of_line(std::string_view line, bool mac = kRawMouseMac) {
  const std::string_view key = raw_mouse_key(mac);
  if (line.size() != key.size() + 2 || line.substr(0, key.size()) != key || line[key.size()] != '=') return -1;
  return line.back() == '0' ? 0 : line.back() == '1' ? 1 : -1;
}

struct Options {
  bool per_second = true;  // FIX (B): per-frame steps scaled by dt (fixes.md, Frame rate)
  // The fixes that are always on (docs/upgrades-sort.md, (a)): the game never
  // turns this off, not even --original; only the probes and tests do, to run
  // the exe's own path against the original.
  bool fixed = true;
  // The Upgrades page's switches (2026-11-10; upgrades-sort.md (b), (c)):
  // gameplay changes a player can turn off to play the game as it shipped.
  bool water = true;        // deep water slows a mech smoothly
  bool mfb_regroup = true;  // the field bases come back after a repair
  bool improved_ai = true;  // the lancemates' pathing
  bool artemis = true;      // Artemis FCS tracking
  bool small_fixes = true;  // the list in upgrades/upgrades_list.cpp
  // Not a fix: the 1.5 * 2^52 rounding trick gives what a 53-bit FPU gives, as
  // on Windows 11 in play (2026-10-20: mechs cast shadows); false gives
  // the 24-bit result Direct3D 6's FPU setting would (CLAUDE.md, FPU precision).
  bool fpu53 = true;
  bool any_resolution = true;  // FIX (B): any screen size and 16:9 (resolution.md)
  bool nested_lock = true;     // FIX (A): a 3D lock inside a lock leaves the outer one (render-frame.md)
  // Ours: the menus on the mission's canvas when it is wider than 640x480
  // (16:9), on by default (2026-10-31); a display choice, not a bug
  // fix: mw3.cfg's widemenus=0, --no-wide-menus (resolution.md section 12).
  bool wide_menus = true;
  // Ours (issue #15, 2026-11-21): the mouse's raw counts, linear as
  // DirectInput gave the original, not the system pointer's speed curve; a
  // display-side choice like wide_menus: mw3.cfg's rawmouse=0, --no-raw-mouse
  // (input.md section 14).
  bool raw_mouse = kRawMouseDefault;
  // Ours (issue #10, 2026-11-28; the Upgrades page's PRECISE MOUSE, input.md section 15): the mouse moves the aim
  // exactly as far as it is moved, its motion unrounded and the torso's and the free look's mouse input unsmoothed.
  // Off by default (the original's feel); mw3.cfg's precisemouse=1, --precise-mouse. Read with `fixed` only.
  bool precise_mouse = false;
  // Ours (BT-61, issue #24; input.md section 16): the eased twist and pitch (and the free look) move as one 2D vector,
  // not each axis alone, so a small diagonal keeps its direction. Off by default (the original's per-axis easing);
  // mw3.cfg's mousevector=1, --mouse-vector. Read with `fixed` only.
  bool mouse_vector = false;
  // Ours (BT-60, issue #24; docs/mechlab.md, Dragging a number): the mech lab's armor numbers move by dragging sideways
  // and by the mouse wheel. Off by default; mw3.cfg's labdrag=1, --lab-drag. Read with `fixed` only.
  bool lab_drag = false;
  // Ours (BT-26; input.md section 17): a pad's gyro turns the torso (and the free look) by the angle the pad turns,
  // times gyro_speed. Off by default; mw3.cfg's gyroaim=1 and gyrospeed=, --gyro-aim. Read with `fixed` only.
  // BT-167: 0 off, 1 on (GYRO PAUSE held drops it), 2 WHILE HELD (only while GYRO PAUSE is held); gyroaim=2.
  uint8_t gyro_aim = 0;
  float gyro_speed = 1.0f;
  // Ours (BT-67; docs/vehicles.md, The turrets): a turret's LIMITS / PITCH in aiTurrets.zrd sets its up and down
  // limits, as the weapons patch's stand-in IFORCE2.dll does for the original. Off by default (the original ignores
  // the key); mw3.cfg's turretpitch=1, --turret-pitch. Read with `fixed` only.
  bool turret_pitch = false;
  // Ours (W56, 2026-11-03), with `fixed`: a stick's throttle lever covers
  // reverse too (mech3::lever_throttle); mw3.cfg's throttle_reverse=0 keeps
  // the original's stop at the bottom.
  bool throttle_reverse = true;
  // Ours (W58, with improved_ai: docs/lancemate-pathing.md): AI pilots walk round
  // walls by a walkability grid when their straight way is blocked; the
  // player's side on, the enemies off until decided (the game harder).
  bool nav_allies = true;
  bool nav_enemies = false;
  // Ours (BT-47, docs/fixed-clock.md), with `fixed`: a mission's logic in steps of exactly 1/30 s, drawn once a frame;
  // the program turns it on unless mw3.cfg says fixedclock=0 or --no-fixed-clock is given (BT-50); off here for the
  // library's tests and the probes.
  bool fixed_clock = false;
};

inline Options& options() {
  static Options o;
  return o;
}

// The five switches together (--original, bugfixes= of old, the lobby's word).
inline void set_upgrades(bool on) {
  Options& o = options();
  o.water = o.mfb_regroup = o.improved_ai = o.artemis = o.small_fixes = on;
}
// Every fix, the always-on ones too: the probes' and tests' original path.
inline void set_all(bool on) {
  options().fixed = on;
  set_upgrades(on);
}
inline bool all() {
  const Options& o = options();
  return o.fixed && o.water && o.mfb_regroup && o.improved_ai && o.artemis && o.small_fixes;
}

// PRECISE MOUSE in play: on, and never on the probes' original path.
inline bool precise_mouse_on() { return options().fixed && options().precise_mouse; }

// MOUSE VECTOR in play: on, and never on the probes' original path.
inline bool mouse_vector_on() { return options().fixed && options().mouse_vector; }

// GYRO AIM in play: on, and never on the probes' original path.
inline bool gyro_aim_on() { return options().fixed && options().gyro_aim != 0; }

// LAB DRAG in play: on, and never on the probes' original path.
inline bool lab_drag_on() { return options().fixed && options().lab_drag; }

// TURRET PITCH in play: on, and never on the probes' original path.
inline bool turret_pitch_on() { return options().fixed && options().turret_pitch; }

// A per-frame step's share of this frame: 1 in the exe, dt * 30 with the fix
// (exactly 1 at dt = 1/30).
inline float frame_steps(float dt) { return options().per_second ? dt * kReferenceFps : 1.0f; }

// The fixed clock in play: on, and never on the probes' original path.
inline bool fixed_clock_on() { return options().fixed && options().fixed_clock; }
// The per_second fixes on game logic that are not the exe's to the bit at a 1/30 s step: under the fixed clock its
// steps are the exe's 30 fps frames, so those take the exe's own form (docs/fixed-clock.md).
inline bool step_fixes() { return options().per_second && !fixed_clock_on(); }

}  // namespace zfix
