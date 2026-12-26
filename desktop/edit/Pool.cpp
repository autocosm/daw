#include "Pool.h"

#include <algorithm>

namespace daw::edit {

std::shared_ptr<const Peaks> Peaks::of (Source& s, const std::function<bool()>& stop) {
  auto out = std::make_shared<Peaks>();
  out->sides = std::min (2, s.sides); out->rate = s.rate; out->length = s.length;
  constexpr int MANY = STEP * 128;
  std::vector<float> l ((size_t) MANY), r ((size_t) MANY);
  float* const into[2] { l.data(), r.data() };
  for (int c = 0; c < out->sides; c++) out->side[c].reserve ((size_t) (s.length / STEP + 1));
  for (int64_t at = 0; at < s.length; at += MANY) {
    if (stop && stop()) return nullptr;
    const int n = (int) std::min<int64_t> (MANY, s.length - at);
    s.read (into, at, n);
    for (int c = 0; c < out->sides; c++) for (int i = 0; i < n; i += STEP) {
      const auto x = juce::FloatVectorOperations::findMinAndMax (into[c] + i, std::min (STEP, n - i));
      out->side[c].push_back ({ x.getStart(), x.getEnd() });
    }
  }
  return out;
}

std::vector<std::string> soundsOf (const Song& s) {
  std::vector<std::string> out;
  std::set<std::string> had;
  const auto add = [&] (const Json& from, const char* key) {
    if (from.is_object()) if (const auto it = from.find (key); it != from.end() && it->is_string() && ! it->get_ref<const std::string&>().empty() && had.insert (*it).second) out.push_back (*it);
  };
  for (const auto& t : s.tracks) {
    for (const auto& k : t->clips) if (k.sound && ! k.fileId.empty() && had.insert (k.fileId).second) out.push_back (k.fileId);
    if (t->isFrozen()) for (const auto& k : *t->frozen) add (k, "fileId");
    if (const auto* a = t->source ("audio")) add (*a, "fileId");
    if (const auto* d = t->source ("drums"); d && d->is_object()) if (const auto pads = d->find ("pads"); pads != d->end() && pads->is_array()) for (const auto& p : *pads) if (p.is_object() && p.contains ("file")) add (p["file"], "fileId");
  }
  return out;
}

const Pool::Item* Pool::get (std::string_view id) const { const auto it = items.find (id); return it == items.end() ? nullptr : &it->second; }

void Pool::put (Entry e, double seconds) {
  auto& x = items[e.id];
  if (seconds > 0) x.seconds = seconds;
  const bool other = x.id.empty() || x.missing;
  static_cast<Entry&> (x) = std::move (e);
  const bool gone = ! x.isPair() && x.back.empty() && ! x.file.existsAsFile();
  if (other || gone) { x.missing = gone; x.sound = nullptr; asked.erase (x.id); }
}

double Pool::length (std::string_view id) const {
  const auto* x = get (id);
  if (! x || x->missing) return 0;
  if (x->sound) return x->sound->duration();
  if (x->peaks) return (double) x->peaks->length / x->peaks->rate;
  if (x->isPair()) return std::max (length (x->pair[0]), length (x->pair[1]));
  if (! x->back.empty()) return length (x->back);
  return x->seconds;
}
std::string Pool::pair (const std::string& left, const std::string& right, const std::string& name) {
  const auto id = newId() + "(" + left + "+" + right + ")"; // as the Chrome version names them
  put ({ id, name, {}, { left, right }, {} });
  return id;
}
std::string Pool::reverse (const std::string& id, const std::string& name) {
  if (const auto* x = get (id); x && ! x->back.empty()) return x->back;
  for (const auto& [other, x] : items) if (x.back == id) return other;
  const auto made = newId() + "(-" + id + ")";
  put ({ made, name, {}, {}, id });
  return made;
}

Pool::Opener Pool::opener (const std::string& id, int depth) const {
  const auto* x = get (id);
  if (! x || depth > 8) return {};
  if (x->isPair()) {
    auto l = opener (x->pair[0], depth + 1), r = opener (x->pair[1], depth + 1);
    if (! l || ! r) return {};
    return [l, r] { return pairOf (l(), r()); };
  }
  if (! x->back.empty()) { auto from = opener (x->back, depth + 1); if (! from) return {}; return [from] { return backward (from()); }; }
  if (x->file == juce::File()) return {};
  return [file = x->file, how = Reading { false, cache }] { return openFile (file, how); };
}

void Pool::want (const std::vector<std::string>& ids) {
  if (rate <= 0) return;
  for (const auto& id : ids) {
    const auto it = items.find (id);
    if (it == items.end()) { Item gone; gone.id = id; gone.name = "A sound"; gone.missing = true; items.emplace (id, std::move (gone)); continue; }
    auto& x = it->second;
    if (x.sound || x.missing || ! asked.insert (id).second) continue;
    auto open = opener (id);
    if (! open) { x.missing = true; continue; }
    worker.add ([this, id, open, at = rate, now = age, bare = ! x.peaks]() -> Worker::After {
      std::shared_ptr<Sound> sound;
      std::shared_ptr<const Peaks> peaks;
      try {
        sound = std::make_shared<Sound> (atRate (open(), at));
        if (bare) peaks = Peaks::of (*open(), [this] { return worker.ending(); });
      } catch (const std::exception&) { sound = nullptr; }
      return [this, id, sound, peaks, now] {
        if (now != age) return;
        asked.erase (id);
        const auto to = items.find (id);
        if (to == items.end()) return;
        to->second.sound = sound; to->second.missing = ! sound;
        if (peaks) to->second.peaks = peaks;
      };
    });
  }
}
void Pool::setRate (double r) { if (std::abs (r - rate) < .5) return; rate = r; release(); }
void Pool::release() { ++age; asked.clear(); for (auto& [id, x] : items) x.sound = nullptr; }

SoundMap Pool::sounds (const Song& s) const { SoundMap out; for (const auto& id : soundsOf (s)) if (const auto* x = get (id); x && x->sound) out[id] = x->sound; return out; }

std::vector<Entry> Pool::entries (const std::vector<std::string>& ids) const {
  std::vector<Entry> out;
  std::set<std::string> had;
  auto todo = ids;
  for (size_t i = 0; i < todo.size(); i++) {
    const auto id = todo[i];
    if (! had.insert (id).second) continue;
    const auto* x = get (id);
    if (! x) { out.push_back ({ id, "A sound", {}, {}, {} }); continue; }
    out.push_back (*x);
    if (x->isPair()) { todo.push_back (x->pair[0]); todo.push_back (x->pair[1]); }
    if (! x->back.empty()) todo.push_back (x->back);
  }
  return out;
}
std::vector<std::string> Pool::lost (const std::vector<std::string>& ids) const { std::vector<std::string> out; for (const auto& id : ids) if (const auto* x = get (id); ! x || x->missing) out.push_back (x ? x->name : "A sound"); return out; }

} // namespace daw::edit
