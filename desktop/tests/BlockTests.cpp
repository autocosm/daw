/* Blocks and files that are brought in, against what the Chrome version does (reference/edits.js), and the commands on them. */
#include "../edit/Bench.h"
#include "../edit/Edits.h"
#include "../edit/Import.h"

#include <cmath>

namespace {
  using namespace daw;
  using namespace daw::edit;

  std::string readAll (const char* name) { return juce::File (DAW_TESTS).getChildFile (name).loadFileAsString().toStdString(); }

  /* Where two values differ, or nothing. Numbers may do so by a hair. */
  std::string differ (const Json& a, const Json& b, const std::string& at = {}) {
    if (a.is_number() && b.is_number()) return std::abs (a.get<double>() - b.get<double>()) < 2e-6 ? std::string() : at + ": " + a.dump() + " and " + b.dump();
    if (a.type() != b.type()) return at + ": " + a.dump().substr (0, 200) + " and " + b.dump().substr (0, 200);
    if (a.is_array()) {
      if (a.size() != b.size()) return at + ": " + std::to_string (a.size()) + " and " + std::to_string (b.size()) + " of them";
      for (size_t i = 0; i < a.size(); i++) if (auto x = differ (a[i], b[i], at + "/" + std::to_string (i)); ! x.empty()) return x;
      return {};
    }
    if (a.is_object()) {
      for (const auto& [k, v] : a.items()) { if (! b.contains (k)) return at + "/" + k + ": only the first has it"; if (auto x = differ (v, b[k], at + "/" + k); ! x.empty()) return x; }
      for (const auto& [k, _] : b.items()) if (! a.contains (k)) return at + "/" + k + ": only the second has it";
      return {};
    }
    return a == b ? std::string() : at + ": " + a.dump() + " and " + b.dump();
  }

  /* The blocks of a track, with the instruments of all tracks by their place, as edits.js writes them. */
  Json clipsOf (const Json& track, const Json& tracks) {
    std::map<std::string, int> parts;
    for (const auto& t : tracks) if (t["sources"].contains ("midi")) { int i = 0; for (const auto& p : t["sources"]["midi"]["parts"]) parts.emplace (p["id"].get<std::string>(), i++); }
    auto clips = track["clips"];
    for (auto& k : clips) { k.erase ("id"); if (k.contains ("notes")) for (auto& n : k["notes"]) if (n.contains ("v")) n["v"] = parts.at (n["v"].get<std::string>()); }
    return clips;
  }

  struct BlockTests : juce::UnitTest {
    BlockTests() : juce::UnitTest ("Blocks", "edit") {}

    void lines() {
      beginTest ("A gain line on a block");
      Clip k; k.start = 2; k.offset = 1; k.length = 4; k.gain = -3;
      expect (blocks::corners (k).size() == 2 && k.curve.empty() && blocks::sayGain (k) == "\u22123.0");
      const auto [first, at] = blocks::withPoint (k, 3);
      expect (first.size() == 3 && at == 1 && first[0].first == 1 && first[2].first == 5);
      auto line = first; line[at].second = 3;
      blocks::setLine (k, line);
      expectWithinAbsoluteError (blocks::dbAt (k, 0), -3., 1e-9); expectWithinAbsoluteError (blocks::dbAt (k, 1), 0., 1e-9); expectWithinAbsoluteError (blocks::dbAt (k, 2), 3., 1e-9);
      expect (blocks::sayGain (k) == "\u22123.0 to +3.0", blocks::sayGain (k));
      line[at].second = 99; blocks::setLine (k, line);
      expect (blocks::dbAt (k, 2) < 50, "A point has no limit.");
      for (auto& p : line) p.second = 2;
      line.erase (line.begin() + 1); blocks::setLine (k, line);
      expect (k.curve.empty() && k.gain == 2, "A flat line keeps its points.");
    }

