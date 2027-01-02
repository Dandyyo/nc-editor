// 3D-modell av emnet: se solid.h
#include "solid.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>

using namespace nc;

namespace {
constexpr double DEG = PI / 180;
}  // namespace

std::array<double, 3> toMain(const SubXf& xf, int sp, double x, double y, double z) {
  if (sp != 2 || !xf.on) return {x, y, z};
  if (xf.mirY) y = -y;
  if (xf.C != 0) { double c = std::cos(xf.C * DEG), s = std::sin(xf.C * DEG); double nx = x * c - y * s, ny = x * s + y * c; x = nx; y = ny; }
  return {x, y, z - xf.L};
}

/* ---------- Dreiing: skjærets form og sveip ---------- */
namespace {
using P2 = std::array<double, 2>;
double cross(const P2& o, const P2& a, const P2& b) { return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]); }
std::vector<P2> hull(std::vector<P2> p) {
  std::sort(p.begin(), p.end());
  p.erase(std::unique(p.begin(), p.end()), p.end());
  if (p.size() < 3) return p;
  std::vector<P2> h(2 * p.size());
  size_t k = 0;
  for (size_t i = 0; i < p.size(); i++) { while (k >= 2 && cross(h[k - 2], h[k - 1], p[i]) <= 0) k--; h[k++] = p[i]; }
  for (size_t i = p.size() - 1, t = k + 1; i > 0; i--) { while (k >= t && cross(h[k - 2], h[k - 1], p[i - 1]) <= 0) k--; h[k++] = p[i - 1]; }
  h.resize(k - 1);
  return h;
}
double normA(double a) { while (a > PI) a -= 2 * PI; while (a <= -PI) a += 2 * PI; return a; }
void circle(std::vector<P2>& o, double cz, double cr, double R, int n = 16) {
  if (R < 1e-6) { o.push_back({cz, cr}); return; }
  for (int i = 0; i < n; i++) o.push_back({cz + R * std::cos(2 * PI * i / n), cr + R * std::sin(2 * PI * i / n)});
}
// signert radius for dreiing: X med fortegn når Y er 0
double sr(double x, double y) { return std::fabs(y) < 1e-6 ? x : (x >= 0 ? 1 : -1) * std::hypot(x, y); }

// retningen på tvers av stikkstålet: utover for planstikk, mot spindelen for stikk på diameteren
static void grooveSide(double ez, double er, double& pz, double& pr) {
  pz = -er; pr = ez;
  if (std::fabs(er) > std::fabs(ez) ? pz > 0 : pr < 0) { pz = -pz; pr = -pr; }
}

// verktøyaksens andel utover i dreieplanet. Negativ B peker holderen inn mot spindelaksen.
static double axisR(const Step& s) { return std::fabs(s.v[1]) < 1e-9 ? s.v[0] : std::hypot(s.v[0], s.v[1]); }

// Første mating i operasjonen: B kan settes etter første ilgang, så det er her holderen står slik den skjærer
static const Step& cutStep(const Machine& m, const std::vector<int>& steps) { for (int i : steps) if (m.steps[i].t > 0) return m.steps[i]; return m.steps[steps.front()]; }

// Kjøringen til referansepunktet rett etter steget, med det samme verktøyet («G1 X102.» og «G28 U0 W0»). Den er også en retrett, men
// bare retningen er kjent: bort fra spindelen og delen. {±1 når Z flyttes, 1 når X flyttes}, eller {0, 0} når det ikke er noen slik
static P2 homing(const Machine& m, int i) {
  const size_t k = (size_t)i + 1;
  if (k >= m.steps.size() || !m.steps[k].ref || m.steps[k].ti != m.steps[(size_t)i].ti) return {0, 0};
  const Step& h = m.steps[k];
  const double *a = &m.pts[(size_t)h.a * 3], *b = &m.pts[(size_t)h.b * 3];
  return {std::fabs(b[2] - a[2]) > 0.01 ? (h.sp == 2 ? -1. : 1.) : 0., std::hypot(b[0] - a[0], b[1] - a[1]) > 0.01 ? 1. : 0.};
}
static bool homes(const Machine& m, int i) { const P2 d = homing(m, i); return d[0] != 0 || d[1] != 0; }

// Går ilgangen tilbake langs kuttet på mindre radius enn det som ble skåret, står skjæret inne i et hull (> 0). Utenpå: < 0
static int insideHole(const Machine& m, const std::vector<int>& steps) {
  int vote = 0;
  double za = 1e30, zb = -1e30, rl = 0, len = 0;  // matingen langs Z siden forrige ilgang: utstrekning, radius x lengde og lengde
  auto back = [&](double z0, double r0, double z1, double r1) {  // ilgang
    const double dz = std::fabs(z1 - z0), L = std::hypot(dz, r1 - r0);
    if (len > 0 && dz > 0.9 * L && std::min(zb, std::max(z0, z1)) - std::max(za, std::min(z0, z1)) > 0.5 * (zb - za)) {
      const double off = (r0 + r1) / 2 - rl / len;
      if (std::fabs(off) > 0.05) vote += off < 0 ? 1 : -1;
    }
    za = 1e30; zb = -1e30; rl = len = 0;
  };
  for (int i : steps) {
    const Step& s = m.steps[i];
    const double *a = &m.pts[(size_t)s.a * 3], *b = &m.pts[(size_t)s.b * 3], z0 = a[2], z1 = b[2], r0 = std::fabs(sr(a[0], a[1])), r1 = std::fabs(sr(b[0], b[1]));
    if (s.t == 0) { back(z0, r0, z1, r1); continue; }
    const double dz = std::fabs(z1 - z0), L = std::hypot(dz, r1 - r0);
    if (dz > 0.5 * L) { za = std::min({za, z0, z1}); zb = std::max({zb, z0, z1}); rl += L * (r0 + r1) / 2; len += L; }
    if (const P2 d = homing(m, i); d[0] != 0 && d[1] == 0) back(z1, r1, z1 + 1000 * d[0], r1);  // «G28 W0»
  }
  return vote;
}

