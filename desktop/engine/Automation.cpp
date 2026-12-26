#include "Automation.h"

#include <algorithm>
#include <functional>
#include <limits>
#include <map>

namespace daw {

namespace {
  struct Line { const Lane* lane; const Knob* knob; };
  struct Step { double time; std::vector<std::pair<size_t, double>> moves; }; // which line, and its new value

  /* Every change of some lanes from a time in the song on, in order: Automation.steps. */
  std::vector<Step> steps (const std::vector<Line>& lines, double from, double until) {
    std::map<int64_t, Step> all;
    const double first = from - 1e-9;
    for (size_t n = 0; n < lines.size(); n++) {
      const auto& [lane, knob] = lines[n];
      const auto& p = lane->points;
      const auto add = [&] (double t, double v) {
        auto& s = all.try_emplace ((int64_t) whole (t * 1e6), Step { t, {} }).first->second;
        const auto had = std::find_if (s.moves.begin(), s.moves.end(), [&] (auto& m) { return m.first == n; });
        if (had != s.moves.end()) had->second = v; else s.moves.push_back ({ n, v });
      };
      size_t i = 0;
      while (i + 1 < p.size() && p[i + 1].time <= from + 1e-9) i++;
      for (; i < p.size(); i++) {
        const auto [t, v] = p[i];
        const auto* next = i + 1 < p.size() ? &p[i + 1] : nullptr;
        if (t >= first && ! (next && next->time == t)) add (t, v);
        if (! next) continue;
        if (next->value != v && next->time > t)
          for (double k = std::max (std::floor (t / GRID + 1e-6) + 1, std::ceil (first / GRID)); k * GRID < next->time - 1e-6; k++) add (k * GRID, valueAt (*lane, *knob, k * GRID));
        const double soon = next->time - JUMP; // stay on the old way until just before a jump
        if (i + 2 < p.size() && p[i + 2].time == next->time && soon > t && soon >= first) add (soon, valueAt (*lane, *knob, soon));
      }
    }
    std::vector<Step> out;
    for (auto& [_, s] : all) if (s.time < until - 1e-9) out.push_back (std::move (s));
    std::stable_sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.time < b.time; });
    return out;
  }

  /* Follows the steps, and has every gain go to its new value: Automation.send and DAW.aim. `write` sets a line's value, and `gains`
     gives all that comes of the values then. */
  void follow (const std::vector<Line>& lines, double rate, double from, double until, const std::function<void (size_t, double)>& write, const std::function<std::vector<double>()>& gains, const std::vector<Curve*>& curves) {
    for (size_t i = 0; i < lines.size(); i++) write (i, valueAt (*lines[i].lane, *lines[i].knob, from));
    struct Aim { double value, reached = -std::numeric_limits<double>::infinity(); };
    std::vector<Aim> aims;
    for (double v : gains()) aims.push_back ({ v });
    for (size_t i = 0; i < curves.size(); i++) *curves[i] = Curve (aims[i].value);
    const auto when = [=] (double t) { return (double) frameOf (t, rate, from) - 1e-4; };
    double sent = -std::numeric_limits<double>::infinity();
    for (const auto& s : steps (lines, from, until)) {
      const double ahead = when (s.time), before = std::min (ahead, when (std::max ({ sent, s.time - GRID, from })));
      for (const auto& [line, v] : s.moves) write (line, v);
      const auto now = gains();
      for (size_t i = 0; i < curves.size(); i++) {
        auto& a = aims[i];
        if (a.value == now[i]) continue;
        if (a.reached != before) curves[i]->add (before, a.value);
        curves[i]->add (ahead, now[i]);
        a = { now[i], ahead };
      }
      sent = s.time;
    }
  }
}

Moves movesOf (const Channel& c, double rate, double from, double until, bool wide) {
  Moves m;
  Strip strip = c.strip;
  std::vector<double> sends;
  for (const auto& s : c.sends) sends.push_back (s.level);
  m.sends.resize (sends.size());
  std::vector<double> ways;
  for (const auto& w : c.ways) {
    /* What moves in the drum machine stands still while it is frozen. */
    const auto first = [&] (const std::string& id, double other) { const auto* l = c.frozen ? c.lane ("snd.drums." + w.pad + id) : nullptr; return l ? l->points.front().value : other; };
    ways.push_back (first (".send." + w.to, w.level));
    m.volumes.push_back (gainOf (first (".volume", w.volume)));
  }
  m.ways.resize (ways.size());

  std::vector<Line> lines, level;
  std::vector<double*> places;
  for (const auto& l : c.lanes) {
    double* place = nullptr;
    const Knob* knob = &Knob::pan;
    if (l.id == "volume") { place = &strip.volume; knob = &Knob::volume; }
    else if (l.id == "pan") place = &strip.pan;
    else if (l.id == "left") place = &strip.left;
    else if (l.id == "right") place = &strip.right;
    else if (l.id == "trimL") { place = &strip.trimL; knob = &Knob::trim; }
    else if (l.id == "trimR") { place = &strip.trimR; knob = &Knob::trim; }
    else if (l.id == "snd.audio.level") { level.push_back ({ &l, &Knob::level }); continue; }
    else { knob = &Knob::volume; for (size_t i = 0; i < sends.size(); i++) if (l.id == "send." + c.sends[i].to) place = &sends[i];
      if (! c.frozen) for (size_t i = 0; i < ways.size(); i++) if (! c.ways[i].main && l.id == "snd.drums." + c.ways[i].pad + ".send." + c.ways[i].to) place = &ways[i];
    }
    if (place) { lines.push_back ({ &l, knob }); places.push_back (place); }
  }
  std::vector<Curve*> curves { &m.ll, &m.rl, &m.lr, &m.rr, &m.fader };
  for (auto& s : m.sends) curves.push_back (&s);
  for (auto& w : m.ways) curves.push_back (&w);
  follow (lines, rate, from, until,
    [&] (size_t i, double v) { *places[i] = v <= OFF && lines[i].knob == &Knob::trim ? -200 : v; }, // all the way down is off
    [&] { const auto x = (wide ? strip.widened() : strip).matrix(); std::vector<double> out { x.ll, x.rl, x.lr, x.rr, gainOf (strip.volume) }; for (double s : sends) out.push_back (gainOf (s));
          for (size_t i = 0; i < ways.size(); i++) out.push_back (c.ways[i].main ? 1 : gainOf (ways[i]) * (c.ways[i].pre ? 1 : gainOf (strip.volume)));
          return out; }, curves);

  double loud = c.level;
  if (! level.empty() && (c.type != "audio" || c.frozen)) { loud = level.back().lane->points.front().value; level.clear(); } // what it moves is not in use
  follow (level, rate, from, until, [&] (size_t, double v) { loud = v; }, [&] { return std::vector { loud }; }, { &m.level });
  return m;
}

Curve volumeOf (const Chain& master, double volume, double rate, double from, double until) {
  Curve out (volume);
  const auto* lane = master.lane ("volume");
  if (! lane) return out;
  double dB = 0;
  follow ({ { lane, &Knob::volume } }, rate, from, until, [&] (size_t, double v) { dB = v; }, [&] { return std::vector { gainOf (dB) }; }, { &out });
  return out;
}

} // namespace daw
