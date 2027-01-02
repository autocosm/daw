/* Getting the recordings of the Sampler: reading the files of Open Samples, making them ready, and what happens when the network does not play along. All of them are made up here. */
#include "../edit/Fetch.h"
#include "DeskSet.h"

#include <juce_cryptography/juce_cryptography.h>
#include <atomic>
#include <numbers>
#include <thread>

namespace {
  using namespace daw::inst;
  using daw::edit::Fetch;

  constexpr double RATE = 44100;
  using Ints = std::vector<int>;

  /* A sound in the compressed format of Kontakt, with blocks of every kind in turn. */
  juce::MemoryBlock ncw (const std::vector<Ints>& sides) {
    juce::MemoryOutputStream blocks; std::vector<int> places;
    const size_t n = sides[0].size();
    for (size_t at = 0, k = 0; at < n; at += 512, k++) {
      places.push_back ((int) blocks.getDataSize());
      const auto of = [&] (size_t c, size_t i) { return at + i < n ? sides[c][at + i] : 0; };
      const bool both = sides.size() == 2 && k % 3 == 1;
      for (size_t c = 0; c < sides.size(); c++) {
        Ints x (512);
        for (size_t i = 0; i < 512; i++) x[i] = both ? (c ? of (0, i) - of (1, i) : of (0, i) + of (1, i)) / 2 : of (c, i);
        const int width = k % 3 == 2 ? 0 : k % 2 ? -17 : 18, bits = width ? std::abs (width) : 16;
        blocks.writeInt ((int) 0x160C9A3E); blocks.writeInt (x[0]); blocks.writeShort ((short) width); blocks.writeShort (both); blocks.writeInt (0);
        juce::BigInteger all;
        for (size_t i = 0; i < 512; i++) { const int v = width > 0 ? (i < 511 ? x[i + 1] - x[i] : 0) : x[i]; for (int b = 0; b < bits; b++) if (v >> b & 1) all.setBit ((int) i * bits + b); }
        auto packed = all.toMemoryBlock(); packed.setSize ((size_t) bits * 64, true);
        blocks << packed;
      }
    }
    places.push_back ((int) blocks.getDataSize());
    juce::MemoryOutputStream out;
    out.writeInt ((int) 0xD69EA801); out.writeInt (0x131); out.writeShort ((short) sides.size()); out.writeShort (16); out.writeInt ((int) RATE); out.writeInt ((int) n);
    out.writeInt (120); out.writeInt (120 + (int) places.size() * 4); out.writeInt ((int) blocks.getDataSize());
    while (out.getDataSize() < 120) out.writeByte (0);
    for (const int p : places) out.writeInt (p);
    out << blocks.getMemoryBlock();
    return out.getMemoryBlock();
  }
  /* A string that dies away after some silence. */
  std::vector<Ints> string (double seconds, double fall, size_t many) {
    std::vector<Ints> out (many);
    for (size_t c = 0; c < many; c++) for (size_t i = 0; i < (size_t) (seconds * RATE); i++) {
      const double t = (double) i / RATE - .05;
      out[c].push_back (t < 0 ? 0 : 2 * (int) ((c ? 9000 : 14000) * std::pow (10, -fall * t / 20) * (1 + .2 * std::sin (t * 9)) * std::sin (2 * std::numbers::pi * 220 * t) / 2));
    }
    return out;
  }
  juce::MemoryBlock wav (const Ints& x) {
    juce::MemoryBlock all;
    {
      std::unique_ptr<juce::OutputStream> to = std::make_unique<juce::MemoryOutputStream> (all, false);
      const auto w = juce::WavAudioFormat().createWriterFor (to, juce::AudioFormatWriterOptions().withSampleRate (RATE).withNumChannels (1).withBitsPerSample (16));
      std::vector<float> f; for (const int v : x) f.push_back ((float) v / 32768);
      const float* p[] { f.data() }; w->writeFromFloatArrays (p, 1, (int) f.size());
    }
    return all;
  }

  struct FetchTests : juce::UnitTest {
    FetchTests() : juce::UnitTest ("Recordings from the network", "edit") {}