TurnShape makeTurnShape(const ToolDef& d, const Machine& m, const std::vector<int>& steps, bool inner = false) {
  const auto& P = m.pts;
  // 1. retning fra skjæret mot holderen: snittet av retningene verktøyet trekker seg tilbake i
  double bz = 0, br = 0, zRef = 1e30;
  for (size_t q = 0; q < steps.size(); q++) {
    const Step& s = m.steps[steps[q]];
    if (s.t > 0) { const P2 d = homing(m, steps[q]); const double l = std::max(1.0, std::hypot(d[0], d[1])); bz += d[0] / l; br += d[1] / l; }
    if (s.t != 0 || s.ref) continue;
    double z0 = P[s.a * 3 + 2], r0 = sr(P[s.a * 3], P[s.a * 3 + 1]), z1 = P[s.b * 3 + 2], r1 = sr(P[s.b * 3], P[s.b * 3 + 1]);
    if (const int i = steps[q]; i == 0 || m.steps[i - 1].ref || m.steps[i - 1].sp != s.sp) zRef = s.sp == 2 ? z0 : 1e30;
    if (std::fabs(z0 - zRef) > 1e-6) zRef = 1e30;
    double dzv = z1 - z0, drv = std::fabs(r1) - std::fabs(r0), L = std::hypot(dzv, drv);
    if (zRef < 1e29) dzv = -dzv;  // på andre spindel ligger tallet for referansepunktet på feil side av delen
    if (L < 0.01) continue;
    bool afterFeed = q > 0 && m.steps[steps[q - 1]].t > 0 && !homes(m, steps[q - 1]), beforeFeed = q + 1 < steps.size() && m.steps[steps[q + 1]].t > 0;
    if (afterFeed) { bz += dzv / L; br += drv / L; }
    if (beforeFeed) { bz -= 0.5 * dzv / L; br -= 0.5 * drv / L; }
  }
  const Step& s0 = cutStep(m, steps);
  int sp = s0.sp;
  // mating inn til og ut fra konturen peker også mot holderen, f.eks. X16 -> X14 før retrett i en boring
  double fr = 0, fl = 0, r0a = -1;
  for (size_t q = 0; q < steps.size(); q++) {
    const Step& s = m.steps[steps[q]];
    if (s.ref) continue;
    double z0 = P[s.a * 3 + 2], r0 = std::fabs(sr(P[s.a * 3], P[s.a * 3 + 1])), z1 = P[s.b * 3 + 2], r1 = std::fabs(sr(P[s.b * 3], P[s.b * 3 + 1]));
    if (s.t == 0) continue;
    double Lm = std::hypot(z1 - z0, r1 - r0);
    if (Lm < 0.01) continue;
    if (r0a < 0) r0a = r0;  // radius der første mating starter
    fr += Lm * (r0 + r1) / 2; fl += Lm;
    bool first = q > 0 && m.steps[steps[q - 1]].t == 0 && !m.steps[steps[q - 1]].ref, last = homes(m, steps[q]) || (q + 1 < steps.size() && m.steps[steps[q + 1]].t == 0);
    if (first == last) continue;
    double w = last ? 0.3 : -0.3;
    bz += w * (z1 - z0) / Lm; br += w * (r1 - r0) / Lm;
  }
  if (fl > 0 && r0a >= 0 && std::fabs(r0a - fr / fl) > 0.2) br += r0a > fr / fl ? 0.3 : -0.3;
  // Stikkstål går rett inn og samme vei ut, og mater ofte ut også. Da sier ilgangen etterpå ingenting: den går videre til neste sted
  if (d.kind == ToolDef::GROOVE) for (size_t q = 0; q < steps.size(); q++) {
    const Step& s = m.steps[steps[q]];
    if (s.t == 0 || s.ref) continue;
    auto dir = [&](const Step& x) {
      P2 w{P[x.b * 3 + 2] - P[x.a * 3 + 2], std::fabs(sr(P[x.b * 3], P[x.b * 3 + 1])) - std::fabs(sr(P[x.a * 3], P[x.a * 3 + 1]))};
      const double l = std::hypot(w[0], w[1]);
      return l < 0.01 ? P2{0, 0} : P2{w[0] / l, w[1] / l};
    };
    const P2 u = dir(s), n = q + 1 < steps.size() && !m.steps[steps[q + 1]].ref ? dir(m.steps[steps[q + 1]]) : P2{0, 0};
    if (u[0] * n[0] + u[1] * n[1] < -0.99) {  // ikke fram og tilbake langs bunnen etter innstikket: det er dreiing med siden av platen
      bool side = false;
      for (size_t j = q; j-- > 0 && m.steps[steps[j]].t > 0 && !side;) {
        const P2 p = dir(m.steps[steps[j]]);
        side = p[0] * p[0] + p[1] * p[1] > 0.5 && std::fabs(u[0] * p[0] + u[1] * p[1]) < 0.5;
      }
      if (!side) { bz += 2 * n[0]; br += 2 * n[1]; }
    }
    const bool first = q > 0 && m.steps[steps[q - 1]].t == 0 && !m.steps[steps[q - 1]].ref, last = q + 1 < steps.size() && m.steps[steps[q + 1]].t == 0;
    if (first != last && std::max(std::fabs(u[0]), std::fabs(u[1])) > 0.99) { const double w = last ? 0.6 : -0.6; bz += w * u[0]; br += w * u[1]; }
  }
  if ((d.kind == ToolDef::TURN || d.kind == ToolDef::UNKNOWN) && br > -0.3 && (inner || insideHole(m, steps) > 0)) {
    const double w = std::max(std::fabs(bz), 0.3);
    bz = bz < 0 ? -w : w; br = -w;
  }
  if (std::hypot(bz, br) < 0.2) {
    if (s0.hasV) { bz = s0.v[2]; br = axisR(s0); }
    else { bz = sp == 2 ? -1 : 1; br = 1; }
  }
  double beta = std::atan2(br, bz);
  const bool narrow = d.kind == ToolDef::GROOVE || d.kind == ToolDef::THREAD;
  // grunnholderens akse. Uten B-akse: langs spindelen når skjæret trekkes inn mot midten, ellers på tvers
  const double base = s0.hasV ? std::atan2(axisR(s0), s0.v[2]) : std::sin(beta) < -0.05 ? (std::cos(beta) >= 0 ? 0 : PI) : PI / 2;
  // hvor godt en retning passer med inn- og utkjøringene, og for gjenger: på tvers av gjengen
  auto fits = [&](double t) {
    double sum = 0;
    for (size_t q = 0; q < steps.size(); q++) {
      const Step& s = m.steps[steps[q]];
      if (s.ref) continue;
      const double dzv = P[s.b * 3 + 2] - P[s.a * 3 + 2], drv = std::fabs(sr(P[s.b * 3], P[s.b * 3 + 1])) - std::fabs(sr(P[s.a * 3], P[s.a * 3 + 1])), L = std::hypot(dzv, drv);
      if (L < 0.01) continue;
      const double c = (std::cos(t) * dzv + std::sin(t) * drv) / L;
      if (s.t == 4) { sum += std::fabs(dzv) >= std::fabs(drv) ? 4 * std::fabs(std::sin(t)) : 4 * std::fabs(std::cos(t)); continue; }
      const bool afterRapid = q > 0 && m.steps[steps[q - 1]].t == 0, afterFeed = q > 0 && m.steps[steps[q - 1]].t > 0, beforeFeed = q + 1 < steps.size() && m.steps[steps[q + 1]].t > 0;
      if (s.t == 0) { if (afterFeed) sum += std::pow(std::max(0.0, c), 8); if (beforeFeed) sum += 0.5 * std::pow(std::max(0.0, -c), 8); }
      else if (afterRapid) sum += std::pow(std::max(0.0, -c), 8);
    }
    return sum + 0.01 * std::cos(t - beta);
  };
  if (narrow && d.sa >= 0) {
    const double p = normA(base + d.sa * DEG), n = normA(base - d.sa * DEG);
    beta = d.saSide == 1 ? p : d.saSide == 2 ? n : fits(p) >= fits(n) ? p : n;
  } else if (narrow) {  // står langs eller på tvers av verktøyaksen
    const double b0 = s0.hasV ? base : 0, raw = beta;
    beta = normA(b0 + std::round(normA(raw - b0) / (PI / 2)) * PI / 2);
    // Holderen står på skrå, f.eks. B45: skjæret kan være vridd i holderen så det står rett på emnet. Bevegelsene avgjør.
    if (std::fabs(b0 - std::round(b0 / (PI / 2)) * PI / 2) > 15 * DEG) {
      double best = -1e30;
      for (double o : {b0, 0.0}) for (int k = 0; k < 4; k++) { const double t = normA(o + k * PI / 2), f = fits(t); if (f > best + 0.05) { best = f; beta = t; } }
    }
  }
  if (narrow) { bz = std::cos(beta); br = std::sin(beta); }
  double R = std::max(0.02, d.R);
  TurnShape sh;
  sh.beta = sh.dir = beta; sh.base = base; sh.tool = s0.ti;
  // på aksen: bor
  bool axial = true;
  for (int si : steps) { const Step& s = m.steps[si]; if (s.t == 0) continue; for (int k = s.a; k <= s.b; k++) if (std::fabs(P[k * 3]) > 0.05 || std::fabs(P[k * 3 + 1]) > 0.05) { axial = false; break; } if (!axial) break; }
  if (d.round() || (axial && d.kind == ToolDef::UNKNOWN)) {
    double ez = bz >= 0 ? 1 : -1;
    ToolProfile tp = toolProfile(d);
    std::vector<P2> pts;
    if (tp.ball) circle(pts, ez * tp.ballA, 0, tp.ballR, 24);
    double Lx = std::max(tp.len, 12.0);  // boret fjerner også det som ligger bak skjæret
    for (auto& g : tp.cut) for (double sgn : {1.0, -1.0}) { pts.push_back({ez * g.a0, sgn * g.r0}); pts.push_back({ez * g.a1, sgn * g.r1}); }
    if (d.kind == ToolDef::DRILL) for (double sgn : {1.0, -1.0}) pts.push_back({ez * Lx, sgn * tp.R});
    sh.poly = hull(pts);
    return sh;
  }
  const double L = d.lc > 0 ? d.lc : 12;
  if (d.kind == ToolDef::GROOVE) {
    // bredde: største avstand mellom nabostikk, minst 2 x radius
    double w = d.w;
    if (w <= 0) {
      std::vector<double> off;
      double ez = std::cos(beta), er = std::sin(beta);
      for (int si : steps) {
        const Step& s = m.steps[si];
        if (s.t == 0) continue;
        double z0 = P[s.a * 3 + 2], r0 = std::fabs(sr(P[s.a * 3], P[s.a * 3 + 1])), z1 = P[s.b * 3 + 2], r1 = std::fabs(sr(P[s.b * 3], P[s.b * 3 + 1]));
        double dzv = z1 - z0, drv = r1 - r0, Lm = std::hypot(dzv, drv);
        if (Lm < 0.5 || std::fabs(dzv * er - drv * ez) / Lm > 0.15) continue;  // ikke et stikk langs holderen
        off.push_back(-z0 * er + r0 * ez);
      }
      std::sort(off.begin(), off.end());
      // sidesteget mellom stikk er vanligvis 70–85 % av bredden
      double mx = 0;
      for (size_t i = 1; i < off.size(); i++) { double g = off[i] - off[i - 1]; if (g > 0.05 && g < 8) mx = std::max(mx, g); }
      w = std::max(2 * R, std::min(8.0, mx * 1.25));
      if (mx <= 0) w = std::max(2 * R, std::max(3.0, 4 * R));
    }
    sh.w = w;
    double ez = std::cos(beta), er = std::sin(beta), pz, pr;
    grooveSide(ez, er, pz, pr);
    double hw = w / 2;
    if (R > hw) R = hw;
    // programmert punkt: midt på, venstre/ytre eller høyre/indre hjørne
    double off = d.ref == 1 ? -hw : d.ref == 2 ? hw : 0;
    std::vector<P2> pts;
    double cz = ez * R + pz * off, cr = er * R + pr * off;
    sh.cz = cz; sh.cr = cr;
    // G41/G42 regnes fra neseradien i hjørnet stålet er målt i, ikke fra midten av platen
    const double tip = d.ref == 1 ? -R : d.ref == 2 ? R : 0;
    sh.tz = ez * R + pz * tip; sh.tr = er * R + pr * tip;
    circle(pts, cz + pz * (hw - R), cr + pr * (hw - R), R);
    circle(pts, cz - pz * (hw - R), cr - pr * (hw - R), R);
    pts.push_back({ez * L + pz * (off + hw), er * L + pr * (off + hw)});
    pts.push_back({ez * L + pz * (off - hw), er * L + pr * (off - hw)});
    sh.poly = hull(pts);
    // I ilgang prøves platen litt krympet. Er hjørnet ukjent, må alle tre plasseringene treffe, og er bredden anslått, regnes den smaleste.
    const double wk = d.w > 0 && d.inferred != 1 ? w : std::max(2 * R, 1.0), h1 = wk / 2 - 0.15;
    const bool sure = d.inferred || (d.src == 2 && d.w > 0);
    for (int ref = 0; ref < 3; ref++) if (!sure || ref == d.ref) {
      const double o = ref == 1 ? -wk / 2 : ref == 2 ? wk / 2 : 0;
      std::vector<P2> q;
      for (double a : {0.1, L}) for (double u : {o - h1, o + h1}) q.push_back({ez * a + pz * u, er * a + pr * u});
      sh.rap.push_back(hull(std::move(q)));
    }
    return sh;
  }
  double ang = std::max(10.0, std::min(170.0, d.ang)) * DEG;
  // 2. banens retninger: mm mating per grad (linjens vinkel, 0–180°). Inn- og utkjøring teller nesten ikke.
  double hist[180] = {};
  // En kort, skrå bit mot holderen rett før ilgang, eller fra den rett etter, er retrett eller innkjøring (G71 R0.5, «U2. W1.»)
  // og ikke kontur. Den kommer igjen for hvert kutt, så summen ville ha snudd platen inn i den ferdige delen.
  const double cb = std::cos(beta), sb = std::sin(beta);
  auto leadMove = [&](size_t q) {
    const bool in = q > 0 && m.steps[steps[q - 1]].t == 0, out = q + 1 < steps.size() && m.steps[steps[q + 1]].t == 0;
    if (in == out) return false;
    const Step& s = m.steps[steps[q]];
    double dz = P[s.b * 3 + 2] - P[s.a * 3 + 2], dr = std::fabs(sr(P[s.b * 3], P[s.b * 3 + 1])) - std::fabs(sr(P[s.a * 3], P[s.a * 3 + 1]));
    const double l = std::hypot(dz, dr);
    if (in) { dz = -dz; dr = -dr; }
    return l < 5 && std::min(std::fabs(dz), std::fabs(dr)) > 0.1 * l && dz * cb >= 0 && dr * sb >= 0 && dz * cb + dr * sb > 0.3 * l;
  };
  for (size_t q = 0; q < steps.size(); q++) {
    const Step& s = m.steps[steps[q]];
    if (s.t == 0 || s.t == 4 || s.ref) continue;
    bool edge = q == 0 || q + 1 == steps.size() || m.steps[steps[q - 1]].t == 0 || m.steps[steps[q + 1]].t == 0;
    if (leadMove(q)) continue;
    for (int k = s.a; k < s.b; k++) {
      double dzv = P[(k + 1) * 3 + 2] - P[k * 3 + 2];
      double drv = std::fabs(sr(P[(k + 1) * 3], P[(k + 1) * 3 + 1])) - std::fabs(sr(P[k * 3], P[k * 3 + 1]));
      double Lm = std::hypot(dzv, drv);
      if (!(Lm > 0.004)) continue;
      double t = std::atan2(drv, dzv) / DEG;
      int i = ((int)std::lround(t) % 180 + 180) % 180;
      hist[i] += (edge ? 0.02 : 1) * Lm;
    }
  }
  // lengden av banen som ligger inne i en plate med midtlinje c (grader)
  double half = ang / DEG / 2;
  auto gouge = [&](double c) {
    double g = 0;
    for (int i = (int)std::ceil(c - half + 0.6); i <= (int)std::floor(c + half - 0.6); i++) g += hist[((i % 180) + 180) % 180];
    return g;
  };
  // Der et rett kutt slutter med ilgang, kan det stå igjen en vegg. Da må hele platen ligge bak spissen i materetningen (κ 90° eller mer),
  // ellers blir veggen skåret på skrå. Går kuttene begge veier, sier de ingenting. Mating mot den frie enden og mot holderen kan være retrett.
  bool wall[2][2] = {};  // [Z, X][negativ, positiv retning]
  const bool hole = sb < -0.05;  // borestål
  for (size_t q = 0; q < steps.size(); q++) {
    const Step& s = m.steps[steps[q]];
    if (s.t != 1 || (q + 1 < steps.size() && m.steps[steps[q + 1]].t != 0 && !leadMove(q + 1))) continue;
    const double r1 = std::fabs(sr(P[s.b * 3], P[s.b * 3 + 1])), dz = P[s.b * 3 + 2] - P[s.a * 3 + 2], dr = r1 - std::fabs(sr(P[s.a * 3], P[s.a * 3 + 1]));
    if (std::fabs(dz) > 0.5 && std::fabs(dr) < 0.02 * std::fabs(dz) && (dz > 0 == (sp == 2) || dz * cb < 0.17 * std::fabs(dz))) wall[0][dz > 0] = true;
    if (std::fabs(dr) > 0.5 && std::fabs(dz) < 0.02 * std::fabs(dr) && r1 > 1 && dr > 0 == hole) wall[1][dr > 0] = true;
  }
  const int tz = wall[0][1] - wall[0][0], tr = wall[1][1] - wall[1][0];
  // Siden godset ligger på: 1 når det dreies utenpå, -1 innvendig og 0 når programmet ikke viser det. Ilgangen rett etter et kutt på langs går bort fra godset
  int side = inner ? -1 : 0;
  if (!side) { const int v = insideHole(m, steps); side = v > 0 ? -1 : v < 0 ? 1 : 0; }
  if (!side) {
    bool to[2] = {};
    for (size_t q = 1; q < steps.size(); q++) {
      const Step &s = m.steps[steps[q]], &f = m.steps[steps[q - 1]];
      if (s.t != 0 || s.ref || f.t == 0) continue;
      auto r = [&](int k) { return std::fabs(sr(P[k * 3], P[k * 3 + 1])); };
      const double dr = r(s.b) - r(s.a), l = std::hypot(P[s.b * 3 + 2] - P[s.a * 3 + 2], dr);
      if (std::fabs(r(f.b) - r(f.a)) < 0.02 * std::fabs(P[f.b * 3 + 2] - P[f.a * 3 + 2]) && std::fabs(dr) > 0.05 * l) to[dr > 0] = true;
    }
    if (to[0] != to[1]) side = to[1] ? 1 : -1;
  }
  // mm mating langs Z og på skrå der hele platen ligger på feil side av banen, inne i godset. gouge() kjenner bare vinkelen, ikke siden.
  // En brattere linje enn 55° kan like gjerne være bunnen i et hull eller en endeflate, og der er godset på en annen side
  auto buried = [&](double c) {
    double g = 0;
    if (side) for (int i = -55; i <= 55; i++) if (const double h = hist[(i + 180) % 180]) if (std::sin((c - i) * DEG) * side < 1e-9 - std::sin((half - 0.6) * DEG)) g += h;
    return g;
  };
  auto shy = [&](double c) {  // legges til mm skåret i konturen: nok til å velge mellom stillinger som ellers er like gode
    const double a0 = (c - half) * DEG, a1 = (c + half) * DEG;
    auto over = [](double v) { return v > 0.012 ? 0.1 * (1 + v) : 0; };  // v: hvor langt forbi veggen platen heller
    return buried(c) + over(std::max(tz * std::cos(a0), tz * std::cos(a1))) + over(std::max(tr * std::sin(a0), tr * std::sin(a1)));
  };
  sh.gouge = 0;
  double e0, a = ang, bd = beta / DEG;
  if (d.sa >= 0 && d.kind == ToolDef::TURN) {
    // skjæret er fast i holderen. Er siden ikke oppgitt, velges den som går klar av konturen
    const double p = normA(base + d.sa * DEG), n = normA(base - d.sa * DEG);
    auto cost = [&](double t) { return (d.shape == 'R' ? 0 : gouge(t / DEG) + shy(t / DEG)) + 0.0005 * std::fabs(normA(t - beta)) / DEG; };
    const double t = d.saSide == 1 ? p : d.saSide == 2 ? n : cost(p) <= cost(n) ? p : n;
    if (d.shape != 'R') { sh.gouge = gouge(t / DEG); const double c = std::atan2(std::fabs(std::sin(t)), std::fabs(std::cos(t))) / DEG; sh.kr = (d.face ? 90 + c : 180 - c) - half; }
    beta = sh.beta = t;
    e0 = -a / 2;
  } else if (d.kr > 0 && d.shape != 'R') {
    // innstillingsvinkelen måles fra materetningen mot spindelen; skjærkanten ligger da i 180° - κ
    double sz = tz ? -tz : bz >= 0 ? 1 : -1, srr = br >= 0 ? 1 : -1;
    double lead = PI - d.kr * DEG, back = lead - ang;
    if (d.face) { lead = PI / 2 - lead; back = PI / 2 - back; }  // planing: det samme, målt fra matingen mot senter
    auto mir = [&](double t) { return std::atan2(srr * std::sin(t), sz * std::cos(t)); };
    double t0 = normA(mir(lead) - beta), t1 = normA(mir(back) - beta);
    if (normA(t1 - t0) < 0) std::swap(t0, t1);
    e0 = t0;
    sh.gouge = gouge(bd + e0 / DEG + half);
  } else if (d.shape == 'R') e0 = -a / 2;
  else if (d.kind == ToolDef::THREAD) { e0 = -a / 2; sh.gouge = gouge(bd); }  // gjengeskjæret står rett i retningen, også når en matebevegelse går langs en flanke
  else {
    // stillingen nærmest beta der platen går klar av hele konturen
    double best = 1e30, bo = 0;
    for (int k = 0; k <= 170; k++) for (int sg : {1, -1}) {
      double o = sg * k * 0.5, c = gouge(bd + o) + shy(bd + o) + k * 0.0005;
      if (c < best) { best = c; bo = o; }
    }
    sh.gouge = gouge(bd + bo);
    // midt i det frie området, så begge kanter får klaring
    double l = bo, h = bo;
    const double lim = sh.gouge + shy(bd + bo) + 1e-6;
    while (l > bo - 40 && gouge(bd + l - 0.5) + shy(bd + l - 0.5) <= lim) l -= 0.5;
    while (h < bo + 40 && gouge(bd + h + 0.5) + shy(bd + h + 0.5) <= lim) h += 0.5;
    if (h - l < 60) bo = std::fabs(bo) < 1e-9 ? std::max(l + std::min(5.0, (h - l) / 2), std::min(h - std::min(5.0, (h - l) / 2), 0.0)) : bo + (bo > 0 ? std::min(5.0, (h - bo) / 2) : -std::min(5.0, (bo - l) / 2));
    e0 = bo * DEG - a / 2;
  }
  sh.dir = normA(beta + e0 + a / 2);
  sh.poly = insertPoly(d, beta, e0, a, sh.cz, sh.cr, &sh.tz, &sh.tr);
  return sh;
}

/* ---------- Holderen bak dreieplaten ---------- */
// Mål etter ISO 5608 (PCLNR 2525M12: skaft 25 x 25, spissen 32 fra baksiden, hode 33–39) og
// borestenger (A25R-SCLCR 09: Ø25, spissen 17 fra midten, minste hull Ø32).
// den delen av en konveks mangekant der n·p >= c
static std::vector<P2> keep(const std::vector<P2>& p, const P2& n, double c) {
  std::vector<P2> o;
  for (size_t i = 0; i < p.size(); i++) {
    const P2 &a = p[i], &b = p[(i + 1) % p.size()];
    const double u = a[0] * n[0] + a[1] * n[1] - c, w = b[0] * n[0] + b[1] * n[1] - c;
    if (u >= 0) o.push_back(a);
    if ((u > 0) != (w > 0) && std::fabs(u - w) > 1e-12) { const double t = u / (u - w); o.push_back({a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t}); }
  }
  return o;
}
void addHolder(TurnShape& sh, const ToolDef& d, const Step& s0, double rmin, double depth) {
  if (sh.poly.size() < 3 || d.round()) return;
  double cz = 0, cr = 0;
  for (auto& p : sh.poly) { cz += p[0]; cr += p[1]; }
  cz /= (double)sh.poly.size(); cr /= (double)sh.poly.size();
  double az = 0, ar = 1;  // retningen skaftet peker
  if (d.sa >= 0) { az = std::cos(sh.base); ar = std::sin(sh.base); }
  else if (s0.hasV) { az = s0.v[2]; ar = axisR(s0); double l = std::hypot(az, ar); if (l > 1e-6) { az /= l; ar /= l; } else { az = 0; ar = 1; } }
  else if (sh.beta < -0.05 || std::sin(sh.beta) < -0.05) { az = std::cos(sh.beta) >= 0 ? 1 : -1; ar = 0; }
  sh.az = az; sh.ar = ar;
  double lz = -ar, lr = az;                     // på tvers av skaftet
  double side = cz * lz + cr * lr;              // platen ligger på denne siden av spissen
  if (side < 0) { lz = -lz; lr = -lr; side = -side; }
  if (std::fabs(ar) < 0.3 && side < 0.3 && lr > 0) { lz = -lz; lr = -lr; }  // nøytralt skjær inne i et hull: stangen mot midten
  const double far = [&] { double m = 0; for (auto& p : sh.poly) m = std::max(m, p[0] * az + p[1] * ar); return m; }();
  auto pt = [&](double a, double l) { return P2{az * a + lz * l, ar * a + lr * l}; };
  // setet: platen trukket inn fra skjærkantene
  std::vector<P2> seat;
  double size = 0;
  for (auto& p : sh.poly) size = std::max(size, std::hypot(p[0] - cz, p[1] - cr));
  double k = std::max(0.5, 1 - 1.6 / std::max(2.0, size));
  for (auto& p : sh.poly) seat.push_back({cz + (p[0] - cz) * k, cr + (p[1] - cr) * k});
  sh.est = d.hd <= 0;
  const double c = std::cos(sh.dir) * az + std::sin(sh.dir) * ar;  // skjæret mot skaftet
  if (d.kind == ToolDef::GROOVE && (std::fabs(ar) < 0.3 ? std::fabs(c) > 0.17 && (d.sa >= 0 || c < 0.98) : c < 0.98)) {
    // Bladet står på skrå eller på tvers i holderen: bladet følger skjæret, og skaftet begynner bak stikkdybden.
    // Skaftet er skåret av i flukt med bladet på den siden det heller bort fra.
    const P2 u = {std::cos(sh.dir), std::sin(sh.dir)};
    P2 v = {az - c * u[0], ar - c * u[1]};
    const double s = std::hypot(v[0], v[1]);
    if (s > 0.02) { v[0] /= s; v[1] /= s; } else v = {-u[1], u[0]};
    double b = d.hd;
    if (b <= 0) { b = 25; if (u[1] < -0.3) { b = 6; for (double q : {8., 10., 12., 16., 20., 25.}) if (q <= 1.45 * rmin) b = q; } }
    const double w = sh.w > 0 ? sh.w : 3, hw = std::max(0.3, w / 2 - 0.12), dp = d.lc > 0 ? d.lc : 20, L = d.out > 0 ? d.out : std::max(6 * b, depth + 30), mid = sh.cz * v[0] + sh.cr * v[1];
    auto at = [&](double x, double y) { return P2{u[0] * x + v[0] * y, u[1] * x + v[1] * y}; };
    sh.barD = b;
    sh.hold.push_back(hull({at(1.2, mid - hw), at(1.2, mid + hw), at(dp + 1, mid + hw), at(dp + 1, mid - hw)}));
    const double off = b / 2 * (1 - 2 * std::max(0.0, c)) + hw * std::max(0.0, c);
    auto sk = [&](double x, double y) { return at(dp + c * x + s * y, mid + s * x - c * y); };  // x langs skaftet, y på tvers
    std::vector<P2> q = {sk(-3 * b, off - b / 2), sk(L, off - b / 2), sk(L, off + b / 2), sk(-3 * b, off + b / 2)};
    if (c > -0.05) q = keep(q, u, dp);
    if (s > 0.02) q = keep(q, v, mid - hw);
    sh.hold.push_back(hull(q));
    return;
  }
  if (std::fabs(ar) < 0.3) {  // langs spindelen: borestang når den går inn i et hull, ellers skaft for planing
    sh.bore = lr < 0;  // midten av stangen ligger innenfor spissen
    double D = d.hd;
    if (D <= 0) {
      D = 6;
      for (double q : {8., 10., 12., 16., 20., 25., 32., 40., 50.}) if (q <= (sh.bore ? 1.45 * rmin : 40)) D = q;
    }
    double wf = std::max(D / 2 + 0.6, 0.68 * D);
    if (d.kind == ToolDef::GROOVE) wf = D / 2 + std::max(1.0, std::min(far, 0.35 * D));
    sh.barD = D;
    double a0 = d.kind == ToolDef::GROOVE ? std::max(0.5, side * 2 + 0.5) : std::max(1.0, far * 0.35);
    double L = d.out > 0 ? d.out : std::max(depth + 8, 3.0 * D);
    P2 c = pt(a0, wf);
    sh.barZ = c[0]; sh.barR = c[1]; sh.barL = std::max(5.0, L - a0);
    std::vector<P2> head = seat;
    head.push_back(pt(a0, wf + D / 2 * 0.9)); head.push_back(pt(a0, wf - D / 2)); head.push_back(pt(a0 + D * 0.5, wf - D / 2)); head.push_back(pt(a0 + D * 0.5, wf + D / 2));
    sh.hold.push_back(hull(head));
    sh.hold.push_back(hull({pt(a0 + D * 0.5, wf - D / 2), pt(a0 + D * 0.5, wf + D / 2), pt(L, wf + D / 2), pt(L, wf - D / 2)}));
    return;
  }
  const double b = d.hd > 0 ? d.hd : 25, L = d.out > 0 ? d.out : std::max(6 * b, depth + 30);
  sh.barD = b;
  if (d.kind == ToolDef::GROOVE) {  // blad litt smalere enn skjæret, så skaftet
    double w = sh.w > 0 ? sh.w : 3, dp = d.lc > 0 ? d.lc : 20, mid = side;
    if (mid < 1e-6) mid = 0;
    double hw = std::max(0.3, w / 2 - 0.12);
    sh.hold.push_back(hull({pt(1.2, mid - hw), pt(1.2, mid + hw), pt(dp + 1, mid + hw), pt(dp + 1, mid - hw)}));
    sh.hold.push_back(hull({pt(dp, mid - hw), pt(dp, mid - hw + b), pt(dp + L, mid - hw + b), pt(dp + L, mid - hw)}));
    return;
  }
  // nøytral plate står midt på skaftet, ellers er spissen ytterst (f = 1,28 b)
  double l0 = side < 0.08 * size + 0.3 ? -b / 2 : 0.28 * b, lh = std::max(1.32 * b, far + 4);
  std::vector<P2> head = seat;
  head.push_back(pt(lh, l0)); head.push_back(pt(lh, l0 + b));
  if (l0 > 0) head.push_back(pt(std::max(far * 0.9, lh * 0.45), l0 + b)); 
  sh.hold.push_back(hull(head));
  sh.hold.push_back(hull({pt(lh - 0.5, l0), pt(lh - 0.5, l0 + b), pt(lh + L, l0 + b), pt(lh + L, l0)}));
}

