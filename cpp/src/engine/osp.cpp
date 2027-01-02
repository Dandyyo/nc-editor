#include "osp.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include "i18n.h"
#include "util.h"

namespace nc {

namespace {
struct Item { char kind; std::string name, val; };  // kind: W ord (name = adressen), A tilordning, K nøkkelord (val = resten)
bool nameCh(char c) { return isUp(c) || isDig(c) || c == '_'; }
const std::set<std::string> KEEP = {"SIN", "COS", "TAN", "ATAN", "ASIN", "ACOS", "SQRT", "ABS", "BIN", "BCD", "ROUND", "FIX", "FUP", "LN", "EXP", "EQ", "NE", "GT", "GE", "LT", "LE", "AND", "OR", "XOR", "MOD"};
bool number(const std::string& s) { return !s.empty() && s.find_first_not_of("+-.0123456789") == std::string::npos && !isNil(parseNum(s)); }
std::string dec(double v) { std::string s = fmt(v, 6); return s.find('.') == std::string::npos ? s + "." : s; }

struct Scan {
  std::string s; size_t i = 0;
  void sp() { while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) i++; }
  bool end() { sp(); return i >= s.size(); }
  std::string name() { size_t a = i; while (i < s.size() && nameCh(s[i])) i++; return s.substr(a, i - a); }
  std::string num() { size_t a = i; if (i < s.size() && (s[i] == '-' || s[i] == '+')) i++; while (i < s.size() && (isDig(s[i]) || s[i] == '.')) i++; return s.substr(a, i - a); }
  // [ … ] med innholdet oversatt. Variabler får navnet sitt: V1 blir #<V1>
  std::string bracket() {
    std::string o = "["; i++;
    while (i < s.size() && s[i] != ']') {
      if (s[i] == '[') { o += bracket(); continue; }
      if (isUp(s[i])) { std::string n = name(); o += KEEP.count(n) ? n : "#<" + n + ">"; continue; }
      if (isDig(s[i])) { o += num(); continue; }
      if (s[i] != ' ') o += s[i];
      i++;
    }
    if (i < s.size()) i++;
    return o + "]";
  }
  // Et uttrykk uten klammer rundt: X=V1+2 Z=V2. Det slutter der det kommer noe annet enn et regnetegn etter en verdi
  std::string expr() {
    std::string o;
    for (;;) {
      sp();
      while (i < s.size() && (s[i] == '-' || s[i] == '+')) { o += s[i++]; sp(); }
      if (i >= s.size()) break;
      if (s[i] == '[') o += bracket();
      else if (isUp(s[i])) { std::string n = name(); sp(); if (KEEP.count(n)) { o += n; if (i < s.size() && s[i] == '[') o += bracket(); } else { o += "#<" + n + ">"; if (i < s.size() && s[i] == '[') bracket(); } }
      else if (isDig(s[i]) || s[i] == '.') o += num();
      else { i++; break; }
      sp();
      if (i < s.size() && std::string("+-*/").find(s[i]) != std::string::npos) { o += s[i++]; continue; }
      break;
    }
    return o;
  }
};

struct Lap { int at = 0; bool face = false; long long p = 0, q = 0; bool end = false; };
struct Trans {
  bool mill, turrets;
  std::vector<OspNote>& notes;
  std::map<std::string, long long> lab;   // navnet på en N-etikett
  std::map<std::string, Lap> lap;         // konturene mellom G81/G82 og G80
  std::set<std::string> said;
  bool inc = false, cyc = false; int mot = 0, plane = 18; std::string open;
  int line = 0;

  void note(const std::string& key, const std::string& m) { if (said.insert(key).second) notes.push_back({line, m}); }
  void skipG(const std::string& g) { note(g, "Okuma G" + g + tr(" er ikke med i simuleringen. Resten av programmet vises uten den.")); }
  long long label(const std::string& n) {  // n uten N
    if (std::all_of(n.begin(), n.end(), isDig)) return toLL(n.substr(0, 8));
    auto it = lab.find(n);
    return it != lab.end() ? it->second : lab.emplace(n, 90000001 + (long long)lab.size()).first->second;
  }

