#include "Ribbons.h"
#include "../edit/Load.h"

#include <cmath>

namespace ui {

using namespace daw::edit;

namespace {
  const Colour PALE { 0xffbdbac9 };
}

void Controls::show (Tool a, Tool b) {
  tool.icon = Tools::kind (a).icon; tool.name ("Tool: " + juce::String (Tools::kind (a).text));
  too.icon = Tools::kind (b).icon; too.name ("Tool while a key is held: " + juce::String (Tools::kind (b).text));
  tool.repaint(); too.repaint();
}

// ---------- the display
void Display::Project::paintButton (juce::Graphics& g, bool over, bool down) {
  const auto r = getLocalBounds().toFloat();
  if (over || down) { g.setColour (WHITE.withAlpha (.11f)); g.fillRoundedRectangle (r, 6); }
  auto t = getLocalBounds().reduced (6, 0);
  drawIcon (g, Icon::fold, t.removeFromRight (15).toFloat(), PALE);
  t.removeFromRight (8);
  const auto big = font (22, Weight::bold), small = font (12);
  if (state.isNotEmpty()) { g.setColour (PALE); g.setFont (small); g.drawText (state, t.removeFromRight ((int) std::ceil (textWidth (small, state)) + 1), juce::Justification::centredLeft, false); t.removeFromRight (8); }
  g.setColour (WHITE); g.setFont (big); g.drawText (name, t, juce::Justification::centredLeft, true);
}
int Display::Project::wide() const { return (int) std::ceil (textWidth (font (22, Weight::bold), name)) + (state.isEmpty() ? 0 : (int) std::ceil (textWidth (font (12), state)) + 9) + 37; }

void Display::Load::paintButton (juce::Graphics& g, bool over, bool) {
  if (over) { g.setColour (WHITE.withAlpha (.11f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 6); }
  auto r = getLocalBounds().reduced (6, 0);
  const auto bar_ = r.removeFromRight (60).withSizeKeepingCentre (60, 12).toFloat();
  g.setColour (PALE); g.setFont (font()); g.drawText ("Load", r, juce::Justification::centredLeft, false);
  g.setColour (Colour (0xff3a374a)); g.fillRoundedRectangle (bar_, 3);
  g.setColour (hot || load > .85 ? HOT : load > .6 ? SOLO : Colour (0xff8ecae6)); g.fillRoundedRectangle (bar_.withWidth ((float) std::clamp (load, 0., 1.) * bar_.getWidth()), 3);
}

double Display::Master::place() const { const double v = handle.get(); return v <= -60 ? 0 : Dial::volume.position (v); }
void Display::Master::put (double x) { handle.set (Dial::volume.value (x)); repaint(); }
void Display::Master::paint (juce::Graphics& g) {
  const auto r = getLocalBounds().toFloat();
  const auto bar_ = r.reduced (0, 6);
  g.setColour (Colour (0xff3a374a)); g.fillRoundedRectangle (bar_, 3);
  if (fall.now > 0) { g.setColour (fall.hot ? HOT : Colour (0xffa5a1bd)); g.fillRoundedRectangle (bar_.withWidth (bar_.getWidth() * fall.now), 3); }
  const float x = 5.5f + (float) place() * (r.getWidth() - 11);
  const juce::Rectangle<float> cap (x - 5.5f, 0, 11, r.getHeight());
  g.setColour (DISPLAY); g.fillRoundedRectangle (cap.expanded (2, 0), 5);
  g.setColour (WHITE); g.fillRoundedRectangle (cap, 4); g.setColour (INK); g.fillRect (cap.withSizeKeepingCentre (2, cap.getHeight()));
}
void Display::Master::mouseDown (const juce::MouseEvent& e) {
  held = ! handle.locked();
  if (! held) { handle.refused(); return; }
  const float x = 5.5f + (float) place() * ((float) getWidth() - 11);
  if (std::abs (e.position.x - x) > 8) put (std::clamp ((e.position.x - 5.5) / (getWidth() - 11.), 0., 1.));
  at = place(); last = e.position.x;
}
void Display::Master::mouseDrag (const juce::MouseEvent& e) { if (! held) return; at += (e.position.x - last) / (getWidth() - 11.) * (e.mods.isShiftDown() ? .15 : 1); last = e.position.x; put (std::clamp (at, 0., 1.)); }
void Display::Master::mouseDoubleClick (const juce::MouseEvent&) { if (! held) return; put (Dial::volume.position (20 * std::log10 (.8))); at = place(); }

Display::Display (Host& h) : host (h), project (h), master (h) {
  for (juce::Component* c : std::initializer_list<juce::Component*> { &project, &load, &master }) addAndMakeVisible (c);
  project.onClick = [this] { host.projectMenu (project); };
  load.onClick = [this] { host.showLoad (load); };
  sync(); follow();
}
void Display::sync() {
  const auto& d = host.desk();
  const auto name = str (d.song().name), state = str (d.busy().empty() ? ! d.changed() ? "" : d.savedAt() != juce::File() ? "Edited" : "Not saved" : d.busy());
  if (name != project.name || state != project.state) { project.name = name; project.state = state; project.setTitle ("Project: " + name + (state.isEmpty() ? juce::String() : ", " + state)); resized(); project.repaint(); }
  if (master.seen != d.song().volume) { master.seen = d.song().volume; master.repaint(); }
}
void Display::follow() {
  auto& p = host.desk().player;
  const auto w = host.desk().song().bars().where (p.position());
  const bool now = p.counting();
  const auto a = juce::String (w.bar + 1), b = juce::String (w.beat + 1), c = str (clock (p.position()));
  if (a != bar || b != beat || c != time || now != counting) { bar = a; beat = b; time = c; counting = now; repaint (clockArea()); }
  const auto [l, r] = p.peak ({});
  if (master.fall.tick (std::max (l, r))) master.repaint();
  if (++tick % 15 == 0) {
    const double x = p.playing() ? p.load() : 0;
    const bool hot = host.workload().recent (juce::Time::getMillisecondCounterHiRes() / 1000, 10) > 0;
    if (std::abs (x - load.load) > .005 || hot != load.hot) { load.load = x; load.hot = hot; load.setTitle ("Load " + juce::String (juce::roundToInt (x * 100)) + "%"); load.repaint(); }
  }
}
juce::Rectangle<int> Display::clockArea() const { return getLocalBounds().withSizeKeepingCentre (430, getHeight()); }
void Display::resized() {
  auto r = getLocalBounds().reduced (14, 0);
  auto right = r.removeFromRight (std::max (220, std::min (331, (r.getWidth() - 430) / 2)));
  master.setBounds (right.removeFromRight (150).withSizeKeepingCentre (150, 24));
  right.removeFromRight (76);
  load.setBounds (right.removeFromRight (107).withSizeKeepingCentre (107, 28));
  load.setVisible (load.getX() > clockArea().getRight() - 10);
  const auto left = getLocalBounds().withTrimmedLeft (8).withRight (clockArea().getX() - 8);
  project.setBounds (left.withWidth (std::min (left.getWidth(), project.wide())).withSizeKeepingCentre (std::min (left.getWidth(), project.wide()), 34));
}
void Display::paint (juce::Graphics& g) {
  g.setColour (DISPLAY); g.fillRoundedRectangle (getLocalBounds().toFloat(), 8);
  g.setColour (WHITE); g.setFont (font()); g.drawText ("Master", master.getBounds().translated (-52, 0).withWidth (44), juce::Justification::centredRight, false);
  const auto r = clockArea();
  const auto word = [&] (const juce::String& s, int x, int w) { g.setColour (PALE); g.setFont (font()); g.drawText (s, r.getX() + x, r.getY() + 8, w, getHeight() - 8, juce::Justification::centredRight, false); };
  const auto big = [&] (const juce::String& s, int x, Colour c) {
    /* Every digit takes the same room, so that nothing jumps. */
    auto f = font (32, Weight::bold);
    float digit = textWidth (f, "0");
    g.setColour (c); g.setFont (f);
    float at = (float) (r.getX() + x);
    for (auto p = s.getCharPointer(); ! p.isEmpty(); ) { const auto one = juce::String::charToString (p.getAndAdvance()); if (one == ".") { f = font (26); digit = textWidth (f, "0"); g.setFont (f); } const float w = juce::CharacterFunctions::isDigit (one[0]) ? digit : textWidth (f, one); g.drawText (one, juce::Rectangle<float> (at, (float) r.getY(), w + 2, (float) getHeight()), juce::Justification::centred, false); at += w; }
  };
  word (counting ? "Count-in" : "Bar", counting ? -20 : 0, counting ? 56 : 36); big (bar, 44, counting ? SOLO : WHITE);
  if (! counting) { word ("Beat", 112, 42); big (beat, 162, WHITE); }
  word ("Time", 206, 42); big (time, 256, WHITE);
}

// ---------- the controls
Controls::Controls (Host& h) : host (h), tempo ("Tempo", 20, 300, [this] { return host.desk().song().bpm; }, [this] (double v) { host.desk().setBpm (v); }) {
  for (juce::Component* c : std::initializer_list<juce::Component*> { &tool, &too, &undo, &redo, &split, &copy, &paste, &remove, &bring, &out, &sign, &tempo, &play, &stop, &record, &write, &loop, &click, &count, &snap, &size, &mode, &views[0], &views[1], &views[2] }) addAndMakeVisible (c);
  for (auto* b : { &undo, &redo, &split, &copy, &paste, &remove }) b->faint = true;
  for (int i = 0; i < 3; i++) { views[i].weight = Weight::bold; views[i].onClick = [this, i] { host.main ((Host::Main) i); }; }
  size.weight = Weight::bold; size.name ("Interface size"); size.onClick = [this] { host.sizes (size); };
 #if JUCE_MAC
  too.prefix = "\u2318"_u;
 #else
  too.prefix = "Ctrl";
 #endif
  bring.onClick = [this] { host.chooseFiles(); }; out.onClick = [this] { host.exportMix(); };
  sign.size = 15; sign.weight = Weight::bold; count.size = 12; count.weight = Weight::bold;
  play.iconSize = stop.iconSize = 19;
  auto& d = host.desk();
  play.onClick = [&d] { d.playPause(); }; stop.onClick = [&d] { d.stop(); };
  loop.onClick = [&d] { d.loopOn (! d.song().loop.on); }; click.onClick = [&d] { d.setMetronome (! d.metronome); };
  count.onClick = [this, &d] { d.countIn = ! d.countIn; sync(); }; snap.onClick = [this, &d] { d.snap = ! d.snap; sync(); };
  mode.onClick = [this] { host.switchMode(); };
  sign.onClick = [this, &d] { const auto m = d.song().bars(); const auto& s = m.at (d.player.position()); host.signature (s.id, s.bar, signatureArea()); };
  record.iconSize = 19; record.onClick = [this] { host.record(); };
  write.iconSize = 19; write.onClick = [this] {
    auto& p = host.pen();
    p.write (! p.writing());
    follow();
    host.say (p.writing() ? "Automation is written while the song plays: turn any knob, fader or point, and it goes into a lane." : "Automation is not written anymore. Settings with a lane follow it.");
  };
  count.name ("Count-in");
  sync();
}
void Controls::sync() {
  const auto& d = host.desk();
  const auto& t = theme();
  undo.setEnabled (d.canUndo()); redo.setEnabled (d.canRedo());
  for (auto [b, on_] : { std::pair { &loop, d.song().loop.on }, { &click, d.metronome }, { &count, d.countIn }, { &snap, d.snap } }) b->setToggleState (on_, juce::dontSendNotification);
  for (int i = 0; i < 3; i++) views[i].setToggleState ((int) host.main() == i, juce::dontSendNotification);
  loop.fill = t.loop; loop.fillInk = t.loopInk;
  sign.ground = play.ground = stop.ground = record.ground = write.ground = t.key;
  write.fill = Colour (0xffd3222a); write.fillInk = WHITE;
  record.ink = t.record; record.fill = Colour (0xffd3222a); record.fillInk = WHITE;
  mode.icon = t.dark ? Icon::sun : Icon::moon; mode.name (t.dark ? "Switch to light mode" : "Switch to dark mode");
  tempo.sync();
  follow();
}
void Controls::follow() {
  const auto& d = host.desk();
  const bool on_ = d.player.playing();
  if (play.getToggleState() != on_) { play.setToggleState (on_, juce::dontSendNotification); play.icon = on_ ? Icon::pause : Icon::play; play.name (on_ ? "Pause" : "Play"); play.repaint(); }
  if (const bool r = host.take().recording(); record.getToggleState() != r) { record.setToggleState (r, juce::dontSendNotification); record.name (r ? "Stop recording" : "Record notes"); }
  if (const bool w = host.pen().writing(); write.getToggleState() != w) { write.setToggleState (w, juce::dontSendNotification); write.name (w ? "Stop writing automation" : "Write automation"); }
  if (const auto s = str (d.song().bars().at (d.player.position()).text()); s != sign.getButtonText()) { sign.setButtonText (s); sign.setTitle ("Signature: " + s); if (const int w = (int) textWidth (font (15, Weight::bold), s); w != signWide) { signWide = w; resized(); } }
}
void Controls::resized() {
  auto r = getLocalBounds().reduced (12, 0);
  const int y = (getHeight() - 29) / 2, sw = std::max (42, signWide + 18);
  // what stands in the middle from the signature to the magnet, and where its button for playing is in that
  const auto middle = [&] (bool words) { return std::pair { (words ? 74 + 57 : 7) + sw + 78 + 14 + 160 + 14 + 142, (words ? 74 + 57 : 7) + sw + 78 + 14 }; };
  const int begin = r.getX() + 150 + 10 + 88 + 10, end = r.getRight() - 29 - 5 - 29 - 10 - 114 - 10;
  few = middle (false).first > end - begin - 198 - 10;
  const int from = begin + (few ? 66 : 198) + 10;
  names = middle (true).first <= end - from;
  const auto [wide, before] = middle (names);
  const int x = std::max (from, std::min (getWidth() / 2 - 80 - before, end - wide)); // the transport stands under the clock if it can
  views[0].setVisible (true);
  join ({ &views[0], &views[1], &views[2] }, { r.getX(), y, 150, 29 }, { 44, 64, 42 });
  join ({ &tool, &too }, { r.getX() + 160, y, 88, 29 }, { 34, 54 });
  for (auto* b : { &split, &copy, &paste, &remove }) b->setVisible (! few);
  if (few) join ({ &undo, &redo }, { begin, y, 66, 29 }); else join ({ &undo, &redo, &split, &copy, &paste, &remove }, { begin, y, 198, 29 });
  sign.setBounds (x + (names ? 74 : 0), y, sw, 29);
  tempo.setBounds (sign.getRight() + (names ? 57 : 7), y, 78, 29);
  const int p = tempo.getRight() + 14;
  play.setBounds (p, (getHeight() - 34) / 2, 37, 34); stop.setBounds (p + 41, play.getY(), 37, 34); record.setBounds (p + 82, play.getY(), 37, 34); write.setBounds (p + 123, play.getY(), 37, 34);
  join ({ &loop, &click, &count, &snap }, { write.getRight() + 14, y, 142, 29 }, { 33, 33, 43, 33 });
  mode.setBounds (r.getRight() - 29, y, 29, 29); size.setBounds (mode.getX() - 34, y, 29, 29);
  join ({ &bring, &out }, { size.getX() - 10 - 114, y, 114, 29 });
}
void Controls::paint (juce::Graphics& g) {
  if (! names) return;
  g.setColour (theme().soft); g.setFont (font());
  g.drawText ("Tempo", tempo.getX() - 60, 0, 54, getHeight(), juce::Justification::centredRight, false);
  g.drawText ("Signature", sign.getX() - 80, 0, 74, getHeight(), juce::Justification::centredRight, false);
}

} // namespace ui
