#pragma once

#include "types.hpp"

#include <string>

namespace piko {

inline constexpr int kLanguageCount = 13;

const char* language_code(Language lang);
Language language_from_code(const std::string& code);
const char* language_native_name(Language lang);
const char* language_short_code(Language lang);

const char* weekday_short(Language lang, int wday0_sun);
const char* weekday_initial(Language lang, int monday_idx);
const char* month_short(Language lang, int mon0_jan);
std::string format_date_short(Language lang, int wday0_sun, int day, int mon0_jan);
const char* tab_label_i18n(ExpandedTab tab, Language lang);

// Looks up an English UI string across all 13 supported languages.
// Falls back to Turkish when lang == Language::TR and English otherwise.
const char* translate_ui(Language lang, const char* en, const char* tr = nullptr);

} // namespace piko
