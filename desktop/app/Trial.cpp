#include "Trial.h"

#include "../edit/Routes.h"
#include "../engine/Render.h"
#include "../engine/instruments/Recordings.h"

#include <cmath>
#include <numbers>

using namespace daw::edit;
using ui::Tool;
using ui::str;

namespace {
  constexpr int SHIFT = juce::ModifierKeys::shiftModifier, ALT = juce::ModifierKeys::altModifier, KEY = juce::ModifierKeys::commandModifier;

  class Trial {
  public:
    Trial (ui::Shell& s, const std::function<void (const juce::String&)>& p) : shell (s), d (s.desk()), view (*s.tracks()), tools (view.tools), picture (p) {}
    void run();
    void notes();
    void automation();
    void mixer();
    void drums();
    void tabs (const std::string& strip);
    void pictures (const std::string& strip);
    void synths (const std::string& strip);
    void field (const std::string& strip);
    juce::String wrong;

  private:
    struct Spot { double time; int row; double down = .5; }; // how far down in the row, or in pixels from the top above 1
    juce::Point<float> at (Spot s) const { return { (float) view.at.x (s.time), (float) (view.yOf (s.row) - view.at.top) + (float) (std::abs (s.down) > 1 ? s.down : s.down * view.at.row) }; }
    void event (juce::Point<float> p, juce::Point<float> from, int mods, int clicks, bool dragged, void (juce::Component::*f) (const juce::MouseEvent&)) {
      auto source = juce::Desktop::getInstance().getMainMouseSource();
      const auto now = juce::Time::getCurrentTime();
      (over->*f) ({ source, p, juce::ModifierKeys (mods), juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation, juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX, juce::MouseInputSource::defaultTiltY, over, over, now, from, now, clicks, dragged });
    }
    void down (juce::Point<float> p, int mods = 0) { event (p, p, mods | juce::ModifierKeys::leftButtonModifier, 1, false, &juce::Component::mouseDown); }
    void move (juce::Point<float> a, juce::Point<float> b, int mods = 0) { for (int i = 1; i <= 6; i++) event (a + (b - a) * ((float) i / 6), a, mods | juce::ModifierKeys::leftButtonModifier, 1, true, &juce::Component::mouseDrag); }
    void up (juce::Point<float> a, juce::Point<float> b, int mods = 0) { event (b, a, mods | juce::ModifierKeys::leftButtonModifier, 1, a != b, &juce::Component::mouseUp); }
    /* Scrolls to where both are well inside of the window, however small the screen is: near its edges the view moves along. */
    void reach (Spot a, Spot b) {
      const double least = std::min (a.time, b.time), most = std::max (a.time, b.time), wide = view.lanes.getWidth(), pps = view.at.pps;
      if (view.at.x (least) < 60 || view.at.x (most) > wide - 60) view.scrollTo (std::max (0., (least + most) / 2 * pps - wide / 2), view.at.top);
    }
    void click (Spot s, int mods = 0) { reach (s, s); const auto p = at (s); down (p, mods); up (p, p, mods); }
    void twice (Spot s) { click (s); const auto p = at (s); down (p); up (p, p); event (p, p, juce::ModifierKeys::leftButtonModifier, 2, false, &juce::Component::mouseDoubleClick); }
    void drag (Spot a, Spot b, int mods = 0) { reach (a, b); const auto p = at (a), q = at (b); down (p, mods); move (p, q, mods); up (p, q, mods); }

    const Track& row (int i) const { return *d.song().tracks[(size_t) i]; }
    std::vector<Clip> blocks (int i) const { auto out = row (i).clips; std::ranges::stable_sort (out, {}, &Clip::start); return out; }
    void want (bool so, const juce::String& what) { if (! so && wrong.isEmpty()) wrong = what; }
    static bool same (double a, double b, double by = 1e-6) { return std::abs (a - b) <= by; }
    /* Without which drum is chosen, which is no step for undo. */
    static Song plain (Song s) { for (const auto& t : std::vector (s.tracks)) if (t->type == "drums") for (auto& [type, x] : s.edit (t->id)->sources) if (type == "drums" && x->contains ("now")) x.edit().erase ("now"); return s; }
    /* Does something that is one step for undo, looks at it, and undoes it. */
    void once (const juce::String& what, const std::function<void()>& act, const std::function<bool()>& is, int steps = 1) {
      if (wrong.isNotEmpty()) return;
      for (int i = 0; i < 1500 && d.loading(); i++) { juce::Thread::sleep (20); d.tick(); } // undo may bring a sound back that has to be read again
      const auto before = plain (d.song());
      act(); d.tick();
      want (! d.holding(), what + ": something is still held.");
      want (is(), what + " did not do what it should (" + shell.said() + ").");
      if (steps) want (! (plain (d.song()) == before), what + ": nothing changed.");
      for (int i = 0; i < steps; i++) d.undo();
      d.tick();
      want (plain (d.song()) == before, what + (steps ? ": undo does not bring it back." : ": the song changed."));
      d.setArea ({}); d.pick ({});
    }

    ui::Shell& shell;
    Desk& d;
    ui::Tracks& view;
    ui::Tools& tools;
    const std::function<void (const juce::String&)>& picture;
    juce::Component* over = &view.lanes; // where the mouse is
  };

  void Trial::run() {
    enum { KICK, SNARE, HAT, BASS, CHORDS, RIGHT, AIR, AGAIN, PIANO }; // the rows of the example
    view.zoomRows (66, 0); view.zoom (40, 0.); view.scrollTo (0, 0);
    const auto was = tools.tool(), other = tools.second();
    const bool snap = d.snap;
    d.snap = true;
    const auto song = d.song();
    const double bar = 240 / song.bpm; // it is in 4/4
    const auto bass = blocks (BASS), piano = blocks (PIANO);
    const double from = bass[0].start, mid = from + bass[0].length / 2, end = bass[0].end();
    const auto lead = bass[0].id;
    const auto now = [&] { const auto f = d.song().find (lead); return f ? *f->clip : Clip(); };

    // the pointer
    tools.pick (Tool::pointer);
    once ("Moving a block", [&] { drag ({ mid, BASS }, { mid + bar * 1.03, BASS }); }, [&] { return same (now().start, from + bar) && same (now().length, bass[0].length); });
    once ("The other tool", [&] { drag ({ mid, BASS }, { mid + .3, BASS }, KEY); }, [&] { return true; }, false); // the key means the marquee
    once ("Copying a block", [&] { drag ({ mid, BASS }, { mid - bar, BASS }, ALT); }, [&] { return blocks (BASS).size() == bass.size() + 1 && same (now().start, from - bar) && same (blocks (BASS)[1].start, from); });
    once ("Moving a block to another track", [&] { drag ({ mid, BASS }, { mid, AIR }); picture ("Moving"); }, [&] { return blocks (BASS).size() == bass.size() - 1 && row (AIR).clip (lead); });
    once ("Trimming the end", [&] { drag ({ end - 2 / view.at.pps, BASS }, { end - bar, BASS }); }, [&] { return same (now().end(), end - bar) && same (now().start, from); });
    once ("Trimming the start", [&] { drag ({ from + 2 / view.at.pps, BASS }, { from + bar, BASS }); }, [&] { return same (now().end(), end) && same (now().start, from + bar) && same (now().offset, bass[0].offset + bar); });
    once ("Fading in", [&] { drag ({ from + 2 / view.at.pps, BASS, 8 }, { from + 2, BASS, 8 }); }, [&] { return same (now().fadeIn, 2, .06); });
    once ("Fading out", [&] { drag ({ end - 2 / view.at.pps, BASS, 8 }, { end - 2, BASS, 8 }); }, [&] { return same (now().fadeOut, 2, .06); });
    const auto air = blocks (AIR)[0];
    const double bow = air.fadeIn / 2;
    once ("Bending a fade", [&] { drag ({ bow, AIR, 3 + 59 * .5 }, { bow, AIR, 3 + 59 * .5 - 35 }); picture ("Bending"); }, [&] { return same (blocks (AIR)[0].bendIn, .5, .02); });
    const auto line = [&] (double dB) { return 3 + (double) ui::gainY (dB, 59); };
    const auto sound = blocks (AIR)[0];
    const double half = sound.start + sound.length / 2;
    once ("Dragging a gain line", [&] { drag ({ half, AIR, line (0) }, { half, AIR, line (-12) }); picture ("Gain line"); }, [&] { return same (blocks (AIR)[0].gain, -8, 1.5) && blocks (AIR)[0].curve.empty(); });
    once ("A point on a gain line", [&] { twice ({ half, AIR, line (0) }); drag ({ half, AIR, line (0) }, { half + 1, AIR, line (-9) }); picture ("Gain point"); },
          [&] { const auto k = blocks (AIR)[0]; return same (daw::edit::blocks::dbAt (k, 0), 0, .01) && same (daw::edit::blocks::dbAt (k, half + 1 - k.start), -6, 2); }, 2);
    once ("Gain by the keys", [&] { d.pick ({ sound.id }); shell.keyPressed (juce::KeyPress (juce::KeyPress::upKey, juce::ModifierKeys (ALT), 0)); }, [&] { return blocks (AIR)[0].gain == 1; });
    once ("Removing a fade by a double-click", [&] { twice ({ air.fadeIn, AIR, 8 }); }, [&] { return blocks (AIR)[0].fadeIn == 0; });
    once ("A plain click", [&] { click ({ mid, BASS }); want (d.isPicked (lead), "A click does not choose a block."); click ({ mid + 1, CHORDS }, SHIFT); want (d.blocks().size() == 2, "Shift does not add a block."); }, [&] { return same (d.player.position(), mid, .02) || d.player.playing(); }, 0);
    once ("Framing blocks", [&] { drag ({ .1, KICK, .1 }, { mid, BASS }); }, [&] { return d.blocks().size() > 5 && d.isPicked (lead); }, 0);
    once ("Moving with the arrow keys", [&] { d.pick ({ lead }); shell.keyPressed (juce::KeyPress (juce::KeyPress::rightKey)); }, [&] { return now().start > from && now().start < from + bar; });
    once ("Letting go with Escape", [&] { reach ({ mid, BASS }, { mid + 3, CHORDS }); const auto a = at ({ mid, BASS }), b = at ({ mid + 3, CHORDS }); down (a); move (a, b); shell.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); move (a, b); up (a, b); }, [&] { return true; }, 0);

