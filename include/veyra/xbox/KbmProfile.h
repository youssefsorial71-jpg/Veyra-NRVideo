// SPDX-License-Identifier: GPL-3.0-only
// Keyboard-and-mouse profile files for Xbox streaming (config/xbox-kbm/*.json). Format:
//
// {
//   "format": "veyra-xbox-kbm", "version": 1, "name": "GTA 6",
//   "mouse":    { "sensitivityX": 1.0, "sensitivityY": 1.0, "countsPerSecondAtFull": 4000, "curve": 1.0,
//                 "antiDeadzone": 0.18, "outerLimit": 1.0, "minimumSpeed": 0, "windowMs": 8, "invertY": false },
//   "keyboard": { "walkScale": 0.5, "lastPressedWins": true, "wheelPulseMs": 60 },
//   "layers": [
//     { "name": "On foot", "bindings": { "W": "LeftStickUp", "CapsLock": "ToggleLayer:Vehicle" } },
//     { "name": "Vehicle", "bindings": { "W": "RT", "MouseLeft": ["RB", "Y"], "F1": "SetLayer:On foot" },
//       "labels": { "RT": "Accelerate" } }
//   ]
// }
//
// Layer 0 is always active; a higher active layer overrides only the inputs it binds ("None" binds an
// input to nothing, hiding the lower binding). ToggleLayer:<layer> flips a layer, HoldLayer:<layer>
// applies it while held, SetLayer:<layer> switches to exactly that one (SetLayer:<base> to none). Keys whose
// name starts with "_" are comments. Every setting is optional (defaults: KbmMapper.h).
#pragma once
#include <string>
#include <vector>

#include "veyra/xbox/KbmMapper.h"

namespace veyra::xbox::kbm {

struct ProfileLoad {
    bool ok = false;
    Profile profile;
    std::string error;                   // why it failed (first problem found)
    std::vector<std::string> warnings;   // ignored settings, values clamped into range
};

ProfileLoad parseProfile(const std::string& jsonText);
std::string profileToJson(const Profile& profile);   // the same format, for saving

} // namespace veyra::xbox::kbm