/* ---------- Fra program til former som tas bort ---------- */
std::vector<P2> sweep2(const std::vector<P2>& poly, double za, double ra, double zb, double rb) {
  std::vector<P2> p;
  p.reserve(poly.size() * 2);
  for (auto& q : poly) { p.push_back({za + q[0], ra + q[1]}); p.push_back({zb + q[0], rb + q[1]}); }
  return hull(std::move(p));
}
struct MillGeo {
  std::shared_ptr<RevTool> full;             // hals, skaft og holder med oppgitte mål, for ilgang
  std::shared_ptr<RevTool> all, body, hold;  // skjærende del, hals og skaft, sylinder med holderens diameter
  std::shared_ptr<RevTool> rap;              // hele skjæret krympet litt, for ilgang
  bool ball = false, onlyBall = false, cones = false, cyl = false;
  double A = 0, R = 0, top = 0, out = 0, len = 0;
  bool est = true, known = false;
};
MillGeo millGeo(const ToolDef& d) {
  MillGeo g;
  ToolProfile p = toolProfile(d);
  g.all = std::make_shared<RevTool>();
  for (auto& c : p.cut) if (c.a1 > c.a0 + 1e-9) { g.all->seg.push_back({c.a0, c.r0, c.a1, c.r1}); if (std::fabs(c.r1 - c.r0) > 1e-9) g.cones = true; else g.cyl = true; }
  g.ball = p.ball; g.onlyBall = p.ball && g.all->seg.empty();
  g.R = p.ballR; g.A = p.ballA; g.top = p.ballTop - p.ballA;
  if (p.ball) { g.all->ball = true; g.all->R = p.ballR; g.all->A = p.ballA; g.all->top = p.ballTop; }
  if (d.kind == ToolDef::DRILL && d.tip > 0 && d.tip < 2 * d.R - 0.01) g.all->convex = false;
  g.all->done();
  g.len = p.len;
  const double tol = 0.15;
  auto shrink = [&](const RevTool& t, double ax) {
    auto o = std::make_shared<RevTool>(t);
    for (auto& s : o->seg) { s.r0 = std::max(0.02, s.r0 - tol); s.r1 = std::max(0.02, s.r1 - tol); s.a0 += ax; s.a1 += ax; }
    if (o->ball) { o->R = std::max(0.02, o->R - tol); }
    o->done();
    return o;
  };
  ToolBody b = toolBody(d);
  // skjærlengden er ikke oppgitt: regn med at den rekker, så lange verktøy ikke gir falske rester
  const bool openLen = d.lc <= 0 && d.neck <= 0 && !g.all->seg.empty() && (d.kind == ToolDef::ENDMILL || d.kind == ToolDef::BALL || d.kind == ToolDef::REAM || d.kind == ToolDef::DRILL || d.kind == ToolDef::TMILL || d.kind == ToolDef::UNKNOWN);
  if (openLen) { auto& q = g.all->seg.back(); if (std::fabs(q.r0 - q.r1) < 1e-9 && b.out > q.a1) { q.a1 = b.out; g.all->done(); g.len = b.out; } }
  g.rap = shrink(*g.all, 0.1);
  if (!d.known) {  // målene er ukjente: kontroller bare midten av verktøyet
    // Fra der skjæret er bredt nok: under det ligger bunnen av verktøyets eget hull, og den traff det på vei opp
    double a = 0;
    if (!p.ball) for (auto& c : p.cut) if (c.r1 > c.r0 && c.a1 > c.a0 && c.r0 < 0.55) a = std::max(a, c.r1 > 0.55 ? c.a0 + (c.a1 - c.a0) * (0.55 - c.r0) / (c.r1 - c.r0) : c.a1);
    g.rap = std::make_shared<RevTool>();
    g.rap->seg.push_back({a + 0.1, 0.4, a + 3, 0.4}); g.rap->done();
  }
  g.est = b.est; g.out = b.out; g.known = d.known;
  RevTool q;
  for (auto& s : b.seg) if (s.part != ToolBody::HOLDER) q.seg.push_back({s.a0, s.r0, s.a1, s.r1});
  q.convex = false; q.done();
  if (!q.seg.empty() && !openLen) g.body = shrink(q, 0.1);
  if (!b.est) {
    RevTool f;
    for (auto& s : b.seg) if (s.part == ToolBody::HOLDER || !openLen) f.seg.push_back({s.a0, s.r0, s.a1, s.r1});
    f.convex = false; f.done();
    g.full = shrink(f, 0.1);
  }
  g.hold = std::make_shared<RevTool>();
  g.hold->seg.push_back({std::min(g.len, 1.0), std::max(1.0, b.holder / 2 - tol), 400, std::max(1.0, b.holder / 2 - tol)});
  g.hold->done();
  return g;
}

struct Runner {
  const SolidRun& run;
  const Machine& m;
  Solid& S;
  SolidRun* st;  // statistikk og kontroll, bare ved full kjøring
  std::vector<Prim> pend;
  struct Slot { int step; int kind; };  // 0 ilgang, 1 hals og skaft, 2 holder
  std::vector<Slot> slots;
  std::shared_ptr<TurnRegion> reg;
  uint8_t regTag = 0;
  std::vector<std::pair<int, double>> regVol;
  std::map<int, MillGeo> geo;
  std::vector<uint8_t> hitMark;  // per steg: 1 ilgang, 2 kropp, 4 anslått kropp
  // kontroll av kroppen under mating: ikke tettere enn nødvendig
  int lastTi = -1; D3 lastP{1e30, 0, 0}, lastV{};
  int endTi = -1; D3 endP{}, endV{};
  int minStep = 1 << 30, maxStep = -1;
  bool loaded = false;
  P2 skew{}; int skewAt = -1;  // se turn(): steget som begynner litt fra veggen
  double work = 0;  // omtrent hvor mye det koster å regne stegene om igjen, i stråler. Likt hver gang, så sjekkpunktene også blir det
  double cost(const Prim& p) const {
    double n[3];
    for (int k = 0; k < 3; k++) n[k] = std::max(0.0, (std::min<double>(p.hi[k], S.o[k] + S.h * S.n[k]) - std::max<double>(p.lo[k], S.o[k])) / S.h + 1);
    return (n[0] * n[1] + n[1] * n[2] + n[2] * n[0]) * (p.type == Prim::TURN ? 3 : p.type == Prim::THREAD ? 40 : 1);  // målt
  }
  void loose(int later) { flush(); dropLoose(S, 0.1, later > 0, later == 2); work += 15.0 * S.n[0] * S.n[1]; }  // løse biter fjernes ved hvert verktøyskifte

  Runner(const SolidRun& r, const Machine& mm, Solid& s, SolidRun* stat) : run(r), m(mm), S(s), st(stat) { if (st) hitMark.assign(m.steps.size(), 0); }

  void note(int step, int bit) {
    if (hitMark[step] & bit) return;
    hitMark[step] |= (uint8_t)bit;
  }
  // Avtrykket i enden av en rett bit trengs bare når retningen endrer seg merkbart i neste bit. I små knekker forlenges de
  // rette bitene så ytterkantene møtes, ellers blir det stående en kile på utsiden av hver knekk. at: biten i køen (-1 = ikke der)
  struct Joint { bool on = false; std::shared_ptr<RevTool> T; D3 p{}, v{}, d{}; int step = 0; uint8_t tag = 0; double s0 = 0, s1 = 0; int at = -1; } jo;
  double path = 0;  // hvor langt mill() er kommet på steget
  void emitJoint() { if (!jo.on) return; jo.on = false; Prim p = Prim::stamp(jo.T, jo.p, jo.v); p.dir = jo.d; p.s0 = jo.s0; p.s1 = jo.s1; push(std::move(p), jo.step, jo.tag); }
  // flat: neste bit har også rett ende. Returnerer hvor langt bakover den skal forlenges
  double join(const std::shared_ptr<RevTool>& T, const D3& a, const D3& v, const D3& d, bool flat) {
    if (!jo.on) return 0;
    const double c = d[0] * jo.d[0] + d[1] * jo.d[1] + d[2] * jo.d[2], same = std::fabs(a[0] - jo.p[0]) + std::fabs(a[1] - jo.p[1]) + std::fabs(a[2] - jo.p[2]);
    if (flat && jo.at >= 0 && jo.T == T && same < 1e-7 && v[0] * jo.v[0] + v[1] * jo.v[1] + v[2] * jo.v[2] > 1 - 1e-12 && T->rmax * (1 - std::sqrt(std::max(0.0, (1 + c) / 2))) < 0.003) {
      const double e = T->rmax * std::sqrt(std::max(0.0, 1 - c) / (1 + c));  // R tan(v/2)
      Prim& p = pend[(size_t)jo.at];
      for (int k = 0; k < 3; k++) p.q[k] += jo.d[k] * e;
      p.clip(S);
      jo.on = false;
      return e;
    }
    emitJoint();
    return 0;
  }
  void push(Prim p, int step, uint8_t tag) {
    flushTurn();
    p.step = step; p.tag = tag;
    p.clip(S);
    if (p.lo[0] > p.hi[0]) { if (p.test) slots.pop_back(); return; }
    minStep = std::min(minStep, step); maxStep = std::max(maxStep, step);
    if (!p.test) work += cost(p);
    pend.push_back(std::move(p));
    if (pend.size() >= 4000 && !jo.on) flushMill();
  }
  void check(Prim p, int step, int kind) {
    emitJoint();
    p.test = true;
    double r = p.tool ? p.tool->rmax : p.R;
    p.stride = std::max(1, std::min(6, (int)(std::max(0.6, r / 4) / S.h)));
    p.slot = (int)slots.size();
    slots.push_back({step, kind});
    push(std::move(p), step, 0);
  }
  void flushMill() {
    emitJoint();
    if (pend.empty()) return;
    ApplyStat a;
    if (st) { a.step0 = minStep; a.vol.assign((size_t)(maxStep - minStep + 1), 0); a.hit.assign(slots.size(), 0); }
    applyPrims(S, pend, st ? &a : nullptr, st ? &st->cancel : nullptr);
    if (st) {
      for (size_t i = 0; i < a.vol.size(); i++) {
        const size_t k = (size_t)minStep + i;
        if (a.m0[i] > 1e-9) { const float v0 = st->vol[k], v1 = (float)a.vol[i], var = (float)std::max(0.0, a.m2[i] / a.m0[i] - a.m1[i] / a.m0[i] * a.m1[i] / a.m0[i]); if (v0 + v1 > 0) st->axv[k] = (st->axv[k] * v0 + var * v1) / (v0 + v1); }
        st->vol[k] += (float)a.vol[i]; st->cut[k] += (float)a.cut[i];
      }
      for (size_t i = 0; i < slots.size(); i++) {
        if (!a.hit[i]) continue;
        const Slot& q = slots[i];
        const Step& s = m.steps[q.step];
        const MillGeo& g = geo.at(s.ti);
        if (q.kind == 0) { if (a.hit[i] >= 2) note(q.step, 1); }
        else if (q.kind == 1) { if (a.hit[i] >= 2) note(q.step, g.est && run.defs[s.ti].neck <= 0 ? 4 : 2); }
        else {
          st->reach[s.ti] = std::max(st->reach[s.ti], a.reach[i]);
          if (a.reach[i] > g.out + 0.3) note(q.step, g.est ? 4 : 2);
        }
      }
    }
    pend.clear(); slots.clear(); minStep = 1 << 30; maxStep = -1;
    loaded = false;
  }
  void flushTurn() {
    if (!reg) return;
    auto r = std::move(reg);
    reg.reset();
    if (r->zh < r->zl) { regVol.clear(); return; }
    Prim p = Prim::turned(r);
    p.tag = regTag; p.step = 0;
    work += cost(p);
    ApplyStat a;
    if (st) { a.vol.assign(1, 0); a.step0 = 0; }
    applyPrims(S, {p}, st ? &a : nullptr);
    if (st) {
      double sum = 0;
      for (auto& v : regVol) sum += v.second;
      double k = sum > 1e-6 ? std::min(3.0, a.vol[0] / sum) : 0;
      for (auto& v : regVol) st->vol[(size_t)v.first] += (float)(v.second * k);
    }
    regVol.clear();
    loaded = false;
  }
  void flush() { flushTurn(); flushMill(); }
  TurnRegion& region(uint8_t tag) {
    flushMill();
    if (reg && regTag != tag) flushTurn();
    if (!reg) { reg = std::make_shared<TurnRegion>(); reg->init(S); regTag = tag; if (st) reg->load(S); }
    return *reg;
  }

  uint8_t tagOf(const Step& s) const { return s.ti >= 0 && s.ti < (int)run.tagOf.size() ? run.tagOf[s.ti] : 0; }
  const std::vector<std::array<double, 3>>* comp(int i) const { auto c = run.compOf.find(i); return c != run.compOf.end() ? &c->second : nullptr; }

