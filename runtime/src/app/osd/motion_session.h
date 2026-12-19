// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "kirby/input/motion_preview.h"
#include <utility>
#include <vector>

namespace Kirby::Osd {
struct MotionController {
    SDL_JoystickID id;
    std::string name;
};
enum class CalibrationStatus { Idle, Running, Complete, Canceled };
// Owns a separate SDL reference and preview state. Never writes live game motion.
class MotionSession {
  public:
    void Tick(MotionSettings &draft, bool active, uint64_t now, MotionBindings bound = {});
    void Suspend();
    void SelectNext(int direction);
    void Select(SDL_JoystickID id);
    bool Calibrate();
    void CancelCalibration();
    void Reset();
    void Recenter() { preview.device.state.Recenter(); }
    bool CanCalibrate() const { return preview.pad && preview.device.gyroRead && preview.device.accelRead; }
    bool TakeCompleted() { return std::exchange(completed_, false); }
    const std::vector<MotionController> &Controllers() const { return controllers_; }
    SDL_JoystickID Selected() const { return selected_; }
    CalibrationStatus Status() const { return status_; }
    MotionPreview preview;

  private:
    std::vector<MotionController> controllers_;
    SDL_JoystickID selected_ = 0;
    CalibrationStatus status_ = CalibrationStatus::Idle;
    bool completed_ = false;
};
} // namespace Kirby::Osd
