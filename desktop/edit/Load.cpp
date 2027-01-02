#include "Load.h"

#include <algorithm>
#include <array>

namespace daw::edit {

namespace {
  constexpr double FULL = .85, // of the time that there is: more than this hardly ever plays without dropouts
                   BUSY = .6,  // from here on the song itself is the likely reason
                   ONE = 1,    // seconds in which everything that goes wrong is one dropout
                   CALM = 30,  // seconds,
                   LATELY = 5; // and those that the longest piece is taken from
}

void Workload::look (double now, bool playing, const Counts& c, double load, double most) {
  if (playing && ! played && ! recent (now, CALM)) drops.clear();
  if (playing && played) {
    share = load;
    longest.emplace_back (now, most);
    while (now - longest.front().first > LATELY) longest.pop_front();
    const bool disk = c.late > seen.late, slow = c.slow > seen.slow;
    if (disk || slow || c.lost > seen.lost) {
      const auto why = disk ? Why::disk : load > BUSY ? Why::processor : Why::other;
      if (drops.empty() || now - drops.back().at > ONE) drops.push_back ({ now, why });
      else if (why < drops.back().why) drops.back().why = why; // of one that goes on, the clearest reason
      if (drops.size() > 1000) drops.pop_front();
    }
  }
  played = playing; seen = c;
}
void Workload::worked (const std::string& strip, double work, double time) {
  if (time <= 0) return;
  const auto [x, fresh] = cost.try_emplace (strip, work / time);
  if (! fresh) x->second += (work / time - x->second) * .4;
}
void Workload::clear() { drops.clear(); cost.clear(); longest.clear(); share = 0; }
double Workload::busiest() const { double x = share; for (const auto& [_, most] : longest) x = std::max (x, most); return x; }
int Workload::recent (double now, double seconds) const { return (int) std::ranges::count_if (drops, [&] (const auto& d) { return d.at > now - seconds; }); }

std::string Workload::reason() const {
  if (drops.empty()) return share > FULL ? "That is too much to play without gaps in the sound." : "No dropouts so far.";
  std::array<int, 3> many {};
  for (const auto& d : drops) many[(size_t) d.why]++;
  const auto most = std::ranges::max_element (many) - many.begin();
  const auto n = drops.size();
  const std::array<const char*, 3> why { "because the disk was too slow.", "because the processor was too busy.", "most likely because something else kept this computer busy." };
  return "The sound dropped out " + (n == 1 ? std::string ("once") : std::to_string (n) + " times") + (n > 1 && many[(size_t) most] < (int) n ? ", mostly " : ", ") + (most == 2 && n > 1 && many[2] < (int) n ? "because something else kept this computer busy." : why[(size_t) most]) + (most > 0 ? " A larger buffer for the sound card can help." : "");
}

} // namespace daw::edit
