#include "Effects.h"
#include "Shell.h"

namespace ui {

using namespace daw::edit;
using daw::Json;

std::optional<daw::Json> led (Host& h, const std::string& strip, const std::string& lane) {
  const auto [owner, id] = moving::laneFor (strip, lane);
  return moving::now (h.desk().song(), owner, id, h.desk().player.position());
}
namespace { constexpr int SIDE = 216, HEAD = 26, LINE = 27, COLUMN = 148, BETWEEN = 20; }

std::optional<double> moving (const Desk& d, const std::string& strip, const std::string& id, const Dial& dial) {
  const auto* t = strip.empty() ? nullptr : d.at (strip);
  if (! strip.empty() && ! t) return {};
  const auto& lanes = t ? t->lanes : d.song().lanes;
  if (! lanes->is_array()) return {};
  for (const auto& l : *lanes) if (l.is_object() && l.value ("id", std::string()) == id && l.contains ("points") && ! l["points"].empty()) {
    const auto& p = l["points"];
    const auto value = [&] (size_t i) { return p[i].is_array() && p[i].size() > 1 && p[i][1].is_number() ? p[i][1].get<double>() : p[i].is_array() && p[i].size() > 1 && p[i][1].is_boolean() ? (double) p[i][1].get<bool>() : dial.standard; };
    const auto time = [&] (size_t i) { return p[i].is_array() && ! p[i].empty() && p[i][0].is_number() ? p[i][0].get<double>() : 0; };
    const double at = d.player.position();
    size_t i = 0;
    while (i < p.size() && time (i) <= at) i++;
    if (i == 0) return value (0);
    if (i == p.size() || time (i) <= time (i - 1)) return value (i - 1);
    const double k = (at - time (i - 1)) / (time (i) - time (i - 1));
    return dial.value (dial.position (value (i - 1)) * (1 - k) + dial.position (value (i)) * k);
  }
  return {};
}

// ---------- all kinds of effects, by what they are for
struct Effects::Kinds : juce::Component {
  struct Kind : juce::Button {
    Kind (const juce::String& n) : juce::Button (n) { setMouseClickGrabsKeyboardFocus (false); }
    void paintButton (juce::Graphics& g, bool over, bool down) override {
      const auto c = findColour (on, true);
      const auto r = getLocalBounds().toFloat();
      if (over || down) { g.setColour (c.withAlpha (down ? .2f : .11f)); g.fillRoundedRectangle (r, 6); }
      g.setColour (c); g.setFont (font (13.5f)); g.drawText (getButtonText(), getLocalBounds().withTrimmedLeft (8), juce::Justification::centredLeft, true);
      if (hasKeyboardFocus (false)) g.drawRoundedRectangle (r.reduced (1), 5, 1.2f);
    }
  };
  struct Group { juce::String name; std::vector<std::unique_ptr<Kind>> list; juce::Rectangle<int> at {}; };
  explicit Kinds (Effects& v) : view (v) {
    static const std::vector<std::pair<const char*, std::vector<std::string_view>>> order { { "Tone", { "eq", "graphic" } }, { "Level", { "gain", "compressor", "multiband", "gate", "maximizer" } }, { "Stereo and phase", { "width", "phase", "debleed" } },
      { "Color", { "saturation", "distortion" } }, { "Space", { "reverb", "space", "delay" } }, { "Movement", { "envelope", "phaser", "flanger", "chorus", "rotary", "ring" } } };
    std::vector<std::string> seen;
    const auto add = [&] (Group& g, const std::pair<std::string, std::string>& kind) {
      auto b = std::make_unique<Kind> (str (kind.second));
      b->onClick = [this, type = kind.first] { view.host.routing().add (view.strip, type); };
      addAndMakeVisible (*b); g.list.push_back (std::move (b)); seen.push_back (kind.first);
    };
    for (const auto& [name, types] : order) {
      Group g { name, {} };
      for (const auto& t : types) for (const auto& k : effectKinds()) if (k.first == t) add (g, k);
      if (! g.list.empty()) groups.push_back (std::move (g));
    }
    Group rest { "Other", {} };
    for (const auto& k : effectKinds()) if (std::ranges::find (seen, k.first) == seen.end()) add (rest, k);
    if (! rest.list.empty()) groups.push_back (std::move (rest));
  }
  void arrange (int wide) {
    const int many = std::clamp ((wide + BETWEEN) / (COLUMN + BETWEEN), 1, (int) groups.size()), one = std::min (190, (wide + BETWEEN) / many - BETWEEN);
    int y = 0, high = 0, i = 0;
    for (auto& g : groups) {
      if (i == many) { i = 0; y += high + 16; high = 0; }
      const int x = i++ * (one + BETWEEN);
      int down = y + 31;
      for (const auto& b : g.list) { b->setBounds (x, down, one, LINE); down += LINE; }
      g.at = { x, y, one, down - y }; high = std::max (high, down - y);
    }
    setSize (wide, y + high + 4);
  }
  void paint (juce::Graphics& g) override {
    const auto c = findColour (on, true);
    g.setColour (c); g.setFont (font (13.5f, Weight::bold));
    for (const auto& x : groups) { g.fillRect (x.at.withHeight (2)); g.drawText (x.name, x.at.withTrimmedTop (6).withHeight (20).withTrimmedLeft (8), juce::Justification::centredLeft, true); }
  }
  Effects& view;
  std::vector<Group> groups;
};
/* Turns the effect on and off. */
struct Effects::Power : juce::Button {
  Power() : juce::Button ("On") { setMouseClickGrabsKeyboardFocus (false); }
  void paintButton (juce::Graphics& g, bool over, bool) override {
    const auto c = findColour (on, true);
    const auto r = getLocalBounds().toFloat().withSizeKeepingCentre (19, 19);
    g.setColour (c); g.drawEllipse (r.reduced (1), 2);
    if (getToggleState()) g.fillEllipse (r.reduced (5)); else if (over) { g.setColour (c.withAlpha (.3f)); g.fillEllipse (r.reduced (5)); }
    if (hasKeyboardFocus (false)) { g.setColour (c); g.drawEllipse (getLocalBounds().toFloat().reduced (.6f), 1.2f); }
  }
};

// ---------- the view
Effects::Effects (Host& h) : settings ({
    [this] (const std::string& id) { const auto* e = now(); return e ? valueOf (e->type, *e->data, id) : Json(); },
    [this] (const std::string& id, const Json& v) { host.desk().adjust (open + "." + id, [&] (Song& s) { if (auto* e = effectOf (s, strip, open)) setField (e->type, e->data.edit(), id, v); }); },
    [this] (const Field& f) { return led (host, strip, "fx." + open + "." + f.id); },
    [this] (const Field& f, bool now) { const auto lane = "fx." + open + "." + f.id; return now ? may (host, strip, lane, str (f.label)) : ! stuck (host, strip, lane, str (f.label)); },
    [this] (const Field& f) { return ! host.pen().could (strip, "fx." + open + "." + f.id); } }),
  host (h), kinds (std::make_unique<Kinds> (*this)), power (std::make_unique<Power>()) {
  setTitle ("Effect"); setOpaque (true); presets.setTitle ("Presets");
  for (auto* v : { &left, &right, &all }) { v->setScrollBarsShown (true, false); addAndMakeVisible (*v); }
  left.setViewedComponent (&presets, false); right.setViewedComponent (&settings, false); all.setViewedComponent (kinds.get(), false);
  addAndMakeVisible (*power); addAndMakeVisible (remove);
  power->onClick = [this] { host.routing().flip (strip, open); };
  presets.pick = [this] (const Preset& p) {
    host.desk().change ([&] (Song& s) { const auto* t = strip.empty() ? nullptr : host.desk().at (strip); const bool wet = t && t->fx; if (auto* x = effectOf (s, strip, open)) usePreset (*x, p, wet); });
    advise (p);
  };
  remove.size = 12.5f; remove.onClick = [this] { host.routing().remove (strip, open); };
}
Effects::~Effects() = default;

/* What is left to do after a preset. */
void Effects::advise (const Preset& p) {
  const auto* e = now();
  if (! e) return;
  const auto& s = host.desk().song();
  const auto key = e->data->is_object() ? e->data->value ("key", std::string()) : std::string();
  const bool others = s.tracks.size() + s.buses.size() > 1, has = ! key.empty() && host.desk().at (key);
  if (e->type == "debleed" && ! has) host.say (others ? "Now choose the other microphone under Take out." : "This needs another track to take out.");
  if (e->type == "envelope" && p.group == "With another track" && ! has) host.say (others ? "Now choose the track it reacts to under Other track." : "This one needs another track to react to.");
  if (e->type == "envelope" && p.group == "Wah pedal" && valueOf ("envelope", *e->data, "wobble") == 0) host.say ("Drag the pink point to play the pedal. With Write on, the moves are recorded while the song plays.");
}
std::vector<Field> Effects::fields() const {
  const auto* e = now();
  if (! e) return {};
  auto out = fieldsOf (e->type, *e->data);
  const auto& s = host.desk().song();
  for (auto& f : out) if (f.heeds) {
    for (const auto* list : { &s.tracks, &s.buses }) for (const auto& t : *list) if (t->id != Place (strip).track) f.options.push_back ({ t->id, t->name }); // a drum does not hear its own track, which it is a part of
    for (const auto& t : s.tracks) if (! t->isFrozen()) for (const auto& id : drumStrips (*t)) if (id != strip) f.options.push_back ({ id, t->name + ": " + host.desk().at (id)->name });
  }
  if (view) {
    std::erase_if (out, [&] (const Field& f) { return ! view->shows (f); });
    if (e->type == "eq" || e->type == "multiband" || e->type == "width") { // the picked band first
      for (auto& f : out) if (f.group.empty()) f.group = "All bands";
      std::ranges::stable_partition (out, [] (const Field& f) { return f.group != "All bands"; });
    }
  }
  return out;
}
/* Has the picture of what is open, or none. */
void Effects::look() {
  const auto* e = isVisible() ? now() : nullptr;
  if (e && subject && subject->id == e->id && subject->strip == strip && subject->type == e->type) return;
  view.reset(); subject.reset();
  if (e) {
    subject = std::make_unique<Subject> (host, strip, e->id);
    view = pictureOf (*subject);
    if (view) {
      addAndMakeVisible (*view); if (auto* h = view->head()) addAndMakeVisible (*h);
      view->picking = [this] { settings.show (fields()); right.setViewPosition (0, 0); resized(); };
    }
  }
}
void Effects::show (const std::string& s, bool offer) {
  strip = s; adding = offer;
  const auto& list = chainOf (host.desk().song(), strip);
  auto& last = chosen[strip];
  auto it = std::ranges::find (list, last.id, &Fx::id);
  if (it == list.end() && ! list.empty()) it = list.begin() + (std::ptrdiff_t) std::min (last.place, list.size() - 1);
  if (it != list.end()) last = { it->id, (size_t) (it - list.begin()) };
  const auto next = adding || it == list.end() ? std::string() : it->id;
  if (next != open || strip != about) { settings.clear(); open = next; about = strip; right.setViewPosition (0, 0); }
}
void Effects::visibilityChanged() { if (! isVisible()) { view.reset(); subject.reset(); host.desk().player.glass.leave (open); } }
void Effects::sync() {
  if (! isVisible()) return;
  look();
  const auto& s = host.desk().song();
  const auto* t = strip.empty() ? nullptr : host.desk().at (strip);
  if (! strip.empty() && ! t) return;
  paper = t ? paperOf (*t) : MASTER;
  if (t) tint (*this, *t); else tint (*this, MASTER);
  const auto& list = chainOf (s, strip);
  const auto* e = now();
  for (juce::Component* c : std::initializer_list<juce::Component*> { &left, &right, power.get(), &remove }) c->setVisible (e != nullptr);
  all.setVisible (! e);
  note.clear();
  if (e) {
    const auto names = effectNames (list);
    name = str (names[(size_t) (e - list.data())]);
    power->setToggleState (e->on, juce::dontSendNotification); power->setTitle (name + " on"); remove.setTitle ("Delete " + name);
    const auto preset = e->data->is_object() ? e->data->value ("preset", std::string()) : std::string();
    const auto& known = presetsOf (e->type);
    const bool from = std::ranges::find (known, preset, &Preset::name) != known.end();
    note = ! daw::knowsEffect (e->type) ? juce::String ("This app can't play it yet, so the sound goes past it.") : known.empty() ? juce::String() : from ? str (preset) : juce::String ("Your own setting");
    left.setVisible (! known.empty());
    resized(); // the list begins below the note
    presets.show (known, {}, from ? preset : std::string());
  } else {
    name = "Add an effect";
    if (list.empty()) note = t && t->fx ? juce::String ("This effects bus has no effects, so nothing comes out of it.") : (t ? str (t->name) : juce::String ("The master")) + " has no effects yet.";
  }
  if (view) view->sync();
  if (view) host.desk().player.glass.look (open, view->beside()); else host.desk().player.glass.leave (open);
  settings.knobsFirst = e && view && (e->type == "eq" || e->type == "multiband" || e->type == "gate" || e->type == "envelope" || e->type == "debleed" || e->type == "width");
  settings.show (fields());
  resized();
  repaint(); kinds->repaint(); presets.repaint();
}
void Effects::follow() {
  if (! isVisible()) return;
  if (view && now()) view->follow();
  const auto* t = strip.empty() ? nullptr : host.desk().at (strip);
  if (const auto& lanes = t ? t->lanes : host.desk().song().lanes; lanes->is_array() && ! lanes->empty()) settings.sync();
}
void Effects::arrange() {
  settings.arrange (std::max (200, right.getWidth() - 12));
  presets.setSize (std::max (60, left.getWidth() - 12), std::max (60, presets.getHeight()));
  kinds->arrange (std::max (200, all.getWidth() - 12));
}
void Effects::resized() {
  auto r = getLocalBounds().reduced (12, 8);
  all.setBounds (r.withTrimmedTop (HEAD + (note.isEmpty() ? 8 : 30)));
  auto side = r.removeFromLeft (SIDE - 12);
  power->setBounds (side.removeFromTop (HEAD).removeFromLeft (23));
  side.removeFromTop (daw::edit::effectOf (host.desk().song(), strip, open) && note.length() > 40 ? 46 : 30);
  auto foot = side.removeFromBottom (26); side.removeFromBottom (6);
  remove.setBounds (foot.withWidth (84));
  left.setBounds (side);
  r.removeFromLeft (16);
  if (view) { // as much as the picture leaves, and no less than the settings need
    auto knobs = r.removeFromRight (std::clamp (r.getWidth() * 34 / 100, 264, 384));
    r.removeFromRight (14);
    view->setBounds (r);
    if (auto* h = view->head()) { h->setBounds (knobs.removeFromTop (view->headTall (knobs.getWidth())).withTrimmedRight (12)); h->resized(); }
    r = knobs;
  }
  right.setBounds (r);
  arrange();
}
void Effects::paint (juce::Graphics& g) {
  g.fillAll (paper);
  const auto c = findColour (on);
  g.setColour (c);
  if (open.empty()) {
    g.setFont (font (17, Weight::bold)); g.drawText (name, 12, 8, getWidth() - 24, HEAD, juce::Justification::centredLeft, true);
    g.setFont (font (13.5f)); g.drawText (note, 12, 8 + HEAD, getWidth() - 24, 20, juce::Justification::centredLeft, true);
    return;
  }
  g.setFont (font (17, Weight::bold)); g.drawFittedText (name, 41, 8, SIDE - 45, HEAD, juce::Justification::centredLeft, 1, .8f);
  const int high = left.getY() - 8 - HEAD - 10;
  g.setFont (font (13, Weight::bold)); g.drawFittedText (note, 12, 8 + HEAD, SIDE - 14, high, juce::Justification::centredLeft, 2, .9f);
  g.fillRect (12, left.getY() - 8, SIDE - 12, 2);
}

} // namespace ui
