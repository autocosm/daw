#include "Load.h"

#include <cmath>
#include <ranges>

namespace ui {

using namespace daw::edit;

namespace {
  constexpr int WIDE = 360, PAD = 14, ROW = 25, TITLE = 26, HEAD = 24, MOST = 8; // `MOST`: how many are listed
  juce::String percent (double x) { return x < .01 ? juce::String ("<1%") : juce::String (juce::roundToInt (x * 100)) + "%"; }
}

// ---------- one strip
LoadBox::Row::Row (Host& h, std::string strip) : id (std::move (strip)), host (h) {
  ice.round = 5; ice.iconSize = 14; ice.fill = ICE; ice.fillInk = INK;
  ice.onClick = [this] { if (auto* box = findParentComponentOfClass<LoadBox>()) box->drawn = 0; host.freeze (id); };
  addChildComponent (ice);
}
void LoadBox::Row::sync (double c, double m) {
  const auto* t = host.desk().at (id);
  cost = c; most = m;
  name = t ? str (t->name) : juce::String ("Master"); color = ! t ? MASTER : t->color < 0 ? BUS : palette (t->color);
  setTitle (name + ", " + percent (cost));
  ice.setVisible (t && ! t->bus && (t->type != "audio" || t->isFrozen()));
  if (ice.isVisible()) showFreeze (ice, host, *t);
  repaint();
}
void LoadBox::Row::paint (juce::Graphics& g) {
  const auto& t = theme();
  auto r = getLocalBounds().withTrimmedRight (32);
  g.setFont (font()); g.setColour (t.ink);
  g.drawText (percent (cost), r.removeFromRight (40), juce::Justification::centredRight, false);
  g.drawText (name, r.removeFromLeft (128), juce::Justification::centredLeft, true);
  const auto bar = r.withTrimmedLeft (8).withSizeKeepingCentre (r.getWidth() - 8, 9).toFloat();
  g.setColour (t.level); g.fillRoundedRectangle (bar, 3);
  g.setColour (color); g.fillRoundedRectangle (bar.withWidth (std::max (3.f, bar.getWidth() * (float) std::clamp (cost / most, 0., 1.))), 3);
}

// ---------- the window
LoadBox::LoadBox (Host& h) : host (h) {
  setTitle ("Load");
  card.onClick = [this] { host.soundCard(); };
  addAndMakeVisible (card);
  sync();
  startTimerHz (30);
}
void LoadBox::timerCallback() {
  for (auto& r : rows) turnFreeze (r->ice);
  if (const auto now = juce::Time::getMillisecondCounter(); now - drawn > 480) { drawn = now; sync(); }
}
juce::TextLayout LoadBox::laid (const juce::String& words, bool soft) const {
  juce::AttributedString s;
  s.append (words, font(), soft ? theme().soft : theme().ink); s.setLineSpacing (2);
  juce::TextLayout l; l.createLayout (s, WIDE - 2 * PAD);
  return l;
}
void LoadBox::sync() {
  const auto& load = host.workload();
  const auto& song = host.desk().song();
  need = ! load.measured() ? juce::String ("Play the song to see what it asks of this computer.")
                           : "Making the sound takes " + percent (load.load()) + " of the time there is for it, and " + percent (load.busiest()) + " at its busiest. " + str (load.reason());
  std::vector<std::pair<double, std::string>> all;
  for (const auto& [id, cost] : load.costs()) if (cost > .0005 && (id.empty() || song.strip (id))) all.emplace_back (cost, id);
  std::ranges::sort (all, std::greater());
  if (all.size() > MOST) all.resize (MOST);
  std::vector<std::unique_ptr<Row>> now;
  for (const auto& [cost, id] : all) {
    const auto had = std::ranges::find_if (rows, [&] (const auto& r) { return r && r->id == id; });
    if (had != rows.end()) now.push_back (std::move (*had)); else { now.push_back (std::make_unique<Row> (host, id)); addAndMakeVisible (*now.back()); }
    now.back()->sync (cost, std::max (.05, all[0].first));
  }
  rows = std::move (now);
  int cold = 0;
  int64_t bytes = 0;
  for (const auto& t : song.tracks) if (t->isFrozen()) { cold++; bytes += weightOf (*t, host.desk().pool); }
  foot = (cold ? juce::String (cold) + (cold == 1 ? " track is" : " tracks are") + " frozen, using " + str (sizeText (bytes)) + " of the disk. " : juce::String()) + "Freezing a track lets its instruments rest. Its effects go on working.";
  const int list = rows.empty() ? 0 : HEAD + (int) rows.size() * ROW + 6;
  setSize (WIDE, PAD + TITLE + (int) std::ceil (laid (need, false).getHeight()) + 10 + list + (int) std::ceil (laid (foot, true).getHeight()) + 10 + 29 + PAD);
  resized(); repaint();
}
void LoadBox::resized() {
  int y = PAD + TITLE + (int) std::ceil (laid (need, false).getHeight()) + 10 + HEAD;
  for (auto& r : rows) { r->setBounds (PAD, y, getWidth() - 2 * PAD, ROW - 1); y += ROW; }
  const int w = (int) textWidth (font(), card.getButtonText()) + 28;
  card.setBounds (getWidth() - PAD - w, getHeight() - PAD - 29, w, 29);
}
void LoadBox::paint (juce::Graphics& g) {
  const auto& t = theme();
  auto r = getLocalBounds().reduced (PAD);
  g.setColour (t.ink); g.setFont (font (17, Weight::bold)); g.drawText ("Load", r.removeFromTop (TITLE).withTrimmedBottom (4), juce::Justification::centredLeft, false);
  const auto words = laid (need, false);
  words.draw (g, r.removeFromTop ((int) std::ceil (words.getHeight())).toFloat()); r.removeFromTop (10);
  if (! rows.empty()) {
    auto head = r.removeFromTop (HEAD);
    g.setColour (t.line); g.fillRect (head.withHeight (1));
    g.setColour (t.ink); g.setFont (font (13, Weight::bold)); g.drawText ("Heaviest tracks", head, juce::Justification::centredLeft, false);
    g.setColour (t.soft); g.setFont (font (12)); g.drawText ("of one processor core", head, juce::Justification::centredRight, false);
    r.removeFromTop ((int) rows.size() * ROW + 6);
  }
  laid (foot, true).draw (g, r.toFloat());
}

} // namespace ui
