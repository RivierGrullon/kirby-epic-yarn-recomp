// SPDX-License-Identifier: GPL-3.0-only
#include "kirby/input/motion_device.h"
#include "kirby/input/bindings.h"
#include <SDL3/SDL_guid.h>
#include <stdexcept>

namespace Kirby {
MotionBindings MotionBindings::From(const ControlBindings& controls) {
    const auto used = [&](std::string_view token) {
        return std::ranges::find(controls.gamepad, token) != controls.gamepad.end();
    };
    return {used("left_trigger") || used("right_trigger"), used("left_shoulder") || used("right_shoulder"),
            used("right_stick_left") || used("right_stick_right"), used("right_stick_up") || used("right_stick_down")};
}

namespace {
TiltSource ChooseTilt(SDL_Gamepad* pad, const MotionSettings& settings, bool sensor, MotionBindings bound) {
    using enum TiltSource;
    if (!pad || settings.tilt == Disabled) return Disabled;
    const bool automatic = settings.tilt == Auto;
    if (sensor && (automatic || settings.tilt == Sensor)) return Sensor;
    if ((automatic ? !bound.triggers : settings.tilt == Triggers) &&
        SDL_GamepadHasAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) &&
        SDL_GamepadHasAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) return Triggers;
    const bool freeStick = settings.pointer != PointerSource::RightStick;
    if ((automatic ? freeStick && !bound.stickY : settings.tilt == RightStickY) &&
        SDL_GamepadHasAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY)) return RightStickY;
    if ((automatic ? freeStick && !bound.stickX : settings.tilt == RightStickX) &&
        SDL_GamepadHasAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX)) return RightStickX;
    if ((automatic ? !bound.shoulders : settings.tilt == Shoulders) &&
        SDL_GamepadHasButton(pad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) &&
        SDL_GamepadHasButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) return Shoulders;
    return Disabled;
}
PointerSource ChoosePointer(SDL_Gamepad* pad, PointerSource requested, TiltSource tilt, bool gyro, MotionBindings bound) {
    using enum PointerSource;
    if (requested == Disabled || requested == Mouse) return requested;
    if (gyro && requested != RightStick) return Gyro;
    if (requested == Gyro || !pad || StickTilt(tilt)) return Mouse;
    if (requested == Auto && (bound.stickX || bound.stickY || tilt != TiltSource::Triggers)) return Mouse;
    return SDL_GamepadHasAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX) && SDL_GamepadHasAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY)
        ? RightStick : Mouse;
}
float TiltInput(SDL_Gamepad* pad, TiltSource source, float deadzone) {
    const auto axis = [&](SDL_GamepadAxis a) { return SDL_GetGamepadAxis(pad, a) / 32767.f; };
    if (source == TiltSource::Triggers)
        return axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) - axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
    if (source == TiltSource::Shoulders)
        return float(SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) -
               float(SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER));
    if (!StickTilt(source)) return 0;
    const float v = axis(source == TiltSource::RightStickY ? SDL_GAMEPAD_AXIS_RIGHTY : SDL_GAMEPAD_AXIS_RIGHTX);
    return std::copysign(std::clamp((std::abs(v) - deadzone) / (1.f - deadzone), 0.f, 1.f), v);
}
}
void ValidateMotionSettings(const MotionSettings& s) {
    const auto range = [](float v, float low, float high) { return std::isfinite(v) && v >= low && v <= high; };
    if (s.tilt < TiltSource::Auto || s.tilt > TiltSource::Disabled ||
        s.pointer < PointerSource::Mouse || s.pointer > PointerSource::Auto ||
        !range(s.sensitivity, .1f, 5.f) || !range(s.tiltGain, .25f, 3.f) ||
        !range(s.deadzone, 0, .1f) || !range(s.stickDeadzone, 0, .9f))
        throw std::runtime_error("motion: invalid source, sensitivity or deadzone");
    if (!s.calibrationDevice.empty() && (s.calibrationDevice.size() != 32 ||
        s.calibrationDevice.find_first_not_of("0123456789abcdef") != std::string::npos))
        throw std::runtime_error("motion.calibration_device must be an SDL GUID or empty");
    for (float v : s.bias) if (!range(v, -.15f, .15f))
        throw std::runtime_error("motion: gyro bias must be between -0.15 and 0.15 rad/s");
}
void MotionDevice::Update(SDL_Gamepad* pad, const MotionSettings& settings, float dt, bool active,
                          MotionBindings bound, bool preview) {
    const auto next = pad ? SDL_GetGamepadID(pad) : 0;
    if (id != next) {
        *this = {}; id = next;
        if (pad) {
            char guid[33]{};
            SDL_GUIDToString(SDL_GetGamepadGUIDForID(id), guid, sizeof(guid));
            identity = guid;
            gyroAvailable = SDL_GamepadHasSensor(pad, SDL_SENSOR_GYRO) && SDL_SetGamepadSensorEnabled(pad, SDL_SENSOR_GYRO, true);
            accelAvailable = SDL_GamepadHasSensor(pad, SDL_SENSOR_ACCEL) && SDL_SetGamepadSensorEnabled(pad, SDL_SENSOR_ACCEL, true);
            if (identity == settings.calibrationDevice) { state.bias = settings.bias; state.calibrated = true; }
        }
    }
    MotionVector gyro{}, accel{0, 9.80665f, 0};
    gyroRead = pad && gyroAvailable && SDL_GetGamepadSensorData(pad, SDL_SENSOR_GYRO, gyro.data(), 3) && FiniteMotion(gyro);
    accelRead = pad && accelAvailable && SDL_GetGamepadSensorData(pad, SDL_SENSOR_ACCEL, accel.data(), 3) && FiniteMotion(accel);
    if (!gyroRead || !accelRead || !active) state.calibrating = false;
    const auto source = ChooseTilt(pad, settings, accelRead, bound);
    if (source != tiltSource || !active || !std::isfinite(dt) || dt > .1f) simulatedTilt = 0;
    tiltSource = source;
    const auto pointer = ChoosePointer(pad, settings.pointer, source, gyroRead, bound);
    if (pointerSource != pointer) state.Recenter();
    pointerSource = pointer;
    if (active) {
        const bool stick = pointer == PointerSource::RightStick;
        state.Sample(gyroRead ? gyro : MotionVector{}, accelRead ? accel : MotionVector{0, 9.80665f, 0},
                     dt, settings, gyroRead && (pointer == PointerSource::Gyro || (preview && !stick)));
        if (dt > 0 && dt <= .1f && source != TiltSource::Sensor && source != TiltSource::Disabled) {
            // Shoulders ramp over a longer interval so a short tap gives a small angle.
            const float tau = source == TiltSource::Shoulders ? .13f : .035f;
            const float target = TiltInput(pad, source, settings.stickDeadzone);
            simulatedTilt += (target - simulatedTilt) * (1.f - std::exp(-dt / tau));
            if (std::abs(simulatedTilt - target) < .0001f) simulatedTilt = target;
        }
        if (stick && dt > 0 && dt <= .1f) {
            const auto axis = [&](SDL_GamepadAxis a) {
                const float v = SDL_GetGamepadAxis(pad, a) / 32768.f;
                return std::abs(v) <= settings.stickDeadzone ? 0.f : v;
            };
            state.x = std::clamp(state.x + axis(SDL_GAMEPAD_AXIS_RIGHTX) * dt * settings.sensitivity * (settings.invertX ? -1 : 1), -1.f, 1.f);
            state.y = std::clamp(state.y + axis(SDL_GAMEPAD_AXIS_RIGHTY) * dt * settings.sensitivity * (settings.invertY ? -1 : 1), -1.f, 1.f);
        }
    }
    const bool center = pad && SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_STICK);
    if (active && center && !recenterDown) state.Recenter();
    recenterDown = center;
}
MotionVector MotionDevice::Tilt(const MotionSettings& settings) const {
    if (settings.tilt == TiltSource::Disabled || tiltSource == TiltSource::Disabled) return {0, -1, 0};
    if (tiltSource == TiltSource::Sensor)
        return accelRead ? SidewaysAcceleration(state.acceleration, settings.tiltGain, settings.invertTilt)
                         : MotionVector{0, -1, 0};
    // Rotate a unit gravity vector. Full travel is 50 degrees at default gain.
    const float angle = std::clamp(simulatedTilt * settings.tiltGain * 50.f, -90.f, 90.f) *
                        (settings.invertTilt ? -.01745329252f : .01745329252f);
    return {0, -std::cos(angle), -std::sin(angle)};
}
}
