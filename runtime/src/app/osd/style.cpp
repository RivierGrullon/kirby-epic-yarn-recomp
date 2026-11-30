// SPDX-License-Identifier: GPL-3.0-only
#include "overlay_internal.h"
#include <algorithm>

namespace Kirby {
void SettingsOverlay::Impl::ValueRow(int index, const char *label, std::span<const std::string> values, bool enabled,
                                     bool arrows) {
    ImGui::PushID(index);
    const float width = ImGui::GetContentRegionAvail().x, height = 58 * unit;
    const auto pos = ImGui::GetCursorScreenPos();
    const ImVec2 end{pos.x + width, pos.y + height};
    auto *draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(pos, end, row == index ? Selected : Cell, 6 * unit);
    draw->AddRect(pos, end, Edge, 6 * unit);
    if (row == index)
        draw->AddRectFilled(pos, {pos.x + 4 * unit, end.y}, Accent, 3 * unit);
    const float nameWidth = width * (values.size() == 2 ? .36f : .46f), gap = 8 * unit;
    if (ImGui::InvisibleButton("label", {nameWidth, height}))
        row = index;
    const float labelWidth = ImGui::GetFont()->CalcTextSizeA(18 * unit, 10000, 0, label).x;
    const float labelFit = std::min(1.f, (nameWidth - 24 * unit) / std::max(1.f, labelWidth));
    draw->PushClipRect(pos, {pos.x + nameWidth, end.y}, true);
    Text({pos.x + 16 * unit, pos.y + (height - 20 * unit * labelFit) * .5f}, label, enabled ? Ink : Muted,
         18 * labelFit);
    draw->PopClipRect();
    const float cellWidth = (width - nameWidth - gap * (values.size() + 1)) / values.size();
    ImGui::BeginDisabled(!enabled || !loaded);
    for (size_t j = 0; j < values.size(); ++j) {
        const ImVec2 cellPos{pos.x + nameWidth + gap + j * (cellWidth + gap), pos.y + 7 * unit};
        const auto value = arrows ? "<   " + values[j] + "   >" : values[j];
        const bool clicked =
            Button(j == 0 ? "value0" : "value1", value.c_str(), cellPos, {cellWidth, height - 14 * unit},
                   row == index && (values.size() == 1 || column == int(j)));
        if (clicked && !capture.Busy()) {
            row = index;
            column = int(j);
            if (arrows)
                Change(ImGui::GetIO().MousePos.x < cellPos.x + cellWidth * .5f ? -1 : 1);
            else
                Activate();
        }
    }
    ImGui::EndDisabled();
    if (scrollToRow && row == index) {
        ImGui::SetScrollHereY(.5f);
        scrollToRow = false;
    }
    ImGui::SetCursorScreenPos({pos.x, end.y + 10 * unit});
    ImGui::Dummy({1, 0});
    ImGui::PopID();
}
bool OsdChineseFont = false;

void InitOverlayFonts(const AuroraWindowSize *) {
    auto &io = ImGui::GetIO();
    io.IniFilename = nullptr; // The overlay has no movable windows or separate preferences.
    io.ConfigFlags &= ~(ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad);
    static ImVector<ImWchar> ranges;
    ImFontGlyphRangesBuilder glyphs;
    glyphs.AddRanges(io.Fonts->GetGlyphRangesChineseSimplifiedCommon());
    // Include every Chinese character used below, including those missing from
    // ImGui's common subset (for example the fullscreen label).
    glyphs.AddText(
        "Óáçéíñóú–、。一上下不与两个中为主义也于交产仅仍他仪会传位体作使侧保修倍值倾偏停先光入全共关其内再冲准减出分切"
        "到前力功加动区单占即原去反取受变口只可右合同后向启和响善器回围图在地均垂基备复多够失套字存安完定家射将小少居屏"
        "左差已常幅平并度建开弃弧当影微心忽态恢感戏成或所手打抗拖拟择持指按换据接控提握摇操支改放效敏数整文斜断新方无日"
        "时明映显暂更有未本杆条来松柄标栏校框模横次止正此步死毛水没法消清游源滑漂灵点焦版牙状独率玩班生用画界留略的盘直"
        "确示离秒移突窗立签简系线组细绑统继续编缘缺置美能自至色节若英范菜螺行被装西要览角言计认议设语说请读调质资跃跳转"
        "辑输辨边运返连退适选速遥部配重量针键锯闭陀除需静面韩音页预高默鼠齿（），：；");
    glyphs.BuildRanges(&ranges);
    const std::array candidates{"C:/Windows/Fonts/msyh.ttc", "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
                                "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc"};
    for (const auto *file : candidates)
        if (std::filesystem::is_regular_file(file)) {
            if (auto *font = io.Fonts->AddFontFromFileTTF(file, 40.f, nullptr, ranges.Data)) {
                io.FontDefault = font;
                OsdChineseFont = true;
                return;
            }
        }
    for (const auto *file : {"C:/Windows/Fonts/segoeui.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"})
        if (std::filesystem::is_regular_file(file)) {
            if (auto *font = io.Fonts->AddFontFromFileTTF(file, 40.f)) {
                io.FontDefault = font;
                return;
            }
        }
    io.Fonts->AddFontDefault();
}
void SettingsOverlay::Impl::Text(ImVec2 pos, const char *text, ImU32 color, float size) const {
    ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), size * unit, pos, color, text);
}
bool SettingsOverlay::Impl::Button(const char *id, const char *label, ImVec2 pos, ImVec2 size, bool active) {
    ImGui::SetCursorScreenPos(pos);
    const bool clicked = ImGui::InvisibleButton(id, size);
    const bool hover = ImGui::IsItemHovered();
    auto *draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(pos, {pos.x + size.x, pos.y + size.y},
                        active  ? Selected
                        : hover ? IM_COL32(47, 54, 70, 255)
                                : Cell,
                        6 * unit);
    draw->AddRect(pos, {pos.x + size.x, pos.y + size.y}, active ? Accent : Edge, 6 * unit);
    const auto width = ImGui::GetFont()->CalcTextSizeA(18 * unit, 10000, 0, label).x;
    const float fit = std::min(1.f, (size.x - 12 * unit) / std::max(1.f, width));
    draw->PushClipRect(pos, {pos.x + size.x, pos.y + size.y}, true);
    Text({pos.x + (size.x - width * fit) * .5f, pos.y + (size.y - 20 * unit * fit) * .5f}, label, active ? Accent : Ink,
         18 * fit);
    draw->PopClipRect();
    return clicked;
}
} // namespace Kirby