  /* kjoks og bakker: kontrolleres bare ved full kjøring */
  bool placed[2] = {};
  const FixGeo* fixture(int sp) {
    const int k = sp == 2 ? 1 : 0;
    if (!st || !st->chuck[k].on) return nullptr;
    if (!placed[k]) { placed[k] = true; flush(); st->fix[k] = placeChuck(st->chuck[k], m, S, sp, sp == 2 && run.xf.on ? -run.xf.L : 0, [&](int i) { const int q = i < (int)run.shapeOf.size() ? run.shapeOf[(size_t)i] : -1; return q >= 0 && run.shapes[(size_t)q].bore; }); }
    return &st->fix[k];
  }
  // ilgang fra referansepunktet eller fra den andre spindelen: maskinens posisjon er ikke kjent, så bare enden kontrolleres
  // helt til programmet har gitt en ny Z
  bool zUnsure = true; double zHome = 0;
  bool unsureStart(int i) {
    const Step& s = m.steps[i];
    const double za = m.pts[(size_t)s.a * 3 + 2];
    if (i == 0 || m.steps[i - 1].ref || m.steps[i - 1].sp != s.sp || m.steps[i - 1].ti != s.ti) { zUnsure = true; zHome = za; }
    if (s.t != 0 || std::fabs(za - zHome) > 1e-6) zUnsure = false;
    return zUnsure;
  }
  // Det samme mot emnet på andre spindel: tallene for referansepunktet ligger da på feil side av delen, så linjen dit går gjennom den.
  // På hovedspindelen gjelder det når referansepunktet i innstillingene ligger innenfor emnet, for det gjør det aldri på maskinen.
  // 1: prøv bare enden, 2: ingenting, for Z er fortsatt ukjent
  bool zLost = false; double zRef = 0; int blind = 0;
  int blindRapid(int i) {
    const Step& s = m.steps[i];
    const double za = m.pts[(size_t)s.a * 3 + 2];
    if (i == 0 || m.steps[i - 1].ref || m.steps[i - 1].sp != s.sp) { zLost = s.sp == 2 || (!s.mill && std::hypot(m.pts[(size_t)s.a * 3], m.pts[(size_t)s.a * 3 + 1]) < S.rmax); zRef = za; }
    if (s.t != 0 || std::fabs(za - zRef) > 1e-6) zLost = false;
    return !zLost ? 0 : std::fabs(m.pts[(size_t)s.b * 3 + 2] - zRef) < 1e-6 ? 2 : 1;
  }
  void fixTurn(const FixGeo& fx, const TurnShape& sh, const ToolDef& d, int i, double za, double ra, double zb, double rb) {
    const bool un = unsureStart(i);
    if (hitMark[i] & 8) return;
    if (un) { if (std::fabs(m.pts[(size_t)m.steps[i].b * 3 + 2] - zHome) < 1e-6) return; za = zb; ra = rb; }
    if (std::max(fx.depth(za), fx.depth(zb)) < -400) return;
    // Uten oppgitt innstillingsvinkel er stillingen på platen gjettet. Regn da med et stål som når frem med spissen først,
    // slik at bare det som ligger bak spissen kontrolleres, og meld det som anslått.
    const bool guess = d.kind == ToolDef::TURN && d.kr <= 0 && d.sa < 0 && d.shape != 'R';
    double lead = 1e30;
    if (guess) { lead = -1e30; for (auto& q : sh.nose) lead = std::max(lead, q[0] * fx.dir); }
    auto cut = [&](const std::vector<P2>& p) {
      if (lead > 1e29) return p;
      std::vector<P2> o;
      for (size_t k = 0; k < p.size(); k++) {
        const P2 &a = p[k], &b = p[(k + 1) % p.size()];
        const double u = lead - a[0] * fx.dir, w = lead - b[0] * fx.dir;
        if (u >= 0) o.push_back(a);
        if ((u > 0) != (w > 0) && std::fabs(u - w) > 1e-12) { const double t = u / (u - w); o.push_back({a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t}); }
      }
      return o;
    };
    auto hits = [&](const std::vector<P2>& p) { const auto q = cut(p); return q.size() > 2 && fx.turned(sweep2(q, za, ra, zb, rb)) > 0.1; };
    if (!d.round() && hits(sh.nose)) { note(i, 8); return; }
    if (sh.idle) return;
    if (hits(sh.poly)) { note(i, guess ? 16 : 8); if (!guess) return; }
    for (auto& q : sh.hold) if (hits(q)) { note(i, sh.est || guess ? 16 : 8); return; }
    if (d.round()) {  // bor på dreiesenter
      const double e = std::cos(sh.beta) >= 0 ? 1 : -1;
      const ToolBody b = toolBody(d);
      for (auto& q : b.seg) {
        const double r = std::max(q.r0, q.r1), z0 = e * q.a0, z1 = e * q.a1;
        if (fx.turned(sweep2({{std::min(z0, z1), -r}, {std::max(z0, z1), -r}, {std::max(z0, z1), r}, {std::min(z0, z1), r}}, za, ra, zb, rb)) > 0.1) { note(i, q.part == ToolBody::HOLDER && b.est ? 16 : 8); return; }
      }
    }
  }
  std::map<const ToolDef*, std::vector<std::array<double, 5>>> rings;  // radius og høyde for ringene som prøves: a0, a1, r0, r1, bit
  template <class A, class V> void fixMill(const FixGeo& fx, const ToolDef& d, int i, A& at, int qa, int qb, V&& ax) {
    auto& L = rings[&d];
    if (L.empty()) {
      const ToolProfile p = toolProfile(d);
      const ToolBody b = toolBody(d);
      if (p.ball) for (int k = 0; k < 6; k++) { const double a0 = k * PI / 12, a1 = (k + 1) * PI / 12; L.push_back({p.ballA - p.ballR * std::cos(a0), p.ballA - p.ballR * std::cos(a1), p.ballR * std::sin(a0), p.ballR * std::sin(a1), 8}); }
      for (auto& q : p.cut) L.push_back({q.a0, q.a1, q.r0, q.r1, 8});
      int nh = 0;  // mutteren har oppgitt diameter, flensen bak den er alltid anslått
      for (auto& q : b.seg) { if (q.part == ToolBody::HOLDER) nh++; L.push_back({q.a0, std::min(q.a1, q.a0 + 150), q.r0, q.r1, q.part == ToolBody::HOLDER && (b.est || nh > 2) ? 16. : 8.}); }
    }
    double top = 0, rm = 0;
    for (auto& q : L) { top = std::max(top, q[1]); rm = std::max({rm, q[2], q[3]}); }
    auto test = [&](const D3& p, const D3& v) {
      const double w0 = fx.depth(p[2]), w1 = fx.depth(p[2] + v[2] * top), side = rm * std::sqrt(std::max(0.0, 1 - v[2] * v[2]));
      if (std::max(w0, w1) + side <= 0) return;
      const D3 e = std::fabs(v[2]) < 0.9 ? D3{0, 0, 1} : D3{1, 0, 0};
      D3 x = {e[1] * v[2] - e[2] * v[1], e[2] * v[0] - e[0] * v[2], e[0] * v[1] - e[1] * v[0]};
      const double l = std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
      for (double& c : x) c /= l;
      const D3 y = {v[1] * x[2] - v[2] * x[1], v[2] * x[0] - v[0] * x[2], v[0] * x[1] - v[1] * x[0]};
      for (auto& q : L) {
        if (hitMark[i] & (int)(q[4] == 16 ? 24 : 8)) continue;
        const int nh = std::max(1, (int)std::ceil((q[1] - q[0]) / 3));
        for (int h = 0; h <= nh; h++) {
          const double a = q[0] + (q[1] - q[0]) * h / nh, R = q[2] + (q[3] - q[2]) * h / nh;
          const double wc = fx.depth(p[2] + v[2] * a);
          if (wc + R <= 0) continue;
          for (double r = R; ; r -= 6) {  // endeflaten også
            r = std::max(0.0, r);
            const int n = r < 0.5 ? 1 : std::max(12, std::min(64, (int)(2 * PI * r / 3)));
            for (int k = 0; k < n; k++) {
              const double t = 2 * PI * k / n, c = r * std::cos(t), s = r * std::sin(t);
              if (fx.inside({p[0] + v[0] * a + x[0] * c + y[0] * s, p[1] + v[1] * a + x[1] * c + y[1] * s, p[2] + v[2] * a + x[2] * c + y[2] * s}, 0.1)) { note(i, (int)q[4]); goto next; }
            }
            if (r <= 0 || h > 0) break;
          }
        }
        next:;
      }
    };
    if (unsureStart(i)) { if (std::fabs(m.pts[(size_t)m.steps[i].b * 3 + 2] - zHome) > 1e-6) test(at(qb), ax(1)); return; }
    for (int q = qa; q <= qb && !(hitMark[i] & 8); q++) {
      const D3 b = at(q);
      if (q == qa) { if (qa == qb) test(b, ax(0)); continue; }
      const D3 a = at(q - 1);
      const double len = std::sqrt((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]) + (b[2] - a[2]) * (b[2] - a[2]));
      const int n = std::max(1, std::min(400, (int)std::ceil(len / 2)));
      for (int k = 1; k <= n && !(hitMark[i] & 8); k++) { const double f = (double)k / n; test({a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, a[2] + (b[2] - a[2]) * f}, ax((q - 1 - qa + f) / std::max(1, qb - qa))); }
    }
  }

  // Siden av aksen dreiestålet står på når steget begynner. Planing litt forbi senter bytter ikke side: stålet sitter som før
  double sideAt(int i, double lim) const {
    for (int j = i; j >= 0 && m.steps[(size_t)j].ti == m.steps[(size_t)i].ti; j--) {
      const double* a = &m.pts[(size_t)m.steps[(size_t)j].a * 3], r = sr(a[0], a[1]);
      if (std::fabs(r) > lim || (std::fabs(r) > 1e-6 && (j == 0 || m.steps[(size_t)j - 1].t == 0))) return r < 0 ? -1 : 1;
    }
    return 1;
  }

  void turn(int i) {
    const Step& s = m.steps[i];
    const auto& P = m.pts;
    int k = i < (int)run.shapeOf.size() ? run.shapeOf[i] : -1;
    if (k < 0) return;
    const TurnShape& sh = run.shapes[k];
    const bool rapid = s.t == 0;
    const double shift = s.sp == 2 && run.xf.on ? -run.xf.L : 0;
    const ToolDef* d = s.ti >= 0 && s.ti < (int)run.defs.size() ? &run.defs[s.ti] : nullptr;
    if (!d) return;
    const FixGeo* fx = fixture(s.sp);  // før området: plasseringen tømmer køen
    if (!rapid && d->kind == ToolDef::TAP) {
      const double *a = &P[(size_t)s.a * 3], *b = &P[(size_t)s.b * 3], za = a[2] + shift, zb = b[2] + shift;
      if (std::hypot(a[0], a[1]) < 0.05 && std::hypot(b[0], b[1]) < 0.05) {
        const bool back = tapBack(i);
        if ((back || s.t == 4) && fx) fixTurn(*fx, sh, *d, i, za, 0, zb, 0);
        if (back || (s.t == 4 && tapThread(*d, pitch(s), {0, 0, za}, {0, 0, zb}, {0, 0, std::cos(sh.beta) >= 0 ? 1. : -1.}, i, tagOf(s)))) return;
      }
    }
    if (!rapid && s.t == 4 && d->kind == ToolDef::THREAD) {
      const double lead = pitch(s), za = P[s.a * 3 + 2], zb = P[s.b * 3 + 2];
      if (lead > 3 * S.h && std::fabs(zb - za) > lead && std::fabs(zb - za) / lead < 500 && sh.poly.size() >= 3) {
        auto t = std::make_shared<ThreadCut>();
        t->poly = sh.poly; t->lead = lead;
        t->za = za + shift; t->zb = zb + shift;
        t->ra = std::fabs(sr(P[s.a * 3], P[s.a * 3 + 1])); t->rb = std::fabs(sr(P[s.b * 3], P[s.b * 3 + 1]));
        if (fx) fixTurn(*fx, sh, *d, i, t->za, t->ra, t->zb, t->rb);
        push(Prim::threaded(t), i, tagOf(s));
        return;
      }
    }
    // Rett ut fra en vegg skraper spissen kilen på noen få grader som skjærkanten lot stå. Det er ikke et treff: etter mating prøves
    // ilgangen med enden flyttet litt fra veggen (6°, høyst 1,2 mm), og neste ilgang begynner der
    P2 o0{0, 0}, o1{0, 0};
    if (rapid && st && !d->round() && d->kind != ToolDef::GROOVE && !(d->kind == ToolDef::UNKNOWN && sh.tz == 0 && sh.tr == 0)) {  // et ukjent verktøy på aksen er et bor
      if (skewAt == i) o0 = skew;
      const Step* q = i > 0 ? &m.steps[(size_t)i - 1] : nullptr;
      const double dz = P[s.b * 3 + 2] - P[s.a * 3 + 2], dr = std::fabs(sr(P[s.b * 3], P[s.b * 3 + 1])) - std::fabs(sr(P[s.a * 3], P[s.a * 3 + 1])), l = std::hypot(dz, dr);
      if (q && q->t > 0 && !q->mill && q->ti == s.ti && q->sp == s.sp && l > 1e-6) {
        const double k = (dz * std::sin(sh.dir) - dr * std::cos(sh.dir) < 0 ? 1 : -1) * std::min(0.1, 1.2 / l);
        o1 = {dr * k, -dz * k}; skew = o1; skewAt = i + 1;
      }
    }
    const bool groove = rapid && i > 0 && m.steps[(size_t)i - 1].t == 4;  // ut av gjengen: skjer i rillen når den går på tvers
    TurnRegion& R = region(tagOf(s));
    const auto* C = comp(i);
    int n = C ? (int)C->size() - 1 : s.b - s.a;
    double vol = 0;
    bool last = true;  // siste bit av bevegelsen
    auto seg = [&](double za, double ra, double zb, double rb) {
      if (fx) fixTurn(*fx, sh, *d, i, za, ra, zb, rb);
      if (!rapid) {
        const double v = R.add(sweep2(sh.poly, za, ra, zb, rb));
        vol += v; work += 2000;
        if (st && v > 0) {  // delen av bevegelsen som ligger innenfor råemnet
          double t0 = 0, t1 = 1;
          auto clip = [&](double a, double b, double lo, double hi) { if (std::fabs(b - a) < 1e-12) { if (a < lo || a > hi) t1 = -1; return; } double u = (lo - a) / (b - a), w = (hi - a) / (b - a); if (u > w) std::swap(u, w); t0 = std::max(t0, u); t1 = std::min(t1, w); };
          clip(za, zb, S.zlo, S.zhi); clip(ra, rb, -1, S.rmax);
          if (t1 > t0) st->cut[i] += (float)((t1 - t0) * std::hypot(zb - za, rb - ra));
        }
      }
      if (!st || (groove && std::fabs(rb - ra) > 1e-6)) return;
      if (blind) { if (blind == 2 || !last) return; za = zb; ra = rb; }
      if (rapid && !sh.rap.empty() && !(hitMark[i] & 1)) {
        bool all = true;
        auto touch = [&](const P2& a, const P2& b) { for (auto& q : sh.rap) all = all && R.touch(sweep2(q, za + a[0], ra + a[1], zb + b[0], rb + b[1]), 0.35 + S.h * 0.4, 0.4); };
        touch(o0, o1);
        // den flyttede banen går inn i den andre siden av et spor platen har stukket: et treff må også være der uten flyttingen
        if (all && (o0 != P2{0, 0} || o1 != P2{0, 0})) touch({0, 0}, {0, 0});
        if (all) note(i, 1);
      }
      int bit = sh.est ? 4 : 2;
      if (hitMark[i] & (bit | 1)) return;
      for (auto* H : {&sh.hold, &sh.body}) for (auto& q : *H) if (R.touch(sweep2(q, za, ra, zb, rb), 0.5 + S.h, 1.5)) { note(i, bit); return; }
    };
    for (int q0 = 0; q0 < n; q0++) {
      double za, ra, zb, rb;
      last = q0 + 1 == n;
      if (C) {  // senteret av neseradien: flytt formen tilbake til spissen
        auto &A = (*C)[q0], &B = (*C)[q0 + 1];
        ra = sr(A[0], A[1]); rb = sr(B[0], B[1]);
        ra -= (ra < 0 ? -1 : 1) * sh.tr; rb -= (rb < 0 ? -1 : 1) * sh.tr;
        za = A[2] - sh.tz + shift; zb = B[2] - sh.tz + shift;
      } else {
        int q = s.a + q0;
        za = P[q * 3 + 2] + shift; ra = sr(P[q * 3], P[q * 3 + 1]); zb = P[(q + 1) * 3 + 2] + shift; rb = sr(P[(q + 1) * 3], P[(q + 1) * 3 + 1]);
      }
      if (ra * rb < 0) {  // går over senter: del i to
        double f = ra / (ra - rb), zc = za + (zb - za) * f;
        last = false;
        seg(za, std::fabs(ra), zc, 0);
        last = q0 + 1 == n;
        seg(zc, 0, zb, std::fabs(rb));
      } else seg(za, std::fabs(ra), zb, std::fabs(rb));
      // Forbi senter går resten av skjæret over aksen. Regnet bare med avstanden sto det igjen en tapp etter neseradien midt på flaten
      if (!rapid && !d->round()) {
        const double a = C ? sr((*C)[q0][0], (*C)[q0][1]) : ra, b = C ? sr((*C)[q0 + 1][0], (*C)[q0 + 1][1]) : rb, t = C ? sh.tr : 0, lim = 2 * d->R + 1.5;
        if (std::min(a, b) < t && std::min(std::fabs(a), std::fabs(b)) <= lim) {
          const double sd = sideAt(i, lim), x = a * sd - t, y = b * sd - t;
          if (std::min(x, y) < 0 && std::min(x, y) > -lim) vol += R.add(sweep2(sh.poly, za, x, zb, y));
        }
      }
    }
    if (st && !rapid) regVol.push_back({i, vol});
  }

  // verktøyet fra a til b med fast akse
  void move(const MillGeo& g, const std::shared_ptr<RevTool>& T, const D3& a, const D3& b, const D3& v, int i, uint8_t tag, bool test, double& carry) {
    D3 d = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    double L = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (L < 1e-9) return;
    const D3 dir = {d[0] / L, d[1] / L, d[2] / L};
    const double s0 = path;
    path += L;
    auto part = [&](Prim p, double u0, double u1) { if (test) { check(std::move(p), i, 0); return; } p.dir = dir; p.s0 = s0 + u0; p.s1 = s0 + u1; push(std::move(p), i, tag); };
    auto add = [&](Prim p) { part(std::move(p), 0, L); };
    const double al = d[0] * v[0] + d[1] * v[1] + d[2] * v[2], pp = std::sqrt(std::max(0.0, L * L - al * al));
    const bool flat = !T->seg.empty() && std::fabs(al) < 1e-5 * L + 1e-7;  // på tvers av aksen
    const double ext = test ? 0 : join(T, a, v, dir, flat);
    if (g.onlyBall) {  // lollipop: kapsel som er klippet ved halsen, i biter så klippet stemmer på skrå
      const int n = pp < 1e-6 * L + 1e-9 ? 1 : std::max(1, std::min(4000, (int)std::ceil(std::fabs(al) / (test ? 2.0 : 0.1))));
      for (int k = 0; k < n; k++) {
        D3 A, B;
        for (int z = 0; z < 3; z++) { A[z] = a[z] + d[z] * k / n + v[z] * T->A; B[z] = a[z] + d[z] * (k + 1) / n + v[z] * T->A; }
        Prim p = Prim::capsule(A, B, T->R);
        p.v = p.nq = v; p.top = g.top + std::max(0.0, al / n);
        part(std::move(p), L * k / n, L * (k + 1) / n);
      }
      return;
    }
    if (T->ball) {
      D3 A, B;
      for (int k = 0; k < 3; k++) { A[k] = a[k] + v[k] * T->A; B[k] = b[k] + v[k] * T->A; }
      Prim p = Prim::capsule(A, B, T->R);
      p.v = v;
      add(std::move(p));
    }
    if (flat) {
      const size_t n0 = pend.size();
      add(Prim::prism(T, {a[0] - dir[0] * ext, a[1] - dir[1] * ext, a[2] - dir[2] * ext}, b, v));
      carry = 0;
      if (test) add(Prim::stamp(T, b, v)); else jo = {true, T, b, v, dir, i, tag, s0, s0 + L, pend.size() == n0 + 1 ? (int)n0 : -1};
      return;
    }
    if (g.cyl && pp < 1e-6 * L + 1e-9) {  // langs aksen: forleng den bredeste sylinderen bakover, og flytt det som ligger over den
      const double back = std::fabs(al);
      auto q = std::make_shared<RevTool>(*T);
      auto cyl = [](const RevTool::Seg& s) { return std::fabs(s.r0 - s.r1) < 1e-9; };
      double top = -1;
      for (auto& s : T->seg) if (cyl(s) && s.r0 >= T->rmax - 1e-9) top = std::max(top, s.a1);
      if (top < 0) top = T->len;
      for (auto& s : q->seg) { if (s.a0 >= top - 1e-9) { s.a0 += back; s.a1 += back; } else if (cyl(s) && s.a1 >= top - 1e-9) s.a1 += back; }
      q->done();
      add(Prim::stamp(q, al < 0 ? b : a, v)); carry = 0;
      return;
    }
    bool obl = g.cyl && !T->seg.empty();
    if (obl) { add(Prim::oblique(T, a, b, v)); if (!g.cones && !T->ball) { if (test) add(Prim::stamp(T, b, v)); carry = 0; return; } }  // runde ender
    // spiss, hjørneradius og hals på skrå: tette avtrykk
    double base = std::max(0.05, std::min(1.0, 2 * std::sqrt(2 * T->rmax * 0.01)));
    double vu = std::fabs(al) / L, step = vu > 0.02 ? std::max(0.05, std::min(base, 0.1 / vu)) : base;
    if (T->ball && obl) step = L;  // kapselen og den skrå sylinderen dekker alt
    if (test) step = std::max(0.5, T->rmax * 0.5);
    double pos = step - std::min(carry, step);
    for (; pos < L; pos += step) { double f = pos / L; part(Prim::stamp(T, {a[0] + d[0] * f, a[1] + d[1] * f, a[2] + d[2] * f}, v), std::max(0.0, pos - step), pos); }
    part(Prim::stamp(T, b, v), std::max(0.0, pos - step), L);
    carry = 0;
  }
  static double pitch(const Step& s) { return s.F > 20 && s.rpm > 0 ? s.F / s.rpm : s.F; }  // mm/omdr, eller mm/min delt på turtallet
  // Går tappen ut igjen i gjengen den nettopp skar? Steget starter der gjengen sluttet, og går rett tilbake
  bool tapBack(int i) const {
    if (i <= 0) return false;
    const Step &s = m.steps[(size_t)i], &o = m.steps[(size_t)i - 1];
    if (s.t == 0 || o.t != 4 || o.ti != s.ti || o.sp != s.sp || o.ref || s.ref) return false;
    const double *p0 = &m.pts[(size_t)o.a * 3], *p1 = &m.pts[(size_t)o.b * 3], *q0 = &m.pts[(size_t)s.a * 3], *q1 = &m.pts[(size_t)s.b * 3];
    double k = 0, l0 = 0, l1 = 0, gap = 0;
    for (int c = 0; c < 3; c++) { const double u = p1[c] - p0[c], w = q1[c] - q0[c]; k += u * w; l0 += u * u; l1 += w * w; gap += std::fabs(q0[c] - p1[c]); }
    return gap < 1e-6 && k < 0 && k * k > 0.999998 * l0 * l1;
  }
  // gjengetapp fra a til b langs aksen v: tennene følger stigningen
  bool tapThread(const ToolDef& d, double lead, const D3& a, const D3& b, const D3& v, int i, uint8_t tag) {
    const D3 u = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const double al = u[0] * v[0] + u[1] * v[1] + u[2] * v[2], L = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
    if (!(lead > 0.1 && lead < d.R && L > lead && std::fabs(std::fabs(al) - L) < 1e-6 * L + 1e-9)) return false;
    const double dp = 0.5413 * lead;  // gjengedybde, 5/8 H
    auto core = std::make_shared<RevTool>();
    core->seg.push_back({0, d.R * 0.6, 1.0, d.R - dp}); core->seg.push_back({1.0, d.R - dp, std::max(2.0, L + 1), d.R - dp}); core->done();
    push(Prim::stamp(core, al < 0 ? b : a, v), i, tag);
    if (lead > 3 * S.h) {
      auto t = std::make_shared<ThreadCut>();
      t->o = a; t->v = v;
      D3 e = std::fabs(v[2]) < 0.9 ? D3{0, 0, 1} : D3{1, 0, 0};
      double k = e[0] * v[0] + e[1] * v[1] + e[2] * v[2];
      D3 x = {e[0] - k * v[0], e[1] - k * v[1], e[2] - k * v[2]};
      double l = std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
      for (double& c : x) c /= l;
      const D3 y = {v[1] * x[2] - v[2] * x[1], v[2] * x[0] - v[0] * x[2], v[0] * x[1] - v[1] * x[0]};
      // vinkelen følger høyden, så flere slag i samme hull (G84 med Q) treffer den samme gjengen
      const double f = 2 * PI * std::fmod((a[0] * v[0] + a[1] * v[1] + a[2] * v[2]) / lead, 1.0), cf = std::cos(f), sf = std::sin(f);
      for (int c = 0; c < 3; c++) { t->u[c] = x[c] * cf + y[c] * sf; t->w[c] = y[c] * cf - x[c] * sf; }
      double hp = lead * 0.44, tip = lead * 0.0625;
      t->poly = {{-hp, -dp - 0.01}, {hp, -dp - 0.01}, {tip, 0}, {-tip, 0}};
      t->za = 0; t->zb = al; t->ra = t->rb = d.R; t->lead = lead;
      push(Prim::threaded(t), i, tag);
    }
    return true;
  }
  void mill(int i) {
    const Step& s = m.steps[i];
    const bool rapid = s.t == 0;
    if (s.ti < 0 || s.ti >= (int)run.defs.size() || (rapid && !st)) return;
    const ToolDef& d = run.defs[s.ti];
    if (!d.round()) return;
    auto gi = geo.find(s.ti);
    if (gi == geo.end()) gi = geo.emplace(s.ti, millGeo(d)).first;
    const MillGeo& g = gi->second;
    const auto& P = m.pts;
    D3 v = {0, 0, 1};
    auto toM = [&](D3 w) { if (s.sp == 2 && run.xf.on) { auto q = toMain(run.xf, 2, w[0], w[1], w[2] + run.xf.L); w = {q[0], q[1], q[2]}; } return w; };
    const auto* C = comp(i);
    // G41/G42 i sylinderinterpolasjon: C-aksen dreier til det korrigerte punktet, så fresen peker rett inn mot senter der
    const bool roll = C && s.cyl > 0 && s.hasV && std::fabs(s.v[2]) < 1e-3, swing = s.rotV || roll;
    auto axis = [&](double f) {
      if (roll) {
        const double x = f * (double)(C->size() - 1); const size_t k = std::min((size_t)x, C->size() - 2);
        const D3 &p = (*C)[k], &q = (*C)[k + 1]; const double e = x - (double)k, wx = p[0] + (q[0] - p[0]) * e, wy = p[1] + (q[1] - p[1]) * e, l = std::hypot(wx, wy);
        if (l > 1e-9) return toM({wx / l, wy / l, 0});
      }
      V3 w = stepAxis(s, f); return toM({w[0], w[1], w[2]});
    };
    if (s.hasV) { v = {s.v[0], s.v[1], s.v[2]}; double l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 1e-9) for (double& x : v) x /= l; else v = {0, 0, 1}; }
    v = toM(v);
    auto at = [&](int q) -> D3 { return C ? toMain(run.xf, s.sp, (*C)[q][0], (*C)[q][1], (*C)[q][2]) : toMain(run.xf, s.sp, P[q * 3], P[q * 3 + 1], P[q * 3 + 2]); };
    int qa = C ? 0 : s.a, qb = C ? (int)C->size() - 1 : s.b;
    uint8_t tag = tagOf(s);
    if (const FixGeo* fx = fixture(s.sp)) fixMill(*fx, d, i, at, qa, qb, [&](double f) { return swing ? axis(f) : v; });
    const auto& T = rapid ? g.rap : g.all;
    if (blind) { if (blind == 2) return; qa = qb; }
    if (rapid && !near(at, qa, qb, d)) return;
    if (swing) v = axis(blind ? 1 : 0);
    if (!rapid && d.kind == ToolDef::TAP) {
      if (tapBack(i)) { endTi = s.ti; endP = at(qb); endV = v; return; }
      if (s.t == 4 && tapThread(d, pitch(s), at(qa), at(qb), v, i, tag)) return;
    }
    D3 p0 = at(qa);
    if (rapid) check(Prim::stamp(T, p0, v), i, 0);
    else if (!(endTi == s.ti && std::fabs(p0[0] - endP[0]) + std::fabs(p0[1] - endP[1]) + std::fabs(p0[2] - endP[2]) < 1e-9 && v[0] * endV[0] + v[1] * endV[1] + v[2] * endV[2] > 1 - 1e-12)) push(Prim::stamp(T, p0, v), i, tag);
    double carry = 0;
    path = 0;
    for (int q = qa, qn; q < qb; q = qn) {
      qn = q + 1;
      if (!swing) while (qn < qb && qn - q < 64 && straight(at, q, qn + 1)) qn++;
      D3 a = at(q), b = at(qn);
      if (!swing) { move(g, T, a, b, v, i, tag, rapid, carry); }
      else {  // aksen svinger: små biter med fast akse
        D3 v0 = axis((double)(q - qa) / (qb - qa)), v1 = axis((double)(q - qa + 1) / (qb - qa));
        double c = std::max(-1.0, std::min(1.0, v0[0] * v1[0] + v0[1] * v1[1] + v0[2] * v1[2])), ang = std::acos(c);
        double top = std::max(v0[2] * S.zlo, v0[2] * S.zhi) + S.rmax * std::hypot(v0[0], v0[1]) - std::min(a[0] * v0[0] + a[1] * v0[1] + a[2] * v0[2], b[0] * v0[0] + b[1] * v0[1] + b[2] * v0[2]);
        double reach = std::max(1.0, std::min(T->len, top + ang * S.rmax));
        int n = std::max(1, std::min(2000, (int)std::ceil(ang * reach / (rapid ? 1.0 : 0.04))));
        D3 pa = a;
        for (int k = 1; k <= n; k++) {
          double f = (double)k / n;
          D3 pb = {a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, a[2] + (b[2] - a[2]) * f};
          D3 vm = axis((q - qa + f - 0.5 / n) / (qb - qa)), ve = axis((q - qa + f) / (qb - qa));
          const double pl = std::sqrt((pb[0] - pa[0]) * (pb[0] - pa[0]) + (pb[1] - pa[1]) * (pb[1] - pa[1]) + (pb[2] - pa[2]) * (pb[2] - pa[2])), u0 = path;
          // avtrykkene i enden av biten regnes med til biten
          auto put = [&](Prim p) { if (rapid) { check(std::move(p), i, 0); return; } if (pl > 1e-9) { p.dir = {(pb[0] - pa[0]) / pl, (pb[1] - pa[1]) / pl, (pb[2] - pa[2]) / pl}; p.s0 = u0; p.s1 = u0 + pl; } push(std::move(p), i, tag); };
          if (T->ball && !g.onlyBall) {  // kulen går eksakt mellom sentrene
            D3 vp = axis((q - qa + f - 1.0 / n) / (qb - qa)), A, B;
            for (int z = 0; z < 3; z++) { A[z] = pa[z] + vp[z] * T->A; B[z] = pb[z] + ve[z] * T->A; }
            Prim cp = Prim::capsule(A, B, T->R); cp.v = ve;
            put(std::move(cp));
          }
          if (T->ball && !T->seg.empty()) {
            auto cy = cylOf(T);
            D3 e = {pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2]};
            double al = e[0] * vm[0] + e[1] * vm[1] + e[2] * vm[2], L2 = e[0] * e[0] + e[1] * e[1] + e[2] * e[2];
            if (L2 - al * al > 1e-16) { Prim o = Prim::oblique(cy, pa, pb, vm); put(std::move(o)); }
            put(Prim::stamp(cy, pb, ve));
            path += pl;
          } else {
            move(g, T, pa, pb, vm, i, tag, rapid, carry);
            if (g.onlyBall) {}
            else put(Prim::stamp(T, pb, ve));
          }
          pa = pb;
        }
        v = v1;
      }
    }
    if (!rapid) { endTi = s.ti; endP = at(qb); endV = v; }  // avtrykket her er alt gjort
    if (st && (rapid ? g.full != nullptr : !(d.src == 0 && d.hd <= 0))) bodyCheck(g, s, i, at, qa, qb, [&](double f) { return swing ? axis(blind ? 1 : f) : v; });
  }
  // ligger alle punktene mellom q0 og q1 på en rett linje (1,5 µm)?
  template <class A> static bool straight(A& at, int q0, int q1) {
    D3 a = at(q0), b = at(q1), d = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    double L2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    if (L2 < 1e-12) return false;
    for (int q = q0 + 1; q < q1; q++) {
      D3 p = at(q), w = {p[0] - a[0], p[1] - a[1], p[2] - a[2]};
      double t = (w[0] * d[0] + w[1] * d[1] + w[2] * d[2]) / L2;
      if (t < 0 || t > 1) return false;
      double x = w[0] - t * d[0], y = w[1] - t * d[1], z = w[2] - t * d[2];
      if (x * x + y * y + z * z > 2.25e-6) return false;
    }
    return true;
  }
  std::map<const RevTool*, std::shared_ptr<RevTool>> cyls;
  std::shared_ptr<RevTool> cylOf(const std::shared_ptr<RevTool>& t) {
    auto& c = cyls[t.get()];
    if (!c) { c = std::make_shared<RevTool>(*t); c->ball = false; c->done(); }
    return c;
  }
  // er noen del av bevegelsen i nærheten av emnet?
  template <class A> bool near(A& at, int qa, int qb, const ToolDef& d) const {
    double r = S.rmax + d.R + 1, zl = 1e30, zh = -1e30, xl = 1e30, xh = -1e30, yl = 1e30, yh = -1e30;
    for (int q = qa; q <= qb; q++) { D3 p = at(q); zl = std::min(zl, p[2]); zh = std::max(zh, p[2]); xl = std::min(xl, p[0]); xh = std::max(xh, p[0]); yl = std::min(yl, p[1]); yh = std::max(yh, p[1]); }
    double k = std::max(d.lc, 6 * d.R) + d.R;
    return xl - k < r && xh + k > -r && yl - k < r && yh + k > -r && zl - k < S.zhi + 1 && zh + k > S.zlo - 1;
  }
  template <class A, class V> void bodyCheck(const MillGeo& g, const Step& s, int i, A& at, int qa, int qb, V&& ax) {
    for (int q = qa; q <= qb; q++) {
      D3 p = at(q), v = ax(qb > qa ? (double)(q - qa) / (qb - qa) : 0.0);
      double mv = std::hypot(p[0] - lastP[0], p[1] - lastP[1], p[2] - lastP[2]), tu = v[0] * lastV[0] + v[1] * lastV[1] + v[2] * lastV[2];
      bool end = q == qb && (i + 1 >= (int)m.steps.size() || m.steps[i + 1].t == 0);
      if (lastTi == s.ti && mv < std::max(1.0, g.all->rmax * 0.5) && tu > 0.9994 && !(end && mv > 0.05)) continue;
      lastTi = s.ti; lastP = p; lastV = v;
      if (s.t == 0) { check(Prim::stamp(g.full, p, v), i, 1); continue; }
      if (g.body) check(Prim::stamp(g.body, p, v), i, 1);
      check(Prim::stamp(g.hold, p, v), i, 2);
    }
  }
  void step(int i) {
    const Step& s = m.steps[i];
    if (s.ref) return;
    if (s.t == 0 && !st) return;
    if (st) blind = blindRapid(i);
    if (s.mill) mill(i); else turn(i);
  }
};
}  // namespace