  static std::string split(const std::string& t, std::string& cm) {  // koden uten kommentarer, store bokstaver
    std::string c;
    for (size_t i = 0; i < t.size();) {
      if (t[i] == '(') { size_t e = t.find(')', i); e = e == std::string::npos ? t.size() : e + 1; cm += (cm.empty() ? "" : " ") + t.substr(i, e - i); i = e; c += ' '; }
      else c += up(t[i++]);
    }
    return trim(c);
  }
  std::vector<Item> items(Scan& z) {
    std::vector<Item> r;
    while (!z.end()) {
      const char c = z.s[z.i];
      if (c == '[' ) { z.bracket(); note("[", tr("Okuma: klammen her er ikke forstått og er hoppet over")); continue; }
      if (!isUp(c)) { z.i++; continue; }
      const size_t a = z.i;
      std::string n = z.name();
      z.sp();
      const bool sub = z.i < z.s.size() && z.s[z.i] == '[';  // VZOFZ[1]=…: systemvariabler med nummer
      if (sub && n.size() > 1) {
        z.bracket(); z.sp();
        if (z.i < z.s.size() && z.s[z.i] == '=') { z.i++; z.expr(); }
        note(n, "Okuma " + n + "[ ]" + tr(" er ikke med i simuleringen."));
        continue;
      }
      if (z.i < z.s.size() && z.s[z.i] == '=') {
        z.i++;
        std::string e = z.expr();
        if (n.size() == 1) r.push_back({'W', n, number(e) ? e : "[" + e + "]"});
        else if (n == "SB") r.push_back({'W', "S", number(e) ? e : "[" + e + "]"});  // turtallet til det roterende verktøyet
        else if (!e.empty()) r.push_back({'A', n, e});
        continue;
      }
      if (n == "CALL" || n == "MODIN") { z.sp(); std::string o = z.name(); r.push_back({'K', n, o}); continue; }
      if (n == "RTS" || n == "MODOUT" || n == "IF" || n == "GOTO" || n == "DEF" || n == "END" || n == "DRAW") { r.push_back({'K', n, ""}); if (n == "DEF" || n == "DRAW") z.i = z.s.size(); continue; }
      z.i = a + 1;
      if (c == 'N') { r.push_back({'W', "N", z.name()}); continue; }
      if (c == 'O') { r.push_back({'W', "O", z.name()}); continue; }
      z.sp();
      std::string v = z.num();
      if (!v.empty()) r.push_back({'W', std::string(1, c), v});
      else if (z.i < z.s.size() && z.s[z.i] == '[') r.push_back({'W', std::string(1, c), z.bracket()});
      else { z.i = a; const std::string w = z.name(); if (!w.empty()) note(w, "Okuma " + w + tr(" er ikke med i simuleringen.")); }
    }
    return r;
  }

  // Finn konturene først: G85 står som regel foran dem
  void scan(const std::vector<std::string>& in) {
    std::string cur;
    for (line = 0; line < (int)in.size(); line++) {
      std::string cm; const std::string c = split(in[(size_t)line], cm);
      if (c.empty() || (c[0] != 'N' && c.find("G80") == std::string::npos)) continue;
      Scan z{c};
      std::string n; if (c[0] == 'N') { z.i = 1; n = z.name(); }
      const std::string rest = " " + c.substr(z.i) + " ";
      auto hasG = [&](const char* g) { const size_t k = rest.find(g); return k != std::string::npos && !isDig(rest[k + 3]) && rest[k + 3] != '.'; };
      if (!n.empty() && (hasG("G81") || hasG("G82"))) { cur = n; Lap l; l.at = line; l.face = hasG("G82"); l.p = label(n); l.q = 95000001 + (long long)lap.size(); lap.emplace(n, l); }
      else if (hasG("G80") && !cur.empty()) { lap[cur].end = true; cur.clear(); }
    }
  }

