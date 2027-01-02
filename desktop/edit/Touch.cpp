#include "Touch.h"

#include <algorithm>

namespace daw::edit {

namespace {
  constexpr double GLIDE = 90; // milliseconds that the pitch wheel takes
  int64_t now() { return juce::Time::getHighResolutionTicks(); }
  Hands::Wheel wheelOf (Steering::Kind k) { return k == Steering::sustain ? Hands::Wheel::sustain : k == Steering::bend ? Hands::Wheel::bend : Hands::Wheel::mod; }
}

Touch::Touch (Desk& d, Take& t) : desk (d), take (t) {}

void Touch::press (const std::string& s, int n, double v) { press (s, n, v, now()); }
void Touch::release (const std::string& s) { release (s, now()); }
void Touch::turn (Steering::Kind k, double v) { turn (k, v, now()); }
void Touch::letGo() { const std::scoped_lock sl (lock); going.on = false; letGo (now()); }

void Touch::press (const std::string& source, int note, double velocity, int64_t at) {
  const std::scoped_lock sl (lock);
  if (note < 0 || note > 127 || resting) return;
  if (track.empty()) { events.push_back ({ Event::refused, {}, 0, 0, at }); return; }
  drop (source, at);
  held[source] = { track, part, note };
  struck[track] = at;
  desk.player.hands.on (track, note, velocity, part, at);
  events.push_back ({ Event::on, track, note, velocity, at });
}
std::optional<double> Touch::since (const std::string& who) const {
  const std::scoped_lock sl (lock);
  const auto it = struck.find (who);
  return it == struck.end() ? std::nullopt : std::optional (juce::Time::highResolutionTicksToSeconds (now() - it->second));
}
void Touch::drop (const std::string& source, int64_t at) {
  const auto it = held.find (source);
  if (it == held.end()) return;
  const auto h = it->second;
  held.erase (it);
  if (std::ranges::any_of (held, [&] (const auto& x) { return x.second.track == h.track && x.second.note == h.note && x.second.part == h.part; })) return; // still held some other way
  desk.player.hands.off (h.track, h.note, h.part, at);
  events.push_back ({ Event::off, h.track, h.note, 0, at });
}
void Touch::release (const std::string& source, int64_t at) { const std::scoped_lock sl (lock); drop (source, at); }
void Touch::releaseNotes() { const std::scoped_lock sl (lock); const auto at = now(); while (! held.empty()) drop (held.begin()->first, at); }

void Touch::turn (Steering::Kind k, double value, int64_t at) {
  const std::scoped_lock sl (lock);
  if (resting) return;
  if (track.empty()) { if (value != 0) events.push_back ({ Event::refused, {}, 0, 0, at }); return; }
  if (wheels[k] == value && steered == track) return;
  if (! steered.empty() && steered != track) letGo (at);
  steered = track;
  wheels[k] = value;
  desk.player.hands.turn (track, wheelOf (k), value, at);
  events.push_back ({ Event::turn, track, (int) k, value, at });
}
void Touch::letGo (int64_t at) {
  const std::scoped_lock sl (lock);
  for (int k = 0; k < 3; k++) if (wheels[(size_t) k] != 0) {
    wheels[(size_t) k] = 0;
    desk.player.hands.turn (steered, wheelOf ((Steering::Kind) k), 0, at);
    events.push_back ({ Event::turn, steered, k, 0, at });
  }
}

void Touch::midi (const std::string& device, int status, int a, int b, int64_t at) {
  const auto kind = status & 0xf0;
  const auto source = device + ":" + std::to_string (status & 15) + ":" + std::to_string (a);
  if (kind == 0x90 && b > 0) press (source, a, b, at);
  else if (kind == 0x80 || kind == 0x90) release (source, at);
  else if (kind == 0xe0) { const int x = (b << 7 | a) - 8192; const std::scoped_lock sl (lock); turn (Steering::bend, x / (x > 0 ? 8191. : 8192.) * range, at); }
  else if (kind == 0xb0) {
    if (a == 64) turn (Steering::sustain, b >= 64, at);
    else if (a == 1) turn (Steering::mod, b / 127., at);
    else if (a == 120 || a == 123) releaseNotes();
    else if (a == 121) letGo();
    else if (a == 7 || a == 10) { const std::scoped_lock sl (lock); events.push_back ({ Event::strip, {}, a == 10, a == 7 ? b / 127. : (b - 64) / (b > 64 ? 63. : 64.), at }); }
  }
}

// ---------- the desk's thread
void Touch::sync() {
  const auto* t = desk.current();
  const std::scoped_lock sl (lock);
  const auto was = track;
  track.clear(); part.clear(); refusal.clear();
  if (! t) refusal = "Add a track first.";
  else if (t->bus) refusal = "A bus has no sound of its own to play. Select a track first.";
  else if (t->isFrozen()) refusal = t->name + " is frozen, so it plays a recording of its notes.";
  else { track = t->id; part = partNow (*t); }
  if (track != was && ! steered.empty() && steered != track) { going.on = false; letGo (now()); }
  for (auto it = held.begin(); it != held.end(); ) { const auto next = std::next (it); if (! desk.song().track (it->second.track)) drop (it->first, now()); it = next; }
}
void Touch::tick() {
  std::vector<Event> all;
  { const std::scoped_lock sl (lock); all.swap (events); }
  bool some = false;
  for (const auto& e : all) {
    if (e.kind == Event::turn && ! take.on() && writing && writing() && desk.player.playing() && ! desk.player.counting()) take.start (e.track, true);
    const bool mine = e.track == take.track();
    if (e.kind == Event::refused) { if (desk.say) desk.say (refusal); }
    else if (e.kind == Event::strip) { if (strip) strip (e.note != 0, e.value); }
    else if (e.kind == Event::turn) { if (mine) take.turn ((Steering::Kind) e.note, e.value, e.at); some = true; }
    else { if (mine) take.note (e.kind == Event::on, e.note, e.value, e.at); some = true; }
  }
  take.tick();
  if (some && changed) changed();
}
void Touch::silence() {
  { const std::scoped_lock sl (lock); held.clear(); letGo(); }
  desk.player.hands.silence();
  if (changed) changed();
}

void Touch::bendTo (double v) { const std::scoped_lock sl (lock); going = { wheels[Steering::bend], v, clock(), true }; glide(); }
bool Touch::glide() {
  const std::scoped_lock sl (lock);
  if (! going.on) return false;
  const double x = std::min (1., (clock() - going.since) / GLIDE);
  if (x >= 1) going.on = false;
  turn (Steering::bend, x < 1 ? going.from + (going.to - going.from) * x : going.to, now());
  return going.on;
}
double Touch::value (Steering::Kind k) const { const std::scoped_lock sl (lock); return wheels[k]; }
std::set<int> Touch::down() const { const std::scoped_lock sl (lock); std::set<int> out; for (const auto& [_, h] : held) out.insert (h.note); return out; }

} // namespace daw::edit
