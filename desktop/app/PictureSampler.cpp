/* The pictures of the Sampler: which instrument, its recordings by key and velocity, and the note that comes out of one. As src/sampler-view.js of the Chrome
   version. The recordings are in a folder of the computer, which is chosen here as well. */
#include "../engine/instruments/Instrument.h"
#include "../engine/instruments/Recordings.h"
#include "Effects.h"
#include "Synths.h"

namespace ui {

using namespace pic;
using namespace daw::edit;
using daw::inst::Recordings;
using Kit = Recordings::Kit;

namespace {

inline const Colour TOUCH { 0xffffd84d }, START { 0xff6fd3ff }, ENDLESS { 0xff74e0a8 }, WAVE { 0xffffe9b0 }, HOLE { 0xff0c0b12 }, IVORY { 0xffdcdae6 };
const char* const NOT_HERE = "Its recordings are not on this computer";
const Kit& kitOf (const Voicing& fx) { return Recordings::kit (fx.p.text ("instrument")); }
double lift (const Voicing& fx) { return fx["oct"] * 12 + fx["semi"]; } // in semitones
juce::String size (int64_t bytes) { return juce::String ((double) bytes / 1e6, 1) + " MB"; }
juce::String percent (double v) { return juce::String ((int) std::floor (v * 100)) + "%"; }
/* The notes that sound, the newest first. */
struct Struck { int note, velocity; bool operator== (const Struck&) const = default; };
std::vector<Struck> struck (const Scope& s) { std::vector<Struck> out; for (int k = (int) daw::inst::Instrument::NOTES; k < daw::Glass::MANY; k++) if (const int v = (int) s.value (k); v > 0) out.push_back ({ v / 128, v % 128 }); return out; }

// ---------- its recordings: keys from left to right, velocity upwards. A press plays that key that hard
class MapPicture : public Picture {
public:
  explicit MapPicture (Voicing& s) : Picture (s, "Keys and layers"), sound (s) {
    points ({ { "Touch", TOUCH, Point::Look::dot, {}, "touch", [this] { return std::pair (1 - 10 / std::max (60., (double) getWidth()), down (at())); },
      [] (double, double y) { return Changes { { "touch", std::clamp (((FLOOR - y) / (FLOOR - TOP) * 127 - 64) / 63, -1., 1.) } }; } } });
    sync();
  }
  ~MapPicture() override { fx.host.touch().release ("map"); }
  void measure (double) override {
    if (auto s = struck (scope); s != notes) { notes = std::move (s); moved = true; }
    const auto all = Recordings::current();
    if (const double v = all->loaded (kitOf (sound)); v != loaded || all != had) { loaded = v; had = all; build(); moved = true; }
  }
  void synced() override { build(); }
  void draw (Pen& p) override {
    const double W = p.W, T = p.H, w = W / KEYS, foot = FLOOR * T + 4;
    const auto& kit = kitOf (sound);
    const int layers = (int) kit.tops.size();
    std::set<const Recordings::Zone*> lit;
    for (const auto& n : notes) if (const auto* z = zone (n)) lit.insert (z);
    for (const auto& a : areas) {
      const double x = std::round (across (a.from) * W) + .5, y = std::round (down (a.high) * T) + .5, wide = std::round (across (a.to + 1) * W) - x - .5, high = std::round (down (a.low - 1) * T) - y - .5;
      const auto hue = Colour::fromHSL ((float) ((220 - 190 * (layers < 2 ? .6 : (double) a.zone->layer / (layers - 1))) / 360), .62f, .62f, 1.f);
      p.box (hue.withAlpha (lit.contains (a.zone) ? .95f : .3f), x, y, wide, high);
      if (const double root = across (a.zone->key - juce::roundToInt (lift (sound)) + .5) * W; root > x && root < x + wide) p.box (hue.withAlpha (.9f), root - 1, y + high - 5, 2, 5); // the key it was recorded at
    }
    if (areas.empty()) p.words (NOT_HERE, W / 2, T * .45, GREY, Pen::middle);
    for (int k = LOWEST; k <= HIGHEST; k++) {
      const bool black = juce::MidiMessage::isMidiNoteBlack (k), on_ = std::ranges::any_of (notes, [k] (const auto& n) { return n.note == k; });
      p.box (on_ ? TOUCH : black ? HOLE : IVORY, across (k) * W + .5, foot, std::max (1., w - 1), T - foot - 3);
    }
    for (const auto& n : notes) p.dot (WHITE, across (n.note + .5) * W, down (n.velocity) * T, 4.5);
    p.box (TOUCH.withAlpha (.5f), 0, std::round (down (at()) * T), W, 1);
    p.words ("Hard", 7, 13, WHITE); p.words ("Touch " + fx.say ("touch"), W - 22, down (at()) * T + 4, TOUCH, Pen::right);
    if (! areas.empty() && loaded > 0 && loaded < 1) p.words ("Loading " + percent (loaded), W / 2, 13, GREY, Pen::middle);
  }
  void mouseDown (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) play (e); }
  void mouseDrag (const juce::MouseEvent& e) override { if (down_ >= 0) play (e); }
  void mouseUp (const juce::MouseEvent&) override { if (down_ >= 0) fx.host.touch().release ("map"); down_ = -1; }
private:
  static constexpr int LOWEST = 21, HIGHEST = 108, KEYS = HIGHEST - LOWEST + 1;
  static constexpr double TOP = .1, FLOOR = .82;
  struct Area { const Recordings::Zone* zone; int low, high, from, to; }; // velocities and keys
  static double across (double key) { return (key - LOWEST) / KEYS; }
  static double down (double velocity) { return FLOOR - velocity / 127 * (FLOOR - TOP); }
  double at() const { return 64 + fx["touch"] * 63; } // the point stands higher the harder it sounds
  const Recordings::Zone* zone (const Struck& n) const { const auto& kit = kitOf (sound); return had ? had->zone (kit, n.note + lift (sound), daw::inst::layerAt (kit, fx.p, n.velocity)) : nullptr; }
  /* Which recording each key plays at each velocity, as rectangles. */
  void build() {
    had = Recordings::current();
    const auto& kit = kitOf (sound);
    const auto now = std::tuple (had.get(), &kit, fx["velTone"], fx["touch"], lift (sound));
    if (now == made) return;
    made = now; areas.clear();
    for (int from = 1; from <= 127; ) {
      const int layer = daw::inst::layerAt (kit, fx.p, from);
      int to = from; while (to < 127 && daw::inst::layerAt (kit, fx.p, to + 1) == layer) to++;
      const size_t first = areas.size();
      for (int k = LOWEST; k <= HIGHEST; k++) if (const auto* z = had->zone (kit, k + std::round (lift (sound)), layer)) { if (areas.size() > first && areas.back().zone == z && areas.back().to == k - 1) areas.back().to = k; else areas.push_back ({ z, from, to, k, k }); }
      from = to + 1;
    }
    moved = true;
  }
  void play (const juce::MouseEvent& e) {
    const int key = std::clamp ((int) std::floor (e.position.x / std::max (1.f, (float) getWidth()) * KEYS) + LOWEST, LOWEST, HIGHEST);
    if (key == down_) return;
    const double y = e.position.y / std::max (1., (double) getHeight());
    down_ = key;
    fx.host.touch().press ("map", key, y > FLOOR ? 90 : std::round (std::clamp ((FLOOR - y) / (FLOOR - TOP) * 127, 1., 127.)));
  }
  Voicing& sound;
  std::shared_ptr<const Recordings> had;
  std::tuple<const Recordings*, const Kit*, double, double, double> made { nullptr, nullptr, 0, 0, 0 };
  std::vector<Area> areas;
  std::vector<Struck> notes;
  double loaded = -1;
  int down_ = -1;
};

// ---------- one note, from its start until it is gone
class NotePicture : public Picture {
public:
  explicit NotePicture (Voicing& s) : Picture (s, "A note"), sound (s) {
    points ({
      { "Start", START, Point::Look::dot, "start", {}, [this] { return std::pair (.02 + fx["start"] / LATEST * RAIL, HEAD + .03); }, [] (double x, double) { return Changes { { "start", std::clamp ((x - .02) / RAIL * LATEST, 0., LATEST) } }; } },
      { "Endless", ENDLESS, Point::Look::dot, {}, "endless", [this] { return std::pair (1 - 12 / std::max (60., (double) getWidth()), MID - fx["endless"] * (MID - HEAD - .06)); },
        [] (double, double y) { return Changes { { "endless", std::clamp ((MID - y) / (MID - HEAD - .06), 0., 1.) } }; }, [this] { return kitOf (sound).rings(); } } });
    sync();
  }
  void measure (double) override {
    const auto all = struck (scope);
    sounds = ! all.empty();
    if (sounds && ! (all[0] == last)) { last = all[0]; moved = true; }
    look();
  }
  void synced() override { look(); }
  void draw (Pen& p) override {
    const double W = p.W, T = p.H;
    for (int t = 1; t < (int) LONG; t++) { p.box (white (0x17), std::round (t / LONG * W), 0, 1, T); p.words (juce::String (t) + " s", t / LONG * W + 4, T - 6, GREY); }
    if (! zone || ! played) { p.words (zone ? "Loading" : NOT_HERE, W / 2, T * .5, GREY, Pen::middle); return; }
    const auto& kit = kitOf (sound);
    const double skip = std::min (fx["start"], played->duration() * .8), speed = std::exp2 ((last.note + lift (sound) - zone->key) / 12), endless = fx["endless"], forever = 1e9;
    const double wait = zone->loop ? std::max (0., zone->loop->first - skip) / speed : forever, rise = zone->loop ? zone->fall * endless * wait * speed / 20 : 0, high = (FOOT - HEAD) / 2 * T;
    const double a = std::max (fx["attack"], .002), sustain = fx["sustain"], decay = fx["decay"];
    const auto heard = [&] (double t) { // what is left of it after t seconds
      double at = skip + t * speed;
      if (zone->loop && at >= zone->loop->second) at = zone->loop->first + std::fmod (at - zone->loop->first, zone->loop->second - zone->loop->first);
      const double own = ! zone->loop ? 1 : std::pow (10, t < wait ? rise * t / wait : rise - zone->fall * (1 - endless) * speed * (t - wait) / 20);
      const auto i = (size_t) (at / STEP);
      return (i < shape.size() ? shape[i] : 0) * own * (t < a ? t / a : sustain + (1 - sustain) * std::exp (-(t - a) * 4 / decay));
    };
    if (zone->loop && wait < LONG) {
      const double x = wait / LONG * W; const bool right = x > W - 200;
      p.box (faint (ENDLESS, 0x14), x, HEAD * T, W - x, (FOOT - HEAD) * T);
      p.words (endless > .995 ? "Goes on until the key is let go" : "Loop, fading like the recording did", right ? W - 6 : x + 6, FOOT * T - 7, ENDLESS, right ? Pen::right : Pen::left);
    }
    juce::Path upper, lower;
    for (int i = 0; i <= (int) W; i += 2) { const double v = std::clamp (std::pow (heard (i / W * LONG) / .7, .6), 0., 1.) * high; trace (upper, { (float) i, (float) (MID * T - v) }); trace (lower, { (float) i, (float) (MID * T + v) }); }
    for (auto* s : { &upper, &lower }) { s->lineTo ((float) W, (float) (MID * T)); s->lineTo (0, (float) (MID * T)); s->closeSubPath(); p.fill (faint (WAVE, 0xc0), *s); }
    if (const double now = scope.value (0); sounds && now >= 0 && now < LONG) p.box (WHITE, now / LONG * W, HEAD * T, 1.5, (FOOT - HEAD) * T);
    p.words ("Start " + fx.say ("start"), 8, 14, START);
    p.words (str (noteName (last.note)) + (W > 380 ? ", velocity " + juce::String (last.velocity) : juce::String()) + (W > 260 ? ", layer " + juce::String (zone->layer + 1) + " of " + juce::String (kit.tops.size()) : juce::String()), W / 2, 14, GREY, Pen::middle);
    if (kit.rings()) p.words ("Endless " + fx.say ("endless"), W - 8, 14, ENDLESS, Pen::right);
  }
private:
  static constexpr double LONG = 8, HEAD = .16, FOOT = .86, MID = (HEAD + FOOT) / 2, STEP = .01, LATEST = 1.5, RAIL = .24;
  /* The recording that the last note plays, and the largest sample of every hundredth of a second of it. */
  void look() {
    const auto all = Recordings::current();
    const auto& kit = kitOf (sound);
    const auto* z = all->zone (kit, last.note + lift (sound), daw::inst::layerAt (kit, fx.p, last.velocity));
    const auto s = z ? all->held (*z) : nullptr;
    if (z == zone && s == played) return;
    zone = z; played = s; shape.clear(); moved = true;
    if (! s) return;
    const auto& x = s->sides[0];
    const auto n = (size_t) std::max (1., std::round (s->rate * STEP));
    for (size_t at = 0; at + n <= x.size(); at += n) { float top = 0; for (size_t j = at; j < at + n; j += 3) top = std::max (top, std::abs (x[j])); shape.push_back (top); }
  }
  Voicing& sound;
  Struck last { 60, 96 };
  bool sounds = false;
  const Recordings::Zone* zone = nullptr;
  daw::audio::SamplePtr played;
  std::vector<float> shape;
};

}

