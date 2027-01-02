/* What the load window says: what a strip costs, when the sound dropped out, and why. */
#include "../edit/Load.h"

#include <juce_core/juce_core.h>

namespace {
  using daw::edit::Workload;

  struct LoadTests : juce::UnitTest {
    LoadTests() : juce::UnitTest ("Load", "edit") {}
    void says (const Workload& w, const std::string& what) { expectEquals (juce::String (w.reason()), juce::String (what)); }

    void runTest() override {
      beginTest ("Dropouts and their reasons");
      Workload w;
      Workload::Counts c { 5, 5, 5 };
      expect (! w.measured());
      w.look (0, false, c, 0); w.look (1, true, c, .2); w.look (2, true, c, .2);
      says (w, "No dropouts so far.");
      w.look (3, true, c, .95); says (w, "That is too much to play without gaps in the sound.");
      c.late++; w.look (4, true, c, .2); says (w, "The sound dropped out once, because the disk was too slow.");
      c.late++; w.look (4.5, true, c, .2); says (w, "The sound dropped out once, because the disk was too slow."); // the same one
      c.lost++; w.look (10, true, c, .2); c.lost++; w.look (20, true, c, .2);
      says (w, "The sound dropped out 3 times, mostly because something else kept this computer busy. A larger buffer for the sound card can help.");
      c.lost++; w.look (22, true, c, .2); c.slow++; w.look (22.5, true, c, .8); // what is found out a moment later
      c.slow++; w.look (24, true, c, .9); c.lost++; w.look (26, true, c, .7);
      says (w, "The sound dropped out 6 times, mostly because the processor was too busy. A larger buffer for the sound card can help.");
      expectEquals (w.recent (26.5, 3), 2);

      beginTest ("They are forgotten when the song is played again after half a minute without any");
      w.look (27, false, c, 0); c.lost++; w.look (28, false, c, 0); w.look (29, true, c, .2);
      expect (w.reason().find ("6 times") != std::string::npos, "What happens while it stands still does not count");
      w.look (30, false, c, 0); w.look (70, true, c, .2);
      says (w, "No dropouts so far.");
      c.lost = 0; w.look (71, true, c, .2); says (w, "No dropouts so far."); // another sound card counts from the beginning

      beginTest ("The piece that took the longest");
      w.look (80, true, c, .3, .5); w.look (81, true, c, .3, .9); w.look (83, true, c, .3, .4);
      expectEquals (w.busiest(), .9); w.look (87, true, c, .3, .4); expectEquals (w.busiest(), .4); w.look (93, true, c, .3, .1); expectEquals (w.busiest(), .3);

      beginTest ("What a strip costs");
      w.worked ("a", .1, .5); expectWithinAbsoluteError (w.costs().at ("a"), .2, 1e-9);
      for (int i = 0; i < 20; i++) w.worked ("a", .2, .5);
      expectWithinAbsoluteError (w.costs().at ("a"), .4, .001);
      w.worked ("a", 1, 0); expect (w.measured());
      w.clear(); expect (! w.measured());
    }
  };
  const LoadTests loadTests;
}
