#include "PlayView.h"
#include "Shell.h"

namespace ui {

using namespace daw::edit;
using daw::Json;

namespace {
  const Colour STAGE { DISPLAY }, EMPTY { 0xff3a3848 }, ODD { 0xff2c2a38 }, BARLINE { 0xff6d6a80 }, VOID_ { 0xff35333f }, SOFT { 0xffa7a4b5 }, TAB { 0xffff8a80 };
  constexpr int TOP = 17, LETTERS = 8, GAP = 3;
  const juce::StringArray NAMES { "1/8", "1/16", "1/32", "1/8 triplets", "1/16 triplets" };
  const juce::String BRUSHES[] { "One hit", "Roll of 2", "Roll of 3", "Roll of 4", "Roll of 6", "Roll of 8" };
  int noteOf (const Json& pad) { return pad.value ("note", 36); }
  std::string idOf (const Json& pad) { return pad.value ("id", std::string()); }
  int many (int i) { return i < 1 ? 0 : drums::ROLLS[i - 1]; }
  /* The notes that a key stands for, or 0. */
  int rollOf (const juce::KeyPress& k) { if (k.getModifiers().isAnyModifierKeyDown()) return 0; const int n = k.getTextCharacter() - '0'; return n == 1 || std::ranges::find (drums::ROLLS, n) != std::end (drums::ROLLS) ? n : 0; }
}

int DrumStage::Show::barOf (int c) const { int n = 0; for (size_t i = 0; i < bars.size(); i++) if (bars[i] <= c) n = (int) i; return n; }

// ---------- a drum, beside its steps
class DrumStage::Slim : public juce::Component {
public:
  Slim (DrumStage& s, std::string strip) : id (std::move (strip)), stage (s),
    name ("Drum name", [this] { const auto* t = drum(); return t ? str (t->name) : juce::String(); }, [this] (juce::String n) { stage.host.desk().change ([&] (Song& x) { nameStrip (x, id, n.toStdString()); }); }) {
    for (juce::Component* c : std::initializer_list<juce::Component*> { &name, &mute, &solo }) { addAndMakeVisible (c); c->addMouseListener (this, true); }
    const auto turn = [this] (bool daw::Strip::* what) { stage.host.desk().turn ([&] (Song& x) { turnStrip (x, id, [&] (daw::Strip& y) { y.*what = ! (y.*what); }); }); };
    mute.onClick = [turn] { turn (&daw::Strip::mute); }; solo.onClick = [turn] { turn (&daw::Strip::solo); };
    for (auto* b : { &mute, &solo }) { b->weight = Weight::bold; b->round = 5; b->size = 11.5f; }
    solo.fill = SOLO; solo.fillInk = INK; name.size = 12.5f; mute.name ("Mute"); solo.name ("Solo");
  }
  void sync() {
    const auto* t = drum();
    if (! t) return;
    const auto& d = stage.host.desk();
    setTitle (str (t->name)); name.sync();
    mute.setToggleState (t->strip.mute, juce::dontSendNotification); solo.setToggleState (t->strip.solo, juce::dontSendNotification);
    const bool on_ = d.strip() == id, quiet = ! d.audible (id);
    name.setAlpha (quiet ? .5f : 1.f);
    if (on_ != shown || color != t->color) { shown = on_; color = t->color; repaint(); }
  }
  void follow() { const auto [l, r] = stage.host.peak (id); if (fall.tick (std::max (l, r))) repaint (meter()); }
  juce::Rectangle<int> meter() const { return { getWidth() - 14, 3, 7, getHeight() - 7 }; }
  void resized() override { const int h = getHeight() - 1; solo.setBounds (SIDE - 43, (h - 20) / 2, 23, 20); mute.setBounds (SIDE - 69, (h - 20) / 2, 23, 20); name.setBounds (16, (h - 22) / 2, SIDE - 89, 22); }
  void paint (juce::Graphics& g) override {
    const auto& t = theme();
    g.fillAll (shown ? t.key : t.ground);
    g.setColour (t.line); g.fillRect (0, getHeight() - 1, getWidth(), 1); g.fillRect (getWidth() - 1, 0, 1, getHeight());
    g.setColour (palette (std::max (0, color))); g.fillRect (0, 0, shown ? 10 : 8, getHeight() - 1);
    const auto m = meter().toFloat();
    g.setColour (t.level); g.fillRoundedRectangle (m, 3);
    if (fall.now > 0) { g.setColour (t.ink); g.fillRoundedRectangle (m.withTop (m.getBottom() - m.getHeight() * fall.now), std::min (3.f, m.getHeight() * fall.now / 2)); }
  }
  void mouseDown (const juce::MouseEvent& e) override {
    auto& h = stage.host;
    moving = false;
    if (e.mods.isPopupMenu()) { stage.beat.menu (id, [safe = SafePointer<Slim> (this)] { if (safe) safe->name.rename(); }, *this); return; }
    h.desk().show (id);
    if (e.eventComponent == this && e.x < 12) { h.colors (id, *this); return; }
    if (e.eventComponent == this || e.eventComponent == &name) stage.beat.hit (id);
  }
  void mouseDrag (const juce::MouseEvent& e) override;
  void mouseUp (const juce::MouseEvent& e) override;
  const std::string id;
private:
  const Track* drum() const { return stage.host.desk().at (id); }
  DrumStage& stage;
  NameField name;
  Press mute { "M" }, solo { "S" };
  Fall fall;
  int color = -1;
  bool shown = false, moving = false;
};

// ---------- where the patterns play
class DrumStage::Song_ : public juce::Component {
public:
  explicit Song_ (DrumStage& s) : stage (s) { setTitle ("Where the patterns play in the song"); setMouseClickGrabsKeyboardFocus (false); addAndMakeVisible (needle); needle.setInterceptsMouseClicks (false, false); }
  void paint (juce::Graphics& g) override {
    const auto* t = stage.beat.group();
    if (! t) return;
    const auto& s = stage.host.desk().song();
    const int W = getWidth(), H = getHeight();
    const auto paint_ = paperOf (*t), ink = paint_.getPerceivedBrightness() > .55f ? INK : WHITE;
    for (const auto& l : s.bars().lines (left, left + W / pps, 44 / pps)) if (l.level == 2) { g.setColour (SOFT); g.setFont (font (11)); g.drawText (juce::String (l.bar + 1), (int) x (l.t) + 1, 1, 40, 13, juce::Justification::centredLeft, false); g.fillRect (juce::roundToInt (x (l.t)), TOP - 3, 1, 3); }
    const auto* mine = stage.beat.block();
    const auto& pads = t->drums();
    std::map<int, int> rowOf;
    for (size_t i = 0; i < pads.size(); i++) rowOf.emplace (noteOf (pads[i]), (int) i);
    for (const auto& [id, letter] : stage.beat.patterns()) {
      const auto* c = t->clip (id);
      const float a = (float) x (c->start) + 1, w = std::max (4.f, (float) (c->length * pps) - 2), high = (float) (H - TOP - 4);
      if (a > (float) W || a + w < 0) continue;
      const bool on_ = mine && c->id == mine->id;
      const juce::Graphics::ScopedSaveState state (g);
      g.setOpacity (1);
      const float dim = c->mute ? .4f : 1.f;
      const juce::Rectangle<float> r (a, (float) TOP, w, high);
      g.setColour ((on_ ? WHITE : paint_).withMultipliedAlpha (dim)); g.fillRoundedRectangle (r, 5);
      g.reduceClipRegion (r.getSmallestIntegerContainer());
      g.setColour ((on_ ? INK : ink).withMultipliedAlpha (dim)); g.setFont (font (14, Weight::bold));
      if (w > 16) g.drawText (str (letter), r.withTrimmedLeft (7).withWidth (26), juce::Justification::centredLeft, false);
      const float from = a + 26, wide = w - 33, each = (high - 8) / (float) std::max<size_t> (1, pads.size());
      if (wide > 20) for (const auto& n : *c->notes) if (const auto it = rowOf.find (n.note); it != rowOf.end()) if (const double at = n.t - c->offset; at >= 0 && at < c->length) g.fillRect (from + (float) (at / c->length) * wide, (float) TOP + 4 + (float) it->second * each, std::max (1.5f, wide / 90), std::clamp (each - .5f, 1.5f, 3.f));
    }
    const auto& w = stage.shown();
    g.setColour (WHITE); g.fillRect ((float) x (w.start) + 1, (float) H - 2, (float) ((w.end - w.start) * pps) - 2, 2.f); // the bars on show below
  }
  /* Fits what the track plays, or shows the part around `target`. */
  void fit (std::optional<double> target) {
    const auto& s = stage.host.desk().song();
    const auto* t = stage.beat.group();
    if (! t || ! getWidth()) return;
    const double W = getWidth(), l = std::max (s.end(), 8 * s.beat());
    double least = l;
    for (const auto& p : stage.beat.patterns()) least = std::min (least, t->clip (p.clip)->length);
    pps = std::max (W / l, std::min (74 / least, 160.)); span = W / pps; whole = l;
    if (target && (*target < left + span * .08 || *target > left + span * .92)) left = *target - span * .3;
    left = std::clamp (left, 0., std::max (0., l - span));
  }
  void sync() { const auto* k = stage.beat.block(); fit (seen && k ? std::optional (k->start + k->length / 2) : std::nullopt); seen = false; repaint(); place(); }
  void follow() {
    const auto& p = stage.host.desk().player;
    const double at = p.position();
    if (at == last && p.playing() == plays) return;
    last = at; plays = p.playing();
    if (p.playing() && juce::Time::getMillisecondCounter() - held > 4000) if (const double q = x (at); q < 0 || (q > getWidth() * .92 && left + span < whole)) { fit (at); repaint(); }
    place();
  }
  void place() { const double q = x (stage.host.desk().player.position()); needle.setVisible (q >= 0 && q <= getWidth()); needle.setBounds (juce::roundToInt (q) - 1, TOP - 4, 2, getHeight() - TOP + 4); }
  const Clip* at (double t) const { const auto* g = stage.beat.group(); const Clip* out = nullptr; if (g) for (const auto& k : g->clips) if (! k.sound && t >= k.start && t < k.end()) out = &k; return out; }
  double timeAt (float px) const { return std::max (0., left + px / pps); }
  double x (double t) const { return (t - left) * pps; }
  void mouseDown (const juce::MouseEvent& e) override {
    const double t = timeAt (e.position.x);
    const auto* k = at (t);
    if (e.mods.isPopupMenu()) { if (k) menu (k->id); return; }
    const double to = k ? std::max (k->start, t) : t;
    if (k) { stage.beat.go (stage.beat.group()->id, k->id, t); stage.beat.rest (4000); stage.sync(); }
    stage.host.desk().player.seek (to);
  }
  void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override {
    left -= (std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY) * 240 / pps; held = juce::Time::getMillisecondCounter();
    fit ({}); repaint(); place();
  }
  void menu (const std::string& id) {
    auto& b = stage.beat;
    b.go (b.group()->id, id); b.rest (4000); stage.sync();
    const auto& g = *b.group();
    const auto& k = *g.clip (id);
    const double end = k.end();
    const bool cold = g.isFrozen(), room = ! std::ranges::any_of (g.clips, [&] (const Clip& c) { return c.id != id && c.start < end + k.length - .001 && c.end() > end + .001; });
    juce::PopupMenu m;
    m.addSectionHeader ("Pattern " + str (b.letter()));
    item (m, "Repeat it after this block", {}, ! cold && room, [&b, id] { b.repeat (id); });
    item (m, "Show in Arrange", {}, true, [this, id, track = g.id] { auto& h = stage.host; h.main (Host::Main::arrange); h.desk().show (track); h.desk().pick ({ id }); if (stage.arranged) stage.arranged (track); });
    m.addSeparator();
    item (m, "Delete block", {}, ! cold, [&b, id] { b.drop (id); });
    stage.host.open (m, 200);
  }
  bool seen = true; // whether the block on show has to come into sight
private:
  struct Needle : juce::Component { void paint (juce::Graphics& g) override { g.fillAll (HOT); } } needle;
  DrumStage& stage;
  double left = 0, pps = 40, span = 1, whole = 0, last = -1;
  juce::uint32 held = juce::Time::getMillisecondCounter() - 10000;
  bool plays = false;
};

// ---------- the bars and the beats above the steps
class DrumStage::Bars : public juce::Component {
public:
  explicit Bars (DrumStage& s) : stage (s) { setInterceptsMouseClicks (false, false); }
  void paint (juce::Graphics& g) override {
    const auto& w = stage.now;
    if (! w.columns) return;
    const float each = (float) getWidth() / (float) w.columns;
    const int grid = stage.beat.grid;
    const bool beats = each * (float) grid >= 70;
    for (const auto& p : w.parts) { g.setColour (p.now ? WHITE : EMPTY.brighter (.15f)); g.fillRoundedRectangle ((float) p.from * each, (float) getHeight() - 3, (float) (p.to - p.from) * each - 3, 2, 1); }
    for (int i = 0; i < w.columns; i++) {
      const int n = w.barOf (i), in = i - w.bars[(size_t) n];
      const auto it = std::ranges::find (w.parts, i, &Part::from);
      const bool chip = it != w.parts.end() && it->letter.isNotEmpty();
      if (in % grid || (in && ! beats && ! chip)) continue;
      float x = (float) i * each;
      if (chip) {
        const auto f = font (11, Weight::bold);
        const juce::Rectangle<float> r (x, 1, std::max (16.f, textWidth (f, it->letter) + 9), 14);
        g.setColour (it->now ? WHITE : EMPTY); g.fillRoundedRectangle (r, 4);
        g.setColour (it->now ? INK : WHITE); g.setFont (f); g.drawText (it->letter, r, juce::Justification::centred, false);
        x = r.getRight() + 5;
      }
      g.setColour (in ? SOFT.withAlpha (.75f) : Colour (0xffe6e4ef)); g.setFont (font (11));
      g.drawText (in ? juce::String (in / grid + 1) : "Bar " + juce::String (w.first + n + 1), juce::Rectangle<float> (x, 1, 60, 14), juce::Justification::centredLeft, false);
    }
  }
private:
  DrumStage& stage;
};

// ---------- the steps
class DrumStage::Grid : public juce::Component {
public:
  explicit Grid (DrumStage& s) : stage (s) { setTitle ("Drum steps"); setWantsKeyboardFocus (true); addAndMakeVisible (needle); needle.setInterceptsMouseClicks (false, false); }
  int count() const { const auto* t = stage.beat.group(); return t ? (int) t->drums().size() : 0; }
  float each() const { return (float) getWidth() / (float) std::max (1, stage.now.columns); }
  juce::Rectangle<float> cell (int r, int c) const { const float w = each(); return { (float) c * w, (float) (r * ROW) + 2, std::max (2.f, w - (w > 12 ? GAP : 1)), ROW - 5 }; }
  void paint (juce::Graphics& g) override {
    const auto* t = stage.beat.group();
    if (! t) return;
    const auto& w = stage.now;
    const auto& d = stage.host.desk();
    const auto& pads = t->drums();
    const bool cold = t->isFrozen();
    if (cold) g.beginTransparencyLayer (.55f);
    for (int r = 0; r < (int) pads.size(); r++) {
      const auto id = t->id + "/" + idOf (pads[(size_t) r]);
      const int note = noteOf (pads[(size_t) r]);
      const auto hit = palette (drums::colorOf (*t, idOf (pads[(size_t) r]))).withMultipliedAlpha (d.audible (id) ? 1.f : .4f);
      const bool mine = d.strip() == id;
      if (mine) { g.setColour (WHITE.withAlpha (.05f)); g.fillRect (0, r * ROW, getWidth(), ROW - 1); }
      for (int c = 0; c < w.columns; c++) {
        const auto box = cell (r, c);
        if (! g.getClipBounds().toFloat().intersects (box)) continue;
        const int p = w.part[(size_t) c], bar = w.barOf (c), in = c - w.bars[(size_t) bar];
        const bool first_ = c && ! in;
        if (p < 0) { g.setColour (VOID_); g.drawRoundedRectangle (box.reduced (.5f), 4, 1); if (first_) line (g, box); continue; }
        const float dim = w.parts[(size_t) p].now ? 1.f : .72f;
        g.setColour ((in / stage.beat.grid % 2 ? ODD : EMPTY).overlaidWith (WHITE.withAlpha (mine ? .12f : 0.f)).withMultipliedAlpha (dim)); g.fillRoundedRectangle (box, 4);
        if (first_) line (g, box);
        if (const auto it = w.hits.find ({ note, c }); it != w.hits.end()) {
          const juce::Graphics::ScopedSaveState state (g);
          juce::Path round; round.addRoundedRectangle (box, 4); g.reduceClipRegion (round);
          g.setColour (hit.withMultipliedAlpha (dim));
          const auto n = (float) it->second.size();
          for (size_t i = 0; i < it->second.size(); i++) { // a roll stands as several bars beside each other
            const float high = std::max (2.f, box.getHeight() * it->second[i] / 127), wide = (box.getWidth() - (n - 1)) / n;
            g.fillRect (box.getX() + (float) i * (wide + 1), box.getBottom() - high, wide, high);
          }
        }
      }
    }
    if (cold) g.endTransparencyLayer();
    if (hasKeyboardFocus (false) && shown()) { g.setColour (WHITE); g.drawRoundedRectangle (cell (row, col).expanded (.5f), 4, 2); }
  }
  void follow() {
    const auto& p = stage.host.desk().player;
    const auto& w = stage.now;
    const double t = p.position();
    const bool on_ = p.playing() && w.sees (t);
    needle.setVisible (on_);
    if (on_) needle.setBounds ((int) ((t - w.start) / (w.end - w.start) * getWidth()), 0, 2, getHeight());
  }
  std::optional<std::pair<int, int>> at (juce::Point<float> p) const {
    const int r = (int) std::floor (p.y / ROW), c = (int) std::floor (p.x / each());
    return r >= 0 && r < count() && c >= 0 && c < stage.now.columns ? std::optional (std::pair (r, c)) : std::nullopt;
  }
  /* Makes the block that a step belongs to the one to edit, and gives back which step of it that is. Between blocks that is a new one. */
  int grab (int c) {
    auto& b = stage.beat;
    const auto& w = stage.now;
    const double length = stage.host.desk().song().beat() / b.grid;
    if (const int p = w.part[(size_t) c]; p >= 0) {
      const auto x = w.parts[(size_t) p];
      const int step = x.step + c - x.from;
      if (! x.now) { b.go (b.group()->id, x.id); if (const auto* k = b.block()) b.spot = k->start + (step + .5) * length; stage.look(); }
      return step;
    }
    const double t = w.start + c * length;
    const auto k = drums::between (stage.host.desk().song(), *b.group(), t, b.grid);
    b.begin (k); b.spot = t + length / 2;
    return std::clamp (juce::roundToInt ((t - k.start) / length), 0, std::max (0, juce::roundToInt (k.length / length) - 1));
  }
  const Json& pad (int r) const { return stage.beat.group()->drums()[(size_t) r]; }
  void pick (int r, bool play) { const auto id = stage.beat.group()->id + "/" + idOf (pad (r)); stage.host.desk().show (id); if (play) stage.beat.hit (id); }
  double loudest (int note, int step) const { double v = 0; for (const double x : stage.beat.steps().at (note, step)) v = std::max (v, x); return v > 0 ? v : 100; }

