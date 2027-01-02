#include "i18n.h"

#include <deque>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace i18n {
std::atomic<bool> en{false};
// Tabellen leses av alle tråder uten lås. Nye tekster legges derfor i en kopi som byttes inn hel. Den gamle beholdes,
// fordi en annen tråd kan holde på å lese den. Det skjer bare ved start og når maskinfilene leses på nytt.
// Tekstene ligger i en deque, der de aldri flyttes, så både nøkkelen og oversettelsen kan pekes på.
using Table = std::unordered_map<std::string_view, const char*>;
static std::atomic<const Table*> table{nullptr};
void addAll(const std::vector<std::pair<std::string, std::string>>& w) {
  static std::mutex mu;
  static std::deque<std::string> store;
  static std::vector<std::unique_ptr<const Table>> old;
  std::lock_guard<std::mutex> g(mu);
  const Table* t = table.load();
  std::unique_ptr<Table> n;
  for (auto& [nb, en] : w) {
    if (n ? n->count(nb) : t && t->count(nb)) continue;
    if (!n) n = t ? std::make_unique<Table>(*t) : std::make_unique<Table>();
    const std::string& k = store.emplace_back(nb);
    n->emplace(k, store.emplace_back(en).c_str());
  }
  if (!n) return;
  table.store(n.get(), std::memory_order_release);
  old.push_back(std::move(n));
}
const char* find(std::string_view n) noexcept { const Table* t = table.load(std::memory_order_acquire); if (!t) return nullptr; auto it = t->find(n); return it == t->end() ? nullptr : it->second; }

std::string comments(const std::string& s, bool always) {
  if (!en && !always) return s;
  std::string o;
  for (size_t i = 0; i < s.size();) {
    size_t a = s.find('(', i), b = a == std::string::npos ? a : s.find(')', a);
    if (b == std::string::npos) { o += s.substr(i); break; }
    const char* e = find(std::string_view(s).substr(a, b - a + 1));
    o += s.substr(i, a - i) + (e ? std::string(e) : s.substr(a, b - a + 1));
    i = b + 1;
  }
  return o;
}
}  // namespace i18n
