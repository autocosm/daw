#include "Still.h"
#include "Lanes.h"
#include "instruments/Instrument.h"

namespace daw {

namespace {
  Chain still (const Chain& c, double t) {
    Chain x;
    x.id = c.id; x.name = c.name; x.effects = c.effects;
    for (const auto& l : c.lanes) if (! l.points.empty()) {
      const auto& knob = l.id == "pan" || l.id == "left" || l.id == "right" ? Knob::pan : l.id == "trimL" || l.id == "trimR" ? Knob::trim : l.id == "snd.audio.level" ? Knob::level : Knob::volume;
      x.lanes.push_back ({ l.id, { { 0, valueAt (l, knob, t) } } });
    }
    return x;
  }
  /* The line with nothing but its value at a time. */
  Line at (Line l, double t) { auto v = l.at (t); l.points = { { 0, std::move (v) } }; return l; }
  Motion motionOf (const Line& l) { const auto& v = l.points.front().second; return { l.id, Json::array ({ Json::array ({ 0, l.setting.choices.empty() ? Json (v.number) : Json (v.text) }) }) }; }

  void effects (Chain& x, const Chain& c, double t) {
    for (const auto& m : c.motions) for (const auto& e : c.effects) {
      const auto group = "fx." + e.id;
      if (! m.id.starts_with (group + ".")) continue;
      const auto key = m.id.substr (group.size() + 1);
      if (const auto s = settingOf (e, key)) if (auto l = lineOf (m, group, key, *s, e.type)) x.motions.push_back (motionOf (at (std::move (*l), t)));
    }
  }
}

Project still (const Project& p, double t) {
  Project x;
  x.name = p.name; x.volume = p.volume; x.bpm = p.bpm; x.meter = p.meter;
  x.master = still (p.master, t);
  effects (x.master, p.master, t);
  for (const auto& c : p.channels) {
    Channel y;
    static_cast<Chain&> (y) = still (static_cast<const Chain&> (c), t);
    effects (y, c, t);
    y.kind = c.kind; y.to = c.to; y.color = c.color; y.type = c.type; y.strip = c.strip; y.sends = c.sends; y.ways = c.ways; y.away = c.away; y.fx = c.fx; y.level = c.level;
    for (const auto& d : c.drums) { Drum e; static_cast<Chain&> (e) = still (static_cast<const Chain&> (d), t); effects (e, d, t); e.pad = d.pad; y.drums.push_back (std::move (e)); }
    std::vector<Line> mine;
    const auto begins = "snd." + c.type + ".";
    for (const auto& m : c.motions) if (m.id.starts_with (begins)) {
      const auto key = m.id.substr (begins.size());
      if (const auto s = inst::settingOf (c.type, c.source, key)) if (auto l = lineOf (m, begins, key, *s, c.type)) mine.push_back (at (std::move (*l), t));
    }
    y.source = mine.empty() ? c.source : inst::steady (c.type, c.source, mine);
    x.channels.push_back (std::move (y));
  }
  return x;
}

bool moves (const Project& p) {
  const auto some = [] (const Chain& c) { return ! c.lanes.empty() || ! c.motions.empty(); };
  return some (p.master) || std::ranges::any_of (p.channels, [&] (const Channel& c) { return some (c) || std::ranges::any_of (c.drums, some); });
}

} // namespace daw