  std::string run(const std::string& text) {
    std::string cm, c = split(text, cm);
    if (c.empty() || c[0] == '%') return text;
    if (c[0] == '$') return "(" + c.substr(1, c.find('%') == std::string::npos ? std::string::npos : c.find('%') - 1) + ")";
    std::string pre, out, asg;
    if (c[0] == '/') { pre = "/"; c = c.substr(1); if (!c.empty() && isDig(c[0])) { pre += c[0]; c = c.substr(1); } }
    Scan z{c};
    std::vector<Item> it = items_if(z, out);
    auto fin = [&](const std::string& s) { return pre + s + (cm.empty() ? "" : " " + cm); };
    // Programnavn og etikett
    if (!it.empty() && it[0].kind == 'W' && it[0].name == "O") { const auto& n = it[0].val; return fin(!n.empty() && std::all_of(n.begin(), n.end(), isDig) ? "O" + n : "O<O" + n + ">"); }
    std::string lbl;
    if (!it.empty() && it[0].kind == 'W' && it[0].name == "N") { lbl = it[0].val; if (!lbl.empty()) pre += "N" + std::to_string(label(lbl)) + " "; it.erase(it.begin()); }
    if (!out.empty()) return fin(out);
    std::vector<std::string> G; std::map<char, std::string> W; std::vector<int> M; std::string T, arg;
    for (auto& x : it) {
      if (x.kind == 'A') { if (x.name != "HP") asg += "#<" + x.name + ">=" + x.val + " "; }
      else if (x.kind == 'K') {
        if (x.name == "RTS") return fin("M99");
        if (x.name == "CALL") { const bool d = x.val.size() > 1 && std::all_of(x.val.begin() + 1, x.val.end(), isDig); arg = d ? "M98 P" + x.val.substr(1) : "M98 <" + x.val + ">"; }
        else if (x.name == "MODIN" || x.name == "MODOUT") note("MODIN", tr("Okuma MODIN (underprogram etter hver bevegelse) er ikke med i simuleringen."));
      } else if (x.name == "G") { std::string g = x.val; while (g.size() > 1 && g[0] == '0') g.erase(0, 1); G.push_back(g); }
      else if (x.name == "M") { if (number(x.val)) M.push_back((int)parseNum(x.val)); }
      else if (x.name == "N") arg += x.val;  // konturen i G85 NLAP1
      else if (x.name == "T") T = x.val;
      else if (!x.name.empty()) W[x.name[0]] = x.val;
    }
    if (!open.empty() && std::find(G.begin(), G.end(), "80") != G.end()) { const long long q = lap[open].q; open.clear(); return "N" + std::to_string(q) + (cm.empty() ? "" : " " + cm); }  // slutten på konturen
    if (startsWith(arg, "M98")) { auto q = W.find('Q'); return fin(asg + arg + (q != W.end() ? " L" + q->second : "")); }
    return fin(asg + (mill ? milling(G, W, M, T) : turning(G, W, M, T, arg)));
  }
  // IF [V1 EQ 2] N10 og GOTO N10. Gir de andre ordene når linjen ikke er et hopp
  std::vector<Item> items_if(Scan& z, std::string& out) {
    Scan k = z;
    std::string lb;
    k.sp();
    if (k.i < k.s.size() && k.s[k.i] == 'N') { const size_t a = k.i; k.i++; lb = k.name(); k.sp(); z.i = a; }
    auto target = [&](Scan& q) { q.sp(); if (q.s.compare(q.i, 4, "GOTO") == 0) { q.i += 4; q.sp(); } if (q.i < q.s.size() && q.s[q.i] == 'N') { q.i++; return std::to_string(label(q.name())); } return std::string(); };
    std::vector<Item> r; if (!lb.empty()) r.push_back({'W', "N", lb});
    if (k.s.compare(k.i, 4, "GOTO") == 0) { const std::string t = target(k); if (!t.empty()) { out = "GOTO " + t; return r; } }
    if (k.s.compare(k.i, 2, "IF") == 0 && (k.i + 2 >= k.s.size() || !nameCh(k.s[k.i + 2]))) {
      k.i += 2; k.sp();
      if (k.i < k.s.size() && k.s[k.i] == '[') { const std::string b = k.bracket(), t = target(k); if (!t.empty()) { out = "IF " + b + " GOTO " + t; return r; } note("IF", tr("Okuma: IF uten et hopp til N er ikke med i simuleringen.")); out = " "; return r; }
    }
    return items(z);
  }

