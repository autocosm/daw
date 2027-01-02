/* The pictures of instruments: envelopes, the waves and the filter of the Subtractive synth, the harmonics of the Additive one, and step sequencers. */
#include "Synths.h"
#include "Effects.h"
#include "../engine/instruments/Harmonics.h"

namespace ui {

using namespace pic;
using namespace daw::edit;
using daw::Json;
using G = daw::Glass;

// ---------- the sound of a track
Voicing::Voicing (Host& h, const Track& t) : Subject (h, t.id, t.type, daw::Schema::source (t.type)) { refresh(); }
const Json& Voicing::params() const { static const Json none = Json::object(); const auto it = had->is_object() ? had->find ("params") : had->end(); return had->is_object() && it != had->end() ? *it : none; }
const Dial& Voicing::dial (const std::string& f) const { const auto it = known_.find (f); return it != known_.end() ? it->second : known_.emplace (f, dialIn (type, f)).first->second; }
double Voicing::value (const std::string& f) const {
  if (const auto v = moving (host.desk(), strip, "snd." + type + "." + f, dial (f))) return *v;
  const auto v = get (f);
  return v.is_number() ? v.get<double>() : dial (f).standard;
}
bool Voicing::refresh() {
  const auto* t = host.desk().at (strip);
  if (! t || t->type != type) return false;
  const Shared<Json>* mine = nullptr;
  for (const auto& [kind, d] : t->sources) if (kind == type) mine = &d;
  if (! mine) return false;
  const auto begins = "snd." + type + ".";
  bool led = false;
  if (t->lanes->is_array()) for (const auto& l : *t->lanes) led = led || (l.is_object() && l.value ("id", std::string()).starts_with (begins));
  if (known && mine->same (had) && ! led) return false;
  known = true; had = *mine;
  p = daw::Settings (daw::Schema::source (type)); p.read (params());
  if (led) for (const auto& l : *t->lanes) if (l.is_object()) if (const auto lane = l.value ("id", std::string()); lane.starts_with (begins)) {
    const auto f = lane.substr (begins.size());
    if (const auto v = moving (host.desk(), strip, lane, dial (f)); v && p.has (f) && p.at (f).text.empty()) p.set (f, *v);
  }
  return true;
}
void Voicing::turn (const Changes& all, const std::string&) {
  Changes free;
  for (const auto& c : all) {
    const auto lane = "snd." + type + "." + c.first;
    if (host.pen().could (strip, lane) && value (c.first) == (c.second.is_number() ? c.second.get<double>() : NAN)) continue;
    if (get (c.first) != c.second || moving (host.desk(), strip, lane, dial (c.first))) if (may (host, strip, lane, str (dial (c.first).label))) free.push_back (c);
  }
  if (! free.empty()) edit ([&] (Json& x) { for (const auto& [f, v] : free) setSetting (type, x, f, v); });
}
void Voicing::edit (const std::function<void (Json&)>& f) {
  host.desk().turn ([&] (Song& s) { if (auto* t = s.edit (strip)) for (auto& [kind, d] : t->sources) if (kind == type) f (d.edit()["params"]); });
  refresh();
}

// ---------- levels to draw
Drawing::Drawing (Subject& s, const juce::String& what, float a, float b) : Picture (s, what), above (a), below (b) { setWantsKeyboardFocus (true); setMouseCursor (juce::MouseCursor::CrosshairCursor); }
std::pair<int, double> Drawing::spot (juce::Point<float> p) const {
  const int n = count();
  return { std::clamp ((int) std::floor (p.x / (float) std::max (1, getWidth()) * (float) n), 0, std::max (0, n - 1)), std::clamp (1. - (p.y - above) / std::max (1.f, (float) getHeight() - above - below), 0., 1.) };
}
void Drawing::mouseDown (const juce::MouseEvent& e) { if (e.mods.isPopupMenu() || count() == 0) return; byKey = false; last = spot (e.position); now = last.first; raise ({ last }); sync(); }
void Drawing::mouseDrag (const juce::MouseEvent& e) {
  if (e.mods.isPopupMenu() || count() == 0) return;
  const auto to = spot (e.position);
  Heights all;
  if (to.first == last.first) all.push_back (to);
  else for (int way = to.first > last.first ? 1 : -1, k = last.first + way; ; k += way) { all.emplace_back (k, last.second + (to.second - last.second) * (k - last.first) / (to.first - last.first)); if (k == to.first) break; } // also what a quick stroke jumped over
  last = to; now = to.first;
  raise (all); sync();
}
bool Drawing::keyPressed (const juce::KeyPress& k) {
  if (k.getModifiers().isCommandDown() || k.getModifiers().isAltDown() || count() == 0) return false;
  const int side = k.isKeyCode (juce::KeyPress::rightKey) ? 1 : k.isKeyCode (juce::KeyPress::leftKey) ? -1 : 0, up = k.isKeyCode (juce::KeyPress::upKey) ? 1 : k.isKeyCode (juce::KeyPress::downKey) ? -1 : 0;
  if (! side && ! up) return false;
  byKey = true; now = std::clamp (now + side, 0, count() - 1);
  if (up) raise ({ { now, std::clamp (height (now) + up * step(), 0., 1.) } });
  setDescription (words (now)); sync();
  return true;
}

namespace {

inline const Colour TONE_A { 0xff6fd3ff }, TONE_B { 0xffff9a8f }, SUB { 0xffd9a2ff }, FILTER { 0xffffd84d }, ENV { 0xffffa552 };

// ---------- an envelope: each stage as wide as its knob is turned
class EnvelopePicture : public Picture {
public:
  EnvelopePicture (Voicing& s, const juce::String& name, const std::array<std::string, 4>& i, Colour c) : Picture (s, name), ids (i), hue (c) {
    deaf = true;
    const auto& [a, d, u, r] = ids;
    points ({
      { name + ", attack", hue, Point::Look::dot, a, {}, [this] { return std::pair (xa(), y (1)); }, [this] (double x, double) { return Changes { { ids[0], back (0, (x - LEFT) / WIDE[0]) } }; } },
      { name + ", decay and sustain", hue, Point::Look::dot, d, u, [this] { return std::pair (xd(), y (fx[ids[2]])); }, [this] (double x, double v) { return Changes { { ids[1], back (1, (x - xa() - .015) / WIDE[1]) }, { ids[2], std::clamp ((FLOOR - v) / (FLOOR - TOP), 0., 1.) } }; } },
      { name + ", release", hue, Point::Look::dot, r, {}, [this] { return std::pair (xr(), y (0)); }, [this] (double x, double) { return Changes { { ids[3], back (3, (x - xs() - .015) / WIDE[3]) } }; } } });
    sync();
  }
  void draw (Pen& p) override {
    const double W = p.W, H = p.H, sus = fx[ids[2]], X[] { LEFT * W, xa() * W, xd() * W, xs() * W, xr() * W };
    const auto Y = [&] (double v) { return y (v) * H; };
    p.box (white (0x17), 0, std::round (Y (0)), W, 1); p.box (white (0x17), 0, std::round (Y (1)), W, 1);
    juce::Path line; line.startNewSubPath ((float) X[0], (float) Y (0));
    const auto to = [&] (double x, double v) { line.lineTo ((float) x, (float) Y (v)); };
    to (X[1], 1);
    for (int i = 1; i <= 24; i++) { const double k = i / 24.; to (X[1] + (X[2] - X[1]) * k, sus + (1 - sus) * (std::exp (-4 * k) - std::exp (-4.) * k)); }
    to (X[3], sus);
    for (int i = 1; i <= 24; i++) { const double k = i / 24.; to (X[3] + (X[4] - X[3]) * k, sus * (std::exp (-5 * k) - std::exp (-5.) * k)); }
    auto under = line; under.closeSubPath();
    p.fill (faint (hue, 0x2e), under); p.line (hue, 2.2, line);
    constexpr double at[] { .025, .27, .53, .975 };
    for (size_t i = 0; i < 4; i++) p.words (juce::String::charToString ("ADSR"[i]) + " " + fx.say (ids[i]), at[i] * W, H - 6, GREY, i == 3 ? Pen::right : Pen::left);
  }
private:
  static constexpr double WIDE[] { .27, .29, .1, .29 }, LEFT = .025, TOP = .13, FLOOR = .76;
  double x (size_t i) const { return fx.dial (ids[i]).position (fx[ids[i]]); }
  static double y (double v) { return FLOOR - v * (FLOOR - TOP); }
  double back (size_t i, double v) const { return fx.dial (ids[i]).value (v); }
  double xa() const { return LEFT + x (0) * WIDE[0]; }
  double xd() const { return xa() + .015 + x (1) * WIDE[1]; }
  double xs() const { return xd() + WIDE[2]; }
  double xr() const { return xs() + .015 + x (3) * WIDE[3]; }
  const std::array<std::string, 4> ids;
  const Colour hue;
};

// ---------- Subtractive: the harmonics of the waves, and what the filter leaves of them
class FilterPicture : public Picture {
public:
  explicit FilterPicture (Voicing& s) : Picture (s, "Waves and filter"), sound (s) {
    points ({
      { "Envelope on the filter", ENV, Point::Look::ring, "fAmount", {}, [this] { return std::pair (across (fx["cutoff"] * std::exp2 (fx["fAmount"])), FOOT); }, [this] (double x, double) { return Changes { { "fAmount", std::log2 (START * std::exp (x * REACH) / fx["cutoff"]) } }; } },
      { "Filter", FILTER, Point::Look::dot, "cutoff", "resonance", [this] { return std::pair (across (fx["cutoff"]), peak()); }, [] (double x, double y) { return Changes { { "cutoff", hz (x) }, { "resonance", std::clamp ((.5 - y) / .36 * 24, 0., 24.) } }; } } });
    sync();
  }
  void synced() override { steep = sound.get ("slope") == 24; kind = fx.p.text ("filterType"); }
  void measure (double ms) override { spectrum.tick (scope, ms); }
  void draw (Pen& p) override {
    const double W = p.W, H = p.H, base = down (BOTTOM) * H, cutoff = fx["cutoff"], env = fx["fAmount"];
    for (const double f : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 }) { const double x = across (f) * W; p.box (white (0x17), std::round (x), 0, 1, H); p.words (hertz (f), x + 4, H - 5, GREY); }
    if (scope.lively()) { // what is sounding now
      juce::Path s; s.startNewSubPath (0, (float) H);
      for (double x = 0; x <= W; x += 2) { const double f = hz (x / W); s.lineTo ((float) x, (float) std::min (H, down (spectrum.level (f, hz ((x + 2) / W), fx.rate()) + 3 * std::log2 (std::max (f, 60.) / 250) + 22) * H)); }
      s.lineTo ((float) W, (float) H); s.closeSubPath(); p.fill (white (0x1f), s);
    }
    const auto waves = [&] (Colour hue, std::string_view shape, double width, double level, double ratio) {
      if (level <= .001) return;
      for (int n = 1; n <= 80; n++) {
        const double f = MIDDLE * ratio * n, v = level * partial (shape, n, width);
        if (f > 20000) break;
        if (v < 1e-4) continue;
        const double db = 20 * std::log10 (v), x = std::round (across (f) * W), thick = n < 6 ? 3 : n < 20 ? 2 : 1.2;
        if (x < 0) continue;
        p.box (faint (hue, 0x38), x, down (db) * H, thick, std::max (0., base - down (db) * H));
        if (const double y = down (db + bend (f, cutoff)) * H; y < base) p.box (hue, x, y, thick, base - y);
      }
    };
    if (const double noise = fx["noise"]; noise > 0) {
      juce::Path s; s.startNewSubPath (0, (float) base);
      for (double x = 0; x <= W; x += 3) s.lineTo ((float) x, (float) std::min (base, down (20 * std::log10 (noise) - 26 + bend (hz (x / W), cutoff)) * H));
      s.lineTo ((float) W, (float) base); s.closeSubPath(); p.fill (white (0x2b), s);
    }
    waves (TONE_A, fx.p.text ("oscAShape"), fx["oscAWidth"], fx["oscALevel"], std::exp2 (fx["oscAOct"] + fx["oscASemi"] / 12));
    waves (TONE_B, fx.p.text ("oscBShape"), fx["oscBWidth"], fx["oscBLevel"], std::exp2 (fx["oscBOct"] + fx["oscBSemi"] / 12));
    waves (SUB, "sine", .5, fx["sub"], .5);
    const auto line = [&] (double at) { juce::Path s; for (double x = 0; x <= W; x += 2) trace (s, { (float) x, (float) (std::clamp (down (bend (hz (x / W), std::clamp (at, 10., 24000.))), -.1, 1.1) * H) }); return s; };
    if (std::abs (env) > .02) {
      p.line (faint (ENV, 0x90), 1.6, line (cutoff * std::exp2 (env)), { 4, 4 });
      const double a = across (cutoff) * W, b = std::clamp (across (cutoff * std::exp2 (env)), 0., 1.) * W;
      p.box (faint (ENV, 0x80), std::min (a, b), FOOT * H - 1, std::abs (b - a), 2);
    }
    p.line (FILTER, 2.4, line (cutoff));
    const double x = across (cutoff) * W; const bool right = x > W * .62;
    p.words (fx.say ("cutoff") + ", " + fx.say ("resonance"), x + (right ? -15 : 15), peak() * H - 11, FILTER, right ? Pen::right : Pen::left);
    const double e = std::clamp (across (cutoff * std::exp2 (env)), .01, .99) * W; const bool side = e > W * .7;
    p.words ("Env " + fx.say ("fAmount"), e + (side ? -14 : 14), FOOT * H - 8, ENV, side ? Pen::right : Pen::left);
    double at = 10;
    for (const auto& [name, hue, on_] : { std::tuple ("A", TONE_A, fx["oscALevel"]), std::tuple ("B", TONE_B, fx["oscBLevel"]), std::tuple ("Sub", SUB, fx["sub"]) }) if (on_ > 0) { p.words (name, at, 18, hue); at += 22; }
  }
private:
  static constexpr double START = 25, REACH = 6.684611727667927, MIDDLE = 261.63, HIGHEST = 27, BOTTOM = -57, FOOT = .8;
  static double across (double f) { return std::log (f / START) / REACH; }
  static double hz (double x) { return START * std::exp (std::clamp (x, 0., 1.) * REACH); }
  static double down (double db) { return std::clamp ((HIGHEST - db) / (HIGHEST - BOTTOM), 0., 1.05); }
  double peak() const { return .5 - fx["resonance"] / 24 * .36; }
  static double partial (std::string_view s, int n, double w) {
    if (s == "sine") return n == 1;
    if (s == "triangle") return n % 2 ? .81 / (n * n) : 0;
    if (s == "sawtooth") return .45 / n;
    if (s == "square") return n % 2 ? .64 / n : 0;
    return .7 / n * std::abs (std::sin (n * juce::MathConstants<double>::pi * w));
  }
  /* What the filter does to a frequency, in decibels. */
  double bend (double f, double cutoff) const {
    const double x = f / cutoff, q = fx["resonance"], rise = kind == "highpass" ? 40 * std::log10 (x) : 0, off = std::pow (1 - x * x, 2);
    const auto stage = [&] (double db) { return rise - 10 * std::log10 (off + std::pow (x / std::pow (10, db / 20), 2)); };
    const auto pass = [&] (double v) { return 20 * std::log10 (x / v) - 10 * std::log10 (off + std::pow (x / v, 2)); };
    return kind == "bandpass" ? pass (.5 + q * .5) + (steep ? pass (.7) : 0) : steep ? stage (q + 2.33) + stage (-5.33) : stage (q);
  }
  Voicing& sound;
  Spectrum spectrum { G::inL, .7 };
  bool steep = false;
  std::string kind;
};

// ---------- Additive: harmonics to draw, and the way from Tone A to Tone B
class HarmonicPicture : public Drawing {
public:
  HarmonicPicture (Voicing& s, const char& t) : Drawing (s, "Harmonics", HEAD, TAIL), tone (t) {
    deaf = true;
    points ({ { "Morph", WHITE, Point::Look::dot, "morph", {}, [this] { return std::pair (FROM + fx["morph"] * (TO - FROM), 1 - 13 / std::max (60., (double) getHeight())); }, [] (double x, double) { return Changes { { "morph", std::clamp ((x - FROM) / (TO - FROM), 0., 1.) } }; } } });
    sync();
  }
  void synced() override { a = daw::inst::levelsOf (fx.p.text ("toneA")); b = daw::inst::levelsOf (fx.p.text ("toneB")); mix = daw::inst::harmonics (fx.p); }
  void draw (Pen& p) override {
    const double W = p.W, H = p.H, w = W / N, high = H - HEAD - TAIL, most = *std::ranges::max_element (mix), top = most > 0 ? most : 1;
    const bool second = tone == 'B';
    const auto &mine = second ? b : a, &other = second ? a : b;
    const Colour hue = second ? TONE_B : TONE_A, that = second ? TONE_A : TONE_B;
    const auto y = [&] (double v) { return HEAD + high * (1 - tall (v)); };
    juce::Path line;
    for (int i = 0; i < N; i++) {
      const double x = i * w; const bool out = i >= fx["partials"];
      const auto at = [&] (const daw::inst::Levels& l) { return l[(size_t) i]; };
      p.box (white (i % 2 ? 0x08 : 0x10), x, HEAD, w, high);
      p.box (out ? faint (hue, 0x40) : hue, x + 1.5, y (at (mine)), w - 3, HEAD + high - y (at (mine)));
      if (at (other) > 0) p.box (out ? faint (that, 0x40) : that, x + 1.5, y (at (other)) - 1, w - 3, 2);
      if (marked (i)) { p.g.setColour (WHITE); p.g.drawRect (juce::Rectangle<float> ((float) x, HEAD, (float) w, (float) high), 1.5f); }
      if (w > 17 || i % 4 == 3 || i == 0) { p.g.setFont (font (10.5f)); p.g.setColour (out ? GREY.withAlpha (.45f) : GREY); p.g.drawText (juce::String (i + 1), juce::Rectangle<float> ((float) (x - 8), (float) H - TAIL + 1, (float) w + 16, 14), juce::Justification::centred, false); }
      trace (line, { (float) x, (float) y (at (mix) / top) }); trace (line, { (float) (x + w), (float) y (at (mix) / top) }); // what sounds: morphed, tilted and cut off
    }
    p.line (WHITE, 1.4, line);
    p.words (second ? "Tone B" : "Tone A", 8, 16, hue); p.words (second ? "Tone A" : "Tone B", 62, 16, that); p.words ("What sounds", 116, 16, WHITE);
    p.words ("Morph " + fx.say ("morph"), W - 8, 16, GREY, Pen::right);
    const double at = H - 13, l = FROM * W, r = TO * W;
    p.g.setGradientFill (juce::ColourGradient (TONE_A, (float) l, 0, TONE_B, (float) r, 0, false)); p.g.fillRect (juce::Rectangle<float> ((float) l, (float) at - 1.5f, (float) (r - l), 3));
    p.words ("Tone A", l - 14, at + 4, TONE_A, Pen::right); p.words ("Tone B", r + 14, at + 4, TONE_B);
  }
protected:
  int count() const override { return N; }
  double height (int i) const override { return tall ((tone == 'B' ? b : a)[(size_t) i]); }
  void raise (const Heights& all) override {
    const auto& was = tone == 'B' ? b : a;
    std::vector<double> v (was.begin(), was.end());
    for (const auto& [i, y] : all) v[(size_t) i] = y < .012 ? 0 : std::pow (10, (y - 1) * DEEP / 20);
    fx.turn ({ { tone == 'B' ? "toneB" : "toneA", patch::tone (v) } }, "draw");
  }
  juce::String words (int i) const override { return juce::String ("Tone ") + juce::String::charToString (tone) + ", harmonic " + juce::String (i + 1) + ": " + juce::String (juce::roundToInt ((tone == 'B' ? b : a)[(size_t) i] * 100)) + "%"; }
private:
  static constexpr int N = daw::inst::HARMONICS;
  static constexpr float HEAD = 24, TAIL = 40;
  static constexpr double DEEP = 54, FROM = .12, TO = .88;
  static double tall (double v) { return v > 0 ? std::clamp (1 + 20 * std::log10 (v) / DEEP, 0., 1.) : 0; }
  const char& tone;
  daw::inst::Levels a {}, b {}, mix {};
};

// ---------- a step sequencer
class StepsPicture : public Drawing {
public:
  StepsPicture (Voicing& s, const patch::Module& x) : Drawing (s, str (x.name), 6, 6), m (x.id), hue (cableHue (x.id)) { sync(); }
  void synced() override { steps = patch::levels (fx.p.text (m + "Steps")); shape = fx.p.text (m + "Shape"); notes = fx.is ((m + "Snap").c_str(), "notes"); }
  void measure (double ms) override {
    alive = scope.peak (G::inL, 4096) > 1e-5f || scope.peak (G::inR, 4096) > 1e-5f;
    juce::ignoreUnused (ms);
    const auto w = where(); const int at = w ? (int) *w : -1;
    if (at != lit) { lit = at; moved = true; }
  }
  void draw (Pen& p) override {
    const double W = p.W, H = p.H; const int n = count(); const double w = W / std::max (1, n);
    const auto Y = [&] (double v) { return 6 + (1 - v) / 2 * (H - 12); };
    if (notes) for (int k = -24; k <= 24; k += 12) p.box (white (k ? 0x17 : 0x45), 0, std::round (Y (k / 24.)), W, 1); else p.box (white (0x45), 0, std::round (Y (0)), W, 1);
    for (int i = 0; i < n; i++) {
      const double x = i * w, v = steps[(size_t) i], ground = shape == "fall" || shape == "rise" ? -1 : 0;
      const double a = shape == "rise" ? -1 : v, b = shape == "glide" ? steps[(size_t) ((i + 1) % n)] : shape == "fall" ? -1 : v;
      const bool on = i == lit;
      if (i % 4 == 0) p.box (white (0x0c), x, 0, w, H);
      if (on) p.box (white (0x24), x, 0, w, H);
      juce::Path line;
      for (int k = 0; k <= 12; k++) { const double q = k / 12.; trace (line, { (float) (x + 1.5 + (w - 3) * q), (float) Y (a + (b - a) * (shape == "fall" ? 1 - std::pow (1 - q, 3) : q)) }); }
      auto under = line; under.lineTo ((float) (x + w - 1.5), (float) Y (ground)); under.lineTo ((float) (x + 1.5), (float) Y (ground)); under.closeSubPath();
      p.fill (faint (hue, on ? 0x90 : 0x48), under); p.line (on ? WHITE : hue, 2.6, line);
      if (marked (i)) { p.g.setColour (WHITE); p.g.drawRect (juce::Rectangle<float> ((float) x + 1, 1, (float) w - 2, (float) H - 2), 1.5f); }
      if (w > 26 && notes) p.words (say (v).replace (" st", ""), x + w / 2, v > .7 ? Y (v) + 16 : Y (v) - 6, WHITE, Pen::middle);
    }
  }
protected:
  int count() const override { return (int) steps.size(); }
  double height (int i) const override { return (steps[(size_t) i] + 1) / 2; }
  double step() const override { return notes ? .5 / patch::OCTAVES : .02; }
  void raise (const Heights& all) override {
    auto v = steps;
    for (const auto& [i, y] : all) { const double x = y * 2 - 1; v[(size_t) i] = notes ? std::round (x * patch::OCTAVES) / patch::OCTAVES : std::abs (x) < .04 ? 0 : x; }
    fx.turn ({ { m + "Steps", patch::text (v) } }, "draw");
  }
  juce::String words (int i) const override { return getTitle() + ", step " + juce::String (i + 1) + " of " + juce::String (count()) + ": " + say (steps[(size_t) i]); }
private:
  juce::String say (double v) const { Dial d; d.unit = notes ? "st" : "%"; d.bipolar = true; d.min = -100; d.max = 100; return str (d.say (notes ? std::round (v * patch::OCTAVES) : v)); }
  /* Where it is in what is heard, or nothing when nothing sounds. */
  std::optional<double> where() const {
    const auto& player = fx.host.desk().player;
    const bool playing = player.playing();
    if (steps.empty() || (! alive && ! playing)) return {};
    std::optional<double> t;
    if (playing && fx.is ((m + "Run").c_str(), "song")) t = player.position();
    else {
      if (const float own = scope.value (0); own > 0) t = own;
      if (const auto hand = fx.host.touch().since (fx.strip); hand && alive) t = std::min (*hand, t.value_or (*hand));
    }
    if (! t) return {};
    return std::fmod (*t / (patch::length ((int) fx[m + "Note"]) * fx.beat()) + 1e-6, (double) steps.size());
  }
  const std::string m;
  const Colour hue;
  std::vector<double> steps;
  std::string shape;
  bool notes = false, alive = false;
  int lit = -1;
};

}

