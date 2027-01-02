// Maskintabellen: alt en ny oppføring må ha på plass. Går gjennom machines(), så nye maskiner prøves uten endring her
#include <cstdio>
#include <memory>
#include <set>

#include "../../gen/embedded.h"
#include "../../src/engine/analyze.h"
#include "../../src/engine/i18n.h"
#include "../../src/engine/machine.h"
#include "../../src/ui/lang.h"

using namespace nc;
static int n = 0, bad = 0;
static void ok(const std::string& t, bool r, const std::string& w = "") { n++; if (!r) { bad++; std::printf("FEIL %s %s\n", t.c_str(), w.c_str()); } }

// maskiner [en]: samme kontroll med engelsk valgt, så oversatte eksempler og snutter også kjøres
int main(int argc, char**) {
  auto data = nlohmann::json::parse(std::string((const char*)data_json));
  lang::init(data);
  if (argc > 1) { lang::english((const char*)en_json); i18n::en = true; }
  const std::set<std::string> EKS = {"maz", "ntx", "fl", "qt", "okuma-lb", "fanuc-mill"};  // én for hver måte å programmere på
  std::set<std::string> ids, names;
  int ver = 1;
  for (auto& m : machines()) {
    const std::string& c = m.id;
    ok(c + ": navn og id er unike", !c.empty() && ids.insert(c).second && names.insert(m.name).second && c != "mill" && c != "lathe" && c != "mazt");
    ok(c + ": normCtl beholder id-en", normCtl(c) == c, normCtl(c));
    ok(c + ": sier hva som er anslått", !m.note.empty());
    TimeCfg t = m.time; t.fix(); bool same = true; for (auto& f : TIME_FIELDS) same = same && t.*f.p == m.time.*f.p;
    ok(c + ": tidene er innenfor grensene", same);
    for (auto& s : m.spin) ok(c + ": spindelkode ender på 3 eller 4", (s.first % 10 == 3 || s.first % 10 == 4) && s.second >= -1 && s.second <= 2);
    bool hode = false; for (auto& g : data["ref"]) hode = hode || g["t"].get<std::string>().find(m.ref) != std::string::npos;
    ok(c + ": «lookup» viser til en gruppe i oppslaget", m.ref.empty() || hode, m.ref);
    ok(c + ": har egne koder i oppslaget", m.mill || !m.ref.empty() || !m.codes.empty());  // en fres i system B har de felles kodene
    for (auto g : {"G0", "G1", "G54", "G40", "M30"}) ok(c + ": oppslag " + g, lang::code(g, c).has_value());
    bool eks = false;
    for (auto& s : data["samples"]) eks = eks || detect(splitLines(i18n::comments(s["text"].get<std::string>())), "auto") == c;
    if (EKS.count(c)) ok(c + ": har et eksempel som kjennes igjen", eks);
    ok(c + ": har kodesnutter", !m.snippets.empty());
    auto run = [&](const std::string& txt) {
      Doc d; d.id = 1; d.ver = ver++; d.ctl = c; d.lathe = true; d.lines = splitLines(txt);
      Opt o; o.tm = m.time;
      Machine k({&d}, 1, o); k.run(); k.finish();
      std::string e;
      for (auto& p : k.probs) if (p.sev == "feil") e += p.msg + "; ";
      for (auto& p : analyze(d, {&d}).probs) if (p.sev == "feil") e += p.msg + "; ";
      return std::pair<std::string, double>(e, k.time);
    };
    for (auto& [nm, s] : m.snippets) { auto r = run("%\nO1\n" + i18n::comments(s) + (s.find("M30") == std::string::npos ? "\nM30" : "") + "\n%"); ok(c + ": snutten «" + nm + "»", r.first.empty(), r.first); }
    auto r = run("%\nO1\nG21 G90\nG0 X100. Z5.\nG1 Z-50. F0.2\nG0 X200. Z100.\nM30\n%");
    ok(c + ": enkelt program gir en rimelig tid", r.first.empty() && std::isfinite(r.second) && r.second > 0, r.first);
  }

  // ---- Hvilken maskin et program er laget for. M200–M205 finnes på både Integrex og QuickTurn ----
  auto kjenn = [&](const char* hva, const std::string& kode, const char* andre, const char* vent) {
    const std::string f = detect(splitLines(kode), andre);
    ok(std::string("gjenkjenning: ") + hva + " (ellers " + andre + ")", f == vent, "ble " + f + ", ikke " + vent);
  };
  for (const char* o : {"auto", "maz", "qt", "fl"}) {
    for (auto& [nm, s] : machineDef("maz").snippets) if (s.find("M6") != std::string::npos) kjenn(("snutten " + nm).c_str(), s, o, "maz");
    kjenn("Integrex, fres T1 M6", "%\nO1\nG21 G90 G40 G80\nT1 M6\nM200\nG97 S3000 M3\nG0 X0. Y0. Z50.\nG91 X10.\nM30\n%", o, "maz");
    kjenn("Integrex, verktøyet kalt på egen linje", "T2\nM6\nM202\nG97 S500 M203\nG0 X100. Z5.", o, "maz");
    kjenn("Integrex, bare B og M202", "M202\nG0 B90.\nG97 S500 M203\nX100. Z5.", o, "maz");
    kjenn("QuickTurn", "%\nO1\nG21 G40 G99\nT0101\nM200\nG97 S4000 M203\nG0 X60. Z-20. C0.\nG1 X28. F100\nM205\nM30\n%", o, "qt");
    kjenn("QuickTurn med stangmater: M6 åpner kjoksen", "G21 G40 G99\nT1212\nG0 X0. Z2.\nM6\nG4 U1.\nM7\nM202\nT0101\nG90 X40. Z-20. F0.2", o, "qt");
  }
  // G68.1 (rotasjon) finnes på både NTX og Fanuc dreiebenk
  kjenn("NTX med G68.1", "%\nO1\nG21 G90 G40\nT1 M6\nG0 B90.\nG68.1 X0 Z0 R30.\nG1 X20. F100\nG69.1\nM30\n%", "auto", "ntx");
  kjenn("Fanuc dreiebenk med G68.1", "%\nO1\nG21 G40 G99\nT0101\nG97 S1000 M3\nG0 X60. Z2.\nG68.1 X0 Z0 R30.\nG1 X20. F0.1\nG69.1\nM30\n%", "auto", "fl");
  const std::string tvil = "G97 S500 M203\nG0 X100. Z5.";  // her avgjør innstillingen
  kjenn("for lite å gå etter", tvil, "maz", "maz"); kjenn("for lite å gå etter", tvil, "qt", "qt"); kjenn("for lite å gå etter", tvil, "auto", "qt");

  // ---- Spindlene: hvilken som starter og stopper, og at det ikke varsles når den går ----
  auto spin = [&](const std::string& c, const std::string& kode) {
    Doc d; d.id = 1; d.ver = ver++; d.ctl = c; d.lathe = true; d.lines = splitLines("%\nO1\nG21 G40 G99\nT0101\nF0.1\n" + kode + "\nM30\n%");
    Opt o; o.tm = machineDef(c).time; o.rapid = 20000;
    Machine k({&d}, 1, o); k.run(); k.finish();
    struct S { bool varsel = false; int dir = -1; bool mill = false; double tid = 0; } r;
    for (auto& p : k.probs) r.varsel = r.varsel || p.msg == tr("Matebevegelse mens ingen spindel går");
    if (!k.steps.empty()) { r.dir = k.steps.back().dir; r.mill = k.steps.back().mill; }
    r.tid = k.time * 60;
    return r;
  };
  struct T { const char *c, *kode; bool varsel; int dir; bool mill; };
  for (auto& t : std::initializer_list<T>{
           {"qt", "G97 S500 M3\nG1 Z-5.", false, 3, false},
           {"qt", "M5\nM200\nG97 S4000 M204\nG1 Z-5.", false, 4, true},
           {"qt", "G97 S4000 M203\nG1 Z-5.\nM205\nG1 Z-6.", true, 3, true},
           {"qt", "G97 S500 M4\nM205\nG1 Z-5.", false, 4, false},  // M205 stopper bare det roterende verktøyet
           {"ntx", "M5\nG97 S3200 M14\nG1 Z-5.", false, 4, true},
           {"ntx", "G97 S3200 M13\nG1 Z-5.\nM5\nG1 Z-6.", true, 3, true},
           {"ntx", "M304\nG97 S900 M204\nG1 Z-5.", false, 4, false},
           {"ntx", "G97 S900 M203\nG1 Z-5.\nM205\nG1 Z-6.", true, 3, false},
           {"ntx", "G97 S3200 M13\nG1 Z-5.\nM46\nG1 Z-6.", false, 0, false},  // M46 slipper C-aksen: resten er dreiing, også før spindelen startes
           {"maz", "M902\nM200\nG97 S3200 M3\nG1 Z-5.\nM302\nG1 Z-6.", false, 0, false},
           {"maz", "G97 S900 M203\nM5\nG1 Z-5.", false, 3, false},
           {"maz", "G97 S900 M203\nM205\nG1 Z-5.", true, 3, false},
           {"maz", "G97 S900 M303\nM305\nG1 Z-5.", true, 3, false},
           {"fl", "M5\nG1 Z-5.", true, 0, false},
           {"fl", "G97 S900 M8\nG1 Z-5.", true, 0, false},
           {"fl", "M5\nG97 S900 M33\nG1 Z-5.", false, 0, false},  // koden for roterende verktøy er ikke kjent: ikke gjett, og ikke varsle
           {"fl", "M5\nM45\nG0 C90.\nS900\nM13\nG1 Z-5.", false, 0, true},
           {"fl", "G97 S900 M33\nG1 Z-5.\nM5\nG1 Z-6.", true, 0, false}}) {
    auto r = spin(t.c, t.kode);
    ok(std::string(t.c) + " spindel: " + t.kode, r.varsel == t.varsel && r.dir == t.dir && r.mill == t.mill, "varsel " + std::to_string(r.varsel) + ", retning " + std::to_string(r.dir) + ", fres " + std::to_string(r.mill));
  }
  // oppstart og stopp: S4000 på 6000 o/min per sekund = 0,667 s, og stoppen regnes som 60 % av det
  ok("qt: M203 og M205 tar tid", std::fabs(spin("qt", "G97 S4000 M203\nM205").tid - spin("qt", "G97").tid - 4000 / 6000.0 * 1.6) < 1e-6);

  // ---- Oppslag og veiviser mot håndboken ----
  for (auto& c : data["cycles"]) {
    const std::string g = c["g"], b = c["body"], a = c["after"];
    std::string felt; for (auto& ln : c["lines"]) for (auto& f : ln) felt += f["a"].get<std::string>();
    if (g == "G148") ok("veiviseren stopper banen med M765 før G149 (ellers alarm 1152)", a == "M765\nG149");
    if (g == "G140") ok("G140 står alene i blokken, uten F (ellers alarm 807)", felt.find('F') == std::string::npos);
    if (g == "G130") { std::string p; for (auto& f : c["lines"][2]) p += f["a"].get<std::string>(); ok("G130: hullet kan gis med Z og Y i mantelen", p == "XZY", p); }
    if (c["lines"].empty()) ok(g + ": veiviseren skriver koden som slår på", b.rfind(g, 0) == 0, b);
    for (auto& t : splitLines(b + "\n" + a)) if (t.find("{ax}") == std::string::npos) ok(g + ": " + t, !parse(t)->err());
  }
  for (auto& g : data["ref"]) for (auto& e : g["e"]) if (e[0] == "G148") ok("oppslaget for G148 har M765 før G149", e[3].get<std::string>().find("M765\nG149") != std::string::npos);
  // G90 er en dreiesyklus i G-kodesystem A, og G91 finnes ikke
  for (auto& m : machines()) if (m.sysA && !m.osp) for (auto& [nm, s] : m.snippets) for (auto& t : splitLines(s)) ok(m.id + " " + nm + ": ikke G90 eller G91", !parse(t)->hasG(900) && !parse(t)->hasG(910), t);

  ok("ukjent maskin blir Fanuc dreiebenk", machineDef("finnes-ikke").id == "fl" && !knownMachine("finnes-ikke") && normCtl("lathe") == "fl");
  std::printf("maskiner: %d av %d ok, %zu maskiner\n", n - bad, n, machines().size());
  return bad ? 1 : 0;
}
