// Okuma OSP: linjene som er oversatt, og banen de gir. Alt er regnet for hånd
#include <cstdio>

#include "../../src/engine/analyze.h"
#include "../../src/engine/machine.h"
#include "../../src/engine/machines.h"
#include "../../src/engine/osp.h"

using namespace nc;
static int n = 0, bad = 0;
static void ok(const std::string& t, bool r, const std::string& w = "") { n++; if (!r) { bad++; std::printf("FEIL %s: %s\n", t.c_str(), w.c_str()); } }
static std::string tr1(const std::string& s, bool mill = false) {
  std::vector<OspNote> nt; std::string o;
  for (auto& l : ospLines(splitLines(s), mill, false, nt)) o += (o.empty() ? "" : "|") + trim(l);
  for (auto& x : nt) o += " !" + std::to_string(x.line + 1);
  return o;
}
static void want(const std::string& in, const std::string& out, bool mill = false) { const auto r = tr1(in, mill); ok(in, r == out, "ble " + r + ", ikke " + out); }
struct R { Doc d; std::unique_ptr<Machine> m; std::string f, a; };
static std::unique_ptr<R> run(const std::string& s, const char* ctl) {
  static int ver = 1;
  auto r = std::make_unique<R>();
  r->d.id = 1; r->d.ver = ver++; r->d.ctl = ctl; r->d.lathe = true; r->d.lines = splitLines(s);
  Opt o; o.tm = timeDefaults(ctl);
  r->m = std::make_unique<Machine>(std::vector<const Doc*>{&r->d}, 1, o);
  r->m->run(); r->m->finish();
  for (auto& p : r->m->probs) (p.sev == "feil" ? r->f : r->a) += std::to_string(p.line + 1) + " " + p.msg + "; ";
  for (auto& p : analyze(r->d, {&r->d}).probs) (p.sev == "feil" ? r->f : r->a) += std::to_string(p.line + 1) + " " + p.msg + "; ";
  return r;
}
// Dypeste mating på linjen (fra 1): X i diameter, og Z
static std::string low(const R& r, int line) {
  double x = 1e9, z = 1e9; int k = 0;
  for (auto& s : r.m->steps) if (s.line == line - 1 && s.t > 0) { k++; x = std::min(x, 2 * r.m->pts[(size_t)s.b * 3]); z = std::min(z, r.m->pts[(size_t)s.b * 3 + 2]); }
  return std::to_string(k) + ": X" + fmt(x, 3) + " Z" + fmt(z, 3);
}

