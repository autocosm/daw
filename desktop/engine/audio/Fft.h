#pragma once
/* The Fourier transform of real sound, in the layout in which Chromium's blocks use it: half as many bins as samples, and the highest one
   in the imaginary part of the first. */
#include <algorithm>
#include <memory>
#include <vector>

namespace daw::audio {

struct Bins {
  explicit Bins (int size = 0) : re ((size_t) size / 2), im ((size_t) size / 2) {}
  std::vector<float> re, im;
  int size() const { return (int) re.size() * 2; }
  void times (const Bins&);
  void add (const Bins&, const Bins&); // one times the other
  void zero() { std::ranges::fill (re, 0.f); std::ranges::fill (im, 0.f); }
};

class Fft {
public:
  explicit Fft (int size); // a power of two, from 16
  ~Fft();
  void forward (const float* from, Bins& to, std::vector<float>& work) const;
  /* Brings back what `forward` took apart, with the same level. */
  void back (const Bins& from, float* to, std::vector<float>& work) const;
  static const Fft& of (int size); // one for each size. Not for the sound's thread the first time
  const int size;
private:
  struct Stage { int m, s, radix; std::vector<float> w; };
  std::vector<Stage> stages;
  std::vector<float> turnRe, turnIm;
  /* `size / 2` complex numbers in x; y is scratch. Returns where the result is. */
  float* complex (float* x, float* y) const;
};

} // namespace daw::audio
