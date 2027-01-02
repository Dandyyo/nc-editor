#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>

#include "app.h"
#include "cycles.h"
#include "dbgvalue.h"
#include "files.h"
#include "imgui_internal.h"
#include "imgui_stdlib.h"
#include "icons.h"
#include "lang.h"
#include "theme.h"
#include "../engine/i18n.h"

using namespace nc;

namespace {
// knapp i verktøylinjen
bool tbtn(const char* label, bool on = false, const char* tip = nullptr) {
  ImGui::PushStyleColor(ImGuiCol_Button, on ? TH.chon : TH.ch);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? TH.chon : TH.chh);
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, TH.chh);
  ImGui::PushStyleColor(ImGuiCol_Text, on ? TH.chont : TH.chi);
  ImGui::PushStyleColor(ImGuiCol_Border, 0);
  bool r = ImGui::Button(label);
  ImGui::PopStyleColor(5);
  if (tip && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s", tip);
  return r;
}
// pil-ikon for angre/gjenta
bool iconBtn(const char* id, bool redo, bool enabled, const char* tip) {
  ImVec2 sz(ImGui::GetFrameHeight() * 1.25f, ImGui::GetFrameHeight());
  ImGui::PushStyleColor(ImGuiCol_Button, TH.ch);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, TH.chh);
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, TH.chh);
  ImGui::PushStyleColor(ImGuiCol_Border, 0);
  ImGui::BeginDisabled(!enabled);
  bool r = ImGui::Button(id, sz);
  ImGui::EndDisabled();
  ImGui::PopStyleColor(4);
  ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(), c((a.x + b.x) / 2, (a.y + b.y) / 2);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  float s = sz.y * 0.26f, dir = redo ? 1.f : -1.f;
  ImU32 col = enabled ? TH.chi : (TH.chi & 0x00ffffff) | 0x60000000;
  dl->PathArcTo(ImVec2(c.x, c.y + s * 0.2f), s, redo ? -PI * 0.95f : -PI * 0.05f, redo ? -PI * 0.05f + PI * 0.55f : -PI * 0.95f - PI * 0.55f, 16);
  dl->PathStroke(col, 0, 2.0f);
  ImVec2 tip0(c.x + dir * s * 0.98f, c.y + s * 0.15f);
  if (!redo) tip0 = ImVec2(c.x - s * 0.98f, c.y + s * 0.15f);
  ImVec2 p = redo ? ImVec2(c.x + s, c.y + s * 0.2f) : ImVec2(c.x - s, c.y + s * 0.2f);
  dl->AddTriangleFilled(ImVec2(p.x - s * 0.45f, p.y - s * 0.05f), ImVec2(p.x + s * 0.45f, p.y - s * 0.05f), ImVec2(p.x, p.y + s * 0.5f), col);
  (void)tip0;
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s", tip);
  return r;
}
bool chip(const char* label, bool on) {
  ImGui::PushStyleColor(ImGuiCol_Button, on ? TH.ch : TH.bg);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? TH.chh : TH.pn);
  ImGui::PushStyleColor(ImGuiCol_Text, on ? TH.chi : TH.ink);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12);
  bool r = ImGui::Button(label);
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(3);
  return r;
}
// Plasser neste element på samme linje hvis det får plass, ellers ny linje
void fitNext(float w) {
  ImGui::SameLine();
  float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
  if (ImGui::GetCursorScreenPos().x + w > right) ImGui::NewLine();
}
// Musen er over raden, og ingen meny, dialog eller flytende vindu ligger foran
bool rowHovered(ImVec2 a, ImVec2 b) { return ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(a, b); }
// Liste med rader av ulik høyde, der bare de synlige tegnes. ImGuiListClipper regner med at alle er like høye, og da
// havner det som kommer etter listen, oppå de siste radene. Høydene regnes på nytt når key endres.
struct Rows {
  std::string key;
  std::vector<float> y{0};  // der hver rad starter, og til slutt hele høyden
  template <class H> void measure(const std::string& k, int n, H height) {
    if (k == key) return;
    key = k; y.assign(1, 0);
    for (int i = 0; i < n; i++) y.push_back(y.back() + height(i));
  }
  template <class D> void draw(D row) {
    const float y0 = ImGui::GetCursorPosY(), a = ImGui::GetScrollY() - y0, b = a + ImGui::GetWindowHeight();
    const int n = (int)y.size() - 1;
    for (int i = std::max(0, (int)(std::upper_bound(y.begin(), y.end(), a) - y.begin()) - 1); i < n && y[(size_t)i] < b; i++) { ImGui::SetCursorPosY(y0 + y[(size_t)i]); row(i); }
    ImGui::SetCursorPosY(y0 + y.back());
    ImGui::Dummy(ImVec2(0, 0));  // ImGui krever noe etter flyttingen for å utvide listen
  }
};
float bw(const char* t) { return ImGui::CalcTextSize(t, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2; }
float cw(const char* t) { return ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(t, nullptr, true).x; }
}  // namespace

std::string ctlName(const std::string& c) { return knownMachine(c) ? std::string(tr(machineDef(c).name)) : c + tr(" (mangler)"); }


void App::statusBar() {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImVec2 p = ImGui::GetCursorScreenPos();
  float W = ImGui::GetIO().DisplaySize.x;
  dl->AddRectFilled(ImVec2(0, p.y - 3), ImVec2(W, p.y + ImGui::GetFrameHeight() + 8), TH.pn);
  dl->AddLine(ImVec2(0, p.y - 3), ImVec2(W, p.y - 3), TH.ln);
  ImGui::AlignTextToFramePadding();
  Document* d = cur();
  std::string pos;
  if (!plotPos.empty()) pos = plotPos;
  else {
    auto& e = ed();
    pos = tr("Linje ") + std::to_string(e.cur.line + 1) + tr(" av ") + std::to_string(d->text.lines.size()) + tr(", kol. ") + std::to_string(cellOf(d->text.lines[e.cur.line], e.cur.col) + 1);
    if (e.hasSel()) pos += ", " + std::to_string(e.selText().size()) + tr(" merket");
  }
  ImGui::TextUnformatted(pos.c_str());
  ImGui::SameLine(330 * scale);
  ImGui::SetNextItemWidth(190 * scale);
  if (ImGui::BeginCombo("##ctl", ctlName(d->ctl).c_str())) {
    std::string c;
    if (machMenu(d->ctl, c)) { setCtl(d, c); d->autoCtl = false; saveSession(); refresh(); }
    ImGui::Separator();
    if (ImGui::Selectable(tr("Lag eller endre maskin …"))) openDlg("mach");
    ImGui::EndCombo();
  }
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s", d->autoCtl ? tr("Maskinen er funnet ut fra koden") : tr("Maskinen er valgt"));
  ImGui::SameLine();
  ImGui::SetNextItemWidth(80 * scale);
  if (ImGui::BeginCombo("##eol", d->eol == "crlf" ? "CRLF" : "LF")) {
    if (ImGui::Selectable("CRLF", d->eol == "crlf")) { d->eol = "crlf"; d->text.setDirty(); }
    if (ImGui::Selectable("LF", d->eol == "lf")) { d->eol = "lf"; d->text.setDirty(); }
    ImGui::EndCombo();
  }
  ImGui::SameLine();
  int f = 0, w = 0;
  const bool known = fresh();  // mens det regnes, er feilene fra det forrige programmet
  if (known) for (auto& x : allProbs()) { if (x.sev == "feil") f++; else if (x.sev == "advarsel") w++; }
  std::string pt = !known ? tr("Kontroll") : f || w ? std::to_string(f) + tr(" feil, ") + std::to_string(w) + (w == 1 ? tr(" advarsel") : tr(" advarsler")) : tr("Ingen feil funnet");
  ImGui::PushStyleColor(ImGuiCol_Text, f ? TH.err : TH.ink);
  if (ImGui::Button(pt.c_str())) { O.tab = "prob"; O.side = true; }
  ImGui::PopStyleColor();
  ImGui::SameLine();
  ImGui::TextDisabled("%s", simStatus.c_str());
  if (!msgText.empty() && ImGui::GetTime() < msgUntil) {
    const float tw = ImGui::CalcTextSize(msgText.c_str()).x, x = W - tw - 16 * scale;
    if (x > ImGui::GetItemRectMax().x + 10) { ImGui::SameLine(x); ImGui::TextUnformatted(msgText.c_str()); }
    else {  // en lang melding får en egen boks over linjen, ellers ligger den oppå resten av linjen og kan ikke leses
      const float wrap = 640 * scale, m = 9 * scale;
      const ImVec2 t = ImGui::CalcTextSize(msgText.c_str(), nullptr, false, wrap);
      ImVec2 b(W - 12 * scale, p.y - 10 * scale), a(b.x - t.x - 2 * m, b.y - t.y - 2 * m);
      // i et lite vindu når dialogen ned hit: da øverst, så den ikke dekker knappene
      if (const ImGuiWindow* q = ImGui::GetTopMostPopupModal(); q && q->Pos.x + q->Size.x > a.x && q->Pos.y + q->Size.y > a.y) { b.y -= a.y - 10 * scale; a.y = 10 * scale; }
      ImDrawList* f = ImGui::GetForegroundDrawList();
      f->AddRectFilled(a, b, TH.pn, 4 * scale);
      f->AddRect(a, b, TH.mut, 4 * scale);
      f->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(a.x + m, a.y + m), TH.ink, msgText.c_str(), nullptr, wrap);
    }
  }
}

