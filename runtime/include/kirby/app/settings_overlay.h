// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <filesystem>
#include <memory>

namespace Kirby {
// Construct before opening Aurora (font callback), attach after its input router exists.
// Edits are a separate draft and never change live renderer or controller settings.
class SettingsOverlay {
public:
    explicit SettingsOverlay(const std::filesystem::path& config);
    ~SettingsOverlay();
    void Attach();
    SettingsOverlay(const SettingsOverlay&) = delete;
    SettingsOverlay& operator=(const SettingsOverlay&) = delete;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
