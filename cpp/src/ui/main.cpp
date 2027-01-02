// ChipHappens – hovedprogram (Windows og Linux)
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <functional>
#include <thread>
#include <cstring>
#include <filesystem>
#include <cstdlib>
#include <filesystem>

#include "../../gen/embedded.h"
#include "app.h"
#include "background.h"
#include "files.h"
#include "gl.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "imgui_internal.h"
#include "lang.h"
#include "png.h"
#include "theme.h"
#include "../engine/i18n.h"

#ifdef _WIN32
#include <windows.h>
#endif

using namespace nc;

static App* gApp = nullptr;
static std::vector<std::string> gDropped;
static ImVec2 gPlotMin, gPlotMax;
static std::string gShotPath;

void App::applyTheme() {
  bool dark = O.theme == "dark";
  if (O.theme == "auto") {
#ifdef _WIN32
    DWORD v = 1, sz = sizeof v;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &sz) == ERROR_SUCCESS) dark = v == 0;
#else
    const char* g = std::getenv("GTK_THEME");
    dark = g && lower(g).find("dark") != std::string::npos;
#endif
  }
  TH.set(dark);
  TH.apply(scale);
  ImGui::GetStyle().FontSizeBase = 15;
  ImGui::GetStyle().FontScaleMain = scale;
  plot.refresh();
  if (cmp.on) doDiff();  // fargene på endrede tegn
}

void App::init(const std::vector<std::string>& args) {
  data = json::parse(std::string((const char*)data_json));
  lang::init(data);
  ImGuiIO& io = ImGui::GetIO();
  ImFontConfig cfg;
  cfg.FontDataOwnedByAtlas = false;
  fUi = io.Fonts->AddFontFromMemoryTTF((void*)font_ui, font_ui_len, 0, &cfg);
  ImFontConfig mc = cfg;
  mc.MergeMode = true;  // symboler som mangler i Barlow
  io.Fonts->AddFontFromMemoryTTF((void*)font_mono, font_mono_len, 0, &mc);
  fUiB = io.Fonts->AddFontFromMemoryTTF((void*)font_ui_bold, font_ui_bold_len, 0, &cfg);
  io.Fonts->AddFontFromMemoryTTF((void*)font_mono, font_mono_len, 0, &mc);
  fMono = io.Fonts->AddFontFromMemoryTTF((void*)font_mono, font_mono_len, 0, &cfg);
  fIcon = io.Fonts->AddFontFromMemoryTTF((void*)font_icons, font_icons_len, 0, &cfg);
  io.FontDefault = fUi;
  applyTheme();
  plot.init();
  std::vector<std::string> files;
  for (size_t i = 0; i < args.size(); i++) {
    if (args[i] == "--test" && i + 1 < args.size()) { testScript = args[++i]; continue; }
    if (args[i] == "--shot" && i + 1 < args.size()) { gShotPath = args[++i]; continue; }
    if (!args[i].empty() && args[i][0] == '-') continue;
    files.push_back(files::absolute(args[i]));  // stien huskes til neste gang, og da startes programmet fra en annen mappe
  }
  loadSession();
  if (!files.empty()) openFiles(files);
  refresh(true);
  if (!startMsg.empty()) msg(startMsg, 20);
}

void App::shutdown() {
  for (Document* d : dropped) d->text.markClean();  // filen åpnes fra disken neste gang
  if (cmp.on) O.plot = cmp.plotWas;  // sammenligningen skjuler plottet så lenge den er på
  saveSession(true);
  saveSettings(true);
  files::unlock();  // et nytt vindu kan overta, selv om bakgrunnsarbeidet her ikke er ferdig
  gen++;
  if (worker.joinable()) worker.join();
}

void App::frameUI() {
  ImGuiIO& io = ImGui::GetIO();
  frame++;
  pollSim();
  // en fil som slippes mens en dialog er åpen, venter til den er lukket: dialogen gjelder programmet som var åpent
  if (!gDropped.empty() && dlg.empty()) { auto d = gDropped; gDropped.clear(); openFiles(d); }
  // avspilling
  if (playing && sim) {
    auto& m = *sim->m;
    playAcc += io.DeltaTime * std::pow(10.0, O.speed);
    int k = (int)playAcc;
    if (k) {
      playAcc -= k;
      int t = tpos;
      bool hit = false;
      std::string why;
      for (int i = 0; i < k && t < (int)m.tl.size(); i++) {
        t++;
        if (stopHit(t, why)) { hit = true; break; }
      }
      setT(t, true);
      if (hit) { stop(); msg(tr("Stoppet: ") + why, 8); }
      if (t >= (int)m.tl.size()) stop();
    }
  }
  // Tastene går til teksten i den aktive ruten. Et klikk tar dem derfra, og det som klikkes, kan gi dem tilbake: teksten selv,
  // navigatoren og knapper som endrer teksten. Derfor før noe er tegnet
  if (ImGui::IsMouseClicked(0) && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) ed().focused = false;
  panes[1 - act].ed.focused = false;
  // globale hurtigtaster
  bool modal = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
  if (!modal) {
    bool c = io.KeyCtrl || io.KeySuper, s = io.KeyShift;
    auto P = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
    if (c && P(ImGuiKey_O)) openDialog();
    else if (c && s && P(ImGuiKey_F)) { allFind = true; allFocus = true; if (ed().hasSel() && ed().selText().find('\n') == std::string::npos) allQ = ed().selText(); }
    else if (c && P(ImGuiKey_B)) toggleMark();
    else if (P(ImGuiKey_F8)) hopMark(s ? -1 : 1);
    else if (c && P(ImGuiKey_S)) save(cur(), s);
    else if (c && P(ImGuiKey_F)) { if (findOn && !ImGui::IsAnyItemActive()) findClose(); else findOpen(); }
    else if (c && P(ImGuiKey_H)) findOpen();
    else if (c && P(ImGuiKey_G)) openDlg("goto");
    else if (c && P(ImGuiKey_N)) newDoc();
    else if (c && P(ImGuiKey_Backslash)) setSplit(!O.split);
    else if (c && P(ImGuiKey_J)) snipReq = true;
    else if (P(ImGuiKey_F3)) findGo(s ? -1 : 1);
    else if (P(ImGuiKey_F11)) { if (!dbgOn) { dbgOn = true; dbgFocus = true; } else dbgStep(s ? 2 : 0); }
    else if (dbgOn && P(ImGuiKey_F5)) dbgStep(5);
    else if (dbgOn && ImGui::IsKeyPressed(ImGuiKey_F10, true)) dbgStep(s ? 3 : 1);
    else if (P(ImGuiKey_F5)) play();
    else if (P(ImGuiKey_F7) && cmp.on) goDiff(cmp.i + (s ? -1 : 1));
    else if (P(ImGuiKey_F9)) cycleDlg();
    else if (P(ImGuiKey_F2)) openDlg("assist", {{"line", ed().cur.line}});
    else if (ImGui::IsKeyPressed(ImGuiKey_F10, true)) stepBy(s ? -1 : 1);
    else if (P(ImGuiKey_Escape) && findOn) findClose();
  }
  // tittel
  {
    static std::string last;
    std::string t = (cur()->text.dirty() ? "● " : "") + cur()->name + " – ChipHappens";
    if (t != last) { glfwSetWindowTitle((GLFWwindow*)window, t.c_str()); last = t; }
  }
  ImGui::SetNextWindowPos(ImVec2(0, 0));
  ImGui::SetNextWindowSize(io.DisplaySize);
  cutUpdate();
  if (cur()) foldUpdate(cur());
  if (O.split && panes[1].d && panes[1].d != cur()) foldUpdate(panes[1].d);
  ImGui::Begin("##main", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse);
  ribbon();
  float statusH = ImGui::GetFrameHeight() + 10 * scale;
  float H = ImGui::GetContentRegionAvail().y - statusH;
  float W = ImGui::GetContentRegionAvail().x;
  float sw = O.side ? std::max(200.f, std::min(O.sideW * scale, W * 0.5f)) : 0;
  float pw = O.plot ? std::max(260.f * scale, std::min(W * O.plotW, W - sw - 300 * scale)) : 0;
  if (O.side) {
    sidePanel(sw, H);
    ImGui::SameLine(0, 0);
    float v = O.sideW;
    ImGui::PushID("sp1");
    if (([&] { ImGui::InvisibleButton("s", ImVec2(6 * scale, H)); bool a = ImGui::IsItemActive(); if (ImGui::IsItemHovered() || a) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW); ImVec2 p0 = ImGui::GetItemRectMin(), p1 = ImGui::GetItemRectMax(); ImGui::GetWindowDrawList()->AddLine(ImVec2((p0.x + p1.x) / 2, p0.y), ImVec2((p0.x + p1.x) / 2, p1.y), a ? TH.acc : TH.ln); return a; })()) {
      v += io.MouseDelta.x / scale; O.sideW = std::max(200.f, std::min(900.f, v));
    }
    if (ImGui::IsItemDeactivated()) saveSettings();
    ImGui::PopID();
    ImGui::SameLine(0, 0);
  }
  float ew = W - sw - (O.side ? 6 * scale : 0) - (O.plot ? pw + 6 * scale : 0);
  ImGui::BeginChild("edarea", ImVec2(ew, H), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  editors(ew, H);
  ImGui::EndChild();
  if (O.plot) {
    ImGui::SameLine(0, 0);
    ImGui::PushID("sp2");
    ImGui::InvisibleButton("s", ImVec2(6 * scale, H));
    bool a = ImGui::IsItemActive();
    if (ImGui::IsItemHovered() || a) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    { ImVec2 p0 = ImGui::GetItemRectMin(), p1 = ImGui::GetItemRectMax(); ImGui::GetWindowDrawList()->AddLine(ImVec2((p0.x + p1.x) / 2, p0.y), ImVec2((p0.x + p1.x) / 2, p1.y), a ? TH.acc : TH.ln); }
    if (a) O.plotW = std::max(0.2f, std::min(0.75f, O.plotW - io.MouseDelta.x / W));
    if (ImGui::IsItemDeactivated()) saveSettings();
    ImGui::PopID();
    ImGui::SameLine(0, 0);
    gPlotMin = ImGui::GetCursorScreenPos();
    plotPanel(pw, H);
    gPlotMax = ImVec2(gPlotMin.x + pw, gPlotMin.y + H);
  }
  statusBar();
  dialogs();
  if (snipReq) { ImGui::OpenPopup("snipm"); snipReq = false; ImGui::SetNextWindowPos(ed().caretScreen); }
  if (ImGui::BeginPopup("snipm")) { ImGui::TextDisabled("%s", tr("Sett inn kodesnutt")); ImGui::Separator(); snipMenu(); ImGui::EndPopup(); }
  ImGui::End();
  machPoll(glfwGetWindowAttrib((GLFWwindow*)window, GLFW_FOCUSED) == GLFW_TRUE);
  debugger();
  toolWindow();
  modelWindow();
  searchWindow();
  calcWindow();
  loadWindow();
  chuckWindow();
  measWindow();
  if (!testScript.empty()) runTest();
}

