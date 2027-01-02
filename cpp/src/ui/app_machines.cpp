// Maskinene: listen til menyene, lesing av mappen «maskiner» og vinduet der man lager og endrer egne maskiner
#include <algorithm>
#include <cstdlib>

#include "../../third_party/imgui/imgui.h"
#include "../../third_party/imgui/misc/cpp/imgui_stdlib.h"
#include "../../third_party/pfd/portable-file-dialogs.h"
#include "../engine/i18n.h"
#include "../engine/machinefile.h"
#include "../engine/machines.h"
#include "app.h"
#include "background.h"
#include "files.h"
#include "machinedir.h"
#include "theme.h"

using namespace nc;

namespace {
bool same(const TimeCfg& a, const TimeCfg& b) { for (auto& f : TIME_FIELDS) if (a.*f.p != b.*f.p) return false; return true; }
std::string group(const MachineDef& m) { return m.own ? std::string(tr("Egne maskiner")) : m.maker; }
// Mappen leses i bakgrunnen når vinduet får fokus, for en fil kan være endret i et annet program
struct Look { std::atomic<bool> done{false}; std::vector<MachineText> files; bool ok = false; };
std::shared_ptr<Look> look;
std::vector<MachineText> loaded;  // filene slik de sist ble lest
bool equal(const std::vector<MachineText>& a, const std::vector<MachineText>& b) {
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](auto& x, auto& y) { return x.file == y.file && x.text == y.text; });
}
}  // namespace

// Maskinene i en meny eller liste, samlet under produsent med egne først. Gir true når en er valgt, og id-en i out
bool machMenu(const std::string& sel, std::string& out) {
  std::string g = "\x01"; bool hit = false;
  for (auto& m : machines()) {
    if (group(m) != g) { g = group(m); ImGui::TextDisabled("%s", g.empty() ? tr("Andre") : g.c_str()); }
    ImGui::PushID(m.id.c_str());
    ImGui::Indent(10);
    if (ImGui::Selectable(tr(m.name), sel == m.id)) { out = m.id; hit = true; }
    if (sel == m.id && ImGui::IsWindowAppearing()) ImGui::SetScrollHereY();
    ImGui::Unindent(10);
    ImGui::PopID();
  }
  return hit;
}

/* ---------- Mappen ---------- */
std::string App::machDir() const { return cfgDir + "/maskiner"; }
void App::readMachines(bool first) {
  std::map<std::string, MachineDef> old;
  for (auto& m : machines()) old[m.id] = m;
  const json was = defaultSnippets();
  if (first) for (auto& f : machinedir::sync(machDir())) machMoved.push_back(f);
  loaded = machinedir::read(machDir());
  machErr = loadMachines(loaded);
  // Innstillinger som er lik det maskinfilen hadde, følger den nye filen
  for (auto& m : machines()) {
    const std::array<double, 3> s{m.smax[0], m.smax[1], m.smax[2]};
    auto o = old.find(m.id); auto i = O.smax.find(m.id);
    if (i == O.smax.end() || (o != old.end() && i->second == std::array<double, 3>{o->second.smax[0], o->second.smax[1], o->second.smax[2]})) O.smax[m.id] = s;
    if (auto t = O.time.find(m.id); t != O.time.end() && o != old.end() && same(t->second, o->second.time)) O.time.erase(t);
  }
  if (O.snippets == was) O.snippets = defaultSnippets();
  if (first) return;
  for (auto& d : docs) setCtl(d.get(), d->autoCtl ? detect(d->text.lines, O.mach) : d->ctl);
  simCache.clear(); simOrder.clear(); cutKey.clear(); posKey.clear();
  refresh(true);
}
void App::machLang() { machErr = loadMachines(loaded); }
void App::machPoll(bool has) {
  static bool had = true;
  if (has && !had && !look) {
    look = std::make_shared<Look>();
    auto l = look; const std::string dir = machDir();
    bg::start("maskiner", [l, dir] { l->files = machinedir::read(dir); l->ok = true; l->done = true; }, [l](const char*) { l->done = true; });
  }
  had = has;
  if (look && look->done) {
    const bool ch = look->ok && !equal(look->files, loaded);
    look.reset();
    if (ch && dlg != "mach") { readMachines(); msg(machErr.empty() ? std::string(tr("Maskinmappen er lest på nytt")) : machErr[0].file + ": " + machErr[0].msg, 9); }
  }
}

