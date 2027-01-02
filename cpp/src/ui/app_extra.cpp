// ChipHappens: solid emne, verktøy, bretting, makro-feilsøker, kodesnutter, historikk og jobbinfo
#include <algorithm>
#include <chrono>
#include <thread>
#include <cmath>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <regex>

#include "../engine/analyze.h"
#include "app.h"
#include "background.h"
#include "checks.h"
#include "dbgvalue.h"
#include "../../third_party/pfd/portable-file-dialogs.h"
#include "files.h"
#include "history.h"
#include "icons.h"
#include "imgui_stdlib.h"
#include "theme.h"
#include "../engine/i18n.h"

using namespace nc;
namespace fs = std::filesystem;

bool chip(const char* label, bool on);

namespace {
fs::path u8p(const std::string& s) {
#if defined(__cpp_char8_t)
  return fs::path(std::u8string(s.begin(), s.end()));
#else
  return fs::u8path(s);
#endif
}
double msNow() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
bool commentOnly(const std::string& l) {
  std::string t = trim(l);
  if (t.empty()) return false;
  return t[0] == '(' || t[0] == ';';
}
bool setupOnly(const std::string& l) {  // bare G-koder og N, ingen akser eller verktøy
  std::string t = upper(trim(l));
  if (t.empty()) return false;
  for (size_t i = 0; i < t.size(); i++) {
    char c = t[i];
    if (c == '(') break;
    if (isAlpha(c) && c != 'G' && c != 'N') return false;
  }
  return true;
}
}  // namespace

/* ---------- Solid emne og kompensert bane ---------- */
std::string App::solidStatus() const {
  if (!solidErr.empty()) return tr("Solid emne: ") + solidErr;
  if (plot.meshErr) return std::string(tr("Visning av emnet: ")) + plot.meshErr;
  if (solidPending) return tr("Beregner emnet … ") + std::to_string((int)(solidPending->progress * 100)) + " %";
  if (O.matSim && sim && sim->m && !solidRun) { const Document* d = nullptr; for (auto& x : docs) if (x->id == sim->docId) d = x.get(); if (!d || !d->stock || !d->stock->on) return tr("Solid emne: legg inn emnet under Plott → Emne"); }
  return "";
}
void App::solidFail(const char* why) {
  solidErr = why;
  solidRun.reset(); matHits.clear(); bodyHits.clear(); loads.clear(); matMs = 0; plot.setSolid(nullptr);
  msg(std::string(tr("Det solide emnet kunne ikke regnes ut: ")) + why + ".", 12);
}
void App::cutUpdate() {
  // ferdig beregning i bakgrunnen
  if (solidPending && solidPending->done) {
    if (!solidPending->cancel && solidPending->err) {
      solidFail(solidPending->err);
    } else if (!solidPending->cancel) {
      solidRun = solidPending;
      matHits.clear(); matHits.insert(solidRun->hits.begin(), solidRun->hits.end());
      bodyHits.clear(); bodyHits.insert(solidRun->bodyHits.begin(), solidRun->bodyHits.end());
      matMs = solidRun->ms;
      plot.setSolid(solidRun);
      loadStats();
      fixUpdate();
      loadUpdate();
    }
    solidPending.reset();
  }
  Document* d = nullptr;
  if (sim && sim->m) for (auto& x : docs) if (x->id == sim->docId) d = x.get();
  modelUpdate();
  if (!sim || !sim->m || !d) {
    if (!cutKey.empty()) {
      cutKey.clear(); solidErr.clear(); toolProbs.clear(); tinfo.clear(); matHits.clear(); bodyHits.clear(); loads.clear(); plot.setComp({}); plot.tools.clear();
      if (solidPending) solidPending->cancel = true;
      solidPending.reset(); solidRun.reset(); plot.setSolid(nullptr);
    }
    return;
  }
  json k = {sim->gen, O.matSim, O.showComp, toolsRev}, kst = {O.solidFine};
  if (d->stock) { auto& s = *d->stock; kst.push_back({s.on, s.cyl, s.d, s.id, s.l, s.z, s.x0, s.x1, s.y0, s.y1, s.z0, s.z1, s.sub, s.subL, s.subC, s.subMir});
    for (auto& c : s.ch) kst.push_back(c.on ? chuckJson(c) : json(0)); }  // alle feltene, så ingen kan glemmes
  const std::string stockKey = dumpSafe(kst), key = dumpSafe(k) + stockKey;
  if (key == cutKey) return;
  cutKey = key;
  solidErr.clear();
  tdefs = toolDefs(*sim->m, sim->ana.get(), O.toolR, O.tools, &tnames, &ttexts);
  inferGrooves(*sim->m, tdefs);
  toolProbs = O.ckDir ? spinDirProbs(*sim->m, tdefs, ttexts) : std::vector<Prob>{};
  tinfo = toolInfos(*sim->m, sim->ana.get(), O.toolR);
  for (size_t i = 0; i < tinfo.size() && i < tdefs.size(); i++) { if (tdefs[i].src > 0) { tinfo[i].geo.r = compRadius(tdefs[i]); tinfo[i].geo.known = true; } tinfo[i].geo.comp = tdefs[i].comp; }
  auto cps = compensate(*sim->m, tinfo);
  plot.setComp(O.showComp ? cps : std::vector<CompPath>{});
  plot.tools = tdefs;
  // ved endring av verktøy vises det gamle emnet til det nye er klart
  bool want = O.matSim && d->stock && d->stock->on;
  auto run = std::make_shared<SolidRun>();
  run->path = sim->path; run->defs = tdefs; run->comp = std::move(cps);
  run->key = solidKey(*run, stockKey);
  // Kommentarer, S, F og M-koder endrer ikke emnet. Bare linjene og belastningen må regnes på nytt
  if (want && solidRun && solidFresh() && solidRun->key == run->key) {
    if (solidPending) { solidPending->cancel = true; solidPending.reset(); }
    loadStats(); fixUpdate(); loadUpdate();
    for (auto& v : plot.vs) v.dirty = true;
    return;
  }
  const bool going = want && solidPending && solidPending->key == run->key;
  if (!going) { if (solidPending) solidPending->cancel = true; solidPending.reset(); }
  if (!want || !solidRun || !solidFresh()) { solidRun.reset(); fixProbs.clear(); cutL.clear(); loadPk.clear(); loadProbs.clear(); matHits.clear(); bodyHits.clear(); loads.clear(); matMs = 0; plot.setSolid(nullptr); }
  else { loadStats(); fixUpdate(); loadUpdate(); }  // linjene kan ha flyttet seg i den samme endringen
  for (auto& v : plot.vs) v.dirty = true;
  if (!want) return;
  if (going) { solidGen = sim->gen; return; }
  run->chuck[0] = d->stock->ch[0]; run->chuck[1] = d->stock->ch[1];
  if (!d->stock->sub) run->chuck[1].on = false;
  const Stock& st = *d->stock;
  run->xf.on = st.sub; run->xf.L = st.subL; run->xf.C = st.subC; run->xf.mirY = st.subMir;
  try {
    if (st.cyl) run->start.initCyl(st.z, st.l, st.d, st.id, O.solidFine);
    else run->start.initBox(st.x0, st.x1, st.y0, st.y1, st.z0, st.z1, O.solidFine);
  } catch (const std::exception&) { solidFail(bg::reason("emne")); return; }
  if (!run->start.ok) { solidRun.reset(); matHits.clear(); bodyHits.clear(); plot.setSolid(nullptr); return; }
  solidPending = run; solidGen = sim->gen;
  auto s = sim;
  bg::start("emne", [s, run] { runSolid(*run, *s->m); }, [run](const char* why) { run->err = why; run->done = true; });
}

/* ---------- Verktøy i simuleringen ---------- */
namespace {
// Tegning av verktøyet: plate med holder, eller profil av fres/bor
void drawTool(ImDrawList* dl, ImVec2 a, ImVec2 b, const ToolDef& d, const TurnShape* sh, float scale) {
  ImU32 bg = TH.dark ? IM_COL32(30, 34, 40, 255) : IM_COL32(246, 248, 250, 255), body = TH.dark ? IM_COL32(96, 106, 120, 255) : IM_COL32(178, 188, 200, 255), cut = IM_COL32(226, 178, 60, 255), ln = TH.dark ? IM_COL32(220, 226, 234, 255) : IM_COL32(40, 48, 58, 255);
  dl->AddRectFilled(a, b, bg, 4 * scale);
  dl->AddRect(a, b, TH.ln, 4 * scale);
  dl->PushClipRect(a, b, true);
  float W = b.x - a.x, H = b.y - a.y;
  using P2 = std::array<double, 2>;
  if (d.turning()) {
    std::vector<P2> poly;
    double cz = 0, cr = 0;
    if (sh && !sh->poly.empty()) { poly = sh->poly; cz = sh->cz; cr = sh->cr; }
    else if (d.kind == ToolDef::GROOVE) { double w = d.w > 0 ? d.w : 3, l = d.lc > 0 ? d.lc : 12; poly = {{-w / 2, 0}, {w / 2, 0}, {w / 2, l}, {-w / 2, l}}; }
    else { double ang = std::max(10.0, std::min(170.0, d.ang)) * PI / 180; poly = insertPoly(d, PI / 4, -ang / 2, ang, cz, cr); }
    double z0 = 1e30, z1 = -1e30, r0 = 1e30, r1 = -1e30;
    for (auto& p : poly) { z0 = std::min(z0, p[0]); z1 = std::max(z1, p[0]); r0 = std::min(r0, p[1]); r1 = std::max(r1, p[1]); }
    const bool hold = sh && !sh->hold.empty();
    double s = std::min(W * 0.72 / std::max(1.0, z1 - z0), H * 0.72 / std::max(1.0, r1 - r0)) * (hold ? 0.55 : 1);
    auto S = [&](double z, double r) { return ImVec2((float)(a.x + W / 2 + (z - (z0 + z1) / 2) * s), (float)(a.y + H / 2 - (r - (r0 + r1) / 2) * s)); };
    std::vector<ImVec2> q;
    if (hold) for (auto& h : sh->hold) {
      q.clear();
      for (auto& p : h) q.push_back(S(p[0], p[1]));
      dl->AddConvexPolyFilled(q.data(), (int)q.size(), body);
      dl->AddPolyline(q.data(), (int)q.size(), TH.mut, ImDrawFlags_Closed, 1.f * scale);
    }
    q.clear();
    for (auto& p : poly) q.push_back(S(p[0], p[1]));
    dl->AddConvexPolyFilled(q.data(), (int)q.size(), cut);
    dl->AddPolyline(q.data(), (int)q.size(), ln, ImDrawFlags_Closed, 1.5f * scale);
    ImVec2 o = S(0, 0);  // programmert punkt
    if (d.ref == ToolDef::CROSS && d.kind == ToolDef::TURN && d.shape != 'R') {  // linjene som tangerer skjæret i X og Z
      const float n = 5 * scale;
      for (float t = a.x; t < b.x; t += 2 * n) dl->AddLine(ImVec2(t, o.y), ImVec2(t + n, o.y), TH.acc, 1.2f * scale);
      for (float t = a.y; t < b.y; t += 2 * n) dl->AddLine(ImVec2(o.x, t), ImVec2(o.x, t + n), TH.acc, 1.2f * scale);
      dl->AddCircle(o, 4 * scale, TH.acc, 0, 1.5f * scale);
    }
    dl->AddLine(ImVec2(o.x - 6 * scale, o.y), ImVec2(o.x + 6 * scale, o.y), TH.acc, 1.5f * scale);
    dl->AddLine(ImVec2(o.x, o.y - 6 * scale), ImVec2(o.x, o.y + 6 * scale), TH.acc, 1.5f * scale);
    dl->AddText(ImVec2(a.x + 8 * scale, b.y - 20 * scale), TH.mut, sh ? tr("Slik den står i programmet (Z mot høyre)") : tr("Prinsippskisse"));
  } else if (d.round()) {
    ToolProfile p = toolProfile(d);
    ToolBody tb = toolBody(d);
    double top = tb.out + 34, wmax = std::max(p.R, tb.holder / 2);
    double s = std::min(H * 0.42 / wmax, W * 0.90 / top);
    // liggende: spissen til venstre
    auto S = [&](double ax, double r) { return ImVec2((float)(a.x + W * 0.07 + ax * s), (float)(a.y + H * 0.46 - r * s)); };
    const ImU32 hc = TH.dark ? IM_COL32(70, 78, 90, 255) : IM_COL32(150, 160, 172, 255);
    for (auto& g : tb.seg) { ImVec2 q[4] = {S(g.a0, g.r0), S(g.a1, g.r1), S(g.a1, -g.r1), S(g.a0, -g.r0)}; dl->AddConvexPolyFilled(q, 4, g.part == ToolBody::HOLDER ? hc : body); }
    for (auto& g : p.cut) { ImVec2 q[4] = {S(g.a0, g.r0), S(g.a1, g.r1), S(g.a1, -g.r1), S(g.a0, -g.r0)}; dl->AddConvexPolyFilled(q, 4, cut); }
    if (p.ball) {
      std::vector<ImVec2> q;
      double tm = std::acos(std::max(-1.0, std::min(1.0, (p.ballA - p.ballTop) / p.ballR)));  // fra spissen
      for (int i = -24; i <= 24; i++) { double t = tm * i / 24; q.push_back(S(p.ballA - p.ballR * std::cos(t), p.ballR * std::sin(t))); }
      dl->AddConvexPolyFilled(q.data(), (int)q.size(), cut);
      dl->AddPolyline(q.data(), (int)q.size(), ln, 0, 1.5f * scale);
    }
    for (auto& g : p.cut) for (double sg : {1.0, -1.0}) dl->AddLine(S(g.a0, sg * g.r0), S(g.a1, sg * g.r1), ln, 1.5f * scale);
    if (!p.cut.empty() && p.cut[0].r0 > 0 && !p.ball) dl->AddLine(S(p.cut[0].a0, p.cut[0].r0), S(p.cut[0].a0, -p.cut[0].r0), ln, 1.5f * scale);
    dl->AddText(ImVec2(a.x + 8 * scale, b.y - 20 * scale), TH.mut, (tr("Skjærende lengde ") + fmt(p.len, 1) + " mm" + (d.lc > 0 || p.neckR > 0 ? "" : tr(" (standard)"))).c_str());
  }
  dl->PopClipRect();
}
}  // namespace

