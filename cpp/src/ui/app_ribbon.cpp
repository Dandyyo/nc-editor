// Båndmeny (som i CIMCO), høyreklikkmeny, stoppbetingelser, simuleringsrapport, NC-assistent,
// oppsettark, tidslinje for to kanaler og overføring til maskinmapper.
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <ctime>
#include <filesystem>

#include "../../third_party/pfd/portable-file-dialogs.h"
#include "app.h"
#include "background.h"
#include "files.h"
#include "icons.h"
#include "imgui_internal.h"
#include "imgui_stdlib.h"
#include "lang.h"
#include "theme.h"
#include "../engine/i18n.h"

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

using namespace nc;
namespace fs = std::filesystem;
std::string ctlName(const std::string& c);

/* ---------- Byggeklosser for båndet ---------- */
namespace {
App* A = nullptr;
float S() { return A->scale; }
float panelY0 = 0, panelY1 = 0;
// stor knapp: ikon over tekst
bool big(const char* icon, const char* label, bool on = false, bool en = true, const char* tip = nullptr) {
  ImGui::PushID(label);
  ImFont* f = ImGui::GetFont();
  float fs = ImGui::GetFontSize();
  std::string l1 = label, l2;
  auto nl = l1.find('\n');
  if (nl != std::string::npos) { l2 = l1.substr(nl + 1); l1 = l1.substr(0, nl); }
  float tw = std::max(ImGui::CalcTextSize(l1.c_str()).x, ImGui::CalcTextSize(l2.c_str()).x);
  ImVec2 sz(std::max(50 * S(), tw + 14 * S()), panelY1 - panelY0 - fs - 10 * S());
  ImGui::BeginDisabled(!en);
  bool r = ImGui::InvisibleButton("b", sz);
  ImGui::EndDisabled();
  ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  bool hov = ImGui::IsItemHovered() && en;
  if (on) dl->AddRectFilled(a, b, TH.chon, 4 * S());
  if (hov) dl->AddRectFilled(a, b, (TH.ch & 0x00ffffff) | 0x22000000, 4 * S()), dl->AddRect(a, b, (TH.ch & 0x00ffffff) | 0x66000000, 4 * S());
  ImU32 ic = en ? (on ? TH.ch : TH.ch) : TH.mut, tc = en ? TH.ink : TH.mut;
  float is = 24 * S();
  ImGui::PushFont(A->fIcon, 24);
  ImVec2 isz = ImGui::CalcTextSize(icon);
  dl->AddText(ImVec2((a.x + b.x - isz.x) / 2, a.y + 5 * S()), ic, icon);
  ImGui::PopFont();
  float ty = a.y + 5 * S() + is + 3 * S();
  ImVec2 s1 = ImGui::CalcTextSize(l1.c_str());
  dl->AddText(f, fs, ImVec2((a.x + b.x - s1.x) / 2, ty), tc, l1.c_str());
  if (!l2.empty()) { ImVec2 s2 = ImGui::CalcTextSize(l2.c_str()); dl->AddText(f, fs, ImVec2((a.x + b.x - s2.x) / 2, ty + fs), tc, l2.c_str()); }
  if (tip && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", tip);
  ImGui::PopID();
  ImGui::SameLine(0, 2 * S());
  return r && en;
}
// liten knapp: ikon og tekst på én linje (stables tre i høyden)
bool small(const char* icon, const char* label, bool on = false, bool en = true, const char* tip = nullptr) {
  ImGui::PushID(label);
  float rowH = (panelY1 - panelY0 - ImGui::GetFontSize() - 12 * S()) / 3;
  float tw = ImGui::CalcTextSize(label).x;
  ImVec2 sz(tw + 32 * S(), rowH);
  ImGui::BeginDisabled(!en);
  bool r = ImGui::InvisibleButton("s", sz);
  ImGui::EndDisabled();
  ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  bool hov = ImGui::IsItemHovered() && en;
  if (on) dl->AddRectFilled(a, b, TH.chon, 3 * S());
  if (hov) dl->AddRectFilled(a, b, (TH.ch & 0x00ffffff) | 0x22000000, 3 * S());
  ImGui::PushFont(A->fIcon, 16);
  ImVec2 isz = ImGui::CalcTextSize(icon);
  dl->AddText(ImVec2(a.x + 6 * S(), (a.y + b.y - isz.y) / 2), en ? TH.ch : TH.mut, icon);
  ImGui::PopFont();
  dl->AddText(ImVec2(a.x + 26 * S(), (a.y + b.y - ImGui::GetFontSize()) / 2), en ? TH.ink : TH.mut, label);
  if (tip && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", tip);
  ImGui::PopID();
  return r && en;
}
struct Grp { float x0; const char* name; };
std::vector<Grp> grpStack;
void gBegin(const char* name) { grpStack.push_back({ImGui::GetCursorScreenPos().x, name}); ImGui::BeginGroup(); }
void gEnd() {
  ImGui::EndGroup();
  Grp g = grpStack.back(); grpStack.pop_back();
  float x1 = ImGui::GetItemRectMax().x;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImVec2 ts = ImGui::CalcTextSize(g.name);
  float fs = ImGui::GetFontSize() * 0.88f;
  dl->AddText(ImGui::GetFont(), fs, ImVec2((g.x0 + x1 - ts.x * 0.88f) / 2, panelY1 - fs - 4 * S()), TH.mut, g.name);
  dl->AddLine(ImVec2(x1 + 5 * S(), panelY0 + 6 * S()), ImVec2(x1 + 5 * S(), panelY1 - 6 * S()), TH.ln);
  ImGui::SameLine(0, 11 * S());
}
// tre små knapper i en kolonne
void col3Begin() { ImGui::BeginGroup(); }
void col3End() { ImGui::EndGroup(); ImGui::SameLine(0, 4 * S()); }
}  // namespace

void App::ribbon() {
  A = this;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImVec2 p = ImGui::GetCursorScreenPos();
  float W = ImGui::GetIO().DisplaySize.x;
  // fanelinje
  float tabH = ImGui::GetFrameHeight() + 4 * scale;
  dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, p.y + tabH), TH.pn);
  const char* T[8][2] = {{"file", tr("Fil")}, {"home", tr("Hjem")}, {"nc", tr("NC-funksjoner")}, {"plot", tr("Plott")}, {"tools", tr("Verktøy og tid")}, {"cmp", tr("Sammenlign")}, {"xfer", tr("Overføring")}, {"view", tr("Vis")}};
  ImGui::SetCursorScreenPos(ImVec2(p.x, p.y));
  for (auto& t : T) {
    bool file = std::string(t[0]) == "file", on = O.ribbon == t[0] && !file;
    ImVec2 ts = ImGui::CalcTextSize(t[1]);
    ImVec2 sz(ts.x + 26 * scale, tabH);
    ImGui::PushID(t[0]);
    bool c = ImGui::InvisibleButton("t", sz);
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    if (file) dl->AddRectFilled(a, ImVec2(b.x, b.y), TH.ch, 0);
    else if (on && !O.ribbonMin) dl->AddRectFilled(ImVec2(a.x, a.y + 2), ImVec2(b.x, b.y + 1), TH.bg, 4 * scale, ImDrawFlags_RoundCornersTop), dl->AddRect(ImVec2(a.x, a.y + 2), ImVec2(b.x, b.y + 2), TH.ln, 4 * scale, ImDrawFlags_RoundCornersTop);
    else if (ImGui::IsItemHovered()) dl->AddRectFilled(ImVec2(a.x, a.y + 2), b, (TH.ch & 0x00ffffff) | 0x18000000, 4 * scale, ImDrawFlags_RoundCornersTop);
    if (on && !O.ribbonMin) dl->AddLine(ImVec2(a.x + 1, b.y), ImVec2(b.x - 1, b.y), TH.bg, 3);
    ImGui::PushFont(on || file ? fUiB : fUi, 0);
    dl->AddText(ImVec2(a.x + 13 * scale, (a.y + b.y - ts.y) / 2 + 1), file ? TH.chi : TH.ink, t[1]);
    ImGui::PopFont();
    if (c) {
      if (file) ImGui::OpenPopup("filemenu");
      else if (O.ribbon == t[0]) { O.ribbonMin = !O.ribbonMin; saveSettings(); }
      else { O.ribbon = t[0]; O.ribbonMin = false; saveSettings(); }
    }
    if (file) ImGui::SetNextWindowPos(ImVec2(a.x, b.y));
    if (file && ImGui::BeginPopup("filemenu")) {
      if (ImGui::MenuItem(tr("Nytt program"), "Ctrl+N")) newDoc();
      if (ImGui::MenuItem(tr("Åpne …"), "Ctrl+O")) openDialog();
      if (ImGui::BeginMenu(tr("Nylig åpnet"), !O.recent.empty())) { for (auto& r : O.recent) if (ImGui::MenuItem(files::baseName(r).c_str(), r.c_str())) { openFiles({r}); break; } ImGui::EndMenu(); }
      ImGui::Separator();
      if (ImGui::MenuItem(tr("Lagre"), "Ctrl+S")) save(cur());
      if (ImGui::MenuItem(tr("Lagre som …"), "Ctrl+Shift+S")) save(cur(), true);
      if (ImGui::MenuItem(tr("Lagre alle"))) saveAll();
      ImGui::Separator();
      if (ImGui::MenuItem(tr("Send til maskin …"))) openDlg("send", {{"dest", O.dests.empty() ? -1 : 0}});
      if (ImGui::MenuItem(tr("Oppsettark …"))) openDlg("sheet");
      if (ImGui::MenuItem(tr("Jobbinfo …"))) openDlg("job");
      if (ImGui::MenuItem(tr("Historikk …"), nullptr, false, !cur()->path.empty())) openDlg("hist");
      ImGui::Separator();
      if (ImGui::MenuItem(tr("Lukk programmet"))) closeDoc(cur());
      if (ImGui::MenuItem(tr("Avslutt"))) requestQuit();
      ImGui::EndPopup();
    }
    ImGui::PopID();
    ImGui::SameLine(0, 2 * scale);
  }
  // knapp for å skjule båndet
  ImGui::SetCursorScreenPos(ImVec2(W - 40 * scale, p.y + 2));
  ImGui::PushFont(fIcon, 16);
  ImGui::PushStyleColor(ImGuiCol_Button, 0); ImGui::PushStyleColor(ImGuiCol_Border, 0);
  if (ImGui::Button(O.ribbonMin ? IC_CHEVRON_DOWN "##rb" : IC_CHEVRON_UP "##rb")) { O.ribbonMin = !O.ribbonMin; saveSettings(); }
  ImGui::PopStyleColor(2);
  ImGui::PopFont();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s", O.ribbonMin ? tr("Vis båndet") : tr("Skjul båndet"));
  float y = p.y + tabH;
  if (O.ribbonMin) { ImGui::NewLine(); ImGui::SetCursorScreenPos(ImVec2(p.x, y + 4 * scale)); return; }
  // panel
  float ph = 96 * scale;
  panelY0 = y + 2; panelY1 = y + ph;
  dl->AddRectFilled(ImVec2(0, y), ImVec2(W, y + ph), TH.bg);
  dl->AddLine(ImVec2(0, y), ImVec2(W, y), TH.ln);
  dl->AddLine(ImVec2(0, y + ph), ImVec2(W, y + ph), TH.ln);
  // Smalt vindu eller stor skrift: det som ikke får plass, hentes fram med hjulet eller med pilene i kantene
  static float off = 0, over = 0;
  static std::string offTab;
  if (offTab != O.ribbon) { offTab = O.ribbon; off = over = 0; }
  const auto& io = ImGui::GetIO();
  if (ImGui::IsWindowHovered() && io.MousePos.y > y && io.MousePos.y < y + ph) off -= (io.MouseWheel + io.MouseWheelH) * 120 * scale;
  off = std::max(0.f, std::min(off, over));
  const float aw = 20 * scale;
  const bool more[2] = {off > 0, off < over};
  for (int k = 0; k < 2; k++) if (more[k]) {  // før knappene, så pilen får klikket og ikke knappen under
    ImGui::SetCursorScreenPos(ImVec2(k ? W - aw : 0, y + 1));
    if (ImGui::InvisibleButton(k ? "##mer" : "##tilbake", ImVec2(aw, ph - 2))) off = std::max(0.f, std::min(off + (k ? 1 : -1) * W / 2, over));
  }
  ImGui::SetCursorScreenPos(ImVec2(p.x + 4 * scale - off, y + 4 * scale));
  Document* d = cur();
  auto& e = ed();
  std::function<void()> later;  // åpning og lukking kan slette programmet som vises, og d og e brukes i resten av båndet
  const std::string& R = O.ribbon;
  if (R == "home") {
    gBegin(tr("Fil"));
    if (big(IC_FILE_PLUS, tr("Ny"), false, true, tr("Nytt program (Ctrl+N)"))) newDoc();
    if (big(IC_FOLDER_OPEN, tr("Åpne"), false, true, tr("Åpne filer (Ctrl+O). Høyreklikk for nylig åpnet."))) later = [&] { openDialog(); };
    if (ImGui::IsItemClicked(1)) ImGui::OpenPopup("rec");
    if (ImGui::BeginPopup("rec")) { if (O.recent.empty()) ImGui::TextDisabled("%s", tr("Ingen filer ennå")); for (auto& r : O.recent) if (ImGui::MenuItem(files::baseName(r).c_str(), r.c_str())) { later = [&, r] { openFiles({r}); }; break; } ImGui::EndPopup(); }
    if (big(IC_SAVE, tr("Lagre"), false, true, "Ctrl+S")) save(d);
    col3Begin();
    if (small(IC_SAVE_ALL, tr("Lagre som …"))) save(d, true);
    if (small(IC_HISTORY, tr("Nylig åpnet"))) ImGui::OpenPopup("rec2");
    if (ImGui::BeginPopup("rec2")) { if (O.recent.empty()) ImGui::TextDisabled("%s", tr("Ingen filer ennå")); for (auto& r : O.recent) if (ImGui::MenuItem(files::baseName(r).c_str(), r.c_str())) { later = [&, r] { openFiles({r}); }; break; } ImGui::EndPopup(); }
    if (small(IC_X, tr("Lukk"))) later = [&] { closeDoc(d); };
    col3End();
    gEnd();
    gBegin(tr("Utklipp"));
    if (big(IC_CLIPBOARD_PASTE, tr("Lim inn"), false, true, "Ctrl+V")) { if (const std::string t = clipGet(); !t.empty()) { e.insert(t); changed(d); } }
    col3Begin();
    if (small(IC_SCISSORS, tr("Klipp ut"), false, e.hasSel())) { clipSet(e.selText()); e.insert(""); changed(d); }
    if (small(IC_COPY, tr("Kopier"), false, e.hasSel())) clipSet(e.selText());
    if (small(IC_TEXT_SELECT, tr("Merk alt"))) e.selectAll();
    col3End();
    gEnd();
    gBegin(tr("Angre"));
    if (big(IC_UNDO_2, tr("Angre"), false, d->text.canUndo(), "Ctrl+Z")) { e.undo(); changed(d); }
    if (big(IC_REDO_2, tr("Gjenta"), false, d->text.canRedo(), "Ctrl+Y")) { e.redo(); changed(d); }
    gEnd();
    gBegin(tr("Søk"));
    if (big(IC_SEARCH, tr("Søk og\nerstatt"), findOn, true, "Ctrl+F")) { if (findOn) findClose(); else findOpen(); }
    if (big(IC_ARROW_DOWN_TO_LINE, tr("Gå til"), false, true, tr("Linje, N, T, O eller tekst (Ctrl+G)"))) openDlg("goto");
    col3Begin();
    if (small(IC_FILE_SEARCH, tr("Søk i alle"), allFind, true, tr("Søk i alle åpne programmer (Ctrl+Shift+F)"))) { allFind = !allFind; allFocus = allFind; }
    if (small(IC_BOOKMARK, tr("Bokmerke"), d->text.marks.count(e.cur.line) > 0, true, tr("Sett eller fjern bokmerke på linjen (Ctrl+B)"))) toggleMark();
    if (small(IC_BOOKMARK_CHECK, tr("Neste merke"), false, !d->text.marks.empty(), tr("F8, eller Shift+F8 for forrige"))) hopMark(1);
    col3End();
    gEnd();
    gBegin(tr("Verktøyskifte"));
    col3Begin();
    if (small(IC_CHEVRONS_UP, tr("Forrige"), false, true, "Alt+↑")) hopTool(-1);
    if (small(IC_CHEVRONS_DOWN, tr("Neste"), false, true, "Alt+↓")) hopTool(1);
    if (small(IC_ARROW_LEFT, tr("Tilbake"), false, !hist.empty(), "Alt+←")) back();
    col3End();
    gEnd();
    gBegin("NC");
    if (big(IC_CALCULATOR, tr("Kalkulator"), calcWin, true, tr("Turtall, mating, sponlykkelse, mating for Ra og sidesteg for radiusfres"))) calcWin = !calcWin;
    if (big(IC_WAND_SPARKLES, tr("NC-\nassistent"), false, true, tr("Endre blokken ved markøren i et skjema (F2)"))) openDlg("assist", {{"line", e.cur.line}});
    if (big(IC_SLIDERS_HORIZONTAL, tr("Syklus-\nveiviser"), false, true, "F9")) cycleDlg();
    if (big(IC_FILE_CODE, tr("Kode-\nsnutter"), false, true, tr("Sett inn lagret kode (Ctrl+J)"))) ImGui::OpenPopup("snip1");
    if (ImGui::BeginPopup("snip1")) { snipMenu(); ImGui::EndPopup(); }
    if (big(IC_BUG, tr("Makro-\nfeilsøker"), dbgOn, true, tr("Steg gjennom programmet og overvåk variabler (F11)"))) { dbgOn = !dbgOn; dbgFocus = dbgOn; }
    gEnd();
    gBegin(tr("Vindu"));
    col3Begin();
    if (small(IC_PANEL_LEFT, tr("Sidepanel"), O.side)) { O.side = !O.side; saveSettings(); }
    if (small(IC_COLUMNS_2, tr("Delt vindu"), O.split, true, "Ctrl+\\")) setSplit(!O.split);
    if (small(IC_PANEL_RIGHT, tr("Plott"), O.plot)) { O.plot = !O.plot; saveSettings(); }
    col3End();
    gEnd();
  } else if (R == "nc") {
    gBegin(tr("Nummerering"));
    if (big(IC_LIST_ORDERED, tr("Omnummerer"))) openDlg("renum", {{"mode", 0}, {"a", "10"}, {"s", "10"}});
    if (big(IC_LIST_X, tr("Fjern N"))) {
      if (ops::usesN(d->text.lines)) msg(tr("Programmet viser til N-numre (GOTO, M98 H, M99 P, G70–G73 eller G270–G273). Bruk Omnummerer i stedet."), 8);
      else applyLines(ops::unnumber(d->text.lines), "");
    }
    gEnd();
    gBegin(tr("Verdier"));
    if (big(IC_CALCULATOR, tr("Endre\nverdier"), false, true, tr("Legg til, gang med eller sett X, Z, F osv."))) openDlg("values", {{"L", 2}, {"op", 0}, {"v", "0"}, {"rng", e.hasSel() ? 1 : 0}});
    if (big(IC_MOVE, tr("Flytt, speil\nog roter"), false, true, tr("Flytt, speil, roter eller skaler merket kode. Bytt adresser, R ↔ I/J/K og G90 ↔ G91."))) openDlg("xform");
    if (big(IC_WAND_SPARKLES, tr("NC-\nassistent"), false, true, "F2")) openDlg("assist", {{"line", e.cur.line}});
    if (big(IC_SLIDERS_HORIZONTAL, tr("Syklus-\nveiviser"), false, true, "F9")) cycleDlg();
    gEnd();
    gBegin(tr("Tekst"));
    col3Begin();
    if (small(IC_SPACE, tr("Sett inn mellomrom"))) partOp(ops::spaces);
    if (small(IC_WRAP_TEXT, tr("Fjern mellomrom"))) partOp(ops::nospaces);
    if (small(IC_CASE_UPPER, tr("Store bokstaver"))) partOp(ops::upperAll);
    col3End();
    col3Begin();
    if (small(IC_MESSAGE_SQUARE_OFF, tr("Fjern kommentarer"))) partOp(ops::nocomments);
    if (small(IC_ERASER, tr("Fjern tomme linjer"))) partOp(ops::noblank);
    col3End();
    gEnd();
    gBegin(tr("Blokker"));
    if (big(IC_SLASH, tr("Blokkhopp"), false, true, "Ctrl+/")) toggleSkip();
    if (big(IC_MESSAGE_SQUARE, tr("Kommenter"))) toggleComment();
    if (big(IC_FILE_CODE, tr("Kode-\nsnutter"), false, true, "Ctrl+J")) ImGui::OpenPopup("snip2");
    if (ImGui::BeginPopup("snip2")) { snipMenu(); ImGui::EndPopup(); }
    gEnd();
    gBegin(tr("Bretting"));
    col3Begin();
    if (small(IC_FOLD_VERTICAL, tr("Brett sammen alle"), false, !d->text.folds.empty(), tr("Én linje per operasjon og verktøy"))) d->text.foldAll(true);
    if (small(IC_UNFOLD_VERTICAL, tr("Fold ut alle"), false, !d->text.folded.empty())) d->text.foldAll(false);
    {
      const TextDoc::Fold* f = nullptr;
      for (auto& x : d->text.folds) if (e.cur.line >= x.a && e.cur.line <= x.b && (!f || x.a > f->a)) f = &x;
      if (small(IC_CHEVRONS_DOWN_UP, tr("Brett ved markøren"), false, f != nullptr)) { int a = f->a; d->text.toggleFold(a); e.setCursor({a, 0}); }
    }
    col3End();
    gEnd();
    gBegin(tr("Feilsøk"));
    if (big(IC_BUG, tr("Makro-\nfeilsøker"), dbgOn, true, tr("Steg gjennom programmet, overvåk variabler og stopp på vilkår (F11)"))) { dbgOn = !dbgOn; dbgFocus = dbgOn; }
    gEnd();
  } else if (R == "plot") {
    gBegin(tr("Visning"));
    const char* V[5][3] = {{"XY", IC_SQUARE, "XY"}, {"ZX", IC_SQUARE, "ZX"}, {"YZ", IC_SQUARE, "YZ"}, {"3D", IC_ROTATE_3D, "3D"}, {"4", IC_LAYOUT_GRID, tr("Alle")}};
    for (auto& v : V) if (big(v[1], v[2], plot.mode == v[0])) { O.view[d->vk()] = v[0]; saveSettings(); plot.layout(v[0]); plot.refresh(); }
    if (big(IC_MAXIMIZE_2, tr("Tilpass"), false, true, tr("Dobbeltklikk i plottet gjør det samme"))) plot.fit();
    gEnd();
    gBegin(tr("Farge"));
    col3Begin();
    if (small(IC_ROUTE, tr("Bevegelse"), O.col == 0)) { O.col = 0; plot.col = 0; plot.refresh(); saveSettings(); }
    if (small(IC_PALETTE, tr("Verktøy"), O.col == 1)) { O.col = 1; plot.col = 1; plot.refresh(); saveSettings(); }
    col3End();
    col3Begin();
    if (small(IC_GAUGE, tr("Programmert mating"), O.col == 2, true, tr("F omregnet til mm/min"))) { O.col = 2; plot.col = 2; plot.refresh(); saveSettings(); }
    if (small(IC_TIMER, tr("Faktisk fart"), O.col == 3, true, tr("Fart etter akselerasjon og hjørner i tidsmodellen"))) { O.col = 3; plot.col = 3; plot.refresh(); saveSettings(); }
    col3End();
    gEnd();
    gBegin(tr("Vis"));
    col3Begin();
    if (small(IC_ZAP, tr("Ilgang"), O.rap)) { O.rap = !O.rap; plot.rap = O.rap; plot.refresh(); saveSettings(); }
    if (small(IC_TEXT_SELECT, tr("Simuler merket kode"), selSim, true, tr("Vis bare banen for linjene som er merket i editoren"))) { selSim = !selSim; applySel(); }
    col3End();
    gEnd();
    gBegin(tr("Oppsett"));
    if (big(IC_BOX, tr("Emne"))) openDlg("stock");
    if (big(IC_ANCHOR, tr("Kjoks og\nbakker"), d->stock && (d->stock->ch[0].on || d->stock->ch[1].on), true, tr("Vis kjoks og bakker rundt emnet, og kontroller at verktøyet går klar. Klikk igjen for å skru av."))) chuckToggle();
    if (big(IC_SCAN, tr("Ende-\ngrenser"), limOpt(d->ctl).has_value())) openDlg("lim");
    if (big(IC_SERVER, tr("Maskiner"), false, true, tr("Se maskinene programmet kjenner, og lag dine egne"))) openDlg("mach");
    gEnd();
    gBegin(tr("Kontroll"));
    if (big(IC_OCTAGON_PAUSE, tr("Stopp-\nbetingelser"), false, true, tr("Når avspillingen skal stoppe"))) ImGui::OpenPopup("stopc");
    if (ImGui::BeginPopup("stopc")) {
      ImGui::TextDisabled("%s", tr("Avspillingen stopper ved"));
      bool ch = false;
      ch |= ImGui::Checkbox(tr("Brudd på endebegrensningene"), &O.stopLim);
      ch |= ImGui::Checkbox(tr("Verktøyskifte"), &O.stopTool);
      ch |= ImGui::Checkbox(tr("M0 og M1"), &O.stopM0);
      ch |= ImGui::Checkbox(tr("Ilgang gjennom emnet, og treff i kjoksen"), &O.stopStock);
      ch |= ImGui::Checkbox(tr("Ilgang under Z"), &O.stopZ);
      ImGui::SameLine(); ImGui::SetNextItemWidth(90 * scale);
      ch |= ImGui::InputDouble("##sz", &O.stopZv, 0, 0, "%.3f");
      ImGui::TextDisabled("%s", tr("Stoppunkter (klikk i margen) stopper alltid."));
      ImGui::Separator();
      ImGui::TextDisabled("%s", tr("Kontroller i simuleringen"));
      bool rs = ImGui::Checkbox(tr("Mating mens ingen spindel går"), &O.spinCheck);
      rs |= ImGui::Checkbox(tr("G96 uten turtallsgrense"), &O.ckCss);
      rs |= ImGui::Checkbox(tr("H og D som ikke passer til T"), &O.ckComp);
      if (ImGui::Checkbox(tr("Spindel feil vei for verktøyet"), &O.ckDir)) { ch = true; cutKey.clear(); }
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Roterende verktøy regnes som høyreskjærende (M3), med mindre kommentaren sier LH eller venstre.\nFor dreiestål kan du velge retning i vinduet for verktøy."));
      {
        std::array<double, 3> none{};
        auto& a = knownMachine(d->ctl) ? O.smax[d->ctl] : none;
        const char* N[3] = {tr("Fres"), tr("Hovedspindel"), tr("Andre spindel")};
        ImGui::TextDisabled(tr("Høyeste turtall på %s (0 = ikke kontroller)"), ctlName(d->ctl).c_str());
        for (int k = 0; k < 3; k++) {
          ImGui::PushID(k);
          ImGui::SetNextItemWidth(90 * scale);
          double v = a[(size_t)k];
          ImGui::InputDouble(N[k], &v, 0, 0, "%.0f");
          if (ImGui::IsItemDeactivatedAfterEdit() && v != a[(size_t)k]) { a[(size_t)k] = std::max(0.0, std::min(1e6, v)); rs = true; }
          ImGui::PopID();
        }
      }
      ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(tr("Toleranse for buer (mm)")); ImGui::SameLine(); ImGui::SetNextItemWidth(90 * scale);
      double at = O.arcTol;
      if (ImGui::InputDouble("##at", &at, 0, 0, "%.3f", ImGuiInputTextFlags_EnterReturnsTrue) || ImGui::IsItemDeactivatedAfterEdit()) { at = std::max(0.001, std::min(1.0, at)); if (at != O.arcTol) { O.arcTol = at; rs = true; } }
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Største forskjell mellom radius ved start og slutt for G2/G3.\nFanuc bruker parameter 3410 (ofte 0,02 mm)."));
      if (rs) { ch = true; refresh(); }
      if (ch) saveSettings();
      ImGui::EndPopup();
    }
    if (big(IC_FILE_WARNING, tr("Simulerings-\nrapport"), false, sim != nullptr)) openDlg("report");
    gEnd();
    gBegin(tr("Emne"));
    if (big(IC_BOX, tr("Solid\nemne"), O.matSim, true, tr("Tar bort materialet etter hvert som verktøyene går: dreiing, fresing og boring på begge spindler. Ilgang kontrolleres mot materialet som er igjen."))) {
      O.matSim = !O.matSim;
      if (Stock k; O.matSim && !cur()->stock && suggestStock(k)) { cur()->stock = k; plotExtra(); saveSession(); msg(tr("Emnet er foreslått ut fra banen. Kontroller målene under Emne.")); }
      saveSettings(); cutUpdate();
    }
    col3Begin();
    if (small(IC_SCAN, tr("Snitt"), O.section, O.matSim, tr("Skjær emnet gjennom aksen i XY, ZX og YZ, så innvendige former vises"))) { O.section = !O.section; plot.section = O.section; for (auto& v : plot.vs) v.dirty = true; saveSettings(); }
    if (small(IC_SPLINE, tr("Kompensert bane"), O.showComp, true, tr("Vis senteret av skjærradien for G41/G42"))) { O.showComp = !O.showComp; saveSettings(); cutUpdate(); }
    if (small(IC_CIRCLE_DOT, tr("Verktøy …"), toolWin, true, tr("Verktøyene i programmet: juster målene eller bytt mot et fra katalogen"))) toolWin = !toolWin;
    col3End();
    col3Begin();
    if (small(IC_GAUGE, tr("Fin oppløsning"), O.solidFine, O.matSim, tr("Dobbelt så fin oppløsning i emnet. Bruker mer minne og tid."))) { O.solidFine = !O.solidFine; saveSettings(); cutUpdate(); }
    if (small(IC_BOX, tr("Emne …"), cur()->stock.has_value())) openDlg("stock");
    if (small(IC_GIT_COMPARE, tr("Modell …"), modelWin, true, tr("Sammenlign emnet med en CAD-modell (STEP eller STL), eller lagre emnet som STL"))) modelWin = !modelWin;
    col3End();
    gEnd();
    gBegin(tr("Mål"));
    if (big(IC_RULER_DIMENSION_LINE, tr("Avstand"), plot.meas == 1, sim != nullptr, tr("Avstand mellom to punkter, kanter eller hjørner på emnet eller i banen"))) measMode(plot.meas == 1 ? 0 : 1);
    col3Begin();
    if (small(IC_DIAMETER, tr("Diameter"), plot.meas == 2, sim != nullptr, tr("Klikk på et hull, en tapp, en radius eller en dreid flate"))) measMode(plot.meas == 2 ? 0 : 2);
    if (small(IC_ROTATE_CW, tr("Vinkel"), plot.meas == 3, sim != nullptr, tr("Vinkelen mellom to flater eller to streker i banen"))) measMode(plot.meas == 3 ? 0 : 3);
    if (small(IC_DOWNLOAD, tr("Dybde"), plot.meas == 4, sim != nullptr, tr("Dybden fra en flate, målt vinkelrett på den"))) measMode(plot.meas == 4 ? 0 : 4);
    col3End();
    gEnd();
    gBegin(tr("Bilde"));
    if (big(IC_IMAGE, tr("Lagre\nbilde"))) openDlg("png");
    gEnd();
  } else if (R == "tools") {
    gBegin(trc("Verktøy|flere", "Verktøy"));
    if (big(IC_FILE_TEXT, tr("Oppsett-\nark"), false, sim != nullptr, tr("Verktøyliste, nullpunkter, emne og tid. Skriv ut eller lagre."))) openDlg("sheet");
    if (big(IC_CIRCLE_DOT, tr("Verktøy i\nsimulering"), toolWin, sim != nullptr, tr("Verktøyene i programmet: juster målene eller bytt mot et fra katalogen"))) toolWin = !toolWin;
    if (big(IC_CALCULATOR, tr("Kalkulator"), calcWin, true, tr("Turtall, mating, sponlykkelse, mating for Ra og sidesteg for radiusfres"))) calcWin = !calcWin;
    if (big(IC_ACTIVITY, tr("Belastning"), loadWin, true, tr("Sponlykkelse, inngrep og avvirkning langs programmet, med varsel om topper"))) loadWin = !loadWin;
    if (big(IC_ID_CARD, tr("Jobb-\ninfo"), false, true, tr("Kunde, tegning, revisjon og merknad til oppsettarket"))) openDlg("job");
    gEnd();
    gBegin(tr("Tid"));
    if (big(IC_CLOCK, tr("Tidsrapport"), false, sim != nullptr)) openDlg("time");
    if (big(IC_CHART_NO_AXES_GANTT, tr("Tidslinje\nkanaler"), false, sim != nullptr, tr("To revolvere (G109 L1/L2) eller to kanaler på NTX i delt vindu"))) openDlg("timeline");
    gEnd();
    gBegin(tr("Kanaler"));
    if (big(IC_LIST_CHECKS, tr("Kontroller\nventekoder"))) waitCheck();
    gEnd();
    gBegin(tr("Simulering"));
    if (big(IC_BUG, tr("Makro-\nfeilsøker"), dbgOn, true, "F11")) { dbgOn = !dbgOn; dbgFocus = dbgOn; }
    if (big(IC_PLAY, tr("Start-\nprogram"))) openDlg("prog");
    if (big(IC_PENCIL, tr("Start-\nverdier"), false, true, tr("Startverdier for variabler (Makro-fanen)"))) { O.tab = "var"; O.side = true; }
    gEnd();
  } else if (R == "cmp") {
    gBegin(tr("Sammenlign"));
    if (big(IC_GIT_COMPARE, cmp.on ? tr("Avslutt") : tr("Start"), cmp.on)) { if (cmp.on) endCmp(); else startCmp(); }
    gEnd();
    gBegin(tr("Forskjeller"));
    if (big(IC_CHEVRONS_UP, tr("Forrige"), false, cmp.on, "Shift+F7")) goDiff(cmp.i < 0 ? -1 : cmp.i - 1);
    if (big(IC_CHEVRONS_DOWN, tr("Neste"), false, cmp.on, "F7")) goDiff(cmp.i + 1);
    if (big(IC_ARROW_LEFT, tr("Kopier til\nvenstre"), false, cmp.on)) copyDiff(0);
    if (big(IC_ARROW_RIGHT, tr("Kopier til\nhøyre"), false, cmp.on)) copyDiff(1);
    gEnd();
    gBegin(tr("Ignorer"));
    col3Begin();
    if (small(IC_LIST_ORDERED, tr("N-numre"), cmp.n)) { cmp.n = !cmp.n; cmp.i = -1; doDiff(); }
    if (small(IC_SPACE, tr("Mellomrom"), cmp.ws)) { cmp.ws = !cmp.ws; cmp.i = -1; doDiff(); }
    if (small(IC_MESSAGE_SQUARE, tr("Kommentarer"), cmp.cm)) { cmp.cm = !cmp.cm; cmp.i = -1; doDiff(); }
    col3End();
    gEnd();
  } else if (R == "xfer") {
    gBegin(tr("Send"));
    if (big(IC_SEND, tr("Send til\nmaskin"), false, true, tr("Kopier programmet til maskinens nettverksmappe"))) openDlg("send", {{"dest", O.dests.empty() ? -1 : 0}});
    if (big(IC_USB, tr("Send til\nmappe/USB"), false, true, tr("Velg en mappe eller minnepinne"))) openDlg("send", {{"dest", -1}});
    gEnd();
    gBegin(tr("Hent"));
    if (big(IC_DOWNLOAD, tr("Åpne fra\nmaskin"), false, !O.dests.empty())) ImGui::OpenPopup("fetch");
    if (ImGui::BeginPopup("fetch")) { for (size_t i = 0; i < O.dests.size(); i++) if (ImGui::MenuItem(O.dests[i].name.c_str(), O.dests[i].dir.c_str())) later = [&, i] { fetchFrom((int)i); }; ImGui::EndPopup(); }
    if (big(IC_SERVER, tr("Filer på\nmaskinene"), O.tab == "mach" && O.side)) { O.tab = "mach"; O.side = true; }
    gEnd();
    gBegin(tr("Oppsett"));
    if (big(IC_SETTINGS, tr("Maskin-\nmapper"))) openDlg("dests");
    gEnd();
  } else if (R == "view") {
    gBegin(tr("Tema"));
    col3Begin();
    if (small(IC_SUN, tr("Lyst"), O.theme == "light")) { O.theme = "light"; applyTheme(); saveSettings(); }
    if (small(IC_MOON, tr("Mørkt"), O.theme == "dark")) { O.theme = "dark"; applyTheme(); saveSettings(); }
    if (small(IC_SETTINGS, tr("Som systemet"), O.theme == "auto")) { O.theme = "auto"; applyTheme(); saveSettings(); }
    col3End();
    gEnd();
    gBegin(tr("Kode"));
    if (big(IC_MINUS, tr("Mindre\nskrift"))) { O.fs = std::max(9.f, O.fs - 1); saveSettings(); }
    if (big(IC_PLUS, tr("Større\nskrift"))) { O.fs = std::min(32.f, O.fs + 1); saveSettings(); }
    if (big(IC_MAP, tr("Minikart"), O.minimap, true, tr("Hele programmet i smått ved siden av koden, med feil, bokmerker og stoppunkter"))) { O.minimap = !O.minimap; saveSettings(); }
    gEnd();
    gBegin(tr("Vindu"));
    if (big(IC_PANEL_LEFT, tr("Sidepanel"), O.side)) { O.side = !O.side; saveSettings(); }
    if (big(IC_COLUMNS_2, tr("Delt\nvindu"), O.split)) setSplit(!O.split);
    if (big(IC_PANEL_RIGHT, tr("Plott"), O.plot)) { O.plot = !O.plot; saveSettings(); }
    gEnd();
    gBegin(tr("Program"));
    if (big(IC_SETTINGS, tr("Innstil-\nlinger"))) openDlg("settings");
    if (big(IC_SERVER, tr("Maskiner"), false, true, tr("Se maskinene programmet kjenner, og lag dine egne"))) openDlg("mach");
    if (big(IC_KEYBOARD, tr("Hurtig-\ntaster"))) openDlg("keys");
    if (big(IC_INFO, tr("Om"))) openDlg("about");
    gEnd();
  }
  over = std::max(0.f, ImGui::GetCursorScreenPos().x + off - 5 * scale - W);
  for (int k = 0; k < 2; k++) if (more[k]) {
    const float x = k ? W - aw : 0, cx = x + aw / 2, cy = y + ph / 2, h = 4 * scale, q = k ? h / 2 : -h / 2;
    dl->AddRectFilled(ImVec2(x, y + 1), ImVec2(x + aw, y + ph - 1), TH.pn);
    dl->AddLine(ImVec2(k ? x : x + aw, y + 1), ImVec2(k ? x : x + aw, y + ph - 1), TH.ln);
    dl->AddTriangleFilled(ImVec2(cx - q, cy - 2 * q), ImVec2(cx + q, cy), ImVec2(cx - q, cy + 2 * q), TH.ch);
  }
  ImGui::NewLine();
  ImGui::SetCursorScreenPos(ImVec2(p.x, y + ph + 4 * scale));
  if (later) later();
}

