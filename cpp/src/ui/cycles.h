// Syklusveiviseren uten vindu: bygger en syklus av verdiene i skjemaet, leser verdiene fra koden, og endrer en syklus
// som alt står i programmet. Feltene kommer fra «cycles» i data/data.json. Nøkkelen er linjenummeret i syklusen + feltets id.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "../../third_party/json/json.hpp"
#include "../engine/i18n.h"
#include "../engine/machines.h"
#include "../engine/parse.h"

namespace cyc {
using json = nlohmann::json;
using Vals = std::map<std::string, std::string>;
struct Built { std::string code; std::vector<std::string> err, bad; };  // felt som mangler, og felt som må være hele tall

inline std::string key(int li, const json& f) { return std::to_string(li) + f["id"].get<std::string>(); }
inline std::string get(const Vals& v, const std::string& k) { auto i = v.find(k); return i == v.end() ? "" : nc::trim(i->second); }
inline Vals defaults(const json& c) {
  Vals v;
  int li = 0;
  for (auto& ln : c["lines"]) { for (auto& f : ln) v[key(li, f)] = f["def"]; li++; }
  return v;
}
// Tallet slik det skal stå i koden. raw: tallet som endres, sto uten punktum, og da får det nye det heller ikke.
// Er tall uten punktum µm, ville Q5000 ellers gått fra 5 mm til 5 meter
inline std::string numF(const std::string& v0, const json& f, bool raw = false) {
  std::string s = nc::trim(v0);
  for (auto& c : s) if (c == ',') c = '.';
  const json& o = f["o"];
  if (s.empty() || o.value("t", 0)) return s;
  char* e = nullptr;
  double d = std::strtod(s.c_str(), &e);
  if (e && *e == 0) { if (o.value("i", 0)) return std::to_string(std::llround(d)); return raw || s.find('.') != std::string::npos ? s : s + "."; }
  return s;
}
// To sifre for hvert felt som er slått sammen i ett tall (P i G276)
inline std::string two(const std::string& raw) {
  std::string x = nc::trim(raw);
  for (auto& ch : x) if (ch == ',') ch = '.';
  std::string s = std::to_string(std::llround(std::strtod(x.c_str(), nullptr)));
  while (s.size() < 2) s = "0" + s;
  return s;
}
// Et antall, et nummer eller en tid i ms må være et helt tall: P0.5 ble til P1, altså 1 ms i stedet for et halvt sekund.
// Feltene som deler P, har to sifre hver
inline void checkWhole(Built& r, const json& f, const std::string& raw) {
  const json& o = f["o"];
  if (!(o.value("i", 0) || o.value("k", 0)) || o.value("t", 0) || nc::trim(raw).empty()) return;
  const double d = nc::parseNum(raw);
  const bool two = o.value("k", 0);
  if (nc::isNil(d) ? two : std::floor(d) != d || (two && (d < 0 || d > 99))) r.bad.push_back(std::string(tr(f["name"].get<std::string>())) + (two ? " (0–99)" : ""));
}
inline std::string inBrackets(const std::string& raw) {
  std::string u = nc::upper(raw);
  u.erase(std::remove_if(u.begin(), u.end(), [](char ch) { return ch == '[' || ch == ']' || ch == '(' || ch == ')'; }), u.end());
  return "[" + u + "]";
}
// En ny syklus
inline Built buildCycle(const json& c, const Vals& v) {
  Built r;
  std::vector<std::string> out;
  std::string g = c["g"];
  int li = 0;
  for (auto& ln : c["lines"]) {
    std::vector<std::string> parts;
    std::string pkA, pkS; int pkIdx = -1;
    bool fixG = false, nG = false;
    for (auto& f : ln) { auto& o = f["o"]; if (o.value("fix", 0) && f["def"].get<std::string>().rfind("G", 0) == 0) fixG = true; if (f["a"] == "G" && o.value("n", 0)) nG = true; }
    if (li == 0 && !fixG && !nG) parts.push_back(g);
    else if (li > 0 && g != "G130" && g != "G148") parts.push_back(g);
    if (g == "G130" && li == 1) parts.push_back("G130");
    for (auto& f : ln) {
      auto& o = f["o"];
      const std::string id = key(li, f);
      std::string raw = o.value("fix", 0) ? f["def"].get<std::string>() : (v.count(id) ? v.at(id) : "");
      if (o.value("r", 0) && nc::trim(raw).empty()) r.err.push_back(tr(f["name"].get<std::string>()));
      if (nc::trim(raw).empty()) continue;
      checkWhole(r, f, raw);
      if (o.value("k", 0)) {
        if (pkIdx < 0) { pkA = f["a"]; parts.push_back(""); pkIdx = (int)parts.size() - 1; }
        pkS += two(raw);
        continue;
      }
      if (o.contains("glue")) { parts.back() += numF(raw, f); continue; }
      if (o.value("br", 0)) { parts.push_back(inBrackets(raw)); continue; }
      parts.push_back(o.value("n", 0) ? raw : f["a"].get<std::string>() + (o.value("fix", 0) ? raw : numF(raw, f)));
    }
    if (pkIdx >= 0) parts[pkIdx] = pkA + pkS;
    out.push_back(nc::join(parts, " "));
    li++;
  }
  if (!c["body"].get<std::string>().empty()) out.push_back(c["body"]);
  std::string after = c["after"];
  if (!after.empty()) {
    auto p = after.find("{ax}");
    if (p != std::string::npos) { std::string ax = v.count("0ax") ? v.at("0ax") : "C"; after.replace(p, 4, ax.empty() ? "C" : ax); }
    out.push_back(after);
  }
  r.code = nc::join(out, "\n");
  return r;
}

// Hvor et felt står på linjen: hele ordet fra s til e, og verdien fra v til e
struct Slot { int s, v, e; };
struct Read { Vals v; std::map<std::string, std::vector<Slot>> at; };
struct Line {
  std::vector<nc::Word> w;
  int b0 = -1, b1 = -1;  // teksten i [ ] (G140)
  int g0 = -1, g1 = -1;  // G-koden til syklusen
  int end = 0;           // slutten på koden, foran en kommentar til slutt
};
inline Line scan(const json& c, const std::string& t) {
  Line L;
  const std::string code = nc::strip(t).code, g = c["g"];
  L.end = (int)nc::trimEnd(code).size();
  if (g == "G140") for (size_t i = 0; i < code.size() && L.b0 < 0; i++) {
    if (code[i] != '[') continue;
    const auto p = i ? code.find_last_not_of(' ', i - 1) : std::string::npos;
    const auto e = code.find(']', i);
    if (e == std::string::npos) break;
    if (p != std::string::npos && !nc::isDig(code[p]) && code[p] != '.' && code[p] != ']') { i = e; continue; }  // X[#1+2.] er en verdi
    L.b0 = (int)i; L.b1 = (int)e + 1;
  }
  const int gc = nc::g10(std::strtod(g.c_str() + 1, nullptr));
  for (auto& w : nc::parse(t)->st.words) {
    if (w.comma || (w.s >= L.b0 && w.s < L.b1)) continue;
    L.w.push_back(w);
    if (w.L == 'G' && w.hasStatic() && L.g0 < 0 && (nc::g10(w.v) == gc || (gc == 120 && nc::g10(w.v) == 130))) { L.g0 = w.s; L.g1 = w.e; }
  }
  return L;
}
inline std::vector<std::string> tokens(const std::string& s) {
  std::vector<std::string> r;
  for (size_t i = 0; i < s.size();) { size_t e = std::min(s.size(), s.find(' ', i)); if (e > i) r.push_back(s.substr(i, e - i)); i = e + 1; }
  return r;
}
// Verdiene i en syklus som står i programmet. Et felt som mangler på linjen, mangler i svaret
inline Read readCycle(const json& c, const std::vector<std::string>& lines) {
  Read r;
  int li = 0;
  for (auto& ln : c["lines"]) {
    if (li >= (int)lines.size()) break;
    const std::string& t = lines[(size_t)li];
    const Line L = scan(c, t);
    std::set<size_t> used;
    auto val = [&](const nc::Word& w) { return nc::trim(t.substr((size_t)w.s + 1, (size_t)(w.e - w.s - 1))); };
    auto put = [&](const std::string& id, const std::string& v, const nc::Word& w) { r.v[id] = v; r.at[id] = {{w.s, w.s + 1, w.e}}; };
    std::vector<const json*> pk;
    for (auto& f : ln) {
      auto& o = f["o"];
      const std::string id = key(li, f);
      if (o.value("fix", 0) || o.contains("glue")) continue;
      if (o.value("k", 0)) { pk.push_back(&f); continue; }
      if (o.value("br", 0)) { if (L.b0 >= 0) { r.v[id] = t.substr((size_t)L.b0 + 1, (size_t)(L.b1 - L.b0 - 2)); r.at[id] = {{L.b0, L.b0, L.b1}}; } continue; }
      if (c["g"] == "G07.1") {  // aksen og radiusen er ett ord: C32.5
        for (auto& w : L.w) if (w.L == 'C' || w.L == 'U') { put("0ax", std::string(1, w.L), w); put("0rr", val(w), w); break; }
        continue;
      }
      if (o.value("n", 0)) {  // valg med hele ord, som G98 eller I0 J1 K0
        for (auto& s : o["s"]) {
          const std::string x = s[0];
          std::vector<Slot> at;
          std::vector<size_t> us;
          const auto tk = tokens(x);
          for (auto& k : tk) for (size_t i = 0; i < L.w.size(); i++) {
            auto& w = L.w[i];
            if (w.L != k[0] || !w.hasStatic() || used.count(i) || std::fabs(w.v - std::strtod(k.c_str() + 1, nullptr)) > 1e-9) continue;
            at.push_back({w.s, w.s + 1, w.e}); us.push_back(i);
            break;
          }
          if (tk.empty() || at.size() != tk.size()) continue;
          r.v[id] = x; r.at[id] = at; used.insert(us.begin(), us.end());
          break;
        }
        continue;
      }
      const std::string a = f["a"];
      for (size_t i = 0; i < L.w.size(); i++) {
        auto& w = L.w[i];
        if (a.empty() || w.L != a[0] || used.count(i)) continue;
        // det kan stå flere M på linjen, og M8 er ikke hullaksen i G130
        if (w.L == 'M' && o.contains("s") && std::none_of(o["s"].begin(), o["s"].end(), [&](const json& s) { return nc::parseNum(s[0].get<std::string>()) == w.v; })) continue;
        used.insert(i);
        put(id, val(w), w);
        break;
      }
    }
    if (!pk.empty()) for (auto& w : L.w) if (w.L == (*pk[0])["a"].get<std::string>()[0]) {
      std::string s = val(w);
      while (s.size() < pk.size() * 2) s = "0" + s;
      for (size_t k = 0; k < pk.size(); k++) put(key(li, *pk[k]), std::to_string(std::atoi(s.substr(k * 2, 2).c_str())), w);
      break;
    }
    li++;
  }
  return r;
}
// Endrer bare ordene som er endret i skjemaet. N-nummer, M-koder, S, K, kommentarer, rekkefølge og alt annet på
// linjene blir stående, og et felt som manglet fordi verdien gjelder fra før, blir ikke lagt til.
inline Built updateCycle(const json& c, std::vector<std::string> lines, const Vals& now) {
  Built r;
  const Read was = readCycle(c, lines);
  struct Ed { int s, e; std::string x; };
  int li = 0;
  for (auto& ln : c["lines"]) {
    if (li >= (int)lines.size()) break;
    std::string& t = lines[(size_t)li];
    const Line L = scan(c, t);
    std::vector<Ed> ed;
    bool before = false;  // feltet hører hjemme foran G-koden (G98/G99)
    for (auto& f : ln) before = before || (f["o"].value("fix", 0) && f["a"] == "G");
    int at = L.g1 >= 0 ? L.g1 : L.end;  // nye ord settes inn etter feltet foran i skjemaet
    bool pack = false;
    std::string pkS;
    auto add = [&](const std::string& w) { if (before && L.g0 >= 0) ed.push_back({L.g0, L.g0, w + " "}); else ed.push_back({at, at, (at > 0 && t[(size_t)at - 1] != ' ' ? " " : "") + w}); };
    auto del = [&](int s, int e) { while (s > 0 && t[(size_t)s - 1] == ' ') s--; if (!s) while (e < (int)t.size() && t[(size_t)e] == ' ') e++; ed.push_back({s, e, ""}); };
    for (auto& f : ln) {
      auto& o = f["o"];
      if (o.value("fix", 0)) {
        if (f["a"] == "G") before = false; else for (auto& w : L.w) if (w.L == f["a"].get<std::string>()[0]) { at = w.e; break; }
        continue;
      }
      const std::string id = key(li, f), a = get(was.v, id), b = get(now, id);
      const auto q = was.at.find(id);
      const bool has = q != was.at.end(), same = a == b;
      if (o.value("r", 0) && b.empty() && !a.empty()) r.err.push_back(tr(f["name"].get<std::string>()));
      if (!same) checkWhole(r, f, b);
      const int next = has && !b.empty() ? q->second.back().e : at;
      if (o.value("k", 0)) { pack = pack || !same; pkS += two(b); if (has) at = next; continue; }
      if (o.contains("glue")) {  // aksen står i feltet foran
        const std::string ax = get(now, "0ax"), w = (ax.empty() ? "C" : ax) + numF(b, f, has && a.find('.') == std::string::npos);
        if (same && ax == get(was.v, "0ax")) {}
        else if (has) ed.push_back({q->second[0].s, q->second[0].e, w});
        else if (!b.empty()) add(w);
      } else if (c["g"] == "G07.1" || same) {}
      else if (o.value("n", 0)) {
        const auto tk = tokens(b);
        for (size_t i = 0; i < tk.size(); i++) {
          if (has) { ed.push_back({q->second[i].s, q->second[i].e, tk[i]}); continue; }
          const nc::Word* w = nullptr;
          if (tk[i][0] != 'G' && tk[i][0] != 'M') for (auto& x : L.w) if (x.L == tk[i][0]) w = &x;
          if (w) ed.push_back({w->s, w->e, tk[i]}); else add(tk[i]);
        }
        if (tk.empty() && has) for (auto& s : q->second) del(s.s, s.e);
      } else {
        const std::string A = f["a"], v = b.empty() ? "" : o.value("br", 0) ? inBrackets(b) : numF(b, f, has && a.find('.') == std::string::npos);
        if (!has) add(A + v);
        else if (b.empty()) del(q->second[0].s, q->second[0].e);
        else ed.push_back({q->second[0].v, q->second[0].e, v});
      }
      if (!before) at = next;
    }
    if (pack) for (auto& f : ln) if (f["o"].value("k", 0)) {
      const auto q = was.at.find(key(li, f));
      if (q != was.at.end()) ed.push_back({q->second[0].v, q->second[0].e, pkS}); else add(f["a"].get<std::string>() + pkS);
      break;
    }
    if (!ed.empty()) {
      std::stable_sort(ed.begin(), ed.end(), [](const Ed& x, const Ed& y) { return x.s < y.s; });
      std::string n;
      int p = 0;
      for (auto& x : ed) { if (x.s > p) n += t.substr((size_t)p, (size_t)(x.s - p)); n += x.x; p = std::max(p, x.e); }
      t = n + t.substr((size_t)p);
    }
    li++;
  }
  r.code = nc::join(lines, "\n");
  return r;
}

// Borsyklusene for fres og hullmønstrene er Mazaks. I G-kodesystem A er G73, G74 og G76 dreiesykluser, G83–G89 har C i
// stedet for Y, G98/G99 er mating, og G35 og G36 er noe helt annet. Der skal veiviseren ikke røre dem.
inline bool fits(const json& c, const std::string& ctl) {
  const nc::MachineDef& m = nc::machineDef(ctl);
  if (m.osp) return false;  // syklusene er skrevet for Fanuc og Mazak
  if (m.mill) return c["grp"] == N_("Borsykluser (fres)") || (m.mazatrol && c["grp"] == N_("Hullmønster"));
  return !m.sysA || (c["grp"] != N_("Borsykluser (fres)") && c["grp"] != N_("Hullmønster"));
}
struct Hit { const json* c; int s, n; };
inline std::optional<Hit> cycleAt(const json& C, const std::vector<std::string>& lines, int i, const std::string& ctl) {
  auto has = [](const std::string& t, const std::string& g) { return nc::parse(t)->hasG(nc::g10(std::strtod(g.c_str() + 1, nullptr))); };
  for (auto& c : C) {
    int n = (int)c["lines"].size();
    if (!n || !fits(c, ctl)) continue;
    std::string g = c["g"];
    for (int s = std::max(0, i - n + 1); s <= i; s++) {
      if (s + n > (int)lines.size()) continue;
      if (g == "G130") { if (has(lines[s + 1], "G130")) return Hit{&c, s, n}; continue; }
      if (g == "G148") { if (has(lines[s], "G148")) return Hit{&c, s, n}; continue; }
      if (g == "G12") { auto b = nc::parse(lines[s]); if ((b->hasG(120) || b->hasG(130)) && nc::upper(nc::strip(lines[s]).code).find('I') != std::string::npos) return Hit{&c, s, n}; continue; }
      bool all = true;
      for (int k = 0; k < n; k++) if (!has(lines[s + k], g)) all = false;
      if (all) {
        bool hp = n == 1;
        if (!hp) { auto b = nc::parse(lines[s + n - 1]); hp = b->word('P') || b->word('Q'); }  // G274 kan mangle P
        if (hp) return Hit{&c, s, n};
      }
    }
  }
  return std::nullopt;
}
}  // namespace cyc