void App::toolWindow() {
  if (!toolWin) return;
  ImVec2 vp = ImGui::GetMainViewport()->Size;
  ImGui::SetNextWindowSize(ImVec2(std::min(1060 * scale, vp.x * 0.68f), std::min(620 * scale, vp.y * 0.72f)), ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowPos(ImVec2(12 * scale, 150 * scale), ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowSizeConstraints(ImVec2(620 * scale, 360 * scale), ImVec2(4000, 4000));
  if (!ImGui::Begin(tr("Verktøy i simuleringen"), &toolWin, ImGuiWindowFlags_NoCollapse)) { ImGui::End(); return; }
  if (!sim || !sim->m || tdefs.size() != sim->m->tools.size() || tnames.size() != tdefs.size() || ttexts.size() != tdefs.size()) { ImGui::TextDisabled("%s", tr("Venter på simuleringen …")); ImGui::End(); return; }
  const Machine& m = *sim->m;
  // én rad per verktøy (navn + kommentar) som skjærer
  struct Row { std::string key; int ti; };
  std::vector<Row> rows;
  {
    std::set<int> used;
    for (auto& s : m.steps) if (s.t > 0 && !s.ref && s.ti >= 0) used.insert(s.ti);
    std::set<std::string> seen;
    for (int i : used) if (i < (int)tdefs.size()) { std::string k = toolKey(tnames[i], ttexts[i]); if (seen.insert(k).second) rows.push_back({k, i}); }
  }
  if (rows.empty()) { ImGui::TextDisabled("%s", tr("Ingen verktøy med matebevegelser i programmet.")); ImGui::End(); return; }
  int curTi = plot.pos > 0 && plot.pos <= (int)m.steps.size() ? m.steps[plot.pos - 1].ti : -1;
  std::string curKey = curTi >= 0 && curTi < (int)tdefs.size() ? toolKey(tnames[curTi], ttexts[curTi]) : "";
  const Row* sel = nullptr;
  for (auto& r : rows) if (r.key == toolSel) sel = &r;
  if (!sel) { sel = &rows[0]; toolSel = sel->key; }
  auto shapesOf = [&](const std::string& key) {
    std::vector<const TurnShape*> v;
    if (solidRun && solidFresh()) for (auto& s : solidRun->shapes) if (s.tool >= 0 && s.tool < (int)tdefs.size() && toolKey(tnames[s.tool], ttexts[s.tool]) == key) v.push_back(&s);
    return v;
  };
  bool ch = false;
  float RW = 350 * scale;
  ImU32 warn = TH.dark ? IM_COL32(240, 180, 70, 255) : IM_COL32(170, 100, 0, 255);
  ImGui::BeginChild("tl", ImVec2(ImGui::GetContentRegionAvail().x - RW - 8 * scale, 0));
  float bh = ImGui::GetFrameHeightWithSpacing() + 4 * scale;
  if (ImGui::BeginTable("tw", 7, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_Resizable, ImVec2(0, ImGui::GetContentRegionAvail().y - bh))) {
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn(tr("Verktøy"), ImGuiTableColumnFlags_WidthFixed, 74 * scale);
    ImGui::TableSetupColumn(tr("Kommentar"), ImGuiTableColumnFlags_WidthStretch, 1.1f);
    ImGui::TableSetupColumn(tr("Type"), ImGuiTableColumnFlags_WidthFixed, 84 * scale);
    ImGui::TableSetupColumn(trc("Mål|kolonne", "Mål"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn(tr("Kilde"), ImGuiTableColumnFlags_WidthFixed, 74 * scale);
    ImGui::TableSetupColumn("cm³", ImGuiTableColumnFlags_WidthFixed, 50 * scale);
    ImGui::TableSetupColumn(tr("Luft"), ImGuiTableColumnFlags_WidthFixed, 44 * scale);
    ImGui::TableHeadersRow();
    for (auto& r : rows) {
      const ToolDef& t = tdefs[r.ti];
      ImGui::TableNextRow();
      ImGui::PushID(r.key.c_str());
      ImGui::TableNextColumn();
      if (ImGui::Selectable(tnames[r.ti].c_str(), r.key == toolSel, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
        toolSel = r.key;
        if (ImGui::IsMouseDoubleClicked(0)) for (auto& d : docs) if (d->id == m.tools[r.ti].doc) gotoLine(m.tools[r.ti].line, d.get());
      }
      if (r.key == curKey) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, (TH.acc & 0x00ffffff) | 0x30000000);
      ImGui::TableNextColumn(); ImGui::TextUnformatted(ttexts[r.ti].empty() ? "–" : ttexts[r.ti].c_str());
      ImGui::TableNextColumn(); ImGui::TextUnformatted(toolKindName(t.kind));
      ImGui::TableNextColumn(); ImGui::TextUnformatted(toolSummary(t).c_str());
      ImGui::TableNextColumn();
      if (t.src == 2) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(TH.acc), "%s", tr("valgt"));
      else if (t.inferred) ImGui::TextDisabled("%s", tr("program"));
      else if (t.src == 1) ImGui::TextDisabled("%s", tr("kommentar"));
      else ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(warn), "%s", t.kind == ToolDef::UNKNOWN ? tr("ukjent") : tr("gjettet"));
      auto ld = loads.find(r.key);
      ImGui::TableNextColumn();
      if (ld == loads.end()) ImGui::TextDisabled("–");
      else if (ld->second.vol < 0.05) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(warn), "0");
      else ImGui::TextUnformatted(ld->second.vol < 10 ? "<0,01" : fmt(ld->second.vol / 1000, ld->second.vol < 1e4 ? 2 : 1).c_str());
      ImGui::TableNextColumn();
      if (ld == loads.end() || !(ld->second.feed > 0)) ImGui::TextDisabled("–");
      else ImGui::Text("%.0f %%", 100 * ld->second.air / ld->second.feed);
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
  if (ImGui::Button(tr("Nullstill alle"))) { for (auto& r : rows) { O.tools.erase(r.key); O.toolR.erase(tnames[r.ti]); } ch = true; }
  ImGui::SetItemTooltip("%s", tr("Bruk målene fra kommentarene for alle verktøy i dette programmet"));
  ImGui::SameLine();
  { std::string st = solidStatus(); if (!st.empty()) ImGui::TextDisabled("%s", st.c_str()); else if (!O.matSim) ImGui::TextDisabled("%s", tr("Slå på «Solid emne» for å se virkningen.")); else ImGui::TextDisabled("%s", tr("Dobbeltklikk for å gå til linjen")); }
  ImGui::EndChild();
  ImGui::SameLine(0, 8 * scale);
  ImGui::BeginChild("te", ImVec2(0, 0), ImGuiChildFlags_Borders);
  int ti = sel->ti;
  std::string key = sel->key, name = tnames[ti], text = ttexts[ti];
  ToolDef d = tdefs[ti];
  auto apply = [&](ToolDef nd) { nd.src = 2; nd.known = true; nd.inferred = 0; O.tools[key] = std::move(nd); ch = true; };
  ImGui::TextUnformatted(name.c_str());
  ImGui::SameLine(); ImGui::TextDisabled("%s", text.c_str());
  auto shs = shapesOf(key);
  ImVec2 a = ImGui::GetCursorScreenPos(), sz(ImGui::GetContentRegionAvail().x, 150 * scale);
  ImGui::Dummy(sz);
  drawTool(ImGui::GetWindowDrawList(), a, ImVec2(a.x + sz.x, a.y + sz.y), d, shs.empty() ? nullptr : shs[0], scale);
  if (ImGui::Button(tr("Bytt fra katalogen …"), ImVec2(-1, 0))) { toolFind.clear(); ImGui::OpenPopup("tcat"); }
  if (toolCat) { toolCat = false; ImGui::OpenPopup("tcat"); }
  ImGui::SetNextWindowSize(ImVec2(380 * scale, 430 * scale));
  if (ImGui::BeginPopup("tcat")) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::InputTextWithHint("##f", tr("Søk, f.eks. «dnmg 08», «torus 16» eller «lollipop»"), &toolFind);
    ImGui::BeginChild("cl");
    std::vector<std::string> ws;
    { std::string u = upper(toolFind), w; for (char c : u + " ") { if (c == ' ') { if (!w.empty()) ws.push_back(w); w.clear(); } else w += c; } }
    auto match = [&](const std::string& n) { std::string u = upper(n); for (auto& w : ws) if (u.find(w) == std::string::npos) return false; return true; };
    auto pick = [&](const ToolDef& c) { ToolDef n = c; n.hd = d.hd; n.out = d.out; n.comp = d.comp; n.rot = d.rot; if (n.kind == ToolDef::GROOVE) n.ref = d.ref;
      if (n.kind == ToolDef::TURN && d.kind == ToolDef::TURN && !n.ref) n.ref = d.ref;
      if (n.kind == ToolDef::TURN && d.kind == ToolDef::TURN && n.shape == d.shape && n.kr <= 0 && n.sa < 0) { n.ang = d.ang; n.kr = d.kr; n.face = d.face; }  // ny plate i samme holder
      if (n.turning() && d.turning() && n.sa < 0) { n.sa = d.sa; n.saSide = d.saSide; if (n.sa >= 0) n.kr = 0; } apply(n); ImGui::CloseCurrentPopup(); };
    if (!O.myTools.empty() && ImGui::TreeNodeEx(tr("Mine verktøy"), ImGuiTreeNodeFlags_DefaultOpen)) {
      for (size_t i = 0; i < O.myTools.size(); i++) {
        if (!match("MINE " + O.myTools[i].name)) continue;
        ImGui::PushID((int)i);
        ImGui::SetNextItemAllowOverlap();
        if (ImGui::Selectable(O.myTools[i].name.c_str())) pick(O.myTools[i]);
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 20 * scale);
        bool del = ImGui::SmallButton("x");
        ImGui::SetItemTooltip("%s", tr("Fjern fra mine verktøy"));
        ImGui::PopID();
        if (del) { O.myTools.erase(O.myTools.begin() + (long)i); saveSettings(); break; }
      }
      ImGui::TreePop();
    }
    const auto& cat = toolCatalog();
    for (size_t i = 0; i < cat.size();) {
      size_t j = i;
      int hit = 0;
      while (j < cat.size() && cat[j].group == cat[i].group) { hit += match(cat[j].group + " " + cat[j].name); j++; }
      if (hit) {
        if (!ws.empty()) ImGui::SetNextItemOpen(true);
        if (ImGui::TreeNode(cat[i].group.c_str())) {
          for (size_t k = i; k < j; k++) if (match(cat[k].group + " " + cat[k].name)) if (ImGui::Selectable(cat[k].name.c_str(), d.name == cat[k].name)) pick(cat[k].def);
          ImGui::TreePop();
        }
      }
      i = j;
    }
    ImGui::EndChild();
    ImGui::EndPopup();
  }
  // felter
  float lw = 150 * scale;
  auto label = [&](const char* l, const char* tip) { ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(l); if (tip) ImGui::SetItemTooltip("%s", tip); ImGui::SameLine(lw); ImGui::SetNextItemWidth(-1); };
  auto field = [&](const char* l, const char* hint, double v, double lo, double hi, const char* tip, const std::function<void(ToolDef&, double)>& set) {
    ImGui::PushID(l);
    ImGui::PushID(key.c_str());
    label(l, tip);
    std::string s = v > 0 ? fmt(v, 3) : "";
    bool e = ImGui::InputTextWithHint("##v", hint, &s, ImGuiInputTextFlags_EnterReturnsTrue);
    if (e || ImGui::IsItemDeactivatedAfterEdit()) {
      std::string t = trim(s);
      for (char& c : t) if (c == ',') c = '.';
      double x = t.empty() ? 0 : parseNum(t);
      if (!isNil(x) && (t.empty() || (x >= lo && x <= hi)) && std::fabs(x - v) > 1e-9) { ToolDef n = d; set(n, x); apply(n); }
    }
    ImGui::PopID(); ImGui::PopID();
  };
  label(tr("Type"), nullptr);
  if (ImGui::BeginCombo("##k", toolKindName(d.kind))) {
    for (int k = 0; k < ToolDef::UNKNOWN; k++) if (ImGui::Selectable(toolKindName(k), k == d.kind) && k != d.kind) {
      ToolDef n; n.kind = k; n.hd = d.hd; n.out = d.out; if (k <= ToolDef::THREAD) { n.sa = d.sa; n.saSide = d.saSide; }
      ToolDef probe; probe.kind = k;
      n.R = probe.round() ? (d.round() ? d.R : 5) : (d.turning() ? d.R : 0.4);
      n.ang = k == ToolDef::DRILL ? 118 : k == ToolDef::SPOT || k == ToolDef::CHAMFER ? 90 : k == ToolDef::THREAD ? 60 : 80;
      if (k == ToolDef::TURN) n.shape = 'C';
      if (k == ToolDef::FACE) n.kr = 45;
      apply(n);
    }
    ImGui::EndCombo();
  }
  auto dia = [&] { field(tr("Diameter"), "", 2 * d.R, 0.02, 800, nullptr, [](ToolDef& n, double x) { if (x > 0) n.R = x / 2; n.name.clear(); }); };
  auto len = [&](const char* l, const char* tip) { field(l, tr("standard"), d.lc, 0.05, 1000, tip, [](ToolDef& n, double x) { n.lc = x; }); };
  switch (d.kind) {
    case ToolDef::TURN: {
      label(tr("Plateform"), tr("Formbokstaven i ISO-koden"));
      const std::pair<char, const char*> F[] = {{'C', tr("C  rombe 80°")}, {'W', tr("W  trigon 80°")}, {'D', tr("D  rombe 55°")}, {'V', tr("V  rombe 35°")}, {'T', tr("T  trekant 60°")}, {'S', tr("S  firkant 90°")}, {'E', tr("E  rombe 75°")}, {'K', tr("K  parallellogram 55°")}, {'R', tr("R  rund")}};
      const char* fn = tr("Egen vinkel");
      for (auto& f : F) if (f.first == d.shape) fn = f.second;
      if (ImGui::BeginCombo("##s", fn)) {
        for (auto& f : F) if (ImGui::Selectable(f.second, f.first == d.shape) && f.first != d.shape) { ToolDef n = d; n.shape = f.first; n.ang = insertAngle(f.first); n.name.clear(); if (f.first == 'R') { if (n.ic <= 0) n.ic = 12; n.R = n.ic / 2; } else if (d.shape == 'R') n.R = 0.8; apply(n); }
        if (ImGui::Selectable(tr("Egen vinkel"), !d.shape)) { ToolDef n = d; n.shape = 0; n.name.clear(); apply(n); }
        ImGui::EndCombo();
      }
      if (d.shape != 'R') {
        const auto& H = turnHolders();
        const bool bar = !shs.empty() && shs[0]->bore;
        const int hi = holderOf(d, bar);
        auto text = [&](const TurnHolder& h) { return std::string(h.code) + "  " + fmt(h.kr, 1) + "° " + (h.bar ? tr("innvendig") : h.face ? tr("planing") : tr("utvendig")); };
        label(tr("Holder"), tr("Velg holderen, så settes plateform, hjørne og vinkel under ett.\nDCRNR og DCKNR er 75° og skjærer med 100°-hjørnet på CNMG-platen. K er planing på skaft og innvendig lengdedreiing på borestang."));
        if (ImGui::BeginCombo("##hold", hi >= 0 ? text(H[(size_t)hi]).c_str() : d.kr > 0 || d.sa >= 0 ? tr("Egen vinkel") : tr("fra banen"), ImGuiComboFlags_HeightLarge)) {
          for (int i = 0; i < (int)H.size(); i++) if (ImGui::Selectable(text(H[(size_t)i]).c_str(), i == hi)) {
            // står holderen på skrå (B-akse), må vinkelen følge den
            bool rel = d.sa >= 0;
            for (auto* q : shs) if (std::fabs(std::remainder(q->base, PI / 2)) > 0.01) rel = true;
            ToolDef n = d; applyHolder(n, H[(size_t)i], rel); apply(n);
          }
          ImGui::EndCombo();
        }
      }
      if (d.shape == 'R') field(tr("Platediameter"), "", d.ic, 1, 60, nullptr, [](ToolDef& n, double x) { if (x > 0) { n.ic = x; n.R = x / 2; } n.name.clear(); });
      else {
        field(tr("Neseradius"), "", d.R, 0.01, 30, nullptr, [](ToolDef& n, double x) { if (x > 0) n.R = x; n.name.clear(); });
        if (!d.shape) field(tr("Platevinkel"), "", d.ang, 10, 170, nullptr, [](ToolDef& n, double x) { if (x > 0) n.ang = x; });
        field(tr("Innskrevet sirkel"), tr("ukjent"), d.ic, 2, 60, tr("9.525 for plater med 09/11/16, 12.7 for 12/15/22/08. Uten verdi regnes platen som stor nok."), [](ToolDef& n, double x) { n.ic = x; n.name.clear(); });
        if (d.ic > 0 && d.shape) { ImGui::SetCursorPosX(ImGui::GetCursorPosX() + lw - ImGui::GetStyle().WindowPadding.x); ImGui::TextDisabled(tr("skjærlengde %s mm"), fmt(insertEdge(d.shape, d.ic), 1).c_str()); }
        field(tr("Innstillingsvinkel κ"), tr("fra banen"), d.kr, 20, 160, tr("Vinkelen på holderen: 95 for PCLNR, 75 for DCRNR og DCKNR, 93 for PDJNR og SVJBR, 72.5 for SVVBN, 107.5 for SDQCR.\nTom: stillingen finnes ut fra banen. På B-akse varierer vinkelen, så bruk «Skjærvinkel mot holder» der."), [](ToolDef& n, double x) { n.kr = x; if (x > 0) n.sa = -1; });
        if (d.kr > 0 || d.sa >= 0) {
          label(tr("κ gjelder"), tr("Lengdedreiing: vinkelen måles fra matingen langs Z.\nPlaning: vinkelen måles fra matingen langs X, som på DCKNR."));
          const char* FN[] = {tr("Lengdedreiing"), tr("Planing")};
          int c = d.face;
          if (ImGui::Combo("##face", &c, FN, 2) && c != (int)d.face) { ToolDef n = d; n.face = c == 1; apply(n); }
        }
        if (d.shape == 'C') {
          label(tr("Hjørne"), tr("C-plater har to spisse hjørner på 80° og to stumpe på 100°. 75°-holdere som DCRNR, DCKNR og PCBNR bruker 100°."));
          const char* CN[] = {"80°", "100°"};
          int c = d.ang > 90;
          if (ImGui::Combo("##corner", &c, CN, 2) && c != (int)(d.ang > 90)) { ToolDef n = d; n.ang = c ? 100 : 80; apply(n); }
        }
      }
      break;
    }
    case ToolDef::GROOVE: {
      field(tr("Bredde"), !shs.empty() && shs[0]->w > 0 ? (tr("fra banen: ") + fmt(shs[0]->w, 2)).c_str() : tr("fra banen"), d.w, 0.1, 100, nullptr, [](ToolDef& n, double x) { n.w = x; n.name.clear(); });
      field(tr("Hjørneradius"), "", d.R, 0.01, 30, nullptr, [](ToolDef& n, double x) { if (x > 0) n.R = x; n.name.clear(); });
      len(tr("Stikkdybde"), tr("Hvor dypt verktøyet kan stikke"));
      label(tr("Programmert punkt"), tr("Hvilket hjørne nullpunktet på verktøyet er satt til"));
      const char* RN[] = {tr("Midt på platen"), tr("Venstre / ytre hjørne"), tr("Høyre / indre hjørne")};
      int r = d.ref;
      if (ImGui::Combo("##r", &r, RN, 3) && r != d.ref) { ToolDef n = d; n.ref = r; apply(n); }
      if (d.inferred) ImGui::TextWrapped("%s", d.inferred == 2 ? tr("Bredde og hjørne er funnet ut fra resten av programmet. Kontroller mot platen.") : tr("Hjørnet er funnet ut fra resten av programmet. Bredden er anslått fra sidesteget."));
      else if (d.src != 2 && d.w <= 0) ImGui::TextWrapped("%s", tr("Bredde og hjørne er anslått. Skriv inn bredden på platen, eller finn målene fra CAD-modellen."));
      break;
    }
    case ToolDef::THREAD: field(tr("Profilvinkel"), "", d.ang, 10, 120, nullptr, [](ToolDef& n, double x) { if (x > 0) n.ang = x; n.name.clear(); }); break;
    case ToolDef::DRILL: case ToolDef::SPOT: case ToolDef::CHAMFER:
      dia();
      field(tr("Spissvinkel"), "", d.ang, 20, 180, tr("118 for HSS, 140 for hardmetall og 180 for vendeskjærbor (flat bunn)"), [](ToolDef& n, double x) { if (x > 0) n.ang = x; n.name.clear(); });
      if (d.kind == ToolDef::DRILL) field(tr("Styrediameter"), tr("ikke trinnbor"), d.tip, 0.1, 200, tr("Trinnbor (bor med forsenker): diameteren foran trinnet. «Diameter» er da forsenkeren, og «Skjærlengde» er lengden fram til den."), [](ToolDef& n, double x) { n.tip = x; n.name.clear(); });
      if (d.kind == ToolDef::CHAMFER) field(tr("Spissdiameter"), "0", d.tip, 0.01, 200, nullptr, [](ToolDef& n, double x) { n.tip = x; n.name.clear(); });
      len(tr("Skjærlengde"), nullptr);
      break;
    case ToolDef::ENDMILL: dia(); field(tr("Hjørneradius"), tr("skarp"), d.cr, 0.01, 200, nullptr, [](ToolDef& n, double x) { n.cr = x; n.name.clear(); }); len(tr("Skjærlengde"), tr("Standard følger DIN 6527 L")); break;
    case ToolDef::FACE: dia(); field(tr("Innstillingsvinkel κ"), "45", d.kr, 10, 90, nullptr, [](ToolDef& n, double x) { n.kr = x; n.name.clear(); }); len(tr("Største ap"), nullptr); break;
    case ToolDef::TSLOT: dia(); field(tr("Bredde"), tr("standard"), d.w, 0.1, 100, nullptr, [](ToolDef& n, double x) { n.w = x; n.name.clear(); }); field(tr("Hjørneradius"), tr("skarp"), d.cr, 0.01, 50, nullptr, [](ToolDef& n, double x) { n.cr = x; }); break;
    case ToolDef::UNKNOWN: ImGui::TextWrapped("%s", tr("Kommentaren sier ikke hva slags verktøy dette er. Velg type eller hent det fra katalogen.")); break;
    case ToolDef::LOLLI: dia(); break;
    default: dia(); len(tr("Skjærlengde"), nullptr);
  }
  if (d.kind == ToolDef::TURN && d.shape != 'R') {
    label(tr("Programmert punkt"), tr("Hvor på skjæret verktøyet er målt.\nTupp: der tangentene til neseradien langs X og Z møtes.\nKrysningspunkt: der linjene som tangerer hele skjæret i X og Z møtes. Med innstillingsvinkel under 90° ligger det andre hjørnet på platen ytterst i den ene retningen."));
    const char* RN[] = {tr("Tupp"), tr("Krysningspunkt")};
    int r = d.ref == ToolDef::CROSS;
    if (ImGui::Combo("##rp", &r, RN, 2) && r != (int)(d.ref == ToolDef::CROSS)) { ToolDef n = d; n.ref = r ? (int)ToolDef::CROSS : 0; apply(n); }
    if (r && !shs.empty()) {  // hvor langt punktene ligger fra hverandre i den stillingen verktøyet står
      ToolDef t = d; t.ref = 0;
      double z0, r0, z1, r1; const double a = std::max(10.0, std::min(170.0, d.ang)) * PI / 180;
      insertPoly(t, shs[0]->dir, -a / 2, a, z0, r0); t.ref = ToolDef::CROSS; insertPoly(t, shs[0]->dir, -a / 2, a, z1, r1);
      ImGui::TextDisabled(tr("Fra tuppen: X %s mm (radius), Z %s mm"), fmt(std::fabs(r1 - r0), 3).c_str(), fmt(std::fabs(z1 - z0), 3).c_str());
      if (d.ic <= 0) ImGui::TextWrapped("%s", tr("Skriv inn innskrevet sirkel. Uten størrelsen på platen er krysningspunktet bare et anslag."));
    }
  }
  if (d.turning()) {
    // Skjæret mot grunnholderen. 0 er en gyldig vinkel, så feltet kan ikke bruke field()
    auto deg = [](double rad) { return rad * 180 / PI; };
    auto rel = [&](const TurnShape& s) { return std::fabs(std::remainder(deg(s.dir - s.base), 360.0)); };
    ImGui::PushID(key.c_str());
    label(tr("Skjærvinkel mot holder"), tr("Vinkelen mellom grunnholderen (verktøyaksen) og skjæret.\n0: skjæret peker rett fram i holderen. 45: skjæret er vridd 45°, så det står rett på emnet med B45. 90: på tvers av holderen.\nPå dreiestål gjelder den midtlinjen på platen: 0 for en nøytral holder, 45 for PCLNR, 35 for DCRNR og 55 for DCKNR.\nVinkelen følger holderen når B endres. Tom: finnes fra banen."));
    std::string s = d.sa >= 0 ? fmt(d.sa, 3) : "";
    const std::string hint = shs.empty() ? std::string(tr("fra banen")) : tr("fra banen: ") + fmt(rel(*shs[0]), 1);
    const bool e = ImGui::InputTextWithHint("##sa", hint.c_str(), &s, ImGuiInputTextFlags_EnterReturnsTrue);
    if (e || ImGui::IsItemDeactivatedAfterEdit()) {
      std::string t = trim(s);
      for (char& c : t) if (c == ',') c = '.';
      const double x = t.empty() ? -1 : parseNum(t);
      if (!isNil(x) && (t.empty() || (x >= 0 && x <= 180)) && std::fabs(x - d.sa) > 1e-9) { ToolDef n = d; n.sa = x; if (x < 0) n.saSide = 0; else n.kr = 0; apply(n); }
    }
    if (d.sa > 0 && d.sa < 180) {
      label(tr("Skjæret er vridd"), tr("Hvilken vei skjæret er vridd i holderen. Automatisk velger den siden som passer med banen.\nVelg selv når skjæret havner på feil side."));
      const char* SN[] = {tr("Automatisk"), tr("Samme vei som B+"), tr("Motsatt vei (B−)")};
      int c = d.saSide;
      if (ImGui::Combo("##sas", &c, SN, 3) && c != d.saSide) { ToolDef n = d; n.saSide = c; apply(n); }
    }
    ImGui::PopID();
    // én linje per stilling verktøyet brukes i, så vinkelen kan kontrolleres mot maskinen
    std::vector<std::pair<long, long>> seen;
    for (auto* q : shs) {
      const std::pair<long, long> k{std::lround(deg(q->base) * 10), std::lround(deg(q->dir) * 10)};
      if (std::find(seen.begin(), seen.end(), k) != seen.end() || seen.size() >= 4) continue;
      seen.push_back(k);
      ImGui::TextDisabled(tr("Holder %s° og skjær %s° fra Z"), fmt(k.first / 10.0, 1).c_str(), fmt(k.second / 10.0, 1).c_str());
    }
  }
  if (d.kind == ToolDef::LOLLI || d.kind == ToolDef::TSLOT) field(tr("Halsdiameter"), tr("standard"), d.neck, 0.1, 400, tr("Når halsdiameteren er oppgitt, kontrolleres den mot materialet"), [](ToolDef& n, double x) { n.neck = x; });
  if (d.kind >= ToolDef::CHAMFER && d.kind < ToolDef::UNKNOWN && d.kind != ToolDef::TAP && d.kind != ToolDef::REAM) {
    label(tr("Banen ved G41/G42"), tr("Automatisk ser på innkjøringene i hele programmet: er de fleste kortere enn radiusen, er banen fresens senter og G41/G42 bare slitasje"));
    const char* CN[] = {tr("Automatisk"), tr("Konturen (full radius)"), tr("Fresens senter (slitasje)")};
    int c = d.comp;
    if (ImGui::Combo("##c", &c, CN, 3) && c != d.comp) { ToolDef n = d; n.comp = c; apply(n); }
    if (d.comp != 2) field(tr("Radius i D-register"), fmt(compRadius(d), 3).c_str(), d.dr, 0.001, 500, tr("Radiusen maskinen flytter banen med ved G41/G42. Tom: verktøyets radius."), [](ToolDef& n, double x) { n.dr = x; });
  }
  if (d.round() && d.kind != ToolDef::TAP) {
    bool est; const int z = toolTeeth(d, est);
    field(tr("Antall skjær"), (tr("anslått ") + std::to_string(z)).c_str(), d.z, 1, 100, tr("Brukes til mating per tann, sponlykkelse og kalkulatoren. Kan stå i kommentaren som Z4 eller 4F."), [](ToolDef& n, double x) { n.z = (int)std::lround(x); });
  }
  if (d.kind != ToolDef::UNKNOWN) {
    label(tr("Dreieretning"), tr("Kontrollen sier fra når spindelen går feil vei. Automatisk: bor og fres er høyreskjærende, med mindre kommentaren sier LH eller venstre.\nFor dreiestål sammenlignes bare med resten av programmet."));
    const char* RN[] = {tr("Automatisk"), tr("Med klokken (M3)"), tr("Mot klokken (M4)")};
    int c = d.rot == 3 ? 1 : d.rot == 4 ? 2 : 0;
    if (ImGui::Combo("##rot", &c, RN, 3)) { ToolDef n = d; n.rot = c ? c + 2 : 0; if (n.rot != d.rot) apply(n); }
  }
  float reach = 0;  // høyeste materiale over spissen innenfor holderen
  int est = 0;
  if (solidRun && solidFresh()) {
    for (size_t i = 0; i < solidRun->reach.size() && i < tdefs.size(); i++) if (toolKey(tnames[i], ttexts[i]) == key) reach = std::max(reach, solidRun->reach[i]);
    for (int i : solidRun->estHits) if (i < (int)m.steps.size() && m.steps[i].ti >= 0 && m.steps[i].ti < (int)tdefs.size() && toolKey(tnames[m.steps[i].ti], ttexts[m.steps[i].ti]) == key) { est = m.steps[i].line + 1; break; }
  }
  if (d.round()) {
    ToolBody tb = toolBody(d);
    field(tr("Holderdiameter"), (tr("anslått ") + fmt(tb.holder, 0)).c_str(), d.hd, 1, 500, tr("Oppgi både holderdiameter og utstikk, så varsler simuleringen når holderen går inn i materialet.\nAnslaget er spennhylse ER på HSK/Capto."), [](ToolDef& n, double x) { n.hd = x; });
    field(tr("Utstikk"), (tr("anslått ") + fmt(tb.out, 0)).c_str(), d.out, 1, 2000, tr("Fra spissen til holderen"), [](ToolDef& n, double x) { n.out = x; });
    if (reach > 0.5) {
      bool bad = reach > tb.out + 0.3;
      if (bad) ImGui::PushStyleColor(ImGuiCol_Text, warn);
      ImGui::TextWrapped(bad ? tr("Med holder \xC3\x98%s må verktøyet stikke ut minst %s mm, ellers må holderen være slankere.") : tr("Holder \xC3\x98%s går klar når verktøyet stikker ut minst %s mm."), fmt(tb.holder, 0).c_str(), fmt(std::ceil(reach + 1), 0).c_str());
      if (bad) ImGui::PopStyleColor();
    }
  } else if (d.turning()) {
    const TurnShape* h = nullptr;
    for (auto* q : shs) if (!q->hold.empty()) { h = q; break; }
    bool bar = h && h->barL > 0;
    field(bar ? tr("Borestang, diameter") : tr("Skaftbredde"), h ? (tr("anslått ") + fmt(h->barD, 0)).c_str() : tr("anslått"), d.hd, 4, 100, tr("Med oppgitt mål varsler simuleringen når holderen går inn i materialet.\nStår størrelsen i kommentaren (PCLNR 2525M12, A25R-SCLCR 09), brukes den."), [](ToolDef& n, double x) { n.hd = x; });
    field(tr("Utstikk"), h && bar ? (tr("anslått ") + fmt(h->barL, 0)).c_str() : tr("anslått"), d.out, 1, 1000, tr("Fra spissen til tårnet eller stangholderen"), [](ToolDef& n, double x) { n.out = x; });
    if (bar && h->barD > 0) {
      double k = (d.out > 0 ? d.out : h->barL) / h->barD;
      ImGui::TextDisabled(tr("Utstikk %s x stangdiameteren%s"), fmt(k, 1).c_str(), k > 4 ? tr(": bruk hardmetall eller dempet stang") : "");
    }
    if (est) ImGui::TextWrapped(tr("Med de anslåtte holdermålene går holderen inn i materialet på linje %d. Oppgi de virkelige målene for å få en sikker kontroll."), est);
  }
  // passer platen til banen?
  double worst = 0;
  for (auto* s : shs) worst = std::max(worst, s->gouge);
  if (d.kind == ToolDef::TURN && worst > 0.5) {
    ImGui::PushStyleColor(ImGuiCol_Text, warn);
    ImGui::TextWrapped(tr("Platen går ikke klar av konturen på %s mm av banen. Kontroller plateform, innstillingsvinkel og skjærvinkel."), fmt(worst, 1).c_str());
    ImGui::PopStyleColor();
  }
  auto ld = loads.find(key);
  if (ld != loads.end() && ld->second.feed > 0) {
    const ToolLoad& q = ld->second;
    ImGui::Separator();
    if (q.vol < 0.05) { ImGui::PushStyleColor(ImGuiCol_Text, warn); ImGui::TextWrapped("%s", tr("Verktøyet fjerner ikke noe materiale. Det er normalt for et rent finkutt, ellers bør mål og plassering kontrolleres.")); ImGui::PopStyleColor(); }
    else {
      ImGui::Text(tr("Avvirket %s cm³, snitt %s cm³/min"), fmt(q.vol / 1000, 2).c_str(), fmt(q.vol / 1000 / std::max(1e-6, q.feed - q.air), 1).c_str());
      if (q.peakStep >= 0 && q.peakStep < (int)m.steps.size()) {
        int ln = m.steps[q.peakStep].line, dc = m.steps[q.peakStep].doc;
        ImGui::Text(tr("Høyest: %s cm³/min på"), fmt(q.peak / 1000, 1).c_str()); ImGui::SameLine(0, 4 * scale);
        if (ImGui::SmallButton((tr("linje ") + std::to_string(ln + 1)).c_str())) for (auto& x : docs) if (x->id == dc) gotoLine(ln, x.get());
      }
      ImGui::Text(tr("Mating i luft: %s av %s"), dur(q.air).c_str(), dur(q.feed).c_str());
    }
  }
  int bh2 = 0;
  for (int i : bodyHits) if (i < (int)m.steps.size() && m.steps[i].ti >= 0 && m.steps[i].ti < (int)tdefs.size() && toolKey(tnames[m.steps[i].ti], ttexts[m.steps[i].ti]) == key) { if (!bh2) bh2 = m.steps[i].line + 1; }
  if (bh2) { ImGui::PushStyleColor(ImGuiCol_Text, warn); ImGui::TextWrapped(tr("Halsen eller holderen går inn i materialet, første gang på linje %d."), bh2); ImGui::PopStyleColor(); }
  ImGui::Spacing();
  bool ov = O.tools.count(key) || O.toolR.count(name);
  ImGui::BeginDisabled(!ov);
  if (ImGui::Button(tr("Bruk kommentaren"))) { O.tools.erase(key); O.toolR.erase(name); ch = true; }
  ImGui::EndDisabled();
  if (!text.empty()) {
    ImGui::SameLine();
    ImGui::BeginDisabled(!ov);
    if (ImGui::Button(tr("Bruk på like"))) { for (auto& r : rows) if (ttexts[r.ti] == text) { ToolDef n = d; n.src = 2; n.inferred = 0; O.tools[r.key] = n; } ch = true; }
    ImGui::SetItemTooltip("%s", tr("Bruk de samme målene på alle verktøy med samme kommentar"));
    ImGui::EndDisabled();
  }
  ImGui::BeginDisabled(d.kind == ToolDef::UNKNOWN);
  if (ImGui::Button(tr("Lagre i mine verktøy …"))) { toolMyName = d.name.empty() ? std::string(toolKindName(d.kind)) + " " + toolSummary(d) : d.name; ImGui::OpenPopup("tmy"); }
  ImGui::EndDisabled();
  if (ImGui::BeginPopup("tmy")) {
    ImGui::TextUnformatted(tr("Navn i katalogen"));
    ImGui::SetNextItemWidth(280 * scale);
    bool ok = ImGui::InputText("##n", &toolMyName, ImGuiInputTextFlags_EnterReturnsTrue);
    ok |= ImGui::Button(tr("Lagre"));
    if (ok && !trim(toolMyName).empty()) {
      ToolDef n = d; n.name = trim(toolMyName); n.src = 2; n.known = true;
      bool rep = false;
      for (auto& x : O.myTools) if (x.name == n.name) { x = n; rep = true; }
      if (!rep) O.myTools.push_back(n);
      saveSettings(); ImGui::CloseCurrentPopup(); msg(tr("Lagret i mine verktøy: ") + n.name);
    }
    ImGui::EndPopup();
  }
  ImGui::EndChild();
  ImGui::End();
  if (ch) { toolsRev++; saveSettings(); cutUpdate(); }
}

/* ---------- Avvirkning per verktøy ---------- */
void App::loadStats() {
  loads.clear();
  if (!solidRun || !sim || !sim->m || solidRun->vol.size() != sim->m->steps.size() || tnames.size() != sim->m->tools.size() || ttexts.size() != tnames.size()) return;
  const auto& S = sim->m->steps;
  double wv = 0, wt = 0; int wti = -1;  // glidende vindu på minst et halvt sekund, så korte blokker ikke gir falske topper
  size_t a = 0;
  for (size_t i = 0; i < S.size(); i++) {
    const Step& s = S[i];
    if (s.t == 0 || s.ref || s.ti < 0 || s.ti >= (int)tnames.size()) { wti = -1; continue; }
    ToolLoad& l = loads[toolKey(tnames[s.ti], ttexts[s.ti])];
    double v = solidRun->vol[i];
    l.vol += v; l.feed += s.dt;
    if (v <= 0.001) l.air += s.dt;
    if (wti != s.ti) { wti = s.ti; wv = wt = 0; a = i; }
    wv += v; wt += s.dt;
    const double W = 0.5 / 60;
    while (a < i && wt - S[a].dt >= W) { wt -= S[a].dt; wv -= solidRun->vol[a]; a++; }
    if (wt >= W && wv / wt > l.peak) { l.peak = wv / wt; l.peakStep = (int)i; }
  }
}

/* ---------- Sammenligning med CAD-modell ---------- */
void App::setSolidCol(int c) {
  O.solidCol = c; saveSettings();
  if (c == 2 && !(cur() && cur()->model)) modelWin = true;
  plot.setSolidCol(c);
}
void App::openModel(const std::string& path) {
  Document* d = cur();
  if (!d) return;
  ModelRef r = d->model.value_or(ModelRef{});
  r.path = path;
  d->model = r;
  modelPath.clear(); modelKey.clear(); fitScore = -1;
  loadFit = d->id;
  modelUpdate();
  saveSession();
}
void App::modelUpdate() {
  if (grvJob && grvJob->done) {
    auto j = grvJob;
    grvJob.reset();
    if (j->fail) msg(std::string(tr("Stikkstål fra modellen kunne ikke finnes: ")) + j->fail + ".", 12);
    else if (sim && j->sim == sim->gen) {
      for (auto& t : j->res) O.tools[t.first] = t.second;
      if (!j->res.empty()) { toolsRev++; saveSettings(); }
      msg((!j->res.empty() ? tr("Stikkstål fra modellen: ") + j->txt : std::string(tr("Fant ingen bredde som passer modellen"))) + (j->bad && !j->res.empty() ? ". " + std::to_string(j->bad) + tr(" passet ikke.") : "."), 12);
    }
  }
  if (fitJob && fitJob->done) {
    if (fitJob->fail) msg(std::string(tr("Modellen kunne ikke plasseres: ")) + fitJob->fail + ".", 12);
    else for (auto& x : docs) if (x->id == fitJob->doc && x->model) { ModelRef r = fitJob->r; r.path = x->model->path; r.tol = x->model->tol; x->model = r; saveSession(); }
    fitScore = fitJob->fail ? -1 : fitJob->score;
    fitJob.reset();
  }
  Document* d = nullptr;
  if (sim) for (auto& x : docs) if (x->id == sim->docId) d = x.get();
  std::string want = d && d->model ? d->model->path : "";
  if (want != modelPath) {
    modelPath = want; modelRaw.reset(); modelErr.clear(); fitScore = -1; loadJob.reset();
    if (!want.empty()) {
      auto j = std::make_shared<LoadJob>();
      j->path = want;
      loadJob = j;
      bg::start("modell", [j] {
        std::string raw;
        auto m = std::make_shared<StlModel>();
        if (!files::read(j->path, raw)) j->err = tr("Finner ikke filen ") + files::baseName(j->path);
        else if (m->load(raw, j->err)) j->m = m;
        j->done = true;
      }, [j](const char* why) { j->fail = why; j->done = true; });
    }
  }
  if (loadJob && loadJob->done) {
    modelRaw = loadJob->m; modelRev++; modelErr = loadJob->fail ? std::string(tr("Modellen kunne ikke leses: ")) + loadJob->fail + "." : loadJob->err;
    loadJob.reset();
    if (modelRaw && modelRaw->step && d && d->model) d->model->inch = false;
    if (!modelRaw && d && loadFit == d->id) loadFit = 0;
  }
  // nyåpnet modell: vis avviket og finn plasseringen så snart emnet er klart
  if (loadFit && modelRaw && !loadJob && d && d == cur() && loadFit == d->id) {
    if (plot.solidCol != 2) setSolidCol(2);
    if (matActive() && !solidPending && !fitJob && solidFresh()) { loadFit = 0; startFit(); }
  }
  std::string k;
  if (modelRaw && d && d->model) { auto& r = *d->model; k = json{modelRev, r.axis, r.c, r.x, r.y, r.z, r.inch, r.tol}.dump(); }
  if (k != modelKey) { modelKey = k; plot.setModel(modelRaw, d && d->model ? *d->model : ModelRef{}); }
}
void App::startFit() {
  Document* d = cur();
  if (fitJob || !modelRaw || !matActive() || !sim || !sim->m || !d || !d->model || d->id != sim->docId) return;
  auto j = std::make_shared<FitJob>();
  j->r = *d->model; j->doc = d->id;
  // store modeller i meter eller tommer: gjett enheten fra størrelsen
  double ext = 0;
  for (int k = 0; k < 3; k++) ext = std::max(ext, (double)modelRaw->hi[k] - modelRaw->lo[k]);
  double part = std::max(2 * solidRun->start.rmax, solidRun->start.zhi - solidRun->start.zlo);
  j->r.inch = !modelRaw->step && ext > 0 && ext < part / 8 && ext * 25.4 < part * 1.6;
  fitJob = j;
  auto run = solidRun; auto s = sim; auto mo = modelRaw;
  bg::start("tilpasning", [j, run, s, mo] {
    Solid e = solidAt(*run, *s->m, (int)s->m->steps.size());
    dropLoose(e, 0.1);
    double sc = 0;
    j->r = fitModel(*mo, e, j->r, sc, &j->prog);
    j->score = sc; j->done = true;
  }, [j](const char* why) { j->fail = why; j->done = true; });
}
void App::fitGrooves() {
  Document* d = cur();
  if (grvJob || solidPending || !modelRaw || !matActive() || !sim || !sim->m || !d || !d->model || d->id != sim->docId || tnames.size() != tdefs.size() || ttexts.size() != tdefs.size()) return;
  auto j = std::make_shared<GrvJob>();
  j->sim = sim->gen;
  grvJob = j;
  auto run = solidRun; auto s = sim; auto mo = modelRaw;
  bg::start(tr("stikkstål"), [j, run, s, mo, ref = *d->model, defs = tdefs, names = tnames, texts = ttexts] {
    StlModel P = mo->placed(ref);
    P.build();
    // medianen av tre vinkler, så hull og lommer ikke forstyrrer
    auto dist = [&](double z, double r) {
      float v[3];
      int k = 0;
      for (double a : {14.0, 133.0, 251.0}) v[k++] = P.dist({(float)(r * std::cos(a * PI / 180)), (float)(r * std::sin(a * PI / 180)), (float)z}, 2);
      std::sort(v, v + 3);
      return v[1];
    };
    std::map<std::string, std::vector<int>> g;
    for (size_t i = 0; i < defs.size(); i++) if (defs[i].kind == ToolDef::GROOVE) g[toolKey(names[i], texts[i])].push_back((int)i);
    for (auto& k : g) {
      ToolDef t = defs[k.second[0]];
      if (!fitGroove(*run, *s->m, k.second, dist, t)) { j->bad++; continue; }
      t.src = 2; t.known = true; t.inferred = 0;
      j->res[k.first] = t;
      const char* C[3] = {tr("midt på"), tr("ytre/venstre hjørne"), tr("indre/høyre hjørne")};
      j->txt += (j->txt.empty() ? "" : ", ") + names[k.second[0]] + ": " + fmt(t.w, 2) + " mm " + C[t.ref];
    }
    j->done = true;
  }, [j](const char* why) { j->fail = why; j->done = true; });
}
void App::exportStl(const std::string& path) {
  SolidMesh me;
  std::string err;
  std::string stl;
  try {
    if (!plot.copyMesh(me)) { msg(tr("Ingen solid modell å eksportere.")); return; }
    stl = stlFromMesh(me);
  } catch (const std::exception&) { msg(std::string(tr("Kunne ikke lagre STL: ")) + bg::reason("STL"), 9); return; }
  if (files::writeAtomic(path, stl, &err)) msg(tr("Emnet er lagret som ") + files::baseName(path)); else msg(tr("Kunne ikke lagre STL: ") + err, 9);
}
void App::modelWindow() {
  if (!modelWin) return;
  ImGui::SetNextWindowSize(ImVec2(400 * scale, 560 * scale), ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowPos(ImVec2(20 * scale, 160 * scale), ImGuiCond_FirstUseEver);
  if (!ImGui::Begin(tr("Sammenlign med modell"), &modelWin, ImGuiWindowFlags_NoCollapse)) { ImGui::End(); return; }
  Document* d = cur();
  if (!d) { ImGui::End(); return; }
  ImGui::PushTextWrapPos(0);
  ImGui::TextDisabled("%s", tr("Åpne CAD-modellen som STEP eller STL. Emnet farges etter avviket: grønt er innenfor, blått er materiale som står igjen, rødt er tatt for mye."));
  ImGui::PopTextWrapPos();
  if (ImGui::Button(tr("Velg modell …"))) {
    auto r = pfd::open_file(tr("Åpne CAD-modell"), d->path.empty() ? "" : files::dirName(d->path) + "/", {tr("CAD-modell (STEP, STL)"), "*.stp *.step *.stl *.STP *.STEP *.STL", tr("Alle filer"), "*"}).result();
    if (!r.empty()) openModel(r[0]);
  }
  if (d->model) {
    ImGui::SameLine();
    if (ImGui::Button(tr("Fjern"))) { d->model.reset(); modelUpdate(); setSolidCol(0); saveSession(); }
  }
  if (!d->model) { ImGui::Spacing(); ImGui::TextDisabled("%s", tr("Ingen modell valgt.")); }
  else {
    ModelRef r = *d->model;
    ImGui::TextUnformatted(files::baseName(r.path).c_str());
    if (!modelErr.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, TH.err); ImGui::TextWrapped("%s", modelErr.c_str()); ImGui::PopStyleColor(); }
    if (loadJob) ImGui::TextDisabled("%s", tr("Leser modellen …"));
    if (modelRaw && modelRaw->step) {
      const StepInfo& s = modelRaw->info;
      if (s.solids) ImGui::TextDisabled(tr("STEP: %d %s, %d flater"), s.solids, s.solids == 1 ? tr("legeme") : tr("legemer"), s.faces);
      ImGui::PushStyleColor(ImGuiCol_Text, TH.warn);
      if (!s.solids) ImGui::TextWrapped("%s", tr("STEP-filen har bare løse flater, ikke et helt legeme. Avviket kan få feil fortegn."));
      if (s.bad) ImGui::TextWrapped(tr("%d av %d flater kunne ikke leses. Avviket er ikke riktig ved dem."), s.bad, s.faces);
      ImGui::PopStyleColor();
    }
    if (modelRaw) { double k = r.inch ? 25.4 : 1; ImGui::TextDisabled(tr("%s x %s x %s mm, %s trekanter"), fmt((modelRaw->hi[0] - modelRaw->lo[0]) * k, 2).c_str(), fmt((modelRaw->hi[1] - modelRaw->lo[1]) * k, 2).c_str(), fmt((modelRaw->hi[2] - modelRaw->lo[2]) * k, 2).c_str(), thousands((long long)(modelRaw->p.size() / 3)).c_str()); }
    ImGui::SeparatorText(tr("Plassering"));
    bool can = modelRaw && matActive() && !fitJob;
    ImGui::BeginDisabled(!can);
    if (ImGui::Button(tr("Tilpass automatisk"), ImVec2(-1, 0))) startFit();
    ImGui::EndDisabled();
    if (fitJob) ImGui::ProgressBar(fitJob->prog, ImVec2(-1, 0), tr("Søker …"));
    else if (!matActive()) ImGui::TextDisabled("%s", O.matSim ? tr("Venter på det solide emnet.") : tr("Slå på «Solid emne» først."));
    else if (fitScore >= 0) {
      if (fitScore < 0.6) { ImGui::PushStyleColor(ImGuiCol_Text, TH.warn); ImGui::TextWrapped(tr("Bare %.0f %% av modellflaten traff emnet. Kontroller plasseringen selv."), fitScore * 100); ImGui::PopStyleColor(); }
      else ImGui::TextDisabled(tr("%.0f %% av modellflaten traff emnet."), fitScore * 100);
    }
    bool ch = false;
    float lw = 165 * scale;
    auto label = [&](const char* l) { ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(l); ImGui::SameLine(lw); ImGui::SetNextItemWidth(-1); };
    auto num = [&](const char* l, double& v, double lo, double hi) {
      ImGui::PushID(l);
      label(l);
      std::string s = fmt(v, 3);
      if (ImGui::InputText("##v", &s, ImGuiInputTextFlags_EnterReturnsTrue) || ImGui::IsItemDeactivatedAfterEdit()) {
        for (char& c : s) if (c == ',') c = '.';
        double x = parseNum(trim(s));
        if (!isNil(x) && x >= lo && x <= hi && std::fabs(x - v) > 1e-9) { v = x; ch = true; }
      }
      ImGui::PopID();
    };
    const char* AN[6] = {"+X", "-X", "+Y", "-Y", "+Z", "-Z"};
    label(tr("Ut fra spindel 1"));
    if (ImGui::Combo("##ax", &r.axis, AN, 6)) ch = true;
    ImGui::SetItemTooltip("%s", tr("Aksen i modellen som peker ut fra hovedspindelen"));
    num(tr("Dreid om Z (C)"), r.c, -360, 360);
    num(tr("Flytt X (radius)"), r.x, -1e4, 1e4); num(tr("Flytt Y"), r.y, -1e4, 1e4); num(tr("Flytt Z"), r.z, -1e4, 1e4);
    label(tr("Enhet"));
    int u = r.inch;
    if (modelRaw && modelRaw->step) ImGui::TextDisabled("%s", tr("mm (enheten leses fra STEP-filen)"));
    else if (ImGui::Combo("##u", &u, trList("mm\0tommer\0"))) { r.inch = u == 1; ch = true; }
    num(tr("Toleranse (mm)"), r.tol, 0.001, 20);
    if (ch) { d->model = r; fitScore = -1; loadFit = 0; modelUpdate(); saveSession(); }
    if (modelRaw && modelErr.empty() && d->stock && matActive() && !fitJob) {
      // begge sider planes til Z0: lengden på modellen er avstanden mellom nullpunktene
      bool sub = false;
      if (sim && sim->m) for (auto& s : sim->m->steps) if (s.sp == 2 && s.t > 0) { sub = true; break; }
      StlModel bx;
      bx.p = {modelRaw->lo, modelRaw->hi};
      StlModel q = bx.placed(r);
      double L = -std::min(q.lo[2], q.hi[2]);
      if (sub && L > 1 && std::fabs(std::max(q.lo[2], q.hi[2])) < 0.5 && std::fabs(L - d->stock->subL) > 0.01) {
        ImGui::PushStyleColor(ImGuiCol_Text, TH.warn); ImGui::TextWrapped(tr("Modellen er %s mm lang, men avstanden mellom spindlenes nullpunkt er satt til %s mm."), fmt(L, 3).c_str(), fmt(d->stock->subL, 3).c_str()); ImGui::PopStyleColor();
        if (ImGui::Button((tr("Bruk ") + fmt(L, 3) + " mm").c_str(), ImVec2(-1, 0))) { d->stock->subL = L; d->stock->sub = true; fitScore = -1; saveSession(); cutUpdate(); }
      }
      bool grv = false;
      for (auto& t : tdefs) grv = grv || t.kind == ToolDef::GROOVE;
      if (grv) {
        const bool busy = solidPending || grvJob;  // emnet regnes om: vent, ellers brukes gammel plassering
        ImGui::BeginDisabled(busy);
        if (ImGui::Button(grvJob ? tr("Prøver bredder …###grv") : busy ? tr("Beregner emnet …###grv") : tr("Finn mål på stikkstål fra modellen###grv"), ImVec2(-1, 0))) fitGrooves();
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("%s", tr("Finner stikkbredde og hvilket hjørne som er programmert, ved å prøve standardbredder mot modellen.\nSett avstanden mellom spindlene først."));
      }
    }
    ImGui::SeparatorText(tr("Resultat"));
    if (O.solidCol != 2) { if (ImGui::Button(tr("Vis avviket på emnet"))) setSolidCol(2); }
    else if (plot.meshErr) ImGui::TextWrapped(tr("Avviket kunne ikke måles: %s."), plot.meshErr);
    else if (plot.devBusy()) ImGui::TextDisabled("%s", tr("Måler avviket …"));
    else if (plot.dev.ok && plot.dev.area > 0) {
      const DevStats& s = plot.dev;
      auto row = [&](ImU32 c, const char* t, double a) {
        ImVec2 p = ImGui::GetCursorScreenPos(); float h = ImGui::GetTextLineHeight();
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(p.x, p.y + h * 0.15f), ImVec2(p.x + h * 0.7f, p.y + h * 0.85f), c, 2);
        ImGui::Dummy(ImVec2(h, h)); ImGui::SameLine(0, 4); ImGui::TextUnformatted(t); ImGui::SameLine(lw); ImGui::Text("%s %%", fmt(100 * a / s.area, 1).c_str());
      };
      row(IM_COL32(92, 178, 107, 255), tr("Innenfor toleransen"), s.in);
      row(IM_COL32(60, 110, 225, 255), tr("Materiale igjen"), s.more);
      row(IM_COL32(222, 60, 40, 255), tr("Tatt for mye"), s.less);
      if (s.maxMore > 0) ImGui::Text(tr("Mest igjen: %s%s mm"), s.maxMore >= std::max(5.0, r.tol * 20) - 0.01 ? tr("over ") : "", fmt(s.maxMore, 3).c_str());
      if (s.maxLess < 0) {
        ImGui::Text(tr("Dypest: %s mm ved Z%s, r %s"), ((-s.maxLess >= std::max(5.0, r.tol * 20) - 0.01 ? tr("over ") : "") + fmt(-s.maxLess, 3)).c_str(), fmt(s.pLess[2], 1).c_str(), fmt(std::hypot(s.pLess[0], s.pLess[1]), 1).c_str());
        if (const Step* p = solidFresh() ? plot.devStep() : nullptr) {
          const Step q = *p;  // kopi: gotoLine kan bytte simuleringen
          ImGui::TextUnformatted(tr("Skåret på")); ImGui::SameLine(0, 4 * scale); if (ImGui::SmallButton((tr("linje ") + std::to_string(q.line + 1)).c_str())) for (auto& x : docs) if (x->id == q.doc) { gotoLine(q.line, x.get()); break; }
        }
      }
      double cell = solidRun ? solidRun->start.h / 2 : 0;
      if (cell > r.tol) { ImGui::PushTextWrapPos(0); ImGui::TextDisabled(tr("Oppløsningen i emnet er opptil %s mm på tvers av vegger. Slå på «Fin oppløsning» for trange toleranser."), fmt(cell, 2).c_str()); ImGui::PopTextWrapPos(); }
      if (tpos > 0 && sim && sim->m && tpos < (int)sim->m->tl.size()) ImGui::TextDisabled("%s", tr("Gjelder emnet slik det er på linjen som vises."));
    } else ImGui::TextDisabled("%s", tr("Ingen måling ennå."));
  }
  ImGui::Separator();
  ImGui::BeginDisabled(!matActive());
  if (ImGui::Button(tr("Lagre emnet som STL …"))) {
    std::string b = d->name; auto k = b.rfind('.'); if (k != std::string::npos && k > 0) b.resize(k);
    std::string p = pfd::save_file(tr("Lagre emnet som STL"), (d->path.empty() ? "" : files::dirName(d->path) + "/") + b + tr("-emne.stl"), {tr("STL-modell"), "*.stl"}).result();
    if (!p.empty()) { if (p.size() < 4 || lower(p.substr(p.size() - 4)) != ".stl") p += ".stl"; exportStl(p); }
  }
  ImGui::EndDisabled();
  ImGui::End();
}

