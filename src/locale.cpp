#include "locale.hpp"
#include <windows.h>
#include <unordered_map>

namespace shadows {
namespace {
using View = std::string_view;
constexpr auto settings = L"Software\\ShadowsChecker";
constexpr Phrase phrases[] = {
#define L(en,zh,hi,es,ar,fr,bn,pt,id,ur) {en,zh,hi,es,ar,fr,bn,pt,id,ur},
#include "locale/dashboard.inc"
#include "locale/pages.inc"
#include "locale/guides.inc"
#include "locale/device.inc"
#include "locale/protection.inc"
#include "locale/additions.inc"
#include "locale/anticheat_startup.inc"
#include "locale/steam.inc"
#include "locale/toggles.inc"
#include "locale/advice.inc"
#ifndef SHADOWS_CHECKS_ONLY
#include "locale/runtimes.inc"
#include "locale/directx.inc"
#include "locale/recommendations.inc"
#endif
#undef L
};

struct Dictionary {
    std::unordered_map<View,const Phrase*> byKey;
    std::vector<const Phrase*> patterns;
    Dictionary() {
        for (const auto& phrase : phrases) {
            byKey.emplace(phrase.front(),&phrase);
            if (View(phrase.front()).find("{0}") != View::npos) patterns.push_back(&phrase);
        }
    }
};
const Dictionary& dictionary() {
    static const Dictionary instance;
    return instance;
}

std::string substitute(View pattern, std::span<const View> values) {
    std::string result;
    for (size_t i=0; i<pattern.size(); ++i) {
        if (pattern[i]=='{' && i+2<pattern.size() && pattern[i+2]=='}') {
            const auto slot = static_cast<size_t>(pattern[i+1]-'0');
            if (slot < values.size()) {
                result += values[slot];
                i+=2;
                continue;
            }
        }
        result += pattern[i];
    }
    return result;
}

// Provider strings also contain numbers, versions, named features and status
// values. Match complete English templates only, preserving unrecognized data.
bool capture(View pattern, View text, std::array<View,4>& parts) {
    auto slot = pattern.find('{');
    if (!text.starts_with(pattern.substr(0,slot))) return false;
    text.remove_prefix(slot);
    for (size_t i=0; i<parts.size(); ++i) {
        pattern.remove_prefix(slot+3);
        slot = pattern.find('{');
        const auto separator = pattern.substr(0,slot);
        if (slot==View::npos) {
            if (text.size()<=separator.size() || !text.ends_with(separator)) return false;
            parts[i] = text.substr(0,text.size()-separator.size());
            return true;
        }
        const auto end = text.find(separator);
        if (!end || end==View::npos) return false;
        parts[i] = text.substr(0,end);
        text.remove_prefix(end+separator.size());
    }
    return false;
}

std::string localize(Language lang, View text, int depth) {
    if (text.empty() || depth>4 || lang==Language::English) return std::string(text);
    const auto& dict = dictionary();
    const auto index = static_cast<size_t>(lang);
    if (auto it=dict.byKey.find(text); it!=dict.byKey.end()) return (*it->second)[index];
    constexpr View build = "   /   Build ";
    if (auto pos=text.find(build); pos!=View::npos)
        return std::string(text.substr(0,pos))+"   /   "+localize(lang,"Build",depth+1)+" "+
               std::string(text.substr(pos+build.size()));
    for (const auto* phrase : dict.patterns) {
        std::array<View,4> parts{};
        if (!capture(phrase->front(),text,parts)) continue;
        std::array<std::string,4> values;
        for (size_t i=0; i<parts.size() && !parts[i].empty(); ++i) {
            auto part = parts[i];
            if (View(phrase->front()).ends_with("available for VBS. These features may be inactive.")) {
                while (!part.empty()) {
                    auto comma = part.find(", ");
                    if (!values[i].empty()) values[i] += lang==Language::Chinese ? "、" : ", ";
                    values[i] += localize(lang,part.substr(0,comma),depth+1);
                    if (comma==View::npos) break;
                    part.remove_prefix(comma+2);
                }
            } else if (View(phrase->front())=="Windows lists {0} as installed.") {
                values[i] = part;
                const auto join = part.rfind(" and ");
                if (join!=View::npos) values[i].replace(join,5,localize(lang," and ",depth+1));
            } else values[i] = localize(lang,part,depth+1);
            parts[i] = values[i];
        }
        return substitute((*phrase)[index],parts);
    }
    // Several readings concatenate an explanation and a changing second sentence.
    for (size_t pos=text.find(". "); pos!=View::npos; pos=text.find(". ",pos+2)) {
        const auto first = text.substr(0,pos+1);
        auto translated = localize(lang,first,depth+1);
        if (translated!=first || dict.byKey.contains(first))
            return translated+(lang==Language::Chinese ? "" : " ")+localize(lang,text.substr(pos+2),depth+1);
    }
    return std::string(text);
}
} // namespace

std::span<const Phrase> catalog() { return phrases; }

Language languageFor(std::wstring_view tag) {
    const auto code = tag.substr(0,tag.find_first_of(L"-_"));
    if (code.size()==2) {
        for (size_t i=0; i<std::size(locales); ++i)
            if (_wcsnicmp(code.data(),locales[i].tag,2)==0) return static_cast<Language>(i);
    }
    return Language::English;
}

Language preferredLanguage() {
    wchar_t tag[LOCALE_NAME_MAX_LENGTH]{};
    DWORD bytes = sizeof(tag);
    if (RegGetValueW(HKEY_CURRENT_USER,settings,L"Language",RRF_RT_REG_SZ,nullptr,tag,&bytes)==ERROR_SUCCESS) {
        for (const auto& locale : locales)
            if (!_wcsicmp(locale.tag,tag)) return languageFor(tag);
    }
    const auto id = MAKELCID(GetUserDefaultUILanguage(),SORT_DEFAULT);
    return LCIDToLocaleName(id,tag,LOCALE_NAME_MAX_LENGTH,0) ? languageFor(tag) : Language::English;
}

bool saveLanguage(Language language) {
    const auto tag = locales[static_cast<size_t>(language)].tag;
    return RegSetKeyValueW(HKEY_CURRENT_USER,settings,L"Language",REG_SZ,tag,
                            static_cast<DWORD>((wcslen(tag)+1)*sizeof(wchar_t)))==ERROR_SUCCESS;
}

std::wstring wide(View text) {
    if (text.empty()) return {};
    const int n = static_cast<int>(text.size());
    const int length = MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),n,nullptr,0);
    std::wstring result(length,0);
    if (length) MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),n,result.data(),length);
    return result;
}

