// Maskinene programmet kjenner. ALT som skiller én maskin fra en annen, står i maskinens egen fil (JSON).
// Standardmaskinene ligger i data/maskiner og bygges inn med tools/embed.py. Brukerens egne leses fra mappen «maskiner»
// ved siden av innstillingene (src/ui/machinedir.*). Formatet tolkes i machinefile.cpp og er forklart i wikien.
// Menyer, innstillinger, tidsmodell, kontroller, oppslag, kodesnutter og testene «maskiner» og «fuzz» følger filene.
#pragma once
#include <string>
#include <utility>
#include <vector>

#include "timing.h"

namespace nc {

struct MachineDef {
  std::string id;        // lagres i innstillinger og økt: skal aldri endres
  std::string name;      // vises til brukeren
  std::string ref;       // overskrifter i oppslaget med denne teksten gjelder bare denne maskinen
  std::string note;      // hva som er anslått eller ukjent
  std::string maker;     // overskrift i menyene
  std::string based;     // id-en til maskinen denne bygger på (tom: ingen)
  std::string source;    // hvor opplysningene kommer fra
  std::string file;      // filnavnet, uten mappe
  bool own = false;      // brukerens egen fil
  std::vector<std::string> detect;  // maskinen velges når alle ordene i én av linjene finnes i programmet
  struct Code { std::string code, title, help, insert; };
  std::vector<Code> codes;  // egne G- og M-koder i oppslaget

  // ---- Styring ----
  bool speedP = false;   // turtallet til roterende verktøy og andre spindel står i P på M-koden (Haas: M133 P2000)
  bool g14sub = false;   // G14 og G15 bytter mellom andre spindel og hovedspindel (Haas)
  bool mill = false;     // fresemaskin: X er ikke diameter, G17 og mating per minutt fra start, og emnet er en blokk
  bool osp = false;      // Okuma OSP: linjene oversettes i osp.cpp før de tolkes
  bool sysA = true;      // G-kodesystem A: U/V/W er inkrementelle, G90/G92/G94 er sykluser, G98/G99 er mating
  bool mazatrol = false; // Mazak EIA: IF/ELSE/ENDIF, DO1–DO127, L som antall i borsyklus, tall uten punkt i mm i sykluser
  bool g92S = false;     // turtallsgrensen settes med G92 S (ellers G50 S når sysA)
  bool g361 = false;     // verktøyskifte med G361/G362 B D, og G43 H som må stå alene
  bool peckFrac = false; // G83.5/G83.6 velger boremåte
  bool g75bore = false;  // G75, G77, G78 og G79 er borsykluser
  bool g109 = false;     // to revolvere i samme program: G109 L1/L2, og P alene som ventekode
  int waitLo = 0, waitHi = -1;  // M-koder som venter på den andre kanalen
  bool matrix = false;   // fra håndboken til Mazatrol Matrix (Integrex): G4 i omdreininger i G95, og speiling med M91/M92. Ikke kjent for andre
  std::string sysAx = "XYZABC";  // akserekkefølgen i #5001–, #5021–, #5041–, #5061–, #5201– og #7001–

  // ---- Akser ----
  bool mt = false;       // fresehode med B-akse
  double b0 = 0;         // vinkelen mellom verktøyet og spindelen når B står i 0
  bool uIsC = false;     // U dreier andre spindel (C2)
  bool tcpOpt = false;   // brukeren velger om G43.4 følger delen (parameter F85 bit 2)
  bool tail = false;     // bakdokke med egne M-koder

  // ---- Spindler ----
  // M-kode og spindelen den starter: 0 fres, 1 hoved, 2 andre, -1 fres når C-aksen er i bruk og ellers hoved.
  // Koden må ende på 3 (med klokken) eller 4 (mot klokken).
  std::vector<std::pair<int, int>> spin{{3, -1}, {4, -1}};
  std::vector<std::pair<int, int>> stop{{5, 0}, {5, 1}};  // M-kode og spindelen den stopper
  bool millKnown = true; // M-kodene for fresespindelen er kjent, så retningen kan kontrolleres
  int sub1 = 0, sub2 = 0;     // M-kodene som velger hovedspindel og andre spindel
  std::vector<int> cOff{3, 4};  // M-koder som slipper C-aksen

  // ---- Tall fra datablad eller anslag ----
  TimeCfg time;
  double smax[3] = {0, 0, 0};  // høyeste turtall: fres, hoved, andre (0 = ikke kontroller)
  struct { std::string label, tip, b0, b1, y0, y1; } lim;  // «Fyll inn for …» i endebegrensninger. Tom label = ingen knapp
  int chuck[2] = {12, 10};     // kjoks i tommer på hoved- og andre spindel

  std::vector<std::pair<std::string, std::string>> snippets;  // kodesnutter: navn og kode

  int spinOf(int m, bool cm) const { for (auto& s : spin) if (s.first == m) return s.second < 0 ? (cm ? 0 : 1) : s.second; return -1; }
  bool stops(int m, int k) const { for (auto& s : stop) if (s.first == m && s.second == k) return true; return false; }
  bool ownSpin() const { for (auto& s : spin) if (s.second == 0) return true; return false; }  // fresespindelen har egne M-koder
  bool hasSub() const { for (auto& s : spin) if (s.second == 2) return true; return false; }
  bool isWait(double m) const { return m >= waitLo && m <= waitHi; }
  bool offC(int m) const { for (int x : cOff) if (x == m) return true; return false; }
};

// Listen byttes når brukeren endrer en fil. Eldre lister beholdes, så en simulering som pågår, kan trygt peke på sin maskin
const std::vector<MachineDef>& machines();
int machinesGen();  // øker når listen byttes. Skal være med i nøkler for det som regnes ut fra maskinen
struct MachineText { std::string file, text; };
struct MachineError { std::string file, msg; };
// Leser standardmaskinene og brukerens filer på nytt. En fil med feil tas ikke med, og grunnen står i svaret
std::vector<MachineError> loadMachines(const std::vector<MachineText>& own);
const std::vector<MachineText>& standardMachines();  // filene som er bygget inn
const MachineDef* standardDef(const std::string& id);  // slik den følger med, også når brukeren har en egen med samme id
bool knownMachine(const std::string& id);
// Ukjent navn gir Fanuc dreiebenk. «mill» er en enkel fres som bare testene mot JavaScript bruker
const MachineDef& machineDef(const std::string& id);

}  // namespace nc
