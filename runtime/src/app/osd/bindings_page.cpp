// SPDX-License-Identifier: GPL-3.0-only
#include "overlay_internal.h"

namespace Kirby {
void SettingsOverlay::Impl::DrawBindings() {
    for (size_t i = 0; i < GameActions.size(); ++i) {
        std::array<std::string, 2> values{GamepadBindingLabel(draft.controls.gamepad[i]), draft.controls.keyboard[i]};
        if (capture.Busy() && capture.action == i)
            values[int(capture.device)] = T("Press an input...", "请按下按键...");
        ValueRow(int(i), zh ? ActionsZh[i] : GameActions[i].label, values, true, false);
    }
}
void SettingsOverlay::Impl::BindingsHelp() {
    ImGui::TextWrapped(
        "%s", T("Choose a gamepad or keyboard slot, then press a new input. Left / right selects the device. Gamepad "
                "bindings apply to all players; keyboard bindings apply to player 1.",
                "选择手柄或键盘栏，再按下新按键。左右方向键切换设备栏。手柄映射适用于所有玩家，键盘适用于玩家 1。"));
    ImGui::Spacing();
    ImGui::TextWrapped(
        "%s", T("Columns: Gamepad / Keyboard. R or west face button restores defaults. F1 keeps its Wii HOME action.",
                "左栏：手柄；右栏：键盘。R 或手柄西侧键恢复默认。F1 保留 Wii HOME 功能。"));
}
void SettingsOverlay::Impl::DrawCapture(ImVec2 origin, ImVec2 size) {
    if (capture.Busy() && !ImGui::IsPopupOpen("Binding capture"))
        ImGui::OpenPopup("Binding capture");
    ImGui::SetNextWindowPos(origin);
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, .65f));
    if (!ImGui::BeginPopupModal("Binding capture", nullptr,
                                ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                    ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::PopStyleColor();
        return;
    }
    if (!capture.Busy()) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        ImGui::PopStyleColor();
        return;
    }
    auto *draw = ImGui::GetWindowDrawList();
    const ImVec2 pos{origin.x + (size.x - 560 * unit) * .5f, origin.y + (size.y - 240 * unit) * .5f};
    draw->AddRectFilled(pos, {pos.x + 560 * unit, pos.y + 240 * unit}, IM_COL32(26, 33, 48, 255), 10 * unit);
    draw->AddRect(pos, {pos.x + 560 * unit, pos.y + 240 * unit}, Accent, 10 * unit);
    const bool conflict = capture.phase == BindingCapture::Phase::Conflict;
    Text({pos.x + 24 * unit, pos.y + 22 * unit},
         conflict ? T("Binding already in use", "按键已被占用") : T("Assign a button", "设置按键"), Accent, 23);
    std::string description;
    if (capture.WaitingForRelease())
        description = T("Release the input to continue.", "请先松开按键，再继续操作。");
    else if (conflict)
        description = std::string(T("Swap with: ", "交换映射：")) +
                      (zh ? ActionsZh[capture.conflict] : GameActions[capture.conflict].label);
    else
        description =
            T("Press a new input. Escape cancels. Timeout: 15s.", "请按下新按键。Esc 取消，15 秒后自动取消。");
    Text({pos.x + 24 * unit, pos.y + 76 * unit}, description.c_str(), Ink, 18);
    const auto left = ImVec2{pos.x + 24 * unit, pos.y + 172 * unit};
    if (conflict) {
        if (Button("swap", T("Swap  [Enter]", "交换  [Enter]"), left, {200 * unit, 42 * unit}, true))
            capture.Swap(draft.controls, dirty);
    } else if (capture.device == BindingDevice::Keyboard && capture.phase == BindingCapture::Phase::Listening) {
        if (Button("useEscape", T("Use Escape", "绑定 Escape"), left, {200 * unit, 42 * unit}))
            capture.BindEscape(draft.controls, dirty);
    }
    if (Button("cancelCapture", T("Cancel  [Esc]", "取消  [Esc]"), {pos.x + 336 * unit, pos.y + 172 * unit},
               {200 * unit, 42 * unit}))
        capture.Cancel();
    if (!capture.Busy())
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    ImGui::PopStyleColor();
}
} // namespace Kirby