std::vector<std::array<double, 2>> insertPoly(const ToolDef& d, double beta, double e0, double a, double& cz, double& cr, double* tz, double* tr) {
  double R = std::max(0.02, d.R);
  double rn = d.kind == ToolDef::THREAD ? std::min(R, 0.1) : d.shape == 'R' ? std::max(R, d.ic / 2) : R;
  // programmert punkt er den tenkte spissen (hjørnet av omskrevet kvadrat rundt neseradien)
  // retningen til selve platen avgjør hvilke sider den måles på; bare en plate rett langs en akse måles midt på
  double tc = beta + e0 + a / 2, cb = std::cos(tc), sb = std::sin(tc);
  const double lim = 0.2;
  double sz = cb > lim ? 1 : cb < -lim ? -1 : 0, srr = sb > lim ? 1 : sb < -lim ? -1 : 0;
  cz = sz * rn; cr = srr * rn;
  if (tz) *tz = cz;
  if (tr) *tr = cr;
  std::vector<P2> pts;
  if (d.shape == 'R') { circle(pts, cz, cr, rn, 32); return hull(pts); }
  circle(pts, cz, cr, rn);
  double t0 = beta + e0, t1 = t0 + a, tm = (t0 + t1) / 2;
  // kantene tangerer neseradien og møtes i den teoretiske spissen
  double ap = rn / std::sin(std::max(0.05, a / 2)), az = cz - std::cos(tm) * ap, ar = cr - std::sin(tm) * ap;
  double le = d.ic > 0 && d.shape ? insertEdge(d.shape, d.ic) : std::max(12.0, ap * 2);
  // skarp spiss utenfor neseradien skal ikke med: start kantene i tangeringspunktet
  double L = std::max(le, ap * std::cos(a / 2) + 0.1);
  P2 A{az + std::cos(t0) * L, ar + std::sin(t0) * L}, B{az + std::cos(t1) * L, ar + std::sin(t1) * L};
  std::vector<P2> cor = {{az, ar}, A};  // hjørnene i rekkefølge, skarpe
  if (d.ic > 0 && d.shape && d.shape != 'T') {
    double far = d.shape == 'W' ? d.ic / 2 / std::sin(a / 2) + d.ic / 2 : 2 * L * std::cos(a / 2);
    cor.push_back({az + std::cos(tm) * far, ar + std::sin(tm) * far});
  } else if (!(d.ic > 0)) cor.push_back({az + std::cos(tm) * L * 1.05, ar + std::sin(tm) * L * 1.05});
  cor.push_back(B);
  // de andre hjørnene har samme radius som nesen. Er størrelsen ukjent, er formen bare et anslag og blir stående skarp
  for (size_t i = 1; i < cor.size(); i++) {
    const P2 &p = cor[i], &u = cor[i - 1], &v = cor[(i + 1) % cor.size()];
    double x0 = u[0] - p[0], y0 = u[1] - p[1], x1 = v[0] - p[0], y1 = v[1] - p[1];
    const double l0 = std::hypot(x0, y0), l1 = std::hypot(x1, y1);
    const double h = l0 > 1e-9 && l1 > 1e-9 ? std::acos(std::max(-1.0, std::min(1.0, (x0 * x1 + y0 * y1) / l0 / l1))) / 2 : PI / 2, t = rn / std::tan(std::max(0.05, h));
    if (!(d.ic > 0 && d.shape) || h > 75 * DEG || t > 0.45 * std::min(l0, l1)) { pts.push_back(p); continue; }
    x0 /= l0; y0 /= l0; x1 /= l1; y1 /= l1;
    const double m = std::hypot(x0 + x1, y0 + y1), q = rn / std::sin(h);
    circle(pts, p[0] + (x0 + x1) / m * q, p[1] + (y0 + y1) / m * q, rn);
    pts.push_back({p[0] + x0 * t, p[1] + y0 * t}); pts.push_back({p[0] + x1 * t, p[1] + y1 * t});
  }
  if (d.ref == ToolDef::CROSS && d.kind == ToolDef::TURN) {  // målt til ytterpunktene på hele skjæret, på de samme sidene som tuppen
    double mz = 1e30, mr = 1e30;
    for (auto& p : pts) { mz = std::min(mz, sz * p[0]); mr = std::min(mr, srr * p[1]); }
    const double oz = sz * mz, ov = srr * mr;
    for (auto& p : pts) { p[0] -= oz; p[1] -= ov; }
    cz -= oz; cr -= ov;
  }
  return hull(pts);
}

