#pragma once
/* What the pictures of effects are made of: the effect that one shows and how it is turned, the sound that goes through it, points to drag, and the S that
   plays one band alone. As src/modulation-view.js of the Chrome version. The pictures themselves are in Pictures.cpp and the other files
   whose names begin with Picture. */
#include "../edit/Fields.h"
#include "../edit/Routes.h"
#include "../engine/audio/Fft.h"
#include "../engine/effects/Curves.h"
#include "Host.h"

namespace ui {

/* The effect that a picture shows. */
class Subject {
public:
  using Json = daw::Json;
  /* Settings by their names in `daw::edit::Field`. */
  using Changes = std::vector<std::pair<std::string, Json>>;
  Subject (Host&, std::string strip, std::string id);
  virtual ~Subject() = default;
  Host& host;
  const std::string strip, id;
  std::string type;
  /* Looks at how it is set now, and where automation has it. True if that is another way than before. */
  virtual bool refresh();
  const Json& data() const { return *had; }
  bool on() const { return lit; }
  daw::Settings p;     // of any effect but an EQ,
  daw::fx::Bands bands; // and of that
  double gain = 0;
  double operator[] (const std::string& id_) const { return p[id_]; }
  bool is (const char* id_, const char* word) const { return p.is (id_, word); }
  virtual const daw::edit::Dial& dial (const std::string& field) const;
  juce::String say (const std::string& field) const;
  juce::String say (const std::string& field, double v) const { return str (dial (field).say (v)); }
  /* How it is turned. All with the same `key` is one step to undo. What automation moves is left alone. */
  virtual void turn (const Changes&, const std::string& key);
  virtual double value (const std::string& field) const;
  /* Plays one part of it alone. */
  void listen (const std::string& part) { host.desk().listen (strip, id, part); }
  const std::string& listening() const { return host.desk().listening(); }
  /* The name of another track, or nothing if it is gone. */
  const daw::edit::Track* track (const std::string& other) const { return other.empty() || other == strip ? nullptr : host.desk().at (other); }
  double rate() const { return host.desk().cardRate(); }
  double beat() const { return host.desk().song().beat(); } // seconds
protected:
  /* For what is no effect: see Synths.h. */
  Subject (Host&, std::string strip, const std::string& type, const daw::Schema&);
  daw::edit::Shared<Json> had;
  bool lit = true, known = false;
  mutable std::map<std::string, daw::edit::Dial> dials;
};

/* The last of the sound, as the window has it: see engine/Glass.h. */
class Scope {
public:
  using Side = daw::Glass::Side;
  static constexpr int LONG = 1 << 15;
  explicit Scope (const daw::Glass& g) : glass (g) {}
  /* Takes in what is new. */
  void pull (double ms, double rate);
  int fresh() const { return added; }          // how many samples that was
  /* The last `n` samples of a side. */
  const float* last (Side s, int n) const { return sound[(size_t) s].data() + head[s < daw::Glass::otherL ? 0 : 1] + LONG - n; }
  float peak (Side s, int n) const;
  double power (Side s, int n) const;          // the mean of the squares
  /* Where a value is now, and the furthest from 0 that it was since the last time. */
  float value (int k) const { return now[(size_t) k]; }
  float furthest (int k) const { return most[(size_t) k]; }
  bool lively() const { return quiet < 2500; } // there was something to hear a moment ago
private:
  const daw::Glass& glass;
  std::array<std::vector<float>, daw::Glass::SIDES> sound = filled();
  static std::array<std::vector<float>, daw::Glass::SIDES> filled() { std::array<std::vector<float>, daw::Glass::SIDES> a; for (auto& x : a) x.assign ((size_t) LONG * 2, 0); return a; }
  std::array<float, daw::Glass::MANY> now {}, most {};
  int64_t at = -1, beside = -1;
  int head[2] { 0, 0 }, added = 0;
  double quiet = 1e9, still = 0, stillBeside = 0;
};

/* The spectrum of two sides as one, or of one part of them, smoothed over time. */
class Spectrum {
public:
  explicit Spectrum (Scope::Side left, double keep = .8) : side (left), smooth (keep) {}
  void tick (const Scope&, double ms, double l = .5, double r = .5);
  void clear() { std::ranges::fill (size, 0.f); }
  static constexpr int WIDE = 8192;
  /* Decibels around `f`, as far as the next column at `to`. */
  double level (double f, double to, double rate) const;
  double bin (int j) const { return 20 * std::log10 (std::max (1e-10, (double) size[(size_t) j])); } // decibels, at j times rate / WIDE
private:
  Scope::Side side;
  double smooth;
  std::vector<float> size = std::vector<float> (WIDE / 2, 0.f), wave = std::vector<float> (WIDE), work = std::vector<float> (WIDE * 2);
  daw::audio::Bins bins { WIDE };
};

/* Draws in the parts of a picture, at the strength that it has while the effect is on or off. Places are in pixels. */
struct Pen {
  juce::Graphics& g;
  float W, H, bright = 1;
  enum Side { left, middle, right };
  void box (Colour c, double x, double y, double w, double h) const { g.setColour (c.withMultipliedAlpha (bright)); g.fillRect (juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h)); }
  void fill (Colour c, const juce::Path& p) const { g.setColour (c.withMultipliedAlpha (bright)); g.fillPath (p); }
  void line (Colour c, double wide, const juce::Path&, std::initializer_list<float> dash = {}) const;
  void line (Colour c, double wide, double x0, double y0, double x1, double y1, std::initializer_list<float> dash = {}) const { juce::Path p; p.startNewSubPath ((float) x0, (float) y0); p.lineTo ((float) x1, (float) y1); line (c, wide, p, dash); }
  void dot (Colour c, double x, double y, double r) const { g.setColour (c.withMultipliedAlpha (bright)); g.fillEllipse ((float) (x - r), (float) (y - r), (float) r * 2, (float) r * 2); }
  /* Words on the line `y`. They stay readable on top of anything. */
  void words (const juce::String&, double x, double y, Colour, Side = left) const;
  /* The whole spectrum from 20 Hz to 20 kHz in a part of the picture, tilted so that balanced music looks about level. */
  juce::Path spectrum (const Spectrum&, double rate, double x, double y, double w, double h) const;
};
namespace pic {
  inline const Colour GREY { 0xffc9c7d4 }, DARK { 0xff1c1a26 }, SOUND { 0x4d8f8aa8 };
  constexpr double LOW = 20, HIGH = 20000, SPAN = 6.907755278982137;
  inline double xOf (double f) { return std::log (f / LOW) / SPAN; }
  inline double fOf (double x) { return LOW * std::exp (std::clamp (x, 0., 1.) * SPAN); }
  inline Colour white (int alpha) { return Colour ((uint32_t) alpha << 24 | 0xffffff); }
  inline Colour faint (Colour c, int alpha) { return c.withAlpha ((juce::uint8) alpha); }
  inline double dB (double x) { return 20 * std::log10 (std::max (x, 1e-6)); }
  /* The next place of a line, or its first. */
  inline void trace (juce::Path& p, juce::Point<float> to) { if (juce::Path::Iterator (p).next()) p.lineTo (to); else p.startNewSubPath (to); }
  juce::String number (double, int digits = 1); // with a real minus sign
  juce::String hertz (double f);                // "500" or "2k", for a scale
}