    // the others
    tools.pick (Tool::scissors);
    once ("Cutting", [&] { click ({ from + bar, BASS }); }, [&] { return blocks (BASS).size() == bass.size() + 1 && same (now().end(), from + bar); });
    once ("Cutting into equal pieces", [&] { click ({ from + bar, BASS }, ALT); }, [&] { return blocks (BASS).size() == bass.size() + (size_t) std::lround (bass[0].length / bar) - 1; });
    tools.pick (Tool::glue);
    once ("Joining", [&] { click ({ mid, BASS }); for (int i = 0; i < 1500 && d.working(); i++) { juce::Thread::sleep (20); d.tick(); } }, [&] { const auto all = blocks (BASS); return all.size() == bass.size() - 1 && same (all[0].start, from) && same (all[0].end(), bass[1].end()); });
    tools.pick (Tool::mute);
    once ("Silencing", [&] { click ({ mid, BASS }); }, [&] { return now().mute; });
    tools.pick (Tool::eraser);
    once ("Erasing", [&] { drag ({ mid, BASS }, { mid, CHORDS }); }, [&] { return blocks (BASS).size() == bass.size() - 1 && ! d.song().find (lead); });
    once ("Crossfading", [&] { // of two parts of one file, which both go on past the cut
      tools.pick (Tool::scissors); click ({ from + bar, BASS });
      tools.pick (Tool::fade); drag ({ from + bar - 1, BASS }, { from + bar + 1, BASS }); picture ("Crossfade");
    }, [&] { const auto all = blocks (BASS); return same (all[0].end() - all[1].start, 2, .06) && same (all[0].fadeOut, 2, .06) && same (all[1].fadeIn, 2, .06); }, 2);
    once ("Drawing a fade", [&] { drag ({ blocks (AGAIN)[0].start - .5, AGAIN }, { blocks (AGAIN)[0].start + 1, AGAIN }); }, [&] { return same (blocks (AGAIN)[0].fadeIn, 1, .06); });
    tools.pick (Tool::slip);
    once ("Slipping notes", [&] { const double t = piano[1].start + 1; drag ({ t, PIANO }, { t - bar / 2, PIANO }); }, [&] { return blocks (PIANO)[1].offset != piano[1].offset && same (blocks (PIANO)[1].start, piano[1].start); });
    tools.pick (Tool::pencil);
    once ("Drawing a block", [&] { drag ({ .1, PIANO }, { bar * 1.98, PIANO }); }, [&] { const auto k = blocks (PIANO)[0]; return ! k.sound && same (k.start, 0) && same (k.length, 2 * bar) && k.notes->empty(); });
    once ("Drawing a block of one bar", [&] { click ({ bar * 1.5, PIANO }); }, [&] { const auto k = blocks (PIANO)[0]; return same (k.start, bar) && same (k.length, bar); });

