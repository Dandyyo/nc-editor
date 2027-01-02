#include "settings.h"

#include <algorithm>
#include <cmath>

#include "../engine/i18n.h"
#include "../engine/machinefile.h"
#include "../engine/machines.h"

using namespace nc;

std::map<std::string, std::array<double, 3>> smaxDefaults() {
  std::map<std::string, std::array<double, 3>> r;
  for (auto& m : machines()) if (m.smax[0] > 0 || m.smax[1] > 0) r[m.id] = {m.smax[0], m.smax[1], m.smax[2]};
  return r;
}
// Standardsnuttene på norsk og engelsk
static std::vector<std::pair<json, json>> bothSnippets() {
  std::vector<std::pair<json, json>> r;
  auto add = [&](const std::string& name, const std::string& ctl, const std::string& text) {
    const char* e = i18n::find(name);
    r.push_back({{{"name", name}, {"ctl", ctl}, {"text", text}}, {{"name", e ? e : name}, {"ctl", ctl}, {"text", i18n::comments(text, true)}}});
  };
  for (auto& m : machines()) for (auto& [n, t] : m.snippets) add(n, m.id, t);
  add(N_("Operasjonskommentar"), "", std::string("( ------------------------------ )\n") + N_("( OPERASJON: )") + "\n( ------------------------------ )");
  add(N_("Valgfri stopp"), "", "M1");
  return r;
}
json defaultSnippets() {
  json r = json::array();
  for (auto& [nb, en] : bothSnippets()) r.push_back(i18n::en ? en : nb);
  return r;
}

void restoreSnippets(json& s) {
  // en urørt standardsnutt på det andre språket er den samme snutten, og blir byttet ut der den står
  for (auto& [nb, en] : bothSnippets()) {
    const json& d = i18n::en ? en : nb;
    json r = json::array();
    bool has = false;
    for (auto& x : s) {
      auto is = [&, &nb = nb, &en = en](const char* k) { const auto v = x.value(k, ""); return v == nb[k] || v == en[k]; };
      if (!is("ctl") || !is("name") || !is("text")) r.push_back(x);
      else if (!has) { r.push_back(d); has = true; }
    }
    if (!has) r.push_back(d);
    s = r;
  }
}

void setLanguage(Settings& o, const std::string& l) {
  const bool std_ = o.snippets == defaultSnippets(), tail = o.tail == tr(TAIL_STD);
  o.lang = l == "en" ? "en" : "nb";
  i18n::en = o.lang == "en";
  if (std_) o.snippets = defaultSnippets();
  if (tail) o.tail = tr(TAIL_STD);
}