std::unique_ptr<Picture> envelopePicture (Voicing& s, const juce::String& name, const std::array<std::string, 4>& ids, Colour c) { return std::make_unique<EnvelopePicture> (s, name, ids, c); }
std::unique_ptr<Picture> filterPicture (Voicing& s) { return std::make_unique<FilterPicture> (s); }
std::unique_ptr<Picture> harmonicPicture (Voicing& s, const char& tone) { return std::make_unique<HarmonicPicture> (s, tone); }
std::unique_ptr<Picture> stepsPicture (Voicing& s, const patch::Module& m) { return std::make_unique<StepsPicture> (s, m); }

// ---------- the wave of what is heard
Oscilloscope::Oscilloscope (Host& h) : host (h), scope (h.desk().player.glass) { setTitle ("The wave of what this track plays"); setInterceptsMouseClicks (false, false); before = juce::Time::getMillisecondCounterHiRes(); }
void Oscilloscope::follow() {
  const double t = juce::Time::getMillisecondCounterHiRes(), ms = std::clamp (t - before, 1., 500.);
  before = t;
  scope.pull (ms, host.desk().cardRate());
  const bool now = scope.peak (G::otherL, WIDE * 2) > 1e-4f || scope.peak (G::otherR, WIDE * 2) > 1e-4f;
  if (now || loud) repaint();
  loud = now;
}
void Oscilloscope::paint (juce::Graphics& g) {
  const float W = (float) getWidth(), H = (float) getHeight();
  g.setColour (DARK); g.fillRoundedRectangle (getLocalBounds().toFloat(), 6);
  g.setColour (WHITE.withAlpha (.13f));
  for (int i = 1; i < 10; i++) g.fillRect (std::round (W * (float) i / 10), 0.f, 1.f, H);
  for (int i = 1; i < 4; i++) g.fillRect (0.f, std::round (H * (float) i / 4), W, 1.f);
  const auto *l = scope.last (G::otherL, WIDE * 2), *r = scope.last (G::otherR, WIDE * 2);
  const auto at = [&] (int i) { return (l[i] + r[i]) / 2; };
  float big = 0; int z = 0;
  for (int i = 0; i < WIDE; i++) big = std::max (big, std::abs (at (i)));
  for (int i = 1; i < WIDE; i++) if (at (i - 1) < 0 && at (i) >= 0) { z = i; break; } // from a rising edge, so that a steady note stands still
  const float zoom = std::min (3.f, .8f / std::max (big, .01f));
  juce::Path p;
  for (int i = 0; i < WIDE; i += 2) trace (p, { (float) i / (WIDE - 1) * W, std::clamp (H / 2 - at (z + i) * zoom * H * .5f, 1.f, H - 1) });
  g.setColour (WHITE); g.strokePath (p, juce::PathStrokeType (2, juce::PathStrokeType::curved));
}

