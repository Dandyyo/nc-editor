// ChipHappens: applikasjonstilstand og handlinger
#pragma once
#include <array>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "../engine/analyze.h"
#include "../engine/machine.h"
#include "../engine/machines.h"
#include "../../third_party/json/json.hpp"
#include "cutsim.h"
#include "editor.h"
#include "loads.h"
#include "plot.h"
#include "settings.h"

using json = nlohmann::json;

struct Document {
  int id = 0;
  std::string name, path, enc = "utf8", eol = "crlf";
  TextDoc text;
  std::string ctl = "maz";
  bool autoCtl = true;
  std::optional<Stock> stock;
  std::optional<ModelRef> model;  // CAD-modell å sammenligne med
  int prog = -1;      // linjen der programmet som simuleres, starter. -1: det første i filen
  std::string progO;  // O-nummeret til det, så det finnes igjen når linjene over endres
  int64_t mtime = -1;
  std::string vk() const { return nc::machineDef(ctl).mill ? "f" : nc::isMT(ctl) ? "m" : "d"; }
};

struct SimResult {
  long long gen = 0;
  int docId = 0;
  std::vector<std::unique_ptr<nc::Doc>> snap;
  std::shared_ptr<nc::Machine> m;
  std::shared_ptr<nc::Analysis> ana;
  std::map<std::pair<int, int>, std::vector<int>> lineMap;  // (dok, linje) -> steg
  std::string key;
  std::string error;
  uint64_t path = 0;  // solidPath: like tall gir likt emne
  double ms = 0;
};

struct ToolSum { double t = 0, zmin = 1e300; };
std::map<int, ToolSum> toolSums(const nc::Machine& m, int doc);  // per verktøylinje: tiden og laveste Z for alle gangene den er kjørt
bool machMenu(const std::string& sel, std::string& out);  // maskinene under produsent. true når en er valgt
bool beginModal(const char* title, bool open, float w, float h = 0);  // dialog midt i vinduet, aldri større enn vinduet. h = 0: så høy som innholdet

struct Pane { EditorView ed; Document* d = nullptr; };

struct App {
  App();
  ~App();
  Settings O;
  std::vector<std::unique_ptr<Document>> docs;
  Pane panes[2];
  int act = 0;
  int uid = 1;
  json data;   // oppslag, sykluser, eksempler
  ImFont *fUi = nullptr, *fUiB = nullptr, *fMono = nullptr, *fIcon = nullptr;
  Plot plot;
  std::string cfgDir;
  bool quit = false, wantClose = false;
  float scale = 1;
  void* window = nullptr;
  std::vector<std::string> testShots; int testStep = -1; std::string testScript; int frame = 0;

  // simulering
  std::shared_ptr<SimResult> sim;      // gjeldende
  std::shared_ptr<SimResult> pending;  // skrives av arbeideren: bare med mu låst så lenge den går
  std::mutex mu;
  bool simPending() { std::lock_guard<std::mutex> l(mu); return pending != nullptr; }
  std::thread worker;
  std::atomic<long long> gen{0};
  std::string simKey;  // nøkkelen til simuleringen som gjelder nå
  double changedAt = -1;
  std::string simStatus;
  std::map<std::string, std::shared_ptr<SimResult>> simCache;
  std::vector<std::string> simOrder;
  int tpos = 0;
  bool playing = false; double playAcc = 0;
  std::vector<int> hlSteps;
  int fk = 0;

  // sammenligning
  std::vector<uint8_t> dk[2];   // differanse per linje: 1 endret, 2 slettet, 3 lagt til
  struct Cmp { std::vector<nc::DiffBlock> b; long long ver[2] = {0, 0}; int i = -1; bool on = false, n = false, ws = false, cm = false, plotWas = true; } cmp;
  // søk
  bool findOn = false; std::string findQ, findR; bool findCase = false, findRe = false; std::string findInfo; bool findFocus = false;
  // meldinger
  std::string msgText; double msgUntil = 0;
  std::string hoverText; ImVec2 hoverPos; double hoverAt = -1; int hoverPane = -1;
  std::string plotPos;
  std::vector<std::pair<int, int>> hist;  // (dokument, linje) for «Tilbake». Nummeret, ikke pekeren: et nytt dokument kan få plassen til et som er lukket
  // sidepanel
  std::string nq, vq, vf = "alle", rq;
  std::set<std::string> refOpen;
  // dialoger
  std::string dlg;            // åpen dialog
  json dlgState;
  std::vector<Document*> closeQueue;  // dokumenter som skal lukkes etter spørsmål
  bool closingApp = false;
  void stopClose(); void nextClose(); void requestQuit();
  std::vector<Document*> dropped;  // «Ikke lagre» ved avslutning. Gjelder først når programmet virkelig lukkes
  std::string startMsg;  // vises når programmet har startet
  void note(const std::string& s) { startMsg += (startMsg.empty() ? "" : " ") + s; }
  std::vector<Document*> unsaved(bool kept) const;  // det må spørres om ved lukking. kept: økten er lagret, og da ligger nye programmer der

