#include "Routing.h"
#include "Shell.h"

#include <cmath>

namespace ui {

using namespace daw::edit;

// ---------- the color and the controls of a strip
void showFreeze (Press& b, Host& host, const Track& t) {
  const bool wait = host.freezer().making (t.id).has_value();
  const auto icon = wait ? Icon::wait : Icon::ice;
  if (b.icon != icon) { b.icon = icon; b.turn = 0; b.repaint(); }
  b.setToggleState (t.isFrozen(), juce::dontSendNotification); b.setEnabled (wait || t.isFrozen() || canFreeze (t));
  b.name ((wait ? "Stop freezing " : t.isFrozen() ? "Unfreeze " : "Freeze ") + str (t.name));
}
void turnFreeze (Press& b) { if (b.icon == Icon::wait) { b.turn = (float) (juce::Time::getMillisecondCounter() % 900) / 900 * juce::MathConstants<float>::twoPi; b.repaint(); } }

Colour paperOf (const Track& t) { const auto c = t.color < 0 ? BUS : palette (t.color); return t.isFrozen() ? Colour (222, 238, 247).interpolatedWith (c, .38f) : c; }
void tint (juce::Component& c, const Track& t) { if (t.color < 0) tint (c, BUS); else tint (c, t.isFrozen() ? 0 : t.color); }
bool follows (const Track& t, const char* lane) { return t.lane (lane); }
bool stuck (Host& h, const std::string& id, const std::string& lane, const juce::String& what) { if (h.pen().could (id, lane)) return false; h.say (what + " follows its automation."); return true; }
bool may (Host& h, const std::string& id, const std::string& lane, const juce::String& what) { if (h.pen().may (id, lane)) return true; h.say (what + " follows its automation."); return false; }
double heard (const Desk& d, const Track& t, const char* lane, double set) {
  if (! t.lane (lane)) return set;
  const std::string_view id (lane);
  for (const auto& l : *t.lanes) if (l.is_object() && l.value ("id", std::string()) == id) {
    daw::Lane x;
    for (const auto& p : l["points"]) if (p.is_array() && p.size() >= 2 && p[0].is_number() && p[1].is_number()) x.points.push_back ({ p[0].get<double>(), p[1].get<double>() });
    return x.points.empty() ? set : daw::valueAt (x, id == "volume" || id.starts_with ("send.") ? daw::Knob::volume : id.starts_with ("trim") ? daw::Knob::trim : daw::Knob::pan, d.player.position());
  }
  return set;
}
Handle handleOf (Host& h, const std::string& id, const char* lane) {
  const std::string_view what (lane);
  const auto member = what == "volume" ? &daw::Strip::volume : what == "left" ? &daw::Strip::left : what == "right" ? &daw::Strip::right : &daw::Strip::pan;
  return { [&h, id, lane, member] { const auto* t = h.desk().at (id); return t ? heard (h.desk(), *t, lane, t->strip.*member) : 0; },
           [&h, id, lane, member] (double v) { if (h.pen().may (id, lane)) h.desk().turn ([&] (Song& s) { turnStrip (s, id, [&] (daw::Strip& x) { x.*member = v; }); }); },
           [&h, id, lane] { return ! h.pen().could (id, lane); },
           [&h, id, volume = what == "volume"] { h.say ((volume ? "The volume of " : "The pan of ") + str (h.desk().song().stripName (id)) + " follows its automation."); } };
}
namespace {
  constexpr const char* SIDES[] { "volume", "trimL", "trimR" }; // what makes the level of one side
  bool open (Host& h, const std::string& id) { return std::ranges::all_of (SIDES, [&] (const char* x) { return h.pen().could (id, x); }); }
}
Handle sideOf (Host& h, const std::string& id, bool right) {
  return { [&h, id, right] {
             const auto* t = h.desk().at (id);
             if (! t) return 0.;
             auto s = t->strip;
             s.volume = heard (h.desk(), *t, "volume", s.volume); s.trimL = heard (h.desk(), *t, "trimL", s.trimL); s.trimR = heard (h.desk(), *t, "trimR", s.trimR);
             return std::max (Dial::volume.min, sideLevel (s, right));
           },
           [&h, id, right] (double v) { if (! open (h, id)) return; for (const char* x : SIDES) h.pen().may (id, x); h.desk().turn ([&] (Song& s) { if (auto* t = s.edit (id)) setSideLevel (t->strip, right, v); }); },
           [&h, id] { return ! open (h, id); },
           [&h, id] { h.say ("The volume of " + str (h.desk().song().stripName (id)) + " follows its automation."); } };
}
Handle masterOf (Host& h) {
  return { [&h] {
             if (const auto v = moving::now (h.desk().song(), {}, "volume", h.desk().player.position()); v && v->is_number()) return std::clamp (v->get<double>(), -60., 6.);
             const double v = h.desk().song().volume;
             return v <= .001 ? -60. : std::clamp (20 * std::log10 (v), -60., 6.);
           },
           [&h] (double dB) { if (h.pen().may ({}, "volume")) h.desk().turn ([&] (Song& s) { s.volume = dB <= -60 ? 0 : std::pow (10, dB / 20); }); },
           [&h] { return ! h.pen().could ({}, "volume"); }, [&h] { h.say ("The master volume follows its automation."); } };
}

// ---------- buses
juce::String Routing::names (const Strips& ids) const { juce::StringArray all; for (const auto& id : ids) all.add (name (id)); return listed (all); }
Routing::Strips Routing::several() const {
  Strips out;
  const auto& d = host.desk();
  for (const auto* list : { &d.song().tracks, &d.song().buses }) for (const auto& t : *list) {
    if (unfolded (*t)) for (const auto& id : drumStrips (*t)) if (d.isMarked (id)) out.push_back (id);
    if (d.isMarked (t->id)) out.push_back (t->id);
  }
  return out.size() > 1 ? out : Strips();
}
void Routing::newBus (const Strips& strips) {
  std::string id;
  host.desk().change ([&] (Song& s) { id = addBus (s, strips); });
  host.desk().mark ({}); host.desk().show (id);
  if (made) made (id);
  host.say (strips.empty() ? "Added " + name (id) + ". Choose it as the output of any track." : names (strips) + " now " + (strips.size() == 1 ? "plays" : "play") + " into " + name (id) + ".");
}
void Routing::newEffectsBus (const std::string& type, const Strips& strips) {
  std::string id;
  host.desk().change ([&] (Song& s) { id = addEffectsBus (s, type, strips); });
  if (strips.empty()) { host.desk().mark ({}); host.desk().show (id); }
  if (made) made (id);
  host.say (strips.empty() ? "Added " + name (id) + ". Use \u201c+ Send\u201d on any strip to send some of its sound here."_u : names (strips) + " now " + (strips.size() == 1 ? "sends" : "send") + " to " + name (id) + ".");
}
void Routing::removeBus (const std::string& id) {
  const auto& s = host.desk().song();
  const auto* bus = host.desk().at (id);
  if (! bus || ! bus->bus) return;
  juce::StringArray fed, sent;
  for (const auto* list : { &s.tracks, &s.buses }) for (const auto& t : *list) {
    if (t->to == id) fed.add (str (t->name));
    if (sendOf (*t, id)) sent.add (str (t->name));
    for (const auto& x : drumStrips (*t)) { const auto& d = *host.desk().at (x); if (d.to == id) fed.add (str (d.name)); if (sendOf (d, id)) sent.add (str (d.name)); }
  }
  const auto on_ = bus->to.empty() ? juce::String ("the master") : name (bus->to);
  const auto who = str (bus->name);
  auto lost = juce::String ("Its effects go too.");
  if (fed.size()) lost << " " << (fed.size() == 1 ? fed[0] + " stays and plays" : "The " + juce::String (fed.size()) + " that play into it stay and play") << " straight into " << on_ << ".";
  if (sent.size()) lost << " " << listed (sent) << " no longer " << (sent.size() == 1 ? "sends" : "send") << " to it.";
  host.sure ("Are you sure you want to delete " + who + "?", lost + " Undo can bring it back until you close the app.", "Delete", [this, id, who] {
    if (host.desk().change ([&] (Song& x) { daw::edit::removeBus (x, id); })) host.say ("Deleted " + who + ". Undo brings it back.");
  });
}
void Routing::fold (const std::string& track) {
  const auto* t = host.desk().song().track (track);
  if (! t || t->type != "drums") return;
  const bool open_ = ! unfolded (*t);
  if (! open_ && Place (host.desk().strip()).track == track) host.desk().show (track);
  host.desk().turn ([&] (Song& s) { unfold (*s.edit (track), open_); });
}
void Routing::playInto (const std::string& strip, const std::string& bus) { host.desk().change ([&] (Song& s) { daw::edit::playInto (s, { strip }, bus); }); }
void Routing::send (const std::string& strip, const std::string& bus) {
  auto list = several();
  if (std::ranges::find (list, strip) == list.end()) list = { strip };
  std::erase_if (list, [&] (const auto& id) { return ! canSend (host.desk().song(), id, bus); });
  if (list.empty()) return;
  host.desk().change ([&] (Song& s) { for (const auto& id : list) addSend (s, id, bus); });
  host.say (names (list) + " now " + (list.size() == 1 ? "sends" : "send") + " to " + name (bus) + ".");
}
void Routing::unsend (const std::string& strip, const std::string& bus) {
  if (host.desk().change ([&] (Song& s) { removeSend (s, strip, bus); })) host.say (name (strip) + " no longer sends to " + name (bus) + ". Undo brings it back.");
}

// ---------- their menus
void Routing::outputs (const std::string& strip, juce::Component& under) {
  const auto& s = host.desk().song();
  const auto* t = host.desk().at (strip);
  if (! t) return;
  juce::PopupMenu m;
  const Place drum (strip);
  item (m, drum.drum.empty() ? juce::String ("Master") : name (drum.track), {}, true, [this, strip] { playInto (strip, {}); }, t->to.empty());
  for (const auto& b : s.buses) if (canSend (s, strip, b->id)) item (m, str (b->name), {}, true, [this, strip, id = b->id] { playInto (strip, id); }, t->to == b->id);
  m.addSeparator();
  item (m, "New bus\u2026"_u, {}, true, [this, strip] { newBus ({ strip }); });
  host.open (m, under.getWidth(), &under);
}
void Routing::sends (const std::string& strip, juce::Component& under) {
  const auto& s = host.desk().song();
  const auto* t = host.desk().at (strip);
  if (! t) return;
  juce::PopupMenu m;
  for (const bool fx : { true, false }) {
    bool first = true;
    for (const auto& b : s.buses) if (b->fx == fx && b->id != t->to && ! sendOf (*t, b->id) && canSend (s, strip, b->id)) {
      if (std::exchange (first, false)) m.addSectionHeader (fx ? "Effects buses" : "Buses");
      item (m, str (b->name), {}, true, [this, strip, id = b->id] { send (strip, id); });
    }
  }
  m.addSectionHeader ("New effects bus");
  for (const auto& [type, label] : busKinds()) item (m, str (label), {}, true, [this, strip, type_ = type] {
    auto list = several();
    newEffectsBus (type_, std::ranges::find (list, strip) != list.end() ? list : Strips { strip });
  });
  host.open (m, 170, &under);
}
void Routing::sendItems (juce::PopupMenu& m, const Strips& list) {
  const auto& s = host.desk().song();
  for (const auto& b : s.buses) if (b->fx && std::ranges::all_of (list, [&] (const auto& id) { return canSend (s, id, b->id); })) {
    const bool on_ = std::ranges::all_of (list, [&] (const auto& id) { return sendOf (*host.desk().at (id), b->id) != nullptr; });
    item (m, "Send to " + str (b->name), {}, true, [this, list, bus = b->id, on_] {
      host.desk().change ([&] (Song& x) { for (const auto& id : list) if (on_) removeSend (x, id, bus); else addSend (x, id, bus); });
      host.say (names (list) + (on_ ? " no longer " : " now ") + (list.size() == 1 ? "sends" : "send") + " to " + name (bus) + "." + (on_ ? " Undo brings it back." : ""));
    }, on_);
  }
}
void Routing::sendMenu (const std::string& strip, const std::string& bus) {
  const auto* t = host.desk().at (strip);
  const auto* x = t ? sendOf (*t, bus) : nullptr;
  const auto* b = host.desk().at (bus);
  if (! x || ! b) return;
  juce::PopupMenu m;
  m.addSectionHeader ("Send to " + str (b->name));
  item (m, "Show the effects of " + str (b->name), {}, true, [this, bus] { open (bus); });
  m.addSeparator();
  item (m, "Before the fader", {}, true, [this, strip, bus, pre = ! x->pre] { host.desk().change ([&] (Song& s) { setSendPre (s, strip, bus, pre); }); }, x->pre);
  m.addSeparator();
  item (m, "Delete send", {}, true, [this, strip, bus] { unsend (strip, bus); });
  host.open (m, 200);
}
void Routing::effectsBuses (juce::Component& under) {
  juce::PopupMenu m;
  m.addSectionHeader ("New effects bus");
  for (const auto& [type, label] : busKinds()) item (m, str (label), {}, true, [this, type_ = type] { newEffectsBus (type_, several()); });
  host.open (m, 170, &under);
}

// ---------- effects
int Routing::placeOf (const std::string& strip, const std::string& effect) const {
  const auto& list = chainOf (host.desk().song(), strip);
  const auto it = std::ranges::find (list, effect, &Fx::id);
  return it == list.end() ? -1 : (int) (it - list.begin());
}
void Routing::add (const std::string& strip, const std::string& type) {
  std::string id;
  host.desk().change ([&] (Song& s) { id = addEffect (s, strip, type); });
  open (strip, id);
}
void Routing::remove (const std::string& strip, const std::string& effect) {
  const int i = placeOf (strip, effect);
  if (i < 0) return;
  const auto label = str (effectNames (chainOf (host.desk().song(), strip))[(size_t) i]);
  host.desk().change ([&] (Song& s) { removeEffect (s, strip, effect); });
  host.say ("Deleted " + label + " from " + name (strip) + ". Undo brings it back.");
}
void Routing::flip (const std::string& strip, const std::string& effect) {
  if (may (host, strip, "fx." + effect + ".on", "Whether the effect is on")) host.desk().change ([&] (Song& s) { if (auto* e = effectOf (s, strip, effect)) e->on = ! e->on; });
}
void Routing::move (const std::string& strip, const std::string& effect, const std::string& to, int at) {
  if (placeOf (strip, effect) < 0 || ! host.desk().change ([&] (Song& s) { moveEffect (s, strip, effect, to, at); })) return;
  const auto& list = chainOf (host.desk().song(), to);
  const int i = placeOf (to, effect);
  if (i < 0) return;
  host.say (str (effectName (list[(size_t) i].type)) + " is now " + (i == 0 ? list.size() > 1 ? juce::String ("first") : juce::String() : i + 1 == (int) list.size() ? juce::String ("last") : "after " + str (effectName (list[(size_t) i - 1].type))) + (list.size() > 1 ? " on " : "on ") + name (to) + ".");
}
void Routing::shift (const std::string& strip, const std::string& effect, int by) {
  const int to = placeOf (strip, effect) + by;
  if (to >= 0 && to < (int) chainOf (host.desk().song(), strip).size()) move (strip, effect, strip, to);
}
void Routing::place (const std::string& strip, int to) {
  if (host.desk().change ([&] (Song& s) { placeStrip (s, strip, to); })) host.say ("Moved " + name (strip) + ". Undo puts it back.");
}
void Routing::shift (const std::string& strip, int by) {
  const auto all = peersOf (host.desk().song(), strip);
  const int to = (int) (std::ranges::find (all, strip) - all.begin()) + by;
  if (to >= 0 && to < (int) all.size()) place (strip, to);
}
void Routing::effects (const std::string& strip, juce::Component& under) {
  juce::PopupMenu m;
  for (const auto& [type, label] : effectKinds()) item (m, str (label), {}, true, [this, strip, type_ = type] { add (strip, type_); });
  host.open (m, 170, &under);
}
void Routing::effectMenu (const std::string& strip, const std::string& effect, bool across) {
  const auto& list = chainOf (host.desk().song(), strip);
  const int i = placeOf (strip, effect);
  if (i < 0) return;
  const auto label = str (effectNames (list)[(size_t) i]);
  juce::PopupMenu m;
  m.addSectionHeader (label);
  item (m, "On", {}, true, [this, strip, effect] { flip (strip, effect); }, list[(size_t) i].on);
  m.addSeparator();
  item (m, across ? "Move left" : "Move up", {}, i > 0, [this, strip, effect] { shift (strip, effect, -1); });
  item (m, across ? "Move right" : "Move down", {}, i + 1 < (int) list.size(), [this, strip, effect] { shift (strip, effect, 1); });
  m.addSeparator();
  item (m, "Delete " + label, {}, true, [this, strip, effect] { remove (strip, effect); });
  host.open (m, 170);
}

} // namespace ui
