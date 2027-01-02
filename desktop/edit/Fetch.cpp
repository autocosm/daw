#include "Fetch.h"

#include <juce_cryptography/juce_cryptography.h>

#include <mutex>

namespace daw::edit {

struct Fetch::Run {
  struct Part { const Recordings::Kit* kit; juce::File folder; int64_t size = 0; std::atomic<int64_t> got { 0 }; std::atomic<int> left { 0 }; bool told = false; };
  struct Job { const Originals::One* one; Part* part; };
  std::vector<std::unique_ptr<Part>> parts;
  std::vector<Job> jobs;
  std::atomic<size_t> next { 0 };
  std::atomic<bool> ends { false };
  Load load;
  const Originals* what = nullptr;
  std::mutex lock;
  std::string wrong;
  void fail (const std::string& s) { const std::scoped_lock held (lock); if (wrong.empty()) wrong = s; ends = true; }
};

/* Several at once, as each file is small and the way is long. */
struct Fetch::Hand : juce::Thread {
  explicit Hand (std::shared_ptr<Run> r) : juce::Thread ("DAW recordings"), all (std::move (r)) { startThread (Priority::low); }
  ~Hand() override { stopThread (-1); }
  void run() override {
    for (size_t i; ! all->ends && (i = all->next++) < all->jobs.size(); ) {
      const auto& [one, part] = all->jobs[i];
      juce::MemoryBlock file;
      for (int tries = 0; ; tries++) {
        int64_t got = 0;
        try {
          file = all->load (addressOf (*all->what, *one), [&, p = part] (int64_t more) { got += more; p->got += more; return ! all->ends; });
          if (all->ends) return;
          if ((int64_t) file.getSize() == one->size && juce::SHA256 (file).toHexString() == one->sum) break;
        } catch (const std::exception&) {}
        if (all->ends) return;
        part->got -= got;
        if (tries == 2) { all->fail ("The recordings could not be downloaded. Check the connection and try again. What has arrived is kept."); return; }
        for (int k = 0; k < 10 * (tries + 1) && ! all->ends; k++) sleep (50);
      }
      try { inst::keep (*one->zone, inst::prepared (*one->zone, inst::unpacked (file)), part->folder); }
      catch (const std::exception& e) { all->fail (e.what()); return; }
      --part->left;
    }
  }
  const std::shared_ptr<Run> all;
};

Fetch::Fetch (Load l, const Originals& o) : load (std::move (l)), what (o) {}
Fetch::~Fetch() { stop(); }

void Fetch::begin (const juce::File& folder, std::string_view first) {
  if (run) return;
  olds.clear();
  auto r = std::make_shared<Run>();
  r->load = load; r->what = &what;
  const Recordings here (folder);
  std::vector<const Recordings::Kit*> kits;
  for (const auto& k : Recordings::kits()) kits.insert (k.id == first ? kits.begin() : kits.end(), &k);
  for (const auto* k : kits) {
    auto& p = *r->parts.emplace_back (std::make_unique<Run::Part>());
    p.kit = k; p.folder = folder.getChildFile (juce::String (k->id));
    for (const auto& x : what.of (*k)) if (! here.there (*x.zone)) { r->jobs.push_back ({ &x, &p }); p.size += x.size; ++p.left; }
    if (! p.left) r->parts.pop_back();
  }
  run = r;
  for (size_t i = 0; i < std::min ((size_t) 4, r->jobs.size()); i++) hands.push_back (std::make_unique<Hand> (r));
}
void Fetch::stop() {
  if (run) run->ends = true;
  run.reset();
  for (auto& h : hands) { h->signalThreadShouldExit(); olds.push_back (std::move (h)); } // they may still wait for an answer, and nobody has to wait for them
  hands.clear();
}
void Fetch::tick() {
  std::erase_if (olds, [] (const auto& h) { return ! h->isThreadRunning(); });
  if (! run) return;
  const auto r = run;
  for (auto& p : r->parts) if (! p->told && p->left == 0) { p->told = true; if (arrived) arrived (*p->kit); if (run != r) return; }
  if (! r->ends && ! std::ranges::all_of (r->parts, [] (const auto& p) { return p->told; })) return;
  stop();
  const std::string wrong = [&] { const std::scoped_lock held (r->lock); return r->wrong; }();
  if (over) over (wrong);
}
std::optional<double> Fetch::making (std::string_view kit) const {
  if (run) for (const auto& p : run->parts) if (p->kit->id == kit && p->left > 0) return std::clamp ((double) p->got / (double) p->size, 0., .99);
  return {};
}
int64_t Fetch::left (const Recordings& here) const {
  int64_t sum = 0;
  for (const auto& k : Recordings::kits()) for (const auto& x : what.of (k)) if (! here.there (*x.zone)) sum += x.size;
  return sum;
}

juce::MemoryBlock Fetch::net (const juce::String& address, const std::function<bool (int64_t)>& more) {
  int code = 0;
  const auto in = juce::URL::createWithoutParsing (address).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress).withConnectionTimeoutMs (10000).withStatusCode (&code));
  if (! in || code != 200) throw std::runtime_error ("Nothing came.");
  juce::MemoryBlock all;
  juce::HeapBlock<char> part (1 << 15);
  for (;;) {
    const int n = in->read (part, 1 << 15);
    if (n < 0) throw std::runtime_error ("It broke off.");
    if (n == 0) return all;
    all.append (part, (size_t) n);
    if (! more (n)) return {};
  }
}

} // namespace daw::edit
