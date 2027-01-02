#include "lang.h"
#include <map>
#include <set>
#include "../engine/i18n.h"
#include "../engine/machines.h"
using json = nlohmann::json;
namespace lang {
static std::map<std::string, json> R;
static json ADR;
// Hvem en gruppe i oppslaget gjelder: maskinene med «lookup» lik teksten etter =, «d» for G-kodesystem A, «f» for de andre, eller tom for alle
static std::string cls(const std::string& t) {
  static const std::set<std::string> refs = [] { std::set<std::string> r; for (auto& m : nc::machines()) if (!m.own && !m.ref.empty()) r.insert(m.ref); return r; }();
  for (auto& r : refs) if (t.find(r) != std::string::npos) return "=" + r;
  if (t.find("dreie") != std::string::npos) return "d";
  if (t.find(": fres") != std::string::npos) return "f";
  return "";
}
bool fits(const std::string& t, const std::string& c) {
  const std::string k = cls(t);
  const nc::MachineDef& m = nc::machineDef(c);
  if (m.osp && (t.rfind("Macro B", 0) == 0 || t.rfind("Variabler", 0) == 0)) return false;  // Okuma har V1 og CALL i stedet
  return k.empty() || k == "=" + m.ref || (!m.osp && k == (m.sysA ? "d" : "f"));  // på Okuma betyr G71, G85 og flere noe annet
}
void english(const char* text) {
  const json t = json::parse(text);
  std::vector<std::pair<std::string, std::string>> w;
  for (auto& [n, e] : t.items()) w.push_back({n, e.get_ref<const std::string&>()});
  for (int i = 1; i < 7; i++) {  // G54–G59 lages i init()
    const std::string k = std::to_string(i), v = std::to_string(5201 + i * 20);
    w.push_back({"Nullpunkt " + k, "Work offset " + k});
    w.push_back({"Forskyvning i #" + v + " og videre.", "Offsets in #" + v + " and up."});
  }
  i18n::addAll(w);
}
void init(const json& data) {
  ADR = data["adr"];
  for (auto& g : data["ref"]) {
    std::string t = g["t"];
    for (auto& e : g["e"]) {
      std::string c = e[0];
      if (c.size() < 2 || (c[0] != 'G' && c[0] != 'M')) continue;
      size_t i = 1;
      if (c[1] == '0' && c.size() > 2) i = 2;
      std::string num = c.substr(i);
      bool ok = !num.empty();
      int dots = 0;
      for (char ch : num) { if (ch == '.') dots++; else if (ch < '0' || ch > '9') ok = false; }
      if (!ok || dots > 1 || (dots && num.size() - num.find('.') != 2)) continue;
      double v = std::strtod(num.c_str(), nullptr);
      char b[32]; std::snprintf(b, 32, "%g", v);
      std::string k = std::string(1, c[0]) + b + ":" + cls(t);
      if (!R.count(k)) R[k] = e;
    }
  }
  for (int i = 54; i < 60; i++) R["G" + std::to_string(i) + ":"] = json{"G" + std::to_string(i), "Nullpunkt " + std::to_string(i - 53), "Forskyvning i #" + std::to_string(5221 + (i - 54) * 20) + " og videre.", ""};
}
// G071 og G71, M0013 og M13 er samme kode
static std::string plain(std::string c) { while (c.size() > 2 && c[1] == '0' && c[2] != '.') c.erase(1, 1); return c; }
std::optional<json> code(const std::string& c, const std::string& ctl) {
  const nc::MachineDef& m = nc::machineDef(ctl);
  for (auto& x : m.codes) if (plain(x.code) == plain(c)) return json{x.code, tr(x.title), tr(x.help), x.insert};
  for (const std::string& x : {"=" + m.ref, std::string(m.osp ? "-" : m.sysA ? "d" : "f"), std::string()}) { auto r = R.find(c + ":" + x); if (r != R.end()) { json e = r->second; for (int i : {1, 2}) e[i] = tr(e[i].get<std::string>()); return e; } }
  return std::nullopt;
}
std::optional<json> ownCodes(const std::string& ctl) {
  const nc::MachineDef& m = nc::machineDef(ctl);
  if (m.codes.empty()) return std::nullopt;
  json e = json::array();
  for (auto& x : m.codes) e.push_back({x.code, x.title, x.help, x.insert});
  return json{{"t", m.name}, {"e", e}};
}
std::string adr(char L) { std::string k(1, L); return ADR.contains(k) ? tr(ADR[k].get<std::string>()) : ""; }
}
