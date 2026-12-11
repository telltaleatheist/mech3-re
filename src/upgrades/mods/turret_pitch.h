#pragma once

namespace zrdr { struct Node; }
namespace mech3::tur { struct TurnLimits; }

// Ours (BT-67; docs/vehicles.md, The turrets): a turret's up and down limits from aiTurrets.zrd, `LIMITS` /
// `PITCH` low high in degrees beside YAW. The original never reads the key; the weapons patch's stand-in
// IFORCE2.dll reads it as this does, so one file behaves the same in both. Behind zfix::turret_pitch_on().
namespace upgrades {

// PITCH under the definition's LIMITS list, read as the setup reads YAW (zReader 0x005570d0, default -90 and 90,
// each degree by [0x005c8860]): the limits rebuilt with the setup's yaw. False, and nothing changed, without it.
bool turret_pitch(zrdr::Node* limits_list, float yaw_lo, float yaw_hi, mech3::tur::TurnLimits& limits);

}  // namespace upgrades
