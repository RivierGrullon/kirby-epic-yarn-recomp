// SPDX-License-Identifier: GPL-3.0-only
#include "overlay_internal.h"
#include <algorithm>

namespace Kirby {
void SettingsOverlay::Impl::ChangeGraphics(int direction) {
    static constexpr std::array scales{1, 2, 3, 4, 5, 6, 8};
    if (row == 0) {
        auto index = std::find(scales.begin(), scales.end(), draft.resolutionScale) - scales.begin();
        index = std::clamp<std::ptrdiff_t>(index + direction, 0, scales.size() - 1);
        draft.resolutionScale = scales[index];
    } else if (row == 1)
        draft.fullscreen = !draft.fullscreen;
    else {
        int aa = (draft.msaaSamples == 4 ? 2 : 0) + int(draft.fxaa);
        aa = (aa + direction + 4) % 4;
        draft.msaaSamples = aa >= 2 ? 4 : 1;
        draft.fxaa = (aa & 1) != 0;
    }
    dirty = true;
    status.clear();
}
void SettingsOverlay::Impl::DrawGraphics() {
    ValueRow(0, T("Internal resolution", "内部分辨率"), std::array{std::to_string(draft.resolutionScale) + "x"});
    ValueRow(1, T("Fullscreen", "全屏"),
             std::array{std::string(draft.fullscreen ? T("On", "开启") : T("Off", "关闭"))});
    const char *aa =
        draft.msaaSamples == 4 ? (draft.fxaa ? "4x MSAA + FXAA" : "4x MSAA") : (draft.fxaa ? "FXAA" : T("Off", "关闭"));
    ValueRow(2, T("Anti-aliasing", "抗锯齿"), std::array{std::string(aa)});
}
void SettingsOverlay::Impl::GraphicsHelp() {
    ImGui::TextWrapped(
        "%s",
        row == 0
            ? T("Render at 1x to 6x or 8x the Wii's internal resolution. Higher values improve geometry edges and use "
                "more GPU memory. Output stays 16:9.",
                "选择 Wii 内部分辨率的 1 至 6 倍或 8 倍。更高的倍率可改善边缘细节，同时占用更多显存。画面保持 16:9。")
        : row == 1
            ? T("Start the next game session in borderless fullscreen. Alt+Enter still toggles the current window.",
                "下次启动时使用无边框全屏。Alt+Enter 仍可切换当前窗口。")
            : T("Choose Off, FXAA, 4x MSAA, or both. Higher quality uses more GPU resources.",
                "可选择关闭、FXAA、4x MSAA，或组合使用。更高画质会使用更多 GPU 资源。"));
}
} // namespace Kirby
