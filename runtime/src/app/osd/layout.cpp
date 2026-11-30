// SPDX-License-Identifier: GPL-3.0-only
#include "overlay_internal.h"
#include <algorithm>

namespace Kirby {
void SettingsOverlay::Impl::DrawRows() {
    const char *heading = tab == Basic      ? T("BASIC SETTINGS", "基本设置")
                          : tab == Graphics ? T("DISPLAY", "显示设置")
                          : tab == Bindings ? T("BUTTON BINDINGS", "按键映射")
                                            : T("MOTION CONTROLS", "倾斜与陀螺仪");
    Text(ImGui::GetCursorScreenPos(), heading, Accent, 17);
    ImGui::Dummy({1, 34 * unit});
    if (tab == Basic)
        DrawBasic();
    else if (tab == Graphics)
        DrawGraphics();
    else if (tab == Bindings)
        DrawBindings();
    else
        DrawMotion();
}
void SettingsOverlay::Impl::DrawHelp() {
    ImGui::TextColored(ImVec4(.51f, .65f, 1, 1), "%s", T("SETTINGS", "设置说明"));
    ImGui::Spacing();
    if (tab == Basic)
        BasicHelp();
    else if (tab == Graphics)
        GraphicsHelp();
    else if (tab == Bindings)
        BindingsHelp();
    else
        MotionHelp();
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextWrapped("%s", T("Game settings apply after restarting. Interface language changes immediately. Settings "
                               "are shared with the Qt launcher.",
                               "游戏设置在重启后生效，界面语言立即切换。与 Qt 启动器共用同一套设置。"));
    ImGui::Spacing();
    ImGui::TextWrapped("%s", T("Game continues behind this menu.", "菜单打开时，游戏仍在运行。"));
}
void SettingsOverlay::Impl::Draw() {
    if (!open)
        return;
    const auto *viewport = ImGui::GetMainViewport();
    const auto origin = viewport->Pos, size = viewport->Size;
    unit = std::clamp(std::min(size.x / 960.f, size.y / 600.f), .8f, 2.5f);
    ImGui::SetNextWindowPos(origin);
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(.035f, .045f, .065f, .91f));
    ImGui::Begin("Kirby settings", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::SetWindowFontScale(unit * 20 / ImGui::GetFont()->FontSize);
    ImGui::BeginDisabled(capture.Busy());
    auto *draw = ImGui::GetWindowDrawList();
    const float pad = 28 * unit, top = 100 * unit, bottom = 112 * unit;
    draw->AddRectFilled(origin, {origin.x + size.x, origin.y + 76 * unit}, IM_COL32(25, 30, 42, 255));
    Text({origin.x + pad, origin.y + 21 * unit}, "Kirby's Epic Yarn", Ink, 26);
    const std::array names{T("Basic", "基本"), T("Graphics", "画面"), T("Controls", "按键"), T("Motion", "体感")};
    const float tabsX = origin.x + size.x - 28 * unit - TabCount * 126 * unit;
    for (int i = 0; i < TabCount; ++i) {
        ImGui::PushID(i);
        if (Button("tab", names[i], {tabsX + i * 126 * unit, origin.y + 16 * unit}, {116 * unit, 44 * unit},
                   tab == i) &&
            !capture.Busy())
            Page(i);
        ImGui::PopID();
    }
    const bool wide = size.x >= 850 * unit;
    const float leftWidth = wide ? size.x * .62f - 2 * pad : size.x - 2 * pad;
    ImGui::SetCursorScreenPos({origin.x + pad, origin.y + top});
    ImGui::PushID(tab);
    ImGui::BeginChild("rows", {leftWidth, std::max(70.f, size.y - top - bottom)}, ImGuiChildFlags_None);
    DrawRows();
    ImGui::EndChild();
    ImGui::PopID();
    if (wide) {
        const ImVec2 pos{origin.x + size.x * .62f + pad * .25f, origin.y + top};
        ImGui::SetCursorScreenPos(pos);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(.08f, .095f, .13f, .96f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {22 * unit, 22 * unit});
        ImGui::BeginChild("help", {size.x * .38f - 1.25f * pad, std::max(70.f, size.y - top - bottom)},
                          ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding);
        DrawHelp();
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }
    const float foot = origin.y + size.y - 94 * unit;
    draw->AddLine({origin.x + pad, foot - 12 * unit}, {origin.x + size.x - pad, foot - 12 * unit}, Edge);
    const char *message = status.empty() ? T("Changes apply after restart. Close saves your edits.",
                                             "重启游戏后生效，关闭菜单时保存修改。")
                                         : status.c_str();
    Text({origin.x + pad, foot}, message, failed ? IM_COL32(255, 153, 151, 255) : dirty ? Accent : Muted, 17);
    const float y = foot + 34 * unit;
    if (Button("save", T("Save  [S]", "保存  [S]"), {origin.x + pad, y}, {122 * unit, 38 * unit}) && !capture.Busy())
        Save();
    if (Button("discard", T("Discard", "放弃修改"), {origin.x + pad + 134 * unit, y}, {122 * unit, 38 * unit})) {
        capture.Cancel();
        Close(false);
    }
    if (Button("close", T("Close  [Esc]", "关闭  [Esc]"), {origin.x + size.x - pad - 144 * unit, y},
               {144 * unit, 38 * unit}))
        Close();
    Text({origin.x + pad + 274 * unit, y + 9 * unit},
         T("Q / E  Tabs    Arrows  Select", "Q / E  标签页    方向键  选择"), Muted, 16);
    ImGui::EndDisabled();
    DrawCapture(origin, size);
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}
} // namespace Kirby
