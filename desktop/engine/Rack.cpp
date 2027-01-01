#include "Rack.h"
#include "Mix.h"
#include "instruments/Drums.h"

#include <algorithm>

namespace daw {

using audio::QUANTUM;

void Stereo::add (const Stereo& x, int n) {
  if (x.silent) return;
  if (silent) { std::copy_n (x.l.data(), n, l.data()); std::copy_n (x.r.data(), n, r.data()); silent = false; return; }
  mix::add (l.data(), x.l.data(), n);
  mix::add (r.data(), x.r.data(), n);
}

Rack::Rack (const Project& p, int channel, double rate, int64_t held, const fx::Clock& c, const Waits& waits, const inst::Files& files)
  : ctx (rate), hand (ctx), clock (c), main (ctx.make<audio::Inlet>()), input (ctx.make<audio::Gain>()), tap (ctx.make<audio::Gain>()) {
  const auto* strip = channel < 0 ? nullptr : &p.channels[(size_t) channel];
  const Chain& chain = strip ? *strip : p.master;
  hand.songTime = [this] (double t) -> std::optional<double> {
    if (passes.empty()) return {};
    const auto* at = &passes.front();
    for (const auto& x : passes) if ((double) x.clock / ctx.rate <= t + 1e-6) at = &x;
    return (double) at->song / ctx.rate + t - (double) at->clock / ctx.rate;
  };

  /* What moves in each effect. */
  std::map<std::string, std::vector<Line>> moving;
  for (const auto& m : chain.motions) if (m.id.starts_with ("fx.")) for (const auto& e : chain.effects) {
    const auto group = "fx." + e.id;
    if (! m.id.starts_with (group + ".")) continue;
    const auto key = m.id.substr (group.size() + 1);
    if (const auto s = settingOf (e, key)) if (auto l = lineOf (m, group, key, *s, e.type)) moving[group].push_back (std::move (*l));
  }

  if (strip) own = Glass::of (Glass::instrument (strip->id));
  input.sides (2);
  main.connect (input);
  if (strip && strip->kind == Channel::Kind::track && ! strip->frozen && ! strip->notes.empty()) {
    type = strip->type;
    blocks = strip->notes;
    notes = hits (blocks);
    const auto begins = "snd." + type + ".";
    std::vector<Line> mine;
    for (const auto& m : chain.motions) if (m.id.starts_with (begins)) {
      const auto key = m.id.substr (begins.size());
      if (const auto s = inst::settingOf (type, strip->source, key))
        if (auto l = lineOf (m, begins + std::string (inst::groupOf (type, key)), key, *s, type == "drums" ? "synth" : type)) mine.push_back (std::move (*l));
    }
    if (! notes.empty()) player = inst::make (hand, type, inst::steady (type, strip->source, mine), clock, files);
    if (player) {
      player->output.connect (input);
      if (auto* drums = dynamic_cast<inst::Drums*> (player.get())) for (const auto& w : strip->ways) ways.push_back (drums->way (w.pad, w.pre));
      moving["snd"] = std::move (mine);
    }
  }
  audio::Node* last = &input;
  if (held > 0) { auto& hold = ctx.make<audio::DelayLine> (1.); hold.sides (2); hold.time.set ((double) held / rate); last = &last->connect (hold); }
  auto& feed = ctx.make<audio::Gain>();
  feed.sides (2);
  last = &last->connect (feed);
  for (size_t i = 0; i < chain.effects.size(); i++) {
    const auto& mine = moving["fx." + chain.effects[i].id];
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
    parts.push_back ({ chain.effects[i] });
    ctx.zone = &parts.back().zone;
    auto e = fx::make (hand, saved, clock, std::move (moved), std::move (walks));
    ctx.zone = nullptr;
    if (! e) { parts.pop_back(); continue; } // from a newer version
    e->listen ([&] (const std::string& id) -> audio::Node* {
      const int k = p.find (id);
      if (k < 0 || k == channel) return nullptr;
      auto ear = std::ranges::find (ears, id, &Ear::id);
      if (ear == ears.end()) { ears.push_back ({ id, &ctx.make<audio::Inlet>() }); ear = ears.end() - 1; }
      const auto wait = waits (i, id);
      if (wait <= 0) return ear->inlet;
      auto& late = ctx.make<audio::DelayLine> (1.);
      late.sides (2); late.time.set ((double) wait / rate);
      return &ear->inlet->connect (late);
    });
    last->connect (e->input);
    last = &e->output;
    const auto& schema = Schema::effect (saved.type);
    const int mix = schema.find ("mix");
    adding.push_back (mix >= 0 && schema.all[(size_t) mix].standard.number < 1);
    names.push_back (Glass::of (e->id));
    effects.push_back (std::move (e));
  }
  last->connect (tap);
  for (auto& [_, list] : moving) for (auto& l : list) lines.push_back (std::move (l));

  idle = ! player && std::ranges::none_of (effects, [] (auto& e) { return e->engaged(); });
  if (strip) {
    mono = ! strip->strip.stereo;
    wide = widens();
    if (wide) input.sides (1);
    if (strip->kind != Channel::Kind::bus) return;
    aux = &ctx.make<audio::Inlet>(); gate = &ctx.make<audio::Gain>();
    gate->gain.aimed = 1;
    aux->connect (*gate).connect (input);
    fx = strip->fx;
    sense();
  }
}

bool Rack::widens() const { return mono && std::ranges::any_of (effects, [] (auto& e) { return e->widens(); }); }
bool Rack::turn (const Effect& to, int64_t frame) {
  for (size_t i = 0; i < effects.size(); i++) if (effects[i]->id == to.id) {
    auto& e = *effects[i];
    auto& part = parts[i];
    auto& was = part.saved;
    if (was.on == to.on && was.key == to.key && was.data == to.data) return true;
    if (was.type != to.type || ! e.still() || was.keys() != to.keys() || was.latency (ctx.rate) != to.latency (ctx.rate)) return false;
    was = to;
    hand.hurry ((double) frame / ctx.rate);
    if (part.zone.last > frame) hand.hurry (0, &part.zone);
    ctx.rush (part.zone, frame, [&] { e.turn (to); });
    ctx.rush (doors, frame, [&] { sense(); });
    return widens() == wide;
  }
  return false;
}

fx::Effect* Rack::effect (std::string_view group) { for (auto& e : effects) if (group.substr (3) == e->id) return e.get(); return nullptr; }

/* An echo, a reverb or a chorus counts for more than what only shapes the sound. */
bool Rack::works() const {
  bool some = false, any = false, used = false;
  for (size_t i = 0; i < effects.size(); i++) { any = any || effects[i]->on; if (adding[i]) { some = true; used = used || effects[i]->used(); } }
  return some ? used : any;
}
void Rack::sense() {
  if (! fx || shut == ! works()) return;
  shut = ! shut;
  hand.aim (gate->gain, shut ? 0 : 1, .01);
}
void Rack::move (const Line& l, const Value& v) {
  now[l.id] = v;
  if (l.group.starts_with ("fx.")) { if (auto* e = effect (l.group)) e->move (l.key, v); }
  else if (player) player->move (l.key, v);
}
void Rack::apply (const Told& t) {
  if (t.group.starts_with ("fx.")) { if (auto* e = effect (t.group)) { e->apply(); e->settle(); } }
  else if (player) player->moved (std::string_view (t.group).substr (5 + type.size()), t.keys);
  sense();
}

/* Puts everything where it belongs at a time in the song: now, or at a time on the clock. */
void Rack::place (double t, std::optional<double> onClock) {
  std::vector<Told> groups;
  for (const auto& l : lines) {
    const auto v = l.at (t);
    if (const auto had = now.find (l.id); had != now.end() && had->second == v) continue;
    move (l, v);
    auto told = std::ranges::find (groups, l.group, &Told::group);
    if (told == groups.end()) told = groups.insert (groups.end(), { l.group, {} });
    told->keys.push_back (l.key);
  }
  if (onClock) { hand.ahead = *onClock; hand.before = *onClock - JUMP; }
  for (const auto& g : groups) apply (g);
  hand.ahead.reset();
}

/* On a whole sample, and a hair before it, as in Transport.when. */
double Rack::when (double t) const {
  const auto& pass = passes.back();
  return (whole (((double) pass.clock / ctx.rate + t - (double) pass.song / ctx.rate) * ctx.rate) - 1e-4) / ctx.rate;
}

void Rack::begin (double from) {
  entered = from;
  place (from, {});
  for (auto& e : effects) e->follow (clock); // at the speed that it has now
}

void Rack::enter (const Pass& pass) {
  const double pos = (double) pass.song / ctx.rate;
  if (! passes.empty()) { sent.clear(); entered = pos; place (pos, (double) pass.clock / ctx.rate); }
  passes.push_back (pass);
  if (passes.size() > 64) passes.erase (passes.begin(), passes.end() - 32); // long over
  // starting in the middle of a held note sounds what is left of it
  if (player) for (const auto& h : notes) { if (h.start >= pos) break; if (h.end > pos + .05 && ! player->struck ({ h.note->part })) on (h, pos); }
}

/* Plays a note from a time in the song on. */
void Rack::on (const Hit& h, double start) {
  inst::How how { h.note->part, &h.note->bend, &h.note->vol, start - h.start, {} };
  how.wheels = h.block->wheels (h.note->t + how.into, h.end - start);
  const auto slot = player->slot (h.note->note, how);
  if (const auto clash = std::ranges::find (offs, slot, &Off::slot); clash != offs.end()) offs.erase (clash); // the instrument ends the earlier note by itself
  player->on (h.note->note, h.note->vel, when (start), how);
  offs.push_back ({ h.end, h.note->note, std::move (how), slot });
}
/* Lets go of what ends until a time in the song. */
void Rack::sendOffs (double t) {
  std::vector<Off> due;
  std::erase_if (offs, [&] (Off& o) { if (o.at > t) return false; due.push_back (std::move (o)); return true; });
  std::ranges::stable_sort (due, {}, &Off::at);
  for (const auto& o : due) player->off (o.note, when (o.at), o.how);
}

void Rack::plan (double from, double to) {
  const auto steps = changes (lines, from, to);
  size_t i = 0;
  const auto until = [&] (double t) {
    for (; i < steps.size() && steps[i].time <= t; i++) {
      const auto& c = steps[i];
      if (player) sendOffs (c.time);
      const auto last = sent.find (c.group);
      const double ahead = when (c.time), before = std::min (ahead, when (std::max ({ last == sent.end() ? -FOREVER : last->second, c.time - c.near, entered })));
      hand.ahead = ahead; hand.before = before;
      Told told { c.group, {} };
      for (const auto& [line, v] : c.moves) { move (*line, v); told.keys.push_back (line->key); }
      apply (told);
      hand.ahead.reset();
      sent[c.group] = c.time;
    }
    if (player) sendOffs (t);
  };
  if (player) for (auto h = std::ranges::lower_bound (notes, from, {}, &Hit::start); h != notes.end() && h->start < to; ++h) { until (h->start); on (*h, h->start); } // a note that begins with a change has it already
  until (to);
}
void Rack::leave (double at) {
  if (! player) return;
  for (auto& o : offs) o.at = std::min (o.at, at);
  sendOffs (at);
}

void Rack::advance (int64_t frame) {
  hand.run ((double) frame / ctx.rate + 1e-6);
  ctx.setNow (frame);
  if (player) player->sweep();
}

void Rack::run (Stereo& sound, const Stereo* from, const Stereo* const* heard, Stereo* const* apart, int n, Glass* glass) noexcept {
  /* A quantum of nothing but zeros is silence, however long the block around it is. */
  const auto give = [] (audio::Inlet& to, const Stereo* x, int at) {
    auto& bus = to.bus();
    const auto none = [at] (const std::vector<float>& s) { return std::all_of (s.begin() + at, s.begin() + at + QUANTUM, [] (float v) { return v == 0; }); };
    if (! x || x->silent || (none (x->l) && none (x->r))) { bus.zero(); return; }
    std::copy_n (x->l.data() + at, QUANTUM, bus.side (0)); std::copy_n (x->r.data() + at, QUANTUM, bus.side (1));
    bus.silent = false;
  };
  /* The other way round. What was silent so far is filled up with zeros. */
  const auto take = [] (Stereo& to, const audio::Bus& bus, int at) {
    if (bus.silent && to.silent) return;
    if (to.silent) { std::fill_n (to.l.data(), at, 0.f); std::fill_n (to.r.data(), at, 0.f); to.silent = false; }
    if (bus.silent) { std::fill_n (to.l.data() + at, QUANTUM, 0.f); std::fill_n (to.r.data() + at, QUANTUM, 0.f); return; }
    std::copy_n (bus.side (0), QUANTUM, to.l.data() + at); std::copy_n (bus.side (bus.count > 1 ? 1 : 0), QUANTUM, to.r.data() + at);
  };
  fx::Effect* seen = nullptr;
  if (glass) for (size_t i = 0; i < effects.size(); i++) if (glass->sees (names[i])) seen = effects[i].get();
  const bool played = glass && glass->sees (own);
  bool silent = true;
  for (size_t i = 0; i < ways.size(); i++) apart[i]->silent = true;
  for (int at = 0; at < n; at += QUANTUM) {
    ctx.begin();
    give (main, &sound, at);
    if (aux) give (*aux, from, at);
    for (size_t i = 0; i < ears.size(); i++) give (*ears[i].inlet, heard[i], at);
    const auto& out = tap.pull();
    if (out.silent) { std::fill_n (sound.l.data() + at, QUANTUM, 0.f); std::fill_n (sound.r.data() + at, QUANTUM, 0.f); }
    else { silent = false; std::copy_n (out.side (0), QUANTUM, sound.l.data() + at); std::copy_n (out.side (out.count > 1 ? 1 : 0), QUANTUM, sound.r.data() + at); }
    for (size_t i = 0; i < ways.size(); i++) if (ways[i]) take (*apart[i], ways[i]->pull(), at);
    if (seen) {
      Glass::Now told;
      seen->show (told);
      const auto &a = seen->input.pull(), &b = seen->output.pull();
      const auto side = [] (const audio::Bus& x, int i) { return x.silent ? nullptr : x.side (std::min (i, x.count - 1)); };
      glass->add (side (a, 0), side (a, 1), side (b, 0), side (b, 1), told);
    }
    if (played) {
      Glass::Now told;
      if (player) player->show (told); else told.values[0] = -1;
      const auto& a = input.pull();
      const float *const l = a.silent ? nullptr : a.side (0), *const r = a.silent ? nullptr : a.side (a.count > 1 ? 1 : 0);
      glass->add (l, r, l, r, told);
    }
    if (glass && at + QUANTUM >= n && glass->ears.curious()) for (size_t i = 0; i < effects.size(); i++) if (auto* to = glass->ears.asks (names[i])) {
      Glass::Now told;
      effects[i]->show (told);
      for (size_t k = 0; k < to->values.size(); k++) to->values[k].store (told.values[k], std::memory_order_relaxed);
    }
    ctx.end();
  }
  sound.silent = silent;
}

} // namespace daw
