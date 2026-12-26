#include "Effects.h"
#include "Shell.h"

namespace ui {

using namespace daw::edit;
using daw::Json;

namespace { constexpr int SIDE = 216, TALL = 30, HEAD = 26; }

std::optional<double> moving (const Desk& d, const std::string& strip, const std::string& id, const Dial& dial) {
  const auto* t = strip.empty() ? nullptr : d.song().strip (strip);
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

// ---------- the chain
struct Effects::Row : juce::Component {
  Row (Effects& v, std::string i, juce::String n) : view (v), id (std::move (i)), name (std::move (n)) { setTitle (name); setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (false); setRepaintsOnMouseActivity (true); }
  void paint (juce::Graphics& g) override;
  void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) view.host.routing().effectMenu (view.strip(), id); }
  void mouseDrag (const juce::MouseEvent&) override;
  void mouseUp (const juce::MouseEvent&) override;
  bool keyPressed (const juce::KeyPress&) override;
  void focusGained (FocusChangeType) override { repaint(); }
  void focusLost (FocusChangeType) override { repaint(); }
  Effects& view;
  const std::string id;
  const juce::String name;
  bool on_ = true, now = false;
};
struct Effects::Chain : juce::Component {
  explicit Chain (Effects& v) : view (v) {}
  void paint (juce::Graphics& g) override {
    const auto c = findColour (on, true);
    g.setColour (c); g.fillRect (9, TALL / 2, 3, getHeight() - TALL);
    for (const auto& [text, y] : { std::pair { &from, 0 }, { &to, getHeight() - TALL } }) {
      g.fillEllipse (6, (float) y + TALL / 2.f - 4.5f, 9, 9);
      g.setFont (font (13)); g.drawText (*text, 24, y, getWidth() - 26, TALL, juce::Justification::centredLeft, true);
    }
    if (at >= 0) { g.setColour (c); g.fillRoundedRectangle (22, (float) (TALL + at * TALL) - 1.5f, (float) getWidth() - 24, 3, 1.5f); }
  }
  int placeAt (int y) const { return std::clamp ((y - TALL + TALL / 2) / TALL, 0, (int) rows.size()); }
  Effects& view;
  juce::String from, to;
  std::vector<std::unique_ptr<Row>> rows;
  int at = -1; // where the one that is dragged would go
  bool given = false;
  std::string focus;
};
void Effects::Row::paint (juce::Graphics& g) {
  const auto c = findColour (on, true), other = findColour (off, true), paper_ = view.paper;
  const juce::Rectangle<float> lamp (1, TALL / 2.f - 9.5f, 19, 19);
  g.setColour (c); g.fillEllipse (lamp); g.setColour (paper_); g.fillEllipse (lamp.reduced (3)); if (on_) { g.setColour (c); g.fillEllipse (lamp.reduced (5)); }
  const auto r = getLocalBounds().withTrimmedLeft (26).reduced (1, 2).toFloat();
  if (now) { g.setColour (c); g.fillRoundedRectangle (r, 7); } else if (isMouseOver()) { g.setColour (c.withAlpha (.1f)); g.fillRoundedRectangle (r, 7); }
  g.setColour (c); g.drawRoundedRectangle (r.reduced (.75f), 7, 1.5f);
  g.setColour (now ? other : c); const auto f = font (13, Weight::bold); g.setFont (f);
  const auto text = getLocalBounds().withTrimmedLeft (35).withTrimmedRight (18);
  g.drawText (name, text, juce::Justification::centredLeft, true);
  if (! on_) g.fillRect ((float) text.getX(), TALL / 2.f, std::min (textWidth (f, name), (float) text.getWidth()), 1.4f);
  if (view.chain->rows.size() > 1) for (int i = 0; i < 6; i++) g.fillEllipse ((float) getWidth() - 15 + (float) (i % 2) * 4, TALL / 2.f - 5 + (float) (i / 2) * 4, 2.2f, 2.2f);
  if (hasKeyboardFocus (false)) g.drawRoundedRectangle (r.reduced (3.5f), 4, 1.2f);
}
void Effects::Row::mouseDrag (const juce::MouseEvent& e) {
  auto& c = *view.chain;
  if (e.mods.isPopupMenu() || c.given || e.getMouseDownX() < 22 || c.rows.size() < 2 || (c.at < 0 && e.getDistanceFromDragStart() < 5)) return;
  c.at = c.placeAt (e.getEventRelativeTo (&c).y);
  c.repaint();
}
void Effects::Row::mouseUp (const juce::MouseEvent& e) {
  auto& c = *view.chain;
  const bool given = std::exchange (c.given, false);
  const int to = std::exchange (c.at, -1);
  c.repaint();
  if (e.mods.isPopupMenu() || given) return;
  if (to >= 0) {
    const int was = (int) (std::ranges::find (c.rows, id, [] (const auto& r) { return r->id; }) - c.rows.begin()), at = to > was ? to - 1 : to;
    view.choose (view.strip(), id);
    if (at != was) view.host.routing().move (view.strip(), id, view.strip(), at); else view.sync();
  } else if (! contains (e.getPosition())) {}
  else if (e.getMouseDownX() < 22) view.host.routing().flip (view.strip(), id);
  else { view.choose (view.strip(), id); view.sync(); }
}
bool Effects::Row::keyPressed (const juce::KeyPress& k) { // the same by keyboard: Alt and an arrow moves it
  const int by = k.isKeyCode (juce::KeyPress::upKey) ? -1 : k.isKeyCode (juce::KeyPress::downKey) ? 1 : 0;
  if (by && k.getModifiers().isAltDown()) { view.chain->focus = id; view.choose (view.strip(), id); view.host.routing().shift (view.strip(), id, by); return true; }
  if (k.isKeyCode (juce::KeyPress::returnKey)) { view.choose (view.strip(), id); view.sync(); return true; }
  if (k.isKeyCode (juce::KeyPress::spaceKey)) { view.host.routing().flip (view.strip(), id); return true; }
  return false;
}

