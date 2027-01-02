// Omforming av kode: se xform.h
#include "xform.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>

#include "analyze.h"
#include "index.h"
#include "parse.h"
#include "i18n.h"

namespace nc {
namespace {

// Tall med desimalpunkt, slik koordinater skrives
std::string num(double v, int dec) {
  std::string s = fmt(v, dec);
  if (s == "-0") s = "0";
  if (s.find('.') == std::string::npos) s += '.';
  return s;
}

struct Track {  // modal tilstand og programmert posisjon, uten å kjøre programmet
  bool la = false;                 // G-kodesystem A (U/V/W er inkrementelle)
  bool abs = true, dia = true, inch = false, polar = false, g12 = false;
  bool cyl = false;                // G7.1: C er en lengde langs omkretsen
  bool tcp = false;                // G43.4 og G43.5: B, C og I/J/K er verktøyretningen
  bool modal = false;              // G66: makroen kjøres etter hver bevegelse, og flytter verktøyet videre
  int plane0 = 18;                 // planet foran G12.1, som alltid går i G17 med C som den andre aksen
  int plane = 18, mot = 0, cyc = 0, comp = 40;  // mot 290, 292 og 294: enkel dreiesyklus
  bool retR = false;               // G99: tilbake til R-planet
  std::array<double, 6> p;         // X Y Z A B C som skrevet, NaN = ukjent
  std::array<double, 3> rest;      // det som er rundet bort i X Y Z i G91 så langt
  int dax = -1;                    // borsyklusen er i gang langs denne aksen
  double init = NIL, rp = NIL;     // startpunktet (G98) og R-planet (G99) til borsyklusen, som skrevet
  Track() { lost(); }
  void lost() { p.fill(NIL); rest.fill(0); init = rp = NIL; }
  std::array<int, 3> ax(int pl) const { return pl == 17 ? std::array<int, 3>{0, 1, 2} : pl == 18 ? std::array<int, 3>{2, 0, 1} : std::array<int, 3>{1, 2, 0}; }
  double xs(int i) const { return i == 0 && dia ? 2 : 1; }
  bool single() const { return mot >= 290 && !cyc; }  // en borsyklus går foran
  // På dreiebenk og i G283–G289 sier koden hvilken akse som borer, ellers planet (se Machine::drill). R er da avstanden fra startpunktet
  bool rInc() const { return la || cyc >= 2830; }
  int drillAxis() const { return rInc() ? (cyc % 2000 / 10 >= 87 ? 0 : 2) : ax(plane)[2]; }
};

const char* const AXES = "XYZABC";
bool drillG(int g) { return (g >= 730 && g <= 890 && g != 800 && g != 750 && g != 770 && g != 780 && g != 790) || (g >= 2830 && g <= 2890) || g == 711 || g == 721; }  // G71.1 og G72.1: fasing
// Hullmønstre (G34.1–G37.1), sirkelfresing (G12/G13), spiral og evolvent (G2.1–G3.2), G130, G140 og G148: I, J, K og R er
// radius, vinkel, avstand eller antall, og ikke et punkt eller et buesenter
bool ownG(int g) { return g == 120 || g == 130 || g == 341 || g == 350 || g == 360 || g == 371 || g == 21 || g == 31 || g == 22 || g == 32 || g == 1300 || g == 1400 || g == 1480; }
// Vinkelen i en linje med A skal ligge mellom -360 og 360
double turnA(double v) { return v > 360 ? v - 360 : v < -360 ? v + 360 : v; }
// Senteret for en bue med R, sett fra startpunktet. (dx, dy) er veien til sluttpunktet. Usann når den er lengre enn 2R
bool centre(double dx, double dy, double r, bool cw, double& u, double& v) {
  const double D = std::hypot(dx, dy), q = r * r - D * D / 4, h = std::sqrt(std::max(0.0, q)) * (((r < 0) != cw) ? -1 : 1);
  u = dx / 2 - dy / D * h; v = dy / 2 + dx / D * h;
  return q > -1e-6;
}
// Midten av buen med senter (u, v)
std::array<double, 2> arcMid(double dx, double dy, double u, double v, bool cw) {
  const double a = std::atan2(-v, -u), rm = (std::hypot(u, v) + std::hypot(dx - u, dy - v)) / 2;
  double w = std::atan2(dy - v, dx - u) - a;
  if (cw) w = -w;
  while (w < 1e-9) w += 2 * PI;
  while (w > 2 * PI) w -= 2 * PI;
  const double m = a + (cw ? -w : w) / 2;
  return {u + rm * std::cos(m), v + rm * std::sin(m)};
}

struct Edit { int s, e; std::string t; };

struct Job {
  const Xform& x;
  IndexP ix;
  const MachineDef& md;
  int from, to;
  XformRes R;
  Track t;
  std::string line;
  std::vector<Edit> ed;
  int at = 0, far = -1;
  size_t pi = 0;          // programmet linjen hører til
  std::string why;
  int dec = 3;            // flest desimaler i koden
  bool moved = false, arc = false;  // blokken er en bevegelse, og en bue
  bool preArc = false;    // G2/G3 gjaldt da utvalget startet, og er ikke skrevet på nytt
  bool preComp = false;   // det samme for G41/G42
  bool preCyc = false;    // enkel dreiesyklus som startet foran utvalget
  bool peck = false;      // borsyklus med Q i utvalget
  int unit = 0;           // X er skrevet som radius (1) og som diameter (2) i utvalget
  std::set<int> jump;     // linjer som kan nås fra flere steder: der er posisjonen ukjent
  std::map<int, std::array<double, 6>> start;  // første linje i en kontur: der syklusene som leser den, starter
  std::map<int, Track> back;                   // siste linje i en kontur: tilstanden etter syklusen
  std::vector<std::pair<int, int>> cont;       // konturene
  std::map<int, Track> call;                   // første linje i et program, eller blokken M98 H går til: tilstanden der det kalles
  std::map<int, Track> heads;                  // tilstanden til revolveren som ikke er valgt med G109
  int rev = 1;
  bool ended = false;      // linjen over var M99 eller M30: hit kommer bare hopp og kall
  const Word* An = nullptr;  // vinkelen i en linje med A eller ,A
  double gap = 0;          // veien i aksen som vinkelen gir (i radius)

