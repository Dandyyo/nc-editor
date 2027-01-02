#include "analyze.h"
#include "i18n.h"

#include <cstring>
#include <algorithm>
#include <functional>
#include <regex>
#include <unordered_map>

namespace nc {

static std::string joinCm(const Block& b, bool trimEach = true) {
  std::string o;
  for (size_t i = 0; i < b.cm.size(); i++) { if (i) o += ' '; o += trimEach ? trim(b.cm[i].t) : b.cm[i].t; }
  return o;
}
static bool hasLetter(const std::string& s, char c) { return s.find(c) != std::string::npos; }

Analysis analyze(const Doc& doc, const std::vector<const Doc*>& docs, bool legacy) {
  Analysis A;
  A.ix = index(doc);
  const Index& ix = *A.ix;
  std::vector<IndexP> all{A.ix};
  for (auto d : docs) if (d->id != doc.id) all.push_back(index(*d));
  for (auto& p : ix.probs) { Prob q = p; q.doc = doc.id; A.probs.push_back(q); }
  auto add = [&](const std::string& k, int line, const std::string& title, const std::string& sub = "") { Item it; it.k = k; it.line = line; it.title = title; it.sub = sub; A.items.push_back(it); return &A.items.back(); };
  auto prob = [&](int line, const char* sev, const std::string& msg, int s = -1, int e = -1) { A.probs.push_back({doc.id, line, sev, msg, s, e}); };
  const std::string ctl = ctlOf(doc);
  const MachineDef& md = machineDef(ctl);
  auto isG361 = [&](const Block& b) { return md.g361 && (b.hasG(3610) || b.hasG(3620)); };
  bool atc = false;
  for (auto& b : ix.bl) if (isG361(*b) || b->hasM(6)) { atc = true; break; }
  auto cmt = [&](int i) -> std::string {
    for (int j : {i, i - 1, i + 1}) {
      if (j < 0 || j >= (int)ix.bl.size()) continue;
      const Block& b = *ix.bl[j];
      if (!b.cm.empty() && (j == i || (b.st.words.empty() && !b.o.has))) return joinCm(b);
    }
    return "";
  };
  auto tid = [&](int i) -> std::string {
    for (int j = i - 1; j > i - 14 && j >= 0; j--) {
      const Block& b = *ix.bl[j];
      if (!b.cm.empty()) {
        std::string t = b.cm[0].t, tt = trim(t);
        std::string u = upper(tt);
        if (startsWith(u, "TOOL") || startsWith(u, "VERKT") || (u.size() > 1 && u[0] == 'T' && isDig(u[1]))) {
          static const std::regex re("^TOOL ID\\s*\\d+\\s*:\\s*", std::regex::icase);
          return std::regex_replace(tt, re, "");
        }
      }
      if (b.hasM(6)) break;
    }
    return "";
  };
  // Verktøylisten CAM-programmer skriver øverst, én linje per verktøy: «(T1 | D10 ENDMILL | H1)». Uten den fikk første verktøy
  // teksten til det siste i listen, og resten ingen.
  auto tNo = [](const std::string& c) { return c.size() > 1 && (c[0] == 'T' || c[0] == 't') && isDig(c[1]) ? std::strtol(c.c_str() + 1, nullptr, 10) : -1L; };
  std::map<long, std::string> tList;
  if (!legacy) for (auto& b : ix.bl) {
    if (b->word('T')) break;
    if (b->cm.empty() || !b->st.words.empty()) continue;
    const std::string c = trim(b->cm[0].t);
    if (const long n = tNo(c); n > 0) tList.emplace(n, c);
  }
  std::string lastT = "0"; bool tSince = false; std::string nextT; bool hasNext = false;
  for (auto& p : ix.progs) {
    std::vector<std::pair<long long, std::vector<int>>> ls(p.labels.begin(), p.labels.end());
    std::sort(ls.begin(), ls.end(), [](auto& a, auto& b) { return a.second[0] < b.second[0]; });
    for (auto& [n, l] : ls) if (l.size() > 1) {
      std::string w;
      for (size_t k = 0; k < l.size(); k++) { if (k) w += ", "; w += std::to_string(l[k] + 1); }
      prob(l[1], "advarsel", "N" + std::to_string(n) + tr(" finnes flere steder (linje ") + w + ")");
    }
  }
  {
    std::vector<ProgId> ds;
    for (auto& p : ix.progs) if (p.o.has) {
      bool dup = false;
      for (auto& q : ds) if (q == p.o) dup = true;
      if (dup) prob(p.start, "feil", progName(p, ix) + tr(" er definert to ganger"));
      ds.push_back(p.o);
    }
  }
  auto pr0 = [&](int i) { auto p = progOf(ix, i); return p && p->par.count(i); };
  std::vector<std::pair<std::string, std::vector<int>>> miss;
  auto cycK = [](const Block& b) { for (int g : b.G) if ((g >= 730 && g <= 890) || (g >= 2830 && g <= 2890)) return true; return false; };
  const Prog* drillPr = nullptr;  // programmet der en borsyklus er aktiv: K på linjene etter den er antall hull
  for (int i = 0; i < (int)ix.bl.size(); i++) {
    if (pr0(i)) continue;
    const Block& b = *ix.bl[i];
    for (auto& e : b.errs) prob(i, "feil", e.msg, md.osp ? -1 : e.s, md.osp ? -1 : e.e);  // på Okuma gjelder stedet den oversatte linjen
    if (b.empty && b.cm.empty()) continue;
    auto w = [&](char L) { return b.word(L); };
    const Prog* pr = progOf(ix, i);
    for (int g : b.G) if (g < 40 || g == 800) drillPr = nullptr; else if ((g > 800 && g <= 890) || (g >= 2830 && g <= 2890)) drillPr = pr;
    const std::string& text = doc.lines[i];
    auto tx = [&](const Word* v) -> std::string {
      if (!v) return "";
      if (v->hasStatic() && !(v->L == 'T' && v->dec)) return fmt(v->v);
      return text.substr(v->s + 1, v->e - v->s - 1);
    };
    if (b.o.has) add("prog", i, progName(b.o, ix), joinCm(b));
    const bool arg = !legacy && b.macroArgs();  // G65 … T2 M1: verdier til makroen, ikke verktøy og stopp
    auto hasM = [&](double m) { return !arg && b.hasM(m); };
    bool tc = isG361(b);
    std::vector<const Word*> Tw;
    for (auto& x : b.st.words) if (x.L == 'T' && !x.comma) Tw.push_back(&x);
    bool g43n = false;
    for (int g : b.G) if (g >= 430 && g < 440) g43n = true;
    const Word* T = tc || (md.g361 && g43n) || arg ? nullptr : (Tw.empty() ? nullptr : Tw[0]);
    if (hasNext && hasM(6)) { if (!T) lastT = nextT; hasNext = false; }
    if (T) { lastT = tx(T); tSince = true; }
    bool g6566 = b.hasG(650) || b.hasG(660);
    bool tTool = !atc && T && !(doc.lathe && !md.mill && T->hasStatic() && T->v >= 100 && std::fmod(T->v, 100) == 0) && !(T->hasStatic() && T->v == 0) && !g6566;
    if (tc || hasM(6) || tTool) {
      const Word *S = nullptr, *F = nullptr;
      int end = pr ? pr->end : (int)ix.bl.size();
      for (int j = i; j < std::min(end, i + 60); j++) {
        const Block& q = *ix.bl[j];
        if (j > i) {
          bool hasT = false;
          for (auto& x : q.st.words) if (x.L == 'T' && !x.comma) hasT = true;
          if (q.hasM(6) || isG361(q) || (!atc && hasT)) break;
        }
        if (!S && !((doc.lathe && q.hasG(500)) || (md.mazatrol && q.hasG(920)))) S = q.word('S');
        if (!F) F = q.word('F');
        if (S && F) break;
      }
      if ((tc || hasM(6)) && Tw.size() > 1) { nextT = tx(Tw[1]); hasNext = true; }
      const Word *bw = w('B'), *dw = w('D');
      std::string ex = tc ? "B" + (bw ? tx(bw) : std::string("-90")) + (dw && dw->hasStatic() && dw->v ? N_(", dreieverktøy ") + jsNum(dw->v) : std::string(N_(", roterende"))) : "";
      std::string nm;
      if (doc.lathe && !md.mill && !(md.g361 && atc) && T && T->hasStatic() && T->v >= 100 && !T->dec) nm = "T" + pad4(dll(T->v));
      else nm = "T" + lastT;
      if (tc && !tSince) prob(i, "advarsel", tr("G361 uten T siden forrige skifte: samme verktøy blir stående"));
      tSince = false;
      std::string c1 = cmt(i);
      if (c1.empty()) c1 = tid(i);
      if (!tList.empty()) {
        const double tv = parseNum(lastT);
        const long n = tNo(c1), t = tv >= 0 && tv < 1e9 ? (long)tv : -1, pl = doc.lathe && !md.mill && t >= 100 ? t / 100 : t;  // T0101 er verktøy 1
        if (c1.empty() || (n > 0 && n != t && n != pl))
          for (long q : {t, pl}) if (auto k = tList.find(q); k != tList.end()) { c1 = k->second; break; }
      }
      if (c1.empty() && tc && i > 0 && !ix.bl[i - 1]->cm.empty()) c1 = trim(ix.bl[i - 1]->cm[0].t);
      std::string sub = c1;
      if (!ex.empty()) sub = sub.empty() ? ex : sub + ", " + ex;
      Item* it = add("tool", i, nm, sub);
      if (S && S->hasStatic()) it->S = S->v;
      if (F && F->hasStatic()) it->F = F->v;
      double lt = parseNum(lastT);
      it->tn = doc.lathe && !md.mill && lt >= 100 ? std::floor(lt / 100) : lt;
    }
    for (double m : b.M) if (!arg && isWait(m, ctl)) add("wait", i, "M" + jsNum(m), tr("Ventekode"));
    if (md.tail && !arg) for (double m : b.M) for (auto& t : doc.tail) if (t.first == m) add("tail", i, "M" + jsNum(m) + (t.second ? tr(" bakdokke frem") : tr(" bakdokke tilbake")), trim(text));
    if (md.g109 && b.st.words.size() == 1 && b.st.words[0].L == 'P' && !b.st.words[0].comma && b.G.empty()) add("wait", i, "P" + tx(&b.st.words[0]), tr("Ventekode"));
    if (b.hasG(1090)) { auto l = w('L'); add("wait", i, "G109 L" + tx(l), l && l->hasStatic() && l->v == 2 ? tr("Nedre revolver") : tr("Øvre verktøyspindel")); }
    if (md.mt) {
      if (b.hasG(109) && b.st.words.size() > 2) prob(i, "advarsel", tr("G10.9 må stå alene i blokken"));
      for (int g : b.G) if (g >= 681 && g <= 683) add("wcs", i, "G" + jsNum(g / 10.0), trim(text));
    }
    if (md.g361) {
      if (b.hasG(430)) for (auto& x : b.st.words) if (!x.comma && !hasLetter("GHETBKDN", x.L)) { prob(i, "advarsel", tr("G43 H må stå alene i blokken på NTX (alarm PS0127)")); break; }
      if (tc) for (auto& x : b.st.words) if (x.L != 'G' && !x.comma && x.hasStatic() && x.v && !x.dec) prob(i, "advarsel", "G361: " + std::string(1, x.L) + jsNum(x.v) + tr(" mangler desimalpunkt"));
    }
    if (b.n >= 0) add("n", i, "N" + std::to_string(b.n), trim(text.substr(std::min<size_t>(b.nAt[1], text.size()))));
    if (hasM(0) || hasM(1)) {
      std::string c;
      for (size_t k = 0; k < b.cm.size(); k++) { if (k) c += ' '; c += b.cm[k].t; }
      add("stop", i, hasM(0) ? tr("M00 stopp") : tr("M01 valgfri stopp"), c);
    }
    if (hasM(30) || hasM(2)) add("stop", i, std::string("M") + (hasM(30) ? "30" : "02") + tr(" programslutt"));
    const Word* pw = w('P');
    // kall: g65, g66 og m98 sier hva som står i st
    auto calls = [&](const Stmts& st, bool g65, bool g66, bool m98) {
      auto w = [&](char L) -> const Word* { for (auto& x : st.words) if (x.L == L && !x.comma) return &x; return nullptr; };
      const Word* pw = w('P');
      std::string call = g65 ? "G65" : g66 ? "G66" : m98 ? "M98" : "";
      const ProgId& nm = st.call;  // M98 <NAVN>
      if (!call.empty() && (pw || nm.has)) {
        std::string t = nm.has ? progName(nm, ix) : tx(pw), rep;
        ProgId o = nm.has ? nm : pidNum(pw->hasStatic() ? dll(pw->v) : 0);
        Found f;
        bool open = (!nm.has && !pw->hasStatic()) || findProg(all, o, &ix, f);
        if (!open && !nm.has && call == "M98" && o.n >= 10000 && (legacy || !md.mazatrol)) {  // P30010 er tre ganger O0010 på Fanuc
          const ProgId q = pidNum(o.n % 10000);
          open = findProg(all, q, &ix, f);
          if (!legacy) { rep = " ×" + std::to_string(o.n / 10000); t = pad4(q.n); o = q; }
        }
        if (!nm.has) { while (t.size() < 4) t = "0" + t; t = "O" + t; }
        add("call", i, call + " → " + t + rep, trim(text));
        if (!open) {
          const std::string k = progName(o, ix);
          bool found = false;
          for (auto& m : miss) if (m.first == k) { m.second.push_back(i); found = true; }
          if (!found) miss.push_back({k, {i}});
        }
      }
      const Word* sq = m98 && !pw && !nm.has ? (w('H') ? w('H') : w('Q')) : nullptr;
      if (m98 && !pw && !nm.has && !sq) prob(i, "feil", tr("M98 mangler P eller H"));
      if (sq) {
        add("call", i, "M98 → N" + tx(sq), trim(text));
        if (sq->hasStatic() && pr && !pr->labels.count(dll(sq->v))) prob(i, "feil", "M98 H" + jsNum(sq->v) + ": N" + jsNum(sq->v) + tr(" finnes ikke i programmet"));
      }
    };
    calls(b.st, b.hasG(650), b.hasG(660), b.hasM(98));
    if (!legacy && b.alt) {  // IF … THEN … ELSE M98 P
      auto code = [&](char L, double v) { for (auto& x : b.alt->words) if (x.L == L && !x.comma && x.hasStatic() && x.v == v) return true; return false; };
      calls(*b.alt, code('G', 65), code('G', 66), code('M', 98));
    }
    for (int g : b.G) if (g >= 540 && g <= 590) add("wcs", i, "G" + jsNum(g / 10.0) + (g == 541 && pw ? " P" + tx(pw) : std::string()), trim(text));
    if (b.empty && !b.cm.empty()) {  // OPERATION 12: TEKST
      static const std::regex re("^\\s*(?:OPERATION|OPERASJON|OP)\\.?\\s*(\\d+)\\s*[:.-]?\\s*(.*)$", std::regex::icase);
      std::smatch m;
      std::string c0 = b.cm[0].t;
      if (std::regex_match(c0, m, re)) {
        std::vector<std::string> x;
        for (int j = i + 1; j < i + 7 && j < (int)ix.bl.size() && !ix.bl[j]->cm.empty() && ix.bl[j]->empty && x.size() < 2; j++) {
          std::string t = trim(ix.bl[j]->cm[0].t), u = upper(t);
          if (!(startsWith(u, "CS#") || startsWith(u, "MAIN SPINDLE") || startsWith(u, "2ND SPINDLE"))) {
            static const std::regex r2("^TOOL ID\\s*", std::regex::icase);
            x.push_back(std::regex_replace(t, r2, "T"));
          }
        }
        add("op", i, "OP " + m[1].str() + " " + trim(m[2].str()), join(x, ", "));
      }
    }
    if (!b.cm.empty() && b.empty) add("cm", i, joinCm(b));
    if (b.st.go.has) {
      add("jump", i, "GOTO " + (b.st.go.f < 0 ? jsNum(b.st.go.v) : std::string(tr("(beregnet)"))), trim(text));
      if (b.st.go.f < 0 && pr && !pr->labels.count(dll(b.st.go.v))) prob(i, "feil", "GOTO " + jsNum(b.st.go.v) + ": N" + jsNum(b.st.go.v) + tr(" finnes ikke i programmet"));
    }
    if (!legacy && b.alt && b.alt->go.has) add("jump", i, "GOTO " + (b.alt->go.f < 0 ? jsNum(b.alt->go.v) : std::string(tr("(beregnet)"))), trim(text));
    if (!legacy && b.alt && b.alt->go.has && b.alt->go.f < 0 && pr && !pr->labels.count(dll(b.alt->go.v)))  // IF … THEN … ELSE GOTO
      prob(i, "feil", "GOTO " + jsNum(b.alt->go.v) + ": N" + jsNum(b.alt->go.v) + tr(" finnes ikke i programmet"));
    if (b.whileE >= 0) add("jump", i, "DO" + std::to_string(b.doN), trim(text));
    bool cy = legacy ? !md.mt : !(md.mt && md.mazatrol);  // Integrex leser tall uten desimalpunkt som mm
    const bool dim = w('X') || w('Y') || w('Z') || w('U') || w('V') || w('W');
    if (cy) for (int g : b.G) for (int x : {40, 100, 109, 1090, 3610, 3620, 2700, 2710, 2720, 2730, 2740, 2750, 2760, 430, 434, 681, 682, 920, 650, 660, 700, 710, 720, 730, 740, 750, 760}) if (g == x) cy = false;
    if (!legacy && md.sysA && b.hasG(920) && dim) cy = true;  // gjenge, ikke nullpunkt eller turtallsgrense
    const bool hInc = !g43n && !b.hasG(440) && !b.hasG(490) && !b.hasM(98);  // H er C-aksen inkrementelt, ikke en korreksjon eller et N-nummer
    if (cy) for (auto& x : b.st.words) {
      if (x.comma || !x.hasStatic() || x.dec || x.v == 0) continue;
      if (!hasLetter("XYZUVWIJKR", x.L) && (legacy || !md.sysA || !(x.L == 'C' || (x.L == 'H' && hInc) || (x.L == 'B' && md.mt)))) continue;
      if (x.L == 'K' && (cycK(b) || (!legacy && pr && drillPr == pr))) continue;
      if (b.hasG(680) && hasLetter("IJK", x.L)) continue;  // retningen til dreieaksen: bare forholdet mellom tallene betyr noe
      if (x.L == 'R' && md.mt && !dim) continue;  // G5.1 Q1 R5 og lignende: R er et valg, ikke et mål
      if (x.L == 'R' && md.mazatrol && !b.M.empty()) continue;
      prob(i, "advarsel", std::string(1, x.L) + jsNum(x.v) + tr(" mangler desimalpunkt – kan bli ") + jsNum(x.v / 1000) + tr(" på maskinen"), x.s, x.e);
    }
    {  // O brukt for 0: (?<![A-Z])[GMTNXYZ]O(?=[\d.\s]|$)
      std::string c = strip(text).code;
      bool bad = false;
      for (size_t k = 0; k + 1 < c.size() && !bad; k++) {
        char a = up(c[k]);
        if (!hasLetter("GMTNXYZ", a) || up(c[k + 1]) != 'O') continue;
        if (k > 0 && isAlpha(c[k - 1])) continue;
        char n = k + 2 < c.size() ? c[k + 2] : 0;
        if (!n || isDig(n) || n == '.' || n == ' ' || n == '\t') bad = true;
      }
      if (bad) prob(i, "advarsel", tr("Bokstaven O brukt der null (0) er ventet?"));
    }
    for (auto& r : b.refs) {
      bool loc = !r.n.str && r.n.n >= 1 && r.n.n <= 33;
      std::string key = loc && pr ? progName(*pr, ix) + "#" + std::to_string(r.n.n) : !r.n.str ? "#" + std::to_string(r.n.n) : "#<" + r.n.name + ">";
      auto it = A.vars.find(key);
      if (it == A.vars.end()) { it = A.vars.emplace(key, VarInfo{key, r.n, {}, loc && pr ? progName(*pr, ix) : "", ""}).first; A.varOrder.push_back(key); }
      it->second.uses.push_back({i, r.w});
      if (r.w && it->second.note.empty() && !b.cm.empty()) it->second.note = trim(b.cm[0].t);
    }
  }
  for (auto& [k, l] : miss) {
    std::string w;
    for (size_t j = 0; j < l.size() && j < 12; j++) { if (j) w += ", "; w += std::to_string(l[j] + 1); }
    prob(l[0], "info", (k[0] == 'O' ? tr("Programmet O") + k.substr(1) : std::string(tr("Programmet")) + " " + k) + tr(" er ikke åpnet. Kalles på linje ") + w + (l.size() > 12 ? " …" : ""));
  }
  std::vector<int> pc;
  for (int i = 0; i < (int)doc.lines.size(); i++) { auto& t = doc.lines[i]; size_t k = 0; while (k < t.size() && (t[k] == ' ' || t[k] == '\t')) k++; if (k < t.size() && t[k] == '%') pc.push_back(i); }
  if (!md.mazatrol && pc.size() == 1) prob(0, "info", tr("Bare ett %-tegn – filer til styringen har normalt % først og sist"));
  if (pc.size() >= 2) {
    int e = pc[1];
    for (int j = e + 1; j < (int)doc.lines.size(); j++) {
      std::string t = trim(doc.lines[j]);
      if (!t.empty() && t[0] == '%') t = trim(t.substr(1));
      if (!t.empty()) { prob(j, "advarsel", tr("Koden etter % på linje ") + std::to_string(e + 1) + tr(" blir normalt ikke lest inn i styringen")); break; }
    }
  }
  return A;
}

/* ---------- Differanse ---------- */
std::string normLine(const std::string& t, const NormOpt& o) {
  std::string r = o.cm ? strip(t).code : t;
  if (o.n) {  // ^(\s*\/?\d?\s*)N\s*\d+
    size_t k = 0;
    while (k < r.size() && (r[k] == ' ' || r[k] == '\t')) k++;
    if (k < r.size() && r[k] == '/') k++;
    if (k < r.size() && isDig(r[k])) k++;
    while (k < r.size() && (r[k] == ' ' || r[k] == '\t')) k++;
    if (k < r.size() && up(r[k]) == 'N') {
      size_t j = k + 1;
      while (j < r.size() && (r[j] == ' ' || r[j] == '\t')) j++;
      size_t d = j;
      while (j < r.size() && isDig(r[j])) j++;
      if (j > d) r = r.substr(0, k) + r.substr(j);
    }
  }
  if (o.ws) { std::string q; for (char c : r) if (!(c == ' ' || c == '\t' || c == '\r' || c == '\n')) q += c; r = q; }
  return o.up ? upper(r) : r;
}

std::vector<std::string> normLines(const std::vector<std::string>& ls, const NormOpt& o) {
  std::vector<std::string> r;
  bool par = false;  // mellom G10 L50 og G11 er N et parameternummer, og det skal ikke overses
  for (auto& t : ls) {
    if (o.n && (par || t.find_first_of("Ll") != std::string::npos)) {
      const BlockP b = parse(t);
      if (b->hasG(110)) par = false;
      else if (!par && b->hasG(100)) { if (auto w = b->word('L'); w && w->hasStatic() && w->v >= 50) par = true; }
      else if (par) { NormOpt q = o; q.n = false; r.push_back(normLine(t, q)); continue; }
    }
    r.push_back(normLine(t, o));
  }
  return r;
}

std::vector<DiffBlock> diff(const std::vector<std::string>& a, const std::vector<std::string>& b) {
  std::vector<DiffBlock> out;
  auto push = [&](int a0, int a1, int b0, int b1) {
    if (a0 == a1 && b0 == b1) return;
    if (!out.empty() && out.back()[1] == a0 && out.back()[3] == b0) { out.back()[1] = a1; out.back()[3] = b1; }
    else out.push_back({a0, a1, b0, b1});
  };
  std::function<void(int, int, int, int)> myers = [&](int a0, int a1, int b0, int b1) {
    int n = a1 - a0, m = b1 - b0, mx = std::min(n + m, 3000);
    int off = mx + 2;
    std::vector<int> V(2 * off + 3, -1);
    V[off + 1] = 0;
    std::vector<std::vector<int>> tr;
    int Dd = -1;
    for (int d = 0; d <= mx; d++) {
      std::vector<int> c(2 * d + 1);
      bool fin = false;
      for (int k = -d; k <= d; k += 2) {
        int vkm = V[off + k - 1], vkp = V[off + k + 1];
        int x = (k == -d || (k != d && vkm < vkp)) ? vkp : vkm + 1;
        int y = x - k;
        while (x < n && y < m && a[a0 + x] == b[b0 + y]) { x++; y++; }
        V[off + k] = x;
        c[(k + d) / 2] = x;
        if (x >= n && y >= m) { tr.push_back(c); Dd = d; fin = true; break; }
      }
      if (fin) break;
      tr.push_back(c);
      if ((double)d * d > 4e6) break;
    }
    if (Dd < 0) { push(a0, a1, b0, b1); return; }
    auto getc = [&](int d, int k) -> int { if (k < -d || k > d || ((k + d) & 1)) return -1; return tr[d][(k + d) / 2]; };
    std::vector<std::array<int, 4>> ed;
    int x = n, y = m;
    for (int d = Dd; d > 0; d--) {
      int k = x - y;
      int ck1 = getc(d - 1, k - 1), ck2 = getc(d - 1, k + 1);
      int pk = (k == -d || (k != d && ck1 < ck2)) ? k + 1 : k - 1;
      int px = getc(d - 1, pk), py = px - pk;
      if (pk == k + 1) ed.push_back({px, px, py, py + 1}); else ed.push_back({px, px + 1, py, py});
      x = px; y = py;
    }
    std::reverse(ed.begin(), ed.end());
    for (auto& e : ed) push(a0 + e[0], a0 + e[1], b0 + e[2], b0 + e[3]);
  };
  std::function<void(int, int, int, int, int)> rec = [&](int a0, int a1, int b0, int b1, int d) {
    while (a0 < a1 && b0 < b1 && a[a0] == b[b0]) { a0++; b0++; }
    while (a0 < a1 && b0 < b1 && a[a1 - 1] == b[b1 - 1]) { a1--; b1--; }
    if (a0 == a1 || b0 == b1) { push(a0, a1, b0, b1); return; }
    if ((a1 - a0) + (b1 - b0) < 1200 || d > 40) { myers(a0, a1, b0, b1); return; }
    std::unordered_map<std::string_view, int> ca, cb;
    std::vector<std::string_view> order;
    for (int i = a0; i < a1; i++) { auto it = ca.find(a[i]); if (it == ca.end()) { ca[a[i]] = i; order.push_back(a[i]); } else it->second = -1; }
    for (int i = b0; i < b1; i++) { auto it = cb.find(b[i]); if (it == cb.end()) cb[b[i]] = i; else it->second = -1; }
    std::vector<std::pair<int, int>> pr;
    for (auto& k : order) { int i = ca[k]; if (i < 0) continue; auto j = cb.find(k); if (j != cb.end() && j->second >= 0) pr.push_back({i, j->second}); }
    if (pr.empty()) { myers(a0, a1, b0, b1); return; }
    std::vector<int> tails, prev(pr.size());
    for (size_t i = 0; i < pr.size(); i++) {
      int l = 0, h = (int)tails.size();
      while (l < h) { int mm = (l + h) >> 1; if (pr[tails[mm]].second < pr[i].second) l = mm + 1; else h = mm; }
      prev[i] = l ? tails[l - 1] : -1;
      if (l == (int)tails.size()) tails.push_back((int)i); else tails[l] = (int)i;
    }
    std::vector<std::pair<int, int>> seq;
    for (int i = tails.back(); i >= 0; i = prev[i]) seq.push_back(pr[i]);
    std::reverse(seq.begin(), seq.end());
    int x = a0, y = b0;
    for (auto& [i, j] : seq) { rec(x, i, y, j, d + 1); x = i + 1; y = j + 1; }
    rec(x, a1, y, b1, d + 1);
  };
  rec(0, (int)a.size(), 0, (int)b.size(), 0);
  return out;
}

/* ---------- Tekstoperasjoner ---------- */
std::string onCode(const std::string& t, const std::function<std::string(const std::string&)>& f) {
  Strip s = strip(t);
  std::string o;
  int i = 0;
  for (auto& c : s.cm) { o += f(t.substr(i, c.s - i)) + t.substr(c.s, c.e - c.s); i = c.e; }
  return o + f(t.substr(i));
}
namespace ops {
// ^(\s*(?:\/\d?\s*)?)N\s*\d+\s*
static size_t prefixLen(const std::string& t) {
  size_t k = 0;
  while (k < t.size() && (t[k] == ' ' || t[k] == '\t')) k++;
  if (k < t.size() && t[k] == '/') { k++; if (k < t.size() && isDig(t[k])) k++; while (k < t.size() && (t[k] == ' ' || t[k] == '\t')) k++; }
  return k;
}
static bool nAt(const std::string& t, size_t k, size_t& end) {
  if (k >= t.size() || up(t[k]) != 'N') return false;
  size_t j = k + 1;
  while (j < t.size() && (t[j] == ' ' || t[j] == '\t')) j++;
  size_t d = j;
  while (j < t.size() && isDig(t[j])) j++;
  if (j == d) return false;
  while (j < t.size() && (t[j] == ' ' || t[j] == '\t')) j++;
  end = j;
  return true;
}
static std::string noN(const std::string& t) { size_t k = prefixLen(t), e; return nAt(t, k, e) ? t.substr(0, k) + t.substr(e) : t; }
// Mellom G10 L50 og G11 er N et parameternummer
static bool isPar(const Index& ix, int i) { auto p = progOf(ix, i); return p && p->par.count(i); }
std::vector<std::string> unnumber(const std::vector<std::string>& ls) {
  auto ix = indexLines(ls);
  std::vector<std::string> o;
  for (int i = 0; i < (int)ls.size(); i++) o.push_back(isPar(*ix, i) ? ls[(size_t)i] : noN(ls[(size_t)i]));
  return o;
}
static void nRefs(const Stmts& st, std::vector<NRef>& r, bool& dyn) {
  auto word = [&](char L) -> const Word* { for (auto& w : st.words) if (w.L == L && !w.comma) return &w; return nullptr; };
  auto code = [&](char L, int v10) { for (auto& w : st.words) if (w.L == L && !w.comma && w.hasStatic() && g10(w.v) == v10) return true; return false; };
  auto add = [&](const Word* w, int who, const ProgId& o = ProgId(), bool con = false) { if (!w) return; if (w->hasStatic()) r.push_back({w->L, dll(w->v), who, w->s, w->e, o, con}); else dyn = true; };
  if (st.go.has) { if (st.go.f < 0) r.push_back({'G', dll(st.go.v), 0, st.go.s, st.go.e, {}}); else dyn = true; return; }
  const Word *P = word('P'), *Q = word('Q');
  // G70–G73 og G270–G273 med P og Q viser til konturen. G73 med X, Y eller Z er borsyklus på Integrex, og da er Q stikkdybden
  bool con = false;
  for (int g : {2700, 2710, 2720, 2730}) if (code('G', g)) con = true;
  if (!word('X') && !word('Y') && !word('Z')) for (int g : {700, 710, 720, 730}) if (code('G', g)) con = true;
  if (con) {
    const Word* A = word('A');  // G271 A_ P_ Q_: konturen ligger i et annet program
    const ProgId o = A && A->hasStatic() ? pidNum(dll(A->v)) : ProgId();
    if (P && Q) { add(P, A ? 2 : 0, o, true); add(Q, A ? 2 : 0, o, true); }
    return;
  }
  if (code('M', 980)) {
    const ProgId o = st.call.has ? st.call : P && P->hasStatic() ? pidNum(dll(P->v)) : ProgId();
    add(word('H') ? word('H') : Q, P || st.call.has ? 2 : 0, o);
  } else if (code('M', 990)) add(P, 1);
  else if (code('M', 970)) add(P, 0);
}
std::vector<NRef> nRefs(const Block& b, bool* dyn) {
  std::vector<NRef> r; bool d = false;
  nRefs(b.st, r, d);
  if (b.alt) nRefs(*b.alt, r, d);  // IF … THEN … ELSE på én linje
  if (dyn) *dyn = d;
  return r;
}
bool usesN(const std::vector<std::string>& ls) {
  for (auto& t : ls) { bool dyn; if (!nRefs(*parse(t), &dyn).empty() || dyn) return true; }
  return false;
}
// Programmet som M98, M198, G65, G66 eller G66.1 kaller
static ProgId callee(const Stmts& s) {
  const Word* P = nullptr; bool call = false;
  for (auto& w : s.words) {
    if (w.comma || !w.hasStatic()) continue;
    if (w.L == 'P') P = &w;
    if ((w.L == 'M' && (w.v == 98 || w.v == 198)) || (w.L == 'G' && (w.v == 65 || w.v == 66 || w.v == 66.1))) call = true;
  }
  return !call ? ProgId() : s.call.has ? s.call : P ? pidNum(dll(P->v)) : ProgId();
}
// Hvilke programmer i filen en henvisning kan gjelde
struct Scope {
  const Index& ix;
  std::vector<std::set<size_t>> callers;
  explicit Scope(const Index& x) : ix(x), callers(x.progs.size()) {
    each([&](size_t pi, int, const Block& b) {
      for (const Stmts* s : {&b.st, (const Stmts*)b.alt.get()}) {
        if (!s) continue;
        if (int k = prog(callee(*s)); k >= 0 && (size_t)k != pi) callers[(size_t)k].insert(pi);
      }
    });
  }
  template <class F> void each(F&& f) const { for (size_t pi = 0; pi < ix.progs.size(); pi++) for (int i = ix.progs[pi].start; i < ix.progs[pi].end; i++) f(pi, i, *ix.bl[(size_t)i]); }
  int prog(const ProgId& o) const {
    if (!o.has) return -1;
    for (const ProgId& q : {o, o.str ? o : pidNum(o.n % 10000)}) for (size_t k = 0; k < ix.progs.size(); k++) if (ix.progs[k].o == q) return (int)k;
    return -1;
  }
  std::set<size_t> of(size_t pi, const NRef& q) const {
    if (q.who == 2) { const int k = prog(q.o); return k < 0 ? std::set<size_t>() : std::set<size_t>{(size_t)k}; }
    if (q.who == 1 && !callers[pi].empty()) return callers[pi];
    return {pi};
  }
};
Def findDef(const std::vector<IndexP>& all, int line, int col) {
  Def r;
  const Index& ix = *all[0];
  const Prog* p = progOf(ix, line);
  if (!p || line >= (int)ix.bl.size()) return r;
  const Block& b = *ix.bl[(size_t)line];
  auto prog = [&](const Index& x, const ProgId& o, Found& f) {
    return o.has && (findProg(all, o, &x, f) || (!o.str && o.n >= 10000 && !machineDef(x.ctl).mazatrol && findProg(all, pidNum(o.n % 10000), &x, f)));  // P30010 er tre ganger O0010 på Fanuc
  };
  auto at = [&](const Found& f, int l) { for (size_t k = 0; k < all.size(); k++) if (all[k].get() == f.ix) r.ix = (int)k; r.line = l; };
  auto label = [&](const Found& f, long long n, int from) { const int l = findLabel(*f.p, n, from); if (l >= 0) at(f, l); return l >= 0; };
  for (auto& q : nRefs(b)) {
    if (col < q.s || col > q.e) continue;
    r.has = true;
    r.miss = "N" + std::to_string(q.v) + tr(" finnes ikke");
    Found f{&ix, p};
    if (q.who == 1) for (auto& x : all) for (auto& c : x->progs) for (int i = c.start; i < c.end && r.line < 0; i++) {  // M99 P: N-nummeret er i programmet som kaller
      const Block& k = *x->bl[(size_t)i];
      for (const Stmts* s : {&k.st, (const Stmts*)k.alt.get()}) if (s && r.line < 0) if (Found g; prog(*x, callee(*s), g) && g.p == p) label({x.get(), &c}, q.v, 0);
    }
    if (r.line >= 0) return r;
    if (q.who == 2 && !prog(ix, q.o, f)) { r.miss = progName(q.o, ix) + tr(" er ikke åpnet"); return r; }
    label(f, q.v, q.L == 'G' || (q.con && !q.who) ? line + 1 : 0);  // GOTO og konturen letes opp fremover først
    return r;
  }
  for (const Stmts* s : {&b.st, (const Stmts*)b.alt.get()}) if (s) {
    const ProgId o = callee(*s);
    if (!o.has) continue;
    bool on = s->call.has && col >= s->callAt[0] && col <= s->callAt[1];
    for (auto& w : s->words) if (w.L == 'P' && !w.comma && !s->call.has && col >= w.s && col <= w.e) on = true;
    if (!on) continue;
    r.has = true;
    if (Found f; prog(ix, o, f)) at(f, f.p->start); else r.miss = progName(o, ix) + tr(" er ikke åpnet");
    return r;
  }
  return r;
}
std::set<int> jumpTargets(const Index& ix) {
  std::set<int> r;
  const Scope S(ix);
  bool all = false;
  S.each([&](size_t pi, int, const Block& b) {
    bool dyn;
    for (auto& q : nRefs(b, &dyn)) {
      if (q.con) continue;  // leses av syklusen, er ikke et hopp
      for (size_t k : S.of(pi, q)) if (auto it = ix.progs[k].labels.find(q.v); it != ix.progs[k].labels.end()) r.insert(it->second.begin(), it->second.end());
    }
    if (dyn) all = true;
  });
  if (all) for (auto& p : ix.progs) for (auto& l : p.labels) r.insert(l.second.begin(), l.second.end());  // beregnet hopp: kan gå til alle
  return r;
}
Renum renumber(const std::vector<std::string>& ls, long long start, long long step, const std::string& mode) {
  auto ix = indexLines(ls);
  const Scope S(*ix);
  Renum r; r.lines = ls;
  std::vector<std::set<long long>> refd(ix->progs.size());
  S.each([&](size_t pi, int, const Block& b) { bool dyn; for (auto& q : nRefs(b, &dyn)) for (size_t k : S.of(pi, q)) refd[k].insert(q.v); if (dyn) r.dyn = true; });
  std::vector<long long> now(ls.size(), -1);  // nytt nummer på linjene som hadde et
  for (size_t pi = 0; pi < ix->progs.size(); pi++) {
    auto& p = ix->progs[pi];
    long long n = start;
    for (int i = p.start; i < p.end; i++) {
      const Block& b = *ix->bl[i];
      std::string tt = ls[i];
      size_t k0 = 0; while (k0 < tt.size() && (tt[k0] == ' ' || tt[k0] == '\t')) k0++;
      if (b.empty || b.o.has || (k0 < tt.size() && tt[k0] == '%')) continue;
      if (p.par.count(i) || (b.hasG(110) && b.n < 0)) continue;  // G10 L50 … G11: N er et parameternummer, og sekvensnummer er ikke lov
      bool tcm = b.hasM(6), keep = b.n >= 0 && refd[pi].count(b.n);
      if (mode == "alle" || (mode == "fins" && b.n >= 0) || (mode == "verktoy" && (tcm || keep))) {
        if (b.n >= 0) now[(size_t)i] = n;
        std::string& t = r.lines[i];
        size_t k = prefixLen(t), e;
        std::string rest = nAt(t, k, e) ? t.substr(e) : t.substr(k);
        t = t.substr(0, k) + "N" + std::to_string(n) + " " + rest;
        r.last = std::max(r.last, n);
        n += step;
      } else if (mode == "verktoy" && b.n >= 0) r.lines[i] = noN(r.lines[i]);
    }
  }
  S.each([&](size_t pi, int i, const Block& b) {
    auto refs = nRefs(b);
    if (refs.empty()) return;
    const int moved = (int)r.lines[i].size() - (int)ls[i].size();  // bare N-nummeret foran er endret så langt
    int p0 = i + 1;  // Q letes opp fra P-blokken
    std::vector<std::pair<const NRef*, long long>> ed;
    for (auto& q : refs) {
      // flere programmer kan kalle: da må de være enige om det nye nummeret
      long long to = -1; bool clash = false;
      for (size_t k : S.of(pi, q)) {
        const int l = findLabel(ix->progs[k], q.v, q.who ? 0 : q.con && q.L == 'Q' ? p0 : i + 1);
        if (l < 0) continue;
        if (q.con && q.L == 'P') p0 = l;
        if (!q.con && q.L != 'G' && ix->progs[k].labels.at(q.v).size() > 1) clash = true;  // like N-numre: bare GOTO har en kjent leteregel
        if (now[(size_t)l] < 0) continue;
        if (to >= 0 && to != now[(size_t)l]) clash = true;
        to = now[(size_t)l];
      }
      if (clash) { r.unsure.push_back(i); continue; }
      if (to >= 0) ed.push_back({&q, to});
    }
    std::sort(ed.begin(), ed.end(), [](auto& a, auto& c) { return a.first->s > c.first->s; });
    for (auto& [q, to] : ed) { r.lines[i].replace((size_t)(q->s + moved), (size_t)(q->e - q->s), (q->L == 'G' ? "GOTO" : std::string(1, q->L)) + std::to_string(to)); r.hop++; }
  });
  return r;
}
static bool macroLine(const std::string& c) {
  std::string u = upper(c);
  for (const char* k : {"GOTO", "IF", "WHILE", "END", "[", "DPRNT", "POPEN", "PCLOS", "SETVN"}) if (u.find(k) != std::string::npos) return true;
  for (size_t i = 0; i + 2 < u.size(); i++) if (u[i] == 'D' && u[i + 1] == 'O' && isDig(u[i + 2])) return true;
  auto h = u.find('#');
  if (h != std::string::npos && u.find('=', h) != std::string::npos) return true;
  return false;
}
std::vector<std::string> spaces(const std::vector<std::string>& ls) {
  std::vector<std::string> o;
  for (auto& t : ls) o.push_back(trimEnd(onCode(t, [](const std::string& c) {
    if (macroLine(c)) return c;
    std::string q;
    for (char ch : c) if (!(ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n')) q += ch;
    std::string r;
    bool name = false;
    for (size_t i = 0; i < q.size(); i++) {
      if (q[i] == '<') name = true;  // programnavn: «M98 <DEL2A>» er ett ord
      if (i > 0 && !name && isAlpha(q[i]) && (isDig(q[i - 1]) || q[i - 1] == '.')) r += ' ';
      if (q[i] == '>') name = false;
      r += q[i];
    }
    if (!c.empty() && (c.back() == ' ' || c.back() == '\t')) r += ' ';
    return r;
  })));
  return o;
}
std::vector<std::string> nospaces(const std::vector<std::string>& ls) {
  std::vector<std::string> o;
  auto bare = [](const std::string& c, bool text) {  // text: det som står i [ ], er en tekst
    std::string q; int in = 0;
    for (char ch : c) { in += ch == '[' ? 1 : ch == ']' ? -1 : 0; if ((text && in > 0) || !(ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n')) q += ch; }
    return q;
  };
  for (auto& t : ls) o.push_back(onCode(t, [&](const std::string& c) {
    const std::string q = bare(c, false), u = upper(q);
    // mellomrommene i det som graveres (G140) og skrives ut (DPRNT), hører til teksten
    return u.find("G140") != std::string::npos || u.find("PRNT[") != std::string::npos ? bare(c, true) : q;
  }));
  return o;
}
std::vector<std::string> upperAll(const std::vector<std::string>& ls) { std::vector<std::string> o; for (auto& t : ls) o.push_back(upper(t)); return o; }
std::vector<std::string> nocomments(const std::vector<std::string>& ls) {
  std::vector<std::string> o;
  for (auto& t : ls) { std::string c = trimEnd(strip(t).code); if (!c.empty() || trim(t).empty()) o.push_back(c); }
  return o;
}
std::vector<std::string> noblank(const std::vector<std::string>& ls) { std::vector<std::string> o; for (auto& t : ls) if (!trim(t).empty()) o.push_back(t); return o; }
// Er F stigningen i en gjenge? Gjenging (G32–G34), tapping og gjengesykluser. G74, G76, G88 og G92 betyr ulike ting på
// maskinene, så når maskinen ikke er kjent, regnes alle som gjenging
struct Thread {
  bool la, mill, on = false;
  explicit Thread(const std::string& ctl) : la(ctl.empty() || machineDef(ctl).sysA), mill(ctl.empty() || !machineDef(ctl).sysA) {}
  bool follow(const Block& b) {
    const bool xz = b.word('X') || b.word('Z') || b.word('U') || b.word('W');
    bool once = false;
    for (int g : b.G) {
      const int n = g / 10;
      const bool t = n > 270 && n < 295;  // G271–G294 betyr det samme på alle maskiner
      const int k = t ? n - 200 : n;
      if (k == 76 && (t || la)) once = true;
      else if ((k >= 32 && k <= 34) || k == 84 || (k == 74 && !t && mill) || (k == 88 && (t || la)) || (k == 92 && (t || (la && xz)))) on = true;
      else if (k <= 3 || (k >= 73 && k <= 89) || ((k == 90 || k == 94) && (t || !mill))) on = false;
    }
    return on || once;
  }
};
Values values(const std::vector<std::string>& ls, char L, char op, double val, bool calc, int from, int to, const std::string& ctl) {
  Values r;
  const MachineDef& md = machineDef(ctl);
  const bool any = ctl.empty(), la = !any && md.sysA;
  bool inc = false, inch = false, perMin = false, hit = false;  // hit: linjen endret S eller F som gjelder nå
  Thread th(ctl);
  const bool axis = std::string("XYZUVWABCIJKR").find(L) != std::string::npos, ang = L == 'A' || L == 'B' || L == 'C';
  // adresser som er hele tall når de står uten punktum. Q i mm på Mazak (kalkulatorinndata) kan ha desimaler
  const bool whole = std::string("STHDPL").find(L) != std::string::npos || (L == 'Q' && !(calc && md.mazatrol));
  for (int i = 0; i < (int)ls.size(); i++) {
    const std::string& t = ls[i];
    auto bp = parse(t);
    const Block& b = *bp;
    if (b.hasG(910)) inc = true;
    if (b.hasG(900)) inc = false;
    if (b.hasG(200)) inch = true;
    if (b.hasG(210)) inch = false;
    for (int g : b.G) if (g == (la ? 980 : 940)) perMin = true; else if (g == (la ? 990 : 950)) perMin = false;
    const bool pitch = th.follow(b);
    std::vector<const Word*> w;
    for (const Stmts* s : {&b.st, (const Stmts*)b.alt.get()}) if (s) for (auto& x : s->words) if (x.L == L && !x.comma) w.push_back(&x);  // også etter ELSE
    bool skip = false;
    auto in = [&](std::initializer_list<int> gs) { for (int g : b.G) for (int x : gs) if (g == x) return true; return false; };
    if (axis) {  // dveling, G10, kall, nullpunkter, grenser og valg: ikke et mål i programmet
      skip = in({40, 51, 71, 100, 109, 220, 280, 300, 500, 520, 530, 650, 660, 661, 682, 683, 684, 921, 925, 1070, 1100, 1360, 1370});
      if (in({920}) && !la) skip = true;  // på Fanuc er G92 X Z en gjengesyklus
      // K i hullmønstre og borsykluser og R i G73 uten mål er et antall
      if (L == 'K') for (int g : b.G) if (g == 341 || g == 350 || g == 360 || g == 371 || (g >= 730 && g <= 890 && !(la && g == 760)) || (g >= 2830 && g <= 2890)) skip = true;
      if (L == 'R' && in({730, 2730}) && !b.word('X') && !b.word('Y') && !b.word('Z')) skip = true;
    } else if (L == 'P' || L == 'Q') {  // nummeret på et program, et nullpunkt eller et valg
      skip = in({50, 51, 100, 109, 541, 544, 650, 660, 661}) || b.hasM(97) || b.hasM(98) || b.hasM(99) || b.hasM(198);
    }
    const bool limit = L == 'S' && ((in({500}) && (any || la)) || (in({920}) && (any || md.g92S)));  // turtallsgrensen
    for (auto x : w) if (x->dyn) skip = true;
    for (auto& q : nRefs(b)) if (q.L == L) skip = true;  // N-nummeret i G70 Q20 og M98 H10 er ikke en verdi
    if (w.empty() || i < from || i > to || skip || limit || (op == '+' && axis && inc) || (L == 'F' && pitch)) {
      if (!w.empty() && i >= from && i <= to) r.skip++;
      if (!w.empty() && !limit) hit = false;
      r.lines.push_back(t);
    } else {
      std::string s2 = t;
      hit = false;
      for (auto it = w.rbegin(); it != w.rend(); ++it) {
        const Word* x = *it;
        double base = axis && !x->dec && !calc ? x->v / (inch && !ang ? 10000 : 1000) : x->v;
        double nv = op == '+' ? base + val : op == '*' ? base * val : val;
        if (whole && !x->dec && op != '=') nv = std::round(nv);  // Q937.5 ville vært 937,5 mm og ikke µm
        std::string s = fmt(nv, 4);
        if (s.find('e') != std::string::npos) s = "0";
        if ((axis || x->dec) && s.find('.') == std::string::npos) s += ".";
        if (std::fabs(nv - base) > 1e-9) hit = true;
        s2 = s2.substr(0, x->s + 1) + s + s2.substr(x->e);
        r.n++;
      }
      r.lines.push_back(s2);
    }
    // Gjengetapping i mm/min: stigningen er F delt på S, så den følger med når bare den ene er endret. F fra en linje over
    // gjelder også når blokken ikke har F. Synkron tapping på Mazak har stigningen i F uansett
    const bool sync = md.mazatrol && !any && (in({842, 843}) || ((in({740, 840})) && !(b.word('H') && b.word('H')->hasStatic() && b.word('H')->v == 0)));
    const bool tap = in({840, 842, 843, 2840, 2842, 2880}) || (in({740}) && !la) || (in({880}) && (any || la));
    if (hit && r.tap < 0 && tap && ((L == 'S' && perMin && !sync) || (L == 'F' && !b.word('F')))) r.tap = i;
  }
  return r;
}
}  // namespace ops

std::string subText(const Item& it) {
  std::string s = it.sub;
  if (it.k != "tool" || !i18n::en) return s;
  for (const char* t : {N_(", dreieverktøy "), N_(", roterende")}) if (auto p = s.rfind(t); p != std::string::npos) s.replace(p, std::strlen(t), tr(t));
  return s;
}
std::string varInfo(const VK& k, const std::string& ctl) {
  if (k.str) return tr("Navngitt variabel");
  long long n = k.n;
  static const char* argN[34] = {nullptr, "A", "B", "C", "I", "J", "K", "D", "E", "F", nullptr, "H", nullptr, "M", nullptr, nullptr, nullptr, "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z"};
  if (n == 0) return tr("Tom (null)");
  if (n <= 33) return std::string(tr("Lokal")) + (n >= 1 && n < 27 && argN[n] ? std::string(tr(", argument ")) + argN[n] : std::string());
  if (n < 100) return tr("Finnes ikke");
  if (n < 200) return tr("Felles, nullstilles ved av");
  if (n < 500) return tr("Felles (avhenger av styring)");
  if (n < 1000) return tr("Felles, permanent");
  static const std::map<long long, const char*> S = {{3000, N_("Alarm")}, {3001, N_("Timer, ms")}, {3002, N_("Timer, timer")}, {3003, N_("Enkeltblokk-kontroll")}, {3004, N_("Sperr overstyring")}, {3005, N_("Innstillinger")}, {3006, N_("Stopp med melding")}, {3011, N_("Dato")}, {3012, N_("Klokke")}, {3901, N_("Ferdige deler")}, {3902, N_("Antall deler som kreves")}, {4001, N_("Modal bevegelse")}, {4002, N_("Modalt plan")}, {4003, "G90/G91"}, {4005, "G94/G95"}, {4006, "G20/G21"}, {4007, "G40–G42"}, {4008, "G43/G49"}, {4010, "G98/G99"}, {4012, N_("Aktivt nullpunkt")}, {4107, N_("Modal D")}, {4109, N_("Modal F")}, {4111, N_("Modal H")}, {4113, N_("Modal M")}, {4114, N_("Modalt N")}, {4115, N_("Programnummer")}, {4119, N_("Modal S")}, {4120, N_("Modal T")}, {4130, N_("Aktiv G54.1 P")}};
  auto it = S.find(n);
  if (it != S.end()) return tr(it->second);
  const std::string ax = ctl.empty() ? "XYZABC" : machineDef(ctl).sysAx;
  static const char* WCS[] = {"EXT", "G54", "G55", "G56", "G57", "G58", "G59"};
  if (n >= 5001 && n <= 5086) {
    int g = int((n - 5001) / 20), a = int((n - 5001) % 20);
    const char* GN[] = {tr("Sluttpunkt"), tr("Maskinposisjon"), tr("Nåværende posisjon"), tr("Målt posisjon (G31)"), tr("Verktøylengde")};
    if (a < (int)ax.size()) return std::string(GN[g]) + " " + ax[a];
  }
  if (n >= 5201 && n <= 5326) { int a = int((n - 5201) % 20); if (a < (int)ax.size()) return std::string(tr("Nullpunkt ")) + WCS[(n - 5201) / 20] + " " + ax[a]; }
  if (n >= 7001 && n <= 7956) { int a = int((n - 7001) % 20); if (a < (int)ax.size()) return tr("Nullpunkt G54.1 P") + std::to_string((n - 7001) / 20 + 1) + " " + ax[a]; }
  if (n >= 1000 && n < 1200) return tr("Inn-/utgang mot PLS");
  if ((n >= 2000 && n < 3000) || (n >= 10000 && n < 14000)) return tr("Verktøykorreksjon");
  if (n >= 4000 && n < 4400) return tr("Modal informasjon");
  return tr("Systemvariabel");
}

}  // namespace nc
