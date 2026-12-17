// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "kirby/input/motion.h"

namespace Kirby::Osd {
enum class MotionRow {
    Controller,
    Tilt,
    InvertTilt,
    TiltGain,
    Pointer,
    Sensitivity,
    InvertX,
    InvertY,
    GyroDeadzone,
    StickDeadzone,
    Keyboard,
    Calibrate,
    Recenter,
    Reset,
    Count
};
// Edits only the draft. Controller/preview actions are handled by MotionSession.
bool ChangeMotionSetting(MotionSettings &settings, MotionRow row, int direction);
} // namespace Kirby::Osd
