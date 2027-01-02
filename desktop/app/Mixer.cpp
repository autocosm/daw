#include "Mixer.h"

#include <cmath>
#include <ranges>

namespace ui {

using namespace daw::edit;

namespace {
  constexpr int GAP = 2, SLOT = 20;
  constexpr int MARKS[] { 6, 0, -6, -12, -24, -40 }; // beside the fader, which the meter shares its scale with
  const Colour TROUGH[] { Colour (0xffb4b6c0), Colour (0xff131318) };
}

// ---------- an effect
struct Mixer::Slot : juce::Component {
  Slot (Mixer& m, std::string s, const Fx& e) : mixer (m), strip (std::move (s)), id (e.id), name (str (effectName (e.type, true))) {
    setTitle (str (effectName (e.type))); setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (false); setRepaintsOnMouseActivity (true);
  }
  void set (bool on_, Colour l) { if (on_ != lit || l != lamp) { lit = on_; lamp = l; repaint(); } }
  void paint (juce::Graphics& g) override {
    const auto r = getLocalBounds().toFloat();
    g.setColour (INK.withAlpha (lit ? 1.f : .4f)); g.fillRoundedRectangle (r, 4);
    if (isMouseOver()) { g.setColour (WHITE.withAlpha (.12f)); g.fillRoundedRectangle (r, 4); }
    const juce::Rectangle<float> dot (4, (r.getHeight() - 8) / 2, 8, 8);
    g.setColour (lamp); if (lit) g.fillEllipse (dot); else g.drawEllipse (dot.reduced (.75f), 1.5f);
    g.setColour (WHITE); g.setFont (font (11.5f, Weight::bold)); g.drawText (name, getLocalBounds().withTrimmedLeft (16).withTrimmedRight (2), juce::Justification::centredLeft, true);
    if (hasKeyboardFocus (false)) g.drawRoundedRectangle (r.reduced (2), 3, 1.5f);
  }
  void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) mixer.host.routing().effectMenu (strip, id, false); }
  void mouseDrag (const juce::MouseEvent& e) override {
    if (e.mods.isPopupMenu() || mixer.given || e.getMouseDownX() < 16 || (! mixer.drag.on && e.getDistanceFromDragStart() < 5)) return;
    mixer.dragged (*this, e.getEventRelativeTo (&mixer).getPosition());
  }
  void mouseUp (const juce::MouseEvent& e) override {
    const bool was = std::exchange (mixer.given, false);
    if (e.mods.isPopupMenu()) return;
    if (mixer.drag.on) mixer.dropped (*this);
    else if (was || ! getLocalBounds().contains (e.getPosition())) {}
    else if (e.getMouseDownX() < 16) mixer.host.routing().flip (strip, id);
    else mixer.host.routing().open (strip, id);
  }
  bool keyPressed (const juce::KeyPress& k) override { // the same by keyboard: Alt and an arrow moves it
    const int by = k.isKeyCode (juce::KeyPress::upKey) ? -1 : k.isKeyCode (juce::KeyPress::downKey) ? 1 : 0;
    if (by && k.getModifiers().isAltDown()) { mixer.focus = id; mixer.host.routing().shift (strip, id, by); return true; }
    if (k.isKeyCode (juce::KeyPress::returnKey)) { mixer.host.routing().open (strip, id); return true; }
    if (k.isKeyCode (juce::KeyPress::spaceKey)) { mixer.host.routing().flip (strip, id); return true; }
    return false;
  }
  void focusGained (FocusChangeType) override { repaint(); }
  void focusLost (FocusChangeType) override { repaint(); }
  Mixer& mixer;
  const std::string strip, id;
  const juce::String name;
  bool lit = true;
  Colour lamp;
};

// ---------- a send: how much, on a small knob, and to which bus. While the knob turns, its level stands in place of the name
struct Mixer::Tap : juce::Component, private juce::Timer {
  Tap (Mixer& m, const std::string& s, const daw::Send& x, const juce::String& to) : mixer (m), strip (s), bus (x.to), lane ("send." + x.to), name (to), knob (Dial::send, {
      [this] { const auto& d = mixer.host.desk(); const auto* t = d.at (strip); const auto* x_ = t ? sendOf (*t, bus) : nullptr; return x_ ? heard (d, *t, lane.c_str(), x_->level) : 0; },
      [this] (double v) { if (! mixer.host.pen().may (strip, lane)) return; mixer.host.desk().turn ([&] (Song& all) { setSend (all, strip, bus, v); }); level = str (Dial::send.say (v)).upToLastOccurrenceOf (" dB", false, false); startTimer (1200); repaint(); },
      [this] { return ! mixer.host.pen().could (strip, lane); },
      [this] { mixer.host.say ("The send to " + name + " follows its automation."); } }) {
    knob.plain = true; knob.dial = SLOT; knob.title = false;
    if (x.pre) knob.letter = "P";
    knob.setTitle ("Send to " + name + (x.pre ? ", before the fader" : ""));
    setTitle ("Send to " + name);
    addAndMakeVisible (knob); knob.setBounds (0, 0, SLOT, SLOT);
  }
  void set (bool now_, bool off) { if (now_ != now) { now = now_; repaint(); } setAlpha (off ? .5f : 1.f); knob.sync(); }
  void timerCallback() override { stopTimer(); level.clear(); repaint(); }
  void paint (juce::Graphics& g) override {
    const auto r = getLocalBounds().toFloat().reduced (now ? 1.f : .75f);
    const auto c = findColour (on, true);
    g.setColour (findColour (well, true)); g.fillRoundedRectangle (r, 4);
    g.setColour (c.withAlpha (now ? 1.f : .45f)); g.drawRoundedRectangle (r, 4, now ? 2.f : 1.5f);
    g.setColour (c); g.setFont (font (11.5f, Weight::bold)); g.drawText (level.isNotEmpty() ? level : name, getLocalBounds().withTrimmedLeft (SLOT + 1).withTrimmedRight (2), juce::Justification::centredLeft, true);
  }
  void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) mixer.host.routing().sendMenu (strip, bus); }
  void mouseUp (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu() && e.eventComponent == this && getLocalBounds().contains (e.getPosition())) mixer.host.routing().open (bus); }
  bool keyPressed (const juce::KeyPress& k) override { if (! k.isKeyCode (juce::KeyPress::deleteKey) && ! k.isKeyCode (juce::KeyPress::backspaceKey)) return false; mixer.host.routing().unsend (strip, bus); return true; }
  Mixer& mixer;
  const std::string strip, bus, lane;
  const juce::String name;
  juce::String level;
  bool now = false;
  Knob knob;
};

