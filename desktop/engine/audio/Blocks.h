#pragma once
/* The audio blocks of the Web Audio API that the instruments and effects are made of. Ported from Chromium. See LICENSE.chromium. */
#include "Fft.h"
#include "Node.h"

#include <optional>

namespace daw::audio {

using Wave = std::shared_ptr<const std::vector<float>>;
inline Wave wave (std::vector<float> x) { return std::make_shared<const std::vector<float>> (std::move (x)); }

/* Sound that comes from outside the graph, such as from the blocks of a track. Whoever renders fills `bus()` before each quantum. */
class Inlet : public Node {
public:
  explicit Inlet (Context& c, int sides = 2) : Node (c, 0, 1) { out[0].count = sides; }
  Bus& bus() { return out[0]; }
  void clear() override {}
protected:
  void process() override {}
  bool asleep() const override { return false; }
};

class Gain : public Node {
public:
  explicit Gain (Context& c, double g = 1) : Node (c, 1, 1), gain ((float) g) { own (gain); if (g != 1) gain.set (g); }
  Param gain { 1 };
protected:
  void process() override;
  void rest() override;
};

class Splitter : public Node {
public:
  explicit Splitter (Context& c, int n = 2) : Node (c, 1, n, n) { sides (n); discrete = true; for (auto& b : out) b.count = 1; }
protected:
  void process() override;
  void reshape (int) override {}
};
class Merger : public Node {
public:
  explicit Merger (Context& c, int n = 2) : Node (c, n, 1, n) { sides (1); out[0].count = n; }
protected:
  void process() override;
  void reshape (int) override {}
};

class Panner : public Node {
public:
  explicit Panner (Context& c, double p = 0) : Node (c, 1, 1) { own (pan); sides (2, Sides::clamped); out[0].count = 2; if (p != 0) pan.set (p); }
  Param pan { 0, -1, 1 };
protected:
  void process() override;
  void rest() override;
  void reshape (int) override {}
};

/* Holds sound back. The time may move. */
class DelayLine : public Node {
public:
  DelayLine (Context&, double most = 1);
  Param time; // seconds
  void clear() override;
protected:
  void process() override;
  void rest() override;
  void reshape (int) override;
  double tail() const override { return longest; }
private:
  const double longest;
  std::vector<float> ring[2];
  int at[2] = {};
};

class Biquad : public Node {
public:
  enum class Type { lowpass, highpass, bandpass, lowshelf, highshelf, peaking, notch, allpass };
  explicit Biquad (Context&, Type = Type::lowpass, double frequency = 350, double q = 1, double gain = 0);
  Param frequency, detune { 0, -153600, 153600 }, q { 1 }, gain;
  void setType (Type);
  void clear() override;
  /* How loud it lets each frequency through, as it was set last. */
  static double response (Type, double hz, double cut, double q, double gain, double rate);
  struct Coefs { double b0, b1, b2, a1, a2; };
  static Coefs coefs (Type, double normal, double q, double gain); // `normal`: 1 is half of the sample rate
protected:
  void process() override;
  void rest() override;
  void reshape (int) override;
  double tail() const override { return ring; }
private:
  void update();
  Type type;
  double ring = 0;
  bool each = false; // one set of coefficients for each sample
  bool known = false;
  float seen[4] = {};
  Coefs c[QUANTUM];
  struct State { double x1 = 0, x2 = 0, y1 = 0, y2 = 0; } state[2];
};

class IIR : public Node {
public:
  IIR (Context&, std::vector<double> forward, std::vector<double> back);
  void clear() override;
protected:
  void process() override;
  void reshape (int) override;
  double tail() const override { return ring; }
private:
  struct State { double x[32] = {}, y[32] = {}; int at = 0; };
  void run (State&, const float* from, float* to) const;
  std::vector<double> b, a;
  double ring = 0;
  State state[2];
};

/* A short filter worked out directly. */
class Fir {
public:
  Fir (std::vector<float> k, int most) : kernel (std::move (k)), past (kernel.size() + (size_t) most) {}
  void run (const float* from, float* to, int n);
  void clear() { std::fill (past.begin(), past.end(), 0.f); }
  int size() const { return (int) kernel.size(); }
private:
  std::vector<float> kernel, past;
};

/* A curve that every sample goes through, worked out at up to four times the rate. */
class Shaper : public Node {
public:
  explicit Shaper (Context&, Wave = nullptr, int over = 1);
  ~Shaper() override;
  void setCurve (Wave); // or nullptr for none
  void setCurve (std::vector<float> x) { setCurve (wave (std::move (x))); }
  void setOver (int);
  void clear() override;
protected:
  void process() override;
  void reshape (int) override;
  double tail() const override { return ring; }
  double latency() const override { return late / ctx.rate; }
private:
  struct Over;
  void shape (float* to, const float* from, int n) const;
  void adopt (Wave);
  Wave curve;
  int over;
  double ring = 0, late = 0;
  std::unique_ptr<Over> state[2];
};

class Compressor : public Node {
public:
  explicit Compressor (Context&);
  Param threshold { -24, -100, 0 }, knee { 30, 0, 40 }, ratio { 12, 1, 20 }, attack { .003f, 0, 1 }, release { .25f, 0, 1 };
  float reduction() const { return meter.load (std::memory_order_relaxed); }
  void clear() override;
protected:
  void process() override;
  void rest() override;
  void reshape (int) override {}
  double tail() const override { return 5 * .325; }
  double latency() const override { return hold / ctx.rate; }
private:
  float saturate (float x, float k) const;
  float bend (float x, float k) const;
  void statics (float db, float knee, float ratio);
  static constexpr int RING = 1024;
  int hold;
  std::vector<float> past[2];
  int read = 0, write;
  float detector = 0, gain_ = 1, metering = 1, most = -1, k_ = -1;
  float slope = -1, linear = -1, dbThreshold = -1, dbKnee = -1, ratio_ = -1, kneeLinear = -1, kneeDb = -1, kneeOut = -1;
  float meterK;
  std::atomic<float> meter { 0 };
};

/* Sound recorded somewhere, for loops, impulse responses and noise. */
struct Sample {
  double rate = 44100;
  std::vector<std::vector<float>> sides;
  int length() const { return sides.empty() ? 0 : (int) sides[0].size(); }
  double duration() const { return length() / rate; }
};
using SamplePtr = std::shared_ptr<const Sample>;

class Convolver : public Node {
public:
  Convolver (Context&, SamplePtr = nullptr, bool normalize = true);
  ~Convolver() override;
  void setBuffer (SamplePtr);
  void clear() override;
protected:
  void process() override;
  void reshape (int) override;
  double tail() const override;
private:
  struct Room;
  static std::shared_ptr<Room> build (const Sample&, bool normalize);
  bool normalize;
  std::shared_ptr<Room> room;
};

/* A block that starts and stops at a time. */
class Source : public Node {
public:
  using Node::Node;
  void start (double when);
  void stop (double when);
  bool started = false; // for the builder
protected:
  bool asleep() const override { return state == State::off || state == State::over; }
  /* Which samples of this quantum it plays: from `first`, `count` of them. `part` is how far between two samples it begins. */
  struct Span { int first = 0, count = 0; double part = 0; };
  Span span();
  enum class State { off, waiting, playing, over } state = State::off;
  double from = 0, until = -1; // seconds. `until` below 0: no end
};

class Constant : public Source {
public:
  explicit Constant (Context& c, double v = 1) : Source (c, 0, 1) { own (offset); if (v != 1) offset.set (v); }
  Param offset { 1 };
protected:
  void process() override;
};

/* One turn of a wave as a sum of partials, in versions for low and high notes. */
class Periodic {
public:
  Periodic (double rate, const std::vector<float>& re, const std::vector<float>& im, bool normalize = true);
  enum class Shape { sine, square, sawtooth, triangle };
  static std::shared_ptr<const Periodic> of (Shape, double rate);
  struct Pick { const float *low, *high; float mix; };
  Pick pick (float hz) const;
  const int size;
  const float scale; // steps through the table for each Hz
private:
  int ranges, partials;
  float lowest;
  std::vector<std::vector<float>> tables;
};
using PeriodicPtr = std::shared_ptr<const Periodic>;

class Oscillator : public Source {
public:
  Oscillator (Context&, PeriodicPtr, double hz = 440);
  Oscillator (Context& c, Periodic::Shape s, double hz = 440) : Oscillator (c, Periodic::of (s, c.rate), hz) {}
  Param frequency, detune { 0, -153600, 153600 };
  void setWave (PeriodicPtr);
protected:
  void process() override;
private:
  PeriodicPtr table;
  double at = 0;
};

class Tape : public Source {
public:
  Tape (Context&, SamplePtr = nullptr);
  Param rate { 1 }, detune { 0, -153600, 153600 };
  void setBuffer (SamplePtr);
  void setLoop (bool on, double a = 0, double b = 0);
  void start (double when) { start (when, 0); }
  void start (double when, double offset, std::optional<double> duration = {});
protected:
  void process() override;
  bool asleep() const override { return Source::asleep() || ! sample; }
private:
  bool finish (int from);
  SamplePtr sample;
  bool loop = false, grain = false, begun = false;
  double loopStart = 0, loopEnd = 0, offset = 0, length = 0, at = 0;
};

} // namespace daw::audio