bool App::idle() {
  return !simPending() && !worker.joinable() && changedAt < 0 && !solidPending && !loadJob && !fitJob && !grvJob && !surfJob && !(histWait && dlg == "hist") && !plot.waiting() && !(loadFit && matActive() && cur() && loadFit == cur()->id) && !(O.matSim && O.plot && plot.busy());
}

/* ---------- Testmodus: skriptede steg med skjermbilder ---------- */
struct Shot { std::string path; ImVec4 r; std::function<void(bool)> done = nullptr; };  // done: bilde av bare plottet, til brukeren
static std::vector<Shot> gPending;  // skjermbilder som skal tas etter tegning
static ImGuiKey pendingUp = ImGuiKey_None;
static std::deque<std::function<void()>> gLater;  // ett steg per bilde: knappen ned, så opp
static ImGuiKey keyNamed(const std::string& n) {  // «a», «f12», «pagedown» som i ImGui::GetKeyName
  for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; k++) if (lower(ImGui::GetKeyName((ImGuiKey)k)) == lower(n)) return (ImGuiKey)k;
  return ImGuiKey_None;
}
static std::string unescape(const std::string& s) { std::string o; for (size_t i = 0; i < s.size(); i++) if (s[i] == '\\' && i + 1 < s.size() && s[i + 1] == 'n') { o += '\n'; i++; } else o += s[i]; return o; }
static const ImGuiWindow* topWin() {
  const ImGuiWindow* t = nullptr;
  for (const ImGuiWindow* w : ImGui::GetCurrentContext()->Windows) if (w->WasActive && !w->Hidden && w->RootWindow == w && !(w->Flags & (ImGuiWindowFlags_Tooltip | ImGuiWindowFlags_NoTitleBar))) t = w;
  return t;
}
void App::runTest() {
  auto devLine = [&] { const Step* q = solidFresh() ? plot.devStep() : nullptr; return q ? q->line + 1 : 0; };  // der avviket er dypest
  // skript: én handling per linje, utført med noen bilders mellomrom
  static std::vector<std::string> steps;
  static int si = 0, wait = 0, calm = 0; static double t0 = 0;
  if (steps.empty()) {
    std::string t;
    if (!files::read(testScript, t)) { std::fprintf(stderr, "finner ikke testskript\n"); quit = true; return; }
    steps = splitLines(t);
  }
  if (pendingUp != ImGuiKey_None) { ImGui::GetIO().AddKeyEvent(pendingUp, false); pendingUp = ImGuiKey_None; }
  if (!gLater.empty()) { auto f = gLater.front(); gLater.pop_front(); f(); return; }
  if (!ImGui::GetCurrentContext()->InputEventsQueue.empty()) return;  // ImGui deler tastene fra «write» på flere bilder
  if (wait > 0) { wait--; return; }
  if (simPending() || (worker.joinable() && !sim)) return;  // vent på simulering
  while (si < (int)steps.size()) {
    std::string s = trim(steps[si++]);
    if (s.empty() || s[0] == ';') continue;
    auto sp = s.find(' ');
    std::string cmd = s.substr(0, sp), arg = sp == std::string::npos ? "" : trim(s.substr(sp + 1));
    std::fprintf(stderr, "test: %s\n", s.c_str());
    if (cmd == "open") openFiles({arg});
    else if (cmd == "drop") gDropped.push_back(arg);  // filen blir sluppet på vinduet
    else if (cmd == "size") { int w = 0, h = 0; std::sscanf(arg.c_str(), "%d %d", &w, &h); glfwSetWindowSize((GLFWwindow*)window, w, h); wait = 6; return; }  // størrelsen på vinduet
    else if (cmd == "shot") { gPending.push_back({arg, ImVec4(0, 0, 0, 0)}); wait = 1; return; }
    else if (cmd == "plotshot") { gPending.push_back({arg, ImVec4(gPlotMin.x, gPlotMin.y, gPlotMax.x, gPlotMax.y)}); wait = 1; return; }
    else if (cmd == "lang") setLang(arg);
    // cropshot x y b h fil: et utsnitt av vinduet. winshot fil: bare dialogen eller verktøyvinduet som ligger øverst
    else if (cmd == "cropshot") { float x = 0, y = 0, w = 0, h = 0; char f[512] = ""; if (std::sscanf(arg.c_str(), "%f %f %f %f %511s", &x, &y, &w, &h, f) == 5) gPending.push_back({f, ImVec4(x, y, x + w, y + h)}); wait = 1; return; }
    else if (cmd == "winshot") {
      const ImGuiWindow* t = topWin();
      if (t) gPending.push_back({arg, ImVec4(t->Pos.x, t->Pos.y, t->Pos.x + t->Size.x, t->Pos.y + t->Size.y)}); else std::fprintf(stderr, "AVVIK ingen vindu\n");
      wait = 1; return;
    }
    else if (cmd == "dlg") { if (arg == "cycle") cycleDlg(); else if (arg == "assist") openDlg(arg, {{"line", ed().cur.line}}); else if (arg.rfind("send ", 0) == 0) openDlg("send", {{"dest", std::atoi(arg.c_str() + 5)}}); else openDlg(arg); wait = 4; return; }
    else if (cmd == "ctl") { setCtl(cur(), arg); cur()->autoCtl = false; refresh(); }  // maskinen, som i statuslinjen
    else if (cmd == "mach") {  // vinduet for maskiner: new id, navn …, save, import fil, err tekst …
      const size_t k = arg.find(' ');
      const bool ok = machTest(arg.substr(0, k), k == std::string::npos ? "" : arg.substr(k + 1));
      std::fprintf(stderr, "%s maskin: %s\n", ok ? "OK" : "AVVIK", arg.c_str());
      wait = 3; return;
    }
    else if (cmd == "ctlis") std::fprintf(stderr, "%s maskinen er %s\n", cur()->ctl == arg ? "OK" : "AVVIK", cur()->ctl.c_str());
    else if (cmd == "meas") { measMode(std::atoi(arg.c_str())); wait = 2; return; }
    else if (cmd == "click") { char ax[8] = ""; double a = 0, b = 0; if (std::sscanf(arg.c_str(), "%7s %lf %lf", ax, &a, &b) == 3) plot.clickAt(ax, a, b); wait = 3; return; }
    else if (cmd == "measis") { bool ok = !measOut.empty() && measOut[0].find(arg) != std::string::npos; std::fprintf(stderr, "%s måling: %s\n", ok ? "OK" : "AVVIK", measOut.empty() ? "ingen" : measOut[0].c_str()); }
    else if (cmd == "meashas") { bool ok = arg == "-" && measOut.empty(); for (auto& x : measOut) ok |= x.find(arg) != std::string::npos; std::fprintf(stderr, "%s måling har «%s»: %d linjer\n", ok ? "OK" : "AVVIK", arg.c_str(), (int)measOut.size()); }  // i en av linjene. -: ingen måling
    else if (cmd == "lineis") { const int l = surfLast >= 0 && sim ? sim->m->steps[(size_t)surfLast].line + 1 : surfLast; std::fprintf(stderr, "%s flaten: linje %d, markøren på %d\n", l == std::atoi(arg.c_str()) && (l < 0 || ed().cur.line + 1 == l) ? "OK" : "AVVIK", l, ed().cur.line + 1); }
    else if (cmd == "chuck") {  // spindel størrelse bakke [z], 0 = av
      int k = 1, sz = 12, jw = 0; double z = NIL; const int q = std::sscanf(arg.c_str(), "%d %d %d %lf", &k, &sz, &jw, &z);
      if (q >= 2 && cur()->stock) { auto& c = cur()->stock->ch[k == 2]; cur()->stock->chSet = true; c.on = sz > 0; if (sz > 0) { c.setSize(sz); c.setJaw(jw); c.z = q == 4 ? z : NIL; } cutUpdate(); }
    }
    else if (cmd == "jaw") {  // spindel felt verdi [bakke]: r, top, d, ang, n, gap, sod, og each med avstand og vinkel til én bakke
      int k = 1, no = 0; char f[16] = ""; double v = 0, a = NIL; const int q = std::sscanf(arg.c_str(), "%d %15s %lf %d %lf", &k, f, &v, &no, &a);
      if (q >= 3 && cur()->stock) {
        auto& c = cur()->stock->ch[k == 2]; const std::string t = f;
        if (t == "each") { c.each = no > 0; if (no > 0 && no <= Chuck::MAX) { c.jr[(size_t)no - 1] = v; c.ja[(size_t)no - 1] = a; } }
        else if (t == "n") c.n = (int)v;
        else for (auto& [n, p] : std::initializer_list<std::pair<const char*, double*>>{{"r", &c.r}, {"top", &c.top}, {"d", &c.d}, {"ang", &c.ang}, {"gap", &c.gap}, {"sod", &c.sod}, {"grip", &c.grip}, {"jh", &c.jh}}) if (t == n) *p = v;
        cutUpdate();
      }
    }
    else if (cmd == "load") { loadWin = true; int v = 0, want = -1; double f = 0; if (std::sscanf(arg.c_str(), "%d %lf %d", &v, &f, &want) >= 2 && v >= 0 && v < LOAD_N) { O.loadVal = v; O.loadF = f; loadPeaksUpdate(); } int c = 0; for (auto& q : cutL) c += q.in; std::fprintf(stderr, "belastning: %d topper, %d steg i inngrep\n", (int)loadPk.size(), c); if (want >= 0 && want != (int)loadPk.size()) std::fprintf(stderr, "AVVIK: ventet %d topper\n", want); }
    else if (cmd == "jawis") {  // bakke, avstand fra senter og radius på toppen, slik de er regnet og tegnet
      int no = 1; double r = 0, top = 0; std::sscanf(arg.c_str(), "%d %lf %lf", &no, &r, &top);
      const FixGeo::Jaw* q = solidRun && no > 0 && no <= (int)solidRun->fix[0].jaws.size() ? &solidRun->fix[0].jaws[(size_t)no - 1] : nullptr;
      std::fprintf(stderr, "%s bakke %d: %.2f fra senter, radius %.2f\n", q && std::fabs(q->ri - r) < 0.01 && std::fabs(q->top - top) < 0.01 ? "OK" : "AVVIK", no, q ? q->ri : -1, q ? q->top : -1);
    }
    else if (cmd == "chuckwin") chuckWin = arg != "0";
    else if (cmd == "fixhits") { int n = solidRun ? (int)solidRun->fixHits.size() : -1, e = solidRun ? (int)solidRun->fixEst.size() : -1, w = -1; if (!arg.empty()) w = std::atoi(arg.c_str()); for (auto& p : fixProbs) std::fprintf(stderr, "  linje %d %s\n", p.line + 1, p.msg.c_str()); std::fprintf(stderr, "%s kjoks: %d treff, %d med anslåtte mål, front %.2f, spenn %.2f\n", w < 0 || w == n ? "OK" : "AVVIK", n, e, solidRun ? solidRun->fix[0].zf : 0, solidRun ? solidRun->fix[0].rg * 2 : 0); }
    else if (cmd == "calcwin") { calcTab(std::atoi(arg.c_str())); }
    else if (cmd == "calcfetch") { calcWin = true; calcFetch(); }
    else if (cmd == "calcis") std::fprintf(stderr, "%s kalkulator: %s\n", calcText().find(arg) != std::string::npos ? "OK" : "AVVIK", calcText().c_str());
    else if (cmd == "close") { dlg.clear(); ImGui::CloseCurrentPopup(); wait = 2; return; }
    else if (cmd == "split") setSplit(arg == "1");
    else if (cmd == "cmp") { if (arg == "1") startCmp(); else endCmp(); }
    else if (cmd == "view") { O.view[cur()->vk()] = arg; plot.layout(arg); plot.refresh(); }
    else if (cmd == "goto") gotoLine(std::atoi(arg.c_str()) - 1);
    else if (cmd == "tab") O.tab = arg;
    else if (cmd == "refopen") { if (!refOpen.erase(arg)) refOpen.insert(arg); }
    else if (cmd == "refq") rq = arg;
    else if (cmd == "theme") { O.theme = arg; applyTheme(); }
    else if (cmd == "pos") setT(std::atoi(arg.c_str()), true);
    else if (cmd == "find") { findOpen(); findQ = arg; findGo(1); }
    else if (cmd == "nofind") findClose();
    else if (cmd == "lim") { auto p = splitLines(arg); LimSet L; std::vector<std::string> v; std::string c; for (char ch : arg + " ") { if (ch == ' ') { v.push_back(c); c.clear(); } else c += ch; } for (int q = 0; q < 5 && q * 2 + 1 < (int)v.size(); q++) { *L.lo(q) = v[(size_t)q * 2] == "-" ? "" : v[(size_t)q * 2]; *L.hi(q) = v[(size_t)q * 2 + 1] == "-" ? "" : v[(size_t)q * 2 + 1]; } O.lim[cur()->ctl] = L; refresh(); }
    else if (cmd == "nolim") { O.lim.erase(cur()->ctl); refresh(); }
    else if (cmd == "stock") { Stock k; k.cyl = true; k.d = 120; k.l = 80; k.z = 1; double a = 0, b = 0, c = 0; if (std::sscanf(arg.c_str(), "%lf %lf %lf", &a, &b, &c) == 3) { k.d = a; k.l = b; k.z = c; } cur()->stock = k; plotExtra(); plot.fit(); }
    else if (cmd == "type") { ed().focused = true; ed().insert(arg); changed(cur()); }
    else if (cmd == "undo") { ed().undo(); changed(cur()); }
    else if (cmd == "pick") { Document* f = nullptr; for (auto& d : docs) if (d->name == arg) f = d.get(); if (f) pick(act, f); else std::fprintf(stderr, "AVVIK %s er ikke åpen\n", arg.c_str()); }
    else if (cmd == "pane") { const int i = arg == "1"; if (act != i) { act = i; refresh(); } }  // som et klikk i ruten
    else if (cmd == "plot") O.plot = arg == "1";
    else if (cmd == "side") O.side = arg == "1";
    // vent N bilder. «ro» venter til alt i bakgrunnen er ferdig, og er det som skal brukes før en kontroll eller et bilde
    else if (cmd == "sleep") std::this_thread::sleep_for(std::chrono::milliseconds(std::atoi(arg.c_str())));  // ett tregt bilde: bakgrunnsarbeidet blir ferdig imens
    else if (cmd == "ro") {
      if (!calm) t0 = ImGui::GetTime();
      calm = idle() ? calm + 1 : 1;
      if (ImGui::GetTime() - t0 > 300) { std::fprintf(stderr, "AVVIK ble ikke ferdig på 300 s\n"); calm = 5; }
      if (calm < 5) { si--; if (!idle()) std::this_thread::sleep_for(std::chrono::milliseconds(5)); return; }
      calm = 0; continue;
    }
    else if (cmd == "wait") { wait = std::atoi(arg.c_str()); return; }
    else if (cmd == "time") { if (sim) std::fprintf(stderr, "TID %s %.4f\n", cur()->name.c_str(), sim->m->time); }
    else if (cmd == "probs") { int f = 0; for (auto& p : allProbs()) if (p.sev == "feil") f++; std::fprintf(stderr, "FEIL %d\n", f); }
    else if (cmd == "savedlg") save(cur(), true);  // gjennom filvalgvinduet (tests/gui/falsk/zenity)
    else if (cmd == "saveas") { cur()->path = arg; cur()->name = files::baseName(arg); cur()->mtime = -1; save(cur()); }
    else if (cmd == "line") { auto k = arg.find(' '); int l = std::atoi(arg.substr(0, k).c_str()) - 1; std::string want = k == std::string::npos ? "" : arg.substr(k + 1); std::string got = l >= 0 && l < (int)cur()->text.lines.size() ? cur()->text.lines[l] : "<mangler>"; std::fprintf(stderr, "%s linje %d: «%s»\n", got == want ? "OK" : "AVVIK", l + 1, got.c_str()); }
    else if (cmd == "dirty") std::fprintf(stderr, "ENDRET %d\n", (int)cur()->text.dirty());
    else if (cmd == "dirtyis") std::fprintf(stderr, "%s ulagret er %d\n", (int)cur()->text.dirty() == std::atoi(arg.c_str()) ? "OK" : "AVVIK", (int)cur()->text.dirty());
    else if (cmd == "listis") {  // antall overvåkninger, maskinmapper og sist brukte
      const std::string got = std::to_string(O.watches.size()) + " " + std::to_string(O.dests.size()) + " " + std::to_string(O.recent.size());
      std::fprintf(stderr, "%s lister: %s\n", got == arg ? "OK" : "AVVIK", got.c_str());
    }
    else if (cmd == "statusis") std::fprintf(stderr, "%s status: %s\n", simStatus.find(arg) != std::string::npos ? "OK" : "AVVIK", simStatus.c_str());
    else if (cmd == "msgis") std::fprintf(stderr, "%s melding: %s\n", msgText.find(arg) != std::string::npos ? "OK" : "AVVIK", msgText.c_str());
    else if (cmd == "rmfile") std::remove(arg.c_str());
    else if (cmd == "key") { ed().focused = true; ImGuiKey k = arg == "enter" ? ImGuiKey_Enter : arg == "bs" ? ImGuiKey_Backspace : arg == "del" ? ImGuiKey_Delete : arg == "home" ? ImGuiKey_Home : arg == "end" ? ImGuiKey_End : arg == "down" ? ImGuiKey_DownArrow : arg == "up" ? ImGuiKey_UpArrow : ImGuiKey_None; ImGui::GetIO().AddKeyEvent(k, true); pendingUp = k; }
    // keys KOMBINASJON: ekte tastetrykk, for eksempel ctrl+shift+7, uten å gi teksten tastene først slik «key» og «type» gjør
    // fastkeys: det samme mens programmet henger: Ctrl, Shift og Alt slippes i samme bilde som tasten trykkes
    else if (cmd == "keys" || cmd == "fastkeys") {
      std::vector<ImGuiKey> ks; std::string c;
      for (char ch : arg + "+") if (ch == '+') { ImGuiKey k = c == "ctrl" ? ImGuiKey_LeftCtrl : c == "shift" ? ImGuiKey_LeftShift : c == "alt" ? ImGuiKey_LeftAlt : keyNamed(c); if (k == ImGuiKey_None) std::fprintf(stderr, "AVVIK ukjent tast %s\n", c.c_str()); else ks.push_back(k); c.clear(); } else c += ch;
      auto send = [](ImGuiKey k, bool down) {
        ImGuiIO& q = ImGui::GetIO(); q.AddKeyEvent(k, down);
        if (k == ImGuiKey_LeftCtrl) q.AddKeyEvent(ImGuiMod_Ctrl, down); else if (k == ImGuiKey_LeftShift) q.AddKeyEvent(ImGuiMod_Shift, down); else if (k == ImGuiKey_LeftAlt) q.AddKeyEvent(ImGuiMod_Alt, down);
      };
      const size_t n = cmd == "keys" || ks.empty() ? ks.size() : ks.size() - 1;
      for (size_t i = 0; i < n; i++) send(ks[i], true);
      gLater.push_back([ks, send, n] { if (n < ks.size()) send(ks[n], true); for (size_t i = 0; i < ks.size(); i++) send(ks[i], false); });
    }
    // write TEKST: tegn og Enter (\n) i samme bilde, som når man skriver fort mens programmet henger litt
    else if (cmd == "write") {
      ImGuiIO& q = ImGui::GetIO(); std::string c;
      for (char ch : unescape(arg) + "\n") { if (ch != '\n') { c += ch; continue; } q.AddInputCharactersUTF8(c.c_str()); c.clear(); q.AddKeyEvent(ImGuiKey_Enter, true); q.AddKeyEvent(ImGuiKey_Enter, false); }
    }
    else if (cmd == "mouse") {  // klikk med venstre knapp i vinduet (1500 x 920)
      float x = 0, y = 0; std::sscanf(arg.c_str(), "%f %f", &x, &y);
      glfwSetCursorPos((GLFWwindow*)window, x, y);
      gLater = {[] {}, [x, y] { ImGui::GetIO().AddMousePosEvent(x, y); }, [] { ImGui::GetIO().AddMouseButtonEvent(0, true); }, [] { ImGui::GetIO().AddMouseButtonEvent(0, false); }};
    }
    else if (cmd == "curis") { int l = 0, c = 0; const int q = std::sscanf(arg.c_str(), "%d %d", &l, &c); const Pos p = ed().cur; std::fprintf(stderr, "%s markør: linje %d kolonne %d\n", p.line + 1 == l && (q < 2 || p.col == c) ? "OK" : "AVVIK", p.line + 1, p.col); }
    else if (cmd == "topis") std::fprintf(stderr, "%s øverste linje er %d\n", ed().top() + 1 == std::atoi(arg.c_str()) ? "OK" : "AVVIK", ed().top() + 1);
    else if (cmd == "caretvis") std::fprintf(stderr, "%s markøren er på %.0f, plottet begynner på %.0f\n", ed().caretScreen.x < gPlotMin.x ? "OK" : "AVVIK", ed().caretScreen.x, gPlotMin.x);
    else if (cmd == "dlgfits") {  // hele dialogen er inne i vinduet, så knappene kan nås
      const ImGuiWindow* t = ImGui::GetTopMostPopupModal(); const ImVec2 D = ImGui::GetIO().DisplaySize;
      const bool ok = t && t->Pos.x >= 0 && t->Pos.y >= 0 && t->Pos.x + t->Size.x <= D.x && t->Pos.y + t->Size.y <= D.y;
      ImVec2 lo(1e9f, 1e9f), hi(-1e9f, -1e9f);  // boksen med en lang melding skal ikke ligge over knappene nederst
      for (auto& v : ImGui::GetForegroundDrawList()->VtxBuffer) { lo = ImMin(lo, v.pos); hi = ImMax(hi, v.pos); }
      if (t && hi.x > t->Pos.x && lo.x < t->Pos.x + t->Size.x && hi.y > t->Pos.y + t->Size.y - 40 * scale && lo.y < t->Pos.y + t->Size.y) std::fprintf(stderr, "AVVIK meldingen ligger over knappene i %s\n", dlg.c_str());
      std::fprintf(stderr, "%s dialogen %s er på %.0f, %.0f og er %.0f x %.0f\n", ok ? "OK" : "AVVIK", dlg.c_str(), t ? t->Pos.x : 0, t ? t->Pos.y : 0, t ? t->Size.x : 0, t ? t->Size.y : 0);
    }
    else if (cmd == "dlgis") std::fprintf(stderr, "%s dialog: %s\n", dlg == arg ? "OK" : "AVVIK", dlg.c_str());
    else if (cmd == "dlghel") {  // alt i dialogen vises uten rulling, så knappene kan ses
      const ImGuiWindow* t = ImGui::GetTopMostPopupModal();
      std::fprintf(stderr, "%s dialogen %s mangler %.0f punkter i høyden\n", t && t->ScrollMax.y <= 0 ? "OK" : "AVVIK", dlg.c_str(), t ? t->ScrollMax.y : -1);
    }
    else if (cmd == "docis") std::fprintf(stderr, "%s program: %s\n", cur()->name == arg ? "OK" : "AVVIK", cur()->name.c_str());
    else if (cmd == "emneis") {  // «husk», og så «likt» eller «nytt»: ble emnet regnet på nytt etter endringen?
      static long long g0 = 0; const long long g = solidRun && solidFresh() ? solidRun->gen : -1;
      if (arg == "husk") g0 = g;
      else std::fprintf(stderr, "%s emnet er %s\n", g > 0 && (g == g0) == (arg == "likt") ? "OK" : "AVVIK", g < 0 ? "ikke regnet" : g == g0 ? "likt" : "nytt");
    }
    // avtrykk: simuleringen, kontrollen og emnet til programmet som vises, som tall. husk legger dem ved innstillingene, og likt
    // krever de samme, også etter «=== ny start»
    else if (cmd == "avtrykk") {
      const std::string f = cfgDir + "/avtrykk-" + cur()->name + ".txt";
      std::string q = "ingen simulering", was;
      if (fresh()) {
        auto mix = [](uint64_t h, uint64_t x) { h ^= x + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2); return h; };
        uint64_t ln = 0, pr = 0, em = 0;
        for (auto& s : sim->m->steps) ln = mix(ln, (uint64_t)s.line + 1);
        for (auto& p : allProbs()) pr = mix(mix(pr, (uint64_t)p.line), std::hash<std::string>()(p.sev + p.msg));
        const bool on = matActive() && solidFresh();
        if (on) {
          for (float v : solidRun->vol) { uint32_t u = 0; std::memcpy(&u, &v, 4); em = mix(em, u); }
          for (auto* h : {&solidRun->hits, &solidRun->bodyHits, &solidRun->estHits, &solidRun->fixHits, &solidRun->fixEst}) { em = mix(em, h->size()); for (int i : *h) em = mix(em, (uint64_t)i); }
        }
        char b[400];
        std::snprintf(b, sizeof b, "%s %zu steg, bane %llx, linjer %llx, %.6f min, %zu meldinger %llx, emne %llx, %zu treff, %zu topper, nett %d", cur()->ctl.c_str(), sim->m->steps.size(), (unsigned long long)sim->path, (unsigned long long)ln, sim->m->time, allProbs().size(), (unsigned long long)pr, (unsigned long long)em, matHits.size(), loadPk.size(), on && O.plot ? plot.meshSize() : 0);
        q = b;
      }
      if (arg == "husk") files::writeAtomic(f, q); else files::read(f, was);
      std::fprintf(stderr, "%s avtrykk %s: %s\n", arg != "likt" || (fresh() && q == was) ? "OK" : "AVVIK", cur()->name.c_str(), q.c_str());
      if (arg == "likt" && q != was) std::fprintf(stderr, "  ventet %s\n", was.c_str());
    }
    else if (cmd == "emnefasit") {  // alt som vises av emnet, mot det samme regnet helt på nytt: et beholdt emne må gi akkurat det samme
      static int k = 0; static std::vector<std::string> v0;
      if (k && !idle()) { si--; wait = 1; std::this_thread::sleep_for(std::chrono::milliseconds(20)); return; }
      auto raw = [](const auto& v) { return std::string((const char*)v.data(), v.size() * sizeof(v[0])); };
      std::vector<std::string> v(5);  // emnet, treff, avvirkning, belastning og meldinger
      if (const SolidRun* r = solidRun && solidFresh() ? solidRun.get() : nullptr) {
        v[0] = raw(r->vol) + raw(r->cut) + raw(r->axv) + raw(r->mark) + fmt(solidAt(*r, *sim->m, (int)sim->m->steps.size()).volume(), 6);
        for (auto* h : {&matHits, &bodyHits}) for (int i : *h) v[1] += std::to_string(sim->m->steps.at((size_t)i).line) + " ";
        for (auto& [n, l] : loads) v[2] += n + json{l.vol, l.feed, l.air, l.peak, l.peakStep}.dump(-1, ' ', false, json::error_handler_t::replace);
        for (auto& q : cutL) v[3] += json{q.ap, q.ae, q.hex, q.q, q.a, q.fz, q.in}.dump();
        for (auto& q : loadPk) v[3] += json{q.step, q.end, q.ti, q.val, q.usual}.dump();
      }
      for (auto& q : allProbs()) v[4] += std::to_string(q.doc) + ":" + std::to_string(q.line + 1) + " " + q.sev + " " + q.msg + "\n";
      if (!k) { k = 1; v0 = v; solidRun.reset(); plot.setSolid(nullptr); refresh(true); si--; wait = 1; return; }
      k = 0;
      const char* N[5] = {"emnet", "treff", "avvirkning", "belastning", "meldinger"};
      std::string ulikt; for (int i = 0; i < 5; i++) if (v[(size_t)i] != v0[(size_t)i]) ulikt += std::string(" ") + N[i];
      std::fprintf(stderr, "%s emnet mot fasit:%s\n", ulikt.empty() ? "OK" : "AVVIK", ulikt.empty() ? v[0].empty() ? " uten emne" : " likt" : ulikt.c_str());
      if (v[4] != v0[4]) std::fprintf(stderr, "før:\n%snå:\n%s", v0[4].c_str(), v[4].c_str());
    }
    else if (cmd == "simis") { std::string n; for (auto& d : docs) if (sim && d->id == sim->docId) n = d->name; std::fprintf(stderr, "%s simulert: %s\n", n == arg ? "OK" : "AVVIK", n.c_str()); }
    else if (cmd == "lines") std::fprintf(stderr, "%s antall linjer: %zu\n", (int)cur()->text.lines.size() == std::atoi(arg.c_str()) ? "OK" : "AVVIK", cur()->text.lines.size());
    else if (cmd == "foldis") std::fprintf(stderr, "%s brettet: %zu\n", (int)cur()->text.folded.size() == std::atoi(arg.c_str()) ? "OK" : "AVVIK", cur()->text.folded.size());
    else if (cmd == "fold") cur()->text.toggleFold(std::atoi(arg.c_str()) - 1);
    else if (cmd == "skip") toggleSkip();
    else if (cmd == "comment") toggleComment();
    else if (cmd == "regex") findRe = arg == "1";
    else if (cmd == "replace" || cmd == "replaceall") { findR = arg; findReplace(cmd == "replaceall"); }
    else if (cmd == "findis") std::fprintf(stderr, "%s søk: %s\n", findInfo == arg ? "OK" : "AVVIK", findInfo.c_str());
    else if (cmd == "diff") goDiff(std::atoi(arg.c_str()) - 1);
    else if (cmd == "diffis") { const std::string t = std::to_string(cmp.i + 1) + " av " + std::to_string(cmp.b.size()); std::fprintf(stderr, "%s forskjell %s\n", t == arg ? "OK" : "AVVIK", t.c_str()); }
    else if (cmd == "copydiff") copyDiff(std::atoi(arg.c_str()));
    else if (cmd == "back") back();
    // writefile FIL TEKST: en annen har lagret filen. Tiden settes fram, for den regnes i hele sekunder
    else if (cmd == "writefile") { auto k = arg.find(' '); const std::string f = arg.substr(0, k); files::writeAtomic(f, unescape(arg.substr(k + 1))); static int n = 0; std::error_code ec; const auto p = std::filesystem::u8path(f); std::filesystem::last_write_time(p, std::filesystem::last_write_time(p, ec) + std::chrono::seconds(5 * ++n), ec); }
    else if (cmd == "mkprog") {  // mkprog N FIL: N matebevegelser uten F på hver sin linje, og så en utenfor X400
      int n = 0, k = 0; std::sscanf(arg.c_str(), "%d %n", &n, &k);
      std::string t = "%\nO7100 (LANGT)\nG21 G90 G95 G18 G54\nT0101 (CNMG 120408)\nG97 S1000 M3\nG0 X100. Z5.\n";
      for (int i = 0; i < n; i++) t += "G1 X" + std::to_string(90 - i % 7) + ". Z-" + std::to_string(1 + i / 100) + ".\n";
      if (!files::writeAtomic(arg.substr((size_t)k), t + "G0 Z50.\nX500.\nM30\n%\n")) std::fprintf(stderr, "AVVIK %s\n", s.c_str());
    }
    else if (cmd == "mkfiles") {  // N MAPPE: N små programmer, der bare det siste er nytt
      int n = 0, k = 0; std::sscanf(arg.c_str(), "%d %n", &n, &k);
      const auto dir = std::filesystem::u8path(arg.substr((size_t)k)); std::filesystem::create_directories(dir);
      for (int i = 0; i < n; i++) { const auto f = dir / (i + 1 < n ? "p" + std::to_string(i) + ".nc" : std::string("nyest.nc")); files::writeAtomic(f.u8string(), "%\n%\n"); if (i + 1 < n) std::filesystem::last_write_time(f, std::filesystem::file_time_type::clock::now() - std::chrono::hours(48)); }
    }
    // ekte mus: move X Y, down og up [knapp], wheel N, tap X Y [knapp] (flytt, trykk og slipp), wtap X Y: i dialogen eller
    // verktøyvinduet som ligger øverst, negative tall fra høyre og nedre kant. chars TEKST: tegn til feltet som har fokus
    else if (cmd == "move") { float x = 0, y = 0; std::sscanf(arg.c_str(), "%f %f", &x, &y); ImGui::GetIO().AddMousePosEvent(x, y); wait = 2; return; }
    else if (cmd == "down" || cmd == "up") { ImGui::GetIO().AddMouseButtonEvent(std::atoi(arg.c_str()), cmd == "down"); wait = 2; return; }
    else if (cmd == "tap") { int x = 0, y = 0, b = 0; std::sscanf(arg.c_str(), "%d %d %d", &x, &y, &b); const std::string k = " " + std::to_string(b); steps.insert(steps.begin() + si, {"move " + std::to_string(x) + " " + std::to_string(y), "down" + k, "up" + k}); continue; }
    else if (cmd == "wtap") { int x = 0, y = 0; std::sscanf(arg.c_str(), "%d %d", &x, &y); if (const ImGuiWindow* t = topWin()) steps.insert(steps.begin() + si, "tap " + std::to_string((int)t->Pos.x + x + (x < 0 ? (int)t->Size.x : 0)) + " " + std::to_string((int)t->Pos.y + y + (y < 0 ? (int)t->Size.y : 0))); else std::fprintf(stderr, "AVVIK ingen vindu\n"); continue; }
    else if (cmd == "ctrl") { ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, arg == "1"); wait = 2; return; }
    else if (cmd == "wheel") { ImGui::GetIO().AddMouseWheelEvent(0, (float)std::atof(arg.c_str())); wait = 2; return; }
    else if (cmd == "chars") { ImGui::GetIO().AddInputCharactersUTF8(arg.c_str()); wait = 2; return; }
    // timeis MIN: tiden for programmet som vises. nameis NAVN. samefile FIL FIL
    else if (cmd == "timeis") { const double t = sim && sim->docId == cur()->id ? sim->m->time : -1; std::fprintf(stderr, "%s tiden for %s er %.4f\n", std::fabs(t - std::atof(arg.c_str())) < 1e-4 ? "OK" : "AVVIK", cur()->name.c_str(), t); }
    else if (cmd == "nameis") std::fprintf(stderr, "%s programmet er %s\n", cur()->name == arg ? "OK" : "AVVIK", cur()->name.c_str());
    else if (cmd == "samefile") {
      const auto k = arg.find(' '); std::string a, b;
      const bool ok = k != std::string::npos && files::read(arg.substr(0, k), a) && files::read(arg.substr(k + 1), b) && a == b;
      std::fprintf(stderr, "%s %s\n", ok ? "OK" : "AVVIK", s.c_str());
    }
    else if (cmd == "ribbon") { O.ribbon = arg; O.ribbonMin = false; }
    else if (cmd == "dest") { auto k = arg.find(' '); Dest d; d.name = arg.substr(0, k); d.dir = arg.substr(k + 1); d.nameMode = 1; d.ext = ".EIA"; O.dests.push_back(d); }
    else if (cmd == "sel") { int a = 0, b = 0; std::sscanf(arg.c_str(), "%d %d", &a, &b); ed().selectRange({a - 1, 0}, {b, 0}); }
    else if (cmd == "selsim") { selSim = true; applySel(); }
    else if (cmd == "col") { O.col = std::atoi(arg.c_str()); plot.col = O.col; plot.refresh(); }
    else if (cmd == "sheet") saveSheet(arg);
    else if (cmd == "png") savePlot(arg);
    else if (cmd == "csv") writeTools(arg);
    else if (cmd == "dbg") { dbgOn = true; }
    else if (cmd == "dbgstep") { dbgStep(std::atoi(arg.c_str())); std::fprintf(stderr, "dbg: tpos %d linje %d: %s\n", tpos, tpos > 0 && sim ? sim->m->tl[tpos - 1] + 1 : 0, dbgMsg.c_str()); }
    else if (cmd == "dbgis") { const int l = tpos > 0 && sim ? sim->m->tl[(size_t)tpos - 1] + 1 : 0; std::fprintf(stderr, "%s feilsøkeren står på linje %d: %s\n", l == std::atoi(arg.c_str()) ? "OK" : "AVVIK", l, dbgMsg.c_str()); }
    else if (cmd == "watch") { O.watches.push_back(arg); }
    else if (cmd == "cond") { O.dbgCond = arg; O.dbgCondOn = !arg.empty(); }
    else if (cmd == "calc") { calcQ = arg; }
    else if (cmd == "foldall") { cur()->text.foldAll(true); std::fprintf(stderr, "bretting: %zu områder\n", cur()->text.folds.size()); }
    else if (cmd == "unfoldall") { cur()->text.foldAll(false); }
    else if (cmd == "matsim") {
      O.matSim = arg != "0"; cutUpdate();
      for (int k = 0; k < 600 && solidPending; k++) { std::this_thread::sleep_for(std::chrono::milliseconds(50)); cutUpdate(); }
      std::fprintf(stderr, "solid emne: %s, %zu treff, %.0f ms, %d steg utelatt\n", matActive() ? "på" : "av", matHits.size(), matMs, solidRun ? solidRun->skipped : 0);
    }
    // bgfail NAVN: arbeid med det navnet feiler til bgfail kalles uten navn. bgcheck TEKST: statusen, meldingen eller modellfeilen skal ha teksten
    else if (cmd == "bgfail") { bg::failIn = nullptr; for (const char* n : {"emne", "nett", "visning", "modell", "tilpasning", "stikkstål", "mappe", "historikk", "tråd"}) if (arg == n) bg::failIn = n; if (!arg.empty() && !bg::failIn.load()) std::fprintf(stderr, "AVVIK ukjent bakgrunnsarbeid %s\n", arg.c_str()); }
    else if (cmd == "bgcheck") { const std::string t = solidStatus() + " | " + msgText + " | " + modelErr; std::fprintf(stderr, "%s bakgrunn: %s\n", (arg.empty() ? solidErr.empty() && !plot.meshErr && modelErr.empty() : t.find(arg) != std::string::npos) ? "OK" : "AVVIK", t.c_str()); }
    else if (cmd == "section") { O.section = arg != "0"; plot.section = O.section; for (auto& v : plot.vs) v.dirty = true; }
    else if (cmd == "toolwin") { toolWin = true; toolSel.clear(); for (size_t i = 0; i < tnames.size(); i++) if (!arg.empty() && (tnames[i] + " " + ttexts[i]).find(arg) != std::string::npos) toolSel = toolKey(tnames[i], ttexts[i]); }
    else if (cmd == "model") { modelWin = true; openModel(arg); }
    else if (cmd == "fit") {
      for (int k = 0; k < 1200 && loadJob && !loadJob->done; k++) std::this_thread::sleep_for(std::chrono::milliseconds(50));
      modelUpdate();
      for (int k = 0; k < 1200 && fitJob && !fitJob->done; k++) std::this_thread::sleep_for(std::chrono::milliseconds(50));
      modelUpdate(); if (!cur()->model) { wait = 3; return; }
      auto& r = *cur()->model;
      if (modelRaw) std::fprintf(stderr, "modell: step %d, %d legemer, %d flater, %d feil, %zu trekanter\n", modelRaw->step, modelRaw->info.solids, modelRaw->info.faces, modelRaw->info.bad, modelRaw->p.size() / 3);
      if (!modelErr.empty()) std::fprintf(stderr, "modellfeil: %s\n", modelErr.c_str());
      std::fprintf(stderr, "tilpasning: %.3f akse %d c %.2f z %.3f\n", fitScore, r.axis, r.c, r.z);
    }
    else if (cmd == "spill") {  // fram og tilbake mellom to stillinger 60 ganger i sekundet, til emnet på skjermen har fulgt med
      int a = 1, b = 2, k = 0; std::sscanf(arg.c_str(), "%d %d", &a, &b);
      const int from = plot.solidPos;
      for (; k < 1200 && plot.solidPos == from; k++) { setT(k % 2 ? b : a, true); plot.pollMesh(); std::this_thread::sleep_for(std::chrono::milliseconds(16)); }
      std::fprintf(stderr, "%s emnet under avspilling: fra %d til %d etter %d stillinger\n", plot.solidPos != from ? "OK" : "AVVIK", from, plot.solidPos, k);
    }
    else if (cmd == "devlineis") { const int l = devLine(); std::fprintf(stderr, "%s dypest skåret på linje %d\n", l == std::atoi(arg.c_str()) ? "OK" : "AVVIK", l); }  // linjen i modellvinduet
    else if (cmd == "devwait") { static int k = 0; if (plot.devBusy() && k++ < 4000) { si--; wait = 1; std::this_thread::sleep_for(std::chrono::milliseconds(20)); return; } if (k > 4000) std::fprintf(stderr, "AVVIK avviket ble aldri ferdig målt\n"); k = 0; auto& s = plot.dev; std::fprintf(stderr, "avvik: ok %d innen %.2f mer %.2f mindre %.2f maks %.3f %.3f linje %d\n", s.ok, 100 * s.in / std::max(1e-9, s.area), 100 * s.more / std::max(1e-9, s.area), 100 * s.less / std::max(1e-9, s.area), s.maxMore, s.maxLess, devLine()); static int l0 = 0; if (!arg.empty() && devLine() != l0 + std::atoi(arg.c_str())) std::fprintf(stderr, "AVVIK linjen som skar dypest: %d, var %d, skal flytte seg %s\n", devLine(), l0, arg.c_str()); l0 = devLine(); }  // tallet: så langt skal linjen som skar dypest, ha flyttet seg siden sist
    else if (cmd == "zoom") plot.zoomTool((float)std::atof(arg.c_str()));
    else if (cmd == "fit3") plot.fit();
    else if (cmd == "hold") plot.holdMode = std::atoi(arg.c_str());
    else if (cmd == "yaw") { std::sscanf(arg.c_str(), "%f %f", &plot.yaw, &plot.pitch); for (auto& v : plot.vs) v.dirty = true; }
    else if (cmd == "grooves") { if (solidPending) { si--; wait = 1; std::this_thread::sleep_for(std::chrono::milliseconds(20)); return; } static bool on = false; if (!on) { on = true; fitGrooves(); } if (grvJob) { si--; wait = 1; std::this_thread::sleep_for(std::chrono::milliseconds(20)); return; } on = false; }
    else if (cmd == "subl") { if (cur()->stock) { cur()->stock->subL = std::atof(arg.c_str()); cutUpdate(); } }
    else if (cmd == "scol") setSolidCol(std::max(0, std::min(2, std::atoi(arg.c_str()))));
    else if (cmd == "stl") exportStl(arg);
    else if (cmd == "modelmove") { if (cur()->model) { cur()->model->z += std::atof(arg.c_str()); modelUpdate(); } }
    else if (cmd == "toolcat") { toolCat = true; toolFind = arg; }
    else if (cmd == "toolset") { ToolDef d = toolDefFromText(arg); d.src = 2; O.tools[toolSel] = d; toolsRev++; cutUpdate(); }
    // toolang VINKEL [SIDE]: skjæret mot holderen (-1: fra banen). dirgis HOLDER SKJÆR: vinklene fra Z i første operasjon med verktøyet
    else if (cmd == "toolang") { double a = -1; int k = 0; std::sscanf(arg.c_str(), "%lf %d", &a, &k); for (size_t i = 0; i < tdefs.size(); i++) if (toolKey(tnames[i], ttexts[i]) == toolSel) { ToolDef d = tdefs[i]; d.src = 2; d.known = true; d.sa = a; d.saSide = k; if (a >= 0) d.kr = 0; O.tools[toolSel] = d; break; } toolsRev++; cutUpdate(); }
    // toolhold KODE: holder fra listen (som i vinduet). toolref N: programmert punkt. sumis TEKST: målene som vises i listen
    else if (cmd == "toolhold" || cmd == "toolref") {
      bool hit = false;
      for (size_t i = 0; i < tdefs.size() && !hit; i++) if (toolKey(tnames[i], ttexts[i]) == toolSel) {
        ToolDef d = tdefs[i]; d.src = 2; d.known = true;
        if (cmd == "toolref") { d.ref = std::atoi(arg.c_str()); hit = true; }
        else for (auto& h : turnHolders()) if (!hit && std::string(h.code).find(arg) != std::string::npos) { applyHolder(d, h, d.sa >= 0); hit = true; }
        if (hit) O.tools[toolSel] = d;
      }
      if (!hit) std::fprintf(stderr, "AVVIK %s: fant ikke %s\n", cmd.c_str(), arg.c_str());
      toolsRev++; cutUpdate();
    }
    else if (cmd == "sumis") { std::string s; for (size_t i = 0; i < tdefs.size(); i++) if (toolKey(tnames[i], ttexts[i]) == toolSel) s = toolSummary(tdefs[i]); std::fprintf(stderr, "%s %s\n", s == arg ? "OK" : "AVVIK", s.c_str()); }
    else if (cmd == "dirgis") {
      double b = 0, w = 0; std::sscanf(arg.c_str(), "%lf %lf", &b, &w);
      const TurnShape* q = nullptr;
      if (solidRun) for (auto& s : solidRun->shapes) if (!q && s.tool >= 0 && s.tool < (int)tdefs.size() && toolKey(tnames[(size_t)s.tool], ttexts[(size_t)s.tool]) == toolSel) q = &s;
      const double gb = q ? q->base * 180 / PI : 1e9, gw = q ? q->dir * 180 / PI : 1e9;
      std::fprintf(stderr, "%s holder %.1f skjær %.1f\n", std::fabs(gb - b) < 0.6 && std::fabs(gw - w) < 0.6 ? "OK" : "AVVIK", gb, gw);
    }
    else if (cmd == "guess") { if (sim && sim->m) { auto g = guessStock(*sim->m, &tdefs); Stock k; if (g.box) suggestStock(k); else { k.d = g.d; k.l = g.l; k.z = g.z; k.subL = g.subL; k.sub = g.hasSub; } cur()->stock = k; plotExtra(); if (g.box) std::fprintf(stderr, "emne: X%.0f–%.0f Y%.0f–%.0f Z%.0f–%.0f\n", k.x0, k.x1, k.y0, k.y1, k.z0, k.z1); else std::fprintf(stderr, "emne: d %.1f l %.1f z %.1f avstand %.1f\n", g.d, g.l, g.z, g.subL); } }
    else if (cmd == "verts") {  // høyst så mange hjørner i vinduet: lange baner skal ligge ferdige på skjermkortet
      const int k = ImGui::GetIO().MetricsRenderVertices;
      std::fprintf(stderr, "%s vinduet: %d hjørner\n", k <= std::atoi(arg.c_str()) ? "OK" : "AVVIK", k);
    }
    else if (cmd == "comp") { O.showComp = arg != "0"; cutUpdate(); size_t n = 0; for (auto& c : plot.comp) n += c.st.size(); std::fprintf(stderr, "kompensert bane: %zu deler, %zu punkter\n", plot.comp.size(), n); }
    else if (cmd == "snip") { snipReq = true; }
    else if (cmd == "tools") { for (auto& t : tinfo) std::fprintf(stderr, "  %s r=%.3f type=%d %s [%s]\n", t.name.c_str(), t.geo.r, t.geo.kind, t.geo.src.c_str(), t.text.c_str()); }
    else if (cmd == "mark") { ed().setCursor({std::atoi(arg.c_str()) - 1, 0}); toggleMark(); }
    else if (cmd == "hopmark") { hopMark(std::atoi(arg.c_str())); std::fprintf(stderr, "bokmerke: linje %d av %zu\n", ed().cur.line + 1, cur()->text.marks.size()); }
    else if (cmd == "searchall") { allFind = true; allQ = arg; searchAll(); std::fprintf(stderr, "søk i alle: %zu treff\n", allHits.size()); }
    else if (cmd == "simro") { if (changedAt >= 0 || simPending() || !fresh()) { si--; wait = 1; return; } }  // simuleringen er av teksten som vises, men emnet kan være under arbeid
    else if (cmd == "fixlineis") { const int l = fixProbs.empty() ? 0 : fixProbs[0].line + 1; std::fprintf(stderr, "%s første treff i kjoksen: linje %d\n", l == std::atoi(arg.c_str()) ? "OK" : "AVVIK", l); }
    else if (cmd == "posmarks") { posMarksUpdate(); int e = 0; for (auto& q : posMarks) e += q.sev == 0; std::fprintf(stderr, "feilmerker: %zu, %d feil\n", posMarks.size(), e); }
    else if (cmd == "probhas") { bool f = false; for (auto& p : allProbs()) f = f || p.msg.find(arg) != std::string::npos; std::fprintf(stderr, "%s kontroll: %s\n", f ? "OK" : "AVVIK", arg.c_str()); }
    // bp LINJE: stoppunkt av og på. marksis A,B C: bokmerker på linje A og B, og stoppunkt på C. «-» er ingen
    else if (cmd == "bp") { auto& m = cur()->text.stops; const int l = std::atoi(arg.c_str()) - 1; if (!m.erase(l)) m.insert(l); }
    else if (cmd == "marksis") {
      std::string got;
      for (auto* m : {&cur()->text.marks, &cur()->text.stops}) { std::string t; for (int l : *m) t += (t.empty() ? "" : ",") + std::to_string(l + 1); got += (got.empty() ? "" : " ") + (t.empty() ? "-" : t); }
      std::fprintf(stderr, "%s merker: %s\n", got == arg ? "OK" : "AVVIK", got.c_str());
    }
    // unsavedis N: så mange programmer det blir spurt om ved lukking. closeapp: trykk på krysset. wbtn X Y: klikk i dialogen, målt fra hjørnet
    else if (cmd == "unsavedis") { const size_t n = unsaved(saveSession()).size(); std::fprintf(stderr, "%s spør om %zu\n", n == (size_t)std::atoi(arg.c_str()) ? "OK" : "AVVIK", n); }
    else if (cmd == "closeapp") { requestQuit(); wait = 4; return; }
    else if (cmd == "closedoc") { closeDoc(cur()); wait = 4; return; }
    else if (cmd == "saveall") { saveAll(); wait = 4; return; }
    else if (cmd == "wbtn") {
      float x = 0, y = 0; std::sscanf(arg.c_str(), "%f %f", &x, &y);
      const ImGuiWindow* t = ImGui::GetTopMostPopupModal();
      if (!t) { std::fprintf(stderr, "AVVIK ingen dialog\n"); continue; }
      ImGuiIO& q = ImGui::GetIO();  // ImGui deler hendelsene på flere bilder
      q.AddMousePosEvent(t->Pos.x + x, t->Pos.y + y); q.AddMouseButtonEvent(0, true); q.AddMouseButtonEvent(0, false);
      wait = 6; return;
    }
    // putfile FIL TEKST og filehas FIL TEKST, med \n og \r i teksten
    else if (cmd == "putfile" || cmd == "filehas" || cmd == "filenot") {
      const auto k = arg.find(' '); const std::string f = arg.substr(0, k); std::string q, t;
      if (k != std::string::npos) q = arg.substr(k + 1);
      for (auto [a, b] : {std::make_pair("\\n", "\n"), std::make_pair("\\r", "\r")}) for (size_t i; (i = q.find(a)) != std::string::npos;) q.replace(i, 2, b);
      if (cmd == "putfile") {  // som om et annet program lagret filen litt senere (tiden regnes i hele sekunder)
        static int n = 0; std::error_code ec; const auto p = std::filesystem::u8path(f);
        std::filesystem::create_directories(p.parent_path(), ec);
        if (!files::writeAtomic(f, q)) std::fprintf(stderr, "AVVIK fikk ikke skrevet %s\n", f.c_str());
        std::filesystem::last_write_time(p, std::filesystem::file_time_type::clock::now() + std::chrono::seconds(2 * ++n), ec);
      }
      else std::fprintf(stderr, "%s %s\n", files::read(f, t) && (t.find(q) != std::string::npos) == (cmd == "filehas") ? "OK" : "AVVIK", s.c_str());
    }
    else if (cmd == "job") { const auto k = arg.find(' '); saveJob(cur(), {{arg.substr(0, k), arg.substr(k + 1)}}); }
    else if (cmd == "eolis") std::fprintf(stderr, "%s linjeslutt: %s\n", cur()->eol == arg ? "OK" : "AVVIK", cur()->eol.c_str());
    else if (cmd == "stockis") { const double v = cur()->stock ? cur()->stock->d : 0; std::fprintf(stderr, "%s emne: %g\n", std::fabs(v - std::atof(arg.c_str())) < 1e-6 ? "OK" : "AVVIK", v); }
    else if (cmd == "powercut") std::_Exit(0);  // strømmen går: ingenting blir lagret ved avslutningen