// ---------- the meter
struct Mixer::Lamps : juce::Component {
  Lamps() { setInterceptsMouseClicks (false, false); setTitle ("Meter"); }
  static float dB (float x) { return 20 * std::log10 (x + 1e-9f); }
  void tick (std::pair<float, float> p, float seconds) {
    if (mono) p.first = p.second = std::hypot (p.first, p.second) / std::numbers::sqrt2_v<float>; // the sound before the pan, which only shares it out
    const std::array both { dB (p.first), dB (p.second) };
    std::array<int, 2> to {};
    for (size_t i = 0; i < 2; i++) {
      now[i] = std::max ({ both[i], now[i] - 24 * seconds, -99.f });
      top = std::max (top, both[i]);
      to[i] = juce::roundToInt (Dial::volume.position (now[i]) * count());
    }
    if (to != lit) { lit = to; repaint(); }
  }
  int count() const { return std::max (0, (getHeight() - 3) / 4); }
  void paint (juce::Graphics& g) override {
    g.setColour (INK); g.fillRoundedRectangle (getLocalBounds().toFloat(), 3);
    for (int i = 0; i < count(); i++) {
      const double v = Dial::volume.value ((i + .5) / count());
      g.setColour (v > 0 ? HOT : v > -12 ? SOLO : Colour (0xff7be08a));
      for (int side = 0; side < (mono ? 1 : 2); side++) if (i < lit[(size_t) side]) g.fillRect (2 + side * 6, getHeight() - 5 - i * 4, mono ? 11 : 5, 3);
    }
  }
  bool mono = false;
  std::array<float, 2> now { -99, -99 };
  std::array<int, 2> lit {};
  float top = -99;
};
/* The highest level so far. A click begins again. */
struct Mixer::Highest : juce::Button {
  explicit Highest (Lamps& l) : juce::Button ("Highest level"), lamps (l) { setMouseClickGrabsKeyboardFocus (false); onClick = [this] { lamps.top = -99; tick(); }; }
  void tick() { const auto now = lamps.top <= -60 ? "\u2212\u221e"_u : (lamps.top < -.05f ? "\u2212"_u : juce::String()) + juce::String (std::abs (lamps.top), 1); if (now != text) { text = now; setTitle ("Highest level " + now + " dB"); repaint(); } }
  void paintButton (juce::Graphics& g, bool, bool) override {
    const bool hot = lamps.top > 0;
    g.setColour (hot ? Colour (0xffc4161c) : INK); g.fillRoundedRectangle (getLocalBounds().toFloat(), 4);
    g.setColour (WHITE); g.setFont (font (11.5f, Weight::bold)); g.drawFittedText (text, getLocalBounds(), juce::Justification::centred, 1, .75f);
  }
  Lamps& lamps;
  juce::String text;
};

