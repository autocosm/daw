#pragma once
/* Where every strip's sound sits, by frequency, pan and loudness, as src/placement.js of the Chrome version. The Field draws it.

   Each strip has an ear, which hears what its effects leave, before its pan and fader (engine/Ears.h). Those are plain gains, so they are worked out
   here, which also makes turning a knob show at once. So are the EQ, pan and fader of the buses that a strip goes through.
   For every row, a twelfth of an octave, an ear keeps three numbers: the energy on the left, that on the right, and how far the two sides move
   together. From those come the place and the width at that frequency.

   `live` follows the sound as it plays. `held` is its average with the EQ taken out, so that a sound can still be seen and moved when it is silent. */
#include "../engine/Glass.h"
#include "../engine/Units.h"
#include "../engine/effects/Eq.h"

#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <optional>

namespace daw::edit {

class Placement {
public:
  static constexpr int ROWS = 120;
  static constexpr double RANGE = 42, LOW = 20; // decibels that the picture shows, and its lowest frequency
  static double octaves() { static const double n = std::log2 (1000.); return n; }
  static double freqOf (double row) { return LOW * std::pow (2, (row + .5) / ROWS * octaves()); }
  static double rowOf (double f) { return std::log2 (f / LOW) / octaves() * ROWS - .5; }
  using Row = std::array<float, ROWS>;
  struct Trio { Row l {}, r {}, both {}; };

  /* A strip as it is set now, which is all that is told about it. */
  struct Eq { std::string id; fx::Bands bands; double gain = 0; bool operator== (const Eq&) const = default; };
  struct Press { std::string id; double mix = 1; bool operator== (const Press&) const = default; }; // a compressor that reacts to another track
  struct Strip_ {
    std::string id;
    Strip strip;
    bool audible = true;
    std::vector<Eq> eqs;            // those that are on,
    std::vector<Press> presses;
    std::vector<std::string> buses; // and where it goes through on its way to the master
  };

  explicit Placement (Glass& g) : glass (g) {}

  void set (std::vector<Strip_>, double rate);
  /* Call this for every picture, with a clock in seconds. `full` while something is on the screen; otherwise one strip at a time is enough to know the averages. */
  void listen (double clock, bool full, bool playing);

  /* How a strip is in the mix, a number for each row. `level` is in decibels, `pan` runs from -1 to 1, `wide` is how far the sound reaches to each side of
     that, and `duck` is what other tracks take off now. */
  struct Shape { Row level {}, pan {}, wide {}, duck {}; double peak = -200; bool audible = true; };
  /* `rest` 0 is the live sound and 1 the average. */
  Shape shape (const std::string& strip, double rest) const;
  Shape shape (const std::string& strip) const { return shape (strip, rest_); }
  double rest() const { return rest_; } // 1 when it has been still for a moment
  bool heard (const std::string& strip) const { const auto* e = find (strip); return e && e->heard > 0; }
  bool has (const std::string& strip) const { return find (strip) != nullptr; }
  /* The strip's own EQ, in decibels a row, without what others take off. It is `turns` that says when it is another one. */
  const Row& curve (const std::string& strip) const;
  int turns (const std::string& strip) const { const auto* e = find (strip); return e ? e->turns : 0; }
  /* The visual middle of the average sound, as a row, if its EQ had this curve. Nothing if it was never heard. */
  std::optional<double> middle (const std::string& strip, const Row& curve) const;
  /* Rows that a share (0 to 1) of the average sound lies below. */
  double below (const std::string& strip, double share) const;
  /* Whether both sides of the average sound are the same, so that placing them apart cannot be heard. */
  bool same (const std::string& strip) const;

  /* The loudness that fills the picture. It rises to the loudest peak at once and sinks slowly, so that a quiet mix is as easy to read as a loud one. When
     stopped it settles on the averages, which are what is shown then. */
  struct Scale {
    double top = -30, at = 0; bool set = false;
    void follow (const Placement&, const std::vector<std::string>& strips, double clock);
  } scale;
  bool frozen = false; // the scale stays while somebody drags

private:
  static constexpr int SIZE = 4096;
  struct Ear {
    Strip_ now;
    Row eq {};
    std::optional<std::array<Row, 4>> parts; // what bands do to the left, the right, the mid and the side only, as gains
    int turns = 0;
    // what it hears
    int64_t at = -1, fresh = 0, moved = 0;
    double movedAt = -9;
    std::array<std::vector<float>, 2> wave { std::vector<float> (SIZE, 0.f), std::vector<float> (SIZE, 0.f) };
    size_t head = 0;
    double state[2][4] {};
    Trio live, held;
    Row duck {};
    int heard = 0;
    double power = 0, clock = 0;
  };
  Ear* find (const std::string&);
  const Ear* find (const std::string& id) const { const auto it = ears.find (id); return it == ears.end() ? nullptr : it->second.get(); }
  void shapeEq (Ear&);
  bool pull (Ear&, double clock);
  void hear (Ear&, double clock);
  void ducking (Ear&, double dt);
  void through (const Ear&, Trio&, bool back = false) const;
  Row body (const std::function<double (int)>& energy, std::array<uint8_t, ROWS>* from = nullptr) const;
  Row later (const Ear&) const;
  Glass& glass;
  std::map<std::string, std::unique_ptr<Ear>> ears;
  std::vector<std::string> order;
  double rate = 48000, rest_ = 1, sounded = -9, scaled = -9;
  size_t next = 0;
  int left = 0;
};

} // namespace daw::edit
