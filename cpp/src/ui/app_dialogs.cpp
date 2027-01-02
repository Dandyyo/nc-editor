#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cfloat>
#include <fstream>

#include "../../third_party/pfd/portable-file-dialogs.h"
#include "app.h"
#include "cycles.h"
#include "files.h"
#include "imgui_stdlib.h"
#include "lang.h"
#include "theme.h"
#include "../engine/i18n.h"

using namespace nc;
std::string ctlName(const std::string& c);

void App::openDlg(const std::string& name, json st) { dlg = name; dlgState = std::move(st); dlgState["_open"] = true; dlgState["_o"] = true; }

// En dialog som vokser etter at den ble åpnet, flyttes opp så knappene nederst ikke havner utenfor vinduet
static void keepInside() {
  if (ImGui::IsWindowAppearing()) return;  // plassen midt i vinduet er ikke satt før høyden er kjent
  const ImVec2 p = ImGui::GetWindowPos(), s = ImGui::GetWindowSize();
  float* h = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("##hoyde"));
  if (*h == s.y) return;
  *h = s.y;
  if (const float y = std::max(0.f, std::min(p.y, ImGui::GetIO().DisplaySize.y - s.y)); y != p.y) ImGui::SetWindowPos(ImVec2(p.x, y));
}
bool beginModal(const char* title, bool open, float w, float h) {
  if (open) ImGui::OpenPopup(title);
  const ImVec2 D = ImGui::GetIO().DisplaySize;
  const float W = std::min(w, D.x * 0.98f);
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  if (h > 0) ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Appearing);
  // h = 0: høyden følger innholdet også etter at dialogen er åpnet, så knappene ikke havner under kanten når en linje kommer til
  ImGui::SetNextWindowSizeConstraints(ImVec2(h > 0 ? 0 : W, 0), ImVec2(h > 0 ? D.x * 0.98f : W, D.y * 0.96f));
  if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_NoSavedSettings | (h > 0 ? 0 : ImGuiWindowFlags_AlwaysAutoResize))) return false;
  keepInside();
  return true;
}

namespace {
bool field(const char* label, std::string& v, const char* hint = nullptr, float w = -1) {
  ImGui::TextUnformatted(label);
  ImGui::SetNextItemWidth(w);
  bool r = ImGui::InputText((std::string("##") + label).c_str(), &v);
  if (hint) { ImGui::PushTextWrapPos(0); ImGui::TextDisabled("%s", hint); ImGui::PopTextWrapPos(); }
  return r;
}
bool numField(const char* label, double& v, const char* hint = nullptr, const char* fmtS = "%.3f") {
  ImGui::TextUnformatted(label);
  ImGui::SetNextItemWidth(-1);
  bool r = ImGui::InputDouble((std::string("##") + label).c_str(), &v, 0, 0, fmtS);
  if (hint) { ImGui::PushTextWrapPos(0); ImGui::TextDisabled("%s", hint); ImGui::PopTextWrapPos(); }
  return r;
}
bool beginDlg(const char* title, bool& open, float w) {
  if (open) { ImGui::OpenPopup(title); open = false; }
  ImVec2 c = ImGui::GetMainViewport()->GetCenter();
  ImGui::SetNextWindowPos(c, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  w = std::min(w, ImGui::GetIO().DisplaySize.x * 0.98f);
  ImGui::SetNextWindowSizeConstraints(ImVec2(w, 0), ImVec2(w, ImGui::GetIO().DisplaySize.y * 0.9f));
  if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) return false;
  keepInside();
  return true;
}
// Piltastene i en liste. Gir true når valget er flyttet, så listen kan rulles til det (ikke i hvert bilde, for da virker ikke hjulet)
bool listKeys(int& sel) {
  const int s0 = sel;
  if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) sel++;
  if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) sel = std::max(0, sel - 1);
  return sel != s0;
}
bool priBtn(const char* l) {
  ImGui::PushStyleColor(ImGuiCol_Button, TH.ch); ImGui::PushStyleColor(ImGuiCol_Text, TH.chi); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, TH.chh);
  bool r = ImGui::Button(l);
  ImGui::PopStyleColor(3);
  return r;
}
}  // namespace

void App::cycleDlg(const std::string& g) {
  json st;
  auto& C = data["cycles"];
  const std::string& ctl = cur()->ctl;
  int ci = 0, hs = -1;
  while (ci < (int)C.size() && !cyc::fits(C[(size_t)ci], ctl)) ci++;
  if (ci == (int)C.size()) { msg(tr("Syklusveiviseren har ingen sykluser for denne maskinen. Se kodene i oppslaget.")); return; }
  cyc::Vals vals;
  if (g.empty()) {
    auto& L = cur()->text.lines;
    const int l = ed().cur.line;
    if (auto hit = cyc::cycleAt(C, L, l, ctl)) {
      for (size_t i = 0; i < C.size(); i++) if (&C[i] == hit->c) ci = (int)i;
      hs = hit->s;
      // felt som mangler på linjen, står tomme: verdien gjelder fra før, og standardverdien ville flyttet hullet
      vals = cyc::readCycle(*hit->c, std::vector<std::string>(L.begin() + hit->s, L.begin() + hit->s + hit->n)).v;
    } else if (auto o = cyc::cycleAt(C, L, l, "maz")) st["other"] = (*o->c)["g"];
  } else for (size_t i = 0; i < C.size(); i++) if (C[i]["g"] == g) ci = (int)i;
  if (hs < 0) vals = cyc::defaults(C[ci]);
  st["ci"] = ci; st["hit"] = hs; st["hitCi"] = hs >= 0 ? ci : -1; st["v"] = vals; st["doc"] = cur()->id; st["ver"] = cur()->text.ver;
  openDlg("cycle", st);
}

// Finn igjen programmet som er valgt som startprogram, når linjene over det er endret. Kalles før hver simulering, så
// angre, innlasting fra disken og omstart går samme vei
void App::findStart(Document& d) {
  if (d.prog < 0) return;
  const auto ix = index(engineDoc(d));
  auto name = [&](const Prog& q) { return q.o.has ? progName(q, *ix) : std::string(); };
  const Prog *p = nullptr, *at = nullptr;
  for (auto& q : ix->progs) {
    if (q.start == d.prog) at = &q;
    if (name(q) == d.progO && (!p || std::abs(q.start - d.prog) < std::abs(p->start - d.prog))) p = &q;
  }
  if (!p) p = at;  // O-nummeret er endret
  if (!p) msg(tr("Startprogrammet ") + d.progO + tr(" finnes ikke lenger. Det første programmet simuleres."), 9);
  else if (name(*p) != d.progO) msg(tr("Startprogrammet er nå ") + progName(*p, *ix));
  d.prog = p ? p->start : -1;
  d.progO = p ? name(*p) : "";
}

