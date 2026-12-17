// SPDX-License-Identifier: GPL-3.0-only
#include "translations.h"
#include "menu_i18n.h"
#include <string_view>
#include <unordered_map>

namespace Kirby::Osd::I18n {
std::span<const Entry> Entries() { return kEntries; }
std::span<const LanguageInfo> Languages() { return kLanguages; }
std::span<const char *const> GameLanguageNames() { return kGameLanguageNames; }

const char *Translate(const char *english, Launcher::Language language) {
    if (!english || !*english || language == Launcher::Language::English)
        return english;
    // Thread-safe initialization once, with no allocation or lock per lookup.
    static const auto lookup = [] {
        std::unordered_map<std::string_view, const Entry *> result;
        result.reserve(std::size(kEntries));
        for (const auto &entry : kEntries)
            result.emplace(entry.en, &entry);
        return result;
    }();
    const auto found = lookup.find(english);
    if (found == lookup.end())
        return english;
    const char *text = language == Launcher::Language::Chinese   ? found->second->zh
                       : language == Launcher::Language::Spanish ? found->second->es
                                                                 : english;
    return text && *text ? text : english;
}
const char *LanguageName(Launcher::Language language, bool cjkFont) {
    for (const auto &info : kLanguages)
        if (info.value == language)
            return cjkFont ? info.name : info.latinName;
    return "English";
}
} // namespace Kirby::Osd::I18n
