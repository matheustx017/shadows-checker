#pragma once

#include "model.hpp"
#include <span>

namespace shadows {

enum class Language { English, Chinese, Hindi, Spanish, Arabic, French, Bengali, Portuguese, Indonesian, Urdu };
struct Locale {
    const wchar_t* tag;
    const char* name;
};
inline constexpr Locale locales[] = {
    {L"en", "English"}, {L"zh-CN", "简体中文"}, {L"hi", "हिन्दी"}, {L"es", "Español"},
    {L"ar", "العربية"}, {L"fr", "Français"}, {L"bn", "বাংলা"}, {L"pt-BR", "Português (Brasil)"},
    {L"id", "Bahasa Indonesia"}, {L"ur", "اردو"}
};
using Phrase = std::array<const char*,std::size(locales)>;
std::span<const Phrase> catalog();
Language languageFor(std::wstring_view tag);
Language preferredLanguage();
bool saveLanguage(Language language);
std::wstring wide(std::string_view utf8);

// Provider results stay in English for routing, action eligibility and stable IDs.
std::string translate(Language language, std::string_view original);
std::string formatLabel(Language language, std::string_view key, std::initializer_list<std::string_view> values);
bool matches(const Filter& filter, const Check& row, Language language);

} // namespace shadows
