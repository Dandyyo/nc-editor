#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <regex>

#include "../../gen/embedded.h"
#include "../../third_party/pfd/portable-file-dialogs.h"
#include "app.h"
#include "files.h"
#include "lang.h"
#include "textops.h"
#include "theme.h"
#include "../engine/i18n.h"

using namespace nc;

std::string dur(double t) {
  long long s = std::llround(t * 60);
  char b[64];
  if (s >= 3600) std::snprintf(b, sizeof b, tr("%lld t %lld min"), s / 3600, s % 3600 / 60);
  else if (s >= 60) std::snprintf(b, sizeof b, "%lld min %lld s", s / 60, s % 60);
  else std::snprintf(b, sizeof b, "%lld s", s);
  return b;
}
static double now() { return ImGui::GetTime(); }

App::App() {}
App::~App() { gen++; if (worker.joinable()) worker.join(); }

void App::msg(const std::string& t, double sec) { msgText = t; msgUntil = now() + sec; }

/* ---------- Innstillinger ---------- */
namespace {
// En av programmets egne filer i innstillingsmappen. j er null når den ikke finnes
struct Own { json j; std::string text, copy; bool locked = false, broken = false; };
// Ta vare på en ødelagt fil under et eget navn, for neste lagring skriver over den. Gir navnet på kopien
std::string keepBroken(const std::string& dir, const std::string& name, const std::string& text) {
  if (trim(text).empty()) return "";
  for (int k = 1;; k++) {
    const std::string n = name + ".odelagt" + (k > 1 ? "-" + std::to_string(k) : "") + ".json";
    std::string t;
    if (files::read(dir + "/" + n, t) && t == text) return n;
    if (k < 20 && files::exists(dir + "/" + n)) continue;
    return files::writeAtomic(dir + "/" + n, text) ? n : "";
  }
}
// «Finnes ikke» og «kan ikke leses nå» er to forskjellige ting: et virusprogram, en sikkerhetskopi eller et nettverk kan
// holde filen et øyeblikk. Da må den ikke skrives over med standardverdier
Own readOwn(const std::string& dir, const std::string& name) {
  Own o;
  const std::string p = dir + "/" + name + ".json";
  for (int i = 0; !files::read(p, o.text); i++) {
    if (!files::exists(p)) return o;
    if (i == 5) { o.locked = true; return o; }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  o.j = json::parse(o.text, nullptr, false);
  if (!o.j.is_object()) { o.j = json(); o.broken = true; o.copy = keepBroken(dir, name, o.text); }
  return o;
}
std::string keptAs(const std::string& copy) { return copy.empty() ? "" : " " + std::string(tr("Den gamle filen ligger som ")) + copy + "."; }
}  // namespace
void App::loadSettings() {
  const Own f = readOwn(cfgDir, "settings");
  if (f.j.is_object()) {
    O.lang = "nb";  // innstillinger fra før engelsk fantes
    readSettings(f.j, O);
    i18n::en = O.lang == "en";
  }
  savedO = json::parse(dumpSafe(writeSettings(O)));
  for (auto& [k, v] : f.j.items()) savedO[k] = v;
  if (f.locked) note(tr("Innstillingene er låst av et annet program. Standardverdiene brukes til ChipHappens startes på nytt."));
  if (f.broken) note(tr("Innstillingene kunne ikke leses og er satt til standard.") + keptAs(f.copy));
}
// Meldinger som er laget på det gamle språket, ligger i mellomlagrene. Alt regnes derfor på nytt
void App::setLang(const std::string& l) {
  gen++;
  if (worker.joinable()) worker.join();
  setLanguage(O, l);
  machLang();
  clearParseCache(); clearIndexCache();
  simCache.clear(); simOrder.clear(); cutKey.clear(); posKey.clear(); modelKey.clear();
  msgText.clear(); findInfo.clear(); allInfo.clear(); dbgMsg.clear();
  measClear();
  refresh(true);
  if (cmp.on) doDiff();
}
void App::saveSettings(bool sync) {
  const std::string path = cfgDir + "/settings.json";
  const json mine = json::parse(dumpSafe(writeSettings(O)));
  std::string t, err;
  auto get = [&] { return files::read(path, t) || !files::exists(path); };
  bool ok = get();
  for (int i = 0; sync && !ok && i < 5; i++) { std::this_thread::sleep_for(std::chrono::milliseconds(100)); ok = get(); }  // siste sjanse
  if (ok) {
    const json disk = json::parse(t, nullptr, false), out = mergeSettings(savedO, mine, disk);
    if (out == disk || files::writeAtomic(path, dumpSafe(out, 1), &err, sync)) { savedO = mine; return; }
  } else err = tr("filen er låst av et annet program");
  msg(tr("Innstillingene kunne ikke lagres: ") + err, 9);
}
bool App::saveSession(bool sync) {
  if (!ownSession) return false;
  json j;
  json ds = json::array();
  for (auto& d : docs) {
    json x = {{"name", d->name}, {"path", d->path}, {"enc", d->enc}, {"eol", d->eol}, {"dirty", d->text.dirty()}, {"ctl", d->autoCtl ? json(nullptr) : json(d->ctl)}, {"bps", d->text.stops}, {"marks", d->text.marks}};
    // uendrede filer på disk lastes på nytt; bare endrede og nye lagres med tekst
    if (d->path.empty() || d->text.dirty()) x["text"] = d->text.text("\n");
    if (d->text.dirty()) x["mtime"] = d->mtime;
    if (d->prog >= 0) { x["prog"] = d->prog; x["progO"] = d->progO; }
    if (d->stock) x["stock"] = stockJson(*d->stock);
    if (d->model) x["model"] = modelJson(*d->model);
    ds.push_back(x);
  }
  j["docs"] = ds;
  if (!gone.empty()) j["gone"] = gone;
  auto idx = [&](Document* p) { for (size_t i = 0; i < docs.size(); i++) if (docs[i].get() == p) return (int)i; return 0; };
  j["p"] = {idx(panes[0].d), idx(panes[1].d)};
  j["act"] = act;
  std::string err;
  const std::string t = dumpSafe(j);
  // Å vente på disken ved hver endring merkes når man skriver. Derfor en trygg kopi hvert femte minutt, i tilfelle strømmen går
  if (now() - keptAt > 300) { keptAt = now(); files::writeAtomic(cfgDir + "/session.forrige.json", t); }
  if (files::writeAtomic(cfgDir + "/session.json", t, &err, sync)) return true;
  msg(tr("Økten kunne ikke mellomlagres: ") + err, 9);
  return false;
}
std::vector<Document*> App::unsaved(bool kept) const {
  std::vector<Document*> r;
  for (auto& d : docs) if (d->text.dirty() && (!d->path.empty() || (!kept && d->text.text().find_first_not_of("%\n \t") != std::string::npos))) r.push_back(d.get());
  return r;
}
static std::string str(const json& x, const char* k) { return x.contains(k) && x[k].is_string() ? x[k].get<std::string>() : ""; }
// Det i en oppføring i økten som hører til dokumentet, men ikke står i filen
static void sessionExtras(Document* d, const json& x) {
  for (auto [k, m] : {std::make_pair("bps", &d->text.stops), std::make_pair("marks", &d->text.marks)}) if (x.contains(k) && x[k].is_array())
    for (auto& b : x[k]) if (b.is_number_integer() && b.get<int>() >= 0 && b.get<int>() < (int)d->text.lines.size()) m->insert(b.get<int>());
  if (x.contains("prog") && x["prog"].is_number_integer()) { d->prog = x["prog"].get<int>(); d->progO = str(x, "progO"); }
  if (x.contains("stock") && x["stock"].is_object()) d->stock = stockFrom(x["stock"]);
  if (x.contains("model") && x["model"].is_object()) { ModelRef r = modelFrom(x["model"]); if (!r.path.empty()) d->model = r; }
}
void App::loadSession() {
  auto blank = [&] { show(0, addDoc(tr("ny.nc"), "%\n\n%", "", "utf8", "", "", true)); show(1, panes[0].d); };
  if (files::lock(cfgDir + "/session.lock") == files::Lock::TAKEN) {
    ownSession = false;
    note(tr("ChipHappens er alt åpent i et annet vindu. Det som er åpent her, huskes ikke til neste gang."));
    return blank();
  }
  Own f = readOwn(cfgDir, "session");
  if (f.locked) {
    ownSession = false;
    note(tr("Programmene fra forrige gang er låst av et annet program. De er ikke borte: start ChipHappens på nytt når filen er ledig."));
    return blank();
  }
  // Økten er det eneste stedet nye programmer ligger. Derfor en kopi ved start, og siden i saveSession()
  auto good = [](const json& j) { return j.is_object() && j.contains("docs") && j["docs"].is_array(); };
  json j = f.j;
  if (!f.broken && !j.is_null() && !good(j)) { f.broken = true; f.copy = keepBroken(cfgDir, "session", f.text); }
  if (f.broken) {
    std::string t;
    j = files::read(cfgDir + "/session.forrige.json", t) ? json::parse(t, nullptr, false) : json();
    note((good(j) ? tr("Økten kunne ikke leses. Programmene er hentet fra en kopi, og de siste endringene kan mangle.") : tr("Økten kunne ikke leses.")) + keptAs(f.copy));
  } else if (std::string t; good(j) && !(files::read(cfgDir + "/session.forrige.json", t) && t == f.text)) files::writeAtomic(cfgDir + "/session.forrige.json", f.text);
  std::vector<std::string> lost;
  std::vector<Document*> at;  // plass i økten -> dokument
  bool bad = false;
  if (good(j)) for (auto& x : j["docs"]) {
    at.push_back(nullptr);
    try {
      std::string path = x.value("path", ""), text, enc = x.value("enc", "utf8"), raw;
      const bool stored = x.contains("text") && x["text"].is_string();
      const int64_t t = path.empty() ? -1 : files::mtime(path);  // før lesingen, som i openFiles()
      if (stored) text = x["text"];
      else if (path.empty()) { bad = true; continue; }
      else if (files::read(path, raw)) text = decodeText(raw, enc);
      else { lost.push_back(x.value("name", files::baseName(path))); gone.push_back(x); continue; }
      // linjeslutten tas fra filen når teksten gjør det: den kan være endret siden sist
      Document* d = at.back() = addDoc(x.value("name", tr("uten navn.nc")), text, path, enc, stored ? x.value("eol", "") : "", str(x, "ctl"));
      if (!stored) d->mtime = t;
      if (x.value("dirty", false)) d->text.setDirty();
      // tiden fra da filen ble lest: er den endret på disken siden, skal lagring spørre
      if (stored && !path.empty() && x.contains("mtime") && x["mtime"].is_number_integer()) d->mtime = x["mtime"].get<int64_t>();
      sessionExtras(d, x);
    } catch (const std::exception&) { bad = true; }
  }
  if (bad && !f.broken) note(tr("En del av økten kunne ikke leses.") + keptAs(keepBroken(cfgDir, "session", f.text)));
  if (good(j) && j.contains("gone") && j["gone"].is_array()) for (auto& x : j["gone"]) {
    const std::string p = str(x, "path");
    auto same = [&](const json& q) { return str(q, "path") == p; };
    if (!p.empty() && gone.size() < 50 && std::none_of(gone.begin(), gone.end(), same) && std::none_of(docs.begin(), docs.end(), [&](auto& d) { return d->path == p; })) gone.push_back(x);
  }
  if (!lost.empty()) note(tr("Fant ikke igjen: ") + join(lost, ", ") + tr(". Er filen flyttet, eller nettverket eller minnepinnen frakoblet?") + tr(" Emne og merker er husket til den åpnes igjen."));
  if (docs.empty()) for (auto& s : data["samples"]) addDoc(tr(s["name"].get<std::string>()), i18n::comments(s["text"]), "", "utf8", "", "", true);
  auto pane = [&](size_t k, size_t std_) {
    if (good(j) && j.contains("p") && j["p"].is_array() && j["p"].size() == 2 && j["p"][k].is_number_integer()) if (const int i = j["p"][k].get<int>(); i >= 0 && i < (int)at.size() && at[(size_t)i]) return at[(size_t)i];
    return docs[std::min(std_, docs.size() - 1)].get();
  };
  show(0, pane(0, 0));
  show(1, pane(1, 1));
  act = O.split && j.is_object() && j.contains("act") && j["act"].is_number_integer() && j["act"].get<int>() == 1 ? 1 : 0;
}
/* ---------- Jobbinfo ---------- */
// Filen leses på nytt hver gang den trengs, for et annet vindu kan ha lagret i mellomtiden
bool App::loadJobs() {
  const Own f = readOwn(cfgDir, "jobbinfo");
  if (f.locked) { msg(tr("Jobbinfoen er låst av et annet program. Prøv igjen."), 9); return false; }
  if (f.broken) msg(tr("Jobbinfoen kunne ikke leses.") + keptAs(f.copy), 12);
  jobs = f.j.is_object() ? f.j : json::object();
  return true;
}
bool App::saveJob(const Document* d, const json& info) {
  if (!loadJobs()) return false;
  if (info.empty()) jobs.erase(jobKey(d)); else jobs[jobKey(d)] = info;
  std::string err;
  if (files::writeAtomic(cfgDir + "/jobbinfo.json", dumpSafe(jobs, 1), &err)) { msg(tr("Jobbinfo lagret")); return true; }
  msg(tr("Lagring feilet: ") + err, 9);
  return false;
}

/* ---------- Dokumenter ---------- */
nc::Doc App::engineDoc(const Document& d) const {
  nc::Doc e;
  e.id = d.id; e.name = d.name; e.lines = d.text.lines; e.ctl = d.ctl; e.lathe = true; e.ver = d.text.ver;
  static const std::regex re("M\\s*(\\d+)\\s*=\\s*(\\w+)", std::regex::icase);
  for (std::sregex_iterator it(O.tail.begin(), O.tail.end(), re), en; it != en; ++it) {
    std::string w = lower((*it)[2].str());
    long mnum = std::strtol((*it)[1].str().c_str(), nullptr, 10);
    if (mnum < 0 || mnum > 9999) continue;
    e.tail.push_back({(int)mnum, tailIn(w)});
  }
  return e;
}
// Mangler filen til maskinen, beholdes navnet, og programmet regnes som Fanuc dreiebenk til filen er på plass igjen
void App::setCtl(Document* d, const std::string& c) { d->ctl = normCtl(c); }
// Linjeslutten i en tekst. Har teksten ingen (en tom fil, eller bare én linje), gjelder standarden
static std::string eolOf(const std::string& text, const std::string& std_) {
  return text.find("\r\n") != std::string::npos ? "crlf" : text.find('\n') != std::string::npos ? "lf" : std_;
}
Document* App::addDoc(const std::string& name, const std::string& text, const std::string& path, const std::string& enc, const std::string& eol, const std::string& ctl, bool fresh) {
  auto d = std::make_unique<Document>();
  d->id = uid++;
  d->name = name; d->path = path; d->enc = enc;
  d->eol = !eol.empty() ? eol : fresh && path.empty() ? O.eol : eolOf(text, O.eol);
  d->text.setText(text);
  d->autoCtl = ctl.empty();
  setCtl(d.get(), ctl.empty() ? detect(d->text.lines, O.mach) : ctl);
  if (!path.empty()) d->mtime = files::mtime(path);
  Document* p = d.get();
  docs.push_back(std::move(d));
  return p;
}
void App::show(int i, Document* d) {
  if (!d) return;
  Pane& p = panes[i];
  if (p.d != d) {
    p.d = d;
    p.ed.setDoc(&d->text, d->id);
    cmp.b.clear(); cmp.i = -1;  // forskjellene gjaldt den forrige filen
  }
}
void App::pick(int i, Document* d) {
  act = i;
  show(i, d);
  refresh();
  if (cmp.on) doDiff();
  saveSession();
}
void App::removeDoc(Document* d) {
  for (int i = 0; i < 2; i++) if (panes[i].d == d) panes[i].d = nullptr;
  docs.erase(std::remove_if(docs.begin(), docs.end(), [&](auto& x) { return x.get() == d; }), docs.end());
  if (docs.empty()) addDoc(tr("ny.nc"), "%\n\n%", "", "utf8", "", "", true);
  for (int i = 0; i < 2; i++) if (!panes[i].d) {
    Document* o = panes[1 - i].d;
    Document* n = nullptr;
    for (auto& x : docs) if (x.get() != o) { n = x.get(); break; }
    panes[i].d = nullptr;
    show(i, n ? n : docs[0].get());
  }
  simCache.clear(); simOrder.clear();
  refresh(true);
  if (cmp.on) doDiff();
  saveSession();
}
void App::closeDoc(Document* d, bool force) {
  if (!force && d->text.dirty()) { closingApp = false; closeQueue = {d}; openDlg("save"); return; }
  removeDoc(d);
}
// Avslutt: spør først om det som ikke er lagret
void App::requestQuit() {
  const std::vector<Document*> dirty = unsaved(saveSession(true));
  if (dirty.empty()) { quit = true; return; }
  closingApp = true; closeQueue = dirty; dropped.clear();
  openDlg("save");
}
void App::stopClose() { closeQueue.clear(); dropped.clear(); closingApp = false; }
// Fortsett lukkingen etter at en konflikt med filen på disken er løst
void App::nextClose() {
  if (closeQueue.empty()) return;
  while (!closeQueue.empty() && !closeQueue.front()->text.dirty()) { if (!closingApp) removeDoc(closeQueue.front()); closeQueue.erase(closeQueue.begin()); }
  if (!closeQueue.empty()) openDlg("save");
  else if (closingApp) quit = true;
}
void App::addRecent(const std::string& p) {
  O.recent.erase(std::remove(O.recent.begin(), O.recent.end(), p), O.recent.end());
  O.recent.insert(O.recent.begin(), p);
  if (O.recent.size() > RECENT_N) O.recent.resize(RECENT_N);
  saveSettings();
}
void App::openFiles(const std::vector<std::string>& paths) {
  Document *last = nullptr, *fresh = nullptr;  // fresh: åpen fra før og lest på nytt
  std::vector<Document*> asked;                // endret både her og på disken
  std::string mod;
  int n = 0;
  for (auto& p : paths) {
    Document* ex = nullptr;
    for (auto& d : docs) if (!d->path.empty() && d->path == p) ex = d.get();
    if (ex) {
      last = ex;
      if (ex->mtime >= 0 && files::exists(p) && files::mtime(p) != ex->mtime) { if (ex->text.dirty()) asked.push_back(ex); else if (reload(ex)) fresh = ex; }
      continue;
    }
    std::string raw;
    const int64_t t = files::mtime(p);  // før lesingen: skrives filen imens, skal lagring spørre
    if (!files::read(p, raw)) { msg(tr("Kan ikke åpne ") + files::baseName(p)); continue; }
    // en CAD-modell er ikke et program: legg den i sammenligningen
    const auto dot = p.rfind('.');
    const std::string ext = dot == std::string::npos ? "" : lower(p.substr(dot));
    if (isStep(raw) || ext == ".stl") { mod = p; continue; }
    if (raw.substr(0, 4000).find('\0') != std::string::npos) { msg(files::baseName(p) + tr(" er ikke en tekstfil")); continue; }
    std::string enc, text = decodeText(raw, enc);
    last = addDoc(files::baseName(p), text, p, enc);
    last->mtime = t;
    for (auto i = gone.begin(); i != gone.end(); ++i) if (str(*i, "path") == p) {  // den var borte ved en tidligere start
      if (const std::string c = str(*i, "ctl"); !c.empty()) { setCtl(last, c); last->autoCtl = false; }
      try { sessionExtras(last, *i); } catch (const std::exception&) {}
      gone.erase(i);
      break;
    }
    addRecent(p);
    n++;
  }
  // fjern tomt «ny.nc» når noe annet er åpnet
  if (last) {
    for (auto& d : docs) if (d->name == tr("ny.nc") && !d->text.dirty() && d.get() != last) {
      std::string t = d->text.text();
      t.erase(std::remove_if(t.begin(), t.end(), [](char c) { return c == '%' || c == '\n' || c == ' '; }), t.end());
      if (t.empty()) { Document* x = d.get(); for (int i = 0; i < 2; i++) if (panes[i].d == x) panes[i].d = nullptr; docs.erase(std::remove_if(docs.begin(), docs.end(), [&](auto& y) { return y.get() == x; }), docs.end()); break; }
    }
    for (int i = 0; i < 2; i++) if (!panes[i].d) show(i, last);
    pick(act, last);
    if (n == 2 && O.split) {
      Document* other = docs[docs.size() - 2].get();
      show(1 - act, other);
      if (cmp.on) doDiff();
    }
    if (n == 1) msg(tr("Åpnet ") + last->name);
    if (fresh) msg(fresh->name + tr(" var endret på disken og er lest inn på nytt"), 8);
    for (Document* d : asked) askDisk(d);
  }
  if (!mod.empty() && cur()) {
    modelWin = true;
    openModel(mod);
    msg(files::baseName(mod) + tr(" er lagt inn som modell for ") + cur()->name + (O.matSim ? "" : tr(". Slå på «Solid emne» for å se avviket.")), 8);
  }
}
// «Lagre alle» kan finne flere. De spørres det om én etter én (se «conflict» i dialogs())
void App::askDisk(Document* d) {
  if (dlg != "conflict") openDlg("conflict", {{"doc", d->id}, {"rest", json::array()}});
  else if (dlgState["doc"] != d->id) dlgState["rest"].push_back(d->id);
}
// Les en åpen fil fra disken igjen. Kan angres, og merkene følger linjene. true: teksten ble en annen
bool App::reload(Document* d) {
  std::string raw;
  const int64_t t = files::mtime(d->path);
  if (!files::read(d->path, raw)) { msg(tr("Kan ikke åpne ") + files::baseName(d->path), 9); return false; }
  TextDoc n;
  raw = decodeText(raw, d->enc);
  n.setText(raw);
  const bool other = n.lines != d->text.lines;
  if (other) {
    Pos c;
    for (auto& p : panes) if (p.d == d) c = p.ed.cur;
    d->text.replaceAll(n.lines, c);
    for (auto& p : panes) if (p.d == d) { p.ed.cur = d->text.clamp(p.ed.cur); p.ed.anchor = d->text.clamp(p.ed.anchor); }  // en hurtigtast kan komme før teksten er tegnet
    changed(d);
  }
  d->eol = eolOf(raw, O.eol);
  d->mtime = t;
  d->text.markClean();
  return other;
}
void App::openDialog() {
  auto r = pfd::open_file(tr("Åpne NC-program"), "", {tr("NC-programmer"), "*.nc *.NC *.eia *.EIA *.txt *.TXT *.tap *.TAP *.cnc *.min *.mpf *.MPF *.gcode *.ngc *.ptp *.pim", tr("Alle filer"), "*"}, pfd::opt::multiselect).result();
  if (!r.empty()) openFiles(r);
}
bool App::save(Document* d, bool as) {
  if (!d) return false;
  std::string path = d->path;
  if (as || path.empty()) {
    std::string def = d->name;
    static const std::regex ext("\\.(nc|txt|tap|cnc|min|eia|mpf|gcode|ngc|ptp|pim)$", std::regex::icase);
    if (!std::regex_search(def, ext)) def += ".nc";
    if (const std::string dir = files::dirName(d->path); !dir.empty()) def = dir + "/" + def;
    path = pfd::save_file(tr("Lagre som"), def, {tr("NC-programmer"), "*.nc *.eia *.txt *.tap *.min *.mpf", tr("Alle filer"), "*"}, pfd::opt::none).result();  // spør før en annen fil erstattes
    if (path.empty()) return false;
  } else if (d->mtime >= 0 && files::exists(path) && files::mtime(path) != d->mtime) {
    askDisk(d);
    return false;
  }
  std::string t = d->text.text(d->eol == "crlf" ? "\r\n" : "\n");
  int lost = 0;
  if (d->enc == "latin1") t = utf8ToLatin1(t, &lost);
  std::string err, herr;
  bool kept = true;  // står versjonene i historikken? Lagringen stoppes ikke av det, men da må brukeren vite det
  { // historikk: ta vare på filen slik den var før første lagring
    std::string old;
    Document tmp; tmp.path = path; tmp.name = files::baseName(path);
    if (files::exists(path) && files::read(path, old)) kept = histSave(&tmp, old, true, &herr);
  }
  if (!files::writeAtomic(path, t, &err)) { msg(tr("Lagring feilet: ") + err, 9); return false; }
  { Document tmp; tmp.path = path; tmp.name = files::baseName(path); kept = histSave(&tmp, t, false, &herr) && kept; }
  d->path = path; d->name = files::baseName(path); d->mtime = files::mtime(path);
  d->text.markClean();
  addRecent(path);
  saveSession();
  std::string more;
  if (lost) more += ". " + std::to_string(lost) + tr(" tegn finnes ikke i filens tegnsett og ble til «?»");
  if (!kept) more += std::string(". ") + tr("Historikken fikk ikke med lagringen: ") + herr;
  msg(tr("Lagret ") + d->name + more, more.empty() ? 5 : 10);
  return true;
}
void App::newDoc() {
  static int n = 1;
  Document* d = addDoc(std::string(tr("ny")) + std::to_string(n++) + ".nc", i18n::comments("%\nO0001 (NYTT PROGRAM)\nG21 G90 G17 G40 G49 G80\n\nM30\n%"), "", "utf8", "", "", true);
  pick(act, d);
  ed().setCursor({3, 0});
  ed().focused = true;
}
void App::changed(Document* d) {
  changedAt = now();
  (void)d;
}

/* ---------- Simulering ---------- */
std::optional<Limits> App::limOpt(const std::string& ctl) const {
  auto it = O.lim.find(ctl);
  if (it == O.lim.end() || !it->second.on) return std::nullopt;
  const LimSet& L = it->second;
  auto p = [](const std::string& s) { return s.empty() ? NIL : parseNum(s); };
  Limits l;
  l.x0 = p(L.x0); l.x1 = p(L.x1); l.y0 = p(L.y0); l.y1 = p(L.y1);
  l.x = !isNil(l.x0) || !isNil(l.x1); l.y = !isNil(l.y0) || !isNil(l.y1); l.m = L.sys == "m";
  l.z0 = p(L.z0); l.z1 = p(L.z1); l.b0 = p(L.b0); l.b1 = p(L.b1); l.c0 = p(L.c0); l.c1 = p(L.c1);
  l.x = l.x && L.ax[0]; l.y = l.y && L.ax[1];
  l.z = L.ax[2] && (!isNil(l.z0) || !isNil(l.z1)); l.b = L.ax[3] && (!isNil(l.b0) || !isNil(l.b1)); l.c = L.ax[4] && (!isNil(l.c0) || !isNil(l.c1));
  if (!l.x && !l.y && !l.z && !l.b && !l.c) return std::nullopt;
  return l;
}
nc::Opt App::simOpt(const Document& d) const {
  nc::Opt o;
  o.calc = O.calc; o.skip = O.skip; o.home = {O.hx, O.hy, O.hz}; o.links = O.links; o.tail = O.tail; o.tcpT = O.tcpT; o.prog = d.prog;
  for (auto& [k, v] : O.start) { double x = parseNum(v); if (!isNil(x)) o.start.push_back({k, x}); }
  o.lim = limOpt(d.ctl);
  o.tm = O.tm(d.ctl);
  o.arcTol = O.arcTol; o.spinCheck = O.spinCheck;
  o.ck.css = O.ckCss; o.ck.comp = O.ckComp;
  if (auto it = O.smax.find(d.ctl); it != O.smax.end()) for (int i = 0; i < 3; i++) o.ck.smax[i] = it->second[(size_t)i];
  return o;
}
void App::refresh(bool force) {
  Document* d = cur();
  if (!d) return;
  findStart(*d);
  nc::Opt o = simOpt(*d);
  json k = {d->id, o.calc, o.skip, o.home, o.links, o.tail, o.tcpT, o.prog, O.start, d->ctl, timeJson(o.tm), o.arcTol, machinesGen(), o.spinCheck, o.ck.css, o.ck.comp, o.ck.smax[0], o.ck.smax[1], o.ck.smax[2]};
  if (o.lim) { auto& l = *o.lim; k.push_back({l.x0, l.x1, l.y0, l.y1, l.m, l.x, l.y, l.z, l.z0, l.z1, l.b, l.b0, l.b1, l.c, l.c0, l.c1}); }
  for (auto& x : docs) k.push_back(std::to_string(x->id) + ":" + std::to_string(x->text.ver) + ":" + x->ctl);
  std::string key = dumpSafe(k);
  simKey = key;
  if (!force) {
    auto it = simCache.find(std::to_string(d->id));
    if (it != simCache.end() && it->second->key == key) {
      if (sim != it->second) { sim = it->second; ready(); } else simText();
      return;
    }
    std::lock_guard<std::mutex> l(mu);
    if (pending && pending->gen == gen.load() && pending->key == key) return;  // ferdig, og hentes i neste bilde
  }
  long long g = ++gen;
  if (worker.joinable()) worker.join();
  pending.reset();  // en som ble ferdig, men ikke hentet, er foreldet nå. Ble den liggende, stoppet nøkkelen over en ny beregning av samme tekst
  auto r = std::make_shared<SimResult>();
  r->gen = g; r->docId = d->id; r->key = key;
  for (auto& x : docs) r->snap.push_back(std::make_unique<nc::Doc>(engineDoc(*x)));
  simStatus = tr("Regner …");
  worker = std::thread([this, r, o]() mutable {
    auto t0 = std::chrono::steady_clock::now();
    try {
      std::vector<const nc::Doc*> dp;
      const nc::Doc* md = nullptr;
      for (auto& x : r->snap) { dp.push_back(x.get()); if (x->id == r->docId) md = x.get(); }
      if (!md) throw std::runtime_error(tr("dokumentet finnes ikke"));
      r->ana = std::make_shared<Analysis>(analyze(*md, dp));
      auto m = std::make_shared<Machine>(dp, r->docId, o);
      while (!m->done) {
        m->run(20000);
        if (gen.load() != r->gen) return;
      }
      m->finish();
      for (size_t i = 0; i < m->steps.size(); i++) r->lineMap[{m->steps[i].doc, m->steps[i].line}].push_back((int)i);
      r->path = solidPath(*m);
      r->m = m;
    } catch (const std::bad_alloc&) { r->m.reset(); r->ana.reset(); r->error = tr("ikke nok minne til å simulere programmet"); }
    catch (const std::exception& e) { r->error = e.what(); }
    r->ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::lock_guard<std::mutex> l(mu);
    if (gen.load() == r->gen) pending = r;
  });
}
void App::pollSim() {
  // endringer: vent litt før ny simulering
  if (changedAt >= 0 && now() - changedAt > 0.3) {
    changedAt = -1;
    for (auto& d : docs) if (d->autoCtl) setCtl(d.get(), detect(d->text.lines, O.mach));
    refresh();
    if (cmp.on) doDiff();
    saveSession();
  }
  std::shared_ptr<SimResult> r;
  {
    std::lock_guard<std::mutex> l(mu);
    if (pending && pending->gen == gen.load()) { r = pending; pending.reset(); }
  }
  if (!r) return;
  if (worker.joinable()) worker.join();
  const bool mine = cur() && cur()->id == r->docId;
  if (mine && r->key != simKey) return;  // en innstilling ble endret og satt tilbake mens den regnet: sim gjelder fortsatt
  if (!r->m) { if (mine) simStatus = tr("Feil: ") + r->error; return; }
  std::string k = std::to_string(r->docId);
  simCache[k] = r;
  simOrder.erase(std::remove(simOrder.begin(), simOrder.end(), k), simOrder.end());
  simOrder.push_back(k);
  while (simOrder.size() > 3) { simCache.erase(simOrder.front()); simOrder.erase(simOrder.begin()); }
  if (!mine) return;
  sim = r;
  ready();
}
void App::ready() {
  Document* d = cur();
  auto& m = sim->m;
  static int lastDoc = -1; static std::string lastVk;
  bool newD = lastDoc != d->id || lastVk != d->vk();
  lastDoc = d->id; lastVk = d->vk();
  if (newD || plot.vs.empty()) { plot.layout(O.view[d->vk()]); }
  tpos = (int)m->tl.size();
  setFlt(false);
  plotExtra();
  plot.rap = O.rap; plot.col = O.col; plot.section = O.section; plot.solidCol = O.solidCol; plot.opPath = O.opPath; plot.holdMode = O.holdMode;
  const bool same = solidRun && solidRun->path == sim->path;  // bevegelsene er de samme, så emnet på skjermen gjelder fortsatt
  if (same) solidGen = sim->gen;
  plot.setMachine(m, !machineDef(m->ctl).mill, same);
  if (newD) plot.fit();
  plot.setPos((int)m->steps.size());
  if (selSim) applySel();
  simText();
  cursorMoved();
}
void App::simText() {
  const auto& m = *sim->m;
  simStatus = thousands(m.count) + tr(" blokker, ") + thousands((long long)m.steps.size()) + tr(" bevegelser, ca. ") + dur(m.time);
}
bool App::suggestStock(Stock& k) {
  if (!fresh()) return false;
  const auto g = guessStock(*sim->m, &tdefs);
  if (g.box) { k.cyl = false; k.x0 = g.b[0]; k.x1 = g.b[1]; k.y0 = g.b[2]; k.y1 = g.b[3]; k.z0 = g.b[4]; k.z1 = g.b[5]; k.sub = false; return true; }
  if (g.d <= 0) return false;
  k.cyl = true; k.id = 0; k.d = g.d; k.l = g.l; k.z = g.z; k.sub = g.hasSub; k.subL = g.subL;
  return true;
}
std::string App::startTitle() {
  if (!fresh() || !sim->ana->ix || sim->ana->ix->progs.empty()) return "";
  const auto& P = sim->ana->ix->progs;
  for (auto& p : P) if (p.start == cur()->prog) return p.title;
  return P[0].title;
}
void App::plotExtra() {
  Document* d = cur();
  auto L = limOpt(d->ctl);
  if (L) {
    PlotLim p; p.x = L->x; p.y = L->y; p.m = L->m; p.x0 = L->x0; p.x1 = L->x1; p.y0 = L->y0; p.y1 = L->y1; p.z = L->z; p.z0 = L->z0; p.z1 = L->z1; p.xs = 2; p.hm[0] = O.hx; p.hm[1] = O.hy; p.hm[2] = O.hz;
    plot.lim = p;
  } else plot.lim.reset();
  if (d->stock && d->stock->on) plot.stock = d->stock; else plot.stock.reset();
  for (auto& v : plot.vs) v.dirty = true;
}
int App::toolAt() {
  if (!sim) return 0;
  Document* d = cur();
  int l = ed().cur.line;
  auto it = sim->lineMap.find({d->id, l});
  if (it != sim->lineMap.end()) return sim->m->steps[it->second[0]].k;
  int k = 0;
  auto& T = sim->m->tools;
  for (size_t i = 0; i < T.size(); i++) if (T[i].doc == d->id && T[i].line <= l) k = (int)i + 1;
  return k;
}
void App::setFlt(bool fit) {
  int fm = 0; double fv = 0;
  if (O.flt == "t") { fk = toolAt(); fm = 1; fv = fk; }
  else if (O.flt == "1" || O.flt == "2") { fm = 2; fv = (int)toLL(O.flt); }
  if (fit) plot.setFilter(fm, fv);
  else { plot.fltMode = fm; plot.fltV = fv; }
}
void App::setT(int t, bool jump) {
  if (!sim) return;
  auto& m = *sim->m;
  tpos = std::max(0, std::min((int)m.tl.size(), t));
  plot.setPos(m.stepEnd(tpos));
  int i = tpos - 1;
  if (i >= 0 && (tpos < (int)m.tl.size() || jump)) {
    int line = m.tl[i], did = m.td[i];
    for (int p = 0; p < 2; p++) {
      if (!panes[p].d || panes[p].d->id != did || (p == 1 && !O.split)) continue;
      panes[p].ed.center(line);
      break;
    }
  }
}
void App::play() {
  if (playing) { stop(); return; }
  if (!sim || sim->m->tl.empty()) return;
  if (tpos >= (int)sim->m->tl.size()) setT(0);
  playing = true; playAcc = 0;
}
const std::vector<nc::Prob>& App::allProbs() {
  std::vector<nc::Prob>& r = probs;
  if (sim && probFrame == frame && probGen == sim->gen) return r;  // brukes flere steder i hvert bilde
  r.clear();
  if (!sim) return r;
  probFrame = frame; probGen = sim->gen;
  std::set<std::pair<int, int>> k, kg;  // linjer analysen har meldt noe om, og der den selv melder om GOTO
  for (auto& p : sim->ana->probs) { r.push_back(p); k.insert({p.doc, p.line}); if (startsWith(p.msg, "GOTO")) kg.insert({p.doc, p.line}); }
  for (auto p : sim->m->probs) {
    bool twice = false;  // meldinger analysen også gir
    for (const char* t : {tr("Linjen kan ikke"), "GOTO", tr("Finner ikke program"), "M98"}) twice = twice || startsWith(p.msg, t);
    // et hopp som regnes ut (GOTO#5), kjenner ikke analysen. Stopper det kjøringen, må det stå her selv om linjen har en annen merknad
    if (twice && (startsWith(p.msg, "GOTO") ? kg : k).count({p.doc, p.line})) continue;
    p.run = true;
    r.push_back(p);
  }
  for (auto& p : toolProbs) r.push_back(p);
  if (solidFresh()) for (auto& p : fixProbs) r.push_back(p);
  if (solidFresh()) for (auto& p : loadProbs) r.push_back(p);
  auto o = [](const std::string& s) { return s == "feil" ? 0 : s == "advarsel" ? 1 : 2; };
  std::stable_sort(r.begin(), r.end(), [&](auto& a, auto& b) { return o(a.sev) != o(b.sev) ? o(a.sev) < o(b.sev) : a.line < b.line; });
  return r;
}

/* ---------- Navigasjon ---------- */
void App::gotoLine(int line, Document* d, int col, bool noHist) {
  if (!noHist) { hist.push_back({cur()->id, ed().cur.line}); if (hist.size() > 100) hist.erase(hist.begin()); }
  if (d && d != cur()) {
    int o = -1;
    for (int p = 0; p < (O.split ? 2 : 1); p++) if (panes[p].d == d) o = p;
    if (o >= 0) act = o;
    else { show(act, d); if (cmp.on) doDiff(); }
    refresh();
  }
  line = std::max(0, std::min(line, (int)cur()->text.lines.size() - 1));
  ed().setCursor({line, col});
  ed().center(line);
  ed().focused = true;
  cursorMoved();
}
void App::back() {
  while (!hist.empty()) {
    auto [id, l] = hist.back(); hist.pop_back();
    for (auto& x : docs) if (x->id == id) { gotoLine(l, x.get(), 0, true); return; }
  }
}
void App::hopTool(int k) {
  if (!fresh()) { msg(tr("Simuleringen er ikke ferdig ennå.")); return; }
  int l = ed().cur.line, n = -1;
  for (auto& i : sim->ana->items) {
    if (i.k != "tool") continue;
    if (k > 0 && i.line > l) { n = i.line; break; }
    if (k < 0 && i.line < l) n = i.line;
  }
  if (n < 0) msg(k > 0 ? tr("Ingen flere verktøyskifter") : tr("Ingen tidligere verktøyskifter"));
  else gotoLine(n);
}
bool App::goDef(Pos c, bool click) {
  const std::string& t = cur()->text.lines[c.line];
  auto bp = parse(t);
  const Block& b = *bp;
  std::vector<Document*> order{cur()};
  for (auto& d : docs) if (d.get() != cur()) order.push_back(d.get());
  std::vector<nc::IndexP> all;
  for (Document* d : order) all.push_back(index(engineDoc(*d)));
  if (const auto r = ops::findDef(all, c.line, c.col); r.has) {
    if (r.line < 0) msg(r.miss); else gotoLine(r.line, order[(size_t)r.ix]);
    return true;
  }
  for (auto& r : b.refs) if (c.col >= r.s && c.col <= r.e) {
    O.tab = "var";
    vq = r.n.str ? r.n.name : "#" + std::to_string(r.n.n);
    if (click && fresh()) {
      for (auto& [k, v] : sim->ana->vars) if (v.n == r.n) for (auto& u : v.uses) if (u.w) { gotoLine(u.line); return true; }
    }
    return true;
  }
  return false;
}
double App::varVal(const VK& n, Document* d, int line, bool& found) {
  found = false;
  if (!sim) return NIL;
  bool loc = !n.str && n.n > 0 && n.n <= 33;
  std::string k = n.str ? "#<" + n.name + ">" : "#" + std::to_string(n.n);
  if (loc) {
    const Index* ix = nullptr;
    for (auto& a : sim->m->all) if (a->docId == d->id) ix = a.get();
    if (!ix) return NIL;
    const Prog* p = progOf(*ix, line);
    if (!p) return NIL;
    k = progName(*p, *ix) + k;
  }
  double v;
  found = sim->m->valueAtFound(k, tpos, v);
  return found ? v : NIL;
}
std::string App::describe(Document* d, Pos q) {
  std::string out;
  const std::string& t = d->text.lines[q.line];
  if (sim && sim->docId == d->id)
    for (auto& x : allProbs()) if (x.doc == d->id && x.line == q.line && x.sev != "info") out += std::string(x.sev == "feil" ? tr("Feil: ") : tr("Advarsel: ")) + x.msg + "\n";
  auto bp = parse(t);
  const Block& b = *bp;
  for (auto& r : b.refs) if (q.col >= r.s && q.col < r.e) {
    bool f;
    double v = varVal(r.n, d, q.line, f);
    const bool sys = !f && sim && sim->m->computed(r.n);  // verdien står i variabellisten, der programmet kjøres fram til blokken
    out += (r.n.str ? r.n.name : "#" + std::to_string(r.n.n)) + (sys ? "" : " = " + (f ? fmt(v) : std::string(tr("ikke satt")))) + "\n" + varInfo(r.n, d->ctl);
    return out;
  }
  for (auto& w : b.st.words) if (q.col >= w.s && q.col < w.e) {
    if ((w.L == 'G' || w.L == 'M') && w.hasStatic() && !w.comma) {
      auto e = lang::code(std::string(1, w.L) + jsNum(w.L == 'G' ? g10(w.v) / 10.0 : w.v), d->ctl);
      if (e) out += (*e)[0].get<std::string>() + " " + (*e)[1].get<std::string>() + ((*e)[2].get<std::string>().empty() ? "" : "\n" + (*e)[2].get<std::string>());
    } else if (!w.comma) {
      auto a = lang::adr(w.L);
      if (!a.empty()) out += std::string(1, w.L) + " " + a;
    }
    break;
  }
  while (!out.empty() && out.back() == '\n') out.pop_back();
  return out;
}
void App::cursorMoved() {
  if (!sim) return;
  Document* d = cur();
  auto it = sim->lineMap.find({d->id, ed().cur.line});
  std::vector<int> h;
  if (it != sim->lineMap.end()) h.assign(it->second.begin(), it->second.begin() + std::min<size_t>(2000, it->second.size()));
  plot.hl = h;
  if (O.flt == "t" && toolAt() != fk) setFlt(true);
}

/* ---------- Søk ---------- */
void App::findOpen() {
  findOn = true; findFocus = true;
  std::string s = ed().selText();
  if (!s.empty() && s.find('\n') == std::string::npos) findQ = s;
}
void App::findClose() { findOn = false; findQ.clear(); for (auto& p : panes) p.ed.findText.clear(); ed().focused = true; }
// err ved true: merknad om linjer som ikke er søkt i
bool findAll(const std::vector<std::string>& L, const std::string& q, bool cs, bool re, std::vector<std::array<int, 3>>& out, std::string& err) {
  out.clear(); err.clear();
  if (q.empty()) return true;
  Finder f;
  if (!f.set(q, cs, re)) { err = tr("Ugyldig uttrykk"); return false; }
  try {
    for (int l = 0; l < (int)L.size(); l++) {
      if (f.skips(L[(size_t)l])) err = tr("Linjer på over 500 tegn er ikke med");
      f.each(L[(size_t)l], [&](int c, int n) { out.push_back({l, c, n}); });
    }
  } catch (const std::regex_error&) { err = tr("Uttrykket er for tungt å søke med"); out.clear(); return false; }
  return true;
}
void App::findGo(int k) {
  std::vector<std::array<int, 3>> fm;
  std::string err;
  if (!findAll(cur()->text.lines, findQ, findCase, findRe, fm, err)) { findInfo = err; return; }
  if (!err.empty()) err = ". " + err;
  if (fm.empty()) { findInfo = findQ.empty() ? "" : tr("Ingen treff") + err; return; }
  Pos c = k > 0 ? ed().selB() : ed().selA();
  int i = -1;
  if (k > 0) { for (size_t j = 0; j < fm.size(); j++) if (fm[j][0] > c.line || (fm[j][0] == c.line && fm[j][1] >= c.col)) { i = (int)j; break; } if (i < 0) i = 0; }
  else { for (int j = (int)fm.size() - 1; j >= 0; j--) if (fm[j][0] < c.line || (fm[j][0] == c.line && fm[j][1] + fm[j][2] <= c.col)) { i = j; break; } if (i < 0) i = (int)fm.size() - 1; }
  auto& m = fm[i];
  ed().selectRange({m[0], m[1]}, {m[0], m[1] + m[2]});
  ed().center(m[0]);
  findInfo = std::to_string(i + 1) + tr(" av ") + std::to_string(fm.size()) + err;
}
void App::findReplace(bool all) {
  Finder f;
  if (!f.set(findQ, findCase, findRe)) return;
  try {
    if (all) {
      auto L = cur()->text.lines;
      int n = 0; bool skip = false;
      for (auto& l : L) { n += f.replace(l, findR); skip = skip || f.skips(l); }
      if (n) applyLines(L, std::to_string(n) + tr(" erstattet") + (skip ? std::string(". ") + tr("Linjer på over 500 tegn er ikke med") : ""));
      else findInfo = tr("Ingen treff");
      return;
    }
    const Pos a = ed().selA(), b = ed().selB();
    if (a != b && a.line == b.line) {  // er det merkede et treff, byttes det
      std::string l = cur()->text.lines[(size_t)a.line];
      const size_t n = l.size(), tail = n - (size_t)b.col;
      bool hit = false;
      f.each(l, [&](int c, int len) { hit = hit || (c == a.col && len == b.col - a.col); });
      if (hit && f.replace(l, findR, a.col)) ed().insert(l.substr((size_t)a.col, l.size() - tail - (size_t)a.col));
    }
  } catch (const std::regex_error&) { findInfo = tr("Uttrykket er for tungt å søke med"); return; }
  findGo(1);
}

/* ---------- Sammenligning ---------- */
void App::startCmp() {
  if (docs.size() < 2) { msg(tr("Åpne to programmer for å sammenligne")); return; }
  if (!O.split) setSplit(true);
  if (panes[0].d == panes[1].d) for (auto& d : docs) if (d.get() != cur()) { show(1 - act, d.get()); break; }
  if (!cmp.on) cmp.plotWas = O.plot;  // den kan være på: «Sammenlign» i historikken
  cmp.on = true; cmp.i = -1;
  if (scale * 1500 > ImGui::GetIO().DisplaySize.x) O.plot = false;
  doDiff();
  if (!cmp.b.empty()) goDiff(0);
}
void App::endCmp() {
  if (!cmp.on) return;
  cmp.on = false;
  O.plot = cmp.plotWas;
  for (int k = 0; k < 2; k++) { auto& p = panes[k]; p.ed.pads.clear(); p.ed.padsVer++; p.ed.chars.clear(); dk[k].clear(); }
  refresh();
}
void App::doDiff() {
  if (!cmp.on) return;
  for (int k = 0; k < 2; k++) { auto& p = panes[k]; p.ed.chars.clear(); p.ed.pads.assign(p.d->text.lines.size(), 0); p.ed.padsVer++; dk[k].assign(p.d->text.lines.size(), 0); }
  if (panes[0].d == panes[1].d) { cmp.b.clear(); return; }
  NormOpt o; o.n = cmp.n; o.ws = cmp.ws; o.cm = cmp.cm;
  const auto A = normLines(panes[0].d->text.lines, o), B = normLines(panes[1].d->text.lines, o);
  // teksten kan være endret siden sist: den valgte forskjellen finnes igjen på linjene i filen som er uendret, ikke på nummeret
  const auto old = cmp.b; const int was = cmp.i;
  const int k = panes[0].d->text.ver == cmp.ver[0] ? 0 : panes[1].d->text.ver == cmp.ver[1] ? 2 : -1;
  for (int p = 0; p < 2; p++) cmp.ver[p] = panes[p].d->text.ver;
  cmp.b = diff(A, B);
  cmp.i = -1;
  if (k >= 0 && was >= 0 && was < (int)old.size()) for (size_t n = 0; n < cmp.b.size(); n++) if (cmp.b[n][k] == old[was][k] && cmp.b[n][k + 1] == old[was][k + 1]) { cmp.i = (int)n; break; }
  auto& La = panes[0].d->text.lines; auto& Lb = panes[1].d->text.lines;
  auto& pa = panes[0].ed.pads; auto& pb = panes[1].ed.pads;
  for (size_t n = 0; n < cmp.b.size(); n++) {
    auto [a0, a1, b0, b1] = cmp.b[n];
    int na = a1 - a0, nb = b1 - b0;
    if (na < nb && a1 < (int)pa.size()) pa[a1] += nb - na;
    if (nb < na && b1 < (int)pb.size()) pb[b1] += na - nb;
    for (int i = a0; i < a1; i++) dk[0][i] = i - a0 < nb ? 1 : 2;
    for (int i = b0; i < b1; i++) dk[1][i] = i - b0 < na ? 1 : 3;
    // tegnforskjeller i endrede linjer
    if (n < 1500) for (int i = 0; i < std::min({na, nb, 200}); i++) {
      auto tok = [](const std::string& s) {
        std::vector<std::string> t;
        size_t k = 0;
        while (k < s.size()) {
          size_t st = k;
          if (std::isspace((unsigned char)s[k])) { while (k < s.size() && std::isspace((unsigned char)s[k])) k++; }
          else if (std::isalpha((unsigned char)s[k]) && k + 1 < s.size() && (std::isdigit((unsigned char)s[k + 1]) || s[k + 1] == '.' || s[k + 1] == '-' || s[k + 1] == '+')) { k++; if (s[k] == '-' || s[k] == '+') k++; while (k < s.size() && (std::isdigit((unsigned char)s[k]) || s[k] == '.')) k++; }
          else if (std::isdigit((unsigned char)s[k]) || s[k] == '.') { while (k < s.size() && (std::isdigit((unsigned char)s[k]) || s[k] == '.')) k++; }
          else k++;
          t.push_back(s.substr(st, k - st));
        }
        return t;
      };
      auto ta = tok(La[a0 + i]), tb = tok(Lb[b0 + i]);
      if (ta.size() + tb.size() > 400) continue;
      for (auto& d : diff(ta, tb)) {
        auto add = [&](EditorView& e, int line, const std::vector<std::string>& t, int f, int en) {
          if (f == en) return;
          int s = 0; for (int q = 0; q < f; q++) s += (int)t[q].size();
          int l = 0; for (int q = f; q < en; q++) l += (int)t[q].size();
          e.chars.push_back({line, s, s + l, TH.dchx});
        };
        add(panes[0].ed, a0 + i, ta, d[0], d[1]);
        add(panes[1].ed, b0 + i, tb, d[2], d[3]);
      }
    }
  }
}
void App::goDiff(int i) {
  if (!cmp.on || cmp.b.empty()) return;
  int n = (int)cmp.b.size();
  cmp.i = ((i % n) + n) % n;
  for (auto& p : panes) p.ed.buildRows();  // utfyllingen kan være ny siden siste bilde
  auto [a0, a1, b0, b1] = cmp.b[cmp.i];
  panes[0].ed.setCursor({std::min(a0, (int)panes[0].d->text.lines.size() - 1), 0});
  panes[1].ed.setCursor({std::min(b0, (int)panes[1].d->text.lines.size() - 1), 0});
  int row = a1 > a0 ? panes[0].ed.rowOf(a0) : panes[1].ed.rowOf(b0);
  for (auto& p : panes) { p.ed.wantScrollTo = false; p.ed.scrollLock = std::max(0.f, row - p.ed.visibleRows / 3.f); }
}
void App::copyDiff(int to) {
  if (!cmp.on || cmp.b.empty()) return;
  const bool chosen = cmp.i >= 0;
  doDiff();  // det som ble skrevet rett før, er ikke sammenlignet ennå
  if (cmp.b.empty() || (chosen && cmp.i < 0)) return;
  if (cmp.i < 0) cmp.i = 0;
  auto [a0, a1, b0, b1] = cmp.b[cmp.i];
  Pane& dst = panes[to];
  auto& src = panes[1 - to].d->text.lines;
  int f = to == 0 ? a0 : b0, t = to == 0 ? a1 : b1, sf = to == 0 ? b0 : a0, st = to == 0 ? b1 : a1;
  std::vector<std::string> L = dst.d->text.lines;
  L.erase(L.begin() + f, L.begin() + t);
  L.insert(L.begin() + f, src.begin() + sf, src.begin() + st);
  if (L.empty()) L.push_back("");
  dst.d->text.replaceAll(L, dst.ed.cur);
  int i = cmp.i;
  cmp.i = -1;
  doDiff();
  changed(dst.d);
  if (to == act) dst.ed.focused = true;  // Ctrl+Z angrer med en gang
  if (!cmp.b.empty()) goDiff(std::min(i, (int)cmp.b.size() - 1));
}

/* ---------- Tekstoperasjoner ---------- */
void App::applyLines(const std::vector<std::string>& ls, const std::string& m) {
  ed().focused = true;  // knappen tok tastene fra teksten, men Ctrl+Z skal virke med en gang
  if (ls == cur()->text.lines) { msg(tr("Ingen endringer")); return; }
  Pos c = ed().cur;
  cur()->text.replaceAll(ls, c);
  ed().cur = ed().anchor = cur()->text.clamp(c);
  changed(cur());
  if (!m.empty()) msg(m);
}
std::pair<int, int> App::selRange(bool& has) {
  has = ed().hasSel();
  if (!has) return {ed().cur.line, ed().cur.line};
  Pos a = ed().selA(), b = ed().selB();
  int e = b.col ? b.line : std::max(a.line, b.line - 1);
  return {a.line, e};
}
// Merk linjene a–b igjen etter at de er endret, så det neste som trykkes, gjelder de samme. up: markøren sto øverst
static void markLines(EditorView& e, int a, int b, bool up) {
  const Pos p{a, 0}, q = e.doc->clamp({b, 1 << 30});
  if (up) e.selectRange(q, p); else e.selectRange(p, q);
}
void App::partOp(const std::function<std::vector<std::string>(const std::vector<std::string>&)>& f) {
  bool has;
  auto [a, b] = selRange(has);
  auto& L = cur()->text.lines;
  if (!has) { applyLines(f(L), ""); return; }
  const bool up = ed().cur < ed().anchor;
  std::vector<std::string> mid(L.begin() + a, L.begin() + b + 1), out(L.begin(), L.begin() + a);
  auto r = f(mid);
  out.insert(out.end(), r.begin(), r.end());
  out.insert(out.end(), L.begin() + b + 1, L.end());
  if (out.empty()) out.push_back("");
  applyLines(out, "");
  if (!r.empty()) markLines(ed(), a, a + (int)r.size() - 1, up);
}
void App::toggleSkip() {
  bool has;
  auto [a, b] = selRange(has);
  const bool up = ed().cur < ed().anchor;
  auto L = cur()->text.lines;
  bool all = true;
  for (int l = a; l <= b; l++) { std::string t = trim(L[l]); if (!t.empty() && t[0] != '/' && t[0] != '%') all = false; }
  for (int l = a; l <= b; l++) {
    std::string& t = L[l];
    size_t k = 0;
    while (k < t.size() && (t[k] == ' ' || t[k] == '\t')) k++;
    if (all) { if (k < t.size() && t[k] == '/') t.erase(k, k + 1 < t.size() && std::isdigit((unsigned char)t[k + 1]) ? 2 : 1); }  // «/2 N10»: nummeret hører til
    else if (!trim(t).empty() && t[k] != '/' && t[k] != '%') t = "/" + t;
  }
  applyLines(L, "");
  if (has) markLines(ed(), a, b, up);
}
void App::toggleComment() {
  bool has;
  auto [a, b] = selRange(has);
  const bool up = ed().cur < ed().anchor;
  auto L = cur()->text.lines;
  // Alle linjene går samme vei. Ellers ble en linje som var kommentert bort fra før, til kode igjen når koden rundt ble kommentert
  bool all = true;
  auto skip = [&](int l) { const std::string t = trim(L[l]); return t.empty() || t[0] == '%'; };
  for (int l = a; l <= b; l++) if (std::string t = L[l]; !skip(l) && !commentOff(t)) all = false;
  for (int l = a; l <= b; l++) if (!skip(l)) { if (all) commentOff(L[l]); else L[l] = commentOn(L[l]); }
  applyLines(L, "");
  if (has) markLines(ed(), a, b, up);
}
void App::waitCheck() {
  Document* a = panes[0].d;
  Document* b = O.split ? panes[1].d : a;
  auto A = waits(engineDoc(*a));
  bool one = !A[2].empty() || a == b;
  auto& L = A[1];
  auto R = one ? A[2] : waits(engineDoc(*b))[1];
  if (L.empty() && R.empty()) { msg(tr("Fant ingen ventekoder. Velg Integrex eller NTX som maskintype og vis de to kanalene i delt vindu."), 8); return; }
  std::vector<std::string> x, y;
  for (auto& w : L) x.push_back(w.m);
  for (auto& w : R) y.push_back(w.m);
  auto D = diff(x, y);
  json st;
  st["names"] = one ? json{tr("Øvre (G109 L1)"), tr("Nedre (G109 L2)")} : json{a->name, b->name};
  st["n"] = L.size();
  json rows = json::array();
  for (auto& d : D) {
    std::string l, r;
    for (int i = d[0]; i < d[1]; i++) l += (l.empty() ? "" : ", ") + L[i].m + tr(" (linje ") + std::to_string(L[i].line + 1) + ")";
    for (int i = d[2]; i < d[3]; i++) r += (r.empty() ? "" : ", ") + R[i].m + tr(" (linje ") + std::to_string(R[i].line + 1) + ")";
    rows.push_back({l.empty() ? tr("mangler") : l, r.empty() ? tr("mangler") : r});
  }
  st["rows"] = rows;
  openDlg("waits", st);
}
void App::setSplit(bool on) {
  O.split = on;
  if (on && !panes[1].d) show(1, docs[0].get());
  if (on && panes[1].d == panes[0].d) for (auto& d : docs) if (d.get() != panes[0].d) { show(1, d.get()); break; }
  if (!on) {  // venstre rute blir igjen: simuleringen skal være av programmet som vises
    const bool was = act != 0;
    if (was) panes[0].ed.focused = panes[1].ed.focused;
    act = 0;
    if (cmp.on) endCmp(); else if (was) refresh();
  }
  saveSettings();
}

// Vis samme ventekode i den andre ruten (samme nummer i rekkefølgen)
void App::syncWait(const std::string& m, int line) {
  Document* a = cur();
  Pane& p = panes[1 - act];
  Document* d = p.d;
  auto Wa = waits(engineDoc(*a));
  int h = 1, n = 1;
  for (auto& [hh, l] : Wa) {
    bool hit = false;
    for (auto& x : l) if (x.line == line) hit = true;
    if (!hit) continue;
    h = hh; n = 0;
    for (auto& x : l) if (x.m == m && x.line <= line) n++;
  }
  auto W = waits(engineDoc(*d));
  auto& L = d == a ? W[3 - h] : (!W[1].empty() ? W[1] : W[2]);
  int k = 0;
  for (auto& x : L) if (x.m == m && ++k == n) { p.ed.setCursor({x.line, 0}); p.ed.center(x.line); return; }
  msg(m + tr(" finnes ikke i den andre kanalen"));
}
