#include "MidiFile.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

namespace daw::edit {

namespace {
  struct Short {}; // the file ends before it should

  struct Bytes {
    const uint8_t* data; size_t size, at = 0;
    uint32_t peek() const { if (at >= size) throw Short(); return data[at]; }
    uint32_t byte() { const auto v = peek(); at++; return v; }
    uint32_t many (int n) { uint32_t v = 0; while (n-- > 0) v = v << 8 | byte(); return v; }
    uint32_t length() { uint32_t v = 0, b; do { b = byte(); v = v << 7 | (b & 127); } while (b & 128); return v; } // seven bits at a time
    std::string text (size_t n) { if (n > size - at) throw Short(); std::string s ((const char*) data + at, n); at += n; return s; }
    void skip (size_t n) { at = n > size - at ? size : at + n; }
  };

  enum What { program, volume, expression, pan, sustain, mod, wheel, range, KINDS };
  struct Move { double tick, v; };
  struct Key { double tick, end; int note; double vel; };
  struct Line { // one for each channel of each track
    int channel = 0;
    std::string name;
    std::vector<Key> keys;
    std::map<int, size_t> open;
    std::vector<Move> moves[KINDS];
    int param[2] { 127, 127 };
  };
  struct Tempo { double tick, us; };
  struct Change { double tick; int beats, unit; };

  std::string trimmed (const std::string& s) {
    const auto text = juce::CharPointer_UTF8::isValidString (s.data(), (int) s.size()) ? juce::String::fromUTF8 (s.data(), (int) s.size()) : [&] { juce::String t; for (const char c : s) t += (juce::juce_wchar) (uint8_t) c; return t; }();
    return text.trim().toStdString();
  }
  double at (const std::vector<Move>& list, double tick, double rest) { for (auto i = list.size(); i-- > 0;) if (list[i].tick <= tick) return list[i].v; return rest; }

