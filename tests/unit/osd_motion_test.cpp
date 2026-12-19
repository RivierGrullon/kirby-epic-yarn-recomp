// SPDX-License-Identifier: GPL-3.0-only
#include "filesystem_fixture.h"
#include "kirby/settings.h"
#include "motion_session.h"
#include "motion_settings.h"
#include <SDL3/SDL.h>
#include <iostream>
#include <stdexcept>

namespace {
void Check(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}
bool Near(float a, float b) { return std::abs(a - b) < .0001f; }
} // namespace
int main() {
    using namespace Kirby;
    using namespace Kirby::Osd;
    MotionSettings live, draft = live;
    for (int row = 1; row < int(MotionRow::Calibrate); ++row) {
        for (int direction : {1, -1})
            for (int i = 0; i < 210; ++i) {
                ChangeMotionSetting(draft, static_cast<MotionRow>(row), direction);
                ValidateMotionSettings(draft);
            }
    }
    Check(live == MotionSettings{}, "Editing the OSD draft changed live settings");
    Check(Near(draft.tiltGain, .25f) && Near(draft.sensitivity, .1f) && draft.deadzone == 0 && draft.stickDeadzone == 0,
          "Motion sliders did not clamp to their lower bounds");
    for (int i = 0; i < 200; ++i)
        ChangeMotionSetting(draft, MotionRow::GyroDeadzone, 1);
    Check(Near(draft.deadzone, .1f), "Gyro deadzone did not clamp at the launcher maximum");
    ChangeMotionSetting(draft, MotionRow::GyroDeadzone, -1);
    Check(Near(draft.deadzone, .099f), "Gyro deadzone step differs from the launcher");
    draft = {};
    draft.pointer = PointerSource::Mouse;
    ChangeMotionSetting(draft, MotionRow::Pointer, -1);
    Check(draft.pointer == PointerSource::Auto, "Pointer selector did not wrap backwards");
    ChangeMotionSetting(draft, MotionRow::Pointer, 1);
    Check(draft.pointer == PointerSource::Mouse, "Pointer selector did not wrap forwards");
    ChangeMotionSetting(draft, MotionRow::Tilt, -1);
    Check(draft.tilt == TiltSource::Disabled, "Tilt selector did not wrap backwards");
    ChangeMotionSetting(draft, MotionRow::Tilt, 1);
    Check(draft.tilt == TiltSource::Auto, "Tilt selector did not wrap forwards");

    Check(SDL_Init(SDL_INIT_GAMEPAD), SDL_GetError());
    {
        MotionSession session;
        uint64_t now = 1000000000;
        Check(!session.CanCalibrate() && !session.Calibrate(), "Calibration allowed without sensors");
        SDL_VirtualJoystickSensorDesc sensors[]{{SDL_SENSOR_GYRO, 200}, {SDL_SENSOR_ACCEL, 200}};
        SDL_VirtualJoystickDesc desc{};
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.name = "OSD motion fixture";
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
        desc.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
        desc.nsensors = 2;
        desc.sensors = sensors;
        const auto id = SDL_AttachVirtualJoystick(&desc);
        Check(id, SDL_GetError());
        auto *pad = SDL_OpenGamepad(id);
        Check(pad, SDL_GetError());
        auto *joystick = SDL_GetGamepadJoystick(pad);
        draft = {};
        const auto tick = [&](bool active = true, float yaw = -.03f) {
            const float gyro[]{.02f, yaw, 0}, accel[]{0, 9.80665f, 0};
            Check(SDL_SendJoystickVirtualSensorData(joystick, SDL_SENSOR_GYRO, SDL_GetTicksNS(), gyro, 3),
                  SDL_GetError());
            Check(SDL_SendJoystickVirtualSensorData(joystick, SDL_SENSOR_ACCEL, SDL_GetTicksNS(), accel, 3),
                  SDL_GetError());
            SDL_UpdateGamepads();
            now += 10000000;
            session.Tick(draft, active, now);
        };
        tick();
        session.Select(id);
        tick();
        tick();
        Check(session.Selected() == id && session.CanCalibrate(),
              "Newly connected motion controller was not previewed");
        Check(session.Calibrate(), "Could not start sensor calibration");
        for (int i = 0; i < 100; ++i)
            tick();
        tick(false);
        Check(session.Status() == CalibrationStatus::Canceled && draft.calibrationDevice.empty() &&
                  !session.TakeCompleted(),
              "Focus loss saved a partial calibration");
        tick();
        tick();
        Check(session.Calibrate(), "Could not restart calibration after focus loss");
        for (int i = 0; i < 100; ++i)
            tick();
        tick(true, .8f);
        Check(session.preview.device.state.calibrationSeconds == 0, "Movement did not restart OSD calibration");
        for (int i = 0; i < 210; ++i)
            tick();
        Check(session.Status() == CalibrationStatus::Complete && session.TakeCompleted() && !session.TakeCompleted(),
              "Completed calibration was not published exactly once");
        Check(draft.calibrationDevice == session.preview.device.identity && Near(draft.bias[1], -.03f),
              "Calibration did not update the draft device GUID and bias");
        const auto calibrated = draft;
        Check(session.Calibrate(), "Could not recalibrate an already calibrated controller");
        for (int i = 0; i < 20; ++i)
            tick();
        session.Suspend();
        Check(draft == calibrated && !session.TakeCompleted(), "Leaving motion page replaced the saved calibration");
        tick();
        tick();
        Check(session.Calibrate(), "Could not calibrate after reopening motion page");
        desc.nsensors = 0;
        desc.sensors = nullptr;
        const auto second = SDL_AttachVirtualJoystick(&desc);
        Check(second, SDL_GetError());
        tick();
        session.Select(second);
        tick();
        Check(session.Selected() == second && session.Status() == CalibrationStatus::Canceled && draft == calibrated,
              "Switching preview controller saved an interrupted calibration");
        Check(!session.CanCalibrate() && session.preview.device.tiltSource == TiltSource::Triggers &&
                  session.preview.device.pointerSource == PointerSource::RightStick,
              "Sensorless OSD preview did not select trigger tilt and stick pointing");
        auto *plain = SDL_GetGamepadJoystick(session.preview.pad);
        Check(SDL_SetJoystickVirtualAxis(plain, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768), SDL_GetError());
        Check(SDL_SetJoystickVirtualAxis(plain, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767), SDL_GetError());
        for (int i = 0; i < 30; ++i) tick();
        Check(session.preview.TiltDegrees(draft) > 49.f, "OSD preview did not show trigger tilt");
        ChangeMotionSetting(draft, MotionRow::Tilt, 1);
        tick();
        Check(Near(session.preview.TiltDegrees(draft), 0), "Old trigger angle survived source change");
        ChangeMotionSetting(draft, MotionRow::Tilt, -1);
        SDL_DetachVirtualJoystick(second);
        tick();
        session.Select(id);
        tick();
        Check(session.Selected() == id, "Disconnect did not select the remaining controller");
        tick();
        Check(session.Calibrate(), "Original controller did not recover after hotplug");
        SDL_CloseGamepad(pad);
        SDL_DetachVirtualJoystick(id);
        SDL_UpdateGamepads();
        now += 10000000;
        session.Tick(draft, true, now);
        Check(session.Selected() != id && session.Status() == CalibrationStatus::Canceled && draft == calibrated,
              "Unplugging the controller saved a partial calibration");

        const auto directory = TestDirectory("kirby-osd-motion-");
        const auto file = directory / "settings.toml";
        Settings baseline;
        baseline.masterVolume = 41;
        baseline.controls.keyboard[4] = "J";
        SaveSettings(file, baseline);
        baseline = LoadSettings(file);
        auto edited = baseline;
        edited.motion = calibrated;
        edited.motion.tilt = TiltSource::Triggers;
        edited.motion.invertTilt = true;
        edited.motion.tiltGain = 2.25f;
        edited.motion.pointer = PointerSource::RightStick;
        edited.motion.sensitivity = 3.2f;
        edited.motion.invertX = true;
        edited.motion.invertY = true;
        edited.motion.deadzone = .023f;
        edited.motion.stickDeadzone = .31f;
        edited.motion.keyboard = false;
        const auto saved = SaveSettingsEdits(file, baseline, edited);
        Check(saved.motion == edited.motion && LoadSettings(file).motion == edited.motion,
              "OSD motion settings did not round-trip through shared launcher settings");
        Check(saved.masterVolume == 41 && saved.controls == baseline.controls,
              "Motion save replaced unrelated preferences");
        session.Reset();
        edited.motion = {};
        SaveSettingsEdits(file, saved, edited);
        Check(LoadSettings(file).motion == MotionSettings{},
              "Reset motion did not clear calibration in shared settings");
        std::filesystem::remove_all(directory);
    }
    SDL_Quit();
    std::cout << "OSD motion bounds, preview isolation, calibration lifecycle, hotplug and persistence passed\n";
}