// stikkbredder i handelen: metriske, og tommemål som 3/32 (2,39), 1/8 (3,18) og 3/16 (4,76)
static const double GROOVE_W[] = {1, 1.5, 1.6, 2, 2.39, 2.5, 2.65, 3, 3.18, 4, 4.76, 5, 6, 6.35, 8};

// Dreieoperasjoner: sammenhengende steg i dreiemodus med samme verktøy, spindel og B-vinkel. B som går under matingen
// deler ikke, og ilgang uten mating etterpå hører til operasjonen før.
static std::vector<std::vector<int>> turnOps(const Machine& m) {
  const auto& S = m.steps;
  const int N = (int)S.size();
  std::vector<std::vector<int>> ops;
  for (int i = 0; i < N;) {
    const Step& s = S[i];
    if (s.mill || s.ti < 0 || s.ref) { i++; continue; }
    std::vector<int> st;
    bool fed = false;                // mating siden vinkelen sist ble endret
    size_t cut = 0; int vi = -1;     // der en ny B-vinkel begynte, og steget som gir vinkelen
    for (; i < N && !S[i].mill && S[i].ti == s.ti && S[i].sp == s.sp && S[i].hd == s.hd; i++) {
      if (S[i].ref) continue;
      const bool turned = vi >= 0 && S[i].t == 0 && S[i].hasV && S[vi].hasV && S[i].v[0] * S[vi].v[0] + S[i].v[1] * S[vi].v[1] + S[i].v[2] * S[vi].v[2] < std::cos(0.5 * DEG);
      if (turned) { if (fed) cut = st.size(); fed = false; vi = i; }
      st.push_back(i);
      if (S[i].t > 0) {
        if (!fed) vi = i;
        if (!fed && cut > 0) { ops.emplace_back(st.begin(), st.begin() + (long)cut); st.erase(st.begin(), st.begin() + (long)cut); cut = 0; }
        fed = true;
      } else if (vi < 0) vi = i;
    }
    ops.push_back(std::move(st));
  }
  return ops;
}

/* ---------- Stikkstål uten oppgitt bredde og hjørne ----------
   Programmet røper mer enn sidesteget. To ting brukes:
   1. En flate som dreies ferdig etter stikkingen, må fortsatt ha materiale. Ville platen ha tatt bort hele flaten,
      er det feil hjørne som er antatt.
   2. Er sporet grovstukket med ett stål og slettet med et annet, er sletterommet likt på begge veggene og i bunnen.
      Det gir bredden på begge når hjørnet er kjent på det ene. */
void inferGrooves(const Machine& m, std::vector<ToolDef>& defs) {
  // Retninger i planet: t langs holderen (mot holderen er positivt) og u på tvers. Platen dekker [u - lo, u + hi].
  struct Op { int g, ti, sp, first; double ez, er, pz, pr, w; std::vector<std::array<double, 4>> feed; };  // feed: t0, u0, t1, u1
  struct Wall { double len; double lo[3], hi[3]; };  // største lo og hi som lar punktene på flaten stå igjen
  struct Group { std::vector<int> ti; std::vector<Wall> walls; std::vector<int> ops; bool fixed = false, sure = false, width = false; double w = 0; int ref = 0; };
  std::vector<Group> G;
  std::vector<int> gOf(defs.size(), -1);
  for (size_t i = 0; i < defs.size() && i < m.tools.size(); i++) {
    if (defs[i].kind != ToolDef::GROOVE) continue;
    size_t k = 0;
    for (; k < G.size(); k++) { const ToolDef& d = defs[G[k].ti[0]]; if (m.tools[G[k].ti[0]].T == m.tools[i].T && d.R == defs[i].R && d.w == defs[i].w && d.src == defs[i].src && d.ref == defs[i].ref && d.sa == defs[i].sa && d.saSide == defs[i].saSide) break; }
    if (k == G.size()) { G.emplace_back(); G[k].fixed = defs[i].src == 2 && defs[i].w > 0; G[k].width = defs[i].w > 0 || defs[i].R > 0.7; G[k].w = defs[i].w; G[k].ref = defs[i].ref; }
    G[k].ti.push_back((int)i);
    gOf[i] = (int)k;
  }
  if (G.empty()) return;
  const auto all = turnOps(m);
  auto zr = [&](int k) { return P2{m.pts[k * 3 + 2], std::hypot(m.pts[k * 3], m.pts[k * 3 + 1])}; };
  std::vector<Op> ops;
  for (auto& st : all) {
    const Step& s0 = m.steps[st.front()];
    if (s0.ti >= (int)gOf.size() || gOf[s0.ti] < 0) continue;
    TurnShape sh = makeTurnShape(defs[s0.ti], m, st);
    Op o;
    o.g = gOf[s0.ti]; o.ti = s0.ti; o.sp = s0.sp; o.first = st.front(); o.w = sh.w;
    o.ez = std::cos(sh.beta); o.er = std::sin(sh.beta);
    grooveSide(o.ez, o.er, o.pz, o.pr);
    for (int i : st) if (m.steps[i].t > 0) for (int k = m.steps[i].a; k < m.steps[i].b; k++) {
      P2 a = zr(k), b = zr(k + 1);
      o.feed.push_back({a[0] * o.ez + a[1] * o.er, a[0] * o.pz + a[1] * o.pr, b[0] * o.ez + b[1] * o.er, b[0] * o.pz + b[1] * o.pr});
    }
    if (o.feed.empty()) continue;
    G[o.g].ops.push_back((int)ops.size());
    ops.push_back(std::move(o));
  }
  // 1. flater som dreies etter stikkingen: hvor langt til hver side kan platen rekke uten å ta bort punktet?
  const double tol = 0.1;
  size_t work = 0;
  for (auto& o : ops) {
    if (G[o.g].fixed) continue;
    for (auto& st : all) {
      const Step& s0 = m.steps[st.front()];
      if (st.front() < o.first || s0.sp != o.sp || s0.ti >= (int)defs.size() || defs[s0.ti].kind != ToolDef::TURN) continue;
      for (int i : st) {
        const Step& s = m.steps[i];
        if (s.t != 1) continue;
        P2 a = zr(s.a), b = zr(s.b);
        double dz = std::fabs(b[0] - a[0]), dr = std::fabs(b[1] - a[1]);
        if (dz + dr < 0.5 || std::min(dz, dr) > 1e-3) continue;  // bare rette flater: der er banen selve flaten
        if ((work += o.feed.size()) > 10000000) return;          // svært langt program: behold standard
        Wall w{dz + dr, {}, {}};
        for (int k = 0; k < 3; k++) {
          double f = 0.1 + 0.4 * k, z = a[0] + (b[0] - a[0]) * f, r = a[1] + (b[1] - a[1]) * f;
          double t = z * o.ez + r * o.er - tol, u = z * o.pz + r * o.pr;
          w.lo[k] = w.hi[k] = 1e9;
          for (auto& q : o.feed) {  // den delen av banen som går dypere enn punktet
            double t0 = q[0], u0 = q[1], t1 = q[2], u1 = q[3];
            if (t0 >= t && t1 >= t) continue;
            if (t0 > t) { u0 += (u1 - u0) * (t - t0) / (t1 - t0); } else if (t1 > t) { u1 = u0 + (u1 - u0) * (t - t0) / (t1 - t0); }
            double mn = std::min(u0, u1) - u, mx = std::max(u0, u1) - u;
            if (mx >= 0) w.lo[k] = std::min(w.lo[k], std::max(0.0, mn) + tol);
            if (mn <= 0) w.hi[k] = std::min(w.hi[k], std::max(0.0, -mx) + tol);
          }
        }
        G[o.g].walls.push_back(w);
      }
    }
  }
  auto lo = [](double w, int ref) { return ref == 1 ? w : ref == 2 ? 0 : w / 2; };
  auto gone = [&](const Group& g, double w, int ref) {  // mm flate som platen ville ha tatt bort helt
    double L = 0, a = lo(w, ref), b = w - a;
    for (auto& q : g.walls) { bool all3 = true; for (int k = 0; k < 3; k++) all3 = all3 && (a > q.lo[k] || b > q.hi[k]); if (all3) L += q.len; }
    return L;
  };
  for (auto& g : G) {
    if (g.fixed) { g.sure = true; continue; }
    if (g.ops.empty() || g.ref != 0) continue;
    double w = 1e9;
    for (int o : g.ops) w = std::min(w, ops[o].w);
    double c[3];
    for (int r = 0; r < 3; r++) c[r] = gone(g, w, r);
    int r = c[1] < c[2] ? 1 : 2;
    if (c[0] < c[r] + 0.5 || std::fabs(c[1] - c[2]) < 0.5) continue;  // ingenting taler mot midten, eller begge hjørner er like gode
    g.ref = r; g.w = w; g.sure = true;
  }
  // 2. samme spor grovstukket og slettet med hvert sitt stål
  struct Slot { double a, b, t, step; };  // ytterste programmerte punkter i bunnen, dybde og største sidesteg
  auto slots = [&](const Op& o) {
    std::vector<P2> iv;  // u-intervaller, og så dypeste punkt per spor
    for (auto& q : o.feed) iv.push_back({std::min(q[1], q[3]), std::max(q[1], q[3])});
    std::sort(iv.begin(), iv.end());
    std::vector<Slot> r;
    double a = iv[0][0], b = iv[0][1];
    auto close = [&]() {
      Slot s{1e30, -1e30, 1e30, 0};
      std::vector<double> us;
      for (auto& q : o.feed) if (std::min(q[1], q[3]) >= a - 1e-9 && std::max(q[1], q[3]) <= b + 1e-9) s.t = std::min({s.t, q[0], q[2]});
      for (auto& q : o.feed) if (std::min(q[1], q[3]) >= a - 1e-9 && std::max(q[1], q[3]) <= b + 1e-9) for (int k = 0; k < 4; k += 2) if (q[k] < s.t + 0.5) us.push_back(q[k + 1]);
      std::sort(us.begin(), us.end());
      s.a = us.front(); s.b = us.back();
      for (size_t i = 1; i < us.size(); i++) s.step = std::max(s.step, us[i] - us[i - 1]);
      r.push_back(s);
    };
    for (auto& v : iv) { if (v[0] > b + 3) { close(); a = v[0]; b = v[1]; } b = std::max(b, v[1]); }
    close();
    return r;
  };
  auto widths = [&](const Group& g) {
    std::vector<double> W;
    const ToolDef& d = defs[g.ti[0]];
    if (d.w > 0) return std::vector<double>{d.w};
    if (d.R > 0.7) return std::vector<double>{2 * d.R};
    for (double w : GROOVE_W) if (w >= 2 * d.R - 1e-6) W.push_back(w);
    return W;
  };
  for (size_t ia = 0; ia < ops.size(); ia++) for (size_t ib = ia + 1; ib < ops.size(); ib++) {
    const Op &A = ops[ia], &B = ops[ib];
    Group &ga = G[A.g], &gb = G[B.g];
    if (A.g == B.g || A.sp != B.sp || std::fabs(A.ez - B.ez) + std::fabs(A.er - B.er) > 1e-3 || !(ga.sure || gb.sure) || (ga.width && gb.width)) continue;
    for (auto& p : slots(A)) for (auto& q : slots(B)) {
      double ab = p.t - q.t;  // sletterom i bunnen
      double both = std::min(p.b, q.b) - std::max(p.a, q.a);
      if (ab < 0.02 || ab > 0.6 || p.step <= 0 || both < 0.6 * (p.b - p.a) || both < 0.6 * (q.b - q.a) || both < 1) continue;
      struct Fit { double e, x, y; int i, j; };
      std::vector<Fit> fits;
      for (double x : widths(ga)) for (double y : widths(gb)) for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) {
        if (ga.sure && (i != ga.ref || (ga.width && x != ga.w))) continue;
        if (gb.sure && (j != gb.ref || (gb.width && y != gb.w))) continue;
        if (p.step > 0.95 * x || p.step < 0.45 * x) continue;
        double in = p.a - lo(x, i) - (q.a - lo(y, j)), out = q.b + y - lo(y, j) - (p.b + x - lo(x, i));
        double e = std::max(std::fabs(in - ab), std::fabs(out - ab));
        if (e > 0.12 || gone(ga, x, i) > gone(ga, x, ga.ref) + 0.5 || gone(gb, y, j) > gone(gb, y, gb.ref) + 0.5) continue;
        fits.push_back({e, x, y, i, j});
      }
      // har begge samme hjørne, gir veggene bare forskjellen i bredde. Da passer flere par, og ingen av dem velges.
      std::sort(fits.begin(), fits.end(), [](const Fit& a, const Fit& b) { return a.e < b.e; });
      if (fits.empty() || fits[0].e > 0.06 || (fits.size() > 1 && fits[1].e < fits[0].e + 0.05)) continue;
      const double wa = fits[0].x, wb = fits[0].y;
      const int ra = fits[0].i, rb = fits[0].j;
      if (!ga.fixed) { ga.w = wa; ga.ref = ra; }
      if (!gb.fixed) { gb.w = wb; gb.ref = rb; }
      ga.sure = gb.sure = ga.width = gb.width = true;
    }
  }
  for (auto& g : G) if (g.sure && !g.fixed) for (int i : g.ti) { defs[i].w = g.w; defs[i].ref = g.ref; defs[i].inferred = g.width ? 2 : 1; }
}

