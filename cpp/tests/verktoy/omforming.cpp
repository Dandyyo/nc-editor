// Omforming og omnummerering av kode. Tilfeldige, men riktige programmer for alle maskinene kjøres før og etter i
// simulatoren: banen skal være lik (omregning) eller flyttet akkurat som bedt om (flytt, speil, roter og skaler).
// Det som ikke kan endres riktig, skal nektes eller meldes. «omforming 50000» prøver flere programmer, «omforming 1 77» bare frø 77
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <random>
#include <string>

#include "engine/analyze.h"
#include "engine/machine.h"
#include "engine/xform.h"
#include "ui/checks.h"

using namespace nc;
using Lines = std::vector<std::string>;

static int bad = 0, n = 0;
static void ok(bool b, const std::string& what) { n++; if (!b) { bad++; std::printf("AVVIK %s\n", what.c_str()); } }

struct Run { Doc d; std::unique_ptr<Machine> m; };
static std::unique_ptr<Run> run(const Lines& L, const std::string& ctl, bool skip = true) {
  static long long ver = 1;
  auto r = std::make_unique<Run>();
  r->d.id = 1; r->d.ver = ver++; r->d.lines = L; r->d.ctl = ctl;
  Opt o; o.tm = timeDefaults(ctl); o.skip = skip;
  r->m = std::make_unique<Machine>(std::vector<const Doc*>{&r->d}, 1, o);
  r->m->run(); r->m->finish();
  return r;
}
static V3 pt(const Machine& m, int i) { return {m.pts[(size_t)i * 3], m.pts[(size_t)i * 3 + 1], m.pts[(size_t)i * 3 + 2]}; }
static std::string fault(const Machine& m) { for (auto& p : m.probs) if (p.sev == "feil") return std::to_string(p.line + 1) + ": " + p.msg; return ""; }
static std::string join(const Lines& L) { std::string s; for (auto& l : L) s += l + "\n"; return s; }

// ---------- tilfeldige programmer ----------
struct Gen {
  std::mt19937 g;
  std::string ctl;
  bool la, mill, geo;         // G-kodesystem A, fresing i G17, skal flyttes eller roteres
  Lines L;
  bool inc = false;           // G91
  bool full = false;          // bare X og Z, ikke U og W
  double p[3] = {0, 0, 0};    // posisjonen som den er skrevet
  int label = 10, from = 0;

  Gen(unsigned seed, const std::string& c, bool move) : g(seed * 7919), ctl(c), la(machineDef(c).sysA), geo(move) { mill = machineDef(c).mill || (!la && R(2)); }
  int R(int k) { return (int)(g() % (unsigned)k); }
  double U(double a, double b) { return std::round((a + (b - a) * (g() / 4294967296.0)) * 1000) / 1000; }
  static double r3(double v) { return std::round(v * 1000) / 1000; }
  static std::string num(double v) { const std::string s = fmt(r3(v), 3); return s.find('.') == std::string::npos ? s + "." : s; }
  void add(const std::string& s) { L.push_back(s); }
  // Ett mål: absolutt, i G91 eller som U/W
  std::string to(int a, double v) {
    const double d = v - p[a]; p[a] = r3(v);
    if (la && !full && a != 1 && R(3) == 0) return std::string(" ") + "UVW"[a] + num(d);
    return std::string(" ") + "XYZ"[a] + num(!la && inc ? d : v);
  }
  void mode(bool want) { if (inc != want) { inc = want; add(inc ? "G91" : "G90"); } }
  std::string some() { if (la || R(4)) return ""; inc = !inc; return inc ? "G91 " : "G90 "; }
  void all() { mode(false); full = true; std::string s = "G0" + to(0, U(10, 60)); if (mill) s += to(1, U(-30, 30)); add(s + to(2, U(1, 10))); full = false; }

  // Linje med vinkel: én akse og A eller ,A, målt fra den første aksen i planet
  void angle() {
    const int a = mill ? 0 : 2, b = mill ? 1 : 0;
    const double kb = mill ? 1 : 2, w = U(-170, 170), t = std::tan(w * D2R);
    const bool first = std::fabs(t) < 1;
    const std::string s = some() + "G1", A = (R(2) ? " ,A" : " A") + num(w);
    if (first) { const double v = U(mill ? 5 : -30, mill ? 40 : 5), m = (v - p[a]) * t * kb; add(s + to(a, v) + A + " F100"); p[b] += m; }
    else { const double v = U(8, 60), m = (v - p[b]) / kb / t; add(s + to(b, v) + A + " F100"); p[a] += m; }
    p[a] = r3(p[a]); p[b] = r3(p[b]);
  }
  // X og C i G12.1: C er en lengde, og X er diameter på dreiebenk
  void polar() {
    if (geo) return angle();
    const double kx = mill ? 1 : 2, r = U(3, 12);
    mode(false); add("G0 X" + num(20 * kx) + " C0."); add("G12.1");
    add("G1 X" + num(20 * kx) + " C" + num(r) + " F100");
    auto q = [&](const char* g, double x, double c, double i, double j, bool ir) { add(std::string(g) + " X" + num(x * kx) + " C" + num(c) + (ir ? " R" + num(r) : " I" + num(i) + " J" + num(j))); };
    q("G3", 20 - r, 2 * r, -r, 0, R(2)); q("G2", 20 - 2 * r, 3 * r, 0, r, R(2));
    add("G1 C-5."); add("X" + num(U(5, 15) * kx)); add("G13.1"); add("G0 C0."); all();
  }
  // Koder der bokstavene ikke er mål i programmet, og koder som endrer hva målene betyr
  void odd() {
    const bool maz = ctl == "maz";
    const double q[3] = {p[0], p[1], p[2]};
    switch (R(9)) {
      case 0: add(la ? "G4 U0.1" : "G4 X0.1"); line(); return;
      case 1: add(la ? "G50 S2000" : maz ? "G92 S2000" : "G4 P10"); line(); return;
      case 2: if (!maz) break; add("G22 X-900. Z-900. I-800. K-800."); line(); add("G23"); return;
      case 3: if (!maz) break; add("G110 X1 Z2"); line(); return;
      case 4: if (!maz) break; add("G112 M5 S100"); line(); add("G113"); line(); return;
      case 5: {  // den andre revolveren har sin egen posisjon og sin egen G90/G91
        if (!maz || mill) break;
        const bool i = inc;
        add("G109 L2"); inc = false; add("G90 G18 G95 G97 S500 M203"); add("G53 G0 X100. Z150."); all(); line(); line(); add("G109 L1"); inc = i; for (int k = 0; k < 3; k++) p[k] = q[k]; line(); return;
      }
      case 6: if (!maz || !mill) break; mode(false); add(R(2) ? "M91" : "M92"); if (R(2)) all(); line(); arc(); mode(false); add("M90"); all(); return;
      case 7: {  // G77 og G87 går til startpunktet også i G99
        if (!maz || !mill) break;
        mode(false); add("G0" + to(2, 5)); add(std::string(R(2) ? "G99" : "G98") + (R(2) ? " G87" : " G77") + to(0, U(5, 50)) + to(1, U(-30, 30)) + " Z-12. R2. F100"); add("G80"); add("G1" + to(2, U(-5, 3)) + " F100"); line(); return;
      }
      case 8: if (!maz || geo) break; mode(R(2)); add("M98 H900"); mode(R(2)); all(); return;
    }
    if (mill && !geo && !la) {  // målene er radius og vinkel, eller i et rotert system
      mode(false);
      if (R(2)) { add("G16"); add("G1 X" + num(U(5, 30)) + " Y" + num(U(0, 90)) + " F100"); add("Y" + num(U(100, 180))); add("G15"); }
      else { add("G68 X0. Y0. R30."); all(); line(); arc(); mode(false); add("G69"); }
      all();
    } else angle();
  }