  void mouseMove (const juce::MouseEvent& e) override { over = at (e.position); stage.beat.rest (1200); } // about to click, so the steps do not turn away
  void mouseExit (const juce::MouseEvent&) override { over.reset(); }
  void mouseDown (const juce::MouseEvent& e) override {
    hold.reset();
    const auto p = at (e.position);
    if (! p) return;
    auto& b = stage.beat;
    std::tie (row, col) = *p;
    if (e.mods.isPopupMenu()) { menu (row, col); return; }
    if (b.cold()) { pick (row, false); return; }
    Held h;
    h.step = grab (col); h.note = noteOf (pad (row)); h.who = str (pad (row).value ("name", std::string()));
    const auto had = b.steps().at (h.note, h.step);
    h.brush = b.brush; h.swell = b.swell; h.velocity = loudest (h.note, h.step); h.lo = h.hi = h.step;
    h.wipe = ! had.empty() && (! h.brush || (int) had.size() == h.brush); // a press on what it would make takes that away again
    pick (row, false);
    hold = h;
    b.press();
    if (! h.wipe) { apply(); b.sample (h.note, h.step); }
    repaint();
  }
  void mouseDrag (const juce::MouseEvent& e) override {
    if (! hold) return;
    auto& h = *hold;
    const auto by = e.getOffsetFromDragStart().toFloat();
    if (! h.mode && by.getDistanceFromOrigin() > 5) h.mode = std::abs (by.y) > std::abs (by.x) ? 1 : 2;
    if (h.mode == 1) {
      h.level = std::clamp (std::round (h.velocity - by.y * 1.2), 1., 127.);
      apply();
      stage.host.say (h.who + ", step " + juce::String (h.step + 1) + ": velocity " + juce::String (juce::roundToInt (h.level)));
    } else if (h.mode == 2) {
      const auto& parts = stage.now.parts;
      const auto it = std::ranges::find_if (parts, &Part::now);
      if (it == parts.end()) return;
      const int c = std::clamp ((int) std::floor (e.position.x / each()), it->from, it->to - 1), step = it->step + c - it->from; // it stays in the block
      h.lo = std::min (h.lo, step); h.hi = std::max (h.hi, step);
      apply();
    }
  }
  void mouseUp (const juce::MouseEvent&) override {
    if (! hold) return;
    if (! hold->mode && hold->wipe) { hold->mode = 2; apply(); }
    hold.reset();
    stage.beat.release(); stage.look();
  }
  void drop() { hold.reset(); }
  bool keyPressed (const juce::KeyPress& k) override {
    if (! shown()) return false;
    if (const int n = rollOf (k)) { stamp (row, col, n); return true; }
    if (k.getModifiers().isAnyModifierKeyDown()) return false;
    if (k.isKeyCode (juce::KeyPress::returnKey)) {
      if (stage.beat.cold()) return true;
      const int step = grab (col), note = noteOf (pad (row));
      const bool yes = stage.beat.steps().at (note, step).empty();
      stage.beat.edit ([&] (drums::Steps& x) { x.put (note, step, yes); });
      if (yes) stage.beat.sample (note, step);
      stage.look();
      return true;
    }
    const int across = k.isKeyCode (juce::KeyPress::rightKey) ? 1 : k.isKeyCode (juce::KeyPress::leftKey) ? -1 : 0, down = k.isKeyCode (juce::KeyPress::downKey) ? 1 : k.isKeyCode (juce::KeyPress::upKey) ? -1 : 0;
    if (! across && ! down) return false;
    row = std::clamp (row + down, 0, count() - 1); col = std::clamp (col + across, 0, stage.now.columns - 1);
    if (down) pick (row, false);
    tell(); repaint();
    return true;
  }
  void stamp (int r, int c, int n) {
    if (stage.beat.cold()) return;
    const int step = grab (c), note = noteOf (pad (r));
    const double v = loudest (note, step);
    stage.beat.edit ([&] (drums::Steps& x) { x.roll (note, step, step, n, stage.beat.swell, v); });
    stage.beat.sample (note, step); stage.look();
  }
  void menu (int r, int c) {
    auto& b = stage.beat;
    const int step = grab (c), note = noteOf (pad (r));
    const auto who = str (pad (r).value ("name", std::string()));
    const int had = (int) b.steps().at (note, step).size();
    const double v = loudest (note, step);
    const bool can = ! b.group()->isFrozen();
    pick (r, false);
    const auto set = [this, note, step, v] (int n, drums::Shape s) { return [this, note, step, v, n, s] { stage.beat.edit ([&] (drums::Steps& x) { x.roll (note, step, step, n, s, v); }); stage.beat.sample (note, step); }; };
    juce::PopupMenu m;
    m.addSectionHeader (who + ", step " + juce::String (step + 1));
    item (m, "One hit", "1", can, set (1, drums::Shape::even), had == 1);
    for (const int n : drums::ROLLS) item (m, "Roll of " + juce::String (n), juce::String (n), can, set (n, drums::Shape::even), had == n);
    m.addSeparator();
    item (m, "Evenly loud", {}, can && had > 1, set (had, drums::Shape::even));
    item (m, "Getting louder", {}, can && had > 1, set (had, drums::Shape::up));
    item (m, "Getting softer", {}, can && had > 1, set (had, drums::Shape::down));
    m.addSeparator();
    item (m, "Clear the step", {}, can && had, [this, note, step] { stage.beat.edit ([&] (drums::Steps& x) { x.put (note, step, false); }); });
    stage.host.open (m, 180);
  }
  void focusGained (FocusChangeType) override { tell(); repaint(); }
  void focusLost (FocusChangeType) override { repaint(); }
  std::optional<std::pair<int, int>> over;
private:
  struct Held { int step = 0, note = 0, brush = 0, lo = 0, hi = 0, mode = 0; bool wipe = false; double velocity = 100, level = 100; drums::Shape swell {}; juce::String who; }; // `mode`: 1 up and down, 2 sideways
  bool shown() const { return row < count() && col < stage.now.columns; }
  void line (juce::Graphics& g, juce::Rectangle<float> box) const { g.setColour (BARLINE); g.fillRect (box.getX() - 2, box.getY() - 2, 1.f, (float) ROW); }
  void apply() {
    const auto h = *hold;
    stage.beat.drag ([&] (drums::Steps& x) {
      if (h.wipe && h.mode == 2) for (int i = h.lo; i <= h.hi; i++) x.put (h.note, i, false);
      else if (! h.wipe && h.brush) x.roll (h.note, h.lo, h.hi, h.brush, h.swell, h.velocity);
      else if (! h.wipe) for (int i = h.lo; i <= h.hi; i++) x.put (h.note, i, true);
      if (h.mode == 1) x.level (h.note, h.step, h.level);
    });
    stage.look();
  }
  /* For a screen reader. */
  void tell() {
    if (! shown()) return;
    const auto& w = stage.now;
    const auto it = w.hits.find ({ noteOf (pad (row)), col });
    const int bar = w.barOf (col);
    auto s = str (pad (row).value ("name", std::string())) + ", bar " + juce::String (w.first + bar + 1) + ", step " + juce::String (col - w.bars[(size_t) bar] + 1);
    if (it != w.hits.end()) s << (it->second.size() > 1 ? ", roll of " + juce::String ((int) it->second.size()) : juce::String()) << ", velocity " << juce::roundToInt (std::ranges::max (it->second));
    setDescription (s);
    if (auto* h = getAccessibilityHandler()) h->notifyAccessibilityEvent (juce::AccessibilityEvent::titleChanged);
  }
  struct Needle : juce::Component { void paint (juce::Graphics& g) override { g.fillAll (HOT); } } needle;
  DrumStage& stage;
  int row = 0, col = 0;
  std::optional<Held> hold;
};

/* The drums and their steps, which scroll together. */
class DrumStage::Rows : public juce::Component {
public:
  explicit Rows (DrumStage& s) : grid (s) { addAndMakeVisible (grid); }
  void resized() override {
    for (int i = 0; i < slims.size(); i++) slims[i]->setBounds (0, i * ROW, SIDE, ROW);
    grid.setBounds (STEPS, 0, std::max (10, getWidth() - STEPS - RIGHT), getHeight());
  }
  void paint (juce::Graphics& g) override { const auto& t = theme(); g.setColour (t.ground); g.fillRect (0, 0, SIDE, getHeight()); g.setColour (t.line); g.fillRect (SIDE - 1, 0, 1, getHeight()); }
  void paintOverChildren (juce::Graphics& g) override { if (mark >= 0) { g.setColour (theme().ink); g.fillRect (0, std::max (0, mark * ROW - 2), SIDE, 3); } }
  int mark = -1; // where a drum that is dragged would go
  Grid grid;
  juce::OwnedArray<Slim> slims;
};
void DrumStage::Slim::mouseDrag (const juce::MouseEvent& e) {
  if (e.mods.isPopupMenu() || (e.eventComponent != this && e.eventComponent != &name) || (! moving && std::abs (e.getDistanceFromDragStartY()) < 5)) return;
  moving = true;
  auto& r = *stage.rows;
  const int y = e.getEventRelativeTo (&r).y;
  if (const int to = std::clamp (juce::roundToInt ((float) y / ROW), 0, r.slims.size()); to != r.mark) { r.mark = to; r.repaint(); }
  const auto in = e.getEventRelativeTo (&stage.field);
  stage.field.autoScroll (in.x, in.y, 16, 6);
}
void DrumStage::Slim::mouseUp (const juce::MouseEvent&) {
  if (! std::exchange (moving, false)) return;
  auto& r = *stage.rows;
  const int to = std::exchange (r.mark, -1), was = r.slims.indexOf (this);
  r.repaint();
  if (to < 0 || to == was || to == was + 1) return;
  stage.host.routing().place (id, to > was ? to - 1 : to);
}

// ---------- the whole
DrumStage::DrumStage (Host& h) : host (h), beat (h.beat()),
  name ("Track name", [this] { const auto* t = beat.group(); return t ? str (t->name) : juce::String(); }, [this] (juce::String n) { if (const auto* t = beat.group()) host.desk().change ([&, id = t->id] (Song& s) { nameStrip (s, id, n.toStdString()); }); }),
  whom ("A change to the steps goes to", { "All blocks", "Only this block" }, [this] (int i) { beat.alone = i == 1; }),
  steps ("Step length", NAMES, [this] (int i) { beat.grid = drums::GRIDS[std::max (0, i)]; now.first = -1; sync(); }),
  brush ("What a click makes", juce::StringArray (BRUSHES, (int) std::size (BRUSHES)), [this] (int i) { beat.brush = many (i); swell.setVisible (beat.brush > 0); resized(); }),
  swell ("Loudness of the roll", { "Even", "Louder", "Softer" }, [this] (int i) { beat.swell = (drums::Shape) std::max (0, i); }),
  swing ("Swing", 0, 1, [this] { const auto* t = beat.group(); return t ? drums::swingOf (*t) : 0; }, [this] (double v) {
    const auto* t = beat.group();
    if (! t || beat.cold()) return;
    auto& d = host.desk();
    if (! std::exchange (swinging, true)) d.begin ([id = t->id] (Step& s) { s.sounds.push_back (id); });
    if (d.holding()) d.keep ([&, id = t->id] (Song& s) { drums::setSwing (s, id, std::round (v * 100) / 100); });
    look();
  }, [this] { if (std::exchange (swinging, false) && host.desk().holding()) host.desk().end(); }) {
  setTitle ("Drums"); setOpaque (true);
  strip = std::make_unique<Song_> (*this); line = std::make_unique<Bars> (*this); rows = std::make_unique<Rows> (*this);
  field.setViewedComponent (rows.get(), false); field.setScrollBarsShown (true, false); field.setScrollBarThickness (11);
  for (juce::Component* c : std::initializer_list<juce::Component*> { &name, &groups, &mute, &solo, &ice, &kit, &save, &forget, &add, strip.get(), &bar, line.get(), &field, &first }) addAndMakeVisible (c);
  for (juce::Component* c : std::initializer_list<juce::Component*> { &fresh, &whom, &steps, &brush, &swell, &list, &swing, &along, &twice, &wipe }) bar.addAndMakeVisible (c);
  tint (bar, STAGE); tint (field.getVerticalScrollBar(), STAGE);
  swell.setVisible (false); steps.setSelectedItemIndex (1, juce::dontSendNotification); brush.setSelectedItemIndex (0, juce::dontSendNotification); swell.setSelectedItemIndex (0, juce::dontSendNotification);
  for (auto* b : { &mute, &solo }) { b->weight = Weight::bold; b->round = 5; b->size = 12; }
  solo.fill = SOLO; solo.fillInk = INK; mute.name ("Mute"); solo.name ("Solo"); name.size = 13.5f;
  ice.round = 5; ice.iconSize = 15; forget.iconSize = 12; forget.round = 5; fresh.name ("New pattern"); save.name ("Save this kit"); save.size = 12; save.round = 5;
  for (auto* b : { &fresh, &along, &twice, &wipe }) { b->size = 12; b->round = 6; }
  add.size = 12; add.round = 5; first.ink = WHITE; first.ground = EMPTY;
  groups.arrow = kit.arrow = list.arrow = true; list.strong = true;
  const auto turn = [this] (bool daw::Strip::* what) { if (const auto* t = beat.group()) host.desk().turn ([&, id = t->id] (Song& s) { turnStrip (s, id, [&] (daw::Strip& x) { x.*what = ! (x.*what); }); }); };
  mute.onClick = [turn] { turn (&daw::Strip::mute); }; solo.onClick = [turn] { turn (&daw::Strip::solo); };
  ice.onClick = [this] { if (const auto* t = beat.group()) host.freeze (t->id); };
  kit.onClick = [this] { if (! beat.cold()) beat.kitMenu (kit); };
  save.onClick = [this] { beat.keepKit(); }; forget.onClick = [this] { beat.forgetKit (beat.kit().toStdString()); };
  add.onClick = [this] { beat.add(); };
  fresh.onClick = [this] { beat.fresh(); reveal(); sync(); };
  twice.onClick = [this] { beat.twice(); }; wipe.onClick = [this] { beat.clear(); };
  along.onClick = [this] { chase (! chase()); };
  groups.onClick = [this] { juce::PopupMenu m; for (const auto* t : beat.groups()) item (m, str (t->name), {}, true, [this, id = t->id] { host.desk().show (id); }, t == beat.group()); host.open (m, 160, &groups); };
  list.onClick = [this] { juce::PopupMenu m; juce::StringArray all; for (const auto& p : beat.patterns()) all.addIfNotAlreadyThere (str (p.letter)); for (const auto& l : all) item (m, l, {}, true, [this, l] { song (l.toStdString()); }, l == str (beat.letter())); host.open (m, 90, &list); };
  first.onClick = [this] { std::string id; host.desk().change ([&] (Song& s) { id = addTrack (s, "drums", "Drums"); unfold (*s.edit (id), true); }); host.desk().show (id); };
}
DrumStage::~DrumStage() = default;
void DrumStage::mouseDown (const juce::MouseEvent& e) {
  const auto* t = beat.group();
  const auto p = e.getEventRelativeTo (this).getPosition();
  if (! t || p.x >= SIDE || p.y >= field.getY()) return;
  host.desk().show (t->id);
  if (e.mods.isPopupMenu()) { host.trackMenu (t->id); return; }
  if (e.eventComponent == this && p.x < 12) host.colors (t->id, name);
}
juce::Component& DrumStage::grid() { return rows->grid; }
juce::Component* DrumStage::head (int r) { return rows->slims[r]; }
juce::Rectangle<int> DrumStage::spotOf (int r, int c) const { return getLocalArea (&rows->grid, rows->grid.cell (r, c).getSmallestIntegerContainer()); }
bool DrumStage::chase() const { return host.settings().getBoolValue ("followDrums", true); }
void DrumStage::chase (bool on_) { host.settings().setValue ("followDrums", on_); beat.until = 0; along.setToggleState (on_, juce::dontSendNotification); }
void DrumStage::reveal() { strip->seen = true; }
/* Goes to the next block with this pattern, or the first. */
void DrumStage::song (const std::string& letter) {
  const auto* t = beat.group();
  if (! t) return;
  const double at = host.desk().player.position();
  const Clip* to = nullptr;
  for (const auto& p : beat.patterns()) if (p.letter == letter) { const auto* k = t->clip (p.clip); if (! to) to = k; if (k->end() > at) { to = k; break; } }
  if (! to) return;
  beat.go (t->id, to->id); beat.rest (4000); reveal(); sync();
}
void DrumStage::page (int to) {
  const auto* k = beat.block();
  if (! k) return;
  now.first = to; beat.spot = std::max (k->start, host.desk().song().bars().timeOf (to)); beat.rest (4000); sync();
}

/* What of the song is on show, and its hits. */
void DrumStage::look() {
  const auto* t = beat.group();
  const auto* k = beat.block();
  if (! t || ! k) { now = {}; return; }
  const auto& s = host.desk().song();
  const auto w = drums::windowOf (s, *t, *k, beat.grid, beat.spot, now.first, now.many, getWidth());
  Show x;
  x.first = w.first; x.many = w.many; x.pages = w.pages; x.paged = w.paged; x.from = w.from; x.start = w.start; x.end = w.end; x.bars = w.bars; x.columns = (int) w.columns.size();
  std::map<std::string, std::string> letter;
  for (const auto& p : beat.patterns()) letter[p.clip] = p.letter;
  const Clip* last = nullptr;
  for (int c = 0; c < x.columns; c++) {
    const auto& [clip, step] = w.columns[(size_t) c];
    if (! clip) { x.part.push_back (-1); last = nullptr; continue; }
    if (clip != last) { x.parts.push_back ({ clip->id, str (letter[clip->id]), c, c, step, clip == k }); last = clip; }
    x.parts.back().to = c + 1; x.part.push_back ((int) x.parts.size() - 1);
  }
  for (size_t i = 0; i < x.parts.size(); i++) {
    const auto& p = x.parts[i];
    const auto steps_ = drums::stepsOf (s, *t, *w.columns[(size_t) p.from].clip, beat.grid);
    for (const auto& g : steps_.strikes()) {
      const auto& n = (*steps_.clip.notes)[g[0]];
      const int c = p.from + steps_.stepOf (n) - p.step;
      if (c < p.from || c >= p.to) continue;
      auto& v = x.hits[{ n.note, c }];
      for (const auto j : g) v.push_back ((float) (*steps_.clip.notes)[j].vel);
    }
  }
  now = std::move (x);
  rows->grid.repaint(); line->repaint();
}
void DrumStage::letters() {
  juce::StringArray all;
  for (const auto& p : beat.patterns()) all.addIfNotAlreadyThere (str (p.letter));
  std::sort (all.begin(), all.end(), [] (const auto& a, const auto& b) { return a.length() != b.length() ? a.length() < b.length() : a < b; });
  const auto mine = str (beat.letter());
  const int n = (int) beat.alike();
  whom.setVisible (n > 1);
  whom.changeItemText (1, n == 2 ? "Both " + mine + " blocks" : "All " + juce::String (n) + " " + mine + " blocks");
  whom.setSelectedItemIndex (beat.alone ? 1 : 0, juce::dontSendNotification);
  const auto m = host.desk().song().bars();
  juce::StringArray spans;
  if (now.paged) for (int i = 0; i < now.pages; i++) {
    const auto* k = beat.block();
    const int a = now.from + i * now.many, b = std::min (a + now.many - 1, m.where (std::max (k->start, k->end() - .003)).bar);
    spans.add (a == b ? juce::String (a + 1) : juce::String (a + 1) + "\u2013"_u + juce::String (b + 1));
  }
  const auto key = all.joinIntoString (",") + ";" + mine + ";" + spans.joinIntoString (",") + ";" + juce::String (n) + ";" + juce::String (now.first);
  if (key == said) return;
  const bool over_ = all.size() > LETTERS;
  list.setVisible (over_); list.say (mine);
  const auto make = [&] (juce::OwnedArray<Press>& to, const juce::StringArray& texts) {
    while (to.size() > texts.size()) to.removeLast();
    while (to.size() < texts.size()) { auto* b = to.add (new Press (texts[to.size()])); b->size = 12; b->round = 6; bar.addAndMakeVisible (b); }
    for (int i = 0; i < texts.size(); i++) to[i]->setButtonText (texts[i]);
  };
  make (patterns, over_ ? juce::StringArray() : all); make (pages, spans);
  for (auto* b : patterns) { b->name ("Pattern " + b->getButtonText()); b->setToggleState (b->getButtonText() == mine, juce::dontSendNotification); b->onClick = [this, b] { song (b->getButtonText().toStdString()); }; }
  for (int i = 0; i < pages.size(); i++) { const int a = now.from + i * now.many; pages[i]->name ("Bars " + spans[i]); pages[i]->setToggleState (now.first == a, juce::dontSendNotification); pages[i]->onClick = [this, a] { page (a); }; }
  said = key;
  resized();
}
void DrumStage::sync() {
  beat.sync();
  const auto* t = beat.group();
  const bool some = t != nullptr;
  for (juce::Component* c : std::initializer_list<juce::Component*> { &mute, &solo, &ice, &kit, &save, &add, strip.get(), &bar, line.get(), &field }) c->setVisible (some);
  const bool several = beat.groups().size() > 1;
  name.setVisible (some && ! several); groups.setVisible (several);
  first.setVisible (! some);
  forget.setVisible (some && beat.ownKit());
  if (! t) { of.clear(); heads.clear(); rows->slims.clear(); now = {}; repaint(); return; }
  if (of != t->id) { of = t->id; now.first = -1; reveal(); }
  std::string key_ = t->id;
  for (const auto& p : t->drums()) key_ += "/" + idOf (p);
  if (key_ != heads) {
    heads = key_; rows->slims.clear();
    for (const auto& p : t->drums()) rows->addAndMakeVisible (rows->slims.add (new Slim (*this, t->id + "/" + idOf (p))));
    resized();
  }
  for (auto* s : rows->slims) s->sync();
  name.sync(); groups.say (str (t->name));
  mute.setToggleState (t->strip.mute, juce::dontSendNotification); solo.setToggleState (t->strip.solo, juce::dontSendNotification);
  showFreeze (ice, host, *t);
  kit.say (beat.kit().isEmpty() ? juce::String ("Not saved") : beat.kit());
  steps.setSelectedItemIndex ((int) (std::ranges::find (drums::GRIDS, beat.grid) - std::begin (drums::GRIDS)), juce::dontSendNotification);
  twice.setEnabled (! beat.draft()); wipe.setEnabled (! beat.draft()); swing.setEnabled (! beat.draft());
  along.setToggleState (chase(), juce::dontSendNotification);
  look(); letters(); swing.sync(); strip->sync(); bar.repaint(); repaint();
}
void DrumStage::follow() {
  const auto* t = beat.group();
  if (! t) return;
  const auto& p = host.desk().player;
  const double at = p.position();
  if (p.playing() && ! ran) beat.until = 0; // Play was pressed: nobody edits any more
  ran = p.playing();
  if (ran && chase() && ! beat.busy() && juce::Time::getMillisecondCounter() > beat.until && juce::ModalComponentManager::getInstance()->getNumModalComponents() == 0)
    if (const auto* k = strip->at (at); k && (k->id != beat.block()->id || ! now.sees (at))) { beat.go (t->id, k->id, at); sync(); }
  strip->follow(); rows->grid.follow();
  for (auto* s : rows->slims) s->follow();
  turnFreeze (ice);
  const auto [l, r] = host.peak (of);
  if (fall.tick (std::max (l, r))) repaint (SIDE - 14, 0, 14, 62);
}
bool DrumStage::key (const juce::KeyPress& k) {
  const auto* t = beat.group();
  if (! t || k.getModifiers().isAnyModifierKeyDown()) return false;
  if (const int by = k.isKeyCode (juce::KeyPress::downKey) ? 1 : k.isKeyCode (juce::KeyPress::upKey) ? -1 : 0) {
    const auto& pads = t->drums();
    const Place at (host.desk().strip());
    int was = by > 0 ? -1 : (int) pads.size();
    for (size_t i = 0; i < pads.size(); i++) if (at.track == t->id && idOf (pads[i]) == at.drum) was = (int) i;
    const int to = std::clamp (was + by, 0, (int) pads.size() - 1);
    rows->grid.pick (to, ! host.desk().player.playing());
    field.setViewPosition (0, std::clamp (field.getViewPositionY(), (to + 1) * ROW - field.getHeight(), to * ROW));
    return true;
  }
  if (const int n = rollOf (k); n && rows->grid.over) { const auto [r, c] = *rows->grid.over; if (r < (int) t->drums().size() && c < now.columns) rows->grid.stamp (r, c, n); return true; }
  return false;
}
void DrumStage::filesDropped (const juce::StringArray& f, int x, int y) {
  const auto* t = beat.group();
  if (! t || f.isEmpty() || beat.cold()) return;
  const int r = rows->getLocalPoint (this, juce::Point<int> (x, y)).y / ROW;
  const auto& pads = t->drums();
  const Place at (host.desk().strip());
  const auto id = y >= field.getY() && r >= 0 && r < (int) pads.size() ? idOf (pads[(size_t) r]) : at.track == t->id ? at.drum : std::string();
  if (id.empty()) { host.say ("Drop a sound file on the drum that should play it."); return; }
  host.desk().show (t->id + "/" + id);
  load (juce::File (f[0]), t->id, id);
}

// ---------- where things stand
void DrumStage::arrange() { // the controls above the steps, in as many lines as they need
  constexpr int HIGH = 24, LINE_ = 30;
  words.clear();
  const int wide = bar.getWidth();
  int x = 0, y = 3;
  const auto f = font (12);
  struct One { juce::String word; std::vector<std::pair<juce::Component*, int>> all; };
  const auto wide_ = [&] (const Press& b) { return std::max (26, (int) textWidth (f, b.getButtonText()) + 15); };
  std::vector<One> parts;
  One letters_ { "Pattern", {} };
  for (auto* b : patterns) letters_.all.emplace_back (b, wide_ (*b));
  if (list.isVisible()) letters_.all.emplace_back (&list, 50);
  letters_.all.emplace_back (&fresh, 26);
  parts.push_back (std::move (letters_));
  if (whom.isVisible()) parts.push_back ({ {}, { { &whom, 128 } } });
  if (! pages.isEmpty()) { One p; for (auto* b : pages) p.all.emplace_back (b, wide_ (*b)); parts.push_back (std::move (p)); }
  parts.push_back ({ "Grid", { { &steps, 92 } } });
  parts.push_back ({ "Swing", { { &swing, 84 }, { nullptr, 34 } } });
  One click { "A click makes", { { &brush, 84 } } };
  if (swell.isVisible()) click.all.emplace_back (&swell, 74);
  parts.push_back (std::move (click));
  parts.push_back ({ {}, { { &along, 58 }, { &twice, 60 }, { &wipe, 52 } } });
  for (const auto& p : parts) {
    const int word = p.word.isEmpty() ? 0 : (int) textWidth (f, p.word) + 7;
    int all = word;
    for (const auto& [c, w] : p.all) all += w + 3;
    if (x && x + all > wide) { x = 0; y += LINE_; }
    if (&p == &parts.back()) x = std::max (x, wide - all + 3);
    if (word) words.emplace_back (p.word, juce::Rectangle<int> (x, y, word, HIGH));
    int at = x + word;
    for (const auto& [c, w] : p.all) { if (c) c->setBounds (at, y, w, HIGH); else words.emplace_back (juce::String(), juce::Rectangle<int> (at, y, w, HIGH)); at += w + 3; }
    x += all + 11;
  }
  bar.setSize (wide, y + LINE_ - 3);
}
void DrumStage::resized() {
  const int w = std::max (60, getWidth() - STEPS - RIGHT);
  strip->setBounds (STEPS, 4, w, 66);
  bar.setBounds (STEPS, 76, w, 30); arrange();
  line->setBounds (STEPS, std::max (110, bar.getBottom() + 1), w, 19);
  name.setBounds (20, 6, SIDE - 42, 24); groups.setBounds (20, 6, SIDE - 42, 24);
  mute.setBounds (14, 34, 25, 22); solo.setBounds (42, 34, 25, 22); ice.setBounds (70, 34, 25, 22);
  forget.setBounds (SIDE - 30, 61, 22, 22); save.setBounds (forget.isVisible() ? SIDE - 80 : SIDE - 56, 61, 48, 22); kit.setBounds (14, 61, save.getX() - 17, 22);
  add.setBounds (14, 88, 92, 22);
  const int top = line->getBottom() + 1;
  field.setBounds (0, top, getWidth(), std::max (0, getHeight() - top));
  const int n = rows->slims.size() * ROW;
  rows->setSize (getWidth(), std::max (n, field.getHeight()));
  rows->resized();
  first.setBounds (getLocalBounds().withSizeKeepingCentre (110, 30).translated (0, 18));
  if (beat.group()) look();
}
void DrumStage::paint (juce::Graphics& g) {
  g.fillAll (STAGE);
  const auto* t = beat.group();
  if (! t) { g.setColour (Colour (0xffc9c7d4)); g.setFont (font (14)); g.drawText ("This song has no drums yet.", getLocalBounds().withSizeKeepingCentre (300, 24).translated (0, -18), juce::Justification::centred, false); return; }
  const auto& c = theme();
  g.setColour (c.ground); g.fillRect (0, 0, SIDE, getHeight()); g.setColour (c.line); g.fillRect (SIDE - 1, 0, 1, getHeight()); g.fillRect (0, field.getY() - 1, SIDE, 1);
  g.setColour (paperOf (*t)); g.fillRect (0, 0, host.desk().strip() == t->id ? 10 : 8, field.getY() - 1);
  const auto m = juce::Rectangle<int> (SIDE - 14, 5, 7, 52).toFloat();
  g.setColour (c.level); g.fillRoundedRectangle (m, 3);
  if (fall.now > 0) { g.setColour (c.ink); g.fillRoundedRectangle (m.withTop (m.getBottom() - m.getHeight() * fall.now), std::min (3.f, m.getHeight() * fall.now / 2)); }
  g.setColour (c.soft); g.setFont (font (11.5f));
  g.drawText (juce::String ((int) t->drums().size()) + (t->drums().size() == 1 ? " track" : " tracks"), 102, 34, 60, 22, juce::Justification::centredLeft, false);
  g.setColour (Colour (0xffc9c7d4)); g.setFont (font (12));
  for (const auto& [text, r] : words) g.drawText (text.isEmpty() ? juce::String (juce::roundToInt (drums::swingOf (*t) * 100)) + "%" : text, r.translated (bar.getX(), bar.getY()), juce::Justification::centredLeft, false);
}

PlayView::PlayView (Host& h) : drums (h), tabs ("Play", { "Drums" }, [] { return 0; }, [] (int) {}) {
  setTitle ("Play"); setOpaque (true); tabs.color = TAB;
  addAndMakeVisible (tabs); addAndMakeVisible (drums);
}
void PlayView::resized() { auto r = getLocalBounds(); tabs.setBounds (r.removeFromTop (DarkTabs::TALL)); drums.setBounds (r); }

} // namespace ui
