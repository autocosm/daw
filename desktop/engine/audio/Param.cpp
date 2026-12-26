#include "Node.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace daw::audio {

using Type = Event::Type;

namespace {
  constexpr float NEAR = 4.539992976248485e-05f; // e to the power of -10
  constexpr double CONVERGE = 10;                // time constants until a target counts as reached

  bool converged (float value, float target, double time, double start, double tau) {
    if (time > start + CONVERGE * tau) return true;
    if (target == 0 && std::abs (value) < NEAR) return true;
    return target != 0 && std::abs (target - value) < NEAR * std::abs (value);
  }
  double discrete (double tau, double rate) { return 1 - std::exp (-1 / (rate * tau)); }
  float lineAt (double t, float v1, double t1, float v2, double t2) { return (float) (v1 + (v2 - v1) * (t - t1) / (t2 - t1)); }
  float expAt (double t, float v1, double t1, float v2, double t2) { return v1 * v2 <= 0 || t1 >= t2 ? v1 : (float) (v1 * std::pow (v2 / (double) v1, (t - t1) / (t2 - t1))); }
  float curveAt (double t, double start, double duration, const std::vector<float>& c) {
    const double at = (double) (c.size() - 1) / duration * (t - start);
    const size_t a = std::min ((size_t) at, c.size() - 1), b = std::min (a + 1, c.size() - 1);
    return (float) (c[a] + (c[b] - c[a]) * std::min (at - (double) a, 1.0));
  }
}

void discard (Event* e) { while (e) { auto* next = e->next; delete e; e = next; } }
Param::~Param() { discard (first); }

void Param::attach (Event* e, Event* before) {
  e->next = before;
  e->last = before ? before->last : final_;
  (e->last ? e->last->next : first) = e;
  (before ? before->last : final_) = e;
  count++;
}
void Param::detach (Event* e) {
  (e->last ? e->last->next : first) = e->next;
  (e->next ? e->next->last : final_) = e->last;
  count--;
}
void Param::removeFrom (Event* e) { while (e) { auto* next = e->next; detach (e); drop (e); e = next; } }
void Param::removeOld (int n) { for (n = std::min (n, count - 1); n > 0; n--) { auto* e = first; detach (e); drop (e); } }

void Param::drop (Event* e) { if (owner->live) owner->context().trash.put (e); else delete e; }

void Param::insert (Event* e) {
  fresh = true;
  Event* before = nullptr;
  if (final_ && final_->time > e->time) for (before = first; before->time <= e->time; ) before = before->next;
  attach (e, before);
}

void Param::cancelNow (double time, double current) {
  time = std::max (time, current);
  for (auto* e = first; e; e = e->next) if (e->time >= time || (e->type == Type::curve && e->time + e->duration > time)) { removeFrom (e); return; }
}

void Param::holdNow (double time, double current, Event* a, Event* b) {
  time = std::max (time, current);
  Event* e = first;
  while (e && e->time <= time) e = e->next;
  auto* before = e ? e->last : final_;
  if (before && (before->type == Type::target || before->type == Type::curve)) e = before;
  else if (! e) { drop (a); drop (b); return; }
  Event* from = e; // what is taken out, with everything after it
  bool one = false, two = false;
  *a = Event(); *b = Event();
  switch (e->type) {
    case Type::linear: case Type::exponential:
      a->type = Type::cancel; a->time = time; a->hasSaved = true; a->savedType = e->type; a->savedValue = e->value; a->savedTime = e->time; one = true; break;
    case Type::target:
      if (e->time < time) { from = e->next; a->type = Type::cancel; a->time = time; one = true; }
      break;
    case Type::curve:
      if (e->time < time) {
        if (time > e->time + e->duration) from = e->next;
        else {
          a->type = Type::curve; a->value = e->value; a->time = e->time; a->points = e->points; a->curve = e->curve; a->duration = time - e->time;
          a->curveEnd = curveAt (time, e->time, e->duration, *e->curve);
          b->type = Type::value; b->value = a->curveEnd; b->time = e->time + a->duration;
          one = two = true;
        }
      }
      break;
    case Type::value: case Type::curveEnd: case Type::cancel: break;
  }
  removeFrom (from);
  if (one) insert (a); else drop (a);
  if (two) insert (b); else drop (b);
}

void Param::clampNew (double time) {
  bool some = false;
  for (auto* e = first; e; e = e->next) if (e->fresh) { e->fresh = false; if (e->time < time) { e->time = time; some = true; } }
  fresh = false;
  if (some) for (auto* e = first ? first->next : nullptr; e; ) { // sorts them again, and leaves those of the same time in their order
    auto* next = e->next;
    auto* before = e->last;
    while (before && before->time > e->time) before = before->last;
    if (before != e->last) { detach (e); attach (e, before ? before->next : first); }
    e = next;
  }
}