/* ---------- Vinduet ---------- */
namespace {
struct Edit {
  MachineDef d, was;       // slik den er nå, og slik den var
  const MachineDef* base = nullptr;
  bool isNew = false, comments = false, shown = false;
  std::string json, jsonErr, detect, err;
  bool jsonOk = true;
};
Edit E;
std::string text(const MachineDef& d) { return writeMachineFile(d, E.base); }
bool dirty() { return E.isNew || !E.jsonOk || text(E.d) != text(E.was); }

std::string list(const std::vector<int>& v) { std::string s; for (int x : v) s += (s.empty() ? "M" : ", M") + std::to_string(x); return s; }
std::vector<int> codesIn(const std::string& s) {
  std::vector<int> v;
  for (size_t i = 0; i < s.size();) if (isDig(s[i])) { size_t a = i; while (i < s.size() && isDig(s[i])) i++; if (i - a < 6) v.push_back(std::atoi(s.substr(a, i - a).c_str())); } else i++;
  return v;
}
void choose(const std::string& id) {
  E = Edit();
  E.d = machineDef(id);
  E.base = E.d.based.empty() ? nullptr : E.d.based == E.d.id ? standardDef(E.d.id) : knownMachine(E.d.based) ? &machineDef(E.d.based) : nullptr;
  E.was = E.d;
  E.detect = join(E.d.detect, "\n");
  for (auto& f : loaded) if (E.d.own && f.file == E.d.file) for (auto& l : splitLines(f.text)) { const std::string t = trim(l); if (startsWith(t, "//") || startsWith(t, "/*")) E.comments = true; }
}
void copyOf(const MachineDef& m) {
  const std::string based = m.id;
  E = Edit();
  E.d = m; E.base = &machineDef(based);
  E.d.based = based; E.d.own = true; E.d.detect.clear();
  E.d.name = std::string(tr(m.name)) + tr(" (egen)");
  E.d.source.clear();
  E.isNew = true;
}
std::string freeId(const std::string& name) {
  const std::string a = machineIdFrom(name); std::string id = a;
  auto taken = [](const std::string& x) { if (knownMachine(x)) return true; for (auto& f : loaded) if (lower(f.file) == x + ".json") return true; return false; };
  for (int i = 2; taken(id); i++) id = a + "-" + std::to_string(i);
  return id;
}

float W0;
void row(const char* label, const char* tip = nullptr) {
  ImGui::TableNextRow(); ImGui::TableNextColumn();
  ImGui::AlignTextToFramePadding(); ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(label); ImGui::PopTextWrapPos();
  if (tip) { ImGui::SameLine(); ImGui::TextDisabled("(?)"); if (ImGui::IsItemHovered()) { ImGui::BeginTooltip(); ImGui::PushTextWrapPos(W0 * 60); ImGui::TextUnformatted(tip); ImGui::PopTextWrapPos(); ImGui::EndTooltip(); } }
  ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1);
}
bool table(const char* id) {
  if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp)) return false;
  ImGui::TableSetupColumn("a", 0, 1.1f); ImGui::TableSetupColumn("b", 0, 1.4f);
  return true;
}
// Tekster fra standardmaskinene vises på språket som er valgt. Det som skrives, lagres som det er
bool trInput(const char* id, std::string& v) { std::string t = tr(v); if (!ImGui::InputText(id, &t)) return false; v = t; return true; }
bool mInput(const char* id, int& m) {
  std::string t = m ? "M" + std::to_string(m) : "";
  if (!ImGui::InputText(id, &t)) return false;
  const auto v = codesIn(t); m = v.empty() ? 0 : v[0];
  return true;
}
const char* roles() { return trList("Finn ut selv\0Roterende verktøy\0Hovedspindel\0Andre spindel\0"); }

