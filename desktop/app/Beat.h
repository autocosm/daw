#pragma once
/* Working with the drums of a track: which of its blocks somebody edits, how, and what can be done to one drum. The Play view shows the steps, and the
   Sound panel, the Mixer and the rows in Tracks have the same menu for a drum. As the lasting part of src/drum-view.js of the Chrome version. */
#include "../edit/Drums.h"
#include "../edit/Kits.h"
#include "Sheets.h"

namespace ui {

class Beat {
public:
  Beat (Host&, const juce::File& kits);

  // ---------- what is edited
  int grid = 4;                                                   // steps in a quarter note
  bool alone = false;                                             // a change goes to this block only, and not to the others with the same pattern
  int brush = 0;                                                  // what a click makes: 0 for one hit, or the notes of a roll,
  daw::edit::drums::Shape swell = daw::edit::drums::Shape::even;  // and how loud those are
  /* Settles what is on show. The song, or what is chosen, may be another one. */
  void sync();
  const daw::edit::Track* group() const { return host.desk().song().track (track_); } // nothing if the song has no drums
  std::vector<const daw::edit::Track*> groups() const;
  /* The block. If the track has none it is a sketch, which comes into the song with its first hit. */
  const daw::edit::Clip* block() const;
  bool draft() const;
  const std::vector<daw::edit::drums::Lettered>& patterns() const;
  std::string letter() const;
  size_t alike() const; // how many blocks have its pattern, with it
  /* Goes to another block, and to the bars around a time in it. */
  void go (const std::string& track, const std::string& block, std::optional<double> time = {});
  void begin (const daw::edit::Clip& between); // to one that would come between others
  double spot = 0; // what must be seen of it

  // ---------- steps
  daw::edit::drums::Steps steps() const;
  void edit (const std::function<void (daw::edit::drums::Steps&)>&);
  /* The same for a drag: `steps` are done afresh to the block as it was when the mouse went down. */
  void press();
  void drag (const std::function<void (daw::edit::drums::Steps&)>&);
  void release();
  bool busy() const { return held; }
  bool cold(); // whether the track is frozen, which it says
  void hit (const std::string& strip, double velocity = 100);
  /* Plays what is on a step, unless the song plays. */
  void sample (int note, int step);
  void fresh(); // a new pattern
  void twice();
  void clear();
  void repeat (const std::string& block);
  void drop (const std::string& block);
  /* When the steps may go along with the song again, in milliseconds of the clock. */
  juce::uint32 until = 0;
  void rest (int ms) { until = std::max (until, juce::Time::getMillisecondCounter() + (juce::uint32) ms); }

  // ---------- drums
  void menu (const std::string& strip, std::function<void()> rename, juce::Component& under);
  void add();
  void twin (const std::string& strip);
  void remove (const std::string& strip); // asks first
  void newBus (const std::string& strip);

  // ---------- kits
  daw::edit::Kits kits;
  juce::String kit() const; // the one that plays, or nothing
  bool ownKit() const;
  void useKit (const std::string& name);
  void keepKit();
  void forgetKit (const std::string& name);
  /* Opens a menu with all of them. */
  void kitMenu (juce::Component& under);

  std::function<void (std::unique_ptr<Sheet>)> ask;
  std::function<void (const std::string& strip)> show[3]; // its sound, its notes and its effects

private:
  std::string blockOf (const daw::edit::Track&) const;
  const daw::edit::Clip& sketch() const;
  Host& host;
  std::string track_, clip;
  std::optional<daw::edit::Clip> between;          // where nothing is yet
  mutable std::optional<daw::edit::Clip> sketched; // and for a track without blocks
  mutable std::string of;                          // the track of that
  mutable daw::edit::Shared<daw::edit::Track> seen;
  mutable std::vector<daw::edit::drums::Lettered> letters;
  daw::edit::Clip from; // at the start of a drag
  bool held = false;
  std::optional<daw::edit::Notes> copied; // the steps of one drum
  JUCE_DECLARE_WEAK_REFERENCEABLE (Beat)
};

} // namespace ui