  Job(const Xform& q, IndexP i, int a, int b) : x(q), ix(std::move(i)), md(machineDef(q.ctl)), from(a), to(b) { t.la = md.sysA; if (md.mill) { t.dia = false; t.plane = t.plane0 = 17; } }
  double val(const Word& w) const {
    if (!w.hasStatic()) return NIL;
    if (w.dec || x.calc || w.comma) return w.v;
    return std::strchr("XYZUVWABCIJKRQ", w.L) ? w.v * (t.inch && !std::strchr("ABC", w.L) ? 1e-4 : 1e-3) : w.v;
  }
  bool spaced() const { return line.find(' ') != std::string::npos; }  // skriver linjen mellomrom mellom ordene?
  int dp() const { return t.inch ? std::max(4, std::min(5, dec)) : std::max(3, std::min(4, dec)); }  // Integrex har 0,0001 mm som minste mål
  double written(double v) const { static const double P[] = {1, 1e1, 1e2, 1e3, 1e4, 1e5}; const double k = P[dp()]; return std::round(v * k) / k; }  // slik tallet skrives
  // Inkrementelle mål: resten etter avrundingen går videre til neste blokk, ellers vokser feilen med antall linjer
  double carry(size_t i, double v) { const double w = v + t.rest[i], q = written(w); t.rest[i] = w - q; return q; }
  std::string raw(const Word& w) const { std::string s = line.substr(w.s, w.e - w.s); size_t k = s.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"); return trim(s.substr(k == std::string::npos ? 0 : k + 1)); }
  std::string head(const Word& w) const { return std::string(w.comma ? "," : "") + w.L; }
  void put(const Word& w, double v) { ed.push_back({w.s, w.e, head(w) + num(v, dp())}); }
  void put(const Word& w, const std::string& s) { ed.push_back({w.s, w.e, s}); }
  void insAfter(int pos, const std::string& s) { ed.push_back({pos, pos, s}); }
  void cut(const Word& w) { int e = w.e; while (e < (int)line.size() && line[e] == ' ') e++; if (e >= (int)line.size()) { int s = w.s; while (s > 0 && line[s - 1] == ' ') s--; ed.push_back({s, e, ""}); } else ed.push_back({w.s, e, ""}); }
  static const Word* find(const Block& b, char L, bool comma = false) { for (auto& w : b.st.words) if (w.L == L && w.comma == comma) return &w; return nullptr; }
  // Står en av adressene i blokken, også etter ELSE?
  static bool has(const Block& b, const char* L) {
    for (const Stmts* s : {&b.st, (const Stmts*)b.alt.get()}) if (s) for (auto& w : s->words) if (!w.comma && std::strchr(L, w.L)) return true;
    return false;
  }
  bool conv() const { return x.kind == Xform::TO_INC || x.kind == Xform::TO_ABS; }
  // Blokken får byttet G90/G91. Alt som betyr noe annet i den andre modusen, må da regnes om eller avvises
  bool swaps() const { return conv() && !t.la && t.abs != (x.kind == Xform::TO_ABS); }

  void step(const Block& b, int i, bool edit);
  void block(const Block& b, bool edit);
  void contour(const Block& b, bool finish);
  bool leaves(const Block& b);
  bool touches(const Block& b) const;
  void geometry(const Block& b, int mot, bool abs, const std::array<double, 6>& p0, const std::array<double, 6>& p1);
};

void Job::step(const Block& b, int i, bool edit) {
  at = i;
  while (pi < ix->progs.size() && i >= ix->progs[pi].end) pi++;
  if (i && pi < ix->progs.size() && i == ix->progs[pi].start) {  // underprogram: tilstanden er den kallet hadde
    if (auto c = call.find(i); c != call.end()) t = c->second; else { t.abs = true; t.mot = t.cyc = 0; t.comp = 40; }
    t.lost();
  } else if (auto c = call.find(i); ended && c != call.end()) { t = c->second; t.lost(); }
  if (jump.count(i)) t.lost();
  if (auto s = start.find(i); s != start.end()) { t.lost(); t.p = s->second; }
  block(b, edit);
  if (!b.empty) ended = b.hasM(99) || b.hasM(30) || b.hasM(2);
  if (auto k = back.find(i); k != back.end()) t = k->second;
}
// G70–G73 leser konturen P–Q selv. Etterpå står verktøyet i startpunktet igjen, ikke i enden av konturen.
// Flere sykluser kan lese den samme konturen, og starter de ulike steder, er posisjonen i første blokk ukjent.
void Job::contour(const Block& b, bool finish) {
  auto P = find(b, 'P'), Q = find(b, 'Q');
  if (!P || !Q || pi >= ix->progs.size()) return;  // G71 U R gir bare kuttdybden
  const Prog& pr = ix->progs[pi];
  Track un = t; un.lost();
  const int i0 = P->hasStatic() ? findLabel(pr, dll(P->v), at + 1) : -1, i1 = i0 >= 0 && Q->hasStatic() ? findLabel(pr, dll(Q->v), i0) : -1;
  if (i0 < 0 || i1 < i0) {  // beregnet nummer: konturen kan være hvor som helst
    for (auto& l : pr.labels) for (int k : l.second) { start[k] = un.p; back[k] = un; }
    return;
  }
  auto [s, first] = start.emplace(i0, t.p);
  if (!first) for (size_t i = 0; i < 6; i++) if (s->second[i] != t.p[i]) s->second[i] = NIL;
  cont.push_back({i0, i1});
  if (i1 <= at) return;
  bool next = true;  // står konturen rett etter syklusen, fortsetter styringen etter Q
  for (int i = at + 1; i < i0; i++) if (!ix->bl[(size_t)i]->empty) next = false;
  back[i1] = next && !finish ? t : un;
}
// Hopper blokken ut av utvalget, eller deler utvalget en løkke? far: den siste linjen noe hopper til
bool Job::leaves(const Block& b) {
  auto out = [&](int l) { far = std::max(far, l); return l < from || l >= to; };
  const Prog* p = pi < ix->progs.size() ? &ix->progs[pi] : nullptr;
  if (p) if (auto l = p->loops.find(at); l != p->loops.end() && out(l->second)) return true;
  for (const Stmts* s : {&b.st, (const Stmts*)b.alt.get()})
    if (s && s->go.has && out(p && s->go.f < 0 ? findLabel(*p, dll(s->go.v), at + 1) : -1)) return true;
  return false;
}
// Gjelder omformingen et mål som står i blokken? Inkrementelt 0 er likt uansett
bool Job::touches(const Block& b) const {
  const auto q = t.ax(x.plane ? x.plane : t.plane);
  for (int i = 0; i < 3; i++) {
    const Word *w = find(b, AXES[i]), *u = t.la ? find(b, "UVW"[i]) : nullptr;
    const bool a = w && (t.abs || t.la), inc = (w && !a && val(*w) != 0) || (u && val(*u) != 0);
    const bool hit = x.kind == Xform::MOVE ? a && x.d[(size_t)i] != 0 : x.kind == Xform::MIRROR ? x.axis == i : x.kind == Xform::SCALE ? x.k[(size_t)i] != 1 : x.kind == Xform::ROTATE && (q[0] == i || q[1] == i);
    if (hit && (a || inc)) return true;
  }
  return false;
}

void Job::block(const Block& b, bool edit) {
  why.clear(); ed.clear(); moved = arc = false; An = nullptr;
  if (b.empty) return;
  if (b.bad) { if (edit) why = tr("linjen kan ikke tolkes"); t.lost(); return; }
  const bool words = x.kind == Xform::SWAP || x.kind == Xform::REMOVE;
  if (pi < ix->progs.size() && ix->progs[pi].par.count(at)) {  // mellom G10 L50 og G11 er N, P og R maskinparametere
    if (edit && words && find(b, x.from)) why = tr("maskinparametere (G10 L50) er ikke endret");
    return;
  }
  // hopp og løkker: posisjonen kan ikke følges
  const bool flow = b.ifb || b.isElse || b.elseIn || b.endif || b.whileE >= 0 || b.endN >= 0 || b.st.go.has || b.ifE >= 0 || b.o.has;
  // Dveling, G10, G10.9, G7.1 og kall: tallene er tid, valg, argumenter og nummer, og ikke mål eller koder for en akse
  bool args = b.hasG(40) || b.hasG(100) || b.hasG(109) || b.hasG(71) || b.hasG(1070) || b.hasM(97) || b.hasM(98) || b.hasM(99) || b.hasM(198);
  args = b.hasG(650) || b.hasG(660) || b.hasG(661) || (args && x.from != 'M');
  if (edit && words) for (auto& q : ops::nRefs(b)) if (q.L == x.from) args = true;  // P og Q til konturen i G70–G73
  if (edit && words && args) {
    if (has(b, std::string(1, x.from).c_str())) why = tr("dveling, G10, kall eller kontur: adressen er noe annet her og er ikke endret");
  } else if (edit && words) {
    for (const Stmts* s : {&b.st, (const Stmts*)b.alt.get()}) if (s) for (auto& w : s->words) {
      if (w.comma || w.L != x.from) continue;
      if (x.kind == Xform::SWAP && w.L != x.to && !std::strchr("GM", x.to) && std::any_of(s->words.begin(), s->words.end(), [&](const Word& o) { return !o.comma && o.L == x.to; })) why = tr("adressen det byttes til, står i blokken fra før");
      else if (x.kind == Xform::SWAP) { put(w, std::string(1, x.to) + line.substr(w.s + 1, w.e - w.s - 1)); R.n++; }
      else if (isNil(x.val) || (w.hasStatic() && std::fabs(w.v - x.val) < 1e-9)) { cut(w); R.n++; }
    }
  }
  if (md.g109 && b.hasG(1120)) return;  // G112 på Integrex: M, S, T og B i blokken går til den andre kanalen
  bool ref = false, probe = false, dwell = false, macro = false, reset = false, own = false, other = false, old = false;  // old: revolveren som forlates, får byttet G90/G91
  int cycle = 0;  // 70–76: dreiesyklus
  for (int g : b.G) switch (g) {
    case 2900: case 2920: case 2940: t.mot = g / 10; t.cyc = 0; preArc = preCyc = false; break;
    case 0: case 10: case 20: case 30: t.mot = g / 10; t.cyc = 0; preArc = false; break;
    case 11: case 21: case 22: case 31: case 32: case 61: case 62:  // G1.1, spiral, evolvent og spline avløser G2 og G3, som i motoren
      if (md.matrix) { t.mot = 1; t.cyc = 0; preArc = false; }
      own = own || (!t.la && ownG(g)); break;
    case 320: case 330: case 340: t.mot = 33; t.cyc = 0; preArc = false; break;
    case 170: case 180: case 190: t.plane = g / 10; break;
    case 200: t.inch = true; break;
    case 210: t.inch = false; break;
    case 400: case 410: case 420: t.comp = g / 10; preComp = false; break;
    case 412: case 415: case 422: case 425: t.comp = g < 420 ? 41 : 42; preComp = false; break;
    case 900: case 910:
      if (!t.la) t.abs = g == 900;
      else if (g == 900) { t.mot = 290; t.cyc = 0; preArc = false; }
      break;
    case 940: if (t.la) { t.mot = 294; t.cyc = 0; preArc = false; } break;
    case 980: case 990: if (!t.la) t.retR = g == 990; break;
    case 800: t.cyc = 0; if (t.mot > 33) t.mot = 0; break;
    case 109: {  // X i radius eller diameter: posisjonen er den samme, men skrives annerledes
      auto w = find(b, 'X');
      const double k = t.xs(0);
      if (w && w->hasStatic()) t.dia = w->v == 1; else if (w) t.p[0] = NIL;
      t.p[0] *= t.xs(0) / k; if (t.dax == 0) t.init = t.rp = NIL;
      dwell = true; break;
    }
    case 1221: t.dia = false; t.lost(); break;
    case 1231: t.dia = true; t.lost(); break;
    case 121: case 1120: if (!t.g12) t.plane0 = t.plane; t.g12 = true; t.plane = 17; t.lost(); break;
    case 131: case 1130:
      if (g == 1130 && md.g109) break;  // G113 på Integrex slår av hobbing
      if (t.g12) t.plane = t.plane0;
      t.g12 = t.polar = false; t.lost(); break;
    case 430: case 431: case 440: case 490: t.tcp = false; break;
    case 434: case 435: t.tcp = true; break;
    case 150: t.polar = false; break;
    case 160: t.polar = true; t.lost(); break;
    case 280: case 300: case 530: ref = true; break;
    case 310: case 311: case 312: case 313: case 370: probe = true; break;  // G37 måler verktøylengden
    case 660: case 661: t.modal = true; macro = true; break;
    case 670: t.modal = false; break;
    case 650: case 1360: case 1370: macro = true; break;
    case 220: dwell = true; break;  // G22: grensene for et forbudt område, i maskinkoordinater
    case 1100: if (md.g109) dwell = true; break;  // G110: tallet etter aksen er kanalen
    case 1090: if (md.g109) {  // hver revolver har sin egen posisjon og sine egne modale koder
      auto w = find(b, 'L');
      const int h = w && w->hasStatic() ? (int)w->v : 0;
      dwell = true;
      if (h == rev) break;
      heads[rev] = t; old = swaps();
      if (auto o = heads.find(h); h && o != heads.end()) t = o->second; else t.lost();
      rev = h; other = true;
      break;
    }
    break;
    case 40: dwell = true; break;
    case 71: case 1070: { auto w = find(b, 'C'); if (!w) w = find(b, 'U'); t.cyl = w && !(w->hasStatic() && w->v == 0); reset = true; dwell = true; break; }
    case 925: case 921: case 100: case 520: case 510: case 511: case 501: case 680: case 681: case 682: case 683: case 531: reset = true; dwell = true; break;
    case 690: case 691: reset = true; break;  // «G69 G0 X10.»: bevegelsen er i det vanlige systemet
    case 920:
      if (t.la) { t.mot = 292; t.cyc = 0; preArc = false; }  // gjengesyklus
      else { if (find(b, 'X') || find(b, 'Y') || find(b, 'Z')) reset = true; dwell = true; }
      break;
    case 500: dwell = true; if (!find(b, 'S') || has(b, "XZUW")) reset = true; break;  // turtallsgrense, nullpunkt eller skalering av
    case 540: case 550: case 560: case 570: case 580: case 590: case 541: case 525: case 535: case 542: case 544: reset = true; break;
    default:
      if ((g >= 2700 && g <= 2760) || (t.la && g >= 700 && g <= 760)) cycle = g % 2000 / 10;
      else if (drillG(g) || (md.g75bore && g >= 750 && g <= 790)) t.cyc = g;
      else if (!t.la && ownG(g)) own = true;
  }
  if (b.hasM(98) || b.hasM(198) || b.hasM(97) || b.hasM(99)) macro = true;
  // verktøyskifte: posisjonen gjelder verktøyet som sto i
  if (b.hasM(6) || b.hasG(3610) || b.hasG(3620) || (t.la && !md.g361 && find(b, 'T'))) t.lost();
  const bool xyz = has(b, "XYZ");
  if (flow) {
    if (edit && !words) {
      bool call = false;
      for (const Stmts* s : {&b.st, (const Stmts*)b.alt.get()}) if (s) for (auto& w : s->words) if (w.L == 'M' && (w.v == 97 || w.v == 98 || w.v == 99 || w.v == 198)) call = true;
      if ((x.kind < Xform::SWAP || conv()) && (has(b, "XYZUVW") || (swaps() && (call || has(b, "ABC"))) || (conv() && !t.la && has(b, "G")))) why = tr("står sammen med IF, WHILE eller GOTO");
      else if (swaps() && leaves(b)) why = tr("hopper ut av utvalget, til kode med en annen G90/G91");
    }
    t.lost(); return;
  }
  if (reset) t.lost();
  if (macro) {
    for (const Stmts* s : {&b.st, (const Stmts*)b.alt.get()}) if (s) {
      ProgId o = s->call;
      bool P = false;
      for (auto& w : s->words) if (w.L == 'P') { P = true; if (!o.has && w.hasStatic()) o = pidNum(dll(w.v)); }
      if (!o.has && !P && b.hasM(98) && pi < ix->progs.size()) for (auto& w : s->words) if ((w.L == 'H' || w.L == 'Q') && w.hasStatic()) if (const int l = findLabel(ix->progs[pi], dll(w.v), 0); l >= 0) call.emplace(l, t);
      if (o.has) for (auto& p : ix->progs) if (p.o == o) call.emplace(p.start, t);
    }
    const bool xyzuvw = has(b, "XYZUVW");
    if (edit && x.kind < Xform::SWAP && (xyzuvw || !b.hasM(99))) why = xyzuvw ? tr("makrokall med koordinater") : tr("underprogram- eller makrokall");
    else if (edit && swaps()) why = tr("M98, M99 og makrokall: koden de går til, ville fått feil G90/G91");
    t.lost(); return;
  }
  if (cycle) {
    const bool xz = find(b, 'X') || find(b, 'Z'), uw = t.la && (find(b, 'U') || find(b, 'W'));
    if (edit && x.kind == Xform::MOVE && cycle >= 74) {  // X og Z er endepunktet. U, W, P, Q og R er avstander
      const int c = t.cyc; t.cyc = 0; geometry(b, 0, t.abs, t.p, t.p); t.cyc = c;
    } else if (edit && (x.kind == Xform::MOVE ? xz : x.kind < Xform::SWAP)) why = tr("dreiesyklus: U, W, R og kuttdybde må endres for hånd");
    else if (edit && (swaps() || (t.la && cycle >= 74 && ((x.kind == Xform::TO_INC && xz) || (x.kind == Xform::TO_ABS && uw))))) why = tr("dreiesyklus: målene regnes ikke om");
    if (cycle <= 73) contour(b, cycle == 70);
    return;
  }
  if (other) { if (edit && (old || swaps())) why = tr("G109: hver revolver har sin egen G90/G91"); return; }
  const bool shift = reset && (xyz || (x.kind != Xform::MOVE && has(b, "UVW")));  // U, V og W i G10 og G50 er et tillegg
  // Vinkelen i G68 snur ved speiling, også når senteret mangler. I et vippet plan (G68.2, G68.3, og G68 med I, J og K) peker
  // aksene en annen vei, og da må også flytting og rotasjon føres inn i linjen
  const bool turn = (b.hasG(680) || b.hasG(681) || b.hasG(925)) && has(b, "R"), tilt = b.hasG(682) || b.hasG(683) || (turn && has(b, "IJK"));
  const bool even = x.kind == Xform::SCALE && x.k[0] == x.k[1] && x.k[1] == x.k[2];
  const bool twist = x.kind < Xform::SWAP && !even && (tilt || (turn && x.kind != Xform::MOVE && (x.kind != Xform::ROTATE || (x.plane && x.plane != t.plane))));
  if (edit && x.kind == Xform::SCALE && t.cyl && (b.hasG(71) || b.hasG(1070))) why = tr("radien i G7.1 er ikke skalert");
  else if (dwell && edit && (twist || (shift && (x.kind < Xform::SWAP || swaps())) || (swaps() && b.hasG(100)))) why = tr("nullpunkt eller koordinatsystem er ikke endret");
  if (dwell) return;
  if (ref) {
    if (edit && swaps() && has(b, "XYZABC")) why = tr("G28, G30 og G53 betyr noe annet i G91");
    else if (edit && !b.hasG(530) && touches(b)) why = tr("mellompunktet i G28/G30 er ikke endret");
    for (int i = 0; i < 3; i++) if (find(b, AXES[i]) || (t.la && find(b, "UVW"[i]))) t.p[(size_t)i] = NIL;
    if (find(b, 'B')) t.p[4] = NIL;
    if (find(b, 'C')) t.p[5] = NIL;
    return;
  }
  if (own) {
    if (edit && !words && (x.kind == Xform::MOVE && !b.hasG(1300) && !b.hasG(1400) ? false : x.kind <= Xform::SCALE || swaps()) && has(b, "XYZIJKR")) why = tr("hullmønster, sirkelfresing, gravering eller G130: I, J, K, R og vinkler må endres for hånd");
    else if (edit && x.kind == Xform::MOVE) { const int c = t.cyc; t.cyc = 0; geometry(b, 0, t.abs, t.p, t.p); t.cyc = c; }
    t.lost(); return;  // verktøyet står ved det siste hullet
  }
  const bool mirror = md.matrix && (b.hasM(90) || b.hasM(91) || b.hasM(92) || b.hasM(93));  // speiling om nullpunktet på Integrex
  if (mirror) t.lost();
  if (!t.cyc) t.dax = -1;
  // ny posisjon
  std::array<double, 6> p0 = t.p, p1 = t.p;
  for (int i = 0; i < 6; i++) {
    auto w = find(b, AXES[i]);
    if (w) {
      moved = true;
      double v = val(*w);
      p1[(size_t)i] = t.abs || t.la ? v : p0[(size_t)i] + v;
    } else if (t.la && i < 3) if (auto q = find(b, "UVW"[i])) { moved = true; p1[(size_t)i] = p0[(size_t)i] + val(*q); }
  }
  // Linje med vinkel (A): den gir aksen som mangler i planet, slik som Machine::angle
  gap = NIL;
  if (!t.cyc && !probe && t.mot == 1) { An = find(b, 'A', true); if (!An) An = find(b, 'A'); }
  if (An) {
    const auto q = t.ax(t.plane);
    auto word = [&](int i) { auto w = find(b, AXES[i]); return w || !t.la ? w : find(b, "UVW"[i]); };
    const Word *u = word(q[0]), *w = word(q[1]);
    moved = true;
    if (!u && !w) p1[(size_t)q[0]] = p1[(size_t)q[1]] = NIL;  // krysningspunktet med neste linje
    else if (!u || !w) {
      const size_t k = (size_t)q[u ? 0 : 1], m = (size_t)q[u ? 1 : 0];
      const double s = std::sin(val(*An) * D2R), c = std::cos(val(*An) * D2R), d = (find(b, AXES[k]) && (t.abs || t.la) ? p1[k] - p0[k] : val(*(u ? u : w))) / t.xs((int)k);
      gap = std::fabs(d) < 1e-9 ? 0 : t.polar || t.g12 || t.cyl || std::fabs(u ? c : s) < 1e-6 ? NIL : u ? d * s / c : d * c / s;
      p1[m] = p0[m] + gap * t.xs((int)m);
    }
  }
  if (t.la && find(b, 'H')) p1[5] = NIL;  // C-aksen inkrementelt
  if (b.hasG(430) || b.hasG(431) || b.hasG(434) || b.hasG(435) || b.hasG(440)) for (int i = 3; i < 6; i++) if (find(b, AXES[i])) p1[(size_t)i] = NIL;  // hører til verktøylengden
  const bool round = !t.cyc && !probe && (t.mot == 2 || t.mot == 3);
  if (round && (find(b, 'I') || find(b, 'J') || find(b, 'K'))) moved = true;
  arc = moved && round;
  const bool side = x.kind == Xform::MOVE ? x.d[0] != 0 || x.d[1] != 0 : x.kind == Xform::MIRROR ? x.axis < 2 : x.kind <= Xform::SCALE;  // i X eller Y
  if (edit && mirror && side && !b.hasM(90)) why = tr("nullpunkt eller koordinatsystem er ikke endret");
  else if (edit && !words && (moved || find(b, 'R') || b.hasG(380))) {
    bool inCont = false;
    for (auto& c : cont) if (at >= c.first && at <= c.second) inCont = true;
    // radius og vinkel (G16), og X og C i G12.1, kan ikke regnes om. Langs den tredje aksen er koordinatene som ellers
    const auto q = t.ax(t.plane);
    const bool along = x.kind == Xform::MOVE ? x.d[(size_t)q[0]] == 0 && x.d[(size_t)q[1]] == 0 : x.kind == Xform::MIRROR && x.axis == q[2];
    auto set = [&](const char* L) { for (const char* c = L; *c; c++) if (auto w = find(b, *c); w && !(w->hasStatic() && w->v == 0)) return true; return false; };
    // I, J og K i en linje er en retning: vektoren i G41 og G38, eller siden fasen går til
    std::string dir;
    if (x.kind == Xform::MIRROR) dir = "IJK"[x.axis];
    if (x.kind == Xform::ROTATE) { const auto r = t.ax(x.plane ? x.plane : t.plane); dir = {"IJK"[r[0]], "IJK"[r[1]]}; }
    if (t.polar && !along) why = tr("polare koordinater (G16)");
    else if (t.g12 && x.kind <= Xform::SCALE && !along) why = tr("polar interpolasjon (G12.1)");
    else if (t.cyl && ((round && (x.kind == Xform::TO_IJK || x.kind == Xform::TO_R)) || ((round || An) && !along && x.kind >= Xform::MIRROR && x.kind <= Xform::SCALE && !(x.kind == Xform::MIRROR && x.axis == 2)))) why = tr("sylinderinterpolasjon (G7.1): C er en lengde i buen");
    else if (t.tcp && (x.kind == Xform::MIRROR || x.kind == Xform::ROTATE || (x.kind == Xform::SCALE && (x.k[0] != x.k[1] || x.k[1] != x.k[2]))) && (set("BC") || (!round && set("IJK")))) why = tr("verktøyretningen i G43.4 og G43.5 (B, C og I/J/K) kan ikke regnes om");
    else if (!round && !t.cyc && t.mot < 2 && set(dir.c_str())) why = tr("I, J og K er en retning her (G41, G38 eller fas) og kan ikke regnes om");
    else if (swaps() && inCont) why = tr("dreiesyklus: målene regnes ikke om");
    else if (swaps() && t.modal) why = tr("M98, M99 og makrokall: koden de går til, ville fått feil G90/G91");
    else if (swaps() && has(b, "UVW")) why = tr("U, V og W regnes ikke om");
    else if (swaps() && preCyc && t.single()) why = tr("syklusen går utenfor utvalget");
    else geometry(b, round ? t.mot : 0, t.abs, p0, p1);
  }
  if (t.abs || t.la) for (int i = 0; i < 3; i++) if (find(b, AXES[i])) t.rest[(size_t)i] = 0;
  if (t.cyc) {  // verktøyet står over hullet igjen: i startpunktet (G98) eller i R-planet (G99)
    const int d = t.drillAxis();
    const Word *kw = find(b, 'K'), *times = kw && (!md.mazatrol || t.rInc()) ? kw : find(b, 'L');  // hull på rad: veien gjentas
    if (times && !(times->hasStatic() && times->v == 1)) for (size_t i = 0; i < 6; i++) if (p1[i] != p0[i] && (!t.abs || !find(b, AXES[i]))) p1[i] = NIL;
    p1[(size_t)d] = p0[(size_t)d];
    const bool home = t.cyc == 770 || t.cyc == 870;  // G77 og G87 går til startpunktet også i G99
    if (t.dax != d) { t.init = t.rp = t.dax < 0 ? p0[(size_t)d] : NIL; t.dax = d; }
    if (auto r = find(b, 'R')) t.rp = t.abs && !t.rInc() ? val(*r) * t.xs(d) : NIL;
    if (has(b, t.la ? "XYZUVWRCABH" : "XYZUVWRCAB")) p1[(size_t)d] = t.retR && (t.rInc() || !home) ? t.rp : t.init;
    if (times && times->hasStatic() && times->v <= 0) p1 = p0;  // ingen hull: bare verdiene huskes
  } else if (t.single() && !probe) for (size_t i = 0; i < 3; i++) p1[i] = p0[i];  // og i startpunktet etter G90, G92 og G94
  // G31 stopper der proben treffer, og en linje med / kan bli hoppet over
  if (probe || b.skip) for (size_t i = 0; i < 6; i++) if (p1[i] != p0[i]) p1[i] = NIL;
  // Etter G16 er tallene radius og vinkel, og etter G66 har makroen flyttet verktøyet
  if (t.polar) for (int k : {0, 1}) p1[(size_t)t.ax(t.plane)[(size_t)k]] = NIL;
  if (t.modal && moved) p1.fill(NIL);
  t.p = p1;
}

void Job::geometry(const Block& b, int mot, bool abs, const std::array<double, 6>& p0, const std::array<double, 6>& p1) {
  const bool A = abs || t.la;                       // X/Y/Z er absolutte
  const bool arc = mot == 2 || mot == 3;
  const Word* W[3]; const Word* I[3];               // koordinater og senter
  const Word* U[3] = {nullptr, nullptr, nullptr};   // inkrementelle på dreiebenk
  for (int i = 0; i < 3; i++) { W[i] = find(b, AXES[i]); I[i] = arc ? find(b, "IJK"[i]) : nullptr; if (t.la) U[i] = find(b, "UVW"[i]); }
  const Word* Rw = find(b, 'R');
  const auto ax = t.ax(t.plane);
  const int da = t.cyc ? t.drillAxis() : ax[2];
  const Word* taper = t.single() ? Rw : nullptr;    // konusen i enkle dreiesykluser: forskjell i X, og i Z for G94
  const int ta = t.mot == 294 ? 2 : 0;
  auto coord = [&](const Word& w, auto f, auto expr) {  // fast verdi regnes ut, uttrykk pakkes inn
    if (w.hasStatic()) put(w, f(val(w)));
    else put(w, head(w) + "[" + expr(raw(w)) + "]");
    R.n++;
  };
  if (W[0] && A) unit |= t.dia ? 2 : 1;
  auto n_ = [&](double v) { return num(v, dp()); };
  const bool absR = t.cyc && !t.rInc() && abs;      // R i borsyklus er en høyde
  // Buen i planet. I G12.1 er C den andre aksen. Står både R og senteret i blokken, gjelder R. Bare en hel sirkel bruker senteret
  const size_t pa = (size_t)ax[0], pc = (size_t)ax[1], pv = t.g12 && ax[1] == 1 ? 5 : pc;
  auto way = [&](size_t i) {  // veien til sluttpunktet. Inkrementelle mål gir den også når startpunktet er ukjent, som i et underprogram
    const Word* w = find(b, AXES[i]);
    if (w ? A : i == 5 && t.la) return p1[i] - p0[i];
    if (!w && i < 3) w = U[i];
    return w ? val(*w) : 0;
  };
  const double adx = way(pa) / t.xs(ax[0]), ady = way(pv) / t.xs(ax[1]);
  const bool byR = arc && Rw && !(std::hypot(adx, ady) < 1e-9);
  auto cutIJK = [&] { for (size_t i : {pa, pc}) if (I[i]) cut(*I[i]); };
  // Nær en halvsirkel med R flytter avrundingen av punktene senteret mye, eller gjør R for liten. Senteret skrives da i stedet,
  // dreid med (cs, sn) og ganget med k. Usann når buen ikke er slik
  auto half = [&](double cs, double sn, double k) {
    if (!byR || !Rw->hasStatic()) return false;
    const double r = val(*Rw);
    if (!(std::hypot(adx, ady) > 2 * std::fabs(r) * 0.99)) return false;
    double u, v;
    centre(adx, ady, r, mot == 2, u, v);
    put(*Rw, std::string(1, "IJK"[pa]) + num((u * cs - v * sn) * k, dp()) + (spaced() ? " " : "") + "IJK"[pc] + num((u * sn + v * cs) * k, dp()));
    cutIJK();
    return true;
  };
  switch (x.kind) {
    case Xform::MOVE: {
      if (!A) return;
      for (int i = 0; i < 3; i++) if (W[i] && x.d[(size_t)i] != 0) { double d = x.d[(size_t)i]; coord(*W[i], [&](double v) { return v + d; }, [&](const std::string& r) { return r + (d < 0 ? "-" : "+") + n_(std::fabs(d)); }); }
      if (absR && Rw && x.d[(size_t)da] != 0) { double d = x.d[(size_t)da] / t.xs(da); coord(*Rw, [&](double v) { return v + d; }, [&](const std::string& r) { return r + (d < 0 ? "-" : "+") + n_(std::fabs(d)); }); }
      return;
    }
    case Xform::MIRROR: {
      const int i = x.axis; const double c = x.c[(size_t)i];
      if (t.cyc && i == da) { why = tr("borsyklus: dybden kan ikke speiles langs boreaksen"); return; }
      if (W[i]) { double q = A ? 2 * c : 0; coord(*W[i], [&](double v) { return q - v; }, [&](const std::string& r) { return n_(q) + "-[" + r + "]"; }); }
      if (U[i]) coord(*U[i], [&](double v) { return -v; }, [&](const std::string& r) { return "0-[" + r + "]"; });
      if (I[i]) coord(*I[i], [&](double v) { return -v; }, [&](const std::string& r) { return "0-[" + r + "]"; });
      if (taper && i == ta) coord(*taper, [&](double v) { return -v; }, [&](const std::string& r) { return "0-[" + r + "]"; });
      if (An && (i == ax[0] || i == ax[1])) { const double q = i == ax[0] ? 180 : 0; coord(*An, [&](double v) { return turnA(q - v); }, [&](const std::string& r) { return n_(q) + "-[" + r + "]"; }); }
      return;
    }
    case Xform::SCALE: {
      const double ka = x.k[(size_t)ax[0]], kb = x.k[(size_t)ax[1]];
      const Word* cC = find(b, 'C', true); const Word* cR = find(b, 'R', true);
      if ((arc || cC || cR) && std::fabs(ka - kb) > 1e-9) { why = tr("bue eller hjørne med ulik faktor på aksene i planet"); return; }
      if (An && std::fabs(ka - kb) > 1e-9) { why = tr("linje med vinkel (A) og ulik faktor på aksene i planet"); return; }
      const bool asI = arc && ka != 1 && half(1, 0, ka);  // R er skrevet om til senteret
      if (asI) R.n++;
      for (int i = 0; i < 3; i++) {
        const double k = x.k[(size_t)i], c = x.c[(size_t)i];
        if (k == 1) continue;
        if (W[i]) coord(*W[i], [&](double v) { return A ? c + (v - c) * k : carry((size_t)i, v * k); }, [&](const std::string& r) { return A && c != 0 ? "[" + r + "-" + (c < 0 ? "[" + n_(c) + "]" : n_(c)) + "]*" + num(k, 6) + (c < 0 ? "-" : "+") + n_(std::fabs(c)) : "[" + r + "]*" + num(k, 6); });
        if (U[i]) coord(*U[i], [&](double v) { return carry((size_t)i, v * k); }, [&](const std::string& r) { return "[" + r + "]*" + num(k, 6); });
        if (I[i] && !(asI && (i == ax[0] || i == ax[1]))) coord(*I[i], [&](double v) { return v * k; }, [&](const std::string& r) { return "[" + r + "]*" + num(k, 6); });
      }
      auto mul = [&](const Word* w, double k) { if (w && k != 1) coord(*w, [&](double v) { return v * k; }, [&](const std::string& r) { return "[" + r + "]*" + num(k, 6); }); };
      if (arc && !asI) mul(Rw, std::fabs(ka));
      if (taper) mul(taper, x.k[(size_t)ta]);
      if (t.cyc) {
        if (find(b, 'Q')) peck = true;
        const double k = x.k[(size_t)da], c = x.c[(size_t)da] / t.xs(da);
        if (Rw && k != 1) { if (absR) coord(*Rw, [&](double v) { return c + (v - c) * k; }, [&](const std::string& r) { return "[" + r + "]*" + num(k, 6) + (c * (1 - k) < 0 ? "-" : "+") + n_(std::fabs(c * (1 - k))); }); else mul(Rw, k); }
      }
      mul(cC, std::fabs(ka)); mul(cR, std::fabs(ka));
      return;
    }
    case Xform::ROTATE: {
      const int pl = x.plane ? x.plane : t.plane;
      const auto q = t.ax(pl); const size_t a = (size_t)q[0], c = (size_t)q[1];
      if (!W[a] && !W[c] && !U[a] && !U[c] && !I[a] && !I[c] && !An) return;
      if (t.single()) { why = tr("dreiesyklus: kan ikke roteres"); return; }
      if (t.cyc && (q[0] == da || q[1] == da)) { why = tr("borsyklus: boreaksen ligger i planet som roteres"); return; }
      if (arc && pl != t.plane) { why = tr("buen ligger i et annet plan"); return; }
      if (An && pl != t.plane) { why = tr("linje med vinkel (A) i et annet plan"); return; }
      for (const Word* w : {W[a], W[c], U[a], U[c], I[a], I[c], An}) if (w && !w->hasStatic()) { why = tr("koordinat med variabel eller uttrykk"); return; }
      const double cs = std::cos(x.ang * D2R), sn = std::sin(x.ang * D2R), sa = t.xs(q[0]), sb = t.xs(q[1]);
      auto two = [&](const Word* wa, const Word* wb, char La, char Lb, double va, double vb) {
        if (wa) { put(*wa, va); }
        if (wb) { put(*wb, vb); }
        if (!wa) insAfter(wb->e, std::string(spaced() ? " " : "") + La + num(va, dp()));
        if (!wb) insAfter(wa->e, std::string(spaced() ? " " : "") + Lb + num(vb, dp()));
        R.n++;
      };
      if (W[a] || W[c] || U[a] || U[c]) {
        const bool inc = !A || U[a] || U[c];
        if (inc && (W[a] || W[c]) && t.la) { why = tr("blander absolutte og inkrementelle koordinater"); return; }
        if (inc) {
          const Word *wa = A ? U[a] : W[a], *wb = A ? U[c] : W[c];
          const double g = An ? gap : 0;  // aksen som mangler, følger av vinkelen
          double da_ = wa ? val(*wa) / sa : g, db = wb ? val(*wb) / sb : g;
          if (isNil(da_) || isNil(db)) { why = tr("linje med vinkel (A): endepunktet er ikke kjent her"); return; }
          two(wa, wb, A ? "UVW"[a] : AXES[a], A ? "UVW"[c] : AXES[c], carry(a, (da_ * cs - db * sn) * sa), carry(c, (da_ * sn + db * cs) * sb));
        } else {
          if (isNil(p1[a]) || isNil(p1[c])) { why = std::string(tr("posisjonen i ")) + AXES[isNil(p1[a]) ? a : c] + tr(" er ikke kjent her. Ta med begge aksene i blokken."); return; }
          double u = (p1[a] - x.c[a]) / sa, v = (p1[c] - x.c[c]) / sb;
          two(W[a], W[c], AXES[a], AXES[c], x.c[a] + (u * cs - v * sn) * sa, x.c[c] + (u * sn + v * cs) * sb);
        }
      }
      if (An && isNil(gap)) { put(*An, turnA(val(*An) + x.ang)); R.n++; } else if (An) cut(*An);  // endepunktet har nå begge aksene
      if (!half(cs, sn, 1) && (I[a] || I[c])) {
        double u = I[a] ? val(*I[a]) : 0, v = I[c] ? val(*I[c]) : 0;
        two(I[a], I[c], "IJK"[a], "IJK"[c], u * cs - v * sn, u * sn + v * cs);
      }
      return;
    }
    case Xform::TO_R: case Xform::TO_IJK: {
      if (!arc) return;
      const size_t a = pa, c = pc;
      const bool ijk = I[a] || I[c];
      if (x.kind == Xform::TO_R ? !ijk : !Rw || (ijk && !byR)) return;
      for (const Word* w : {I[a], I[c], Rw}) if (w && !w->hasStatic()) { why = tr("bue med variabel eller uttrykk"); return; }
      const double dx = adx, dy = ady, D = std::hypot(dx, dy);
      if (isNil(D)) { why = tr("startpunktet for buen er ikke kjent"); return; }
      if (D < 1e-6) { why = tr("hel sirkel kan ikke skrives med R"); return; }
      if (x.kind == Xform::TO_R && Rw) { cutIJK(); R.n++; return; }  // R gjelder alt
      if (x.kind == Xform::TO_R) {
        const double ci = I[a] ? val(*I[a]) : 0, cj = I[c] ? val(*I[c]) : 0, r = std::hypot(ci, cj);
        double w = std::atan2(dy - cj, dx - ci) - std::atan2(-cj, -ci);
        if (mot == 2) w = -w;
        while (w < 1e-9) w += 2 * PI;
        while (w > 2 * PI) w -= 2 * PI;
        // nær en halvsirkel flytter avrundingen av R senteret mye, eller gjør R for liten
        const double q = written(w > PI + 1e-6 ? -r : r);
        double u, v;
        const bool ok = centre(dx, dy, q, mot == 2, u, v);
        const auto m0 = arcMid(dx, dy, ci, cj, mot == 2), m1 = arcMid(dx, dy, u, v, mot == 2);
        if (!ok || std::hypot(m0[0] - m1[0], m0[1] - m1[1]) > (t.inch ? 2e-4 : 5e-3)) { why = tr("buen er nær en halvsirkel og kan ikke skrives nøyaktig med R"); return; }
        const Word* first = I[a] && (!I[c] || I[a]->s < I[c]->s) ? I[a] : I[c];
        put(*first, "R" + num(q, dp()));
        for (int i = 0; i < 3; i++) if (I[i] && I[i] != first) cut(*I[i]);
        R.n++;
      } else {
        const double r = val(*Rw);
        if (r * r - D * D / 4 < -0.05 * std::fabs(r)) { why = tr("radien er mindre enn halve avstanden mellom punktene"); return; }
        double u, v;
        centre(dx, dy, r, mot == 2, u, v);
        put(*Rw, std::string(1, "IJK"[a]) + num(u, dp()) + (spaced() ? " " : "") + "IJK"[c] + num(v, dp()));
        cutIJK();
        R.n++;
      }
      return;
    }
    case Xform::TO_INC: case Xform::TO_ABS: {
      const bool inc = x.kind == Xform::TO_INC;
      for (int i = 0; i < 6; i++) {
        if (i == 3 && An) continue;  // A er vinkelen til linjen, ikke en akse
        const Word* w = i < 3 ? (t.la && !inc ? U[i] : W[i]) : t.la ? nullptr : find(b, AXES[i]);
        if (!w || (!t.la && abs != inc)) continue;
        if (t.cyc) { why = tr("borsyklus: R og dybde regnes annerledes i G91"); return; }
        const double v = inc ? written(p1[(size_t)i]) - written(p0[(size_t)i]) : p1[(size_t)i];
        if (!w->hasStatic()) { why = tr("koordinat med variabel eller uttrykk"); return; }
        if (isNil(v)) { why = std::string(tr("posisjonen i ")) + AXES[i] + tr(" er ikke kjent her"); return; }
        double q = v;
        const bool roll = i == 5 && !t.g12 && !t.cyl;  // i G12.1 og G7.1 er C en lengde, og går den veien som er skrevet
        if (roll && !inc && (val(*w) > 180 || val(*w) <= -180)) { why = tr("C går en halv omdreining eller mer, og i G90 går den korteste vei"); return; }
        if (roll && inc) { q = std::fmod(std::fmod(v, 360) + 540, 360) - 180; if (q == -180) q = 180; }  // korteste vei rundt
        put(*w, std::string(1, t.la ? (inc ? "UVW"[i] : AXES[i]) : AXES[i]) + num(q, dp()));
        R.n++;
      }
      return;
    }
  }
}

}  // namespace

XformRes xform(const std::vector<std::string>& ls, int from, int to, const Xform& x) {
  from = std::max(0, from); to = std::min((int)ls.size(), to);
  const IndexP ix = indexLines(ls);
  Job J(x, ix, from, to);
  J.R.lines = ls;
  if (machineDef(x.ctl).osp) {  // H, L, D, I og K betyr noe annet der
    J.R.ok = false; J.R.skipped.push_back({from, tr("koden kan ikke regnes om for Okuma OSP")});
    return std::move(J.R);
  }
  if (x.kind == Xform::SCALE && !(std::min({x.k[0], x.k[1], x.k[2]}) > 0)) {  // en negativ faktor speiler, men bytter ikke G2/G3 og G41/G42
    J.R.ok = false; J.R.skipped.push_back({from, tr("faktoren må være større enn 0")});
    return std::move(J.R);
  }
  // Nye tall får like mange desimaler som koden har
  auto decimals = [](const std::string& s, size_t a = 0, size_t b = std::string::npos) { const size_t p = s.find('.', a); int n = 0; if (p < b) for (size_t k = p + 1; k < s.size() && isDig(s[k]); k++) n++; return n; };
  for (int i = 0; i < to; i++) for (auto& w : ix->bl[(size_t)i]->st.words) if (w.dec && !w.dyn && std::strchr("XYZUVWABCIJKR", w.L)) J.dec = std::max(J.dec, decimals(ls[(size_t)i], (size_t)w.s, (size_t)w.e));
  if (x.kind == Xform::MOVE) for (double d : x.d) J.dec = std::max(J.dec, decimals(fmt(d, 6)));
  if (x.kind == Xform::MIRROR) J.dec = std::max(J.dec, decimals(fmt(2 * x.c[(size_t)x.axis], 6)));
  bool scout = ix->progs.size() > 1;  // kall og konturer må finnes først
  for (auto& b : ix->bl) if (b->hasM(98)) scout = true;
  for (auto& b : ix->bl) for (int g : b->G) if ((g >= 700 && g <= 730) || (g >= 2700 && g <= 2730)) scout = true;
  if (x.kind != Xform::SWAP && x.kind != Xform::REMOVE) J.jump = ops::jumpTargets(*ix);
  if (x.kind != Xform::SWAP && x.kind != Xform::REMOVE && scout) {
    Job A = J;
    for (int i = 0; i < (int)ls.size(); i++) { A.line = ls[(size_t)i]; A.step(*ix->bl[(size_t)i], i, false); }
    J.start = std::move(A.start); J.cont = std::move(A.cont); J.call = std::move(A.call);
  }
  const bool mode = J.conv() && !J.t.la;
  const int want = x.kind == Xform::TO_INC ? 91 : 90;
  bool first = true;  // G90/G91 er ikke skrevet i utvalget ennå
  int last = to;      // linjen etter den siste bevegelsen
  for (int i = 0; i < to; i++) {
    const Block& b = *ix->bl[(size_t)i];
    J.line = ls[(size_t)i];
    if (i == from) { J.preArc = J.t.mot == 2 || J.t.mot == 3; J.preComp = J.t.comp != 40; J.preCyc = J.t.single(); }
    const bool in = i >= from;
    J.step(b, i, in);
    if (!in) continue;
    // G-koder som må byttes
    if (x.kind == Xform::MIRROR && J.why.empty()) {
      const auto ax = J.t.ax(J.t.plane);
      if (x.axis == ax[0] || x.axis == ax[1]) {
        for (auto& w : b.st.words) if (w.L == 'G' && !w.comma && w.hasStatic()) {
          int g = g10(w.v), n = g == 20 ? 3 : g == 30 ? 2 : g == 410 ? 42 : g == 420 ? 41 : 0;
          if ((g > 410 && g < 416) || (g > 420 && g < 426)) { J.put(w, "G" + fmt((g < 420 ? g + 10 : g - 10) / 10.0)); J.R.n++; }  // G41.2: fem akser, G41.1: normalstyring
          if (n) { J.put(w, "G" + std::string(J.line.substr((size_t)w.s, (size_t)(w.e - w.s)).find("G0") == 0 || J.line.substr((size_t)w.s, 2) == "g0" ? "0" : "") + std::to_string(n)); J.R.n++; }
        }
        if (J.preArc && J.arc) {
          int s = b.st.words.empty() ? 0 : b.st.words.front().s;
          J.insAfter(s, std::string("G") + (J.t.mot == 2 ? "3" : "2") + (J.spaced() ? " " : ""));
          J.preArc = false; J.R.n++;
        }
        if (J.preComp && J.moved) J.R.warn = true;
      }
    }
    if (mode && J.why.empty()) {
      bool g = false;
      for (auto& w : b.st.words) if (w.L == 'G' && !w.comma && w.hasStatic() && (g10(w.v) == 900 || g10(w.v) == 910)) { J.put(w, "G" + std::to_string(want)); g = true; }
      const bool ins = first && !g && J.moved && J.swaps();
      if (ins) J.insAfter(b.st.words.front().s, "G" + std::to_string(want) + (J.spaced() ? " " : ""));
      if ((g || ins) && b.skip) J.why = tr("linjen kan bli hoppet over med /, og da blir G90/G91 feil");
      if (g || ins) first = false;
      if (g || J.moved) last = i + 1;
    }
    if (!J.why.empty()) { J.R.skipped.push_back({i, J.why}); continue; }
    if (J.ed.empty()) continue;
    std::stable_sort(J.ed.begin(), J.ed.end(), [](const Edit& a, const Edit& c) { return a.s != c.s ? a.s < c.s : a.e < c.e; });
    std::string o; int k = 0;
    for (auto& e : J.ed) { if (e.s < k) { if (e.t.empty()) k = std::max(k, e.e); continue; } o += J.line.substr((size_t)k, (size_t)(e.s - k)) + e.t; k = std::max(e.e, e.s); }
    o += J.line.substr(std::min(J.line.size(), (size_t)k));
    if (J.line.back() != ' ') o = trimEnd(o);
    J.R.lines[(size_t)i] = o;
  }
  // Gjelder bevegelsen i utvalget også neste linje etter det?
  const bool now = J.t.abs, comp = J.t.comp != 40 && !J.preComp && to < (int)ls.size();  // slik koden sluttet før endringen
  const auto pa = J.t.ax(J.t.plane);
  const bool turned = x.kind == Xform::MIRROR && (x.axis == pa[0] || x.axis == pa[1]), on = (mode && J.t.single()) || (turned && !J.preArc && (J.t.mot == 2 || J.t.mot == 3));
  for (int i = to, mot = J.t.mot; on && i < (int)ls.size(); i++) {
    J.step(*ix->bl[(size_t)i], i, false);
    if (!J.moved) continue;
    bool own = J.t.mot != mot || J.t.cyc;
    for (int g : ix->bl[(size_t)i]->G) if (g == mot * 10) own = true;
    if (!own) J.R.skipped.push_back({i, mode ? tr("syklusen går utenfor utvalget") : tr("G2/G3 fra utvalget gjelder også her")});
    break;
  }
  if (mode) {
    if (J.far >= last) J.R.skipped.push_back({J.far, tr("hoppet hit går forbi linjen der G90/G91 settes tilbake")});
    if (!J.R.skipped.empty() || J.R.n == 0) { J.R.lines = ls; J.R.n = 0; J.R.ok = false; return std::move(J.R); }  // halvveis omregnet kode er farlig
    // rett etter den siste bevegelsen: lenger nede kan det være et hopp inn utenfra, eller M30
    if (now != (want == 90)) { J.R.lines.insert(J.R.lines.begin() + last, now ? "G90" : "G91"); J.R.ins = last; }
  }
  if (x.kind == Xform::MIRROR && J.R.n) {
    if (turned && comp) J.R.warn = true;
    if (J.R.warn) J.R.notes.push_back(tr("G41/G42 står på der utvalget starter eller slutter. Ta med alt fra G41/G42 til G40."));
    J.R.notes.push_back(tr("G2/G3 og G41/G42 er byttet der speilingen snur retningen. C-akse og gjenger er ikke endret."));
  }
  if (J.unit == 3 && (x.kind == Xform::MOVE ? x.d[0] : x.kind <= Xform::SCALE ? x.c[0] : 0) != 0) {
    J.R.warn = true;
    J.R.notes.insert(J.R.notes.begin(), tr("X er radius noen steder og diameter andre (G10.9). Målet du skrev, brukes likt på begge."));
  }
  if (x.kind == Xform::SCALE && J.peck) J.R.notes.push_back(tr("Q i borsykluser (stikkdybden) er ikke skalert."));
  return std::move(J.R);
}

}  // namespace nc
