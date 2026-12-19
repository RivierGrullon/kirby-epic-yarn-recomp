// SPDX-License-Identifier: GPL-3.0-only
#include "kirby/app/events.h"
#include "overlay_internal.h"
#include <algorithm>
#include <cmath>
#include <dolphin/pad.h>

namespace Kirby {
namespace {
bool Neutral() {
    int count = 0;
    const bool *keys = SDL_GetKeyboardState(&count);
    for (int i = 0; i < count; ++i)
        if (keys[i])
            return false;
    if (SDL_GetMouseState(nullptr, nullptr))
        return false;
    for (const auto &source : aurora::input::sources()) {
        if (source.kind != aurora::input::InputSource::Kind::Controller)
            continue;
        for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; ++i)
            if (aurora::input::raw_button_pressed(source.id, static_cast<SDL_GamepadButton>(i)))
                return false;
        for (int i = 0; i < SDL_GAMEPAD_AXIS_COUNT; ++i)
            if (std::abs(aurora::input::raw_axis(source.id, static_cast<SDL_GamepadAxis>(i))) > .35f)
                return false;
    }
    return true;
}
} // namespace
void SettingsOverlay::Impl::Block() {
    if (!Blocked()) {
        previousBlock = PADIsInputBlocked();
        PADBlockInput(true);
    }
}
void SettingsOverlay::Impl::Change(int direction) {
    if (!loaded || capture.Busy())
        return;
    if (tab == Basic)
        ChangeBasic(direction);
    else if (tab == Bindings)
        column = direction > 0 ? 1 : 0;
    else if (tab == Motion)
        ChangeMotion(direction);
    else
        ChangeGraphics(direction);
}
void SettingsOverlay::Impl::Activate() {
    if (!loaded)
        return;
    if (capture.phase == BindingCapture::Phase::Conflict) {
        capture.Swap(draft.controls, dirty);
        status.clear();
        return;
    }
    if (capture.Busy())
        return;
    if (tab == Motion)
        ActivateMotion();
    else if (tab == Basic || tab == Graphics)
        Change(1);
    else
        capture.Begin(row, column == 0 ? BindingDevice::Gamepad : BindingDevice::Keyboard, SDL_GetTicks());
}
void SettingsOverlay::Impl::Reset() {
    if (!loaded || capture.Busy())
        return;
    if (tab == Bindings)
        draft.controls = {};
    else if (tab == Motion) {
        draft.motion = {};
        motion.Reset();
    } else
        return;
    dirty = true;
    status.clear();
}
void SettingsOverlay::Impl::Navigate(SDL_Scancode key) {
    if (key == SDL_SCANCODE_ESCAPE || key == SDL_SCANCODE_INSERT || key == SDL_SCANCODE_F10) {
        Close();
        return;
    }
    if (capture.Busy()) {
        if (key == SDL_SCANCODE_RETURN)
            Activate();
        return;
    }
    switch (key) {
    case SDL_SCANCODE_Q:
        Page((tab + TabCount - 1) % TabCount);
        break;
    case SDL_SCANCODE_E:
    case SDL_SCANCODE_TAB:
        Page((tab + 1) % TabCount);
        break;
    case SDL_SCANCODE_UP:
        row = std::max(0, row - 1);
        scrollToRow = true;
        break;
    case SDL_SCANCODE_DOWN:
        row = std::min(RowCount() - 1, row + 1);
        scrollToRow = true;
        break;
    case SDL_SCANCODE_LEFT:
        Change(-1);
        break;
    case SDL_SCANCODE_RIGHT:
        Change(1);
        break;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_SPACE:
        Activate();
        break;
    case SDL_SCANCODE_S:
        Save();
        break;
    case SDL_SCANCODE_R:
        Reset();
        break;
    default:
        break;
    }
}
void SettingsOverlay::Impl::Events(const AuroraEvent *events) {
    // The router claims the opening event before WPAD samples. Opening the
    // draft here avoids filesystem work or re-entering the router in its callback.
    const bool opening = requested;
    if (opening)
        Open();
    for (auto *event = events; event && event->type != AURORA_NONE; ++event) {
        if (event->type != AURORA_SDL_EVENT || !open)
            continue;
        const auto &e = event->sdl;
        if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
            capture.Cancel();
            motion.Suspend();
            continue;
        }
        if (opening)
            continue; // Do not close again or bind the opener in this batch.
        if (capture.Busy()) {
            const auto before = draft.controls;
            const bool consumed = capture.Handle(e, draft.controls, dirty);
            if (before != draft.controls)
                status.clear();
            if (consumed)
                continue;
        }
        if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat)
            Navigate(e.key.scancode);
        if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
            // Keep bumpers available for preview on the tilt row. Move to any other row to switch tabs.
            if (tab == Motion && row == int(Osd::MotionRow::Tilt) && e.gbutton.which == motion.Selected() &&
                motion.preview.device.tiltSource == TiltSource::Shoulders &&
                (e.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER ||
                 e.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER))
                continue;
            switch (e.gbutton.button) {
            case SDL_GAMEPAD_BUTTON_DPAD_UP:
                Navigate(SDL_SCANCODE_UP);
                break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
                Navigate(SDL_SCANCODE_DOWN);
                break;
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
                Navigate(SDL_SCANCODE_LEFT);
                break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
                Navigate(SDL_SCANCODE_RIGHT);
                break;
            case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
                Navigate(SDL_SCANCODE_Q);
                break;
            case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
                Navigate(SDL_SCANCODE_E);
                break;
            case SDL_GAMEPAD_BUTTON_SOUTH:
                Navigate(SDL_SCANCODE_RETURN);
                break;
            case SDL_GAMEPAD_BUTTON_EAST:
                Navigate(SDL_SCANCODE_ESCAPE);
                break;
            case SDL_GAMEPAD_BUTTON_NORTH:
                Navigate(SDL_SCANCODE_S);
                break;
            case SDL_GAMEPAD_BUTTON_WEST:
                Navigate(SDL_SCANCODE_R);
                break;
            default:
                break;
            }
        }
    }
    const bool focused = (SDL_GetWindowFlags(aurora_get_window()) & SDL_WINDOW_INPUT_FOCUS) != 0;
    const bool preview = open && loaded && tab == Motion && focused;
    motion.Tick(draft.motion, preview, SDL_GetTicksNS(), preview ? MotionBindings::From(draft.controls) : MotionBindings{});
    if (motion.TakeCompleted()) {
        dirty = true;
        status = T("Calibration complete. Save and restart to apply.");
    }
    if (open)
        capture.Tick(SDL_GetTicks(), (SDL_GetWindowFlags(aurora_get_window()) & SDL_WINDOW_INPUT_FOCUS) != 0);
    if (releasing && Neutral()) {
        releasing = false;
        PADBlockInput(previousBlock);
        aurora::input::reconcile();
    }
}
aurora::input::EventResult SettingsOverlay::Impl::Route(const aurora::input::InputEvent &e, void *data) {
    auto &self = *static_cast<Impl *>(data);
    bool opener = false;
    if (const auto *key = std::get_if<aurora::input::InputEvent::KeyChanged>(&e.payload.value))
        opener =
            key->pressed && !key->repeat && (key->scancode == SDL_SCANCODE_INSERT || key->scancode == SDL_SCANCODE_F10);
    if (const auto *button = std::get_if<aurora::input::InputEvent::ButtonChanged>(&e.payload.value)) {
        if (button->pressed &&
            (button->button == SDL_GAMEPAD_BUTTON_START || button->button == SDL_GAMEPAD_BUTTON_BACK))
            opener = aurora::input::raw_button_pressed(e.source.id, SDL_GAMEPAD_BUTTON_START) &&
                     aurora::input::raw_button_pressed(e.source.id, SDL_GAMEPAD_BUTTON_BACK);
    }
    if (opener && !self.Blocked()) {
        self.Block();
        self.requested = true;
    }
    return self.Blocked() ? aurora::input::EventResult::Consume : aurora::input::EventResult::Pass;
}
} // namespace Kirby