// Lagre alle programmene med endringer. De som ikke har fått filnavn, og de som ikke lot seg lagre, blir nevnt
void App::saveAll() {
  std::vector<Document*> L;
  for (auto& d : docs) if (d->text.dirty()) L.push_back(d.get());
  int n = 0;
  std::string note;
  std::vector<std::string> fail, nopath;
  for (auto* d : L) {
    if (d->path.empty()) { nopath.push_back(d->name); continue; }
    msgText.clear();
    if (save(d)) n++; else fail.push_back(d->name);
    if (!msgText.empty() && msgText != tr("Lagret ") + d->name) note += " " + msgText + (msgText.back() == '.' ? "" : ".");  // feilen, eller tegn som ikke finnes i tegnsettet
  }
  std::string t = n == 1 ? tr("Lagret 1 program.") : n ? tr("Lagret ") + std::to_string(n) + tr(" programmer.") : L.empty() ? tr("Ingen programmer har ulagrede endringer.") : "";
  if (!fail.empty()) t += (t.empty() ? "" : " ") + (tr("Ikke lagret: ") + join(fail, ", ")) + ".";
  if (!nopath.empty()) t += (t.empty() ? "" : " ") + (tr("Har ikke fått filnavn ennå (bruk Lagre som): ") + join(nopath, ", ")) + ".";
  msg(t + note, fail.empty() && nopath.empty() && note.empty() ? 5 : 10);
}

