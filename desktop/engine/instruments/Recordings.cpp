#include "Recordings.h"
#include "../Catalog.h"
#include "../Sounds.h"

#include <set>

namespace daw::inst {

int Recordings::Kit::layerOf (double velocity) const { for (size_t i = 0; i < tops.size(); i++) if (velocity <= tops[i]) return (int) i; return (int) tops.size() - 1; }
bool Recordings::Kit::rings() const { return std::ranges::any_of (zones, [] (const Zone& z) { return z.loop.has_value(); }); }

const std::vector<Recordings::Kit>& Recordings::kits() {
  static const auto all = [] {
    std::vector<Kit> out;
    for (const auto& d : Schema::catalog().at ("sources").at ("sampler").at ("library")) {
      auto& k = out.emplace_back (Kit { d.at ("id"), d.at ("name"), d.at ("tops").get<std::vector<int>>(), d.at ("free"), d.at ("sides"), d.at ("bytes"), {} });
      for (const auto& z : d.at ("zones")) {
        const auto at = [&] (size_t i) { return i < z.size() ? z[i].get<double>() : 0.; };
        k.zones.push_back ({ (int) at (0), (int) at (1), std::pow (10., at (2) / 20), at (3), at (5) > 0 ? std::optional (std::pair (at (4), at (5))) : std::nullopt, at (6) });
      }
    }
    return out;
  }();
  return all;
}
const Recordings::Kit& Recordings::kit (std::string_view id) { for (const auto& k : kits()) if (k.id == id) return k; return kits().front(); }

/* Reads in the background. */
struct Recordings::Reader : juce::Thread {
  Reader (const Recordings& r, std::vector<const Zone*> l) : juce::Thread ("Sampler"), all (r), list (std::move (l)) { startThread (Priority::low); }
  ~Reader() override { stopThread (10000); }
  void run() override { for (const auto* z : list) if (threadShouldExit()) return; else all.sample (*z); }
  const Recordings& all;
  const std::vector<const Zone*> list;
};

Recordings::Recordings (const juce::File& f) : folder (f) {
  for (const auto& k : kits()) {
    const auto name = juce::String (k.id);
    const auto place = [&] {
      for (const auto& x : { f.getChildFile (name), f.getChildFile ("samples").getChildFile (name), f }) if (x.isDirectory() && (x != f || f.getFileName() == name)) return x;
      return juce::File();
    }();
    for (const auto& z : k.zones) {
      auto& s = *(slots[&z] = std::make_unique<Slot>());
      if (place != juce::File()) for (const auto* type : { ".flac", ".mp3" }) if (! s.there) { s.file = place.getChildFile (juce::String (z.key) + "-" + juce::String (z.layer) + type); s.there = s.file.existsAsFile(); }
    }
  }
}
Recordings::~Recordings() { readers.clear(); }

Recordings::Slot* Recordings::slot (const Zone& z) const { const auto it = slots.find (&z); return it == slots.end() ? nullptr : it->second.get(); }
double Recordings::there (const Kit& k) const { double n = 0; for (const auto& z : k.zones) n += slot (z)->there; return n / (double) std::max<size_t> (1, k.zones.size()); }
int64_t Recordings::bytes (const Kit& k) const { int64_t n = 0; for (const auto& z : k.zones) if (const auto* s = slot (z); s->there) n += s->file.getSize(); return n; }
double Recordings::loaded (const Kit& k) const { double n = 0, all = 0; for (const auto& z : k.zones) if (const auto* s = slot (z); s->there) { all++; n += s->ready; } return all > 0 ? n / all : 0; }

const Recordings::Zone* Recordings::zone (const Kit& k, double note, int layer) const {
  const Zone* best = nullptr;
  double least = 1e9;
  for (const auto& z : k.zones) if (slot (z)->there) { const double cost = std::abs (note - z.key) + 5 * std::abs (layer - z.layer) + (z.key > note ? .1 : 0); if (cost < least) { least = cost; best = &z; } }
  return best;
}

SamplePtr Recordings::sample (const Zone& z) const {
  auto* s = slot (z);
  if (! s || ! s->there) return nullptr;
  const std::scoped_lock held (s->lock);
  if (! s->tried) {
    s->tried = true;
    try {
      auto x = std::make_shared<Sample>();
      x->sides = readWhole (s->file, x->rate);
      if (x->length() > 0) s->sound = std::move (x);
    } catch (const std::exception&) {}
    s->ready = true;
  }
  return s->sound;
}

SamplePtr Recordings::held (const Zone& z) const { const auto* s = slot (z); return s && s->ready ? sample (z) : nullptr; }

void Recordings::load (const Kit& k) const {
  const std::scoped_lock held (lock);
  if (! has (k) || ! asked.insert (&k).second) return;
  const int middle = (int) std::floor ((double) (k.tops.size() - 1) * .6);
  std::vector<const Zone*> all;
  for (const auto& z : k.zones) if (slot (z)->there) all.push_back (&z);
  std::ranges::stable_sort (all, {}, [&] (const Zone* z) { return std::abs (z->layer - middle); });
  const size_t many = (size_t) std::clamp (juce::SystemStats::getNumCpus() / 2, 1, 3);
  for (size_t i = 0; i < many; i++) { std::vector<const Zone*> part; for (size_t j = i; j < all.size(); j += many) part.push_back (all[j]); readers.push_back (std::make_unique<Reader> (*this, std::move (part))); }
}

std::string Recordings::trouble (const Kit& k) const {
  if (! has (k)) return "The recordings of " + k.name + " are not in this folder.";
  for (const auto& z : k.zones) if (auto* s = slot (z); s->ready) { const std::scoped_lock held (s->lock); if (! s->sound) return s->file.getFileName().toStdString() + " could not be read."; }
  if (there (k) < 1) return "Some recordings of " + k.name + " are missing, so others play their keys.";
  return {};
}

namespace { std::mutex door; std::shared_ptr<const Recordings> now; }
std::shared_ptr<const Recordings> Recordings::current() {
  const std::scoped_lock held (door);
  if (! now) now = std::make_shared<const Recordings> (juce::File());
  return now;
}
void Recordings::use (std::shared_ptr<const Recordings> r) { { const std::scoped_lock held (door); std::swap (now, r); } } // the old one goes once nobody plays it

} // namespace daw::inst
