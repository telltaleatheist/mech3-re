/* MechWarrior 3 mech definition check: the rules of check_mech.py, in the browser, on a dfn_<mech>.zrd.json
 * (mech3ax's unzbd output). Everything runs here: nothing is sent anywhere or kept.
 * test_mech_check.py runs this file under Node beside check_mech.py and wants the same output from both; each rule's
 * report line carries a `rule:` tag the two share. */
(function (root) {
  'use strict';

  var W = (typeof module !== 'undefined' && module.exports) ? require('./weapon-check.js') : root.WeaponCheck;
  var gameFind = W.gameFind, describe = W.describe, isDecimal = W.isDecimal, plural = W.plural;

  // The field table, shared with check_mech.py (which reads it from between the markers). Its contexts follow the
  // modding reference's dfn registry (src/upgrades/reference/reference_dfn.cpp) and its read kinds the ported
  // readers' (mech_reader.cpp, player_view.cpp, mech_data.cpp); test_mech_check.py holds it to both.
  // Kinds: f a number (get_float), i a whole number (get_int: a decimal is ignored), b a switch, c a number in a
  // list (a decimal or whole number, anything else ignored), w a whole number read raw (a decimal is misread), and the
  // name kinds: part, eqp, wep, fp, node, anim, word.
  // A block's keys: v the values' kinds (min of them needed, the rest optional), is the only value the game takes,
  // block a nested block, records a block of NAME ( ... ) records, entries a list of entries, beside a key the game
  // reads only inside that block, unread a key the game never reads ("stock" ones are the game's own files': nothing
  // said), patch a key only the weapon patch reads, text_read a number written as text that this rebuild reads (FIX (bug)). _lead: the values a block
  // starts with, before its keys.
  var FIELDS = /*FIELDS*/{
    "parts": ["hip", "torso", "larm", "rarm", "lhand", "rhand", "lthigh", "rthigh", "lleg", "rleg", "lcalf", "rcalf",
              "lfoot", "rfoot", "head", "ltorso", "rtorso"],
    "equipment": ["ams", "armor", "armorff", "fcs", "bap", "case", "c3", "c3slave", "ecm", "sink", "dsink", "jjets",
                  "masc", "tag", "tc"],
    "weapons": ["AC2", "AC5", "AC10", "AC20", "ERLaser_Small", "ERLaser_Medium", "ERLaser_Large", "ERPPC", "Flamer",
                "GaussRifle", "Laser_Small", "Laser_Medium", "Laser_Large", "LB2XAC", "LB5XAC", "LB10XAC", "LB20XAC",
                "LRM5", "LRM10", "LRM15", "LRM20", "MGUN", "NARC", "PulseLaser_Small", "PulseLaser_Medium",
                "PulseLaser_Large", "SRM2", "SRM4", "SRM6", "StreakSRM2", "StreakSRM4", "StreakSRM6", "TAG",
                "UltraAC2", "UltraAC5", "UltraAC10", "UltraAC20"],
    "techs": [2, 2, 2, 2, 1, 1, 3, 3, 3, 3, 2, 2, 2, 1, 1, 3, 1, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 1, 1, 0, 1, 3,
              1, 1],
    "mechs": {"annihilator": "sphere", "avatar": "sphere", "blackhawk": "clan", "bushwacker": "sphere",
              "cauldron": "clan", "champion": "sphere", "daishi": "clan", "elemental": "clan", "firefly": "sphere",
              "madcat": "clan", "orion": "sphere", "owens": "sphere", "puma": "clan", "shadowcat": "clan",
              "strider": "sphere", "sunder": "sphere", "supernova": "clan", "thor": "clan", "vulture": "clan"},
    "names": {"views": ["tether", "attach", "zippercam", "godseye", "mcbtether", "area"],
              "canned": ["eject", "jumpjets", "narc"],
              "gaits": ["stand", "step", "walk", "trot", "run", "limp"]},
    "contexts": {
      "top": {
        "version": {"v": ["i"], "is": 2},
        "chicken": {"v": ["b"]},
        "max_turn_rate": {"v": ["f"]},
        "accel_rate": {"v": ["f"]},
        "decel_rate": {"v": ["f"]},
        "turn_accel_factor": {"v": ["f"]},
        "crouch_height": {"v": ["f"]},
        "engine_minmax": {"v": ["c", "c"]},
        "torso_limits": {"v": ["c", "c", "c"]},
        "torso_shake": {"block": "torso_shake"},
        "lod_range": {"v": ["c", "c"]},
        "lean_angle": {"v": ["f"]},
        "lean_factor": {"v": ["f"]},
        "lean_speed": {"v": ["f"]},
        "recoil_bend": {"v": ["f"]},
        "recoil_slide": {"v": ["f"], "text_read": true},
        "recoil_twist": {"v": ["f"]},
        "aim_slerp_freq": {"v": ["f"]},
        "aim_min_pitch": {"v": ["f"]},
        "aim_max_pitch": {"v": ["f"]},
        "aim_min_yaw": {"v": ["f"]},
        "aim_max_yaw": {"v": ["f"]},
        "aim_arm_pitch_factor": {"v": ["f"]},
        "aim_ignore_arms": {"v": ["b"]},
        "skins": {"records": "skin"},
        "firepoints": {"records": "firepoint"},
        "parts": {"unread": "looked up and ignored: every mech gets the same parts"},
        "configurations": {"records": "config"},
        "camera": {"records": "view"},
        "hud": {"unread": "stock: only whether it is there (the HUD model goes in the cockpit)"},
        "animations": {"block": "animations"},
        "omnimech": {"unread": "stock"},
        "clan": {"unread": "stock: the mech's tech is the game's own table"},
        "internal_mass": {"unread": "stock"},
        "max_mass": {"unread": "stock: the tonnage is the game's own table"},
        "weight_class": {"unread": "stock"},
        "maxPitch": {"unread": "stock"}
      },
      "torso_shake": {
        "pitch_amp": {"v": ["f"]},
        "yaw_amp": {"v": ["f"]},
        "roll_amp": {"v": ["f"]},
        "freq": {"v": ["f"]},
        "damp_freq": {"v": ["f"]}
      },
      "firepoint": {
        "part": {"v": ["part"]},
        "radius": {"v": ["f"]},
        "share": {"v": ["f"]}
      },
      "config": {
        "equipment": {"entries": "equipment"},
        "internal": {"v": ["word"]},
        "engine": {"block": "engine"},
        "armor": {"block": "armor"},
        "weapons": {"entries": "weapon"}
      },
      "engine": {
        "rating": {"v": ["i"]},
        "xl": {"v": ["b"]},
        "max_turn_rate": {"v": ["f"]},
        "max_speed": {"unread": "stock: the speed comes from the rating"}
      },
      "armor": {
        "ferro-fibrous": {"v": ["b"]},
        "mass": {"v": ["f"]},
        "head": {"v": ["i"]},
        "arms": {"v": ["i"]},
        "legs": {"v": ["i"]},
        "torso": {"v": ["c", "c"]},
        "torsolr": {"v": ["c", "c"]}
      },
      "weapon": {
        "_lead": ["wep", "fp"],
        "group": {"v": ["i"]},
        "tech": {"patch": "the weapon patch's stand-in, from 1.10.0"},
        "ammo": {"block": "ammo"},
        "extra": {"beside": "ammo"}
      },
      "ammo": {
        "_lead": ["w"],
        "part": {"v": ["part"]},
        "extra": {"v": ["i", "i", "i"], "min": 0}
      },
      "view": {
        "dist": {"v": ["f"]},
        "dist_vary_factor": {"v": ["f"]},
        "dist_vary": {"v": ["f"]},
        "dist_factor": {"v": ["f"]},
        "dist_catch_up": {"v": ["f"]},
        "desired_pos": {"v": ["c", "c", "c"]},
        "delta_rot": {"v": ["c", "c", "c"]},
        "look_limits": {"block": "look_limits"}
      },
      "look_limits": {
        "left": {"v": ["f"]},
        "right": {"v": ["f"]},
        "up": {"v": ["f"]},
        "down": {"v": ["f"]}
      },
      "animations": {
        "canned": {"records": "canned"},
        "motion": {"records": "gait"}
      },
      "canned": {
        "_lead": ["anim"],
        "ofs": {"v": ["c", "c", "c"]},
        "node": {"v": ["node"]}
      },
      "gait": {
        "anim": {"v": ["anim"]},
        "trans": {"v": ["c", "c"]}
      }
    },
    "_missions": "targets.zrd, aiv.zrd, detail.zrd and interp.zbd's scripts, held to the readers by test_mech_check.py",
    "targets": {
      "keys": [
        "health", "translate_to_anim_root", "destroy_anim", "target", "centroid", "name", "radar", "display",
        "reticule_select", "zoom_select", "height", "health_below"
      ],
      "switches": ["radar", "display", "reticule_select", "zoom_select"]
    },
    "aiv": {
      "tags": {
        "params": ["d", "w", "d", "d", "d", "d", "d", "d", "d"], "p2": ["w", "z", "z", "z", "d", "d", "d", "d"],
        "p6": ["w", "d", "w", "w"],
        "p8": ["d", "d", "d", "d", "w", "d", "d", "d", "d", "w", "w", "d", "d", "w", "w", "w", "w"],
        "p9": ["d", "d", "d", "z", "d"], "p10": ["d", "w"], "p11": ["n"], "p13": ["z"], "skin": ["w"], "mech3": ["z"]
      },
      "other": ["p12", "pilot", "sound_tag", "lancemate", "vlist"],
      "old": {"p3": 6, "p4": 23, "p5": 5, "p7": 8},
      "voices": ["Dominic_Paine", "Alan_Mattila", "Epona_Rhi"],
      "misspelt": ["Alan_Mattilla", "Alan_Matilla"],
      "order": ["z", "z", "d", "z", "z", "d", "z", "d", "z", "region", "z", "d", "z", "d", "z", "valve", "z"]
    },
    "detail": {
      "read": [
        "VMode", "InGameVMode", "TextureMemory_SW", "TextureMemory_HW", "Transparency", "Lighting", "Perspective",
        "GlobalLight_HW", "GlobalLight_SW", "AllVideoBuffer", "SoundLOD", "ObjectLOD_SW", "ObjectLOD_HW",
        "EffectsLevel_SW", "EffectsLevel_HW", "ShadowParts_SW", "ShadowParts_HW", "Shadow", "CameraMode",
        "Invincible", "InfiniteAmmo", "HeatMgmt", "TorsoAutoRtn", "ThrottleConst", "UseJoystick", "MW2JJets",
        "FastMenu"
      ],
      "values": {
        "TRUE": 1, "FALSE": 0, "HIGH": 0, "MEDIUM": 1, "LOW": 2, "CPU_CLASS_8086": 0, "CPU_CLASS_80286": 2,
        "CPU_CLASS_80386": 3, "CPU_CLASS_80486": 4, "CPU_CLASS_PENTIUM": 5, "CPU_CLASS_PENTIUM_PRO": 6,
        "CPU_CLASS_PENTIUM_NEWER": 7, "TEXMEM_MAX": 0, "TEXMEM_12MB": 1, "TEXMEM_10MB": 2, "TEXMEM_8MB": 3,
        "TEXMEM_6MB": 4, "TEXMEM_4MB": 5, "TEXMEM_2MB": 6, "ZVID_320x200x16": 2, "ZVID_320x240x16": 3,
        "ZVID_640x400x16": 4, "ZVID_640x480x16": 5, "ZVID_800x600x16": 6, "ZVID_1024x768x16": 7,
        "SOUND_API_DSOUND": 0, "SOUND_API_A3D": 1, "camAttach": 1, "camTether": 0, "camTetherZ": 2
      },
      "conditions": ["CPU_CLASS", "CPU_MHZ", "VIDEO_KB", "RAM_KB", "HW_ACCEL"],
      "ops": ["==", "<", ">", "<=", ">=", "!=", "~="]
    },
    "interp": {
      "pre": [
        ["endif", 5], ["ifdef", 5], ["ifndef", 6], ["mkdir", 5], ["Quit", -1], ["set", 3], ["source", 6], ["who", 3],
        ["var", 3]
      ],
      "letters": {
        "A": [["AddChild", 8], ["AddClutterTemplates", 19], ["AddEnhancerImage", 16], ["AnimSetZBDFile", 14],
          ["AnimSetDebugFrame", 17]],
        "C": [["CameraSetRotate", 12], ["CameraGetTranslate", -1], ["CameraSetActive", 15], ["CameraSetDynamicLOD", 19],
          ["CameraSetFOV", 12], ["CameraSetHorizonXZ", 18], ["CameraSetHorizon", 16], ["CameraSetLODMultiplier", 22],
          ["CameraSetNearFarClip", 20], ["CameraSetNearClip", -1], ["CameraSetFarClip", -1],
          ["CameraSetObjectHSETest", 22], ["CameraSetWindow", 15], ["CameraSetWorld", 14], ["CameraSetTranslate", 15],
          ["CountCameraNodes", 14], ["CountUsedNodes", 14], ["CycleTextureSetLooping", 22],
          ["CycleTextureSetMap", 18], ["CycleTextureSetOn", 17], ["CycleTextureSetSpeed", 20],
          ["ClearScreenBuffer", 17]],
        "D": [["DeleteChild", 11], ["DeleteFile", 10], ["DeleteTree", 10], ["DirectedLightFluctuate", -1],
          ["DirectedLightFluctuatePeriod", -1], ["DirectedLightFluctuateWavelength", -1],
          ["DirectedLightFluctuateBaseAndAmp", -1], ["DirectedLightFluctuateHeading", -1], ["DisplayOrigin", 13],
          ["DisplayResolution", 17], ["DisplaySetClearColor", 20]],
        "E": [["Echo", 4]],
        "F": [["FindNode", 8], ["FindSubNode", 11], ["FogLargeObjects", 15], ["FreeNode", 8]],
        "G": [["GameZReadZBDFile", 16], ["GameZWriteZBDFile", 17], ["GetBFETolerance", 15],
          ["GlobalWindRandomMaxSpeed", 24], ["GlobalWindRandomAccel", 21], ["GlobalWindRandomAngVel", 22],
          ["GlobalWindStaticVelocity", 24]],
        "L": [["LensFlareTexture", 16], ["LightNew", 8], ["LightSetActive", 14], ["LightSetAmbient", 15],
          ["LightSetColor", 13], ["LightSetDiffuse", 15], ["LightSetDirectedSource", 22], ["LightSetDirectional", 19],
          ["LightSetOrientation", 19], ["LightSetPointSource", 19], ["LightSetRanges", 14], ["LightSetSaturated", 17],
          ["LightSetStatic", 14], ["LightSetSubdivide", 17], ["LightSetTranslate", 17], ["LoadSoils", 9],
          ["LODAddChild", 11], ["LODSetRange", 11]],
        "M": [["MakeShadows", -1], ["MatlFaceColor", 13], ["MatlNew", 7], ["MatlTexture", 11], ["ModelNew", 8],
          ["ModelDoShadows", 14], ["ModelPolygonBegin", 17], ["ModelPolygonEnd", 15], ["ModelPolygonUV", 14],
          ["ModelPolygonVertex", 18]],
        "N": [["NewCamera", 9], ["NewDisplay", 10], ["NewLOD", 6], ["NewNode", 7], ["NewObject3D", 11], ["NewSEQ", 6],
          ["NewWindow", 9], ["NewWorld", 8], ["NodeDump", -1], ["NodeSetActive", 13], ["NodeSetDescription", 18],
          ["NodeSetCanModify", 16], ["NodeSetLighting", 15], ["NodeSetOverwrite", 16]],
        "O": [["Object3DAddChild", 16], ["Object3DGetTranslate", -1], ["Object3DRegisterTexturesToWorld", 31],
          ["Object3DRotate", 14], ["Object3DScale", 13], ["Object3DSetActionPriority", 25], ["Object3DSetActive", 17],
          ["Object3DSetColor", 16], ["Object3DSetFacade", 17], ["Object3DSetOpacityIsSet", 23],
          ["Object3DSetOpacity", 18], ["Object3DSetPoints", 17], ["Object3DSetPriority", 19],
          ["Object3DSetScrollAlways", 23], ["Object3DSetScroll", 17], ["Object3DSetShowBackFace", 23],
          ["Object3DSetTextureWorldBaseCoordinates", 38], ["Object3DSetTextureWorldTexturesPerMeter", 37],
          ["Object3DSetMorphVertex", 22], ["Object3DTranslate", 17]],
        "P": [["PerspectiveTexture", 18], ["PrintNodeCount", 14], ["PrintTree", -1], ["PrintUsedNodes", 14]],
        "R": [["RdrAddPath", 10], ["RdrSetPath", 10]],
        "S": [["SEQ", 3], ["SetAltitudeSurface", 18], ["SetBFETolerance", 15], ["SetCoplanarTolerance", 20],
          ["SetColinearTolerance", 20], ["SetGameZNodeArraySize", 21], ["SetMaterialArraySize", 20],
          ["SetModel3DArraySize", 19], ["SetIntersectBBOX", 16], ["SetIntersectSurface", 19], ["SetLandmark", 11],
          ["SetPaletteName", 14], ["SetPaletteShading", 17], ["SetPerspectiveAdaptiveCorrection", 32],
          ["SetPerspectiveTextureDeltaX", 27], ["SetInverseZTolerance", 20], ["SetPerspectiveInverseZTolerance", 20],
          ["SetPerspectiveTextureFarZ", 25], ["SetProximity", 12], ["SetSmallPolygonRejectArea", 25],
          ["SetTextureDirectory", 19], ["SetVertexShading", 16]],
        "SEQ": [["SEQAddChild", 11], ["SEQNew", 6], ["SEQSetActive", 12], ["SEQSetLoop", 10], ["SEQSetPause", 12],
          ["SEQSetRepeat", 12]],
        "T": [["TextureAdd", 10]],
        "V": [["Verbose", 7], ["VideoSetDither", -1], ["VideoSetWireFrame", -1]],
        "W": [["WindowAddClearPolygonVertex", 27], ["WindowBuffer", 15], ["WindowCloseClearPolygon", 23],
          ["WindowOrigin", 12], ["WindowResolution", 16], ["WindowSetClearPolygon", 21], ["WorldAddLight", 13],
          ["WorldExtents", 12], ["WorldOrigin", 11], ["WorldPartitionInclusionTolerance", 32],
          ["WorldPartitionMaxDECFeatureCount", 32], ["WorldPartition", 14], ["WorldSetFogAltitude", 19],
          ["WorldSetFogColor", 16], ["WorldGetFogColor", -1], ["WorldSetFogDensity", 18], ["WorldSetFogRange", -1],
          ["WorldSetFogRangeNear", -1], ["WorldSetFogRangeFar", -1], ["WorldGetFogRange", -1],
          ["WorldSetFogState", 16], ["WorldSetVirtualPartitionMapSize", 31], ["WorldSetVirtualPartition", 24],
          ["WriteTextureSetType", 19], ["WriteTextureSetMap", 18]],
        "e": [["echo", 4]]
      },
      "types": {
        "AddChild": "s", "AddClutterTemplates": "s", "AddEnhancerImage": "s", "AnimSetDebugFrame": "-",
        "AnimSetZBDFile": "s", "CameraGetTranslate": "-", "CameraSetActive": "b", "CameraSetDynamicLOD": "f",
        "CameraSetFOV": "ff", "CameraSetFarClip": "f", "CameraSetHorizon": "s", "CameraSetHorizonXZ": "s",
        "CameraSetLODMultiplier": "f", "CameraSetNearClip": "f", "CameraSetNearFarClip": "ff",
        "CameraSetObjectHSETest": "b", "CameraSetRotate": "fff", "CameraSetTranslate": "fff", "CameraSetWindow": "s",
        "CameraSetWorld": "s", "ClearScreenBuffer": "b", "CountCameraNodes": "-", "CountUsedNodes": "-",
        "CycleTextureSetLooping": "b", "CycleTextureSetMap": "s", "CycleTextureSetOn": "i",
        "CycleTextureSetSpeed": "f", "DeleteChild": "s", "DeleteFile": "s", "DeleteTree": "s",
        "DirectedLightFluctuate": "b", "DirectedLightFluctuateBaseAndAmp": "ff", "DirectedLightFluctuateHeading": "f",
        "DirectedLightFluctuatePeriod": "f", "DirectedLightFluctuateWavelength": "f", "DisplayOrigin": "ii",
        "DisplayResolution": "ii", "DisplaySetClearColor": "fff", "Echo": "-", "FindNode": "s", "FindSubNode": "s",
        "FogLargeObjects": "b", "FreeNode": "s", "GameZReadZBDFile": "s", "GameZWriteZBDFile": "s",
        "GetBFETolerance": "-", "GlobalWindRandomAccel": "f", "GlobalWindRandomAngVel": "f",
        "GlobalWindRandomMaxSpeed": "f", "GlobalWindStaticVelocity": "fff", "LODAddChild": "s", "LODSetRange": "ff",
        "LensFlareTexture": "is", "LightNew": "s", "LightSetActive": "b", "LightSetAmbient": "f",
        "LightSetColor": "fff", "LightSetDiffuse": "f", "LightSetDirectedSource": "-", "LightSetDirectional": "b",
        "LightSetOrientation": "fff", "LightSetPointSource": "-", "LightSetRanges": "ff", "LightSetSaturated": "b",
        "LightSetStatic": "b", "LightSetSubdivide": "b", "LightSetTranslate": "fff", "LoadSoils": "s",
        "MakeShadows": "-", "MatlFaceColor": "fff", "MatlNew": "-", "MatlTexture": "s", "ModelDoShadows": "b",
        "ModelNew": "ss", "ModelPolygonBegin": "-", "ModelPolygonEnd": "-", "ModelPolygonUV": "ff",
        "ModelPolygonVertex": "fff", "NewCamera": "s", "NewDisplay": "s", "NewLOD": "s", "NewNode": "s",
        "NewObject3D": "s", "NewSEQ": "s", "NewWindow": "s", "NewWorld": "s", "NodeDump": "-", "NodeSetActive": "b",
        "NodeSetCanModify": "b", "NodeSetDescription": "s", "NodeSetLighting": "b", "NodeSetOverwrite": "b",
        "Object3DAddChild": "s", "Object3DGetTranslate": "-", "Object3DRegisterTexturesToWorld": "b",
        "Object3DRotate": "fff", "Object3DScale": "fff", "Object3DSetActionPriority": "i", "Object3DSetActive": "b",
        "Object3DSetColor": "i", "Object3DSetFacade": "-", "Object3DSetMorphVertex": "f", "Object3DSetOpacity": "f",
        "Object3DSetOpacityIsSet": "i", "Object3DSetPoints": "-", "Object3DSetPriority": "i",
        "Object3DSetScroll": "bff", "Object3DSetScrollAlways": "bff", "Object3DSetShowBackFace": "b",
        "Object3DSetTextureWorldBaseCoordinates": "ff", "Object3DSetTextureWorldTexturesPerMeter": "ff",
        "Object3DTranslate": "fff", "PerspectiveTexture": "b", "PrintNodeCount": "s", "PrintTree": "-",
        "PrintUsedNodes": "-", "RdrAddPath": "s", "RdrSetPath": "s", "SEQAddChild": "sif", "SEQNew": "s",
        "SEQSetActive": "i", "SEQSetLoop": "i", "SEQSetPause": "i", "SEQSetRepeat": "i", "SetAltitudeSurface": "b",
        "SetBFETolerance": "f", "SetColinearTolerance": "f", "SetCoplanarTolerance": "f",
        "SetGameZNodeArraySize": "i", "SetIntersectBBOX": "b", "SetIntersectSurface": "b",
        "SetInverseZTolerance": "f", "SetLandmark": "b", "SetMaterialArraySize": "i", "SetModel3DArraySize": "i",
        "SetPaletteName": "s", "SetPaletteShading": "b", "SetPerspectiveAdaptiveCorrection": "iif",
        "SetPerspectiveInverseZTolerance": "f", "SetPerspectiveTextureDeltaX": "i", "SetPerspectiveTextureFarZ": "f",
        "SetProximity": "b", "SetSmallPolygonRejectArea": "f", "SetTextureDirectory": "s", "SetVertexShading": "b",
        "TextureAdd": "s", "Verbose": "b", "VideoSetDither": "b", "VideoSetWireFrame": "b",
        "WindowAddClearPolygonVertex": "fff", "WindowBuffer": "i", "WindowCloseClearPolygon": "-",
        "WindowOrigin": "ii", "WindowResolution": "ii", "WindowSetClearPolygon": "b", "WorldAddLight": "s",
        "WorldExtents": "ff", "WorldGetFogColor": "-", "WorldGetFogRange": "-", "WorldOrigin": "ff",
        "WorldPartition": "ff", "WorldPartitionInclusionTolerance": "ff", "WorldPartitionMaxDECFeatureCount": "i",
        "WorldSetFogAltitude": "ff", "WorldSetFogColor": "fff", "WorldSetFogDensity": "f", "WorldSetFogRange": "ff",
        "WorldSetFogRangeFar": "f", "WorldSetFogRangeNear": "f", "WorldSetFogState": "s", "WorldSetGravity": "f",
        "WorldSetVirtualPartition": "b", "WorldSetVirtualPartitionMapSize": "ii", "WriteTextureSetMap": "s",
        "WriteTextureSetType": "i", "echo": "-"
      }
    },
    "_stock_notes": "what the game's own files raise (code, file, where): marked so a modder knows they aren't theirs; the D3s are MW3 1.0's two (c3 mission 6) and Pirate's Moon's twenty, each with its own Mech3Msg.dll",
    "stock_notes": [
      "M3 dfn_elemental.zrd.json elemental: MSG_CONFIG_PRIMARY",
      "M14 dfn_strider.zrd.json strider",
      "M11 dfn_sunder.zrd.json sunder: MSG_CONFIG_ALTERNATE_B",
      "A7 sounds.zrd.json set mech: mech_heat_critical",
      "A7 sounds.zrd.json set mech: snd_gyro_overload",
      "A7 sounds.zrd.json set mech: snd_gyro_ok",
      "A7 sounds.zrd.json set common: wep_ams_fire",
      "A10 sounds.zrd.json dom_low_ammo",
      "A10 sounds.zrd.json alan_low_ammo",
      "A10 sounds.zrd.json epona_low_ammo",
      "A10 sounds.zrd.json dom_out_of_ammo",
      "A10 sounds.zrd.json alan_out_of_ammo",
      "A10 sounds.zrd.json epona_out_of_ammo",
      "A11 sounds.zrd.json wep_ppc_impact: wep_ppc_impact01",
      "A11 sounds.zrd.json wep_ppc_impact: wep_ppc_impact02",
      "A11 sounds.zrd.json wep_ppc_impact: wep_ppc_impact03",
      "A11 sounds.zrd.json wep_ppc_impact: wep_ppc_impact04",
      "A11 sounds.zrd.json wep_ppc_impact: wep_ppc_impact05",
      "A11 sounds.zrd.json train26: snd_t1212",
      "I1 interp.json Support\\c1.gw: Object3DSetScrllAlways",
      "I1 interp.json Support\\common.gw: SetModelDirectory",
      "I1 interp.json Support\\mechs.gw: SetModelDirectory",
      "I1 interp.json Support\\mechs.gw: LoadGameGen",
      "I1 interp.json Support\\vehicles.gw: SetModelDirectory",
      "I1 interp.json Support\\vehicles.gw: LoadGameGen",
      "I1 interp.json Support\\weapons.gw: LoadGameGen",
      "I1 interp.json Support\\world.gw: GameGenSetWorld",
      "I1 interp.json Support\\c1_mp.gw: LoadGameGen",
      "I1 interp.json Support\\c2_mp.gw: LoadGameGen",
      "I1 interp.json Support\\c3_mp.gw: LoadGameGen",
      "I1 interp.json Support\\c4_mp.gw: LoadGameGen",
      "I1 interp.json c1.gs: LoadGameGen",
      "I1 interp.json c2.gs: LoadGameGen",
      "I1 interp.json c3.gs: LoadGameGen",
      "I1 interp.json c4.gs: LoadGameGen",
      "I1 interp.json dev1.gs: LoadGameGen",
      "I1 interp.json dev2.gs: LoadGameGen",
      "I1 interp.json lab.gs: SetModelDirectory",
      "I1 interp.json t1.gs: LoadGameGen",
      "I1 interp.json c4b.gs: LoadGameGen",
      "V9 aiv.zrd.json Alan_Mattilla",
      "V9 aiv.zrd.json Alan_Matilla",
      "V8 aiv.zrd.json Enemy_12",
      "V8 aiv.zrd.json Enemy_06",
      "O7 targets.zrd.json quad1: auxname",
      "O7 targets.zrd.json quad2: auxname",
      "O7 targets.zrd.json quad3: auxname",
      "O7 targets.zrd.json quad4: auxname",
      "V11 aiv.zrd.json player: reg_inside_c4m7",
      "V11 aiv.zrd.json player: reg_outside_c4m7",
      "E1 detail.zrd.json SoundAPI",
      "E7 detail.zrd.json detail.zrd",
      "L8 dfn_champion.zrd.json firepoint05",
      "L8 dfn_champion.zrd.json firepoint06",
      "D3 dfn_annihilator.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dfn_annihilator.zrd.json MSG_CONFIG_EXOTIC_B",
      "D3 dfn_atlas.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dfn_atlas.zrd.json MSG_CONFIG_EXOTIC_B",
      "D3 dfn_atlas.zrd.json MSG_CONFIG_EXOTIC_C",
      "D3 dfn_atlas.zrd.json MSG_CONFIG_EXOTIC_D",
      "D3 dfn_avatar.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dfn_avatar.zrd.json MSG_CONFIG_EXOTIC_B",
      "D3 dfn_avatar.zrd.json MSG_CONFIG_EXOTIC_C",
      "D3 dfn_awesome.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dfn_awesome.zrd.json MSG_CONFIG_EXOTIC_B",
      "D3 dfn_awesome.zrd.json MSG_CONFIG_EXOTIC_C",
      "D3 dfn_awesome.zrd.json MSG_CONFIG_EXOTIC_D",
      "D3 dfn_bushwacker.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dfn_bushwacker.zrd.json MSG_CONFIG_EXOTIC_B",
      "D3 dfn_cauldron.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dfn_centurion.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dfn_centurion.zrd.json MSG_CONFIG_EXOTIC_B",
      "D3 dfn_centurion.zrd.json MSG_CONFIG_EXOTIC_C",
      "D3 dfn_centurion.zrd.json MSG_CONFIG_EXOTIC_D",
      "D3 dfn_champion.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dfn_clint.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dfn_clint.zrd.json MSG_CONFIG_EXOTIC_B",
      "D3 dfn_clint.zrd.json MSG_CONFIG_EXOTIC_C",
      "D3 dfn_clint.zrd.json MSG_CONFIG_EXOTIC_D",
      "D3 dfn_madcat.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dfn_madcat.zrd.json MSG_CONFIG_EXOTIC_B",
      "D3 dfn_madcat.zrd.json MSG_CONFIG_EXOTIC_C",
      "D3 dfn_masakari.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dfn_orion.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dfn_puma.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dfn_ryoken.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dfn_shadowcat.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dfn_shadowcat.zrd.json MSG_CONFIG_EXOTIC_B",
      "D3 dfn_strider.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dfn_strider.zrd.json MSG_CONFIG_EXOTIC_B",
      "D3 dfn_sunder.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dfn_sunder.zrd.json MSG_CONFIG_EXOTIC_B",
      "D3 dfn_sunder.zrd.json MSG_CONFIG_EXOTIC_C",
      "D3 dfn_supernova.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dfn_thor.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dfn_vulture.zrd.json MSG_CONFIG_EXOTIC_A",
      "D3 dlgWin.zrd.json MSG_WIN_CAMP_MISS",
      "D3 sainfo.zrd.json MSG_C1SA1_VERBOSE",
      "D3 sainfo.zrd.json MSG_C1SA2_VERBOSE",
      "D3 sainfo.zrd.json MSG_C1SA3_VERBOSE",
      "D3 sainfo.zrd.json MSG_C1SA4_VERBOSE",
      "D3 sainfo.zrd.json MSG_C2SA1_VERBOSE",
      "D3 sainfo.zrd.json MSG_C2SA2_VERBOSE",
      "D3 sainfo.zrd.json MSG_C3SA1_VERBOSE",
      "D3 sainfo.zrd.json MSG_C3SA2_VERBOSE",
      "D3 sainfo.zrd.json MSG_C3SA3_VERBOSE",
      "D3 sainfo.zrd.json MSG_C4SA1_VERBOSE",
      "D3 sainfo.zrd.json MSG_C4SA2_VERBOSE",
      "D3 targets.zrd.json MSG_TGT_CLAN_FORTRESS",
      "D3 targets.zrd.json MSG_TGT_CLAN_SPACEPORT",
      "D3 waynet_ia4.zrd.json MSG_WPT_START",
      "D3 weapons.zrd.json MSG_WPN_ERLASER_MCR",
      "D3 weapons.zrd.json MSG_WPN_M_GUN_H",
      "D3 weapons.zrd.json MSG_WPN_M_GUN_LT"
    ]
  }/*END*/;

  var TABLES = FIELDS.contexts;
  var CLAN = 1, SPHERE = 2;  // mech_names.h
  var MAX_WEAPONS = 16;  // read_weapons
  var TEXT_NUMBER = /^\s*[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?/;  // what strtof takes
  var RECORD_NAMES = { view: 'views', canned: 'canned', gait: 'gaits' };  // records the game looks up by name
  var NAME_WHAT = { part: 'a part name', node: 'a node name', anim: 'an animation name', word: 'a word',
    wep: 'a weapon name', fp: 'a firepoint name', eqp: 'an equipment name', valve: 'a valve name',
    mech: 'a mech name', msg: 'a message name' };

  function own(obj, key) { return Object.prototype.hasOwnProperty.call(obj, key); }

  function problem(out, code, file, line, where, text, severity) {
    out.push({ code: code, severity: severity || 'error', file: file, line: line, where: where, text: text });
  }

  function pairsOf(block, start) {  // each string followed by a list, as the game's find sees a field
    var v = block.value, i = start || 0, out = [];
    while (i < v.length - 1) {
      if (v[i].kind === 'str' && v[i + 1].kind === 'list') { out.push([v[i], v[i + 1]]); i += 2; } else i += 1;
    }
    return out;
  }

  function ftol(x) {  // the CRT's float to int: toward zero, and 0x80000000 for what doesn't fit
    return isFinite(x) && x > -2147483648 && x < 2147483648 ? Math.trunc(x) : -2147483648;
  }

  function intValue(node) {
    return node && node.kind === 'num' && !isDecimal(node) ? parseInt(node.value, 10) : null;
  }

  function isList(found) { return !!found && found[1] !== null && found[1] !== undefined && found[1].kind === 'list'; }

  function formProblem(kind, node) {
    if (kind === 'region' || kind === 'valve') return null;  // an order's names, or 0: Aiv.vlist checks them
    if (kind === 'd') {
      if (node.kind !== 'num') return describe(node) + ' is where a number goes, so the game reads nonsense here.';
      if (!isDecimal(node) && parseInt(node.value, 10) !== 0) {
        return node.value + ' is a whole number where the game reads a decimal, so it reads it as ' +
          (parseInt(node.value, 10) > 0 ? 'almost 0' : 'not a number at all') + '. Write ' + node.value + '.0.';
      }
    } else if (kind === 'w') {
      if (node.kind !== 'num') return describe(node) + ' is where a whole number goes, so the game reads nonsense here.';
      if (isDecimal(node) && parseFloat(node.value) !== 0)
        return node.value + ' is a decimal where the game reads a whole number, so it reads a huge wrong number.';
    } else if (kind === 'i') {
      if (isDecimal(node)) return node.value + ' is a decimal where the game takes a whole number, so it ignores it.';
      if (node.kind !== 'num') return describe(node) + ' is where a whole number goes, so the game ignores it.';
    } else if (kind === 'f' || kind === 'c') {
      if (node.kind !== 'num') return describe(node) + ' is where a number goes, so the game ignores it.';
    } else if (kind === 'z') {
      if (node.kind !== 'num') {
        return describe(node) + ' is where a switch goes (0 off, any other number on), so the original reads it ' +
          'as on and this rebuild as off. Write 0 or 1.';
      }
    } else if (kind === 'n') {
      if (node.kind !== 'num') return describe(node) + ' is where a number goes, so the game reads nonsense here.';
    } else if (kind === 'b') {
      if (node.kind === 'str' && ['true', 'on', 'false', 'off'].indexOf(node.value.toLowerCase()) >= 0) return null;
      if (isDecimal(node)) return node.value + ' is a decimal where a switch goes (0 or 1), so the game ignores it.';
      if (node.kind !== 'num')
        return describe(node) + ' is where a switch goes (0 or 1, true or false), so the game ignores it.';
    } else if (node.kind !== 'str') {
      return describe(node) + ' is where ' + NAME_WHAT[kind] + ' goes, so the game ignores it.';
    }
    return null;
  }

  function Mech(file, name, out, weapons) {
    this.file = file; this.name = name; this.out = out; this.weapons = weapons;
    var tech = own(FIELDS.mechs, name) ? FIELDS.mechs[name] : null;
    this.tech = tech === 'clan' ? CLAN : tech === 'sphere' ? SPHERE : null;
    this.firepoints = Object.create(null);
    this.fpLines = new Map();  // each firepoint name's first line, for the model check
    this.fpParts = new Map();  // each firepoint's part as the game reads it (get_string), and its line
  }

  Mech.prototype.say = function (code, line, where, text, severity) {
    problem(this.out, code, this.file, line, where, text, severity);
  };

  Mech.prototype.values = function (where, key, spec, values) {
    var items = values.value, kinds = spec.v, need = own(spec, 'min') ? spec.min : kinds.length;
    var lead = where + ': ' + key;
    if (items.length < need) {
      this.say('F2', values.line, where,  // rule:F2
        lead + ' needs ' + need + ' ' + plural(need, 'value', 'values') + ' and has ' + items.length + ', so the game ' +
        (kinds[0] === 'w' || spec.past ? 'reads past the end of the list: nonsense.' : 'ignores it.'));
      return null;
    }
    for (var i = 0; i < Math.min(kinds.length, items.length); i++) {
      var kind = kinds[i], node = items[i];
      var text = formProblem(kind, node);
      var number = node.kind === 'str' ? TEXT_NUMBER.exec(node.value) : null;
      if (text && spec.text_read && number) {
        this.say('M14', node.line, where,  // rule:M14
          lead + ': "' + node.value + '" is text where a number goes, so the original game ignores it; this ' +
          'rebuild reads the ' + number[0].trim() + ' at its start. Write it as a number.', 'note');
      } else if (text) {
        this.say('F1', node.line, where, lead + ': ' + text);  // rule:F1
      } else if (kind === 'part' && FIELDS.parts.indexOf(node.value) < 0) {
        this.say('M7', node.line, where,  // rule:M7
          lead + ': "' + node.value + '" isn\'t a part the game knows (' + FIELDS.parts.join(', ') + '), so ' +
          'it counts as on no part. Names must match exactly, capitals too.', 'warning');
      } else if (kind === 'word' && node.value.toLowerCase() !== 'endosteel') {
        this.say('M9', node.line, where,  // rule:M9
          lead + ': only "endosteel" (any capitals) means an endo steel structure, so the game ' +
          'reads "' + node.value + '" as a standard one.', 'warning');
      }
    }
    return items;
  };

  Mech.prototype.block = function (ctx, where, block, lead) {
    var self = this, table = TABLES[ctx];
    lead = lead || [];
    for (var i = 0; i < Math.min(lead.length, block.value.length); i++) {
      var text = formProblem(lead[i], block.value[i]);
      if (text) this.say('F1', block.value[i].line, where, where + ': ' + text);  // rule:F1
    }
    var pairs = pairsOf(block, lead.length), seen = Object.create(null);
    pairs.forEach(function (p) {
      var key = p[0], values = p[1], name = key.value;
      var spec = own(table, name) ? table[name] : null;
      if (spec === null) {
        self.say('F3', key.line, where,  // rule:F3
          where + ': the game never reads a field called ' + name + ' here, so it does nothing. Check the ' +
          'spelling (capitals count) and that it sits in the right block.', 'note');
        return;
      }
      if (own(seen, name) && !own(spec, 'unread')) {
        self.say('F7', key.line, where,  // rule:F7
          where + ' has ' + name + ' twice (lines ' + seen[name] + ' and ' + key.line + '). The game reads the first.',
          'warning');
        return;
      }
      seen[name] = key.line;
      if (own(spec, 'unread')) {
        if (spec.unread.indexOf('stock') !== 0) {
          self.say('F3', key.line, where,  // rule:F3
            where + ': the game never reads ' + name + ' (' + spec.unread + ').', 'note');
        }
        return;
      }
      if (own(spec, 'patch')) return;  // weaponTech's
      var found = gameFind(block, name);
      if (found[0] !== key) {
        self.say('F4', key.line, where,  // rule:F4
          where + ': the game doesn\'t read this ' + name + '. It looks through the file in order and ' +
          'finds the "' + name + '" at line ' + found[0].line + ' first, inside an earlier block. Move this ' +
          name + ' above that block.');
        return;
      }
      if (own(spec, 'beside')) return;
      if (own(spec, 'block')) {
        if (spec.block === 'ammo') return;
        self.block(spec.block, where + ': ' + name, values);
      } else if (own(spec, 'records')) {
        self.records(spec.records, where + ': ' + name, values);
      } else if (own(spec, 'entries')) {
        return;
      } else if (name === 'version') {
        return;
      } else {
        self.values(where, name, spec, values);
      }
    });
    var here = Object.create(null);
    pairs.forEach(function (p) { here[p[0].value] = true; });
    Object.keys(table).forEach(function (name) {
      var spec = table[name];
      if (own(here, name) || name[0] === '_' || own(spec, 'unread') || own(spec, 'beside') || own(spec, 'patch')) return;
      var found = gameFind(block, name);
      if (!found) return;
      var outer = null;
      for (var k = 0; k < pairs.length; k++) {
        var hit = gameFind(pairs[k][1], name);
        if (hit && hit[0] === found[0]) { outer = pairs[k][0]; break; }
      }
      if (outer === null) {
        self.say('F6', found[0].line, where,  // rule:F6
          where + ': "' + name + '" (line ' + found[0].line + ') sits loose, not as a field, and the game reads ' +
          'the item after it as ' + name + '.', 'warning');
      } else {
        self.say('F5', found[0].line, where,  // rule:F5
          where + ' has no ' + name + ' of its own, so the game takes the ' + name + ' inside ' + outer.value + ' (line ' +
          found[0].line + ') as its own. Give it its own ' + name + ', above ' + outer.value + '.', 'warning');
      }
    });
  };

  Mech.prototype.records = function (ctx, where, block) {
    var items = block.value, bad = items.length % 2 !== 0;
    for (var i = 0; i < items.length - 1; i += 2) if (items[i].kind !== 'str' || items[i + 1].kind !== 'list') bad = true;
    if (bad) {
      this.say('F8', block.line, where,  // rule:F8
        where + ' is read as pairs: a name, then its ( ) block. This one isn\'t, so the game reads ' +
        'nonsense from it.');
      if (ctx === 'firepoint') {  // the names it does read, so the weapons aren't reported too
        for (var f = 0; f < items.length; f += 2) {
          if (items[f].kind === 'str') {
            this.firepoints[items[f].value] = true;
            if (!this.fpLines.has(items[f].value)) this.fpLines.set(items[f].value, items[f].line);
          }
        }
      }
      return;
    }
    if (!own(TABLES, ctx)) return;  // skins: not checked yet
    var known = own(RECORD_NAMES, ctx) ? FIELDS.names[RECORD_NAMES[ctx]] : null;
    for (var j = 0; j < items.length; j += 2) {
      var key = items[j], body = items[j + 1];
      if (known !== null) {
        if (known.indexOf(key.value) < 0) {
          this.say('F3', key.line, where,  // rule:F3
            where + ': the game never looks up a block called ' + key.value + ' here, so it does ' +
            'nothing. The names it reads are ' + known.join(', ') + '.', 'note');
          continue;
        }
        var found = gameFind(block, key.value);
        if (found[0] !== key) {
          this.say('F4', key.line, where,  // rule:F4
            where + ': the game doesn\'t read this ' + key.value + '. It finds the "' + key.value + '" at line ' +
            found[0].line + ' first.');
          continue;
        }
      }
      if (ctx === 'firepoint') {
        this.firepoints[key.value] = true;
        if (!this.fpLines.has(key.value)) this.fpLines.set(key.value, key.line);
        var fpart = body.kind === 'list' ? gameFind(body, 'part') : null, pv = fpart ? fpart[1] : null;
        if (pv !== null && pv.kind === 'list' && pv.value.length && pv.value[0].kind === 'str' &&
            !this.fpParts.has(key.value)) this.fpParts.set(key.value, [pv.value[0].value, pv.value[0].line]);
      }
      if (ctx === 'config') this.loadout(this.name + ': ' + key.value, body);
      else this.block(ctx, where + ' ' + key.value, body, TABLES[ctx]._lead || []);
    }
  };

  Mech.prototype.loadout = function (where, body) {
    this.block('config', where, body);
    var found = gameFind(body, 'equipment');
    if (isList(found) && body.value.indexOf(found[0]) >= 0) this.equipment(where, found[1]);
    found = gameFind(body, 'armor');
    if (!isList(found)) {
      this.say('M3', body.line, where,  // rule:M3
        where + ' has no armor block, so the game gives it no armor at all.', 'warning');
    } else if (body.value.indexOf(found[0]) >= 0) {
      this.armor(where, found[1]);
    }
    found = gameFind(body, 'weapons');
    if (isList(found) && body.value.indexOf(found[0]) >= 0) this.weaponList(where, found[1]);
  };

  Mech.prototype.equipment = function (where, eq) {
    var self = this, techLine = null;
    eq.value.forEach(function (e) {
      var name, part, tech;
      if (e.kind === 'str') {
        name = e; part = null; tech = null;
      } else if (e.kind === 'list' && e.value.length >= 2 && e.value[0].kind === 'str' && e.value[1].kind === 'str') {
        name = e.value[0]; part = e.value[1];
        tech = e.value.length > 2 ? e.value[2] : null;
      } else {
        self.say('M10', e.line, where,  // rule:M10
          where + ': each equipment entry is a name, or a list of a name and a part such as ' +
          '["sink", "torso"]. The game reads this one as a name anyway, which can crash it.');
        return;
      }
      if (FIELDS.equipment.indexOf(name.value) < 0) {
        self.say('M8', name.line, where,  // rule:M8
          where + ': "' + name.value + '" isn\'t equipment the game knows (' + FIELDS.equipment.join(', ') + '), ' +
          'so it leaves it out. Names must match exactly, capitals too.', 'warning');
      }
      if (part !== null && FIELDS.parts.indexOf(part.value) < 0) {
        self.say('M7', part.line, where,  // rule:M7
          where + ': "' + part.value + '" isn\'t a part the game knows (' + FIELDS.parts.join(', ') + '), so ' +
          'the ' + name.value + ' is on no part. Names must match exactly, capitals too.', 'warning');
      }
      if (tech !== null) {
        if (tech.kind !== 'str' || (tech.value !== 'clan' && tech.value !== 'sphere')) {
          self.say('M13', tech.line, where,  // rule:M13
            where + ': the tech of an equipment entry is "clan" or "sphere"; the game reads ' +
            describe(tech) + ' as either.', 'note');
        }
        techLine = tech.line;
      } else if (techLine !== null) {
        self.say('M13', e.line, where,  // rule:M13
          where + ': this entry has no tech of its own, so the game gives it the tech written at ' +
          'line ' + techLine + ', not the mech\'s.', 'note');
      }
    });
  };

  Mech.prototype.armor = function (where, a) {
    function get(key) {
      var found = gameFind(a, key);
      return isList(found) ? found[1].value : [];
    }
    function num(key, whole) {
      var v = get(key);
      if (!v.length || v[0].kind !== 'num' || (whole && isDecimal(v[0]))) return 0;
      return isDecimal(v[0]) ? parseFloat(v[0].value) : parseInt(v[0].value, 10);
    }
    function pair(key) {  // get_ivec2: a decimal goes through ftol
      var v = get(key);
      if (v.length < 2) return [0, 0];
      return v.slice(0, 2).map(function (x) { return x.kind === 'num' ? ftol(parseFloat(x.value)) : 0; });
    }
    var ffV = get('ferro-fibrous');
    var ff = ffV.length > 0 && ((ffV[0].kind === 'num' && !isDecimal(ffV[0]) && parseInt(ffV[0].value, 10) !== 0) ||
      (ffV[0].kind === 'str' && ['true', 'on'].indexOf(ffV[0].value.toLowerCase()) >= 0));
    var mass = num('mass', false);
    var legs = num('legs', true), arms = num('arms', true), head = num('head', true);
    var torso = pair('torso'), lr = pair('torsolr');
    var assigned = 2 * legs + 2 * arms + head + torso[0] + torso[1] + 2 * lr[0] + 2 * lr[1];
    var halves = Math.max(ftol(Math.floor(2.0 * mass + 0.5)), 0);  // add_equipment's count, half tons
    var tons = halves * 0.5, k = 16.000099182128906;
    function points(tech) { return Math.floor((ff ? k * (tech === CLAN ? 1.2000000476837158 : 1.12) : k) * tons); }
    var techs = this.tech !== null ? [this.tech] : [CLAN, SPHERE];
    var computed = techs.map(points);
    if (mass > 0 && computed.indexOf(assigned) >= 0) return;
    var kind = ff ? 'ferro-fibrous' : 'standard';
    var makes = computed.filter(function (c, i) { return computed.indexOf(c) === i; })
      .sort(function (x, y) { return x - y; }).join(' or ');
    var shown = String(Math.floor(halves / 2)) + (halves % 2 ? '.5' : '');
    this.say('M3', a.line, where,  // rule:M3
      where + ': the armor adds up to ' + assigned + ' points, and ' + shown + ' ' + (halves === 2 ? 'ton' : 'tons') +
      ' of ' + kind + ' armor makes ' + makes + '. The game only logs an armor allocation error and uses the points ' +
      'as written.', 'note');
  };

  Mech.prototype.weaponList = function (where, w) {
    var self = this, entries = w.value;
    if (entries.length > MAX_WEAPONS) {
      this.say('M4', w.line, where,  // rule:M4
        where + ' has ' + entries.length + ' weapons and the game takes the first ' + MAX_WEAPONS + '.', 'warning');
    }
    entries.slice(0, MAX_WEAPONS).forEach(function (e) {
      if (e.kind !== 'list' || e.value.length < 2 || e.value[0].kind !== 'str' || e.value[1].kind !== 'str') {
        self.say('M10', e.line, where,  // rule:M10
          where + ': each weapon is a list that starts with its name and its firepoint, such as ' +
          '["AC20", "firepoint03", "group", [1]]. The game reads this one anyway, which can crash it.');
        return;
      }
      var name = e.value[0], fp = e.value[1];
      if (!own(self.weapons, name.value.toLowerCase())) {
        self.say('M5', name.line, where,  // rule:M5
          where + ': "' + name.value + '" isn\'t a weapon the game knows, so it leaves it out. Weapon names ' +
          'are the game\'s and your weapon-rows.txt\'s (capitals don\'t count).');
        return;
      }
      if (!own(self.firepoints, fp.value)) {
        self.say('M6', fp.line, where,  // rule:M6
          where + ': ' + name.value + '\'s firepoint ' + fp.value + ' isn\'t in the firepoints block, so the game ' +
          'makes one with no part.', 'warning');
      }
      self.block('weapon', where + ': ' + name.value, e, TABLES.weapon._lead);
      var group = gameFind(e, 'group');
      var g = isList(group) && group[1].value.length ? intValue(group[1].value[0]) : null;
      if (g !== null && !(g >= 1 && g <= 5)) {
        self.say('M12', group[1].line, where,  // rule:M12
          where + ': ' + name.value + ' is in group ' + g + ', and the groups are 1 to 5, so the game puts it in ' +
          (g < 1 ? 1 : 5) + '.', 'warning');
      }
      self.weaponTech(where + ': ' + name.value, name.value.toLowerCase(), e);
      var ammo = gameFind(e, 'ammo');
      if (!isList(ammo)) return;
      if (!ammo[1].value.length) {
        self.say('F2', ammo[1].line, where,  // rule:F2
          where + ': ' + name.value + '\'s ammo needs its number of rounds first, and is empty, so the game ' +
          'reads past the end of the list: nonsense.');
        return;
      }
      self.block('ammo', where + ': ' + name.value + ' ammo', ammo[1], TABLES.ammo._lead);
      var inside = gameFind(ammo[1], 'extra'), beside = gameFind(e, 'extra');
      if (!inside && beside) {
        self.say('M11', beside[0].line, where,  // rule:M11
          where + ': ' + name.value + '\'s extra is beside its ammo, not inside it, so the original game ' +
          'loads none of it; this rebuild does. Move it inside ammo ( ).', 'note');
      }
    });
  };

  // The "tech" the weapon patch's stand-in reads (line_tech in proxy/iforce2_proxy.c): the line's own, the first.
  Mech.prototype.weaponTech = function (where, name, e) {
    var i = 2, items = e.value;
    while (i < items.length && !(items[i].kind === 'str' && items[i].value === 'tech')) i++;
    if (i >= items.length) return;
    var v = items[i + 1];
    if (v && v.kind === 'list') v = v.value[0];
    if (!v || v.kind !== 'str' || (v.value !== 'clan' && v.value !== 'sphere')) {
      this.say('M15', (v || items[i]).line, where,  // rule:M15
        where + ': tech is "clan" or "sphere", such as "tech", ["clan"] (small letters). Anything else gives the ' +
        'weapon the mech\'s own tech.', 'warning');
      return;
    }
    var made = this.weapons[name], bit = v.value === 'clan' ? CLAN : SPHERE;
    if (!(made & bit)) {
      this.say('M16', v.line, where,  // rule:M16
        where + ' isn\'t made in ' + (bit === CLAN ? 'Clan' : 'Inner Sphere') + ' tech, so it gets the mech\'s own ' +
        'tech.', 'warning');
      return;
    }
    this.say('M17', v.line, where,  // rule:M17
      where + ': only a game with the weapon patch (1.10.0 or later) reads tech. Without it the weapon gets the ' +
      'mech\'s own tech.', 'note');
  };

  Mech.prototype.check = function (rootNode) {
    if (rootNode.kind !== 'list' || !rootNode.value.length || rootNode.value[0].kind !== 'list') {
      this.say('M0', rootNode.line, this.name,  // rule:M0
        'A mech definition is one list holding the mech\'s fields. This file isn\'t, so the game reads ' +
        'nothing from it.');
      return;
    }
    var top = rootNode.value[0];
    var version = gameFind(rootNode, 'version');
    var hasValue = isList(version) && version[1].value.length > 0;
    var v = hasValue ? intValue(version[1].value[0]) : null;
    var want = TABLES.top.version.is;
    if (v !== want) {
      this.say('M1', version ? version[0].line : top.line, this.name,  // rule:M1
        'version must be ' + want + ', and ' +
        (v === null && hasValue ? 'this file\'s is ' + describe(version[1].value[0]) :
          v !== null ? 'this file\'s is ' + v : 'this file has none') +
        ': the game refuses the mech (the original crashes when it frees it, on quitting at the latest).');
      return;
    }
    this.block('top', this.name, top);
    if (!isList(gameFind(rootNode, 'configurations'))) {
      this.say('M2', top.line, this.name,  // rule:M2
        'The file has no configurations block, so the mech has no loadouts (the original crashes ' +
        'when it frees the mech, on quitting at the latest).');
    }
  };

  // ---- sounds.zrd ----

  var SOUND_FLAGS = ['3D', 'LOOPED', 'FREQUENCY', 'HARDWARE', 'PURGEABLE', 'VOICE'];  // read_syntax2's has()
  var SOUND_FORMATS = ['HIGH', 'MEDIUM', 'MED', 'LOW'];  // MED: the original's spelling (read_format)
  var GROUP_VALUES = ['DELAY_REPEAT', 'DELAY_TERMINATION', 'DYNAMIC_WEIGHTS', 'REPEAT'];  // read_group
  var ENTRY_VALUES = ['DELAY_PLAY', 'PLAY_COUNT', 'WEIGHT'];  // read_entry

  function Sounds(file, out) {  // read_syntax2 (0x570af0), read_groups (0x573420) and the sounds' EXTRA reader
    this.file = file; this.name = 'sounds'; this.out = out;
    this.names = Object.create(null);
    this.summary = { sets: 0, sounds: 0, groups: 0 };
  }
  Sounds.prototype.say = Mech.prototype.say;
  Sounds.prototype.values = Mech.prototype.values;

  Sounds.prototype.check = function (rootNode) {
    var self = this;
    if (rootNode.kind !== 'list' || !rootNode.value.length || rootNode.value[0].kind !== 'list') {
      this.say('A0', rootNode.line, null,  // rule:A0
        'sounds.zrd is one list holding its fields. This file isn\'t, so the game reads nothing from it.');
      return;
    }
    var top = rootNode.value[0];
    var syntax = gameFind(rootNode, 'SYNTAX');
    var v = isList(syntax) && syntax[1].value.length ? intValue(syntax[1].value[0]) : null;
    if (v !== 2) {
      this.say('A1', syntax ? syntax[0].line : top.line, null,  // rule:A1
        (syntax ? 'SYNTAX isn\'t 2' : 'There is no SYNTAX') + ', so the game reads the file the ' +
        'older way (sounds.md): no keywords, sub-sets or groups\' load callback, and every sound as name, ' +
        'file, volume and TRUE words. Write SYNTAX (2).', 'warning');
      return;
    }
    ['HIGH_DEFAULT', 'MEDIUM_DEFAULT', 'LOW_DEFAULT'].forEach(function (key) {
      var found = gameFind(rootNode, key);
      if (isList(found)) self.values(key, 'rate, bits and channels', { v: ['w', 'w', 'w'] }, found[1]);
    });
    var found = gameFind(rootNode, 'SPEED_OF_SOUND');
    if (isList(found)) this.values('SPEED_OF_SOUND', 'its value', { v: ['f'] }, found[1]);
    var playback = gameFind(rootNode, 'PLAYBACK_FORMAT');
    if (isList(playback)) {
      ['HIGH', 'MEDIUM', 'LOW'].forEach(function (key) {
        var f = gameFind(playback[1], key);
        if (isList(f)) self.values('PLAYBACK_FORMAT ' + key, 'rate, bits and channels', { v: ['w', 'w', 'w'] }, f[1]);
      });
    }
    var sets = gameFind(rootNode, 'SETS');
    if (!isList(sets)) {
      this.say('A2', top.line, null,  // rule:A2
        'There is no SETS block, so the game has no sounds at all.', 'warning');
    } else {
      this.sets(sets[1]);
    }
    var groups = gameFind(rootNode, 'SOUND_GROUPS');
    if (isList(groups)) this.groups(groups[1]);
  };

  Sounds.prototype.sets = function (block) {
    var items = block.value, bad = items.length % 2 !== 0;
    for (var i = 0; i < items.length - 1; i += 2) if (items[i].kind !== 'str' || items[i + 1].kind !== 'list') bad = true;
    if (bad) {
      this.say('A2', block.line, null,  // rule:A2
        'SETS is read as pairs: a set\'s name, then its ( ) list of sounds. This one isn\'t, so the game ' +
        'reads nonsense from it.');
      return;
    }
    var defined = Object.create(null);
    for (var s = 0; s < items.length; s += 2) {
      var name = items[s], body = items[s + 1], where = 'set ' + name.value;
      this.summary.sets += 1;
      var sub = gameFind(body, 'SUB_SET');
      if (sub && body.value.indexOf(sub[0]) >= 0) {
        if (!isList(sub) || sub[1].value.some(function (x) { return x.kind !== 'str'; })) {
          this.say('A5', sub[0].line, where,  // rule:A5
            where + ': SUB_SET takes a list of set names, such as SUB_SET ( dom alan ). The game ' +
            'reads nonsense from this one.');
        } else {
          for (var k = 0; k < sub[1].value.length; k++) {
            var x = sub[1].value[k];
            if (!own(defined, x.value)) {
              this.say('A5', x.line, where,  // rule:A5
                where + ': its SUB_SET names ' + x.value + ', which isn\'t a set above this one, so ' +
                'the game loads nothing for it. The game only finds sets written earlier.', 'warning');
            }
          }
        }
      }
      var seen = Object.create(null), j = 0;
      while (j < body.value.length) {
        var e = body.value[j];
        if (e.kind !== 'list') {
          if (!(sub && e === sub[0])) {
            this.say('A4', e.line, where,  // rule:A4
              where + ': ' + describe(e) + ' sits among the sounds, and the game skips it and the item ' +
              'after it. A set holds sounds, each a ( name file ... ) list, and one SUB_SET.', 'warning');
          }
          j += 2;
          continue;
        }
        j += 1;
        var nameNode = this.sound(where, e);
        if (nameNode === null) continue;
        if (own(seen, nameNode.value)) {
          this.say('A8', nameNode.line, where,  // rule:A8
            where + ' has a sound called ' + nameNode.value + ' twice (lines ' + seen[nameNode.value] + ' and ' +
            nameNode.line + '). The game plays the first.', 'warning');
        } else {
          seen[nameNode.value] = nameNode.line;
        }
      }
      defined[name.value] = true;
    }
  };

  var LIST_EXAMPLE = { QUEUE: '( ) or QUEUE ( 2.0 )', RANGE: '( 50.0 400.0 )', MINDELAY: '( 30.0 )', SUBTITLE: '( MSG_NAME )' };
  var LIST_NEED = { QUEUE: 0, RANGE: 2, MINDELAY: 1, SUBTITLE: 1 };
  var LIST_KINDS = { QUEUE: ['d'], RANGE: ['d', 'd'], MINDELAY: ['d'] };

  Sounds.prototype.sound = function (where, e) {  // one ( name file ... ) entry; its name node, or null
    var items = e.value;
    if (items.length < 2 || items[0].kind !== 'str' || items[1].kind !== 'str') {
      this.say('A3', e.line, where,  // rule:A3
        where + ': each sound is a list that starts with its name and its file, such as ' +
        '["menu_select", "sfx_button6.wav"]. The game reads this one anyway, which can crash it.');
      return null;
    }
    this.summary.sounds += 1;
    this.names[items[0].value] = true;
    var here = where + ': ' + items[0].value, k = 2;
    while (k < items.length) {
      var x = items[k], v = k + 1 < items.length ? items[k + 1] : null;
      if (x.kind !== 'str') {
        this.say('A7', x.line, here,  // rule:A7
          here + ': ' + describe(x) + ' isn\'t after a keyword that takes it, so the game never reads it.', 'note');
        k += 1;
      } else if (SOUND_FLAGS.indexOf(x.value) >= 0) {
        if (v !== null && v.kind === 'list' && v.value.length) {
          this.say('A7', v.line, here,  // rule:A7
            here + ': ' + x.value + ' is a word by itself, so the game never reads the list after it.' +
            (x.value === '3D' ? ' RANGE ( near far ) sets how far a 3D sound is heard.' : ''), 'note');
          k += 2;
        } else {
          k += 1;
        }
      } else if (x.value === 'VOLUME' || x.value === 'A3DDIST') {
        if (v === null || (v.kind === 'list' && !v.value.length) || (v.kind === 'list' && v.value[0].kind !== 'num') ||
            v.kind === 'str') {
          this.say('F1', x.line, here,  // rule:F1
            here + ': ' + x.value + ' needs a number after it, so the game ignores it.');
        } else {
          var n = parseFloat((v.kind === 'list' ? v.value[0] : v).value);
          if (x.value === 'VOLUME' && !(n >= 0 && n <= 1)) {
            this.say('A6', x.line, here,  // rule:A6
              here + ': VOLUME goes from 0 to 1, so the game plays it at ' + (n < 0 ? 0 : 1) + '.', 'note');
          }
        }
        k += 2;
      } else if (own(LIST_NEED, x.value)) {
        if (v === null || v.kind !== 'list') {
          this.say('A6', x.line, here,  // rule:A6
            here + ': ' + x.value + ' takes a list after it, such as ' + x.value + ' ' + LIST_EXAMPLE[x.value] +
            ', so the game reads nonsense here.');
        } else if (x.value === 'SUBTITLE') {
          this.subtitle(here, v);
        } else {
          this.values(here, x.value, { v: LIST_KINDS[x.value], min: LIST_NEED[x.value] }, v);
        }
        k += 2;
      } else if (SOUND_FORMATS.indexOf(x.value) >= 0) {
        if (v !== null && v.kind === 'list') {
          this.values(here, x.value, { v: ['w', 'w', 'w'] }, v);
        } else if (v === null || v.kind !== 'str') {
          this.say('F1', x.line, here,  // rule:F1
            here + ': ' + x.value + ' takes a file name or a list of rate, bits and channels, so the game ' +
            'ignores this one.');
        }
        k += 2;
      } else {
        this.say('A7', x.line, here,  // rule:A7
          here + ': the game doesn\'t know the word ' + x.value + ', so it does nothing. The words a sound ' +
          'takes are ' + SOUND_FLAGS.join(', ') + ', QUEUE, VOLUME, A3DDIST, RANGE, HIGH, MEDIUM, LOW, ' +
          'MINDELAY and SUBTITLE.', 'note');
        k += v !== null && v.kind === 'list' ? 2 : 1;
      }
    }
    return items[0];
  };

  Sounds.prototype.subtitle = function (here, v) {
    if (!v.value.length || v.value[0].kind !== 'str') {
      this.say('F1', v.line, here,  // rule:F1
        here + ': SUBTITLE takes a message name, such as SUBTITLE ( MSG_NAME ), so the game reads ' +
        'nonsense here.');
    }
  };

  Sounds.prototype.groups = function (block) {
    var self = this, named = Object.create(null), skip = GROUP_VALUES.concat(['EXTRA', 'PLAY_COUNT', 'PLAY_SOLO']);
    this.missing = new Map();
    // an entry may name a group too: find() (0x56f6f0) tries the sets, then every group, when it first plays
    this.groupNames = Object.create(null);
    block.value.forEach(function (g) {
      if (g.kind === 'list') g.value.forEach(function (x) {
        if (x.kind === 'str' && skip.indexOf(x.value) < 0) self.groupNames[x.value] = true;
      });
    });
    block.value.forEach(function (g) {
      if (g.kind !== 'list') {
        self.say('A9', g.line, null,  // rule:A9
          'SOUND_GROUPS: ' + describe(g) + ' isn\'t a group (a list), so the game skips it.', 'warning');
        return;
      }
      self.summary.groups += 1;
      var name = null, items = g.value, i = 0;
      while (i < items.length) {
        var x = items[i];
        if (x.kind === 'list') {
          self.entry(name, x);
        } else if (x.kind === 'str' && GROUP_VALUES.indexOf(x.value) >= 0) {
          var v = i + 1 < items.length ? items[i + 1] : null;
          if (v === null || v.kind !== 'num') {
            self.say('A9', x.line, name,  // rule:A9
              'group ' + name + ': ' + x.value + ' needs a number after it, so the game logs an error and ' +
              'keeps its default.');
          }
          i += 1;
        } else if (x.kind === 'str' && x.value === 'EXTRA') {
          i += 1;
        } else if (x.kind === 'str' && x.value === 'PLAY_COUNT') {
          self.say('A10', x.line, name,  // rule:A10
            'group ' + name + ': PLAY_COUNT belongs inside each entry. The original game takes it as the ' +
            'group\'s name, so nothing finds this group; this rebuild gives every entry the count.', 'note');
          i += 1;
        } else if (x.kind === 'str' && x.value !== 'PLAY_SOLO') {
          if (name !== null) {
            self.say('A10', x.line, x.value,  // rule:A10
              'group ' + name + ': "' + x.value + '" isn\'t a group keyword, so the game takes it as the ' +
              'group\'s name instead: the group is called ' + x.value + '.', 'warning');
          }
          name = x.value;
        }
        i += 1;
      }
      if (name === null) {
        self.say('A10', g.line, null,  // rule:A10
          'SOUND_GROUPS: this group has no name, so nothing can play it.', 'warning');
      } else if (own(named, name)) {
        self.say('A12', g.line, name,  // rule:A12
          'group ' + name + ' is in SOUND_GROUPS twice (lines ' + named[name] + ' and ' + g.line + '). The game finds ' +
          'this later one.', 'warning');
      } else {
        named[name] = g.line;
      }
    });
    this.missing.forEach(function (m, sound) {
      self.say('A11', m[0], m[1] === null ? sound : m[1] + ': ' + sound,  // rule:A11
        'group ' + m[1] + ': ' + sound + ' is neither a sound in SETS nor a group, so this entry plays nothing' +
        (m[2] > 1 ? ' (and in ' + (m[2] - 1) + ' more ' + plural(m[2] - 1, 'place', 'places') + ').' : '.'), 'note');
    });
  };

  Sounds.prototype.entry = function (group, e) {
    var items = e.value, i = 0;
    while (i < items.length) {
      var x = items[i];
      if (x.kind === 'list') {
        this.entry(group, x);
      } else if (x.kind === 'str' && ENTRY_VALUES.indexOf(x.value) >= 0) {
        var v = i + 1 < items.length ? items[i + 1] : null;
        if (v === null || v.kind !== 'num') {
          this.say('A9', x.line, group,  // rule:A9
            'group ' + group + ': ' + x.value + ' needs a number after it, so the game logs an error and keeps ' +
            'its default.');
        }
        i += 1;
      } else if (x.kind === 'str' && x.value !== 'PLAY_SOLO' && x.value !== 'NULL' && !own(this.names, x.value) &&
          !own(this.groupNames, x.value)) {
        var m = this.missing.get(x.value) || [x.line, group, 0];
        this.missing.set(x.value, [m[0], m[1], m[2] + 1]);
      }
      i += 1;
    }
  };

  // ---- mechlib models ----

  // part_name (0x484cc0) by id - 1, and the order mech_parts (0x415e40) makes them in: each marks its node's whole
  // subtree as its own, so a later (inner) part takes over from an earlier one.
  var PART_NAMES = ['torso', 'larm', 'rarm', 'lthigh', 'rthigh', 'head', 'ltorso', 'rtorso', 'lhand', 'rhand', 'lcalf',
    'rcalf', 'lfoot', 'rfoot', 'hip'];
  var BUILD_ORDER = ['hip', 'torso', 'head', 'larm', 'lhand', 'rarm', 'rhand', 'lthigh', 'lcalf', 'lfoot', 'rthigh',
    'rcalf', 'rfoot'];
  var OPTIONAL_PARTS = ['lhand', 'rhand'];  // four stock mechs have no hands
  var LAB_PARTS = PART_NAMES.concat(['lleg', 'rleg']);  // the names part_id (mech_names.cpp) knows
  // Which limb a part is on, for a firepoint's two parts (docs/damage.md, Which part a weapon belongs to); the rest is
  // the body (torso, side torsos, head, hip).
  var LIMBS = { larm: 'the left arm', lhand: 'the left arm', rarm: 'the right arm', rhand: 'the right arm',
    lthigh: 'the left leg', lleg: 'the left leg', lcalf: 'the left leg', lfoot: 'the left leg',
    rthigh: 'the right leg', rleg: 'the right leg', rcalf: 'the right leg', rfoot: 'the right leg' };

  function Tree(data) {  // a mechlib model as unzbd writes it ({"nodes": [...]}); ok false when it isn't one
    this.ok = false;
    if (data === null || typeof data !== 'object' || Array.isArray(data) || !Array.isArray(data.nodes) ||
        !data.nodes.length) return;
    var nodes = data.nodes;
    for (var i = 0; i < nodes.length; i++) {
      var n = nodes[i];
      if (n === null || typeof n !== 'object' || Array.isArray(n) || typeof n.name !== 'string' ||
          !Array.isArray(n.child_indices)) return;
      for (var k = 0; k < n.child_indices.length; k++) {
        var c = n.child_indices[k];
        if (typeof c !== 'number' || !Number.isInteger(c) || c < 0 || c >= nodes.length) return;
      }
    }
    this.nodes = nodes;
    this.ok = true;
  }
  Tree.prototype.child = function (i, k) {
    var c = this.nodes[i].child_indices;
    return c.length > (k || 0) ? c[k || 0] : null;
  };
  Tree.prototype.name = function (i) { return this.nodes[i].name; };
  Tree.prototype.object3d = function (i) {
    var d = this.nodes[i].data;
    return d !== null && typeof d === 'object' && !Array.isArray(d) && Object.prototype.hasOwnProperty.call(d, 'Object3d');
  };
  Tree.prototype.walk = function (start) {  // start and everything under it, depth first, each node once
    var seen = new Set(), order = [], stack = [start];
    while (stack.length) {
      var i = stack.pop();
      if (seen.has(i)) continue;
      seen.add(i);
      order.push(i);
      var c = this.nodes[i].child_indices;
      for (var k = c.length - 1; k >= 0; k--) stack.push(c[k]);
    }
    return order;
  };
  Tree.prototype.find = function (start, name) {
    if (start === null) return null;
    var w = this.walk(start);
    for (var k = 0; k < w.length; k++) if (this.nodes[w[k]].name === name) return w[k];
    return null;
  };
  Tree.prototype.owners = function (start) {  // each node's part, as the parts' set-up marks them (0x460050)
    var out = new Map(), self = this;
    BUILD_ORDER.forEach(function (part) {
      var i = self.find(start, part);
      if (i !== null && self.object3d(i)) self.walk(i).forEach(function (j) { out.set(j, part); });
    });
    return out;
  };

  // mech_<name>.flt (and _1, the low-detail one) as the mech's build reads it (0x415b00, 0x415e40, the feet 0x462590,
  // the firepoints 0x46cb80), against the mech's definition when it's given.
  function Model(file, name, out) { this.file = file; this.name = name; this.out = out; }
  Model.prototype.say = Mech.prototype.say;

  Model.prototype.check = function (main, mainFile, low, lowFile, mech) {
    var self = this, top = main ? main.child(0) : null, name = this.name;
    if (main && top === null) {
      this.file = mainFile;
      this.say('L0', null, name,  // rule:L0
        name + ': the model has nothing under its top node, so the game can\'t build the mech ' +
        '("Failed to copy Mech Database Tree").');
      return;
    }
    var lowTop = low && low.child(0) !== null ? low.child(low.child(0)) : null;
    if (main) {
      this.file = mainFile;
      BUILD_ORDER.forEach(function (part) {
        var i = main.find(top, part);
        if (i === null || !main.object3d(i)) {
          var what = i === null ? 'no node called' : 'a node that isn\'t an object3d for';
          if (part === 'lfoot' || part === 'rfoot') {
            self.say('L1', null, name,  // rule:L1
              name + ': the model has ' + what + ' ' + part + ', and the original game crashes building ' +
              'a mech without its feet.');
          } else if (OPTIONAL_PARTS.indexOf(part) < 0) {
            self.say('L2', null, name,  // rule:L2
              name + ': the model has ' + what + ' ' + part + ', so that part has nothing to move or ' +
              'show. Every stock mech has one.', 'warning');
          }
        } else if (low && lowTop !== null && low.find(lowTop, part) === null) {
          self.file = lowFile;
          self.say('L5', null, name,  // rule:L5
            name + ': the low-detail model has no ' + part + ', so at a distance that part doesn\'t ' +
            'move with the mech, and stays on when it\'s shot off.', 'warning');
          self.file = mainFile;
        }
      });
      this.feet(main, top);
      if (main.find(top, 'butt') === null) {
        this.say('L7', null, name,  // rule:L7
          name + ': the model has no node called butt, so the jump jets show no flame.', 'note');
      }
      if (mech) {
        var owners = main.owners(top);
        this.file = mech.file;
        Array.from(mech.fpLines.keys()).sort(function (a, b) { return mech.fpLines.get(a) - mech.fpLines.get(b); })
          .forEach(function (fp) {
            var i = main.find(top, fp);
            if (i === null) {
              self.say('L3', mech.fpLines.get(fp), fp,  // rule:L3
                fp + ' isn\'t in ' + mainFile + '\'s tree. The original game crashes when it builds this ' +
                'mech; this rebuild leaves the firepoint on no part.');
            } else if (!owners.has(i)) {
              self.say('L4', mech.fpLines.get(fp), fp,  // rule:L4
                fp + ' is in ' + mainFile + ', but not under any of the mech\'s parts (hip, torso, arms, ' +
                'legs, head). The original game crashes when it builds this mech; this rebuild leaves ' +
                'the firepoint on no part.');
            } else if (mech.fpParts.has(fp) && LAB_PARTS.indexOf(mech.fpParts.get(fp)[0]) >= 0) {
              self.apart(fp, mech.fpParts.get(fp), owners.get(i));
            }
          });
      }
    }
    if (low && lowTop !== null) {
      this.file = lowFile;
      this.feet(low, lowTop);
    }
  };

  function two(n) { return (n < 10 ? '0' : '') + n; }

  // A firepoint the mech lab puts on one limb (or the body) and the model on another: the weapon is lost with the lab's
  // part (0x4b1040) but fires from, and takes criticals on, the model's (0x4b36e0, 0x4b0de0).
  Model.prototype.apart = function (fp, lab, tree) {
    var labLimb = own(LIMBS, lab[0]) ? LIMBS[lab[0]] : 'the body', treeLimb = own(LIMBS, tree) ? LIMBS[tree] : 'the body';
    if (labLimb === treeLimb) return;
    var text = fp + ' is in ' + lab[0] + ' in the mech lab but under ' + tree + ' in the model.';
    if (/arm$/.test(labLimb)) text += ' Losing ' + labLimb + ' destroys its weapon even so.';
    if (/arm$/.test(treeLimb)) {
      text += ' Losing ' + treeLimb + ' doesn\'t destroy its weapon, ' + (/hand$/.test(tree) ?
        'which stays on the mech but never fires again: the hand goes with the arm.' :
        'which keeps firing from where the arm was.');
    }
    this.say('L8', lab[1], fp,  // rule:L8
      text + ' Weapon critical hits look for it where the model has it.', 'note');
  };

  Model.prototype.feet = function (tree, top) {
    var self = this;
    ['lfoot', 'rfoot'].forEach(function (part) {
      var i = tree.find(top, part);
      if (i === null) return;
      var c = tree.name(i).slice(0, 1), count = 0, missing = [];
      tree.nodes[i].child_indices.forEach(function (k) { if (tree.name(k).indexOf(c + 'toe') === 0) count += 1; });
      for (var n = 1; n <= count; n++) if (tree.find(i, c + 'toe' + two(n)) === null) missing.push(c + 'toe' + two(n));
      if (missing.length) {
        self.say('L6', null, self.name,  // rule:L6
          self.name + ': ' + part + ' has ' + count + ' ' + plural(count, 'child', 'children') + ' named ' + c +
          'toe..., and the game looks them up as ' + c + 'toe01 to ' + c + 'toe' + two(count) + ', so it finds no ' +
          missing.join(', ') + '. Number the toes from 01.', 'warning');
      }
    });
  };

  // ---- targets.zrd, aiv.zrd, detail.zrd and interp.zbd's scripts ----

  function listNode(items, line) { return { kind: 'list', value: items, line: line }; }

  function recordsOf(rootNode) {  // [name Node, value Node] pairs; null when the file isn't one list of them
    if (rootNode.kind !== 'list' || rootNode.value.length !== 1 || rootNode.value[0].kind !== 'list') return null;
    var top = rootNode.value[0].value;
    if (top.length % 2) return null;
    var out = [];
    for (var i = 0; i < top.length; i += 2) {
      if (top[i].kind !== 'str') return null;
      out.push([top[i], top[i + 1]]);
    }
    return out;
  }

  function folderOf(file) { var parts = file.split(/[\/\\]/); parts.pop(); return parts.join('/'); }
  function baseOf(file) { return file.split(/[\/\\]/).pop(); }

  function near(a, b) {  // a letter or two apart (an edit distance of 2 or less, capitals ignored)
    a = a.toLowerCase(); b = b.toLowerCase();
    if (Math.abs(a.length - b.length) > 2) return false;
    var row = [];
    for (var j = 0; j <= b.length; j++) row.push(j);
    for (var i = 1; i <= a.length; i++) {
      var prev = row[0];
      row[0] = i;
      for (j = 1; j <= b.length; j++) {
        var here = row[j];
        row[j] = Math.min(row[j] + 1, row[j - 1] + 1, prev + (a[i - 1] !== b[j - 1] ? 1 : 0));
        prev = here;
      }
    }
    return row[b.length] <= 2;
  }

  function Records() {}
  Records.prototype.say = Mech.prototype.say;
  Records.prototype.values = Mech.prototype.values;

  Records.prototype.duplicates = function (code, recs, what) {
    var seen = new Map(), self = this;
    recs.forEach(function (r) {
      var name = r[0];
      if (seen.has(name.value)) {
        self.say(code, name.line, name.value,  // rule:O6
          name.value + ': a second record by this name (the first is on line ' + seen.get(name.value) + '). ' + what,
          'warning');
      } else {
        seen.set(name.value, name.line);
      }
    });
  };

  Records.prototype.shadows = function (code, where, rec, keys) {  // a value spelled like a key hides the key
    var self = this;
    keys.forEach(function (key) {
      var hit = gameFind(rec, key);
      if (hit && rec.value.indexOf(hit[0]) < 0) {
        self.say(code, hit[0].line, where,  // rule:O8
          where + ': the game looks for ' + key + ' anywhere in the record, in order, and first finds the "' + key +
          '" on line ' + hit[0].line + ', inside another key\'s list, so it reads what follows that one as ' + key +
          '. Rename what is called ' + key + ' there.', 'warning');
      }
    });
  };

  function Targets(file, out, anims) {  // ZRdrTarget (0x4e08c0) and the targets' making (0x4d2d80)
    this.file = file; this.name = 'targets'; this.out = out; this.anims = anims;
  }
  Targets.prototype = Object.create(Records.prototype);

  Targets.prototype.check = function (rootNode) {
    var recs = recordsOf(rootNode), self = this;
    if (recs === null) {
      this.say('O0', rootNode.line, null,  // rule:O0
        'targets.zrd is one list holding each target\'s name, then its ( ) list. This file isn\'t, so ' +
        'the game reads nonsense from it.');
      return 0;
    }
    this.duplicates('O6', recs, 'The game makes a target from each, so that object takes two.');
    recs.forEach(function (r) { self.record(r[0].value, r[1]); });
    return recs.length;
  };

  Targets.prototype.record = function (where, rec) {
    if (rec.kind !== 'list') {
      this.say('O1', rec.line, where,  // rule:O1
        where + ': a target\'s value is a ( ) list. This one isn\'t, and the original reads it as one: nonsense.');
      return;
    }
    var items = rec.value;
    if (items.length && items[0].kind === 'str') {
      this.say('O2', items[0].line, where,  // rule:O2
        where + ': the first item is the target\'s side (2 in most stock targets, 1 for a few), and here it is "' +
        items[0].value + '", so the game reads the text\'s address as the side. Write the side first.');
    } else if (items.length) {
      this.values(where, 'its side', { v: ['w'] }, listNode(items.slice(0, 1), rec.line));
    }
    var keys = FIELDS.targets.keys, anim = null, i = 1;
    while (i < items.length) {
      var k = items[i], v = i + 1 < items.length ? items[i + 1] : null;
      if (k.kind !== 'str') {
        this.say('O7', k.line, where,  // rule:O7
          where + ': ' + describe(k) + ' isn\'t after a key, so the game never reads it.', 'note');
        i += 1;
        continue;
      }
      var hasList = v !== null && v.kind === 'list';
      var bare = k.value === 'height' && v !== null && v.kind === 'num';
      i += hasList || bare ? 2 : 1;
      if (keys.indexOf(k.value) < 0) {
        this.say('O7', k.line, where + ': ' + k.value,  // rule:O7
          where + ': the game doesn\'t read ' + k.value + ' in a target, so it does nothing. A target takes ' +
          keys.join(', ') + '.', 'warning');
        continue;
      }
      if (k.value === 'translate_to_anim_root') continue;
      if (k.value === 'height') {
        var node = hasList && v.value.length ? v.value[0] : v;
        if (node === null || node.kind !== 'num') {
          this.say('F1', k.line, where,  // rule:F1
            where + ': height takes a number, so the game ignores it.', 'warning');
        }
        continue;
      }
      if (!hasList) {
        this.say('O3', k.line, where,  // rule:O3
          where + ': ' + k.value + ' takes a ( ) list after it, and the original reads what is there as one: nonsense.');
        continue;
      }
      var here = where + ': ' + k.value;
      if (k.value === 'health') {
        this.values(where, k.value, { v: ['d'], past: true }, v);
      } else if (FIELDS.targets.switches.indexOf(k.value) >= 0) {
        this.values(where, k.value, { v: ['b'], past: true }, v);
      } else if (k.value === 'destroy_anim') {
        if (v.value.length && v.value[0].kind === 'str') anim = v.value[0];
      } else if (k.value === 'name') {
        if (!v.value.length || v.value[0].kind !== 'str') {
          this.say('F1', v.line, where,  // rule:F1
            here + ' takes a message name (MSG_...), so the game ignores it.', 'warning');
        }
      } else if (k.value === 'target' || k.value === 'centroid') {
        if (!v.value.length || v.value[0].kind !== 'str') {
          this.say('F1', v.line, where,  // rule:F1
            here + ' takes a node\'s name first, so the game ignores it.', 'warning');
        }
        if (v.value.length > 1 && (v.value[1].kind !== 'list' || v.value[1].value.length < 3 ||
            v.value[1].value.slice(0, 3).some(function (x) { return x.kind !== 'num'; }))) {
          this.say('F1', v.value[1].line, where,  // rule:F1
            here + ': its offset is a list of three numbers, such as [0.0, 2.5, 0.0], so the game ignores this one.',
            'warning');
        }
      } else if (k.value === 'health_below') {
        this.healthBelow(where, v);
      }
    }
    if (anim === null) {
      this.say('O4', rec.line, where,  // rule:O4
        where + ' has no destroy_anim (an animation\'s name). The game still makes the target, but its health, name, ' +
        'health_below and the four switches come with that animation, so they are all ignored and ' +
        'nothing happens when it is destroyed.', 'warning');
    } else if (this.anims !== null && !Array.from(this.anims).some(function (a) {
      return a.indexOf(where + '-') === 0 && a.slice(where.length + 1).indexOf(anim.value) === 0;
    })) {
      this.say('O5', anim.line, where,  // rule:O5
        where + ': destroy_anim is "' + anim.value + '", and the world\'s anim.zbd has no animation of the node ' +
        where + ' whose name starts that way, so the game makes no target here: it can\'t be targeted or destroyed.');
    }
    this.shadows('O8', where, rec, FIELDS.targets.keys);
  };

  Targets.prototype.healthBelow = function (where, v) {
    var items = v.value;
    if (items.length % 3) {
      this.say('F2', v.line, where,  // rule:F2
        where + ': health_below is read in threes (valve, value, health), and this one has ' + items.length +
        ' items, so the game reads past the end of the list: nonsense.');
    }
    for (var i = 0; i < items.length - items.length % 3; i += 3) {
      var valve = items[i];
      if (valve.kind !== 'str') {
        this.say('F1', valve.line, where,  // rule:F1
          where + ': health_below: ' + describe(valve) + ' is where a valve\'s name goes, so the game skips this one.',
          'warning');
        continue;
      }
      this.values(where + ': health_below ' + valve.value, 'its value and health', { v: ['w', 'd'] },
        listNode([items[i + 1], items[i + 2]], v.line));
    }
  };

  function Aiv(file, out, regions) {  // ZRdrAiv (0x4df730): every number copied as its four bytes
    this.file = file; this.name = 'aiv'; this.out = out; this.regions = regions; this.orders = 0;
  }
  Aiv.prototype = Object.create(Records.prototype);

  Aiv.prototype.check = function (rootNode) {
    var recs = recordsOf(rootNode), self = this;
    if (recs === null) {
      this.say('V0', rootNode.line, null,  // rule:V0
        'aiv.zrd is one list holding each vehicle\'s name, then its ( ) list. This file isn\'t, so the ' +
        'game reads nonsense from it.');
      return 0;
    }
    this.duplicates('V6', recs, 'The game looks a vehicle up by name and reads only the first.');
    recs.forEach(function (r) { self.record(r[0].value, r[1]); });
    return recs.length;
  };

  Aiv.prototype.record = function (where, rec) {
    if (rec.kind !== 'list') {
      this.say('V1', rec.line, where,  // rule:V1
        where + ': a vehicle\'s value is a ( ) list. This one isn\'t, and the original reads it as one: nonsense.');
      return;
    }
    var items = rec.value;
    if (items.length < 3) {
      this.say('V2', rec.line, where,  // rule:V2
        where + ': a vehicle starts with its kind, its place ( x y z ) and its facing, and this one has ' +
        items.length + ' items, so the game reads past the end of the list: nonsense.');
      return;
    }
    this.values(where, 'its kind', { v: ['w'] }, listNode(items.slice(0, 1), rec.line));
    if (items[1].kind !== 'list') {
      this.say('V2', items[1].line, where,  // rule:V2
        where + ': the second item is its place, a list of three numbers, and the original reads ' +
        describe(items[1]) + ' as one: nonsense.');
    } else {
      this.values(where, 'its place', { v: ['d', 'd', 'd'], past: true }, items[1]);
    }
    this.values(where, 'its facing', { v: ['d'] }, listNode(items.slice(2, 3), rec.line));
    if (items.length > 3) {
      if (items[3].kind === 'str') {
        this.say('V2', items[3].line, where,  // rule:V2
          where + ': the fourth item is its side, and here it is "' + items[3].value + '", so the original ' +
          'reads the text\'s address as the side (this rebuild reads 0). Write the side (0, 1 or 2) before the tags.');
      } else {
        this.values(where, 'its side', { v: ['w'] }, listNode(items.slice(3, 4), rec.line));
      }
    }
    if (items.length < 5) return;
    var tags = FIELDS.aiv, specs = tags.tags, seen = new Set(), loose = [];
    var hasVlist = items.slice(4).some(function (x) { return x.kind === 'str' && x.value === 'vlist'; });
    var i = 4;
    while (i < items.length) {
      var k = items[i], v = i + 1 < items.length ? items[i + 1] : null;
      if (k.kind !== 'str') {
        if (k.kind === 'list' && k.value.length >= 17 && k.value[0].kind !== 'str' && items[i - 1].kind !== 'str') {
          loose.push(k);
        } else {
          this.say('V7', k.line, where,  // rule:V7
            where + ': ' + describe(k) + ' isn\'t after a tag, so the game never reads it.', 'note');
        }
        i += 1;
        continue;
      }
      var hasList = v !== null && v.kind === 'list';
      var bare = (k.value === 'sound_tag' || k.value === 'lancemate') && v !== null && (v.kind === 'str' ||
        v.kind === 'num');
      i += hasList || bare ? 2 : 1;
      if (bare) { v = listNode([v], v.line); hasList = true; }
      var tag = k.value, here = where + ': ' + tag;
      if (!own(specs, tag) && tags.other.indexOf(tag) < 0 && !own(tags.old, tag)) {
        this.say('V7', k.line, here,  // rule:V7
          where + ': the game doesn\'t read ' + tag + ' in a vehicle, so it does nothing.', 'warning');
        continue;
      }
      seen.add(tag);
      if (!hasList) {
        this.say('V3', k.line, here,  // rule:V3
          here + ' takes a ( ) list after it, and the original reads what is there as one: nonsense.');
        continue;
      }
      if (own(tags.old, tag)) {
        this.say('V5', k.line, here,  // rule:V5
          here + ': an older form of the AI settings, which p8 replaced; no stock file has it.', 'note');
        var kinds = [];
        for (var n = 0; n < tags.old[tag]; n++) kinds.push('n');
        this.values(where, tag, { v: kinds, past: true }, v);
      } else if (tag === 'p12') {
        this.p12(where, v);
      } else if (own(specs, tag)) {
        this.values(where, tag, { v: specs[tag], past: true }, v);
      } else if (tag === 'pilot') {
        if (!v.value.length || v.value[0].kind !== 'str') {
          this.say('F1', v.line, where,  // rule:F1
            here + ' takes the pilot\'s message name first, so the game gives no name.', 'warning');
        }
        var found = gameFind(v, 'can_configure');
        if (found) {
          var node = found[1];
          node = node !== null && node !== undefined && node.kind === 'list' && node.value.length ? node.value[0] : node;
          if (node === null || node === undefined || formProblem('b', node)) {
            this.say('F1', found[0].line, where,  // rule:F1
              here + ': can_configure takes a switch (0 or 1, true or false), so the game ignores it.', 'warning');
          }
        }
      } else if (tag === 'sound_tag') {
        var st = v.value.length ? v.value[0] : null;
        if (st === null || !(st.kind === 'str' || (st.kind === 'num' && st.value === '0'))) {
          this.say('F1', v.line, where,  // rule:F1
            here + ' takes the radio voice\'s name (dom, alan or epona), so the game ignores it.', 'warning');
        }
      } else if (tag === 'lancemate') {
        var lm = v.value.length ? v.value[0] : null;
        var ok = lm !== null && ((lm.kind === 'num' && !isDecimal(lm)) || (lm.kind === 'str' &&
          ['true', 'on', 'false', 'off', 'none', 'default'].indexOf(lm.value.toLowerCase()) >= 0));
        if (!ok) {
          this.say('F1', v.line, where,  // rule:F1
            here + ' takes 0, 1 or 2 (or on, off, none, default), so the game ignores it.', 'warning');
        }
      } else if (tag === 'vlist') {
        this.vlist(where, v);
      }
    }
    if (loose.length) {
      var count = loose.length;
      this.say('V8', loose[0].line, where,  // rule:V8
        where + ': ' + count + ' ' + plural(count, 'order sits', 'orders sit') + ' loose in the record, outside a ' +
        'vlist, so ' + (hasVlist ? 'the game never reads ' + plural(count, 'it', 'them') :
          'the original never reads ' + plural(count, 'it', 'them') + ' (this rebuild does, with SMALL FIXES on)') +
        '. Put the orders in vlist [ ... ].', 'warning');
    }
    var olds = Object.keys(tags.old).filter(function (t) { return seen.has(t); }).sort();
    if (seen.has('p8') && olds.length) {
      this.say('V5', rec.line, where,  // rule:V5
        where + ' has p8 and the older ' + olds.join(', ') + ': the game takes p8 and logs that they don\'t go ' +
        'together.', 'warning');
    }
    if (!seen.has('sound_tag')) {
      var self = this;
      tags.voices.forEach(function (voice) {
        if (where !== voice && near(where, voice)) {
          self.say('V9', rec.line, where,  // rule:V9
            where + ': the game gives a lancemate\'s radio voice only to a record named exactly ' + voice +
            ' (or one with a sound_tag), so this one has none' + (tags.misspelt.indexOf(where) >= 0 ?
              ' in the original (this rebuild knows this spelling)' : '') + '. Rename it or add sound_tag.', 'warning');
        }
      });
    }
    this.shadows('V10', where, rec, Object.keys(specs).concat(tags.other, Object.keys(tags.old)));
  };

  Aiv.prototype.p12 = function (where, v) {
    if (!v.value.length || v.value[0].kind !== 'str') {
      this.say('V4', v.line, where,  // rule:V4
        where + ': p12 starts with the mech\'s name, and without one the original crashes.');
      return;
    }
    this.values(where, 'p12', { v: ['mech', 'z', 'z'], past: true }, v);
    if (!own(FIELDS.mechs, v.value[0].value.toLowerCase()) && v.value[0].value !== 'notmech') {  // the files' none
      this.say('V4', v.value[0].line, where,  // rule:V4
        where + ': p12 names the mech "' + v.value[0].value + '", which isn\'t one of the game\'s 19 (capitals ' +
        'don\'t matter), so the game finds none for it.', 'warning');
    }
  };

  Aiv.prototype.vlist = function (where, v) {
    var self = this;
    v.value.forEach(function (order) {
      if (order.kind !== 'list') {
        self.say('V3', order.line, where,  // rule:V3
          where + ': vlist holds orders, each a ( ) list, and the original reads ' + describe(order) + ' as one: ' +
          'nonsense.');
        return;
      }
      self.orders += 1;
      var here = where + ': order on line ' + order.line;
      var got = self.values(here, 'the order', { v: FIELDS.aiv.order, min: 16, past: true }, order);
      if (got === null) return;
      [[9, 'region'], [15, 'valve']].forEach(function (s) {
        var x = order.value[s[0]];
        if (x.kind === 'list' || (x.kind === 'num' && parseFloat(x.value) !== 0)) {
          self.say('V3', x.line, here,  // rule:V3
            here + ': item ' + (s[0] + 1) + ' is a ' + s[1] + '\'s name, or 0 for none, and the original reads ' +
            describe(x) + ' as a name: a crash.');
        }
      });
      var r = order.value[9];
      if (r.kind === 'str' && self.regions !== null && !self.regions.has(r.value)) {
        self.say('V11', r.line, where + ': ' + r.value,  // rule:V11
          where + ': an order names the region ' + r.value + ', and there is no ' + r.value + '.zrd beside this ' +
          'file, so the game finds none and the order acts as if it had no region.', 'warning');
      }
    });
  };

  function Detail(file, out) {  // the settings loader (0x40c3b0): each setting a list of ( condition value ) pairs
    this.file = file; this.name = 'detail'; this.out = out;
  }
  Detail.prototype.say = Mech.prototype.say;

  Detail.prototype.check = function (rootNode) {
    var recs = recordsOf(rootNode), d = FIELDS.detail, seen = new Map(), self = this;
    if (recs === null) {
      this.say('E0', rootNode.line, null,  // rule:E0
        'detail.zrd is one list holding each setting\'s name, then its ( ) list. This file isn\'t, so ' +
        'the game reads nonsense from it.');
      return 0;
    }
    recs.forEach(function (r) {
      var name = r[0], v = r[1], where = name.value;
      if (seen.has(where)) {
        self.say('E1', name.line, where,  // rule:E1
          where + ' is here twice; the game reads the first (line ' + seen.get(where) + ').', 'warning');
        return;
      }
      seen.set(where, name.line);
      if (d.read.indexOf(where) < 0) {
        self.say('E1', name.line, where,  // rule:E1
          'The game doesn\'t read a setting called ' + where + ', so it does nothing. It reads ' + d.read.join(', ') +
          '.', 'warning');
        return;
      }
      if (v.kind !== 'list') {
        self.say('E2', v.line, where,  // rule:E2
          where + ' takes a ( ) list of ( condition value ) pairs, and the original reads ' + describe(v) +
          ' as one: nonsense.');
        return;
      }
      var afterDefault = null;
      for (var i = 0; i < v.value.length; i++) {
        var e = v.value[i];
        if (afterDefault !== null) {
          self.say('E6', e.line, where,  // rule:E6
            where + ': this comes after DEFAULT (line ' + afterDefault + '), which always matches, so the game ' +
            'never reaches it.', 'warning');
          break;
        }
        if (e.kind !== 'list' || e.value.length < 2) {
          self.say('E3', e.line, where,  // rule:E3
            where + ': each entry is a ( condition value ) pair, and the original reads this one as one anyway: ' +
            'nonsense.');
          continue;
        }
        if (self.condition(where, e.value[0])) afterDefault = e.value[0].line;
        self.named(where, e.value[1]);
      }
    });
    if (recs.length) {
      this.say('E7', rootNode.line, 'detail.zrd',  // rule:E7
        'detail.zrd sets the options only on a first start, or after the options are reset: a player\'s ' +
        'saved options win over it.', 'note');
    }
    return recs.length;
  };

  Detail.prototype.condition = function (where, cond) {  // true when it is DEFAULT
    var d = FIELDS.detail;
    if (cond.kind === 'str') {
      if (cond.value === 'DEFAULT') return true;
      this.say('E4', cond.line, where,  // rule:E4
        where + ': a condition is DEFAULT or ( NAME OP VALUE ), and "' + cond.value + '" is neither, so it ' +
        'never matches.', 'warning');
      return false;
    }
    if (cond.kind !== 'list' || cond.value.length !== 3) {
      this.say('E4', cond.line, where,  // rule:E4
        where + ': a condition is DEFAULT or ( NAME OP VALUE ), three items, so this one never matches.', 'warning');
      return false;
    }
    var name = cond.value[0], op = cond.value[1];
    if (name.kind !== 'str' || d.conditions.indexOf(name.value) < 0) {
      this.say('E4', name.line, where,  // rule:E4
        where + ': the game knows ' + d.conditions.join(', ') + ', so it compares ' + describe(name) + ' as 0.',
        'warning');
    } else if (name.value === 'VIDEO_KB') {
      this.say('E4', name.line, where,  // rule:E4
        where + ': VIDEO_KB is always 0 in the game (it reads the value beside it), so this compares 0.', 'note');
    }
    if (op.kind !== 'str' || d.ops.indexOf(op.value) < 0) {
      this.say('E4', op.line, where,  // rule:E4
        where + ': the game compares with ' + d.ops.join(' ') + ', so ' + describe(op) + ' never matches.', 'warning');
    }
    this.named(where, cond.value[2]);
    return false;
  };

  Detail.prototype.named = function (where, value) {
    if (value.kind === 'str' && !own(FIELDS.detail.values, value.value)) {
      this.say('E5', value.line, where,  // rule:E5
        where + ': the game doesn\'t know the value "' + value.value + '", so it reads 0. Names must match ' +
        'exactly, capitals too.', 'warning');
    } else if (value.kind === 'list') {
      this.say('E5', value.line, where,  // rule:E5
        where + ': a value is a number or a name, so the game reads this list as 0.', 'warning');
    }
  };

  // aiTurrets.zrd as the turret loader (0x4a76b0) walks TURRET's name and definition pairs, and each definition's
  // LIMITS as the setup (0x4a6270) and the weapons patch's stand-in read it: YAW, and PITCH, which only the stand-in and
  // the rebuild's TURRET PITCH read (docs/vehicles.md, The turrets).
  function Turrets(file, out) {
    this.file = file; this.name = 'turrets'; this.out = out;
  }
  Turrets.prototype.say = Mech.prototype.say;

  Turrets.prototype.check = function (rootNode) {
    var found = rootNode.kind === 'list' ? gameFind(rootNode, 'TURRET') : null;
    if (!found || found[1] === null || found[1].kind !== 'list') {
      this.say('T0', rootNode.line, null,  // rule:T0
        'aiTurrets.zrd holds TURRET, then a ( ) list of each turret\'s name and its ( ) list. This file has none, so ' +
        'the game makes no turrets from it.');
      return 0;
    }
    var v = found[1].value, n = 0;
    for (var i = 0; i < v.length - 1; i += 2) {
      if (v[i].kind === 'str' && v[i + 1].kind === 'list') {
        this.entry(v[i].value, v[i + 1]);
        n += 1;
      }
    }
    return n;
  };

  Turrets.prototype.entry = function (where, d) {
    var lim = gameFind(d, 'LIMITS'), self = this;
    if (!lim || lim[1] === null || lim[1].kind !== 'list') return;
    pairsOf(lim[1], 0).forEach(function (p) {
      if (p[0].value !== 'YAW' && p[0].value !== 'PITCH') {
        self.say('T4', p[0].line, where,  // rule:T4
          where + ': LIMITS holds YAW and PITCH, so the game ignores ' + p[0].value + '. Names must match exactly, ' +
          'capitals too.', 'warning');
      }
    });
    var pitch = gameFind(lim[1], 'PITCH');
    if (pitch) this.pitch(where, pitch[0], pitch[1]);
  };

  Turrets.prototype.pitch = function (where, key, v) {
    var lead = where + ': LIMITS PITCH';
    if (v === null || v.kind !== 'list' || v.value.length < 2) {
      this.say('T1', key.line, where,  // rule:T1
        lead + ' takes a ( ) list of two numbers, low and high, in degrees. This isn\'t one, so it is ignored and the ' +
        'turret aims from straight down to straight up.');
      return;
    }
    var lo = v.value[0], hi = v.value[1], bad = false, self = this;
    [[lo, '-90'], [hi, '90']].forEach(function (x) {
      if (x[0].kind !== 'num') {
        self.say('T1', x[0].line, where,  // rule:T1
          lead + ': ' + describe(x[0]) + ' is where a number goes, so ' + x[1] + ' is read in its place.');
        bad = true;
      }
    });
    if (v.value.length > 2) {
      this.say('T1', v.value[2].line, where,  // rule:T1
        lead + ' takes two numbers, low and high; the rest are ignored.', 'warning');
    }
    if (bad) return;
    [lo, hi].forEach(function (node) {
      var x = Number(node.value);
      if (!(x >= -90 && x <= 90)) {
        self.say('T3', node.line, where,  // rule:T3
          lead + ': ' + node.value + ' is outside -90 to 90. The limit is taken as the angle\'s sine, so past ' +
          'straight up or down it turns back on itself. Write an angle from -90 (down) to 90 (up).');
      }
    });
    if (Number(lo.value) > Number(hi.value)) {
      this.say('T2', lo.line, where,  // rule:T2
        lead + ': the low limit, ' + lo.value + ', is above the high one, ' + hi.value + ', so no direction is ' +
        'between them and the turret never fires. Write the lower angle first.');
    }
    this.say('T5', key.line, where,  // rule:T5
      where + ': the original game ignores PITCH. It works with the weapons patch\'s stand-in IFORCE2.dll, and in ' +
      'this rebuild with turretpitch=1 in mw3.cfg.', 'note');
  };

  var SPACE = /^[ \t\n\r\v\f]+/;

  function tokens(line) {  // 0x595850: '#' ends the line; split on comma, space, tab; a comma after a space: ''
    var hash = line.indexOf('#'), p = (hash >= 0 ? line.slice(0, hash) : line).replace(SPACE, ''), out = [], m;
    while ((m = /[, \t\n]/.exec(p))) {
      out.push(p.slice(0, m.index));
      var c = m[0];
      p = p.slice(m.index + 1);
      if (c === '\n') { p = ''; break; }
      p = p.replace(SPACE, '');
    }
    if (p) out.push(p);
    return out;
  }

  function interpWord(word) {  // ['pre', name], ['cmd', name], ['none', why] or ['miss', null]
    var t = FIELDS.interp, i, j;
    function hit(name, n) { return n < 0 ? word === name : word.slice(0, n) === name.slice(0, n) && word.length >= n; }
    for (i = 0; i < t.pre.length; i++) if (hit(t.pre[i][0], t.pre[i][1])) return ['pre', t.pre[i][0]];
    if (word === 'WorldSetGravity') return ['cmd', word];
    if (word[0] === 'I') return ['none', 'I'];
    var list = t.letters[word[0] === 'm' ? 'M' : word[0]] || [];
    for (i = 0; i < list.length; i++) {
      if (!hit(list[i][0], list[i][1])) continue;
      if (list[i][0] !== 'SEQ') return ['cmd', list[i][0]];
      for (j = 0; j < t.letters.SEQ.length; j++) {
        if (hit(t.letters.SEQ[j][0], t.letters.SEQ[j][1])) return ['cmd', t.letters.SEQ[j][0]];
      }
      return ['none', 'SEQ'];
    }
    return ['miss', null];
  }

  function Scripts(file, out) {  // interp.zbd's scripts: each line's command as the interpreter matches it
    this.file = file; this.name = 'interp'; this.out = out;
  }
  Scripts.prototype.say = Mech.prototype.say;

  Scripts.prototype.check = function (text) {
    var data = null, self = this;
    try { data = JSON.parse(text); } catch (e) { if (!(e instanceof SyntaxError)) throw e; }
    var ok = Array.isArray(data) && data.every(function (s) {
      return s !== null && typeof s === 'object' && !Array.isArray(s) && typeof s.name === 'string' &&
        Array.isArray(s.lines) && s.lines.every(function (x) { return typeof x === 'string'; });
    });
    if (!ok) {
      this.say('I0', null, null,  // rule:I0
        'This isn\'t interp.zbd\'s scripts as unzbd writes them (a list of scripts, each with its name ' +
        'and its lines), so it isn\'t checked.');
      return 0;
    }
    var names = new Set(data.map(function (s) { return s.name.toLowerCase().replace(/\//g, '\\'); }));
    data.forEach(function (s) { self.script(s.name, s.lines, names); });
    return data.length;
  };

  Scripts.prototype.script = function (script, lines, names) {
    var types = FIELDS.interp.types, found = new Map(), depth = [], self = this;
    function note(word, kind, name, number) {
      var key = JSON.stringify([word, kind, name]);
      if (!found.has(key)) found.set(key, [word, kind, name, []]);
      found.get(key)[3].push(number);
    }
    lines.forEach(function (line, index) {
      var number = index + 1, t = tokens(line);
      if (!t.length) return;
      var word = t[0], at = script + ' line ' + number;
      if (t.length > 16) {
        self.say('I6', null, at,  // rule:I6
          at + ': the game reads 16 words a line at most, and this one has more (the original writes the rest over ' +
          'its macros: a crash).');
      }
      var r = word ? interpWord(word) : ['miss', null], kind = r[0], name = r[1];
      if (kind === 'pre') {
        if (name === 'ifdef' || name === 'ifndef') depth.push(number);
        else if (name === 'endif' && depth.length) depth.pop();
        else if (name === 'source' && t.length > 1 && t[1].indexOf('%') < 0 &&
                 !names.has(t[1].toLowerCase().replace(/\//g, '\\'))) {
          self.say('I5', null, script + ': ' + t[1],  // rule:I5
            at + ': source ' + t[1] + ': there is no script by that name here, so the game looks for a loose file ' +
            'of that name and runs nothing if there is none.', 'warning');
        }
        return;
      }
      if (kind === 'miss' || kind === 'none') { note(word, kind, name, number); return; }
      if (name !== word) note(word, 'prefix', name, number);
      var want = own(types, name) ? types[name] : '-', args = t.slice(1);
      if (want !== '-' && args.length < want.length) {
        self.say('I3', null, at,  // rule:I3
          at + ': ' + name + ' takes ' + want.length + ' ' + plural(want.length, 'argument', 'arguments') +
          ' and has ' + args.length + ', so the game reads the missing ones as 0, off or no name.', 'warning');
      }
      var kinds = want !== '-' ? want : '';
      for (var i = 0; i < Math.min(args.length, kinds.length); i++) {
        var a = args[i], k = kinds[i];
        if (a.indexOf('%') >= 0) continue;
        if ((k === 'f' || k === 'i') && !TEXT_NUMBER.test(a)) {
          self.say('I4', null, at,  // rule:I4
            at + ': ' + name + ': "' + a + '" is where a number goes, so the game reads 0.', 'warning');
        } else if (k === 'b' && ['on', 'true', 'off', 'false'].indexOf(a.toLowerCase()) < 0) {
          self.say('I4', null, at,  // rule:I4
            at + ': ' + name + ': only on or true (any capitals) turns it on, so the game reads "' + a + '" as off.',
            'warning');
        }
      }
    });
    found.forEach(function (f) {
      var word = f[0], kind = f[1], name = f[2], at = f[3];
      var said = plural(at.length, 'line', 'lines') + ' ' + at.slice(0, 5).join(', ') +
        (at.length > 5 ? ' and ' + (at.length - 5) + ' more' : '');
      if (kind === 'prefix') {
        self.say('I2', null, script + ': ' + word,  // rule:I2
          script + ', ' + said + ': the game runs ' + word + ' as ' + name + ', the command it starts with. Write ' +
          name + '.', 'warning');
      } else if (kind === 'none') {
        self.say('I1', null, script + ': ' + word,  // rule:I1
          script + ', ' + said + ': ' + word + ' does nothing: ' + (name === 'I' ?
            'the game has no command starting with I and skips these without a word.' :
            'no SEQ command has that name, and the game skips it without a word.'), 'warning');
      } else {
        var close = Object.keys(FIELDS.interp.types).filter(function (n) { return near(word, n); });
        self.say('I1', null, script + ': ' + word,  // rule:I1
          script + ', ' + said + ': the game has no command ' + word + ', so it skips ' +
          (at.length === 1 ? 'it' : 'them') + (close.length ? ' (did you mean ' + close[0] + '?)' : '') + '.',
          'warning');
      }
    });
    if (depth.length) {
      var last = depth[depth.length - 1];
      this.say('I7', null, script + ' line ' + last,  // rule:I7
        script + ' line ' + last + ': this if has no endif, so when its condition fails the game skips ' +
        'the rest of the script.', 'warning');
    }
  };

  var MISSION_FILES = { targets: 'targets', aiv: 'vehicles', detail: 'settings' };

  function readerKind(file) {  // what a file is to this check, by its name
    var base = baseOf(file).toLowerCase(), kinds = ['targets', 'aiv', 'detail', 'interp'];
    if (modelName(file)) return 'model';
    if (base.indexOf('sounds') === 0) return 'sounds';
    if (base.indexOf('aiturrets') === 0 && /\.json$/.test(base)) return 'turrets';
    for (var i = 0; i < kinds.length; i++) {
      if (base.indexOf(kinds[i]) === 0 && /\.json$/.test(base)) return kinds[i];
    }
    if (base === 'metadata.json') return 'meta';
    if (base.indexOf('reg_') === 0 && /\.zrd\.json$/.test(base)) return 'region';
    if (base === 'manifest.json' || (/\.zrd\.json$/.test(base) && base.indexOf('dfn_') !== 0)) return 'skip';
    return 'dfn';
  }

  function modelName(file) {  // mech_<mech>.flt.json: [mech, '' or '_1' or '_hud']; any other .flt: ['', 'other']
    var m = /^(?:.*[\/\\])?mech_([A-Za-z0-9]+?)(_1|_hud)?\.flt(?:\.json)?$/i.exec(file);
    if (m) return [m[1].toLowerCase(), (m[2] || '').toLowerCase()];
    return /\.flt(?:\.json)?$/i.test(file) ? ['', 'other'] : null;
  }

  function mechName(file) {  // dfn_<mech>.zrd.json's mech, lower case; else the name without its last extension
    var m = /^(?:.*[\/\\])?dfn_([A-Za-z0-9_]+?)(?:\.zrd)?\.json$/i.exec(file);
    if (m) return m[1].toLowerCase();
    var base = file.split(/[\/\\]/).pop(), dot = base.lastIndexOf('.');
    return dot > 0 ? base.slice(0, dot) : base;
  }

  function messageNames(dll) {  // check_mech.message_names: {names} or {why}
    var pe = dll.length >= 0x40 ? (dll[0x3c] | dll[0x3d] << 8 | dll[0x3e] << 16 | dll[0x3f] << 24) >>> 0 : 0;
    if (dll.length < 0x40 || dll[0] !== 0x4d || dll[1] !== 0x5a || !(pe + 4 <= dll.length && dll[pe] === 0x50 &&
        dll[pe + 1] === 0x45 && dll[pe + 2] === 0 && dll[pe + 3] === 0)) return { why: 'it isn\'t a Windows DLL' };
    var names;
    try {
      names = W.messageNames(dll);
    } catch (e) {
      if (e instanceof RangeError) return { why: 'its names can\'t be read' };
      throw e;
    }
    if (!Object.keys(names).length) return { why: 'it has no message names (no ZLocGetID table), so it isn\'t a Mech3Msg.dll' };
    return { names: names };
  }

  // Every message name (a string starting MSG_, any case) in the reader files against the DLL's: the game looks one up
  // by its exact name, and shows the name itself where its text belongs when the DLL lacks it (zutl::localize). One
  // report per name and file, at its first line.
  function checkMessages(files, dll, out, summary) {
    var m = messageNames(dll);
    if (m.why) {
      problem(out, 'D0', 'Mech3Msg.dll', null, null,  // rule:D0
        'Mech3Msg.dll can\'t be checked: ' + m.why + '. The message names were not checked.');
      return;
    }
    var names = m.names, folded = Object.create(null);
    Object.keys(names).forEach(function (n) { if (!(n.toLowerCase() in folded)) folded[n.toLowerCase()] = n; });
    Object.keys(files).sort().forEach(function (file) {
      var kind = readerKind(file);
      if (kind === 'model' || kind === 'meta' || kind === 'interp') return;
      var root;
      try {
        root = W.parseJson(files[file]);
      } catch (e) {
        if (!(e instanceof W.JsonError)) throw e;
        return;  // the file's own check says so, where it has one
      }
      var seen = new Map();
      (function walk(node) {
        if (node.kind === 'list') node.value.forEach(walk);
        else if (node.kind === 'str' && node.value.slice(0, 4).toUpperCase() === 'MSG_') {
          summary.messages += 1;
          if (!(node.value in names)) {
            if (!seen.has(node.value)) seen.set(node.value, []);
            seen.get(node.value).push(node.line);
          }
        }
      })(root);
      seen.forEach(function (lines, name) {  // in the file's order
        var more = lines.length > 1 ? ' It is used ' + lines.length + ' times in this file.' : '';
        var near = folded[name.toLowerCase()];
        var hint = near !== undefined ? ' The DLL has ' + near + ': the game matches capitals exactly.' : '';
        problem(out, 'D3', file, lines[0], name,  // rule:D3
          name + ' isn\'t in this Mech3Msg.dll, so the game shows "' + name + '" itself where its text belongs.' +
          hint + more + ' Check against the Mech3Msg.dll you play with.', 'warning');
      });
    });
  }

  function check(files, rowsText, dll) {  // files: {file name: text}; dll: Mech3Msg.dll's bytes, or null
    var out = [], weapons = Object.create(null);
    FIELDS.weapons.forEach(function (w, i) { weapons[w.toLowerCase()] = FIELDS.techs[i]; });
    if (rowsText !== null && rowsText !== undefined) {
      W.checkRows(rowsText, out).forEach(function (row) { weapons[row.name.toLowerCase()] = row.tech; });
    }
    var summary = { mechs: 0, loadouts: 0, weapons: 0, models: 0, sets: 0, sounds: 0, groups: 0, turrets: 0,
      targets: 0, vehicles: 0, orders: 0, settings: 0, scripts: 0, messages: 0 };
    var mechs = new Map(), models = new Map(), anims = null, regions = new Map();
    Object.keys(files).sort().forEach(function (file) {
      var kind = readerKind(file);
      if (kind === 'meta') {
        var meta = null;
        try { meta = JSON.parse(files[file]); } catch (e) { if (!(e instanceof SyntaxError)) throw e; }
        if (meta !== null && typeof meta === 'object' && !Array.isArray(meta) && Array.isArray(meta.anim_def_names)) {
          anims = anims || new Set();
          meta.anim_def_names.forEach(function (a) { if (typeof a === 'string') anims.add(a); });
        }
      } else if (kind === 'region') {
        if (!regions.has(folderOf(file))) regions.set(folderOf(file), new Set());
        regions.get(folderOf(file)).add(baseOf(file).slice(0, -'.zrd.json'.length));
      }
    });
    Object.keys(files).sort().forEach(function (file) {
      var kind = readerKind(file);
      if (kind === 'meta' || kind === 'region' || kind === 'skip') return;
      if (kind === 'interp') {
        summary.scripts += new Scripts(file, out).check(files[file]);
        return;
      }
      if (kind === 'turrets') {
        var turretsRoot;
        try {
          turretsRoot = W.parseJson(files[file]);
        } catch (e) {
          if (!(e instanceof W.JsonError)) throw e;
          problem(out, 'T0', file, e.line, null,  // rule:T0
            'This isn\'t valid JSON at line ' + e.line + ', column ' + e.column + ': ' + e.what + '.');
          return;
        }
        summary.turrets += new Turrets(file, out).check(turretsRoot);
        return;
      }
      if (own(MISSION_FILES, kind)) {
        var checker = kind === 'targets' ? new Targets(file, out, anims) :
          kind === 'aiv' ? new Aiv(file, out, regions.has(folderOf(file)) ? regions.get(folderOf(file)) : null) :
            new Detail(file, out);
        var missionRoot;
        try {
          missionRoot = W.parseJson(files[file]);
        } catch (e) {
          if (!(e instanceof W.JsonError)) throw e;
          problem(out, { targets: 'O0', aiv: 'V0', detail: 'E0' }[kind], file, e.line, null,  // rule:O0
            'This isn\'t valid JSON at line ' + e.line + ', column ' + e.column + ': ' + e.what + '.');
          return;
        }
        summary[MISSION_FILES[kind]] += checker.check(missionRoot);
        if (kind === 'aiv') summary.orders += checker.orders;
        return;
      }
      var named = modelName(file);
      if (named) {
        if (named[1] !== '_hud' && named[1] !== 'other') {  // the cockpit's model, the mech lab's: not the build
          if (!models.has(named[0])) models.set(named[0], new Map());
          models.get(named[0]).set(named[1], file);
        }
        return;
      }
      if (kind === 'sounds') {
        var sounds = new Sounds(file, out), soundsRoot;
        try {
          soundsRoot = W.parseJson(files[file]);
        } catch (e) {
          if (!(e instanceof W.JsonError)) throw e;
          problem(out, 'A0', file, e.line, null,  // rule:A0
            'This isn\'t valid JSON at line ' + e.line + ', column ' + e.column + ': ' + e.what + '.');
          return;
        }
        sounds.check(soundsRoot);
        Object.keys(sounds.summary).forEach(function (k) { summary[k] += sounds.summary[k]; });
        return;
      }
      var mech = new Mech(file, mechName(file), out, weapons), rootNode;
      try {
        rootNode = W.parseJson(files[file]);
      } catch (e) {
        if (!(e instanceof W.JsonError)) throw e;
        problem(out, 'M0', file, e.line, mech.name,  // rule:M0
          'This isn\'t valid JSON at line ' + e.line + ', column ' + e.column + ': ' + e.what + '.');
        return;
      }
      mech.check(rootNode);
      mechs.set(mech.name, mech);
      summary.mechs += 1;
      var configs = gameFind(rootNode, 'configurations');
      if (isList(configs)) {
        var bodies = configs[1].value.filter(function (x, i) { return i % 2 === 1; });
        summary.loadouts += bodies.length;
        bodies.forEach(function (b) {
          var w = b.kind === 'list' ? gameFind(b, 'weapons') : null;
          if (isList(w)) summary.weapons += w[1].value.length;
        });
      }
    });
    Array.from(models.keys()).sort().forEach(function (name) {
      var trees = new Map(), kinds = models.get(name);
      Array.from(kinds.keys()).sort().forEach(function (kind) {
        var file = kinds.get(kind), tree = null;
        try {
          tree = new Tree(JSON.parse(files[file]));
        } catch (e) {
          if (!(e instanceof SyntaxError)) throw e;
        }
        if (tree === null || !tree.ok) {
          problem(out, 'L0', file, null, name,  // rule:L0
            name + ': this isn\'t a mechlib model as unzbd writes it (valid JSON with a "nodes" list), so ' +
            'it isn\'t checked.');
          return;
        }
        trees.set(kind, [tree, file]);
      });
      if (!trees.size) return;
      summary.models += 1;
      var main = trees.get('') || [null, null], low = trees.get('_1') || [null, null];
      new Model(main[1] || low[1], name, out).check(main[0], main[1], low[0], low[1], mechs.get(name) || null);
    });
    if (dll !== null && dll !== undefined) checkMessages(files, dll, out, summary);
    markStock(out);
    return { problems: out, summary: summary };
  }

  function markStock(out) {  // the game's own files raise these too: say so, so a modder knows they aren't theirs
    out.forEach(function (p) {
      var base = p.file === null ? '' : p.file.split(/[\/\\]/).pop();
      if (FIELDS.stock_notes.indexOf(p.code + ' ' + base + ' ' + p.where) >= 0) { p.stock = true; p.severity = 'note'; }
    });
  }

  var api = { check: check, FIELDS: FIELDS, wanted: wanted };
  if (typeof module !== 'undefined' && module.exports) { module.exports = api; return; }
  root.MechCheck = api;
  if (typeof document === 'undefined') return;

  // ---- the page ----

  function wanted(path) {  // the files this check reads, by name: from a zip or folder the rest are skipped
    var base = path.split(/[\/\\]/).pop();
    if (/\.txt$/i.test(base)) return 'rows';
    if (/\.dll$/i.test(base)) return 'dll';
    if (/^(dfn_.+|sounds.*|targets.*|aiv.*|detail.*|interp.*)\.json$/i.test(base) || /\.zrd\.json$/i.test(base) ||
        base === 'metadata.json') return 'reader';  // any other reader file for its message names
    var named = modelName(base);
    return named && named[1] !== '_hud' && named[1] !== 'other' ? 'model' : null;
  }

  function el(tag, cls, text) {
    var e = document.createElement(tag);
    if (cls) e.className = cls;
    if (text !== undefined) e.textContent = text;
    return e;
  }

  function start(box) {
    var entries = [], said = [], skipped = 0, busy = 0;
    box.classList.add('wcheck');
    box.textContent = '';
    var input = el('input');
    input.type = 'file';
    input.multiple = true;
    input.accept = '.zip,.json,.txt,.dll';
    input.id = 'mc-files';
    input.className = 'wc-input';
    var folder = el('input');
    folder.type = 'file';
    folder.multiple = true;
    folder.setAttribute('webkitdirectory', '');
    folder.id = 'mc-folder';
    folder.className = 'wc-input';
    var drop = el('label', 'wc-drop');
    drop.htmlFor = input.id;
    drop.appendChild(el('span', 'wc-name display', 'A mech\'s files'));
    drop.appendChild(el('span', 'wc-what', 'dfn_<mech>.zrd.json and sounds.zrd.json from reader.zbd, mech_<mech>.flt.json ' +
      'and mech_<mech>_1.flt.json from mechlib.zbd, weapon-rows.txt if you added weapons, the Mech3Msg.dll you play ' +
      'with to check the message names; or the zips unzbd wrote'));
    var status = el('span', 'wc-status', 'Drop them here, or click to choose');
    drop.appendChild(status);
    var card = el('div', 'wc-slot');
    card.appendChild(input);
    card.appendChild(folder);
    card.appendChild(drop);
    var chips = el('p', 'gc-chips');
    card.appendChild(chips);
    var pick = el('label', 'wc-btn', 'Choose a folder');
    pick.htmlFor = folder.id;
    var clear = el('button', 'wc-btn', 'Clear');
    clear.type = 'button';
    var bar = el('div', 'wc-bar');
    bar.appendChild(pick);
    bar.appendChild(clear);
    card.appendChild(bar);
    var slots = el('div', 'gc-slots');
    slots.appendChild(card);
    box.appendChild(slots);
    var results = el('div', 'wc-results');
    results.setAttribute('aria-live', 'polite');
    box.appendChild(results);
    box.appendChild(el('p', 'wc-private', 'Your files stay in your browser: nothing is uploaded or kept.'));

    clear.addEventListener('click', function () {
      input.value = ''; folder.value = ''; entries = []; said = []; skipped = 0; render();
    });
    input.addEventListener('change', function () { take(Array.prototype.map.call(input.files, function (f) { return [f.name, f]; })); });
    folder.addEventListener('change', function () {
      take(Array.prototype.map.call(folder.files, function (f) { return [f.webkitRelativePath || f.name, f]; }));
    });
    ['dragenter', 'dragover'].forEach(function (t) {
      box.addEventListener(t, function (e) { e.preventDefault(); card.classList.add('wc-over'); });
    });
    ['dragleave', 'drop'].forEach(function (t) {
      box.addEventListener(t, function () { card.classList.remove('wc-over'); });
    });
    box.addEventListener('drop', function (e) {
      e.preventDefault();
      var items = e.dataTransfer.items, roots = [];
      if (items && items.length && items[0].webkitGetAsEntry) {
        Array.prototype.forEach.call(items, function (it) { var en = it.webkitGetAsEntry(); if (en) roots.push(en); });
        busy++;
        render();
        Promise.all(roots.map(function (en) { return walk(en, ''); })).then(function (lists) {
          busy--;
          take([].concat.apply([], lists));
        }, function () { busy--; said.push('Couldn\'t read that folder'); render(); });
      } else {
        take(Array.prototype.map.call(e.dataTransfer.files, function (f) { return [f.name, f]; }));
      }
    });

    function walk(en, at) {  // a promise of [path, File] for each file under a dropped entry
      if (en.isFile) return new Promise(function (ok, no) { en.file(function (f) { ok([[at + en.name, f]]); }, no); });
      var reader = en.createReader(), all = [];
      return new Promise(function (ok, no) {
        (function more() {
          reader.readEntries(function (got) {
            if (!got.length) {
              Promise.all(all.map(function (c) { return walk(c, at + en.name + '/'); }))
                .then(function (lists) { ok([].concat.apply([], lists)); }, no);
              return;
            }
            all = all.concat(Array.prototype.slice.call(got));
            more();
          }, no);
        })();
      });
    }

    function keep(list) {  // [path, text] pairs this check reads; the count of the rest
      return list.filter(function (p) {
        if (wanted(p[0])) return true;
        skipped++;
        return false;
      });
    }

    function take(list) {
      list = list.filter(function (p) {
        if (/\.zip$/i.test(p[0]) || wanted(p[0])) return true;
        skipped++;
        return false;
      });
      if (!list.length) { render(); return; }
      busy++;
      render();
      Promise.all(list.map(function (p) {
        return p[1].arrayBuffer().then(function (buf) {
          var bytes = new Uint8Array(buf);
          if (/\.zip$/i.test(p[0])) {
            if (!root.GamezCheck) { said.push(p[1].name + ': zips need gamez-check.js on the page'); return []; }
            return root.GamezCheck.readZip(bytes, p[0] + '/').then(function (r) {
              if (r.why) said.push(p[1].name + ': ' + r.why);
              return keep(r.entries);
            });
          }
          if (wanted(p[0]) === 'dll') return [[p[0], bytes]];
          return [[p[0], new TextDecoder('utf-8').decode(bytes)]];
        }, function () { said.push('Couldn\'t read ' + p[1].name); return []; });
      })).then(function (lists) {
        lists.forEach(function (l) { entries = entries.concat(l); });
        busy--;
        render();
      });
    }

    var run = 0;
    function render() {
      var files = Object.create(null), rows = null, dlls = [], kinds = { reader: 0, model: 0, rows: 0, dll: 0 };
      entries.forEach(function (p) {
        var kind = wanted(p[0]);
        kinds[kind]++;
        if (kind === 'rows') rows = (rows === null ? '' : rows + '\n') + p[1];
        else if (kind === 'dll') dlls.push(p);
        else files[p[0]] = p[1];
      });
      // One DLL: the one named Mech3Msg.dll when there are several (a game folder holds others), else the last given.
      var dll = dlls.filter(function (p) { return /^mech3msg\.dll$/i.test(p[0].split(/[\/\\]/).pop()); }).pop() ||
        dlls[dlls.length - 1] || null;
      chips.textContent = '';
      [['reader', 'reader files'], ['model', 'models'], ['rows', 'weapon rows'], ['dll', 'Mech3Msg.dll']].forEach(function (k) {
        chips.appendChild(el('span', kinds[k[0]] ? 'gc-chip gc-on' : 'gc-chip', k[1] + ' (' + kinds[k[0]] + ')'));
      });
      card.classList.toggle('wc-has', entries.length > 0);
      results.textContent = '';
      if (busy) { results.appendChild(el('p', 'wc-hint', 'Reading…')); return; }
      var tell = said.slice();
      if (skipped) tell.push(skipped + ' ' + plural(skipped, 'file', 'files') + ' this check doesn\'t read, skipped');
      if (dlls.length > 1) tell.push(dlls.length + ' DLLs given: the names are checked against ' + dll[0]);
      status.textContent = tell.length ? tell.join('; ') : entries.length ? 'Add more, or Clear to start again' :
        'Drop them here, or click to choose';
      if (!Object.keys(files).length) {
        results.appendChild(el('p', 'wc-hint', 'Give it a mech\'s files and the problems show here.'));
        return;
      }
      var mine = ++run, t0 = Date.now();
      results.appendChild(el('p', 'wc-hint', 'Checking…'));
      setTimeout(function () {
        if (mine !== run) return;
        var r;
        try {
          r = check(files, rows, dll && dll[1]);
        } catch (e) {
          results.textContent = '';
          results.appendChild(el('p', 'wc-hint', 'The check stopped: ' + e.message));
          return;
        }
        show(r, files, dll, Date.now() - t0);
      }, 30);
    }

    // What in the given files is already changed from the game's (stock-diff.js, when it is on the page): each reader
    // file (.zrd.json) by its contents, and Mech3Msg.dll.
    function stockGroups(files, dll) {
      var sd = root.StockDiff;
      if (!sd) return [];
      var zrds = Object.keys(files).filter(function (f) { return /\.zrd\.json$/i.test(f); });
      var out = sd.fileGroups(zrds.map(function (f) { return sd.zrdFile(f, files[f]); }));
      if (dll) {
        var v = sd.dll(dll[1]);
        out.push({ head: 'Mech3Msg.dll is ' + (v ? 'the ' + v + ' game\'s own.' : 'not the 1.0 or 1.2 game\'s own (changed, or another language\'s).'), items: [] });
      }
      var other = Object.keys(files).length - zrds.length;
      if (out.length && other) out.push({ head: 'Models, scripts and anim metadata aren\'t compared with the game\'s yet (' + other + ' ' + plural(other, 'file', 'files') + ').', items: [] });
      return out;
    }

    function item(p) {
      var li = el('li', 'wc-p wc-' + p.severity);
      var head = el('div', 'wc-head');
      head.appendChild(el('span', 'wc-badge', p.severity === 'error' ? 'problem' : p.severity));
      if (p.line !== null) head.appendChild(el('span', 'wc-where', p.file + ' line ' + p.line));
      if (p.where) head.appendChild(el('span', 'wc-weapon', p.where));
      if (p.stock) head.appendChild(el('span', 'wc-stock', 'also in the stock game'));
      li.appendChild(head);
      li.appendChild(el('p', 'wc-text', p.text));
      return li;
    }

    function count(ps, sev) { return ps.filter(function (p) { return p.severity === sev; }).length; }

    function show(r, files, dll, ms) {
      results.textContent = '';
      var ps = r.problems, errors = count(ps, 'error'), warnings = count(ps, 'warning');
      var sum = el('div', 'wc-summary ' + (errors ? 'wc-bad' : 'wc-good'));
      var head = [];
      if (errors) head.push(errors + ' ' + plural(errors, 'problem', 'problems'));
      if (warnings) head.push(warnings + ' ' + plural(warnings, 'warning', 'warnings'));
      sum.appendChild(el('strong', 'display', head.length ? head.join(', ') : 'No problems found'));
      var parts = [];
      ['mechs', 'loadouts', 'weapons', 'models', 'sets', 'sounds', 'groups', 'turrets', 'targets', 'vehicles', 'orders',
        'settings', 'scripts', 'messages'].forEach(function (k) {
        var what = k === 'messages' ? ['message name', 'message names'] : [k.slice(0, -1), k];
        if (r.summary[k]) parts.push(r.summary[k] + ' ' + plural(r.summary[k], what[0], what[1]));
      });
      sum.appendChild(el('span', '', parts.join(', ') + ' · checked in ' + (ms / 1000).toFixed(1) + ' s'));
      results.appendChild(sum);
      var already = stockGroups(files, dll);
      if (already.length) results.appendChild(root.StockDiff.panel(already));
      var order = [];
      ps.forEach(function (p) { if (order.indexOf(p.file) < 0) order.push(p.file); });
      var rank = { error: 0, warning: 1, note: 2 };
      order.forEach(function (f) {
        var sec = el('section', 'wc-group');
        sec.appendChild(el('h3', 'display', f === null ? 'weapon-rows.txt' : f));
        var ul = el('ul', 'wc-list');
        ps.filter(function (p) { return p.file === f; })
          .sort(function (a, b) { return rank[a.severity] - rank[b.severity]; })
          .forEach(function (p) { ul.appendChild(item(p)); });
        sec.appendChild(ul);
        results.appendChild(sec);
      });
      var names = Object.keys(files), notes = [];
      var dfns = names.filter(function (f) { return /dfn_[^\/\\]*$/i.test(f); });
      var models = names.filter(function (f) { return modelName(f); });
      if (dfns.length && !models.length) notes.push('No mech_<mech>.flt.json was given (from mechlib.zbd), so the firepoints weren\'t checked against the model.');
      if (models.length && !dfns.length) notes.push('No dfn_<mech>.zrd.json was given, so the model\'s firepoints weren\'t checked.');
      if (!dll) notes.push('Add the Mech3Msg.dll you play with to check every message name (MSG_...) against it.');
      notes.push('Not checked here: the skins, and whether each sound\'s file is in the sound archives.');
      var ul2 = el('ul', 'wc-notes');
      notes.forEach(function (t) { ul2.appendChild(el('li', '', t)); });
      results.appendChild(ul2);
    }
    render();
  }

  function boot() {
    var box = document.getElementById('mech-check');
    if (box) start(box);
  }
  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', boot);
  else boot();
})(typeof self !== 'undefined' ? self : this);