/* ---------- Bretting per verktøy og program ---------- */
void App::foldUpdate(Document* d) {
  if (!d || !sim || !sim->ana || !sim->ana->ix || sim->ana->ix->docId != d->id) return;
  const nc::Doc* snap = nullptr;
  for (auto& s : sim->snap) if (s->id == d->id) snap = s.get();
  if (!snap || snap->ver != d->text.ver) return;
  static std::map<int, std::pair<const void*, long long>> done;
  auto key = std::make_pair((const void*)sim.get(), d->text.ver);
  if (done[d->id] == key) return;
  done[d->id] = key;
  const auto& L = d->text.lines;
  const Index& ix = *sim->ana->ix;
  int n = (int)L.size();
  std::vector<TextDoc::Fold> f;
  // programmer (bare når filen har flere)
  if (ix.progs.size() > 1)
    for (auto& p : ix.progs) if (p.end > p.start + 1 && p.end < n) f.push_back({p.start, std::min(p.end, n - 1), progName(p, ix)});
  // operasjoner: fra kommentarblokken foran verktøyskiftet til neste
  std::vector<std::pair<int, std::string>> heads;
  for (auto& it : sim->ana->items) {
    if (it.k != "tool" || it.line >= n) continue;
    const Prog* p = progOf(ix, it.line);
    int start = p ? p->start + 1 : 0;
    int h = it.line;
    while (h - 1 >= start) {
      if (commentOnly(L[h - 1])) { h--; continue; }
      if (setupOnly(L[h - 1]) && h - 2 >= start && commentOnly(L[h - 2])) { h--; continue; }
      break;
    }
    if (!heads.empty() && h <= heads.back().first) h = it.line;
    heads.push_back({h, it.title});
  }
  for (size_t i = 0; i < heads.size(); i++) {
    int a = heads[i].first;
    const Prog* p = progOf(ix, a);
    int end = p ? std::min(p->end, n - 1) : n - 1;
    int b = i + 1 < heads.size() ? std::min(end, heads[i + 1].first - 1) : end;
    if (p && i + 1 < heads.size()) { const Prog* q = progOf(ix, heads[i + 1].first); if (q != p) b = end; }
    while (b > a && trim(L[b]).empty()) b--;
    // la programslutt (M30, M99, %) stå synlig
    while (b > a && (trim(L[b]) == "%" || std::regex_search(upper(L[b]), std::regex("\\bM(30|99|02|2)\\b")))) b--;
    if (b > a + 1) f.push_back({a, b, heads[i].second});
  }
  std::sort(f.begin(), f.end(), [](auto& x, auto& y) { return x.a < y.a || (x.a == y.a && x.b > y.b); });
  // samme overskrift: behold det største
  std::vector<TextDoc::Fold> u;
  for (auto& x : f) if (u.empty() || u.back().a != x.a) u.push_back(x);
  d->text.setFolds(std::move(u));
}

