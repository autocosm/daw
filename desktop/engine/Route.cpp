#include "Graph.h"

#include <algorithm>
#include <functional>
#include <set>

namespace daw {

namespace {
  constexpr int MASTER = -1; // in place of the number of a channel

  /* Where the sound of a channel goes: where it plays, then its sends, and then the drums that go their own way. */
  std::vector<int> goes (const Project& p, int i, bool drums = true) {
    const auto& c = p.channels[(size_t) i];
    std::vector<int> out { p.find (c.to) }; // -1 where there is none, which is the master
    for (const auto& s : c.sends) out.push_back (p.find (s.to));
    if (drums) for (const auto& w : c.ways) out.push_back (p.find (w.to));
    return out;
  }
}

Route::Route (const Project& p, double rate) {
  const int n = (int) p.channels.size();
  /* Single drums are strips as well, with the numbers after those of the channels. */
  std::vector<std::pair<int, int>> drums;
  std::vector<int> begin;
  for (int i = 0; i < n; i++) { begin.push_back (n + (int) drums.size()); for (size_t d = 0; d < p.channels[(size_t) i].drums.size(); d++) drums.emplace_back (i, (int) d); }
  const auto place = [&] (const std::string& id) { const auto at = p.place (id); return at.channel < 0 ? -2 : at.drum < 0 ? at.channel : begin[(size_t) at.channel] + at.drum; };
  const auto drum = [&] (int c) -> const Drum& { const auto [i, d] = drums[(size_t) (c - n)]; return p.channels[(size_t) i].drums[(size_t) d]; };

  std::vector<std::vector<int>> next, ways; // `ways`: with the drums that go their own way, which nothing but their own effects holds up
  for (int i = 0; i < n; i++) { next.push_back (goes (p, i, false)); ways.push_back (goes (p, i)); }
  for (const auto& [i, d] : drums) { // a drum goes into its machine, or to buses
    const auto& c = p.channels[(size_t) i];
    const auto& pad = c.drums[(size_t) d].pad;
    auto& to = ways.emplace_back();
    if (std::ranges::find (c.away, pad) == c.away.end()) to.push_back (i);
    for (const auto& w : c.ways) if (w.pad == pad) to.push_back (p.find (w.to));
  }
  const auto chain = [&] (int c) -> const Chain& { return c == MASTER ? p.master : c < n ? static_cast<const Chain&> (p.channels[(size_t) c]) : drum (c); };
  const auto effects = [&] (int c) { int64_t sum = 0; for (const auto& e : chain (c).effects) sum += e.latency (rate); return sum; };
  const std::function<bool (int, int)> reaches = [&] (int from, int to) { return std::ranges::any_of (ways[(size_t) from], [&] (int x) { return x == to || (x != MASTER && reaches (x, to)); }); };

  std::map<int, int64_t> into, holds, lags;
  std::function<int64_t (int)> through;
  /* What the effects on single drums take. The drums without any wait for it, so that they all stay together. */
  const std::function<int64_t (int)> lag = [&] (int c) {
    if (! lags.contains (c)) {
      int64_t most = lags[c] = 0;
      for (size_t d = 0; d < p.channels[(size_t) c].drums.size(); d++) most = std::max (most, through (begin[(size_t) c] + (int) d));
      lags[c] = most;
    }
    return lags[c];
  };
  /* When sound arrives at a bus, or at the master. */
  const std::function<int64_t (int)> late = [&] (int c) {
    if (! into.contains (c)) {
      int64_t most = into[c] = 0;
      for (int s = 0; s < n; s++) {
        if (std::ranges::count (next[(size_t) s], c)) most = std::max (most, through (s));
        if (std::ranges::any_of (p.channels[(size_t) s].ways, [&] (auto& w) { return p.find (w.to) == c; })) most = std::max (most, lag (s));
      }
      into[c] = most;
    }
    return into[c];
  };
  const auto start = [&] (int c) { return c >= n ? 0 : c == MASTER || p.channels[(size_t) c].kind == Channel::Kind::bus ? late (c) : lag (c); };
  /* An effect that reacts to a track must hear it in time. When that one is later, this one waits for it. Not if they wait for each
     other: the zero that is there first ends the round. */
  const std::function<int64_t (int)> held = [&] (int c) {
    if (holds.contains (c)) return holds[c];
    holds[c] = 0;
    int64_t at = start (c), need = 0;
    for (const auto& e : chain (c).effects) {
      at += e.latency (rate);
      for (const auto& id : e.heeds()) if (const int k = place (id); k >= 0 && k != c && (c == MASTER || ! reaches (c, k))) need = std::max (need, through (k) - at + e.sooner (rate));
    }
    return holds[c] = need;
  };
  through = [&] (int c) { return start (c) + held (c) + effects (c); };

  /* An effect hears another track in time with what comes out of it, or sooner. */
  const auto waits = [&] (int c) {
    std::vector<Timing::Waits> all;
    int64_t at = start (c) + held (c);
    for (const auto& e : chain (c).effects) {
      at += e.latency (rate);
      auto& mine = all.emplace_back();
      for (const auto& id : e.keys()) if (const int k = place (id); k >= 0 && k != c) mine[id] = std::max<int64_t> (0, at - e.sooner (rate) - through (k));
    }
    return all;
  };

  for (int i = 0; i < n; i++) {
    Timing w;
    w.lag = lag (i);
    for (size_t d = 0; d < p.channels[(size_t) i].drums.size(); d++) {
      const int k = begin[(size_t) i] + (int) d;
      w.drums.push_back ({ { held (k), std::max<int64_t> (0, w.lag - through (k)) }, waits (k) });
    }
    w.waits = waits (i);
    w.held = held (i); w.latency = effects (i);
    w.arrive = late (next[(size_t) i][0]);
    w.align = std::max<int64_t> (0, w.arrive - through (i));
    for (size_t s = 1; s < next[(size_t) i].size(); s++) w.sends.push_back (std::max<int64_t> (0, late (next[(size_t) i][s]) - through (i)));
    for (const auto& d : p.channels[(size_t) i].ways) w.ways.push_back (std::max<int64_t> (0, late (p.find (d.to)) - w.lag));
    channels.push_back (std::move (w));
  }
  latency = through (MASTER);
  master.waits = waits (MASTER); master.held = held (MASTER); master.latency = effects (MASTER);
}

Gates::Gates (const Project& p) {
  const int n = (int) p.channels.size();
  std::vector<std::vector<int>> next;
  for (int i = 0; i < n; i++) next.push_back (goes (p, i));
  const auto strip = [&] (int i) -> const Strip& { return p.channels[(size_t) i].strip; };
  const bool any = std::ranges::any_of (p.channels, [] (auto& c) { return c.strip.solo; });
  const auto some = [n] (auto fn) { for (int i = 0; i < n; i++) if (fn (i)) return true; return false; };

  /* When anything is soloed, a channel lets its sound go on where that needs a way open from one end to the other: through the buses that
     a soloed track plays into, and on every way to a soloed bus. Strip.opens says more about it. */
  const std::function<bool (int)> inside = [&] (int s) { return some ([&] (int f) { return f != s && ((next[(size_t) f][0] == s && (strip (f).solo || inside (f))) || (strip (f).solo && std::ranges::any_of (p.channels[(size_t) f].ways, [&] (auto& w) { return w.main && p.find (w.to) == s; }))); }); };
  const std::function<bool (int)> fed = [&] (int s) { return some ([&] (int f) { return f != s && std::ranges::count (next[(size_t) f], s) && (strip (f).solo || fed (f)); }); };
  const std::function<bool (int)> ahead = [&] (int s) { return s != MASTER && (strip (s).solo || std::ranges::any_of (next[(size_t) s], ahead)); };
  const auto opens = [&] (int s, int to) {
    if (! any || strip (s).solo) return strip (s).solo || ! strip (s).mute;
    return inside (s) || (! strip (s).mute && (fed (s) || ahead (to)));
  };
  const std::function<bool (int)> audible = [&] (int s) { return std::ranges::any_of (next[(size_t) s], [&] (int to) { return opens (s, to) && (to == MASTER || audible (to)); }); };

  for (int i = 0; i < n; i++) {
    Gate g { opens (i, next[(size_t) i][0]), audible (i), {}, {} };
    const auto many = p.channels[(size_t) i].sends.size();
    for (size_t s = 1; s < next[(size_t) i].size(); s++) (s <= many ? g.sends : g.ways).push_back (opens (i, next[(size_t) i][s]));
    channels.push_back (std::move (g));
  }
}

} // namespace daw