  void readTrack (Bytes& b, size_t end, std::vector<Line>& lines, std::vector<Tempo>& tempos, std::vector<Change>& signs, int number) {
    double tick = 0;
    uint32_t status = 0;
    std::string name;
    std::vector<Line> mine;
    const auto line = [&] (int channel) -> Line& {
      for (auto& l : mine) if (l.channel == channel) return l;
      mine.emplace_back().channel = channel;
      return mine.back();
    };
    try {
      while (b.at < end) {
        tick += b.length();
        if (b.peek() & 128) status = b.byte();
        if (status == 0xff) {
          const auto type = b.byte(), n = b.length();
          const auto after = b.at + n;
          if (type == 0x51) tempos.push_back ({ tick, (double) b.many (3) });
          if (type == 0x58) { const auto beats = b.byte(), power = b.byte(); signs.push_back ({ tick, (int) beats, power < 8 ? 1 << power : 0 }); }
          if (type == 3 && name.empty()) name = trimmed (b.text (n));
          b.at = after;
          if (type == 0x2f) break;
        } else if (status >= 0xf0) { const auto n = b.length(); b.at += n; }
        else {
          const auto kind = status & 0xf0;
          auto& c = line ((int) (status & 15));
          const auto x = (int) b.byte(), y = kind == 0xc0 || kind == 0xd0 ? 0 : (int) b.byte();
          const auto move = [&] (What what, double v) { c.moves[what].push_back ({ tick, v }); };
          if (kind == 0xc0) move (program, x);
          if (kind == 0xe0) move (wheel, ((y << 7 | x) - 8192) / 8192.);
          if (kind == 0xb0) {
            switch (x) {
              case 1: move (mod, y); break;
              case 6: if (! c.param[0] && ! c.param[1]) move (range, y); break; // how far the pitch wheel reaches, in semitones
              case 7: move (volume, y); break;
              case 10: move (pan, y); break;
              case 11: move (expression, y); break;
              case 64: move (sustain, y); break;
              case 100: c.param[1] = y; break;
              case 101: c.param[0] = y; break;
              default: break;
            }
          }
          if (kind == 0x90 || kind == 0x80) {
            if (const auto on = c.open.find (x); on != c.open.end()) { c.keys[on->second].end = tick; c.open.erase (on); }
            if (kind == 0x90 && y) { c.open[x] = c.keys.size(); c.keys.push_back ({ tick, tick, x, (double) y }); }
          }
        }
      }
    } catch (const Short&) {} // what was read is kept
    for (auto& c : mine) {
      for (const auto& [_, i] : c.open) c.keys[i].end = tick;
      c.name = name.empty() ? "Track " + std::to_string (number) : name;
      lines.push_back (std::move (c));
    }
  }
}

MidiSong readMidi (const void* data, size_t size) {
  Bytes b { static_cast<const uint8_t*> (data), size };
  if (size < 14 || b.many (4) != 0x4d546864) throw std::runtime_error ("This is not a MIDI file this app can read.");
  const auto head = b.many (4);
  b.at = 12;
  const auto division = b.many (2);
  if (division & 0x8000) throw std::runtime_error ("This MIDI file uses film timecode, which is not supported.");
  if (! division) throw std::runtime_error ("This is not a MIDI file this app can read.");
  std::vector<Tempo> tempos;
  std::vector<Change> signs;
  std::vector<Line> lines;
  b.at = 0; b.skip (8); b.skip (head);
  for (int number = 0; b.at + 8 <= size;) {
    const auto id = b.many (4), length = b.many (4);
    const auto end = std::min (size, b.at + length);
    if (id == 0x4d54726b) readTrack (b, end, lines, tempos, signs, ++number);
    b.at = end;
  }
  if (std::ranges::all_of (lines, [] (const auto& c) { return c.keys.empty(); })) throw std::runtime_error ("This MIDI file has no notes in it.");
  std::ranges::stable_sort (tempos, {}, &Tempo::tick);
  const auto seconds = [&] (double tick) {
    double t = 0, from = 0, us = 500000;
    for (const auto& m : tempos) { if (m.tick >= tick) break; t += (m.tick - from) * us; from = m.tick; us = m.us; }
    return (t + (tick - from) * us) / division / 1e6;
  };

  MidiSong out;
  for (auto& c : lines) {
    if (c.keys.empty()) continue;
    /* A track's own settings count first, since many files put every track on channel 1. Without any, those from a track that only sets things up
       for this channel do. */
    const auto moves = [&] (What what) -> const std::vector<Move>& {
      if (c.moves[what].empty()) for (const auto& x : lines) if (&x != &c && x.channel == c.channel && x.keys.empty() && ! x.moves[what].empty()) return x.moves[what];
      return c.moves[what];
    };
    const auto &programs = moves (program), &volumes = moves (volume), &expressions = moves (expression), &wheels = moves (wheel), &ranges = moves (range), &pans = moves (pan);
    const auto loud = [&] (double tick) { return std::pow (at (volumes, tick, 100) / 100, 2) * std::pow (at (expressions, tick, 127) / 127, 2); };
    const auto bent = [&] (double tick) { return at (wheels, tick, 0) * at (ranges, tick, 2); };
    /* What a value does through a note, as steps from its start. */
    const auto curve = [&] (const Key& n, const auto& value, const std::vector<Move>& one, const std::vector<Move>& two) {
      Bend steps { { 0, value (n.tick) } };
      std::vector<double> ticks;
      for (const auto* list : { &one, &two }) for (const auto& m : *list) if (m.tick > n.tick && m.tick < n.end) ticks.push_back (m.tick);
      std::ranges::sort (ticks);
      for (const double x : ticks) if (const double v = value (x); v != steps.back().second) steps.emplace_back (seconds (x) - seconds (n.tick), v);
      return steps;
    };
    std::ranges::stable_sort (c.keys, {}, &Key::tick);
    MidiPart part;
    part.name = c.name;
    part.pan = std::clamp ((at (pans, c.keys[0].tick, 64) - 64) / 63, -1., 1.);
    struct Curves { Bend vol, bend; };
    std::vector<Curves> curves;
    for (const auto& n : c.keys) {
      const int which = c.channel == 9 ? 128 : (int) at (programs, n.tick, 0);
      Curves x { curve (n, loud, volumes, expressions), curve (n, bent, wheels, ranges) };
      auto v = std::ranges::find (part.voices, which, &MidiPart::Voice::program);
      if (v == part.voices.end()) v = part.voices.insert (v, { which, 0 });
      for (const auto& [_, l] : x.vol) v->level = std::max (v->level, l);
      Note note;
      note.t = seconds (n.tick); note.d = std::max (seconds (n.end) - note.t, .02); note.note = n.note; note.vel = n.vel;
      part.notes.push_back ({ std::move (note), (size_t) (v - part.voices.begin()) });
      curves.push_back (std::move (x));
    }
    // each voice is as loud as its loudest moment, and a note says only where it is softer
    for (size_t i = 0; i < curves.size(); i++) {
      auto& [vol, bend] = curves[i];
      const double top = part.voices[part.notes[i].voice].level;
      for (auto& p : vol) p.second = top != 0 ? p.second / top : 1;
      Json more = Json::object();
      const auto put = [&] (const char* key, const Bend& list) { auto& a = more[key] = Json::array(); for (const auto& [t, v] : list) a.push_back ({ t, v }); };
      if (std::ranges::any_of (vol, [] (const auto& p) { return p.second <= .999; })) put ("vol", vol);
      if (bend.size() > 1 || bend[0].second != 0) put ("bend", bend);
      if (! more.empty()) part.notes[i].note.more = std::make_shared<const Json> (std::move (more));
    }
    if (c.channel != 9) for (const auto& [what, kind] : { std::pair { sustain, Steering::sustain }, { mod, Steering::mod } }) {
      Bend played;
      for (const auto& m : moves (what)) played.emplace_back (seconds (m.tick), what == sustain ? (m.v >= 64 ? 1. : 0.) : m.v / 127);
      if (std::ranges::any_of (played, [] (const auto& p) { return p.second != 0; })) part.steering.lists[kind] = Steering::lay (kind, {}, played);
    }
    out.parts.push_back (std::move (part));
  }
  // Time signatures by bar. One that falls inside a bar moves to the nearest bar line
  std::ranges::stable_sort (signs, {}, &Change::tick);
  double tick = 0;
  int bar = 0, beats = 4, unit = 4;
  for (const auto& s : signs) if (s.beats && std::ranges::find (Meter::UNITS, s.unit) != std::end (Meter::UNITS)) {
    bar += (int) whole ((s.tick - tick) / (division * 4. / unit * beats));
    tick = s.tick; beats = s.beats; unit = s.unit;
    out.meter.push_back ({ newId(), bar, beats, unit });
  }
  if (! tempos.empty() && tempos[0].us > 0) out.bpm = whole (6e9 / tempos[0].us) / 100;
  return out;
}

} // namespace daw::edit
