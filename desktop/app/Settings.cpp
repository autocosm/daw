#include "Settings.h"

namespace ui {

using namespace daw::edit;
using daw::Json;

namespace {
  constexpr int CELL = 62, TALL = 76, BETWEEN = 20, HEAD = 20;
  bool alike (const Field& a, const Field& b) {
    return a.id == b.id && a.label == b.label && a.dial.min == b.dial.min && a.dial.max == b.dial.max && a.options.size() == b.options.size() && std::ranges::equal (a.options, b.options, [] (const auto& x, const auto& y) { return x.value == y.value && x.label == y.label; });
  }
}

Json Settings::now (const Field& f) const { if (source.moving) if (auto v = source.moving (f)) return std::move (*v); return source.get (f.id); }

void Settings::show (const std::vector<Field>& list) {
  std::map<std::string, Item> next;
  for (const auto& f : list) {
    if (const auto had = items.find (f.id); had != items.end() && alike (had->second.field, f)) { had->second.field.group = f.group; next[f.id] = std::move (had->second); continue; }
    Item x;
    x.field = f;
    const auto id = f.id;
    if (! f.options.empty()) {
      juce::StringArray names;
      std::vector<Json> values;
      for (const auto& o : f.options) { names.add (str (o.label)); values.push_back (o.value); }
      x.choice = std::make_unique<OneOf> (str (f.label), names, [this, f, values] { const auto it = std::ranges::find (values, now (f)); return it == values.end() ? -1 : (int) (it - values.begin()); }, [this, f, values] (int i) {
        if (i < 0 || i >= (int) values.size()) return;
        if (source.turn && ! source.turn (f, true)) { sync(); return; }
        source.set (f.id, values[(size_t) i]);
      }, std::ranges::all_of (values, [] (const Json& v) { return v.is_string() && OneOf::isWave (v.get<std::string>()); }) ? 2000 : 250);
      if (std::ranges::all_of (values, [] (const Json& v) { return v.is_string() && OneOf::isWave (v.get<std::string>()); })) { std::vector<std::string> kinds; for (const auto& v : values) kinds.push_back (v.get<std::string>()); x.choice->waves (kinds, f.label == f.group); }
    } else {
      x.knob = std::make_unique<Knob> (f.dial, Handle {
        [this, f] { const auto v = now (f); return v.is_number() ? v.get<double>() : v.is_boolean() ? (double) v.get<bool>() : f.dial.standard; },
        [this, f] (double v) { if (! source.turn || source.turn (f, true)) source.set (f.id, v); },
        [this, f] { return source.locked && source.locked (f); },
        [this, f] { if (source.turn) source.turn (f, false); } });
      x.knob->dial = 42;
      x.knob->setTitle (str (f.group.empty() ? f.label : f.group + ": " + f.label));
    }
    addAndMakeVisible (x.what());
    next[f.id] = std::move (x);
  }
  items = std::move (next);
  groups.clear();
  for (const auto& f : list) {
    const auto name = str (f.group);
    if (groups.empty() || groups.back().name != name) groups.push_back ({ name, {}, {} });
    auto& x = items[f.id];
    (x.knob ? groups.back().knobs : groups.back().choices).push_back (&x);
  }
  sync();
}
void Settings::sync() { for (auto& [id, x] : items) { if (x.knob) x.knob->sync(); else x.choice->sync(); } }

int Settings::arrange (int width) {
  int x = 0, y = 0, row = 0;
  for (auto& g : groups) {
    const int n = (int) g.knobs.size();
    // knobs in no more than two lines, as long as that fits
    const int most = std::max (1, width / CELL);
    int across = std::min (most, n < 4 ? n : (n + 1) / 2), choices = 0;
    for (const auto* c : g.choices) choices = std::max (choices, c->choice->wide());
    if (n == 0) { choices = 0; for (const auto* c : g.choices) choices += c->choice->wide() + 14; }
    if (knobsFirst) across = std::min (most, n);
    if (n > 8 && g.choices.size() > 2) across = std::min (most, std::max (across, 8));
    const int wide = std::min (width, std::max ({ across * CELL, choices, (int) textWidth (font (13, Weight::bold), g.name) + 4 }));
    if (x > 0 && x + wide > width) { x = 0; y += row + 12; row = 0; }
    int at = g.name.isEmpty() ? 6 : HEAD + 4, left = 0;
    const auto knobs = [&] { if (! n) return; across = std::max (1, wide / CELL >= n ? n : std::min (across, wide / CELL)); for (int i = 0; i < n; i++) g.knobs[(size_t) i]->knob->setBounds (x + i % across * CELL, y + at + i / across * TALL, CELL, TALL); at += (n + across - 1) / across * TALL; };
    if (knobsFirst) knobs();
    for (auto* c : g.choices) {
      const int w = std::min (wide, c->choice->wide());
      if (left > 0 && left + w > wide) { left = 0; at += OneOf::TALL + 5; }
      c->choice->setBounds (x + left, y + at, w, c->choice->tall());
      left += w + 14;
    }
    if (! g.choices.empty()) at += g.choices.back()->choice->tall() + 6;
    if (! knobsFirst) knobs();
    g.at = { x, y, wide, at };
    row = std::max (row, at); x += wide + BETWEEN;
  }
  setSize (width, y + row);
  repaint();
  return y + row;
}
void Settings::paint (juce::Graphics& g) {
  g.setColour (findColour (on, true)); g.setFont (font (13, Weight::bold));
  for (const auto& x : groups) { g.fillRect (x.at.withHeight (2)); g.drawText (x.name, x.at.withTrimmedTop (3).withHeight (HEAD), juce::Justification::centredLeft, true); }
}

} // namespace ui
