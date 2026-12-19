// SPDX-License-Identifier: GPL-3.0-only
#include "motion_session.h"
#include <SDL3/SDL.h>
#include <algorithm>

namespace Kirby::Osd {
void MotionSession::CancelCalibration() {
    if (status_ == CalibrationStatus::Running)
        status_ = CalibrationStatus::Canceled;
    preview.device.state.calibrating = false;
}
void MotionSession::Suspend() {
    CancelCalibration();
    preview.Close();
}
void MotionSession::Reset() {
    Suspend();
    status_ = CalibrationStatus::Idle;
    completed_ = false;
}
void MotionSession::SelectNext(int direction) {
    if (controllers_.empty())
        return;
    const auto found = std::ranges::find(controllers_, selected_, &MotionController::id);
    const int index = found == controllers_.end() ? 0 : int(found - controllers_.begin());
    const int count = int(controllers_.size());
    const auto next = controllers_[(index + (direction < 0 ? -1 : 1) + count) % count].id;
    Select(next);
}
void MotionSession::Select(SDL_JoystickID id) {
    if (id != selected_ && std::ranges::find(controllers_, id, &MotionController::id) != controllers_.end()) {
        Suspend();
        selected_ = id;
        if (status_ == CalibrationStatus::Complete)
            status_ = CalibrationStatus::Idle;
    }
}
bool MotionSession::Calibrate() {
    if (!CanCalibrate())
        return false;
    preview.device.state.Calibrate();
    status_ = CalibrationStatus::Running;
    completed_ = false;
    return true;
}
void MotionSession::Tick(MotionSettings &draft, bool active, uint64_t now, MotionBindings bound) {
    if (!active) {
        Suspend();
        return;
    }
    controllers_.clear();
    int count = 0;
    auto *ids = SDL_GetGamepads(&count);
    for (int i = 0; i < count; ++i) {
        const char *name = SDL_GetGamepadNameForID(ids[i]);
        controllers_.push_back({ids[i], name ? name : "Controller"});
    }
    SDL_free(ids);
    if (std::ranges::find(controllers_, selected_, &MotionController::id) == controllers_.end()) {
        Suspend();
        selected_ = controllers_.empty() ? 0 : controllers_.front().id;
    }
    if (!selected_)
        return;
    if (!preview.pad || SDL_GetGamepadID(preview.pad) != selected_)
        preview.Select(selected_);
    const float dt = preview.lastTick && now > preview.lastTick ? float(now - preview.lastTick) / 1.e9f : 0;
    preview.lastTick = now;
    preview.Update(draft, dt, bound);
    if (status_ != CalibrationStatus::Running)
        return;
    const auto &state = preview.device.state;
    if (!CanCalibrate()) {
        CancelCalibration();
        return;
    }
    if (!state.calibrating) {
        // A previously calibrated controller may still have calibrated=true after
        // cancellation. Require the completed sample window, not just that flag.
        if (state.calibrated && state.calibrationSeconds >= 2.f && state.calibrationSamples >= 50) {
            draft.calibrationDevice = preview.device.identity;
            draft.bias = state.bias;
            status_ = CalibrationStatus::Complete;
            completed_ = true;
        } else
            status_ = CalibrationStatus::Canceled;
    }
}
} // namespace Kirby::Osd