/* ---------- Feltene: brukes både til lesing og skriving ---------- */
template <class O, class F> static void fields(O& o, F& f, Settings*) {
  f("calc", o.calc); f("skip", o.skip); f("hx", o.hx); f("hy", o.hy); f("hz", o.hz); f("links", o.links); f("tail", o.tail);
  f("fs", o.fs, 9, 32); f("ui", o.ui, 0.7, 2.5); f("eol", o.eol); f("mach", o.mach); f("theme", o.theme); f("lang", o.lang);
  f("side", o.side); f("plot", o.plot); f("split", o.split); f("rap", o.rap); f("tcpT", o.tcpT);
  f("tab", o.tab); f("flt", o.flt); f("col", o.col, 0, 4); f("speed", o.speed, 0, 4.5); f("sideW", o.sideW, 50, 4000); f("plotW", o.plotW, 0.05, 0.95);
  f("winW", o.winW, 400, 20000); f("winH", o.winH, 300, 20000); f("winX", o.winX); f("winY", o.winY); f("winMax", o.winMax);
  f("start", o.start); f("view", o.view); f("kinds", o.kinds); f("recent", o.recent); f("lim", o.lim);
  f("ckLoad", o.ckLoad); f("loadF", o.loadF, 1.1, 4); f("loadVal", o.loadVal, 0, LOAD_N - 1);
  f("stopLim", o.stopLim); f("stopTool", o.stopTool); f("stopM0", o.stopM0); f("stopZ", o.stopZ); f("stopStock", o.stopStock); f("stopZv", o.stopZv);
  f("ribbon", o.ribbon); f("ribbonMin", o.ribbonMin); f("dests", o.dests);
  f("ckCss", o.ckCss); f("ckComp", o.ckComp); f("ckDir", o.ckDir); f("smax", o.smax); f("minimap", o.minimap);
  f("matSim", o.matSim); f("opPath", o.opPath); f("holdMode", o.holdMode, 0, 2); f("showComp", o.showComp); f("spinCheck", o.spinCheck);
  f("arcTol", o.arcTol, 0.001, 1); f("toolR", o.toolR); f("tools", o.tools); f("myTools", o.myTools);
  f("section", o.section); f("solidFine", o.solidFine); f("solidCol", o.solidCol, 0, 2); f("snippets", o.snippets);
  f("watches", o.watches); f("dbgCond", o.dbgCond); f("dbgCondOn", o.dbgCondOn); f("histKeep", o.histKeep, 5, 500); f("time", o.time);
}
template <class O, class F> static void fields(O& o, F& f, Dest*) {
  f("name", o.name); f("dir", o.dir); f("ext", o.ext); f("nameMode", o.nameMode, 0, 1); f("eol", o.eol); f("enc", o.enc); f("check", o.check);
}
template <class O, class F> static void fields(O& o, F& f, LimSet*) {
  f("on", o.on); f("sys", o.sys); f("x0", o.x0); f("x1", o.x1); f("y0", o.y0); f("y1", o.y1); f("z0", o.z0); f("z1", o.z1);
  f("b0", o.b0); f("b1", o.b1); f("c0", o.c0); f("c1", o.c1); f("ax", o.ax);
}
template <class O, class F> static void fields(O& o, F& f, Stock*) {
  f("on", o.on); f("cyl", o.cyl); f("d", o.d); f("id", o.id); f("l", o.l); f("z", o.z); f("x0", o.x0); f("x1", o.x1); f("y0", o.y0); f("y1", o.y1); f("z0", o.z0); f("z1", o.z1);
  f("sub", o.sub); f("subL", o.subL); f("subC", o.subC); f("subMir", o.subMir);
}
template <class O, class F> static void fields(O& o, F& f, Chuck*) {  // tall utenfor grensene brukes ikke
  f("on", o.on); f("size", o.size, 0, 15); f("jaw", o.jaw, 0, 4); f("od", o.od, 20, 2000); f("h", o.h, 5, 1000); f("bore", o.bore, 0, 1000);
  f("jl", o.jl, 5, 1000); f("jw", o.jw, 2, 1000); f("jh", o.jh, 2, 1000); f("n", o.n, 1, 12); f("ang", o.ang, -360, 360); f("grip", o.grip, 0.5, 500);
  f("z", o.z, -5000, 5000); f("d", o.d, 1, 2000); f("r", o.r, 0, 1000); f("top", o.top, 0, 200); f("sod", o.sod, 20, 2000); f("gap", o.gap, 0, 100);
  f("each", o.each); f("ja", o.ja); f("jr", o.jr);
}
template <class O, class F> static void fields(O& o, F& f, ModelRef*) {
  f("path", o.path); f("axis", o.axis, 0, 5); f("c", o.c, -1e4, 1e4); f("x", o.x, -1e4, 1e4); f("y", o.y, -1e4, 1e4); f("z", o.z, -1e4, 1e4); f("inch", o.inch); f("tol", o.tol, 0.001, 1e4);
}
template <class O, class F> static void fields(O& o, F& f, TimeCfg*) { for (auto& t : TIME_FIELDS) f(t.key, o.*t.p, t.lo, t.hi); }

