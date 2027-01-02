#include "Kit.h"

#include <algorithm>
#include <numbers>

namespace daw {

std::map<std::string, std::vector<Line>> movesIn (const Chain& c, const std::string& before) {
  std::map<std::string, std::vector<Line>> out;
  for (const auto& m : c.motions) if (m.id.starts_with ("fx.")) for (const auto& e : c.effects) if (knowsEffect (e.type)) {
    const auto group = "fx." + e.id;
    if (! m.id.starts_with (group + ".")) continue;
    const auto key = m.id.substr (group.size() + 1);
    if (const auto s = settingOf (e, key)) if (auto l = lineOf ({ before + m.id, m.points }, before + group, key, *s, e.type)) out[before + group].push_back (std::move (*l));
  }
  return out;
}

audio::Node& chainOf (Links& links, fx::Hand& hand, const Chain& chain, const std::map<std::string, std::vector<Line>>& moving, const std::string& before, const fx::Clock& clock, audio::Node& from, const Listen& ear) {
  static const std::vector<Line> none;
  auto* last = &from;
  for (size_t i = 0; i < chain.effects.size(); i++) {
    const auto group = before + "fx." + chain.effects[i].id;
    const auto it = moving.find (group);
    const auto& mine = it == moving.end() ? none : it->second;
    const auto saved = steady (chain.effects[i], mine);
    fx::Moved moved;
    fx::Walk walks;
    if (! mine.empty()) {
      moved.emplace();
      for (const auto& l : mine) moved->insert (l.key);
      std::vector<Line> pace;
      for (const auto key : fx::paceOf (saved.type)) for (const auto& l : mine) if (l.key == key) pace.push_back (l);
      if (! pace.empty()) {
        Settings base (Schema::effect (saved.type));
        if (const auto params = saved.data.find ("params"); params != saved.data.end()) base.read (*params);
        walks = [base, pace] (double until, const std::function<void (const Settings&, double)>& step) { walk (base, pace, until, step); };
      }
    }
    auto& link = links.emplace_back();
    link.saved = chain.effects[i]; link.group = group;
    hand.ctx.zone = &link.zone;
    link.effect = fx::make (hand, saved, clock, std::move (moved), std::move (walks));
    hand.ctx.zone = nullptr;
    if (! link.effect) { links.pop_back(); continue; } // from a newer version
    auto& e = *link.effect;
    e.listen ([&] (const std::string& id) { return ear (i, id); });
    last->connect (e.input);
    last = &e.output;
    const auto& schema = Schema::effect (saved.type);
    const int mix = schema.find ("mix");
    link.adding = mix >= 0 && schema.all[(size_t) mix].standard.number < 1;
    link.name = Glass::of (e.id);
  }
  return *last;
}

Kit::Kit (Links& links, fx::Hand& hand, inst::Drums& machine, const Channel& c, const fx::Clock& clock, std::map<std::string, std::vector<Line>>& moving, const std::function<Timing (size_t)>& timing,
          const std::function<audio::Node* (Kit&, size_t, size_t, const std::string&)>& ear, const std::function<bool (const std::string&)>& eared) {
  auto& ctx = hand.ctx;
  for (size_t i = 0; i < c.drums.size(); i++) { taps.push_back (&ctx.make<audio::Gain>()); taps.back()->sides (2); }
  const auto hold = [&] (audio::Node& from, int64_t samples, int sides) -> audio::Node& {
    if (samples <= 0) return from;
    auto& late = ctx.make<audio::DelayLine> (1.);
    late.sides (sides); late.time.set ((double) samples / ctx.rate);
    return from.connect (late);
  };
  for (size_t i = 0; i < c.drums.size(); i++) {
    const auto& d = c.drums[i];
    parts.push_back ({ links.size(), links.size(), false, false });
    auto& part = parts.back();
    auto* sound = machine.sound (d.pad);
    if (! sound) continue;
    part.mono = machine.mono (d.pad);
    if (eared (d.id)) machine.listen (d.pad);
    const auto time = timing (i);
    /* Without effects the sound of a drum does not come by here at all, and is exactly what it always was. */
    if (d.effects.empty()) { sound->connect (*taps[i]); if (time.wait > 0) machine.place (d.pad, hold (*sound, time.wait, part.mono ? 1 : 2)); continue; }
    auto& input = ctx.make<audio::Gain>();
    input.sides (2);
    sound->connect (input);
    const auto before = "snd.drums." + d.pad + ".";
    auto mine = movesIn (d, before);
    chainOf (links, hand, d, mine, before, clock, hold (input, time.held, 2), [&] (size_t n, const std::string& id) { return ear (*this, i, n, id); }).connect (*taps[i]);
    moving.merge (mine);
    part.to = links.size();
    part.wide = widens (links, part.from, part.to);
    /* A sound that is the same on both sides is put back into one before the pan, or the pan would treat it as stereo, which is louder. */
    auto& fold = ctx.make<audio::Gain> (part.mono && part.wide ? std::numbers::sqrt2 / 2 : 1.);
    fold.sides (part.mono && ! part.wide ? 1 : 2);
    taps[i]->connect (fold);
    machine.place (d.pad, hold (fold, time.wait, part.mono ? 1 : 2));
  }
}

bool Kit::widens (const Links& all, size_t from, size_t to) { for (size_t i = from; i < to; i++) if (all[i].effect->widens()) return true; return false; }
bool Kit::fits (const Links& all) const { return std::ranges::all_of (parts, [&] (const Part& p) { return ! p.mono || widens (all, p.from, p.to) == p.wide; }); }

} // namespace daw