bool Param::hasValues() const {
  if (! first) return false;
  const double rate = owner->context().rate;
  const auto frame = owner->context().frame();
  if (first->time > (double) (frame + QUANTUM) / rate && (first->type == Type::target || first->type == Type::value || first->type == Type::curve)) return false;
  if (count >= 2) return true;
  switch (first->type) {
    case Type::target: return first->time <= (double) (frame + QUANTUM) / rate;
    case Type::curve: { const double t = (double) frame / rate; return first->time <= t && t < first->time + first->duration; }
    default: return ! (first->time < (double) frame / rate);
  }
}
bool Param::moves() const { return links || hasValues(); }

void Param::fill (float* values) {
  auto& c = owner->context();
  const std::span<float> all (values, QUANTUM);
  intrinsic (range (c.frame(), c.frame() + QUANTUM, now, all, c.rate));
  if (! links) return;
  for (auto* x = links; x; x = x->next) x->add (values, QUANTUM);
  for (auto& v : all) v = std::isnan (v) ? fallback : v < least ? least : v > most ? most : v;
}

float Param::final() {
  auto& c = owner->context();
  float value = now;
  if (first && (double) c.frame() / c.rate >= first->time) {
    float one[1];
    value = range (c.frame(), c.frame() + 1, value, one, c.rate / QUANTUM);
  }
  intrinsic (value);
  if (! links) return value;
  float one[QUANTUM] = { value };
  for (auto* x = links; x; x = x->next) x->add (one, 1);
  return std::isnan (one[0]) ? fallback : one[0] < least ? least : one[0] > most ? most : one[0];
}

float Param::range (int64_t start, int64_t end, float standard, std::span<float> values, double controlRate) {
  const float last = timeline (start, end, standard, values, controlRate);
  for (auto& v : values) v = v < least ? least : v > most ? most : v;
  return last;
}