std::string translate(Language language, View original) { return localize(language,original,0); }

std::string formatLabel(Language language, View key, std::initializer_list<View> values) {
    return substitute(translate(language,key),{values.begin(),values.size()});
}

bool matches(const Filter& filter, const Check& row, Language language) {
    if (filter.matches(row)) return true;
    if (!filter.inGroup(row) || (filter.status!=-1 && statusIndex(row.state)!=filter.status)) return false;
    const auto rec = recommendation(row);
    if (filter.actionOnly && !needsAction(rec.advice)) return false;
    const auto query = wide(filter.searchText());
    if (query.empty()) return false;
    // Combining marks can represent distinct letters or vowels in other scripts.
    const bool latin = language==Language::English || language==Language::Spanish ||
        language==Language::French || language==Language::Portuguese || language==Language::Indonesian;
    const DWORD flags = FIND_FROMSTART | NORM_IGNORECASE | (latin ? NORM_IGNORENONSPACE : 0);
    const auto has = [&](View key) {
        auto value = wide(translate(language,key));
        return !value.empty() && FindNLSStringEx(locales[static_cast<size_t>(language)].tag,
            flags,value.c_str(),-1,query.c_str(),-1,nullptr,nullptr,nullptr,0)>=0;
    };
    return has(row.title) || has(groupNames[static_cast<int>(row.group)]) || has(row.value) ||
           has(row.source) || has(row.detail) || has(statusNames[statusIndex(row.state)]) ||
           (*rec.badge && has(rec.badge));
}
} // namespace shadows