void App::editors(float w, float h) {
  // søkelinje
  if (findOn) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, TH.pn);
    ImGui::BeginChild("find", ImVec2(w, 0), ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoScrollbar);
    ImGui::SetNextItemWidth(std::min(240 * scale, w * 0.45f));
    if (findFocus) { ImGui::SetKeyboardFocusHere(); findFocus = false; }
    if (ImGui::InputTextWithHint("##fq", tr("Søk"), &findQ, ImGuiInputTextFlags_EnterReturnsTrue)) { findGo(ImGui::GetIO().KeyShift ? -1 : 1); ImGui::SetKeyboardFocusHere(-1); }
    if (ImGui::IsItemFocused() && ImGui::IsKeyPressed(ImGuiKey_Escape)) findClose();
    float rw = std::min(200 * scale, w * 0.4f);
    fitNext(rw); ImGui::SetNextItemWidth(rw);
    ImGui::InputTextWithHint("##fr", tr("Erstatt med"), &findR);
    fitNext(cw(tr("Store/små"))); ImGui::Checkbox(tr("Store/små"), &findCase);
    fitNext(cw(tr("Regex"))); ImGui::Checkbox(tr("Regex"), &findRe);
    fitNext(bw(tr("Forrige"))); if (ImGui::Button(tr("Forrige"))) findGo(-1);
    fitNext(bw(tr("Neste"))); if (ImGui::Button(tr("Neste"))) findGo(1);
    fitNext(bw(tr("Erstatt"))); if (ImGui::Button(tr("Erstatt"))) findReplace(false);
    fitNext(bw(tr("Erstatt alle"))); if (ImGui::Button(tr("Erstatt alle"))) findReplace(true);
    fitNext(bw("×")); if (ImGui::Button("×##fx")) findClose();
    if (!findInfo.empty()) { fitNext(ImGui::CalcTextSize(findInfo.c_str()).x); ImGui::AlignTextToFramePadding(); ImGui::TextDisabled("%s", findInfo.c_str()); }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    h -= ImGui::GetItemRectSize().y + ImGui::GetStyle().ItemSpacing.y;
    for (auto& p : panes) { p.ed.findText = findQ; p.ed.findCase = findCase; p.ed.findRe = findRe; }
  }
  if (cmp.on) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, TH.pn);
    ImGui::BeginChild("cmpbar", ImVec2(w, 0), ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoScrollbar);
    std::string info = cmp.b.empty() ? tr("Programmene er like") : cmp.i >= 0 ? tr("Forskjell ") + std::to_string(cmp.i + 1) + tr(" av ") + std::to_string(cmp.b.size()) : std::to_string(cmp.b.size()) + (cmp.b.size() == 1 ? tr(" forskjell") : tr(" forskjeller"));
    if (panes[0].d == panes[1].d) info = tr("Velg to ulike programmer");
    ImGui::AlignTextToFramePadding(); ImGui::PushFont(fUiB, 0); ImGui::TextUnformatted(info.c_str()); ImGui::PopFont();
    fitNext(bw(tr("Forrige"))); if (ImGui::Button(tr("Forrige"))) goDiff(cmp.i < 0 ? -1 : cmp.i - 1);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("Shift+F7");
    fitNext(bw(tr("Neste"))); if (ImGui::Button(tr("Neste"))) goDiff(cmp.i + 1);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("F7");
    fitNext(bw(tr("← Kopier til venstre"))); if (ImGui::Button(tr("← Kopier til venstre"))) copyDiff(0);
    fitNext(bw(tr("Kopier til høyre →"))); if (ImGui::Button(tr("Kopier til høyre →"))) copyDiff(1);
    fitNext(cw(tr("Ignorer N"))); if (ImGui::Checkbox(tr("Ignorer N"), &cmp.n)) { cmp.i = -1; doDiff(); }
    fitNext(cw(tr("Ignorer mellomrom"))); if (ImGui::Checkbox(tr("Ignorer mellomrom"), &cmp.ws)) { cmp.i = -1; doDiff(); }
    fitNext(cw(tr("Ignorer kommentarer"))); if (ImGui::Checkbox(tr("Ignorer kommentarer"), &cmp.cm)) { cmp.i = -1; doDiff(); }
    fitNext(bw(tr("Avslutt"))); if (ImGui::Button(tr("Avslutt"))) endCmp();
    ImGui::EndChild();
    ImGui::PopStyleColor();
    h -= ImGui::GetItemRectSize().y + ImGui::GetStyle().ItemSpacing.y;
  }
  int n = O.split ? 2 : 1;
  float pw = (w - (n - 1) * 6 * scale) / n;
  auto& probs = allProbs();
  for (int i = 0; i < n; i++) {
    if (i) ImGui::SameLine(0, 6 * scale);
    Pane& P = panes[i];
    ImGui::BeginGroup();
    ImGui::PushID(i);
    // faner
    ImGui::PushStyleColor(ImGuiCol_ChildBg, TH.pn);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4 * scale, 3 * scale));
    float tabH = ImGui::GetFrameHeight() + 8 * scale;
    ImGui::BeginChild("tabs", ImVec2(pw, tabH), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    if (ImGui::IsWindowHovered() && ImGui::GetIO().MouseWheel != 0) ImGui::SetScrollX(ImGui::GetScrollX() - ImGui::GetIO().MouseWheel * 60);
    Document* closeMe = nullptr;
    for (auto& dp : docs) {
      Document* d = dp.get();
      bool on = P.d == d;
      ImGui::PushID(d->id);
      std::string lbl = (d->text.dirty() ? "● " : "") + d->name;
      ImGui::PushStyleColor(ImGuiCol_Button, on ? TH.bg : TH.pn);
      ImGui::PushStyleColor(ImGuiCol_Border, on ? TH.ln : 0);
      ImGui::PushFont(on ? fUiB : fUi, 0);
      if (ImGui::Button(lbl.c_str())) { if (!on) pick(i, d); else if (act != i) { act = i; refresh(); } }
      ImGui::PopFont();
      if (on && P.ed.wantScrollTo) ImGui::SetScrollHereX();
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s", d->path.empty() ? d->name.c_str() : d->path.c_str());
      if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) openDlg("rename", {{"doc", d->id}, {"n", d->name}});
      if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(2)) closeMe = d;
      ImGui::SameLine(0, 0);
      if (ImGui::Button("×")) closeMe = d;
      ImGui::PopStyleColor(2);
      ImGui::SameLine(0, 3 * scale);
      ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    if (closeMe) { closeDoc(closeMe); ImGui::PopID(); ImGui::EndGroup(); return; }
    // linjepynt
    std::map<int, std::pair<int, int>> mk;  // linje -> (alvor, antall)
    if (sim) for (auto& q : probs) if (q.doc == P.d->id && q.sev != "info") { auto& x = mk[q.line]; x.first = std::max(x.first, q.sev == "feil" ? 2 : 1); x.second++; }
    int execL = -1;
    if (sim && tpos > 0 && tpos < (int)sim->m->tl.size() && sim->m->td[tpos - 1] == P.d->id) execL = sim->m->tl[tpos - 1];
    bool hasCmp = cmp.on;
    int cd0 = -1, cd1 = -1;
    if (hasCmp && cmp.i >= 0 && cmp.i < (int)cmp.b.size()) { cd0 = cmp.b[cmp.i][i * 2]; cd1 = cmp.b[cmp.i][i * 2 + 1]; }
    Document* D = P.d;
    P.ed.deco = [&, D, execL, hasCmp, cd0, cd1, i](int l, LineDeco& o) {
      auto it = mk.find(l);
      if (it != mk.end()) { o.mark = it->second.first; o.markN = it->second.second; }
      o.bp = D->text.stops.count(l) > 0;
      o.bm = D->text.marks.count(l) > 0;
      if (l == execL) o.bg = TH.exe;
      if (hasCmp && l < (int)dk[i].size() && dk[i][l]) o.bg = dk[i][l] == 1 ? TH.dch : dk[i][l] == 2 ? TH.ddel : TH.dadd;
      if (l >= cd0 && l < cd1) o.curDiff = true;
    };
    P.ed.font = fMono; P.ed.fontSize = O.fs; P.ed.id = i;
    P.ed.onFocus = [this, i] { if (act != i) { act = i; refresh(); } };
    P.ed.onGutter = [this, D](int l) { if (D->text.stops.count(l)) D->text.stops.erase(l); else D->text.stops.insert(l); };
    P.ed.onChange = [this, D] { changed(D); };
    P.ed.onCursor = [this, i] { if (i == act) cursorMoved(); };
    P.ed.onCtrlClick = [this](Pos p, bool click) { return goDef(p, click); };
    P.ed.onHover = [this, i, D](Pos p, ImVec2 s) { std::string t = describe(D, p); if (!t.empty()) { hoverText = t; hoverPos = s; hoverAt = ImGui::GetTime(); hoverPane = i; } };
    P.ed.onKey = [this](int k, bool c, bool s, bool a) { return handleKey(k, c, s, a); };
    P.ed.onContext = [this, i] { if (act != i) { act = i; refresh(); } ImGui::OpenPopup("edctx"); };
    float eh = h - tabH - ImGui::GetStyle().ItemSpacing.y;
    if (O.split && act == i) {
      ImVec2 a = ImGui::GetCursorScreenPos();
      ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(a.x, a.y - 3), ImVec2(a.x + pw, a.y - 1), TH.acc);
    }
    float prevY = P.ed.scrollY;
    (void)prevY;
    const float mapW = O.minimap && !cmp.on && pw > 380 * scale ? 74 * scale : 0;
    P.ed.draw("ed", ImVec2(pw - mapW, eh));
    editorMenu();
    if (mapW > 0) {
      P.ed.mapMarks.clear();
      for (auto& [l, x] : mk) P.ed.mapMarks.push_back({l, x.first == 2 ? TH.err : TH.warn});
      for (int l : D->text.stops) P.ed.mapMarks.push_back({l, TH.bp});
      for (int l : D->text.marks) P.ed.mapMarks.push_back({l, TH.acc});
      if (execL >= 0) P.ed.mapMarks.push_back({execL, TH.feed});
      ImGui::SameLine(0, 0);
      P.ed.drawMap("mk", ImVec2(mapW, eh));
    }
    // synkron rulling i sammenligning
    if (cmp.on && i == 1) {
      ImGuiWindow* w0 = ImGui::FindWindowByName((std::string("##main/0/ed_") ).c_str());
      (void)w0;
    }
    ImGui::PopID();
    ImGui::EndGroup();
  }
  // tooltip fra editoren
  if (hoverAt > 0 && ImGui::GetTime() - hoverAt < 30) {
    ImVec2 m = ImGui::GetIO().MousePos;
    if (std::fabs(m.x - hoverPos.x) > 6 || std::fabs(m.y - hoverPos.y) > 6) hoverAt = -1;
    else {
      ImGui::SetNextWindowPos(ImVec2(m.x + 12, m.y + 18));
      ImGui::BeginTooltip();
      ImGui::PushTextWrapPos(420 * scale);
      ImGui::TextUnformatted(hoverText.c_str());
      ImGui::PopTextWrapPos();
      ImGui::EndTooltip();
    }
  }
}

