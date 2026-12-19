// SPDX-License-Identifier: GPL-3.0-only
#include "motion_settings.h"

namespace Kirby::Osd {
bool ChangeMotionSetting(MotionSettings &s, MotionRow row, int direction) {
    const auto before = s;
    const int step = direction < 0 ? -1 : 1;
    const auto adjust = [&](float &value, float quantum, float low, float high) {
        // Round to the same grid as the launcher; repeated edits cannot accumulate drift.
        value = std::clamp((std::round(value / quantum) + step) * quantum, low, high);
    };
    switch (row) {
    case MotionRow::Tilt:
        s.tilt = static_cast<TiltSource>((int(s.tilt) + step + TiltSourceNames.size()) % TiltSourceNames.size());
        break;
    case MotionRow::InvertTilt:
        s.invertTilt = !s.invertTilt;
        break;
    case MotionRow::TiltGain:
        adjust(s.tiltGain, .05f, .25f, 3.f);
        break;
    case MotionRow::Pointer:
        s.pointer = static_cast<PointerSource>((int(s.pointer) + step + PointerSourceNames.size()) % PointerSourceNames.size());
        break;
    case MotionRow::Sensitivity:
        adjust(s.sensitivity, .1f, .1f, 5.f);
        break;
    case MotionRow::InvertX:
        s.invertX = !s.invertX;
        break;
    case MotionRow::InvertY:
        s.invertY = !s.invertY;
        break;
    case MotionRow::GyroDeadzone:
        adjust(s.deadzone, .001f, 0, .1f);
        break;
    case MotionRow::StickDeadzone:
        adjust(s.stickDeadzone, .01f, 0, .9f);
        break;
    case MotionRow::Keyboard:
        s.keyboard = !s.keyboard;
        break;
    default:
        return false;
    }
    ValidateMotionSettings(s);
    return s != before;
}
} // namespace Kirby::Osd