// ---------- the view
Effects::Effects (Host& h, bool m) : settings ({
    [this] (const std::string& id) { const auto* e = now(); return e ? valueOf (e->type, *e->data, id) : Json(); },
    [this] (const std::string& id, const Json& v) { host.desk().adjust (shown + "." + id, [&] (Song& s) { if (auto* e = effectOf (s, strip(), shown)) setField (e->type, e->data.edit(), id, v); }); },
    [this] (const Field& f) { return moving (host.desk(), strip(), "fx." + shown + "." + f.id, f.dial); },
    [this] (const juce::String& label) { host.say (label + " follows its automation."); } }),
  host (h), main (m), chain (std::make_unique<Chain> (*this)) {
  setTitle (main ? "Master effects" : "Effects"); setOpaque (true);
  for (auto* v : { &left, &right }) { v->setScrollBarsShown (true, false); addAndMakeVisible (*v); }
  left.setViewedComponent (chain.get(), false); right.setViewedComponent (&settings, false);
  for (juce::Component* c : std::initializer_list<juce::Component*> { &add, &preset, &remove }) addAndMakeVisible (c);
  add.setButtonText ("Add an effect"); add.arrow = add.strong = preset.arrow = preset.strong = true;
  add.onClick = [this] { host.routing().effects (strip(), add); };
  preset.onClick = [this] { presets(); };
  remove.size = 12.5f; remove.onClick = [this] { host.routing().remove (strip(), shown); };
}
Effects::~Effects() = default;

