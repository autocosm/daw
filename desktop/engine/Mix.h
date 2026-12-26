#pragma once
/* What is done to many samples at once. These are our own loops, since those of JUCE hand over to the processor's maker on some systems,
   where the last bit then depends on where in a block a sample is. Here it never does, so playing in small blocks, rendering in big ones
   and sharing the work among cores all give the same sound. The compiler turns them into vectors by itself. See also -ffp-contract in
   CMakeLists.txt. */
namespace daw::mix {

inline void add (float* to, const float* x, int n) { for (int i = 0; i < n; i++) to[i] += x[i]; }
inline void add (float* to, const float* x, float gain, int n) { for (int i = 0; i < n; i++) to[i] += x[i] * gain; }
inline void add (float* to, const float* x, const float* gain, int n) { for (int i = 0; i < n; i++) to[i] += x[i] * gain[i]; }
inline void scale (float* x, float gain, int n) { for (int i = 0; i < n; i++) x[i] *= gain; }
inline void scale (float* x, const float* gain, int n) { for (int i = 0; i < n; i++) x[i] *= gain[i]; }
/* `to` may be `x` itself. */
inline void scale (float* to, const float* x, float gain, int n) { if (to == x) scale (to, gain, n); else for (int i = 0; i < n; i++) to[i] = x[i] * gain; }
inline void scale (float* to, const float* x, const float* gain, int n) { if (to == x) scale (to, gain, n); else for (int i = 0; i < n; i++) to[i] = x[i] * gain[i]; }

} // namespace daw::mix