/* ---------- Høyreklikkmeny i editoren ---------- */
void App::editorMenu() {
  if (!ImGui::BeginPopup("edctx")) return;
  auto& e = ed();
  Document* d = cur();
  if (ImGui::MenuItem(tr("Klipp ut"), "Ctrl+X", false, e.hasSel())) { clipSet(e.selText()); e.insert(""); changed(d); }
  if (ImGui::MenuItem(tr("Kopier"), "Ctrl+C", false, e.hasSel())) clipSet(e.selText());
  if (ImGui::MenuItem(tr("Lim inn"), "Ctrl+V")) { if (const std::string t = clipGet(); !t.empty()) { e.insert(t); changed(d); } }
  ImGui::Separator();
  if (ImGui::MenuItem(tr("NC-assistent …"), "F2")) openDlg("assist", {{"line", e.cur.line}});
  if (ImGui::MenuItem(tr("Syklusveiviser …"), "F9")) cycleDlg();
  if (ImGui::MenuItem(tr("Gå til definisjon"), "F12")) goDef(e.cur, true);
  if (ImGui::BeginMenu(tr("Sett inn kodesnutt"))) { snipMenu(); ImGui::EndMenu(); }
  {
    const TextDoc::Fold* f = nullptr;
    for (auto& x : d->text.folds) if (e.cur.line >= x.a && e.cur.line <= x.b && (!f || x.a > f->a)) f = &x;
    if (f && ImGui::MenuItem(d->text.folded.count(f->a) ? tr("Fold ut operasjonen") : tr("Brett sammen operasjonen"))) { int a = f->a; d->text.toggleFold(a); e.setCursor({a, 0}); }
    if (!d->text.folds.empty() && ImGui::MenuItem(tr("Brett sammen alle"))) d->text.foldAll(true);
    if (!d->text.folded.empty() && ImGui::MenuItem(tr("Fold ut alle"))) d->text.foldAll(false);
  }
  ImGui::Separator();
  if (ImGui::MenuItem(tr("Spill av hit"))) {
    if (sim) { auto& m = *sim->m; for (int k = 0; k < (int)m.tl.size(); k++) if (m.tl[k] == e.cur.line && m.td[k] == d->id) { stop(); setT(k + 1, true); break; } }
  }
  if (ImGui::MenuItem(tr("Simuler merket kode"), nullptr, selSim, e.hasSel() || selSim)) { selSim = !selSim; applySel(); }
  if (ImGui::MenuItem(tr("Feilsøk herfra"), "F11", false, sim != nullptr)) {
    if (sim) { auto& m = *sim->m; for (int k = 0; k < (int)m.tl.size(); k++) if (m.tl[k] == e.cur.line && m.td[k] == d->id) { stop(); setT(k + 1, true); break; } }
    dbgOn = true; dbgFocus = true;
  }
  if (ImGui::MenuItem(d->text.stops.count(e.cur.line) ? tr("Fjern stoppunkt") : tr("Sett stoppunkt"))) { if (d->text.stops.count(e.cur.line)) d->text.stops.erase(e.cur.line); else d->text.stops.insert(e.cur.line); }
  ImGui::Separator();
  if (ImGui::MenuItem(d->text.marks.count(e.cur.line) ? tr("Fjern bokmerke") : tr("Sett bokmerke"), "Ctrl+B")) toggleMark();
  if (ImGui::MenuItem(tr("Flytt, speil og roter …"))) openDlg("xform");
  if (ImGui::MenuItem(tr("Blokkhopp av/på"), "Ctrl+/")) toggleSkip();
  if (ImGui::MenuItem(tr("Kommenter av/på"))) toggleComment();
  ImGui::EndPopup();
}

