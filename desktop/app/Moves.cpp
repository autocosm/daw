#include "Moves.h"
#include "Effects.h"
#include "Shell.h"
#include "Tracks.h"

#include <cmath>

namespace ui {

using namespace daw::edit;
namespace mv = daw::edit::moving;
using daw::Json;
using Steer = daw::edit::Steering;

namespace {
  constexpr float NEAR = 8, EDGE = 5; // pixels around a point that count as the point, and that a curve stays away from the top and the bottom
  constexpr double SAME = 1e-4;
  double number (const Json& v) { return v.is_number() ? v.get<double>() : v.is_boolean() ? (double) v.get<bool>() : 0; }
  juce::String nameOf (const Song& s, const std::string& owner) { return owner.empty() ? juce::String ("the master") : str (s.stripName (owner)); }
  Colour paintOf (const Song& s, const std::string& owner) { const auto* t = s.strip (owner); return t ? paperOf (*t) : Colour (0xff8b8d99); }
}

// ---------- the left ends of the rows
struct Moves::Head : juce::Component {
  Head (Moves& m, std::string o, std::string i) : moves (m), owner (std::move (o)), id (std::move (i)) {
    close.framed = false; close.iconSize = 12; close.onClick = [this] { moves.drop (owner, id); };
    if (! mv::isGain (id)) addAndMakeVisible (close); // that is there as long as there are blocks
  }
  void sync (const juce::String& t) {
    const auto& s = moves.host.desk().song();
    const auto p = paintOf (s, owner);
    if (t != text || p != paint_) { text = t; paint_ = p; close.name ("Delete the " + t + " lane of " + nameOf (s, owner)); setTitle (t + " of " + nameOf (s, owner)); repaint(); }
  }
  void tell (const juce::String& v) { if (v != value) { value = v; repaint(); } }
  void resized() override { close.setBounds (11, (getHeight() - 19) / 2, 18, 18); }
  void paint (juce::Graphics& g) override {
    const auto& t = theme();
    g.fillAll (t.ground);
    g.setColour (t.line); g.fillRect (0, getHeight() - 1, getWidth(), 1); g.fillRect (getWidth() - 1, 0, 1, getHeight());
    g.setColour (paint_); g.fillRect (0, 0, 8, getHeight() - 1);
    auto r = getLocalBounds().withTrimmedLeft (33).withTrimmedRight (11).withTrimmedBottom (1);
    g.setColour (t.ink); g.setFont (font (12.5f));
    const int w = juce::roundToInt (std::ceil (textWidth (font (12.5f), value))) + 2;
    g.drawText (value, r.removeFromRight (w), juce::Justification::centredRight, false);
    g.drawText (text, r.withTrimmedRight (6), juce::Justification::centredLeft, true);
  }
  Moves& moves;
  const std::string owner, id;
  Press close { Icon::close, "Delete" };
  juce::String text, value;
  Colour paint_;
};
/* Below the lanes of a track, or above those of a bus or the master, which it names. */
struct Moves::Foot : juce::Component {
  struct Adder : juce::Button {
    Adder() : juce::Button ("Add automation") { setMouseClickGrabsKeyboardFocus (false); setTriggeredOnMouseDown (true); }
    void paintButton (juce::Graphics& g, bool over, bool) override {
      auto r = getLocalBounds();
      g.setColour (over || hasKeyboardFocus (false) ? theme().ink : theme().soft); g.setFont (font (12));
      const int w = juce::roundToInt (textWidth (font (12), getButtonText())) + 6;
      g.drawText (getButtonText(), r, juce::Justification::centredLeft, false);
      const auto a = juce::Rectangle<float> ((float) w, (float) getHeight() / 2 - 2, 7, 4);
      juce::Path p; p.startNewSubPath (a.getTopLeft()); p.lineTo (a.getCentreX(), a.getBottom()); p.lineTo (a.getTopRight());
      g.strokePath (p, juce::PathStrokeType (1.5f));
    }
  };
  Foot (Moves& m, std::string o, bool own_) : moves (m), owner (std::move (o)), own (own_) {
    addAndMakeVisible (add);
    add.onClick = [this] { auto x = moves.offer (owner); moves.host.open (x, 190, &add); };
    ground.setInterceptsMouseClicks (true, false);
  }
  void sync() { const auto& s = moves.host.desk().song(); name = owner.empty() ? juce::String ("Master") : nameOf (s, owner); add.setTitle ("Add automation to " + nameOf (s, owner)); setTitle ("Automation of " + nameOf (s, owner)); repaint(); }
  void resized() override { add.setBounds (own ? 33 : getWidth() - 130, 2, 120, getHeight() - 5); }
  void paint (juce::Graphics& g) override {
    const auto& t = theme();
    g.fillAll (t.ground);
    g.setColour (t.line); g.fillRect (0, getHeight() - 1, getWidth(), 1); g.fillRect (getWidth() - 1, 0, 1, getHeight());
    if (! own) g.fillRect (0, 0, getWidth(), 1);
    g.setColour (paintOf (moves.host.desk().song(), owner)); g.fillRect (0, own ? 0 : 1, 8, getHeight() - (own ? 1 : 2));
    if (! own) { g.setColour (t.ink); g.setFont (font (13.5f, Weight::bold)); g.drawText (name, 33, 0, getWidth() - 170, getHeight() - 1, juce::Justification::centredLeft, true); }
  }
  struct Ground : juce::Component { // beside it, where there is nothing to draw in
    void paint (juce::Graphics& g) override { g.fillAll (theme().dark ? Colour (0xff1f2026) : Colour (0xffe2e3e8)); g.setColour (theme().line); g.fillRect (0, getHeight() - 1, getWidth(), 1); }
  } ground;
  Moves& moves;
  const std::string owner;
  const bool own;
  juce::String name;
  Adder add;
};

// ---------- all of them
Moves::Moves (Tracks& t, Host& h, juce::Component& l) : view (t), host (h), left (l), on (h.settings().getBoolValue ("lanes", false)) { setInterceptsMouseClicks (false, true); setTitle ("Automation"); }
Moves::~Moves() = default;
void Moves::show (bool b) { if (on == b) return; on = b; host.settings().setValue ("lanes", b); }
const std::vector<std::string>& Moves::rowsOf (const std::string& owner) const { static const std::vector<std::string> none; const auto it = slots.find (owner); return it == slots.end() ? none : it->second; }
Curve* Moves::find (const std::string& owner, const std::string& id) const { for (const auto& r : rows) if (r.owner == owner && r.id == id) return r.curve.get(); return nullptr; }
void Moves::alone (const Curve* c) { for (auto& r : rows) if (r.curve.get() != c) r.curve->clear(); }

/* What moves, or is being recorded, and the pedal and wheels where they were used or asked for. */
std::vector<std::string> Moves::wanted (const std::string& owner) const {
  const auto& s = host.desk().song();
  auto out = mv::rowsOf (s, owner);
  if (const auto* t = s.track (owner); t && ! t->bus && t->type != "audio") {
    const auto asked = hands.find (owner);
    auto at = out.begin() + (! out.empty() && mv::isGain (out[0]));
    for (const auto k : { Steer::sustain, Steer::bend, Steer::mod }) {
      const auto id = mv::HAND + Steer::NAMES[k];
      if (at != out.end() && *at == id) { ++at; continue; }
      if ((asked != hands.end() && asked->second.contains (id)) || (host.take().track() == owner && host.take().steered (k))) at = out.insert (at, id) + 1;
    }
  }
  for (const auto& h : host.pen().holds()) if (h.owner == owner && (h.write || ! h.old.empty()) && std::ranges::find (out, h.id) == out.end()) {
    // a lane stays in its place while it is recorded, as its points are out of the song then
    const auto was = slots.find (owner);
    size_t i = out.size();
    if (was != slots.end()) if (const auto it = std::ranges::find (was->second, h.id); it != was->second.end()) for (auto next = it + 1; next != was->second.end(); ++next) if (const auto x = std::ranges::find (out, *next); x != out.end()) { i = (size_t) (x - out.begin()); break; }
    out.insert (out.begin() + (std::ptrdiff_t) i, h.id);
  }
  return out;
}
void Moves::sync() {
  const auto& s = host.desk().song();
  std::map<std::string, std::vector<std::string>> next;
  std::vector<Row> had = std::exchange (rows, {});
  std::set<std::string> owners;
  const auto fill = [&] (const std::string& owner, bool own) {
    owners.insert (owner);
    auto ids = wanted (owner);
    for (const auto& id : ids) {
      const auto it = std::ranges::find_if (had, [&] (const Row& r) { return r.curve && r.owner == owner && r.id == id; });
      if (it != had.end()) rows.push_back (std::move (*it));
      else {
        rows.push_back ({ owner, id, std::make_unique<Head> (*this, owner, id), std::make_unique<Curve> (*this, owner, id) });
        left.addAndMakeVisible (*rows.back().head); addAndMakeVisible (*rows.back().curve);
      }
      rows.back().curve->sync(); rows.back().head->sync (rows.back().curve->text()); rows.back().head->tell (rows.back().curve->standing());
    }
    auto& f = feet[owner];
    if (! f) { f = std::make_unique<Foot> (*this, owner, own); left.addAndMakeVisible (*f); addAndMakeVisible (f->ground); }
    f->sync();
    next[owner] = std::move (ids);
  };
  if (on) { for (const auto& t : s.tracks) fill (t->id, true); for (const auto& b : s.buses) fill (b->id, false); fill ({}, false); }
  std::erase_if (feet, [&] (const auto& x) { return ! owners.contains (x.first); });
  slots = std::move (next);
}
void Moves::place() {
  size_t i = 0;
  const int top = view.at.top;
  if (on) for (const auto& r : view.plan()) {
    if (r.kind == Tracks::Row::Kind::lane && i < rows.size()) { rows[i].head->setBounds (0, r.y - top, View::GUTTER, r.high); rows[i].curve->setBounds (0, r.y - top, getWidth(), r.high); i++; }
    else if (r.kind == Tracks::Row::Kind::more) if (const auto it = feet.find (r.strip); it != feet.end()) { it->second->setBounds (0, r.y - top, View::GUTTER, r.high); it->second->ground.setBounds (0, r.y - top, getWidth(), r.high); }
  }
}
void Moves::follow() {
  if (! on) return;
  const auto now = juce::Time::getMillisecondCounter();
  const bool tell = now - told > 60;
  if (tell) told = now;
  for (auto& r : rows) if (r.head->getBottom() > 0 && r.head->getY() < left.getHeight()) { if (tell) r.head->tell (r.curve->standing()); if (r.curve->live()) r.curve->repaint(); }
  // a wheel that nobody has used on this track before gets its lane as soon as it moves
  const auto& t = host.take();
  if (! t.track().empty()) for (const auto k : { Steer::sustain, Steer::bend, Steer::mod }) if (t.steered (k) && ! find (t.track(), mv::HAND + Steer::NAMES[k]) && slots.contains (t.track())) { const auto ids = wanted (t.track()); if (ids != slots[t.track()]) { view.sync(); return; } }
}
void Moves::redraw() { for (auto& r : rows) r.curve->repaint(); }

juce::PopupMenu Moves::offer (const std::string& owner) {
  const auto& s = host.desk().song();
  const auto had = rowsOf (owner);
  const auto free = [&] (const std::string& id) { return std::ranges::find (had, id) == had.end() && mv::pointsOf (s, owner, id).empty(); };
  juce::PopupMenu m;
  const auto put = [&] (juce::PopupMenu& to, const std::string& id, const std::string& label) { item (to, str (label), {}, true, [this, owner, id] { add (owner, id); }); };
  if (const auto& l = host.pen().last(); l && l->first == owner && free (l->second)) if (const auto spec = mv::specOf (s, owner, l->second)) { m.addSectionHeader ("Turned last"); put (m, l->second, spec->text()); m.addSeparator(); }
  if (const auto* t = s.track (owner); t && ! t->bus && t->type != "audio") {
    juce::PopupMenu x;
    for (const auto k : { Steer::sustain, Steer::bend, Steer::mod }) if (const auto id = mv::HAND + Steer::NAMES[k]; free (id)) put (x, id, mv::rowSpec (s, owner, id)->label);
    if (x.getNumItems()) m.addSubMenu ("Pedal and wheels", x);
  }
  for (const auto& g : mv::choices (s, owner)) {
    std::vector<const mv::Spec*> items;
    std::vector<std::string> parts;
    for (const auto& x : g.items) if (free (x.id)) { items.push_back (&x); if (! x.part.empty() && std::ranges::find (parts, x.part) == parts.end()) parts.push_back (x.part); }
    if (items.empty()) continue;
    juce::PopupMenu sub;
    if (parts.size() < 2 || items.size() < 13) for (const auto* x : items) put (sub, x->id, x->label);
    else {
      for (const auto* x : items) if (x->part.empty()) put (sub, x->id, x->label);
      for (const auto& p : parts) { juce::PopupMenu deep; for (const auto* x : items) if (x->part == p) put (deep, x->id, x->label); sub.addSubMenu (str (p), deep); }
    }
    m.addSubMenu (str (g.name), sub);
  }
  return m;
}
void Moves::add (const std::string& owner, const std::string& id) {
  auto& d = host.desk();
  if (mv::handOf (id)) { hands[owner].insert (id); view.sync(); }
  else {
    const auto v = mv::read (d.song(), owner, id);
    if (v.is_null() || ! d.change ([&] (Song& s) { mv::put (s, owner, id, { { 0., v } }); })) return;
    view.sync();
  }
  if (auto* c = find (owner, id)) {
    view.bring (c->getY(), c->getHeight());
    c->grabKeyboardFocus();
    host.say (c->text() + " on " + nameOf (d.song(), owner) + ": press in the lane to add points and drag them. Double-click one to delete it.");
  }
}
void Moves::drop (const std::string& owner, const std::string& id) {
  auto& d = host.desk();
  const auto* t = d.song().track (owner);
  const bool hand = mv::handOf (id).has_value();
  const auto spec = mv::rowSpec (d.song(), owner, id);
  if (! spec || mv::isGain (id)) return;
  if (hand && t && t->isFrozen() && mv::used (*t, *mv::handOf (id))) { host.say (nameOf (d.song(), owner) + " is frozen, so its notes stay as they are. Unfreeze it to change them."); return; }
  if (hand) if (const auto it = hands.find (owner); it != hands.end()) it->second.erase (id);
  if (d.change ([&] (Song& s) { mv::clear (s, owner, id); })) host.say ("Deleted the " + str (spec->text()) + " lane of " + nameOf (d.song(), owner) + ". Undo brings it back.");
  view.sync();
}

// ---------- a lane
Curve::Curve (Moves& m, std::string o, std::string i) : owner (std::move (o)), id (std::move (i)), moves (m), host (m.host), hand (mv::handOf (id)), gain (mv::isGain (id)) {
  setOpaque (true); setBufferedToImage (true); setWantsKeyboardFocus (true); setMouseCursor (juce::MouseCursor::CrosshairCursor);
  sync();
}
void Curve::sync() {
  const auto& s = host.desk().song();
  const auto now = mv::rowSpec (s, owner, id, host.touch().range);
  if (! now) return;
  spec = now;
  all = mv::stretchesOf (s, owner, id);
  if (const auto* h = host.pen().hold (owner, id); h && ! all.empty()) all[0].points = h->old; // they are out of the song while somebody has hold of it
  if (! drag) { const auto* p = part(); std::erase_if (picked, [&] (size_t k) { return ! p || k >= p->points.size(); }); }
  setTitle (text() + " on " + nameOf (s, owner) + ": automation. Alt with the arrows goes from point to point, Enter adds one at the playhead.");
  repaint();
}
juce::String Curve::text() const { return spec ? str (spec->text()) : juce::String(); }
bool Curve::live() const { return hand ? host.take().track() == owner && host.take().steered (*hand) : host.pen().hold (owner, id) != nullptr; }
bool Curve::free() const {
  const auto* t = host.desk().song().track (owner);
  if ((! hand && ! gain) || ! t || ! t->isFrozen()) return true;
  host.say (str (t->name) + " is frozen, so its blocks stay as they are. Unfreeze it to change them.");
  return false;
}
double Curve::playhead() const { return host.pen().time(); }
double Curve::snap (double t, const juce::ModifierKeys& m) const { return moves.view.snap (t, m); }
double Curve::x (double t) const { return moves.view.at.x (t); }
float Curve::y (const Json& v) const { return EDGE + (float) (1 - spec->position (v)) * ((float) getHeight() - 1 - 2 * EDGE); }
/* What the setting is by itself, such as the center of a pan, holds on to the mouse a little. */
Json Curve::value (float y_) const {
  const double high = getHeight() - 1 - 2. * EDGE, place = 1 - (y_ - EDGE) / high;
  return spec->middle() && std::abs (place - spec->position (0.)) * high < 2.5 ? Json (0.) : spec->value (place);
}
const Curve::Stretch* Curve::partAt (double t) const { for (auto it = all.rbegin(); it != all.rend(); ++it) if (it->has (t)) return &*it; return nullptr; }
const Curve::Stretch* Curve::part() const { for (const auto& p : all) if (p.clip == working) return &p; return nullptr; }
/* The points at the ends of a gain line are drawn a little inside, or those of two blocks that meet would hide each other. */
juce::Point<float> Curve::spot (size_t part, size_t i) const {
  const auto& p = all[part];
  double at = x (p.points[i].first);
  if (gain) { const double room = std::min (8., (p.to - p.from) * moves.view.at.pps / 2); if (i == 0) at += room; else if (i + 1 == p.points.size()) at -= room; }
  return { (float) at, y (p.points[i].second) };
}
Curve::Hit Curve::hit (juce::Point<float> at) const {
  Hit out;
  float least = NEAR;
  for (size_t k = 0; k < all.size(); k++) for (size_t i = 0; i < all[k].points.size(); i++) if (const float d = spot (k, i).getDistanceFrom (at); d <= least) { least = d; out = { (int) k, i }; }
  return out;
}
const Curve::Stretch* Curve::over (juce::Point<float> at) const {
  const double t = moves.view.at.time (at.x);
  const auto* p = partAt (t);
  if (! gain || ! p) return nullptr;
  const auto v = mv::at (host.desk().song(), owner, id, *spec, *p, t);
  return v && std::abs (y (*v) - at.y) <= 5 ? p : nullptr;
}
juce::String Curve::standing() const {
  if (! spec) return {};
  if (const auto* p = part(); p && picked.size() == 1 && *picked.begin() < p->points.size()) return str (spec->say (p->points[*picked.begin()].second));
  const double t = playhead();
  const auto& s = host.desk().song();
  if (live()) return hand ? str (spec->say (host.take().steered (*hand)->back().second)) : str (spec->say (mv::read (s, owner, id)));
  const auto* p = partAt (t);
  const auto v = p ? mv::at (s, owner, id, *spec, *p, t) : std::nullopt;
  return v ? str (spec->say (*v)) : juce::String();
}

// ----- working on it
void Curve::pick (const std::string& clip, std::set<size_t> which) { working = clip; picked = std::move (which); if (! picked.empty()) moves.alone (this); repaint(); }
/* One whole edit. */
bool Curve::give (const std::string& clip, const Points& points) {
  if (! free() || ! host.desk().change ([&] (Song& s) { mv::put (s, owner, id, clip, points); })) return false;
  sync();
  return true;
}
void Curve::mouseDown (const juce::MouseEvent& e) {
  auto& d = host.desk();
  if (! owner.empty() && d.track() != owner) { d.show (owner); if (! d.isMarked (owner)) d.mark (owner); }
  drag.reset();
  if (e.mods.isPopupMenu()) { menu (e); return; }
  const auto at = e.position;
  const double t = moves.view.at.time (at.x);
  const auto best = hit (at);
  if (e.mods.isShiftDown()) {
    if (best) { const auto& clip = all[(size_t) best.part].clip; auto now = clip == working ? picked : std::set<size_t>(); if (! now.erase (best.point)) now.insert (best.point); pick (clip, now); return; }
    const auto* p = partAt (t);
    drag.emplace(); drag->at = at; drag->frame = juce::Rectangle<float> (at, at); drag->clip = p ? p->clip : std::string (1, '?');
    return;
  }
  if (gain && ! best) {
    const auto* p = partAt (t);
    const auto* line = over (at);
    if (! p) { if (! e.mods.isCommandDown()) d.pick ({}); } else if (! d.isPicked (p->clip)) d.pick ({ p->clip });
    if (line) {
      if (! free()) return;
      pick (line->clip, {});
      drag.emplace(); drag->at = at; drag->clip = line->clip;
      drag->whole = Drag::Whole { t, number (*mv::at (d.song(), owner, id, *spec, *line, t)), 0, at.y, {} };
      return;
    }
  }
  const auto* p = best ? &all[(size_t) best.part] : partAt (t);
  if (! p) { if (hand) host.say ("Draw this inside a block of notes: the pedal and the wheels are kept with the notes."); return; }
  if (! free()) return;
  Drag x;
  x.clip = p->clip; x.from = p->from; x.to = p->to; x.at = at; x.points = p->points; x.lead = best.point;
  if (! best) {
    const auto v = value (at.y);
    auto [points, i] = mv::with (p->points, std::clamp (snap (t, e.mods), p->from, p->to - .001), v);
    x.points = std::move (points); x.lead = i; x.begun = true;
    d.begin();
    d.keep ([&] (Song& s) { mv::put (s, owner, id, x.clip, x.points); });
    made = juce::Time::getMillisecondCounter();
    drag = x; sync();
    pick (x.clip, { i });
  } else if (p->clip != working || ! picked.contains (best.point)) pick (p->clip, { best.point });
  drag = std::move (x);
  repaint();
}
void Curve::mouseDrag (const juce::MouseEvent& e) {
  if (! drag) return;
  auto& d = host.desk();
  if (drag->begun && ! d.holding()) { drag.reset(); return; } // it was given up
  if (drag->whole) { pull (e); return; }
  if (drag->frame) {
    drag->frame = juce::Rectangle<float> (drag->at, e.position);
    std::set<size_t> in;
    for (size_t k = 0; k < all.size(); k++) if (all[k].clip == drag->clip) for (size_t i = 0; i < all[k].points.size(); i++) if (drag->frame->expanded (.5f).contains (spot (k, i))) in.insert (i);
    pick (drag->clip, in);
    return;
  }
  if (! drag->moved && e.position.getDistanceFrom (drag->at) < 3) return;
  drag->moved = drag->shown = true;
  if (! drag->begun) { drag->begun = true; d.begin(); }
  moves.view.nudge (e.getEventRelativeTo (&moves.view).x);
  // mostly sideways or mostly up and down stays in line with where it was
  const auto& [t0, v0] = drag->points[drag->lead];
  drag->sideways = drag->sideways || std::abs (e.position.x - drag->at.x) >= 4;
  const double by = drag->sideways ? snap (t0 + (e.position.x - drag->at.x) / moves.view.at.pps, e.mods) - t0 : 0;
  shift (*drag, by, value (y (v0) + e.position.y - drag->at.y));
}
void Curve::shift (const Drag& x, double by, const Json& v) {
  const auto points = mv::shifted (*spec, x.points, { picked.begin(), picked.end() }, x.lead, by, v, x.from, x.to, gain ? mv::GAP : 0);
  host.desk().keep ([&] (Song& s) { mv::put (s, owner, id, x.clip, points); });
  sync();
}
/* The whole of a gain line, on all chosen blocks, until one of them can go no further. */
void Curve::pull (const juce::MouseEvent& e) {
  auto& d = host.desk();
  auto& w = *drag->whole;
  if (! drag->begun) {
    if (std::abs (e.position.y - drag->at.y) < 3) return;
    drag->begun = drag->shown = true;
    for (const auto& k : d.blocks()) if (const auto f = d.song().find (k); f && f->clip->sound && ! f->track->isFrozen()) w.items.emplace_back (f->track->id, *f->clip);
    d.begin();
  }
  w.by += (w.last - e.position.y) * (e.mods.isShiftDown() ? .15 : 1); w.last = e.position.y;
  const double high = getHeight() - 1 - 2. * EDGE, v = spec->value (spec->position (w.v) + w.by / high).get<double>();
  const double to = std::abs (spec->position (v) - spec->position (0.)) * high < 1 ? 0 : std::round (v * 10) / 10;
  double lo = 1e9, hi = -1e9;
  for (const auto& [track, was] : w.items) for (const auto& c : blocks::corners (was)) { lo = std::min (lo, c.dB); hi = std::max (hi, c.dB); }
  const double by = std::clamp (to - w.v, std::min (0., blocks::QUIETEST - lo), std::max (0., blocks::LOUDEST - hi));
  d.keep ([&] (Song& s) { for (const auto& [track, was] : w.items) blocks::setGain (*s.edit (track)->clip (was.id), was.gain + by); });
  moves.view.tools.bench.tellGain (drag->clip, w.items.size());
  sync();
}
void Curve::mouseUp (const juce::MouseEvent&) {
  if (! drag) return;
  const bool begun = drag->begun && host.desk().holding();
  drag.reset();
  if (begun) host.desk().end();
  sync();
}
void Curve::mouseMove (const juce::MouseEvent& e) {
  if (! gain) return;
  const auto best = hit (e.position);
  const bool edge = best && (best.point == 0 || best.point + 1 == all[(size_t) best.part].points.size());
  setMouseCursor (best && ! edge ? juce::MouseCursor::UpDownLeftRightResizeCursor : best || over (e.position) ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::CrosshairCursor);
}
void Curve::mouseDoubleClick (const juce::MouseEvent& e) {
  if (e.mods.isPopupMenu() || e.mods.isShiftDown()) return;
  const auto best = hit (e.position);
  if (! best) {
    const auto* p = over (e.position);
    if (! p || ! free()) return;
    const double t = moves.view.at.time (e.position.x);
    const auto clip = p->clip;
    const auto [points, i] = mv::with (p->points, t, *mv::at (host.desk().song(), owner, id, *spec, *p, t));
    drag.reset();
    if (give (clip, points)) pick (clip, { i });
    return;
  }
  if (made && juce::Time::getMillisecondCounter() - made < 900) return; // that was the press that made it
  drag.reset();
  pick (all[(size_t) best.part].clip, { best.point });
  remove();
}
void Curve::menu (const juce::MouseEvent& e) {
  const auto best = hit (e.position);
  const double t = moves.view.at.time (e.position.x);
  if (best && ! (all[(size_t) best.part].clip == working && picked.contains (best.point))) pick (all[(size_t) best.part].clip, { best.point });
  const auto n = picked.size();
  const auto some = n > 1 ? str (count (n, "point")) : juce::String ("point");
  const juce::Component::SafePointer<Curve> me (this);
  const auto go = [me] (auto f) { return [me, f] { if (me) f (*me); }; };
  juce::PopupMenu m;
  m.addSectionHeader (text());
  item (m, "Copy " + some, keysOf ('C'), n > 0, go ([] (Curve& c) { c.copy(); }));
  item (m, "Paste at the playhead", keysOf ('V'), moves.held.has_value(), go ([] (Curve& c) { c.paste (c.playhead()); }));
  if (moves.held) item (m, "Paste here", {}, true, go ([at = snap (t, {})] (Curve& c) { c.paste (at); }));
  m.addSeparator();
  item (m, "Select all points", keysOf ('A'), true, go ([t] (Curve& c) { c.selectAll (t); }));
  item (m, "Delete " + some, keysOf (juce::KeyPress::deleteKey), n > 0, go ([] (Curve& c) { c.remove(); }));
  if (! gain) { m.addSeparator(); item (m, "Delete the lane", {}, true, [&mo = moves, o = owner, i = id] { mo.drop (o, i); }); }
  host.open (m, 200);
}
bool Curve::keyPressed (const juce::KeyPress& k) {
  const auto m = k.getModifiers();
  const int c = juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) k.getKeyCode());
  if (m.isCommandDown()) {
    if (c == 'a') selectAll (playhead());
    else if (c == 'c') copy();
    else if (c == 'x') { if (copy()) remove(); }
    else if (c == 'v') paste (playhead());
    else return false;
    return true;
  }
  if (k.isKeyCode (juce::KeyPress::deleteKey) || k.isKeyCode (juce::KeyPress::backspaceKey)) { remove(); return true; }
  if (k.isKeyCode (juce::KeyPress::returnKey)) { add(); return true; }
  if (k.isKeyCode (juce::KeyPress::escapeKey)) { if (drag) { if (host.desk().holding()) host.desk().giveUp(); drag.reset(); sync(); return true; } if (picked.empty()) return false; clear(); return true; }
  const int across = k.isKeyCode (juce::KeyPress::rightKey) ? 1 : k.isKeyCode (juce::KeyPress::leftKey) ? -1 : 0, up = k.isKeyCode (juce::KeyPress::upKey) ? 1 : k.isKeyCode (juce::KeyPress::downKey) ? -1 : 0;
  if (! across && ! up) return false;
  if (across && (m.isAltDown() || picked.empty())) { step (across); return true; }
  const auto* p = part();
  if (! p || picked.empty() || ! free()) return true;
  Drag x;
  x.clip = p->clip; x.from = p->from; x.to = p->to; x.points = p->points; x.lead = *picked.begin();
  const auto& [t, v] = x.points[x.lead];
  const auto meter = host.desk().song().bars();
  double to = t;
  if (across) {
    const double near_ = 10 / moves.view.at.pps, one = meter.step (meter.at (t), near_);
    to = m.isShiftDown() ? t + across * .01 : host.desk().snap ? meter.snap (t + across * one, near_) : t + across * one;
  }
  Json next = v;
  if (up) {
    if (! spec->options.empty()) { const auto it = std::ranges::find (spec->options, v, &Option::value); const int n = (int) spec->options.size(), i = it == spec->options.end() ? 0 : (int) (it - spec->options.begin()); next = spec->options[(size_t) std::clamp (i + up, 0, n - 1)].value; }
    else if (spec->dial.step > 0) next = std::clamp (number (v) + up * spec->dial.step, spec->dial.min, spec->dial.max);
    else next = spec->value (spec->position (v) + up * (m.isShiftDown() ? .004 : .02));
  }
  host.desk().begin(); shift (x, to - t, next); host.desk().end();
  sync();
  return true;
}
void Curve::selectAll (double t) { const auto* p = part(); if (! p || p->points.empty() || (! p->clip.empty() && picked.empty())) p = partAt (t); if (! p) return; std::set<size_t> in; for (size_t i = 0; i < p->points.size(); i++) in.insert (i); pick (p->clip, in); }
void Curve::remove() {
  const auto* p = part();
  if (! p || picked.empty()) return;
  if (! hand && ! gain && picked.size() >= p->points.size()) { moves.drop (owner, id); return; }
  Points rest;
  for (size_t i = 0; i < p->points.size(); i++) if (! picked.contains (i)) rest.push_back (p->points[i]);
  const auto clip = p->clip;
  if (give (clip, rest)) clear();
}
/* A point at the playhead, on the curve. */
void Curve::add() {
  const double t = playhead();
  const auto* p = partAt (t);
  if (! p) return;
  const auto& s = host.desk().song();
  auto v = mv::at (s, owner, id, *spec, *p, t);
  if (! v) v = mv::read (s, owner, id);
  const auto clip = p->clip;
  const auto [points, i] = mv::with (p->points, t, *v);
  if (give (clip, points)) pick (clip, { i });
}
/* Goes to the next point, or the one before. */
void Curve::step (int by) {
  const auto* p = part();
  double t = playhead();
  if (p && ! picked.empty()) t = p->points[by > 0 ? *picked.rbegin() : *picked.begin()].first;
  struct One { double t; std::string clip; size_t i; };
  std::optional<One> best;
  for (const auto& q : all) for (size_t i = 0; i < q.points.size(); i++) if (const double x_ = q.points[i].first; by > 0 ? x_ > t + 1e-6 && (! best || x_ < best->t) : x_ < t - 1e-6 && (! best || x_ >= best->t)) best = One { x_, q.clip, i };
  if (! best) return;
  pick (best->clip, { best->i });
  if (const double at = x (best->t); at < 10 || at > getWidth() - 10) moves.view.scrollTo (best->t * moves.view.at.pps - getWidth() / 2., moves.view.at.top);
}
bool Curve::copy() {
  const auto* p = part();
  if (! p || picked.empty()) return false;
  moves.held = mv::copy (*spec, p->points, { picked.begin(), picked.end() });
  const bool one = picked.size() == 1;
  host.say ("Copied " + (one ? juce::String ("a point") : str (count (picked.size(), "point"))) + ". Paste puts " + (one ? "it" : "them") + " at the playhead.");
  return true;
}
/* Into this lane, which may be of another setting: then the points keep their height. */
void Curve::paste (double t) {
  const auto* p = partAt (t);
  if (! moves.held || ! p) return;
  const auto clip = p->clip;
  const auto now = mv::paste (*spec, p->points, *moves.held, t, p->to);
  if (! give (clip, now.points)) return;
  std::set<size_t> in;
  for (size_t i = 0; i < now.many; i++) in.insert (now.first + i);
  pick (clip, in);
}