/* ---------- Sidepanel ---------- */
static dbg::Values sysVals;  // systemvariablene i variabellisten
void App::sidePanel(float w, float h) {
  ImGui::BeginChild("side", ImVec2(w, h), ImGuiChildFlags_None);
  if (O.tab != "var") sysVals.clear();
  const char* T[5][2] = {{"nav", tr("Navigator")}, {"var", tr("Makro")}, {"ref", tr("Oppslag")}, {"prob", tr("Kontroll")}, {"mach", tr("Maskiner")}};
  static std::string shown;
  if (ImGui::BeginTabBar("st", ImGuiTabBarFlags_FittingPolicyShrink)) {
    for (auto& t : T) {
      ImGuiTabItemFlags f = O.tab == t[0] && shown != O.tab ? ImGuiTabItemFlags_SetSelected : 0;
      if (ImGui::BeginTabItem(t[1], nullptr, f)) {
        if (f) shown = O.tab;
        else if (O.tab != t[0] && shown == O.tab) { O.tab = shown = t[0]; saveSettings(); }
        ImGui::BeginChild("sb", ImVec2(0, 0));
        if (fresh() || O.tab == "mach") {
          if (O.tab == "nav") navTab(); else if (O.tab == "var") varTab(); else if (O.tab == "ref") refTab(); else if (O.tab == "mach") machinesTab(); else probTab();
        } else ImGui::TextWrapped("%s", simStatus.c_str());
        ImGui::EndChild();
        ImGui::EndTabItem();
      }
    }
    ImGui::EndTabBar();
  }
  ImGui::EndChild();
}

static const char* KINDS[11][2] = {{"tool", N_("Verktøy")}, {"op", N_("Operasjoner")}, {"prog", N_("Programmer")}, {"call", N_("Kall")}, {"wcs", N_("Nullpunkt")}, {"stop", N_("Stopp")}, {"wait", N_("Ventekoder")}, {"tail", N_("Bakdokke")}, {"n", "N-numre"}, {"jump", N_("Løkker og hopp")}, {"cm", N_("Kommentarer")}};

std::map<int, ToolSum> toolSums(const Machine& m, int doc) {
  std::map<int, ToolSum> r;
  for (auto& t : m.tools) if (t.doc == doc) { auto& q = r[t.line]; q.t += t.cut + t.rap + t.other; q.zmin = std::min(q.zmin, t.zmin); }
  return r;
}

