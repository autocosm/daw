#include "Instrument.h"

#include <algorithm>

namespace daw::inst {

void trace (Param& p, const Bend& curve, double t) {
  p.setAt (curve[0].second, t);
  for (size_t i = 1; i < curve.size(); i++) {
    const auto [at, v] = curve[i];
    if (at - curve[i - 1].first < 1e-6) p.setAt (v, t + at); else p.lineTo (v, t + at);
  }
}

Instrument::Instrument (Hand& h, const Schema& s) : hand (h), ctx (h.ctx), output (h.ctx.make<Gain>()), p (s) { if (! s.presets.empty()) p.read (s.presets[0].second); }

void Instrument::load (const Json& d) {
  if (const auto it = d.find ("params"); d.is_object() && it != d.end()) p.take (*it);
  apply();
}

void Instrument::apply (std::string_view id) { if (id.empty() || id == "level") aim (output.gain, p["level"]); }

void Instrument::moved (std::string_view, const std::vector<std::string>& changed) {
  static const std::set<std::string, std::less<>> special { "level", "drive", "reverbSize", "shape", "mono", "start", "end" }; // `apply` does something more for these
  const std::string* other = nullptr;
  for (const auto& k : changed) if (special.contains (k)) apply (k); else if (! other) other = &k;
  if (other) apply (*other);
}

VoicePtr Instrument::held (const std::string& at) const { for (const auto& v : keys) if (v->slot == at) return v; return nullptr; }

void Instrument::on (int note, double velocity, double t, const How& how) {
  off (note, t, how);
  const auto v = start (note, velocity, t, how);
  if (! v) return;
  v->slot = slot (note, how); v->note = note; v->strength = velocity;
  lean (*v, t, how.wheels);
  track (v, t);
  keys.push_back (v);
}
void Instrument::off (int note, double t, const How& how) {
  const auto v = held (slot (note, how));
  if (! v) return;
  std::erase (keys, v);
  v->release (t);
  tell (*v);
}
void Instrument::track (const VoicePtr& v, double t) {
  v->mark = count++;
  tell (*v);
  begun[v->mark % begun.size()].from.store (1 + (int64_t) std::llround (t * ctx.rate), std::memory_order_relaxed);
  voices.push_back (v);
  while (voices.size() > most) {
    const auto oldest = voices.front();
    oldest->kill (ctx.now());
    tell (*oldest);
    std::erase (keys, oldest);
    voices.pop_front();
    dying.push_back (oldest);
  }
}
void Instrument::panic() {
  for (auto& v : voices) { v->kill (hand.now()); tell (*v); }
  dying.splice (dying.end(), voices);
  keys.clear();
}
void Instrument::tell (const Voice& v) {
  if (count - v.mark > begun.size()) return; // a newer one has its place
  auto& m = begun[v.mark % begun.size()];
  const double ends = v.over();
  m.what.store (v.note * 128 + std::clamp ((int) std::lround (v.strength), 1, 127), std::memory_order_relaxed);
  m.to.store (ends >= FOREVER / 2 ? std::numeric_limits<int64_t>::max() : (int64_t) std::llround (ends * ctx.rate), std::memory_order_relaxed);
}
void Instrument::show (Glass::Now& now) noexcept {
  const auto here = ctx.frame();
  constexpr size_t MOST = Glass::MANY - NOTES;
  std::array<std::pair<int64_t, int>, MOST> all {};
  int64_t last = -1;
  for (const auto& m : begun) {
    const auto at = m.from.load (std::memory_order_relaxed) - 1;
    if (at < 0 || at > here) continue;
    last = std::max (last, at);
    if (m.to.load (std::memory_order_relaxed) <= here) continue;
    std::pair<int64_t, int> x { at + 1, m.what.load (std::memory_order_relaxed) };
    for (auto& y : all) if (x.first > y.first) std::swap (x, y);
  }
  now.values[0] = last < 0 ? -1.f : (float) ((double) (here - last) / ctx.rate);
  for (size_t i = 0; i < MOST; i++) now.values[NOTES + i] = (float) all[i].second;
}
void Instrument::join (Glass::Now& a, const Glass::Now& b) noexcept {
  const bool first = b.values[0] >= 0 && (a.values[0] < 0 || b.values[0] < a.values[0]); // the newest note is of b
  std::array<float, Glass::MANY - NOTES> all {};
  size_t n = 0;
  for (const auto* x : { first ? &b : &a, first ? &a : &b }) for (size_t i = NOTES; i < x->values.size() && n < all.size(); i++) if (x->values[i] > 0) all[n++] = x->values[i];
  std::ranges::copy (all, a.values.begin() + NOTES);
  if (first) a.values[0] = b.values[0];
  if (b.ear[0] && (first || ! a.ear[0])) { a.ear[0] = b.ear[0]; a.values[1] = b.values[1]; }
}
void Instrument::sweep() {
  const double now = ctx.now() - .02;
  for (const auto& v : voices) tell (*v); // one that slides is another note now
  for (auto* list : { &voices, &dying }) for (auto it = list->begin(); it != list->end(); ) {
    if ((*it)->over() > now) { ++it; continue; }
    std::erase (keys, *it);
    (*it)->retire();
    it = list->erase (it);
  }
}

void Instrument::steer (bool mod, double v) {
  const double t = ctx.now();
  if (! mod) { bent = std::abs (v); for (auto& x : voices) x->bend (bent, t); }
  auto*& hand_ = hands[mod];
  if (! hand_) {
    if (v == 0) return;
    hand_ = &ctx.make<Constant> (0);
    hand_->start (t);
    for (auto& x : voices) lean (*x, t, {});
  }
  hand_->offset.toward (v, t, .006);
}

/* What was recorded of the wheels comes with each note. */
void Instrument::lean (Voice& v, double t, const Wheels& wheels) {
  if (v.pitches.empty()) return;
  double far = bent;
  for (const auto& [_, x] : wheels.bend) far = std::max (far, std::abs (x));
  v.bend (far, t);
  const Gather gather (ctx, v.blocks);
  for (int i = 0; i < 2; i++) {
    const bool mod = i == 1;
    const auto& curve = mod ? wheels.mod : wheels.bend;
    auto& mine = v.leans[i];
    auto* const had = mine.curve;
    if (curve.empty() && ! had && ! hands[i]) continue;
    if (! mine.into) {
      mine.into = mod && v.wheel ? v.wheel : &ctx.make<Gain>();
      if (! mod) { auto& cents = ctx.make<Gain> (100); mine.into->connect (cents); for (auto* p_ : v.pitches) cents.connect (*p_); }
      else if (! v.wheel) {
        auto& wave = ctx.make<Oscillator> (Periodic::Shape::sine, 5.4);
        auto &depth = ctx.make<Gain> (0), &cents = ctx.make<Gain> (50);
        mine.into->connect (cents).connect (depth.gain);
        wave.connect (depth);
        for (auto* p_ : v.pitches) depth.connect (*p_);
        wave.start (t);
      }
      if (hands[i]) hands[i]->connect (*mine.into);
    }
    if (had) { had->cancel (t); if (curve.empty()) had->toward (0, t, .006); }
    if (curve.empty()) continue;
    if (! had) {
      auto& c = ctx.make<Constant> (0);
      c.connect (*mine.into); c.start (t);
      mine.curve = &c.offset;
    }
    trace (*mine.curve, curve, t);
  }
}

namespace {
  /* Where a setting is kept, as an object and a name in it, or nullptr. */
  std::pair<Json*, std::string> spot (std::string_view type, Json& source, std::string_view key) {
    std::vector<std::string> way;
    for (size_t a = 0; ; ) { const auto b = key.find ('.', a); way.emplace_back (key.substr (a, b == key.npos ? b : b - a)); if (b == key.npos) break; a = b + 1; }
    const auto in = [] (Json* d, const char* name) -> Json* { return d && d->is_object() && d->contains (name) ? &(*d)[name] : nullptr; };
    const auto find = [] (Json* list, const std::string& id) -> Json* { if (list && list->is_array()) for (auto& x : *list) if (x.is_object() && x.value ("id", Json()) == Json (id)) return &x; return nullptr; };
    if (type == "midi") return { way.size() == 2 ? in (find (in (&source, "parts"), way[0]), "params") : nullptr, way.back() };
    if (type != "drums" || way.size() < 2) return { way.size() == 1 ? in (&source, "params") : nullptr, way.back() };
    auto* pad = find (in (&source, "pads"), way[0]);
    if (way.size() == 2) return { pad, way[1] };
    auto* part = in (pad, way[1].c_str());
    if (auto* params = way[1] == "synth" ? in (part, "params") : nullptr; params && way[2] != "drop" && way[2] != "dropTime") return { params, way[2] };
    return { part, way.back() };
  }
}

std::string_view groupOf (std::string_view type, std::string_view key) { const auto dot = key.find ('.'); return dot == key.npos || (type != "midi" && type != "drums") ? std::string_view() : key.substr (0, dot); }

std::optional<Setting> settingOf (std::string_view type, const Json& source, std::string_view key) {
  Json copy = source;
  if (! spot (type, copy, key).first) return {};
  const auto last = key.substr (key.rfind ('.') + 1); // all of it when there is no point
  const Setting* s = nullptr;
  static const auto knobs = [] {
    std::map<std::string, Setting, std::less<>> all;
    for (const auto& [part, list] : Schema::catalog().at ("sources").at ("drums").at ("knobs").items()) for (const auto& x : list) all.emplace (part + "." + x.at ("id").get<std::string>(), Schema::setting (x));
    return all;
  }();
  const auto knob = [&] (std::string_view part) { const auto it = knobs.find (std::string (part) + "." + std::string (last)); return it == knobs.end() ? nullptr : &it->second; };
  const auto of = [&] (const Schema& all) { const int i = all.find (last); return i < 0 ? nullptr : &all.all[(size_t) i]; };
  if (type == "drums" && key.find ('.') != key.npos) {
    const auto rest = key.substr (key.find ('.') + 1);
    if (rest == last) s = knob ("pad");
    else if (rest.starts_with ("file.")) s = knob ("span");
    else if (rest.starts_with ("synth.")) { s = knob ("drop"); if (! s) if (s = of (Schema::source ("synth")); s && s->late) s = nullptr; }
  } else if (key != "swing" || type != "drums") s = of (Schema::source (type)); // swing moves notes when it is turned, and nothing after that
  if (! s || s->words || (s->choices.empty() && s->min <= -1e9) || (s->hidden && ! s->late)) return {};
  return *s;
}

Json steady (std::string_view type, Json source, const std::vector<Line>& lines) {
  for (const auto& l : lines) if (const auto [in, name] = spot (type, source, l.key); in) { const auto& v = l.points.front().second; (*in)[name] = l.setting.choices.empty() ? Json (v.number) : Json (v.text); }
  return source;
}

std::unique_ptr<Instrument> make (Hand& hand, std::string_view type, const Json& source, const fx::Clock& clock, const Files& files) {
  std::unique_ptr<Instrument> x;
  if (type == "waveform") x = makeWaveform (hand);
  else if (type == "synth") x = makeSubtractive (hand);
  else if (type == "additive") x = makeAdditive (hand);
  else if (type == "strings") x = makeStrings (hand);
  else if (type == "sampler") x = makeSampler (hand);
  else if (type == "midi") x = makeMidi (hand);
  else if (type == "audio") x = makeKeys (hand, files);
  else if (type == "drums") x = makeDrums (hand, files);
  if (! x) return x;
  x->follow (clock);
  x->load (source);
  return x;
}

} // namespace daw::inst