void tabGeneral() {
  MachineDef& d = E.d;
  if (!table("g")) return;
  row(tr("Navn")); if (trInput("##navn", d.name) && E.isNew) E.err.clear();
  row(tr("Produsent")); ImGui::InputText("##prod", &d.maker);
  row(tr("Type"));
  int t = d.mill ? 2 : d.mt ? 1 : 0;
  if (ImGui::Combo("##type", &t, trList("Dreiebenk\0Turn-mill med B-akse\0Fresemaskin\0"))) {
    const bool was = d.mill;
    d.mill = t == 2; d.mt = t == 1;
    if (was && !d.mill) {  // fresemaskinen har bare én spindel. På dreiebenken er M3 og M4 hovedspindelen til noe annet er valgt
      for (auto& x : d.spin) if (x.second == 0) x.second = -1;
      for (size_t i = 0, n = d.stop.size(); i < n; i++) if (!d.stops(d.stop[i].first, 1)) d.stop.push_back({d.stop[i].first, 1});
    }
    if (d.mill) { d.sysA = false; for (auto& s : d.spin) s.second = 0; for (auto& s : d.stop) s.second = 0; }
    else if (d.osp) d.sysA = true;
  }
  row(tr("Styring"), tr("Fanuc passer også for Haas, Nakamura, DMG Mori med Fanuc, Doosan og andre som skriver vanlig G-kode. Siemens og Heidenhain kan ikke leses."));
  int c = d.osp ? 2 : d.mazatrol ? 1 : 0;
  if (ImGui::Combo("##ctl", &c, trList("Fanuc og lignende\0Mazak EIA\0Okuma OSP\0"))) { d.mazatrol = c == 1; d.osp = c == 2; if (d.osp && !d.mill) d.sysA = true; }
  if (!d.mill && !d.osp) {
    row(tr("G-kodesystem"), tr("System A er vanlig på dreiebenker: G98/G99 er mating per minutt og omdreining, og U og W er inkrementelle mål. I system B er det G94/G95 og G91."));
    int a = d.sysA ? 0 : 1;
    if (ImGui::Combo("##sys", &a, trList("A (G98/G99, U og W)\0B (G94/G95, G90/G91)\0"))) d.sysA = a == 0;
  }
  if (!d.mill) {
    row(tr("Turtallsgrense i G96"));
    int g = d.g92S ? 1 : 0;
    if (ImGui::Combo("##lim", &g, "G50 S\0G92 S\0")) d.g92S = g == 1;
  }
  row(tr("Kjennes igjen på"), tr("Ord som står i programmene til denne maskinen, for eksempel et maskinnavn i toppen. Står alle ordene på en linje her et sted i programmet, velges maskinen av seg selv. Én linje for hvert alternativ."));
  if (ImGui::InputTextMultiline("##det", &E.detect, ImVec2(-1, ImGui::GetTextLineHeight() * 3))) {
    d.detect.clear();
    for (auto& l : splitLines(E.detect)) if (!trim(l).empty()) d.detect.push_back(trim(l));
  }
  row(tr("Merknad"));
  { std::string v = tr(d.note); if (ImGui::InputTextMultiline("##note", &v, ImVec2(-1, ImGui::GetTextLineHeight() * 5), ImGuiInputTextFlags_WordWrap)) d.note = v; }
  ImGui::EndTable();
}
void tabSpindle() {
  MachineDef& d = E.d;
  ImGui::SeparatorText(tr("M-koder som starter en spindel"));
  ImGui::TextDisabled("%s", tr("Koden må slutte på 3 (med klokken) eller 4 (mot klokken)."));
  int del = -1;
  for (size_t i = 0; i < d.spin.size(); i++) {
    ImGui::PushID((int)i);
    ImGui::SetNextItemWidth(W0 * 9); mInput("##m", d.spin[i].first); ImGui::SameLine();
    int r = d.spin[i].second + 1; ImGui::SetNextItemWidth(W0 * 30);
    if (ImGui::Combo("##r", &r, roles())) d.spin[i].second = r - 1;
    if (ImGui::IsItemHovered() && d.spin[i].second < 0) ImGui::SetTooltip("%s", tr("Roterende verktøy når C-aksen er på, ellers hovedspindelen"));
    ImGui::SameLine(); if (ImGui::Button(tr("Fjern"))) del = (int)i;
    ImGui::PopID();
  }
  if (del >= 0) d.spin.erase(d.spin.begin() + del);
  if (ImGui::Button(tr("Legg til startkode"))) d.spin.push_back({0, d.mill ? 0 : 1});
  ImGui::SeparatorText(tr("M-koder som stopper en spindel"));
  del = -1;
  const char* R = trList("Roterende verktøy\0Hovedspindel\0Andre spindel\0");
  for (size_t i = 0; i < d.stop.size(); i++) {
    ImGui::PushID(1000 + (int)i);
    ImGui::SetNextItemWidth(W0 * 9); mInput("##m", d.stop[i].first); ImGui::SameLine();
    int r = d.stop[i].second; ImGui::SetNextItemWidth(W0 * 30);
    if (ImGui::Combo("##r", &r, R)) d.stop[i].second = r;
    ImGui::SameLine(); if (ImGui::Button(tr("Fjern"))) del = (int)i;
    ImGui::PopID();
  }
  if (del >= 0) d.stop.erase(d.stop.begin() + del);
  if (ImGui::Button(tr("Legg til stoppkode"))) d.stop.push_back({0, d.mill ? 0 : 1});
  ImGui::Spacing();
  if (!table("s")) return;
  row(tr("Høyeste turtall, roterende verktøy"), tr("Programmet varsler når koden ber om mer. 0 = ikke kontroller.")); ImGui::InputDouble("##s0", &d.smax[0], 0, 0, "%.0f");
  if (!d.mill) {
    row(tr("Høyeste turtall, hovedspindel")); ImGui::InputDouble("##s1", &d.smax[1], 0, 0, "%.0f");
    row(tr("Høyeste turtall, andre spindel")); ImGui::InputDouble("##s2", &d.smax[2], 0, 0, "%.0f");
    row(tr("Velger hovedspindel"), tr("M-koden som gjør at koden etterpå gjelder hovedspindelen. Tom når maskinen ikke har en slik.")); mInput("##v1", d.sub1);
    row(tr("Velger andre spindel")); mInput("##v2", d.sub2);
    row(tr("Slipper C-aksen"), tr("M-koder som tar spindelen ut av C-aksen, skilt med komma."));
    std::string t = list(d.cOff);
    static std::string buf; static ImGuiID act;
    if (act == ImGui::GetID("##coff")) t = buf;
    if (ImGui::InputText("##coff", &t)) { buf = t; act = ImGui::GetItemID(); d.cOff = codesIn(t); }
    if (ImGui::IsItemDeactivated()) act = 0;
    row(tr("Ventekoder"), tr("M-kodene to kanaler venter på hverandre med: første og siste. 0 og 0 = ingen."));
    int w[2] = {d.waitHi >= d.waitLo ? d.waitLo : 0, std::max(0, d.waitHi)};
    if (ImGui::InputInt2("##wait", w)) { d.waitLo = std::max(0, std::min(99999, w[0])); d.waitHi = w[1] > 0 ? std::min(99999, w[1]) : -1; }
    row(tr("Kjoks på hovedspindel (tommer)")); ImGui::InputInt("##k0", &d.chuck[0]);
    row(tr("Kjoks på andre spindel (tommer)")); ImGui::InputInt("##k1", &d.chuck[1]);
    row(tr("Bakdokke")); ImGui::Checkbox("##tail", &d.tail);
  }
  if (d.mt) { row(tr("B i 0 grader"), tr("Vinkelen mellom verktøyet og spindelen når B står i 0. 0 på Integrex, 90 på NTX.")); ImGui::InputDouble("##b0", &d.b0, 0, 0, "%.0f"); }
  ImGui::EndTable();
}
void tabTime() {
  ImGui::PushTextWrapPos(0); ImGui::TextDisabled("%s", tr("Ilgang står i databladet til maskinen. Resten kan stilles inn senere ved å måle et program du har kjørt, med Kalibrer i Tidsrapport.")); ImGui::PopTextWrapPos();
  if (!table("t")) return;
  for (auto& f : TIME_FIELDS) { row(tr(f.label)); ImGui::InputDouble((std::string("##") + f.key).c_str(), &(E.d.time.*f.p), 0, 0, f.fmt); }
  ImGui::EndTable();
}
void tabCodes() {
  auto& C = E.d.codes;
  static int sel = 0;
  ImGui::PushTextWrapPos(0); ImGui::TextDisabled("%s", tr("Koder som er spesielle for maskinen. De vises i oppslaget, i forslagene og når du peker på koden. De endrer ikke simuleringen.")); ImGui::PopTextWrapPos();
  sel = std::max(0, std::min(sel, (int)C.size() - 1));
  ImGui::BeginChild("kl", ImVec2(W0 * 30, 0), ImGuiChildFlags_Borders);
  for (int i = 0; i < (int)C.size(); i++) { ImGui::PushID(i); if (ImGui::Selectable((C[(size_t)i].code + "  " + tr(C[(size_t)i].title)).c_str(), sel == i)) sel = i; ImGui::PopID(); }
  ImGui::EndChild(); ImGui::SameLine();
  ImGui::BeginChild("kr", ImVec2(0, 0));
  if (ImGui::Button(tr("Ny kode"))) { C.push_back({"M0", tr("Ny kode"), "", ""}); sel = (int)C.size() - 1; }
  if (!C.empty()) {
    ImGui::SameLine();
    if (ImGui::Button(tr("Slett kode"))) { C.erase(C.begin() + sel); sel = std::max(0, sel - 1); }
  }
  if (!C.empty()) {
    auto& c = C[(size_t)sel];
    ImGui::TextDisabled("%s", tr("Kode")); ImGui::SetNextItemWidth(-1); ImGui::InputText("##k", &c.code);
    ImGui::TextDisabled("%s", tr("Hva den gjør")); ImGui::SetNextItemWidth(-1); trInput("##t", c.title);
    ImGui::TextDisabled("%s", tr("Forklaring")); { std::string v = tr(c.help); if (ImGui::InputTextMultiline("##h", &v, ImVec2(-1, ImGui::GetTextLineHeight() * 5), ImGuiInputTextFlags_WordWrap)) c.help = v; }
    ImGui::TextDisabled("%s", tr("Settes inn ved klikk")); ImGui::InputTextMultiline("##i", &c.insert, ImVec2(-1, ImGui::GetTextLineHeight() * 6));
  }
  ImGui::EndChild();
}
void tabSnip(ImFont* mono) {
  auto& S = E.d.snippets;
  static int sel = 0;
  sel = std::max(0, std::min(sel, (int)S.size() - 1));
  ImGui::BeginChild("sl", ImVec2(W0 * 30, 0), ImGuiChildFlags_Borders);
  for (int i = 0; i < (int)S.size(); i++) { ImGui::PushID(i); if (ImGui::Selectable(tr(S[(size_t)i].first), sel == i)) sel = i; ImGui::PopID(); }
  ImGui::EndChild(); ImGui::SameLine();
  ImGui::BeginChild("sr", ImVec2(0, 0));
  if (ImGui::Button(tr("Ny snutt"))) { S.push_back({tr("Ny snutt"), "G0 "}); sel = (int)S.size() - 1; }
  if (!S.empty()) { ImGui::SameLine(); if (ImGui::Button(tr("Slett snutt"))) { S.erase(S.begin() + sel); sel = std::max(0, sel - 1); } }
  if (!S.empty()) {
    auto& s = S[(size_t)sel];
    ImGui::TextDisabled("%s", tr("Navn")); ImGui::SetNextItemWidth(-1); trInput("##n", s.first);
    ImGui::TextDisabled("%s", tr("Kode")); ImGui::PushFont(mono, 0);
    std::string v = i18n::comments(s.second);
    if (ImGui::InputTextMultiline("##c", &v, ImVec2(-1, ImGui::GetContentRegionAvail().y))) s.second = v;
    ImGui::PopFont();
  }
  ImGui::EndChild();
}
void tabFile(ImFont* mono, bool ro) {
  if (E.jsonOk && (E.json.empty() || !ImGui::IsAnyItemActive())) { E.json = text(E.d); E.jsonErr.clear(); }
  ImGui::PushTextWrapPos(0);
  if (!E.jsonErr.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, TH.err); ImGui::TextUnformatted(E.jsonErr.c_str()); ImGui::PopStyleColor(); }
  else ImGui::TextDisabled("%s", tr("Dette er det som står i filen. Felt som mangler, er like maskinen den bygger på. Alle feltene er forklart i wikien under «Egne maskiner»."));
  ImGui::PopTextWrapPos();
  ImGui::PushFont(mono, 0);
  if (ImGui::InputTextMultiline("##json", &E.json, ImGui::GetContentRegionAvail(), ImGuiInputTextFlags_AllowTabInput | (ro ? ImGuiInputTextFlags_ReadOnly : 0))) {
    MachineFile f; MachineDef d = E.base ? *E.base : MachineDef();
    if (E.base) { d.detect.clear(); }
    std::string e;
    E.jsonOk = readMachineFile(E.d.id.empty() ? "ny.json" : E.d.id + ".json", E.json, f, e) && applyMachineFile(f, d, e);
    if (E.jsonOk && !E.isNew && f.id != E.d.id) { E.jsonOk = false; e = tr("id kan ikke endres her, for programmene som bruker maskinen, husker den. Lag heller en ny maskin."); }
    if (E.jsonOk && f.based != E.d.based) { E.jsonOk = false; e = tr("based_on kan ikke endres her. Lag heller en ny maskin fra den andre."); }
    E.jsonErr = E.jsonOk ? "" : e;
    if (E.jsonOk) { d.own = true; d.file = E.d.file; d.id = E.isNew ? E.d.id : d.id; E.d = d; E.detect = join(d.detect, "\n"); }
  }
  ImGui::PopFont();
}
}  // namespace

