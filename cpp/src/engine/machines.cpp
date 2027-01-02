#include "machines.h"

#include <algorithm>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <tuple>

#include "../../gen/maskiner.h"
#include "i18n.h"
#include "machinefile.h"
#include "util.h"

namespace nc {

namespace {
struct List { std::vector<MachineDef> v, std_; int gen = 0; };
std::mutex mu;
std::vector<std::unique_ptr<List>> all;  // også de gamle: pekere til en MachineDef skal alltid være gyldige
std::atomic<const List*> now{nullptr};

// Slår sammen filene. «based_on» kan peke på en annen egen maskin, så de leses i den rekkefølgen de trenger hverandre
std::unique_ptr<List> build(const std::vector<MachineText>& own, std::vector<MachineError>& err) {
  struct Src { MachineFile f; bool own; int state = 0; MachineDef d; };  // state: 0 ikke lest, 1 leses, 2 ferdig, 3 feil
  std::vector<std::unique_ptr<Src>> src;
  std::map<std::string, Src*> byId;
  std::vector<std::pair<std::string, std::string>> words;
  std::map<std::string, Src*> standard;
  auto add = [&](const MachineText& t, bool mine) {
    auto s = std::make_unique<Src>();
    s->own = mine;
    std::string e;
    if (!readMachineFile(t.file, t.text, s->f, e)) { err.push_back({t.file, e}); return; }
    auto& slot = byId[s->f.id];
    if (slot && slot->own) { err.push_back({t.file, tr("id-en brukes alt i ") + slot->f.file}); return; }
    slot = s.get();  // en egen fil med samme id som en standardmaskin gjelder i stedet for den
    if (!mine) standard[s->f.id] = s.get();
    src.push_back(std::move(s));
  };
  for (auto& t : standardMachines()) add(t, false);
  for (auto& t : own) add(t, true);
  std::function<bool(Src&)> make = [&](Src& s) {
    if (s.state >= 2) return s.state == 2;
    if (s.state == 1) { err.push_back({s.f.file, tr("based_on går i ring")}); s.state = 3; return false; }
    s.state = 1;
    MachineDef d;
    if (!s.f.based.empty()) {
      auto it = (s.own ? byId : standard).find(s.f.based);  // standardmaskinene endres ikke av brukerens utgaver
      Src* b = it == (s.own ? byId : standard).end() ? nullptr : it->second;
      if (b == &s) b = standard.count(s.f.based) ? standard[s.f.based] : nullptr;  // en egen utgave av en standardmaskin bygger på den
      if (!b || b == &s) { err.push_back({s.f.file, tr("finner ikke maskinen i based_on: ") + s.f.based}); s.state = 3; return false; }
      if (!make(*b)) { if (s.state != 3) err.push_back({s.f.file, tr("maskinen i based_on har feil: ") + s.f.based}); s.state = 3; return false; }
      d = b->d;
      d.detect.clear();
    }
    std::string e;
    if (!applyMachineFile(s.f, d, e, &words)) { err.push_back({s.f.file, e}); s.state = 3; return false; }
    d.own = s.own;
    s.d = std::move(d);
    s.state = 2;
    return true;
  };
  auto l = std::make_unique<List>();
  for (auto& s : src) make(*s);
  for (auto& s : src) {
    if (s->state != 2) continue;
    if (!s->own) l->std_.push_back(s->d);
    Src* w = byId[s->f.id];
    if (w != s.get() && w->state == 2) continue;  // erstattet av brukerens egen. Har den feil, brukes standardmaskinen
    l->v.push_back(s->d);
  }
  i18n::addAll(words);
  auto key = [](const MachineDef& m) { return std::make_tuple(!m.own, lower(m.maker), lower(m.name), m.id); };
  std::stable_sort(l->v.begin(), l->v.end(), [&](const MachineDef& a, const MachineDef& b) { return key(a) < key(b); });
  return l;
}
const List& cur() {
  if (const List* l = now.load(std::memory_order_acquire)) return *l;
  std::lock_guard<std::mutex> g(mu);
  if (const List* l = now.load(std::memory_order_acquire)) return *l;
  std::vector<MachineError> e;
  all.push_back(build({}, e));
  now.store(all.back().get(), std::memory_order_release);
  return *all.back();
}
}  // namespace

const std::vector<MachineText>& standardMachines() {
  static const auto t = [] { std::vector<MachineText> r; for (int i = 0; i < maskinfiler_n; i++) r.push_back({maskinfiler[i].navn, std::string((const char*)maskinfiler[i].data, maskinfiler[i].len)}); return r; }();
  return t;
}
std::vector<MachineError> loadMachines(const std::vector<MachineText>& own) {
  std::vector<MachineError> e;
  std::lock_guard<std::mutex> g(mu);
  auto l = build(own, e);
  l->gen = all.empty() ? 0 : all.back()->gen + 1;
  all.push_back(std::move(l));
  now.store(all.back().get(), std::memory_order_release);
  return e;
}
const std::vector<MachineDef>& machines() { return cur().v; }
int machinesGen() { return cur().gen; }
const MachineDef* standardDef(const std::string& id) { for (auto& m : cur().std_) if (m.id == id) return &m; return nullptr; }
bool knownMachine(const std::string& id) { for (auto& m : machines()) if (m.id == id) return true; return false; }
const MachineDef& machineDef(const std::string& id) {
  for (auto& m : machines()) if (m.id == id) return m;
  static const MachineDef mill = [] { MachineDef d; d.id = "mill"; d.name = N_("Fres"); d.mill = true; d.sysA = false; d.cOff.clear(); return d; }();
  static const MachineDef plain = [] { MachineDef d; d.id = "fl"; d.name = "fl"; return d; }();  // bare hvis fl.json skulle mangle
  if (id == "mill") return mill;
  for (auto& m : machines()) if (m.id == "fl") return m;
  return plain;
}

}  // namespace nc