/* ---------- Lesing ---------- */
static bool rd(const json& j, bool& v) { if (!j.is_boolean()) return false; v = j.get<bool>(); return true; }
static bool rd(const json& j, double& v) { if (!j.is_number()) return false; v = j.get<double>(); return std::isfinite(v); }
static bool rd(const json& j, float& v) { double d; if (!rd(j, d)) return false; v = (float)d; return true; }
static bool rd(const json& j, int& v) { double d; if (!rd(j, d) || std::fabs(d) > 2e9) return false; v = (int)d; return true; }
static bool rd(const json& j, std::string& v) { if (!j.is_string()) return false; v = j.get<std::string>(); return true; }
static bool rd(const json& j, ToolDef& v) { return toolFromJson(j, v); }
template <size_t N> static bool rd(const json& j, bool (&v)[N]) { if (!j.is_array()) return false; for (size_t i = 0; i < N && i < j.size(); i++) rd(j[i], v[i]); return true; }
static bool rd(const json& j, std::array<double, 3>& v) {
  if (!j.is_array() || j.size() != 3) return false;
  for (size_t i = 0; i < 3; i++) if (double d; rd(j[i], d)) v[i] = std::max(0.0, std::min(1e6, d));
  return true;
}
static bool rd(const json& j, std::array<double, Chuck::MAX>& v) {  // tomme plasser er null
  if (!j.is_array()) return false;
  for (size_t i = 0; i < v.size() && i < j.size(); i++) if (double d; rd(j[i], d) && std::fabs(d) <= 1000) v[i] = d;
  return true;
}
struct Reader;
static bool rd(const json& j, std::set<std::string>& v);
static bool rd(const json& j, json& v);
template <class T> static bool rd(const json& j, std::vector<T>& v);
template <class T> static bool rd(const json& j, std::map<std::string, T>& v);
template <class T> static auto rd(const json& j, T& v) -> decltype(fields(v, std::declval<Reader&>(), (T*)nullptr), true);
struct Reader {
  const json& j;
  bool strict = false;  // tall utenfor grensene: hopp over i stedet for å klemme
  template <class T> void operator()(const char* k, T& v) { auto i = j.find(k); if (i != j.end()) rd(*i, v); }
  template <class T> void operator()(const char* k, T& v, double lo, double hi) {
    auto i = j.find(k); double d;
    if (i == j.end() || !rd(*i, d) || (strict && !(d >= lo && d <= hi))) return;
    v = (T)std::max(lo, std::min(hi, d));
  }
};
template <class T> static auto rd(const json& j, T& v) -> decltype(fields(v, std::declval<Reader&>(), (T*)nullptr), true) {
  if (!j.is_object()) return false;
  Reader r{j}; fields(v, r, (T*)nullptr);
  return true;
}
static void fresh(const std::string& k, TimeCfg& v) { v = timeDefaults(k); }
template <class T> static void fresh(const std::string&, T&) {}
// Lister og oppslag erstatter det som var der, så to lesinger ikke gir dobbelt opp. Oppslag beholder standardverdier som ikke er i filen
template <class T> static bool rd(const json& j, std::vector<T>& v) {
  if (!j.is_array()) return false;
  v.clear();
  std::set<std::string> seen;  // versjon 2.8.0 og eldre doblet listene ved hver start
  for (auto& x : j) { T t; if (rd(x, t) && seen.insert(dumpSafe(x)).second) v.push_back(std::move(t)); }
  return true;
}
static bool rd(const json& j, std::set<std::string>& v) { if (!j.is_array()) return false; v.clear(); for (auto& x : j) if (x.is_string()) v.insert(x.get<std::string>()); return true; }
template <class T> static bool rd(const json& j, std::map<std::string, T>& v) {
  if (!j.is_object()) return false;
  for (auto& [k, x] : j.items()) { T t{}; fresh(k, t); if (rd(x, t)) v[k] = std::move(t); }
  return true;
}
static bool rd(const json& j, json& v) {  // kodesnutter
  if (!j.is_array()) return false;
  v = json::array();
  for (auto& x : j) {
    std::string n, c, t;
    if (!x.is_object() || !x.contains("name") || !x.contains("text") || !rd(x["name"], n) || !rd(x["text"], t)) continue;
    if (x.contains("ctl")) rd(x["ctl"], c);
    v.push_back({{"name", n}, {"ctl", c}, {"text", t}});
  }
  return true;
}

/* ---------- Skriving ---------- */
template <class T> static json wr(const T& v);
struct Writer {
  json j = json::object();
  template <class T> void operator()(const char* k, const T& v) { j[k] = wr(v); }
  template <class T> void operator()(const char* k, const T& v, double, double) { j[k] = v; }
};
template <class T, class = void> struct HasFields : std::false_type {};
template <class T> struct HasFields<T, decltype(fields(std::declval<const T&>(), std::declval<Writer&>(), (T*)nullptr))> : std::true_type {};
static json wrOne(const ToolDef& d) { return toolToJson(d); }
template <class T> static json wrOne(const std::vector<T>& v) { json a = json::array(); for (auto& x : v) a.push_back(wr(x)); return a; }
template <class T> static json wrOne(const std::map<std::string, T>& v) { json a = json::object(); for (auto& [k, x] : v) a[k] = wr(x); return a; }
template <class T> static json wrOne(const T& v) { return json(v); }
template <class T> static json wr(const T& v) {
  if constexpr (HasFields<T>::value) { Writer w; fields(v, w, (T*)nullptr); return w.j; }
  else return wrOne(v);
}

