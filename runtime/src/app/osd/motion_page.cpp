// SPDX-License-Identifier: GPL-3.0-only
#include "overlay_internal.h"
#include <algorithm>
#include <cstdio>

namespace Kirby {
namespace {
using Row = Osd::MotionRow;
struct Copy {
    const char *en;
    const char *helpEn;
};
constexpr std::array<Copy, int(Row::Count)> CopyRows{{
    {"Preview controller",
     "Choose a controller to preview its inputs. This does not change player assignments. Calibration requires sensors."},
    {"Tilt source",
     "Auto tries gravity, free triggers, a free stick axis, then bumpers. Test LB/RB on this row. Move to another row to switch tabs."},
    {"Reverse tilt", "Reverse the steering direction of controller tilt."},
    {"Tilt sensitivity",
     "Scale controller tilt from 0.25 to 3.00. The preview line shows the draft value immediately."},
    {"Pointer source",
     "Auto uses gyro, or the right stick with trigger tilt. Stick tilt reserves the stick. The mouse is the fallback for player 1."},
    {"Pointer sensitivity",
     "Control gyro and right-stick aiming speed from 0.1 to 5.0. This does not affect the mouse."},
    {"Invert pointer X", "Reverse horizontal gyro or right-stick aiming."},
    {"Invert pointer Y", "Reverse vertical gyro or right-stick aiming."},
    {"Gyro deadzone",
     "Ignore small angular velocities from 0 to 0.100 rad/s. Increase this to reduce drift; calibrate first for a "
     "stationary bias."},
    {"Right stick deadzone",
     "Ignore small right-stick movements for tilt and pointer aiming. Movement and button bindings are unchanged."},
    {"Keyboard motion",
     "Q / E tilt and R recenters for player 1. Right-stick click recenters in game. Disable this if helper keys "
     "overlap your bindings."},
    {"Calibrate gyro",
     "Hold still for two seconds. Movement restarts the measurement. Calibration requires both gyro and accelerometer "
     "data. Leaving this page, losing focus or disconnecting cancels it. Save and restart to apply the result."},
    {"Recenter preview",
     "Center the preview dot. This preview uses a separate state and does not move the game's pointer."},
    {"Reset motion settings",
     "Reset only motion settings, including stored calibration. Graphics and button bindings are retained. Save and "
     "restart to apply."},
}};
std::string Number(float value, int digits) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.*f", digits, double(value));
    return text;
}
} // namespace
const char *SettingsOverlay::Impl::TiltLabel(TiltSource source) const {
    switch (source) {
    case TiltSource::Auto: return T("Auto");
    case TiltSource::Sensor: return T("Accelerometer");
    case TiltSource::Triggers: return T("Triggers (LT/RT)");
    case TiltSource::RightStickY: return T("Right stick Y");
    case TiltSource::RightStickX: return T("Right stick X");
    case TiltSource::Shoulders: return T("Bumpers (LB/RB)");
    default: return T("Disabled");
    }
}
const char *SettingsOverlay::Impl::PointerLabel(PointerSource source) const {
    const std::array labels{T("Mouse"), T("Gyroscope"), T("Right stick"), T("Disabled"), T("Auto")};
    return labels[int(source)];
}
void SettingsOverlay::Impl::ChangeMotion(int direction) {
    if (row == int(Row::Controller)) {
        motion.SelectNext(direction);
        return;
    }
    if (Osd::ChangeMotionSetting(draft.motion, static_cast<Row>(row), direction)) {
        dirty = true;
        status.clear();
    }
}
void SettingsOverlay::Impl::ActivateMotion() {
    switch (static_cast<Row>(row)) {
    case Row::Calibrate:
        if (motion.Status() == Osd::CalibrationStatus::Running)
            motion.CancelCalibration();
        else
            motion.Calibrate();
        break;
    case Row::Recenter:
        motion.Recenter();
        break;
    case Row::Reset:
        Reset();
        break;
    default:
        ChangeMotion(1);
        break;
    }
}
void SettingsOverlay::Impl::DrawMotion() {
    const auto &s = draft.motion;
    const auto on = [&](bool enabled) { return std::string(enabled ? T("On") : T("Off")); };
    std::string controller = T("No controller");
    for (const auto &pad : motion.Controllers())
        if (pad.id == motion.Selected())
            controller = pad.name;
    const bool calibrating = motion.Status() == Osd::CalibrationStatus::Running;
    std::array<std::string, int(Row::Count)> values{controller,
                                                    TiltLabel(s.tilt),
                                                    on(s.invertTilt),
                                                    Number(s.tiltGain, 2),
                                                    PointerLabel(s.pointer),
                                                    Number(s.sensitivity, 1),
                                                    on(s.invertX),
                                                    on(s.invertY),
                                                    Number(s.deadzone, 3) + " rad/s",
                                                    Number(s.stickDeadzone * 100, 0) + "%",
                                                    on(s.keyboard),
                                                    calibrating             ? T("Cancel calibration")
                                                    : motion.CanCalibrate() ? T("Hold still for 2s")
                                                                            : T("Sensors unavailable"),
                                                    T("Recenter"),
                                                    T("Restore defaults")};
    for (int i = 0; i < int(Row::Count); ++i) {
        bool enabled = true;
        if (i == int(Row::Controller) || i == int(Row::Recenter))
            enabled = motion.preview.pad != nullptr;
        if (i == int(Row::Calibrate))
            enabled = motion.CanCalibrate() || calibrating;
        ValueRow(i, T(CopyRows[i].en), std::array{values[i]}, enabled, i < int(Row::Calibrate));
    }
}
void SettingsOverlay::Impl::MotionHelp() {
    DrawMotionPreview();
    ImGui::Spacing();
    ImGui::TextColored(ImVec4(.51f, .65f, 1, 1), "%s", T(CopyRows[row].en));
    ImGui::TextWrapped("%s", T(CopyRows[row].helpEn));
}
void SettingsOverlay::Impl::DrawMotionPreview() {
    const auto &device = motion.preview.device;
    const auto available = [&](bool value) { return value ? T("available") : T("unavailable"); };
    ImGui::TextWrapped("%s: %s", T("Gyroscope"), available(device.gyroRead));
    ImGui::TextWrapped("%s: %s", T("Accelerometer"), available(device.accelRead));
    const bool tilt = device.tiltSource != TiltSource::Disabled &&
                      (device.tiltSource != TiltSource::Sensor || device.accelRead);
    const auto degrees = motion.preview.TiltDegrees(draft.motion);
    const auto source = !tilt && draft.motion.tilt != TiltSource::Disabled ? T("unavailable") : TiltLabel(device.tiltSource);
    if (tilt)
        ImGui::TextWrapped(T("Tilt: %s  %+.1f deg"), source, degrees);
    else
        ImGui::TextWrapped("%s: %s", T("Tilt source"), source);
    ImGui::TextWrapped("%s: %s", T("Pointer source"), PointerLabel(device.pointerSource));
    const auto pos = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x, height = 118 * unit;
    const ImVec2 end{pos.x + width, pos.y + height}, center{pos.x + width * .5f, pos.y + height * .5f};
    auto *draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(pos, end, IM_COL32(20, 26, 37, 255), 6 * unit);
    draw->AddLine({pos.x, center.y}, {end.x, center.y}, Edge);
    draw->AddLine({center.x, pos.y}, {center.x, end.y}, Edge);
    if (tilt) {
        const float angle = degrees * .01745329252f;
        const float radius = std::min(width, height) * .38f;
        const ImVec2 v{std::cos(angle) * radius, std::sin(angle) * radius};
        draw->AddLine({center.x - v.x, center.y - v.y}, {center.x + v.x, center.y + v.y}, IM_COL32(133, 219, 170, 255),
                      3 * unit);
    }
    const bool stick = device.pointerSource == PointerSource::RightStick;
    if (device.gyroRead || (stick && motion.preview.pad)) {
        const float sign = stick ? 1.f : -1.f;
        draw->AddCircleFilled({center.x + sign * device.state.x * (width * .5f - 8 * unit),
                               center.y + sign * device.state.y * (height * .5f - 8 * unit)},
                              5 * unit, IM_COL32(246, 166, 205, 255));
    }
    if (!motion.preview.pad || (!device.gyroRead && !tilt && !stick))
        Text({pos.x + 10 * unit, pos.y + 45 * unit}, T("No motion sensor data"), Muted, 16);
    ImGui::Dummy({width, height});
    ImGui::TextWrapped("%s", T("Live preview only. Game changes require a restart."));
    switch (motion.Status()) {
    case Osd::CalibrationStatus::Running:
        ImGui::ProgressBar(std::clamp(device.state.calibrationSeconds / 2.f, 0.f, 1.f), {-1, 18 * unit},
                           T("Hold still..."));
        break;
    case Osd::CalibrationStatus::Complete:
        ImGui::TextWrapped("%s", T("Calibration complete. Save to keep it."));
        break;
    case Osd::CalibrationStatus::Canceled:
        ImGui::TextWrapped("%s", T("Calibration canceled; saved bias retained."));
        break;
    default:
        break;
    }
}
} // namespace Kirby