// ---------- a strip
struct Mixer::Channel : juce::Component {
  Channel (Mixer& m, std::string i) : id (std::move (i)), mixer (m), host (m.host), main (id.empty()), drum (! Place (id).drum.empty()),
    pan (Dial::pan, handleOf (host, id, "pan")), panL (Dial::pan, handleOf (host, id, "left")), panR (Dial::pan, handleOf (host, id, "right")),
    fader (Dial::volume, main ? masterOf (host) : handleOf (host, id, "volume")), faderL (Dial::volume, sideOf (host, id, false)), faderR (Dial::volume, sideOf (host, id, true)),
    level (figure(), main ? masterOf (host) : handleOf (host, id, "volume")), levelL (figure(), sideOf (host, id, false)), levelR (figure(), sideOf (host, id, true)),
    sides ([this] { const auto* t = track(); return t ? std::pair { heard (host.desk(), *t, "left", t->strip.left), heard (host.desk(), *t, "right", t->strip.right) } : std::pair { -1., 1. }; },
           [this] (double l, double r) { for (const char* x : { "left", "right" }) if (! host.pen().may (id, x)) return; host.desk().turn ([&] (Song& s) { if (auto* t = s.edit (id)) { t->strip.left = l; t->strip.right = r; } }); }),
    name (main ? "Name" : drum ? "Drum name" : "Track name", [this] { return str (host.desk().song().stripName (id)); }, [this] (juce::String s) { if (! main) host.desk().change ([&] (Song& x) { nameStrip (x, id, s.toStdString()); }); }) {
    for (auto* v : { &slots, &sends }) { v->setScrollBarsShown (false, false, true, false); v->setViewedComponent (v == &slots ? &slotList : &sendList, false); }
    for (juce::Component* c : std::initializer_list<juce::Component*> { &slots, &fader, &level, &lamps, &highest, &name }) addAndMakeVisible (c);
    addEffect.setButtonText ("+ Effect"); slotList.addAndMakeVisible (addEffect); addEffect.onClick = [this] { host.routing().effects (id, addEffect); };
    name.tape = true; name.size = 12; name.setInterceptsMouseClicks (! main, ! main);
    if (main) return;
    for (juce::Component* c : std::initializer_list<juce::Component*> { &sends, &out, &pan, &sides, &panL, &panR, &faderL, &faderR, &levelL, &levelR, &mute, &solo, &mode }) addAndMakeVisible (c);
    addChildComponent (close); addChildComponent (fold);
    fold.framed = false; fold.iconSize = 14; fold.onClick = [this] { host.routing().fold (id); };
    addSend.setButtonText ("+ Send"); sendList.addAndMakeVisible (addSend); addSend.onClick = [this] { host.routing().sends (id, addSend); };
    out.strong = out.arrow = true; out.onClick = [this] { host.routing().outputs (id, out); };
    for (auto* k : { &pan, &panL, &panR }) { k->title = false; k->dial = 36; }
    panL.letter = "L"; panR.letter = "R"; panL.setTitle ("Left pan"); panR.setTitle ("Right pan"); faderL.setTitle ("Left volume"); faderR.setTitle ("Right volume");
    sides.title = false; sides.dial = 37;
    sides.locked = [this] { return ! host.pen().could (id, "left") || ! host.pen().could (id, "right"); }; sides.refused = [this] { host.say ("The pan of " + str (track()->name) + " follows its automation."); };
    close.framed = false; close.iconSize = 12; close.onClick = [this] { host.routing().removeBus (id); };
    for (auto* b : { &mute, &solo }) { b->weight = Weight::bold; }
    for (auto* b : { &mute, &solo, &mode }) b->round = 5;
    solo.fill = SOLO; solo.fillInk = INK; mute.name ("Mute"); solo.name ("Solo"); mode.iconSize = 17;
    const auto turn = [this] (bool daw::Strip::* what) { host.desk().turn ([&] (Song& s) { turnStrip (s, id, [&] (daw::Strip& x) { x.*what = ! (x.*what); }); }); };
    mute.onClick = [turn] { turn (&daw::Strip::mute); }; solo.onClick = [turn] { turn (&daw::Strip::solo); };
    mode.onClick = [this] { host.desk().change ([&] (Song& s) { if (auto* t = s.edit (id)) setMode (*t, modeOf (t->strip) == Mode::mono ? Mode::stereo : modeOf (t->strip) == Mode::stereo ? Mode::split : Mode::mono); }); };
    addMouseListener (this, true); setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (false);
  }
  static Dial figure() { auto d = Dial::volume; d.unit = "level"; return d; }
  const Track* track() const { return host.desk().at (id); }
  int wide() const { return main || group ? 80 : split ? 111 : 72; }

