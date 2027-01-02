// 3D-modell av emnet for fler-operasjonsmaskiner (dreiing + fresing, begge spindler)
//
// Her oversettes programmet til former som tas bort fra emnet. Selve emnet ligger i tri.h.
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../engine/analyze.h"
#include "../engine/machine.h"
#include "cutsim.h"
#include "fixture.h"
#include "tools.h"
#include "tri.h"

// Plassering av andre spindel i forhold til hovedspindelen
struct SubXf {
  bool on = true;
  double L = 0;      // Z0 på andre spindel ligger L mm bak Z0 på hovedspindelen
  double C = 0;      // vinkel ved overføring (grader)
  bool mirY = false; // speil Y
};

// Én dreieoperasjon: skjærets form i (z, r) i forhold til programmert punkt
struct TurnShape {
  std::vector<std::array<double, 2>> poly;
  double beta = 0, w = 0;   // retning mot holderen (rad), stikkbredde
  double base = 0, dir = 0; // grunnholderens akse, og retningen fra spissen inn i skjæret (rad fra Z+ mot X+)
  double kr = 0;            // innstillingsvinkelen skjæret får når vinkelen mot holderen er oppgitt (grader, 0 = ikke regnet)
  double cz = 0, cr = 0;    // fra programmert punkt til senter av neseradien
  double tz = 0, tr = 0;    // det samme slik styringen regner ved G41/G42: fra tuppen, uansett hvor verktøyet er målt
  double gouge = 0;             // mm av konturen der platen ikke går klar
  int tool = -1;
  // holderen i samme plan: konvekse mangekanter rundt spissen (sete, skaft eller borestang)
  std::vector<std::vector<std::array<double, 2>>> hold;
  std::vector<std::array<double, 2>> nose;  // neseradien alene
  // det som prøves mot emnet i ilgang: platen når målene er kjent, ellers bare spissen. Flere: alle må treffe (ukjent hjørne på stikkstål)
  std::vector<std::vector<std::array<double, 2>>> rap;
  std::vector<std::vector<std::array<double, 2>>> body;  // bor, brotsj og tapp: skaft og holder på den ene siden av aksen
  bool idle = false;                        // verktøyet mates aldri (G1 er glemt?): stillingen er ukjent, så bare spissen prøves
  bool bore = false, est = true;            // borestang; anslåtte holdermål
  double barD = 0, az = 0, ar = 0;          // skaftbredde eller stangdiameter, og skaftets retning
  double barZ = 0, barR = 0, barL = 0;      // borestang: fra-punkt på midtlinjen og lengde
};
// Form på dreieplaten i (z, r): spiss i origo, holder i retning beta, nedre skjærkant i vinkel beta+e0
std::vector<std::array<double, 2>> insertPoly(const ToolDef& d, double beta, double e0, double ang, double& cz, double& cr, double* tz = nullptr, double* tr = nullptr);

struct SolidRun {
  long long gen = [] { static std::atomic<long long> n{0}; return ++n; }();  // til nøkler for mellomlagring: en ny beregning kan få samme adresse
  uint64_t path = 0, key = 0;           // solidPath og solidKey for det som ble regnet
  Solid start;
  SubXf xf;
  std::vector<ToolDef> defs;            // per verktøyindeks
  std::vector<CompPath> comp;           // G41/G42: senteret av skjæret per steg
  std::map<int, std::vector<std::array<double, 3>>> compOf;  // steg -> punktene langs senterbanen
  std::vector<int> shapeOf;             // per steg: indeks i shapes (-1 = ingen dreiefjerning)
  std::vector<TurnShape> shapes;
  std::vector<int> hits;                // ilgang gjennom materialet (stegindekser)
  std::vector<int> bodyHits;            // hals, skaft eller holder inne i materialet (oppgitte mål)
  std::vector<int> estHits;             // det samme med anslåtte mål
  std::vector<float> reach;             // per verktøy: så høyt over spissen står materialet innenfor holderen (mm)
  std::vector<std::pair<int, std::shared_ptr<Solid>>> ck;
  int skipped = 0;                      // steg med ukjent verktøy
  double ms = 0;
  Chuck chuck[2];                       // oppspenning på hovedspindel og andre spindel
  FixGeo fix[2];                        // plassert ut fra emnet
  std::vector<int> fixHits, fixEst;     // verktøy, eller holder med anslåtte mål, i kjoks eller bakker
  std::vector<uint8_t> mark;            // per steg: 1 ilgang i materialet, 2 hals eller holder, 4 det samme med anslåtte mål, 8 kjoks eller bakker, 16 det samme med anslåtte mål
  std::vector<float> vol;               // avvirket volum per steg (mm3)
  std::vector<float> cut;               // hvor mye av steget som skar (mm)
  std::vector<float> axv;               // fresing: hvor spredt langs verktøyaksen det ble skåret (varians, mm2)
  std::vector<uint8_t> tagOf;           // verktøyfarge per verktøyindeks
  std::vector<double> tagT;             // T-nummer per farge
  std::atomic<float> progress{0};
  std::atomic<bool> cancel{false};
  std::atomic<bool> done{false};
  const char* err = nullptr;            // hvorfor beregningen stoppet; settes før done
};
// Finn bredde og programmert hjørne på stikkstål der de ikke er oppgitt, ut fra resten av programmet. Uten holdepunkter endres ingenting.
void inferGrooves(const nc::Machine& m, std::vector<ToolDef>& defs);
// Finn stikkbredde og programmert hjørne ut fra CAD-modellen. dist: avstand til modellflaten i (z, r), positiv utenfor.
// ti: verktøyindeksene som er samme verktøy. Returnerer false når ingen bredde går klar av modellen.
bool fitGroove(const SolidRun& run, const nc::Machine& m, const std::vector<int>& ti, const std::function<float(double z, double r)>& dist, ToolDef& d);
// Kjør hele programmet (kan ta litt tid; kalles i bakgrunnen)
void runSolid(SolidRun& run, const nc::Machine& m);
// Alt beregningen leser av banen, og av resten (verktøy, kompensert bane, emne og oppspenning), som ett tall. Er tallene like, blir
// emnet likt: da kan en endring i kommentarer, S, F og M-koder beholde det som er regnet. Nye felt som runSolid leser, må inn her.
uint64_t solidPath(const nc::Machine& m);
uint64_t solidKey(const SolidRun& run, const std::string& stock);
// Fortsett fra steg "from" til "to"
void solidAdvance(const SolidRun& run, const nc::Machine& m, Solid& cur, int from, int to);
// Emnet etter pos steg
Solid solidAt(const SolidRun& run, const nc::Machine& m, int pos);
// Punkt i hovedspindelens koordinater
std::array<double, 3> toMain(const SubXf& xf, int sp, double x, double y, double z);

// Forslag til emne og plassering av andre spindel ut fra banen
struct SolidGuess { double d = 0, l = 0, z = 0, subL = 0; bool hasSub = false; bool box = false; double b[6] = {0, 0, 0, 0, 0, 0}; };  // box: fresemaskin, der b er x0, x1, y0, y1, z0 og z1
SolidGuess guessStock(const nc::Machine& m, const std::vector<ToolDef>* defs = nullptr);
