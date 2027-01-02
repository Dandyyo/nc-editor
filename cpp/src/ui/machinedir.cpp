#include "machinedir.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>

#include "../engine/i18n.h"
#include "../engine/util.h"
#include "files.h"

namespace fs = std::filesystem;

namespace machinedir {

static const std::string HEAD = "// ChipHappens ";
static std::string sum(const std::string& t) {  // FNV-1a
  uint64_t h = 1469598103934665603ull;
  for (unsigned char c : t) if (c != '\r') { h ^= c; h *= 1099511628211ull; }
  char b[20]; std::snprintf(b, sizeof b, "%016llx", (unsigned long long)h);
  return b;
}
static std::string stamped(const std::string& t) {
  return HEAD + sum(t) + "\n// Følger med programmet og oppdateres av det. Lag din egen under Vis > Maskiner, eller kopier filen til mappen over og gi den en ny id.\n"
         "// Ships with the program and is updated by it. Make your own under View > Machines, or copy this file to the folder above and give it a new id.\n" + t;
}
// Teksten uten hodet. ours: ingen har endret den siden programmet skrev den
static std::string body(const std::string& t, bool& ours) {
  ours = false;
  if (!nc::startsWith(t, HEAD)) return t;
  size_t a = 0; for (int i = 0; i < 3 && a != std::string::npos; i++) { a = t.find('\n', a); if (a != std::string::npos) a++; }
  if (a == std::string::npos) return t;
  const std::string b = t.substr(a);
  ours = t.substr(HEAD.size(), 16) == sum(b);
  return b;
}
static bool isJson(const fs::path& p) { return nc::lower(p.extension().u8string()) == ".json"; }

std::vector<std::string> sync(const std::string& dir) {
  std::vector<std::string> moved;
  std::error_code ec;
  const fs::path root = fs::u8path(dir), std_ = root / "standard";
  fs::create_directories(std_, ec);
  std::vector<std::string> names;
  for (auto& m : nc::standardMachines()) names.push_back(m.file);
  std::vector<fs::path> there;
  for (fs::directory_iterator it(std_, ec), e; !ec && it != e; it.increment(ec)) if (isJson(it->path())) there.push_back(it->path());
  for (auto& p : there) {
    std::string t; if (!files::read(p.u8string(), t)) continue;
    bool ours; const std::string b = body(t, ours);
    const std::string n = p.filename().u8string();
    std::error_code e2;
    if (ours) { if (std::find(names.begin(), names.end(), n) == names.end()) fs::remove(p, e2); continue; }
    fs::path to = root / p.filename();
    for (int i = 2; fs::exists(to, e2) && i < 100; i++) to = root / fs::u8path(n.substr(0, n.size() - 5) + "-" + std::to_string(i) + ".json.bak");  // en egen fil med dette navnet går foran
    if (files::writeAtomic(to.u8string(), b, nullptr, false)) { fs::remove(p, e2); moved.push_back(to.filename().u8string()); }
  }
  for (auto& m : nc::standardMachines()) {
    const std::string p = (std_ / fs::u8path(m.file)).u8string(), t = stamped(m.text);
    std::string old; if (files::read(p, old) && old == t) continue;
    files::writeAtomic(p, t, nullptr, false);
  }
  return moved;
}
std::vector<nc::MachineText> read(const std::string& dir) {
  std::vector<nc::MachineText> r;
  std::error_code ec;
  for (fs::directory_iterator it(fs::u8path(dir), ec), e; !ec && it != e; it.increment(ec)) {
    std::error_code e2;
    if (!isJson(it->path()) || !it->is_regular_file(e2) || it->file_size(e2) > 2000000) continue;
    nc::MachineText m; m.file = it->path().filename().u8string();
    if (files::read(it->path().u8string(), m.text)) { bool o; m.text = body(m.text, o); r.push_back(std::move(m)); }
  }
  std::sort(r.begin(), r.end(), [](auto& a, auto& b) { return a.file < b.file; });
  return r;
}
std::vector<nc::MachineError> load(const std::string& dir) { return nc::loadMachines(read(dir)); }
bool save(const std::string& dir, const std::string& file, const std::string& text, std::string& err) {
  std::error_code ec;
  fs::create_directories(fs::u8path(dir), ec);
  return files::writeAtomic((fs::u8path(dir) / fs::u8path(file)).u8string(), text, &err);
}
bool remove(const std::string& dir, const std::string& file, std::string& err) {
  std::error_code ec;
  const fs::path a = fs::u8path(dir) / fs::u8path(file), d = fs::u8path(dir) / "slettet";
  fs::create_directories(d, ec);
  fs::path to = d / fs::u8path(file);
  for (int i = 2; fs::exists(to, ec) && i < 1000; i++) to = d / fs::u8path(file.substr(0, file.size() - std::min<size_t>(5, file.size())) + "-" + std::to_string(i) + ".json");
  ec.clear();
  fs::rename(a, to, ec);
  if (ec) { err = tr("Kan ikke slette ") + file; return false; }
  return true;
}
}  // namespace machinedir