std::vector<Field> Effects::fields() const {
  const auto* e = now();
  if (! e) return {};
  auto out = fieldsOf (e->type, *e->data);
  const auto& s = host.desk().song();
  for (auto& f : out) if (f.heeds) for (const auto* list : { &s.tracks, &s.buses }) for (const auto& t : *list) if (t->id != strip()) f.options.push_back ({ t->id, t->name });
  return out;
}
void Effects::sync() {
  if (! isVisible()) return;
  const auto& s = host.desk().song();
  const auto id = strip();
  const auto* t = main ? nullptr : s.strip (id);
  if (! main && ! t) return;
  paper = main ? MASTER : paperOf (*t);
  if (main) tint (*this, MASTER); else tint (*this, *t);
  title = str (s.stripName (id));
  const auto& list = chainOf (s, id);
  auto had = chosen.find (id);
  const auto* e = had == chosen.end() ? nullptr : effectOf (s, id, had->second);
  if (! e && ! list.empty()) e = &list[0];
  if (const auto next = e ? e->id : std::string(); next != shown || id != about) { settings.clear(); shown = next; about = id; right.setViewPosition (0, 0); }

  const auto names = effectNames (list);
  auto& c = *chain;
  int comers = 0;
  for (const auto* all : { &s.tracks, &s.buses }) for (const auto& x : *all) comers += x->to == id || sendOf (*x, id);
  c.from = main ? "All tracks" : t->bus ? str (count ((size_t) comers, "track")) : str (kindName (t->type));
  c.to = main ? "Master volume" : "Pan and volume";
  if (! std::ranges::equal (c.rows, list, {}, [] (const auto& r) { return std::string_view (r->id); }, [] (const auto& x) { return std::string_view (x.id); }) || ! std::ranges::equal (c.rows, names, {}, [] (const auto& r) { return r->name; }, [] (const auto& x) { return str (x); })) {
    c.rows.clear();
    for (size_t i = 0; i < list.size(); i++) { c.rows.push_back (std::make_unique<Row> (*this, list[i].id, str (names[i]))); c.addAndMakeVisible (*c.rows.back()); }
  }
  for (size_t i = 0; i < list.size(); i++) { auto& r = *c.rows[i]; r.on_ = list[i].on; r.now = r.id == shown; }
  if (! c.focus.empty()) { for (const auto& r : c.rows) if (r->id == c.focus) r->grabKeyboardFocus(); c.focus.clear(); }
  none = e ? juce::String() : main ? "The master has no effects. Add one to shape the whole mix." : t->fx ? "This effects bus has no effects, so nothing comes out of it. Add one." : juce::String ("This ") + (t->bus ? "bus" : "track") + " has no effects. Its sound goes straight to pan and volume.";
  preset.setVisible (e && ! presetsOf (e->type).empty()); remove.setVisible (e != nullptr); right.setVisible (e != nullptr);
  if (e) {
    size_t i = 0; while (list[i].id != shown) i++;
    remove.setButtonText ("Delete " + str (names[i])); remove.setTitle (remove.getButtonText());
    const auto name = e->data->is_object() ? e->data->value ("preset", std::string()) : std::string();
    preset.say (name.empty() ? "Presets" : str (name));
  }
  settings.show (fields());
  arrange();
  repaint(); c.repaint();
}
void Effects::follow() {
  if (! isVisible()) return;
  const auto* t = main ? nullptr : host.desk().song().strip (strip());
  if (const auto& lanes = t ? t->lanes : host.desk().song().lanes; lanes->is_array() && ! lanes->empty()) settings.sync();
}
void Effects::presets() {
  const auto* e = now();
  if (! e) return;
  const auto& all = presetsOf (e->type);
  const auto name = e->data->is_object() ? e->data->value ("preset", std::string()) : std::string();
  juce::PopupMenu m, sub;
  std::string group;
  const bool apart = all.size() > 20;
  const auto close = [&] { if (apart && sub.getNumItems()) m.addSubMenu (group.empty() ? juce::String ("Other") : str (group), sub); sub.clear(); };
  for (const auto& p : all) {
    if (p.group != group) { close(); group = p.group; if (! apart) m.addSectionHeader (str (group)); }
    item (apart && ! group.empty() ? sub : m, str (p.name), {}, true, [this, p, id = shown, on_ = strip()] {
      host.desk().change ([&] (Song& s) { const auto* t = on_.empty() ? nullptr : s.strip (on_); const bool wet = t && t->fx; if (auto* x = effectOf (s, on_, id)) usePreset (*x, p, wet); });
    }, p.name == name);
  }
  close();
  host.open (m, preset.getWidth(), &preset);
}
bool Effects::drop() { if (chain->at < 0) return false; chain->at = -1; chain->given = true; chain->repaint(); return true; }

void Effects::arrange() {
  auto& c = *chain;
  c.setSize (left.getMaximumVisibleWidth(), TALL * (2 + (int) c.rows.size()));
  for (size_t i = 0; i < c.rows.size(); i++) c.rows[i]->setBounds (0, TALL * (int) (i + 1), c.getWidth() - 2, TALL);
  settings.arrange (std::max (200, right.getWidth() - 12));
}
void Effects::resized() {
  auto r = getLocalBounds().reduced (12, 8);
  auto side = r.removeFromLeft (SIDE - 12);
  side.removeFromTop (HEAD);
  auto foot = side.removeFromBottom (26); side.removeFromBottom (6);
  add.setBounds (foot.removeFromLeft (102)); foot.removeFromLeft (5); remove.setBounds (foot);
  left.setBounds (side);
  r.removeFromLeft (16);
  preset.setBounds (r.removeFromTop (24).withWidth (220)); r.removeFromTop (8);
  right.setBounds (r);
  arrange();
}
void Effects::paint (juce::Graphics& g) {
  g.fillAll (paper);
  g.setColour (findColour (on)); g.setFont (font (17, Weight::bold));
  g.drawText (title, 12, 8, SIDE - 16, HEAD - 4, juce::Justification::centredLeft, true);
  if (none.isNotEmpty()) { g.setFont (font (15, Weight::bold)); g.drawFittedText (none, getLocalBounds().withTrimmedLeft (SIDE + 20).reduced (20), juce::Justification::centred, 3); }
}

} // namespace ui
