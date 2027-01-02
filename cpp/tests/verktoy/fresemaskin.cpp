// Fresemaskiner: X er ikke diameter, G17 og mating per minutt fra start, blokk som emne, verktøyet langs Z også i et dreid
// plan, og volumet som er igjen regnet for hånd
#include <cstdio>
#include <memory>

#include "../../src/engine/analyze.h"
#include "../../src/engine/machine.h"
#include "../../src/engine/machines.h"
#include "../../src/ui/solid.h"
#include "../../src/ui/tools.h"

using namespace nc;
static int n = 0, bad = 0;
static void ok(const std::string& t, bool r, const std::string& w = "") { n++; if (!r) { bad++; std::printf("FEIL %s: %s\n", t.c_str(), w.c_str()); } }
struct K { Doc d; std::unique_ptr<Machine> m; Analysis a; SolidRun r; SolidGuess g; std::string f, w; double left = 0, cut = 0; };  // cut: volumet som er tatt bort
static std::unique_ptr<K> go(const std::string& s, const char* ctl, std::array<double, 6> b = {0, 0, 0, 0, 0, 0}) {
  static int ver = 1;
  auto k = std::make_unique<K>();
  k->d.id = 1; k->d.ver = ver++; k->d.ctl = ctl; k->d.lathe = true; k->d.lines = splitLines(s);
  Opt o; o.tm = timeDefaults(ctl);
  k->m = std::make_unique<Machine>(std::vector<const Doc*>{&k->d}, 1, o); k->m->run(); k->m->finish();
  k->a = analyze(k->d, {&k->d});
  for (auto* p : {&k->m->probs, &k->a.probs}) for (auto& x : *p) (x.sev == "feil" ? k->f : k->w) += x.msg + "; ";
  k->r.defs = toolDefs(*k->m, &k->a, {}, {});
  k->g = guessStock(*k->m, &k->r.defs);
  if (b[1] > b[0]) {
    std::vector<ToolInfo> T(k->r.defs.size());
    for (size_t i = 0; i < T.size(); i++) { T[i].geo.r = compRadius(k->r.defs[i]); T[i].geo.comp = k->r.defs[i].comp; }
    k->r.comp = compensate(*k->m, T);
    k->r.start.initBox(b[0], b[1], b[2], b[3], b[4], b[5]);
    runSolid(k->r, *k->m);
    k->left = solidAt(k->r, *k->m, (int)k->m->steps.size()).volume();
    k->cut = k->r.start.volume() - k->left;
  }
  return k;
}
static std::string at(const K& k, size_t i) { if (i >= k.m->steps.size()) return "?"; const size_t b = (size_t)k.m->steps[i].b * 3; auto& p = k.m->pts; return fmt(p[b], 3) + " " + fmt(p[b + 1], 3) + " " + fmt(p[b + 2], 3); }

