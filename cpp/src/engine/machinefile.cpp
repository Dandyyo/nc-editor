#include "machinefile.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>

#include "../../third_party/json/json.hpp"
#include "i18n.h"
#include "util.h"

using ordered = nlohmann::ordered_json;
using json = ordered;

namespace nc {

namespace {
const json& J(const MachineFile& f) { return *static_cast<const json*>(f.json.get()); }

// Det nærmeste av de kjente ordene, når det bare er en skrivefeil unna
std::string nearest(const std::string& w, const std::vector<std::string>& l) {
  std::string best; size_t bd = 99;
  for (auto& k : l) {
    std::vector<size_t> a(k.size() + 1), b(k.size() + 1);
    for (size_t j = 0; j <= k.size(); j++) a[j] = j;
    for (size_t i = 1; i <= w.size(); i++) {
      b[0] = i;
      for (size_t j = 1; j <= k.size(); j++) b[j] = std::min({a[j] + 1, b[j - 1] + 1, a[j - 1] + (up(w[i - 1]) == up(k[j - 1]) ? 0 : 1)});
      std::swap(a, b);
    }
    if (a[k.size()] < bd) { bd = a[k.size()]; best = k; }
  }
  return bd <= std::max<size_t>(1, w.size() / 3) ? best : "";
}
std::string unknown(const std::string& where, const std::string& w, const std::vector<std::string>& l) {
  const std::string n = nearest(w, l);
  return where + ": " + tr("kjenner ikke «") + w + tr("»") + "." + (n.empty() ? std::string(tr(" Kan være ")) + join(l, ", ") : std::string(tr(" Mente du «")) + n + tr("»?"));
}
struct Bad { std::string msg; };

const std::vector<std::string> ROLE = {"auto", "tool", "main", "sub"};  // -1, 0, 1, 2
int role(const std::string& at, const json& j, bool autoOk) {
  std::vector<std::string> l(ROLE.begin() + (autoOk ? 0 : 1), ROLE.end());
  if (!j.is_string()) throw Bad{at + ": " + tr("skal være ") + join(l, ", ")};
  auto it = std::find(l.begin(), l.end(), j.get<std::string>());
  if (it == l.end()) throw Bad{unknown(at, j.get<std::string>(), l)};
  return (int)(it - l.begin()) + (autoOk ? -1 : 0);
}
int mcode(const std::string& at, const json& j) {
  const double v = j.is_number() ? j.get<double>() : NIL;
  if (isNil(v) || v != std::floor(v) || v < 0 || v > 99999) throw Bad{at + ": " + tr("skal være nummeret på en M-kode, uten M")};
  return (int)v;
}
int mkey(const std::string& at, std::string k) {
  if (!k.empty() && up(k[0]) == 'M') k = k.substr(1);
  if (k.empty() || k.size() > 5 || !std::all_of(k.begin(), k.end(), isDig)) throw Bad{at + ": " + tr("skal være nummeret på en M-kode, uten M")};
  return (int)toLL(k);
}

// Feltene beskrives én gang, i fields(). Reader og Writer går gjennom den samme beskrivelsen
struct Reader {
  const json* o;            // objektet som leses nå. nullptr når delen mangler i filen
  std::string at;           // stedet, til feilmeldinger
  std::vector<std::string> known;
  std::vector<std::pair<std::string, std::string>>* words;
  const json* get(const char* k) { known.push_back(k); if (!o) return nullptr; auto i = o->find(k); return i == o->end() ? nullptr : &*i; }
  std::string path(const std::string& k) const { return at.empty() ? k : at + "." + k; }
  void done() { if (o) for (auto& [k, v] : o->items()) if (std::find(known.begin(), known.end(), k) == known.end()) throw Bad{unknown(at.empty() ? tr("filen") : at, k, known)}; }