  static void put(std::string& o, const std::string& w) { o += (o.empty() ? "" : " ") + w; }
  static std::string half(const std::string& v) { return number(v) ? dec(parseNum(v) / 2) : "[" + v + "/2]"; }
  static std::string neg(const std::string& v) { return number(v) ? dec(-parseNum(v)) : "[0-" + v + "]"; }
  static std::string full(const std::string& v) { return number(v) ? dec(parseNum(v)) : v; }
  std::string offset(const std::map<char, std::string>& W) {
    auto h = W.find('H'); if (h == W.end() || !number(h->second)) return "";
    const int n = (int)parseNum(h->second);
    return n < 1 ? "" : n <= 6 ? "G" + std::to_string(53 + n) : "G54.1 P" + std::to_string(n - 6);
  }
  // Lengder og vinkler skrives med desimalpunkt, så innstillingen «X100 = 0,100 mm» ikke gjelder. Okuma regner vanligvis X500 som 500 mm
  void tail(std::string& o, std::map<char, std::string>& W, const std::vector<int>& M, const std::string& order) {
    for (char k : order) { auto i = W.find(k); if (i != W.end()) put(o, std::string(1, k) + (std::string("XYZUVWABCIJKRQ").find(k) != std::string::npos ? full(i->second) : i->second)); }
    for (int m : M) if (m != 98 && m != 99 && m != 96 && m != 97 && m != 198) put(o, "M" + std::to_string(m));  // M98 og M99 er trykket på bakdokken, ikke underprogram
  }

