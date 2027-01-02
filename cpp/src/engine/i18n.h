// Språk. Norsk står i koden, og tr("…") gir oversettelsen når engelsk er valgt. Tabellen er data/en.json, og
// tests/sprak.py sier fra om tekster som mangler der. Teksten som gis tilbake, lever så lenge programmet kjører.
#pragma once
#include <atomic>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace i18n {
extern std::atomic<bool> en;                                     // engelsk er valgt
void addAll(const std::vector<std::pair<std::string, std::string>>& norskOgEngelsk);  // kan kalles mens andre tråder leser
const char* find(std::string_view norsk) noexcept;               // nullptr når teksten ikke er oversatt
std::string comments(const std::string& code, bool always = false);  // oversetter hele (kommentarer) i eksempler og snutter når engelsk er valgt
}
// Bare merke: teksten i en tabell som lages før språket er valgt. Bruk tr() der den vises
#define N_(s) s
inline const char* tr(const char* s) noexcept { if (!i18n::en.load(std::memory_order_relaxed)) return s; const char* e = i18n::find(s); return e ? e : s; }
inline const char* tr(const std::string& s) noexcept { return tr(s.c_str()); }
// Samme ord med to betydninger: key slås opp i stedet for s, f.eks. trc("Mål|knapp", "Mål")
inline const char* trc(const char* key, const char* s) noexcept { const char* e = i18n::en.load(std::memory_order_relaxed) ? i18n::find(key) : nullptr; return e ? e : s; }
// Lister til ImGui::Combo, der valgene er skilt med \0
template <size_t N> const char* trList(const char (&s)[N]) noexcept { if (!i18n::en.load(std::memory_order_relaxed)) return s; const char* e = i18n::find(std::string_view(s, N - 1)); return e ? e : s; }
