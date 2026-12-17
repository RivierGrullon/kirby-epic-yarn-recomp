// SPDX-License-Identifier: GPL-3.0-only
#include "translations.h"
#include <cstring>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>

namespace {
void Check(bool pass, const char *message) {
    if (!pass)
        throw std::runtime_error(message);
}
} // namespace
int main() {
    using namespace Kirby::Osd::I18n;
    using Launcher::Language;
    std::set<std::string> keys;
    Check(!Entries().empty(), "Empty OSD translation catalog");
    for (const auto &entry : Entries()) {
        Check(entry.en && *entry.en && entry.zh && *entry.zh && entry.es && *entry.es, "Incomplete catalog entry");
        Check(keys.emplace(entry.en).second, "Duplicate English translation key");
        Check(!std::strcmp(Translate(entry.en, Language::English), entry.en), "English text changed");
        Check(!std::strcmp(Translate(entry.en, Language::Chinese), entry.zh), "Chinese entry was not found");
        Check(!std::strcmp(Translate(entry.en, Language::Spanish), entry.es), "Spanish entry was not found");
        Check(!std::strcmp(Translate(entry.en, static_cast<Language>(99)), entry.en),
              "Unknown language did not fall back");
    }
    const std::string unknown = "Unregistered runtime diagnostic";
    Check(Translate(unknown.c_str(), Language::Chinese) == unknown.c_str(), "Missing key did not preserve its input");
    Check(Translate(nullptr, Language::Spanish) == nullptr, "Null input was not preserved");
    Check(std::string(Translate("", Language::Chinese)).empty(), "Empty input was not preserved");
    const char *chinese = Translate("Basic", Language::Chinese);
    const std::string remembered = chinese;
    for (int i = 0; i < 100; ++i) {
        Translate("Basic", Language::Spanish);
        Translate("Basic", Language::English);
        Check(chinese == Translate("Basic", Language::Chinese) && remembered == chinese,
              "Language change invalidated a translated pointer");
    }
    std::set<std::string> codes;
    Check(Languages().size() == Launcher::LanguageCodes.size(), "OSD and launcher language lists disagree");
    for (const auto &language : Languages()) {
        Check(codes.emplace(language.code).second, "Duplicate language code");
        Check(std::string(language.code) == Launcher::LanguageCodes[size_t(language.value)],
              "Language indices disagree with Qt");
        Check(std::string(LanguageName(language.value, true)) == language.name, "Native language name changed");
        Check(std::string(LanguageName(language.value, false)) == language.latinName,
              "Font fallback language name changed");
    }
    Check(GameLanguageNames().size() == 3 && std::string(GameLanguageNames()[0]) == "English",
          "Game language names changed");
    std::cout << Entries().size() << " OSD entries: lookup, fallback, lifetime and language metadata passed\n";
}