    void same (const std::vector<std::vector<float>>& got, const std::vector<Ints>& x) {
      expectEquals (got.size(), x.size()); if (got.size() != x.size()) return;
      for (size_t c = 0; c < x.size(); c++) { expectEquals (got[c].size(), x[c].size()); int wrong = 0; for (size_t i = 0; i < std::min (got[c].size(), x[c].size()); i++) wrong += std::abs (got[c][i] * 32768 - (float) x[c][i]) > .01f; expectEquals (wrong, 0); }
    }
    template <typename F> bool refuses (F f) { try { f(); return false; } catch (const std::exception&) { return true; } }

    void runTest() override {
      beginTest ("Files of Open Samples are read");
      const auto two = string (1.5, 12, 2), one = string (1, 30, 1);
      auto file = ncw (two);
      same (unpacked (file), two); same (unpacked (wav (one[0])), one);
      file.setSize (file.getSize() - 900); expect (refuses ([&] { unpacked (file); }), "Half a file will do");
      expect (refuses ([] { unpacked ({ "<html>Not here</html>", 21 }); }));

      beginTest ("They are made ready to be played");
      {
        const Recordings::Zone rings { 57, 0, 1, 0, std::pair (.6, 1.3), 12 }, ends { 57, 0, 1, 0, {}, 0 };
        const auto x = prepared (rings, unpacked (ncw (two)));
        const size_t start = 26460, end = 57330;
        expectEquals (x.size(), (size_t) 2); expectEquals (x[0].size(), end + 2205);
        expect (std::equal (x[0].begin() + (long) start, x[0].begin() + (long) start + 2205, x[0].begin() + (long) end), "The loop does not go on where it began");
        const auto loud = [&] (size_t c, size_t from) { double s = 0; for (size_t i = from; i < from + 4410; i++) s += x[c][i] * x[c][i]; return 10 * std::log10 (s); };
        for (size_t at = start; at + 4410 < end; at += 4410) expectWithinAbsoluteError (loud (0, at), loud (0, start), 1.6, "The loop is not even");
        expect (std::abs (loud (0, 2000) - loud (1, 2000)) < 1.5, "One side is still louder");
        expect (std::abs (x[0][80]) > .002f, "The silence before it is still there");
        const auto y = prepared (ends, unpacked (wav (one[0])));
        expect (juce::exactlyEqual (y[0].front(), 0.f) && juce::exactlyEqual (y[0].back(), 0.f) && y[0].size() < one[0].size());
        expect (refuses ([&] { prepared ({ 57, 0, 1, 0, std::pair (.6, 2.3), 12 }, unpacked (ncw (two))); }), "A loop after the end");
      }

      // two files of every instrument
      std::map<juce::String, juce::MemoryBlock> web;
      Originals made; made.from = "https://example.com/a b/";
      int64_t size = 0;
      for (const auto& k : Recordings::kits()) for (size_t i = 0; i < 2; i++) {
        const auto& z = k.zones[i * 3];
        const auto f = z.loop ? ncw (string (z.loop->second + .3, z.fall, 2)) : wav (string (1, 30, 1)[0]);
        const juce::String path = juce::String (k.id) + "/d#" + juce::String (z.key) + " " + juce::String (z.layer) + ".x";
        made.kits[k.id].push_back ({ &z, (int64_t) f.getSize(), juce::SHA256 (f).toHexString(), path });
        web[made.from + path.replace ("#", "%23").replace (" ", "%20")] = f; size += (int64_t) f.getSize();
      }
      const deskset::Room room;
      const auto folder = room.at.getChildFile ("Samples");
      std::atomic<int> asked { 0 };
      std::atomic<bool> broken { false }, damaged { false }, held { false };
      const auto load = [&] (const juce::String& address, const std::function<bool (int64_t)>& more) {
        ++asked;
        while (held) { juce::Thread::sleep (2); if (! more (0)) return juce::MemoryBlock(); }
        const auto it = web.find (address);
        if (broken || it == web.end()) throw std::runtime_error ("No.");
        auto f = it->second; if (damaged) static_cast<char*> (f.getData())[70]++;
        more ((int64_t) f.getSize()); return f;
      };
      std::vector<std::string> came; std::optional<std::string> end;
      Fetch fetch (load, made);
      fetch.arrived = [&] (const auto& k) { came.push_back (k.id); }; fetch.over = [&] (const std::string& wrong) { end = wrong; };
      const auto wait = [&] { for (int i = 0; i < 12000 && fetch.busy(); i++) { fetch.tick(); juce::Thread::sleep (5); } expect (! fetch.busy(), "It does not end"); };
      const auto last = Recordings::kits().back().id;

      beginTest ("Several may be written into a new folder at the same moment");
      {
        const auto base = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("daw-kept-" + juce::String (daw::edit::newId()));
        const auto& zones = Recordings::kits()[0].zones;
        const std::vector<std::vector<float>> sound { std::vector<float> (64, .1f) };
        std::atomic<int> failed { 0 }, ready { 0 };
        std::vector<std::thread> all;
        for (size_t k = 0; k < 4; k++) all.emplace_back ([&, k] { for (int i = 0; i < 200; i++) { ++ready; while (ready < (i + 1) * 4) std::this_thread::yield(); try { keep (zones[k], sound, base.getChildFile (juce::String (i) + "/Samples/grand")); } catch (const std::exception&) { ++failed; } } });
        for (auto& t : all) t.join();
        expectEquals (failed.load(), 0);
        expectEquals (base.findChildFiles (juce::File::findFiles, true, "*.flac").size(), 800);
        base.deleteRecursively();
      }

      beginTest ("Without a connection it says so and leaves nothing behind");
      expectEquals (fetch.left (Recordings (folder)), size);
      broken = true; fetch.begin (folder, last); expect (fetch.busy() && fetch.making (last) == 0.); wait();
      expect (end && juce::String (*end).startsWith ("The recordings could not be downloaded") && came.empty() && ! folder.exists());
      broken = false; damaged = true; end.reset(); fetch.begin (folder); wait();
      expect (end && ! end->empty() && folder.getNumberOfChildFiles (juce::File::findFiles, "*") == 0 && fetch.left (Recordings (folder)) == size, "It keeps what was damaged on the way");
      damaged = false;

      beginTest ("It can be stopped, and goes on from there");
      held = true; end.reset(); fetch.begin (folder, last); fetch.stop(); expect (! fetch.busy() && ! fetch.making (last)); held = false;
      fetch.tick(); expect (! end && came.empty());
      fetch.begin (folder, last); wait();
      expect (end && end->empty() && came.size() == Recordings::kits().size(), end ? *end : "");
      const Recordings there (folder);
      expectEquals (fetch.left (there), (int64_t) 0);
      for (const auto& k : Recordings::kits()) { const auto x = there.sample (k.zones[0]); expect (x && x->length() > 1000 && there.bytes (k) > 1000, k.id); }
      const auto& z = *made.kits.at (last)[1].zone;
      folder.getChildFile (juce::String (last)).getChildFile (juce::String (z.key) + "-" + juce::String (z.layer) + ".flac").deleteFile();
      asked = 0; end.reset(); came.clear(); fetch.begin (folder); wait();
      expect (asked == 1 && end && end->empty() && came == std::vector<std::string> { last }, "It gets what is there already");
      asked = 0; end.reset(); fetch.begin (folder); wait(); expect (asked == 0 && end && end->empty());

      beginTest ("It knows where every recording comes from");
      const auto& all = Originals::all();
      expect (all.from.startsWith ("https://raw.githubusercontent.com/pumodi/open-samples/"));
      for (const auto& k : Recordings::kits()) { expectEquals (all.of (k).size(), k.zones.size()); for (const auto& x : all.of (k)) expect (x.size > 1000 && x.sum.length() == 64, k.id); }
    }
  } fetchTests;

  /* The smallest file of every instrument, from where they really are. */
  struct NetworkTests : juce::UnitTest {
    NetworkTests() : juce::UnitTest ("The real recordings", "network") {}
    void runTest() override {
      for (const auto& k : Recordings::kits()) {
        beginTest (juce::String (k.name));
        const auto& all = Originals::all().of (k);
        const auto& x = *std::ranges::min_element (all, {}, &Originals::One::size);
        for (int tries = 0; tries < 4; tries++) try {
          if (tries) juce::Thread::sleep (3000 * tries);
          const auto f = Fetch::net (Fetch::addressOf (Originals::all(), x), [] (int64_t) { return true; });
          expectEquals ((int64_t) f.getSize(), x.size); expectEquals (juce::SHA256 (f).toHexString(), x.sum); expect (! prepared (*x.zone, unpacked (f)).empty());
          break;
        } catch (const std::exception& e) { if (tries == 3) expect (false, e.what()); else logMessage (juce::String ("  Once more, since: ") + e.what()); }
      }
    }
  } networkTests;
}
