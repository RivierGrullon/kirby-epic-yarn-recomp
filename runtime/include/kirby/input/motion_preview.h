// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "kirby/input/motion_device.h"

namespace Kirby {
struct MotionPreview {
    MotionPreview() = default;
    ~MotionPreview() { Close(); }
    MotionPreview(const MotionPreview&) = delete;
    MotionPreview& operator=(const MotionPreview&) = delete;
    SDL_Gamepad* pad = nullptr;
    Kirby::MotionDevice device;
    Uint64 lastTick = 0;
    std::string message;
    void Close() {
        if (pad) SDL_CloseGamepad(pad);
        pad = nullptr; device = {}; lastTick = 0;
    }
    void Select(SDL_JoystickID id) {
        Close();
        if (id) pad = SDL_OpenGamepad(id);
        message.clear();
    }
    void Update(const Kirby::MotionSettings& settings, float dt, MotionBindings bound = {}) {
        device.Update(pad, settings, dt, true, bound, true);
    }
    float TiltDegrees(const Kirby::MotionSettings& settings) const {
        const auto tilt = device.Tilt(settings);
        return std::atan2(-tilt[2], -tilt[1]) * 57.29578f;
    }
};
}