// ----- drawing
void Curve::paint (juce::Graphics& g) {
  const auto& t = theme();
  const auto& song = host.desk().song();
  const auto& at = moves.view.at;
  const float w = (float) getWidth(), h = (float) getHeight() - 1;
  g.fillAll (t.lane);
  if (! spec) return;
  for (const auto& l : song.bars().lines (at.left / at.pps, (at.left + w) / at.pps, 14 / at.pps)) { g.setColour (l.level == 2 ? t.bar : t.beat); g.fillRect (juce::roundToInt (at.x (l.t)), 0, 1, (int) h); }
  if (const auto& l = song.loop; l.on && l.has()) { g.setColour (t.loop.withAlpha (.16f)); g.fillRect (juce::Rectangle<float>::leftTopRightBottom ((float) at.x (l.start), 0, (float) at.x (l.end), h)); }
  if (spec->middle()) { g.setColour (t.soft.withAlpha (.55f)); for (float x_ = -(float) std::fmod (at.left, 8.); x_ < w; x_ += 8) g.fillRect (x_, std::round (y (0.)), 4.f, 1.f); }
  const auto paint_ = paintOf (song, owner);
  for (const auto& p : all) paintPart (g, p, paint_);
  paintLive (g);
  if (drag && drag->frame) { juce::Path p, out; p.addRectangle (drag->frame->translated (.5f, .5f)); const float dashes[] { 4, 3 }; juce::PathStrokeType (1).createDashedStroke (out, p, dashes, 2); g.setColour (t.ink); g.fillPath (out); }
  else if (drag && drag->shown) bubble (g);
  if (hasKeyboardFocus (false)) { g.setColour (t.ink); g.drawRect (juce::Rectangle<float> (0, 0, w, h), 1.5f); }
  g.setColour (t.line); g.fillRect (0, getHeight() - 1, getWidth(), 1);
}
void Curve::paintPart (juce::Graphics& g, const Stretch& p, Colour paint_) {
  const auto& t = theme();
  const bool block = ! p.clip.empty();
  const float w = (float) getWidth(), h = (float) getHeight() - 1, a = (float) std::max (-2., x (p.from)), b = (float) (block ? std::min ((double) w + 2, x (p.to)) : w + 2);
  if (b <= a || b < 0 || a > w || (p.points.empty() && ! hand)) return;
  juce::Graphics::ScopedSaveState keep (g);
  if (block) { g.setColour (paint_.withAlpha (.3f)); g.fillRoundedRectangle (a, 1, b - a, h - 2, 5); g.reduceClipRegion (juce::Rectangle<float> (a, 0, b - a, h).getSmallestIntegerContainer()); }
  // the curve, from edge to edge. What is far away is left off
  juce::Path line;
  const bool steps = spec->hold();
  float last = y (hand ? Json (p.first) : p.points.front().second);
  line.startNewSubPath (a, last);
  float before = a;
  for (size_t i = 0; i < p.points.size(); i++) {
    const double x_ = x (p.points[i].first);
    const float to = y (p.points[i].second);
    if (x_ < a) { // where it crosses the edge of the view
      last = to;
      if (i + 1 < p.points.size() && ! steps) if (const double next = x (p.points[i + 1].first); next > a) { const float k = (float) ((a - x_) / std::max (1e-9, next - x_)); last = to + (y (p.points[i + 1].second) - to) * k; }
      line.clear(); line.startNewSubPath (a, last);
      continue;
    }
    if (x_ > b + 2) { if (! steps && x_ > before) { const float k = (float) ((b + 2 - before) / (x_ - before)); last += (to - last) * k; line.lineTo (b + 2, last); } break; }
    if (steps) line.lineTo ((float) x_, last);
    line.lineTo ((float) x_, to);
    last = to; before = (float) x_;
  }
  line.lineTo (b + 2, last);
  auto area = line;
  const float base = spec->dial.bipolar && spec->middle() ? y (0.) : h;
  area.lineTo (b + 2, base); area.lineTo (a, base); area.closeSubPath();
  g.setColour (paint_.withAlpha (.38f)); g.fillPath (area);
  g.setColour (t.ink); g.strokePath (line, { 1.75f, juce::PathStrokeType::curved });
  const auto k = (size_t) (&p - all.data());
  float had = -99;
  for (size_t i = 0; i < p.points.size(); i++) {
    const auto at = spot (k, i);
    const bool on_ = p.clip == working && picked.contains (i);
    if (at.x < -8 || at.x > w + 8) continue;
    const bool small = ! on_ && at.x - had < 7; // where they crowd, a dot will do
    had = at.x;
    const float r = on_ ? 5.f : small ? 1.5f : 3.5f;
    const auto dot = juce::Rectangle<float> (2 * r, 2 * r).withCentre (at);
    g.setColour (on_ || small ? t.ink : t.ground); g.fillEllipse (dot);
    if (! small) { g.setColour (t.ink); g.drawEllipse (dot, 1.75f); }
  }
  // the gain of a chosen block, in its lower left corner, or above when the line runs there
  if (gain && host.desk().isPicked (p.clip) && b - a >= 84) if (const auto f = host.desk().song().find (p.clip)) {
    const auto text_ = str (blocks::sayGain (*f->clip)) + " dB";
    const float wide = textWidth (font (11), text_) + 10, from = std::max (a, 0.f);
    const bool low = std::ranges::any_of (std::array { 18.f, 18 + wide }, [&] (float d) { return y (blocks::dbAt (*f->clip, moves.view.at.time (from + d) - p.from)) > h - 22; });
    const juce::Rectangle<float> r (from + 18, low ? 3 : h - 17, wide, 14);
    g.setColour (t.ink); g.fillRoundedRectangle (r, 3);
    g.setColour (t.ground); g.setFont (font (11)); g.drawText (text_, r, juce::Justification::centred, false);
  }
}
/* What is being recorded, in red. */
void Curve::paintLive (juce::Graphics& g) {
  std::vector<std::pair<double, Json>> played;
  if (hand) { if (host.take().track() != owner) return; if (const auto* l = host.take().steered (*hand)) { played.emplace_back (l->front().first, 0.); for (const auto& [t, v] : *l) played.emplace_back (t, v); } }
  else if (const auto* h = host.pen().hold (owner, id); h && h->write) played = h->played;
  if (played.empty()) return;
  played.emplace_back (std::max (playhead(), played.back().first), played.back().second);
  juce::Path p;
  float last = 0;
  for (size_t i = 0; i < played.size(); i++) {
    const float x_ = (float) x (played[i].first), to = y (played[i].second);
    if (! i) p.startNewSubPath (x_, to); else { if (spec->hold()) p.lineTo (x_, last); p.lineTo (x_, to); }
    last = to;
  }
  g.setColour (HOT); g.strokePath (p, { 2.5f, juce::PathStrokeType::curved });
}
/* What the point in hand says. */
void Curve::bubble (juce::Graphics& g) {
  const auto& song = host.desk().song();
  std::optional<std::pair<double, Json>> q;
  for (const auto& p : all) if (p.clip == drag->clip) {
    if (drag->whole) { if (const auto v = mv::at (song, owner, id, *spec, p, drag->whole->t)) q.emplace (drag->whole->t, *v); }
    else if (drag->lead < p.points.size()) q = p.points[drag->lead];
  }
  if (! q) return;
  const auto& t = theme();
  const auto words = str (spec->say (q->second)) + ", " + str (song.bars().say (q->first)).toLowerCase();
  const float w = textWidth (font (11.5f), words) + 12, x_ = (float) x (q->first), from = x_ + 12 + w > (float) getWidth() ? x_ - 12 - w : x_ + 12;
  const juce::Rectangle<float> r (from, std::clamp (y (q->second) - 9, 1.f, (float) getHeight() - 20), w, 18);
  g.setColour (t.ink); g.fillRoundedRectangle (r, 4);
  g.setColour (t.ground); g.setFont (font (11.5f)); g.drawText (words, r, juce::Justification::centred, false);
}

} // namespace ui
