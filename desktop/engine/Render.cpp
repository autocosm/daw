#include "Render.h"
#include "Mix.h"

#include <algorithm>
#include <bit>
#include <set>
#include <stdexcept>

namespace daw {

namespace {
  /* What comes out for one part: leaves out the time it is late, and at the end of a song the silence after the last echo. */
  struct Part {
    std::vector<int> channels; // or none for the mix
    int64_t skip = 0;    // samples before it begins
    int64_t length = 0;  // samples between the start and the end that were asked for
    int64_t most = 0;    // samples that there may be at most, with echoes
    int64_t given = 0;
    std::vector<float> l, r; // what comes after `length`, until we know how much of it to keep
    Rendered done;

    void peak (const float* a, const float* b, int64_t n) { for (int64_t i = 0; i < n; i++) done.peak = std::max ({ done.peak, std::abs (a[i]), std::abs (b[i]) }); }
  };
}

std::vector<Rendered> render (const Project& given, const SoundMap& sounds, const RenderOptions& o, const std::function<void (int, const float*, const float*, int)>& sink) {
  std::optional<Project> dry;
  const bool probing = ! o.probe.empty();
  if (! o.effects || probing) dry = given;
  if (probing) { // as if somebody heard a part of it, so that it is given all of its sound even while it does nothing
    const auto look = [&] (Chain& c) { for (auto& e : c.effects) if (e.id == o.probe) e.data["listen"] = "aside"; };
    for (auto& c : dry->channels) { look (c); for (auto& d : c.drums) look (d); }
    look (dry->master);
  }
  if (! o.effects) {
    const auto off = [] (Chain& c) { for (auto& e : c.effects) e.on = false; std::erase_if (c.motions, [] (const Motion& m) { return m.id.starts_with ("fx."); }); };
    for (auto& c : dry->channels) { off (c); for (auto& d : c.drums) off (d); }
    off (dry->master);
  }
  const Project& p = dry ? *dry : given;
  const double rate = o.rate, end = o.to.value_or (p.end());
  if (end < o.from) throw std::runtime_error ("The end comes before the start.");
  const double until = o.likeChrome ? end : FOREVER;
  Show show (p, sounds, rate, o.block, o.from, { o.to || o.likeChrome ? end : FOREVER, until });
  Graph& graph = show.graph;
  const int block = graph.maxBlock;
  Crew crew ((o.threads > 0 ? o.threads : Crew::fitting() + 1) - 1, false);

  // the same sums as in Chrome, so that songs come out just as long
  const double slow = (double) graph.latency() / rate, seconds = LEAD + end - o.from + (o.to ? .05 : TAIL) + slow * 1.5;
  const int64_t all = (int64_t) std::ceil (seconds * rate), asked = (int64_t) whole ((end - o.from) * rate), lead = (int64_t) whole (LEAD * rate);
  std::vector<Part> parts;
  const auto add = [&] (std::vector<int> channels, int64_t late) {
    Part x;
    x.channels = std::move (channels); x.skip = late + show.early(); x.length = asked;
    x.most = o.to ? asked : std::min (all - lead - late, (int64_t) whole ((seconds - LEAD - .25) * rate));
    parts.push_back (std::move (x));
  };
  std::unique_ptr<Glass> glass;
  if (probing) { glass = std::make_unique<Glass>(); glass->look (o.probe); graph.glass = glass.get(); add ({}, 0); add ({}, 0); }
  else if (o.parts.empty()) add ({}, graph.latency());
  for (const auto& id : o.parts) {
    std::vector<int> channels;
    if (id == REST) { for (int i = 0; i < (int) p.channels.size(); i++) if (p.channels[(size_t) i].kind == Channel::Kind::track && p.find (p.channels[(size_t) i].to) < 0) channels.push_back (i); }
    else if (const int i = p.find (id); i >= 0) channels.push_back (i);
    else throw std::runtime_error ("There is no bus or track " + id + ".");
    const int64_t late = channels.empty() ? 0 : graph.arrival (channels[0]);
    add (channels, late);
  }

  const auto give = [&] (size_t n, const float* l, const float* r, int count) {
    auto& x = parts[n];
    const int skip = (int) std::min<int64_t> (x.skip, count);
    x.skip -= skip; l += skip; r += skip; count -= skip;
    count = (int) std::min<int64_t> (count, x.most - x.given);
    const int now = (int) std::clamp<int64_t> (x.length - x.given, 0, count);
    if (now) { x.peak (l, r, now); sink ((int) n, l, r, now); x.done.length += now; }
    x.l.insert (x.l.end(), l + now, l + count); x.r.insert (x.r.end(), r + now, r + count);
    x.given += count;
  };

  const Curve volume = volumeOf (p.master, p.volume, rate, o.from, until);
  std::vector<float> gain ((size_t) block);
  Stereo sum;
  sum.size (block);
  int64_t swept = 0;
  const auto unfinished = [&] { return std::ranges::any_of (parts, [] (auto& x) { return x.given < x.most; }); };
  while (unfinished()) {
    Stretch s;
    s.from = show.song (show.made());
    while (show.ready() - show.made() < audio::QUANTUM) show.plan();
    s.n = (int) std::min<int64_t> (block, show.ready() - show.made());
    const auto seen = glass ? glass->count() : 0;
    show.process (s.n, &crew, true);
    for (size_t i = 0; i < parts.size(); i++) {
      if (glass) {
        sum.silent = glass->count() != seen + s.n;
        if (! sum.silent) for (int k = 0; k < s.n; k++) { sum.l[(size_t) k] = glass->at (i ? Glass::earL : Glass::inL, seen + k); sum.r[(size_t) k] = glass->at (i ? Glass::earR : Glass::inR, seen + k); }
      }
      else if (parts[i].channels.empty() && o.parts.empty()) { sum.silent = true; sum.add (graph.mix(), s.n); }
      else {
        sum.silent = true;
        for (int c : parts[i].channels) sum.add (graph.channel (c), s.n);
        if (! sum.silent) {
          if (volume.fill (gain.data(), s, 1)) std::fill (gain.begin(), gain.end(), gain[0]);
          mix::scale (sum.l.data(), gain.data(), s.n); mix::scale (sum.r.data(), gain.data(), s.n);
        }
      }
      if (sum.silent) { std::ranges::fill (sum.l, 0.f); std::ranges::fill (sum.r, 0.f); }
      give (i, sum.l.data(), sum.r.data(), s.n);
    }
    if (const auto frame = show.made(); (double) (frame - swept) > rate / 2) { // lets go of what has been played
      swept = frame;
      std::set<std::pair<Sound*, int>> soon;
      const double now = (double) show.song (frame) / rate;
      graph.pieces (now - .1, now + 1, [&] (Sound& x, int i) { soon.insert ({ &x, i }); });
      for (const auto& x : graph.streams()) for (int i = 0; i < x->count(); i++) if (x->at (i) && ! soon.contains ({ x.get(), i })) x->drop (i);
      if (o.progress && ! o.progress (std::min (1.0, (double) frame / (double) (all - lead)))) throw std::runtime_error ("Stopped.");
    }
  }

  std::vector<Rendered> out;
  for (size_t n = 0; n < parts.size(); n++) {
    auto& x = parts[n];
    if (! o.to) {
      int64_t last = x.most - 1 - x.length; // counted from `length`
      if (o.parts.empty()) while (last > 0 && std::abs (x.l[(size_t) last]) < 1e-4f && std::abs (x.r[(size_t) last]) < 1e-4f) last--;
      const auto keep = (size_t) std::clamp<int64_t> (last + (int64_t) whole (.05 * rate), 0, all - lead - x.length);
      x.l.resize (keep); x.r.resize (keep);
      x.peak (x.l.data(), x.r.data(), (int64_t) keep);
      const int fade = (int) std::min<int64_t> ((int64_t) keep, (int64_t) whole (.02 * rate));
      for (int i = 0; i < fade; i++) { const float g = (float) i / (float) fade; x.l[keep - 1 - (size_t) i] *= g; x.r[keep - 1 - (size_t) i] *= g; }
      sink ((int) n, x.l.data(), x.r.data(), (int) keep);
      x.done.length += (int64_t) keep;
    }
    out.push_back (x.done);
  }
  return out;
}

WavWriter::WavWriter (const juce::File& f, double r, int b, int sides_) : out (f), rate ((uint32_t) std::llround (r)), bits (b), sides (sides_) {
  if (bits != 16 && bits != 24 && bits != 32) throw std::runtime_error ("A WAV file can have 16, 24 or 32 bits.");
  if (! out.openedOk() || ! out.setPosition (0) || out.truncate().failed()) throw std::runtime_error ("Nothing can be written to " + f.getFullPathName().toStdString() + ".");
  head();
}
WavWriter::~WavWriter() { try { close(); } catch (...) { /* said by close() itself, where somebody listens */ } }

void WavWriter::head() {
  const uint64_t size = frames * (uint64_t) sides * (uint64_t) bits / 8;
  if (size > 0xffffffffu - 36) throw std::runtime_error ("A WAV file cannot be longer than 4 GB. Use fewer bits, or render the song in parts.");
  out.write ("RIFF", 4); out.writeInt ((int) (36 + size)); out.write ("WAVEfmt ", 8);
  out.writeInt (16); out.writeShort (bits == 32 ? 3 : 1); out.writeShort ((short) sides); out.writeInt ((int) rate); out.writeInt ((int) (rate * (uint32_t) (sides * bits) / 8)); out.writeShort ((short) (sides * bits / 8)); out.writeShort ((short) bits);
  out.write ("data", 4); out.writeInt ((int) size);
}
void WavWriter::write (const float* l, const float* r, int n) {
  bytes.clear();
  const auto put = [this] (uint32_t v, int size) { for (int i = 0; i < size; i++) bytes.push_back ((uint8_t) (v >> (8 * i))); };
  for (int i = 0; i < n; i++) for (int c = 0; c < sides; c++) {
    const float x = c ? r[i] : l[i];
    if (bits == 32) put (juce::ByteOrder::swapIfBigEndian (std::bit_cast<uint32_t> (x)), 4);
    else if (bits == 24) put ((uint32_t) (int32_t) whole (std::clamp ((double) x * 8388608, -8388608.0, 8388607.0)), 3);
    else put ((uint32_t) (x == 0 ? 0 : (int32_t) whole (std::clamp ((double) x * 32768 + random.nextDouble() - random.nextDouble(), -32768.0, 32767.0))), 2); // a touch of noise, so that quiet endings fade smoothly
  }
  if (! out.write (bytes.data(), bytes.size())) throw std::runtime_error ("The disk is full.");
  frames += (uint64_t) n;
}
void WavWriter::close() {
  if (! out.openedOk() || out.getStatus().failed()) return;
  out.flush();
  if (! out.setPosition (0)) return;
  head();
  out.flush();
  if (out.getStatus().failed()) throw std::runtime_error ("The disk is full.");
}

} // namespace daw