void App::navTab() {
  auto& A = *sim->ana;
  auto& m = *sim->m;
  Document* d = cur();
  ImGui::SetNextItemWidth(-1);
  ImGui::InputTextWithHint("##nq", tr("Filtrer listen"), &nq);
  std::map<std::string, int> cnt;
  for (auto& i : A.items) cnt[i.k]++;
  float avail = ImGui::GetContentRegionAvail().x;
  float x = 0;
  for (auto& k : KINDS) {
    std::string kk = k[0];
    if ((kk == "wait" && !isMT(d->ctl)) || (kk == "op" && !cnt["op"]) || (kk == "tail" && !machineDef(d->ctl).tail)) continue;
    std::string lbl = std::string(kk == "tool" ? trc("Verktøy|flere", "Verktøy") : kk == "wcs" ? trc("Nullpunkt|flere", "Nullpunkt") : tr(k[1])) + " " + std::to_string(cnt[kk]);
    float bw = ImGui::CalcTextSize(lbl.c_str()).x + ImGui::GetStyle().FramePadding.x * 2;
    if (x > 0 && x + bw > avail) x = 0; else if (x > 0) ImGui::SameLine();
    if (chip(lbl.c_str(), O.kinds.count(kk))) {
      if (O.kinds.count(kk)) O.kinds.erase(kk); else O.kinds.insert(kk);
      if (O.kinds.empty()) O.kinds.insert(kk);
      saveSettings();
    }
    x += bw + ImGui::GetStyle().ItemSpacing.x;
  }
  std::vector<const Item*> it;
  for (auto& i : A.items) if (O.kinds.count(i.k) && (nq.empty() || containsI(i.title + " " + subText(i), nq))) it.push_back(&i);
  const auto tt = toolSums(m, d->id);
  int curL = ed().cur.line, on = -1;
  for (int k = 0; k < (int)it.size(); k++) if (it[k]->line <= curL) on = k;
  ImGui::Spacing();
  auto subOf = [](const Item& i) { return i.sub.empty() && i.k == "tool" ? std::string(tr("Uten kommentar")) : subText(i); };
  const float wrap = ImGui::GetContentRegionAvail().x - 8, lh = ImGui::GetTextLineHeightWithSpacing(), sp = ImGui::GetStyle().ItemSpacing.y;
  static Rows rows;
  std::string key = json{sim->gen, nq, wrap, lh, i18n::en.load()}.dump();
  for (auto& k : O.kinds) key += k + ",";
  rows.measure(key, (int)it.size(), [&](int k) {
    const Item& i = *it[(size_t)k];
    const std::string sub = subOf(i);
    return lh + (sub.empty() ? 0 : ImGui::CalcTextSize(sub.c_str(), nullptr, false, wrap).y + sp) + (i.k == "tool" && (!isNil(i.S) || !isNil(i.F)) ? lh : 0) + 3 + sp;
  });
  rows.draw([&](int k) {
    const Item& i = *it[(size_t)k];
    ImGui::PushID(k);
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    std::string val;
    auto h = i.title.find('#');
    if (h != std::string::npos && i.k != "tool") {
      size_t e = h + 1;
      while (e < i.title.size() && isDig(i.title[e])) e++;
      if (e > h + 1) { double v; if (m.valueAtFound(i.title.substr(h, e - h), 1 << 30, v)) val = " = " + fmt(v); else val = tr(" (uten verdi)"); }
    }
    if (i.k == "tool" && h != std::string::npos) for (auto& t : m.tools) if (t.doc == d->id && t.line == i.line) { val = " = " + fmt(t.T); break; }
    std::string small = tr("linje ") + std::to_string(i.line + 1);
    auto ti = tt.find(i.line);
    if (i.k == "tool" && ti != tt.end()) small = dur(ti->second.t) + ", " + small;
    float wrapW = ImGui::GetContentRegionAvail().x;
    ImGui::BeginGroup();
    ImGui::PushFont(fUiB, 0);
    ImGui::TextUnformatted((i.title + val).c_str());
    ImGui::PopFont();
    ImGui::SameLine(wrapW - ImGui::CalcTextSize(small.c_str()).x - 4);
    ImGui::TextDisabled("%s", small.c_str());
    const std::string sub = subOf(i);
    if (!sub.empty()) { ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrapW - 8); ImGui::TextDisabled("%s", sub.c_str()); ImGui::PopTextWrapPos(); }
    if (i.k == "tool" && (!isNil(i.S) || !isNil(i.F))) {
      std::string sf = (!isNil(i.S) ? "S" + fmt(i.S) + " " : "") + (!isNil(i.F) ? "F" + fmt(i.F) : "");
      if (ti != tt.end() && ti->second.zmin < 1e299) sf += tr(", min Z ") + fmt(ti->second.zmin, 3);
      ImGui::TextDisabled("%s", sf.c_str());
    }
    ImGui::EndGroup();
    ImVec2 p1(p0.x + wrapW, ImGui::GetItemRectMax().y + 3);
    bool hov = rowHovered(p0, p1);
    if (k == on) ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(p0.x - 4, p0.y - 2), ImVec2(p0.x - 1, p1.y), TH.acc);
    if (hov) ImGui::GetWindowDrawList()->AddRect(ImVec2(p0.x - 2, p0.y - 2), p1, TH.ln, 4);
    if (hov && ImGui::IsMouseClicked(0)) {
      gotoLine(i.line, d);
      if (i.k == "wait" && O.split && !cmp.on) syncWait(i.title, i.line);
    }
    ImGui::Dummy(ImVec2(1, 3));
    ImGui::PopID();
  });
  if (it.empty()) ImGui::TextDisabled("%s", tr("Ingen treff i dette programmet."));
  static long long bg = -1; static decltype(m.bounds()) bb;  // går gjennom hele banen, så den regnes bare når simuleringen er ny
  if (bg != sim->gen) { bg = sim->gen; bb = m.bounds(); }
  if (bb) {
    ImGui::SeparatorText(tr("Utstrekning (mating)"));
    for (int k = 0; k < 3; k++) {
      if (k == 1 && std::fabs(bb->lo[1]) < 1e-9 && std::fabs(bb->hi[1]) < 1e-9) continue;
      const bool dm = k == 0 && !machineDef(sim->m->ctl).mill; double s = dm ? 2 : 1;
      ImGui::Text(tr("%s: %s til %s"), dm ? "X ø" : k == 0 ? "X" : k == 1 ? "Y" : "Z", fmt(bb->lo[k] * s, 3).c_str(), fmt(bb->hi[k] * s, 3).c_str());
    }
  }
}