bool fitGroove(const SolidRun& run, const Machine& m, const std::vector<int>& ti, const std::function<float(double, double)>& dist, ToolDef& d) {
  if (d.kind != ToolDef::GROOVE) return false;
  std::vector<std::vector<int>> ops;  // steg per operasjon
  for (size_t k = 0; k < run.shapes.size(); k++) {
    if (std::find(ti.begin(), ti.end(), run.shapes[k].tool) == ti.end()) continue;
    std::vector<int> st;
    for (size_t i = 0; i < run.shapeOf.size(); i++) if (run.shapeOf[i] == (int)k) st.push_back((int)i);
    if (!st.empty()) ops.push_back(std::move(st));
  }
  std::vector<double> W(std::begin(GROOVE_W), std::end(GROOVE_W));
  if (std::find_if(W.begin(), W.end(), [&](double w) { return std::fabs(w - 2 * d.R) < 0.01; }) == W.end() && d.R > 0.7) W.push_back(2 * d.R);
  bool found = false;
  ToolDef top = d;
  struct Cand { double w; int ref; double deep, bad, mean; };
  std::vector<Cand> cand;
  for (double w : W) for (int ref = 0; ref < 3; ref++) {
    if (w < 2 * d.R - 1e-6) continue;
    ToolDef c = d; c.w = w; c.ref = ref;
    double sum = 0, deep = 0; int n = 0, bad = 0;
    for (auto& st : ops) {
      if (deep <= -0.6) break;
      TurnShape sh = makeTurnShape(c, m, st);
      const double ez = std::cos(sh.beta), er = std::sin(sh.beta);
      // punkter på skjæret: bunnen, hjørnene og 1,5 mm opp langs sidene
      std::vector<P2> pts;
      for (size_t i = 0; i < sh.poly.size(); i++) {
        const P2 &a = sh.poly[i], &b = sh.poly[(i + 1) % sh.poly.size()];
        int k = std::max(1, (int)std::ceil(std::hypot(b[0] - a[0], b[1] - a[1]) / 0.35));
        for (int q = 0; q < k; q++) { P2 p{a[0] + (b[0] - a[0]) * q / k, a[1] + (b[1] - a[1]) * q / k}; if (p[0] * ez + p[1] * er < std::max(1.5, d.R + 0.5)) pts.push_back(p); }
      }
      double len = 0;
      auto sl = [&](int i) { const Step& s = m.steps[i]; return std::hypot(m.pts[s.b * 3 + 2] - m.pts[s.a * 3 + 2], std::hypot(m.pts[s.b * 3], m.pts[s.b * 3 + 1]) - std::hypot(m.pts[s.a * 3], m.pts[s.a * 3 + 1])); };
      for (int i : st) if (m.steps[i].t > 0) len += sl(i);
      double step = std::max(0.15, len / 300), acc = step;
      for (int i : st) {
        const Step& s = m.steps[i];
        if (s.t == 0 || s.ref) continue;
        double shift = s.sp == 2 && run.xf.on ? -run.xf.L : 0;
        for (int q = s.a; q < s.b; q++) {
          double z0 = m.pts[q * 3 + 2] + shift, r0 = std::hypot(m.pts[q * 3], m.pts[q * 3 + 1]), z1 = m.pts[(q + 1) * 3 + 2] + shift, r1 = std::hypot(m.pts[(q + 1) * 3], m.pts[(q + 1) * 3 + 1]), L = std::hypot(z1 - z0, r1 - r0);
          if (L < 1e-6) continue;
          const double keep = acc;
          bool ends = false;  // endepunktene avgjør om skjæret går klar av veggene
          for (; (acc <= L || !ends) && deep > -0.6; acc += step) {  // langt inne i modellen: bredden er uansett ute
            if (acc > L) { ends = true; acc = L; }
            double z = z0 + (z1 - z0) * acc / L, r = r0 + (r1 - r0) * acc / L, lo = 1e9;
            for (auto& p : pts) if (r + p[1] > 0) lo = std::min(lo, (double)dist(z + p[0], r + p[1]));
            n++;
            deep = std::min(deep, lo);
            if (lo < -0.08) bad++; else sum += std::min(1.0, std::max(0.0, lo));
          }
          acc = keep > L ? keep - L : step - std::fmod(L - keep, step);
        }
      }
    }
    if (n >= 5) cand.push_back({w, ref, deep, (double)bad / n, sum / n});
  }
  if (cand.empty()) return false;
  // hjørnet som går dårligst klart, faller ut: sammenlign den dypeste overskridelsen med den smaleste platen
  double lim = -1e9, lb = 1e9;
  for (auto& c : cand) lim = std::max(lim, c.deep);
  if (lim < -0.35) return false;
  for (auto& c : cand) if (c.deep > lim - 0.06) lb = std::min(lb, c.bad);
  double score = -1;
  for (auto& c : cand) {
    if (c.deep < lim - 0.06 || c.bad > lb + 0.06) continue;
    // den bredeste som går klar; full radius går foran
    double q = c.w + (std::fabs(c.w - 2 * d.R) < 0.01 && d.R > 0.7 ? 100 : 0) - 0.01 * c.mean;
    if (q > score) { score = q; top.w = c.w; top.ref = c.ref; found = true; }
  }
  if (found) d = top;
  return found;
}

/* ---------- Det som kontrolleres i ilgang ---------- */
// Dreiestål: platen når størrelsen er kjent, ellers nesen med en radius som er stor nok til å gi utslag, flyttet så tuppen står i samme punkt
static void rapidShape(TurnShape& sh, const ToolDef& d, double h) {
  if (d.kind == ToolDef::GROOVE) return;  // laget i makeTurnShape
  if (d.known && d.ic > 0) { sh.rap = {sh.poly}; return; }
  const double R = std::max({std::min(d.R, 2.0), 0.5, h}), rn = std::max(std::fabs(sh.tz), std::fabs(sh.tr)), k = rn > 0 ? std::max(0.0, R - rn) / rn : 0;
  std::vector<P2> q;
  circle(q, sh.cz + sh.tz * k, sh.cr + sh.tr * k, R, 12);
  q = hull(q);
  // ikke utenfor platen: ellers treffer en spiss plate sidene i sitt eget spor på vei ut når rutene er store
  std::vector<P2> p = sh.poly;
  for (size_t i = 0; i < q.size() && p.size() > 2; i++) { const P2 &a = q[i], &b = q[(i + 1) % q.size()], n{a[1] - b[1], b[0] - a[0]}; p = keep(p, n, n[0] * a[0] + n[1] * a[1]); }
  sh.rap = {p.size() > 2 ? hull(p) : q};
}
// Bor, brotsj og tapp i senter: skjæret, og skaft og holder bak det. Skaftet bare når skjærlengden er oppgitt, som ved fresing
static void centerTool(TurnShape& sh, const ToolDef& d, double h) {
  const double e = std::cos(sh.beta) >= 0 ? 1 : -1;
  auto box = [&](double a0, double a1, double r0, double r1) { return hull({{e * a0, r0}, {e * a1, r0}, {e * a1, r1}, {e * a0, r1}}); };
  sh.rap = {sh.poly};
  if (!d.known) {  // ukjent diameter: bare midten, og ikke mer enn verktøyet selv tar. Ellers treffer det bunnen og veggen i sitt eget hull når rutene er store
    const double r = 0.5 + 0.4 * h;
    double rm = 0;
    for (auto& p : sh.poly) rm = std::max(rm, p[1]);
    sh.rap = {rm > r ? keep(keep(keep(sh.poly, {0, 1}, 0), {0, -1}, -r), {-e, 0}, -5) : box(0.1, 5, 0, r)};
  }
  const ToolBody b = toolBody(d);
  sh.est = b.est;
  if (d.src == 0 && d.hd <= 0) return;  // ukjent verktøy
  for (auto& q : b.seg) if (q.part == ToolBody::HOLDER || d.lc > 0 || d.neck > 0) sh.body.push_back(box(q.a0, q.a1, 0, std::max(q.r0, q.r1)));
}
// Peker verken inn- eller utkjøringen på tvers, avgjør emnet: står skjæret inne i et hull når operasjonen starter?
// Da er det hull i midten, og mer materiale utenfor første kutt enn innenfor.
static bool cutsInside(const Solid& S, const Machine& m, const std::vector<int>& steps, const SubXf& xf) {
  for (int i : steps) {
    const Step& s = m.steps[i];
    const double *a = &m.pts[(size_t)s.a * 3], *b = &m.pts[(size_t)s.b * 3], r0 = std::fabs(sr(a[0], a[1])), r1 = std::fabs(sr(b[0], b[1]));
    if (s.t == 0 || std::fabs(b[2] - a[2]) < std::max(1.0, 3 * std::fabs(r1 - r0))) continue;
    int vote = 0;
    for (double f : {0.1, 0.3, 0.5, 0.7, 0.9}) {
      const double z = a[2] + (b[2] - a[2]) * f - (s.sp == 2 && xf.on ? xf.L : 0), r = r0 + (r1 - r0) * f;
      const Solid::End* e = nullptr;
      const Solid::Ray* q = S.ray(0, (int)std::lround((z - S.o[2]) / S.h), (int)std::lround(-S.o[1] / S.h), &e);
      if (!q || !q->n) continue;
      double in = 0, out = 0;
      for (int k = 0; k < q->n; k++) {
        const double x0 = e[2 * k].p, x1 = e[2 * k + 1].p;
        if (x0 < 0 && x1 > 0) in = 1e9;
        in += std::max(0.0, std::min(x1, r) - std::max(x0, 0.0)); out += std::max(0.0, x1 - std::max(x0, r));
      }
      vote += out > in + 0.5 ? 1 : -1;
    }
    return vote > 0;
  }
  return false;
}

