// Innstillinger og det som lagres med hvert program i økten. Uten ImGui, så det kan prøves alene.
// Nytt felt: legg det i strukturen her, og på én linje i fields() i settings.cpp. Da både lagres og leses det.
#pragma once
#include <array>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../../third_party/json/json.hpp"
#include "../engine/i18n.h"
#include "../engine/timing.h"
#include "fixture.h"
#include "loads.h"
#include "model.h"
#include "tools.h"

using json = nlohmann::json;

struct Dest {  // maskinmappe for overføring
  std::string name, dir, ext;
  int nameMode = 0;          // 0 samme navn, 1 O-nummer
  std::string eol = "crlf", enc = "keep";
  bool check = true;
};

struct LimSet {
  bool on = true; std::string sys = "w"; std::string x0, x1, y0, y1, z0, z1, b0, b1, c0, c1;
  bool ax[5] = {true, true, true, true, true};  // X Y Z B C: aksen kontrolleres
  std::string* lo(int i) { std::string* p[5] = {&x0, &y0, &z0, &b0, &c0}; return p[i]; }
  std::string* hi(int i) { std::string* p[5] = {&x1, &y1, &z1, &b1, &c1}; return p[i]; }
};

std::map<std::string, std::array<double, 3>> smaxDefaults();  // fra maskintabellen

constexpr size_t RECENT_N = 12;  // så mange filer under «Nylig åpnet»
inline const char* const TAIL_STD = N_("M21=frem, M22=tilbake");

struct Settings {
  bool calc = true, skip = true;
  double hx = 0, hy = 0, hz = 200;
  std::string links, tail = TAIL_STD;
  float fs = 14, ui = 1.0f;
  std::string eol = "crlf", mach = "auto", theme = "auto", lang = "nb";
  std::map<std::string, std::string> start;     // startverdier: "500" -> "1.5"
  std::map<std::string, std::string> view{{"m", "4"}, {"d", "4"}, {"f", "4"}};
  bool side = true, plot = true, split = false, rap = true, tcpT = false;
  std::string tab = "nav", flt = "alt";
  int col = 0;
  std::set<std::string> kinds{"tool"};
  std::map<std::string, LimSet> lim;
  std::map<std::string, nc::TimeCfg> time;
  float speed = 1.2f;
  float sideW = 300, plotW = 0.44f;
  std::vector<std::string> recent;
  // stoppbetingelser
  bool stopLim = true, stopTool = false, stopM0 = true, stopZ = false, stopStock = true;
  double stopZv = 0;
  std::vector<Dest> dests;
  // kontroller og dreiemodell
  bool matSim = true, showComp = true, spinCheck = true;
  double arcTol = 0.02;
  bool ckCss = true, ckComp = true, ckDir = true;  // G96 uten grense, H/D mot T, dreieretning mot verktøyet
  std::map<std::string, std::array<double, 3>> smax = smaxDefaults();  // høyeste turtall per maskin: fres, hovedspindel, andre spindel.
  bool minimap = true;
  int loadVal = LOAD_AREA; double loadF = 1.6; bool ckLoad = false;  // belastning: verdien som vises, grensen for topper, og varsel i Kontroll
  std::map<std::string, double> toolR;          // skjærradius per verktøynavn (overstyrer kommentaren)
  ToolOver tools;                               // valgte verktøy per navn og kommentar (overstyrer kommentaren)
  std::vector<ToolDef> myTools;                 // egne verktøy i katalogen
  int solidCol = 0;   // farge på det solide emnet
  bool opPath = true; int holdMode = 0;  // bane bare for verktøyet som går; holder: 0 gjennomsiktig, 1 hel, 2 skjult
  bool section = true;                          // snitt gjennom emnet i plan-visningene
  bool solidFine = false;                       // finere oppløsning i solid emne
  json snippets;                                 // kodesnutter [{name, ctl, text}]
  std::vector<std::string> watches;              // makro-feilsøker
  std::string dbgCond;
  bool dbgCondOn = false;
  int histKeep = 60;
  std::string ribbon = "home";
  bool ribbonMin = false;
  int winW = 1500, winH = 920, winX = -1, winY = -1; bool winMax = false;
  nc::TimeCfg tm(const std::string& ctl) const { auto it = time.find(ctl); return it == time.end() ? nc::timeDefaults(ctl) : it->second; }
};

void setLanguage(Settings& o, const std::string& l);  // «nb» eller «en». Oversetter også standardsnuttene når de er urørt
void readSettings(const json& j, Settings& o);  // felt som mangler eller har feil type, beholder verdien fra før
json writeSettings(const Settings& o);
// Flere vinduer deler settings.json. base: slik den var da dette vinduet sist leste eller skrev den, mine: innstillingene her,
// disk: filen nå. Bare det som er endret her, skrives over, så det et annet vindu har lagret i mellomtiden, blir stående
json mergeSettings(const json& base, const json& mine, const json& disk);
json timeJson(const nc::TimeCfg& c);
json defaultSnippets();
void restoreSnippets(json& s);  // legger til standardsnuttene som mangler eller er endret, på språket som er valgt, og lar resten stå
json stockJson(const Stock& s);
json chuckJson(const Chuck& c);
Stock stockFrom(const json& j);
json modelJson(const ModelRef& r);
ModelRef modelFrom(const json& j);
// Tekst som ikke er gyldig UTF-8 (filnavn på Linux) byttes ut i stedet for å stoppe lagringen
inline std::string dumpSafe(const json& j, int indent = -1) { return j.dump(indent, ' ', false, json::error_handler_t::replace); }