void App::varTab() {
  auto& A = *sim->ana;
  auto& m = *sim->m;
  ImGui::SetNextItemWidth(-1);
  ImGui::InputTextWithHint("##vq", tr("Søk nummer eller beskrivelse"), &vq);
  for (auto [k, t] : {std::pair<const char*, const char*>{"alle", tr("Alle")}, {"fel", tr("Felles")}, {"lok", tr("Lokale")}, {"sys", tr("System")}}) {
    if (chip(t, vf == k)) vf = k;
    ImGui::SameLine();
  }
  ImGui::NewLine();
  bool end = tpos >= (int)m.tl.size();
  std::vector<const Doc*> snap;
  for (auto& x : sim->snap) snap.push_back(x.get());
  sysVals.use(sim->gen, sim->m, std::move(snap), sim->docId);
  ImGui::PushTextWrapPos(0);
  ImGui::TextDisabled("%s", end ? tr("Verdier når programmet er ferdig. Bruk avspillingen for å se verdiene underveis.") : (tr("Verdier etter linje ") + std::to_string(tpos ? m.tl[tpos - 1] + 1 : 0) + ".").c_str());
  ImGui::PopTextWrapPos();
  // liste
  std::map<std::string, VarInfo> L(A.vars.begin(), A.vars.end());
  for (auto& [k, h] : m.hist) if (!L.count(k)) {
    VarInfo v; v.key = k; v.n = h.n;
    if (!h.n.str && h.n.n <= 33) v.prog = k.substr(0, k.rfind('#'));
    L[k] = v;
  }
  for (auto& [k, s] : O.start) {
    bool num = !k.empty() && std::all_of(k.begin(), k.end(), isDig);
    if (num && toLL(k) > 33 && !L.count("#" + k)) { VarInfo v; v.key = "#" + k; v.n = VK{false, toLL(k), ""}; L["#" + k] = v; }
  }
  std::vector<VarInfo*> vs;
  std::string q = lower(vq);
  if (!q.empty() && q[0] == '#') q = q.substr(1);
  bool qnum = !q.empty() && std::all_of(q.begin(), q.end(), isDig);
  for (auto& [k, v] : L) {
    if (!v.n.str && v.n.n == 0) continue;
    long long n = v.n.str ? -1 : v.n.n;
    bool ok = vf == "alle" || (vf == "lok" && !v.prog.empty()) || (vf == "fel" && n >= 100 && n < 1000) || (vf == "sys" && n >= 1000);
    if (!ok) continue;
    if (!q.empty()) {
      std::string ns = v.n.str ? lower(v.n.name) : std::to_string(n);
      if (qnum) { if (!startsWith(ns, q)) continue; }
      else if (!containsI(ns + " " + v.note + " " + varInfo(v.n, m.ctl), q)) continue;
    }
    vs.push_back(&v);
  }
  std::sort(vs.begin(), vs.end(), [](VarInfo* a, VarInfo* b) {
    if (a->prog.empty() != b->prog.empty()) return a->prog.empty();
    if (a->prog != b->prog) return a->prog < b->prog;
    if (a->n.str != b->n.str) return !a->n.str;
    return a->n.str ? a->n.name < b->n.name : a->n.n < b->n.n;
  });
  std::string pr = "\x01";
  int shown = 0;
  float W = ImGui::GetContentRegionAvail().x;
  ImGui::TextDisabled("%s", tr("Variabel")); ImGui::SameLine(W * 0.30f); ImGui::TextDisabled("%s", tr("Verdi")); ImGui::SameLine(W * 0.58f); ImGui::TextDisabled("%s", tr("Startverdi"));
  ImGui::Separator();
  for (VarInfo* v : vs) {
    if (++shown > 400) { ImGui::TextDisabled(tr("Viser 400 av %d. Søk for å finne resten."), (int)vs.size()); break; }
    if (v->prog != pr) {
      pr = v->prog;
      if (!pr.empty()) { ImGui::Spacing(); ImGui::PushFont(fUiB, 0); ImGui::TextUnformatted((tr("Lokale i ") + pr).c_str()); ImGui::PopFont(); }
    }
    ImGui::PushID(v->key.c_str());
    ImGui::AlignTextToFramePadding();
    ImGui::PushFont(fMono, 0);
    ImGui::TextUnformatted(v->n.str ? v->n.name.c_str() : ("#" + std::to_string(v->n.n)).c_str());
    ImGui::PopFont();
    ImGui::SameLine(W * 0.30f);
    double val;
    bool f = m.valueAtFound(v->key, tpos, val);
    // programmet kjøres fram til blokken for å finne dem, så bare for linjer som vises, og ikke i svært lange programmer
    if (!f && ImGui::IsItemVisible() && m.tl.size() <= 200000) f = sysVals.system(v->n, tpos, val);
    if (!f) ImGui::TextDisabled("%s", tr("ikke satt")); else if (isNil(val)) ImGui::TextDisabled("%s", tr("tom")); else ImGui::TextUnformatted(fmt(val).c_str());
    if (!v->n.str && v->prog.empty() && !(v->n.n >= 4001 && v->n.n < 5100)) {
      ImGui::SameLine(W * 0.58f);
      std::string k = std::to_string(v->n.n);
      std::string sv = O.start.count(k) ? O.start[k] : "";
      bool has = O.start.count(k) > 0;
      ImGui::SetNextItemWidth(has ? W * 0.42f - ImGui::GetFrameHeight() - 4 : W * 0.42f);
      ImGui::InputTextWithHint("##sv", tr("tom"), &sv, ImGuiInputTextFlags_CharsScientific);
      if (ImGui::IsItemDeactivatedAfterEdit()) {
        if (trim(sv).empty()) O.start.erase(k);
        else if (isNil(parseNum(sv))) msg(tr("Startverdien må være et tall"));
        else O.start[k] = trim(sv);
        saveSettings(); refresh();
      }
      if (has) {
        ImGui::SameLine(0, 4);
        if (ImGui::Button("×", ImVec2(ImGui::GetFrameHeight(), 0))) { O.start.erase(k); saveSettings(); refresh(); msg(tr("Startverdien for #") + k + tr(" er fjernet")); }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Fjern startverdien"));
      }
    }
    ImGui::PushTextWrapPos(0);
    ImGui::TextDisabled("%s", (v->note.empty() ? varInfo(v->n, m.ctl) : v->note).c_str());
    std::vector<int> wr, rd;
    for (auto& u : v->uses) (u.w ? wr : rd).push_back(u.line);
    auto links = [&](const char* lbl, std::vector<int>& a) {
      ImGui::TextDisabled("%s", lbl);
      for (size_t j = 0; j < a.size() && j < 8; j++) {
        ImGui::SameLine(0, 4);
        ImGui::PushID((int)j + (lbl[0] == 'S' ? 0 : 100));
        ImGui::PushStyleColor(ImGuiCol_Text, TH.feed);
        ImGui::PushStyleColor(ImGuiCol_Button, 0);
        if (ImGui::SmallButton(std::to_string(a[j] + 1).c_str())) gotoLine(a[j]);
        ImGui::PopStyleColor(2);
        ImGui::PopID();
      }
      if (a.size() > 8) { ImGui::SameLine(); ImGui::TextDisabled("+%d", (int)a.size() - 8); }
    };
    if (!wr.empty()) links(tr("Settes:"), wr); else ImGui::TextDisabled("%s", tr("Settes ikke i programmet"));
    if (!rd.empty()) links(tr("Leses:"), rd);
    const Hist* h = m.findHist(v->key);
    if (h && h->w > 1 && h->min < h->max) ImGui::TextDisabled(tr("Område %s til %s, endret %d ganger"), fmt(h->min).c_str(), fmt(h->max).c_str(), h->w);
    ImGui::PopTextWrapPos();
    ImGui::Separator();
    ImGui::PopID();
  }
  if (vs.empty()) ImGui::TextDisabled("%s", tr("Ingen variabler passer."));
  ImGui::SeparatorText(tr("Legg til startverdi"));
  ImGui::PushTextWrapPos(0);
  ImGui::TextDisabled("%s", tr("For variabler som maskinen eller et annet program har satt fra før."));
  ImGui::PopTextWrapPos();
  static std::string vn;
  ImGui::SetNextItemWidth(-90 * scale);
  bool go = ImGui::InputTextWithHint("##vn", tr("Variabelnummer, f.eks. 500"), &vn, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CharsDecimal);
  ImGui::SameLine();
  if (ImGui::Button(tr("Legg til")) || go) {
    std::string s = vn;
    s.erase(std::remove(s.begin(), s.end(), '#'), s.end());
    double n = parseNum(s);
    if (isNil(n) || n < 100) msg(tr("Skriv et variabelnummer fra 100 og oppover"));
    else { std::string k = std::to_string((long long)n); if (!O.start.count(k)) O.start[k] = "0"; saveSettings(); vq.clear(); vn.clear(); refresh(); }
  }
  if (!m.out.empty()) {
    ImGui::SeparatorText(tr("Utskrift fra DPRNT"));
    for (size_t i = 0; i < m.out.size() && i < 200; i++) { ImGui::PushID((int)i); if (ImGui::Selectable(m.out[i].t.c_str())) gotoLine(m.out[i].line); ImGui::PopID(); }
  }
}