/* ---------- Makro-feilsøker ---------- */
namespace {
using dbg::progAt;
dbg::Values dbgVals;
struct Expr { BlockP b; std::string err; };
Expr compile(const std::string& e) {
  Expr r;
  std::string t = trim(e);
  if (t.empty()) { r.err = tr("tomt"); return r; }
  r.b = parse("IF[" + t + "]GOTO1");
  if (!r.b || r.b->ifE < 0 || r.b->err()) { r.err = r.b && r.b->err() ? r.b->err()->msg : tr("ugyldig uttrykk"); r.b.reset(); }
  return r;
}
bool evalAt(const Expr& x, int t, double& out) { return x.b && dbgVals.eval(*x.b, t, out); }
std::string showV(bool ok, double v) { return !ok ? tr("feil") : isNil(v) ? tr("tom") : fmt(v, 4); }
void dbgUse(const SimResult& s) {
  std::vector<const Doc*> d;
  for (auto& x : s.snap) d.push_back(x.get());
  dbgVals.use(s.gen, s.m, std::move(d), s.docId);
}
}  // namespace

// kind: 0 steg inn, 1 steg over, 2 steg ut, 3 tilbake, 4 til markøren, 5 fortsett, 6 til start
void App::dbgStep(int kind) {
  if (!sim || !sim->m) return;
  auto& m = *sim->m;
  int N = (int)m.tl.size();
  if (!N) return;
  dbgUse(*sim);
  stop();
  dbgMsg.clear();
  int t = tpos;  // antall utførte blokker; gjeldende blokk er t-1
  int lvl = t > 0 ? m.tf[t - 1] : 0;
  auto go = [&](int blk, const std::string& why) { setT(blk + 1, true); dbgMsg = why; };
  switch (kind) {
    case 0: if (t < N) go(t, ""); else dbgMsg = tr("Programmet er ferdig."); return;
    case 3: if (t > 1) go(t - 2, ""); else { setT(0, true); } return;
    case 6: setT(0, true); dbgMsg = tr("Ved start."); return;
    case 1: for (int j = t; j < N; j++) if (m.tf[j] <= lvl) { go(j, ""); return; } break;
    case 2: for (int j = t; j < N; j++) if (m.tf[j] < lvl) { go(j, tr("Tilbake i ") + progAt(m, j)); return; } break;
    case 4: {
      Document* d = cur();
      int line = ed().cur.line;
      for (int j = t; j < N; j++) if (m.tl[j] == line && m.td[j] == d->id) { go(j, tr("Ved markøren")); return; }
      dbgMsg = tr("Linje ") + std::to_string(line + 1) + tr(" blir ikke utført etter dette punktet.");
      return;
    }
    case 5: {
      std::vector<Expr> W;
      for (auto& w : O.watches) W.push_back(compile(w));
      Expr cond = O.dbgCondOn ? compile(O.dbgCond) : Expr{};
      std::vector<double> prev(W.size());
      std::vector<bool> pok(W.size());
      for (size_t i = 0; i < W.size(); i++) pok[i] = evalAt(W[i], t, prev[i]);
      std::map<int, const std::set<int>*> bps;
      for (auto& d : docs) if (!d->text.stops.empty()) bps[d->id] = &d->text.stops;
      for (int j = t; j < N; j++) {
        auto b = bps.find(m.td[j]);
        if (b != bps.end() && b->second->count(m.tl[j]) && j > t - 1) { go(j, tr("Stoppunkt på linje ") + std::to_string(m.tl[j] + 1)); return; }
        for (size_t i = 0; i < W.size(); i++) {
          if (!W[i].b) continue;
          double v; bool ok = evalAt(W[i], j + 1, v);
          bool same = ok == pok[i] && (!ok || (isNil(v) && isNil(prev[i])) || v == prev[i]);
          if (!same) { go(j, O.watches[i] + tr(" endret seg: ") + showV(pok[i], prev[i]) + " → " + showV(ok, v)); return; }
        }
        if (cond.b) { double v; if (evalAt(cond, j + 1, v) && !isNil(v) && v != 0) { go(j, tr("Vilkåret er sant: ") + O.dbgCond); return; } }
      }
      setT(N, true);
      dbgMsg = tr("Kom til slutten uten å stoppe.");
      return;
    }
  }
  setT(N, true);
  dbgMsg = tr("Kom til slutten av programmet.");
}

