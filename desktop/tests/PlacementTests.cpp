/* Where sounds sit in the Field: see edit/Placement.h. */
#include "../edit/Placement.h"

#include <juce_core/juce_core.h>

#include <numbers>
#include <random>

namespace {
  using namespace daw;
  using namespace daw::edit;
  constexpr double RATE = 48000;

  struct PlacementTests : juce::UnitTest {
    PlacementTests() : juce::UnitTest ("Placement", "edit") {}

    using Make = std::function<std::pair<double, double> (double t)>;
    /* Plays something for a while, and looks at it 60 times a second. */
    struct Bench {
      Glass glass; Placement place { glass };
      double t = 0;
      void play (const std::vector<std::pair<std::string, Make>>& all, double seconds, bool full = true) {
        const int n = (int) RATE / 60;
        std::vector<float> l ((size_t) n), r ((size_t) n);
        for (double until = t + seconds; t < until; t += 1. / 60) {
          for (const auto& [id, make] : all) { for (int i = 0; i < n; i++) { const auto [a, b] = make (t + i / RATE); l[(size_t) i] = (float) a; r[(size_t) i] = (float) b; } glass.ears.add (Glass::of (id), l.data(), r.data(), n); }
          place.listen (t, full, ! all.empty());
        }
      }
    };
    static Make tone (double hz, double level, double left = 1, double right = 1) { return [=] (double t) { const double x = level * std::sin (2 * std::numbers::pi * hz * t); return std::pair (x * left, x * right); }; }
    static int top (const Placement::Shape& s) { return (int) (std::ranges::max_element (s.level) - s.level.begin()); }
    static Placement::Strip_ strip (const std::string& id) { Placement::Strip_ s; s.id = id; return s; }

    void runTest() override {
      beginTest ("A tone is at its frequency, and where its strip is panned");
      {
        Bench b;
        auto one = strip ("a"), two = strip ("b"), three = strip ("c");
        two.strip.stereo = false; two.strip.pan = .5; three.strip.mute = true; three.audible = false;
        b.place.set ({ one, two, three }, RATE);
        expect (! b.place.heard ("a") && ! b.place.middle ("a", {}));
        std::mt19937 random (1); std::uniform_real_distribution<double> any (-.1, .1);
        b.play ({ { "a", tone (1000, .1) }, { "b", tone (200, .1) }, { "c", [&] (double) { return std::pair (any (random), any (random)); } } }, 1);
        const auto a = b.place.shape ("a"), s = b.place.shape ("b"), c = b.place.shape ("c");
        expectWithinAbsoluteError ((double) top (a), Placement::rowOf (1000), 1.5); expectWithinAbsoluteError ((double) top (s), Placement::rowOf (200), 1.5);
        expectWithinAbsoluteError (a.pan[(size_t) top (a)], 0.f, .01f); expectWithinAbsoluteError (a.wide[(size_t) top (a)], 0.f, .01f);
        expectWithinAbsoluteError (s.pan[(size_t) top (s)], .5f, .01f);
        expectWithinAbsoluteError (a.peak, s.peak, 4., "the same level is about as loud");
        expect (c.wide[60] > .7f && ! c.audible, "Two sides that have nothing to do with each other are wide");
        expectWithinAbsoluteError (b.place.rest(), 0., 1e-9); expect (b.place.same ("a") && ! b.place.same ("c"));
        b.play ({}, 1);
        expectWithinAbsoluteError (b.place.rest(), 1., 1e-9, "It is still");
        expectWithinAbsoluteError (b.place.shape ("a").peak, a.peak, .5, "and shows the averages");
        expectWithinAbsoluteError (b.place.scale.top, std::max (a.peak, s.peak), .5);
      }
      beginTest ("An EQ shows at once, and what was heard goes without it");
      {
        Bench b;
        auto one = strip ("a");
        Placement::Eq eq { "e", fx::flatBands() };
        auto& band = eq.bands[3]; band.on = true; band.type = fx::Band::Type::bell; band.freq = 1000; band.gain = 12; band.q = 1;
        one.eqs = { eq }; b.place.set ({ one }, RATE);
        b.play ({ { "a", tone (1000, .1) } }, 1);
        const double loud = b.place.shape ("a", 1).peak;
        expectWithinAbsoluteError (loud, b.place.shape ("a", 0).peak, .5);
        const int was = b.place.turns ("a");
        b.place.set ({ one }, RATE); expect (b.place.turns ("a") == was, "Nothing changed");
        one.eqs[0].bands[3].gain = 0; b.place.set ({ one }, RATE); expect (b.place.turns ("a") != was);
        expectWithinAbsoluteError (b.place.shape ("a", 1).peak, loud - 12, .3);
        one.eqs[0].bands[3].gain = 12; one.eqs[0].bands[3].place = fx::Band::Place::left; one.eqs[0].bands[9].on = false; one.eqs[0].bands[9].place = fx::Band::Place::right; b.place.set ({ one }, RATE);
        const auto s = b.place.shape ("a", 1); expect (s.pan[(size_t) top (s)] < -.3f, "More on the left only");
      }
      beginTest ("A sound goes through its buses, and its middle follows what an EQ would do");
      {
        Bench b;
        auto one = strip ("a"), bus = strip ("b");
        bus.strip.stereo = false; bus.strip.pan = -1; bus.strip.volume = -6; one.buses = { "b" };
        const auto plain = [&] { auto x = one; x.buses.clear(); return x; }();
        b.place.set ({ plain, bus }, RATE);
        const auto both = [x = tone (200, .05), y = tone (4000, .05)] (double t) { return std::pair (x (t).first + y (t).first, x (t).second + y (t).second); };
        b.play ({ { "a", both } }, 1);
        const double before = b.place.shape ("a", 1).peak;
        const auto flat = b.place.middle ("a", {});
        Placement::Row up {}; for (size_t i = 0; i < up.size(); i++) up[i] = i < 60 ? -12 : 12;
        const auto high = b.place.middle ("a", up);
        expect (flat && high && *high > *flat + 8); expect (flat && *flat > Placement::rowOf (200) && *flat < Placement::rowOf (4000));
        expect (b.place.below ("a", .1) < b.place.below ("a", .9));
        b.place.set ({ one, bus }, RATE);
        const auto s = b.place.shape ("a", 1);
        expectWithinAbsoluteError (s.peak, before - 6, 3.1); expectWithinAbsoluteError (s.pan[(size_t) top (s)], -1.f, .02f);
      }
      beginTest ("Off the screen it goes from one strip to the next");
      {
        Bench b; b.place.set ({ strip ("a"), strip ("b"), strip ("c") }, RATE);
        b.play ({ { "a", tone (300, .1) }, { "b", tone (300, .1) }, { "c", tone (300, .1) } }, 2, false);
        expect (b.place.heard ("a") && b.place.heard ("b") && b.place.heard ("c"));
      }
    }
  };
  PlacementTests placementTests;
}