void App::refTab() {
  ImGui::SetNextItemWidth(-1);
  ImGui::InputTextWithHint("##rq", tr("Søk G-kode, funksjon, variabel"), &rq);
  ImGui::TextDisabled("%s", tr("Klikk for å sette inn i koden ved markøren."));
  std::set<std::string> cyG;
  for (auto& c : data["cycles"]) if (cyc::fits(c, cur()->ctl)) cyG.insert(c["g"].get<std::string>());
  std::vector<const json*> groups;
  const std::optional<json> own = lang::ownCodes(cur()->ctl);
  if (own) groups.push_back(&*own);
  for (auto& g : data["ref"]) if (lang::fits(g["t"], cur()->ctl)) groups.push_back(&g);
  auto special = [](const std::string& t) { return t.find("NTX") != std::string::npos || t.find("Integrex") != std::string::npos || t.find("QuickTurn") != std::string::npos || t.find("Fanuc dreiebenk") != std::string::npos; };
  std::stable_sort(groups.begin() + (own ? 1 : 0), groups.end(), [&](const json* a, const json* b) { return special((*a)["t"]) > special((*b)["t"]); });
  // Alt er lukket til brukeren åpner det. Søk viser alle treff uten å endre hva som er åpnet.
  auto header = [&](const std::string& key, const std::string& label) {
    ImGui::SetNextItemOpen(!rq.empty() || refOpen.count(key), ImGuiCond_Always);
    ImGui::PushStyleColor(ImGuiCol_Header, TH.pn); ImGui::PushStyleColor(ImGuiCol_HeaderHovered, TH.ln);
    bool o = ImGui::CollapsingHeader((label + "###" + key).c_str());
    ImGui::PopStyleColor(2);
    if (rq.empty()) { if (o) refOpen.insert(key); else refOpen.erase(key); }
    return o;
  };
  // Kategoriene «Integrex: …» samles under én overskrift.
  const std::string IG = "Integrex", IP = IG + ": ";
  bool any = false, igSeen = false, igOpen = false;
  for (auto gp : groups) {
    const json& g = *gp;
    std::string t = g["t"];
    bool sub = startsWith(t, IP);
    if (sub && igSeen && !igOpen) continue;
    std::vector<const json*> es;
    for (auto& e : g["e"]) {
      std::string c = tr(e[0].get<std::string>()), c2 = c;
      if (c2.size() > 2 && (c2[0] == 'G' || c2[0] == 'M') && c2[1] == '0') c2 = c2.substr(0, 1) + c2.substr(2);
      if (rq.empty() || containsI(c + " " + c2 + " " + tr(e[1].get<std::string>()) + " " + tr(e[2].get<std::string>()), rq)) es.push_back(&e);
    }
    if (es.empty()) continue;
    any = true;
    std::string label = tr(t);
    if (sub) {
      if (!igSeen) { igSeen = true; igOpen = header(IG, IG); }
      if (!igOpen) continue;
      label = tr(t); if (startsWith(label, IP)) label = label.substr(IP.size());
      label[0] = (char)std::toupper((unsigned char)label[0]);
      ImGui::Indent(14 * scale);
    }
    if (header(t, label)) {
      for (auto ep : es) {
        const json& e = *ep;
        ImGui::PushID(own && gp == &*own ? (const void*)(intptr_t)(ep - es[0] + 1) : ep);
        std::string code = e[0];
        float wrapW = ImGui::GetContentRegionAvail().x;
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImGui::BeginGroup();
        ImGui::PushFont(fUiB, 0); ImGui::TextUnformatted(tr(code)); ImGui::PopFont();
        ImGui::SameLine(); ImGui::TextUnformatted(tr(e[1].get<std::string>()));
        if (!e[2].get<std::string>().empty()) { ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrapW - 6); ImGui::TextDisabled("%s", tr(e[2].get<std::string>())); ImGui::PopTextWrapPos(); }
        ImGui::EndGroup();
        ImVec2 p1(p0.x + wrapW, ImGui::GetItemRectMax().y);
        bool cy = cyG.count(code) > 0;
        bool hov = rowHovered(p0, p1);
        if (cy) {
          ImGui::SetCursorScreenPos(ImVec2(p1.x - 70 * scale, p0.y));
          if (ImGui::SmallButton(tr("Fyll ut"))) { cycleDlg(code); ImGui::PopID(); return; }
          hov = hov && !ImGui::IsItemHovered();
          ImGui::SetCursorScreenPos(ImVec2(p0.x, p1.y + 4));
        }
        if (hov) ImGui::GetWindowDrawList()->AddRect(ImVec2(p0.x - 2, p0.y - 2), ImVec2(p1.x, p1.y + 2), TH.ln, 4);
        if (hov && ImGui::IsMouseClicked(0)) { ed().insert(i18n::comments(e[3].get<std::string>())); changed(cur()); ed().focused = true; }
        ImGui::Dummy(ImVec2(1, 2));
        ImGui::PopID();
      }
    }
    if (sub) ImGui::Unindent(14 * scale);
  }
  if (!any) ImGui::TextDisabled("%s", tr("Ingen treff."));
}

void App::probTab() {
  auto& p = allProbs();
  if (p.empty()) { ImGui::PushTextWrapPos(0); ImGui::TextDisabled("%s", tr("Ingen feil funnet. Kontrollen dekker syntaks, hopp, løkker, buer og makrokall, men erstatter ikke innkjøring på maskinen.")); ImGui::PopTextWrapPos(); return; }
  const int n = (int)std::min<size_t>(p.size(), 2000);
  const float wrap = ImGui::GetContentRegionAvail().x - 6, lh = ImGui::GetTextLineHeightWithSpacing(), sp = ImGui::GetStyle().ItemSpacing.y;
  static Rows rows;
  // meldinger fra verktøy, kjoks og belastning kommer til uten ny simulering, så alle tekstene er med i nøkkelen
  size_t h = 0;
  for (int i = 0; i < n; i++) h = h * 31 + std::hash<std::string>()(p[(size_t)i].msg);
  rows.measure(json{h, n, wrap, lh}.dump(), n, [&](int i) { return lh + ImGui::CalcTextSize(p[(size_t)i].msg.c_str(), nullptr, false, wrap).y + sp + 3 + sp; });
  int go = -1;
  rows.draw([&](int i) {
    auto& x = p[(size_t)i];
    ImGui::PushID(i);
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    float wrapW = ImGui::GetContentRegionAvail().x;
    ImGui::BeginGroup();
    std::string dn;
    if (x.doc != cur()->id) for (auto& d : docs) if (d->id == x.doc) dn = d->name + " ";
    ImGui::PushStyleColor(ImGuiCol_Text, x.sev == "feil" ? TH.err : x.sev == "advarsel" ? TH.warn : TH.mut);
    ImGui::PushFont(fUiB, 0);
    ImGui::TextUnformatted((std::string(x.sev == "feil" ? tr("Feil") : x.sev == "advarsel" ? tr("Advarsel") : tr("Merk")) + (x.run ? tr(" i simulering") : "")).c_str());
    ImGui::PopFont();
    ImGui::PopStyleColor();
    ImGui::SameLine(); ImGui::TextDisabled(tr("%sl. %d"), dn.c_str(), x.line + 1);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrapW - 6);
    ImGui::TextUnformatted(x.msg.c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    ImVec2 p1(p0.x + wrapW, ImGui::GetItemRectMax().y + 2);
    if (rowHovered(p0, p1)) {
      ImGui::GetWindowDrawList()->AddRect(ImVec2(p0.x - 2, p0.y - 2), p1, TH.ln, 4);
      if (ImGui::IsMouseClicked(0)) go = i;
    }
    ImGui::Dummy(ImVec2(1, 3));
    ImGui::PopID();
  });
  if ((int)p.size() > n) { ImGui::PushTextWrapPos(0); ImGui::TextDisabled(tr("De %d første av %d meldinger vises."), n, (int)p.size()); ImGui::PopTextWrapPos(); }
  if (go >= 0) { const Prob x = p[(size_t)go]; Document* d = nullptr; for (auto& q : docs) if (q->id == x.doc) d = q.get(); gotoLine(x.line, d, std::max(0, x.s)); }
}

