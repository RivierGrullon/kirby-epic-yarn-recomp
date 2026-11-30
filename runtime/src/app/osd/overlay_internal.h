// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "kirby/app/settings_overlay.h"
#include "kirby/input/binding_capture.h"
#include "kirby/settings.h"
#include "language_preference.h"
#include "motion_session.h"
#include "motion_settings.h"
#include <SDL3/SDL.h>
#include <aurora/event.h>
#include <aurora/imgui.h>
#include <aurora/input.hpp>
#include <span>

namespace Kirby {
inline constexpr ImU32 Ink = IM_COL32(231, 235, 245, 255), Muted = IM_COL32(158, 169, 192, 255);
inline constexpr ImU32 Accent = IM_COL32(130, 166, 255, 255), Cell = IM_COL32(30, 35, 47, 245);
inline constexpr ImU32 Selected = IM_COL32(46, 61, 91, 255), Edge = IM_COL32(67, 76, 96, 255);
inline constexpr std::array ActionsZh{"向上",  "向下",  "向左",        "向右",         "跳跃 / 确认", "毛线 / 返回",
                                      "Wii A", "Wii B", "暂停 / Plus", "地图 / Minus", "HOME 菜单"};
extern bool OsdChineseFont;
void InitOverlayFonts(const AuroraWindowSize *);
const char *SpanishOverlayText(const char *english);

struct SettingsOverlay::Impl {
    enum Tab { Basic, Graphics, Bindings, Motion, TabCount };
    inline static Impl *current = nullptr;
    std::filesystem::path file;
    Settings baseline, draft;
    BindingCapture capture;
    Osd::MotionSession motion;
    aurora::input::LayerId layer = aurora::input::kInvalidLayerId;
    bool open = false, requested = false, releasing = false, dirty = false, failed = false, loaded = false;
    Launcher::Language language = Launcher::DefaultLanguage;
    bool previousBlock = false, scrollToRow = false;
    int tab = Basic, row = 0, column = 0;
    std::string status;
    float unit = 1;
    const char *T(const char *en, const char *cn) const {
        if (language == Launcher::Language::Chinese && OsdChineseFont)
            return cn;
        if (language == Launcher::Language::Spanish)
            return SpanishOverlayText(en);
        return en;
    }
    bool Blocked() const { return open || requested || releasing; }
    void Block();
    void Open();
    bool Save();
    void Close(bool save = true);
    void Page(int page);
    int RowCount() const;
    void Change(int direction);
    void Activate();
    void Reset();
    void Navigate(SDL_Scancode key);
    static aurora::input::EventResult Route(const aurora::input::InputEvent &, void *);
    void Events(const AuroraEvent *);
    void Draw();
    void DrawRows();
    void DrawHelp();
    void Text(ImVec2 pos, const char *text, ImU32 color = Ink, float size = 20) const;
    bool Button(const char *id, const char *label, ImVec2 pos, ImVec2 size, bool active = false);
    void ValueRow(int index, const char *label, std::span<const std::string> values, bool enabled = true,
                  bool arrows = true);
    void DrawGraphics();
    void DrawBasic();
    void ChangeBasic(int direction);
    void BasicHelp();
    void ChangeGraphics(int direction);
    void GraphicsHelp();
    void DrawBindings();
    void BindingsHelp();
    void DrawCapture(ImVec2 origin, ImVec2 size);
    void DrawMotion();
    void MotionHelp();
    void ChangeMotion(int direction);
    void ActivateMotion();
    void DrawMotionPreview();
};
} // namespace Kirby