// Delen som er stukket av, er med videre bare når den andre spindelen har tatt den (1). Ellers faller den ned (0).
// Er hovedspindelen ferdig, er delen kjørt bort fra stangen (2). Blir stangen stående noen millimeter bak delen, treffer verktøyene den
static int subLater(const SolidRun& run, const Machine& m, int i) {
  if (!run.xf.on) return 0;
  bool sub = false, main = false, here = false;
  for (size_t k = m.steps.size(); k-- > (size_t)i && !(sub && main);) { const Step& s = m.steps[k]; if (s.sp == 2) sub = true; else if (s.t > 0 && !s.ref) main = true; }
  // verktøyet kan kjøre til referansepunktet («G53 X0.») før M902 velger andre spindel: det er hele operasjonen som teller
  for (size_t k = (size_t)i; k < m.steps.size() && m.steps[k].ti == m.steps[(size_t)i].ti && !here; k++) here = m.steps[k].sp == 2;
  return !sub ? 0 : main || !here ? 1 : 2;
}
namespace {
struct Mix {
  uint64_t h = 1469598103934665603ull;
  void put(double x) { uint64_t b; std::memcpy(&b, &x, sizeof b); h = (h ^ b) * 0x9E3779B97F4A7C15ull; h ^= h >> 29; }
  template <class... A> void all(A... a) { (put((double)a), ...); }
  void text(const std::string& s) { put((double)s.size()); for (char c : s) put((double)c); }
};
}  // namespace
uint64_t solidPath(const Machine& m) {
  Mix k;
  k.all(m.steps.size(), m.tools.size());
  for (auto& s : m.steps) {
    k.all(s.t, s.ref, s.dir, s.corner, s.a, s.b, s.T, s.len, s.B, s.C, s.hasV, s.v[0], s.v[1], s.v[2], s.rotV, s.a0, s.a1, s.b0, s.b1, s.hd, s.sp, s.k, s.ti, s.tcp, s.mill, s.comp, s.plane, s.cyl);
    if (s.t == 4) k.all(s.F, s.rpm);  // stigningen
  }
  for (double x : m.pts) k.put(x);
  for (auto& t : m.tools) k.put(t.T);
  return k.h;
}
uint64_t solidKey(const SolidRun& run, const std::string& stock) {
  Mix k;
  k.all((uint32_t)run.path, (uint32_t)(run.path >> 32));
  k.text(stock);
  for (auto& d : run.defs) {
    k.all(d.kind, d.R, d.ang, d.w, d.known, d.angText, d.shape, d.ic, d.kr, d.face, d.ref, d.inferred, d.sa, d.saSide, d.cr, d.lc, d.tip, d.neck, d.rot, d.z, d.comp, d.dr, d.hd, d.out, d.src, d.bare);
    k.text(d.name);
  }
  for (auto& c : run.comp) { k.all(c.step0, c.step1, c.st.size()); for (float x : c.p) k.put(x); for (int i : c.st) k.put(i); }
  return k.h;
}
void runSolid(SolidRun& run, const Machine& m) {
  auto t0 = std::chrono::steady_clock::now();
  const auto& S0 = m.steps;
  int N = (int)S0.size();
  run.shapeOf.assign(N, -1);
  run.shapes.clear(); run.hits.clear(); run.bodyHits.clear(); run.estHits.clear(); run.fixHits.clear(); run.fixEst.clear(); run.ck.clear(); run.skipped = 0;
  run.reach.assign(run.defs.size(), 0);
  if (!run.start.ok) { run.done = true; return; }
  run.compOf.clear();
  for (auto& c : run.comp) {
    auto pt = [&](size_t k) { return std::array<double, 3>{c.p[k * 3], c.p[k * 3 + 1], c.p[k * 3 + 2]}; };
    for (size_t k = 0; k < c.st.size(); k++) {
      auto& v = run.compOf[c.st[k]];
      if (v.empty() && k > 0) v.push_back(pt(k - 1));
      v.push_back(pt(k));
    }
  }
  for (auto it = run.compOf.begin(); it != run.compOf.end();) if (it->second.size() < 2 || it->first < 0 || it->first >= N) it = run.compOf.erase(it); else ++it;
  auto shape = [&](const std::vector<int>& st, bool inner) {
    const Step& s = cutStep(m, st);
    double rmin = 1e30, zl = 1e30, zh = -1e30;
    for (int q : st) if (S0[q].t > 0) for (int k = S0[q].a; k <= S0[q].b; k++) { rmin = std::min(rmin, std::hypot(m.pts[k * 3], m.pts[k * 3 + 1])); zl = std::min(zl, m.pts[k * 3 + 2]); zh = std::max(zh, m.pts[k * 3 + 2]); }
    const ToolDef& d = run.defs[s.ti];
    TurnShape sh = makeTurnShape(d, m, st, inner);
    if (d.round() || (d.kind == ToolDef::UNKNOWN && sh.tz == 0 && sh.tr == 0)) centerTool(sh, d, run.start.h);  // et ukjent verktøy på aksen er et bor
    else { circle(sh.nose, sh.cz, sh.cr, std::max(0.05, std::min(d.R, 2.0)), 12); sh.nose = hull(sh.nose); rapidShape(sh, d, run.start.h); addHolder(sh, d, s, rmin, zh - zl); }
    return sh;
  };
  std::vector<char> fedTool(run.defs.size(), 0);  // verktøy med mating et eller annet sted i programmet
  for (auto& s : S0) if (s.t > 0 && !s.ref && s.ti >= 0 && s.ti < (int)fedTool.size()) fedTool[(size_t)s.ti] = 1;
  std::map<int, std::vector<int>> unsure;  // første steg -> operasjoner der bevegelsene ikke viser om skjæret står i et hull
  for (auto& st : turnOps(m)) {
    const int ti = cutStep(m, st).ti;
    bool fed = false;
    for (int q : st) fed = fed || S0[q].t > 0;
    if (ti >= (int)run.defs.size()) continue;
    const ToolDef& d = run.defs[ti];
    // Et verktøy som aldri mates, prøves i ilgang: da er G1 gjerne glemt. Ukjente verktøy er ofte stangstopp og griper, som skal inntil
    const bool idle = !fed && d.kind != ToolDef::UNKNOWN && !d.bare && !fedTool[(size_t)ti];
    if (!fed && !idle) continue;
    run.shapes.push_back(shape(st, false));
    if (idle) { TurnShape& sh = run.shapes.back(); sh.idle = true; sh.hold.clear(); sh.body.clear(); if (!d.round()) sh.rap = {sh.nose = {{-0.5, -0.5}, {0.5, -0.5}, {0.5, 0.5}, {-0.5, 0.5}}}; }
    for (int q : st) run.shapeOf[q] = (int)run.shapes.size() - 1;
    if ((d.kind == ToolDef::TURN || d.kind == ToolDef::UNKNOWN) && std::fabs(std::sin(run.shapes.back().beta)) < 0.35 && insideHole(m, st) == 0) unsure[st.front()] = st;
  }
  Solid cur = run.start;
  // én farge per T-nummer
  run.tagOf.assign(run.defs.size(), 0); run.tagT.assign(1, 0); run.vol.assign(N, 0); run.axv.assign(N, 0); run.cut.assign(N, 0);
  for (size_t i = 0; i < run.defs.size() && i < m.tools.size(); i++) {
    size_t k = 1;
    while (k < run.tagT.size() && run.tagT[k] != m.tools[i].T) k++;
    if (k == run.tagT.size()) run.tagT.push_back(m.tools[i].T);
    run.tagOf[i] = (uint8_t)((k - 1) % 126 + 1);
  }
  const int maxCk = cur.h < 0.3 && cur.bytes() > 60000000 ? 8 : 16;
  Runner R(run, m, cur, &run);
  // Sjekkpunktene følger arbeidet og ikke antall steg, så det tar omtrent like lang tid å hoppe dit man vil. 20 millioner
  // stråler er under et tidels sekund. Blir det for mange sjekkpunkter, fjernes det som lager det minste hullet.
  std::vector<double> done;  // arbeidet ved hvert sjekkpunkt
  auto checkpoint = [&](int i) {
    run.ck.push_back({i, std::make_shared<Solid>(cur)}); done.push_back(R.work);
    if ((int)done.size() <= maxCk) return;
    size_t k = 1;
    for (size_t q = 2; q + 1 < done.size(); q++) if (done[q + 1] - done[q - 1] < done[k + 1] - done[k - 1]) k = q;
    run.ck.erase(run.ck.begin() + (long)k); done.erase(done.begin() + (long)k);
  };
  for (int i = 0; i < N; i++) {
    if (run.cancel) return;
    // samme rekkefølge som i solidAdvance: løse biter fjernes ved hvert verktøyskifte, etter sjekkpunktet
    if (i == 0 || R.work - done.back() >= std::max(2e7, R.work / maxCk)) { R.flush(); if (run.cancel) return; checkpoint(i); }
    if ((i & 63) == 0) run.progress = float(i) / std::max(1, N);
    const Step& s = S0[i];
    if (i > 0 && s.ti != S0[i - 1].ti) R.loose(subLater(run, m, i));
    if (auto u = unsure.find(i); u != unsure.end()) { R.flush(); if (cutsInside(cur, m, u->second, run.xf)) run.shapes[(size_t)run.shapeOf[i]] = shape(u->second, true); }
    if (s.mill && s.t > 0 && !s.ref && (s.ti < 0 || s.ti >= (int)run.defs.size() || !run.defs[s.ti].round())) { run.skipped++; continue; }
    R.step(i);
  }
  R.flush();
  if (run.cancel) return;
  for (int i = 0; i < N; i++) { int h = R.hitMark[i]; if (h & 1) run.hits.push_back(i); if (h & 2) run.bodyHits.push_back(i); if (h & 4) run.estHits.push_back(i); if (h & 8) run.fixHits.push_back(i); else if (h & 16) run.fixEst.push_back(i); }
  run.mark = std::move(R.hitMark);
  run.progress = 1;
  run.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  run.done = true;
}

void solidAdvance(const SolidRun& run, const Machine& m, Solid& cur, int from, int to) {
  Runner R(run, m, cur, nullptr);
  for (int i = std::max(0, from); i < to && i < (int)m.steps.size(); i++) {
    if (i > 0 && m.steps[i].ti != m.steps[i - 1].ti) R.loose(subLater(run, m, i));
    R.step(i);
  }
  R.flush();
}
Solid solidAt(const SolidRun& run, const Machine& m, int pos) {
  if (run.ck.empty()) return run.start;
  pos = std::max(0, std::min(pos, (int)m.steps.size()));
  size_t k = 0;
  for (size_t i = 0; i < run.ck.size(); i++) if (run.ck[i].first <= pos) k = i;
  Solid cur = *run.ck[k].second;
  cur.dirty.clear(); cur.dirtyAll = true;
  solidAdvance(run, m, cur, run.ck[k].first, pos);
  return cur;
}

SolidGuess guessStock(const Machine& m, const std::vector<ToolDef>* defs) {
  SolidGuess g;
  const auto& P = m.pts;
  if (m.md && m.md->mill) {
    // Blokken rundt alt som freses. En kontur går utenfor delen med verktøyradiusen, men et spor eller et hull går inn i den.
    // Derfor regnes det fra senter av fresen og fra kanten av boret, med litt tillegg. Med G41/G42 er det programmerte konturen,
    // og da tas ikke innkjøringen og utkjøringen med. Det er et forslag som skal kontrolleres
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30}, face = -1e30;
    const int N = (int)m.steps.size();
    auto comp = [&](int i) { return i >= 0 && i < N && m.steps[(size_t)i].comp != 40 && m.steps[(size_t)i].t > 0; };
    for (int q = 0; q < N; q++) {
      const Step& s = m.steps[(size_t)q];
      if (s.t == 0 || s.ref) continue;
      const bool c = comp(q);
      if (c ? !comp(q - 1) || !comp(q + 1) : comp(q - 1)) { lo[2] = std::min<double>(lo[2], P[s.b * 3 + 2]); continue; }
      const ToolDef* d = defs && s.ti >= 0 && s.ti < (int)defs->size() ? &(*defs)[(size_t)s.ti] : nullptr;
      const double R = d && d->R > 0 ? d->R : 0;
      const bool side = std::hypot(P[s.b * 3] - P[s.a * 3], P[s.b * 3 + 1] - P[s.a * 3 + 1]) > 1e-3;
      if (side && d && d->kind == ToolDef::FACE) { for (int k = s.a; k <= s.b; k++) face = std::max<double>(face, P[k * 3 + 2]); continue; }  // planfresen går langt utenfor
      for (int k = c ? s.a + 1 : s.a; k <= s.b; k++) {
        const double r = c ? 0 : side ? -R : R;
        for (int i = 0; i < 2; i++) { lo[i] = std::min(lo[i], P[k * 3 + i] - r); hi[i] = std::max(hi[i], P[k * 3 + i] + r); }
        lo[2] = std::min<double>(lo[2], P[k * 3 + 2]); hi[2] = std::max<double>(hi[2], side ? P[k * 3 + 2] : -1e30);
      }
    }
    if (lo[0] >= hi[0] || lo[1] >= hi[1]) for (auto& s : m.steps) if (s.t > 0 && !s.ref) for (int k = s.a; k <= s.b; k++) for (int i = 0; i < 3; i++) { lo[i] = std::min<double>(lo[i], P[k * 3 + i]); hi[i] = std::max<double>(hi[i], P[k * 3 + i]); }  // bare planfresing
    if (lo[0] > hi[0] || lo[1] > hi[1]) return g;
    g.box = true;
    for (int i = 0; i < 2; i++) { g.b[i * 2] = std::floor(lo[i] - 2); g.b[i * 2 + 1] = std::ceil(hi[i] + 2); }
    g.b[5] = face > -1e29 ? face + 1 : std::max(0.0, std::min(hi[2], 5.0));
    g.b[4] = std::floor(std::min(lo[2], g.b[5] - 1));
    return g;
  }
  double rmax = 0, zmax = -1e30, zmin1 = 1e30, zmax2 = -1e30, rmax2 = 0, rface = 0;
  double zbore = 0, zfront = -1e30;  // dypeste boring og fresing, og lengst frem et annet verktøy enn stikkstålet har skåret
  std::vector<double> faceZ, partZ;   // planing, og flater som er stukket
  auto parting = [&](const Step& s) { return defs && s.ti >= 0 && s.ti < (int)defs->size() && (*defs)[(size_t)s.ti].kind == ToolDef::GROOVE; };
  for (auto& s : m.steps) {
    if (s.t == 0 || s.ref) continue;
    if (s.mill) { if (s.sp != 2) for (int k = s.a; k <= s.b; k++) zbore = std::min<double>(zbore, P[k * 3 + 2]); continue; }
    bool axial = true;
    for (int k = s.a; k <= s.b; k++) if (std::fabs(P[k * 3]) > 0.05 || std::fabs(P[k * 3 + 1]) > 0.05) { axial = false; break; }
    for (int k = s.a; k <= s.b; k++) {
      double r = std::hypot(P[k * 3], P[k * 3 + 1]), z = P[k * 3 + 2];
      if (s.sp == 2) { rmax2 = std::max(rmax2, r); if (!axial) zmax2 = std::max(zmax2, z); g.hasSub = true; }
      else { rmax = std::max(rmax, r); zmax = std::max(zmax, z); if (!axial) zmin1 = std::min(zmin1, z); else zbore = std::min(zbore, z); if (!parting(s)) zfront = std::max(zfront, z); }
    }
  }
  // planing: radiell bevegelse ved fast Z over nesten hele flaten
  for (auto& s : m.steps) {
    if (s.t == 0 || s.ref || s.mill || s.sp == 2) continue;
    double z0 = P[s.a * 3 + 2], z1 = P[s.b * 3 + 2], r0 = std::fabs(P[s.a * 3]), r1 = std::fabs(P[s.b * 3]);
    if (std::fabs(z1 - z0) < 1e-3 && std::max(r0, r1) > 0.85 * rmax && std::min(r0, r1) < 0.35 * rmax) { (parting(s) ? partZ : faceZ).push_back(z0); rface = std::max(rface, std::max(r0, r1)); }
  }
  if (rmax <= 0 && rmax2 <= 0) return g;
  // diameter: der planingen starter (første operasjon), ellers største dreieradius på hovedspindelen
  // uten planing: største radius for dreiepass langs Z
  double rpass = 0;
  for (auto& s : m.steps) {
    if (s.t == 0 || s.ref || s.mill || s.sp == 2) continue;
    double dzv = std::fabs(P[s.b * 3 + 2] - P[s.a * 3 + 2]), drv = std::fabs(std::fabs(P[s.b * 3]) - std::fabs(P[s.a * 3]));
    if (dzv > 2 && dzv > 3 * drv) rpass = std::max(rpass, std::max(std::fabs(P[s.a * 3]), std::fabs(P[s.b * 3])));
  }
  g.d = std::ceil(2 * (rface > 0 ? rface : rpass > 0 ? rpass : rmax > 0 ? rmax : rmax2) - 0.05);
  // avstikkingen er baksiden av delen. Den er forkant bare når ingenting er skåret foran den
  if (faceZ.empty() && !partZ.empty() && *std::max_element(partZ.begin(), partZ.end()) > zfront - 0.5) faceZ = partZ;
  std::sort(faceZ.begin(), faceZ.end());
  faceZ.erase(std::unique(faceZ.begin(), faceZ.end(), [](double a, double b) { return std::fabs(a - b) < 1e-3; }), faceZ.end());
  if (faceZ.size() >= 2 && faceZ.back() - faceZ[faceZ.size() - 2] <= 8) g.z = faceZ.back() + (faceZ.back() - faceZ[faceZ.size() - 2]);
  else if (!faceZ.empty()) g.z = faceZ.back() + 1;
  else g.z = 0;
  // ilgang på tvers ved fast Z før første planing: forkanten må ligge under den
  double rr = std::max(rmax, 1.0);
  for (auto& s : m.steps) {
    if (s.sp == 2 || s.mill) continue;
    if (s.t > 0 && !s.ref) break;
    if (s.t != 0 || s.ref) continue;
    double z0 = P[s.a * 3 + 2], z1 = P[s.b * 3 + 2], r0 = std::fabs(P[s.a * 3]), r1 = std::fabs(P[s.b * 3]);
    if (std::fabs(z1 - z0) < 1e-3 && std::max(r0, r1) > 0.5 * rr && std::min(r0, r1) < 0.5 * rr) g.z = std::min(g.z, z0 - 0.2);
  }
  g.z = std::floor(g.z * 10) / 10;
  double main = zmin1 < 1e29 ? -zmin1 : 0, sub = zmax2 > -1e29 ? std::max(0.0, zmax2) : 0;
  if (g.hasSub) {
    g.subL = std::ceil((main + sub) * 2) / 2;
    // gjennomgående hull: boret på hovedspindelen må nå frem til der andre spindel dreier innenfor hullet
    if (defs) {
      double dDepth = 1e30, dR = 0;
      for (auto& s : m.steps) {
        if (s.t == 0 || s.ref || s.sp == 2 || s.ti < 0 || s.ti >= (int)defs->size()) continue;
        const ToolDef& d = (*defs)[s.ti];
        if (d.kind != ToolDef::DRILL) continue;
        bool axial = true;
        for (int k = s.a; k <= s.b; k++) if (std::fabs(P[k * 3]) > 0.05 || std::fabs(P[k * 3 + 1]) > 0.05) { axial = false; break; }
        if (!axial) continue;
        for (int k = s.a; k <= s.b; k++) if (P[k * 3 + 2] < dDepth) { dDepth = P[k * 3 + 2]; dR = d.R; }
      }
      if (dDepth < 0 && dR > 1) {
        double zIn = 1e30;
        // planing utover som starter inne i hullet: hullet må finnes der
        for (size_t i = 0; i < m.steps.size(); i++) {
          const Step& s = m.steps[i];
          if (s.t == 0 || s.ref || s.sp != 2 || s.mill) continue;
          double r0 = std::hypot(P[s.a * 3], P[s.a * 3 + 1]), r1 = std::hypot(P[s.b * 3], P[s.b * 3 + 1]);
          if (r0 < dR - 0.3 && r1 > dR + 1 && std::fabs(P[s.b * 3 + 2] - P[s.a * 3 + 2]) < 0.5) {
            zIn = std::min(zIn, P[s.a * 3 + 2]);
            // kom verktøyet ned i hullet i ilgang, må hullet være åpent hele den veien
            if (i > 0) { const Step& q = m.steps[i - 1]; double rq = std::hypot(P[q.a * 3], P[q.a * 3 + 1]); if (q.t == 0 && !q.ref && q.sp == 2 && std::fabs(rq - r0) < 0.05 && P[q.a * 3 + 2] > zIn - 5) zIn = std::min(zIn, P[q.a * 3 + 2]); }
          }
        }
        if (zIn < 1e29) g.subL = std::min(g.subL, std::floor((zIn - dDepth) * 10) / 10);
      }
    }
    g.l = std::ceil(g.z + g.subL + 1);
  }
  else {  // sier ikke dreiingen noe om lengden, viser boret eller fresen hvor langt inn delen går
    const double inn = g.z + (main < 1 ? std::max(main, -zbore) : main);
    g.l = inn > 0 ? std::ceil(inn + 5) : 50;  // ingenting er skåret bak forkanten: lengden er ukjent
  }
  if (g.l <= 0) g.l = 50;
  return g;
}
