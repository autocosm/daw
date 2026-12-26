#pragma once
/* One setting of an audio block, which can follow a timeline and be moved by other blocks: the AudioParam of the Web Audio API.
   Ported from Chromium (audio_param_handler.cc), down to how it rounds, so that a song sounds as it does in Chrome. See LICENSE.chromium. */
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace daw::audio {

constexpr int QUANTUM = 128; // samples that every block works out at once, as in Chrome

class Node;
struct Link;

struct Event {
  enum class Type { value, linear, exponential, target, curve, curveEnd, cancel };
  Type type = Type::value;
  double time = 0;
  float value = 0, initial = 0, curveEnd = 0;
  double tau = 0, duration = 0, points = 0; // `points` of a curve in a second
  std::shared_ptr<const std::vector<float>> curve;
  bool fresh = true;        // has not been looked at yet
  bool hasDefault = false;  // cancel: `value` is what it holds
  bool hasSaved = false;    // cancel: the ramp that was cut off
  Type savedType = Type::value;
  float savedValue = 0;
  double savedTime = 0;
  Event *next = nullptr, *last = nullptr;
};

/* Events that are done with. They are given back to whoever made them, because the thread that makes sound frees no memory. */
struct Trash {
  Event* top = nullptr;
  void put (Event* e) { e->next = top; top = e; }
};
void discard (Event*); // with everything behind it

class Param {
public:
  Param (float standard, float min = -LIMIT, float max = LIMIT) : fallback (standard), least (min), most (max), now (standard), wanted (standard) {}
  ~Param();
  Param (const Param&) = delete;
  Param& operator= (const Param&) = delete;
  static constexpr float LIMIT = 3.4028234663852886e38f;

  // ----- for whoever builds or steers the graph. Defined in Node.cpp, as they go through the context
  void set (double value);                                   // param.value = value
  void setAt (double value, double time);                    // setValueAtTime
  void lineTo (double value, double time);                   // linearRampToValueAtTime
  void expTo (double value, double time);                    // exponentialRampToValueAtTime
  void toward (double value, double time, double tau);       // setTargetAtTime
  void curve (std::vector<float> points, double time, double duration); // setValueCurveAtTime
  void cancel (double time);                                 // cancelScheduledValues
  void hold (double time);                                   // cancelAndHoldAtTime
  float planned() const { return wanted; }                   // the value that was set last
  std::optional<double> aimed;                               // where a Hand has sent it (see Hand.h),
  double reached = -1;                                       // and when it is there on a straight way

  // ----- for the blocks, while sound is made
  bool moves() const;             // HasSampleAccurateValues
  void fill (float* values);      // CalculateSampleAccurateValues, for one quantum
  float final();                  // FinalValue
  float get() const { return now; }
  bool connected() const { return links != nullptr; }

private:
  friend class Node; friend class Context; friend struct Link;
  void insert (Event*);
  void drop (Event*);
  void cancelNow (double time, double currentTime);
  void holdNow (double time, double currentTime, Event* a, Event* b);
  void removeFrom (Event*);
  void removeOld (int count);
  void clampNew (double currentTime);
  void intrinsic (float v) { now = v < least ? least : v > most ? most : v; }
  bool hasValues() const;
  float range (int64_t start, int64_t end, float standard, std::span<float> values, double controlRate);
  float timeline (int64_t start, int64_t end, float standard, std::span<float> values, double controlRate);
  void attach (Event*, Event* before);
  void detach (Event*);

  const float fallback, least, most;
  float now;          // the intrinsic value, which only the sound's thread touches once the block plays
  float wanted;
  Node* owner = nullptr;
  Event *first = nullptr, *final_ = nullptr;
  int count = 0;
  bool fresh = false;
  Link* links = nullptr;
};

} // namespace daw::audio