void readSettings(const json& j, Settings& o) {
  if (!j.is_object()) return;
  rd(j, o);
  if (o.kinds.empty()) o.kinds.insert("tool");
  if (!validMachineId(o.mach)) o.mach = "auto";  // mangler filen til en egen maskin akkurat nå, huskes valget likevel
  if (o.lang != "en") o.lang = "nb";
  if (o.recent.size() > RECENT_N) o.recent.resize(RECENT_N);
  // «Sikker start» for NTX hadde G90 til og med 2.13.2. Det er en dreiesyklus der, så snutter som er lagret uendret, får den nye teksten
  for (auto& x : o.snippets) if (x["ctl"] == "ntx" && x["text"] == "G21 G90 G40 G80 G49\nG18\nG53 X0. Y0.\nG53 Z0.") x["text"] = machineDef("ntx").snippets[0].second;
  for (auto i = o.toolR.begin(); i != o.toolR.end();) i = i->second > 0 ? std::next(i) : o.toolR.erase(i);
}
json writeSettings(const Settings& o) {
  json j = wr(o);
  // tider og kodesnutter som er lik standarden, lagres ikke. Da får brukeren med seg bedre standardverdier i neste versjon
  for (auto& [k, c] : o.time) if (timeJson(c) == timeJson(timeDefaults(k))) j["time"].erase(k);
  for (auto& [k, c] : o.smax) if (const auto& m = machineDef(k); m.id == k && std::equal(c.begin(), c.end(), m.smax)) j["smax"].erase(k);
  if (!o.snippets.is_array() || o.snippets == defaultSnippets()) j.erase("snippets");
  return j;
}
json mergeSettings(const json& base0, const json& mine0, const json& disk0) {
  if (!disk0.is_object()) return mine0;
  // snutter som er lik standarden, står ikke i filen. Her settes de inn, så lister som er endret hver for seg, kan sammenlignes
  const json std_ = defaultSnippets();
  auto full = [&](json j) { if (j.is_object() && (!j.contains("snippets") || !j["snippets"].is_array())) j["snippets"] = std_; return j; };
  const json base = full(base0), mine = full(mine0), disk = full(disk0);
  const json none;
  auto get = [&](const json& j, const std::string& k) -> const json& { if (!j.is_object()) return none; auto i = j.find(k); return i == j.end() ? none : *i; };
  auto list = [](const json& j) { return j.is_array() && std::all_of(j.begin(), j.end(), [](const json& x) { return x.is_string() || x.is_object(); }); };
  auto in = [](const json& l, const json& x) { return l.is_array() && std::find(l.begin(), l.end(), x) != l.end(); };
  json out = mine;
  for (auto& [k, m] : mine.items()) {
    const json &d = get(disk, k), &b = get(base, k);
    json& o = out[k];
    if (d.is_null() || m == d) continue;
    if (m == b) o = d;
    else if (m.is_object() && d.is_object()) {  // oppslag (grenser, tider, verktøy …): hver oppføring for seg
      for (auto& [e, x] : d.items()) if (get(m, e).is_null() && get(b, e).is_null()) o[e] = x;  // lagt til der
      for (auto& [e, x] : m.items()) if (x == get(b, e)) { if (get(d, e).is_null()) o.erase(e); else o[e] = d[e]; }
    } else if (list(m) && list(d)) {  // lister (snutter, egne verktøy, maskinmapper …): ta med det som er lagt til der, og fjern det som er fjernet der
      o = json::array();
      if (k == "recent") {  // nyeste først: det som er åpnet her siden sist, så resten i rekkefølgen filen har
        for (auto& x : m) { if (b.is_array() && !b.empty() && x == b[0]) break; o.push_back(x); }
        for (auto& x : d) if ((in(m, x) || !in(b, x)) && !in(o, x) && o.size() < RECENT_N) o.push_back(x);
        continue;
      }
      for (auto& x : m) if (!in(b, x) || in(d, x)) o.push_back(x);
      for (auto& x : d) if (!in(b, x) && !in(m, x)) o.push_back(x);
    }
  }
  if (out["snippets"] == std_) out.erase("snippets");
  return out;
}
json timeJson(const TimeCfg& c) { return wr(c); }
json stockJson(const Stock& s) {
  json j = wr(s);
  if (s.chSet) for (auto& c : s.ch) j["ch"].push_back(wr(c));
  return j;
}
Stock stockFrom(const json& j) {
  Stock s;
  rd(j, s);
  if (j.contains("ch") && j["ch"].is_array() && j["ch"].size() == 2) {
    s.chSet = true;
    for (size_t q = 0; q < 2; q++) if (j["ch"][q].is_object()) { Reader r{j["ch"][q], true}; fields(s.ch[q], r, (Chuck*)nullptr); for (double& x : s.ch[q].jr) if (x < 0) x = NIL; }
  }
  return s;
}
json chuckJson(const Chuck& c) { return wr(c); }
json modelJson(const ModelRef& r) { return wr(r); }
ModelRef modelFrom(const json& j) { ModelRef r; rd(j, r); return r; }
