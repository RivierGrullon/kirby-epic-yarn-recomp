// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "language_preference.h"
#include <span>

namespace Kirby::Osd::I18n {
struct Entry {
    const char *en;
    const char *zh;
    const char *es;
};
struct LanguageInfo {
    Launcher::Language value;
    const char *code;
    const char *name;
    const char *latinName;
};
// Exact English-text lookup. Missing entries/translations fall back to the input.
// Catalog strings live for the process lifetime; switching language invalidates no pointers.
const char *Translate(const char *english, Launcher::Language language);
std::span<const Entry> Entries();
std::span<const LanguageInfo> Languages();
std::span<const char *const> GameLanguageNames();
const char *LanguageName(Launcher::Language language, bool cjkFont);
} // namespace Kirby::Osd::I18n
