// SPDX-License-Identifier: GPL-3.0-only
#include "kirby/input/motion_device.h"
#include "kirby/input/bindings.h"
#include "motion_preview.h"
#include <SDL3/SDL.h>
#include <iostream>
#include <limits>
#include <stdexcept>

void Check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
bool Near(float a, float b) { return std::abs(a - b) < .001f; }
int main() {
    using namespace Kirby;
    MotionSettings settings;
    auto tilt = SidewaysAcceleration({9.80665f, 0, 0}, 1, false);
    Check(Near(tilt[0], 0) && Near(tilt[1], 0) && Near(tilt[2], -1), "Sideways gravity axes are incorrect");
    Check(Near(SidewaysAcceleration({9.80665f, 0, 0}, 1, true)[2], 1), "Tilt inversion failed");
    MotionState a, b;
    for (int i = 0; i < 100; ++i) a.Sample({.1f, -.2f, 0}, {0, 9.80665f, 0}, .01f, settings, true);
    for (int i = 0; i < 50; ++i) b.Sample({.1f, -.2f, 0}, {0, 9.80665f, 0}, .02f, settings, true);
    Check(Near(a.x, -.3f) && Near(a.x, b.x) && Near(a.y, .15f), "Gyro integration depends on polling rate");
    a.Sample({10, 10, 0}, {0, 9.80665f, 0}, 1.f, settings, true);
    a.Sample({NAN, 1, 0}, {0, 9.80665f, 0}, .01f, settings, true);
    Check(Near(a.x, -.3f), "Stall or invalid sensor sample moved pointer");
    settings.invertX = settings.invertY = true;
    a.Recenter(); a.Sample({.1f, -.2f, 0}, {0, 9.80665f, 0}, .1f, settings, true);
    Check(a.x > 0 && a.y < 0, "Pointer inversion failed");
    a.Calibrate();
    for (int i = 0; i < 100; ++i) a.Sample({.02f, -.03f, 0}, {0, 9.80665f, 0}, .01f, settings, true);
    a.Sample({1, 0, 0}, {0, 9.80665f, 0}, .01f, settings, true);
    Check(a.calibrationSeconds == 0, "Movement did not restart calibration");
    for (int i = 0; i < 210; ++i) a.Sample({.02f, -.03f, 0}, {0, 9.80665f, 0}, .01f, settings, true);
    Check(a.calibrated && !a.calibrating && Near(a.bias[1], -.03f), "Stationary gyro bias was not calibrated");
    a.Sample({.02f, -.03f, 0}, {0, 9.80665f, 0}, .01f, settings, true);
    Check(a.x == 0 && a.y == 0, "Calibrated stationary gyro drifted");

    Check(SDL_Init(SDL_INIT_GAMEPAD), SDL_GetError());
    SDL_VirtualJoystickSensorDesc sensors[]{{SDL_SENSOR_GYRO, 200}, {SDL_SENSOR_ACCEL, 200}};
    SDL_VirtualJoystickDesc desc{}; SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD; desc.name = "Kirby synthetic motion test";
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT; desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
    desc.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
    desc.nsensors = 2; desc.sensors = sensors;
    const auto id = SDL_AttachVirtualJoystick(&desc);
    Check(id != 0, SDL_GetError());
    auto* pad = SDL_OpenGamepad(id); Check(pad != nullptr, SDL_GetError());
    auto* joystick = SDL_GetGamepadJoystick(pad);
    MotionDevice device;
    settings = {};
    device.Update(pad, settings, .01f, true);
    const float gyro[]{0, -.5f, 0}, accel[]{9.80665f, 0, 0};
    const auto sample = [&] {
        Check(SDL_SendJoystickVirtualSensorData(joystick, SDL_SENSOR_GYRO, SDL_GetTicksNS(), gyro, 3), SDL_GetError());
        Check(SDL_SendJoystickVirtualSensorData(joystick, SDL_SENSOR_ACCEL, SDL_GetTicksNS(), accel, 3), SDL_GetError());
        SDL_UpdateGamepads();
        device.Update(pad, settings, .01f, true);
    };
    for (int i = 0; i < 50; ++i) sample();
    Check(device.gyroRead && device.accelRead && device.state.x < -.3f && device.Tilt(settings)[2] < -.99f,
          "Virtual SDL sensors did not reach motion output");
    const float x = device.state.x;
    device.Update(pad, settings, .05f, false);
    Check(device.state.x == x, "Inactive device integrated gyro");
    Launcher::MotionPreview preview;
    preview.Select(id);
    for (auto pointer : {PointerSource::Mouse, PointerSource::Disabled, PointerSource::Gyro}) {
        settings.pointer = pointer;
        device.state.Recenter();
        preview.device.state.Recenter();
        for (int i = 0; i < 50; ++i) {
            sample();
            preview.Update(settings, .01f);
        }
        Check(preview.device.state.x < -.3f && preview.TiltDegrees(settings) > 89.f,
              "Live gyro or tilt preview stopped in the selected pointer mode");
        Check(settings.pointer == pointer && (pointer == PointerSource::Gyro || device.state.x == 0),
              "Preview changed the in-game pointer mode or motion");
    }
    preview.Close();
    settings.tilt = TiltSource::Disabled;
    Check(device.Tilt(settings) == MotionVector{0, -1, 0}, "Disabled tilt leaked sensor input");
    settings.calibrationDevice = device.identity; settings.bias = {.01f, -.02f, 0};
    device.Update(nullptr, settings, .01f, true);
    Check(!device.gyroRead && !device.accelRead && device.state.x == 0, "Disconnect retained motion state");
    device.Update(pad, settings, .01f, true);
    Check(device.state.calibrated && device.state.bias == settings.bias, "Matching controller calibration not restored");
    device.Update(nullptr, settings, .01f, true);
    settings.calibrationDevice = "00000000000000000000000000000000";
    device.Update(pad, settings, .01f, true);
    Check(!device.state.calibrated, "Calibration applied to unrelated controller");
    settings.pointer = PointerSource::RightStick;
    Check(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHTX, 32767), SDL_GetError());
    SDL_UpdateGamepads(); device.Update(pad, settings, .05f, true);
    Check(device.state.x > 0, "Right-stick pointer did not move");
    Check(SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_RIGHT_STICK, true), SDL_GetError());
    SDL_UpdateGamepads(); device.Update(pad, settings, .01f, true);
    Check(device.state.x == 0, "Right-stick click did not recenter");
    SDL_CloseGamepad(pad); SDL_DetachVirtualJoystick(id);

    desc.nsensors = 0;
    desc.sensors = nullptr;
    const auto plain = SDL_AttachVirtualJoystick(&desc);
    Check(plain != 0, SDL_GetError());
    preview.Select(plain);
    Check(preview.pad, SDL_GetError());
    joystick = SDL_GetGamepadJoystick(preview.pad);
    settings = {};
    const auto axis = [&](SDL_GamepadAxis a, Sint16 value) {
        Check(SDL_SetJoystickVirtualAxis(joystick, a, value), SDL_GetError());
        SDL_UpdateGamepads();
    };
    const auto settle = [&](MotionBindings bound = {}) {
        for (int i = 0; i < 40; ++i) preview.Update(settings, .05f, bound);
        return preview.TiltDegrees(settings);
    };
    axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768);
    axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0); // Virtual triggers span -32768 to 32767.
    Check(std::abs(settle() - 25.f) < .01f && preview.device.tiltSource == TiltSource::Triggers &&
          preview.device.pointerSource == PointerSource::RightStick, "Automatic trigger tilt or pointer failed");
    settings.invertTilt = true;
    settings.tiltGain = 2;
    Check(std::abs(settle() + 50.f) < .01f, "Trigger sensitivity or inversion failed");
    axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 0);
    Check(Near(settle(), 0), "Matching triggers did not cancel");
    settings = {};
    axis(SDL_GAMEPAD_AXIS_RIGHTY, -32768);
    ControlBindings bindings;
    bindings.gamepad[0] = "left_trigger";
    Check(Near(settle(MotionBindings::From(bindings)), -50.f) && preview.device.pointerSource == PointerSource::Mouse,
          "Auto reused a bound trigger or used the tilt stick for the pointer");
    settings.tilt = TiltSource::RightStickX;
    settings.pointer = PointerSource::RightStick;
    axis(SDL_GAMEPAD_AXIS_RIGHTX, 3000);
    Check(Near(settle(), 0) && preview.device.pointerSource == PointerSource::Mouse, "Stick conflict or deadzone");
    axis(SDL_GAMEPAD_AXIS_RIGHTX, 32767);
    Check(Near(settle(), 50.f), "Horizontal tilt axis failed");
    settings.tilt = TiltSource::Sensor;
    Check(Near(settle(), 0), "Missing accelerometer leaked simulated tilt");
    settings.tilt = TiltSource::Auto;
    Check(SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true), SDL_GetError());
    SDL_UpdateGamepads();
    const auto reserved = MotionBindings::From(bindings);
    preview.Update(settings, .05f, reserved);
    const auto first = preview.TiltDegrees(settings);
    Check(preview.device.tiltSource == TiltSource::Shoulders && first < 0 && first > -50.f &&
          Near(settle(reserved), -50.f), "Shoulder tilt did not ramp smoothly");
    preview.device.Update(preview.pad, settings, .01f, false, reserved);
    Check(Near(preview.TiltDegrees(settings), 0), "Blocked tilt persisted");
    settings.tilt = TiltSource::Disabled;
    Check(Near(settle(), 0), "Disabled tilt leaked a shoulder");
    preview.Close();
    SDL_DetachVirtualJoystick(plain);
    SDL_Quit();
    std::cout << "Motion math, calibration, virtual sensors, disconnect and focus checks passed\n";
}
