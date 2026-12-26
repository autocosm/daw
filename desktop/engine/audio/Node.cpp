#include "Node.h"

#include <algorithm>
#include <cmath>

namespace daw::audio {

// ---------- buses

namespace {
  void add (float* to, const float* from) { for (int i = 0; i < QUANTUM; i++) to[i] += from[i]; }
  void add (float* to, const float* from, float gain) { for (int i = 0; i < QUANTUM; i++) to[i] += from[i] * gain; }
}

void Bus::add (const Bus& b, bool discrete) {
  if (b.silent) return;
  silent = false;
  if (b.count == count || discrete) for (int i = 0; i < std::min (count, b.count); i++) audio::add (side (i), b.side (i));
  else if (b.count == 1) for (int i = 0; i < std::min (count, 2); i++) audio::add (side (i), b.side (0));
  else if (b.count == 2 && count == 1) { audio::add (side (0), b.side (0), .5f); audio::add (side (0), b.side (1), .5f); }
  else for (int i = 0; i < std::min (count, b.count); i++) audio::add (side (i), b.side (i));
}

// ---------- cables

Link*& Link::head() { return param ? param->links : to->in[(size_t) input].links; }

void Link::add (float* values, int n) {
  const Bus& b = from->pull (output);
  if (b.silent) return;
  const float *l = b.side (0), *r = b.count > 1 ? b.side (1) : nullptr;
  if (r) { for (int i = 0; i < n; i++) values[i] += l[i] * .5f; for (int i = 0; i < n; i++) values[i] += r[i] * .5f; }
  else for (int i = 0; i < n; i++) values[i] += l[i];
}

namespace {
  void plug (Link* x) { // at the end, so that everything is summed up in the order in which it was wired
    Link** p = &x->head();
    x->last = nullptr; x->next = nullptr;
    while (*p) { x->last = *p; p = &(*p)->next; }
    *p = x;
    x->in = true;
  }
  void unplug (Link* x) {
    if (! x->in) return;
    (x->last ? x->last->next : x->head()) = x->next;
    if (x->next) x->next->last = x->last;
    x->in = false;
  }
}

// ---------- blocks

Node::Node (Context& c, int inputs, int outputs, int most) : ctx (c), in ((size_t) inputs), out ((size_t) outputs, Bus (most)) { for (auto& i : in) i.sum = Bus (std::max (most, 2)); }
Node::~Node() = default;

Node& Node::connect (Node& to, int output, int input) {
  for (const auto& c : cables) if (c->to == &to && ! c->param && c->output == output && c->input == input) return to;
  cables.push_back (std::make_unique<Link> (Link { this, output, &to, input, nullptr }));
  to.comers.push_back (this);
  ctx.run (to, [x = cables.back().get()] { plug (x); });
  return to;
}
void Node::connect (Param& p, int output) {
  cables.push_back (std::make_unique<Link> (Link { this, output, p.owner, 0, &p }));
  p.owner->comers.push_back (this);
  ctx.run (*p.owner, [x = cables.back().get()] { plug (x); });
}
/* Takes cables out. They are freed when nobody holds them any more. */
template <class F> void Node::pullOut (F&& which) {
  for (size_t i = 0; i < cables.size(); ) {
    if (! which (*cables[i])) { i++; continue; }
    std::shared_ptr<Link> x (std::move (cables[i]));
    cables.erase (cables.begin() + (long) i);
    auto& c = x->to->comers;
    c.erase (std::ranges::find (c, this));
    ctx.run (*x->to, [x] { unplug (x.get()); });
  }
}
void Node::disconnect() { pullOut ([] (Link&) { return true; }); }
void Node::disconnect (const Node& to) { pullOut ([&] (Link& x) { return x.to == &to && ! x.param; }); }
void Node::disconnect (const Param& to) { pullOut ([&] (Link& x) { return x.param == &to; }); }

void Node::gather (Input& i) {
  if (i.links && ! i.links->next && rule == Sides::max) { i.bus = &i.links->from->pull (i.links->output); return; }
  i.bus = &i.sum;
  int n = 1;
  for (auto* x = i.links; x; x = x->next) { const auto& b = x->from->pull (x->output); n = std::max (n, b.count); }
  if (rule == Sides::exact) n = wantedSides; else if (rule == Sides::clamped) n = std::min (n, wantedSides);
  i.sum.zero();
  i.sum.count = std::min (n, i.sum.most);
  for (auto* x = i.links; x; x = x->next) i.sum.add (x->from->out[(size_t) x->output], discrete);
}

bool Node::asleep() const { return heard + latency() + tail() < (double) ctx.current / ctx.rate; }

Bus& Node::pull (int output) {
  if (done != ctx.current) {
    done = ctx.current;
    bool silent = true;
    for (auto& i : in) { gather (i); silent &= i.bus->silent; }
    if (! in.empty() && in[0].bus->count != shape) { shape = in[0].bus->count; reshape (shape); }
    if (silent && asleep()) { for (auto& b : out) b.zero(); rest(); }
    else process();
    if (! silent) heard = (double) (ctx.current + QUANTUM) / ctx.rate;
  }
  return out[(size_t) output];
}

void Node::clear() { for (auto& b : out) b.zero(); heard = 0; }

// ---------- settings, seen from the builder

/* An event on its way to the thread of the sound. It is not lost when that never takes it, because the music has ended before. */
namespace {
  class Sent {
  public:
    Sent (Event::Type type, double v, double time) : it (std::make_shared<std::unique_ptr<Event>> (std::make_unique<Event>())) { (*it)->type = type; (*it)->value = (float) v; (*it)->time = time; }
    Event* operator->() const { return it->get(); }
    Event* take() const { return it->release(); }
  private:
    std::shared_ptr<std::unique_ptr<Event>> it;
  };
}
void Param::set (double v) {
  wanted = (float) v;
  auto& c = owner->context();
  c.run (*owner, [this, e = Sent (Event::Type::value, v, c.now())] { intrinsic (e->value); e->value = now; insert (e.take()); });
}
void Param::setAt (double v, double time) {
  wanted = (float) v;
  auto& c = owner->context();
  c.run (*owner, [this, e = Sent (Event::Type::value, v, std::max (time, c.now()))] { insert (e.take()); });
}
void Param::lineTo (double v, double time) {
  wanted = (float) v;
  auto& c = owner->context();
  c.run (*owner, [this, e = Sent (Event::Type::linear, v, std::max (time, c.now())), start = Sent (Event::Type::value, 0, c.now())] { if (first) drop (start.take()); else { start->value = now; insert (start.take()); } insert (e.take()); });
}
void Param::expTo (double v, double time) {
  wanted = (float) v;
  auto& c = owner->context();
  c.run (*owner, [this, e = Sent (Event::Type::exponential, v, std::max (time, c.now())), start = Sent (Event::Type::value, 0, c.now())] { if (first) drop (start.take()); else { start->value = now; insert (start.take()); } insert (e.take()); });
}
void Param::toward (double v, double time, double tau) {
  if (tau == 0) { setAt (v, time); return; }
  wanted = (float) v;
  auto& c = owner->context();
  Sent e (Event::Type::target, v, std::max (time, c.now()));
  e->tau = tau;
  c.run (*owner, [this, e] { insert (e.take()); });
}
void Param::curve (std::vector<float> points, double time, double duration) {
  wanted = points.back();
  auto& c = owner->context();
  Sent e (Event::Type::curve, 0, std::max (time, c.now()));
  e->duration = duration;
  e->points = (double) (points.size() - 1) / duration; e->curveEnd = points.back();
  e->curve = std::make_shared<const std::vector<float>> (std::move (points));
  c.run (*owner, [this, e, end = Sent (Event::Type::curveEnd, e->curveEnd, e->time + duration)] { insert (e.take()); insert (end.take()); });
}
void Param::cancel (double time) { auto& c = owner->context(); c.run (*owner, [this, time, t = c.now()] { cancelNow (time, t); }); }
void Param::hold (double time) {
  auto& c = owner->context();
  c.run (*owner, [this, time, t = c.now(), a = Sent (Event::Type::value, 0, 0), b = Sent (Event::Type::value, 0, 0)] { holdNow (time, t, a.take(), b.take()); });
}

// ---------- the graph

Context::Context (double r) : rate (r) {}
Context::~Context() {
  for (auto* b : { coming.load(), waiting, back.load() }) while (b) { auto* next = b->next; discard (b->trash); delete b; b = next; }
  discard (trash.top);
}

void Context::push (std::function<void()> f) {
  if (zone) zone->last = std::max (zone->last, at);
  if (! batch) { batch = std::make_unique<Batch>(); batch->frame = at; }
  batch->work.push_back (std::move (f));
}
void Context::run (const Node& x, std::function<void()> f) { if (x.live) push (std::move (f)); else f(); }

void Context::retire (Group&& g) {
  for (auto& x : g) {
    x->disconnect();
    while (! x->comers.empty()) x->comers.back()->pullOut ([&] (Link& k) { return k.to == x.get(); });
  }
  if (! batch) { batch = std::make_unique<Batch>(); batch->frame = at; }
  batch->dead.push_back (std::move (g));
}

bool Context::rush (Zone& z, int64_t frame, const std::function<void()>& f) {
  frame = (frame + QUANTUM - 1) / QUANTUM * QUANTUM;
  commit(); // that is not part of this
  auto* const was = std::exchange (zone, &z);
  const auto then = at;
  const bool sooner = frame < at && z.last <= frame;
  if (sooner) { at = frame; hurried = true; }
  f();
  z.last = std::max (z.last, at);
  commit();
  at = then; hurried = false; zone = was;
  return sooner;
}

void Context::setNow (int64_t frame) {
  frame = (frame + QUANTUM - 1) / QUANTUM * QUANTUM;
  if (frame != at && batch) commit(); // each batch has one time
  at = frame;
}

void Context::commit() {
  sweep();
  for (auto* x : fresh) x->live = true;
  fresh.clear();
  if (! batch) return;
  Batch* b = batch.release();
  b->next = coming.load (std::memory_order_relaxed);
  while (! coming.compare_exchange_weak (b->next, b, std::memory_order_release, std::memory_order_relaxed)) {}
}

void Context::sweep() {
  for (auto* b = back.exchange (nullptr, std::memory_order_acquire); b; ) { auto* next = b->next; discard (b->trash); delete b; b = next; }
}

void Context::begin() {
  if (coming.load (std::memory_order_relaxed)) { // the newest comes first
    Batch *list = coming.exchange (nullptr, std::memory_order_acquire), *turned = nullptr;
    while (list) { auto* next = list->next; list->next = turned; turned = list; list = next; }
    while (turned) {
      auto* b = turned;
      turned = b->next; b->next = nullptr;
      if (! waiting) waiting = newest = b;
      else if (newest->frame <= b->frame) { newest->next = b; newest = b; }
      else { Batch** p = &waiting; while ((*p)->frame <= b->frame) p = &(*p)->next; b->next = *p; *p = b; } // in a rush
    }
  }
  while (waiting && waiting->frame <= current) {
    auto* b = waiting;
    waiting = b->next;
    for (auto& f : b->work) f();
    b->trash = trash.top; trash.top = nullptr;
    b->next = back.load (std::memory_order_relaxed);
    while (! back.compare_exchange_weak (b->next, b, std::memory_order_release, std::memory_order_relaxed)) {}
  }
}

void Context::clear() { for (auto& x : nodes) x->clear(); }

} // namespace daw::audio