#ifdef __linux__
    // other STEG | STEG: et vindu til med de samme innstillingene, mens dette er åpent
    else if (cmd == "other") {
      std::string t = arg, me = std::filesystem::read_symlink("/proc/self/exe").string();
      for (size_t i; (i = t.find(" | ")) != std::string::npos;) t.replace(i, 3, "\n");
      files::writeAtomic(testScript + ".vindu2", t + "\nquit\n");
      if (std::system(("'" + me + "' --test '" + testScript + ".vindu2'").c_str())) std::fprintf(stderr, "AVVIK det andre vinduet feilet\n");
    }
#endif
    else if (cmd == "quit") { quit = true; return; }
    else std::fprintf(stderr, "AVVIK ukjent kommando i testskriptet: %s\n", cmd.c_str());
    wait = 3;
    return;
  }
  quit = true;
}

// user: bildene brukeren har bedt om (av plottet), ellers testskriptets
static void takeShots(int fbw, int fbh, bool user) {
  std::vector<Shot> L, rest;
  for (auto& q : gPending) (user == (q.done != nullptr) ? L : rest).push_back(q);
  gPending = rest;
  for (auto& [path, r, done] : L) {
    if (done) {
      const ImVec2 a = gApp->plotMin, b = gApp->plotMax;
      if (gApp->plotFrame != gApp->frame || b.x - a.x < 2 || b.y - a.y < 2) { done(false); continue; }  // plottet er ikke tegnet
      r = ImVec4(a.x, a.y, b.x, b.y);
    }
    std::vector<unsigned char> px((size_t)fbw * fbh * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, fbw, fbh, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    float sx = fbw / ImGui::GetIO().DisplaySize.x;
    int x0 = 0, y0 = 0, x1 = fbw, y1 = fbh;
    if (r.z > r.x) { x0 = (int)(r.x * sx); y0 = (int)(r.y * sx); x1 = (int)(r.z * sx); y1 = (int)(r.w * sx); }
    x0 = std::max(0, x0); y0 = std::max(0, y0); x1 = std::min(fbw, x1); y1 = std::min(fbh, y1);
    int w = x1 - x0, h = y1 - y0;
    std::vector<unsigned char> out((size_t)w * h * 4);
    for (int y = 0; y < h; y++) std::memcpy(&out[(size_t)y * w * 4], &px[((size_t)(fbh - 1 - (y0 + y)) * fbw + x0) * 4], (size_t)w * 4);
    for (size_t i = 3; i < out.size(); i += 4) out[i] = 255;
    bool ok = w > 0 && h > 0 && writePng(path, w, h, out.data());
    if (done) done(ok);
    else std::fprintf(stderr, "skjermbilde %s %s\n", path.c_str(), ok ? "ok" : "feilet");
  }
}

void Plot::savePng(const std::string& path, std::function<void(bool)> done) { gPending.push_back({path, ImVec4(), std::move(done)}); }

// Tegner bare hovedvinduet, uten dialoger, verktøyvinduer og hjelpetekster, så de ikke blir med på bildet av plottet
static void renderMain() {
  ImDrawData d = *ImGui::GetDrawData();
  d.CmdLists.clear();
  d.TotalVtxCount = d.TotalIdxCount = 0;
  for (ImDrawList* l : ImGui::GetDrawData()->CmdLists) if (l->_OwnerName && !std::strncmp(l->_OwnerName, "##main", 6)) { d.CmdLists.push_back(l); d.TotalVtxCount += l->VtxBuffer.Size; d.TotalIdxCount += l->IdxBuffer.Size; }
  d.CmdListsCount = d.CmdLists.Size;
  ImGui_ImplOpenGL3_RenderDrawData(&d);
}

// Er det nok av tittellinjen på en skjerm som er koblet til, til at vinduet kan flyttes?
static bool onScreen(int x, int y, int w) {
  int n = 0;
  GLFWmonitor** m = glfwGetMonitors(&n);
  for (int i = 0; i < n; i++) {
    int mx, my, mw, mh;
    glfwGetMonitorWorkarea(m[i], &mx, &my, &mw, &mh);
    if (std::min(x + w, mx + mw) - std::max(x, mx) >= 100 && y >= my - 5 && y < my + mh - 40) return true;
  }
  return false;
}

// Tar ut det i køen som ikke kan utføres i samme bilde som det foran, så det kommer i neste. ImGui ser bare på om Ctrl, Shift og
// Alt er nede når bildet er ferdig, og vet ikke om Tab kom før eller etter tegnene. Henger programmet litt, ble ellers Ctrl+S til S
// når Ctrl ble sluppet i samme bilde, og et tegn skrevet rett før Ctrl ble borte
static ImVector<ImGuiInputEvent> holdBack() {
  ImVector<ImGuiInputEvent>&q = ImGui::GetCurrentContext()->InputEventsQueue, late;
  bool act = false, text = false, tab = false;
  for (int i = 0; i < q.Size; i++) {
    const ImGuiInputEvent& e = q[i];
    const bool key = e.Type == ImGuiInputEventType_Key, ch = e.Type == ImGuiInputEventType_Text, isTab = key && e.Key.Down && e.Key.Key == ImGuiKey_Tab;
    const bool mod = key && ((e.Key.Key >= ImGuiKey_LeftCtrl && e.Key.Key <= ImGuiKey_RightSuper) || (e.Key.Key & ImGuiMod_Mask_));
    if ((mod && act) || (isTab && text) || (ch && tab)) { for (int k = i; k < q.Size; k++) late.push_back(q[k]); q.resize(i); break; }
    act = act || ch || (key && e.Key.Down && !mod) || (e.Type == ImGuiInputEventType_MouseButton && e.MouseButton.Down) || e.Type == ImGuiInputEventType_MouseWheel;
    text = text || ch; tab = tab || isTab;
  }
  return late;
}

// Norsk når systemet er på norsk, ellers engelsk
static std::string systemLang() {
#ifdef _WIN32
  return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_NORWEGIAN ? "nb" : "en";
#else
  for (const char* k : {"LC_ALL", "LC_MESSAGES", "LANG"}) if (const char* v = std::getenv(k); v && *v) { const std::string l = lower(v).substr(0, 2); return l == "nb" || l == "nn" || l == "no" ? "nb" : "en"; }
  return "en";
#endif
}

int main(int argc, char** argv) {
  std::vector<std::string> args;
#ifdef _WIN32
  {  // argumenter som UTF-8
    int n = 0;
    LPWSTR* w = CommandLineToArgvW(GetCommandLineW(), &n);
    for (int i = 1; i < n; i++) {
      int l = WideCharToMultiByte(CP_UTF8, 0, w[i], -1, nullptr, 0, nullptr, nullptr);
      std::string s(l > 0 ? l - 1 : 0, 0);
      WideCharToMultiByte(CP_UTF8, 0, w[i], -1, &s[0], l, nullptr, nullptr);
      args.push_back(s);
    }
    LocalFree(w);
  }
#else
  for (int i = 1; i < argc; i++) args.push_back(argv[i]);
#endif
  bg::wakeFn = [] { glfwPostEmptyEvent(); };
  glfwSetErrorCallback([](int c, const char* d) { std::fprintf(stderr, "GLFW %d: %s\n", c, d); });
  if (!glfwInit()) return 1;
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif
  App app;
  gApp = &app;
  app.cfgDir = files::configDir();
  lang::english((const char*)en_json);
  bool test = std::find(args.begin(), args.end(), "--test") != args.end();
  if (test) std::atexit([] { std::fprintf(stderr, "test: slutt\n"); });  // det siste programmet gjør. Står den i loggen, avsluttet programmet selv
  if (!test) setLanguage(app.O, systemLang());  // første start. Er det lagret innstillinger, bestemmer de
  app.readMachines(true);
  app.loadSettings();
  for (auto& f : app.machMoved) app.note(std::string(tr("En endret fil i mappen «standard» er flyttet opp og gjelder nå som egen maskin: ")) + f + ".");
  if (!app.machErr.empty()) {  // på språket som er valgt
    app.readMachines(true);
    for (auto& e : app.machErr) app.note(tr("Maskinfilen ") + e.file + tr(" er ikke i bruk: ") + e.msg + ".");
  }
  glfwWindowHint(GLFW_MAXIMIZED, app.O.winMax ? GLFW_TRUE : GLFW_FALSE);
  if (test) { app.O.winW = 1500; app.O.winH = 920; }
  GLFWwindow* win = glfwCreateWindow(app.O.winW, app.O.winH, "ChipHappens", nullptr, nullptr);
  if (!win) {
    std::fprintf(stderr, "%s\n", tr("ChipHappens trenger OpenGL 3.3. Oppdater grafikkdriveren."));
#ifdef _WIN32
    MessageBoxW(nullptr, i18n::en ? L"ChipHappens needs OpenGL 3.3. Update the graphics driver." : L"ChipHappens trenger OpenGL 3.3. Oppdater grafikkdriveren.", L"ChipHappens", MB_ICONERROR);
#endif
    return 1;
  }
  if (!app.O.winMax && !test && onScreen(app.O.winX, app.O.winY, app.O.winW)) glfwSetWindowPos(win, app.O.winX, app.O.winY);
  app.window = win;
  glfwMakeContextCurrent(win);
  glfwSwapInterval(1);
  ncglLoad();
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
  io.ConfigWindowsMoveFromTitleBarOnly = true;
  float xs = 1, ys = 1;
  glfwGetWindowContentScale(win, &xs, &ys);
#ifdef __linux__
  xs = 1;  // Linux: GLFW gir bildepunkter, skaleres med innstillingen
#endif
  app.scale = std::max(1.0f, xs) * app.O.ui;
  ImGui_ImplGlfw_InitForOpenGL(win, true);
  ImGui_ImplOpenGL3_Init("#version 330 core");
  app.init(args);
  glfwSetDropCallback(win, [](GLFWwindow*, int n, const char** p) { for (int i = 0; i < n; i++) gDropped.push_back(p[i]); });
  glfwSetWindowCloseCallback(win, [](GLFWwindow* w) { glfwSetWindowShouldClose(w, GLFW_FALSE); gApp->requestQuit(); });
  float lastScale = app.O.ui;
  // Etter en tast eller et klikk må det tegnes flere ganger: markøren flyttes i ett bilde, rullingen settes i det neste og
  // gjelder først i det tredje. Uten dette ruller teksten først når ventetiden under er ute
  int extra = 3;
  while (!glfwWindowShouldClose(win) && !app.quit) {
    if (app.playing || app.simPending() || app.changedAt >= 0 || !app.testScript.empty() || app.worker.joinable() || extra > 0) glfwPollEvents();
    else glfwWaitEventsTimeout(ImGui::IsAnyMouseDown() ? 0.015 : 0.5);  // knappen holdt nede: merking under vinduet ruller
    if (!ImGui::GetCurrentContext()->InputEventsQueue.empty()) extra = 3; else if (extra > 0) extra--;
    if (app.O.ui != lastScale) {  // ny størrelse på grensesnittet
      app.scale = std::max(1.0f, xs) * app.O.ui;
      app.applyTheme();
      lastScale = app.O.ui;
    }
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    const ImVector<ImGuiInputEvent> late = holdBack();
    ImGui::NewFrame();
    for (auto& e : late) ImGui::GetCurrentContext()->InputEventsQueue.push_back(e);
    app.frameUI();
    ImGui::Render();
    int fw, fh;
    glfwGetFramebufferSize(win, &fw, &fh);
    glViewport(0, 0, fw, fh);
    ImVec4 bg = col4(TH.bg);
    glClearColor(bg.x, bg.y, bg.z, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    if (std::any_of(gPending.begin(), gPending.end(), [](const Shot& q) { return q.done != nullptr; })) {
      renderMain();
      takeShots(fw, fh, true);
      glClear(GL_COLOR_BUFFER_BIT);
    }
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    if (!gPending.empty()) takeShots(fw, fh, false);
    glfwSwapBuffers(win);
    if (!gShotPath.empty() && app.frame == 40) { gPending.push_back({gShotPath, ImVec4(0, 0, 0, 0)}); }
    if (!gShotPath.empty() && app.frame > 42) app.quit = true;
  }
  // husk vindusstørrelse. Lukkes det mens det er minimert, gir Windows størrelsen 0 og en plass utenfor skjermen: da gjelder den forrige
  const bool mini = glfwGetWindowAttrib(win, GLFW_ICONIFIED);
  if (!mini) app.O.winMax = glfwGetWindowAttrib(win, GLFW_MAXIMIZED);
  if (!mini && !app.O.winMax) { glfwGetWindowSize(win, &app.O.winW, &app.O.winH); glfwGetWindowPos(win, &app.O.winX, &app.O.winY); }
  app.shutdown();
  bg::wakeFn = nullptr;
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();
  glfwDestroyWindow(win);
  glfwTerminate();
  return 0;
}

#ifdef _WIN32
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) { return main(__argc, __argv); }
#endif