    // the marquee, which the key brings
    tools.pick (Tool::pointer); tools.pick (Tool::marquee, true);
    const auto frame = [&] { drag ({ from + bar, BASS }, { from + 2 * bar, CHORDS }, KEY); };
    once ("The marquee", [&] { frame(); picture ("Marquee"); }, [&] { return d.area() && d.area()->ids.size() == 2 && same (d.area()->from, from + bar) && same (d.area()->to, from + 2 * bar); }, 0);
    once ("Moving a part", [&] { frame(); drag ({ from + 1.5 * bar, BASS }, { from + 2.5 * bar, BASS }); }, [&] { return blocks (BASS).size() > bass.size() && same (now().end(), from + bar) && ! d.area(); });
    once ("Deleting a part", [&] { frame(); shell.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)); }, [&] { return blocks (BASS).size() == bass.size() + 1; });
    once ("Copying and pasting", [&] { d.pick ({ lead }); shell.copy(); d.seek (0); d.show (row (AIR).id); shell.paste(); }, [&] { return blocks (AIR).size() == 2 && same (blocks (AIR)[1].length, bass[0].length); });
    once ("Duplicating", [&] { d.pick ({ bass.back().id }); shell.duplicate(); }, [&] { return blocks (BASS).size() == bass.size() + 1 && same (blocks (BASS).back().start, bass.back().end()); });
    once ("Escape", [&] { frame(); tools.pick (Tool::glue); const juce::KeyPress away (juce::KeyPress::escapeKey); shell.keyPressed (away); want (! d.area() && tools.tool() == Tool::glue, "Escape does not put the marquee away."); shell.keyPressed (away); }, [&] { return tools.tool() == Tool::pointer; }, 0);

    want (d.song() == song, "The song is not what it was.");
    tools.pick (was); tools.pick (other, true);
    d.snap = snap;
    juce::ignoreUnused (SNARE, HAT, RIGHT);
  }

  /* The lanes: of a track, of the pedal inside a block of notes, of the gain of a block of sound, and of the master. */
  void Trial::automation() {
    enum { BASS = 3, AIR = 6, PIANO = 8 };
    const bool snap = d.snap, was = view.moves.open();
    const auto song = d.song();
    const double bar = 240 / song.bpm;
    d.snap = true;
    view.zoomRows (48, 0); view.zoom (40, 0.); view.scrollTo (0, 0);
    const int plain = view.rowsTall();
    d.pick ({});
    shell.keyPressed (juce::KeyPress ('a')); d.tick();
    want (view.moves.open() != was && view.rowsTall() > plain + (int) song.tracks.size() * ui::Moves::MORE, "A does not show automation.");
    const auto bass = row (BASS).id, air = row (AIR).id, piano = row (PIANO).id;
    want (view.moves.offer (bass).getNumItems() >= 1, "There is nothing to choose below a track.");
    ui::Curve* lane = nullptr;
    const auto take = [&] (const std::string& owner, const std::string& id) {
      view.moves.add (owner, id); d.tick();
      lane = view.moves.find (owner, id); over = lane;
      want (lane != nullptr, "There is no lane for " + str (id) + ".");
      if (lane) { const int y = lane->getY(); want (y >= 0 && lane->getBottom() <= view.lanes.getHeight(), "The new lane for " + str (id) + " is out of sight."); }
      return lane != nullptr;
    };
    const auto p = [&] (double t, double down_) { return juce::Point<float> ((float) view.at.x (t), (float) (down_ * lane->getHeight())); };
    const auto press = [&] (juce::Point<float> x, int mods = 0) { down (x, mods); up (x, x, mods); };
    const auto pull = [&] (juce::Point<float> a, juce::Point<float> b, int mods = 0) { down (a, mods); move (a, b, mods); up (a, b, mods); };
    const auto points = [&] { const auto x = moving::pointsOf (d.song(), bass, "volume"); return x; };

    if (take (bass, "volume")) {
      press (p (bar, .25)); d.tick();
      press (p (2 * bar, .75)); d.tick();
      want (points().size() == 3 && same (points()[1].first, bar) && points()[1].second.get<double>() > points()[2].second.get<double>(), "Pressing in a lane does not make points.");
      const auto song_ = d.song();
      want (ui::handleOf (shell, bass, "volume").locked(), "A fader can be turned against its automation.");
      once ("Dragging a point", [&] { pull (lane->spot (0, 2), lane->spot (0, 2) + juce::Point<float> ((float) (bar * view.at.pps) + 3, 0)); picture ("Lanes"); }, [&] { return points().size() == 3 && same (points()[2].first, 3 * bar); });
      once ("A point that only goes up", [&] { pull (lane->spot (0, 1), lane->spot (0, 1) + juce::Point<float> (1, -5)); }, [&] { return same (points()[1].first, bar) && points()[1].second.get<double>() > song_.track (bass)->lanes->at (0).at ("points")[1][1].get<double>(); });
      once ("A frame, and the arrows", [&] { pull (p (bar * .5, .02), p (bar * 2.5, .97), SHIFT); want (lane->chosen().size() == 2, "The frame does not pick two points."); lane->keyPressed (juce::KeyPress (juce::KeyPress::rightKey)); }, [&] { return points()[1].first > bar + .01 && points()[2].first > 2 * bar + .01; });
      once ("Copying points", [&] { lane->keyPressed (juce::KeyPress ('a', juce::ModifierKeys (KEY), 0)); lane->keyPressed (juce::KeyPress ('c', juce::ModifierKeys (KEY), 0)); d.seek (4 * bar); lane->keyPressed (juce::KeyPress ('v', juce::ModifierKeys (KEY), 0)); d.seek (0); }, [&] { return points().size() == 6 && same (points()[4].first, 5 * bar, .01); });
      once ("Deleting a point", [&] { down (lane->spot (0, 1)); up (lane->spot (0, 1), lane->spot (0, 1)); lane->keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)); }, [&] { return points().size() == 2; });
      once ("A point at the playhead", [&] { d.seek (bar / 2); lane->keyPressed (juce::KeyPress (juce::KeyPress::returnKey)); d.seek (0); }, [&] { return points().size() == 4 && same (points()[1].first, bar / 2, .01); });
      once ("Deleting a lane", [&] { view.moves.drop (bass, "volume"); }, [&] { return points().empty() && ! view.moves.find (bass, "volume"); });
      lane = view.moves.find (bass, "volume"); over = lane;
    }
    if (take (piano, "ctl.sustain")) {
      const auto k = blocks (PIANO)[0];
      once ("The pedal", [&] { press (p (k.start + bar, .1)); press (p (k.start + 1.5 * bar, .9)); picture ("Pedal"); }, [&] { const auto l = daw::edit::Steering::of (*row (PIANO).clip (k.id)).lists[0]; return l.size() == 2 && l[0].second == 1 && l[1].second == 0; }, 2);
    }
    if ((lane = view.moves.find (air, "block.gain"))) {
      over = lane;
      view.bring (lane->getY(), lane->getHeight());
      const auto k = blocks (AIR)[0];
      const double half = k.start + std::min (k.length / 2, 8.);
      const auto flat = [&] { return juce::Point<float> ((float) view.at.x (half), lane->spot (0, 0).y); };
      once ("The line of a gain lane", [&] { pull (flat(), flat() + juce::Point<float> (0, 8)); picture ("Gain lane"); }, [&] { return blocks (AIR)[0].gain < -2 && blocks (AIR)[0].curve.empty(); });
      once ("A point in a gain lane", [&] { const auto at_ = flat(); press (at_); down (at_); up (at_, at_); event (at_, at_, juce::ModifierKeys::leftButtonModifier, 2, false, &juce::Component::mouseDoubleClick); pull (at_, at_ + juce::Point<float> (1, 9)); }, [&] { return blocks (AIR)[0].curve.size() == 3 && daw::edit::blocks::dbAt (blocks (AIR)[0], half - k.start) < -2; }, 2);
    } else want (false, "There is no lane for the gain of a block.");
    if (take ({}, "volume")) {
      press (p (bar, .8)); d.tick();
      want (moving::pointsOf (d.song(), {}, "volume").size() == 2 && ui::masterOf (shell).locked(), "The master has no automation.");
      picture ("Master lane");
    }
    over = &view.lanes;
    for (int i = 0; i < 12 && ! (d.song() == song) && d.canUndo(); i++) { d.undo(); d.tick(); }
    want (d.song() == song, "The song is not what it was before its automation.");
    view.showMoves (was); d.snap = snap;
    view.zoomRows (66, 0); view.scrollTo (0, 0);
  }

  /* The piano roll, on the block at the beginning of the example's piano. */
  void Trial::notes() {
    auto& roll = *shell.notes();
    auto& r = roll.roll;
    const auto song = d.song();
    const auto& track = *std::ranges::find_if (song.tracks, [] (const auto& t) { return t->name == "Piano"; });
    const auto id = track->clips[0].id;
    const auto all = [&] () -> const Notes& { return *d.song().find (id)->clip->notes; };
    shell.openBlock (id); d.tick();
    if (r.block() != id || ! r.clip()) { wrong = "The piano roll does not show the chosen block."; return; }
    over = &roll.sheet();
    roll.active = true;
    d.snap = true;
    roll.fit();
    const auto had = all();
    const auto first = had[0];
    const double step = r.step (roll.least());
    const auto on = [&] (const Note& n) { const auto b = roll.box (n); return juce::Point<float> (b.getX() + b.getWidth() * .4f, b.getCentreY()); };
    const auto press = [&] (juce::Point<float> p, int mods = 0) { down (p, mods); up (p, p, mods); };
    const auto pull = [&] (juce::Point<float> p, juce::Point<float> by, int mods = 0) { down (p, mods); move (p, p + by, mods); up (p, p + by, mods); };
    const auto tried = [&] (const juce::String& what, const std::function<void()>& act, const std::function<bool()>& is, int steps = 1) {
      if (wrong.isNotEmpty()) return;
      act(); d.tick();
      want (! d.holding(), what + ": something is still held.");
      want (is(), what + " did not do what it should (" + shell.said() + ").");
      for (int i = 0; i < steps; i++) d.undo();
      d.tick();
      want (all() == had, what + ": the notes are not what they were.");
      r.pick ({}); d.tick();
    };
    tried ("Clicking a note", [&] { press (on (first)); picture ("one"); }, [&] { return r.picked() == Roll::Places { 0 }; }, 0);
    tried ("Moving a note", [&] { pull (on (first), { (float) (2 * step * roll.pps), (float) (-3 * roll.key) }); }, [&] { return same (all()[0].t, first.t + 2 * step) && all()[0].note == first.note + 3 && same (all()[0].d, first.d); });
    tried ("Making a note longer", [&] { const auto b = roll.box (first); pull ({ b.getRight() - 2, b.getCentreY() }, { (float) (step * roll.pps), 0 }); }, [&] { return all()[0].d > first.d && same (all()[0].t, first.t); });
    tried ("Framing notes", [&] { const auto b = roll.box (first); const juce::Point<float> p ((float) ui::PianoRoll::KEYS + 1, b.getY() - (float) roll.key * 2); pull (p, juce::Point<float> (b.getRight() + 2, b.getBottom() + 2) - p); }, [&] { return r.isPicked (0) && r.picked().size() < had.size(); }, 0);
    tried ("Drawing a note", [&] { // where nothing is, below all of them
      const int low = std::ranges::min_element (had, {}, &Note::note)->note - 2;
      const juce::Point<float> p (roll.box (first).getX() + 3, roll.box (first).getCentreY() + (float) ((first.note - low) * roll.key));
      press (p); down (p); up (p, p); event (p, p, juce::ModifierKeys::leftButtonModifier, 2, false, &juce::Component::mouseDoubleClick);
      picture ("drawn");
    }, [&] { return all().size() == had.size() + 1 && r.picked().size() == 1; });
    const auto key = [&] (int k, int mods = 0) { shell.keyPressed ({ k, juce::ModifierKeys (mods), 0 }); };
    tried ("Deleting notes", [&] { key ('a', KEY); key (juce::KeyPress::deleteKey); }, [&] { return all().empty(); });
    tried ("Duplicating a note", [&] { press (on (first)); key ('d', KEY); }, [&] { return all().size() == had.size() + 1; });
    tried ("Copying and pasting a note", [&] { press (on (first)); key ('c', KEY); d.seek (r.clip()->start + step); key ('v', KEY); }, [&] { return all().size() == had.size() + 1; });
    tried ("Moving a note with the arrow keys", [&] { press (on (first)); key (juce::KeyPress::upKey); key (juce::KeyPress::rightKey); }, [&] { return all()[0].note == first.note + 1 && same (all()[0].t, first.t + step, 1e-3); }, 2);
    tried ("Letting go with Escape", [&] { const auto p = on (first); down (p); move (p, p + juce::Point<float> (90, 30)); key (juce::KeyPress::escapeKey); move (p, p + juce::Point<float> (120, 30)); up (p, p); }, [&] { return all() == had; }, 0);
    want (d.song() == song, "The song is not what it was after the piano roll.");
    roll.active = false;
  }

  void Trial::mixer() {
    auto& panel = *shell.details();
    auto& console = *shell.mixer();
    auto& routes = shell.routing();
    const auto song = d.song();
    const auto idOf = [&] (const char* name) { for (const auto* list : { &d.song().tracks, &d.song().buses }) for (const auto& t : *list) if (t->name == name) return t->id; return std::string(); };
    const auto pluck = idOf ("Pluck"), wide = idOf ("Wide"), piano = idOf ("Piano"), left = idOf ("Chords, left"), right = idOf ("Chords, right"), room = idOf ("Room");
    using View = ui::Panel::View;
    const auto was = panel.shown();
    const bool mixing = panel.mixing();
    const auto strip = [&] (const std::string& id) -> const Track& { return *d.song().strip (id); };
    const auto find = [&] (const std::string& id, const juce::String& title) { console.follow(); auto* c = console.find (id, title); want (c != nullptr, "The Mixer has no " + title + " on " + str (d.song().stripName (id)) + "."); return c; };
    const auto pull = [&] (juce::Component* c, juce::Point<float> from, juce::Point<float> to) { if (! c) return; over = c; down (from); move (from, to); up (from, to); };
    const auto press = [&] (juce::Component* c, juce::Point<float> p = { 30, 10 }) { if (! c) return; over = c; down (p); up (p, p); };
    const auto key = [&] (int k, int mods = 0) { shell.keyPressed ({ k, juce::ModifierKeys (mods), 0 }); };
    const auto answer = [&] (const char* text) { // without waiting for the click to arrive
      if (auto* s = shell.asked()) for (auto* c : s->getChildren()) if (auto* b = dynamic_cast<juce::Button*> (c); b && b->getButtonText() == text) { b->onClick(); return; }
      want (false, "Nothing asks to " + juce::String (text).toLowerCase() + ".");
    };

    panel.showMixer (true); d.mark (pluck); d.tick();
    picture ("desk");
    once ("A fader", [&] { auto* f = find (pluck, "Volume"); pull (f, { 14, (float) f->getHeight() / 2 }, { 14, (float) f->getHeight() / 2 - 30 }); want (strip (pluck).strip.volume > song.strip (pluck)->strip.volume, "A fader does not follow the mouse."); d.turn ([&] (Song& s) { s.edit (pluck)->strip.volume = song.strip (pluck)->strip.volume; }); }, [] { return true; }, 0);
    once ("The lamp of an effect", [&] { press (find (pluck, "Delay"), { 8, 10 }); }, [&] { return ! strip (pluck).effects[0].on; });
    once ("Dragging an effect to another strip", [&] {
      auto *slot = find (wide, "Phaser"), *to = find (pluck, "Delay");
      if (! slot || ! to) return;
      const auto by = console.getLocalPoint (to, juce::Point<float> (30, 24)) - console.getLocalPoint (slot, juce::Point<float> (30, 10));
      over = slot; const juce::Point<float> p (30, 10);
      down (p); move (p, p + by); picture ("dragging an effect"); up (p, p + by);
    }, [&] { return strip (wide).effects.size() + 1 == song.strip (wide)->effects.size() && strip (pluck).effects.size() == song.strip (pluck)->effects.size() + 1 && strip (pluck).effects[1].type == "phaser"; });
    once ("Letting go of an effect with Escape", [&] { auto* slot = find (wide, "Phaser"); over = slot; const juce::Point<float> p (30, 10); down (p); move (p, p - juce::Point<float> (300, 0)); key (juce::KeyPress::escapeKey); up (p, p); }, [&] { return panel.mixing(); }, 0);
    once ("A bus for several tracks", [&] { d.mark (pluck); d.mark (piano, true); routes.newBus (routes.several()); }, [&] { return d.song().buses.size() == song.buses.size() + 1 && strip (pluck).to == strip (piano).to && ! strip (pluck).to.empty(); });
    once ("An effects bus for several tracks", [&] { d.mark (pluck); d.mark (left, true); routes.newEffectsBus ("delay", routes.several()); }, [&] { return d.song().buses.size() == song.buses.size() + 1 && strip (left).sends.size() == 1 && strip (pluck).sends.size() == 2; });
    once ("Deleting a bus", [&] { routes.removeBus (room); picture ("deleting a bus"); want (shell.asking(), "It does not ask before a bus is deleted."); answer ("Delete"); }, [&] { return ! d.song().strip (room) && strip (pluck).sends.empty(); });
    d.mark (pluck); shell.trackMenu (pluck); picture ("the menu of a track"); juce::PopupMenu::dismissAllActiveMenus();
    once ("Dragging a strip to another place", [&] {
      auto *a = find (pluck, {}), *b = find (piano, {});
      if (! a || ! b) return;
      const auto ids = peersOf (d.song(), pluck);
      over = a; const float x0 = (float) a->getX(); const juce::Point<float> p (30, 8), by ((float) (b->getX() - a->getX()), 0);
      down (p);
      for (int i = 1; i <= 6; i++) event (a->getLocalPoint (a->getParentComponent(), p + (by * ((float) i / 6)) + juce::Point<float> (x0, (float) a->getY())), p, juce::ModifierKeys::leftButtonModifier, 1, true, &juce::Component::mouseDrag);
      picture ("dragging a strip");
      up (p, p + juce::Point<float> (1, 0));
      want (peersOf (d.song(), pluck) != ids, "The strip stays where it was.");
    }, [&] { const auto now = peersOf (d.song(), pluck); return std::ranges::find (now, pluck) != now.end() && now.size() == song.tracks.size() && shell.said().startsWith ("Moved"); });
    once ("Moving a bus by the keyboard", [&] { routes.newBus ({}); const auto id = d.track(); want (strip (id).color >= 0, "A new bus has no color."); routes.newBus ({}); const auto ids = peersOf (d.song(), id); d.tick(); auto* c = find (id, {}); if (! c) return; c->keyPressed ({ juce::KeyPress::leftKey, juce::ModifierKeys (ALT), 0 }); want (peersOf (d.song(), id) != ids, "The bus stays where it was."); }, [] { return true; }, 3);

    // every setting of every effect
    for (const auto& [type, name] : effectKinds()) once (str (name), [&, type_ = type, name_ = name] {
      std::string id;
      d.change ([&] (Song& s) { s.edit (pluck)->effects.clear(); id = addEffect (s, pluck, type_); });
      const auto* e = effectOf (d.song(), pluck, id);
      if (! e) return;
      const auto data = *e->data;
      routes.open (pluck, id); d.tick();
      auto& now = *shell.effects();
      auto all = fieldsOf (type_, data);
      if (const auto* p = now.picture()) std::erase_if (all, [&] (const Field& f) { return ! p->shows (f); }); // the picture has those, or another band of it
      want (! all.empty(), "There is nothing to set.");
      for (const auto& f : all) {
        const auto* c = now.settings.find (f.id);
        want (c && c->getWidth() > 0 && now.settings.getLocalBounds().contains (c->getBoundsInParent()), str (name_) + " has no place for " + str (f.label) + ".");
      }
      picture (str (name_).toLowerCase());
      for (const auto& f : all) if (f.options.empty()) { // a knob is one step together with the adding, once it is turned back
        auto* c = now.settings.find (f.id);
        const auto before = valueOf (type_, *effectOf (d.song(), pluck, id)->data, f.id);
        const juce::Point<float> p ((float) c->getWidth() / 2, 20);
        pull (c, p, p + juce::Point<float> (0, f.dial.position (before.is_number() ? before.get<double>() : 0) > .5 ? 60.f : -60.f));
        want (! (valueOf (type_, *effectOf (d.song(), pluck, id)->data, f.id) == before), str (f.label) + " of " + str (name_) + " cannot be turned.");
        break;
      }
    }, [&] { return strip (pluck).effects.size() == 1; }, 2);
    routes.open ({}); d.tick(); picture ("effects of the master");
    want (shell.effects()->isVisible() && panel.ofMaster(), "The effects of the master are not there.");
    tabs (pluck);
    pictures (pluck);
    synths (pluck);

    // every kind of sound
    shell.sound()->look (ui::SynthView::Look::knobs);
    for (const auto* type : KINDS) once (str (kindName (type)), [&] {
      d.change ([&] (Step& s) { s.sounds.push_back (pluck); }, [&] (Song& s) { setKind (*s.edit (pluck), type); s.edit (pluck)->name = "Tried"; });
      d.mark (pluck); if (std::string_view (type) == "drums") d.show (drumStrips (strip (pluck))[0]); // its first drum has the settings
      panel.show (View::sound); d.tick();
      auto& now = *shell.sound();
      const auto params = [&] { const auto& s = *strip (pluck).source (type); return s.dump(); };
      const auto fields = [&] { const auto& s = *strip (pluck).source (type); return std::string_view (type) == "midi" ? settingsOf (type, s["parts"][0]["params"]) : std::string_view (type) == "drums" ? drumFields (s["pads"][0]) : settingsOf (type, s["params"]); }();
      for (const auto& f : fields) { const auto* c = now.settings.find (f.id); want (c && c->getWidth() > 0, str (type) + " has no place for " + str (f.label) + "."); }
      picture ("sound, " + str (kindName (type)).toLowerCase());
      auto before = params();
      const auto list = libraryOf (type, *strip (pluck).source (type));
      want (list.size() > 2, "There is nothing to choose from.");
      now.pick (list[2]); d.tick();
      want (params() != before, "Choosing an instrument changes nothing."); before = params();
      if (auto* c = now.settings.find (fields.back().id)) { const juce::Point<float> p ((float) c->getWidth() / 2, 20); pull (c, p, p + juce::Point<float> (0, 50)); pull (c, p, p - juce::Point<float> (0, 25)); }
      want (params() != before, str (fields.back().label) + " of " + str (type) + " cannot be turned.");
    }, [&] { return strip (pluck).type == type; });
    once ("The sample of an audio track", [&] {
      d.change ([&] (Step& s) { s.sounds.push_back (pluck); }, [&] (Song& s) { auto& t = *s.edit (pluck); setKind (t, "audio"); t.name = "Tried"; for (const auto& k : s.track (left)->clips) if (! k.fileId.empty()) { setSample (t, {}, k.fileId, "Chords"); break; } });
      d.turn ([&] (Song& s) { for (auto& [type, x] : s.edit (pluck)->sources) if (type == "audio") { setSetting (type, x.edit()["params"], "start", .2); setSetting (type, x.edit()["params"], "end", .7); } });
      d.mark (pluck); panel.show (View::sound); d.tick(); picture ("the sample of a track");
    }, [&] { return strip (pluck).source ("audio")->value ("fileId", std::string()) != ""; });
    d.show (room); panel.show (View::sound); d.tick(); picture ("a bus");

    // several tracks as one
    once ("Consolidating", [&] { d.mark (piano); shell.duplicate(); const auto two = d.track(); d.mark (piano); d.mark (two, true); d.tick(); picture ("two tracks marked"); shell.consolidate(); if (shell.asked()) { picture ("consolidating"); answer ("Consolidate"); } }, [&] { return d.song().tracks.size() == song.tracks.size() && ! d.song().strip (piano) && strip (d.track()).type == "midi" && ! strip (d.track()).clips.empty(); }, 2);
    once ("Joining as left and right", [&] {
      d.change ([&] (Song& s) { s.edit (left)->clips = s.track (right)->clips; for (auto& k : s.edit (left)->clips) k.id = newId(); });
      d.mark (left); d.mark (right, true); d.tick(); shell.joinSides(); picture ("joining two tracks"); answer ("Join");
    }, [&] { return d.song().tracks.size() == song.tracks.size() - 1 && ! d.song().strip (left) && ! d.song().strip (right) && strip (d.track()).name == "Chords"; }, 2);
    want (d.song() == song, "The song is not what it was after the Mixer.");
    if (mixing) panel.showMixer (true); else panel.show (was);
    d.mark (piano); d.tick();
  }

  /* Play with a drum machine: its steps, its patterns, and its drums one by one, wherever they stand. */
  void Trial::drums() {
    namespace dr = daw::edit::drums;
    using Main = ui::Host::Main;
    using View = ui::Panel::View;
    auto& stage = shell.stage()->drums;
    auto& beat = shell.beat();
    auto& panel = *shell.details();
    auto& console = *shell.mixer();
    const auto song = d.song();
    const auto had = d.track();
    const auto was = panel.shown();
    const bool mixing = panel.mixing();
    const auto key = [&] (int k, juce::juce_wchar c = 0) { shell.keyPressed ({ k, juce::ModifierKeys(), c }); };
    const auto press = [&] (juce::Component& c, juce::Point<float> p, int mods = 0) { over = &c; down (p, mods); up (p, p, mods); };
    const auto button = [&] (juce::Component& in, const char* text) { bool found = false; std::function<void (juce::Component&)> look = [&] (juce::Component& c) { for (auto* x : c.getChildren()) { if (auto* b = dynamic_cast<juce::Button*> (x); b && ! found && x->isVisible() && b->isEnabled() && (b->getButtonText() == text || b->getTitle() == text)) { found = true; b->onClick(); return; } look (*x); } }; look (in); want (found, "There is no button " + juce::String (text) + "."); };
    const auto answer = [&] (const char* text) { if (auto* s = shell.asked()) button (*s, text); else want (false, "Nothing asks to " + juce::String (text).toLowerCase() + "."); };
    const auto cell = [&] (int row, int col) { return stage.grid().getLocalArea (&stage, stage.spotOf (row, col)).toFloat().getCentre(); };
    const auto hit = [&] (int row, int col, int mods = 0) { press (stage.grid(), cell (row, col), mods); d.tick(); };
    const auto sweep = [&] (int row, int a, int b) { over = &stage.grid(); const auto p = cell (row, a), q = cell (row, b); down (p); move (p, q); up (p, q); d.tick(); };

    shell.main (Main::play); d.tick(); picture ("of the example");
    d.change ([&] (Song& s) { std::erase_if (s.tracks, [] (const auto& t) { return t->type == "drums"; }); }); d.tick(); picture ("none yet");
    button (stage, "Add drums"); d.tick();
    const auto* group = beat.group();
    want (group && unfolded (*group) && d.strip() == group->id, "Add drums does not add any.");
    if (wrong.isNotEmpty()) return;
    const auto id = group->id;
    const auto track = [&] () -> const Track& { return *d.song().track (id); };
    const auto pads = [&] () -> const daw::Json& { return track().drums(); };
    const auto note = [&] (int row) { return pads()[(size_t) row]["note"].get<int>(); };
    const auto at = [&] (const Clip& k, int row, int step) { return dr::stepsOf (d.song(), track(), k, beat.grid).at (note (row), step); };
    const auto clips = [&] { auto out = track().clips; std::ranges::stable_sort (out, {}, &Clip::start); return out; };
    d.seek (0); d.tick();
    once ("The first hit", [&] { want (track().clips.empty() && beat.draft(), "There is a block too early."); hit (0, 0); }, [&] { const auto all = clips(); return all.size() == 1 && at (all[0], 0, 0).size() == 1 && ! beat.draft(); });

    // two blocks with one pattern, one with another, and a gap after them
    const double bar = 4 * d.song().beat();
    d.change ([&] (Song& s) {
      for (int i = 0; i < 3; i++) {
        auto k = dr::fresh (s, *s.track (id), 2 * i * bar); k.length = 2 * bar;
        dr::Steps x (k, s.beat(), 4, 0);
        for (int n = 0; n < 32; n += i == 2 ? 8 : 4) x.put (note (0), n, true);
        for (int n = 4; n < 32; n += 8) x.put (note (1), n, true, 110);
        for (int n = 0; n < 32; n += 2) x.put (note (2), n, true, n % 4 ? 60 : 90);
        x.roll (note (2), 30, 31, 3, dr::Shape::up, 110);
        s.edit (id)->clips.push_back (x.clip);
      }
    });
    d.tick(); beat.go (id, clips()[0].id); stage.sync(); picture ("steps");
    want (beat.letter() == "A" && beat.alike() == 2 && beat.patterns().size() == 3 && beat.patterns()[2].letter == "B", "The patterns have the wrong letters.");
    once ("A step", [&] { hit (3, 2); }, [&] { return at (clips()[0], 3, 2) == std::vector<double> { 100 } && at (clips()[1], 3, 2).size() == 1 && at (clips()[2], 3, 2).empty(); });
    once ("Taking a step away", [&] { hit (0, 4); }, [&] { return at (clips()[0], 0, 4).empty() && at (clips()[1], 0, 4).empty(); });
    once ("Only this block", [&] { beat.alone = true; hit (3, 2); beat.alone = false; }, [&] { return at (clips()[0], 3, 2).size() == 1 && at (clips()[1], 3, 2).empty(); });
    once ("Painting steps", [&] { sweep (4, 1, 6); }, [&] { for (int i = 1; i <= 6; i++) if (at (clips()[0], 4, i).size() != 1) return false; return at (clips()[0], 4, 7).empty(); });
    once ("Wiping steps", [&] { sweep (2, 0, 7); }, [&] { for (int i = 0; i < 8; i++) if (! at (clips()[0], 2, i).empty()) return false; return at (clips()[0], 2, 8).size() == 1; });
    once ("How hard a step is", [&] { over = &stage.grid(); const auto p = cell (1, 4), q = p + juce::Point<float> (1, 50); down (p); move (p, q); picture ("velocity"); up (p, q); }, [&] { return at (clips()[0], 1, 4) == std::vector<double> { 50 }; });
    once ("A roll that gets louder", [&] { beat.brush = 4; beat.swell = dr::Shape::up; sweep (3, 8, 11); beat.brush = 0; beat.swell = dr::Shape::even; picture ("rolls"); }, [&] { const auto a = at (clips()[0], 3, 8), b = at (clips()[0], 3, 11); return a.size() == 4 && b.size() == 4 && a[0] < 50 && b[3] == 100; });
    once ("A roll by a key", [&] { stage.grid().mouseMove ({ juce::Desktop::getInstance().getMainMouseSource(), cell (0, 8), {}, 0, 0, 0, 0, 0, &stage.grid(), &stage.grid(), juce::Time::getCurrentTime(), cell (0, 8), juce::Time::getCurrentTime(), 0, false }); key ('3', '3'); }, [&] { return at (clips()[0], 0, 8).size() == 3; });
    once ("Letting go of steps with Escape", [&] { over = &stage.grid(); const auto p = cell (4, 1), q = cell (4, 6); down (p); move (p, q); key (juce::KeyPress::escapeKey); move (p, q); up (p, q); }, [&] { return true; }, 0);
    once ("Swing", [&] { d.begin ([&] (Step& s) { s.sounds.push_back (id); }); d.keep ([&] (Song& s) { dr::setSwing (s, id, .6); }); d.end(); }, [&] { return dr::swingOf (track()) == .6 && at (clips()[0], 2, 30).size() == 3; });
    once ("Twice as long", [&] { beat.go (id, clips()[2].id); stage.sync(); button (stage, "Double"); }, [&] { return same (clips()[2].length, 4 * bar) && at (clips()[2], 0, 32).size() == 1; });
    once ("Clearing a pattern", [&] { beat.go (id, clips()[2].id); stage.sync(); button (stage, "Clear"); }, [&] { return clips()[2].notes->empty() && ! clips()[0].notes->empty(); });
    once ("A new pattern", [&] { button (stage, "New pattern"); }, [&] { return clips().size() == 4 && same (clips()[3].start, 6 * bar) && beat.block()->id == clips()[3].id; });
    beat.grid = 2; // so that four bars fit into any window
    once ("A step between blocks", [&] {
      d.change ([&] (Song& s) { s.edit (id)->clips.back().start += 2 * bar; }); // which leaves two bars free
      beat.go (id, clips()[1].id); stage.sync();
      if (const auto& all = stage.shown().part; std::ranges::find (all, -1) == all.end()) { beat.go (id, clips()[2].id); stage.sync(); }
      const auto free = std::ranges::find (stage.shown().part, -1) - stage.shown().part.begin();
      const bool some = free < stage.shown().columns;
      want (some, "No free bars are on show."); picture ("between blocks");
      if (some) hit (3, (int) free + 4);
    }, [&] { const auto all = clips(); return all.size() == 4 && same (all[2].start, 4 * bar) && at (all[2], 3, 4).size() == 1 && beat.block()->id == all[2].id; }, 2);
    beat.grid = 4;
    if (wrong.isNotEmpty()) return;
    beat.go (id, clips()[0].id); stage.sync();

    // the song goes on, and the steps with it
    if (shell.audio.devices.getCurrentAudioDevice()) {
      const bool along = stage.chase();
      stage.chase (true); d.seek (clips()[2].start + .01); d.playPause();
      bool went = false;
      for (int i = 0; i < 200 && ! went; i++) { juce::Thread::sleep (20); d.tick(); shell.follow(); went = d.player.playing() && beat.block()->id == clips()[2].id; }
      picture ("following");
      want (went, "The steps do not follow the song.");
      if (d.player.playing()) d.playPause();
      stage.chase (along); d.seek (0);
    }

    // drums
    if (wrong.isNotEmpty()) return;
    const auto many = pads().size();
    const auto first = pads()[0]["id"].get<std::string>();
    const auto strip = [&] (int row) { return id + "/" + pads()[(size_t) row]["id"].get<std::string>(); };
    d.show (strip (1)); key (juce::KeyPress::downKey); want (d.strip() == strip (2), "The arrow keys do not choose another drum.");
    once ("Another drum", [&] { button (stage, "Add a drum"); }, [&] { return pads().size() == many + 1; });
    once ("Duplicating a drum", [&] { beat.twin (strip (1)); }, [&] { return at (clips()[0], 2, 4).size() == 1 && d.strip() == strip (2); });
    once ("Deleting a drum", [&] { beat.remove (strip (2)); picture ("deleting one"); answer ("Delete"); }, [&] { return at (clips()[0], 2, 2).empty(); });
    once ("Dragging a drum to another place", [&] { over = stage.head (0); const juce::Point<float> p (14, 14), q (14, 14 + 3 * 28); down (p); move (p, q); picture ("dragging one"); up (p, q); }, [&] { return pads()[0]["id"] != first && pads().size() == many && (pads()[2]["id"] == first || pads()[3]["id"] == first); });
    d.turn ([&] (Song& s) { turnStrip (s, strip (1), [] (daw::Strip& x) { x.mute = true; }); }); picture ("one is quiet"); d.turn ([&] (Song& s) { turnStrip (s, strip (1), [] (daw::Strip& x) { x.mute = false; }); });

    // kits
    const auto two = dr::kits()[1];
    once ("Another kit", [&] { beat.useKit (two); }, [&] { return beat.kit() == str (two); });
    beat.keepKit(); picture ("saving a kit"); answer ("Save"); d.tick();
    want (beat.ownKit() && beat.kits.names().size() == 1, "The kit was not saved.");
    once ("A kit of one's own", [&] { d.change ([&] (Song& s) { dr::loadKit (s, id, two); }); beat.useKit (beat.kits.names()[0]); }, [&] { return beat.ownKit(); }, 2);
    beat.forgetKit (beat.kits.names().empty() ? std::string() : beat.kits.names()[0]); answer ("Delete"); d.tick();
    want (beat.kits.names().empty(), "The kit was not deleted.");

    // one by one in the panel, the Mixer and Arrange
    panel.show (View::sound); d.show (id); d.tick(); picture ("all in the panel");
    d.show (strip (0)); d.tick(); picture ("one in the panel");
    beat.menu (strip (0), {}, stage); picture ("the menu of one"); juce::PopupMenu::dismissAllActiveMenus();
    once ("An effect on one drum", [&] { d.change ([&] (Song& s) { addEffect (s, strip (1), "compressor"); }); shell.routing().open (strip (1)); d.tick(); picture ("an effect on one"); }, [&] { return d.at (strip (1))->effects.size() == 1; });
    d.pick ({ clips()[0].id }); d.show (strip (2)); panel.show (View::notes); d.tick(); picture ("one in the piano roll");
    once ("A bus for one drum", [&] { shell.main (Main::arrange); panel.showMixer (true); beat.newBus (strip (1)); d.tick(); console.reveal (strip (0)); console.follow(); picture ("in the Mixer"); }, [&] { return d.song().buses.size() == song.buses.size() + 1 && d.at (strip (1))->to == d.song().buses.front()->id; });
    if (wrong.isNotEmpty()) return;
    console.follow(); auto* f = console.find (strip (1), "Volume"); want (f != nullptr, "The Mixer has no strip for a drum."); if (f) { over = f; const juce::Point<float> p (14, (float) f->getHeight() / 2), q = p - juce::Point<float> (0, 30); down (p); move (p, q); up (p, q); d.tick(); want (d.at (strip (1))->strip.volume > 0, "The fader of a drum does not follow the mouse."); d.turn ([&] (Song& s) { turnStrip (s, strip (1), [] (daw::Strip& x) { x.volume = 0; }); }); }
    view.zoomRows (48, 0); d.tick(); view.scrollTo (0, view.yOf ((int) d.song().tracks.size() - 1)); d.tick(); picture ("in Arrange");
    shell.routing().fold (id); d.tick(); picture ("folded"); want (! unfolded (track()), "The drums do not fold.");

    shell.main (Main::arrange);
    for (int i = 0; i < 60 && ! (plain (d.song()) == plain (song)); i++) d.undo();
    d.tick();
    want (plain (d.song()) == plain (song), "The song is not what it was before the drums.");
    if (mixing) panel.showMixer (true); else panel.show (was);
    d.mark (had); d.show (had); d.tick();
    over = &view.lanes;
  }

  /* The tabs of the effects, the page of new ones, and what the whole panel can do. */
  void Trial::tabs (const std::string& id) {
    auto& panel = *shell.details();
    auto& routes = shell.routing();
    const auto chain = [&] { std::string out; for (const auto& e : chainOf (d.song(), id)) out += e.type + " "; return out; };
    const auto tab = [&] (size_t i) { return panel.find (chainOf (d.song(), id)[i].id); };
    const auto press = [&] (juce::Component* c, juce::Point<float> p) { over = c; down (p); up (p, p); };
    const auto key = [&] (int k) { shell.keyPressed ({ k, juce::ModifierKeys(), 0 }); };
    const auto fill = [&] (std::initializer_list<const char*> types) { d.change ([&] (Song& s) { s.edit (id)->effects.clear(); for (const auto* t : types) s.edit (id)->effects.push_back (*effectOf (s, id, addEffect (s, id, t))); auto& all = s.edit (id)->effects; std::vector<Fx> one; for (const auto& e : all) if (std::ranges::find (one, e.id, &Fx::id) == one.end()) one.push_back (e); all = one; }); };
    d.mark (id); routes.open (id); d.tick();
    once ("The tabs of effects", [&] {
      fill ({ "eq", "compressor", "phaser", "delay" }); routes.open (id, chainOf (d.song(), id)[0].id);
      d.tick(); picture ("four tabs");
      const auto had = chain();
      press (tab (1), { 60, 12 }); d.tick(); want (shell.effects()->shown() == chainOf (d.song(), id)[1].id, "A click does not open an effect.");
      auto* c = tab (0);
      const float x0 = (float) c->getX(), far = (float) tab (2)->getX() - x0 + 20;
      over = c; down ({ 60, 12 });
      for (int i = 1; i <= 6; i++) event (c->getLocalPoint (c->getParentComponent(), juce::Point<float> (x0 + 60 + far * (float) i / 6, 12)), { 60, 12 }, juce::ModifierKeys::leftButtonModifier, 1, true, &juce::Component::mouseDrag);
      picture ("dragging a tab");
      up ({ 60, 12 }, { 61, 12 });
      want (chain() != had, "A tab does not go to another place.");
    }, [&] { return chainOf (d.song(), id)[2].type == "eq" && shell.effects()->shown() == chainOf (d.song(), id)[2].id; }, 2);
    once ("The lamp of a tab", [&] { fill ({ "eq", "compressor" }); d.tick(); press (tab (1), { 14, 12 }); }, [&] { return ! chainOf (d.song(), id)[1].on; }, 2);
    once ("A chain that does not fit in", [&] { fill ({ "eq", "graphic", "gain", "compressor", "multiband", "saturation", "distortion", "phaser", "flanger", "chorus", "rotary", "ring", "delay", "reverb", "space", "width", "phase" }); routes.open (id, chainOf (d.song(), id)[9].id); picture ("many tabs"); },
          [&] { const auto* c = tab (9); const auto* v = c->findParentComponentOfClass<juce::Viewport>(); return v->getViewArea().contains (c->getBounds()); });
    once ("Choosing a new effect", [&] {
      fill ({}); d.tick(); picture ("no effects");
      fill ({ "eq" }); d.tick(); press (panel.find ({}), { 17, 12 }); want (shell.effects()->shown().empty(), "+ does not offer effects."); picture ("new effect");
      routes.add (id, "delay");
    }, [&] { return chain() == "eq delay " && shell.effects()->shown() == chainOf (d.song(), id)[1].id; }, 3);
    once ("A preset from the list", [&] { fill ({ "delay" }); routes.open (id); d.tick(); shell.effects()->presets.pick (presetsOf ("delay")[3]); d.tick(); picture ("a preset"); }, [&] { return chainOf (d.song(), id)[0].data->value ("preset", "") == presetsOf ("delay")[3].name; }, 2);
    once ("After an effect is deleted", [&] { fill ({ "eq", "compressor", "phaser" }); const auto all = chainOf (d.song(), id); routes.open (id, all[1].id); d.tick(); routes.remove (id, all[1].id); d.tick(); want (shell.effects()->shown() == all[2].id, "The next effect does not open."); routes.remove (id, all[2].id); d.tick(); want (shell.effects()->shown() == all[0].id, "The one before does not open."); }, [&] { return true; }, 3);

    const int had = view.getHeight();
    panel.hide (true); shell.say ("A line while the panel is away"); picture ("the panel is away");
    want (panel.hidden() && view.getHeight() > had + 150 && ! shell.keybed()->isVisible(), "The panel does not go away.");
    key ('X'); want (panel.mixing() && shell.keybed()->isVisible(), "X does not bring the Mixer back.");
    panel.hide (true); routes.open (id); want (! panel.hidden() && shell.effects()->isVisible(), "An effect does not bring the panel back.");
    routes.open ({}); d.tick(); want (panel.ofMaster(), "The master has no tabs."); d.mark (row (0).id); d.tick(); want (! panel.ofMaster(), "Selecting a track leaves the tabs of the master there.");
    for (const int n : { 75, 150, 100 }) { shell.zoom (n); d.tick(); if (n != 100) picture ("interface size " + juce::String (n)); }
    shell.say ({});
  }

  /* The pictures of the two synths, their patch bay and their modules. */
  void Trial::synths (const std::string& id) {
    using Look = ui::SynthView::Look;
    auto& now = *shell.sound();
    const auto of = [&] (const char* type) -> const daw::Json& { static const daw::Json none = daw::Json::object(); const auto* t = d.song().strip (id); const auto* s = t ? t->source (type) : nullptr; return s && s->contains ("params") ? (*s)["params"] : none; };
    const auto pull = [&] (juce::Component* c, juce::Point<float> a, juce::Point<float> b) { if (! c) { want (false, "A picture is not there."); return; } over = c; down (a); move (a, b); up (a, b); d.tick(); };
    const auto point = [&] (const char* plot, const juce::String& name, float dx, float dy) {
      auto* p = now.synth() ? now.synth()->find (plot) : nullptr; auto* n = p ? p->node (name) : nullptr;
      if (! n || ! n->isVisible()) { want (false, name + " is not there."); return; }
      dx *= std::max (1.f, (float) p->getWidth() / 600); dy *= std::max (1.f, (float) p->getHeight() / 250); // a larger picture takes a longer way for the same change
      over = n; const auto a = n->getBounds().toFloat().getCentre();
      const auto at = [&] (juce::Point<float> q) { return n->getLocalPoint (p, q); };
      event (at (a), at (a), juce::ModifierKeys::leftButtonModifier, 1, false, &juce::Component::mouseDown);
      for (int i = 1; i <= 6; i++) event (at (a + juce::Point<float> (dx, dy) * ((float) i / 6)), at (a), juce::ModifierKeys::leftButtonModifier, 1, true, &juce::Component::mouseDrag);
      event (at (a + juce::Point<float> (dx, dy)), at (a), juce::ModifierKeys::leftButtonModifier, 1, true, &juce::Component::mouseUp);
      d.tick();
    };
    const auto cable = [&] (const char* from, const char* to) { auto* b = now.synth() ? now.synth()->bay() : nullptr; if (b) pull (b, b->socket (true, from), b->socket (false, to)); else want (false, "There is no patch bay."); };
    const auto open = [&] (const char* type, const char* preset) {
      d.change ([&] (Step& s) { s.sounds.push_back (id); }, [&] (Song& s) { setKind (*s.edit (id), type); s.edit (id)->name = "Tried"; });
      d.mark (id); shell.details()->show (ui::Panel::View::sound); d.tick();
      for (const auto& p : libraryOf (type, *d.song().strip (id)->source (type))) if (p.name == preset) now.pick (p);
      d.tick();
    };
    const auto is = [&] (const char* type, const char* field) { const auto v = settingOf (type, of (type), field); return v.is_number() ? v.get<double>() : 0; };
    once ("The pictures of the Subtractive synth", [&] {
      now.look (Look::graph); open ("synth", "Acid line");
      const double cut = is ("synth", "cutoff"), q = is ("synth", "resonance"), env = is ("synth", "fAmount"), a = is ("synth", "attack"), r = is ("synth", "fRelease"), s = is ("synth", "sustain");
      point ("Waves and filter", "Filter", 60, 15); want (is ("synth", "cutoff") > cut * 1.3 && is ("synth", "resonance") < q - 1, "The filter does not follow its point.");
      point ("Waves and filter", "Envelope on the filter", -40, 0); want (is ("synth", "fAmount") < env, "The envelope on the filter does not move.");
      point ("Volume envelope", "Volume envelope, attack", 20, 0); want (is ("synth", "attack") > a * 1.2, "The attack does not move.");
      point ("Volume envelope", "Volume envelope, decay and sustain", 0, -15); want (is ("synth", "sustain") > s + .05, "The sustain does not move.");
      point ("Envelope 2", "Envelope 2, release", 15, 0); want (is ("synth", "fRelease") > r, "The release does not move.");
      picture ("the pictures of a synth");
      now.look (Look::knobs); want (! now.synth() && now.settings.isVisible(), "Knobs do not show the knobs.");
    }, [&] { return true; });
    once ("The patch bay", [&] {
      now.look (Look::routing); open ("synth", "Acid line"); picture ("the patch bay without cables");
      cable ("lfo2", "pan"); cable ("velocity", "cutoff");
      auto all = patch::cables (of ("synth")); want (all.size() == 2 && all[0].from == "lfo2" && all[0].to == "pan", "Pulling a cable does not plug it in.");
      point ("Patch bay", "Cable from LFO 2 to Pan", 0, -48); all = patch::cables (of ("synth")); want (all.size() == 2 && same (all[0].amount, .8, .03), "A bead does not turn the amount.");
      auto* b = now.synth()->bay(); // back from below as well
      if (b) pull (b, b->socket (false, "noise"), b->socket (true, "key"));
      want (patch::cables (of ("synth")).size() == 3, "A cable cannot be pulled from below.");
      picture ("the patch bay");
      cable ("lfo2", "pan"); want (patch::cables (of ("synth")).size() == 3, "The same cable is there twice.");
    }, [&] { return true; });
    once ("Modules", [&] {
      now.look (Look::modules); open ("synth", "Acid line"); picture ("no modules");
      for (const auto k : { patch::Kind::steps, patch::Kind::melody, patch::Kind::knob }) d.turn ([&] (Song& s) { for (auto& [type, x] : s.edit (id)->sources) if (type == "synth") patch::add (x.edit()["params"], k); });
      d.tick(); picture ("modules");
      auto* p = now.synth() ? now.synth()->find ("Steps 1") : nullptr;
      const auto before = of ("synth").value ("m1Steps", std::string());
      if (p) pull (p, { 5, 10 }, { (float) p->getWidth() - 5, (float) p->getHeight() - 10 });
      const auto v = patch::levels (of ("synth").value ("m1Steps", std::string())); want (before != of ("synth").value ("m1Steps", std::string()) && v.size() == 8 && v[0] > .8 && v[7] < -.8 && v[3] > v[4], "Drawing across the steps does not set them.");
      p = now.synth() ? now.synth()->find ("Steps 2") : nullptr; if (p) p->keyPressed ({ juce::KeyPress::upKey, juce::ModifierKeys(), 0 });
      want (same (patch::levels (of ("synth").value ("m2Steps", std::string()))[0], 1 / 24., 1e-3), "An arrow key does not move a step by a semitone.");
    }, [&] { return true; });
    once ("Harmonics", [&] {
      now.look (Look::graph); open ("additive", "Slow morph");
      auto* p = now.synth() ? now.synth()->find ("Harmonics") : nullptr;
      const auto had = of ("additive").value ("toneA", std::string()); const double m = is ("additive", "morph");
      if (p) pull (p, { (float) p->getWidth() * .3f, 40 }, { (float) p->getWidth() * .6f, 60 });
      want (of ("additive").value ("toneA", std::string()) != had, "Drawing does not change the harmonics.");
      point ("Harmonics", "Morph", 50, 0); want (is ("additive", "morph") > m + .05, "Morph does not move.");
      picture ("harmonics");
      now.look (Look::routing); d.tick(); picture ("the patch bay of the Additive synth");
    }, [&] { return true; });
    once ("The pictures of the String Model", [&] {
      now.look (Look::graph); open ("strings", "Steel-string guitar");
      const auto v = [&] (const char* f) { return is ("strings", f); };
      const double at = v ("position"), force = v ("force"), ring = v ("ring"), stiff = v ("stiff"), large = v ("bodySize"), much = v ("bodyMix");
      point ("The string", "Where and how hard it is played", -40, -12); want (v ("position") > at + .03 && v ("force") > force + .05, "The pick does not follow its point.");
      point ("How long each harmonic rings", "Ring", 0, 20); want (v ("ring") < ring * .8, "Ring does not move.");
      point ("How long each harmonic rings", "Damping and stiffness", 20, 0); want (v ("stiff") > stiff + .02, "Stiffness does not move.");
      point ("Body", "Body size and amount", -40, 25); want (v ("bodySize") > large * 1.1 && v ("bodyMix") < much - .05, "The body does not move.");
      auto* own = now.synth() ? now.synth()->own() : nullptr;
      want (own && own->find ("mute") && own->find ("strum") && ! own->find ("vibDepth"), "A guitar has other knobs than it should.");
      picture ("the pictures of a guitar");
      open ("strings", "Cello"); own = now.synth() ? now.synth()->own() : nullptr;
      want (own && own->find ("vibDepth") && ! own->find ("mute"), "A cello has other knobs than it should.");
      if (own) if (auto* k = own->find ("vibDepth")) { const double had = v ("vibDepth"); const juce::Point<float> p ((float) k->getWidth() / 2, 18); pull (k, p, p - juce::Point<float> (0, 30)); want (v ("vibDepth") > had, "A knob of the cello does not turn."); }
      d.turn ([&] (Song& s) { for (auto& [type, x] : s.edit (id)->sources) if (type == "strings") setSetting ("strings", x.edit()["params"], "listen", "pickup"); }); d.tick();
      const double heard = v ("pickup"); point ("The string", "Pickup", -30, 0); want (v ("pickup") > heard, "The pickup does not move.");
      picture ("the pictures of a cello");
      now.look (Look::routing); d.tick(); picture ("the patch bay of the String Model");
    }, [&] { return true; });
    once ("The pictures of the Sampler", [&] {
      now.look (Look::graph); open ("sampler", "Concert grand");
      const auto v = [&] (const char* f) { return is ("sampler", f); };
      const auto kit = [&] { const auto x = settingOf ("sampler", of ("sampler"), "instrument"); return x.is_string() ? x.get<std::string>() : std::string(); };
      const auto called = [&] { return presetName ("sampler", *d.song().strip (id)->source ("sampler")); };
      auto* kits = now.synth() ? now.synth()->kits() : nullptr;
      if (! kits) { want (false, "There are no instruments of the Sampler."); return; }
      kits->choose ("wurlitzer"); d.tick(); want (kit() == "wurlitzer" && called() == "Stage Wurlitzer", "Another instrument does not bring its first preset.");
      const double touch = v ("touch"), start = v ("start"), endless = v ("endless");
      point ("Keys and layers", "Touch", 0, -20); want (v ("touch") > touch + .1, "Touch does not move.");
      point ("A note", "Start", 25, 0); want (v ("start") > start + .05, "The start does not move.");
      point ("A note", "Endless", 0, -20); want (v ("endless") > endless + .1, "Endless does not move.");
      const double had = v ("start");
      kits->choose ("lofi"); d.tick(); want (kit() == "lofi" && called().empty() && v ("start") == had, "Another instrument changes what somebody set.");
      auto* map = now.synth()->find ("Keys and layers");
      if (map) { over = map; const juce::Point<float> p ((float) map->getWidth() * (39.5f / 88), (float) map->getHeight() * .4f); down (p); want (shell.touch().down() == std::set<int> { 60 }, "A press does not play the key."); up (p, p); want (shell.touch().down().empty(), "The key stays down."); }
      const auto* note = now.synth()->find ("A note"); if (note) { const auto* n = note->node ("Endless"); want (n && ! n->isVisible(), "A recording without a loop cannot be endless."); }
      picture ("the pictures of the Sampler");
      now.look (Look::routing); d.tick(); picture ("the patch bay of the Sampler");
      const auto all = daw::inst::Recordings::current();
      daw::inst::Recordings::use (std::make_shared<const daw::inst::Recordings> (juce::File()));
      now.look (Look::graph); d.tick(); picture ("a Sampler without recordings");
      { // the button, without a connection
        auto& fetch = shell.fetch(); const auto load = fetch.load;
        fetch.load = [] (const juce::String&, const std::function<bool (int64_t)>&) -> juce::MemoryBlock { throw std::runtime_error ("No."); };
        juce::Button* get = nullptr; if (auto* k = now.synth()->kits()) for (auto* c : k->getChildren()) if (auto* b = dynamic_cast<juce::Button*> (c); b && b->getButtonText() == "Get the recordings" && b->isVisible()) get = b;
        want (get != nullptr, "There is no button to get the recordings.");
        if (get) {
          get->onClick(); want (fetch.busy() && get->getButtonText() == "Stop", "The recordings are not fetched."); shell.follow(); picture ("a Sampler that gets its recordings");
          for (int i = 0; i < 4000 && fetch.busy(); i++) { juce::Thread::sleep (5); fetch.tick(); }
          want (! fetch.busy() && shell.said().startsWith ("The recordings could not be downloaded"), "It does not say that there is no connection: " + shell.said());
          shell.follow(); want (get->isVisible() && get->getButtonText() == "Get the recordings", "The recordings can't be asked for again.");
        }
        fetch.load = load;
      }
      now.look (Look::knobs); d.tick(); picture ("its knobs");
      daw::inst::Recordings::use (all);
    }, [&] { return true; });
    now.look (Look::knobs); d.tick();
  }

  /* Drags the points of the pictures of effects. */
  void Trial::pictures (const std::string& id) {
    auto& routes = shell.routing();
    const auto fx = [&] { return &chainOf (d.song(), id)[0]; };
    const auto value = [&] (const std::string& f) { const auto v = valueOf (fx()->type, *fx()->data, f); return v.is_number() ? v.get<double>() : 0; };
    const auto pic = [&] { return shell.effects()->picture(); };
    const auto open = [&] (const std::string& type, const std::string& preset) {
      d.change ([&] (Song& s) { s.edit (id)->effects.clear(); auto* e = effectOf (s, id, addEffect (s, id, type)); for (const auto& p : presetsOf (type)) if (p.name == preset) usePreset (*e, p, false); });
      routes.open (id); d.tick(); shell.follow();
      want (pic() != nullptr, str (type) + " has no picture.");
    };
    /* By so many pixels. The mouse stays where it is while the point moves along under it. */
    const auto pull = [&] (const char* name, float dx, float dy, int mods = 0) {
      auto* n = pic() ? pic()->node (name) : nullptr;
      if (! n || ! n->isVisible()) { want (false, juce::String (name) + " is not there."); return; }
      over = n; const auto a = n->getBounds().toFloat().getCentre();
      const auto at = [&] (juce::Point<float> p) { return n->getLocalPoint (pic(), p); };
      event (at (a), at (a), mods | juce::ModifierKeys::leftButtonModifier, 1, false, &juce::Component::mouseDown);
      for (int i = 1; i <= 6; i++) event (at (a + juce::Point<float> (dx, dy) * ((float) i / 6)), at (a), mods | juce::ModifierKeys::leftButtonModifier, 1, true, &juce::Component::mouseDrag);
      event (at (a + juce::Point<float> (dx, dy)), at (a), mods | juce::ModifierKeys::leftButtonModifier, 1, true, &juce::Component::mouseUp);
      d.tick();
    };
    const auto twice = [&] (float x, float y) { over = pic(); const juce::Point<float> p (x * (float) pic()->getWidth(), y * (float) pic()->getHeight()); event (p, p, juce::ModifierKeys::leftButtonModifier, 2, false, &juce::Component::mouseDoubleClick); d.tick(); };
    const auto key = [&] (const char* name, int k) { if (auto* n = pic()->node (name)) n->keyPressed ({ k, juce::ModifierKeys(), 0 }); d.tick(); };

    once ("A node of the EQ", [&] { open ("eq", "Vocal clarity"); const double f = value ("b2.freq"), g = value ("b2.gain"); pull ("Band 1", 80, -30); picture ("a node of the EQ"); want (value ("b2.freq") > f * 1.2 && value ("b2.gain") > g + 1, "It does not follow the mouse."); }, [&] { return true; }, 2);
    once ("The width of an EQ band", [&] { open ("eq", "Vocal clarity"); const double q = value ("b2.q"), f = value ("b2.freq"); pull ("Band 1", 0, -40, ALT); want (value ("b2.q") > q * 1.5 && same (value ("b2.freq"), f, .01), "Alt does not change Q."); }, [&] { return true; }, 2);
    once ("A new band of the EQ", [&] { open ("eq", ""); twice (.5f, .3f); want (value ("b4.gain") > 3 || value ("b3.gain") > 3, "A double-click makes no band."); }, [&] { return true; }, 2);
    once ("Turning a band off with Delete", [&] { open ("eq", "Vocal clarity"); key ("Band 1", juce::KeyPress::deleteKey); }, [&] { return valueOf ("eq", *fx()->data, "b2.on") == false; }, 2);
    once ("The S beside a band", [&] {
      open ("eq", "Vocal clarity"); pic()->node ("Band 2")->grabKeyboardFocus(); pull ("Band 2", 0, 0);
      pull ("S", 0, 0); want (d.listening() == "3", "S does not play the band alone."); picture ("one band alone"); pull ("S", 0, 0); want (d.listening().empty(), "A second click does not end it.");
      const double f = value ("b3.freq"); pull ("S", 60, 0); want (d.listening().empty() && value ("b3.freq") > f * 1.1, "Dragging S does not move the band."); // it was held
      pull ("S", 0, 0); d.change ([&] (Song& s) { addEffect (s, id, "delay"); }); routes.open (id, chainOf (d.song(), id)[1].id); d.tick(); want (d.listening().empty(), "It goes on after the picture is gone.");
    }, [&] { return true; }, 3);
    once ("Sliders of the Graphic EQ", [&] { open ("graphic", ""); pull ("1 kHz", 0, -40); want (value ("g1000") > 3, "A slider does not move."); over = pic(); const float w = (float) pic()->getWidth(), h = (float) pic()->getHeight(); const juce::Point<float> a (w * .05f, h * .3f), b (w * .95f, h * .6f); down (a); move (a, b); up (a, b); d.tick(); picture ("a line across the sliders"); }, [&] { return value ("g63") > 2 && value ("g8000") < -2; }, 3);
    once ("The slider of the Gain Stage", [&] { open ("gain", ""); pull ("Gain", 0, -50); }, [&] { return value ("gain") > 3; }, 2);
    once ("Bands of the Multiband", [&] {
      open ("multiband", presetsOf ("multiband")[2].name);
      const double edge = value ("high1"); pull ("Band 1 high edge", 40, 0); want (value ("high1") > edge * 1.2 && same (value ("high1"), value ("low2"), .5), "Bands that touch do not share their edge.");
      pull ("Band 2", 0, -30); want (value ("gain2") > 1, "A band has no gain.");
      const double range = value ("range2"); pull ("Band 2 range", 0, -30); want (value ("range2") > range + 1, "A range does not move.");
      pull ("Threshold", 30, 0); picture ("bands of the Multiband");
      twice (.1f, .2f); want (valueOf ("multiband", *fx()->data, "on5") == "on" && same (value ("high1"), value ("low5"), .5), "A double-click does not split a band.");
      key ("Band 5", juce::KeyPress::deleteKey);
    }, [&] { return valueOf ("multiband", *fx()->data, "on5") == "none"; }, 7);
    once ("Points of the Noise Gate", [&] {
      open ("gate", ""); const double t = value ("threshold"), r = value ("range"), a = value ("attack");
      pull ("Threshold", 0, -30); want (value ("threshold") > t + 3, "The threshold does not move.");
      pull ("Range", 0, 15); want (value ("range") > r + 3, "The range does not move."); pull ("Attack", 20, 0); want (value ("attack") > a * 1.2, "The attack does not move.");
      pull ("Reacts up to", -60, 0); picture ("points of the Noise Gate");
    }, [&] { return value ("high") < 15000; }, 5);
    once ("Points of the Maximizer", [&] { open ("maximizer", ""); pull ("Loudness", 0, -40); pull ("Ceiling", 0, 20); pull ("Release", 30, 0); }, [&] { return value ("gain") > 3 && value ("ceiling") < -2 && value ("release") > .1; }, 4);
    /* Every point of a picture changes what it is for, and not by leaping there: a pull to and fro leaves it where it was. */
    const auto every = [&] (const std::string& type, const std::string& preset, const std::vector<std::pair<const char*, std::vector<std::string>>>& points) {
      once ("The picture of " + str (type), [&] {
        open (type, preset);
        for (const auto& [name, settings] : points) {
          std::vector<daw::Json> was; for (const auto& k : settings) was.push_back (valueOf (type, *fx()->data, k));
          const bool rail = settings.size() == 1; auto* n = pic()->node (name); if (! n) { want (false, juce::String (name) + " is not there."); return; }
          const auto at = n->getBounds().getCentre().toFloat(); const float w = (float) pic()->getWidth(), h = (float) pic()->getHeight();
          const float dx = at.x < w * .3f || (at.x > w * .68f && at.x < w * .8f) ? 24.f : -24.f, dy = at.y > h / 2 ? -22.f : 22.f;
          pull (name, dx, dy);
          for (size_t i = 0; i < settings.size(); i++) want (valueOf (type, *fx()->data, settings[i]) != was[i], juce::String (name) + " does not turn " + str (settings[i]) + (rail ? "." : ", but has two to turn."));
        }
        picture ("points, " + str (type));
      }, [&] { return true; }, (int) points.size() + 1);
    };
    every ("phaser", "Script guitar", { { "Low cut", { "lowCut", "mix" } }, { "To", { "high", "feedback" } }, { "From", { "low", "feedback" } }, { "Speed", { "rate", "stereo" } } });
    every ("flanger", "Jet plane", { { "Low cut", { "lowCut", "mix" } }, { "To", { "far", "feedback" } }, { "From", { "near", "feedback" } }, { "Speed", { "rate", "stereo" } } });
    every ("chorus", "Lush six", { { "Delay and width", { "delay", "width" } }, { "Depth", { "depth" } }, { "Speed", { "rate", "mix" } } });
    every ("ring", "Two sides apart", { { "Carrier and mix", { "freq", "mix" } }, { "Low cut", { "lowCut" } }, { "High cut", { "highCut" } }, { "Speed", { "rate", "depth" } } });
    every ("rotary", "Gospel shout", { { "Crossover and balance", { "split", "balance" } }, { "High cut", { "highCut" } }, { "Microphones", { "angle", "distance" } }, { "Slow speed and drum speed", { "slow", "drum" } }, { "Fast speed and speed-up", { "fast", "rise" } } });
    every ("delay", "Tape echo", { { "Time and mix", { "time", "mix" } }, { "Feedback", { "time", "feedback" } }, { "Low cut", { "lowCut" } }, { "High cut", { "highCut" } } });
    every ("space", "Gated snare", { { "Decay 3", { "bandFreq3", "band3" } }, { "Pre-delay and mix", { "predelay", "mix" } }, { "Decay and distance", { "decay", "distance" } }, { "Length", { "hold" } } });
    every ("distortion", "Classic crunch", { { "Focus", { "focusFreq", "focus" } }, { "Low", { "lowFreq", "low" } }, { "Mid", { "midFreq", "mid" } }, { "High", { "highFreq", "high" } }, { "Tight", { "tight" } }, { "Top", { "top" } }, { "Clean below", { "clean" } }, { "Drive and lean", { "lean", "drive" } } });
    every ("phase", "", { { "Turn 1", { "freq1", "turn1" } }, { "Turn 2", { "freq2", "turn2" } }, { "Turn 3", { "freq3", "turn3" } }, { "Turn 4", { "freq4", "turn4" } }, { "Rotate", { "rotate" } }, { "Mono below", { "mono" } }, { "Time", { "delay" } } });
    every ("width", "Pad all around", { { "Band 2", { "width2", "split1" } }, { "Band 2 spread", { "spread2" } }, { "Band 2 pan", { "pan2" } }, { "Border 1", { "split1" } }, { "Mono below", { "under" } } });
    every ("envelope", "Rubber envelope", { { "Rest", { "rest", "res" } }, { "Peak", { "open", "res" } }, { "Start", { "start" } }, { "Full", { "full" } }, { "Attack", { "attack" } }, { "Release", { "release" } }, { "Bend", { "bend" } }, { "Reacts up to", { "high" } }, { "Reacts from", { "low" } } });
    every ("envelope", "Synth pluck", { { "Hold", { "hold" } }, { "Dynamics", { "dyn" } } });
    every ("envelope", "Classic wah pedal", { { "Pedal", { "pedal" } }, { "Wobble", { "rate", "wobble" } } });
    every ("envelope", "Say yeah", { { "Rest vowel", { "f2a", "f1a" } }, { "Peak vowel", { "f2b", "f1b" } } });
    once ("The S of the Envelope Filter", [&] { open ("envelope", "Funky auto-wah"); pull ("S", 0, 0); want (d.listening() == "key", "S does not play what it reacts to."); d.change ([&] (Song& s) { setField ("envelope", effectOf (s, id, fx()->id)->data.edit(), "mode", "pedal"); }); d.tick(); shell.follow(); want (d.listening().empty(), "It goes on with the pedal."); }, [&] { return true; }, 2);
    once ("De-Bleed without another track", [&] { open ("debleed", "Podcast, two people"); want (! pic()->node ("Point 1")->isVisible() && ! pic()->node ("Length and Cancel")->isVisible(), "It shows what it has not learned."); pull ("Duck", 0, 20); want (value ("duck") > 20, "Duck does not move."); }, [&] { return true; }, 2);
    {
      std::string other; for (const auto& t : d.song().tracks) if (t->id != id && ! t->clips.empty()) { other = t->id; break; }
      once ("De-Bleed learns when a track is chosen", [&] {
        open ("debleed", "Podcast, two people"); ui::Choice* list = nullptr; for (auto* c : pic()->head()->getChildren()) if (c->getTitle() == "Take out") list = dynamic_cast<ui::Choice*> (c);
        if (! list) { want (false, "There is no list of tracks."); return; }
        for (int i = 0; i < list->getNumItems(); i++) if (list->getItemText (i) == str (d.song().track (other)->name)) list->setSelectedItemIndex (i, juce::sendNotificationSync);
        want (shell.learner().making (fx()->id).has_value(), "It does not begin.");
        for (auto [end, part] = std::pair (juce::Time::getMillisecondCounter() + 20000, -1.); shell.learner().busy() && juce::Time::getMillisecondCounter() < end; ) { // as long as it gets on
          juce::Thread::sleep (10); shell.learner().tick(); d.tick();
          if (const auto now = shell.learner().making (fx()->id); now && *now > part) { part = *now; end = juce::Time::getMillisecondCounter() + 20000; }
        }
        want (hasLearned (*fx()), "It has learned nothing: " + shell.said()); shell.follow(); picture ("De-Bleed");
        if (! hasLearned (*fx())) return;
        const double f = value ("freq2"), a = value ("amount2"); pull ("Point 2", 30, -20); want (value ("freq2") > f * 1.1 && value ("amount2") > a + 1, "A point does not follow the mouse.");
        pull ("S", 0, 0); want (d.listening() == "point2", "S does not play what is taken away."); pull ("S", 0, 0);
        const double t = value ("tail"), s = value ("sense"), u = value ("high"); pull ("Tail", 20, 0); pull ("Sensitivity", 0, 20); pull ("Up to", -40, 0);
        want (value ("tail") > t && value ("sense") < s - 1 && value ("high") < u, "Tail, Sensitivity or the range does not move.");
        pull ("Point 1", 0, 0); want (shell.effects()->settings.find ("width1") && ! shell.effects()->settings.find ("width2"), "The knobs are not those of the point that was picked.");
      }, [&] { return true; }, 7);
    }
    once ("Steps of the Delay", [&] {
      open ("delay", "Three, three, two"); const auto& p = *pic(); const double was = value ("level4");
      juce::Component* step = nullptr; for (auto* c : p.getChildren()) if (c->getTitle() == "Step 4 level") step = c;
      if (! step || ! step->isVisible()) { want (false, "There are no steps."); return; }
      over = step; const juce::Point<float> a ((float) step->getWidth() / 2, (float) step->getHeight() * .3f), b (a.x, (float) step->getHeight() * .8f);
      down (a); move (a, b); up (a, b); d.tick(); want (! same (value ("level4"), was, .01) && value ("level4") > 0 && value ("level4") < .3, "A step does not follow the mouse.");
      down (a); up (a, a); d.tick(); want (same (value ("level4"), 0), "A click does not turn a step off.");
    }, [&] { return true; }, 3);
    once ("Bands of the Width", [&] {
      open ("width", "Pad all around"); const double many = value ("bands"), edge = value ("split1");
      twice (.1f, .1f); want (value ("bands") == many + 1 && value ("split1") < edge && same (value ("split2"), edge), "A double-click does not split a band.");
      pull ("S", 0, 0); want (d.listening() == "2", "S does not play the band alone."); picture ("bands of the Width"); pull ("S", 0, 0);
      key ("Band 2", juce::KeyPress::deleteKey); want (value ("bands") == many, "Delete does not remove a band.");
    }, [&] { return true; }, 3);
    over = &view.lanes;
  }
  /* The Field, once it has heard the strip. */
  void Trial::field (const std::string& id) {
    auto& f = shell.mix()->field;
    over = &f;
    const auto strip = [&] { return d.song().strip (id)->strip; };
    const auto bands = [&] { const auto& all = d.song().strip (id)->effects; for (const auto& e : all) if (e.type == "eq") return daw::fx::readBands (*e.data); return daw::fx::flatBands(); };
    const auto pull = [&] (const char* what, juce::Point<float> by, int mods = 0) { f.setFocus (id); f.follow(); if (const auto p = f.find (what)) { down (*p, mods); move (*p, *p + by, mods); f.follow(); picture (juce::String ("Field, ") + what); up (*p, *p + by, mods); } f.follow(); };
    d.change ([&] (Step& s) { s.levels.push_back (id); }, [&] (Song& s) { auto& t = *s.edit (id); t.strip.stereo = true; t.strip.split = false; t.strip.left = -.2; t.strip.right = .2; std::erase_if (t.effects, [] (const auto& e) { return e.type == "eq"; }); });
    d.turn ([&] (Song& s) { for (auto* list : { &s.tracks, &s.buses }) for (auto& t : *list) if (t->strip.solo || t->strip.mute) { auto& x = t.edit().strip; x.solo = x.mute = false; } });
    d.tick(); f.follow();
    want (f.find ("grip").has_value() || (f.setFocus (id), f.follow(), f.find ("grip").has_value()), "The Field has no handles.");
    const float far = std::max (80.f, (float) f.getWidth() * .1f), high = std::max (60.f, (float) f.getHeight() * .1f); // a larger picture takes a longer way for the same change
    once ("Panning a sound", [&] { pull ("grip", { far, 4 }); }, [&] { const auto s = strip(); return s.left > 0 && same (s.right - s.left, .4, .01) && bands() == daw::fx::flatBands(); });
    once ("Moving a sound up", [&] { pull ("grip", { 2, -high }); }, [&] { const auto b = bands(); return b[1].gain < -.5 && b[6].gain > .5 && same (b[1].gain, -b[6].gain, .02) && same (strip().left, -.2); });
    once ("Panning and lifting a sound", [&] { pull ("grip", { -far, high * .85f }); }, [&] { const auto b = bands(); return b[1].gain > .5 && strip().right < .12; });
    once ("Spreading a sound", [&] { pull ("R", { far * .75f, 0 }); }, [&] { const auto s = strip(); return s.right > .25 && same (s.left, -s.right, .002); });
    once ("Moving one side", [&] { pull ("L", { -far * .75f, 0 }, ALT); }, [&] { const auto s = strip(); return s.left < -.25 && same (s.right, .2); });
    once ("Pulling the edge of a sound", [&] { pull ("edge", { 30, 0 }); }, [&] { const auto b = bands(); return std::ranges::any_of (b, [] (const auto& x) { return x.on && same (x.gain, 30 / 4.5, .6); }); });
    d.change ([&] (Song& s) { addEffect (s, id, "eq"); }); d.tick();
    once ("Dragging a band of the Field", [&] { pull ("3", { 27, -high }); }, [&] { const auto b = bands()[3]; return same (b.gain, 6, .6) && b.freq > 1000; });
    once ("The arrow keys in the Field", [&] { f.setFocus (id); f.keyPressed (juce::KeyPress (juce::KeyPress::rightKey)); f.keyPressed (juce::KeyPress (juce::KeyPress::rightKey)); }, [&] { return same (strip().right, .24, .002); });
    d.undo(); d.undo(); d.tick();
    over = &view.lanes;
  }
}