// ---------- a sample
void SamplePicture::show (std::shared_ptr<const Peaks> p, double a, double b) {
  if (p == peaks && a == start && b == end) return;
  peaks = std::move (p); start = a; end = b; repaint();
}
void SamplePicture::paint (juce::Graphics& g) {
  const float W = (float) getWidth(), H = (float) getHeight();
  g.setColour (Colour (0xff142c36)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 7);
  if (! peaks) { g.setColour (Colour (0xffe9f3f5)); g.setFont (font (13)); g.drawFittedText ("Drop an audio file on this track\u2019s row"_u, getLocalBounds().reduced (10), juce::Justification::centred, 2); return; }
  for (int x = 0; x < getWidth(); x++) {
    float top = 0;
    for (int s = 0; s < peaks->sides; s++) {
      const auto& all = peaks->side[s]; const auto n = (double) all.size();
      for (size_t i = (size_t) (x / (double) W * n), e = std::max (i + 1, (size_t) ((x + 1) / (double) W * n)); i < e && i < all.size(); i++) top = std::max ({ top, all[i].hi, -all[i].lo });
    }
    const double at = x / (double) W;
    g.setColour (Colour (at < start || at > end ? 0xff3d5560 : 0xff8cc9dd));
    g.fillRect ((float) x, H / 2 - top * H * .46f, 1.f, std::max (1.f, top * H * .92f));
  }
}

} // namespace ui