void App::debugger() {
  if (!dbgOn) { dbgVals.clear(); return; }
  ImGui::SetNextWindowSize(ImVec2(440 * scale, 600 * scale), ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowPos(ImVec2(8 * scale, 150 * scale), ImGuiCond_FirstUseEver);
  if (dbgFocus) { ImGui::SetNextWindowFocus(); dbgFocus = false; }
  if (!ImGui::Begin(tr("Makro-feilsøker"), &dbgOn, ImGuiWindowFlags_NoCollapse)) { ImGui::End(); return; }
  if (!sim || !sim->m) { ImGui::TextDisabled("%s", tr("Venter på simuleringen …")); ImGui::End(); return; }
  auto& m = *sim->m;
  int N = (int)m.tl.size();
  dbgUse(*sim);
  // knapper
  ImGui::PushFont(fIcon, 17);
  auto ib = [&](const char* ic, const char* tip, int kind) {
    ImGui::PushID(kind);
    bool c = ImGui::Button(ic, ImVec2(34 * scale, 30 * scale));
    ImGui::PopID();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) { ImGui::PushFont(fUi, 0); ImGui::SetTooltip("%s", tip); ImGui::PopFont(); }
    if (c) dbgStep(kind);
    ImGui::SameLine();
  };
  ib(IC_SKIP_BACK, tr("Til start"), 6);
  ib(IC_STEP_BACK, tr("Én blokk tilbake (Shift+F10)"), 3);
  ib(IC_ARROW_DOWN_TO_DOT, tr("Steg inn: neste blokk, også inn i underprogram (F11)"), 0);
  ib(IC_REDO_DOT, tr("Steg over: neste blokk på samme nivå (F10)"), 1);
  ib(IC_ARROW_UP_FROM_DOT, tr("Steg ut: tilbake til programmet som kalte (Shift+F11)"), 2);
  ib(IC_TEXT_CURSOR_INPUT, tr("Kjør til linjen ved markøren"), 4);
  ib(IC_FAST_FORWARD, tr("Fortsett til stoppunkt, endret overvåket verdi eller sant vilkår (F5)"), 5);
  ImGui::PopFont();
  ImGui::NewLine();
  // posisjon og kallstakk
  int t = tpos;
  if (t <= 0) ImGui::TextDisabled("%s", tr("Ved start. Trykk F11 for første blokk."));
  else {
    int b = t - 1;
    std::string pn = progAt(m, b);
    ImGui::PushFont(fUiB, 0);
    ImGui::Text(tr("Linje %d  ·  %s"), m.tl[b] + 1, pn.c_str());
    ImGui::PopFont();
    ImGui::TextDisabled(tr("Blokk %s av %s, nivå %d%s"), thousands(t).c_str(), thousands(N).c_str(), m.tf[b], t >= N ? tr(" (ferdig)") : "");
    // tekst på linjen
    for (auto& d : docs) if (d->id == m.td[b] && m.tl[b] < (int)d->text.lines.size()) {
      ImGui::PushFont(fMono, 0);
      ImGui::PushStyleColor(ImGuiCol_ChildBg, TH.curLine);
      ImGui::BeginChild("ln", ImVec2(0, ImGui::GetTextLineHeightWithSpacing() + 8 * scale), ImGuiChildFlags_Borders);
      ImGui::TextUnformatted(d->text.lines[m.tl[b]].c_str());
      ImGui::EndChild();
      ImGui::PopStyleColor();
      ImGui::PopFont();
    }
    if (m.tf[b] > 0) {
      ImGui::TextDisabled("%s", tr("Kallstakk"));
      int lv = m.tf[b];
      for (int j = b - 1; j >= 0 && lv > 0; j--) {
        if (m.tf[j] < lv) {
          lv = m.tf[j];
          std::string s = "  " + progAt(m, j) + tr(", linje ") + std::to_string(m.tl[j] + 1);
          ImGui::PushID(j);
          if (ImGui::Selectable(s.c_str())) { for (auto& d : docs) if (d->id == m.td[j]) gotoLine(m.tl[j], d.get()); }
          ImGui::PopID();
        }
      }
    }
  }
  if (!dbgMsg.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, TH.acc); ImGui::TextWrapped("%s", dbgMsg.c_str()); ImGui::PopStyleColor(); }
  ImGui::Separator();
  // overvåking
  ImGui::PushFont(fUiB, 0); ImGui::TextUnformatted(tr("Overvåk")); ImGui::PopFont();
  ImGui::SameLine(); ImGui::TextDisabled("%s", tr("(variabel eller uttrykk, f.eks. #100 eller #1*2+#2)"));
  int del = -1;
  if (ImGui::BeginTable("w", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
    ImGui::TableSetupColumn(tr("Uttrykk"), ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn(tr("Verdi"), ImGuiTableColumnFlags_WidthFixed, 100 * scale);
    ImGui::TableSetupColumn(tr("Før"), ImGuiTableColumnFlags_WidthFixed, 80 * scale);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 26 * scale);
    ImGui::TableHeadersRow();
    for (size_t i = 0; i < O.watches.size(); i++) {
      Expr x = compile(O.watches[i]);
      double v = NIL, p = NIL;
      bool ok = evalAt(x, t, v), pk = t > 0 && evalAt(x, t - 1, p);
      bool changed = t > 0 && (ok != pk || (ok && !(isNil(v) && isNil(p)) && v != p));
      ImGui::TableNextRow();
      ImGui::PushID((int)i);
      ImGui::TableNextColumn(); ImGui::PushFont(fMono, 0); ImGui::TextUnformatted(O.watches[i].c_str()); ImGui::PopFont();
      ImGui::TableNextColumn();
      if (!x.b) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(TH.err), "%s", x.err.c_str());
      else if (changed) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(TH.acc), "%s", showV(ok, v).c_str());
      else ImGui::TextUnformatted(showV(ok, v).c_str());
      ImGui::TableNextColumn(); ImGui::TextDisabled("%s", t > 0 ? showV(pk, p).c_str() : "");
      ImGui::TableNextColumn();
      ImGui::PushFont(fIcon, 14);
      if (ImGui::SmallButton(IC_X)) del = (int)i;
      ImGui::PopFont();
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
  if (del >= 0) { O.watches.erase(O.watches.begin() + del); saveSettings(); }
  ImGui::SetNextItemWidth(-70 * scale);
  bool add = ImGui::InputTextWithHint("##wn", "#100", &watchNew, ImGuiInputTextFlags_EnterReturnsTrue);
  ImGui::SameLine();
  if ((ImGui::Button(tr("Legg til")) || add) && !trim(watchNew).empty()) { O.watches.push_back(trim(watchNew)); watchNew.clear(); saveSettings(); }
  ImGui::TextDisabled("%s", tr("Fortsett (F5) stopper når en overvåket verdi endrer seg."));
  ImGui::Separator();
  // vilkår
  if (ImGui::Checkbox(tr("Stopp når"), &O.dbgCondOn)) saveSettings();
  ImGui::SameLine();
  ImGui::SetNextItemWidth(-1);
  if (ImGui::InputTextWithHint("##cond", "#1 GT 10 AND #100 EQ 0", &O.dbgCond)) {}
  if (ImGui::IsItemDeactivatedAfterEdit()) saveSettings();
  if (O.dbgCondOn && !trim(O.dbgCond).empty()) { Expr c = compile(O.dbgCond); if (!c.b) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(TH.err), "%s", c.err.c_str()); }
  ImGui::Separator();
  // kalkulator
  ImGui::PushFont(fUiB, 0); ImGui::TextUnformatted(tr("Regn ut")); ImGui::PopFont();
  ImGui::SetNextItemWidth(-70 * scale);
  bool go = ImGui::InputTextWithHint("##calc", "SQRT[#1*#1+#2*#2]", &calcQ, ImGuiInputTextFlags_EnterReturnsTrue);
  ImGui::SameLine();
  if (ImGui::Button("=") || go) {
    Expr x = compile(calcQ);
    double v;
    calcR = !x.b ? x.err : evalAt(x, t, v) ? (isNil(v) ? tr("tom (#0)") : fmt(v, 6)) : tr("kan ikke regnes ut");
  }
  if (!calcR.empty()) { ImGui::PushFont(fMono, 0); ImGui::TextUnformatted(("= " + calcR).c_str()); ImGui::PopFont(); }
  ImGui::TextDisabled("%s", tr("Verdiene gjelder etter linjen over. Lokale #1–#33 hører til programmet\nsom kjører."));
  ImGui::End();
}