juce::String tryField (ui::Shell& s, const std::string& strip, const std::function<void (const juce::String&)>& picture) { Trial t (s, picture); t.field (strip); return t.wrong; }
juce::String tryDrums (ui::Shell& s, const std::function<void (const juce::String&)>& picture) { Trial t (s, picture); t.drums(); return t.wrong; }
juce::String tryMixer (ui::Shell& s, const std::function<void (const juce::String&)>& picture) { Trial t (s, picture); t.mixer(); return t.wrong; }
juce::String tryTools (ui::Shell& s, const std::function<void (const juce::String&)>& picture) { Trial t (s, picture); t.run(); if (t.wrong.isEmpty()) t.automation(); return t.wrong; }
juce::String tryNotes (ui::Shell& s, const std::function<void (const juce::String&)>& picture) { Trial t (s, picture); t.notes(); return t.wrong; }

std::vector<juce::File> makeArrivals (const juce::File& folder) {
  folder.createDirectory();
  std::vector<juce::File> out;
  for (const auto& [name, hz] : { std::pair { "Room L.wav", 220. }, { "Room R.wav", 330. } }) {
    const auto f = folder.getChildFile (name);
    f.deleteFile();
    daw::WavWriter w (f, 44100, 24, 1);
    std::vector<float> x (88200);
    for (size_t i = 0; i < x.size(); i++) x[i] = (float) (.3 * std::sin (2 * std::numbers::pi * hz * (double) i / 44100) * std::exp (-(double) i / 44100));
    w.write (x.data(), x.data(), (int) x.size());
    w.close();
    out.push_back (f);
  }
  juce::MidiFile m;
  m.setTicksPerQuarterNote (480);
  for (int part = 0; part < 3; part++) {
    juce::MidiMessageSequence s;
    s.addEvent (juce::MidiMessage::textMetaEvent (3, "Part " + juce::String (part + 1)));
    s.addEvent (juce::MidiMessage::programChange (part + 1, part * 16));
    for (int i = 0; i < 8; i++) { s.addEvent (juce::MidiMessage::noteOn (part + 1, 48 + 12 * part + i, (juce::uint8) 90), i * 480); s.addEvent (juce::MidiMessage::noteOff (part + 1, 48 + 12 * part + i), i * 480 + 400); }
    m.addTrack (s);
  }
  const auto f = folder.getChildFile ("Parts.mid");
  f.deleteFile();
  if (auto o = f.createOutputStream()) m.writeTo (*o);
  out.push_back (f);
  return out;
}

void makeRecordings (const juce::File& folder) {
  constexpr double RATE = 11025;
  for (const auto& kit : daw::inst::Recordings::kits()) {
    const auto to = folder.getChildFile (juce::String (kit.id));
    to.createDirectory();
    for (const auto& z : kit.zones) {
      const double hz = 440 * std::exp2 ((z.key - 69 + z.cents / 100) / 12), still = z.loop ? z.loop->first : 9;
      const int n = (int) (RATE * (z.loop ? z.loop->second + .05 : 2.5));
      std::vector<float> x ((size_t) n);
      for (int h = 1; h <= 4 && h * hz < RATE / 2; h++) for (int i = 0; i < n; i++) { const double t = i / RATE; x[(size_t) i] += (float) (std::sin (2 * std::numbers::pi * hz * h * t) * .4 / (h * h) * std::pow (10., -(z.loop ? z.fall * std::min (t, still) : 24 * t) / 20) * std::min (1., t * 400)); }
      daw::WavWriter w (to.getChildFile (juce::String (z.key) + "-" + juce::String (z.layer) + ".mp3"), RATE, 16);
      w.write (x.data(), x.data(), n); w.close();
    }
  }
}