float Param::timeline (int64_t start, int64_t end, float standard, std::span<float> values, double controlRate) {
  const double rate = owner->context().rate;
  const auto size = (int64_t) values.size();
  if (! first || (double) end / rate <= first->time) { std::ranges::fill (values, standard); return standard; }
  if (fresh) clampNew ((double) start / rate);

  { // everything is over
    const double time = (double) start / rate;
    if (auto* e = final_; e->time + 1.5 * QUANTUM / rate < time) {
      bool done = true;
      if (e->type == Type::target) { done = converged (standard, e->value, time, e->time, e->tau); if (done) standard = e->value; }
      if (done) { std::ranges::fill (values, standard); removeOld (count); return standard; }
    }
  }
  int64_t frame = start, at = 0;
  const auto fill = [&] (int64_t to, float v) { for (; at < to; at++) values[(size_t) at] = v; };
  if (first->time > (double) start / rate) {
    int64_t to = end;
    if (const double f = std::ceil (first->time * rate); (double) end > f) to = (int64_t) f;
    to = std::min (to - start, size);
    fill (to, standard);
    frame += to;
  }

  float value = standard;
  int skipped = 0, index = 0;
  for (Event* e = first; e && at < size; e = e->next, index++) {
    Event* next = e->next;
    if (next && next->time < (double) frame / rate) {
      const double f = e->time * rate;
      if (! ((e->type == Type::value || e->type == Type::curveEnd) && f <= (double) frame && (double) frame < f + 1)) { skipped = index; continue; }
    }
    if (e->type == Type::target && next && (next->type == Type::linear || next->type == Type::exponential)) { // a ramp starts from where the approach has come to
      if (std::abs (2 * rate * e->time - 2 * (double) frame + 1) <= 1) value = (float) (e->value + (value - e->value) * std::exp (-((double) frame / rate - e->time) / e->tau));
      else value += (e->value - value) * (float) discrete (e->tau, controlRate);
      e->type = Type::value; e->value = value; e->time = (double) frame / rate; e->fresh = false;
    }
    const float v1 = e->value;
    const double t1 = e->time;
    float v2 = next ? next->value : v1;
    double t2 = next ? next->time : (double) end / rate + 1;
    Type kind = next ? next->type : Type::cancel;
    if (next && next->type == Type::cancel && next->hasSaved && e->type != Type::curve && e->type != Type::target) {
      kind = next->savedType;
      if (next->hasDefault) v2 = next->value;
      else {
        v2 = kind == Type::linear ? lineAt (next->time, v1, t1, next->savedValue, next->savedTime) : expAt (next->time, v1, t1, next->savedValue, next->savedTime);
        next->value = v2; next->hasDefault = true;
      }
    }
    int64_t toFrame = end;
    if ((double) end > t2 * rate) toFrame = (int64_t) std::ceil (t2 * rate);
    int64_t to = std::min (toFrame - start, size);

    if (kind == Type::linear) {
      const double delta = t2 - t1;
      const float k = delta <= (double) std::numeric_limits<float>::min() ? 0 : (float) (1 / delta), move = v2 - v1;
      if (to > at) {
        float four[4];
        const float unit = (float) (1 / rate), off = (float) ((double) frame / rate - t1), slope = k * move, step = (float) (4 / rate * k * move);
        for (int i = 0; i < 4; i++) four[i] = (unit * (float) i + off) * slope + v1;
        const int64_t whole = at + (to - at) / 4 * 4;
        frame += whole - at;
        for (; at < whole; at += 4) for (int i = 0; i < 4; i++) { values[(size_t) (at + i)] = four[i]; four[i] += step; }
      }
      if (at >= 1) value = values[(size_t) at - 1];
      for (; at < to; at++) {
        const float x = (float) (((double) frame / rate - t1) * k);
        value = v1 + x * move;
        frame++;
        values[(size_t) at] = value;
      }
    } else if (kind == Type::exponential) {
      if (v1 * v2 <= 0 || t1 >= t2) { value = v1; fill (to, value); }
      else {
        const double delta = t2 - t1, times = std::pow (v2 / v1, 1.0 / (delta * rate));
        value = (float) (v1 * std::pow (v2 / (double) v1, ((double) frame / rate - t1) / delta));
        double sum = value;
        for (; at < to; at++) { value = (float) sum; sum *= times; frame++; values[(size_t) at] = value; }
        if ((double) frame > t2 * rate - .5) value = v2;
      }
    } else switch (e->type) {
      case Type::value: case Type::curveEnd: case Type::linear: case Type::exponential:
        frame = toFrame; value = e->value; fill (to, value); break;
      case Type::cancel: {
        if (e->hasDefault) value = e->value;
        else if (const double f = t1 * rate; e->last && f <= (double) frame && (double) frame < f + 1 && e->last->type == Type::target)
          value += (e->last->value - value) * (float) discrete ((float) e->last->tau, controlRate);
        fill (to, value);
        frame = toFrame;
        break;
      }
      case Type::target: {
        const float target = v1, tau = (float) e->tau, c0 = (float) discrete (tau, controlRate);
        if (const double f = t1 * rate; f <= (double) frame && (double) frame < f + 1) value = (float) (target + (value - target) * std::exp (-((double) frame / rate - t1) / tau));
        else value += (target - value) * c0;
        if (converged (value, target, (double) frame / rate, t1, tau)) { frame += to - at; fill (to, target); }
        else {
          if (to > at) {
            const float c1 = c0 * (2 - c0), c2 = c0 * ((c0 - 3) * c0 + 3), c3 = c0 * (c0 * ((4 - c0) * c0 - 6) + 4);
            const int64_t whole = at + (to - at) / 4 * 4;
            for (; at < whole; at += 4) {
              const float d = target - value;
              float* const v = values.data() + at;
              v[0] = value; v[1] = value + d * c0; v[2] = value + d * c1; v[3] = value + d * c2;
              value += d * c3;
            }
          }
          for (; at < to; at++) { values[(size_t) at] = value; value += (target - value) * c0; }
          if (at >= 1) value = values[(size_t) at - 1];
          frame = toFrame;
        }
        break;
      }
      case Type::curve: {
        const auto& c = *e->curve;
        const double perFrame = e->points / rate;
        if (c.empty() || e->duration <= 0) { frame = toFrame; fill (to, value); break; }
        const int64_t all = to;
        if (const double f = std::ceil (rate * (t1 + e->duration)); (double) end > f) toFrame = (int64_t) f; else toFrame = end;
        to = toFrame < start ? 0 : std::min (toFrame - start, size);
        double begin = 0;
        if (t1 < (double) frame / rate) begin = perFrame * ((double) frame - t1 * rate);
        value = e->curveEnd;
        int64_t k = 0;
        const auto last = (float) (c.size() - 1);
        if (to > at) {
          const float b = (float) begin, per = (float) perFrame;
          for (const int64_t whole = at + (to - at) / 4 * 4; at < whole; at++, k++) {
            const float x = b + (float) k * per;
            const int i0 = (int) std::min (x, last), i1 = (int) std::min (x + 1.f, last);
            values[(size_t) at] = c[(size_t) i0] + (c[(size_t) i1] - c[(size_t) i0]) * std::min (x - (float) i0, 1.f);
          }
        }
        if (at >= 1) value = values[(size_t) at - 1];
        for (; at < to; at++, k++) {
          const double x = begin + (double) k * perFrame;
          const size_t i0 = x < (double) c.size() ? (size_t) x : c.size() - 1, i1 = std::min (i0 + 1, c.size() - 1);
          value = (float) (c[i0] + (c[i1] - c[i0]) * std::min (x - (double) i0, 1.0));
          values[(size_t) at] = value;
        }
        if (at < all) { value = e->curveEnd; fill (all, value); }
        frame += all;
        break;
      }
    }
  }
  if (skipped > 0) removeOld (skipped - 1);
  fill (size, value);
  return values.back();
}

} // namespace daw::audio
