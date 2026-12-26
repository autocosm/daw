#pragma once
/* The limiter: keeps the peaks of a sound, also those between two samples, under a ceiling of 1: src/limiter.js. It looks ahead, so it is
   on its way down before a peak comes.

   There are two stages. The first holds the lowest gain any peak within the look-ahead needs, comes back up at the release, and is averaged
   over the look-ahead, so that it moves smoothly and is all the way down when the peak is there. The second does the same within a moment for
   what the first let through, which is nothing unless `kind` says so. */
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace daw {

class Limiter {
public:
  struct Settings {
    double release = .09, ahead = .004; // seconds
    double link = 1;                    // how far both sides are turned down together, from 0 to 1
    double kind = 1;                    // 0 clean, 1 balanced, 2 punchy
    bool operator== (const Settings&) const = default;
  };
  explicit Limiter (double rate);
  static int latency (double rate); // in samples, whatever the look-ahead is, so that turning it moves nothing
  void set (const Settings&);
  /* The sound comes `latency` samples late. `taken` gets how much was taken off, from 0 to 1, and `peak` how high it came in, if they are there. */
  void run (const float* l, const float* r, float* outL, float* outR, float* taken, float* peak, int n);
  void clear();

private:
  struct Speeds { int most, quick, ahead, soon; bool even; double over, back, late, tire, fast; };
  /* The lowest value of a window that moves along. */
  struct Lowest {
    explicit Lowest (size_t size) : v (size, 1.f), line (size) {}
    std::vector<float> v;
    std::vector<int64_t> line;
    int64_t head = 0, count = 0, next = 0;
    void reach (int64_t to);
    double from (int64_t i);
  };
  /* The average of the last `wide` values. */
  struct Mean {
    explicit Mean (size_t size) : v (size, 1.) {}
    std::vector<double> v;
    double sum = 1;
    int wide = 1;
    double add (int64_t i, double x, int width);
  };
  /* What one side goes through, or both when they are linked. */
  struct Side {
    explicit Side (size_t size) : need (size, 1.f), done (size, 1.f), a (size), b (size), even { Mean (size), Mean (size), Mean (size) } {}
    std::vector<float> need, done;
    Lowest a, b;
    std::array<Mean, 3> even;
    double g = 1, slow = 1, h = 1;
    /* `wants` is the gain that place `p` asks for. Returns the gain for the place `quick` + `most` before it. */
    double step (int64_t p, double wants, const Speeds&);
  };
  const double rate;
  const int most, quick;
  size_t size = 1024;
  int64_t n, loudest;
  std::array<std::vector<float>, 2> x, between;
  std::vector<float> top;
  std::vector<Side> sides;
  bool apart = false;
  Settings now;
  Speeds c {};
};

} // namespace daw