int main() {
  // ---- Ordene på dreiebenk ----
  want("G95 G1 X50 F0.2", "G99 G1 X50. F0.2");
  want("G94 G1 Z-5 F100", "G98 G1 Z-5. F100");
  want("G91 G1 X2 Z-3", "G1 U2. W-3.");
  want("G3 X40 Z-10 L5", "G3 X40. Z-10. R5.");
  want("G1 G76 X50 L2 F0.1", "G1 X50. F0.1 ,R2.");
  want("T010203", "T0203");
  want("G15 H2", "G55");
  want("G4 F2", "G4 X2.");
  want("SB=1500 M13", "S1500 M13");
  want("V1=3.5", "#<V1>=3.5");
  want("G0 X=V1+2 Z5", "G0 X[#<V1>+2] Z5.");
  want("IF [V1 GE 2] N10\nG0 X1\nN10 M2", "IF [#<V1>GE2] GOTO 10|G0 X1.|N10 M2");
  want("GOTO NSLUTT\nNSLUTT M2", "GOTO 90000001|N90000001 M2");
  want("CALL O20 Q3\nRTS", "M98 P20 L3|M99");
  want("(G0 X1) M8", "M8 (G0 X1)");
  want("G0 M99", "G0");  // trykket på bakdokken
  want("G137 C0", "C0. !1");
  want("G33 Z-20 F1.5", "G32 Z-20. F1.5");
  want("$TEST.MIN%", "(TEST.MIN)");
  // ---- og på fres ----
  want("G15 H8", "G54.1 P2", true);
  want("G56 H3 Z50", "G43 Z50. H3", true);
  want("G53", "G49", true);
  want("G71 Z100", "", true);
  want("G81 X1 Y2 Z-5 R2 F100 M53", "G81 G98 X1. Y2. Z-5. R2. F100", true);

  // ---- LAP: 4 mm diameter per kutt fra Ø62 til Ø30, 0,4 og 0,1 igjen ----
  const std::string lap = "T0101\nG97 S800 M3\nG0 X62 Z2\nG85 NLAP1 D4 F0.3 U0.4 W0.1\nNLAP1 G81\nG0 X30\nG1 Z-20 F0.15\nX60\nG80\nG87 NLAP1\nM2";
  auto a = run(lap, "okuma-lb");
  ok("LAP uten feil", a->f.empty(), a->f);
  ok("LAP grov", low(*a, 4).find(": X30.4 Z-19.9") != std::string::npos, low(*a, 4));
  ok("LAP første kutt er 2 mm i radius", [&] { for (auto& s : a->m->steps) if (s.line == 3 && s.t > 0) return std::fabs(a->m->pts[(size_t)s.b * 3] - 29) < 1e-9; return false; }());
  ok("LAP slett følger konturen", low(*a, 7) == "1: X30 Z-20" && low(*a, 8) == "1: X60 Z-20", low(*a, 7) + " " + low(*a, 8));
  ok("LAP uten kontur gir advarsel", !run("G85 NFEIL D4 F0.3\nM2", "okuma-lb")->a.empty());
  // ---- Gjenge: bunnen er X, 1,84 i diameter gir 0,92 dyp ----
  a = run("G97 S800 M3\nG0 X34 Z5\nG71 X28.16 Z-15 D0.6 H1.84 F1.5\nM2", "okuma-lb");
  ok("G71 gjenge", a->f.empty() && low(*a, 3).find(": X28.16 Z-15") != std::string::npos, low(*a, 3) + a->f);
  ok("G71 er gjenging", [&] { for (auto& s : a->m->steps) if (s.line == 2 && s.t == 4) return s.F == 1.5; return false; }());
  // ---- Stikking og boring ----
  a = run("G97 S800 M3\nG0 X52 Z-30\nG73 X40 Z-30 D4 F0.08\nG0 X60\nG0 X0 Z5\nG74 X0 Z-30 D10 F0.15\nM2", "okuma-lb");
  ok("G73 stikker i tre hakk", low(*a, 3) == "3: X40 Z-30", low(*a, 3));
  ok("G74 borer", a->f.empty() && low(*a, 6) == "4: X0 Z-30", low(*a, 6) + a->f);
  a = run("M110\nSB=2000 M13\nG94\nG0 X40 Z5 C0\nG181 X40 Z-10 C0 K3 F100\nC90\nG180\nM2", "okuma-lb");
  ok("G181 i enden", a->f.empty() && low(*a, 5) == "1: X40 Z-10" && low(*a, 6).substr(0, 1) == "1", low(*a, 5) + " " + low(*a, 6) + a->f);
  // ---- Koder som ikke er med, sies fra om én gang ----
  a = run("G0 X10\nG137\nG136\nG137\nM2", "okuma-lb");
  ok("G137 gir én advarsel", a->a.find("2 Okuma G137") != std::string::npos && a->a.find("4 Okuma") == std::string::npos, a->a);
  // ---- Fres ----
  a = run("G15 H1\nG90 G17\nT1 M6\nG56 H1 G0 Z50 S3000 M3\nG81 X10 Y20 Z-12 R2 F120 M54\nX30\nG80\nG3 X10 Y20 R15\nM2", "okuma-genos-m");
  ok("fres", a->f.empty() && low(*a, 5) == "1: X20 Z-12" && low(*a, 6) == "1: X60 Z-12", low(*a, 5) + " " + low(*a, 6) + a->f);  // low() gir dobbel X
  // ---- Gjenkjenning ----
  auto is = [&](const std::string& s, const char* o, const char* v) { const auto r = detect(splitLines(s), o); ok("gjenkjent: " + s.substr(0, 30), r == v, r); };
  is(lap, "auto", "okuma-lb"); is(lap, "maz", "okuma-lb"); is(lap, "okuma-lu", "okuma-lu");
  is("G15 H1\nT1 M6\nG56 H1 G0 Z50\nX10 Y10\nM2", "auto", "okuma-genos-m");
  is("G21 G18 G40 G99\nT0101\nG96 S200 M3\nG0 X50. Z2.\nN10 G85 Z-20. R2. F0.1\nM30", "auto", "fl");
  is("G90 G15 G17\nT1 M6\nG15 G43 H1 Z50.\nX1. Y1.\nM30", "auto", "fanuc-mill");

  std::printf("okuma: %d av %d ok\n", n - bad, n);
  return bad ? 1 : 0;
}