  void line() {
    std::string s = some() + (R(3) ? "G1" : "G0"), q;
    for (int i = 0; i < 3; i++) if (R(2) && (i != 1 || mill)) q += to(i, i == 0 ? U(5, 70) : U(-40, 5));
    if (q.empty()) q = to(0, U(5, 70));
    add(s + q + (R(4) ? "" : " F100"));
    if (R(3) == 0) add(to(2, U(-40, 5)).substr(1));
  }
  void arc() {  // XY på fres, ZX på dreiebenk. Hver tredje er en halvsirkel eller lengre
    const int a = mill ? 0 : 2, b = mill ? 1 : 0;
    const double kb = mill ? 1 : 2, r = U(1, 20), w0 = U(0, 6.28), w = R(3) ? U(0.2, 3) : R(2) ? PI : U(3.3, 6);
    const bool cw = R(2);
    const double ca = p[a] - r * std::cos(w0), cb = p[b] / kb - r * std::sin(w0), w1 = w0 + (cw ? -w : w), pa = p[a], pb = p[b];
    std::string s = some() + (cw ? "G2" : "G3");
    s += to(a, ca + r * std::cos(w1)); s += to(b, (cb + r * std::sin(w1)) * kb);
    if (w < 3 && R(6) == 0) add(s + " R" + num(r) + (mill ? " I3. J-4." : " K3. I-4."));  // R gjelder når begge er gitt
    else add(s + (w < 3 && R(2) ? " R" + num(r) : std::string(mill ? " I" : " K") + num(ca - pa) + (mill ? " J" : " I") + num(cb - pb / kb)));
  }
  void comp() {  // G41 og G42, med hjørner og buer
    all();
    add(std::string(R(2) ? "G41" : "G42") + (la ? "" : " D1") + " G1" + to(0, U(10, 60)) + to(mill ? 1 : 2, U(-30, 0)) + " F100");
    line(); arc(); angle(); if (R(2)) arc();
    add("G40 G0" + to(0, 70));
  }
  // Bue i et annet plan, hel sirkel, skruelinje, hull på tvers, gjenge og C-aksen
  void more() {
    if (!mill) { if (R(2)) { add((la ? "G32" : "G33") + to(2, p[2] - U(3, 20)) + " F1."); line(); return; } return arc(); }
    const double r = U(2, 9), q = p[0], y = p[1];
    switch (R(7)) {
      case 0: add("G18"); add(std::string("G2") + to(0, q + r) + to(2, p[2] + r) + (R(2) ? " R" + num(r) : " K0 I" + num(r)) + " F100"); line(); add("G17"); line(); return;
      case 1: add("G19"); add(std::string("G3") + to(1, y + r) + to(2, p[2] + r) + (R(2) ? " R" + num(r) : " J0 K" + num(r)) + " F100"); add("G17"); line(); return;
      case 2: add(std::string(R(2) ? "G2" : "G3") + " I" + num(-r) + " J" + num(r / 2) + " F100"); line(); return;
      case 3: add("G3" + to(0, q - r) + to(1, y + r) + to(2, p[2] - 2) + (R(2) ? " R" + num(r) : " I" + num(-r) + " J0") + (ctl == "maz" && R(2) ? " P2" : "") + " F100"); line(); return;
      case 4: mode(false); add("G18"); add("G0" + to(1, 30)); add("G81" + to(0, U(5, 50)) + to(2, U(-20, 0)) + " Y" + num(U(-9, 9)) + " R20. F100"); if (R(2)) add(to(0, U(5, 50)).substr(1)); add("G80"); add("G17"); line(); return;
      case 5: if (ctl != "maz" || geo) return line(); add("G10.9 X1"); p[0] *= 2; line(); line(); add("G10.9 X0"); p[0] /= 2; all(); return;
      case 6: if (geo) return line(); { mode(false); add("G0 C" + num(U(0, 170))); all(); line(); add("G90 G1 C" + num(U(-30, 350)) + " F100"); inc = false; line(); add("G0 C0."); all(); } return;
    }
  }
  void drill() {
    mode(false);
    const bool r99 = R(2);
    if (mill) {
      add("G0" + to(2, 5));
      const double rr = U(1, 4);
      add(std::string(r99 ? "G99 " : "G98 ") + (R(2) ? "G81" : "G83 Q2.") + to(0, U(5, 50)) + to(1, U(-30, 30)) + " Z" + num(U(-15, -3)) + " R" + num(rr) + " F100");
      if (R(2)) add(to(0, U(5, 50)).substr(1));
      if (R(3) == 0) { const int k = 1 + R(4); const double d = U(-6, 6); add("G91 X" + num(d) + " L" + std::to_string(k)); add("G90"); p[0] = r3(p[0] + k * d); }  // hull på rad
      if (r99) p[2] = rr;
      add("G80");
    } else {
      add("G0 X0. Z5.");
      if (la) add(std::string(r99 ? "G99 " : "G98 ") + (R(2) ? "G83 Z-20. Q2000" : "G85 Z-10.") + " R-2. F0.1"); else add("G283 Z-20. R-2. Q2. F0.1");
      add("G80"); all();
    }
  }
  void turn() {  // G90, G92 og G94
    if (mill) return line();
    if (R(2)) mode(false);
    const bool i = inc; all(); mode(i);
    add("G0" + to(0, 70) + to(2, 3));
    const double x = p[0], z = p[2], X = U(20, 60);
    std::string s = std::string(la ? "G9" : "G29") + "024"[R(3)] + to(0, X) + to(2, U(-40, -5)) + (R(2) ? " R-1.5" : "") + " F1.";
    add(s); p[0] = x; p[2] = z;
    if (R(2)) { add(to(0, X - 1).substr(1)); p[0] = x; }
    add("G0" + to(0, 75));
  }
  void contour() {
    if (mill) return arc();
    mode(false);
    const std::string G = la ? "G7" : "G27", P = std::to_string(label), Q = std::to_string(label + 1);
    label += 2;
    full = true; add("G0" + to(0, 80) + to(2, 2)); full = false;
    add(G + "1 U2. R0.5"); add(G + "1 P" + P + " Q" + Q + " U0.4 W0.1 F0.3");
    const double a = U(10, 30), z1 = U(-20, -5);
    add("N" + P + " G0" + to(0, a)); add("G1" + to(2, z1));
    if (R(2)) add("G2" + to(0, a + 10) + to(2, z1 - 5) + " R5.");
    add("G1" + to(0, a + 20)); add(to(2, z1 - U(8, 20)).substr(1)); add("N" + Q + to(0, 80));
    p[0] = 80; p[2] = 2;
    if (R(3)) { add("G0" + to(0, 100) + to(2, 20)); return; }
    if (R(2)) { full = true; add("G0" + to(0, 90) + to(2, 3)); full = false; }
    add(G + "0 P" + P + " Q" + Q); all();
  }
  void jump() {
    const std::string N = std::to_string(label++);
    const double q[3] = {p[0], p[1], p[2]};
    auto loop = [&](const std::string& end) { if (geo) all(); line(); line(); mode(false); add(end); };
    switch (R(4)) {
      case 0: case 1: { const bool i = inc; add(R(2) ? "GOTO " + N : "IF [#1 EQ 1] GOTO " + N); line(); mode(i); for (int k = 0; k < 3; k++) p[k] = q[k]; add("N" + N); break; }
      case 2: add("#2=0"); add("N" + N + " #2=#2+1"); loop("IF [#2 LT 3] GOTO " + N); break;
      case 3: add("#2=0"); add("WHILE [#2 LT 2] DO1"); add("#2=#2+1"); loop("END1"); break;
    }
    if (geo) all();
  }
  // Koder som flytter verktøyet på en måte omformingen må følge: polare mål, modal makro, og sykluser der G98/G99, R og antallet endres underveis
  void state() {
    mode(false); all();
    switch (R(4)) {
      case 0: {
        if (!mill || geo) return line();
        add("G16"); add("G1 X" + num(U(5, 30)) + " Y" + num(U(0, 90)) + " F100"); add("G15"); add("G91 G1 X" + num(U(1, 5)) + " Y" + num(U(1, 5))); add("G90"); all(); return;
      }
      case 1: {
        add("G66 P100");
        if (geo) { all(); all(); } else { line(); const bool i = inc; for (int k = 0; k < 3; k++) line(); mode(i); }
        add("G67"); mode(false); all(); return;
      }
      case 2: {
        if (!mill) break;
        const double rr = U(1, 4), q = U(1, 4);
        add("G0" + to(2, 5)); add(std::string(R(2) ? "G99" : "G98") + " G81" + to(0, U(5, 50)) + to(1, U(-30, 30)) + " Z-9. R" + num(rr) + " F100");
        if (R(2)) add("X" + num(U(5, 50)) + " R" + num(q));
        if (R(2)) add(std::string(R(2) ? "G99" : "G98") + " Y" + num(U(5, 50)));
        if (ctl == "maz" && R(2)) add("X99. Y99. L0");
        add("G80"); add("G91 G1 Z" + num(U(-4, -1)) + " F100"); add("X1. Y1."); add("G90"); all(); return;
      }
      case 3: {  // X, Z og C i G283 og G274–G276 følger G90/G91 på Integrex, og R regnes fra startpunktet
        if (ctl != "maz" || geo) return line();
        add("G0 C0."); mode(R(2));
        if (R(2)) { add(inc ? "G283 C30. Z-10. R-2. K2 F100" : "G283 C60. Z-10. R-2. F100"); add("G80"); }
        else if (!mill) { add("G275 R0.5"); add(inc ? "G275 X-9. Z-6. P2. Q3. F0.1" : "G275 X9. Z-16. P2. Q3. F0.1"); }
        line(); mode(false); add("G0 C0."); all(); return;
      }
    }
    line();
  }
  void other() {
    switch (R(7)) {
      case 0: add("M98 P100"); break;
      case 1: if (!la) mode(true); add(la ? "G28 U0 W0" : "G28 Z0"); break;
      case 2: add("G53 G0 X100. Z150."); break;
      case 3: { const bool i = inc; line(); while (L.back()[0] != 'G') L.pop_back(); L.back() = "/" + L.back(); mode(i); break; }
      case 4: add(la ? "T0202" : "T2 M6"); break;
      case 5: add("G55"); break;
      case 6: { const double x = p[0], z = p[2]; add("G1" + to(0, x + 30) + " ,C2. F100"); add(to(2, z - 30).substr(1)); return; }
    }
    all();
  }
  void make() {
    for (const char* s : {"%", "O1", la ? "G21 G18 G99 G54" : mill ? "G21 G90 G94 G17 G54" : "G21 G90 G95 G18 G54", la ? "T0101" : "T1 M6", la ? "G97 S500 M3" : mill ? "M200" : "M202"}) add(s);
    if (!la) { add(mill ? "G10.9 X0" : "G10.9 X1"); add(mill ? "G97 S1000 M3" : "G97 S500 M203"); }
    add("#1=" + std::to_string(R(2)));
    from = (int)L.size(); all();
    for (int k = 3 + R(8); k > 0; k--) switch (R(14)) {
      case 0: case 1: line(); break;
      case 2: arc(); break;
      case 3: drill(); break;
      case 4: turn(); break;
      case 5: if (geo && R(2)) line(); else contour(); break;
      case 6: jump(); break;
      case 7: other(); break;
      case 8: angle(); break;
      case 9: odd(); break;
      case 10: if (R(3)) angle(); else polar(); break;
      case 11: comp(); break;
      case 12: more(); break;
      case 13: state(); break;
    }
    for (const char* s : {"M30", "N900 G0 X31. Z4.", "G1 Z-3. F100", "M99", "O100", "G0 X3. Z3.", "M99", "%"}) add(s);
  }
};