int main() {
  const std::string H = "%\nO1\nG21 G17 G40 G49 G80 G90\n", E = "G0 Z50.\nM30\n%";
  for (auto& m : machines()) {
    if (!m.mill || m.osp) continue;
    auto k = go(H + "T1 M6 (ENDEFRES D10)\nG54 G0 X20. Y10. S1000 M3\nG43 H1 Z5.\nG1 Z-4. F100\nG2 X30. Y20. I10. J0.\n" + E, m.id.c_str());
    ok(m.id + ": X er ikke diameter", at(*k, 0).rfind("20 10", 0) == 0, at(*k, 0));
    ok(m.id + ": uten feil", k->f.empty(), k->f);
    ok(m.id + ": bue i G17", at(*k, 3) == "30 20 -4" && k->m->steps[3].t == 2, at(*k, 3));
    // 9 mm i F100 mm/min er 5,4 s
    ok(m.id + ": mating per minutt", std::fabs(k->m->steps[2].dt * 60 - 5.4) < 0.3, fmt(k->m->steps[2].dt * 60, 3));
    for (auto& s : k->m->steps) ok(m.id + ": fres langs Z", s.mill && s.hasV && s.v[2] == 1);
  }
  // Spor rett gjennom en blokk på 60 x 40 x 20: 10 bredt og 5 dypt
  auto k = go(H + "T1 M6 (ENDEFRES D10)\nG54 G0 X-10. Y20. S1000 M3\nG43 H1 Z5.\nZ-5.\nG1 X70. F300\n" + E, "haas-vf", {0, 60, 0, 40, -20, 0});
  ok("spor: volum", std::fabs(k->cut - 60 * 10 * 5) < 0.01 * 3000, fmt(k->cut, 1));
  ok("spor: ingen treff", k->r.hits.empty() && k->r.bodyHits.empty());
  // Hull Ø10, 10 dypt målt ved spissen. Spissen er en kjegle, og tar en tredel av sylinderen
  k = go(H + "T1 M6 (BOR D10)\nG54 G0 X30. Y20. S1000 M3\nG43 H1 Z5.\nG81 Z-10. R2. F100\nG80\n" + E, "fanuc-mill", {0, 60, 0, 40, -20, 0});
  const double spiss = 5 / std::tan(k->r.defs[0].ang / 2 * PI / 180), hull = PI * 25 * (10 - spiss * 2 / 3);
  ok("hull: volum", std::fabs(k->cut - hull) < 0.01 * hull, fmt(k->cut, 1) + ", skal være " + fmt(hull, 1) + ", vinkel " + fmt(k->r.defs[0].ang) + ", R " + fmt(k->r.defs[0].R) + ", rute " + fmt(k->r.start.h, 3));
  // G41 rundt 100 x 60: emnet foreslås ut fra konturen, ikke innkjøringen
  const std::string kont = H + "T1 M6 (ENDEFRES D16)\nG54 G0 X-15. Y-15. S1000 M3\nG43 H1 Z5.\nZ-10.\nG41 D1 G1 X0. F500\nY60.\nX100.\nY0.\nX-15.\nG40 Y-15.\n" + E;
  k = go(kont, "haas-vf", {-5, 105, -5, 65, -20, 0});
  ok("emnet foreslås som blokk", k->g.box && k->g.b[0] == -2 && k->g.b[1] == 102 && k->g.b[2] <= 0 && k->g.b[3] == 62 && k->g.b[4] == -10, fmt(k->g.b[0]) + " " + fmt(k->g.b[1]) + " " + fmt(k->g.b[2]) + " " + fmt(k->g.b[3]) + " " + fmt(k->g.b[4]));
  ok("kontur: volum", std::fabs(k->cut - (110 * 70 - 100 * 60) * 10) < 0.01 * 17000, fmt(k->cut, 1));
  // Dreid plan: 30 grader om X etter 90 om Z. Verktøyet står langs den nye Z-aksen
  k = go(H + "T1 M6 (BOR D10)\nG54 G0 X0. Y0. S1000 M3\nG68.2 X50. Y0. Z0. I90. J30. K-90.\nG53.1\nG43 H1 Z50.\nX0. Y0. Z5.\nG1 Z-10. F100\nG69\n" + E, "mazak-variaxis");
  bool tilt = false; for (auto& s : k->m->steps) if (s.line == 9 && s.t == 1) tilt = std::fabs(s.v[0] - 0.5) < 1e-9 && std::fabs(s.v[2] - std::cos(PI / 6)) < 1e-9;
  ok("dreid plan: verktøyaksen følger", tilt);
  // Det som ikke er med, sies fra om
  k = go(H + "T1 M6 (ENDEFRES D10)\nG54 G0 X0. Y0. B90. S1000 M3\n" + E, "haas-umc");
  ok("rotasjonsakser gir advarsel", k->w.find("Rotasjonsaksene") != std::string::npos && k->f.empty(), k->w + k->f);
  // Haas: G154 er G54.1, og M97 er et lokalt underprogram
  k = go(H + "T1 M6 (ENDEFRES D10)\nG154 P2 G0 X1. Y1. S1000 M3\nM97 P100 L2\nM30\nN100 G91 X5.\nG90\nM99\n%", "haas-vf");
  ok("Haas: G154 og M97", k->f.empty() && k->m->steps[0].w == "54.1P2" && at(*k, k->m->steps.size() - 1).rfind("11 1", 0) == 0, k->f + k->m->steps[0].w + " " + at(*k, k->m->steps.size() - 1));
  // Haas dreiebenk: M133 P er turtallet til det roterende verktøyet
  k = go("%\nO1\nG21 G40 G99\nT0101 (BOR D5)\nM154\nG98\nM133 P2000\nG0 X60. Z-10. C0.\nG1 X40. F100\nM135\nM155\nM30\n%", "haas-st");
  double sp = 0; for (auto& s : k->m->steps) if (s.t == 1) sp = s.S;
  ok("Haas: M133 P2000", sp == 2000 && k->f.empty(), fmt(sp) + k->f);
  ok("T100 på fres er verktøy 100", go(H + "T100 M6\nG0 X1.\n" + E, "haas-vf")->m->tools[0].T == 100);
  std::printf("fresemaskin: %d av %d ok\n", n - bad, n);
  return bad ? 1 : 0;
}
