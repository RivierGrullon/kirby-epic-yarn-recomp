// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "kirby/input/motion.h"
#include <SDL3/SDL_gamepad.h>

namespace Kirby {
struct ControlBindings;
// Exclude controls already assigned to game actions from automatic motion mappings.
struct MotionBindings {
    bool triggers = false, shoulders = false, stickX = false, stickY = false;
    static MotionBindings From(const ControlBindings& controls);
};
// Samples a borrowed SDL handle. The caller owns device lifetime and input focus.
struct MotionDevice {
    SDL_JoystickID id = 0;
    std::string identity;
    MotionState state;
    bool gyroAvailable = false, accelAvailable = false;
    bool gyroRead = false, accelRead = false;
    bool recenterDown = false;
    TiltSource tiltSource = TiltSource::Disabled;
    PointerSource pointerSource = PointerSource::Mouse;
    float simulatedTilt = 0;
    void Update(SDL_Gamepad* pad, const MotionSettings& settings, float dt, bool active,
                MotionBindings bound = {}, bool preview = false);
    MotionVector Tilt(const MotionSettings& settings) const;
};
void ConfigureMotion(const MotionSettings& settings, MotionBindings bound = {});
void UpdateControllerMotion();
}