  void sync (const Plan& p, bool other) {
    const auto& d = host.desk();
    const auto& song = d.song();
    const auto* t = track();
    if (! main && ! t) return;
    const bool now = ! main && d.track() == id, mark = d.marked().size() > 1 && d.isMarked (id), quiet = ! main && ! d.audible (id);
    fader.sync(); level.sync();
    const auto& chain = chainOf (song, id);
    if (! first && ! other && p == plan && now == shown && mark == picked && quiet == silent && (main ? chain == effects : *t == seen)) return;
    const bool whole = first || other || ! (p == plan);
    plan = p; shown = now; picked = mark; silent = quiet; first = false;
    paper = main ? MASTER : paperOf (*t);
    if (main) tint (*this, MASTER); else { tint (*this, *t); seen = *t; }
    setTitle (str (song.stripName (id)) + " strip");
    group = ! main && unfolded (*t);
    kind = main ? "Output" : group ? "All drums" : t->bus ? t->fx ? "Effects" : "Bus" : str (kindName (t->type));
    cold = t && t->isFrozen();

    // its effects
    const auto lamp = (main || (t && t->color < 0) ? MASTER : paper).interpolatedWith (WHITE, .28f);
    bool moved = whole;
    if (lights.size() != chain.size() || ! std::ranges::equal (lights, chain, {}, [] (const auto& l) { return std::string_view (l->id); }, [] (const auto& e) { return std::string_view (e.id); })) {
      lights.clear();
      for (const auto& e : chain) { lights.push_back (std::make_unique<Slot> (mixer, id, e)); slotList.addAndMakeVisible (*lights.back()); }
      moved = true;
    }
    for (size_t i = 0; i < chain.size(); i++) lights[i]->set (chain[i].on, lamp);
    effects = chain;
    if (! main) {
      std::vector<std::tuple<std::string, std::string, bool>> list;
      for (const auto& x : t->sends) list.emplace_back (x.to, song.stripName (x.to), x.pre);
      if (list != sent) {
        sent = list; taps.clear(); moved = true;
        for (const auto& x : t->sends) { taps.push_back (std::make_unique<Tap> (mixer, id, x, str (song.stripName (x.to)))); sendList.addAndMakeVisible (*taps.back()); }
      }
      for (const auto& x : taps) x->set (x->bus == d.track(), ! d.audible (x->bus));
      out.say (str (song.stripName (t->to.empty() && drum ? Place (id).track : t->to))); out.setTitle (str (t->name) + " plays into " + out.getButtonText());
      const auto m = modeOf (t->strip);
      const bool folds = t->type == "drums" && ! t->bus;
      moved = moved || split != (m == Mode::split) || close.isVisible() != t->bus || fold.isVisible() != folds || mode.isVisible() == drum;
      fold.setVisible (folds); mode.setVisible (! drum);
      if (folds) { const auto icon = group ? Icon::fold : Icon::closed; if (fold.icon != icon) { fold.icon = icon; fold.repaint(); } fold.name ((group ? "Hide the drums of " : "Show the drums of ") + str (t->name)); }
      split = m == Mode::split;
      close.setVisible (t->bus); close.name ("Delete " + str (t->name));
      for (juce::Component* c : std::initializer_list<juce::Component*> { &panL, &panR, &faderL, &faderR, &levelL, &levelR }) c->setVisible (split);
      pan.setVisible (m == Mode::mono); sides.setVisible (m == Mode::stereo); fader.setVisible (! split); level.setVisible (! split);
      lamps.mono = m == Mode::mono;
      mute.setToggleState (t->strip.mute, juce::dontSendNotification); solo.setToggleState (t->strip.solo, juce::dontSendNotification);
      const auto icon = m == Mode::mono ? Icon::mono : m == Mode::stereo ? Icon::stereo : Icon::split;
      if (mode.icon != icon) { mode.icon = icon; mode.repaint(); }
      mode.name (m == Mode::mono ? "Mono" : m == Mode::stereo ? "Stereo" : "Stereo split");
      turned();
      for (juce::Component* c : std::initializer_list<juce::Component*> { &pan, &sides, &panL, &panR, &fader, &faderL, &faderR, &lamps, &level, &levelL, &levelR, &highest }) c->setAlpha (silent ? .45f : 1.f);
    }
    name.sync();
    if (moved) resized();
    repaint();
  }
  void turned() { fader.sync(); level.sync(); pan.sync(); sides.sync(); for (auto* k : { &panL, &panR }) k->sync(); for (auto* f : { &faderL, &faderR }) f->sync(); for (auto* l : { &levelL, &levelR }) l->sync(); for (const auto& x : taps) x->knob.sync(); }
  void follow (float seconds) {
    if (! main && seen.lanes->is_array() && ! seen.lanes->empty()) turned();
    lamps.tick (host.peak (id), seconds); highest.tick();
  }
  void resized() override {
    auto r = getLocalBounds().withTrimmedLeft (4).withTrimmedRight (4).withTrimmedTop (plan.low ? 3 : 5).withTrimmedBottom (plan.low ? 4 : 7);
    const int gap = plan.low ? 3 : 5;
    const auto part = [&] (int high) { const auto x = r.removeFromTop (high); r.removeFromTop (gap); return x; };
    cap = part (16);
    if (fold.isVisible()) { fold.setBounds (cap.removeFromLeft (14).withSizeKeepingCentre (16, 16)); cap.removeFromLeft (1); }
    if (close.isVisible()) { close.setBounds (cap.removeFromLeft (16).withSizeKeepingCentre (16, 16)); cap.removeFromLeft (2); }
    int a = plan.slots * 22 - 2, b = plan.sends * 22 - 2;
    const int left = r.getHeight() - 20 - 51 - 19 - 22 - 23 - 7 * gap, least = plan.low ? 78 : 84;
    if (a + b + 104 > left) { // the effects and the sends give way before the fader does
      const float k = (float) std::max (0, left) / (float) (a + b + 104);
      a = std::max (20, (int) ((float) a * k)); b = std::max (20, (int) ((float) b * k));
      while (a + b + least > left && (a > 20 || b > 20)) { if (a > 20) a--; if (a + b + least > left && b > 20) b--; }
    }
    slots.setBounds (part (a));
    const auto fill = [] (juce::Viewport& v, juce::Component& in, auto& list, juce::Component& more) {
      int y = 0;
      for (const auto& x : list) { x->setBounds (0, y, v.getWidth(), SLOT); y += SLOT + 2; }
      more.setBounds (0, y, v.getWidth(), SLOT);
      in.setSize (v.getWidth(), y + SLOT);
    };
    fill (slots, slotList, lights, addEffect);
    const auto taps_ = part (b);
    const auto to = part (20), pans = part (51);
    if (! main) {
      sends.setBounds (taps_); fill (sends, sendList, taps, addSend);
      out.setBounds (to);
      pan.setBounds (pans); sides.setBounds (pans);
      panL.setBounds (pans.withWidth (pans.getWidth() / 2)); panR.setBounds (pans.withTrimmedLeft (pans.getWidth() / 2));
    }
    name.setBounds (r.removeFromBottom (23).expanded (1, 0)); r.removeFromBottom (gap);
    auto row_ = r.removeFromBottom (22); r.removeFromBottom (gap);
    if (! main) { if (! drum) { mode.setBounds (row_.removeFromRight (25)); row_.removeFromRight (2); } mute.setBounds (row_.removeFromLeft ((row_.getWidth() - 2) / 2)); row_.removeFromLeft (2); solo.setBounds (row_); }
    auto figures = r.removeFromBottom (19).withSizeKeepingCentre (r.getWidth(), 18); r.removeFromBottom (gap);
    highest.setBounds (figures.removeFromRight (32)); figures.removeFromRight (2);
    level.setBounds (figures); levelL.setBounds (figures.removeFromLeft (figures.getWidth() / 2)); levelR.setBounds (figures);
    // the fader, its marks and the meter share one scale
    deck = r.withSizeKeepingCentre ((split ? 2 * 30 : 30) + 19 + 15, r.getHeight());
    auto x = deck;
    fader.setBounds (x.withWidth (28));
    faderL.setBounds (x.removeFromLeft (28)); x.removeFromLeft (2);
    if (split) { faderR.setBounds (x.removeFromLeft (28)); x.removeFromLeft (2); }
    marks = x.removeFromLeft (17); x.removeFromLeft (2);
    lamps.setBounds (x.withWidth (15).reduced (0, Fader::CAP / 2 - 2));
  }
  void paint (juce::Graphics& g) override {
    g.fillAll (paper);
    const auto c = findColour (on);
    g.setColour (c); g.setFont (font (11.5f, Weight::bold));
    auto r = cap;
    if (cold) drawIcon (g, Icon::ice, r.removeFromRight (12).toFloat(), c);
    g.drawFittedText (kind, r, juce::Justification::centredLeft, 1, .75f);
    g.setColour (c.withMultipliedAlpha (silent ? .45f : 1.f)); g.setFont (font (10));
    const float room = (float) (marks.getHeight() - Fader::CAP);
    for (const int v : MARKS) {
      if ((marks.getHeight() < 136 && v == -6) || (marks.getHeight() < 97 && v == -24)) continue;
      const float y = (float) marks.getBottom() - Fader::CAP / 2.f - (float) Dial::volume.position (v) * room;
      g.drawText (v > 0 ? "+" + juce::String (v) : v < 0 ? "\u2212"_u + juce::String (-v) : juce::String ("0"), juce::Rectangle<float> ((float) marks.getX() - 4, y - 6, (float) marks.getWidth() + 4, 12), juce::Justification::centredRight, false);
    }
  }
  void paintOverChildren (juce::Graphics& g) override {
    g.setColour (findColour (on));
    if (picked) { g.drawRect (getLocalBounds(), 2); g.drawRect (getLocalBounds().reduced (4), 2); }
    else if (shown) g.drawRect (getLocalBounds(), 3);
    if (hasKeyboardFocus (false)) g.drawRect (name.getBounds().expanded (1), 1);
  }
  bool plain (const juce::Component* c) const { return c == this || c == &lamps || c == &sendList || c == &slotList || c == &slots || c == &sends; } // nothing that does something by itself
  void mouseDrag (const juce::MouseEvent& e) override {
    if (main || e.mods.isPopupMenu() || e.mods.isCommandDown() || e.mods.isShiftDown() || ! (plain (e.eventComponent) || e.eventComponent == &name) || (! mixer.carry.on() && e.getDistanceFromDragStart() < 5)) return;
    mixer.carried (*this, e);
  }
  void mouseUp (const juce::MouseEvent&) override { if (mixer.carry.on()) mixer.put (*this); mixer.given = false; }
  bool keyPressed (const juce::KeyPress& k) override { // the same by keyboard: Alt and an arrow moves it
    const int by = k.isKeyCode (juce::KeyPress::leftKey) ? -1 : k.isKeyCode (juce::KeyPress::rightKey) ? 1 : 0;
    if (main || ! by || ! k.getModifiers().isAltDown()) return false;
    host.routing().shift (id, by);
    return true;
  }
  void focusGained (FocusChangeType) override { repaint(); }
  void focusLost (FocusChangeType) override { repaint(); }
  void mouseDown (const juce::MouseEvent& e) override {
    if (main) return;
    auto& d = host.desk();
    const auto* c = e.eventComponent;
    const bool own = plain (c), titled = c == &name;
    if (e.mods.isPopupMenu()) {
      d.show (id); if (! d.isMarked (id)) d.mark (id);
      if (! dynamic_cast<const Slot*> (c) && ! dynamic_cast<const Tap*> (c)) { if (const auto* tap = c->findParentComponentOfClass<Tap>()) host.routing().sendMenu (id, tap->bus); else host.trackMenu (id); }
      return;
    }
    if ((own || titled) && (e.mods.isCommandDown() || e.mods.isShiftDown())) { d.mark (id, true, e.mods.isShiftDown()); return; } // several, to put on a bus together
    d.show (id);
    if (own) d.mark (id);
  }
  /* Where an effect would go that is let go of at a height in here: how many come before it. */
  int placeAt (int y) const {
    const int at = getLocalPoint (&slotList, juce::Point<int>()).y;
    int n = 0;
    for (const auto& l : lights) n += y > at + l->getBounds().getCentreY();
    return n;
  }
  juce::Rectangle<int> line (int at) const { // between two effects
    const int top = getLocalPoint (&slotList, juce::Point<int>()).y;
    return juce::Rectangle<int> (slots.getX(), std::clamp (top + at * (SLOT + 2) - 2, slots.getY() - 2, slots.getBottom()), slots.getWidth(), 3);
  }

