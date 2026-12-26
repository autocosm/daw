#pragma once
/* A gain that moves through the song: straight lines between points, which lie at song times counted in samples (and parts of them). */
#include <cstdint>
#include <vector>

namespace daw {

/* A stretch of one block of sound that is played without a jump in the song. */
struct Stretch {
  int at = 0, n = 0;     // where it is in the block, in samples
  int64_t from = 0;      // where it is in the song
  int64_t until = INT64_MAX, next = 0; // where the song jumps, as at the end of a loop, and to where
  int64_t begun = 0;     // where in the song playing began, or came back to
  double start = 0, stop = 1e300; // the same as `begun` and `until`, in seconds
  int64_t round = 0;     // goes up with every jump
};

class Curve {
public:
  Curve() = default;
  explicit Curve (double still) : first ((float) still) {}

  void add (double frame, double value) { points.push_back ({ frame, (float) value }); }
  bool moves() const { return ! points.empty(); }
  float still() const { return first; } // before any point
  float at (double frame) const;

  /* The gains for a stretch, one for each sample, in `out`. If it stands still all the while, only `out[0]` is written, and it says so.
     Shortly before a jump it moves to where it will be after that. */
  bool fill (float* out, const Stretch&, int jump) const;

private:
  struct Point { double frame; float value; };
  float first = 1; // before any point
  std::vector<Point> points;
};

} // namespace daw
