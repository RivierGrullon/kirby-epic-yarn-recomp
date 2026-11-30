// SPDX-License-Identifier: GPL-3.0-only
#include "kirby/app/events.h"
#include "language_preference.h"
#include "osd/overlay_internal.h"
#include <dolphin/pad.h>

namespace Kirby {
void SettingsOverlay::Impl::Open() {
    motion.Reset();
    requested = false;
    open = true;
    releasing = false;
    status.clear();
    failed = false;
    dirty = false;
    zh = OsdChineseFont && Launcher::ReadLanguage(file.parent_path()) == Launcher::Language::Chinese;
    try {
        draft = baseline = LoadSettings(file);
        dirty = false;
        loaded = true;
    } catch (const std::exception &e) {
        loaded = false;
        failed = true;
        status = e.what();
    }
    aurora::input::reconcile();
}
bool SettingsOverlay::Impl::Save() {
    if (!loaded)
        return false;
    if (motion.Status() == Osd::CalibrationStatus::Running) {
        status = T("Finish or cancel calibration before saving.", "请完成或取消校准后再保存。");
        return false;
    }
    try {
        if (dirty)
            draft = baseline = SaveSettingsEdits(file, baseline, draft);
        dirty = false;
        failed = false;
        status = T("Saved. Changes apply after restarting the game.", "已保存，重启游戏后生效。");
        return true;
    } catch (const std::exception &e) {
        failed = true;
        status = e.what();
        return false;
    }
}
void SettingsOverlay::Impl::Close(bool save) {
    if (capture.Busy()) {
        capture.Cancel();
        return;
    }
    if (motion.Status() == Osd::CalibrationStatus::Running) {
        motion.CancelCalibration();
        if (save)
            return;
    }
    if (save && dirty && !Save())
        return;
    motion.Suspend();
    open = false;
    releasing = true;
    aurora::input::reconcile();
}
void SettingsOverlay::Impl::Page(int page) {
    motion.Suspend();
    tab = page;
    row = 0;
    scrollToRow = true;
}
int SettingsOverlay::Impl::RowCount() const {
    if (tab == Bindings)
        return int(GameActions.size());
    if (tab == Motion)
        return int(Osd::MotionRow::Count);
    return 3;
}
SettingsOverlay::SettingsOverlay(const std::filesystem::path &config) : impl_(std::make_unique<Impl>()) {
    impl_->file = config;
    Impl::current = impl_.get();
    hostOverlayInit = InitOverlayFonts;
}
void SettingsOverlay::Attach() {
    impl_->layer = aurora::input::register_layer(
        {.label = "kirby.settings",
         .priority = aurora::input::kImGuiLayerPriority - 1,
         .onEvent = Impl::Route,
         .capturesSource = [](const aurora::input::InputSource &,
                              void *data) { return static_cast<Impl *>(data)->Blocked(); },
         .pointerMode =
             [](void *data) {
                 return static_cast<Impl *>(data)->Blocked() ? aurora::input::PointerMode::Visible
                                                             : aurora::input::PointerMode::None;
             },
         .userdata = impl_.get()});
    hostOverlayEvents = [](const AuroraEvent *events) { Impl::current->Events(events); };
    hostOverlayDraw = [] { Impl::current->Draw(); };
}
SettingsOverlay::~SettingsOverlay() {
    hostOverlayEvents = nullptr;
    hostOverlayDraw = nullptr;
    hostOverlayInit = nullptr;
    if (impl_->layer != aurora::input::kInvalidLayerId)
        aurora::input::unregister_layer(impl_->layer);
    if (impl_->Blocked())
        PADBlockInput(impl_->previousBlock);
    Impl::current = nullptr;
}
} // namespace Kirby
