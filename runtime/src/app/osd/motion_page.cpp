// SPDX-License-Identifier: GPL-3.0-only
#include "overlay_internal.h"
#include <algorithm>
#include <cstdio>

namespace Kirby {
namespace {
using Row = Osd::MotionRow;
struct Copy {
    const char *en;
    const char *zh;
    const char *helpEn;
    const char *helpZh;
};
constexpr std::array<Copy, int(Row::Count)> CopyRows{{
    {"Preview controller", "预览手柄",
     "Choose a controller to preview and calibrate. This does not change player assignments. SDL must expose its "
     "motion sensors.",
     "选择用于预览和校准的手柄，不改变游戏中的玩家分配。SDL 需要能够读取手柄的体感传感器。"},
    {"Controller tilt", "手柄倾斜",
     "Use gravity to emulate a sideways Wii Remote. Hold the gamepad normally. A controller without an accelerometer "
     "stays neutral.",
     "使用重力模拟横握的 Wii 遥控器。正常握持手柄即可；没有加速度计的手柄不会产生倾斜输入。"},
    {"Reverse tilt", "反转倾斜", "Reverse the steering direction of controller tilt.", "反转手柄倾斜的操作方向。"},
    {"Tilt sensitivity", "倾斜灵敏度",
     "Scale controller tilt from 0.25 to 3.00. The preview line shows the draft value immediately.",
     "倾斜灵敏度范围为 0.25 至 3.00。预览线会立即反映正在编辑的数值。"},
    {"Pointer source", "指针来源",
     "Choose mouse, gyroscope, right stick, or disabled. Gyroscope falls back to the mouse for player 1 when sensors "
     "are unavailable.",
     "可选择鼠标、陀螺仪、右摇杆或关闭。陀螺仪不可用时，玩家 1 的指针自动回退到鼠标。"},
    {"Pointer sensitivity", "指针灵敏度",
     "Control gyro and right-stick aiming speed from 0.1 to 5.0. This does not affect the mouse.",
     "调整陀螺仪和右摇杆的指针速度，范围为 0.1 至 5.0。不影响鼠标。"},
    {"Invert pointer X", "反转指针 X", "Reverse horizontal gyro or right-stick aiming.",
     "反转陀螺仪或右摇杆指针的水平方向。"},
    {"Invert pointer Y", "反转指针 Y", "Reverse vertical gyro or right-stick aiming.",
     "反转陀螺仪或右摇杆指针的垂直方向。"},
    {"Gyro deadzone", "陀螺仪死区",
     "Ignore small angular velocities from 0 to 0.100 rad/s. Increase this to reduce drift; calibrate first for a "
     "stationary bias.",
     "忽略微小的角速度，范围为 0 至 0.100 弧度/秒。提高死区可减少漂移；建议先校准静止偏差。"},
    {"Pointer stick deadzone", "指针摇杆死区",
     "Ignore small right-stick movements, from 0 to 90%. This only affects pointer aiming, not movement or button "
     "bindings.",
     "忽略右摇杆的小幅移动，范围为 0 至 90%。只影响指针，不影响角色移动或按键映射。"},
    {"Keyboard motion", "键盘体感",
     "Q / E tilt and R recenters for player 1. Right-stick click recenters in game. Disable this if helper keys "
     "overlap your bindings.",
     "玩家 1 可用 Q / E 倾斜，R 居中。游戏中也可按下右摇杆居中。若与自定义按键冲突，可关闭键盘体感。"},
    {"Calibrate gyro", "陀螺仪校准",
     "Hold still for two seconds. Movement restarts the measurement. Calibration requires both gyro and accelerometer "
     "data. Leaving this page, losing focus or disconnecting cancels it. Save and restart to apply the result.",
     "保持手柄静止两秒，移动会重新计时。校准需要陀螺仪和加速度计数据。离开此页、失去焦点或断开手柄会取消校准。完成后保"
     "存，重启游戏生效。"},
    {"Recenter preview", "预览居中",
     "Center the preview dot. This preview uses a separate state and does not move the game's pointer.",
     "将预览光点移回中心。预览使用独立状态，不会改变游戏中的指针位置。"},
    {"Reset motion settings", "恢复体感默认",
     "Reset only motion settings, including stored calibration. Graphics and button bindings are retained. Save and "
     "restart to apply.",
     "只恢复体感设置，并清除保存的校准数据。保留画面和按键设置。保存并重启游戏后生效。"},
}};
std::string Number(float value, int digits) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.*f", digits, double(value));
    return text;
}
} // namespace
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
    const auto on = [&](bool enabled) { return std::string(enabled ? T("On", "开启") : T("Off", "关闭")); };
    const std::array pointers{T("Mouse", "鼠标"), T("Gyroscope", "陀螺仪"), T("Right stick", "右摇杆"),
                              T("Disabled", "关闭")};
    std::string controller = T("No controller", "未连接手柄");
    for (const auto &pad : motion.Controllers())
        if (pad.id == motion.Selected())
            controller = pad.name;
    const bool calibrating = motion.Status() == Osd::CalibrationStatus::Running;
    std::array<std::string, int(Row::Count)> values{controller,
                                                    on(s.tilt),
                                                    on(s.invertTilt),
                                                    Number(s.tiltGain, 2),
                                                    pointers[int(s.pointer)],
                                                    Number(s.sensitivity, 1),
                                                    on(s.invertX),
                                                    on(s.invertY),
                                                    Number(s.deadzone, 3) + " rad/s",
                                                    Number(s.stickDeadzone * 100, 0) + "%",
                                                    on(s.keyboard),
                                                    calibrating             ? T("Cancel calibration", "取消校准")
                                                    : motion.CanCalibrate() ? T("Hold still for 2s", "静止两秒")
                                                                            : T("Sensors unavailable", "传感器不可用"),
                                                    T("Recenter", "居中"),
                                                    T("Restore defaults", "恢复默认")};
    for (int i = 0; i < int(Row::Count); ++i) {
        bool enabled = true;
        if (i == int(Row::Controller) || i == int(Row::Recenter))
            enabled = motion.preview.pad != nullptr;
        if (i == int(Row::Calibrate))
            enabled = motion.CanCalibrate() || calibrating;
        ValueRow(i, zh ? CopyRows[i].zh : CopyRows[i].en, std::array{values[i]}, enabled, i < int(Row::Calibrate));
    }
}
void SettingsOverlay::Impl::MotionHelp() {
    DrawMotionPreview();
    ImGui::Spacing();
    ImGui::TextColored(ImVec4(.51f, .65f, 1, 1), "%s", zh ? CopyRows[row].zh : CopyRows[row].en);
    ImGui::TextWrapped("%s", zh ? CopyRows[row].helpZh : CopyRows[row].helpEn);
}
void SettingsOverlay::Impl::DrawMotionPreview() {
    const auto &device = motion.preview.device;
    const auto available = [&](bool value) { return value ? T("available", "可用") : T("unavailable", "不可用"); };
    ImGui::TextWrapped("%s: %s", T("Gyroscope", "陀螺仪"), available(device.gyroRead));
    ImGui::TextWrapped("%s: %s", T("Accelerometer", "加速度计"), available(device.accelRead));
    const auto pos = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x, height = 118 * unit;
    const ImVec2 end{pos.x + width, pos.y + height}, center{pos.x + width * .5f, pos.y + height * .5f};
    auto *draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(pos, end, IM_COL32(20, 26, 37, 255), 6 * unit);
    draw->AddLine({pos.x, center.y}, {end.x, center.y}, Edge);
    draw->AddLine({center.x, pos.y}, {center.x, end.y}, Edge);
    if (device.accelRead) {
        const float angle = motion.preview.TiltDegrees(draft.motion) * .01745329252f;
        const float radius = std::min(width, height) * .38f;
        const ImVec2 v{std::cos(angle) * radius, std::sin(angle) * radius};
        draw->AddLine({center.x - v.x, center.y - v.y}, {center.x + v.x, center.y + v.y}, IM_COL32(133, 219, 170, 255),
                      3 * unit);
    }
    const bool stick = draft.motion.pointer == PointerSource::RightStick;
    if (device.gyroRead || (stick && motion.preview.pad)) {
        const float sign = stick ? 1.f : -1.f;
        draw->AddCircleFilled({center.x + sign * device.state.x * (width * .5f - 8 * unit),
                               center.y + sign * device.state.y * (height * .5f - 8 * unit)},
                              5 * unit, IM_COL32(246, 166, 205, 255));
    }
    if (!motion.preview.pad || (!device.gyroRead && !device.accelRead && !stick))
        Text({pos.x + 10 * unit, pos.y + 45 * unit}, T("No motion sensor data", "暂无体感数据"), Muted, 16);
    ImGui::Dummy({width, height});
    ImGui::TextWrapped("%s",
                       T("Live preview only. Game changes require a restart.", "仅预览即时更新，游戏设置重启后生效。"));
    switch (motion.Status()) {
    case Osd::CalibrationStatus::Running:
        ImGui::ProgressBar(std::clamp(device.state.calibrationSeconds / 2.f, 0.f, 1.f), {-1, 18 * unit},
                           T("Hold still...", "请保持静止..."));
        break;
    case Osd::CalibrationStatus::Complete:
        ImGui::TextWrapped("%s", T("Calibration complete. Save to keep it.", "校准完成，请保存设置。"));
        break;
    case Osd::CalibrationStatus::Canceled:
        ImGui::TextWrapped("%s", T("Calibration canceled; saved bias retained.", "校准已取消，保留原有校准值。"));
        break;
    default:
        break;
    }
}
} // namespace Kirby