void App::dialogs() {
  if (dlg.empty()) return;
  bool open = dlgState.value("_open", false);
  dlgState["_open"] = false;
  auto close = [&] { ImGui::CloseCurrentPopup(); dlg.clear(); };
  float W = 520 * scale;
  auto& S = dlgState;
  if (dlg == "report") { reportDlg(); return; }
  if (dlg == "xform") { xformDlg(); return; }
  if (dlg == "toolr") { toolWin = true; dlg.clear(); ImGui::SetWindowFocus(tr("Verktøy i simuleringen")); return; }
  if (dlg == "snip") { snipDlg(); return; }
  if (dlg == "mach") { machDlg(); return; }
  if (dlg == "hist") { histDlg(); return; }
  if (dlg == "job") { jobDlg(); return; }
  if (dlg == "assist") { assistDlg(); return; }
  if (dlg == "sheet") { sheetDlg(); return; }
  if (dlg == "timeline") { timelineDlg(); return; }
  if (dlg == "dests") { destDlg(); return; }
  if (dlg == "send") { extern void sendDialog(App&); sendDialog(*this); return; }
  if (dlg == "save") {
    if (beginDlg(tr("Lagre endringer?"), open, W)) {
      Document* d = closeQueue.empty() ? nullptr : closeQueue.front();
      if (!d) { close(); ImGui::EndPopup(); return; }
      ImGui::TextWrapped(tr("%s har endringer som ikke er lagret."), d->name.c_str());
      ImGui::Spacing();
      bool next = false;
      if (priBtn(tr("Lagre"))) { if (save(d)) { if (!closingApp) removeDoc(d); next = true; } }
      ImGui::SameLine();
      if (ImGui::Button(tr("Ikke lagre"))) { if (closingApp) dropped.push_back(d); else removeDoc(d); next = true; }  // ved avslutning: filen åpnes fra disken neste gang
      ImGui::SameLine();
      if (ImGui::Button(tr("Avbryt")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) { stopClose(); close(); }
      if (next) {
        closeQueue.erase(std::remove(closeQueue.begin(), closeQueue.end(), d), closeQueue.end());  // ikke den første: på Windows kan krysset trykkes mens «Lagre som» er åpen, og da er køen en annen
        if (closeQueue.empty()) { close(); if (closingApp) quit = true; }
      }
      ImGui::EndPopup();
    }
  } else if (dlg == "conflict") {
    if (beginDlg(tr("Filen er endret"), open, W)) {
      Document* d = nullptr;
      for (auto& x : docs) if (x->id == S.value("doc", -1)) d = x.get();
      const json rest = S.value("rest", json::array());
      auto go = [&] { nextClose(); if (dlg.empty()) for (auto& x : docs) for (auto& r : rest) if (r == x->id) askDisk(x.get()); };
      if (d) ImGui::TextWrapped(tr("%s er endret på disken av et annet program siden du åpnet den."), d->name.c_str());
      if (ImGui::Button(tr("Avbryt")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) { stopClose(); close(); }
      ImGui::SameLine();
      if (ImGui::Button(tr("Last inn fra disk")) && d) {
        reload(d);
        close(); go();
      }
      ImGui::SameLine();
      if (priBtn(tr("Overskriv")) && d) {
        const int64_t t = d->mtime;
        d->mtime = -1; close();
        if (save(d)) go(); else { d->mtime = t; stopClose(); }  // det gikk ikke: neste gang må det spørres igjen
      }
      ImGui::EndPopup();
    }
  } else if (dlg == "rename") {
    if (beginDlg(tr("Gi nytt navn"), open, W)) {
      std::string n = S.value("n", "");
      if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
      bool ok = false;
      ImGui::SetNextItemWidth(-1);
      if (ImGui::InputText("##n", &n, ImGuiInputTextFlags_EnterReturnsTrue)) ok = true;
      S["n"] = n;
      if (ImGui::Button(tr("Avbryt")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
      ImGui::SameLine();
      if ((priBtn(tr("Endre")) || ok) && !trim(n).empty()) {
        for (auto& x : docs) if (x->id == S.value("doc", -1)) { x->name = trim(n); x->path.clear(); x->text.setDirty(); }
        saveSession(); close();
      }
      ImGui::EndPopup();
    }
  } else if (dlg == "goto") {
    if (beginDlg(tr("Gå til"), open, W)) {
      std::string q = S.value("q", "");
      if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
      ImGui::SetNextItemWidth(-1);
      bool enter = ImGui::InputTextWithHint("##gq", tr("120, N100, T3, O9100 eller tekst"), &q, ImGuiInputTextFlags_EnterReturnsTrue);
      S["q"] = q;
      int sel = S.value("sel", 0);
      const bool moved = listKeys(sel);
      std::string ql = lower(trim(q));
      std::vector<std::tuple<int, std::string, std::string>> L;
      bool num = !ql.empty() && std::all_of(ql.begin(), ql.end(), isDig);
      if (num) { int l = std::atoi(ql.c_str()) - 1; L.push_back({l, tr("Linje ") + ql, l >= 0 && l < (int)cur()->text.lines.size() ? cur()->text.lines[l] : ""}); }
      if (fresh()) {
        std::vector<std::pair<int, const Item*>> h;
        for (auto& i : sim->ana->items) {
          if (i.k == "wcs") continue;
          std::string t = lower(i.title);
          int r = t == ql ? 0 : startsWith(t, ql) ? 1 : containsI(t + " " + subText(i), ql) ? 2 : 9;
          if (r < 9 && (!ql.empty() || i.k == "tool" || i.k == "prog")) h.push_back({r, &i});
        }
        std::stable_sort(h.begin(), h.end(), [](auto& a, auto& b) { return a.first < b.first; });
        for (size_t k = 0; k < h.size() && k < 60; k++) L.push_back({h[k].second->line, h[k].second->title, subText(*h[k].second)});
      }
      sel = std::min(sel, std::max(0, (int)L.size() - 1));
      S["sel"] = sel;
      ImGui::BeginChild("gl", ImVec2(0, 340 * scale));
      int go = -1;
      for (int k = 0; k < (int)L.size(); k++) {
        auto& [l, t, s] = L[k];
        ImGui::PushID(k);
        if (ImGui::Selectable((tr("l. ") + std::to_string(l + 1) + "   " + t + "   " + s).c_str(), k == sel)) go = k;
        if (k == sel && (moved || ImGui::IsWindowAppearing())) ImGui::SetScrollHereY();
        ImGui::PopID();
      }
      if (L.empty()) ImGui::TextDisabled("%s", tr("Ingen treff"));
      ImGui::EndChild();
      if (enter && !L.empty()) go = sel;
      if (ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
      else if (go >= 0) { int l = std::get<0>(L[go]); close(); gotoLine(l); }
      ImGui::EndPopup();
    }
  } else if (dlg == "hint") {  // forslag ved markøren
    if (beginDlg(tr("Forslag"), open, W)) {
      const std::string& line = cur()->text.lines[ed().cur.line];
      int c = ed().cur.col, a = c;
      while (a > 0 && (isAlpha(line[a - 1]) || isDig(line[a - 1]) || line[a - 1] == '.' || line[a - 1] == '#')) a--;
      std::string q = upper(line.substr(a, c - a));
      std::vector<std::pair<std::string, std::string>> out;
      std::set<std::string> seen;
      if (fresh() && (q.empty() || q[0] == '#'))
        for (auto& [k, v] : sim->ana->vars) { std::string t = v.n.str ? "#<" + v.n.name + ">" : "#" + std::to_string(v.n.n); if (startsWith(t, q) && seen.insert(t).second) out.push_back({t, v.note.empty() ? varInfo(v.n, sim->m->ctl) : v.note}); }
      std::vector<json> gr; if (auto o = lang::ownCodes(cur()->ctl)) gr.push_back(*o);
      for (auto& g : data["ref"]) if (lang::fits(g["t"], cur()->ctl)) gr.push_back(g);
      for (auto& g : gr) {
        for (auto& e : g["e"]) {
          std::string k = tr(e[0].get<std::string>());
          std::string k2 = k.size() > 2 && (k[0] == 'G' || k[0] == 'M') && k[1] == '0' ? k.substr(0, 1) + k.substr(2) : k;
          if (q.empty() || startsWith(upper(k2), q) || startsWith(upper(k), q)) { std::string ins = i18n::comments(e[3].get<std::string>()); if (seen.insert(ins + k).second) out.push_back({ins, k + " " + tr(e[1].get<std::string>())}); }
          if (out.size() > 80) break;
        }
      }
      int sel = S.value("sel", 0);
      const bool moved = listKeys(sel);
      sel = std::min(sel, std::max(0, (int)out.size() - 1));
      S["sel"] = sel;
      ImGui::TextDisabled("%s", q.empty() ? tr("Alle koder") : (tr("Starter med ") + q).c_str());
      ImGui::BeginChild("hl", ImVec2(0, 320 * scale));
      int go = -1;
      for (int k = 0; k < (int)out.size(); k++) {
        ImGui::PushID(k);
        std::string first = out[k].first.substr(0, out[k].first.find('\n'));
        if (ImGui::Selectable((first + "   — " + out[k].second).c_str(), k == sel)) go = k;
        if (k == sel && moved) ImGui::SetScrollHereY();
        ImGui::PopID();
      }
      ImGui::EndChild();
      if (ImGui::IsKeyPressed(ImGuiKey_Enter) && !out.empty()) go = sel;
      if (ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
      else if (go >= 0) {
        close();
        ed().anchor = {ed().cur.line, a};
        ed().insert(out[go].first);
        changed(cur());
        ed().focused = true;
      }
      ImGui::EndPopup();
    }
  } else if (dlg == "settings") {
    static Settings T;
    static TimeCfg tc;
    static std::string tctl;
    if (open) { T = O; tctl = cur()->ctl; tc = O.tm(tctl); }
    if (beginDlg(tr("Innstillinger"), open, 640 * scale)) {
      ImGui::BeginChild("sc", ImVec2(0, std::min(620 * scale, ImGui::GetIO().DisplaySize.y * 0.72f)));
      if (ImGui::BeginTabBar("stb")) {
        if (ImGui::BeginTabItem(tr("Generelt"))) {
          ImGui::TextUnformatted("Språk / Language");  // likt på begge språk, så valget alltid kan finnes
          int lg = T.lang == "en" ? 1 : 0;
          ImGui::RadioButton("Norsk", &lg, 0); ImGui::SameLine(); ImGui::RadioButton("English", &lg, 1);
          T.lang = lg ? "en" : "nb";
          ImGui::TextUnformatted(tr("Maskin når programmet ikke avslører den"));
          ImGui::SetNextItemWidth(-1);
          std::string mn = !knownMachine(T.mach) ? std::string(tr("Finn ut selv")) : ctlName(T.mach);
          if (ImGui::BeginCombo("##mach", mn.c_str())) {
            if (ImGui::Selectable(tr("Finn ut selv"), T.mach == "auto")) T.mach = "auto";
            machMenu(T.mach, T.mach);
            ImGui::EndCombo();
          }
          ImGui::TextUnformatted(tr("Tall uten desimalpunkt"));
          int cv = T.calc ? 0 : 1;
          ImGui::RadioButton(tr("X100 = 100 mm"), &cv, 0); ImGui::SameLine(); ImGui::RadioButton(tr("X100 = 0,100 mm"), &cv, 1);
          T.calc = cv == 0;
          ImGui::TextDisabled("%s", tr("Velg det samme som maskinparameteren. Påvirker plottet, ikke koden."));
          ImGui::Checkbox(tr("Hopp over blokker med /"), &T.skip);
          ImGui::Checkbox(tr("G43.4 på Integrex: koordinatene følger delen"), &T.tcpT);
          ImGui::TextDisabled("%s", tr("Slå på hvis parameter F85 bit 2 er 0. Av betyr at C/U dreier delen under banen."));
          numField(tr("Referansepunkt X (radius)"), T.hx, tr("Maskinens nullpunkt sett fra delens nullpunkt. Brukes for G28, G30 og G53."));
          numField(tr("Referansepunkt Y"), T.hy);
          numField(tr("Referansepunkt Z"), T.hz);
          field(tr("Bakdokke på QuickTurn"), T.tail, tr("M-kode = frem eller tilbake. Kontroller mot maskinens M-kodeliste."));
          field(tr("Egne makrokoder"), T.links, tr("Koder som kaller makroer via parameter, f.eks. G100=9010, M6=9001."));
          ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(tr("Utseende"))) {
          ImGui::TextUnformatted(tr("Tema"));
          int th = T.theme == "light" ? 1 : T.theme == "dark" ? 2 : 0;
          ImGui::RadioButton(tr("Som systemet"), &th, 0); ImGui::SameLine(); ImGui::RadioButton(tr("Lyst"), &th, 1); ImGui::SameLine(); ImGui::RadioButton(tr("Mørkt"), &th, 2);
          T.theme = th == 1 ? "light" : th == 2 ? "dark" : "auto";
          ImGui::TextUnformatted(tr("Skriftstørrelse i koden"));
          ImGui::SetNextItemWidth(-1); ImGui::SliderFloat("##fs", &T.fs, 9, 32, "%.0f", ImGuiSliderFlags_AlwaysClamp);
          ImGui::TextUnformatted(tr("Størrelse på hele vinduet"));
          ImGui::SetNextItemWidth(-1); ImGui::SliderFloat("##ui", &T.ui, 0.7f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
          ImGui::TextUnformatted(tr("Linjeskift i nye filer"));
          int e = T.eol == "lf" ? 1 : 0;
          ImGui::RadioButton(tr("CRLF (Windows, de fleste styringer)"), &e, 0); ImGui::SameLine(); ImGui::RadioButton("LF (Linux)", &e, 1);
          T.eol = e ? "lf" : "crlf";
          ImGui::TextDisabled(tr("Grafikk: %s"), plot.glInfo.c_str());
          ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(tr("Tidsberegning"))) {
          ImGui::TextUnformatted(tr("Maskin"));
          ImGui::SetNextItemWidth(-1);
          if (ImGui::BeginCombo("##tctl", ctlName(tctl).c_str())) {
            if (std::string c; machMenu(tctl, c)) { T.time[tctl] = tc; tctl = c; tc = T.tm(tctl); }
            ImGui::EndCombo();
          }
          ImGui::PushTextWrapPos(0);
          ImGui::TextDisabled(tr("Tiden regnes med akselerasjon, fart i hjørner, ilgang per akse og tid uten bevegelse. %s Still inn verdiene, eller bruk Kalibrer i Tidsrapport."), tr(machineDef(tctl).note));
          ImGui::PopTextWrapPos();
          if (ImGui::BeginTable("tt", 2, ImGuiTableFlags_SizingStretchSame)) {
            for (auto& f : TIME_FIELDS) {
              ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(tr(f.label));
              ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); ImGui::InputDouble((std::string("##") + f.key).c_str(), &(tc.*f.p), 0, 0, f.fmt);
            }
            ImGui::EndTable();
          }
          if (ImGui::Button(tr("Tilbake til standardverdier"))) tc = timeDefaults(tctl);
          ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
      }
      ImGui::EndChild();
      ImGui::Separator();
      if (ImGui::Button(tr("Avbryt")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
      ImGui::SameLine();
      if (priBtn(tr("Lagre"))) {
        T.time[tctl] = tc;
        for (auto& t : T.time) t.second.fix();
        bool rel = T.mach != O.mach;
        auto keepRecent = O.recent;
        O = T;
        O.recent = keepRecent;
        if (O.lang != (i18n::en ? "en" : "nb")) setLang(O.lang);
        if (rel) for (auto& d : docs) if (d->autoCtl) setCtl(d.get(), detect(d->text.lines, O.mach));
        saveSettings(); applyTheme(); simCache.clear(); simOrder.clear(); refresh(true); close();
      }
      ImGui::EndPopup();
    }
  } else if (dlg == "lim") {
    static std::map<std::string, LimSet> E; static std::string ctl, err;  // alle maskinene som er vist, så ingenting går tapt når man bytter
    auto pick = [&](const std::string& c) { ctl = c; if (!E.count(c)) E[c] = O.lim.count(c) ? O.lim[c] : LimSet(); };
    if (open) { E.clear(); pick(cur()->ctl); err.clear(); }
    LimSet& L = E[ctl];
    if (beginDlg(tr("Endebegrensninger"), open, W)) {
      ImGui::TextUnformatted(tr("Maskin"));
      ImGui::SetNextItemWidth(-1);
      std::string other;
      if (ImGui::BeginCombo("##lctl", ctlName(ctl).c_str())) {
        machMenu(ctl, other);
        ImGui::EndCombo();
      }
      ImGui::TextDisabled(tr("Grensene lagres for hver maskin. Programmet som er åpent bruker %s."), ctlName(cur()->ctl).c_str());
      ImGui::Checkbox(tr("Kontroller endebegrensninger"), &L.on);
      int sys = L.sys == "m" ? 1 : 0;
      ImGui::RadioButton(tr("Arbeidskoordinater (som i programmet)"), &sys, 0); ImGui::RadioButton(tr("Maskinkoordinater (fra referansepunktet)"), &sys, 1);
      L.sys = sys ? "m" : "w";
      if (ImGui::BeginTable("lim", 3, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn(tr("Akse"), 0, 1.3f); ImGui::TableSetupColumn(tr("Minimum")); ImGui::TableSetupColumn(tr("Maksimum"));
        ImGui::TableHeadersRow();
        const char* AN[5] = {machineDef(ctl).mill ? "X" : tr("X (diameter)"), "Y", "Z", tr("B (grader)"), tr("C (grader)")};
        for (int k = 0; k < 5; k++) {
          ImGui::PushID(k);
          ImGui::TableNextRow(); ImGui::TableNextColumn();
          ImGui::Checkbox(AN[k], &L.ax[k]);
          ImGui::BeginDisabled(!L.ax[k]);
          ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); ImGui::InputText("##lo", L.lo(k));
          ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); ImGui::InputText("##hi", L.hi(k));
          ImGui::EndDisabled();
          ImGui::PopID();
        }
        ImGui::EndTable();
      }
      if (auto& q = machineDef(ctl).lim; !q.label.empty()) {
        if (ImGui::Button(tr(q.label))) { L.b0 = q.b0; L.b1 = q.b1; L.y0 = q.y0; L.y1 = q.y1; }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr(q.tip));
      }
      ImGui::PushTextWrapPos(0); ImGui::TextDisabled("%s", tr("Hak av aksene som skal kontrolleres. Tomme felt har ingen grense. C regnes rundt: C370 er det samme som C10.")); ImGui::PopTextWrapPos();
      ImGui::PushTextWrapPos(0);
      ImGui::TextDisabled("%s", tr("Bevegelser utenfor grensene vises som feil i Kontroll og blir røde i plottet. I arbeidskoordinater hoppes G28, G30 og G53 over, fordi simulatoren ikke kjenner nullpunktet ditt."));
      if (!err.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, TH.err); ImGui::TextUnformatted(err.c_str()); ImGui::PopStyleColor(); }
      ImGui::PopTextWrapPos();
      if (ImGui::Button(tr("Avbryt")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
      ImGui::SameLine();
      if (priBtn(tr("Lagre"))) {
        err.clear();
        auto norm = [&](std::string& s) {
          std::string t = trim(s);
          if (!t.empty() && std::string("XYZBCxyzbc").find(t[0]) != std::string::npos) t = trim(t.substr(1));
          if (t.size() > 2 && lower(t.substr(t.size() - 2)) == "mm") t = trim(t.substr(0, t.size() - 2));
          if (t.empty()) { s = ""; return true; }
          double v = parseNum(t);
          std::string chk = t; for (auto& c : chk) if (c == ',') c = '.';
          char* e = nullptr;
          std::string c2 = chk; size_t p; while ((p = c2.find("\xE2\x88\x92")) != std::string::npos) c2.replace(p, 3, "-"); while ((p = c2.find("\xE2\x80\x93")) != std::string::npos) c2.replace(p, 3, "-");
          std::strtod(c2.c_str(), &e);
          if (isNil(v) || (e && *e)) { err = tr("«") + s + tr("» er ikke et tall."); return false; }
          s = fmt(v, 6);
          return true;
        };
        auto check = [&](LimSet& q) {
          for (int k = 0; k < 5; k++) {
            if (!norm(*q.lo(k)) || !norm(*q.hi(k))) return false;
            if (q.ax[k] && !q.lo(k)->empty() && !q.hi(k)->empty() && parseNum(*q.lo(k)) >= parseNum(*q.hi(k))) { err = std::string(1, "XYZBC"[k]) + tr(": minimum må være mindre enn maksimum."); return false; }
          }
          return true;
        };
        auto same = [](LimSet a, LimSet b) { bool r = a.on == b.on && a.sys == b.sys; for (int k = 0; k < 5; k++) r = r && a.ax[k] == b.ax[k] && *a.lo(k) == *b.lo(k) && *a.hi(k) == *b.hi(k); return r; };
        std::vector<std::string> done, names;
        for (auto& q : E) {
          if (q.first != ctl && same(q.second, O.lim.count(q.first) ? O.lim[q.first] : LimSet())) continue;  // bare vist
          if (!check(q.second)) { if (q.first != ctl) err = ctlName(q.first) + ": " + err; other = q.first; break; }
          done.push_back(q.first); names.push_back(ctlName(q.first));
        }
        if (err.empty()) {
          for (auto& c : done) O.lim[c] = E[c];
          saveSettings();
          const bool mine = std::find(done.begin(), done.end(), cur()->ctl) != done.end();
          msg(!mine ? tr("Grensene er lagret for ") + join(names, ", ") + tr(". Programmet som er åpent bruker en annen maskin.") : !limOpt(cur()->ctl) ? tr("Grensene er lagret, men ingen kontroll er slått på.") : tr("Grensene er lagret og brukes på programmet."), 9);
          refresh(); close();
        }
      }
      if (!other.empty()) pick(other);
      ImGui::EndPopup();
    }
  } else if (dlg == "stock") {
    static Stock s; static std::string err; static bool want = false;  // want: forslaget venter på simuleringen
    if (open) { err.clear(); want = !cur()->stock; s = want ? Stock() : *cur()->stock; }
    if (want && fresh()) {
      want = false;
      const bool typed = stockJson(s) != stockJson(Stock());
      if (!typed && !suggestStock(s)) {
        if (auto bb = sim->m->bounds()) {
          auto upc = [](double v) { return std::ceil(v - 1e-6); };
          s.d = upc(std::max({std::fabs(bb->lo[0]), bb->hi[0], std::fabs(bb->lo[1]), bb->hi[1]}) * 2) + 2;
          s.l = upc(std::max(0.0, -bb->lo[2])) + 5;
          s.z = bb->hi[2] > 0 && bb->hi[2] < 5 ? 1 : 0;
          s.x0 = std::floor(bb->lo[0]) - 2; s.x1 = upc(bb->hi[0]) + 2; s.y0 = std::floor(bb->lo[1]) - 2; s.y1 = upc(bb->hi[1]) + 2; s.z0 = std::floor(bb->lo[2]); s.z1 = 0;
        }
      }
    }
    if (beginDlg(tr("Emne i plottet"), open, W)) {
      ImGui::TextWrapped("%s", cur()->stock ? tr("Emnet vises i alle visninger. Med «Solid emne» på tas materialet bort etter hvert som verktøyene går.") : want ? tr("Simuleringen er ikke ferdig ennå.") : tr("Verdiene er foreslått ut fra banen. Rett dem til det virkelige emnet."));
      int t = s.cyl ? 0 : 1;
      ImGui::RadioButton(tr("Sylinder (rundt emne)"), &t, 0); ImGui::SameLine(); ImGui::RadioButton(tr("Blokk"), &t, 1);
      s.cyl = t == 0;
      ImGui::Checkbox(tr("Vis emnet"), &s.on);
      if (s.cyl) { numField(tr("Diameter"), s.d); numField(tr("Innerdiameter (rør)"), s.id, tr("0 for massivt emne.")); numField(tr("Lengde"), s.l); numField(tr("Z på forkanten"), s.z, tr("Emnet går fra denne Z og bakover (minus).")); }
      else { numField(tr("X fra"), s.x0); numField(tr("X til"), s.x1); numField(tr("Y fra"), s.y0); numField(tr("Y til"), s.y1); numField(tr("Z fra (bunn)"), s.z0); numField(tr("Z til (topp)"), s.z1); }
      bool hasSub = false;
      if (fresh()) for (auto& st : sim->m->steps) if (st.sp == 2) { hasSub = true; break; }
      if (hasSub || s.subL != 0) {
        ImGui::Separator();
        ImGui::Checkbox(tr("Andre spindel jobber på samme emne"), &s.sub);
        if (s.sub) {
          numField(tr("Avstand mellom nullpunktene"), s.subL, tr("Z0 på andre spindel ligger så mange mm bak Z0 på hovedspindelen, målt langs delen. Er Z0 på andre spindel bakkanten av ferdig del, er dette delens lengde."));
          numField(tr("Vinkel ved overføring (C)"), s.subC, tr("Hvor mye delen er dreid når den står i andre spindel. Vanligvis 0."));
          ImGui::Checkbox(tr("Speil Y på andre spindel"), &s.subMir);
        }
      }
      if (fresh() && ImGui::Button(tr("Foreslå fra programmet"))) suggestStock(s);
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Diameter fra første planing, forkant fra ilgangene, og avstanden til andre spindel ut fra boringer og planing."));
      if (!err.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, TH.err); ImGui::TextWrapped("%s", err.c_str()); ImGui::PopStyleColor(); }
      if (ImGui::Button(tr("Fjern emnet"))) { cur()->stock.reset(); plotExtra(); saveSession(); close(); }
      ImGui::SameLine();
      if (ImGui::Button(tr("Avbryt")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
      ImGui::SameLine();
      if (priBtn(tr("Lagre"))) {
        bool ok = s.cyl ? (s.d > 0 && s.l > 0 && s.id < s.d) : (s.x0 < s.x1 && s.y0 < s.y1 && s.z0 < s.z1);
        if (!ok) err = s.cyl ? tr("Diameter og lengde må være større enn 0, og innerdiameter mindre enn diameter.") : tr("Fyll inn alle mål, med «fra» mindre enn «til».");
        else { cur()->stock = s; plotExtra(); plot.fit(); saveSession(); close(); }
      }
      ImGui::EndPopup();
    }
  } else if (dlg == "renum") {
    if (beginDlg(tr("Omnummerer N-blokker"), open, W)) {
      int mode = S.value("mode", 0);
      ImGui::TextUnformatted(tr("Hvilke linjer"));
      ImGui::RadioButton(tr("Alle linjer"), &mode, 0); ImGui::RadioButton(tr("Bare linjer som har N"), &mode, 1); ImGui::RadioButton(tr("Bare verktøyskifter"), &mode, 2);
      S["mode"] = mode;
      std::string a = S.value("a", "10"), s = S.value("s", "10");
      field(tr("Start"), a); field(tr("Steg"), s);
      S["a"] = a; S["s"] = s;
      ImGui::PushTextWrapPos(0); ImGui::TextDisabled("%s", tr("GOTO, M98 H/Q, M99 P og P/Q i G70–G73 og G270–G273 oppdateres. Beregnede hopp (GOTO#1) må du kontrollere selv.")); ImGui::PopTextWrapPos();
      if (ImGui::Button(tr("Avbryt")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
      ImGui::SameLine();
      if (machineDef(cur()->ctl).osp) { ImGui::NewLine(); ImGui::TextWrapped("%s", tr("N er navnet på konturer og hopp i Okuma OSP, og kan ikke nummereres om her.")); }
      else if (priBtn(tr("Omnummerer"))) {
        long long st = std::max(1LL, (long long)std::llround(N0(parseNum(a)) ? parseNum(a) : 10)), sp = std::max(1LL, (long long)std::llround(N0(parseNum(s)) ? parseNum(s) : 10));
        auto r = ops::renumber(cur()->text.lines, st, sp, mode == 0 ? "alle" : mode == 1 ? "fins" : "verktoy");
        if (r.last > 99999) { msg(tr("Ingenting er endret: N-numre har høyst fem sifre. Velg et mindre steg, eller bare linjer som har N."), 8); close(); }
        else applyLines(r.lines, tr("Omnummerert, ") + std::to_string(r.hop) + tr(" henvisninger oppdatert") + (r.dyn ? tr(". Programmet har beregnede hopp: kontroller dem.") : "") + (r.unsure.empty() ? "" : tr(". Linje ") + std::to_string(r.unsure[0] + 1) + tr(" viser til et N-nummer som finnes flere steder: rett den selv.")));
        close();
      }
      ImGui::EndPopup();
    }
  } else if (dlg == "values") {
    if (beginDlg(tr("Endre verdier"), open, W)) {
      const char* AD = "XYZFSUVWABCIJKRQHDT";
      int L = S.value("L", 2), op = S.value("op", 0), rng = S.value("rng", 0);
      ImGui::TextUnformatted(tr("Adresse"));
      ImGui::SetNextItemWidth(-1);
      std::string cl = std::string(1, AD[L]) + " – " + lang::adr(AD[L]);
      if (ImGui::BeginCombo("##L", cl.c_str())) { for (int i = 0; AD[i]; i++) if (ImGui::Selectable((std::string(1, AD[i]) + " – " + lang::adr(AD[i])).c_str(), i == L)) L = i; ImGui::EndCombo(); }
      ImGui::TextUnformatted(tr("Operasjon"));
      ImGui::RadioButton(tr("Legg til"), &op, 0); ImGui::SameLine(); ImGui::RadioButton(tr("Gang med"), &op, 1); ImGui::SameLine(); ImGui::RadioButton(tr("Sett til"), &op, 2);
      std::string v = S.value("v", "0");
      field(tr("Verdi"), v);
      bool has;
      auto sr = selRange(has);
      ImGui::TextUnformatted(tr("Område"));
      ImGui::RadioButton(tr("Hele programmet"), &rng, 0);
      if (has) { ImGui::SameLine(); ImGui::RadioButton((tr("Merkede linjer (") + std::to_string(sr.first + 1) + "–" + std::to_string(sr.second + 1) + ")").c_str(), &rng, 1); } else rng = 0;
      S["L"] = L; S["op"] = op; S["v"] = v; S["rng"] = rng;
      ImGui::PushTextWrapPos(0); ImGui::TextDisabled("%s", tr("Verdier med variabler røres ikke, og heller ikke mål på linjer med G28, G53, G65, G10 og lignende, turtallsgrensen eller F i gjenging. «Legg til» hopper også over G91.")); ImGui::PopTextWrapPos();
      if (ImGui::Button(tr("Avbryt")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
      ImGui::SameLine();
      if (priBtn(tr("Endre"))) {
        double x = parseNum(v);
        if (isNil(x)) msg(tr("Verdien må være et tall"));
        else {
          auto r = ops::values(cur()->text.lines, AD[L], op == 0 ? '+' : op == 1 ? '*' : '=', x, O.calc, rng ? sr.first : 0, rng ? sr.second : 1 << 30, cur()->ctl);
          applyLines(r.lines, std::to_string(r.n) + tr(" verdier endret, ") + std::to_string(r.skip) + tr(" linjer hoppet over") + (r.tap < 0 ? "" : tr(". Linje ") + std::to_string(r.tap + 1) + tr(": stigningen i gjengetappingen er endret. F må følge S")));
          close();
        }
      }
      ImGui::EndPopup();
    }
  } else if (dlg == "prog") {
    if (beginDlg(tr("Startprogram for simulering"), open, W)) {
      if (fresh()) {
        auto& ix = *sim->ana->ix;
        for (auto& p : ix.progs) {
          bool on = cur()->prog == p.start || (cur()->prog < 0 && &p == &ix.progs[0]);
          if (ImGui::Selectable((progName(p, ix) + "  " + p.title).c_str(), on)) { cur()->prog = p.start; cur()->progO = p.o.has ? progName(p, ix) : ""; refresh(); close(); saveSession(); }
        }
      }
      if (ImGui::Button(tr("Lukk")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
      ImGui::EndPopup();
    }
  } else if (dlg == "waits") {
    if (beginDlg(tr("Ventekoder"), open, 600 * scale)) {
      auto& rows = S["rows"];
      if (rows.empty()) ImGui::TextWrapped(tr("Alle %d ventekoder stemmer overens i rekkefølge."), S.value("n", 0));
      else {
        ImGui::TextWrapped("%s", tr("Kodene kommer ikke i samme rekkefølge i de to kanalene. Maskinen vil bli stående og vente her:"));
        for (auto& r : rows) { ImGui::Separator(); ImGui::TextWrapped("%s: %s", S["names"][0].get<std::string>().c_str(), r[0].get<std::string>().c_str()); ImGui::TextWrapped("%s: %s", S["names"][1].get<std::string>().c_str(), r[1].get<std::string>().c_str()); }
      }
      if (priBtn(tr("Lukk")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
      ImGui::EndPopup();
    }
  } else if (dlg == "keys") {
    if (beginDlg(tr("Hurtigtaster"), open, 620 * scale)) {
      const char* K[][2] = {{"Ctrl+O / Ctrl+S", tr("Åpne / lagre")}, {"Ctrl+Shift+S", tr("Lagre som")}, {"Ctrl+N", tr("Nytt program")}, {"Ctrl+F", tr("Åpne eller lukk søk")}, {"F3 / Shift+F3", tr("Neste / forrige treff")}, {"Ctrl+G", tr("Gå til linje, N, T, O eller tekst")},
                            {"Alt+↓ / Alt+↑", tr("Neste / forrige verktøyskifte")}, {tr("Ctrl+klikk eller F12"), tr("Gå til GOTO-mål, makro eller der variabelen settes")}, {"Alt+←", tr("Tilbake")}, {tr("Ctrl+mellomrom"), tr("Forslag")},
                            {"Ctrl+Z / Ctrl+Y", tr("Angre / gjenta")}, {"Ctrl+D", tr("Dupliser linjen")}, {"Ctrl+B", tr("Bokmerke av/på")}, {"F8 / Shift+F8", tr("Neste / forrige bokmerke")}, {"Ctrl+Shift+F", tr("Søk i alle åpne programmer")}, {"Ctrl+\\", tr("Delt vindu")}, {"F7 / Shift+F7", tr("Neste / forrige forskjell")}, {"F5", tr("Spill av / pause")},
                            {"F10 / Shift+F10", tr("Én blokk fram / tilbake")}, {"F9", tr("Syklusveiviser: fyll ut eller endre syklusen ved markøren")}, {"Ctrl+/", tr("Blokkhopp av/på")}, {tr("Klikk i margen"), tr("Stoppunkt for avspilling")}, {"Ctrl+J", tr("Sett inn kodesnutt")}, {"F11 / Shift+F11", tr("Makro-feilsøker: steg inn / steg ut")}, {tr("F10 / F5 i feilsøkeren"), tr("Steg over / fortsett til stopp")}, {tr("Klikk på trekanten i margen"), tr("Brett sammen eller fold ut en operasjon")},
                            {tr("Plott"), tr("Dra for å flytte eller rotere (3D), hjul for zoom, dobbeltklikk tilpasser, klikk på en bane går til linjen")}, {tr("Dra filer inn i vinduet"), tr("Åpner dem. En STEP- eller STL-fil blir modellen programmet sammenlignes med")}};
      if (ImGui::BeginTable("k", 2, ImGuiTableFlags_SizingStretchProp)) {
        for (auto& k : K) { ImGui::TableNextColumn(); ImGui::PushFont(fUiB, 0); ImGui::TextUnformatted(k[0]); ImGui::PopFont(); ImGui::TableNextColumn(); ImGui::TextWrapped("%s", k[1]); }
        ImGui::EndTable();
      }
      if (priBtn(tr("Lukk")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
      ImGui::EndPopup();
    }
  } else if (dlg == "about") {
    if (beginDlg(tr("Om ChipHappens"), open, W)) {
      ImGui::PushFont(fUiB, 0); ImGui::TextUnformatted("ChipHappens " NC_VERSJON); ImGui::PopFont();
      ImGui::TextWrapped("%s", tr("NC-editor med Macro B, simulering og tidsberegning for Mazak Integrex, DMG Mori NTX, Fanuc dreiebenk med C/Y og Mazak QuickTurn. Skrevet i C++ med Dear ImGui, GLFW og OpenGL."));
      ImGui::PushTextWrapPos(0); // stien og navnet på skjermkortet kan være lange
      ImGui::TextDisabled(tr("Innstillinger og økt: %s"), cfgDir.c_str());
      ImGui::TextDisabled(tr("Grafikk: %s"), plot.glInfo.c_str());
      ImGui::PopTextWrapPos();
      ImGui::TextWrapped("%s", tr("Skrifter: Barlow og JetBrains Mono (SIL Open Font License). Biblioteker: Dear ImGui, GLFW (zlib/MIT), nlohmann/json (MIT), portable-file-dialogs (WTFPL)."));
      if (priBtn(tr("Lukk")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
      ImGui::EndPopup();
    }
  } else if (dlg == "png") {
    close();
    std::string p = pfd::save_file(tr("Lagre bilde av plottet"), cur()->name + ".png", {tr("PNG-bilde"), "*.png"}).result();
    if (!p.empty()) savePlot(p);
  } else if (dlg == "time") {
    timeReport();
  } else if (dlg == "cycle") {
    auto& C = data["cycles"];
    int ci = S.value("ci", 0), hitCi = S.value("hitCi", -1), hs = S.value("hit", -1);
    if (S.value("doc", 0) != cur()->id || S.value("ver", 0LL) != cur()->text.ver) hs = -1;  // et annet program ble åpnet imens
    const json& c = C[ci];
    bool edit = hitCi == ci && hs >= 0;
    cyc::Vals v = S["v"].get<cyc::Vals>();
    auto hitLines = [&](const json& k) { auto& L = cur()->text.lines; return std::vector<std::string>(L.begin() + hs, L.begin() + hs + (int)k["lines"].size()); };
    if (beginDlg(tr("Syklusveiviser"), open, 700 * scale)) {
      ImGui::PushFont(fUiB, 0);
      ImGui::TextUnformatted(((edit ? tr("Endre ") : "") + c["g"].get<std::string>() + " " + tr(c["name"].get<std::string>())).c_str());
      ImGui::PopFont();
      if (S.contains("other")) { ImGui::PushStyleColor(ImGuiCol_Text, TH.warn); ImGui::TextWrapped(tr("%s på linjen betyr noe annet på denne maskinen enn i veiviseren. Endre den i NC-assistenten (F2)."), S["other"].get<std::string>().c_str()); ImGui::PopStyleColor(); }
      if (!cyc::fits(c, cur()->ctl)) { ImGui::PushStyleColor(ImGuiCol_Text, TH.warn); ImGui::TextWrapped("%s", tr("Denne syklusen gjelder Mazak Integrex. Koden betyr noe annet på maskinen programmet er laget for.")); ImGui::PopStyleColor(); }
      else if (cur()->ctl != "maz") ImGui::TextDisabled("%s", tr("Syklusene følger Mazak Integrex (SmoothAi). Kontroller formatet for denne maskinen."));
      ImGui::SetNextItemWidth(-1);
      if (ImGui::BeginCombo("##cy", (c["g"].get<std::string>() + "  " + tr(c["name"].get<std::string>())).c_str(), ImGuiComboFlags_HeightLarge)) {
        std::string grp;
        for (size_t i = 0; i < C.size(); i++) {
          if (C[i]["grp"] != grp) { grp = C[i]["grp"]; ImGui::SeparatorText(tr(grp)); }
          if (ImGui::Selectable((C[i]["g"].get<std::string>() + "  " + tr(C[i]["name"].get<std::string>())).c_str(), (int)i == ci)) {
            ci = (int)i;
            v = ci == hitCi && hs >= 0 ? cyc::readCycle(C[i], hitLines(C[i])).v : cyc::defaults(C[i]);
          }
        }
        ImGui::EndCombo();
      }
      edit = hitCi == ci && hs >= 0;
      ImGui::PushTextWrapPos(0);
      ImGui::TextDisabled("%s", tr(C[ci]["desc"].get<std::string>()));
      ImGui::PopTextWrapPos();
      ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(FLT_MAX, ImGui::GetIO().DisplaySize.y * 0.5f));
      ImGui::BeginChild("cyf", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
      int li = 0;
      const json& cc = C[ci];
      for (auto& ln : cc["lines"]) {
        if (cc["lines"].size() > 1) ImGui::SeparatorText((tr("Linje ") + std::to_string(li + 1)).c_str());
        if (ImGui::BeginTable(("cf" + std::to_string(li)).c_str(), 2, ImGuiTableFlags_SizingStretchProp)) {
          ImGui::TableSetupColumn("a", ImGuiTableColumnFlags_WidthStretch, 1.4f);
          ImGui::TableSetupColumn("b", ImGuiTableColumnFlags_WidthStretch, 1.0f);
          for (auto& f : ln) {
            auto& o = f["o"];
            if (o.value("fix", 0)) continue;
            const std::string id = cyc::key(li, f);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            std::string nm = tr(f["name"].get<std::string>());
            if (!f["a"].get<std::string>().empty() && !o.value("n", 0)) nm += "  (" + f["a"].get<std::string>() + ")";
            if (o.value("r", 0)) ImGui::PushStyleColor(ImGuiCol_Text, TH.acc);
            ImGui::PushFont(fUiB, 0); ImGui::TextUnformatted(nm.c_str()); ImGui::PopFont();
            if (o.value("r", 0)) ImGui::PopStyleColor();
            if (!f["help"].get<std::string>().empty()) { ImGui::PushTextWrapPos(0); ImGui::TextDisabled("%s", tr(f["help"].get<std::string>())); ImGui::PopTextWrapPos(); }
            ImGui::TableNextColumn();
            ImGui::PushID(id.c_str());
            ImGui::SetNextItemWidth(-1);
            std::string& val = v[id];
            if (o.contains("s")) {
              std::string shown = edit && val.empty() ? tr("ikke på linjen") : val;
              bool blank = edit;  // ved endring kan feltet mangle på linjen
              for (auto& s : o["s"]) { if (s[0].get<std::string>() == val) shown = tr(s[1].get<std::string>()); if (s[0] == "") blank = false; }
              if (ImGui::BeginCombo("##s", shown.c_str())) { if (blank && ImGui::Selectable(tr("ikke på linjen"), val.empty())) val.clear(); for (auto& s : o["s"]) if (ImGui::Selectable(tr(s[1].get<std::string>()), s[0] == val)) val = s[0]; ImGui::EndCombo(); }
            } else ImGui::InputTextWithHint("##v", edit ? tr("ikke på linjen") : o.value("r", 0) ? tr("påkrevd") : tr("tomt"), &val);
            ImGui::PopID();
          }
          ImGui::EndTable();
        }
        li++;
      }
      if (cc["lines"].empty()) ImGui::TextDisabled("%s", tr("Ingen verdier å fylle inn."));
      ImGui::EndChild();
      cyc::Built b = edit ? cyc::updateCycle(cc, hitLines(cc), v) : cyc::buildCycle(cc, v);
      ImGui::PushFont(fMono, 0);
      ImGui::PushStyleColor(ImGuiCol_ChildBg, TH.pn);
      ImGui::BeginChild("prev", ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * std::min<size_t>(6, std::count(b.code.begin(), b.code.end(), '\n') + 1) + 18), ImGuiChildFlags_AlwaysUseWindowPadding);
      ImGui::TextUnformatted(b.code.c_str());
      ImGui::EndChild();
      ImGui::PopStyleColor();
      ImGui::PopFont();
      if (!b.err.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, TH.err); ImGui::TextWrapped(tr("Mangler: %s"), join(b.err, ", ").c_str()); ImGui::PopStyleColor(); }
      if (!b.bad.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, TH.err); ImGui::TextWrapped(tr("Må være et helt tall: %s"), join(b.bad, ", ").c_str()); ImGui::PopStyleColor(); }
      if (ImGui::Button(tr("Avbryt")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
      ImGui::SameLine();
      if (priBtn(edit ? tr("Oppdater") : tr("Sett inn")) && b.err.empty() && b.bad.empty()) {
        auto& e = ed();
        if (edit) {
          const int n = (int)cc["lines"].size();
          if (b.code == join(hitLines(cc), "\n")) msg(tr("Ingenting er endret"));
          else {
            e.anchor = {hs, 0};
            e.cur = {hs + n - 1, (int)cur()->text.lines[hs + n - 1].size()};
            e.insert(b.code);
            changed(cur());
            msg(cc["g"].get<std::string>() + tr(" er oppdatert"));
          }
        } else {
          int l = e.cur.line;
          bool empty = trim(cur()->text.lines[l]).empty();
          if (empty) { e.anchor = e.cur = {l, 0}; e.insert(b.code); }
          else { e.anchor = e.cur = {l, (int)cur()->text.lines[l].size()}; e.insert("\n" + b.code); }
          changed(cur());
          msg(cc["g"].get<std::string>() + tr(" er satt inn"));
        }
        e.focused = true;
        close();
      }
      ImGui::EndPopup();
    }
    if (!dlg.empty()) { S["ci"] = ci; S["v"] = v; }
  }
}

/* ---------- Tidsrapport og kalibrering ---------- */
void App::timeReport() {
  bool open = dlgState.value("_open2", true);
  dlgState["_open2"] = false;
  if (!beginDlg(tr("Tidsrapport"), open, 760 * scale)) return;
  auto close = [&] { ImGui::CloseCurrentPopup(); dlg.clear(); };
  if (!fresh()) { ImGui::TextUnformatted(tr("Simuleringen er ikke ferdig ennå.")); if (ImGui::Button(tr("Lukk"))) close(); ImGui::EndPopup(); return; }
  auto& m = *sim->m;
  Document* d = cur();
  ImGui::PushFont(fUiB, 0);
  ImGui::Text(tr("%s: ca. %s"), d->name.c_str(), dur(m.time).c_str());
  ImGui::PopFont();
  ImGui::TextDisabled(tr("Maskin: %s. Verdiene kan endres under Innstillinger → Tidsberegning."), ctlName(d->ctl).c_str());
  if (ImGui::BeginTable("sum", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
    ImGui::TableSetupColumn(tr("Del")); ImGui::TableSetupColumn(tr("Tid")); ImGui::TableSetupColumn(tr("Andel"));
    ImGui::TableHeadersRow();
    auto row = [&](const char* n, double t) { if (t <= 0) return; ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextUnformatted(n); ImGui::TableNextColumn(); ImGui::TextUnformatted(dur(t).c_str()); ImGui::TableNextColumn(); ImGui::Text("%.1f %%", m.time > 0 ? t / m.time * 100 : 0); };
    row(tr("Mating"), m.tsum.cut); row(tr("Ilgang"), m.tsum.rapid); row(tr("Gjenging"), m.tsum.thread);
    for (int k = 0; k < TK_N; k++) row(tr(TIME_KIND_NAMES[k]), m.tsum.kind[k]);
    ImGui::EndTable();
  }
  ImGui::SeparatorText(tr("Per verktøy"));
  ImGui::BeginChild("tl", ImVec2(0, 260 * scale));
  if (ImGui::BeginTable("tools", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Sortable)) {
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn(tr("Linje")); ImGui::TableSetupColumn(tr("Verktøy")); ImGui::TableSetupColumn(tr("Mating")); ImGui::TableSetupColumn(tr("Ilgang")); ImGui::TableSetupColumn(tr("Annet")); ImGui::TableSetupColumn(tr("Sum"));
    ImGui::TableHeadersRow();
    std::vector<int> idx;
    for (size_t i = 0; i < m.tools.size(); i++) if (m.tools[i].cut + m.tools[i].rap + m.tools[i].other > 0) idx.push_back((int)i);
    if (auto* ss = ImGui::TableGetSortSpecs()) if (ss->SpecsCount) {
      auto& sp = ss->Specs[0];
      auto key = [&](int i) { auto& t = m.tools[i]; switch (sp.ColumnIndex) { case 0: return (double)t.line; case 1: return t.T; case 2: return t.cut; case 3: return t.rap; case 4: return t.other; default: return t.cut + t.rap + t.other; } };
      std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) { return sp.SortDirection == ImGuiSortDirection_Ascending ? key(a) < key(b) : key(a) > key(b); });
    }
    for (int i : idx) {
      auto& t = m.tools[i];
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::PushID(i);
      if (ImGui::Selectable(std::to_string(t.line + 1).c_str(), false, ImGuiSelectableFlags_SpanAllColumns)) { Document* dd = nullptr; for (auto& x : docs) if (x->id == t.doc) dd = x.get(); close(); gotoLine(t.line, dd); }
      ImGui::PopID();
      ImGui::TableNextColumn(); ImGui::Text("T%s", fmt(t.T).c_str());
      ImGui::TableNextColumn(); ImGui::TextUnformatted(dur(t.cut).c_str());
      ImGui::TableNextColumn(); ImGui::TextUnformatted(dur(t.rap).c_str());
      ImGui::TableNextColumn(); ImGui::TextUnformatted(dur(t.other).c_str());
      ImGui::TableNextColumn(); ImGui::TextUnformatted(dur(t.cut + t.rap + t.other).c_str());
    }
    ImGui::EndTable();
  }
  ImGui::EndChild();
  ImGui::SeparatorText(tr("Kalibrer mot maskinen"));
  ImGui::PushTextWrapPos(0);
  ImGui::TextDisabled(tr("Skriv inn tiden programmet faktisk brukte på maskinen. Korreksjonen lagres for %s og brukes på alle programmer for den maskinen."), ctlName(d->ctl).c_str());
  ImGui::PopTextWrapPos();
  std::string real = dlgState.value("real", "");
  ImGui::SetNextItemWidth(200 * scale);
  ImGui::InputTextWithHint("##real", tr("f.eks. 1:18:00 eller 78"), &real);
  dlgState["real"] = real;
  ImGui::SameLine();
  // tolk t:mm:ss, mm:ss eller minutter
  double mins = NIL;
  {
    std::vector<double> parts;
    std::string cur2;
    bool ok = !trim(real).empty();
    for (char c : trim(real) + ":") { if (c == ':') { double v = parseNum(cur2); if (isNil(v)) ok = false; parts.push_back(v); cur2.clear(); } else cur2 += c; }
    if (ok) { if (parts.size() == 1) mins = parts[0]; else if (parts.size() == 2) mins = parts[0] + parts[1] / 60; else if (parts.size() == 3) mins = parts[0] * 60 + parts[1] + parts[2] / 60; }
  }
  TimeCfg tc = O.tm(d->ctl);
  if (ImGui::Button(tr("Kalibrer")) && !isNil(mins) && mins > 0 && m.time > 0) {
    double nf = m.opt.tm.factor * mins / m.time;  // korreksjonen tiden er regnet med. Ved dobbeltklikk er tc alt den nye
    tc.factor = std::max(10.0, std::min(500.0, nf));
    O.time[d->ctl] = tc;
    saveSettings();
    simCache.clear(); simOrder.clear();
    refresh(true);
    msg(tr("Korreksjonen for ") + ctlName(d->ctl) + tr(" er nå ") + fmt(tc.factor, 1) + " %", 9);
  }
  ImGui::SameLine();
  ImGui::TextDisabled(tr("Korreksjon nå: %s %%"), fmt(tc.factor, 1).c_str());
  if (!isNil(mins) && m.time > 0) ImGui::TextDisabled(tr("Avvik: %+.1f %%"), (m.time / mins - 1) * 100);
  ImGui::Separator();
  if (ImGui::Button(tr("Lagre som CSV …"))) {
    std::string p = pfd::save_file(tr("Lagre tidsrapport"), d->name + tr("-tid.csv"), {"CSV", "*.csv"}).result();
    if (!p.empty()) {
      std::string o = tr("Linje;Verktøy;Mating (s);Ilgang (s);Annet (s);Sum (s)\r\n");
      for (auto& t : m.tools) { char b[256]; std::snprintf(b, sizeof b, "%d;T%s;%.1f;%.1f;%.1f;%.1f\r\n", t.line + 1, fmt(t.T).c_str(), t.cut * 60, t.rap * 60, t.other * 60, (t.cut + t.rap + t.other) * 60); o += b; }
      char b[128]; std::snprintf(b, sizeof b, tr(";Totalt;;;;%.1f\r\n"), m.time * 60); o += b;
      std::string err;
      msg(files::writeAtomic(p, "\xEF\xBB\xBF" + o, &err) ? tr("Tidsrapporten er lagret") : tr("Lagring feilet: ") + err);
    }
  }
  ImGui::SameLine();
  if (priBtn(tr("Lukk")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
  ImGui::EndPopup();
}