  const std::string id;
  Mixer& mixer;
  Host& host;
  const bool main, drum;
  juce::Component slotList, sendList;
  std::vector<std::unique_ptr<Slot>> lights;
  std::vector<std::unique_ptr<Tap>> taps;
  juce::Viewport slots, sends;
  Opener addEffect { "Add an effect" }, addSend { "Add a send" }, out { "Plays into" };
  Knob pan, panL, panR;
  Fader fader, faderL, faderR;
  Readout level, levelL, levelR;
  SidesKnob sides;
  Lamps lamps;
  Highest highest { lamps };
  Press mute { "M" }, solo { "S" }, mode { Icon::mono, "Mono" }, close { Icon::close, "Delete" }, fold { Icon::fold, "Show the drums" };
  NameField name;
  Track seen;
  std::vector<Fx> effects;
  std::vector<std::tuple<std::string, std::string, bool>> sent;
  Plan plan;
  juce::Rectangle<int> cap, deck, marks;
  juce::String kind;
  Colour paper;
  bool first = true, shown = false, picked = false, silent = false, split = false, cold = false, group = false; // `group`: its drums stand beside it
};

/* Around an open group of drums: a strip for each, and at the end that of all together. */
struct Mixer::Frame : juce::Component {
  static constexpr int EDGE = 3;
  explicit Frame (std::string i) : id (std::move (i)) { setInterceptsMouseClicks (false, true); }
  int arrange (int high) { // gives back how wide it is
    int x = EDGE;
    for (auto* c : strips) { c->setBounds (x, EDGE, c->wide(), high - 2 * EDGE); x += c->wide() + GAP; }
    return x - GAP + EDGE;
  }
  void paint (juce::Graphics& g) override { g.setColour (paper); g.fillRoundedRectangle (getLocalBounds().toFloat(), 6); }
  const std::string id;
  std::vector<Channel*> strips;
  Colour paper;
};
/* The place where the next bus will stand. */
struct Mixer::Ghost : juce::Button {
  Ghost() : juce::Button ("New bus") { setMouseClickGrabsKeyboardFocus (false); }
  void paintButton (juce::Graphics& g, bool over, bool down) override {
    const auto& t = theme();
    const auto r = getLocalBounds().toFloat().reduced (.75f);
    const auto c = t.dark ? Colour (0xffc9cad1) : Colour (0xff33353e);
    if (over || down) { g.setColour (WHITE.withAlpha (t.dark ? .12f : .35f)); g.fillRoundedRectangle (r, 4); }
    juce::Path p; p.addRoundedRectangle (r, 4);
    g.setColour (t.dark ? Colour (0xff85878f) : Colour (0xff5f616c));
    if (over || hasKeyboardFocus (false)) g.strokePath (p, juce::PathStrokeType (1.5f));
    else { const float d[] { 4, 4 }; juce::Path q; juce::PathStrokeType (1.5f).createDashedStroke (q, p, d, 2); g.fillPath (q); }
    drawIcon (g, Icon::add, r.withSizeKeepingCentre (24, 24).translated (0, -20), c);
    g.setColour (c); g.setFont (font (12, Weight::bold)); g.drawFittedText (getButtonText(), getLocalBounds().reduced (4).withTrimmedTop (getHeight() / 2 - 4).withHeight (34), juce::Justification::centredTop, 2);
  }
};

