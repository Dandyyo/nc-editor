#include "index.h"
#include "i18n.h"
#include "osp.h"

#include <algorithm>
#include <cstring>
#include <mutex>

namespace nc {

std::string normCtl(const std::string& c) {
  if (c == "mill" || c == "mazt") return "maz";
  if (c == "lathe") return "fl";
  return c;
}
ProgId pidNum(long long n) { ProgId p; p.has = true; p.n = n; return p; }

static IndexP index0(const Doc& doc) {
  auto ixp = std::make_shared<Index>();
  Index& ix = *ixp;
  ix.doc = &doc; ix.docId = doc.id; ix.docName = doc.name; ix.ctl = ctlOf(doc);
  ix.bl.reserve(doc.lines.size());
  const MachineDef& md = machineDef(ix.ctl);
  if (md.osp) {
    std::vector<OspNote> nt;
    for (auto& t : ospLines(doc.lines, md.mill, md.g109, nt)) ix.bl.push_back(parse(t));
    for (auto& x : nt) ix.probs.push_back({0, x.line, "advarsel", x.msg});
  } else for (auto& t : doc.lines) ix.bl.push_back(parse(t));
  Prog* cur = nullptr;
  for (int i = 0; i < (int)ix.bl.size(); i++) {
    const Block& b = *ix.bl[i];
    if (b.o.has) {
      if (cur) cur->end = i;
      Prog p; p.o = b.o; p.start = i; p.end = (int)ix.bl.size(); p.title = b.cm.empty() ? "" : trim(b.cm[0].t);
      ix.progs.push_back(std::move(p)); cur = &ix.progs.back();
    } else if (!cur && !b.empty) {
      Prog p; p.start = i; p.end = (int)ix.bl.size();
      // O?(\d{1,8})(?:\.\w+)?$ i filnavnet
      std::string nm = doc.name;
      auto dot = nm.rfind('.');
      std::string base = nm;
      if (dot != std::string::npos) {
        bool w = dot + 1 < nm.size();
        for (size_t k = dot + 1; k < nm.size(); k++) if (!(isAlpha(nm[k]) || isDig(nm[k]) || nm[k] == '_')) w = false;
        if (w) base = nm.substr(0, dot);
      }
      int k = (int)base.size();
      while (k > 0 && isDig(base[k - 1]) && (int)base.size() - k < 8) k--;
      if (k < (int)base.size()) { p.hasFo = true; p.fo = toLL(base.substr(k)); }
      ix.progs.push_back(std::move(p)); cur = &ix.progs.back();
    }
  }
  const bool maz = md.mazatrol;
  int dmax = maz ? 127 : 3;
  bool par = false; int inl = -9;
  for (auto& pr : ix.progs) {
    struct D { long long d; int i; };
    std::vector<D> st;
    struct F { int i; int e = -1; };
    std::vector<F> fs;
    for (int i = pr.start; i < pr.end; i++) {
      const Block& b = *ix.bl[i];
      if (b.hasG(110)) par = false;
      if (par) { if (!b.empty) pr.par.insert(i); continue; }
      if (b.hasG(100)) for (auto& w : b.st.words) if (w.L == 'L' && !w.comma && w.hasStatic() && w.v >= 50) par = true;
      if (b.n >= 0) pr.labels[b.n].push_back(i);
      if (b.doN >= 0) {
        if (b.doN < 1 || b.doN > dmax) ix.probs.push_back({0, i, "feil", "DO" + std::to_string(b.doN) + tr(": bare DO1–DO") + std::to_string(dmax) + tr(" er lov")});
        for (auto& s : st) if (s.d == b.doN) { ix.probs.push_back({0, i, "feil", "DO" + std::to_string(b.doN) + tr(" er nøstet i en annen DO") + std::to_string(b.doN)}); break; }
        st.push_back({b.doN, i});
      }
      if (b.then && !b.ifb) inl = i;
      else if (inl >= 0 && (b.elseIn || b.endif)) { if (b.elseIn) pr.loops[i] = inl; else inl = -9; continue; }
      else if (!b.empty) inl = -9;
      if (b.ifb) { fs.push_back({i}); if (!maz) ix.probs.push_back({0, i, "feil", tr("THEN mangler en setning (IF/ELSE/ENDIF finnes bare på Mazak)")}); }
      else if (b.noThen && !maz) ix.probs.push_back({0, i, "feil", tr("IF [..] må følges av GOTO eller THEN")});
      if (b.isElse || b.endif) {
        if (fs.empty()) ix.probs.push_back({0, i, "feil", std::string(b.isElse ? "ELSE" : "ENDIF") + tr(" uten IF")});
        else if (b.isElse) { fs.back().e = i; pr.loops[fs.back().i] = i; }
        else { F t = fs.back(); fs.pop_back(); if (t.e < 0) pr.loops[t.i] = i; else pr.loops[t.e] = i; }
      }
      if (b.endN >= 0) {
        if (st.empty() || st.back().d != b.endN) {
          std::string m = "END" + std::to_string(b.endN) + tr(" passer ikke med ") + (st.empty() ? std::string(tr("noen DO")) : "DO" + std::to_string(st.back().d) + tr(" på linje ") + std::to_string(st.back().i + 1));
          if (!st.empty()) st.pop_back();
          ix.probs.push_back({0, i, "feil", m});
        } else { D t = st.back(); st.pop_back(); pr.loops[i] = t.i; pr.loops[t.i] = i; }
      }
    }
    for (auto& t : fs) ix.probs.push_back({0, t.i, "feil", tr("IF … THEN mangler ENDIF")});
    for (auto& t : st) ix.probs.push_back({0, t.i, "feil", "DO" + std::to_string(t.d) + tr(" mangler END") + std::to_string(t.d)});
  }
  return ixp;
}

IndexP indexLines(const std::vector<std::string>& ls) {
  Doc d; d.lines = ls;
  auto ix = index0(d);
  ix->doc = nullptr;
  return ix;
}

namespace {
struct Key { int id; long long ver; std::string ctl; const void* lines; };
std::mutex mu;
std::map<std::tuple<int, long long, std::string, const void*, size_t, int>, IndexP> cache;
}  // namespace

IndexP index(const Doc& d) {
  auto k = std::make_tuple(d.id, d.ver, ctlOf(d), (const void*)&d, d.lines.size(), machinesGen());
  {
    std::lock_guard<std::mutex> l(mu);
    auto it = cache.find(k);
    if (it != cache.end()) {
      // samme innhold? (versjon kan være uendret i tester)
      auto& ix = it->second;
      if (ix->bl.size() == d.lines.size() && ix->docName == d.name) { ix->doc = &d; return ix; }
    }
  }
  auto ix = index0(d);
  std::lock_guard<std::mutex> l(mu);
  if (cache.size() > 64) cache.clear();
  cache[k] = ix;
  return ix;
}
void clearIndexCache() { std::lock_guard<std::mutex> l(mu); cache.clear(); }

const Prog* progOf(const Index& ix, int line) {
  for (auto& p : ix.progs) if (line >= p.start && line < p.end) return &p;
  return nullptr;
}
std::string progName(const ProgId& o, const Index& ix) {
  if (!o.has) return ix.docName.empty() ? tr("hovedprogram") : ix.docName;
  if (o.str) return "<" + o.s + ">";
  return "O" + pad4(o.n);
}
std::string progName(const Prog& p, const Index& ix) { return progName(p.o, ix); }

int findLabel(const Prog& p, long long n, int from) {
  auto it = p.labels.find(n);
  if (it == p.labels.end()) return -1;
  for (int l : it->second) if (l >= from) return l;
  return it->second[0];
}
// Filnavnet uten mappe og endelse, skrevet som et programnavn
static std::string fileName(std::string f) {
  if (auto a = f.find_last_of("/\\"); a != std::string::npos) f = f.substr(a + 1);
  if (auto b = f.rfind('.'); b != std::string::npos) f = f.substr(0, b);
  f = upper(f);
  f.erase(std::remove(f.begin(), f.end(), ' '), f.end());
  return f;
}

bool findProg(const std::vector<IndexP>& all, const ProgId& o, const Index* first, Found& out) {
  auto look = [&](const Index* ix) {
    for (auto& p : ix->progs) if (p.o == o) { out = {ix, &p}; return true; }
    const bool nm = o.str && fileName(ix->docName) == o.s;  // filen SUB.EIA uten O-nummer er programmet <SUB>
    for (auto& p : ix->progs) if (!p.o.has && (o.str ? nm : p.hasFo && p.fo == o.n)) { out = {ix, &p}; return true; }
    return false;
  };
  if (first && look(first)) return true;
  for (auto& a : all) if (a.get() != first && look(a.get())) return true;
  return false;
}

// «detect» i maskinfilene: alle ordene i én av linjene skal finnes i programmet. Brukerens egne filer prøves først
static std::string detectByFile(const std::vector<std::string>& lines) {
  std::string all;
  for (auto& m : machines()) for (auto& w : m.detect) {
    if (all.empty()) for (auto& l : lines) { all += upper(l) + "\n"; if (all.size() > 4000000) break; }
    bool ok = true;
    for (size_t i = 0; ok && i < w.size();) { const size_t e = std::min(w.size(), w.find(' ', i)); if (e > i) ok = all.find(upper(w.substr(i, e - i))) != std::string::npos; i = e + 1; }
    if (ok) return m.id;
  }
  return "";
}
std::string detect(const std::vector<std::string>& lines, const std::string& other) {
  if (const std::string f = detectByFile(lines); !f.empty()) return f;
  const bool set = knownMachine(other);
  if (const int o = ospLooks(lines)) {  // Okuma: den valgte maskinen når den passer, ellers den første
    if (set && machineDef(other).osp && machineDef(other).mill == (o == 2)) return other;
    for (auto& m : machines()) if (m.osp && m.own && m.mill == (o == 2)) return m.id;
    for (const char* id : {o == 2 ? "okuma-genos-m" : "okuma-lb"}) if (knownMachine(id)) return id;
  }
  // Kodene under skiller bare disse fire fra hverandre. Er en annen maskin valgt i innstillingene, gjelder den
  if (set && normCtl(other) == other && other != "maz" && other != "ntx" && other != "fl" && other != "qt") return other;
  int fr = 0, dr = 0;  // tegn på fresemaskin, og på at det ikke er en
  int n = 0, z = 0, q = 0, m6t = 0, m6 = 0, rev = 0, mt = 0, g681 = 0;
  for (auto& t : lines) {
    auto bp = parse(t);
    const Block& b = *bp;
    for (int g : b.G) {
      if (g == 3610 || g == 3620 || g == 835 || g == 836) n += 3;
      if (g == 681 || g == 691) g681++;
      if ((g >= 2700 && g <= 2940) || g == 1090 || g == 109) z += 2;
      if (g == 430) fr |= 1;
      if (g == 960 || g == 180 || g == 190 || g == 700 || g == 760 || (g >= 681 && g <= 693 && g != 690) || g == 434 || g == 435 || g == 541) dr++;
      if (g == 535 || g == 525 || g == 1221 || g == 1231) z += 2;
    }
    for (double m : b.M) {
      if (m == 436 || m == 437 || m == 594) n += 3;
      if (m == 901 || m == 902 || (m >= 950 && m <= 997)) z += 2;
      if (m == 200 || m == 202 || m == 203 || m == 205) q++;
    }
    const bool call = b.macroArgs(), chg = b.hasM(6);
    int nt = 0; bool tdec = false, ax = false;
    for (auto& w : b.st.words) {
      if (w.comma) continue;
      if (w.L == 'T' && !call) {
        nt++;
        if (w.hasStatic() && w.dec && std::fmod(w.v, 1) != 0) tdec = true;
        if (!chg && !w.dec && w.e - w.s > 4) rev++;  // T0101: plass og korreksjon i revolveren
      }
      if (w.L == 'B' && !call) { mt++; dr++; }
      if (w.L == 'Y' && !call) fr |= 2;
      if (std::strchr("XZUW", w.L)) ax = true;
    }
    if (chg && nt > 1) z += 2;
    if (tdec) z++;
    if (chg) { m6++; if (nt) m6t++; }
    // G90 og G94 er dreiesykluser på QuickTurn og har da alltid X eller Z. G91 finnes ikke der
    if (b.hasG(910) || ((b.hasG(900) || b.hasG(940)) && !ax)) mt++;
  }
  // G68.1 finnes på både NTX og Fanuc dreiebenk. Dreiebenken har revolver (T0101) og ingen B-akse
  if (n || (g681 && !rev && (mt || !detectLathe(lines)))) return "ntx";
  if (z > 1) return "maz";
  if (q) {  // M200–M205 finnes på både Integrex og QuickTurn. QuickTurn har revolver (T0101), ikke M6 med T, og ingen B-akse
    if (m6t || (!rev && (m6 || mt))) return "maz";
    if (rev || normCtl(other) != "maz") return "qt";
  }
  if (set || other == "lathe" || other == "mill" || other == "mazt") return normCtl(other);
  // M6, G43 H og Y, og ingenting som hører til dreiing eller B-akse: en vanlig fresemaskin
  if (m6 && fr == 3 && !dr && !z && !q && knownMachine("fanuc-mill")) return "fanuc-mill";
  return detectLathe(lines) ? "fl" : "maz";
}
bool detectLathe(const std::vector<std::string>& lines) {
  int m6 = 0, l = 0;
  for (auto& t : lines) {
    auto bp = parse(t);
    const Block& b = *bp;
    if (b.hasM(6)) m6++;
    for (int g : b.G) if (g == 700 || g == 710 || g == 720 || g == 960) l += 2;
    bool y = false;
    for (auto& w : b.st.words) {
      if (w.comma) continue;
      if (w.L == 'T' && w.hasStatic() && w.v >= 100 && std::fmod(w.v, 100) > 0) l++;
      if (w.L == 'Y') y = true;
    }
    if (y || b.hasG(430)) l -= 2;
  }
  return l > 0 && !m6;
}
bool isWait(double m, const std::string& c) { return machineDef(c).isWait(m); }
std::map<int, std::vector<WaitCode>> waits(const Doc& d) {
  std::map<int, std::vector<WaitCode>> out;
  out[1]; out[2];
  std::string c = ctlOf(d);
  int h = 1;
  const IndexP ix = machineDef(c).osp ? index(d) : nullptr;
  for (int line = 0; line < (int)d.lines.size(); line++) {
    auto bp = ix ? ix->bl[(size_t)line] : parse(d.lines[line]);
    const Block& b = *bp;
    if (machineDef(c).g109) {
      if (b.hasG(1090)) { auto l = b.word('L'); if (l && l->hasStatic() && l->v) h = (int)l->v; }
      if (b.st.words.size() == 1 && b.st.words[0].L == 'P' && !b.st.words[0].comma && b.st.words[0].hasStatic() && b.st.words[0].v)
        out[h].push_back({"P" + jsNum(b.st.words[0].v), line});
    }
    for (double m : b.M) if (isWait(m, c)) out[h].push_back({"M" + jsNum(m), line});
  }
  return out;
}

}  // namespace nc