void App::applySel() {
  if (!sim) return;
  if (!selSim) { setFlt(true); plot.refresh(); return; }
  bool has;
  auto [a, b] = selRange(has);
  int s0 = INT_MAX, s1 = -1;
  for (int l = a; l <= b; l++) {
    auto it = sim->lineMap.find({cur()->id, l});
    if (it == sim->lineMap.end()) continue;
    for (int s : it->second) { s0 = std::min(s0, s); s1 = std::max(s1, s); }
  }
  if (s1 < 0) { msg(tr("De merkede linjene gir ingen bevegelse")); selSim = false; return; }
  plot.setFilter(3, 0, s0, s1 + 1);
  plot.refresh();
  msg(tr("Viser banen for linje ") + std::to_string(a + 1) + "–" + std::to_string(b + 1));
}

/* ---------- Stoppbetingelser ---------- */
static bool inStock(const Stock& k, double x, double y, double z) {
  const double m = 0.01;
  if (k.cyl) {
    double r = std::hypot(x, y);
    return z < k.z - m && z > k.z - k.l + m && r < k.d / 2 - m && (k.id <= 0 || r > k.id / 2 + m);  // massivt emne: også midt i
  }
  return x > k.x0 + m && x < k.x1 - m && y > k.y0 + m && y < k.y1 - m && z > k.z0 + m && z < k.z1 - m;
}
// Midt i et massivt emne: er det matet dit eller dypere før steg i? Da går ilgangen i det borede hullet (tilbake etter boring, ned igjen i G83)
static bool bored(const Machine& m, int i, double z) {
  while (--i >= 0) {
    const Step& q = m.steps[(size_t)i];
    if (q.t > 0) for (int j = q.a; j <= q.b; j++) if (std::hypot(m.pts[j * 3], m.pts[j * 3 + 1]) <= 0.01 && m.pts[j * 3 + 2] <= z + 0.01) return true;
  }
  return false;
}
static bool rapidInStock(const Machine& m, int si, const Stock& k) {
  const Step& s = m.steps[(size_t)si];
  for (int j = s.a; j < s.b; j++) {
    const double* p0 = &m.pts[j * 3];
    const double* p1 = &m.pts[(j + 1) * 3];
    double L = std::sqrt((p1[0] - p0[0]) * (p1[0] - p0[0]) + (p1[1] - p0[1]) * (p1[1] - p0[1]) + (p1[2] - p0[2]) * (p1[2] - p0[2]));
    int n = std::min(400, std::max(1, (int)std::ceil(L / 0.5)));
    for (int i = 1; i <= n; i++) {
      const double f = double(i) / n, x = p0[0] + (p1[0] - p0[0]) * f, y = p0[1] + (p1[1] - p0[1]) * f, z = p0[2] + (p1[2] - p0[2]) * f;
      if (inStock(k, x, y, z) && !(k.cyl && std::hypot(x, y) <= 0.01 && bored(m, si, z))) return true;
    }
  }
  return false;
}
bool App::stopHit(int t, std::string& why) {
  auto& m = *sim->m;
  if (t <= 0 || t > (int)m.tl.size()) return false;
  int line = m.tl[t - 1], doc = m.td[t - 1];
  for (auto& d : docs) if (d->id == doc && d->text.stops.count(line)) { why = tr("Stoppunkt på linje ") + std::to_string(line + 1); return true; }
  int s0 = m.stepEnd(t - 1), s1 = m.stepEnd(t);
  if (O.stopM0) for (auto& ix : m.all) if (ix->docId == doc && line < (int)ix->bl.size()) { auto& b = *ix->bl[line]; if (!b.macroArgs() && (b.hasM(0) || b.hasM(1))) { why = std::string(b.hasM(0) ? "M0" : "M1") + tr(" på linje ") + std::to_string(line + 1); return true; } }
  Document* cd = nullptr;
  for (auto& d : docs) if (d->id == sim->docId) cd = d.get();  // emnet hører til programmet som kjøres, også i et underprogram i en annen fil
  for (int i = s0; i < s1; i++) {
    const Step& s = m.steps[i];
    if (O.stopLim && s.lim) { why = tr("Utenfor endebegrensningen på linje ") + std::to_string(line + 1); return true; }
    if (O.stopTool && i > 0 && s.ti != m.steps[i - 1].ti) { why = tr("Verktøyskifte på linje ") + std::to_string(line + 1); return true; }
    if (O.stopZ && s.t == 0 && !s.ref && m.pts[s.b * 3 + 2] < O.stopZv - 1e-6) { why = tr("Ilgang under Z") + fmt(O.stopZv, 3) + tr(" på linje ") + std::to_string(line + 1); return true; }
    if (O.stopStock && matActive() && i < (int)solidRun->mark.size() && (solidRun->mark[(size_t)i] & 8)) { why = tr("Verktøyet går inn i kjoks eller bakker på linje ") + std::to_string(line + 1); return true; }
    if (O.stopStock && matActive() && bodyHits.count(i)) { why = tr("Hals eller holder i materialet på linje ") + std::to_string(line + 1); return true; }
    if (O.stopStock && s.t == 0 && cd && cd->stock && cd->stock->on && (matActive() ? matHits.count(i) > 0 : rapidInStock(m, i, *cd->stock))) { why = std::string(matActive() ? tr("Ilgang gjennom restmaterialet") : tr("Ilgang gjennom råemnet")) + tr(" på linje ") + std::to_string(line + 1); return true; }
  }
  return false;
}

static std::string limNames(int m) { std::string r; for (int i = 0; i < 5; i++) if (m >> i & 1) r += (r.empty() ? "" : ", ") + std::string(1, "XYZBC"[i]); return r; }