  std::string turning(const std::vector<std::string>& G, std::map<char, std::string>& W, const std::vector<int>& M, std::string T, const std::string& ref) {
    std::string o;
    auto has = [&](char k) { return W.count(k) > 0; };
    auto g = [&](const char* n) { return std::find(G.begin(), G.end(), n) != G.end(); };
    if (!T.empty()) {  // T010203: radiuskorreksjon 01, verktøy 02, korreksjon 03
      if (number(T) && T.size() > 4 && T.find('.') == std::string::npos) T = T.substr(T.size() - 4);
      put(o, "T" + T);
    }
    // LAP: konturen og syklusene som bruker den
    for (const char* n : {"85", "86", "87"}) if (g(n)) {
      auto l = lap.find(ref);
      if (l == lap.end() || !l->second.end) { notes.push_back({line, "G" + std::string(n) + tr(": finner ikke konturen N") + ref + tr(" mellom G81/G82 og G80")}); tail(o, W, M, "S"); return o; }
      const std::string pq = " P" + std::to_string(l->second.p) + " Q" + std::to_string(l->second.q);
      if (n[1] == '7') { tail(o, W, M, "S"); put(o, "G70" + pq); return o; }
      if (n[1] == '6') note("86", tr("Okuma G86 (kopidreiing) vises som grovdreiing i trinn, G85."));
      const std::string d = has('D') ? half(W['D']) : "";
      put(o, std::string(l->second.face ? "G72" : "G71") + pq);
      if (!d.empty()) put(o, "D" + (l->second.face ? full(W['D']) : d));
      for (char k : {'U', 'W'}) if (has(k)) put(o, std::string(1, k) + full(W[k]));
      W.erase('D'); W.erase('U'); W.erase('W');
      tail(o, W, M, "FS");
      return o;
    }
    bool thread = false, cut = false;
    std::string corner;
    for (auto& n : G) {
      const int v = (int)parseNum(n);
      if (n == "90") inc = false;
      else if (n == "91") inc = true;
      else if (n == "94") put(o, "G98");
      else if (n == "95") put(o, "G99");
      else if (n == "15" || n == "16") { const auto f = offset(W); W.erase('H'); if (!f.empty()) put(o, f); }
      else if (n == "13" || n == "14") { if (turrets) { put(o, n == "13" ? "G109 L1" : "G109 L2"); } }
      else if (n == "140") put(o, "M901");
      else if (n == "141") put(o, "M902");
      else if (n == "20" || n == "21") { put(o, "G28 U0 W0"); W.clear(); }
      else if (n == "4") { put(o, "G4 X" + (has('F') ? full(W['F']) : has('P') ? full(W['P']) : std::string("0."))); W.clear(); }
      else if (n == "0" || n == "1" || n == "2" || n == "3") { put(o, "G" + n); mot = v; cyc = false; }
      else if (n == "101") { put(o, "G1"); mot = 1; cyc = false; }
      else if (n == "102" || n == "103" || n == "132" || n == "133") { put(o, "G1"); mot = 1; cyc = false; note(n, "Okuma G" + n + tr(" (bue med C-aksen) vises som en rett linje til endepunktet.")); W.erase('L'); }
      else if (n == "33") { put(o, "G32"); mot = 33; }
      else if (n == "34" || n == "35") { put(o, "G32"); mot = 33; note(n, "Okuma G" + n + tr(": stigningen vises som konstant.")); }
      else if (n == "17" || n == "18" || n == "19") { put(o, "G" + n); plane = v; }
      else if (n == "40" || n == "41" || n == "42" || n == "50" || n == "96" || n == "97") put(o, "G" + n);
      else if (n == "71") thread = true;
      else if (n == "73" || n == "74") {
        // D er stikket før retretten, og K (G73) eller I (G74) flytter til neste spor. Diameterverdier i X
        put(o, n == "73" ? "G75" : "G74"); cut = true;
        const bool od = n == "73";
        std::string d = has('D') ? (od ? half(W['D']) : full(W['D'])) : "", s = od ? (has('K') ? full(W['K']) : "") : (has('I') ? half(W['I']) : "");
        W.erase('D'); W.erase('K'); W.erase('I'); W.erase('L'); W.erase('E');
        if (!d.empty()) put(o, (od ? "P" : "Q") + d);
        if (!s.empty()) put(o, (od ? "Q" : "P") + s);
      }
      else if ((n == "75" || n == "76") && has('L')) { corner = (n == "75" ? ",C" : ",R") + full(W['L']); W.erase('L'); }
      else if (n == "180" || n == "80") { put(o, "G80"); cyc = false; }
      else if (v >= 181 && v <= 184 && n.find('.') == std::string::npos) {
        // I og K er avstanden i ilgang ned til R-planet, I som diameter. D er stikket
        const bool od = has('I') || (!has('K') && plane == 19);
        put(o, v == 184 ? (od ? "G88" : "G84") : od ? "G87" : "G83"); cyc = true;
        if (od && has('I')) put(o, "R" + neg(half(W['I']))); else if (has('K')) put(o, "R" + neg(W['K']));
        if (has('D') && v != 184) put(o, "Q" + (od ? half(W['D']) : full(W['D'])));
        for (char k : {'I', 'K', 'D', 'Q', 'L', 'E', 'R'}) W.erase(k);
      }
      else if (n == "81" || n == "82") {  // konturen kjøres bare fra G85 og G87. Ellers hoppes den over
        for (auto& [nm, l] : lap) if (l.at == line && l.end) { open = nm; return "GOTO " + std::to_string(l.q); }
        skipG(n);
      }
      else if (n == "84") { note(n, tr("Okuma G84 (nye skjæredata inne i G85) er ikke med i simuleringen.")); return ""; }
      else if (n == "110" || n == "111" || n == "64" || n == "65" || n == "22" || n == "29") {}  // uten betydning for banen
      else if (n == "136" || n == "137") note("137", tr("Okuma G137 (X og Y på enden, med C-aksen) er ikke med i simuleringen. Banen i denne delen blir feil."));
      else { skipG(n); if (v >= 72) { std::map<char, std::string> e; tail(o, e, M, ""); return o; } }
    }
    if (thread) {  // H og D er diameterverdier. J er antall gjenger på lengden F
      if (!has('X') || !has('Z') || !has('H')) { notes.push_back({line, tr("Okuma G71 (gjenging) trenger X, Z og H")}); return o; }
      std::string f = has('F') ? W['F'] : "";
      if (has('J') && number(f) && number(W['J']) && parseNum(W['J']) > 0) f = dec(parseNum(f) / parseNum(W['J']));
      if (has('A')) note("71A", tr("Okuma G71 med A (konisk gjenge) vises som sylindrisk. Bruk I."));
      put(o, "G76 X" + full(W['X']) + " Z" + full(W['Z']) + " K" + half(W['H']) + " D" + (has('D') ? half(W['D']) : half(half(half(W['H'])))) + (has('I') ? " R" + full(W['I']) : "") + (f.empty() ? "" : " F" + full(f)));
      std::map<char, std::string> e; std::vector<int> m2; for (int m : M) if ((m < 32 || m > 34) && (m < 73 || m > 75)) m2.push_back(m);  // måten det mates inn på
      tail(o, e, m2, "");
      return o;
    }
    if (has('L') && (mot == 2 || mot == 3) && !cyc && !cut) { W['R'] = W['L']; }
    W.erase('L');
    if (has('W')) { note("W", tr("Okuma: W-aksen (andre spindel) er ikke med i simuleringen.")); W.erase('W'); }
    W.erase('U'); W.erase('D'); W.erase('E'); W.erase('J');
    if (!(turrets && W.size() == 1 && G.empty() && M.empty())) W.erase('P');
    if (inc) for (auto [a, b] : std::initializer_list<std::pair<char, char>>{{'X', 'U'}, {'Z', 'W'}, {'Y', 'V'}, {'C', 'H'}}) if (has(a)) { W[b] = full(W[a]); W.erase(a); }
    if (!inc) W.erase('H');
    tail(o, W, M, "XUYVZWCHBIKRSFP");
    if (!corner.empty()) { const size_t m = o.find(" M"); o.insert(m == std::string::npos ? o.size() : m, " " + corner); }
    return o;
  }

