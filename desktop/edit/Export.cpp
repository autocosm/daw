#include "Export.h"
#include "../engine/Loudness.h"
#include "../engine/Mp3Writer.h"
#include "../engine/Names.h"
#include "../engine/Render.h"
#include "Bench.h"

#include <cmath>
#include <set>

namespace daw::edit {

namespace {
  juce::String wide (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
  std::string figure (double v, int places = 1) { const auto s = juce::String (std::abs (v), places); return (v < 0 && s.containsAnyOf ("123456789") ? "\u2212" : "") + s.toStdString(); }
  double dB (double v) { return 20 * std::log10 (v); }
  std::string listed (const std::vector<std::string>& all) {
    std::string out;
    for (size_t i = 0; i < all.size(); i++) out += (i == 0 ? "" : i + 1 < all.size() ? ", " : all.size() == 2 ? " and " : ", and ") + all[i];
    return out;
  }
  std::string leftOut (size_t n) { return n ? " " + count (n) + (n == 1 ? " was" : " were") + " left out because the audio file is missing." : std::string(); }

  /* A file under another name until it is finished. */
  struct Draft {
    Draft (const juce::File& f, const ExportPlan& p) : file (f), part (f.getSiblingFile (f.getFileName() + ".part")) { if (p.mp3) mp3 = std::make_unique<Mp3Writer> (part, p.rate, p.kbps); else wav = std::make_unique<WavWriter> (part, p.rate, p.bits); }
    ~Draft() { mp3.reset(); wav.reset(); if (! kept) part.deleteFile(); }
    void write (const float* l, const float* r, int n) { if (mp3) mp3->write (l, r, n); else wav->write (l, r, n); }
    void keep() {
      if (mp3) mp3->close(); else wav->close();
      mp3.reset(); wav.reset();
      if (! part.moveFileTo (file)) throw std::runtime_error (file.getFileName().toStdString() + " could not be written.");
      kept = true;
    }
    juce::File file, part;
    std::unique_ptr<Mp3Writer> mp3;
    std::unique_ptr<WavWriter> wav;
    bool kept = false;
  };
  /* The first name that is free: "Song.wav", then "Song 2.wav". */
  juce::File unused (const juce::File& folder, const juce::String& name, const juce::String& end) {
    auto f = folder.getChildFile (name + end);
    for (int i = 2; f.exists(); i++) f = folder.getChildFile (name + " " + juce::String (i) + end);
    return f;
  }
}

const std::vector<Level>& levels() {
  static const std::vector<Level> all {
    { "open", "Open", -16, "Quiet and loud parts stay far apart. Apple Music plays at this level. Suits acoustic, classical, jazz and film music." },
    { "stream", "Streaming", -14, "What Spotify, YouTube, Tidal and SoundCloud turn everything to, so they leave it as it is. The usual choice for a release." },
    { "loud", "Loud", -9, "Holds its own beside other records where nothing evens them out: CDs, downloads and DJ sets. Streaming services turn it down." },
    { "mix", "As mixed", {}, "Leaves the volume alone. For more work later, or for a mastering engineer." } };
  return all;
}
std::vector<std::pair<std::string, std::string>> partsOf (const Song& s) {
  std::vector<std::pair<std::string, std::string>> out;
  for (const auto& b : s.buses) out.emplace_back (b->id, b->name);
  if (std::ranges::any_of (s.tracks, [] (const auto& t) { return t->to.empty() && ! (t->clips.empty() && ! t->isFrozen()); })) out.emplace_back (REST, "Not on a bus");
  return out;
}
std::string aboutParts (const Song& s) {
  if (s.buses.empty()) return "This project has no buses yet. Add one in the Mixer with the + beside the master.";
  std::vector<std::string> names;
  for (const auto& p : partsOf (s)) names.push_back (p.second);
  std::string inner;
  for (const auto& b : s.buses) if (! b->to.empty()) inner += " " + b->name + " plays into " + s.stripName (b->to) + ", so it is in both files.";
  return count (names.size(), "file") + ": " + listed (names) + ". They keep the levels of the mix and start together. The master\u2019s effects are left out" + (inner.empty() ? ", so played together they add up to the mix" : "") + "." + inner;
}

Export::Export (const Song& s, const Pool& pool, ExportPlan p, const juce::File& to, const std::string& called) : song (s), plan (std::move (p)), folder (to), name (called) {
  for (const auto& id : soundsOf (song)) if (auto o = pool.opener (id)) openers[id] = std::move (o);
  for (const auto& t : song.tracks) if (! t->isFrozen()) for (const auto& k : t->clips) missing += k.sound && ! openers.contains (k.fileId);
}

Export::Done Export::run (const Progress& progress) const {
  if (! folder.createDirectory()) throw std::runtime_error ("Nothing can be written to " + folder.getFullPathName().toStdString() + ".");
  if (! progress (0, "Reading the sounds\u2026")) throw std::runtime_error ("Stopped.");
  SoundMap sounds;
  for (const auto& [id, open] : openers) {
    try { if (auto source = open()) sounds[id] = std::make_shared<Sound> (atRate (std::move (source), plan.rate)); } catch (const std::exception&) {} // it is left out, as when it plays
    if (! progress (0, "Reading the sounds\u2026")) throw std::runtime_error ("Stopped.");
  }
  return plan.each ? buses (sounds, progress) : mix (sounds, progress);
}

static RenderOptions optionsOf (const ExportPlan& plan, const Song& song) {
  RenderOptions o;
  o.rate = plan.rate; o.effects = plan.effects;
  if (plan.loop && looped (song)) { o.from = song.loop.start; o.to = song.loop.end; }
  return o;
}

Export::Done Export::mix (const SoundMap& sounds, const Progress& progress) const {
  const auto end = plan.mp3 ? ".mp3" : ".wav";
  const auto it = std::ranges::find_if (levels(), [&] (const Level& l) { return l.id == plan.level; });
  const auto goal = it == levels().end() ? std::nullopt : it->lufs;
  auto o = optionsOf (plan, song);
  const double share = goal ? .6 : 1;
  o.progress = [&] (double x) { return progress (x * share, "Mixing\u2026"); };
  Draft draft (unused (folder, wide (name), end), plan);
  const Project project = Project::from (song.json());
  Mix all { {}, {}, plan.rate };
  const auto done = render (project, sounds, o, [&] (int, const float* l, const float* r, int n) {
    if (goal) { all.l.insert (all.l.end(), l, l + n); all.r.insert (all.r.end(), r, r + n); } else draft.write (l, r, n);
  })[0];
  if (done.peak <= 0) throw std::runtime_error ("The mix is silent, so there is nothing to export. Check for muted tracks.");
  std::string told;
  if (goal) {
    const auto m = master (all, *goal, -1, [&] (double x) { return progress (share + x * .3, "Setting the loudness\u2026"); });
    told = "Its loudness is " + figure (m.lufs) + " LUFS and its peak " + figure (dB (m.peak)) + " dB.";
    if (m.limited > .1) told += " The limiter took up to " + figure (m.limited) + " dB off the peaks.";
    if (m.isShort) told += " That is as loud as it goes without being crushed. To reach " + figure (*goal, 0) + ", even out the peaks in the mix first, with a compressor on the drums or the master.";
    for (size_t at = 0; at < all.l.size(); at += 1 << 16) {
      if (! progress (.9 + .1 * (double) at / (double) all.l.size(), plan.mp3 ? "Making the MP3\u2026" : "Making the WAV\u2026")) throw std::runtime_error ("Stopped.");
      draft.write (all.l.data() + at, all.r.data() + at, (int) std::min<size_t> (1 << 16, all.l.size() - at));
    }
  } else {
    told = "Its peak is " + figure (dB (done.peak)) + " dB.";
    if (dB (done.peak) > .05 && (plan.mp3 || plan.bits != 32)) told += " That is over the limit, so the loudest moments are distorted. Turn the master down, or choose one of the mastering levels.";
  }
  draft.keep();
  return { draft.file, "Saved " + draft.file.getFileName().toStdString() + ".", told + leftOut (missing) };
}

Export::Done Export::buses (const SoundMap& sounds, const Progress& progress) const {
  const auto list = partsOf (song);
  if (song.buses.empty()) throw std::runtime_error (aboutParts (song));
  auto o = optionsOf (plan, song);
  for (const auto& p : list) o.parts.push_back (p.first);
  o.progress = [&] (double x) { return progress (x, "Mixing each bus\u2026"); };
  const auto into = unused (folder, wide (name) + " buses", {});
  if (! into.createDirectory()) throw std::runtime_error ("Nothing can be written to " + folder.getFullPathName().toStdString() + ".");
  /* The folder is ours, so it goes again when nothing comes of it. */
  struct Tidy { juce::File at; bool kept = false; ~Tidy() { if (! kept) at.deleteRecursively(); } } tidy { into };
  std::vector<std::unique_ptr<Draft>> drafts;
  std::set<juce::String> used;
  for (const auto& p : list) {
    const auto title = fileName (wide (p.second), "Bus");
    auto free = title;
    for (int i = 2; used.contains (free.toLowerCase()); i++) free = title + " " + juce::String (i);
    used.insert (free.toLowerCase());
    drafts.push_back (std::make_unique<Draft> (into.getChildFile (wide (name) + " - " + free + (plan.mp3 ? ".mp3" : ".wav")), plan));
  }
  const auto done = render (Project::from (song.json()), sounds, o, [&] (int part, const float* l, const float* r, int n) { drafts[(size_t) part]->write (l, r, n); });
  std::vector<std::string> made, silent, hot;
  for (size_t i = 0; i < list.size(); i++) {
    const auto& called = list[i].second;
    if (done[i].peak <= 0) { silent.push_back (called); drafts[i].reset(); continue; }
    if (dB (done[i].peak) > .05 && (plan.mp3 || plan.bits != 32)) hot.push_back (called);
    drafts[i]->keep(); made.push_back (called);
  }
  if (made.empty()) throw std::runtime_error ("Every bus is silent, so there is nothing to export. Check for muted tracks.");
  drafts.clear(); tidy.kept = true;
  auto note = (made.size() == 1 ? "It holds " : "They are ") + listed (made) + ".";
  if (! silent.empty()) note += " " + listed (silent) + (silent.size() == 1 ? " is" : " are") + " silent and left out.";
  if (! hot.empty()) note += " " + listed (hot) + (hot.size() == 1 ? " goes" : " go") + " over the limit, so the loudest moments are distorted. Turn the bus down, or choose 32-bit float.";
  return { into, "Saved " + count (made.size(), "file") + " in " + into.getFileName().toStdString() + ".", note + leftOut (missing) };
}

} // namespace daw::edit