  template <class F> void sec(const char* k, F f) {
    const json* j = get(k);
    if (j && !j->is_object()) throw Bad{path(k) + ": " + tr("skal være en gruppe i { }")};
    Reader r{j, path(k), {}, words};
    f(r);
    r.done();
  }
  void b(const char* k, bool& v) { if (auto j = get(k)) { if (!j->is_boolean()) throw Bad{path(k) + ": " + tr("skal være true eller false")}; v = j->get<bool>(); } }
  void num(const char* k, double& v, double lo, double hi) {
    auto j = get(k); if (!j) return;
    const double x = j->is_number() ? j->get<double>() : NIL;
    if (!(x >= lo && x <= hi)) throw Bad{path(k) + ": " + tr("skal være et tall fra ") + fmt(lo) + tr(" til ") + fmt(hi)};
    v = x;
  }
  std::string str(const std::string& p, const json& j) {  // tekst, eller {"nb": …, "en": …}
    if (j.is_string()) return j.get<std::string>();
    if (j.is_object() && j.size() == 2 && j.contains("nb") && j.contains("en") && j["nb"].is_string() && j["en"].is_string()) {
      const std::string nb = j["nb"], en = j["en"];
      if (words) words->push_back({nb, en});
      return nb;
    }
    throw Bad{p + ": " + tr("skal være en tekst i anførselstegn, eller {\"nb\": \"…\", \"en\": \"…\"}")};
  }
  void s(const char* k, std::string& v) { if (auto j = get(k)) v = str(path(k), *j); }
  // Ett av flere ord
  void pick(const char* k, const std::vector<std::string>& l, int now, const std::function<void(int)>& set) {
    (void)now;
    auto j = get(k); if (!j) return;
    if (!j->is_string()) throw Bad{path(k) + ": " + tr("skal være ") + join(l, ", ")};
    auto it = std::find(l.begin(), l.end(), j->get<std::string>());
    if (it == l.end()) throw Bad{unknown(path(k), j->get<std::string>(), l)};
    set((int)(it - l.begin()));
  }
  void codes(const char* k, std::vector<int>& v) {
    auto j = get(k); if (!j) return;
    if (!j->is_array()) throw Bad{path(k) + ": " + tr("skal være en liste i [ ]")};
    v.clear(); for (auto& x : *j) v.push_back(mcode(path(k), x));
  }
  void code(const char* k, int& v) { if (auto j = get(k)) v = mcode(path(k), *j); }
  void range(const char* k, int& lo, int& hi) {
    auto j = get(k); if (!j) return;
    if (j->is_array() && j->empty()) { lo = 0; hi = -1; return; }
    if (!j->is_array() || j->size() != 2) throw Bad{path(k) + ": " + tr("skal være to tall: [første, siste]")};
    lo = mcode(path(k), (*j)[0]); hi = mcode(path(k), (*j)[1]);
    if (lo > hi) throw Bad{path(k) + ": " + tr("skal være to tall: [første, siste]")};
  }
  void start(const char* k, std::vector<std::pair<int, int>>& v) {
    auto j = get(k); if (!j) return;
    if (!j->is_object()) throw Bad{path(k) + ": " + tr("skal være en gruppe i { }")};
    v.clear();
    for (auto& [c, r] : j->items()) {
      const int m = mkey(path(k), c);
      if (m % 10 != 3 && m % 10 != 4) throw Bad{path(k) + ": M" + std::to_string(m) + tr(" – koden må ende på 3 (med klokken) eller 4 (mot klokken)")};
      v.push_back({m, role(path(k) + "." + c, r, true)});
    }
  }
  void stop(const char* k, std::vector<std::pair<int, int>>& v) {
    auto j = get(k); if (!j) return;
    if (!j->is_object()) throw Bad{path(k) + ": " + tr("skal være en gruppe i { }")};
    v.clear();
    for (auto& [c, r] : j->items()) {
      const int m = mkey(path(k), c);
      if (!r.is_array()) v.push_back({m, role(path(k) + "." + c, r, false)});
      else for (auto& x : r) v.push_back({m, role(path(k) + "." + c, x, false)});
    }
  }
  void lines(const char* k, std::vector<std::string>& v) {
    auto j = get(k); if (!j) return;
    if (!j->is_array()) throw Bad{path(k) + ": " + tr("skal være en liste i [ ]")};
    v.clear();
    for (auto& x : *j) { if (!x.is_string() || trim(x.get<std::string>()).empty()) throw Bad{path(k) + ": " + tr("skal være tekster i anførselstegn")}; v.push_back(x); }
  }
  template <class T, class F> void list(const char* k, std::vector<T>& v, F f) {
    auto j = get(k); if (!j) return;
    if (!j->is_array()) throw Bad{path(k) + ": " + tr("skal være en liste i [ ]")};
    v.clear();
    for (size_t i = 0; i < j->size(); i++) {
      const std::string p = path(k) + "[" + std::to_string(i + 1) + "]";
      if (!(*j)[i].is_object()) throw Bad{p + ": " + tr("skal være en gruppe i { }")};
      Reader r{&(*j)[i], p, {}, words};
      T t; f(r, t); r.done(); v.push_back(std::move(t));
    }
  }
  void text(const char* k, std::string& v) {  // én tekst, eller en liste med linjer
    auto j = get(k); if (!j) return;
    if (!j->is_array()) { v = str(path(k), *j); return; }
    std::vector<std::string> l; lines(k, l); v = join(l, "\n");
  }
  void req(const char* k, const std::string& v) { if (v.empty()) throw Bad{path(k) + ": " + tr("mangler")}; }
};

struct Writer {
  json o = json::object();
  template <class F> void sec(const char* k, F f) { Writer w; f(w); o[k] = w.o; }
  void b(const char* k, bool& v) { o[k] = v; }
  void num(const char* k, double& v, double, double) { o[k] = v == std::floor(v) && std::fabs(v) < 1e15 ? json((long long)v) : json(v); }
  static json str(const std::string& v) { const char* e = i18n::find(v); return e && v != e ? json{{"nb", v}, {"en", e}} : json(v); }
  void s(const char* k, std::string& v) { o[k] = str(v); }
  void pick(const char* k, const std::vector<std::string>& l, int now, const std::function<void(int)>&) { o[k] = l[(size_t)now]; }
  void codes(const char* k, std::vector<int>& v) { o[k] = v; }
  void code(const char* k, int& v) { o[k] = v; }
  void range(const char* k, int& lo, int& hi) { o[k] = lo <= hi ? json{lo, hi} : json::array(); }
  void start(const char* k, std::vector<std::pair<int, int>>& v) { json j = json::object(); for (auto& x : v) j[std::to_string(x.first)] = ROLE[(size_t)x.second + 1]; o[k] = j; }
  void stop(const char* k, std::vector<std::pair<int, int>>& v) {
    json j = json::object();
    for (auto& x : v) { auto& e = j[std::to_string(x.first)]; const auto& r = ROLE[(size_t)x.second + 1]; if (e.is_null()) e = r; else { if (!e.is_array()) e = json::array({e}); e.push_back(r); } }
    o[k] = j;
  }
  void lines(const char* k, std::vector<std::string>& v) { o[k] = v; }
  template <class T, class F> void list(const char* k, std::vector<T>& v, F f) { json a = json::array(); for (auto& t : v) { Writer w; f(w, t); a.push_back(w.o); } o[k] = a; }
  void text(const char* k, std::string& v) { o[k] = v.find('\n') == std::string::npos ? json(v) : json(splitLines(v)); }
  void req(const char*, const std::string&) {}
};

template <class F> void fields(F& f, MachineDef& d) {
  f.s("name", d.name); f.s("maker", d.maker);
  f.pick("type", {"lathe", "turn-mill", "mill"}, d.mill ? 2 : d.mt ? 1 : 0, [&](int i) { d.mill = i == 2; d.mt = i == 1; });
  f.s("note", d.note); f.s("source", d.source);
  f.sec("control", [&](auto& c) {
    c.pick("dialect", {"fanuc", "mazak", "okuma-osp"}, d.osp ? 2 : d.mazatrol ? 1 : 0, [&](int i) { d.mazatrol = i == 1; d.osp = i == 2; });
    c.pick("gcode_system", {"A", "B"}, d.sysA ? 0 : 1, [&](int i) { d.sysA = i == 0; });
    c.pick("speed_limit", {"G50", "G92"}, d.g92S ? 1 : 0, [&](int i) { d.g92S = i == 1; });
    c.range("wait_m", d.waitLo, d.waitHi);
    c.s("axis_order", d.sysAx);
    c.b("tool_change_g361", d.g361); c.b("peck_fraction", d.peckFrac); c.b("g75_drilling", d.g75bore);
    c.b("two_turrets_g109", d.g109); c.b("matrix", d.matrix);
    c.b("speed_in_p", d.speedP); c.b("g14_sub_spindle", d.g14sub);
  });
  f.sec("axes", [&](auto& c) { c.num("b_zero_angle", d.b0, -180, 180); c.b("u_is_c2", d.uIsC); c.b("tcp_option", d.tcpOpt); c.b("tailstock", d.tail); });
  f.sec("spindles", [&](auto& c) {
    c.start("start", d.spin); c.stop("stop", d.stop); c.b("tool_codes_known", d.millKnown);
    c.code("select_main", d.sub1); c.code("select_sub", d.sub2); c.codes("c_axis_off", d.cOff);
    c.sec("max_rpm", [&](auto& r) { r.num("tool", d.smax[0], 0, 1e6); r.num("main", d.smax[1], 0, 1e6); r.num("sub", d.smax[2], 0, 1e6); });
  });
  f.sec("time", [&](auto& c) { for (auto& t : TIME_FIELDS) c.num(t.key, d.time.*t.p, t.lo, t.hi); });
  f.sec("limits", [&](auto& c) { c.s("label", d.lim.label); c.s("tip", d.lim.tip); c.s("b_min", d.lim.b0); c.s("b_max", d.lim.b1); c.s("y_min", d.lim.y0); c.s("y_max", d.lim.y1); });
  f.sec("chuck_inch", [&](auto& c) { double a = d.chuck[0], b = d.chuck[1]; c.num("main", a, 1, 60); c.num("sub", b, 1, 60); d.chuck[0] = (int)a; d.chuck[1] = (int)b; });
  f.lines("detect", d.detect);
  f.s("lookup", d.ref);
  f.list("codes", d.codes, [](auto& c, MachineDef::Code& x) { c.s("code", x.code); c.s("title", x.title); c.s("help", x.help); c.text("insert", x.insert); c.req("code", x.code); c.req("title", x.title); if (x.insert.empty()) x.insert = x.code; });
  f.list("snippets", d.snippets, [](auto& c, std::pair<std::string, std::string>& x) { c.s("name", x.first); c.text("code", x.second); c.req("name", x.first); c.req("code", x.second); });
}
// Det i a som er ulikt b. Grupper sammenlignes felt for felt, men M-kodene for start og stopp hører sammen og skrives hele
json diff(const json& a, const json& b) {
  json r = json::object();
  for (auto& [k, v] : a.items()) {
    if (!b.contains(k)) { r[k] = v; continue; }
    if (v == b[k]) continue;
    r[k] = v.is_object() && k != "start" && k != "stop" && !v.contains("nb") && b[k].is_object() ? diff(v, b[k]) : v;
  }
  return r;
}
// Som json.dump(2), men korte lister og grupper av enkle verdier står på én linje
void pretty(const json& j, std::string& o, int in) {
  const auto ERR = json::error_handler_t::replace;
  const std::string one = j.dump(-1, ' ', false, ERR);
  const bool box = j.is_array() || j.is_object();
  bool flat = true;
  if (box) for (auto& v : j) if (v.is_array() || v.is_object()) flat = false;
  if (!box || j.empty() || (flat && in > 0 && one.size() < 100 && (j.is_array() ? !j[0].is_string() : j.contains("nb") || one.size() < 90))) {
    if (!box || j.empty()) { o += one; return; }
    o += j.is_array() ? "[" : "{";
    bool first = true;
    for (auto& [k, v] : j.items()) { if (!first) o += ", "; first = false; if (j.is_object()) o += json(k).dump(-1, ' ', false, ERR) + ": "; o += v.dump(-1, ' ', false, ERR); }
    o += j.is_array() ? "]" : "}";
    return;
  }
  const std::string pad(size_t(in + 1) * 2, ' ');
  o += j.is_array() ? "[\n" : "{\n";
  bool first = true;
  for (auto& [k, v] : j.items()) { if (!first) o += ",\n"; first = false; o += pad; if (j.is_object()) o += json(k).dump(-1, ' ', false, ERR) + ": "; pretty(v, o, in + 1); }
  o += "\n" + std::string((size_t)in * 2, ' ') + (j.is_array() ? "]" : "}");
}
}  // namespace

bool validMachineId(const std::string& id) { return !id.empty() && id.size() <= 60 && id != "auto" && id != "mill" && id != "lathe" && id != "mazt" && std::all_of(id.begin(), id.end(), [](char c) { return (c >= 'a' && c <= 'z') || isDig(c) || c == '-' || c == '_'; }); }
std::string machineIdFrom(const std::string& name) {
  static const std::pair<const char*, const char*> N[] = {{"æ", "ae"}, {"ø", "o"}, {"å", "a"}, {"Æ", "ae"}, {"Ø", "o"}, {"Å", "a"}, {"ä", "a"}, {"ö", "o"}, {"ü", "u"}, {"Ä", "a"}, {"Ö", "o"}, {"Ü", "u"}};
  std::string s = name, r;
  for (auto& [a, b] : N) for (size_t i; (i = s.find(a)) != std::string::npos;) s.replace(i, std::string(a).size(), b);
  for (char c : lower(s)) { if ((c >= 'a' && c <= 'z') || isDig(c)) r += c; else if (!r.empty() && r.back() != '-') r += '-'; }
  r = r.substr(0, 50);
  while (!r.empty() && r.back() == '-') r.pop_back();
  return validMachineId(r) ? r : r.empty() ? "maskin" : r + "-1";
}

bool readMachineFile(const std::string& file, const std::string& text, MachineFile& out, std::string& err) {
  out = MachineFile(); out.file = file;
  if (text.size() > 1000000) { err = tr("filen er for stor til å være en maskinfil"); return false; }
  auto j = std::make_shared<json>();
  const std::string t = decodeText(text);
  // nettsider og tekstbehandlere kan gi dypt nøstede filer. Uten en grense bruker tolkingen opp stakken
  { int n = 0; bool q = false; for (size_t i = 0; i < t.size(); i++) { if (q) { if (t[i] == '\\') i++; else if (t[i] == '"') q = false; } else if (t[i] == '"') q = true; else if (t[i] == '{' || t[i] == '[') { if (++n > 30) { err = tr("for mange klammer inni hverandre"); return false; } } else if (t[i] == '}' || t[i] == ']') n--; } }
  try { *j = json::parse(t, nullptr, true, true); }
  catch (const json::parse_error& e) {
    const size_t b = std::min(t.size(), e.byte ? e.byte - 1 : 0);
    err = tr("Linje ") + std::to_string(std::count(t.begin(), t.begin() + (long)b, '\n') + 1) + ": " + tr("skrivefeil her eller på linjen over. Se etter komma, anførselstegn og klammer");
    return false;
  }
  if (!j->is_object()) { err = tr("filen skal begynne med { og slutte med }"); return false; }
  auto word = [&](const char* k, std::string& v) { if (!j->contains(k)) return true; if (!(*j)[k].is_string()) { err = std::string(k) + ": " + tr("skal være en tekst i anførselstegn"); return false; } v = (*j)[k]; return true; };
  out.id = lower(file.substr(0, file.rfind('.')));
  if (!validMachineId(out.id)) out.id = machineIdFrom(out.id);  // «Min maskin.json» uten id
  if (!word("id", out.id) || !word("based_on", out.based)) return false;
  if (!validMachineId(out.id)) { err = "id «" + out.id + tr("»: bruk bare små bokstaver a–z, tall, - og _"); return false; }
  if (j->contains("format") && (!(*j)["format"].is_number_integer() || (*j)["format"] != 1)) { err = tr("format: filen er laget for en nyere versjon av ChipHappens"); return false; }
  j->erase("id"); j->erase("based_on"); j->erase("format");
  out.json = j;
  return true;
}
bool applyMachineFile(const MachineFile& f, MachineDef& d, std::string& err, std::vector<std::pair<std::string, std::string>>* words) {
  try {
    Reader r{&J(f), "", {}, words};
    fields(r, d);
    r.done();
    d.id = f.id; d.based = f.based; d.file = f.file;
    r.req("name", d.name);
    { std::string a = d.sysAx; std::sort(a.begin(), a.end());
      for (char c : std::string("XYZ")) if (d.sysAx.find(c) == std::string::npos) throw Bad{std::string("control.axis_order: ") + tr("mangler ") + c};
      if (a.size() > 6 || std::adjacent_find(a.begin(), a.end()) != a.end() || a.find_first_not_of("ABCXYZ") != std::string::npos) throw Bad{std::string("control.axis_order: ") + tr("bruk hver av bokstavene X, Y, Z, A, B og C høyst én gang")}; }
    if (d.mill && d.sysA) throw Bad{std::string("control.gcode_system: ") + tr("en fresemaskin (mill) skal ha B, der G90 og G91 er absolutt og inkrementelt")};
    if (d.osp && !d.mill && !d.sysA) throw Bad{std::string("control.gcode_system: ") + tr("skal være A for dreiebenker med okuma-osp, fordi programmet oversetter G90, G94 og G95 selv")};
  } catch (const Bad& e) { err = e.msg; return false; }
  return true;
}
std::string writeMachineFile(const MachineDef& d0, const MachineDef* base) {
  MachineDef d = d0;
  Writer w; fields(w, d);
  json o = w.o;
  if (base) { MachineDef b = *base; Writer v; fields(v, b); o = diff(o, v.o); }
  json r = json::object();
  r["format"] = 1; r["id"] = d.id;
  if (base) r["based_on"] = base->id;
  if (base && !o.contains("name")) r["name"] = Writer::str(d.name);
  for (auto& [k, v] : o.items()) r[k] = v;
  std::string t;
  pretty(r, t, 0);
  return t + "\n";
}

}  // namespace nc