    void against (const Json& all) {
      beginTest ("Every edit does what it does in Chrome");
      const auto& cases = all["cases"];
      const double rate = cases["rate"];
      std::map<std::string, std::shared_ptr<Peaks>> peaks;
      for (const auto& [id, long_] : cases["sounds"].items()) {
        auto p = std::make_shared<Peaks>();
        p->rate = rate; p->length = (int64_t) (long_.get<double>() * rate);
        for (int64_t i = 0; i < p->length;) {
          Peaks::Pair x { 1, -1 };
          for (const auto e = std::min (p->length, i + Peaks::STEP); i < e; i++) { const auto v = (float) (((double) (i * 7 % 1000) / 1000 - .3) * std::floor (1 + (double) i / rate) / 10); x.lo = std::min (x.lo, v); x.hi = std::max (x.hi, v); }
          p->side[0].push_back (x);
        }
        peaks[id] = p;
      }
      const auto length = [&] (const std::string& id) { return cases["sounds"].value (id, 0.); };
      int n = 0;
      for (const auto& c : cases["list"]) {
        ++n;
        Json d { { "version", 24 }, { "id", "song" }, { "name", "Cases" }, { "bpm", 120 }, { "channels", Json::array() } };
        for (const auto& t : c["before"]) {
          Json x { { "id", "t" + std::to_string (d["channels"].size()) }, { "name", "Track" }, { "type", t.contains ("parts") ? "midi" : "audio" }, { "clips", Json::array() }, { "sources", Json::object() } };
          for (const auto& k : t["clips"]) { x["clips"].push_back (k); x["clips"].back()["id"] = newId(); }
          if (t.contains ("parts")) {
            const char* const ids[] { "p0", "p1" };
            Json parts = Json::array();
            for (const auto& p : t["parts"]) parts.push_back ({ { "id", t["parts"].size() > 1 ? ids[parts.size()] : "q0" }, { "name", "" }, { "params", { { "program", p } } } });
            x["sources"]["midi"] = { { "parts", parts } };
          }
          d["channels"].push_back (x);
        }
        auto s = Song::from (d);
        const auto id = [&] (const Json& at) { return s.tracks[at[0].get<size_t>()]->clips[at[1].get<size_t>()].id; };
        const auto ids = [&] (const Json& list) { blocks::Ids out; for (const auto& x : list) out.push_back (id (x)); return out; };
        const auto place = [&] (const std::string& k) { const auto f = *s.find (k); return Json { s.place (f.track->id), f.clip - f.track->clips.data() }; };
        const auto say = [&] (const std::string& what) { return "Case " + std::to_string (n) + ", " + what; };
        for (const auto& step : c["steps"]) {
          const std::string op = step["op"];
          if (op == "split") blocks::split (s, id (step["at"]), step["t"], rate);
          else if (op == "isolate") {
            blocks::Ids tracks; for (const int t : step["tracks"]) tracks.push_back (s.tracks[(size_t) t]->id);
            Json in = Json::array(); for (const auto& k : blocks::isolate (s, tracks, step["from"], step["to"], rate)) in.push_back (place (k));
            expectEquals (juce::String (differ (in, step["inside"])), juce::String(), say (op));
          }
          else if (op == "remove") blocks::remove (s, ids (step["ids"]));
          else if (op == "close") blocks::removeAndClose (s, ids (step["ids"]));
          else if (op == "cross") { const auto a = id (step["a"]), b = id (step["b"]); expectWithinAbsoluteError (blocks::crossfade (*s.edit (s.find (a)->track->id), a, b, step["from"], step["to"], length), step["long"].get<double>(), 1e-6, say (op)); }
          else if (op == "move") { const auto k = id (step["at"]); const auto track = s.find (k)->track->id; const auto pairs = blocks::crossed (*s.track (track)); auto& x = *s.edit (track)->clip (k); x.start = std::max (0., x.start + step["by"].get<double>()); blocks::recross (s, pairs); }
          else if (op == "slice") { const auto f = *s.find (id (step["at"])); if (auto got = blocks::slice (*f.clip, step["from"], step["to"])) s.edit (f.track->id)->clips.push_back (std::move (*got)); }
          else if (op == "place") { const auto f = *s.find (id (step["at"])); const auto from = *f.track; const auto k = *f.clip; blocks::place (*s.edit (s.tracks[step["to"].get<size_t>()]->id), k, from, step["t"]); }
          else if (op == "normalize") { const auto k = id (step["at"]); auto& x = *s.edit (s.find (k)->track->id)->clip (k); blocks::normalize (x, peaks[x.fileId].get()); }
          else if (op == "slack") { const auto [a, b] = blocks::slack (*s.find (id (step["at"]))->clip, length); expectWithinAbsoluteError (a, step["room"][0].get<double>(), 1e-6, say (op)); expectWithinAbsoluteError (b, step["room"][1].get<double>(), 1e-6, say (op)); }
          else if (op == "fuse") {
            const auto list = ids (step["ids"]); const auto track = s.find (list[0])->track->id;
            std::vector<Clip> clips; for (const auto& k : list) clips.push_back (*s.find (k)->clip);
            auto made_ = blocks::fuse (clips);
            expect (made_.heard.empty(), say (op)); blocks::remove (s, list); s.edit (track)->clips.push_back (std::move (made_.block));
          }
          else expect (false, op);
        }
        const auto now = s.json();
        for (size_t t = 0; t < 4; t++) {
          const auto& was = c["after"][t];
          expectEquals (juce::String (differ (clipsOf (now["channels"][t], now["channels"]), was["clips"])), juce::String(), say ("track " + std::to_string (t + 1)));
          if (was.contains ("parts")) { Json parts = Json::array(); for (const auto& p : now["channels"][t]["sources"]["midi"]["parts"]) parts.push_back (p["params"]["program"]); expectEquals (juce::String (differ (parts, was["parts"])), juce::String(), say ("instruments")); }
        }
      }

      beginTest ("MIDI files become what they become in Chrome");
      const auto file = [&] (const std::string& which) { juce::MemoryOutputStream b; juce::Base64::convertFromBase64 (b, juce::String (all["files"][which].get<std::string>())); return b.getMemoryBlock(); };
      for (const auto& c : all["landed"]) {
        std::vector<Arrival> list;
        std::string who;
        for (const std::string which : c["files"]) { const auto bytes = file (which); list.push_back ({ stemOf (which), {}, 0, readMidi (bytes.getData(), bytes.getSize()) }); who += which + " "; }
        Song s;
        const bool busy = c["busy"];
        if (busy) { const auto t = addTrack (s, "midi", "Busy"); Clip k; k.id = "x"; k.name = "x"; k.length = 1; edit::Note note; note.d = .5; note.vel = 90; k.notes = Notes { note }; s.edit (t)->clips.push_back (k); addTrack (s, "midi", "Channel 7"); s.bpm = c["bpm"]; s.meter.clear(); for (const auto& m : c["meter"]) s.meter.push_back ({ newId(), m[0], m[1], m[2] }); }
        land (s, list, { 0, {}, {}, c["one"], c["chain"] });
        const auto d = s.json();
        if (! busy) {
          expectWithinAbsoluteError (s.bpm, c["bpm"].get<double>(), 1e-9, who);
          Json signs = Json::array(); for (const auto& m : s.meter) signs.push_back ({ m.bar, m.beats, m.unit });
          expectEquals (juce::String (differ (signs, c["meter"])), juce::String(), who);
        }
        expectEquals ((int) d["channels"].size(), (int) c["tracks"].size(), who);
        for (size_t t = 0; t < std::min (d["channels"].size(), c["tracks"].size()); t++) {
          const auto &x = d["channels"][t], &was = c["tracks"][t];
          Json parts = Json::array();
          for (const auto& p : x["sources"]["midi"]["parts"]) parts.push_back ({ { "name", p["name"] }, { "preset", p["preset"] }, { "program", p["params"]["program"] }, { "level", p["params"]["level"] } });
          const Json now { { "name", x["name"] }, { "type", x["type"] }, { "pan", x["strip"]["pan"] }, { "left", x["strip"]["left"] }, { "right", x["strip"]["right"] }, { "parts", parts }, { "clips", clipsOf (x, d["channels"]) } };
          expectEquals (juce::String (differ (now, was)), juce::String(), who + "track " + std::to_string (t + 1));
        }
      }
      expectThrows (readMidi ("MThd", 4)); expectThrows (readMidi ("not a MIDI file", 15));
      { // whatever is broken in a file, it is read or refused
        juce::Random chance (5);
        for (int i = 0; i < 3000; i++) { auto b = file ("Moves.mid"); for (int k = 0; k < 6; k++) b[chance.nextInt ((int) b.getSize())] = (char) chance.nextInt (256); try { readMidi (b.getData(), b.getSize()); } catch (const std::runtime_error&) {} }
      }

      beginTest ("The two sides of a recording are found");
      for (const auto& c : all["sides"]) {
        Json found = Json::array();
        for (const auto& x : findSides (c["names"].get<std::vector<std::string>>())) found.push_back ({ { "left", x.left }, { "right", x.right }, { "name", x.name } });
        expectEquals (juce::String (differ (found, c["found"])), juce::String(), c["names"].dump());
      }
    }

    void runTest() override { lines(); try { against (Json::parse (readAll ("edits.json"))); } catch (const std::exception& e) { expect (false, e.what()); } }
  };
  const BlockTests blockTests;
}
