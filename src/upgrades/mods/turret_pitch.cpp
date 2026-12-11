#include "upgrades/mods/turret_pitch.h"

#include <cstdint>
#include <cstring>

#include "gamez/zreader/zreader.h"
#include "mech3/turret.h"

#pragma STDC FP_CONTRACT OFF

namespace upgrades {

bool turret_pitch(zrdr::Node* limits_list, float yaw_lo, float yaw_hi, mech3::tur::TurnLimits& limits) {
  float pitch[2] = {-90.0f, 90.0f};
  if (!zrdr::get_vec2(limits_list, "PITCH", pitch)) return false;
  const uint64_t bits = 0x3f91df46a2529983ull;  // [0x005c8860], YAW's degrees
  double deg;
  std::memcpy(&deg, &bits, 8);
  limits.make(static_cast<float>(static_cast<double>(pitch[0]) * deg),
              static_cast<float>(static_cast<double>(pitch[1]) * deg), yaw_lo, yaw_hi);
  return true;
}

}  // namespace upgrades