/* ---------- Plott ---------- */
void App::plotPanel(float w, float h) {
  ImGui::BeginChild("plotp", ImVec2(w, h), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  Document* d = cur();
  auto ib = [&](const char* icon, const char* tip, bool on = false, bool en = true) {
    ImGui::PushFont(fIcon, 16);
    ImGui::PushStyleColor(ImGuiCol_Button, on ? TH.chon : TH.bg);
    ImGui::PushStyleColor(ImGuiCol_Text, en ? TH.ch : TH.mut);
    ImGui::BeginDisabled(!en);
    bool r = ImGui::Button(icon, ImVec2(ImGui::GetFrameHeight() * 1.15f, ImGui::GetFrameHeight()));
    ImGui::EndDisabled();
    ImGui::PopStyleColor(2);
    ImGui::PopFont();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", tip);
    ImGui::SameLine(0, 2);
    return r;
  };
  const char* V[5][2] = {{"XY", "XY"}, {"ZX", "ZX"}, {"YZ", "YZ"}, {"3D", "3D"}, {"4", tr("Alle")}};
  for (auto& v : V) {
    bool on = plot.mode == v[0];
    ImGui::PushStyleColor(ImGuiCol_Button, on ? TH.chon : TH.bg);
    ImGui::PushStyleColor(ImGuiCol_Text, on ? TH.chont : TH.ink);
    if (ImGui::Button(v[1])) { O.view[d->vk()] = v[0]; saveSettings(); plot.layout(v[0]); plot.refresh(); }
    ImGui::PopStyleColor(2);
    ImGui::SameLine(0, 2);
  }
  ImGui::SameLine(0, 8);
  if (ib(IC_MAXIMIZE_2, tr("Tilpass"))) plot.fit();
  if (ib(IC_BOX, tr("Emne"), d->stock.has_value())) openDlg("stock");
  if (ib(IC_LAYERS, tr("Solid emne: ta bort materialet underveis"), O.matSim)) {
    O.matSim = !O.matSim;
    if (Stock k; O.matSim && !d->stock && suggestStock(k)) { d->stock = k; plotExtra(); saveSession(); msg(tr("Emnet er foreslått ut fra banen. Kontroller målene under Emne.")); }
    saveSettings(); cutUpdate();
  }
  if (ib(IC_COLUMNS_2, tr("Snitt gjennom emnet"), O.section, O.matSim)) { O.section = !O.section; plot.section = O.section; for (auto& v : plot.vs) v.dirty = true; saveSettings(); }
  if (ib(IC_ROUTE, tr("Vis bare banen til verktøyet som går"), O.opPath, O.matSim)) { O.opPath = !O.opPath; plot.opPath = O.opPath; for (auto& v : plot.vs) v.dirty = true; saveSettings(); }
  {
    const char* HN[3] = {tr("Holderen er gjennomsiktig. Klikk for hel holder"), tr("Holderen er hel. Klikk for å skjule den"), tr("Holderen er skjult. Klikk for å vise den")};
    if (ib(IC_WRENCH, HN[O.holdMode], O.holdMode < 2)) { O.holdMode = (O.holdMode + 1) % 3; plot.holdMode = O.holdMode; for (auto& v : plot.vs) v.dirty = true; saveSettings(); }
  }
  bool limOn = limOpt(d->ctl).has_value();
  if (ib(IC_SCAN, tr("Endebegrensninger"), limOn)) openDlg("lim");
  if (ib(IC_ZAP, tr("Vis ilgang"), O.rap)) { O.rap = !O.rap; plot.rap = O.rap; plot.refresh(); saveSettings(); }
  if (ib(IC_RULER_DIMENSION_LINE, tr("Mål avstand, diameter, vinkel og dybde"), plot.meas > 0)) measMode(plot.meas ? 0 : 1);
  if (ib(IC_TEXT_SELECT, tr("Simuler merket kode"), selSim)) { selSim = !selSim; applySel(); }
  if (ib(IC_FILE_WARNING, tr("Simuleringsrapport"), false, sim != nullptr)) openDlg("report");
  ImGui::NewLine();
  ImGui::SetNextItemWidth(190 * scale);
  const char* FL[4][2] = {{"alt", tr("Vis alt")}, {"t", tr("Verktøyet ved markøren")}, {"1", tr("Spindel 1")}, {"2", tr("Spindel 2")}};
  const char* cf = tr("Vis alt");
  for (auto& f : FL) if (O.flt == f[0]) cf = f[1];
  if (ImGui::BeginCombo("##flt", cf)) {
    for (auto& f : FL) if (ImGui::Selectable(f[1], O.flt == f[0])) { O.flt = f[0]; selSim = false; saveSettings(); setFlt(true); }
    ImGui::EndCombo();
  }
  ImGui::SameLine();
  ImGui::SetNextItemWidth(200 * scale);
  const char* CN[5] = {tr("Farge: bevegelse"), tr("Farge: verktøy"), tr("Farge: programmert mating"), tr("Farge: faktisk fart"), tr("Farge: avvirkning")};
  if (ImGui::BeginCombo("##col", CN[std::max(0, std::min(4, O.col))])) {
    for (int k = 0; k < 5; k++) if (ImGui::Selectable(CN[k], O.col == k)) { O.col = k; plot.col = k; plot.refresh(); saveSettings(); }
    ImGui::EndCombo();
  }
  if (O.matSim) {
    ImGui::SameLine();
    ImGui::SetNextItemWidth(std::max(90.f * scale, std::min(190 * scale, ImGui::GetContentRegionAvail().x)));
    const char* SN[3] = {tr("Emne: grått"), tr("Emne: etter verktøy"), tr("Emne: avvik fra modell")};
    if (ImGui::BeginCombo("##scol", SN[O.solidCol])) { for (int k = 0; k < 3; k++) if (ImGui::Selectable(SN[k], O.solidCol == k)) setSolidCol(k); ImGui::EndCombo(); }
  }
  { std::string st = solidStatus(); if (!st.empty()) { if (ImGui::GetContentRegionAvail().x > 0) ImGui::SameLine(); if (ImGui::GetContentRegionAvail().x < ImGui::CalcTextSize(st.c_str()).x) ImGui::NewLine(); ImGui::AlignTextToFramePadding(); ImGui::TextDisabled("%s", st.c_str()); } }
  // DRO og avspilling under plottet
  float droH = (ImGui::GetTextLineHeightWithSpacing() * 4 + ImGui::GetFrameHeightWithSpacing() * 2 + 20 * scale);
  float keyH = ImGui::GetTextLineHeightWithSpacing() + 4;
  float ph = ImGui::GetContentRegionAvail().y - droH - keyH;
  if (sim) {
    plot.onPick = [this](int si) {
      auto& s = sim->m->steps[si];
      Document* dd = nullptr;
      for (auto& x : docs) if (x->id == s.doc) dd = x.get();
      gotoLine(s.line, dd);
      plot.hl = {si};
    };
    plot.onSurface = [this](const Plot::Click& c) { surfClick(c); };
    plot.onMeasure = [this](const Plot::Click& c) { measPick(c); };
    plot.onHover = [this](const std::string& t) { plotPos = t; };
    plotPos.clear();
    plotMin = ImGui::GetCursorScreenPos();
    plot.draw(ImVec2(ImGui::GetContentRegionAvail().x, std::max(80.f, ph)));
  } else ImGui::Dummy(ImVec2(10, std::max(80.f, ph)));
  // tegnforklaring
  ImDrawList* dl = ImGui::GetWindowDrawList();
  auto key = [&](ImU32 c, const char* t, bool dash) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    float y = p.y + ImGui::GetTextLineHeight() / 2;
    if (dash) { dl->AddLine(ImVec2(p.x, y), ImVec2(p.x + 6, y), c, 2); dl->AddLine(ImVec2(p.x + 10, y), ImVec2(p.x + 16, y), c, 2); }
    else dl->AddLine(ImVec2(p.x, y), ImVec2(p.x + 16, y), c, 2.5f);
    ImGui::Dummy(ImVec2(20, 1)); ImGui::SameLine(0, 2); ImGui::TextUnformatted(t); ImGui::SameLine(0, 14);
  };
  key(TH.rap, tr("G0 ilgang"), true);
  if (O.col >= 2) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = 160 * scale, hgt = ImGui::GetTextLineHeight() * 0.7f, y = p.y + ImGui::GetTextLineHeight() * 0.15f;
    ImGui::TextUnformatted(fmt(plot.colMin, 0).c_str()); ImGui::SameLine(0, 4);
    p = ImGui::GetCursorScreenPos();
    for (int i = 0; i < 32; i++) dl->AddRectFilled(ImVec2(p.x + w * i / 32, y), ImVec2(p.x + w * (i + 1) / 32 + 1, y + hgt), Plot::ramp(i / 31.0));
    ImGui::Dummy(ImVec2(w, 1)); ImGui::SameLine(0, 4);
    ImGui::TextUnformatted((fmt(plot.colMax, O.col == 4 ? 1 : 0) + (O.col == 4 ? " cm³/min" : " mm/min")).c_str()); ImGui::SameLine(0, 14);
  } else if (O.col == 1 && sim) {
    std::vector<double> ts;
    for (auto& s : sim->m->steps) if (std::find(ts.begin(), ts.end(), s.T) == ts.end()) { ts.push_back(s.T); if (ts.size() >= 10) break; }
    for (double t : ts) key(toolColor(t), ("T" + fmt(t)).c_str(), false);
  } else { key(TH.feed, tr("G1 mating"), false); key(TH.arc, tr("G2/G3 bue"), false); key(TH.thr, tr("Gjenging"), false); }
  if (O.col == 4) key(TH.mut, tr("Luft"), false);
  if (!plot.comp.empty()) key(TH.comp, tr("Kompensert bane"), false);
  if (limOn) key(TH.lim, tr("Utenfor grensene"), false);
  ImGui::NewLine();
  if (sim) { plotMax = ImVec2(ImGui::GetWindowPos().x + ImGui::GetWindowWidth(), ImGui::GetCursorScreenPos().y); plotFrame = frame; }
  // posisjon
  if (sim) {
    auto& m = *sim->m;
    int n = m.stepEnd(tpos);
    const Step* s = n > 0 ? &m.steps[n - 1] : nullptr;
    double T = 0;
    if (n > 0) T = m.steps[n - 1].t1;
    if (tpos >= (int)m.tl.size()) T = m.time;
    const bool dm = !machineDef(d->ctl).mill;
    auto P = [&](int i) { return s ? fmt(m.pts[s->b * 3 + i] * (i == 0 && dm ? 2 : 1), 3) : std::string("–"); };
    std::vector<std::array<std::string, 3>> a = {{dm ? "X ø" : "X", P(0), "x"}, {"Y", P(1), "y"}, {"Z", P(2), ""}};
    if (machineDef(d->ctl).tail) { a.push_back({"C", s ? fmt(s->C, 3) : "–", ""}); a.push_back({tr("Bakdokke"), s && s->tin ? tr("frem") : tr("tilbake"), ""}); }
    if (isMT(d->ctl)) { a.push_back({"B", s && !isNil(s->B) ? fmt(s->B, 3) : "–", ""}); a.push_back({"C", s ? fmt(s->C, 3) : "–", ""}); a.push_back({tr("Spindel"), s ? std::to_string(s->sp) : "–", ""}); }
    a.push_back({"T", s ? fmt(s->T) : "–", ""}); a.push_back({"S", s ? fmt(s->S) : "–", ""}); a.push_back({"F", s ? fmt(s->F) : "–", ""});
    a.push_back({tr("Linje"), tpos > 0 ? std::to_string(m.tl[tpos - 1] + 1) : "–", ""}); a.push_back({tr("Nivå"), tpos > 0 ? std::to_string(m.tf[tpos - 1]) : "0", ""}); a.push_back({tr("Tid"), dur(T), ""});
    if (ImGui::BeginTable("dro", 6, ImGuiTableFlags_SizingStretchSame)) {
      for (size_t i = 0; i < a.size(); i++) {
        if (i % 3 == 0) ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextDisabled("%s", a[i][0].c_str());
        ImGui::TableNextColumn();
        bool bad = s && ((a[i][2] == "x" && (s->lim & 1)) || (a[i][2] == "y" && (s->lim & 2)) || (a[i][0] == "Z" && (s->lim & 4)) || (a[i][0] == "B" && (s->lim & 8)) || (a[i][0] == "C" && (s->lim & 16)));
        ImGui::PushFont(fMono, 0);
        if (bad) ImGui::PushStyleColor(ImGuiCol_Text, TH.lim);
        float tw = ImGui::CalcTextSize(a[i][1].c_str()).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - tw);
        ImGui::TextUnformatted(a[i][1].c_str());
        if (bad) { ImGui::PopStyleColor(); if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Utenfor endebegrensningen")); }
        ImGui::PopFont();
      }
      ImGui::EndTable();
    }
    if (ib(IC_SKIP_BACK, tr("Til start"))) { stop(); setT(0); }
    if (ib(IC_STEP_BACK, tr("Én blokk tilbake (Shift+F10)"))) stepBy(-1);
    ImGui::PushFont(fIcon, 16);
    ImGui::PushStyleColor(ImGuiCol_Button, TH.ch); ImGui::PushStyleColor(ImGuiCol_Text, TH.chi); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, TH.chh);
    if (ImGui::Button(playing ? IC_PAUSE "##pl" : IC_PLAY "##pl", ImVec2(ImGui::GetFrameHeight() * 2, ImGui::GetFrameHeight()))) play();
    ImGui::PopStyleColor(3);
    ImGui::PopFont();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", playing ? tr("Pause (F5)") : tr("Spill av (F5)"));
    ImGui::SameLine(0, 2);
    if (ib(IC_STEP_FORWARD, tr("Én blokk fram (F10)"))) stepBy(1);
    if (ib(IC_SKIP_FORWARD, tr("Til slutten"))) { stop(); setT(1 << 30); }
    if (ib(IC_CROSSHAIR, tr("Spill av til markøren"))) {
      int l = ed().cur.line, id = cur()->id, i = -1;
      for (int k = tpos; k < (int)m.tl.size(); k++) if (m.tl[k] == l && m.td[k] == id) { i = k; break; }
      if (i < 0) for (int k = 0; k < (int)m.tl.size(); k++) if (m.tl[k] == l && m.td[k] == id) { i = k; break; }
      if (i < 0) msg(tr("Linjen ble ikke kjørt i simuleringen")); else { stop(); setT(i + 1, true); }
    }
    if (ib(IC_OCTAGON_PAUSE, tr("Stoppbetingelser"))) ImGui::OpenPopup("stopc2");
    if (ImGui::BeginPopup("stopc2")) {
      ImGui::TextDisabled("%s", tr("Avspillingen stopper ved"));
      bool ch = false;
      ch |= ImGui::Checkbox(tr("Brudd på endebegrensningene"), &O.stopLim);
      ch |= ImGui::Checkbox(tr("Verktøyskifte"), &O.stopTool);
      ch |= ImGui::Checkbox(tr("M0 og M1"), &O.stopM0);
      ch |= ImGui::Checkbox(tr("Ilgang gjennom emnet"), &O.stopStock);
      ch |= ImGui::Checkbox(tr("Ilgang under Z"), &O.stopZ);
      ImGui::SameLine(); ImGui::SetNextItemWidth(90 * scale); ch |= ImGui::InputDouble("##sz", &O.stopZv, 0, 0, "%.3f");
      ImGui::TextDisabled("%s", tr("Stoppunkter (klikk i margen) stopper alltid."));
      if (ch) saveSettings();
      ImGui::EndPopup();
    }
    ImGui::NewLine();
    int t = tpos;
    const float barW = ImGui::GetContentRegionAvail().x * 0.7f;
    ImGui::SetNextItemWidth(barW);
    if (ImGui::SliderInt("##pos", &t, 0, (int)m.tl.size(), "", ImGuiSliderFlags_AlwaysClamp)) { stop(); setT(t, true); }
    {  // feilmerker på avspillingslinjen
      posMarksUpdate();
      ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
      ImDrawList* bl = ImGui::GetWindowDrawList();
      const float g0 = a.x + ImGui::GetStyle().GrabMinSize * 0.5f + 2, g1 = b.x - ImGui::GetStyle().GrabMinSize * 0.5f - 2, n = (float)std::max<size_t>(1, m.tl.size());
      const float mx = ImGui::GetIO().MousePos.x; const bool hov = ImGui::IsItemHovered();
      const PosMark* near = nullptr; float nd = 6 * scale; int cnt = 0;
      float last[2] = {-1e9f, -1e9f};
      for (int pass = 1; pass >= 0; pass--) for (auto& q : posMarks) {  // advarsler først, feil øverst
        if (q.sev != pass) continue;
        float x = g0 + (g1 - g0) * (float)q.t / n;
        if (hov && std::fabs(x - mx) < 6 * scale) cnt++;
        if (hov && (std::fabs(x - mx) < nd || (near && near->sev > q.sev && std::fabs(x - mx) < 6 * scale))) { nd = std::fabs(x - mx); near = &q; }
        if (x - last[pass] < 1.5f) continue;
        last[pass] = x;
        bl->AddRectFilled(ImVec2(x - 1, a.y + (pass ? (b.y - a.y) * 0.55f : 1)), ImVec2(x + 1, b.y - 1), pass ? TH.warn : TH.err);
      }
      if (near) {
        ImGui::SetTooltip(tr("%s\nlinje %d%s\nHøyreklikk for å gå dit"), near->msg.c_str(), m.tl[(size_t)std::max(0, near->t - 1)] + 1, cnt > 1 ? (tr(", og ") + std::to_string(cnt - 1) + tr(" til like ved")).c_str() : "");
        if (ImGui::IsMouseClicked(1)) { stop(); setT(near->t, true); }
      }
    }
    ImGui::SameLine(); ImGui::SetNextItemWidth(-1);
    if (ImGui::SliderFloat("##spd", &O.speed, 0, 4.5f, tr("Fart"), ImGuiSliderFlags_AlwaysClamp)) saveSettings();
  }
  ImGui::EndChild();
}

bool App::handleKey(int key, bool c, bool s, bool a) {
  ImGuiKey k = (ImGuiKey)key;
  if (a && k == ImGuiKey_DownArrow) { hopTool(1); return true; }
  if (a && k == ImGuiKey_UpArrow) { hopTool(-1); return true; }
  if (a && k == ImGuiKey_LeftArrow) { back(); return true; }
  if (c && k == ImGuiKey_Space) { openDlg("hint"); return true; }
  if (k == ImGuiKey_F2) { openDlg("assist", {{"line", ed().cur.line}}); return true; }
  if (c && !a && (k == ImGuiKey_Slash || k == ImGuiKey_KeypadDivide || (s && k == ImGuiKey_7))) { toggleSkip(); return true; }  // norsk tastatur: / er Shift+7
  if (k == ImGuiKey_F12) { goDef(ed().cur, false); return true; }
  return false;
}