// ---------- the console
Mixer::Mixer (Host& h) : host (h), master (std::make_unique<Channel> (*this, std::string())), bus (std::make_unique<Ghost>()), fx (std::make_unique<Ghost>()) {
  setTitle ("Mixer"); setOpaque (true);
  for (juce::Component* c : std::initializer_list<juce::Component*> { &row, &sums, master.get() }) addAndMakeVisible (c);
  sums.inside.addAndMakeVisible (*bus); sums.inside.addAndMakeVisible (*fx);
  bus->onClick = [this] { host.routing().newBus (host.routing().several()); };
  fx->onClick = [this] { host.routing().effectsBuses (*fx); };
}
Mixer::~Mixer() = default;
std::vector<Mixer::Channel*> Mixer::all() const {
  std::vector<Channel*> out;
  for (const auto* list : { &tracks, &buses }) for (const auto& c : *list) out.push_back (c.get());
  out.push_back (master.get());
  return out;
}
void Mixer::sync() {
  if (! isVisible()) return;
  const auto& song = host.desk().song();
  bool moved = first;
  std::vector<std::string> ids[2];
  for (const auto& t : song.tracks) { if (unfolded (*t)) for (auto& d : drumStrips (*t)) ids[0].push_back (std::move (d)); ids[0].push_back (t->id); }
  for (const auto& t : song.buses) ids[1].push_back (t->id);
  for (auto [list, want, in] : { std::tuple { &tracks, &ids[0], &row }, { &buses, &ids[1], &sums } }) {
    if (std::ranges::equal (*list, *want, {}, [] (const auto& c) { return std::string_view (c->id); }, [] (const auto& t) { return std::string_view (t); })) continue;
    std::vector<std::unique_ptr<Channel>> next;
    for (const auto& id : *want) {
      const auto had = std::ranges::find_if (*list, [&] (const auto& c) { return c && c->id == id; });
      if (had != list->end()) next.push_back (std::move (*had)); else { next.push_back (std::make_unique<Channel> (*this, id)); in->inside.addAndMakeVisible (*next.back()); }
    }
    *list = std::move (next);
    moved = true;
  }
  { // the frames
    std::vector<std::unique_ptr<Frame>> next;
    for (const auto& t : song.tracks) if (unfolded (*t)) {
      const auto had = std::ranges::find_if (frames, [&] (const auto& f) { return f && f->id == t->id; });
      if (had != frames.end()) next.push_back (std::move (*had)); else { next.push_back (std::make_unique<Frame> (t->id)); row.inside.addAndMakeVisible (*next.back()); moved = true; }
      auto& f = *next.back();
      f.strips.clear();
      for (const auto& c : tracks) if (Place (c->id).track == t->id) { f.strips.push_back (c.get()); if (c->getParentComponent() != &f) { f.addAndMakeVisible (*c); moved = true; } }
      if (const auto p = paperOf (*t); p != f.paper) { f.paper = p; f.repaint(); }
    }
    for (const auto& c : tracks) if (! frameOf (next, *c) && c->getParentComponent() != &row.inside) { row.inside.addAndMakeVisible (*c); moved = true; }
    moved = moved || next.size() != frames.size();
    frames = std::move (next);
  }
  size_t slots = song.effects.size(), sends = 0;
  std::vector<std::pair<std::string, std::string>> names;
  for (const auto* list : { &song.tracks, &song.buses }) for (const auto& t : *list) { slots = std::max (slots, t->effects.size()); sends = std::max (sends, t->sends.size()); if (unfolded (*t)) for (const auto& id : drumStrips (*t)) { const auto& d = *host.desk().at (id); slots = std::max (slots, d.effects.size()); sends = std::max (sends, d.sends.size()); } if (t->bus) names.emplace_back (t->id, t->name); }
  const Plan now { std::clamp ((int) slots + 1, 2, 4), std::clamp ((int) sends + 1, 1, 3), getHeight() < 372 };
  const bool other = first || names != named;
  named = std::move (names); plan = now; first = false;
  std::vector<int> before, after;
  for (auto* c : all()) { before.push_back (c->wide()); c->sync (plan, other); after.push_back (c->wide()); }
  const auto many = host.routing().several().size();
  const auto more = many ? " for " + juce::String (many) : juce::String();
  bus->setButtonText ("Bus" + more); fx->setButtonText ("Effects bus" + more);
  bus->setTitle ("New bus" + (many ? more + " strips" : juce::String())); fx->setTitle ("New effects bus" + (many ? more + " strips" : juce::String()));
  if (moved || before != after) { if (carry.on()) { carry.end(); given = true; } place(); }
  if (! focus.empty()) { for (auto* c : all()) for (const auto& l : c->lights) if (l->id == focus) l->grabKeyboardFocus(); focus.clear(); }
  if (const auto selected = host.desk().strip(); selected != chosen) { chosen = selected; if (shows.empty() && ! isMouseButtonDown (true)) shows = chosen; } // not under the mouse that chooses it
  if (! shows.empty()) {
    for (auto [list, in] : { std::pair { &tracks, &row }, { &buses, &sums } }) for (const auto& c : *list) if (c->id == shows) {
      const auto v = in->getViewArea(), at = in->inside.getLocalArea (c.get(), c->getLocalBounds());
      if (at.getX() < v.getX()) in->setViewPosition (at.getX(), 0); else if (at.getRight() > v.getRight()) in->setViewPosition (at.getRight() - v.getWidth(), 0);
    }
    shows.clear();
  }
}
void Mixer::follow() {
  if (! isVisible()) return;
  const auto now = juce::Time::getMillisecondCounter();
  const float dt = std::min (.2f, (float) (now - last) / 1000);
  last = now;
  for (auto* c : all()) c->follow (dt);
}
void Mixer::rename (const std::string& id) { for (auto* c : all()) if (c->id == id && ! id.empty()) c->name.rename(); }
void Mixer::resized() { if (const bool low = getHeight() < 372; low != plan.low) { plan.low = low; for (auto* c : all()) c->sync (plan, false); } place(); }
Mixer::Frame* Mixer::frameOf (const std::vector<std::unique_ptr<Frame>>& list, const Channel& c) { for (const auto& f : list) if (f->id == Place (c.id).track) return f.get(); return nullptr; }
void Mixer::place() {
  auto r = getLocalBounds().withTrimmedTop (1);
  const auto one = r.removeFromRight (master->wide() + GAP).withTrimmedRight (GAP);
  const auto widthOf = [] (const auto& list, int before) { for (const auto& c : list) before += c->wide() + GAP; return before; };
  int all_ = GAP;
  for (const auto& c : tracks) if (auto* f = frameOf (frames, *c); ! f) all_ += c->wide() + GAP; else if (f->strips.back() == c.get()) all_ += f->arrange (100) + GAP;
  const int need[] { all_, widthOf (buses, 72 + 2 * GAP) };
  sums.setBounds (r.removeFromRight (std::min (need[1], std::max (150, getWidth() * 46 / 100))));
  row.setBounds (r);
  // a scroll bar under some makes all of them shorter, so that their faders still line up
  const int high = r.getHeight() - (need[0] > row.getWidth() || need[1] > sums.getWidth() ? row.getScrollBarThickness() : 0);
  row.inside.setSize (need[0], high); sums.inside.setSize (need[1], high);
  master->setBounds (one.withHeight (high));
  bus->setBounds (GAP, 0, 72, (high - 3) / 2); fx->setBounds (GAP, (high - 3) / 2 + 3, 72, high - (high - 3) / 2 - 3);
  int x = GAP;
  for (const auto& c : tracks) {
    auto* f = frameOf (frames, *c);
    if (f && f->strips.back() != c.get()) continue;
    const int wide = f ? f->arrange (high) : c->wide();
    (f ? static_cast<juce::Component*> (f) : c.get())->setBounds (x, 0, wide, high);
    x += wide + GAP;
  }
  x = 72 + 2 * GAP;
  for (const auto& c : buses) { c->setBounds (x, 0, c->wide(), high); x += c->wide() + GAP; }
}
void Mixer::paint (juce::Graphics& g) { g.fillAll (TROUGH[theme().dark]); g.setColour (theme().line); g.fillRect (0, 0, getWidth(), 1); }
void Mixer::paintOverChildren (juce::Graphics& g) {
  for (const int x : { sums.getX(), master->getX() }) if (x != master->getX() || buses.empty()) { g.setGradientFill ({ juce::Colours::black.withAlpha (.35f), (float) x, 0, juce::Colours::transparentBlack, (float) x - 7, 0, false }); g.fillRect (x - 7, 1, 7, getHeight()); }
  if (! drag.on) return;
  if (drag.at >= 0) for (auto* c : all()) if (c->id == drag.to) { const auto r = getLocalArea (c, c->line (drag.at)).toFloat(); g.setColour (INK); g.fillRoundedRectangle (r.expanded (1), 2); g.setColour (WHITE); g.fillRoundedRectangle (r, 1.5f); }
  const auto r = juce::Rectangle<int> (drag.mouse.x - 24, drag.mouse.y - 10, 68, SLOT).toFloat();
  juce::Path p; p.addRoundedRectangle (r, 4);
  juce::DropShadow (juce::Colours::black.withAlpha (.6f), 8, { 0, 3 }).drawForPath (g, p);
  g.setColour (INK); g.fillPath (p); g.setColour (WHITE); g.strokePath (p, juce::PathStrokeType (1.5f));
  g.setFont (font (11.5f, Weight::bold)); g.drawText (drag.name, r.withTrimmedLeft (8), juce::Justification::centredLeft, true);
}

