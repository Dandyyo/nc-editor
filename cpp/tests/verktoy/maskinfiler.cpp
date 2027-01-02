// Maskinfilene: formatet, feilmeldingene, arv mellom filer og mappen på disken
#include <cstdio>
#include <filesystem>

#include "../../src/engine/index.h"
#include "../../src/engine/machine.h"
#include "../../src/engine/machinefile.h"
#include "../../src/engine/machines.h"
#include "../../src/ui/files.h"
#include "../../src/ui/machinedir.h"
#include "../../src/ui/settings.h"

using namespace nc;
namespace fs = std::filesystem;
static int n = 0, bad = 0;
static void ok(const std::string& t, bool r, const std::string& w = "") { n++; if (!r) { bad++; std::printf("FEIL %s: %s\n", t.c_str(), w.c_str()); } }
static std::string load(const std::vector<MachineText>& v) { std::string s; for (auto& e : loadMachines(v)) s += e.file + ": " + e.msg + "; "; return s; }
static void err(const std::string& json, const std::string& want) {
  const auto e = load({{"x.json", json}});
  ok("feil i " + json.substr(0, 60), e.find(want) != std::string::npos && !knownMachine("x"), e);
}

int main(int argc, char** argv) {
  const std::string dir = argc > 1 ? argv[1] : "/tmp/maskinfiler";
  ok("standardmaskinene leses uten feil", load({}).empty() && machines().size() == standardMachines().size());
  for (auto& m : machines()) {
    ok(m.id + ": har produsent og merknad", !m.maker.empty() && !m.note.empty());
    // Skrevet og lest tilbake: samme maskin, både alene og som forskjell fra en annen
    for (const MachineDef* base : {(const MachineDef*)nullptr, &machineDef("fl"), &m}) {
      MachineFile f; std::string e; MachineDef d = base ? *base : MachineDef();
      const std::string t = writeMachineFile(m, base);
      const bool r = readMachineFile(m.file, t, f, e) && applyMachineFile(f, d, e);
      ok(m.id + ": skrevet og lest" + (base ? " fra " + base->id : ""), r && writeMachineFile(d) == writeMachineFile(m), e);
    }
  }
  // ---- Arv ----
  const std::string a = R"({"based_on": "haas-vf", "name": "VF-3", /* rask */ "time": {"rapX": 30000}})", b = R"({"id":"b","based_on":"a","name":"VF-3 nr. 2"})";
  ok("egen maskin", load({{"b.json", b}, {"a.json", a}}).empty() && knownMachine("a") && knownMachine("b"));
  ok("arver resten", machineDef("b").mill && machineDef("b").time.rapX == 30000 && machineDef("b").time.rapY == machineDef("haas-vf").time.rapY && machineDef("b").own);
  ok("egne står først", machines()[0].own && machines()[1].own && !machines()[2].own);
  const int g0 = machinesGen();
  ok("egen utgave av en standardmaskin", load({{"min.json", R"({"id":"maz","based_on":"maz","spindles":{"max_rpm":{"main":4000}}})"}}).empty() && machineDef("maz").own && machineDef("maz").smax[1] == 4000 && machineDef("maz").mazatrol && standardDef("maz")->smax[1] != 4000);
  ok("telleren øker", machinesGen() == g0 + 1);
  const auto vcn = machineDef("mazak-vcn").time.rapX;
  ok("fjernet igjen", load({}).empty() && !machineDef("maz").own && machineDef("mazak-vcn").time.rapX == vcn);
  ok("ring", load({{"a.json", R"({"based_on":"b","name":"A"})"}, {"b.json", R"({"based_on":"a","name":"B"})"}}).find("ring") != std::string::npos && !knownMachine("a") && knownMachine("maz"));
  ok("samme id to ganger", load({{"a.json", a}, {"c.json", R"({"id":"a","name":"C"})"}}).find("a.json") != std::string::npos && machineDef("a").name == "VF-3");
  ok("navn uten id i en fil med mellomrom", load({{"Min Maskin.json", R"({"based_on":"fl","name":"Min"})"}}).empty() && knownMachine("min-maskin"));
  // ---- Feil ----
  err("{\"name\": \"X\",\n \"maker\" \"Y\"}", "Linje 2");
  err("[1]", "{");
  err(R"({"name":"X","spindels":{}})", "Mente du «spindles»");
  err(R"({"name":"X","type":"fres"})", "lathe");
  err(R"({"name":"X","time":{"rapX":"fort"}})", "time.rapX");
  err(R"({"name":"X","time":{"rapX":-5}})", "fra");
  err(R"({"name":"X","spindles":{"start":{"5":"main"}}})", "M5");
  err(R"({"name":"X","spindles":{"start":{"3":"hoved"}}})", "main");
  err(R"({"name":"X","based_on":"finnes-ikke"})", "finnes-ikke");
  err(R"({"name":"X","type":"mill"})", "gcode_system");
  err(R"({"name":"X","format":2})", "nyere versjon");
  err(R"({"maker":"X"})", "name");
  err(R"({"name":"X","id":"Å bc"})", "a–z");
  err(R"({"name":"X","codes":[{"title":"uten kode"}]})", "codes[1].code");
  err(R"({"name":"X","control":{"axis_order":"XXZ"}})", "axis_order");
  err(std::string(5000, '[') + "", "klammer");
  // ---- «detect» ----
  load({{"a.json", R"({"based_on":"fl","name":"A","detect":["HALL3 LYNX"]})"}});
  ok("kjennes igjen på ord", detect({"O1 (Lynx i hall3)", "G0 X1"}, "maz") == "a" && detect({"O1 (LYNX)", "G0 X1"}, "qt") == "qt");
  ok("valgt maskin gjelder når koden ikke sier noe annet", detect({"T0101", "M200", "M203"}, "a") == "a");
  ok("maskin uten fil regnes som Fanuc", machineDef("borte").id == "fl" && normCtl("borte") == "borte" && detect({"G0 X1. Z1.", "T0101", "G96 S100"}, "borte") == "fl");
  // ---- Innstillinger ----
  load({});
  { Settings o; readSettings(json{{"mach", "min-maskin"}}, o); ok("valgt maskin huskes selv om filen mangler", o.mach == "min-maskin"); }
  // ---- Mappen ----
  std::error_code ec; fs::remove_all(dir, ec);
  ok("første start flytter ingenting", machinedir::sync(dir).empty());
  size_t c = 0; for (auto& p : fs::directory_iterator(dir + "/standard")) { (void)p; c++; }
  ok("kopi av alle standardmaskinene", c == standardMachines().size());
  ok("de er ikke egne maskiner", machinedir::read(dir).empty());
  std::string t, e; files::read(dir + "/standard/haas-vf.json", t);
  ok("kopien kan leses som maskinfil", load({{"haas-vf.json", t}}).empty() && machineDef("haas-vf").own);
  auto put = [&](const std::string& f, const std::string& s) { files::writeAtomic(dir + "/" + f, s, nullptr, false); };
  put("standard/fanuc-mill.json", "// gammel\n{}");  // uten kontrollsum: laget eller endret av noen
  { std::string s = t; const size_t i = s.find("\"rapX\": "); s.replace(i, 13, "\"rapX\": 11000"); put("standard/haas-vf.json", s); }
  auto mv = machinedir::sync(dir);
  ok("endrede filer flyttes opp", mv.size() == 2 && fs::exists(dir + "/haas-vf.json") && fs::exists(dir + "/fanuc-mill.json"), std::to_string(mv.size()));
  { std::string s; files::read(dir + "/standard/haas-vf.json", s); ok("og originalen kommer tilbake", s == t); }
  fs::remove(dir + "/fanuc-mill.json");
  ok("endringen gjelder", machinedir::load(dir).empty() && machineDef("haas-vf").time.rapX == 11000 && machineDef("haas-vf").own);
  ok("ny runde flytter ingenting", machinedir::sync(dir).empty());
  ok("slettet fil ligger i «slettet»", machinedir::remove(dir, "haas-vf.json", e) && fs::exists(dir + "/slettet/haas-vf.json") && machinedir::load(dir).empty() && !machineDef("haas-vf").own, e);
  load({});
  std::printf("maskinfiler: %d av %d ok\n", n - bad, n);
  return bad ? 1 : 0;
}
