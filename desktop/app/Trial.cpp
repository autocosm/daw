#include "Trial.h"

#include "../engine/Render.h"

#include <cmath>
#include <numbers>

using namespace daw::edit;
using ui::Tool;

namespace {
  constexpr int SHIFT = juce::ModifierKeys::shiftModifier, ALT = juce::ModifierKeys::altModifier, KEY = juce::ModifierKeys::commandModifier;

  class Trial {
  public:
    Trial (ui::Shell& s, const std::function<void (const juce::String&)>& p) : shell (s), d (s.desk()), view (*s.tracks()), tools (view.tools), picture (p) {}
    void run();
    void notes();
    juce::String wrong;

  private:
    struct Spot { double time; int row; double down = .5; }; // how far down in the row, or in pixels from the top above 1
    juce::Point<float> at (Spot s) const { return { (float) view.at.x (s.time), (float) (s.row * view.at.row - view.at.top) + (float) (std::abs (s.down) > 1 ? s.down : s.down * view.at.row) }; }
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
    /* Does something that is one step for undo, looks at it, and undoes it. */
    void once (const juce::String& what, const std::function<void()>& act, const std::function<bool()>& is, int steps = 1) {
      if (wrong.isNotEmpty()) return;
      for (int i = 0; i < 1500 && d.loading(); i++) { juce::Thread::sleep (20); d.tick(); } // undo may bring a sound back that has to be read again
      const auto before = d.song();
      act();
      want (! d.holding(), what + ": something is still held.");
      want (is(), what + " did not do what it should (" + shell.said() + ").");
      if (steps) want (! (d.song() == before), what + ": nothing changed.");
      for (int i = 0; i < steps; i++) d.undo();
      want (d.song() == before, what + (steps ? ": undo does not bring it back." : ": the song changed."));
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

  /* The piano roll, on the block at the beginning of the example's piano. */
  void Trial::notes() {
    auto& roll = *shell.notes();
    auto& r = roll.roll;
    const auto song = d.song();
    const auto& track = *std::ranges::find_if (song.tracks, [] (const auto& t) { return t->name == "Piano"; });
    const auto id = track->clips[0].id;
    const auto all = [&] () -> const Notes& { return *d.song().find (id)->clip->notes; };
    d.show (track->id); d.pick ({ id }); d.tick();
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
}

juce::String tryTools (ui::Shell& s, const std::function<void (const juce::String&)>& picture) { Trial t (s, picture); t.run(); return t.wrong; }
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
