// simuler PROGRAM MASKIN [d l z L steg]: kjør solid-modellen, skriv tid/treff/volum og tegn bilder til $UT. TAG=1 fargelegger etter verktøy.
// testverktøy: kjør solid-modellen og tegn bilder (programvare)
#include "ui/solid.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <cstdlib>
#include <fstream>
#include <sstream>
using namespace nc;
static const char* UT(const char* n) { static std::string b[8]; static int k = 0; const char* d = getenv("UT"); std::string& r = b[k++ % 8]; r = std::string(d ? d : ".") + "/" + n; return r.c_str(); }
struct Img { int w, h; std::vector<float> z; std::vector<unsigned char> c; };
void render(const SolidMesh& M, const char* file, double yaw, double pitch, bool section, int W = 900, int H = 700) {
  // akser: skjerm x, skjerm y, dybde (mot betrakter)
  double cy = cos(yaw), sy = sin(yaw), p = sin(pitch), q = cos(pitch);
  double m0[3] = {0, sy, cy}, m1[3] = {q, -cy * p, sy * p};
  double m2[3] = {m0[1] * m1[2] - m0[2] * m1[1], m0[2] * m1[0] - m0[0] * m1[2], m0[0] * m1[1] - m0[1] * m1[0]};
  size_t nv = M.pos.size() / 3;
  double a0 = 1e30, a1 = -1e30, b0 = 1e30, b1 = -1e30;
  for (size_t i = 0; i < nv; i++) { const float* v = &M.pos[i * 3]; double a = m0[0]*v[0]+m0[1]*v[1]+m0[2]*v[2], b = m1[0]*v[0]+m1[1]*v[1]+m1[2]*v[2]; a0 = std::min(a0,a); a1 = std::max(a1,a); b0 = std::min(b0,b); b1 = std::max(b1,b); }
  double sc = std::min((W - 40) / (a1 - a0), (H - 40) / (b1 - b0));
  Img im{W, H, std::vector<float>(W * H, -1e30f), std::vector<unsigned char>(W * H * 3, 235)};
  for (size_t t = 0; t + 2 < M.idx.size(); t += 3) {
    double X[3], Y[3], Z[3], D[3]; float nn[3][3]; bool cut = false;
    for (int k = 0; k < 3; k++) {
      const float* v = &M.pos[M.idx[t + k] * 3]; const int8_t* n = &M.nrm[M.idx[t + k] * 4];
      X[k] = 20 + (m0[0]*v[0]+m0[1]*v[1]+m0[2]*v[2] - a0) * sc; Y[k] = H - 20 - (m1[0]*v[0]+m1[1]*v[1]+m1[2]*v[2] - b0) * sc;
      Z[k] = m2[0]*v[0]+m2[1]*v[1]+m2[2]*v[2]; D[k] = Z[k];
      for (int j = 0; j < 3; j++) nn[k][j] = n[j] / 127.f;
    }
    (void)cut;
    int x0 = std::max(0, (int)floor(std::min({X[0],X[1],X[2]}))), x1 = std::min(W-1, (int)ceil(std::max({X[0],X[1],X[2]})));
    int y0 = std::max(0, (int)floor(std::min({Y[0],Y[1],Y[2]}))), y1 = std::min(H-1, (int)ceil(std::max({Y[0],Y[1],Y[2]})));
    double den = (Y[1]-Y[2])*(X[0]-X[2]) + (X[2]-X[1])*(Y[0]-Y[2]);
    if (fabs(den) < 1e-12) continue;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
      double px = x + .5, py = y + .5;
      double l0 = ((Y[1]-Y[2])*(px-X[2]) + (X[2]-X[1])*(py-Y[2])) / den, l1 = ((Y[2]-Y[0])*(px-X[2]) + (X[0]-X[2])*(py-Y[2])) / den, l2 = 1 - l0 - l1;
      if (l0 < -1e-6 || l1 < -1e-6 || l2 < -1e-6) continue;
      double z = l0*Z[0]+l1*Z[1]+l2*Z[2];
      // snitt: fjern halvdelen mot betrakteren
      if (section) { double wpos = z; if (wpos > 0) continue; }
      if (z <= im.z[y*W+x]) continue;
      im.z[y*W+x] = (float)z;
      double n[3]; for (int j = 0; j < 3; j++) n[j] = l0*nn[0][j]+l1*nn[1][j]+l2*nn[2][j];
      double nl = sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]) + 1e-9;
      double dd = (n[0]*m2[0]+n[1]*m2[1]+n[2]*m2[2]) / nl;
      unsigned char* o = &im.c[(y*W+x)*3];
      if (dd < 0) { o[0] = 215; o[1] = 120; o[2] = 95; continue; }  // innsiden: snittflate
      double l = 0.25 + 0.75 * dd; if (getenv("TAG")) { int g = M.nrm[M.idx[t] * 4 + 3] & 255; if (g) { double hh = g * 2.399963; for (int j = 0; j < 3; j++) o[j] = (unsigned char)(l * (130 + 110 * cos(hh + j * 2.094))); continue; } }
      o[0] = (unsigned char)std::min(255.0, 120 * l + 40); o[1] = (unsigned char)std::min(255.0, 150 * l + 40); o[2] = (unsigned char)std::min(255.0, 185 * l + 40);
    }
  }
  std::ofstream f(file, std::ios::binary); f << "P6\n" << W << " " << H << "\n255\n"; f.write((char*)im.c.data(), im.c.size());
}
int main(int argc, char** argv) {
  std::ifstream f(argv[1]); std::stringstream ss; ss << f.rdbuf();
  Doc d; d.id = 1; d.name = "t"; d.lines = splitLines(ss.str()); d.ctl = argv[2]; d.lathe = true;
  Opt o; o.tm = timeDefaults(d.ctl); o.tcpT = getenv("TCPT") != nullptr;
  Machine m({&d}, 1, o); m.run(); m.finish();
  Analysis a = analyze(d, {&d});
  auto defs0 = toolDefs(m, &a, {}, {});
  SolidGuess g = guessStock(m, &defs0);
  std::printf("forslag: d %.1f l %.1f z %.1f subL %.1f sub %d\n", g.d, g.l, g.z, g.subL, g.hasSub);
  double D = argc > 3 ? atof(argv[3]) : g.d, L = argc > 4 ? atof(argv[4]) : g.l, Z = argc > 5 ? atof(argv[5]) : g.z, SL = argc > 6 ? atof(argv[6]) : g.subL;
  int upto = argc > 7 ? atoi(argv[7]) : -1;
  SolidRun run;
  std::vector<std::string> names, texts;
  run.defs = toolDefs(m, &a, {}, {}, &names, &texts);inferGrooves(m,run.defs);
  for (size_t i = 0; i < run.defs.size(); i++) std::printf("  %-10s %-12s R%.2f ang %.0f w %.1f  [%s]\n", names[i].c_str(), toolKindName(run.defs[i].kind), run.defs[i].R, run.defs[i].ang, run.defs[i].w, texts[i].c_str());
  run.xf.L = SL;
  if (g.box && argc <= 3) run.start.initBox(g.b[0], g.b[1], g.b[2], g.b[3], g.b[4], g.b[5]); else run.start.initCyl(Z, L, D, 0);
  std::printf("rutenett %d x %d x %d, h %.3f, %.0f MB\n", run.start.n[0], run.start.n[1], run.start.n[2], run.start.h, run.start.bytes()/1e6);
  double v0 = run.start.volume();
  {std::vector<ToolInfo> TI(run.defs.size());for(size_t q=0;q<TI.size();q++){TI[q].geo.r=compRadius(run.defs[q]);TI[q].geo.comp=run.defs[q].comp;}run.comp=compensate(m,TI);} runSolid(run, m);
  std::printf("tid %.0f ms, kropp %zu, anslått %zu, treff %zu, utelatt %d, sjekkpunkter %zu\n", run.ms, run.bodyHits.size(), run.estHits.size(), run.hits.size(), run.skipped, run.ck.size());
  for (size_t k = 0; k < run.hits.size() && k < 15; k++) { auto& s = m.steps[run.hits[k]]; std::printf("  treff linje %d sp%d mill%d: %s\n", s.line + 1, s.sp, s.mill, d.lines[s.line].c_str()); }
  for (size_t k = 0; k < run.shapes.size(); k++) { auto& h=run.shapes[k]; auto& D=run.defs[h.tool]; if (D.kind>2) continue; int l=0; for (size_t i=0;i<run.shapeOf.size();i++) if (run.shapeOf[i]==(int)k){auto&q=m.steps[i];l=q.line+1;std::printf("   v %d %.2f %.2f %.2f B%.1f",q.hasV,q.v[0],q.v[1],q.v[2],m.tools[h.tool].B);break;}
    // kantvinkler
    double lo=1e9,hi=-1e9; double cb=std::cos(h.beta),sb=std::sin(h.beta); for(auto&p:h.poly){double dz=p[0]-h.cz,dr=p[1]-h.cr; if(std::hypot(dz,dr)<6) continue; double a=std::atan2(dr*cb-dz*sb,dz*cb+dr*sb); lo=std::min(lo,a);hi=std::max(hi,a);} 
    std::printf("  form %zu linje %d %s [%s] beta %.0f kanter %.0f..%.0f i kontur %.2f mm w %.2f\n",k,l,names[h.tool].c_str(),texts[h.tool].c_str(),h.beta*57.3,(h.beta+lo)*57.3,(h.beta+hi)*57.3,h.gouge,h.w); }
  auto t0 = std::chrono::steady_clock::now();
  Solid e = upto >= 0 ? solidAt(run, m, upto) : solidAt(run, m, m.steps.size());
  auto t1 = std::chrono::steady_clock::now();
  SolidMesh M; meshSolid(e, M);
  auto t2 = std::chrono::steady_clock::now();
  std::printf("volum %.0f -> %.0f cm3, solidAt %.0f ms, mesh %.0f ms, %zu trekanter\n", v0 / 1000, e.volume() / 1000, std::chrono::duration<double, std::milli>(t1 - t0).count(), std::chrono::duration<double, std::milli>(t2 - t1).count(), M.idx.size() / 3);
  if (getenv("TAG")) { for (size_t k = 1; k < run.tagT.size(); k++) { double hh = k * 2.399963; printf("farge %zu T%g %02x%02x%02x\n", k, run.tagT[k], (int)(130 + 110 * cos(hh)), (int)(130 + 110 * cos(hh + 2.094)), (int)(130 + 110 * cos(hh + 4.188))); } render(M, UT("tg1.ppm"), 2.4, -0.7, false, 1400, 1100); render(M, UT("tg2.ppm"), -0.6, -0.7, false, 1400, 1100); return 0; }
  render(M, UT("sv_zx.ppm"), 0, 0, true, 1800, 1400);
  render(M, UT("sv_3d.ppm"), -0.6, 0.95, false, 1800, 1400);
  render(M, UT("sv_3d2.ppm"), 2.4, 0.6, false);
}