/* ---------- Kodesnutter ---------- */
void App::insertSnippet(const std::string& text) {
  Document* d = cur();
  if (!d) return;
  auto& e = ed();
  int line = e.cur.line;
  std::string t = text;
  t.erase(std::remove(t.begin(), t.end(), '\r'), t.end());
  bool emptyLine = trim(d->text.lines[line]).empty();
  if (emptyLine) { e.selectRange({line, 0}, {line, (int)d->text.lines[line].size()}); e.insert(t); }
  else { e.setCursor({line, 0}); e.insert(t + "\n"); }
  changed(d);
  msg(tr("Satt inn kodesnutt"));
}
void App::snipMenu() {
  if (!O.snippets.is_array() || O.snippets.empty()) O.snippets = defaultSnippets();
  Document* d = cur();
  std::string c = d ? d->ctl : "";
  bool any = false;
  for (auto& s : O.snippets) {
    std::string sc = s.value("ctl", "");
    if (!sc.empty() && sc != c) continue;
    any = true;
    std::string nm = tr(s.value("name", "?"));
    if (ImGui::MenuItem(nm.c_str(), sc.empty() ? tr("alle") : nullptr)) insertSnippet(s.value("text", ""));
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) { ImGui::BeginTooltip(); ImGui::PushFont(fMono, 0); ImGui::TextUnformatted(s.value("text", "").c_str()); ImGui::PopFont(); ImGui::EndTooltip(); }
  }
  // Er listen endret av brukeren, står ikke snuttene til nye maskiner i den. De hentes fra maskinfilen
  if (d && std::none_of(O.snippets.begin(), O.snippets.end(), [&](const json& s) { return s.value("ctl", "") == c; }))
    for (auto& [n, t] : machineDef(c).snippets) {
      any = true;
      const std::string code = i18n::comments(t);
      if (ImGui::MenuItem(tr(n))) insertSnippet(code);
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) { ImGui::BeginTooltip(); ImGui::PushFont(fMono, 0); ImGui::TextUnformatted(code.c_str()); ImGui::PopFont(); ImGui::EndTooltip(); }
    }
  if (!any) ImGui::TextDisabled("%s", tr("Ingen snutter for denne maskinen"));
  ImGui::Separator();
  if (ImGui::MenuItem(tr("Lagre merket kode som snutt …"), nullptr, false, ed().hasSel())) openDlg("snip", {{"new", ed().selText()}});
  if (ImGui::MenuItem(tr("Rediger snutter …"))) openDlg("snip");
}
void App::snipDlg() {
  bool open = dlgState.value("_o", true);
  dlgState["_o"] = false;
  if (!O.snippets.is_array() || O.snippets.empty()) O.snippets = defaultSnippets();
  static int sel = 0;
  static std::string nm, ctl, txt;
  auto loadSel = [&] {
    if (sel >= 0 && sel < (int)O.snippets.size()) { nm = O.snippets[sel].value("name", ""); ctl = O.snippets[sel].value("ctl", ""); txt = O.snippets[sel].value("text", ""); }
  };
  if (open) {
    if (dlgState.contains("new")) {
      O.snippets.push_back({{"name", tr("Ny snutt")}, {"ctl", cur() ? cur()->ctl : ""}, {"text", dlgState["new"].get<std::string>()}});
      sel = (int)O.snippets.size() - 1; saveSettings();
    }
    sel = std::max(0, std::min(sel, (int)O.snippets.size() - 1));
    loadSel();
  }
  if (!beginModal(tr("Kodesnutter"), open, 780 * scale, 520 * scale)) return;
  float H = ImGui::GetContentRegionAvail().y - 44 * scale;
  ImGui::BeginChild("l", ImVec2(250 * scale, H), ImGuiChildFlags_Borders);
  const std::vector<std::array<std::string, 2>> CN = [] { std::vector<std::array<std::string, 2>> v{{"", tr("Alle maskiner")}}; for (auto& m : machines()) v.push_back({m.id, tr(m.name)}); return v; }();
  static bool allM = false;
  ImGui::Checkbox(tr("Vis alle maskiner"), &allM);
  ImGui::Separator();
  for (int i = 0; i < (int)O.snippets.size(); i++) {
    std::string c = O.snippets[i].value("ctl", "");
    if (!allM && i != sel && !c.empty() && cur() && c != cur()->ctl) continue;
    std::string lb = tr(O.snippets[i].value("name", "?"));
    for (auto& x : CN) if (c == x[0] && !c.empty()) lb += std::string("  ·  ") + x[1];
    ImGui::PushID(i);
    if (ImGui::Selectable(lb.c_str(), sel == i)) { sel = i; loadSel(); }
    ImGui::PopID();
  }
  ImGui::EndChild();
  ImGui::SameLine();
  ImGui::BeginChild("r", ImVec2(0, H));
  bool ch = false;
  if (sel >= 0 && sel < (int)O.snippets.size()) {
    ImGui::TextDisabled("%s", tr("Navn")); ImGui::SetNextItemWidth(-1); ch |= ImGui::InputText("##nm", &nm);
    ImGui::TextDisabled("%s", tr("Maskin"));
    std::string cl = tr("Alle maskiner");
    for (auto& x : CN) if (ctl == x[0]) cl = x[1];
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##c", cl.c_str())) { for (auto& x : CN) if (ImGui::Selectable(x[1].c_str(), ctl == x[0])) { ctl = x[0]; ch = true; } ImGui::EndCombo(); }
    ImGui::TextDisabled("%s", tr("Kode"));
    ImGui::PushFont(fMono, 0);
    ch |= ImGui::InputTextMultiline("##t", &txt, ImVec2(-1, ImGui::GetContentRegionAvail().y), ImGuiInputTextFlags_AllowTabInput);
    ImGui::PopFont();
    if (ch) { O.snippets[sel] = {{"name", nm}, {"ctl", ctl}, {"text", txt}}; }
    if (ImGui::IsItemDeactivatedAfterEdit()) saveSettings();
  }
  ImGui::EndChild();
  if (ImGui::Button(tr("Ny"))) { O.snippets.push_back({{"name", tr("Ny snutt")}, {"ctl", cur() ? cur()->ctl : ""}, {"text", ""}}); sel = (int)O.snippets.size() - 1; loadSel(); saveSettings(); }
  ImGui::SameLine();
  if (ImGui::Button(tr("Slett")) && sel >= 0 && sel < (int)O.snippets.size()) { O.snippets.erase(O.snippets.begin() + sel); sel = std::max(0, sel - 1); loadSel(); saveSettings(); }
  ImGui::SameLine();
  if (ImGui::Button(tr("Sett inn")) && sel >= 0 && sel < (int)O.snippets.size()) { saveSettings(); ImGui::CloseCurrentPopup(); dlg.clear(); insertSnippet(txt); ImGui::EndPopup(); return; }
  ImGui::SameLine();
  if (ImGui::Button(tr("Gjenopprett standard"))) { restoreSnippets(O.snippets); loadSel(); saveSettings(); msg(tr("Standardsnuttene er på plass. Egne snutter er beholdt.")); }
  ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - 70 * scale);
  if (ImGui::Button(tr("Lukk"), ImVec2(70 * scale, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) { saveSettings(); ImGui::CloseCurrentPopup(); dlg.clear(); }
  ImGui::EndPopup();
}

/* ---------- Historikk ---------- */
std::string App::histDir(const Document* d) const {
  if (!d || d->path.empty()) return "";
  uint32_t h = 2166136261u;
  for (unsigned char c : d->path) { h ^= c; h *= 16777619u; }
  std::string base = files::baseName(d->path), s;
  for (char c : base) s += (isAlpha(c) || isDig(c) || c == '-' || c == '_' || c == '.' || (unsigned char)c >= 0x80) ? c : '_';
  char hx[12]; std::snprintf(hx, sizeof hx, "%08x", h);
  return cfgDir + "/historikk/" + s + "-" + hx;
}
bool App::histSave(Document* d, const std::string& content, bool before, std::string* err) { return hist::save(histDir(d), content, before, O.histKeep, std::time(nullptr), err); }
void App::histDlg() {
  bool open = dlgState.value("_o", true);
  dlgState["_o"] = false;
  Document* d = cur();
  if (!beginModal(tr("Historikk"), open, 720 * scale, 520 * scale)) return;
  static std::shared_ptr<hist::Job> job;
  static long long jobVer = -1;
  auto halt = [&] { if (job) job->stop = true; job.reset(); histWait = false; };
  auto close = [&] { ImGui::CloseCurrentPopup(); dlg.clear(); halt(); };
  std::string dir = histDir(d);
  ImGui::PushTextWrapPos(0);
  if (dir.empty()) ImGui::TextUnformatted(tr("Programmet er ikke lagret ennå. Historikken starter første gang du lagrer."));
  else ImGui::TextUnformatted((tr("Hver lagring av ") + d->name + tr(" tas vare på (de siste ") + std::to_string(O.histKeep) + tr("). Er filen endret utenfor editoren, tas den versjonen også vare på før lagring.")).c_str());
  ImGui::PopTextWrapPos();
  // Versjonene leses i bakgrunnen: 60 av et stort program tar over et sekund, og mappen kan ligge på nettverket
  if (open || !job || jobVer != d->text.ver) {
    halt();
    job = std::make_shared<hist::Job>(); jobVer = d->text.ver;
    bg::start("historikk", [j = job, dir, now = d->text.lines] { hist::read(*j, dir, now); },
              [j = job](const char* why) { { std::lock_guard<std::mutex> g(j->mu); j->err = why; } j->done = true; });
  }
  const bool done = job->done;
  histWait = !done;
  std::vector<hist::Row> rows; std::string err; bool listed;
  { std::lock_guard<std::mutex> g(job->mu); rows = job->rows; err = job->err; listed = job->listed; }
  int act2 = -1, what = 0;
  if (ImGui::BeginTable("h", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerH, ImVec2(0, ImGui::GetContentRegionAvail().y - (rows.empty() ? 62 : 44) * scale))) {
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn(tr("Lagret"), ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn(tr("Linjer"), ImGuiTableColumnFlags_WidthFixed, 70 * scale);
    ImGui::TableSetupColumn(tr("Ulikt nå"), ImGuiTableColumnFlags_WidthFixed, 90 * scale);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 110 * scale);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 110 * scale);
    ImGui::TableHeadersRow();
    for (int i = 0; i < (int)rows.size(); i++) {
      auto& r = rows[i];
      const char* wait = done ? "–" : "…";  // «–»: filen kunne ikke leses
      ImGui::TableNextRow();
      ImGui::PushID(i);
      ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted((r.when + (r.before ? tr("  (filen før lagring)") : "")).c_str());
      ImGui::TableNextColumn(); ImGui::TextUnformatted(r.lines < 0 ? wait : thousands(r.lines).c_str());
      ImGui::TableNextColumn(); if (r.ch) ImGui::Text("%d %s", r.ch, r.ch == 1 ? tr("linje") : tr("linjer")); else ImGui::TextDisabled("%s", r.lines < 0 ? wait : tr("lik"));
      ImGui::TableNextColumn(); if (ImGui::Button(tr("Sammenlign"), ImVec2(-1, 0))) { act2 = i; what = 1; }
      ImGui::TableNextColumn(); if (ImGui::Button(tr("Gjenopprett"), ImVec2(-1, 0))) { act2 = i; what = 2; }
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
  if (!err.empty()) ImGui::TextDisabled("%s", err.c_str());
  else if (rows.empty() && !dir.empty()) ImGui::TextDisabled("%s", listed ? tr("Ingen lagrede versjoner ennå.") : "…");
  if (act2 >= 0) {
    std::string t;
    if (files::read(rows[act2].path, t)) {
      t = decodeText(t);
      if (what == 1) {
        Document* src = d;
        Document* v = addDoc(d->name + " (" + rows[act2].when + ")", t, "", "utf8", "", d->ctl);
        if (v) {
          v->text.markClean();
          setSplit(true);
          show(0, src); show(1, v); act = 0;
          close(); ImGui::EndPopup();
          startCmp();
          return;
        }
      } else {
        auto ls = splitLines(t);
        d->text.replaceAll(ls, ed().cur);
        changed(d);
        msg(tr("Gjenopprettet versjonen fra ") + rows[act2].when + tr(". Angre med Ctrl+Z."));
        close();
      }
    }
  }
  if (!dir.empty() && ImGui::Button(tr("Åpne mappen"))) { std::error_code ec; fs::create_directories(u8p(dir), ec); openExternal(dir); }
  ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - 70 * scale);
  if (ImGui::Button(tr("Lukk"), ImVec2(70 * scale, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close();
  ImGui::EndPopup();
}

/* ---------- Jobbinfo ---------- */
namespace {
const char* JF[8][2] = {{"kunde", N_("Kunde")}, {"tegning", N_("Tegningsnummer")}, {"rev", N_("Revisjon")}, {"ordre", N_("Ordre / jobb")}, {"antall", N_("Antall")}, {"materiale", N_("Materiale")}, {"programmerer", N_("Programmerer")}, {"merknad", N_("Merknad")}};
}
std::string App::jobKey(const Document* d) const { return d->path.empty() ? "navn:" + d->name : d->path; }
void App::jobDlg() {
  bool open = dlgState.value("_o", true);
  dlgState["_o"] = false;
  Document* d = cur();
  static json J;
  if (open) {
    if (!loadJobs()) { dlg.clear(); return; }
    J = jobs.contains(jobKey(d)) && jobs[jobKey(d)].is_object() ? jobs[jobKey(d)] : json::object();
  }
  if (!beginModal(tr("Jobbinfo"), open, 560 * scale)) return;
  ImGui::TextDisabled("%s", d->name.c_str());
  ImGui::TextDisabled("%s", tr("Vises på oppsettarket. Lagres i innstillingene, ikke i NC-filen."));
  ImGui::Spacing();
  for (auto& f : JF) {
    std::string v = J.contains(f[0]) && J[f[0]].is_string() ? J[f[0]].get<std::string>() : "";
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(tr(f[1]));
    ImGui::SameLine(150 * scale);
    ImGui::SetNextItemWidth(380 * scale);
    bool c = std::strcmp(f[0], "merknad") == 0 ? ImGui::InputTextMultiline((std::string("##") + f[0]).c_str(), &v, ImVec2(380 * scale, 70 * scale)) : ImGui::InputText((std::string("##") + f[0]).c_str(), &v);
    if (c) J[f[0]] = v;
  }
  if (ImGui::Button(tr("Hent fra programmet"))) {
    // tittel (kommentar på O-linjen) som tegningsnummer, og REV
    if (std::string t = trim(startTitle()); !t.empty()) {
      std::smatch m;
      static const std::regex rev("\\bREV\\.?\\s*([A-Z0-9-]+)", std::regex::icase);
      if (std::regex_search(t, m, rev)) { J["rev"] = m[1].str(); t = trim(t.substr(0, m.position(0))); }
      static const std::regex ext("\\.(EIA|NC|TXT|MIN)$", std::regex::icase);
      t = trim(std::regex_replace(t, ext, ""));
      if (!t.empty()) J["tegning"] = t;
    }
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Tegningsnummer og revisjon fra kommentaren på O-linjen"));
  ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - 160 * scale);
  if (ImGui::Button(tr("Avbryt"), ImVec2(75 * scale, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) { ImGui::CloseCurrentPopup(); dlg.clear(); }
  ImGui::SameLine();
  if (ImGui::Button(tr("Lagre"), ImVec2(75 * scale, 0))) {
    json clean = json::object();
    for (auto& [k, v] : J.items()) if (v.is_string() && !trim(v.get<std::string>()).empty()) clean[k] = v;
    if (saveJob(d, clean)) { ImGui::CloseCurrentPopup(); dlg.clear(); }
  }
  ImGui::EndPopup();
}