class Picture;

/* One point of a picture. Places go from 0 to 1 across and down. */
struct Point {
  enum class Look { dot, ring, cap, slim, badge };
  using Changes = Subject::Changes;
  using Place = std::pair<double, double>;
  juce::String name;
  Colour hue;
  Look look = Look::dot;
  std::string across, up;                         // the settings that the arrow keys move and a double-click resets
  std::function<Place()> at;
  std::function<Changes (double x, double y)> to; // what being there means
  std::function<bool()> when {};                  // if it is not always there
  bool back = false, over = false;                // whether the value grows to the left, or downwards
  std::function<Changes (Changes)> both {};       // what has to move along
  int band = -1;                                  // that it belongs to
  juce::String face {};                           // what is written on a badge,
  const char* sign = nullptr;                     // or drawn
};

class Picture : public juce::Component {
public:
  using Json = daw::Json;
  using Changes = Subject::Changes;
  using Field = daw::edit::Field;
  Picture (Subject&, const juce::String& what);
  ~Picture() override;
  /* After a change of anything. */
  void sync();
  /* For each picture of the screen. */
  void follow();
  /* Whether a setting stands beside the picture, and what stands above those, if anything does. */
  virtual bool shows (const Field&) const { return true; }
  virtual juce::Component* head() { return nullptr; }
  virtual int headTall (int) { return 0; }
  std::function<void()> picking; // another band was picked, so other settings stand beside it
  /* The strip beside, whose sound is looked at as well. */
  virtual std::string beside() const { return {}; }
  bool heard() const { return scope.lively(); } // whether it has something to show from the sound
  void paint (juce::Graphics&) override;
  void resized() override { place(); }
  juce::Component* node (const juce::String& name) const; // a point, or "S"

protected:
  struct Node; struct Solo;
  virtual void draw (Pen&) = 0;
  virtual void measure (double) {}                       // milliseconds since the last time
  virtual void synced() {}                               // after `refresh`, before points are placed
  virtual void put (const Changes& c, const std::string& key) { fx.turn (c, key); }
  virtual void chosen (int) {}                           // a point was taken, or has the keyboard now
  virtual void drag (int point, double dx, double dy, const juce::ModifierKeys&, const std::string& key); // by parts of the picture
  virtual void reset (int point);
  virtual bool key (int, const juce::KeyPress&) { return false; } // for more than the arrow keys
  virtual bool off (const Point&) const { return false; }
  virtual bool picked (const Point&) const { return false; }
  virtual float pale (const Point&) const { return 1; }
  virtual float aside (int) const { return 0; }          // pixels to the right, where two would be in one spot
  void points (std::vector<Point>);
  void place();
  void focus (int point); // gives it the keyboard
  std::string once (const char* what) { return what + std::to_string (++steps); } // for a step of its own to undo
  /* What the S beside a point does. */
  struct Alone {
    std::function<int()> at;                   // the point, or -1
    std::function<bool()> on; std::function<void (bool)> set;
    std::function<juce::String()> name;
    std::function<void (double dx, const std::string& key)> slide {}; // moves the band sideways by parts of the picture
  };
  void solo (Alone);
  /* Listens for a few seconds to set something. `hear` takes in what is new and is true if there was anything; `done` is for the end. */
  struct Finding { int kind; double heard = 0, since = 0; std::function<bool (double ms)> hear; std::function<void()> done; double needs = 5000; };
  std::optional<Finding> finding;
  void find (Finding);
  virtual void told() {}                                 // it has listened a little more, or stopped
  juce::String share() const { return finding ? "Listening " + juce::String (std::min (99, juce::roundToInt (finding->heard / finding->needs * 100))) + "%" : juce::String(); }