std::unique_ptr<Picture> mapPicture (Voicing& s) { return std::make_unique<MapPicture> (s); }
std::unique_ptr<Picture> notePicture (Voicing& s) { return std::make_unique<NotePicture> (s); }

// ---------- which instrument
struct Kits::One : juce::Button {
  One (const Kit& k) : juce::Button (k.name), kit (k) { setTitle (k.name); setMouseClickGrabsKeyboardFocus (false); }
  void sync (const daw::edit::Fetch& fetch) {
    const auto all = Recordings::current();
    const auto comes = fetch.making (kit.id);
    const double now = comes ? std::max (*comes, .001) : all->loaded (kit);
    if (all != from) { from = all; here = all->has (kit); big = size (all->bytes (kit)); }
    const auto text = comes ? "Getting it, " + percent (now) : ! here ? "Not on this computer" : now >= 1 ? big + ", loaded" : now > 0 ? "Loading, " + percent (now) : big;
    if (text != state || now != done) { state = text; done = now; repaint(); }
  }
  void paintButton (juce::Graphics& g, bool over, bool down) override {
    const auto c = findColour (on, true);
    const bool lit = getToggleState();
    const auto r = getLocalBounds().toFloat().reduced (.75f);
    if (lit || over || down) { g.setColour (lit ? c : c.withAlpha (down ? .2f : .1f)); g.fillRoundedRectangle (r, 7); }
    g.setColour (c); g.drawRoundedRectangle (r, 7, hasKeyboardFocus (false) ? 2.5f : 1.5f);
    g.setColour (lit ? findColour (off, true) : c);
    auto in = getLocalBounds().reduced (9, 2);
    const bool two = in.getHeight() >= 30;
    g.setFont (font (13, Weight::bold)); g.drawFittedText (getName(), two ? in.removeFromTop (in.getHeight() / 2 + 1) : in, two ? juce::Justification::bottomLeft : juce::Justification::centredLeft, 1, .8f);
    if (two) { g.setFont (font (11.5f)); g.drawFittedText (state, in, juce::Justification::topLeft, 1, .8f); }
    if (done > 0 && done < 1) g.fillRect (r.reduced (8, 0).withTop (r.getBottom() - 4).withHeight (2).withWidth ((r.getWidth() - 16) * (float) done));
  }
  const Kit& kit;
  juce::String state, big;
  double done = -1;
  bool here = false;
  std::shared_ptr<const Recordings> from;
};
Kits::Kits (Voicing& v) : fx (v), get ("Get the recordings"), folder ("Folder\u2026"_u) {
  setTitle ("Instrument");
  for (const auto& k : Recordings::kits()) { auto& b = *all.emplace_back (std::make_unique<One> (k)); b.onClick = [this, id = k.id] { choose (id); }; addAndMakeVisible (b); }
  folder.size = 12.5f; folder.name ("Choose the folder with the recordings"); folder.onClick = [this] { findRecordings (fx.host); };
  get.size = 12.5f; get.onClick = [this] { getRecordings (fx.host, kitOf (fx).id); sync(); };
  addAndMakeVisible (folder); addChildComponent (get);
  sync();
}
Kits::~Kits() = default;
void Kits::choose (const std::string& id) {
  if (fx.p.text ("instrument") == id) return;
  fx.host.touch().releaseNotes();
  fx.host.desk().turn ([&] (Song& s) { if (auto* t = s.edit (fx.strip)) for (auto& [type, d] : t->sources) if (type == fx.type) daw::edit::chooseRecordings (d.edit(), id); });
  fx.refresh(); sync();
}
void Kits::sync() {
  const auto& now = kitOf (fx);
  Recordings::current()->load (now);
  for (auto& b : all) { b->setToggleState (&b->kit == &now, juce::dontSendNotification); b->sync (fx.host.fetch()); }
  follow();
}
void Kits::follow() {
  auto& fetch = fx.host.fetch();
  for (auto& b : all) b->sync (fetch);
  const auto now = Recordings::current();
  const bool gets = fetch.busy(), wants = gets || std::ranges::any_of (Recordings::kits(), [&] (const Kit& k) { return now->there (k) < 1; });
  if (const juce::String text = gets ? "Stop" : "Get the recordings"; text != get.getButtonText()) { get.setButtonText (text); get.name (gets ? "Stop getting the recordings" : text); get.repaint(); }
  if (wants != get.isVisible()) { get.setVisible (wants); resized(); }
}
void Kits::resized() {
  auto r = getLocalBounds().withTrimmedTop (5);
  folder.setBounds (r.removeFromBottom (25).withWidth (std::min (r.getWidth(), 90)));
  r.removeFromBottom (5);
  if (get.isVisible()) { get.setBounds (r.removeFromBottom (25).withWidth (std::min (r.getWidth(), 135))); r.removeFromBottom (5); }
  const int n = (int) all.size(), high = std::min (44, (r.getHeight() - 5 * (n - 1)) / std::max (1, n));
  for (auto& b : all) { b->setBounds (r.removeFromTop (high)); r.removeFromTop (5); }
}