// ---------- a strip on its way
void Mixer::carried (Channel& c, const juce::MouseEvent& e) {
  if (given) return;
  const bool bus_ = std::ranges::find (buses, &c, [] (const auto& x) { return x.get(); }) != buses.end();
  auto& in = bus_ ? sums : row;
  auto* frame = Place (c.id).drum.empty() ? nullptr : frameOf (frames, c); // a drum goes to another place in its frame, and an open group goes with its drums
  const auto at = e.getEventRelativeTo (frame ? static_cast<juce::Component*> (frame) : &in.inside);
  if (! carry.on()) {
    std::vector<juce::Component*> list;
    size_t which = 0;
    for (const auto& id : peersOf (host.desk().song(), c.id)) for (const auto& x : bus_ ? buses : tracks) if (x->id == id) { if (x.get() == &c) which = list.size(); auto* f = frame ? nullptr : frameOf (frames, *x); list.push_back (f ? static_cast<juce::Component*> (f) : x.get()); }
    if (list.size() < 2) return;
    carry.take (list, which, GAP, at.getMouseDownX());
    c.beginDragAutoRepeat (40); // the desk scrolls while the mouse stays at its end
  }
  const auto p = e.getEventRelativeTo (&in).getPosition();
  in.autoScroll (p.x, in.getHeight() / 2, 24, 8);
  carry.move (at.x);
}
void Mixer::put (Channel& c) {
  const auto to = carry.at();
  const bool same = to == carry.was();
  carry.end();
  if (same) place(); else host.routing().place (c.id, (int) to);
}