// Avstand fra et punkt til en linje gjennom punktene
static double away(const V3& p, const std::vector<V3>& q) {
  double m = 1e9;
  for (size_t i = 0; i < q.size(); i++) {
    const V3 a = q[i], b = q[std::min(i + 1, q.size() - 1)], d{b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e{p[0] - a[0], p[1] - a[1], p[2] - a[2]};
    const double l = d[0] * d[0] + d[1] * d[1] + d[2] * d[2], t = l > 0 ? std::max(0.0, std::min(1.0, (d[0] * e[0] + d[1] * e[1] + d[2] * e[2]) / l)) : 0;
    m = std::min(m, std::hypot(e[0] - d[0] * t, std::hypot(e[1] - d[1] * t, e[2] - d[2] * t)));
  }
  return m;
}
// Hva er galt med banen i B, når den skal være banen i A etter f? tol gjelder endepunktene. «?» når A selv er feil
static std::string compare(const Lines& A, const Lines& B, const std::string& ctl, const std::function<V3(V3)>& f, int from, double tol, bool skip, bool flip = false) {
  auto r0 = run(A, ctl, skip), r1 = run(B, ctl, skip);
  if (!fault(*r0->m).empty()) return "?";
  if (!fault(*r1->m).empty()) return "feil etter: " + fault(*r1->m);
  auto &s0 = r0->m->steps, &s1 = r1->m->steps;
  if (s0.size() != s1.size()) return "ulikt antall steg, " + std::to_string(s0.size()) + " og " + std::to_string(s1.size());
  int sub = 0; while (A[(size_t)sub] != "O100") sub++;
  for (size_t i = 0; i < s0.size(); i++) {
    if (from && (s0[i].line <= from || s0[i].line >= sub || s0[i].ref)) continue;  // flyttes ikke
    if (s0[i].F != s1[i].F || s0[i].S != s1[i].S) return "linje " + std::to_string(s0[i].line + 1) + ": F eller S er endret";
    if (s1[i].comp != (flip && s0[i].comp > 40 ? 83 - s0[i].comp : s0[i].comp)) return "linje " + std::to_string(s0[i].line + 1) + ": G41/G42 er på feil side";
    std::vector<V3> q;
    for (int k = s0[i].a; k <= s0[i].b; k++) q.push_back(f(pt(*r0->m, k)));
    const V3 e = pt(*r1->m, s1[i].b);
    double d = std::hypot(e[0] - q.back()[0], std::hypot(e[1] - q.back()[1], e[2] - q.back()[2]));
    const bool rough = A[(size_t)s0[i].line].find(" P") != std::string::npos;  // grovdreiing: snitt mot en bue som er delt i rette biter
    if (d <= (rough ? 0.03 : tol)) {
      d = 0;
      if (!from || (i && !s0[i - 1].ref && s0[i - 1].line < sub)) for (int k = s1[i].a; k <= s1[i].b; k++) d = std::max(d, away(pt(*r1->m, k), q));
      if (d <= std::max(2.5 * tol, rough ? 0.03 : 0.012)) continue;
    }
    return "linje " + std::to_string(s0[i].line + 1) + ", " + std::to_string(d) + " mm";
  }
  return "";
}
static void paths(unsigned first, unsigned count) {
  static const char* CTL[] = {"maz", "ntx", "fl", "qt", "haas-vf"};
  static const char* NAME[] = {"flytt", "speil", "roter", "skaler", "", "", "til I/J/K", "til R", "til G91", "til G90"};
  int done[10] = {0}, shown = 0;
  for (unsigned s = first; s < first + count; s++) {
    const bool geo = s % 2;
    Gen G(s, CTL[s / 2 % 4], geo);
    G.make();
    for (int kind = geo ? Xform::MOVE : Xform::TO_IJK; kind <= (geo ? Xform::SCALE : Xform::TO_ABS); kind++) {
      Xform x; x.ctl = G.ctl; x.kind = kind;
      int a = 0, b = 0;
      while (G.L[(size_t)b] != "M30") b++;
      const double kx = G.mill ? 1 : 2;  // X er diameter på dreiebenk
      double tol = kind == Xform::TO_R ? 0.008 : 0.0025;
      std::function<V3(V3)> f = [](V3 p) { return p; };
      if (geo) { a = G.from; tol = 0.02; }
      else if (G.R(2)) { a = G.R(b); b = a + 1 + G.R(b - a); }  // et utvalg
      if (kind == Xform::MOVE) { x.d = {G.U(-9, 9), G.mill ? 3.5 : 0, G.U(-9, 9)}; f = [d = x.d, kx](V3 p) { return V3{p[0] + d[0] / kx, p[1] + d[1], p[2] + d[2]}; }; }
      if (kind == Xform::MIRROR) { const size_t i = G.mill ? (size_t)G.R(2) : 2; x.axis = (int)i; x.c[i] = 4.25; f = [i](V3 p) { p[i] = 8.5 - p[i]; return p; }; }
      if (kind == Xform::ROTATE) {
        x.ang = G.R(2) ? 90 : G.U(-180, 180);
        x.plane = G.mill ? 17 : 18;
        const double c = std::cos(x.ang * D2R), q = std::sin(x.ang * D2R);
        if (G.mill) f = [c, q](V3 p) { return V3{p[0] * c - p[1] * q, p[0] * q + p[1] * c, p[2]}; }; else f = [c, q](V3 p) { return V3{p[2] * q + p[0] * c, p[1], p[2] * c - p[0] * q}; };
      }
      if (kind == Xform::SCALE) { const double k = G.U(0.5, 2); x.k = {k, k, k}; x.c = {2, 0, -3}; f = [k, kx](V3 p) { return V3{2 / kx + (p[0] - 2 / kx) * k, p[1] * k, -3 + (p[2] + 3) * k}; }; }
      auto r = xform(G.L, a, b, x);
      std::string e;
      if (!r.n) { if (r.lines != G.L) e = "endret uten å si fra"; }
      else if (geo && (!r.skipped.empty() || (kind == Xform::SCALE && !r.notes.empty()))) continue;  // meldt: brukeren må rette resten selv
      else for (bool skip : {true, false}) { e = compare(G.L, r.lines, G.ctl, f, geo ? a : 0, tol, skip, kind == Xform::MIRROR); if (!e.empty()) break; }
      if (e == "?") continue;
      done[kind] += r.n > 0;
      ok(e.empty(), "frø " + std::to_string(s) + ", " + G.ctl + ", " + NAME[kind] + " av linje " + std::to_string(a + 1) + "–" + std::to_string(b) + ": " + e);
      if (!e.empty() && shown++ < 3) std::printf("--- før\n%s--- etter\n%s", join(G.L).c_str(), join(r.lines).c_str());
    }
  }
  for (int k = 0; k < 10; k++) if (*NAME[k] && count >= 1000) ok(done[k] > (int)count / 50, std::string(NAME[k]) + " ble nesten alltid nektet: " + std::to_string(done[k]) + " av " + std::to_string(count / 2));
}

// Omnummerering, mellomrom og store bokstaver skal ikke endre banen i det hele tatt
static void texts(unsigned first, unsigned count) {
  static const char* CTL[] = {"maz", "ntx", "fl", "qt", "haas-vf"};
  int shown = 0;
  for (unsigned s = first; s < first + count; s++) {
    Gen G(s, CTL[s / 2 % 4], s % 2);
    G.make();
    const auto r = ops::renumber(G.L, 1 + G.R(900), 1 + G.R(20), s % 3 == 0 ? "alle" : s % 3 == 1 ? "fins" : "verktoy");
    const std::pair<const char*, Lines> T[] = {{"omnummerert", r.lines}, {"uten mellomrom", ops::nospaces(G.L)}, {"med mellomrom", ops::spaces(ops::nospaces(G.L))}, {"uten N", ops::usesN(G.L) ? G.L : ops::unnumber(G.L)},
      {"ganget med 1", ops::values(G.L, "XYZWIJKRFS"[G.R(10)], '*', 1, true, 0, 1 << 30, G.ctl).lines}};
    for (auto& [name, L] : T) {
      const std::string e = compare(G.L, L, G.ctl, [](V3 p) { return p; }, 0, 1e-9, true);
      if (e == "?") break;
      ok(e.empty(), "frø " + std::to_string(s) + ", " + G.ctl + ", " + name + ": " + e);
      if (!e.empty() && shown++ < 3) std::printf("--- før\n%s--- etter\n%s", join(G.L).c_str(), join(L).c_str());
    }
  }
}

// ---------- bestemte tilfeller ----------
static const char* MILL = "O1\nG21 G90 G94 G17 G54\nT1 M6\nM200\nG10.9 X0\nG97 S1000 M3\n";
// Linjene i «body» etter endringen. «-» foran når noe er hoppet over, og «!» når ingenting ble endret
static std::string change(const std::string& body, Xform x, const std::string& ctl = "maz", int from = 0) {
  const Lines H = splitLines(ctl == "maz" ? MILL : "O1\nG21 G18 G99 G54\nT0101\nG97 S500 M3\n");
  Lines L(H.begin(), H.end() - 1);
  const int a = (int)L.size();
  for (auto& l : splitLines(body)) L.push_back(l);
  x.ctl = ctl;
  auto r = xform(L, a + from, (int)L.size(), x);
  std::string s = !r.ok ? "!" : !r.skipped.empty() ? "-" : "";
  for (size_t i = (size_t)a; i < r.lines.size(); i++) s += (i > (size_t)a ? "|" : "") + r.lines[i];
  return s;
}
static void want(const std::string& what, const std::string& got, const std::string& w) { ok(got == w, what + ":\n  fikk   " + got + "\n  ventet " + w); }
static void cases() {
  Xform inc, abs, toR, mv, rot;
  inc.kind = Xform::TO_INC; abs.kind = Xform::TO_ABS; toR.kind = Xform::TO_R; mv.d = {0, 0, 5}; rot.kind = Xform::ROTATE; rot.ang = 90;
  // det G91 ville gitt en annen betydning
  for (const char* s : {"G53 Z0.", "G28 Z10.", "G81 X5. Y5. Z-5. R2. F100", "M98 P5", "G65 P5 A1.", "GOTO 99", "G10 L2 P1 X5.", "G52 X5.", "G1 X20. F100 ?", "/G90 G1 X20. F100"})
    want(std::string("nektes i G91: ") + s, change(std::string("G0 X10. Y0. Z5.\n") + s + "\nG0 X30. Y0. Z5.", inc, "maz", 1), std::string("!G0 X10. Y0. Z5.|") + s + "|G0 X30. Y0. Z5.");
  want("G90 tilbake foran M30", change("G0 X10. Y0. Z5.\nX20.\nM30\n%", inc, "maz", 1), "G0 X10. Y0. Z5.|G91X10.|G90|M30|%");
  want("ELSE med mål", change("G0 X10. Y0. Z5.\nIF [#1 EQ 1] THEN Z-5. ELSE Z-6.", mv), "-G0 X10. Y0. Z10.|IF [#1 EQ 1] THEN Z-5. ELSE Z-6.");
  // C er en lengde i G12.1 og går den programmerte veien i G7.1, men ellers den korteste
  want("C i G12.1", change("G0 X100. C0.\nG12.1\nG1 X100. C0. F100\nC190.\nC-10.\nG13.1", inc, "maz", 3), "G0 X100. C0.|G12.1|G1 X100. C0. F100|G91C190.|C-200.|G90|G13.1");
  want("C i G7.1", change("G7.1 C50.\nG1 Z0. C0. F100\nC350.\nC0.\nG7.1 C0", inc, "maz", 2), "G7.1 C50.|G1 Z0. C0. F100|G91C350.|C-350.|G90|G7.1 C0");
  want("C ellers", change("G0 X10. C0.\nC350.", inc, "maz", 1), "G0 X10. C0.|G91C-10.|G90");
  want("C mer enn en halv runde i G91", change("G0 X10. C0.\nG91 C270.", abs, "maz", 1), "!G0 X10. C0.|G91 C270.");
  // buer: avrundingen må ikke flytte senteret
  want("halvsirkel med R nektes", change("G0 X10. Y0.\nG2 X10.001 Y-20.001 I0. J-10. F100", toR), "-G0 X10. Y0.|G2 X10.001 Y-20.001 I0. J-10. F100");
  want("kvart sirkel med R", change("G0 X10. Y0.\nG2 X20. Y-10. I0. J-10. F100", toR), "G0 X10. Y0.|G2 X20. Y-10. R10. F100");
  // fire desimaler
  { Xform x; x.d = {5, 0, 0}; want("fire desimaler", change("G0 X1.2345 Y0.", x), "G0 X6.2345 Y0."); }
  {
    std::string s = "G0 X0. Y0.";
    for (int i = 0; i < 400; i++) { char b[60]; std::snprintf(b, sizeof b, "\nG1 X%.4f Y%.4f F100", i * 0.12345, i * 0.07657); s += b; }
    std::string t = MILL + s;
    Xform x = inc; x.ctl = "maz";
    auto a = run(splitLines(t), "maz"), b = run(xform(splitLines(t), 7, 1 << 20, x).lines, "maz");
    const V3 p = pt(*a->m, a->m->steps.back().b), q = pt(*b->m, b->m->steps.back().b);
    ok(std::hypot(p[0] - q[0], p[1] - q[1]) < 1e-6, "400 linjer til G91: avvik " + std::to_string(std::hypot(p[0] - q[0], p[1] - q[1])));
    s = "G0 X0. Y0.\nG91";
    for (int i = 0; i < 500; i++) s += "\nG1 X0.1 F100\nY0.1";
    t = MILL + s;
    x = rot; x.ang = 30;
    b = run(xform(splitLines(t), 6, 1 << 20, x).lines, "maz");
    const V3 e = pt(*b->m, b->m->steps.back().b);
    ok(std::hypot(e[0] - 50 * (std::cos(PI / 6) - 0.5), e[1] - 50 * (std::cos(PI / 6) + 0.5)) < 1e-3, "1000 linjer i G91 rotert: avviket vokser ikke");
  }
  // sykluser
  { Xform x; x.d = {2, 0, 5}; want("gjenge, spor og måling flyttes", change("G0 X30. Z5.\nG76 X22. Z-20. P974 Q200 F1.5\nG75 X30. Z-20. P2000 Q2000 F0.1\nG31 Z-5. F100.", x, "fl"), "G0 X32. Z10.|G76 X24. Z-15. P974 Q200 F1.5|G75 X32. Z-15. P2000 Q2000 F0.1|G31 Z0. F100."); }
  want("G28 meldes", change("G0 X10. Z5.\nG28 Z10.\nG53 Z0.", mv), "-G0 X10. Z10.|G28 Z10.|G53 Z0.");
  want("R i G283 er en avstand", change("G0 X10. Z5.\nG283 X10. Z-20. R3. Q5. F100", mv), "G0 X10. Z10.|G283 X10. Z-15. R3. Q5. F100");
  { Xform x; x.kind = Xform::MIRROR; x.axis = 2; want("dybden speiles ikke", change("G0 X0. Z5.\nG83 Z-30. R-3. Q5000 F0.1", x, "fl"), "-G0 X0. Z-5.|G83 Z-30. R-3. Q5000 F0.1"); }
  { Xform x; x.kind = Xform::SCALE; x.k = {2, 2, 2}; want("konus skaleres", change("G0 X60. Z2.\nG90 X50. Z-10. R-2. F0.2", x, "fl"), "G0 X120. Z4.|G90 X100. Z-20. R-4. F0.2");
    Xform z = x; z.k = {-1, 1, 1}; want("negativ faktor nektes", change("G41 X5. D1\nY9.", z), "!G41 X5. D1|Y9.");
    x.ctl = "maz"; auto r = xform({"G90 G17", "G83 X1. Y1. Z-5. R2. Q1. F100"}, 0, 2, x); ok(r.notes.size() == 1 && r.notes[0].find("Q i borsykluser") == 0, "stikkdybden meldes"); }
  // speiling: retningen på buer og radiuskorreksjon
  {
    Xform x; x.kind = Xform::MIRROR; x.axis = 0;
    want("G2 settes bare inn på en bue", change("G2 X10. Y0. R5. F100\nG33 Z-5. F1.\nG1 X5.", x, "maz", 1), "G2 X10. Y0. R5. F100|G33 Z-5. F1.|G1 X-5.");
    for (const char* g : {"G1.1", "G6.1", "G6.2"}) want(std::string(g) + " etter en bue", change(std::string("G2 X10. Y0. R5. F100\n") + g + " X5. Z-5.\nX7.", x, "maz", 1), std::string("G2 X10. Y0. R5. F100|") + g + " X-5. Z-5.|X-7.");
    want("modal bue", change("G2 X10. Y0. R5. F100\nX20.R5.", x, "maz", 1), "G2 X10. Y0. R5. F100|G3X-20.R5.");
    x.ctl = "maz";
    auto r = xform({"G90 G17 G0 X0. Y0.", "G41 D1 X10.", "G1 Y20. F100", "G40 X0."}, 2, 4, x);
    ok(r.warn && r.notes[0].find("G41/G42 står på") == 0, "G41 foran utvalget meldes");
    r = xform({"G90 G17 G0 X0. Y0.", "G41 D1 X10.", "G1 Y20. F100", "G40 X0."}, 0, 3, x);
    ok(r.warn && r.notes[0].find("G41/G42 står på") == 0, "G41 som står på etter utvalget, meldes");
    r = xform({"G90 G17 G0 X0. Y0.", "G2 X10. Y0. R5. F100", "M8", "X20. R5."}, 0, 2, x);
    ok(r.skipped.size() == 1 && r.skipped[0].first == 3, "bue som fortsetter etter utvalget, meldes");
    r = xform({"G90 G17 G0 X0. Y0.", "G2 X10. Y0. R5. F100", "M8", "G1 X20."}, 0, 2, x);
    ok(r.skipped.empty() && !r.warn, "ingen melding når neste linje har egen G-kode");
    r = xform({"G90 G17 G0 X0. Y0.", "G41 D1 X10.", "G1 Y20. F100", "G40 X0."}, 0, 4, x);
    ok(!r.warn && r.lines[1] == "G42 D1 X-10.", "G41 i utvalget byttes: " + r.lines[1]);
  }
  { Xform x; x.ctl = "maz"; x.d = {5, 0, 0}; auto r = xform({"G10.9 X0", "G0 X1.", "G10.9 X1", "X1."}, 0, 4, x); ok(r.warn && r.notes[0].find("X er radius") == 0, "radius og diameter i samme utvalg meldes"); }
  // skrivefeil, parametere og G90/G91 fra kallet
  want("linje som ikke kan tolkes, meldes", change("G0 X0. Y0. Z5.\nG1 Z-10. F100 ?", mv), "-G0 X0. Y0. Z10.|G1 Z-10. F100 ?");
  want("parametere er ikke koordinater", change("G10 L50\nN5130 P1 R10.\nG11\nG0 Z5.", mv), "G10 L50|N5130 P1 R10.|G11|G0 Z10.");
  want("underprogram etter G91 G28", change("G0 X0. Y0. Z5.\nG91 G28 Z0.\nM30\nO2\nG0 Z5.\nM99", mv), "G0 X0. Y0. Z10.|G91 G28 Z0.|M30|O2|G0 Z10.|M99");
  want("underprogram kalt i G91", change("G91 M98 P2\nM30\nO2\nG0 Z5.\nM99", mv), "-G91 M98 P2|M30|O2|G0 Z5.|M99");
  { Xform x; x.kind = Xform::SWAP; x.from = 'X'; x.to = 'Y'; want("ELSE-delen byttes også", change("IF [#1 EQ 1] THEN X5. ELSE X6.", x), "IF [#1 EQ 1] THEN Y5. ELSE Y6."); }
}

// Regler motoren har fått, og som omformingen må følge. Ventet kode er regnet for hånd
static void rules() {
  Xform inc, toR, ijk, mv, mx, rot, sc, mir;
  inc.kind = Xform::TO_INC; toR.kind = Xform::TO_R; ijk.kind = Xform::TO_IJK; mv.d = {0, 0, 5}; mx.d = {5, 0, 0}; rot.kind = Xform::ROTATE; rot.ang = 90;
  sc.kind = Xform::SCALE; sc.k = {2, 1, 1}; Xform big = sc; big.k = {2, 2, 2}; mir.kind = Xform::MIRROR; mir.axis = 2;
  // linje med vinkel: aksen som mangler, følger av vinkelen
  const std::string A = "G0 X20. Z0.\nG1 X40. ,A135. F0.2\nG1 Z-30.\nG0 X80. Z5.";
  want("vinkel til U og W", change(A, inc, "fl", 1), "G0 X20. Z0.|G1 U20. ,A135. F0.2|G1 W-20.|G0 U40. W35.");
  want("vinkel speilet", change(A, mir, "fl"), "G0 X20. Z0.|G1 X40. ,A45. F0.2|G1 Z30.|G0 X80. Z-5.");
  want("vinkel rotert: begge aksene skrives", change("G0 X20. Z0.\nG1 X40. ,A135. F0.2", rot, "fl"), "G0 X0. Z-10.|G1 X-20. Z-20. F0.2");
  want("vinkel med ulik faktor nektes", change("G0 X20. Z0.\nG1 X40. ,A135. F0.2", sc, "fl"), "-G0 X40. Z0.|G1 X40. ,A135. F0.2");
  want("vinkel alene", change("G0 X20. Z0.\nG1 A170. F0.2\nX40. Z-30. A120.", mir, "fl"), "G0 X20. Z0.|G1 A10. F0.2|X40. Z30. A60.");
  // R gjelder foran I, J og K
  want("R og I/J til R", change("G0 X10. Y0.\nG2 X20. Y-10. R10. I3. J-4. F100", toR), "G0 X10. Y0.|G2 X20. Y-10. R10. F100");
  want("R og I/J til I/J", change("G0 X10. Y0.\nG2 X20. Y-10. R10. I3. J-4. F100", ijk), "G0 X10. Y0.|G2 X20. Y-10. I0. J-10. F100");
  want("bue i G91 der posisjonen er ukjent", change("M98 P2\nM30\nO2\nG91\nG2 X10. Y-10. R10. F100\nG90\nM99", ijk), "M98 P2|M30|O2|G91|G2 X10. Y-10. I0. J-10. F100|G90|M99");
  want("bue med U og W der posisjonen er ukjent", change("M98 P2\nM30\nO2\nG3 U10. W-5. R5. F0.1\nM99", ijk, "fl"), "M98 P2|M30|O2|G3 U10. W-5. K-5. I0. F0.1|M99");
  want("bue der startpunktet trengs", change("M98 P2\nM30\nO2\nG2 X10. Y-10. R10. F100\nM99", ijk), "-M98 P2|M30|O2|G2 X10. Y-10. R10. F100|M99");
  // G12.1: C er den andre aksen, og Z er som ellers
  want("bue i G12.1", change("G0 X20. C0.\nG12.1\nG1 X20. C0. F100\nG3 X0. C20. R20.\nG13.1", ijk), "G0 X20. C0.|G12.1|G1 X20. C0. F100|G3 X0. C20. I-20. J0.|G13.1");
  want("dybden i G12.1 flyttes", change("G12.1\nG1 Z-2. F100\nX20. C3.\nG13.1", mv), "G12.1|G1 Z3. F100|X20. C3.|G13.1");
  want("X i G12.1 meldes", change("G12.1\nG1 X20. C3. F100\nG13.1", mx), "-G12.1|G1 X20. C3. F100|G13.1");
  want("radien i G7.1 meldes når det skaleres", change("G7.1 C25.\nG1 Z-5. F100\nG7.1 C0", big), "-G7.1 C25.|G1 Z-10. F100|G7.1 C0");
  want("bue i G7.1", change("G7.1 C25.\nG1 Z0. C0. F100\nG2 Z-10. C30. R12.\nG7.1 C0", ijk), "-G7.1 C25.|G1 Z0. C0. F100|G2 Z-10. C30. R12.|G7.1 C0");
  // koder der bokstavene er noe annet enn mål
  want("G112 på Integrex", change("G0 X10. Y10.\nG112 M5 S100 B90.\nG1 X20. Y0. F100\nG113\nG0 X0. Y0.", inc, "maz", 1), "G0 X10. Y10.|G112 M5 S100 B90.|G91 G1 X10. Y-10. F100|G113|G0 X-20. Y0.|G90");
  want("G22 og G110", change("G0 X10. Y10.\nG22 X-100. Z-50. I50. K50.\nG1 X20. F100\nG110 X1 Z2\nX30.", mx), "G0 X15. Y10.|G22 X-100. Z-50. I50. K50.|G1 X25. F100|G110 X1 Z2|X35.");
  want("G4 U", change("G0 X20.\nG4 U2.\nX30.", inc, "fl", 1), "G0 X20.|G4 U2.|U10.");
  want("G99 G87 står i startpunktet igjen", change("G0 X0. Y0. Z5.\nG99 G87 Z-20. R2. F100\nG80\nG1 Z-5. F100", inc, "maz", 3), "G0 X0. Y0. Z5.|G99 G87 Z-20. R2. F100|G80|G91 G1 Z-10. F100|G90");
  want("M91 meldes når X flyttes", change("G0 X10.\nM91\nG1 X20. F100", mx), "-G0 X15.|M91|G1 X25. F100");
  want("M91 og flytting i Z", change("G0 Z5.\nM91\nG1 Z0. F100", mv), "G0 Z10.|M91|G1 Z5. F100");
  want("posisjonen etter M91", change("G0 X10. Y0.\nM91\nX20. Y0.", inc, "maz", 1), "!G0 X10. Y0.|M91|X20. Y0.");
  want("G50 X Z meldes", change("G0 X100. Z50.\nG50 X80. Z40.\nG0 X70. Z30.", mv, "fl"), "-G0 X100. Z55.|G50 X80. Z40.|G0 X70. Z35.");
  want("G50 S er turtallsgrensen", change("G50 S2000\nG0 X70. Z30.", mv, "fl"), "G50 S2000|G0 X70. Z35.");
  // revolverne har hver sin posisjon
  want("G109", change("G109 L1\nG0 X10. Z5.\nG109 L2\nG0 X20. Z8.\nG109 L1\nX14.", inc, "maz", 5), "G109 L1|G0 X10. Z5.|G109 L2|G0 X20. Z8.|G109 L1|G91X4.|G90");
  want("G109 i utvalget", change("G0 X10. Z5.\nX12.\nG109 L2\nG0 X20. Z8.", inc, "maz", 1), "!G0 X10. Z5.|X12.|G109 L2|G0 X20. Z8.");
  { Xform ab; ab.kind = Xform::TO_ABS; want("G109 etter G91", change("G0 X10. Z5.\nG91 X2.\nG109 L2\nG90 G0 X20. Z8.\nG109 L1\nX4.", ab, "maz", 1), "!G0 X10. Z5.|G91 X2.|G109 L2|G90 G0 X20. Z8.|G109 L1|X4."); }
  want("M98 H i G91", change("G0 Z5.\nG91\nM98 H100\nG90\nM30\nN100 G1 Z-2. F100\nM99", mv), "-G0 Z10.|G91|M98 H100|G90|M30|N100 G1 Z-2. F100|M99");
  // det som ikke kan regnes om, meldes
  want("verktøyretningen i G43.4", change("G43.4 H1\nG0 X10. Y0. B30.\nG49", rot), "-G43.4 H1|G0 X10. Y0. B30.|G49");
  want("G12 rotert", change("G0 X10. Y0.\nG12 I10. D1 F100", rot), "-G0 X0. Y10.|G12 I10. D1 F100");
  want("G12 flyttet", change("G0 X10. Y0.\nG12 I10. D1 F100", mx), "G0 X15. Y0.|G12 I10. D1 F100");
  // koordinatsystem som er dreid: vinkelen i G68 snur, og i et vippet plan peker aksene en annen vei
  Xform mY = mir; mY.axis = 1;
  want("G68 uten senter speilet", change("G0 X10. Y5.\nG68 R30.\nG1 X20. F100\nG69", mY), "-G0 X10. Y-5.|G68 R30.|G1 X20. F100|G69");
  want("bevegelse i G69", change("G69 G0 X10.\nG69\nX20.", mx) + change("G0 X10.\nG69 X20.", inc, "maz", 1), "G69 G0 X15.|G69|X25.!G0 X10.|G69 X20.");
  want("G68 uten senter skalert", change("G68 R30.\nG1 X20. F100\nG69", big), "G68 R30.|G1 X40. F100|G69");
  want("G68 uten senter flyttet", change("G68 R30.\nG1 X20. F100\nG69", mx), "G68 R30.|G1 X25. F100|G69");
  for (const Xform& q : {mx, mY, rot}) ok(change("G68.2 I30. J20. K0\nG0 Z5.\nG69", q).rfind("-", 0) == 0, "G68.2 uten nullpunkt meldes");
  want("vektoren i G41", change("G0 X0. Y0.\nG41 X5. Y5. I3. J4. D1", mY), "-G0 X0. Y0.|G41 X5. Y5. I3. J4. D1");
  want("vektoren i G38", change("G0 X0. Y0.\nG38 I3. J4.", rot), "-G0 X0. Y0.|G38 I3. J4.");
  want("vektoren på tvers av speilingen", change("G0 X0. Y0.\nG41 X5. Y5. I3. J0 D1", mY), "G0 X0. Y0.|G42 X5. Y-5. I3. J0 D1");
  want("antallet i G83 er ikke en retning", change("G0 X0. Y0. Z5.\nG83 X9. Y2. Z-9. R2. K3 F100", rot), "G0 X0. Y0. Z5.|G83 X-2. Y9. Z-9. R2. K3 F100");
  want("G41.2 speilet", change("G41.2 X5. Y5. D1\nG2 X20. Y5. R9. F100\nG40", mY), "G42.2 X5. Y-5. D1|G3 X20. Y-5. R9. F100|G40");
  want("G71.1 er en borsyklus", change("G0 X0. Y0. Z5.\nG71.1 X5. Y5. Z-5. Q1. R2. F100", mv), "G0 X0. Y0. Z10.|G71.1 X5. Y5. Z0. Q1. R7. F100");
  want("G31.1 stopper der proben treffer", change("G0 X0. Z5.\nG31.1 Z-5. F100\nG1 Z-9.", inc, "maz", 1), "!G0 X0. Z5.|G31.1 Z-5. F100|G1 Z-9.");
  want("B i G43 er ikke et mål", change("G0 Z5. B3.\nG43 H1 B9.\nG1 Z-9. F100", inc, "maz", 1), "!G0 Z5. B3.|G43 H1 B9.|G1 Z-9. F100");
  want("G53.5 bytter koordinatsystem", change("G0 X0. Z5.\nG53.5\nG1 Z-9. F100", inc, "maz", 1), "!G0 X0. Z5.|G53.5|G1 Z-9. F100");
  // posisjonen omformingen regner med, må være den motoren har
  Xform ab; ab.kind = Xform::TO_ABS;
  want("til G90 etter G15", change("G16\nG1 X10. Y90. F100\nG15\nG91 X5. Y1.\nG90", ab, "maz", 1), "!G16|G1 X10. Y90. F100|G15|G91 X5. Y1.|G90");
  for (const Xform& q : {ab, inc}) want("G66 flytter verktøyet", change("G0 X10. Y0.\nG66 P2\nG91 X5.\nX5.\nG67\nM30\nO2\nG91 G0 Y1.\nG90\nM99", q, "maz", 2).substr(0, 42), "!G0 X10. Y0.|G66 P2|G91 X5.|X5.|G67|M30|O2");
  const std::string D = "G0 X0. Y0. Z5.\nG98 G81 X5. Z-9. R2. F100\n", E = "G0 X0. Y0. Z5.|G98 G81 X5. Z-9. R2. F100|";
  want("G99 i en egen blokk", change(D + "G99 X9.\nG80\nG91 G1 Z-1.\nG90", ab, "maz", 4), E + "G99 X9.|G80|G90 G1 Z1.|G90");
  want("G98 etter G99", change("G0 X0. Y0. Z5.\nG99 G81 X5. Z-9. R2. F100\nG98 X9.\nG80\nG91 G1 Z-1.\nG90", ab, "maz", 4), "G0 X0. Y0. Z5.|G99 G81 X5. Z-9. R2. F100|G98 X9.|G80|G90 G1 Z4.|G90");
  want("L0 flytter ikke", change(D + "X50. Y50. L0\nG80\nG91 G1 X1. Y1.\nG90", ab, "maz", 4), E + "X50. Y50. L0|G80|G90 G1 X6. Y1.|G90");
  want("R i en borsyklus etter G94 er ikke en konus", change("G0 X60. Z5.\nG94 X50. Z-5. F0.1\nG83 X0. Z-20. R-2. Q2000", mx, "fl"), "G0 X65. Z5.|G94 X55. Z-5. F0.1|G83 X5. Z-20. R-2. Q2000");
  { Xform r18 = rot; r18.plane = 18; want("G68 i et annet plan enn rotasjonen", change("G0 X10. Y0. Z0.\nG68 R30.\nG1 X20. Y0. Z0. F100\nG69", r18), "-G0 X0. Y0. Z-10.|G68 R30.|G1 X0. Y0. Z-20. F100|G69"); }
  Xform sw, rem;
  sw.kind = Xform::SWAP; sw.from = 'X'; sw.to = 'Y'; rem.kind = Xform::REMOVE; rem.from = 'P';
  want("X til Y", change("G4 X2.\nG0 X10.\nG10.9 X1\nG65 P5 X1.", sw), "-G4 X2.|G0 Y10.|G10.9 X1|G65 P5 X1.");
  want("adressen står fra før", change("G0 X10. Y3.\nX5.\nIF [#1 EQ 1] THEN X5. ELSE Y6.", sw), "-G0 X10. Y3.|Y5.|IF [#1 EQ 1] THEN Y5. ELSE Y6.");
  want("fjern P", change("M98 P5\nG83 Z-5. R2. P500 F100\nG71 P10 Q20 U1.", rem, "fl"), "-M98 P5|G83 Z-5. R2. F100|G71 P10 Q20 U1.");
}

// ---------- omnummerering, verdier og varsler ----------
static std::string renum(const std::string& t, const char* mode = "alle") { return join(ops::renumber(splitLines(t), 10, 10, mode).lines); }
static void numbers() {
  auto is = [](const std::string& what, const std::string& got, const std::string& w) { want(what, got, w + "\n"); };
  is("G271 og G270", renum("G271 U2. R0.5\nG271 P1 Q2 U0.4 W0.1\nN1 G0 X1.\nN2 X2.\nG270 P1 Q2"), "N10 G271 U2. R0.5\nN20 G271 P30 Q40 U0.4 W0.1\nN30 G0 X1.\nN40 X2.\nN50 G270 P30 Q40");
  is("bare verktøyskifter", renum("T1 M6\nG271 P1 Q2 U0.4 W0.1\nN1 G0 X1.\nN2 X2.\nN3 X3.", "verktoy"), "N10 T1 M6\nG271 P20 Q30 U0.4 W0.1\nN20 G0 X1.\nN30 X2.\nX3.");
  is("G73 som borsyklus", renum("N2 G0 X1.\nG98 G73 X1. Y1. Z-9. R2. Q2 P5 F100\nN5 X2."), "N10 G0 X1.\nN20 G98 G73 X1. Y1. Z-9. R2. Q2 P5 F100\nN30 X2.");
  is("maskinparametere", renum("N1 G10 L50\nN5130 P1 R10\nG11\nN2 G0 X1."), "N10 G10 L50\nN5130 P1 R10\nG11\nN20 G0 X1.");
  is("GOTO i ELSE", renum("N5 G0 X1.\nIF [#1 EQ 1] THEN #2=1 ELSE GOTO 5"), "N10 G0 X1.\nN20 IF [#1 EQ 1] THEN #2=1 ELSE GOTO10");
  is("samme nummer to ganger: fremover først", renum("N5 G0 X1.\nGOTO 5\nN5 G0 X2.\nGOTO 5"), "N10 G0 X1.\nN20 GOTO30\nN30 G0 X2.\nN40 GOTO10");
  is("H i et kall med navn", renum("M98 <DEL> H5\nN5 G0 X1.\nM30\nO<DEL>\nN5 G0 X2.\nM99"), "N10 M98 <DEL> H10\nN20 G0 X1.\nN30 M30\nO<DEL>\nN10 G0 X2.\nN20 M99");
  ok(ops::usesN({"G271 P10 Q20 U0.4"}) && !ops::usesN({"G73 X1. Y1. Z-9. R2. Q2. P5"}) && ops::usesN({"IF [#1 EQ 1] THEN #2=1 ELSE GOTO 5"}), "usesN");
  want("fjern N", join(ops::unnumber(splitLines("N1 G10 L50\nN5130 P1 R10\nG11\nN2 G0 X1."))), "G10 L50\nN5130 P1 R10\nG11\nG0 X1.\n");
  ok(ops::renumber(Lines(10001, "G0 X1."), 10, 10, "alle").last == 100010, "høyeste nummer");
  ok(ops::renumber({"GOTO #1"}, 10, 10, "alle").dyn && !ops::renumber({"GOTO 1", "N1"}, 10, 10, "alle").dyn, "beregnede hopp");
  want("mellomrom i tekst", join(ops::nospaces({"G140 X1. H5. [DEL NR 4] (TEKST HER)", "DPRNT[X #1[42] MM]", "G0 X[#1 + 2.] Y 5."})), "G140X1.H5.[DEL NR 4](TEKST HER)\nDPRNT[X #1[42] MM]\nG0X[#1+2.]Y5.\n");
  want("mellomrom i programnavn", ops::spaces({"M98<DEL2A>L2"})[0], "M98<DEL2A>L2");

  auto val = [](const std::string& s, char L, char op, double v, const char* ctl, bool calc = true) { auto r = ops::values(splitLines(s), L, op, v, calc, 0, 1 << 30, ctl); return join(r.lines) + std::to_string(r.n) + "/" + std::to_string(r.skip); };
  want("Q i µm", val("G76 X22. Z-20. P974 Q1250 F1.5", 'Q', '*', 0.75, "fl"), "G76 X22. Z-20. P974 Q938 F1.5\n1/0");
  want("Q i G70 er et N-nummer", val("G71 P10 Q20 U0.4 W0.1\nG74 Z-9. Q2000 F0.1", 'Q', '*', 0.5, "fl"), "G71 P10 Q20 U0.4 W0.1\nG74 Z-9. Q1000 F0.1\n1/1");
  want("P i ms", val("G4 P125", 'P', '*', 0.5, "maz"), "G4 P63\n1/0");
  want("S i hele tall", val("G97 S1234 M3", 'S', '*', 0.85, "maz"), "G97 S1049 M3\n1/0");
  want("stigning", val("G1 X1. F100\nG84 Z-9. R2. F1.5\nX5. F1.5\nG80\nG1 X1. F100", 'F', '*', 0.9, "maz"), "G1 X1. F90\nG84 Z-9. R2. F1.5\nX5. F1.5\nG80\nG1 X1. F90\n2/2");
  want("ELSE", val("IF [#1 EQ 1] THEN Z5. ELSE Z6.", 'Z', '+', 1, "maz"), "IF [#1 EQ 1] THEN Z6. ELSE Z7.\n2/0");
  // tall som ikke er mål, og turtallsgrensen
  want("Z i G52 og G22", val("G52 Z5.\nG22 X-100. Z-50.\nG0 X10. Z5.", 'Z', '+', 1, "maz"), "G52 Z5.\nG22 X-100. Z-50.\nG0 X10. Z6.\n1/2");
  want("X i G10.9 og G5.1", val("G10.9 X1\nG5.1 Q1 X0 Y0 Z0\nG0 X10.", 'X', '+', 0.5, "maz"), "G10.9 X1\nG5.1 Q1 X0 Y0 Z0\nG0 X10.5\n1/2");
  want("første kutt i G92", val("G92 X19.5 Z-20. F1.5\nX19.", 'X', '+', 0.5, "fl"), "G92 X20. Z-20. F1.5\nX19.5\n2/0");
  want("G92 er nullpunkt på Integrex", val("G92 X19.5\nX19.", 'X', '+', 0.5, "maz"), "G92 X19.5\nX19.5\n1/1");
  want("P i kall og nullpunkt", val("M98 P5\nG54.1 P2\nG4 P100", 'P', '*', 2, "maz"), "M98 P5\nG54.1 P2\nG4 P200\n1/2");
  want("K og R som antall", val("G34.1 X0. Y0. I20. J0. K6\nG81 Z-5. R2. K3\nG2 Z-5. K3.", 'K', '*', 1.5, "maz") + val("G273 U2. W2. R3\nG1 R3.", 'R', '*', 1.5, "maz"), "G34.1 X0. Y0. I20. J0. K6\nG81 Z-5. R2. K3\nG2 Z-5. K4.5\n1/2G273 U2. W2. R3\nG1 R4.5\n1/1");
  want("turtallsgrensen", val("G50 S2000\nG96 S200", 'S', '*', 1.1, "fl") + val("G92 S2000 R1\nG97 S500", 'S', '*', 1.1, "maz"), "G50 S2000\nG96 S220\n1/1G92 S2000 R1\nG97 S550\n1/1");
  // stigningen er F delt på S når matingen er i mm/min
  auto tap = [](const std::string& s, char L, const char* ctl) { return ops::values(splitLines(s), L, '*', 2, true, 0, 1 << 30, ctl).tap; };
  ok(tap("G98 G97 S500 M3\nG1 X1. F100\nG84 Z-10. R2. F750.", 'S', "fl") == 2, "S og gjengetapping i mm/min");
  ok(tap("G94\nG97 S500\nG284 Z-10. R2. F500.", 'S', "maz") == 2 && tap("G94\nG97 S500\nG84 Z-10. R2. H0 F500.", 'S', "maz") == 2, "S og gjengetapping i mm/min på Integrex");
  ok(tap("G99 G97 S500 M3\nG84 Z-10. R2. F1.5", 'S', "fl") < 0 && tap("G94\nG97 S500\nG84 Z-10. R2. F1.5", 'S', "maz") < 0, "F er stigningen: S kan endres");
  ok(tap("G98\nG97 S500\nG1 Z2. F750.\nG84 Z-10. R2.", 'F', "fl") == 3 && tap("G1 Z2. F100\nG84 Z-10. R2. F1.5", 'F', "fl") < 0, "F foran gjengetappingen");

  // sammenligning uten N: parameternummeret i G10 L50 er ikke et linjenummer
  NormOpt o; o.n = true;
  want("ignorer N", join(normLines({"N1 G0 X1.", "N2 G10 L50", "N5130 P1 R10", "N6 G11", "/2 N7 X2."}, o)), " G0 X1.\n G10 L50\nN5130 P1 R10\n G11\n/2  X2.\n");
}
// F12. «^» i teksten er markøren. Svaret er linjen den går til, med filen foran når det er en annen, eller meldingen
static std::string def(std::string t, const std::string& ctl = "maz", const std::string& other = "O900\nN5 G0 X1.\nM98 P1\nM99") {
  const size_t c = t.find('^');
  const int line = (int)std::count(t.begin(), t.begin() + (long)c, '\n'), col = (int)(c - (t.rfind('\n', c) + 1));
  t.erase(c, 1);
  static long long ver = 1;
  Doc a, b; a.id = 3; b.id = 4; a.ver = b.ver = ver++; a.ctl = b.ctl = ctl; a.lines = splitLines(t); b.lines = splitLines(other);
  const auto r = ops::findDef({index(a), index(b)}, line, col);
  return !r.has ? "ingenting" : r.line < 0 ? r.miss : (r.ix ? "fil " + std::to_string(r.ix) + " " : "") + std::to_string(r.line + 1);
}
static void defs() {
  const std::string K = "\nN10 G0 X1.\nN20 X2.\nM30";
  for (const char* g : {"G271", "G71", "G270", "G273"}) { want(std::string(g) + " P", def(std::string("O1\n") + g + " P1^0 Q20 U0.4" + K), "3"); want(std::string(g) + " Q", def(std::string("O1\n") + g + " P10 Q20^ U0.4" + K), "4"); }
  want("Q i G73 er stikkdybden", def("O1\nG73 X1. Y1. Z-9. R2. Q1^0" + K), "ingenting");
  want("samme numre i to konturer", def("O1\nG71 P10 Q20 U0.4\nN10 G0 X1.\nN20 X2.\nG71 P10 Q2^0 U0.4\nN10 G0 X3.\nN20 X4."), "7");
  want("GOTO", def("O1\nGOTO 2^0" + K), "4"); want("GOTO leter fremover først", def("N10\nGOTO 1^0\nN10"), "3"); want("GOTO i ELSE", def("O1\nIF [#1 EQ 1] THEN #2=1 ELSE GOTO 2^0" + K), "4");
  want("GOTO til noe som mangler", def("O1\nGOTO 9^9" + K), "N99 finnes ikke");
  want("M98 med navn", def("O1\nM98 <D^EL> L2\nM30\nO<DEL>\nM99"), "4"); want("G65 med navn", def("O1\nG65 <DEL^> A1.\nM30\nO<DEL>\nM99"), "4");
  want("L i M98", def("O1\nM98 <DEL> L^2\nM30\nO<DEL>\nM99"), "ingenting"); want("M98 med navn som mangler", def("O1\nM98 <DE^L>\nM30"), "<DEL> er ikke åpnet");
  want("M98 i ELSE", def("O1\nIF [#1 EQ 1] THEN #2=1 ELSE M98 P9^00\nM30"), "fil 1 1"); want("M98 P H", def("O1\nM98 P900 H^5\nN5 G0 X1.\nM30"), "fil 1 2");
  want("M98 H", def("O1\nM98 H^10" + K), "3"); want("M97 P", def("O1\nM97 P1^0" + K), "3");
  want("P30900 på Fanuc", def("O1\nM98 P30^900\nM30", "fl"), "fil 1 1"); want("P30900 på Mazak", def("O1\nM98 P30^900\nM30"), "O30900 er ikke åpnet");
  want("M99 P", def("O1\nM98 P2\nN7 G0 X1.\nM30\nO2\nN7 X3.\nM99 P^7"), "3"); want("M99 P til en annen fil", def("O1\nN5 X1.\nM99 P^5"), "fil 1 2"); want("M99 P uten kall", def("O2\nN5 X1.\nM99 P^5"), "2");
}
static std::string warns(const std::string& t, const std::string& ctl) {
  Doc d; static long long ver = 1; d.id = 2; d.ver = ver++; d.lines = splitLines(t); d.ctl = ctl;
  std::string s;
  for (auto& p : analyze(d, {&d}).probs) s += std::to_string(p.line + 1) + " " + p.msg + "; ";
  return s;
}
static void checks() {
  auto has = [](const std::string& t, const char* ctl, const std::string& w, bool want = true) { const std::string s = warns(t, ctl); ok((s.find(w) != std::string::npos) == want, std::string(ctl) + " «" + t + "» " + (want ? "skal gi" : "skal ikke gi") + " «" + w + "»: " + s); };
  has("O1\nG0 C90\nM30", "fl", "2 C90 mangler desimalpunkt"); has("O1\nG0 H90\nM30", "qt", "2 H90 mangler desimalpunkt"); has("O1\nG0 X10 Z5.\nM30", "ntx", "2 X10 mangler desimalpunkt");
  has("O1\nG68 X0. Y0. Z0. I0 J1 K0 R45.\nM30", "ntx", "mangler desimalpunkt", false); has("O1\nG68 X10 Y0. Z0. I0 J1 K0 R45.\nM30", "ntx", "2 X10 mangler desimalpunkt");  // I, J og K er en retning
  has("O1\nG83 X50. C0. Z-10. R-5. F200\nH60. K5\nG80\nM30", "fl", "mangler desimalpunkt", false); has("O1\nG83 X50. C0. Z-10. R-5. F200\nH60. K5\nG80\nG3 X10. Z5. K5\nM30", "fl", "5 K5 mangler desimalpunkt");  // K er antall hull
  has("O1\nG92 X24 Z-20. F1.5\nM30", "fl", "2 X24 mangler desimalpunkt"); has("O1\nG0 C90\nM30", "maz", "mangler desimalpunkt", false);
  has("O1\nIF [#1 EQ 1] THEN #2=1 ELSE GOTO 5\nM30", "maz", "N5 finnes ikke");
  has("O1\nM98 P30010\nM30", "fl", "O0010 er ikke åpnet"); has("O1\nM98 P30010\nM30", "fl", "O30010", false);
  has("O1\nM98 <DEL>\nM30", "maz", "<DEL> er ikke åpnet"); has("O1\nM98 <DEL>\nM30", "maz", "mangler P", false);
  // kall i ELSE-delen står i listen, og et program som mangler, meldes
  {
    Doc d; d.id = 5; d.ver = 1; d.ctl = "maz"; d.lines = splitLines("O1\nIF [#1 EQ 1] THEN M98 P2 ELSE M98 P3\nIF [#1 EQ 1] THEN #2=1 ELSE G65 <DEL> A1.\nIF [#1 EQ 1] THEN #2=1 ELSE M98 H7\nIF [#1 EQ 1] THEN #2=1 ELSE GOTO 7\nN7\nM30\nO2\nM99");
    std::string l, w;
    const auto r = analyze(d, {&d});
    for (auto& i : r.items) if (i.k == "call" || i.k == "jump") l += std::to_string(i.line + 1) + " " + i.title + "; ";
    for (auto& p : r.probs) if (p.msg.find("ikke") != std::string::npos) w += std::to_string(p.line + 1) + " " + p.msg + "; ";
    want("kall i ELSE", l, "2 M98 → O0002; 2 M98 → O0003; 3 G65 → <DEL>; 4 M98 → N7; 5 GOTO 7; ");
    ok(w.find("O0003 er ikke åpnet") != std::string::npos && w.find("<DEL> er ikke åpnet") != std::string::npos && w.find("N7") == std::string::npos, "program som mangler i ELSE: " + w);
  }
  // kall med navn kjøres
  auto r = run(splitLines("O1\nG21 G90 G54 G0 X0. Z5.\nM98 <DEL>\nM98 <O2> L2\nG65 <DEL>\nG0 X5.\nM30\nO2\nG0 X20.\nM99\nO<DEL>\nG0 X10.\nM99"), "maz");
  std::string s;
  for (auto& q : r->m->steps) s += std::to_string(q.line + 1) + " ";
  ok(fault(*r->m).empty() && s == "2 12 9 9 12 6 ", "kall med navn: " + s + fault(*r->m));
  for (const char* t : {"TAPP M8 LH", "TAPP M8X1.25-LH", "FRES D10 L.H.", "BOR D8 VENSTRE", "VENSTREGJENGE M8", "LEFT HAND DRILL", "BOR D5 L.H"}) ok(leftHand(t), std::string("venstreskjærende: ") + t);
  for (const char* t : {"BOR D8 SPIRAL.HSS", "FRES FULL.HM D10", "BOR D8 VENSTRE SIDE", "BOR LEFT SPINDLE", "FRES D10 ALH", "BOR LHSS", "SENTERBOR VENSTRE SPINDEL"}) ok(!leftHand(t), std::string("ikke venstreskjærende: ") + t);
}

int main(int argc, char** argv) {
  const unsigned count = argc > 1 ? (unsigned)std::atoi(argv[1]) : 3000;
  paths(argc > 2 ? (unsigned)std::atoi(argv[2]) : 1, count);
  texts(argc > 2 ? (unsigned)std::atoi(argv[2]) : 1, count / 4 + 1);
  cases(); rules(); numbers(); defs(); checks();
  std::printf("%d av %d like\n", n - bad, n);
  return bad ? 1 : 0;
}