/* ---------- Simuleringsrapport ---------- */
void App::reportDlg() {
  bool open = dlgState.value("_o", true);
  dlgState["_o"] = false;
  if (!beginModal(tr("Simuleringsrapport"), open, 720 * scale, 560 * scale)) return;
  auto close = [&] { ImGui::CloseCurrentPopup(); dlg.clear(); };
  struct R { int kind; int line, doc; std::string msg; };
  static std::vector<R> rows; static std::string built; static int cnt[6];
  static std::vector<int> shown; static int kf = -1, kfs = -1;  // radene som vises, med filteret kf
  const char* KN[6] = {tr("Feil i simuleringen"), tr("Utenfor endebegrensning"), tr("Ilgang gjennom emnet"), tr("Ilgang under Z-grensen"), tr("Mating uten F"), tr("Advarsler")};
  if (open) { built.clear(); kf = -1; }  // et valg fra forrige gang ville skjult funnene i dette programmet
  // emnet regnes ut etter at simuleringen er ferdig, og treffene kommer først da
  std::string bk = fresh() ? json{sim->gen, (bool)solidPending, matActive(), O.stopZ, O.stopZv, cutKey, cur()->stock ? json{cur()->stock->on, cur()->stock->d, cur()->stock->l, cur()->stock->z, cur()->stock->id} : json()}.dump() : "";
  if (built != bk || bk.empty()) { rows.clear(); shown.clear(); kfs = -2; std::fill(cnt, cnt + 6, 0); }
  if (built != bk && !bk.empty()) {
    auto& m = *sim->m;
    // én rad per linje for det samme funnet, men feil og advarsler skal med alle sammen: en linje kan ha flere ulike
    std::set<std::tuple<int, int, int, std::string>> seen;
    auto add = [&](int k, int line, int doc, const std::string& t, bool all = false) { if (!seen.insert({k, line, doc, all ? t : ""}).second) return; rows.push_back({k, line, doc, t}); cnt[k]++; };
    for (auto& p : allProbs()) if (p.sev != "info") add(p.sev == "feil" ? 0 : 5, p.line, p.doc, p.msg, true);
    Document* d = cur();
    for (int i = 0; i < (int)m.steps.size(); i++) {
      const Step& s = m.steps[i];
      if (s.lim) add(1, s.line, s.doc, limNames(s.lim) + tr(" utenfor endebegrensningen"));
      if (d->stock && d->stock->on && matActive() && bodyHits.count(i)) add(2, s.line, s.doc, tr("Halsen eller holderen på verktøyet går inn i materialet"));
      if (s.t == 0 && d->stock && d->stock->on && (matActive() ? matHits.count(i) > 0 : rapidInStock(m, i, *d->stock))) add(2, s.line, s.doc, matActive() ? tr("Ilgang går gjennom restmaterialet") : tr("Ilgang går gjennom råemnet (bortfrest materiale regnes ikke med)"));
      if (O.stopZ && s.t == 0 && !s.ref && m.pts[s.b * 3 + 2] < O.stopZv - 1e-6) add(3, s.line, s.doc, tr("Ilgang til Z") + fmt(m.pts[s.b * 3 + 2], 3));
      if (s.t > 0 && s.t < 4 && s.len > 1e-6 && s.rate <= 0) add(4, s.line, s.doc, tr("Matebevegelse uten F eller turtall"));
    }
    std::stable_sort(rows.begin(), rows.end(), [](auto& a, auto& b) { return a.line < b.line; });
  }
  built = bk;
  ImGui::TextWrapped("%s", tr("Gjennomgang av hele simuleringen. Klikk på en rad for å gå til linjen."));
  if (const std::string st = fresh() ? solidStatus() : std::string(tr("Simuleringen er ikke ferdig ennå.")); !st.empty()) ImGui::TextColored(col4(TH.warn), "%s", st.c_str());
  if (!cur()->stock) ImGui::TextDisabled("%s", tr("Legg inn emne (Plott → Emne) for å kontrollere ilgang gjennom materialet."));
  if (!O.stopZ) ImGui::TextDisabled("%s", tr("Slå på «Ilgang under Z» under Stoppbetingelser for å kontrollere ilgang mot delen."));
  for (int k = 0; k < 6; k++) {
    std::string l = std::string(KN[k]) + " " + std::to_string(cnt[k]);
    if (k) ImGui::SameLine();
    if (ImGui::GetCursorPosX() + ImGui::CalcTextSize(l.c_str()).x + 30 > ImGui::GetContentRegionMax().x) ImGui::NewLine();
    ImGui::PushStyleColor(ImGuiCol_Button, kf == k ? TH.ch : TH.bg); ImGui::PushStyleColor(ImGuiCol_Text, kf == k ? TH.chi : (cnt[k] ? (k == 5 ? TH.warn : TH.err) : TH.mut));
    if (ImGui::Button(l.c_str())) kf = kf == k ? -1 : k;
    ImGui::PopStyleColor(2);
  }
  ImGui::BeginChild("rr", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() - 4), ImGuiChildFlags_Borders);
  if (kfs != kf) { kfs = kf; shown.clear(); for (int i = 0; i < (int)rows.size(); i++) if (kf < 0 || rows[(size_t)i].kind == kf) shown.push_back(i); }
  ImGuiListClipper clip;  // et langt program kan ha titusener av rader
  clip.Begin((int)shown.size());
  while (clip.Step()) for (int q = clip.DisplayStart; q < clip.DisplayEnd; q++) {
    const R r = rows[(size_t)shown[(size_t)q]];
    Document* dd = nullptr; for (auto& x : docs) if (x->id == r.doc) dd = x.get();
    const std::string text = r.msg + (dd && dd != cur() ? " (" + dd->name + ")" : "");  // linjen ligger i et annet åpent program
    ImGui::PushID(shown[(size_t)q]);
    ImGui::PushStyleColor(ImGuiCol_Text, r.kind == 5 ? TH.warn : TH.err);
    std::string l = tr("linje ") + std::to_string(r.line + 1);
    bool c = ImGui::Selectable(l.c_str(), false, ImGuiSelectableFlags_SpanAllColumns);
    const bool hov = ImGui::IsItemHovered();
    ImGui::PopStyleColor();
    ImGui::SameLine(110 * scale); ImGui::TextDisabled("%s", KN[r.kind]);
    ImGui::SameLine(300 * scale); ImGui::TextUnformatted(text.c_str());
    if (hov && ImGui::GetItemRectMax().x > ImGui::GetWindowPos().x + ImGui::GetWindowWidth()) { ImGui::BeginTooltip(); ImGui::PushTextWrapPos(460 * scale); ImGui::TextUnformatted(text.c_str()); ImGui::PopTextWrapPos(); ImGui::EndTooltip(); }
    if (c) gotoLine(r.line, dd);
    ImGui::PopID();
  }
  if (shown.empty() && fresh()) ImGui::TextDisabled("%s", tr("Ingenting å melde."));
  ImGui::EndChild();
  if (ImGui::Button(tr("Lukk")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
  ImGui::EndPopup();
}

/* ---------- NC-assistent ---------- */
void App::assistDlg() {
  bool open = dlgState.value("_o", true);
  dlgState["_o"] = false;
  if (!beginModal(tr("NC-assistent"), open, 720 * scale)) return;
  auto close = [&] { ImGui::CloseCurrentPopup(); dlg.clear(); };
  Document* d = cur();
  int line = std::max(0, std::min(dlgState.value("line", ed().cur.line), (int)d->text.lines.size() - 1));
  struct WItem { std::string L, v, v0; bool del = false; int s = -1, e = -1, vs = -1; };
  static std::vector<WItem> ws; static int wLine = -1; static long long wVer = -1; static std::string addL = "X", addV;
  const std::string& text = d->text.lines[line];
  auto bp = parse(text);
  const Block& b = *bp;
  if (wLine != line || wVer != d->text.ver || open) {
    wLine = line; wVer = d->text.ver; ws.clear(); addV.clear();
    for (auto& w : b.st.words) {
      WItem it;
      int k = w.s;
      if (w.comma) { while (k < (int)text.size() && text[k] != ',') k++; k++; }
      while (k < (int)text.size() && up(text[k]) != w.L) k++;
      it.L = std::string(w.comma ? "," : "") + w.L; it.s = w.s; it.e = w.e; it.vs = k + 1;
      it.v = it.v0 = text.substr(k + 1, std::max(0, w.e - k - 1));
      ws.push_back(it);
    }
  }
  ImGui::PushFont(fMono, 0);
  ImGui::TextWrapped(tr("Linje %d:  %s"), line + 1, text.c_str());
  ImGui::PopFont();
  bool macro = !b.st.asg.empty() || b.ifE >= 0 || b.whileE >= 0 || b.st.go.has || b.endN >= 0 || b.hasOut;
  if (macro) ImGui::TextColored(col4(TH.warn), "%s", tr("Linjen har makrouttrykk. Bare adressene kan endres her."));
  if (b.err()) ImGui::TextColored(col4(TH.err), "%s", b.err()->msg.c_str());
  // forklaring av G- og M-koder i blokken
  for (auto& w : ws) {
    if ((w.L == "G" || w.L == "M") && !w.v.empty()) {
      double v = parseNum(w.v);
      if (isNil(v)) continue;
      auto e = lang::code(w.L + jsNum(w.L == "G" ? g10(v) / 10.0 : v), d->ctl);
      if (e) { ImGui::PushFont(fUiB, 0); ImGui::TextUnformatted(((*e)[0].get<std::string>() + "  " + (*e)[1].get<std::string>()).c_str()); ImGui::PopFont(); if (!(*e)[2].get<std::string>().empty()) { ImGui::PushTextWrapPos(0); ImGui::TextDisabled("%s", (*e)[2].get<std::string>().c_str()); ImGui::PopTextWrapPos(); } }
    }
  }
  ImGui::Separator();
  if (ImGui::BeginTable("aw", 4, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
    ImGui::TableSetupColumn(tr("Adresse"), ImGuiTableColumnFlags_WidthFixed, 70 * scale);
    ImGui::TableSetupColumn(tr("Verdi"), ImGuiTableColumnFlags_WidthFixed, 150 * scale);
    ImGui::TableSetupColumn(tr("Betydning"), ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 30 * scale);
    ImGui::TableHeadersRow();
    for (size_t i = 0; i < ws.size(); i++) {
      auto& w = ws[i];
      if (w.del) continue;
      ImGui::TableNextRow();
      ImGui::PushID((int)i);
      ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::PushFont(fMono, 0); ImGui::TextUnformatted(w.L.c_str()); ImGui::PopFont();
      ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); ImGui::PushFont(fMono, 0); ImGui::InputText("##v", &w.v); ImGui::PopFont();
      ImGui::TableNextColumn();
      std::string desc;
      char L = w.L.back();
      if ((L == 'G' || L == 'M') && w.L.size() == 1) { double v = parseNum(w.v); if (!isNil(v)) { auto e = lang::code(std::string(1, L) + jsNum(L == 'G' ? g10(v) / 10.0 : v), d->ctl); if (e) desc = (*e)[1].get<std::string>(); } }
      if (desc.empty()) desc = w.L.size() > 1 ? (L == 'C' ? tr("Fas i hjørnet") : L == 'R' ? tr("Radius i hjørnet") : "") : lang::adr(L);
      ImGui::AlignTextToFramePadding(); ImGui::TextWrapped("%s", desc.c_str());
      ImGui::TableNextColumn();
      if (ImGui::SmallButton("×")) w.del = true;
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Fjern adressen"));
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
  // legg til adresse
  ImGui::TextDisabled("%s", tr("Legg til"));
  ImGui::SameLine();
  ImGui::SetNextItemWidth(60 * scale);
  if (ImGui::BeginCombo("##aL", addL.c_str())) { for (const char* c = "GXYZUVWABCIJKRFSTMHDPQLE"; *c; c++) if (ImGui::Selectable((std::string(1, *c) + "  " + lang::adr(*c)).c_str(), addL[0] == *c)) addL = std::string(1, *c); ImGui::EndCombo(); }
  ImGui::SameLine(); ImGui::SetNextItemWidth(120 * scale);
  ImGui::InputTextWithHint("##aV", tr("verdi"), &addV);
  ImGui::SameLine();
  if (ImGui::Button(tr("Legg til")) && !trim(addV).empty()) { WItem it; it.L = addL; it.v = trim(addV); ws.push_back(it); addV.clear(); }
  ImGui::Separator();
  // Bare ord som er endret, fjernet eller lagt til. Er ingenting gjort, blir linjen stående tegn for tegn. Verdien i «Legg til»
  // er med også når knappen ikke er trykket
  auto clean = [](const std::string& v) {  // desimalkomma blir punktum, som i de andre skjemaene
    std::string s = trim(v);
    if (std::count(s.begin(), s.end(), ',') == 1 && s.find_first_not_of("+-,0123456789") == std::string::npos) std::replace(s.begin(), s.end(), ',', '.');
    return s;
  };
  auto build = [&]() {
    std::string t = text;
    std::vector<WItem*> ex;
    for (auto& w : ws) if (w.s >= 0) ex.push_back(&w);
    std::sort(ex.begin(), ex.end(), [](WItem* a, WItem* b) { return a->s > b->s; });
    for (WItem* w : ex) {
      if (w->del) { int e = w->e; while (e < (int)t.size() && t[e] == ' ') e++; t.erase(w->s, e - w->s); }
      else if (w->v != w->v0) t.replace(w->vs, w->e - w->vs, clean(w->v));
    }
    std::string add;
    for (auto& w : ws) if (w.s < 0 && !w.del) add += (add.empty() ? "" : " ") + w.L + clean(w.v);
    if (!trim(addV).empty()) add += (add.empty() ? "" : " ") + addL + clean(addV);
    if (!add.empty()) {
      Strip s = strip(t);
      size_t end = trimEnd(s.code).size();
      bool sp = end > 0 && t[end - 1] != ' ';
      t.insert(end, (sp ? " " : "") + add + (end < t.size() && t[end] != ' ' ? " " : ""));
    }
    return t == text ? t : trimEnd(t);
  };
  std::string res = build();
  ImGui::TextDisabled("%s", tr("Resultat"));
  ImGui::PushFont(fMono, 0); ImGui::TextWrapped("%s", res.c_str()); ImGui::PopFont();
  auto apply = [&] {
    if (res == text) return;
    auto& e = ed();
    e.anchor = {line, 0}; e.cur = {line, (int)text.size()};
    e.insert(res);
    changed(d);
  };
  if (ImGui::Button(tr("Forrige linje"))) { apply(); dlgState["line"] = std::max(0, line - 1); ed().setCursor({std::max(0, line - 1), 0}); }
  ImGui::SameLine();
  if (ImGui::Button(tr("Neste linje"))) { apply(); int n = std::min((int)d->text.lines.size() - 1, line + 1); dlgState["line"] = n; ed().setCursor({n, 0}); }
  ImGui::SameLine();
  if (ImGui::Button(tr("Syklusveiviser"))) { close(); cycleDlg(); ImGui::EndPopup(); return; }
  ImGui::SameLine(ImGui::GetContentRegionMax().x - 170 * scale);
  if (ImGui::Button(tr("Avbryt")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
  ImGui::SameLine();
  ImGui::PushStyleColor(ImGuiCol_Button, TH.ch); ImGui::PushStyleColor(ImGuiCol_Text, TH.chi); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, TH.chh);
  if (ImGui::Button(tr("Bruk"))) { apply(); close(); }
  ImGui::PopStyleColor(3);
  ImGui::EndPopup();
}

/* ---------- Oppsettark ---------- */
namespace {
std::string esc(const std::string& s) { std::string o; for (char c : s) { if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '&') o += "&amp;"; else if (c == '"') o += "&quot;"; else o += c; } return o; }
std::string b64(const std::string& in) {
  static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string o; uint32_t v = 0; int b = -6;
  o.reserve(in.size() * 4 / 3 + 4);
  for (unsigned char c : in) { v = ((v << 8) | c) & 0xFFFFFFu; b += 8; while (b >= 0) { o += T[(v >> b) & 63]; b -= 6; } }
  if (b > -6) o += T[((v << 8) >> (b + 8)) & 63];
  while (o.size() % 4) o += '=';
  return o;
}
struct SheetRow { std::string T, desc, S, F, z, tid, at; int line = 0, doc = 0; };  // at: linjen, med filnavnet når den er i en annen fil
// Det som er kjørt i underprogrammer som ligger i andre åpne filer. Oppføringene i analysen gjelder bare programmet som vises
const std::vector<std::pair<int, Item>>& otherItems(App& a) {
  static long long gen = -1;
  static std::vector<std::pair<int, Item>> r;
  if (gen == a.sim->gen) return r;
  gen = a.sim->gen; r.clear();
  auto& m = *a.sim->m;
  std::map<int, std::set<int>> run;
  for (size_t i = 0; i < m.tl.size(); i++) if (m.td[i] != a.sim->docId) run[m.td[i]].insert(m.tl[i]);
  if (run.empty()) return r;
  std::vector<const nc::Doc*> all;
  for (auto& x : a.sim->snap) all.push_back(x.get());
  for (auto* x : all) if (auto l = run.find(x->id); l != run.end()) for (auto& i : analyze(*x, all).items) if (l->second.count(i.line)) r.push_back({x->id, i});
  return r;
}
std::vector<SheetRow> sheetRows(App& a) {
  std::vector<SheetRow> r;
  if (!a.fresh()) return r;
  auto& m = *a.sim->m;
  std::map<int, std::map<int, ToolSum>> sum;
  auto add = [&](int doc, const Item& i) {
    if (i.k != "tool") return;
    SheetRow s;
    s.T = i.title; s.desc = subText(i); s.line = i.line; s.doc = doc; s.at = std::to_string(i.line + 1);
    if (doc != a.cur()->id) for (auto& x : a.docs) if (x->id == doc) s.at += " (" + x->name + ")";
    s.S = isNil(i.S) ? "" : fmt(i.S); s.F = isNil(i.F) ? "" : fmt(i.F);
    if (!sum.count(doc)) sum[doc] = toolSums(m, doc);
    if (const auto q = sum[doc].find(i.line); q != sum[doc].end()) { s.tid = dur(q->second.t); if (q->second.zmin < 1e299) s.z = fmt(q->second.zmin, 3); }
    r.push_back(s);
  };
  for (auto& i : a.sim->ana->items) add(a.cur()->id, i);
  for (auto& [doc, i] : otherItems(a)) add(doc, i);
  return r;
}
}  // namespace

bool App::writeSheet(const std::string& path, const std::string& png) {
  Document* d = cur();
  auto& m = *sim->m;
  auto rows = sheetRows(*this);
  std::string img;
  std::string raw;
  if (!png.empty() && files::read(png, raw)) img = "data:image/png;base64," + b64(raw);
  std::set<std::string> wcs;
  for (auto& i : sim->ana->items) if (i.k == "wcs") wcs.insert(i.title);
  for (auto& [doc, i] : otherItems(*this)) if (i.k == "wcs") wcs.insert(i.title);
  std::time_t now = std::time(nullptr);
  char date[64];
  std::strftime(date, sizeof date, tr("%d.%m.%Y %H:%M"), std::localtime(&now));
  std::string st = "–";
  if (d->stock) { auto& s = *d->stock; st = s.cyl ? tr("Sylinder ø") + fmt(s.d) + (s.id > 0 ? " / ø" + fmt(s.id) : "") + " × " + fmt(s.l) + tr(", forkant Z") + fmt(s.z) : tr("Blokk X ") + fmt(s.x0) + "–" + fmt(s.x1) + ", Y " + fmt(s.y0) + "–" + fmt(s.y1) + ", Z " + fmt(s.z0) + "–" + fmt(s.z1); }
  std::string title = startTitle();
  std::string h = R"(<!DOCTYPE html>)" + std::string(i18n::en ? "<html lang=\"en\">" : "<html lang=\"no\">") + R"(<head><meta charset="utf-8"><title>)" + tr("Oppsettark") + " " + esc(d->name) + R"(</title><style>
body{font:13px/1.45 "Segoe UI",Arial,sans-serif;color:#1a1f24;margin:24px}h1{font-size:22px;margin:0 0 2px}h2{font-size:15px;margin:22px 0 6px;border-bottom:2px solid #1f5fae;padding-bottom:3px}
.sub{color:#5a6570;margin-bottom:14px}.grid{display:grid;grid-template-columns:repeat(4,1fr);gap:8px 18px}.k{color:#5a6570;font-size:11px;text-transform:uppercase;letter-spacing:.04em}.v{font-weight:600}
table{border-collapse:collapse;width:100%}th,td{border:1px solid #c9d0d8;padding:5px 7px;text-align:left;vertical-align:top}th{background:#eef2f7;font-size:12px}td.n{text-align:right;font-variant-numeric:tabular-nums}
.ok{width:28px}img{max-width:100%;border:1px solid #c9d0d8;margin-top:6px}.foot{margin-top:24px;color:#8a949e;font-size:11px}@media print{body{margin:10mm}h2{break-after:avoid}tr{break-inside:avoid}}
</style></head><body>)";
  h += "<h1>" + esc(d->name) + "</h1><div class=sub>" + esc(title) + "</div><div class=grid>";
  auto kv = [&](const std::string& k, const std::string& v) { h += "<div><div class=k>" + esc(k) + "</div><div class=v>" + esc(v) + "</div></div>"; };
  kv(tr("Maskin"), ctlName(d->ctl)); kv(tr("Beregnet tid"), dur(m.time)); kv(trc("Verktøy|flere", "Verktøy"), std::to_string(rows.size())); kv(tr("Dato"), date);
  kv(tr("Emne"), st); kv(trc("Nullpunkt|flere", "Nullpunkt"), wcs.empty() ? "–" : join(std::vector<std::string>(wcs.begin(), wcs.end()), ", ")); kv(tr("Linjer"), std::to_string(d->text.lines.size())); kv(tr("Fil"), d->path.empty() ? d->name : d->path);
  loadJobs();
  if (jobs.contains(jobKey(d)) && jobs[jobKey(d)].is_object()) {
    const char* JN[7][2] = {{"kunde", tr("Kunde")}, {"tegning", tr("Tegning")}, {"rev", tr("Revisjon")}, {"ordre", tr("Ordre / jobb")}, {"antall", tr("Antall")}, {"materiale", tr("Materiale")}, {"programmerer", tr("Programmerer")}};
    auto& J = jobs[jobKey(d)];
    for (auto& f : JN) if (J.contains(f[0]) && J[f[0]].is_string()) kv(f[1], J[f[0]].get<std::string>());
    if (J.contains("merknad") && J["merknad"].is_string()) { h += "</div><div class=sub style='margin-top:10px'><b>" + std::string(tr("Merknad")) + ":</b> " + esc(J["merknad"].get<std::string>()) + "</div><div class=grid>"; }
  }
  auto heads = [&](const char* title, std::initializer_list<const char*> cols) { h += std::string("<h2>") + title + "</h2><table><tr>"; for (auto c : cols) h += std::string(c == cols.begin()[0] && !std::strcmp(c, "✓") ? "<th class=ok>" : "<th>") + c + "</th>"; h += "</tr>"; };
  h += "</div>"; heads(trc("Verktøy|flere", "Verktøy"), {"✓", tr("Verktøy"), tr("Beskrivelse"), "S", "F", "Min Z", tr("Tid"), tr("Linje")});
  for (auto& r : rows) h += "<tr><td></td><td><b>" + esc(r.T) + "</b></td><td>" + esc(r.desc) + "</td><td class=n>" + esc(r.S) + "</td><td class=n>" + esc(r.F) + "</td><td class=n>" + esc(r.z) + "</td><td class=n>" + esc(r.tid) + "</td><td class=n>" + esc(r.at) + "</td></tr>";
  h += "</table>";
  heads(tr("Tid"), {tr("Del"), tr("Tid")});
  auto row = [&](const char* n, double t) { if (t > 0) h += std::string("<tr><td>") + n + "</td><td class=n>" + esc(dur(t)) + "</td></tr>"; };
  row(tr("Mating"), m.tsum.cut); row(tr("Ilgang"), m.tsum.rapid); row(tr("Gjenging"), m.tsum.thread);
  for (int k = 0; k < TK_N; k++) row(tr(TIME_KIND_NAMES[k]), m.tsum.kind[k]);
  h += "</table>";
  if (!img.empty()) h += std::string("<h2>") + tr("Bane") + "</h2><img src=\"" + img + "\">";
  h += std::string("<h2>") + tr("Merknader") + "</h2><div style=\"border:1px solid #c9d0d8;height:90px\"></div><div class=foot>" + tr("Laget med ChipHappens ") + std::string(date) + "</div></body></html>";
  std::string err;
  if (!files::writeAtomic(path, h, &err)) { msg(tr("Lagring feilet: ") + err, 9); return false; }
  return true;
}

// Verktøylisten som CSV
void App::writeTools(const std::string& path) {
  // kommentaren kan ha semikolon, og da må feltet i anførselstegn
  auto q = [](const std::string& t) { if (t.find_first_of(";\"\r\n") == std::string::npos) return t; std::string o = "\""; for (char c : t) { if (c == '"') o += '"'; o += c; } return o + "\""; };
  std::string o = tr("Verktøy;Beskrivelse;S;F;Min Z;Tid;Linje\r\n"), err;
  for (auto& r : sheetRows(*this)) o += q(r.T) + ";" + q(r.desc) + ";" + r.S + ";" + r.F + ";" + r.z + ";" + r.tid + ";" + q(r.at) + "\r\n";
  msg(files::writeAtomic(path, "\xEF\xBB\xBF" + o, &err) ? tr("Verktøylisten er lagret") : tr("Lagring feilet: ") + err);
}

// Bildet tas etter at vinduet er tegnet, så arket skrives når svaret kommer. Kan plottet ikke tas bilde av, blir arket uten
void App::saveSheet(const std::string& path) {
  const std::string png = cfgDir + "/oppsett-plott.png";
  const int id = cur()->id;
  plot.savePng(png, [this, path, png, id](bool ok) {
    if (!fresh() || cur()->id != id) { msg(tr("Oppsettarket ble ikke lagret: simuleringen er ikke ferdig ennå."), 9); return; }
    if (!writeSheet(path, ok ? png : "")) return;
    if (testScript.empty()) openExternal(path);
    msg(tr("Oppsettarket er lagret: ") + files::baseName(path) + (ok ? "" : tr(", uten bilde av plottet. Slå på Plott under Vis for å få det med.")), ok ? 5 : 10);
  });
}
void App::savePlot(const std::string& path) {
  if (!O.plot) { msg(tr("Plottet er skjult. Slå det på under Vis først."), 8); return; }
  plot.savePng(path, [this](bool ok) { msg(ok ? tr("Bildet er lagret") : tr("Bildet kunne ikke lagres"), ok ? 5 : 10); });
}

void App::sheetDlg() {
  bool open = dlgState.value("_o", true);
  dlgState["_o"] = false;
  if (!beginModal(tr("Oppsettark"), open, 860 * scale, 560 * scale)) return;
  auto close = [&] { ImGui::CloseCurrentPopup(); dlg.clear(); };
  if (!fresh()) { ImGui::TextUnformatted(tr("Simuleringen er ikke ferdig.")); if (ImGui::Button(tr("Lukk"))) close(); ImGui::EndPopup(); return; }
  auto rows = sheetRows(*this);
  Document* d = cur();
  ImGui::PushFont(fUiB, 0); ImGui::Text(tr("%s  –  %s  –  ca. %s"), d->name.c_str(), ctlName(d->ctl).c_str(), dur(sim->m->time).c_str()); ImGui::PopFont();
  ImGui::PushTextWrapPos(0);
  ImGui::TextDisabled("%s", tr("Oppsettarket lagres som en nettside med verktøyliste, nullpunkter, emne, tider og bilde av plottet. Åpne den i nettleseren for å skrive ut."));
  ImGui::PopTextWrapPos();
  ImGui::BeginChild("st", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() - 6), ImGuiChildFlags_Borders);
  if (ImGui::BeginTable("sr", 7, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerV)) {
    for (auto c : {tr("Verktøy"), tr("Beskrivelse"), "S", "F", tr("Min Z"), tr("Tid"), tr("Linje")}) ImGui::TableSetupColumn(c);
    ImGui::TableHeadersRow();
    for (size_t i = 0; i < rows.size(); i++) {
      auto& r = rows[i];
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::PushID((int)i);
      if (ImGui::Selectable(r.T.c_str(), false, ImGuiSelectableFlags_SpanAllColumns)) { Document* dd = nullptr; for (auto& x : docs) if (x->id == r.doc) dd = x.get(); close(); gotoLine(r.line, dd); }
      ImGui::PopID();
      ImGui::TableNextColumn(); ImGui::TextUnformatted(r.desc.c_str());
      ImGui::TableNextColumn(); ImGui::TextUnformatted(r.S.c_str());
      ImGui::TableNextColumn(); ImGui::TextUnformatted(r.F.c_str());
      ImGui::TableNextColumn(); ImGui::TextUnformatted(r.z.c_str());
      ImGui::TableNextColumn(); ImGui::TextUnformatted(r.tid.c_str());
      ImGui::TableNextColumn(); ImGui::TextUnformatted(r.at.c_str());
    }
    ImGui::EndTable();
  }
  ImGui::EndChild();
  ImGui::PushStyleColor(ImGuiCol_Button, TH.ch); ImGui::PushStyleColor(ImGuiCol_Text, TH.chi); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, TH.chh);
  bool html = ImGui::Button(tr("Lagre og åpne oppsettark …"));
  ImGui::PopStyleColor(3);
  if (html) {
    std::string base = d->name.substr(0, d->name.rfind('.'));
    std::string p = pfd::save_file(tr("Lagre oppsettark"), (d->path.empty() ? "" : files::dirName(d->path) + "/") + base + tr("-oppsett.html"), {tr("Nettside"), "*.html"}, pfd::opt::none).result();
    if (!p.empty()) { saveSheet(p); close(); }
  }
  ImGui::SameLine();
  if (ImGui::Button(tr("Lagre verktøyliste som CSV …"))) {
    std::string p = pfd::save_file(tr("Lagre verktøyliste"), d->name + tr("-verktoy.csv"), {"CSV", "*.csv"}).result();
    if (!p.empty()) writeTools(p);
  }
  ImGui::SameLine(ImGui::GetContentRegionMax().x - 60 * scale);
  if (ImGui::Button(tr("Lukk")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
  ImGui::EndPopup();
}

void App::openExternal(const std::string& path) {
#ifdef _WIN32
  int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
  std::wstring w(n, 0);
  MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &w[0], n);
  ShellExecuteW(nullptr, L"open", w.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
  std::string q = "'";
  for (char c : path) { if (c == '\'') q += "'\\''"; else q += c; }
  q += "'";
  std::string cmd = "xdg-open " + q + " >/dev/null 2>&1 &";
  if (std::system(cmd.c_str()) != 0) msg(tr("Åpne filen selv: ") + path, 9);
#endif
}

/* ---------- Tidslinje for to kanaler ---------- */
void App::timelineDlg() {
  bool open = dlgState.value("_o", true);
  dlgState["_o"] = false;
  static Timeline tl; static bool ok = false; static std::string msgT; static std::shared_ptr<Machine> other; static std::vector<std::unique_ptr<nc::Doc>> snap;
  static double zoom = 1, pan = 0; static bool need = false;
  if (open) { ok = false; need = true; msgT = tr("Simuleringen er ikke ferdig ennå."); zoom = 1; pan = 0; }
  if (need && fresh()) {
    need = false;
    if (sim->m->twoHeads) {
      tl = timeline(sim->m.get(), 1, sim->m.get(), 2);
      tl.lane[0].name = tr("Øvre (G109 L1)"); tl.lane[1].name = tr("Nedre (G109 L2)");
      ok = true;
    } else if (O.split && panes[0].d != panes[1].d) {
      Document* o = panes[1 - act].d;
      snap.clear();
      std::vector<const nc::Doc*> dp;
      for (auto& x : docs) { snap.push_back(std::make_unique<nc::Doc>(engineDoc(*x))); dp.push_back(snap.back().get()); }
      other = std::make_shared<Machine>(dp, o->id, simOpt(*o));
      other->run(); other->finish();
      tl = timeline(sim->m.get(), 1, other.get(), 1);
      tl.lane[0].name = cur()->name; tl.lane[1].name = o->name;
      ok = true;
    } else msgT = tr("Programmet har bare én kanal. For to revolvere på Integrex brukes G109 L1/L2 i samme program. For to kanaler på NTX: vis kanal 2 i den andre ruten (Delt vindu) og åpne tidslinjen igjen.");
  }
  if (!beginModal(tr("Tidslinje for kanaler"), open, 1200 * scale)) return;
  auto close = [&] { ImGui::CloseCurrentPopup(); dlg.clear(); };
  if (!ok) { ImGui::PushTextWrapPos(std::min(600 * scale, ImGui::GetContentRegionMax().x)); ImGui::TextUnformatted(msgT.c_str()); ImGui::PopTextWrapPos(); if (ImGui::Button(tr("Lukk")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close(); ImGui::EndPopup(); return; }
  double sum = tl.lane[0].busy + tl.lane[1].busy;
  ImGui::PushFont(fUiB, 0); ImGui::Text(tr("Total tid: %s"), dur(tl.total).c_str()); ImGui::PopFont();
  ImGui::SameLine(); ImGui::TextDisabled(tr("  (etter hverandre ville tatt %s, samtidig sparer %s)"), dur(sum).c_str(), dur(std::max(0.0, sum - tl.total)).c_str());
  for (auto& w : tl.warn) ImGui::TextColored(col4(TH.err), "%s", w.c_str());
  // tegning
  float W = ImGui::GetContentRegionAvail().x, laneH = 40 * scale, top = 26 * scale;
  ImVec2 o = ImGui::GetCursorScreenPos();
  float H = top + laneH * 2 + 20 * scale;
  const bool click = ImGui::InvisibleButton("tl", ImVec2(W, H)) && ImGui::GetIO().MouseDragMaxDistanceSqr[0] < 16;  // ellers ble det dratt
  bool hov = ImGui::IsItemHovered();
  ImGuiIO& io = ImGui::GetIO();
  float labW = 150 * scale, x0 = o.x + labW, cw = W - labW - 6;
  double span = std::max(1e-6, tl.total) / zoom;
  if (hov && io.MouseWheel != 0) { double at = pan + (io.MousePos.x - x0) / cw * span; zoom = std::max(1.0, std::min(500.0, zoom * std::pow(1.25, io.MouseWheel))); span = tl.total / zoom; pan = at - (io.MousePos.x - x0) / cw * span; }
  if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0)) pan -= io.MouseDelta.x / cw * span;
  pan = std::max(0.0, std::min(pan, tl.total - span));
  auto X = [&](double t) { return (float)(x0 + (t - pan) / span * cw); };
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->PushClipRect(o, ImVec2(o.x + W, o.y + H), true);
  // tidsakse
  double raw = span / 8 * 60, st = 1;
  for (double c : {1.0, 2.0, 5.0, 10.0, 15.0, 30.0, 60.0, 120.0, 300.0, 600.0, 900.0, 1800.0, 3600.0}) if (c >= raw) { st = c; break; } else st = c;
  for (long long ks = (long long)std::ceil(pan * 60 / st), n = 0; ks * st <= (pan + span) * 60 && n < 200; ks++, n++) {
    double s = ks * st;
    float x = X(s / 60);
    dl->AddLine(ImVec2(x, o.y + top - 4), ImVec2(x, o.y + top + laneH * 2), TH.ln);
    char b[32]; int si = (int)std::llround(s);
    if (si >= 3600) std::snprintf(b, 32, "%d:%02d:%02d", si / 3600, si / 60 % 60, si % 60); else std::snprintf(b, 32, "%d:%02d", si / 60, si % 60);
    dl->AddText(ImVec2(x + 3, o.y + 4), TH.mut, b);
  }
  const TLSeg* hit = nullptr;
  for (int k = 0; k < 2; k++) {
    float y = o.y + top + k * laneH;
    dl->AddText(ImVec2(o.x + 4, y + laneH / 2 - 9), TH.ink, tl.lane[k].name.c_str());
    dl->AddRectFilled(ImVec2(x0, y + 4), ImVec2(o.x + W - 6, y + laneH - 4), TH.pn);
    for (auto& s : tl.lane[k].segs) {
      float a = X(s.t0), b = X(s.t1);
      if (b < x0 || a > o.x + W) continue;
      a = std::max(a, x0); b = std::min(b, o.x + W);
      if (s.kind == 2) { dl->AddLine(ImVec2(a, y + 2), ImVec2(a, y + laneH - 2), TH.ink, 1.5f); continue; }
      ImU32 c = s.kind == 1 ? (TH.dark ? IM_COL32(90, 90, 90, 255) : IM_COL32(200, 200, 200, 255)) : toolColor(s.T);
      dl->AddRectFilled(ImVec2(a, y + 6), ImVec2(std::max(a + 1, b), y + laneH - 6), c);
      if (s.kind == 1) for (float hx = a; hx < b; hx += 7) dl->AddLine(ImVec2(hx, y + laneH - 6), ImVec2(std::min(b, hx + 6), y + 6), TH.bg);
      if (b - a > 34 && s.kind == 0) dl->AddText(ImVec2(a + 3, y + laneH / 2 - 8), IM_COL32_WHITE, ("T" + fmt(s.T)).c_str());
      if (hov && io.MousePos.x >= a && io.MousePos.x < std::max(a + 2, b) && io.MousePos.y >= y && io.MousePos.y < y + laneH) hit = &s;
    }
  }
  dl->PopClipRect();
  if (hit) {
    ImGui::BeginTooltip();
    if (hit->kind == 1) ImGui::Text(tr("Venter %s på %s"), dur(hit->t1 - hit->t0).c_str(), hit->code.c_str());
    else ImGui::Text(tr("T%s fra linje %d: %s"), fmt(hit->T).c_str(), hit->line + 1, dur(hit->t1 - hit->t0).c_str());
    ImGui::TextDisabled(tr("Start %s"), dur(hit->t0).c_str());
    ImGui::EndTooltip();
    if (click) {
      Document* dd = nullptr; for (auto& x : docs) if (x->id == hit->doc) dd = x.get();  // verktøyet kan være hentet i et underprogram i en annen fil
      int ln = hit->line;
      close(); ImGui::EndPopup(); gotoLine(ln, dd); return;
    }
  }
  ImGui::TextDisabled("%s", tr("Hjul: zoom. Dra: flytt. Klikk på en blokk for å gå til linjen."));
  if (ImGui::BeginTable("tls", 4, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_RowBg)) {
    for (auto c : {tr("Kanal"), tr("I arbeid"), tr("Venter"), tr("Ferdig etter")}) ImGui::TableSetupColumn(c);
    ImGui::TableHeadersRow();
    for (int k = 0; k < 2; k++) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn(); ImGui::TextUnformatted(tl.lane[k].name.c_str());
      ImGui::TableNextColumn(); ImGui::TextUnformatted(dur(tl.lane[k].busy).c_str());
      ImGui::TableNextColumn(); ImGui::TextUnformatted(dur(tl.lane[k].idle).c_str());
      ImGui::TableNextColumn(); ImGui::TextUnformatted(dur(tl.lane[k].end).c_str());
    }
    ImGui::EndTable();
  }
  int bott = tl.lane[0].end > tl.lane[1].end + 1e-9 ? 0 : tl.lane[1].end > tl.lane[0].end + 1e-9 ? 1 : -1;
  if (bott >= 0) ImGui::TextWrapped(tr("Flaskehals: %s. Den andre kanalen venter totalt %s."), tl.lane[bott].name.c_str(), dur(tl.lane[1 - bott].idle).c_str());
  if (ImGui::Button(tr("Lukk")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
  ImGui::EndPopup();
}

/* ---------- Overføring ---------- */
void App::fetchFrom(int i) {
  if (i < 0 || i >= (int)O.dests.size()) return;
  auto r = pfd::open_file(tr("Åpne fra ") + O.dests[i].name, O.dests[i].dir + "/", {tr("Alle filer"), "*"}, pfd::opt::multiselect).result();
  if (!r.empty()) openFiles(r);
}

// Finnes filen eller mappen? Spørres i bakgrunnen, for en nettverksmappe som ikke svarer, kan bruke et halvt minutt
namespace {
struct DiskStat { std::mutex mu; bool busy = false, known = false, exists = false; int64_t mt = -1; double when = -1e9; };
struct DiskAns { bool known, exists; int64_t mt; };
DiskAns diskStat(const std::string& path) {
  static std::map<std::string, std::shared_ptr<DiskStat>> all;
  if (path.empty()) return {true, false, -1};
  if (all.size() > 60) all.clear();
  auto& p = all[path];
  if (!p) p = std::make_shared<DiskStat>();
  auto s = p;
  std::lock_guard<std::mutex> g(s->mu);
  if (!s->busy && ImGui::GetTime() - s->when > 2) {
    s->busy = true; s->when = ImGui::GetTime();
    bg::start("disk", [s, path] {
      const bool e = files::exists(path); const int64_t t = e ? files::mtime(path) : -1;
      std::lock_guard<std::mutex> h(s->mu);
      s->exists = e; s->mt = t; s->known = true; s->busy = false;
    }, [s](const char*) { std::lock_guard<std::mutex> h(s->mu); s->busy = false; });
  }
  return {s->known, s->exists, s->mt};
}
}  // namespace
void App::destDlg() {
  bool open = dlgState.value("_o", true);
  dlgState["_o"] = false;
  static std::vector<Dest> L;
  if (open) L = O.dests;
  if (!beginModal(tr("Maskinmapper"), open, 760 * scale, 520 * scale)) return;
  auto close = [&] { ImGui::CloseCurrentPopup(); dlg.clear(); };
  ImGui::TextWrapped("%s", tr("Hver maskin har en mappe som programmene kopieres til: en nettverksdeling (f.eks. \\\\MAZAK1\\PROGRAM eller /mnt/mazak1) eller en minnepinne."));
  ImGui::BeginChild("dl", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() - 6), ImGuiChildFlags_Borders);
  int del = -1;
  for (size_t i = 0; i < L.size(); i++) {
    auto& d = L[i];
    ImGui::PushID((int)i);
    ImGui::SetNextItemWidth(220 * scale); ImGui::InputTextWithHint("##n", tr("Navn, f.eks. Integrex 1"), &d.name);
    ImGui::SameLine(); ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 140 * scale); ImGui::InputTextWithHint("##d", tr("Mappe"), &d.dir);
    ImGui::SameLine(); if (ImGui::Button(tr("Bla …"))) { auto r = pfd::select_folder(tr("Velg mappe for ") + d.name, d.dir).result(); if (!r.empty()) d.dir = r; }
    ImGui::SameLine(); if (ImGui::Button(tr("Fjern"))) del = (int)i;
    ImGui::TextDisabled("%s", tr("Filnavn")); ImGui::SameLine();
    ImGui::RadioButton(tr("Samme navn"), &d.nameMode, 0); ImGui::SameLine(); ImGui::RadioButton(tr("O-nummer"), &d.nameMode, 1);
    ImGui::SameLine(); ImGui::TextDisabled("%s", tr("  Endelse")); ImGui::SameLine(); ImGui::SetNextItemWidth(70 * scale); ImGui::InputTextWithHint("##e", tr("beholde"), &d.ext);
    ImGui::TextDisabled("%s", tr("Linjeskift")); ImGui::SameLine(); ImGui::SetNextItemWidth(110 * scale);
    const char* E[3][2] = {{"keep", tr("Som filen")}, {"crlf", "CRLF"}, {"lf", "LF"}};
    std::string ce = tr("Som filen"); for (auto& x : E) if (d.eol == x[0]) ce = x[1];
    if (ImGui::BeginCombo("##eol", ce.c_str())) { for (auto& x : E) if (ImGui::Selectable(x[1], d.eol == x[0])) d.eol = x[0]; ImGui::EndCombo(); }
    ImGui::SameLine(); ImGui::TextDisabled("%s", tr("  Tegnsett")); ImGui::SameLine(); ImGui::SetNextItemWidth(140 * scale);
    const char* C[3][2] = {{"keep", tr("Som filen")}, {"latin1", tr("ANSI (Latin-1)")}, {"utf8", "UTF-8"}};
    std::string cc = tr("Som filen"); for (auto& x : C) if (d.enc == x[0]) cc = x[1];
    if (ImGui::BeginCombo("##enc", cc.c_str())) { for (auto& x : C) if (ImGui::Selectable(x[1], d.enc == x[0])) d.enc = x[0]; ImGui::EndCombo(); }
    ImGui::SameLine(); ImGui::Checkbox(tr("Kontroller før sending"), &d.check);
    if (auto q = diskStat(d.dir); !d.dir.empty() && q.known && !q.exists) ImGui::TextColored(col4(TH.warn), "%s", tr("Mappen finnes ikke eller er ikke tilgjengelig nå."));
    ImGui::Separator();
    ImGui::PopID();
  }
  if (del >= 0) L.erase(L.begin() + del);
  if (ImGui::Button(tr("+ Legg til maskin"))) { Dest d; d.name = tr("Maskin ") + std::to_string(L.size() + 1); d.ext = ""; L.push_back(d); }
  ImGui::EndChild();
  if (ImGui::Button(tr("Avbryt")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
  ImGui::SameLine();
  ImGui::PushStyleColor(ImGuiCol_Button, TH.ch); ImGui::PushStyleColor(ImGuiCol_Text, TH.chi); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, TH.chh);
  if (ImGui::Button(tr("Lagre"))) { O.dests = L; saveSettings(); close(); msg(tr("Maskinmappene er lagret")); }
  ImGui::PopStyleColor(3);
  ImGui::EndPopup();
}

// Dialog for sending: mål, filnavn, kontroll og overskriving
void sendDialog(App& a) {
  auto& S = a.dlgState;
  bool open = S.value("_o", true);
  S["_o"] = false;
  static int di; static std::string dir, name; static bool init;
  Document* d = a.cur();
  if (open) {
    di = S.value("dest", -1);
    if (di >= (int)a.O.dests.size()) di = -1;
    dir = di >= 0 ? a.O.dests[di].dir : (d->path.empty() ? "" : files::dirName(d->path));
    init = true;
  }
  auto mkName = [&]() {
    std::string n = d->name;
    if (di >= 0) {
      auto& D = a.O.dests[di];
      const auto ix = D.nameMode == 1 ? index(a.engineDoc(*d)) : nullptr;  // ikke fra simuleringen: den kan være av programmet som var åpent før
      if (ix && !ix->progs.empty() && ix->progs[0].o.has && !ix->progs[0].o.str) n = "O" + pad4(ix->progs[0].o.n);
      else n = n.substr(0, n.rfind('.') == std::string::npos ? n.size() : n.rfind('.'));
      std::string e = D.ext.empty() ? (d->name.rfind('.') != std::string::npos ? d->name.substr(d->name.rfind('.')) : "") : (D.ext[0] == '.' ? D.ext : "." + D.ext);
      n += e;
    }
    return n;
  };
  if (init) { name = mkName(); init = false; }
  if (!beginModal(tr("Send til maskin"), open, 640 * a.scale)) return;
  auto close = [&] { ImGui::CloseCurrentPopup(); a.dlg.clear(); };
  ImGui::TextDisabled("%s", tr("Program")); ImGui::SameLine(110 * a.scale); ImGui::TextUnformatted(d->name.c_str());
  ImGui::TextDisabled("%s", tr("Til")); ImGui::SameLine(110 * a.scale);
  ImGui::SetNextItemWidth(-1);
  std::string cur = di >= 0 ? a.O.dests[di].name : tr("Valgt mappe eller minnepinne");
  if (ImGui::BeginCombo("##to", cur.c_str())) {
    for (size_t i = 0; i < a.O.dests.size(); i++) if (ImGui::Selectable((a.O.dests[i].name + "   " + a.O.dests[i].dir).c_str(), di == (int)i)) { di = (int)i; dir = a.O.dests[i].dir; name = mkName(); }
    if (ImGui::Selectable(tr("Valgt mappe eller minnepinne"), di < 0)) { di = -1; name = d->name; }
    ImGui::EndCombo();
  }
  ImGui::TextDisabled("%s", tr("Mappe")); ImGui::SameLine(110 * a.scale);
  ImGui::SetNextItemWidth(-80 * a.scale); ImGui::InputText("##dir", &dir);
  ImGui::SameLine(); if (ImGui::Button(tr("Bla …"))) { auto r = pfd::select_folder(tr("Velg mappe eller minnepinne"), dir).result(); if (!r.empty()) dir = r; }
  ImGui::TextDisabled("%s", tr("Filnavn")); ImGui::SameLine(110 * a.scale);
  ImGui::SetNextItemWidth(-1); ImGui::InputText("##nm", &name);
  std::string target = dir.empty() ? "" : dir + (dir.back() == '/' || dir.back() == '\\' ? "" : "/") + name;
  const DiskAns qd = diskStat(dir), qt = diskStat(target);
  const bool wait = !qd.known || (qd.exists && !qt.known);
  bool dirOk = !dir.empty() && !wait && qd.exists, exists = dirOk && qt.exists;
  if (a.O.dests.empty()) ImGui::TextDisabled("%s", tr("Tips: legg inn maskinene under Overføring → Maskinmapper."));
  if (wait) ImGui::TextDisabled("%s", tr("Ser etter mappen …"));
  else if (!dir.empty() && !dirOk) ImGui::TextColored(col4(TH.err), "%s", tr("Mappen finnes ikke eller er ikke tilgjengelig (nettverk eller minnepinne frakoblet?)."));
  bool check = di < 0 || a.O.dests[di].check;
  int errs = 0, warns = 0;
  if (a.fresh()) for (auto& p : a.allProbs()) { if (p.sev == "feil") errs++; else if (p.sev == "advarsel") warns++; }
  if (check && !a.fresh()) ImGui::TextDisabled("%s", tr("Simuleringen er ikke ferdig ennå."));
  if (check && errs) ImGui::TextColored(col4(TH.err), tr("Programmet har %d feil i Kontroll. Kontroller dem før du sender."), errs);
  else if (check && warns) ImGui::TextColored(col4(TH.warn), tr("Programmet har %d advarsler i Kontroll."), warns);
  if (d->text.dirty()) ImGui::TextColored(col4(TH.warn), "%s", tr("Programmet har endringer som ikke er lagret. Det som står i editoren blir sendt."));
  if (exists) {
    int64_t t = qt.mt;
    std::time_t tt = (std::time_t)t; char b[64]; std::strftime(b, sizeof b, tr("%d.%m.%Y %H:%M"), std::localtime(&tt));
    ImGui::TextColored(col4(TH.warn), tr("%s finnes fra før (endret %s) og blir erstattet."), name.c_str(), b);
  }
  ImGui::Separator();
  if (ImGui::Button(tr("Avbryt")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
  ImGui::SameLine();
  ImGui::BeginDisabled(!dirOk || trim(name).empty());
  ImGui::PushStyleColor(ImGuiCol_Button, TH.ch); ImGui::PushStyleColor(ImGuiCol_Text, TH.chi); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, TH.chh);
  bool go = ImGui::Button(exists ? tr("Erstatt og send") : errs && check ? tr("Send likevel") : tr("Send"));
  ImGui::PopStyleColor(3);
  ImGui::EndDisabled();
  if (go) {
    std::string eol = di >= 0 && a.O.dests[di].eol != "keep" ? a.O.dests[di].eol : d->eol;
    std::string enc = di >= 0 && a.O.dests[di].enc != "keep" ? a.O.dests[di].enc : d->enc;
    std::string t = d->text.text(eol == "crlf" ? "\r\n" : "\n");
    int lost = 0;
    if (enc == "latin1") t = utf8ToLatin1(t, &lost);
    std::string err, old;
    // målet kan være filen programmet er åpnet fra. Da er det lagret, og ellers tror neste lagring at noen andre har endret filen
    std::error_code ec;
    const bool own = !d->path.empty() && fs::equivalent(fs::u8path(target), fs::u8path(d->path), ec);
    if (own && files::read(d->path, old)) a.histSave(d, old, true);
    if (files::writeAtomic(target, t, &err)) {
      if (own) { a.histSave(d, t, false); d->mtime = files::mtime(d->path); d->eol = eol; d->enc = enc; if (!lost) d->text.markClean(); a.saveSession(); }
      a.msg(tr("Sendt til ") + (di >= 0 ? a.O.dests[di].name : dir) + ": " + name + (lost ? ". " + std::to_string(lost) + tr(" tegn finnes ikke i tegnsettet og ble til «?»") : ""), 8);
      close();
    } else a.msg(tr("Sending feilet: ") + err, 10);
  }
  ImGui::EndPopup();
}

/* ---------- Sidefane: filer på maskinene ---------- */
void App::machinesTab() {
  if (O.dests.empty()) {
    ImGui::PushTextWrapPos(0);
    ImGui::TextDisabled("%s", tr("Ingen maskiner er satt opp. Legg inn nettverksmappen eller minnepinnen for hver maskin, så kan du se filene her og sende programmer med ett klikk."));
    ImGui::PopTextWrapPos();
    if (ImGui::Button(tr("Legg til maskinmappe …"))) openDlg("dests");
    return;
  }
  struct FI { std::string name, path; uintmax_t size; int64_t mt; };
  // listing i bakgrunnen: en nettverksmappe som ikke svarer skal ikke fryse vinduet
  struct Listing { std::mutex mu; std::shared_ptr<const std::vector<FI>> v = std::make_shared<std::vector<FI>>(); std::string err; bool busy = false, cut = false; double when = -1e9, every = 15; };
  const size_t MAX = 20000, SHOW = 300;
  static std::map<std::string, std::shared_ptr<Listing>> lists;
  static std::string q;
  ImGui::SetNextItemWidth(-1);
  ImGui::InputTextWithHint("##mq", tr("Filtrer filer"), &q);
  for (size_t i = 0; i < O.dests.size(); i++) {
    auto& D = O.dests[i];
    ImGui::PushID((int)i);
    bool open = ImGui::CollapsingHeader((D.name + "##h").c_str(), ImGuiTreeNodeFlags_DefaultOpen);
    if (open) {
      auto& Lp = lists[D.dir];
      if (!Lp) Lp = std::make_shared<Listing>();
      auto L = Lp;
      if (ImGui::SmallButton(tr("Send hit"))) openDlg("send", {{"dest", (int)i}});
      ImGui::SameLine();
      bool busy; double when, every;
      { std::lock_guard<std::mutex> g(L->mu); busy = L->busy; when = L->when; every = L->every; }
      bool refresh = (ImGui::SmallButton(tr("Oppdater")) || ImGui::GetTime() - when > every) && !busy;
      ImGui::SameLine(); ImGui::TextDisabled("%s%s", D.dir.c_str(), busy ? tr("  (leser …)") : "");
      if (refresh) {
        { std::lock_guard<std::mutex> g(L->mu); L->busy = true; L->when = ImGui::GetTime(); }
        std::string dir = D.dir;
        bg::start("mappe", [L, dir, MAX] {
          std::vector<FI> v; std::string err; bool cut = false;
          const auto t0 = std::chrono::steady_clock::now();
          std::error_code ec;
          fs::path p = fs::u8path(dir);
          if (!fs::is_directory(p, ec)) err = tr("Ikke tilgjengelig");
          else {
            for (fs::directory_iterator it(p, ec), e; !ec && it != e; it.increment(ec)) {
              std::error_code fe;  // en fil som forsvinner underveis, skal ikke stoppe listen
              if (!it->is_regular_file(fe)) continue;
              if (v.size() >= MAX) { cut = true; break; }
              FI f; f.name = it->path().filename().u8string(); f.path = it->path().u8string(); f.size = it->file_size(fe); f.mt = files::mtime(f.path);
              if (!fe) v.push_back(f);
            }
            if (ec) err = std::string(tr("Mappen kan ikke leses: ")) + ec.message();
          }
          std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.mt > b.mt; });
          const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
          std::lock_guard<std::mutex> g(L->mu);
          L->v = std::make_shared<const std::vector<FI>>(std::move(v)); L->err = err; L->cut = cut; L->busy = false;
          L->every = std::max(15.0, sec * 10);  // en treg nettverksmappe leses sjeldnere
        }, [L](const char* why) { std::lock_guard<std::mutex> g(L->mu); L->busy = false; L->v = std::make_shared<std::vector<FI>>(); L->err = std::string(tr("Mappen kan ikke leses: ")) + why; });
      }
      std::shared_ptr<const std::vector<FI>> fl; std::string err_; bool cut;
      { std::lock_guard<std::mutex> g(L->mu); fl = L->v; err_ = L->err; cut = L->cut; }
      if (!err_.empty()) ImGui::TextColored(col4(TH.warn), "%s", err_.c_str());
      size_t n = 0;
      for (auto& f : *fl) {
        if (!q.empty() && !containsI(f.name, q)) continue;
        if (++n > SHOW) continue;  // bare tell
        std::time_t tt = (std::time_t)f.mt; char b[32]; std::strftime(b, sizeof b, tr("%d.%m %H:%M"), std::localtime(&tt));
        ImGui::PushID(f.path.c_str());
        if (ImGui::Selectable(f.name.c_str())) openFiles({f.path});
        ImGui::SameLine(ImGui::GetContentRegionMax().x - 150 * scale);
        ImGui::TextDisabled("%s  %s kB", b, thousands((long long)(f.size + 1023) / 1024).c_str());
        ImGui::PopID();
      }
      if (n > SHOW || cut) { ImGui::PushTextWrapPos(0); if (n > SHOW) ImGui::TextDisabled(tr("De %d nyeste av %d filer vises. Bruk filteret for å finne resten."), (int)SHOW, (int)n); if (cut) ImGui::TextDisabled(tr("Mappen har flere enn %d filer, og bare så mange er lest."), (int)MAX); ImGui::PopTextWrapPos(); }
      if (fl->empty() && err_.empty()) ImGui::TextDisabled("%s", busy ? tr("Leser mappen …") : tr("Mappen er tom"));
    }
    ImGui::PopID();
  }
  ImGui::Spacing();
  if (ImGui::Button(tr("Maskinmapper …"))) openDlg("dests");
}
