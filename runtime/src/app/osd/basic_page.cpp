// SPDX-License-Identifier: GPL-3.0-only
#include "overlay_internal.h"
#include <algorithm>
#include <cmath>

namespace Kirby {
namespace {
constexpr std::array GameLanguages{Settings::English, Settings::French, Settings::Spanish};
constexpr std::array GameNames{"English", "Français", "Español"};
} // namespace
void SettingsOverlay::Impl::ChangeBasic(int direction) {
    if (row == 0) {
        const auto found =
            std::find(GameLanguages.begin(), GameLanguages.end(), draft.gameLanguage.value_or(Settings::English));
        const int index = int(found - GameLanguages.begin());
        draft.gameLanguage = GameLanguages[(index + (direction < 0 ? -1 : 1) + 3) % 3];
    } else if (row == 1) {
        const auto next = static_cast<Launcher::Language>((int(language) + (direction < 0 ? -1 : 1) + 3) % 3);
        if (!Launcher::WriteLanguage(file.parent_path(), next)) {
            failed = true;
            status = T("Could not save the interface language.", "无法保存界面语言。");
            return;
        }
        language = next;
        failed = false;
        status.clear();
        return; // Like Qt, interface language is saved immediately, outside the game-settings draft.
    } else {
        draft.masterVolume = std::clamp(std::round(draft.masterVolume) + (direction < 0 ? -1.f : 1.f), 0.f, 100.f);
    }
    dirty = true;
    status.clear();
}
void SettingsOverlay::Impl::DrawBasic() {
    const auto found =
        std::find(GameLanguages.begin(), GameLanguages.end(), draft.gameLanguage.value_or(Settings::English));
    ValueRow(0, T("Game Language", "游戏语言"), std::array{std::string(GameNames[found - GameLanguages.begin()])});
    const std::array names{OsdChineseFont ? "简体中文" : "Chinese (Simplified)", "English", "Español"};
    ValueRow(1, T("Launcher (OSD) Language", "启动器（OSD）语言"), std::array{std::string(names[int(language)])});

    const auto pos = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x, height = 58 * unit;
    const ImVec2 end{pos.x + width, pos.y + height};
    auto *draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(pos, end, row == 2 ? Selected : Cell, 6 * unit);
    draw->AddRect(pos, end, Edge, 6 * unit);
    if (row == 2)
        draw->AddRectFilled(pos, {pos.x + 4 * unit, end.y}, Accent, 3 * unit);
    if (ImGui::InvisibleButton("volumeLabel", {width * .46f, height}))
        row = 2;
    Text({pos.x + 16 * unit, pos.y + 18 * unit}, T("Master volume", "主音量"), Ink, 18);
    ImGui::SetCursorScreenPos({pos.x + width * .46f + 8 * unit, pos.y + 10 * unit});
    ImGui::SetNextItemWidth(width * .54f - 16 * unit);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {8 * unit, 8 * unit});
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5 * unit);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(.08f, .10f, .15f, 1));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4(.51f, .65f, 1, 1));
    ImGui::BeginDisabled(!loaded);
    int volume = int(std::round(draft.masterVolume));
    if (ImGui::SliderInt("##volume", &volume, 0, 100, "%d%%", ImGuiSliderFlags_NoInput)) {
        draft.masterVolume = float(volume);
        dirty = true;
        status.clear();
    }
    if (ImGui::IsItemActive())
        row = 2;
    ImGui::EndDisabled();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
    if (scrollToRow && row == 2) {
        ImGui::SetScrollHereY(.5f);
        scrollToRow = false;
    }
    ImGui::SetCursorScreenPos({pos.x, end.y + 10 * unit});
    ImGui::Dummy({1, 0});
}
void SettingsOverlay::Impl::BasicHelp() {
    if (row == 0)
        ImGui::TextWrapped("%s", T("Select the game's language: English, French or Spanish, as supported by the USA "
                                   "disc. Applies on the next game launch.",
                                   "选择游戏语言：美版光盘支持英语、法语和西班牙语。下次启动游戏时生效。"));
    else if (row == 1) {
        ImGui::TextWrapped(
            "%s", T("Select the Qt launcher and OSD language. This preference is saved immediately, including when "
                    "other edits are discarded. The open launcher reloads it after the game exits.",
                    "选择 Qt 启动器和 OSD "
                    "的界面语言。选择后立即保存，不受其他设置的放弃操作影响。已打开的启动器会在退出游戏后同步。"));
        if (!OsdChineseFont)
            ImGui::TextWrapped("%s",
                               T("A CJK system font is required for Chinese; English is used when it is unavailable.",
                                 "中文需要系统安装中日韩字体；缺少字体时使用英语。"));
    } else
        ImGui::TextWrapped("%s", T("Adjust the complete game mix from 0 to 100%. Set 0% to mute. Drag the slider, or "
                                   "use left/right for 1% steps. Save and restart the game to apply.",
                                   "调整整个游戏的音量，范围为 0 至 100%，0% 为静音。拖动滑条，或用左右方向键按 1% "
                                   "调整。保存并重启游戏后生效。"));
}
} // namespace Kirby