bool App::machSave() {
  MachineDef d = E.d;
  E.err.clear();
  d.name = trim(d.name);
  if (d.name.empty()) { E.err = tr("Maskinen må ha et navn"); return false; }
  if (!E.jsonOk) { E.err = E.jsonErr; return false; }
  if (E.isNew) { d.id = freeId(d.name); d.file = d.id + ".json"; }
  for (auto& m : machines()) if (m.id != d.id && m.name == d.name && !(m.own && m.file == d.file)) { E.err = tr("En annen maskin har det samme navnet"); return false; }
  d.time.fix();
  // Filen leses på nytt før den lagres, så en feil vises her og ikke neste gang programmet starter
  std::string t = writeMachineFile(d, E.base), e;
  MachineFile f; MachineDef back = E.base ? *E.base : MachineDef();
  if (!readMachineFile(d.file, t, f, e) || !applyMachineFile(f, back, e)) { E.err = e; return false; }
  if (!machinedir::save(machDir(), d.file, t, e)) { E.err = tr("Kan ikke lagre: ") + e; return false; }
  if (!same(d.time, E.was.time)) O.time.erase(d.id);
  if (!std::equal(d.smax, d.smax + 3, E.was.smax)) O.smax.erase(d.id);
  const bool isNew = E.isNew;
  readMachines();
  saveSettings();
  choose(d.id);
  msg(std::string(isNew ? tr("Ny maskin lagret: ") : tr("Maskinen er lagret: ")) + tr(d.name));
  return true;
}
void App::machImport(const std::string& path) {
  std::string t, e; MachineFile f;
  const std::string name = files::baseName(path);
  if (!files::read(path, t)) { E.err = tr("Kan ikke lese ") + name; return; }
  if (!readMachineFile(name, t, f, e)) { E.err = name + ": " + e; return; }
  MachineDef d;
  if (!f.based.empty()) { if (!knownMachine(f.based)) { E.err = name + ": " + tr("finner ikke maskinen i based_on: ") + f.based; return; } d = machineDef(f.based); d.detect.clear(); }
  if (!applyMachineFile(f, d, e)) { E.err = name + ": " + e; return; }
  if (knownMachine(f.id) && machineDef(f.id).own) { E.err = tr("Du har alt en maskin med id ") + f.id + "."; return; }
  std::string to = f.id + ".json";
  for (auto& x : loaded) if (lower(x.file) == to) { E.err = tr("Det ligger alt en fil i mappen som heter ") + to; return; }
  // Id-en kan stå bare i filnavnet. Filen får derfor navnet etter den
  if (!machinedir::save(machDir(), to, t, e)) { E.err = tr("Kan ikke lagre: ") + e; return; }
  readMachines();
  choose(f.id);
  msg(tr("Maskinen er hentet inn: ") + std::string(tr(machineDef(f.id).name)));
}
void App::machDelete() {
  std::string e; const std::string f = E.d.file, b = E.d.based;
  if (!machinedir::remove(machDir(), f, e)) { E.err = e; return; }
  readMachines(); choose(knownMachine(b) ? b : "fl");
  msg(tr("Maskinen er slettet. Filen ligger i undermappen «slettet»."));
}
static int wantTab = -1;
bool App::machTest(const std::string& c, const std::string& v) {  // bare for testene
  if (c == "new") copyOf(machineDef(v));
  else if (c == "pick") choose(v);
  else if (c == "tab") wantTab = std::atoi(v.c_str());
  else if (c == "navn") E.d.name = v;
  else if (c == "rapx") E.d.time.rapX = parseNum(v);
  else if (c == "save") return machSave();
  else if (c == "nosave") return !machSave() && E.err.find(v) != std::string::npos;
  else if (c == "import") { E.err.clear(); machImport(v); return E.err.empty(); }
  else if (c == "write") { std::string e; const size_t k = v.find(' '); return machinedir::save(machDir(), v.substr(0, k), v.substr(k + 1), e); }  // som om noen la en fil i mappen
  else if (c == "delete") machDelete();
  else if (c == "read") readMachines();
  else if (c == "is") return E.d.id == v;
  else if (c == "has") return knownMachine(v) && machineDef(v).own;
  else if (c == "hasnot") return !knownMachine(v);
  else if (c == "err") { std::string a = E.err + E.jsonErr; for (auto& e : machErr) a += e.file + ": " + e.msg; return v.empty() ? a.empty() : a.find(v) != std::string::npos; }
  else return false;
  return true;
}