// ---------- an effect on its way
void Mixer::dragged (const Slot& s, juce::Point<int> p) {
  drag.on = true; drag.strip = s.strip; drag.effect = s.id; drag.name = s.name; drag.mouse = p; drag.at = -1;
  for (auto* in : { &row, &sums }) if (in->getBounds().contains (p)) { const auto q = p - in->getPosition(); in->autoScroll (q.x, in->getHeight() / 2, 24, 6); }
  for (auto* c : all()) {
    auto* in = c->findParentComponentOfClass<juce::Viewport>();
    if ((in && ! in->getBounds().contains (p)) || ! getLocalArea (c, c->getLocalBounds()).contains (p)) continue;
    drag.to = c->id; drag.at = c->placeAt (c->getLocalPoint (this, p).y);
  }
  repaint();
}
void Mixer::dropped (const Slot& s) {
  const auto d = std::exchange (drag, {});
  repaint();
  if (d.at < 0) return;
  int at = d.at;
  if (d.to == s.strip) { const auto& list = chainOf (host.desk().song(), s.strip); const int was = (int) (std::ranges::find (list, s.id, &Fx::id) - list.begin()); if (at > was) at--; if (at == was) return; }
  host.routing().move (s.strip, s.id, d.to, at);
}
bool Mixer::drop() { if (carry.on()) { carry.end(); given = true; place(); return true; } if (! drag.on) return false; drag = {}; given = true; repaint(); return true; }

juce::Component* Mixer::find (const std::string& strip, const juce::String& title) const {
  const std::function<juce::Component* (juce::Component*)> in = [&] (juce::Component* c) -> juce::Component* {
    if (c->isVisible() && c->getTitle() == title) return c;
    for (auto* x : c->getChildren()) if (auto* found = in (x)) return found;
    return nullptr;
  };
  for (auto* c : all()) if (c->id == strip) return title.isEmpty() ? c : in (c);
  return nullptr;
}

} // namespace ui