// ---------- where they are
namespace { juce::File homeOfRecordings() { return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Homemade DAW").getChildFile ("Samples"); } }
void openRecordings (juce::PropertiesFile& s) {
  const auto wish = s.getValue ("samples");
  const auto some = [] (const juce::File& f) { auto x = std::make_shared<const Recordings> (f); return std::ranges::any_of (Recordings::kits(), [&] (const auto& k) { return x->has (k); }) ? x : nullptr; };
  std::shared_ptr<const Recordings> found;
  if (juce::File::isAbsolutePath (wish)) found = some (wish);
  const auto home = homeOfRecordings();
  for (const auto& place : { home, home.getParentDirectory() }) if (! found) found = some (place);
  Recordings::use (found ? found : std::make_shared<const Recordings> (juce::File()));
}
void getRecordings (Host& host, const std::string& first) {
  auto& fetch = host.fetch();
  const auto now = Recordings::current()->folder;
  const bool beside = now != juce::File() && std::ranges::any_of (Recordings::kits(), [&] (const Kit& k) { return now.getChildFile (juce::String (k.id)).isDirectory(); });
  const auto to = beside ? now : homeOfRecordings();
  const auto read = [&host, to] { // what is in the folder by now
    auto all = std::make_shared<const Recordings> (to);
    if (std::ranges::none_of (Recordings::kits(), [&] (const Kit& k) { return all->has (k); })) return;
    host.settings().setValue ("samples", to.getFullPathName());
    Recordings::use (std::move (all)); host.desk().again (true);
  };
  const auto show = [&host] { if (host.desk().heard) host.desk().heard(); };
  if (fetch.busy()) { fetch.stop(); read(); host.say ("Stopped. What has arrived is kept."); show(); return; }
  fetch.arrived = [read, show] (const Kit&) { read(); show(); };
  fetch.over = [&host, read, show] (const std::string& wrong) {
    if (! wrong.empty()) read();
    host.say (wrong.empty() ? juce::String ("All recordings of the Sampler are on this computer now.") : str (wrong)); show();
  };
  host.say ("Getting " + size (fetch.left (Recordings (to))) + " of recordings from Open Samples by Jeffrey Brice and others. They are free to use in music.");
  fetch.begin (to, first); show();
}
void findRecordings (Host& host, std::function<void()> done) {
  static std::unique_ptr<juce::FileChooser> chooser;
  const auto had = Recordings::current()->folder;
  chooser = std::make_unique<juce::FileChooser> ("Choose the folder with the recordings of the Sampler", had != juce::File() ? had : juce::File::getSpecialLocation (juce::File::userHomeDirectory));
  chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [&host, done = std::move (done)] (const juce::FileChooser& f) {
    const auto at = f.getResult();
    if (at == juce::File()) return;
    const auto before = host.settings().getValue ("samples");
    host.settings().setValue ("samples", at.getFullPathName());
    openRecordings (host.settings());
    const auto now = Recordings::current();
    if (now->folder != at) { host.settings().setValue ("samples", before); openRecordings (host.settings()); host.say (at.getFileName() + " has no recordings of the Sampler. It needs a folder for each instrument, such as grand or wurlitzer."); return; }
    juce::StringArray names; for (const auto& k : Recordings::kits()) if (now->has (k)) names.add (k.name);
    host.say ("Found the recordings of " + names.joinIntoString (", ") + ".");
    host.desk().again (true);
    if (done) done();
  });
}

} // namespace ui