void App::machDlg() {
  bool open = dlgState.value("_o", true);
  dlgState["_o"] = false;
  static std::string q;
  static bool wrong = false;
  W0 = ImGui::GetFontSize() * 0.55f;
  if (open) {
    q.clear(); wrong = false;
    if (!equal(machinedir::read(machDir()), loaded)) readMachines();
    const std::string from = dlgState.value("ny", "");
    if (!from.empty()) copyOf(machineDef(from)); else choose(dlgState.value("id", cur() ? cur()->ctl : std::string("fl")));
  }
  if (!beginModal(tr("Maskiner"), open, 960 * scale, 680 * scale)) return;
  if (E.isNew && E.jsonOk) E.d.id = freeId(E.d.name);
  const float H = ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing() - 8 * scale;
  bool ed = E.d.own, ch = dirty(), end = false;
  ImGui::BeginChild("l", ImVec2(270 * scale, H), ImGuiChildFlags_Borders);
  ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##q", tr("Søk etter maskin"), &q);
  std::string g = "\x01", go;
  if (!machErr.empty() && q.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, TH.err);
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(tr("Filer med feil, ikke i bruk:"));
    for (auto& e : machErr) ImGui::TextUnformatted((e.file + ": " + e.msg).c_str());
    ImGui::PopTextWrapPos(); ImGui::PopStyleColor();
    ImGui::Separator();
  }
  if (E.isNew) { ImGui::TextDisabled("%s", tr("Ny")); ImGui::Indent(10); ImGui::Selectable((E.d.name + "###ny").c_str(), true); if (!E.shown) ImGui::SetScrollHereY(); E.shown = true; ImGui::Unindent(10); }
  for (auto& m : machines()) {
    if (!q.empty() && !containsI(m.maker + " " + tr(m.name) + " " + m.id, q)) continue;
    if (group(m) != g) { g = group(m); ImGui::TextDisabled("%s", g.empty() ? tr("Andre") : g.c_str()); }
    ImGui::PushID(m.id.c_str()); ImGui::Indent(10);
    if (ImGui::Selectable(tr(m.name), !E.isNew && m.id == E.d.id)) go = m.id;
    if (!E.shown && !E.isNew && m.id == E.d.id) { ImGui::SetScrollHereY(); E.shown = true; }
    ImGui::Unindent(10); ImGui::PopID();
  }
  ImGui::EndChild();
  ImGui::SameLine();
  ImGui::BeginChild("r", ImVec2(0, H));
  ImGui::PushFont(fUiB, 0); ImGui::TextUnformatted(tr(E.d.name)); ImGui::PopFont();
  ImGui::PushTextWrapPos(0);
  if (ed) {
    std::string t = E.isNew ? std::string(tr("Ny maskin. ")) : tr("Din egen maskin, i filen ") + E.d.file + ". ";
    if (E.base) t += E.d.based == E.d.id ? std::string(tr("Den gjelder i stedet for standardmaskinen med samme id.")) : tr("Bygger på ") + std::string(tr(E.base->name)) + ".";
    ImGui::TextDisabled("%s", t.c_str());
    if (E.comments) ImGui::TextDisabled("%s", tr("Filen har kommentarer. De blir borte når du lagrer herfra."));
  } else ImGui::TextDisabled("%s", tr("Følger med programmet og kan ikke endres. Lag din egen ut fra den for å endre noe."));
  ImGui::PopTextWrapPos();
  if (ImGui::BeginTabBar("mt")) {
    int n = 0;
    auto tab = [&](const char* name, auto f, bool lock = true) {
      const bool now = wantTab == n++; if (now) wantTab = -1;
      if (!ImGui::BeginTabItem(name, nullptr, now ? ImGuiTabItemFlags_SetSelected : 0)) return;
      ImGui::BeginChild(name, ImVec2(0, 0));
      if (lock) ImGui::BeginDisabled(!ed || !E.jsonOk);
      f();
      if (lock) ImGui::EndDisabled();
      ImGui::EndChild(); ImGui::EndTabItem();
    };
    tab(tr("Generelt"), tabGeneral);
    tab(tr("Spindler og akser"), tabSpindle);
    tab(tr("Tider"), tabTime);
    tab(trc("Koder|maskin", "Koder"), tabCodes);
    tab(tr("Snutter"), [&] { tabSnip(fMono); });
    tab(tr("Filen"), [&] { tabFile(fMono, !ed); }, false);
    ImGui::EndTabBar();
  }
  ImGui::EndChild();
  ch = dirty();
  if (!go.empty() && go != E.d.id) { if (ch) wrong = true; else { choose(go); wrong = false; } }
  if (!ch) wrong = false;
  ImGui::Separator();
  if (ed && ch) {
    if (ImGui::Button(tr("Lagre maskinen"))) { machSave(); wrong = false; }
    ImGui::SameLine();
    if (ImGui::Button(tr("Forkast"))) { choose(E.isNew ? E.d.based : E.d.id); wrong = false; }
  } else {
    if (ImGui::Button(tr("Lag egen ut fra denne"))) copyOf(machineDef(E.d.id));
    ImGui::SameLine();
    if (ImGui::Button(tr("Hent inn …"))) { auto r = pfd::open_file(tr("Hent inn en maskinfil"), "", {tr("Maskinfil"), "*.json *.JSON", tr("Alle filer"), "*"}).result(); if (!r.empty()) machImport(r[0]); }
    ImGui::SameLine();
    if (ImGui::Button(tr("Åpne mappen"))) openExternal(machDir());
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", machDir().c_str());
    ImGui::SameLine();
    if (ImGui::Button(tr("Les mappen på nytt"))) { const std::string id = E.d.id; readMachines(); choose(knownMachine(id) ? id : "fl"); }
    if (ed) {
      ImGui::SameLine();
      if (ImGui::Button(tr("Slett maskinen"))) machDelete();
    }
    if (cur() && cur()->ctl != E.d.id) {
      ImGui::SameLine();
      if (ImGui::Button(tr("Bruk på programmet"))) { setCtl(cur(), E.d.id); cur()->autoCtl = false; saveSession(); refresh(); msg(tr("Programmet bruker nå ") + std::string(tr(E.d.name))); }
    }
  }
  const float bw = ImGui::CalcTextSize(tr("Lukk")).x + ImGui::GetStyle().FramePadding.x * 2;
  ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetContentRegionMax().x - bw));
  if (ImGui::Button(tr("Lukk")) || (ImGui::IsKeyPressed(ImGuiKey_Escape) && !ImGui::IsAnyItemActive())) { if (ch) wrong = true; else end = true; }
  const std::string e = !E.err.empty() ? E.err : wrong ? std::string(tr("Lagre eller forkast endringene først")) : "";
  if (!e.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, TH.err); ImGui::TextWrapped("%s", e.c_str()); ImGui::PopStyleColor(); }
  if (end) { ImGui::CloseCurrentPopup(); dlg.clear(); }
  ImGui::EndPopup();
}