  std::string milling(const std::vector<std::string>& G, std::map<char, std::string>& W, const std::vector<int>& M0, const std::string& T) {
    std::string o;
    std::vector<int> M;
    if (!T.empty()) put(o, "T" + T);
    bool noH = false;
    for (auto& n : G) {
      const int v = (int)parseNum(n);
      const bool cycle = (v >= 81 && v <= 87) || v == 89 || v == 73 || v == 74 || v == 76;
      if (n == "15" || n == "16") { const auto f = offset(W); noH = true; if (!f.empty()) put(o, f); }
      else if (n == "56") put(o, "G43");          // lengdekorreksjon i Z
      else if (n == "53") put(o, "G49");          // lengdekorreksjon av
      else if (n == "54" || n == "55" || (v >= 57 && v <= 59)) { noH = true; skipG(n); }
      else if (n == "71") { W.erase('Z'); }       // nivået M53 går tilbake til
      else if (n == "4") { put(o, "G4 X" + (W.count('F') ? full(W['F']) : W.count('P') ? full(W['P']) : std::string("0."))); W.clear(); }
      else if (cycle || n == "80" || v <= 3 || (v >= 17 && v <= 21) || v == 30 || (v >= 40 && v <= 42) || v == 90 || v == 91 || (v >= 94 && v <= 97)) put(o, "G" + n);
      else if (v >= 60 && v <= 64 && v != 62) {}  // nøyaktig stopp
      else { skipG(n); if (n == "11" || n == "10" || n == "62" || n == "50" || n == "51") { W.clear(); } }
    }
    if (noH) W.erase('H');
    for (int m : M0) { if (m == 53 || m == 52) put(o, "G98"); else if (m == 54) put(o, "G99"); else M.push_back(m); }  // retrett i borsyklusene
    tail(o, W, M, "XYZABCIJKRQPDHSFL");
    return o;
  }
};
}  // namespace

std::vector<std::string> ospLines(const std::vector<std::string>& in, bool mill, bool turrets, std::vector<OspNote>& notes) {
  Trans t{mill, turrets, notes, {}, {}, {}};
  if (!mill) t.scan(in);
  std::vector<std::string> r; r.reserve(in.size());
  for (t.line = 0; t.line < (int)in.size(); t.line++) r.push_back(t.run(in[(size_t)t.line]));
  return r;
}

int ospLooks(const std::vector<std::string>& lines) {
  int k = 0, la = 0, mi = 0;
  for (auto& t : lines) {
    std::string cm, c;
    c = Trans::split(t, cm);
    if (c.empty()) continue;
    c = " " + c + " ";
    auto word = [&](const std::string& w) { for (size_t i = 0; (i = c.find(w, i)) != std::string::npos; i++) if (!nameCh(c[i - 1]) ) return i + w.size(); return size_t(0); };
    auto lone = [&](const std::string& w) { const size_t e = word(w); return e && !nameCh(c[e]); };
    if (lone("RTS") || word("CALL O")) k += 2;
    if (const size_t e = word("NLAP")) { (void)e; k += 2; la += 2; }
    if ((lone("G85") || lone("G87")) && c.find(" N") != std::string::npos && c.find(" N") > c.find("G8")) { k += 2; la += 2; }
    if (lone("G15") && word("H") && !lone("G43")) { k += 2; mi++; }
    if (lone("G56") && word("H") && k) mi++;
    if (const size_t e = word("VC"); e && isDig(c[e]) && c.find('=') != std::string::npos) k += 2;
    if (c[1] == '$' && c.find(".MIN%") != std::string::npos) k += 2;
    if (const size_t e = word("T"); e && isDig(c[e]) && c.find_first_not_of("0123456789", e) - e == 6) { la += 2; k++; }
    if (word("SB=")) { k += 2; la++; }
    if (lone("M6") || lone("M06")) mi++;
    if (word("Y")) mi++;
    if (lone("G96")) la++;
  }
  return k < 2 ? 0 : la >= mi ? 1 : 2;
}

}  // namespace nc