  Subject& fx;
  Scope scope;
  std::vector<Point> list;
  bool moved = true; // something has to be drawn
  bool deaf = false; // it has nothing to do with the sound, and is drawn only after a change
private:
  void grab (int, const juce::MouseEvent&);
  void pull (int, const juce::MouseEvent&);
  bool press (int, const juce::KeyPress&);
  std::vector<std::unique_ptr<Node>> nodes;
  std::unique_ptr<Solo> mark;
  struct { int point = -1; juce::Point<float> last; double x = 0, y = 0; bool moving = false; std::string key; } grip;
  double before = 0;
  int steps = 0;
};

/* The picture of an effect, or nothing for one that has none yet. */
std::unique_ptr<Picture> pictureOf (Subject&);
std::unique_ptr<Picture> eqPicture (Subject&);
std::unique_ptr<Picture> multibandPicture (Subject&);
std::unique_ptr<Picture> gatePicture (Subject&);
std::unique_ptr<Picture> envelopePicture (Subject&);
std::unique_ptr<Picture> bleedPicture (Subject&);
std::unique_ptr<Picture> motionPicture (Subject&); // phaser, flanger, chorus, ring modulator and rotary speaker
std::unique_ptr<Picture> delayPicture (Subject&);
std::unique_ptr<Picture> spacePicture (Subject&);
std::unique_ptr<Picture> distortionPicture (Subject&);
std::unique_ptr<Picture> phasePicture (Subject&);
std::unique_ptr<Picture> widthPicture (Subject&);

/* A row of small keys to choose a band with. */
class Keys : public juce::Component {
public:
  struct Key { juce::String face; const char* sign; Colour hue; bool on, picked, empty, far; juce::String name; };
  Keys (std::function<std::vector<Key>()>, std::function<void (int)>);
  ~Keys() override;
  void sync();
  void resized() override;
  static constexpr int TALL = 26;
private:
  struct One;
  std::function<std::vector<Key>()> get;
  std::function<void (int)> pick;
  std::vector<std::unique_ptr<One>> all;
};
/* A list of the other tracks, for an effect that can have to do with one. */
class TrackChoice : public Choice {
public:
  TrackChoice (Subject&, const juce::String& label, const juce::String& none, std::function<void (const std::string&)>);
  void sync (const std::string& now); // it hides where there is no other track
private:
  Subject& fx;
  const juce::String alone;
  std::function<void (const std::string&)> take;
  std::vector<std::string> ids;
};
/* The numbers of the picked point, to type over, in a corner of the picture. `put` takes what somebody typed or chose. */
class Numbers : public juce::Component {
public:
  using Put = std::function<void (const Subject::Changes&, const std::string& key)>;
  Numbers (Subject& s, Put p) : fx (s), put (std::move (p)) {}
  /* The settings that it is about now: knobs as numbers, and lists. Names that there are no settings for are left out. */
  void show (const juce::String& name, Colour, const std::vector<std::string>& ids);
  void sync();
  void arrange (int x, int y); // from there, as wide as it needs to be
  void paint (juce::Graphics&) override;
  void mouseDown (const juce::MouseEvent&) override {}
private:
  Subject& fx; Put put;
  juce::String title; Colour hue;
  struct Part { std::string id; std::unique_ptr<Readout> number; std::unique_ptr<Choice> list; std::vector<daw::edit::Option> options; int q = 0; };
  std::vector<Part> parts;
  std::vector<std::string> now;
};
/* A button that listens for a while, and says how far it is. */
struct Listener : Press {
  Listener (const juce::String& words, const juce::String& name_) : Press (words), plain (words) { size = 12.5f; name (name_); }
  void say (bool lit, const juce::String& now) { setToggleState (lit, juce::dontSendNotification); setButtonText (lit ? now : plain); }
  const juce::String plain;
};
/* A few controls in rows, for what stands above the settings. */
class Rows : public juce::Component {
public:
  void row (std::vector<std::pair<juce::Component*, int>>); // with how wide each would like to be. 0 takes what is left
  int tall() const;
  void resized() override;
private:
  std::vector<std::vector<std::pair<juce::Component*, int>>> rows;
};

} // namespace ui