  void init(const std::vector<std::string>& args);
  void frameUI();
  void shutdown();
  // dokumenter
  Document* addDoc(const std::string& name, const std::string& text, const std::string& path = "", const std::string& enc = "utf8", const std::string& eol = "", const std::string& ctl = "", bool fresh = false);
  Document* cur() { return panes[act].d; }
  EditorView& ed() { return panes[act].ed; }
  void show(int pane, Document* d);
  void pick(int pane, Document* d);
  void closeDoc(Document* d, bool force = false);
  void removeDoc(Document* d);
  void openFiles(const std::vector<std::string>& paths);
  void openDialog();
  bool reload(Document* d);
  bool save(Document* d, bool as = false); void saveAll();
  void askDisk(Document* d);  // filen er endret på disken: spør hva som skal gjelde
  void newDoc();
  void setCtl(Document* d, const std::string& c);
  // maskinfilene (app_machines.cpp)
  std::vector<nc::MachineError> machErr; std::vector<std::string> machMoved;
  std::string machDir() const; void readMachines(bool first = false); void machLang(); void machPoll(bool focused);
  void machDlg(); bool machSave(); void machImport(const std::string& path); void machDelete();
  bool machTest(const std::string& c, const std::string& v);
  nc::Doc engineDoc(const Document& d) const;
  void changed(Document* d);
  void addRecent(const std::string& p);
  // simulering
  void refresh(bool force = false);
  void pollSim();
  void ready();
  bool fresh() { return sim && cur() && sim->docId == cur()->id; }  // simuleringen er av programmet som vises, ikke av det forrige
  void simText();
  bool suggestStock(Stock& k);  // emnet ut fra banen. false når simuleringen ikke er klar eller ingenting kan foreslås
  std::string startTitle();     // kommentaren på O-linjen i programmet som startes
  void findStart(Document& d);
  nc::Opt simOpt(const Document& d) const;
  std::optional<nc::Limits> limOpt(const std::string& ctl) const;
  void plotExtra();
  void setT(int t, bool jump = false);
  void play();
  void stop() { playing = false; }
  void stepBy(int n) { stop(); setT(tpos + n, true); }
  int toolAt();
  void setFlt(bool fit);
  const std::vector<nc::Prob>& allProbs();
  std::vector<nc::Prob> probs; long long probFrame = -1, probGen = -1;
  std::vector<nc::Prob> toolProbs;   // funnet med verktøymålene (dreieretning)
  struct PosMark { int t; int sev; std::string msg; };   // feilmerker på avspillingslinjen: blokk i sporet
  std::vector<PosMark> posMarks; std::string posKey; void posMarksUpdate();
  // navigasjon
  void gotoLine(int line, Document* d = nullptr, int col = 0, bool noHist = false);
  void back();
  void hopTool(int k);
  void toggleMark(); void hopMark(int dir);
  bool goDef(Pos p, bool click);
  std::string describe(Document* d, Pos p);
  double varVal(const nc::VK& n, Document* d, int line, bool& found);
  void cursorMoved();
  // søk
  struct Hit { int doc, line, col, len; };
  bool allFind = false, allFocus = false; std::string allQ, allInfo; bool allCase = false, allRe = false; std::vector<Hit> allHits;
  void searchAll(); void searchWindow();
  void findOpen(); void findClose(); void findGo(int dir); void findReplace(bool all);
  // sammenligning
  void startCmp(); void endCmp(); void doDiff(); void goDiff(int i); void copyDiff(int to);
  // tekstoperasjoner
  void applyLines(const std::vector<std::string>& ls, const std::string& msg);
  void partOp(const std::function<std::vector<std::string>(const std::vector<std::string>&)>& f);
  std::pair<int, int> selRange(bool& has);
  void toggleSkip(); void toggleComment();
  void waitCheck();
  void syncWait(const std::string& m, int line);
  // innstillinger og økt
  // sync: vent til disken har skrevet (ved avslutning). saveSession gir true når økten ligger trygt på disken
  void loadSettings(); void setLang(const std::string& l); void saveSettings(bool sync = false); void loadSession(); bool saveSession(bool sync = false);
  json savedO;             // innstillingene slik de sist ble lest eller skrevet her (se mergeSettings)
  double keptAt = 0;       // da session.forrige.json sist ble skrevet
  bool ownSession = true;  // false: et annet vindu eier økten, eller den var låst ved start. Da skrives den aldri
  std::vector<json> gone;  // filer i økten som ikke kunne leses ved start: emne, modell og merker tas vare på til filen åpnes igjen
  void msg(const std::string& t, double sec = 5);
  void applyTheme();
  void setSplit(bool on);
  // grensesnitt
  void ribbon(); void statusBar(); void editorMenu(); void machinesTab();
  bool stopHit(int t, std::string& why);
  bool selSim = false; void applySel();
  void reportDlg(); void assistDlg(); void sheetDlg(); void timelineDlg(); void destDlg();
  void fetchFrom(int dest);
  bool writeSheet(const std::string& path, const std::string& png);
  void writeTools(const std::string& path); void saveSheet(const std::string& path); void savePlot(const std::string& path);
  ImVec2 plotMin, plotMax; int plotFrame = -1;  // plottet med tegnforklaring, og bildet det sist ble tegnet i
  void openExternal(const std::string& path);
  // dreiemodell, kompensering og verktøyradius
  std::vector<ToolInfo> tinfo; std::string cutKey; std::set<int> matHits; double matMs = 0;
  std::shared_ptr<SolidRun> solidRun, solidPending;   // ferdig og under beregning
  std::vector<ToolDef> tdefs; std::vector<std::string> tnames, ttexts;
  std::set<int> bodyHits; long long solidGen = -1; bool solidFresh() const { return sim && solidGen == sim->gen; }  // emnet er regnet fra simuleringen som vises
  // avvirkning per verktøy (nøkkel som i verktøylisten)
  struct ToolLoad { double vol = 0, feed = 0, air = 0, peak = 0; int peakStep = -1; };
  std::map<std::string, ToolLoad> loads; void loadStats();
  // sammenligning med CAD-modell
  bool modelWin = false; std::shared_ptr<const StlModel> modelRaw; int modelRev = 0; std::string modelPath, modelErr, modelKey;
  struct FitJob { const char* fail = nullptr; std::atomic<float> prog{0}; std::atomic<bool> done{false}; ModelRef r; double score = 0; int doc = 0; };
  struct GrvJob { const char* fail = nullptr; std::atomic<bool> done{false}; long long sim = -1; std::map<std::string, ToolDef> res; std::string txt; int bad = 0; };
  struct LoadJob { const char* fail = nullptr;  /* satt når arbeidet stoppet */ std::atomic<bool> done{false}; std::string path, err; std::shared_ptr<StlModel> m; };
  bool idle();  // ingenting regnes i bakgrunnen (testene venter på dette)
  std::shared_ptr<LoadJob> loadJob; int loadFit = 0;  // modellen leses i bakgrunnen. loadFit: dokumentet som skal tilpasses etterpå
  std::shared_ptr<GrvJob> grvJob;  // stikkstål fra modellen
  std::shared_ptr<FitJob> fitJob; double fitScore = -1;
  void modelWindow(); void modelUpdate(); void openModel(const std::string& path); void exportStl(const std::string& path); void startFit(); void fitGrooves();
  void setSolidCol(int c);
  void cutUpdate(); void toolWindow(); bool toolWin = false, toolCat = false; int toolsRev = 0; std::string toolSel, toolFind, toolMyName;
  bool matActive() const { return O.matSim && solidRun && solidRun->start.ok; }
  std::string solidStatus() const;
  std::string solidErr;                 // hvorfor emnet ikke kunne regnes ut; tømmes når noe endres
  void solidFail(const char* why);
  // bretting
  void foldUpdate(Document* d);
  // makro-feilsøker
  bool dbgOn = false; std::string dbgMsg, calcQ, calcR, watchNew; bool dbgFocus = false;
  void debugger(); void dbgStep(int kind);
  // kodesnutter
  bool snipReq = false; void snipMenu(); void snipDlg(); void insertSnippet(const std::string& text);
  // historikk og jobbinfo
  std::string histDir(const Document* d) const;
  bool histSave(Document* d, const std::string& content, bool before, std::string* err = nullptr);
  void histDlg(); bool histWait = false;  // versjonene leses i bakgrunnen
  json jobs;
  bool loadJobs(); bool saveJob(const Document* d, const json& info); std::string jobKey(const Document* d) const; void jobDlg();
  void sidePanel(float w, float h); void plotPanel(float w, float h); void editors(float w, float h);
  void navTab(); void varTab(); void refTab(); void probTab();
  void dialogs();
  void openDlg(const std::string& name, json st = json::object());
  void cycleDlg(const std::string& g = "");
  void xformDlg();
  // måling og klikk på flate
  bool measWin = false; std::vector<Plot::Click> measP; std::vector<std::string> measOut; int measDoc = 0;  // measDoc: programmet målingen gjelder
  void measClear(); void measCheck(); void measMode(int k); void measPick(const Plot::Click& c); void measWindow();
  struct SurfJob { const char* fail = nullptr; std::atomic<bool> done{false}; long long sim = 0; int step = -2, sp = 1; D3 at{}; };
  std::shared_ptr<SurfJob> surfJob; int surfLast = -2; void surfClick(const Plot::Click& c); void surfPoll();
  bool chuckWin = false; void chuckWindow(); void chuckToggle(); std::vector<nc::Prob> fixProbs; void fixUpdate();
  bool loadWin = false; std::string loadTool; std::vector<CutLoad> cutL; std::vector<LoadPeak> loadPk; std::vector<double> loadUsual; std::vector<nc::Prob> loadProbs;
  void loadUpdate(); void loadPeaksUpdate(); void loadWindow();
  bool calcWin = false; void calcWindow(); void calcFetch(); void calcTab(int i); std::string calcText();
  void timeReport();
  bool handleKey(int key, bool ctrl, bool shift, bool alt);
  void runTest();
};

std::string dur(double minutes);
