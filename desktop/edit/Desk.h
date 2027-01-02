#pragma once
/* What the app has in hand: the song that is open and everything that happens to it, with undo, its files, what is chosen, and the player
   that it is heard through. It has no window, so that all of this can be tried without one. The windows ask it, and tell it what somebody wants;
   `heard` is called whenever something of it is another. All of it belongs to one thread, which calls `tick` many times a second. */
#include "../engine/Player.h"
#include "Edits.h"
#include "History.h"
#include "Store.h"

namespace daw::edit {

class Desk {
public:
  /* `data` is the app's own folder. */
  Desk (Player&, const juce::File& data);
  ~Desk();

  std::function<void()> heard;                       // something has changed
  std::function<void (const std::string&)> say;      // a sentence about what was just done
  std::function<void()> arrived;                     // a project that somebody opened is there, with its sounds
  std::function<void (const std::string&)> trouble;  // and one that must not be missed

  /* Call this many times a second. */
  void tick();
  /* The sound card is another one, or runs at another rate. The player has forgotten everything. */
  void card (double rate);

  // ---------- the song
  const Song& song() const { return now; }
  /* An edit. It can be undone, unless nothing came of it. False then. */
  using Edit = std::function<void (Song&)>;
  bool change (const Edit&);
  /* The same, where undo must also bring back what it leaves alone otherwise, see History.h. `about` fills that in. */
  bool change (const std::function<void (Step&)>& about, const Edit&);
  /* Turns a knob: no step for undo. */
  void turn (const Edit&);
  /* Turns a setting of an effect. All that is done to the same one, with `key` for a name, is one step until somebody pauses. */
  void adjust (const std::string& key, const Edit&);
  /* The same for what undo has to be told more about. With `whole` it is one step however long it takes, as while something is dragged, which then needs a key of its own. */
  void adjust (const std::string& key, const std::function<void (Step&)>& about, const Edit&, bool whole = false);
  /* A change that goes on while the mouse is held: every call begins from the song as it was, and it is one step in the end. */
  void begin (const std::function<void (Step&)>& about = {});
  void keep (const Edit&);
  /* The same for what must happen only once in it, such as cutting a block out: the calls after this begin from there. */
  void settle (const Edit&);
  void end();     // and now the player hears of it
  void giveUp(); // and everything is as it was
  bool holding() const { return held.has_value(); }
  void undo();
  void redo();
  bool canUndo() const { return history.canUndo(); }
  bool canRedo() const { return history.canRedo(); }

  // ---------- what is chosen
  const std::string& track() const { return shown; }            // the one that the panels show, by id. A bus can be it as well
  const std::string& drum() const { return pad; }               // and the one of its drums that they show, if it is one drum alone
  std::string strip() const { return Place (shown, pad).id(); } // both, as a strip
  const std::vector<std::string>& marked() const { return marks; } // those that Delete and the like are about,
  const std::vector<std::string>& blocks() const { return picks; } // or these blocks. The one chosen last is the last one
  bool isMarked (std::string_view id) const { return std::ranges::find (marks, id) != marks.end(); }
  bool isPicked (std::string_view id) const { return std::ranges::find (picks, id) != picks.end(); }
  void show (const std::string& strip);
  /* Marks a track alone, or adds it to the others or takes it out, or marks all from the one before to this one. */
  void mark (const std::string& strip, bool add = false, bool range = false);
  void pick (std::vector<std::string> blockIds);
  /* A stretch of time on some tracks, which commands are about instead of blocks. There is either this or chosen blocks. */
  struct Area { double from = 0, to = 0; std::vector<std::string> ids; bool operator== (const Area&) const = default; };
  const std::optional<Area>& area() const { return part; }
  void setArea (std::optional<Area>);
  const Track* current() const { return now.strip (shown); }
  /* Any strip, a single drum as if it were a track, see drumStrip. Nothing for the master. */
  const Track* at (const std::string& strip) const;
  /* Whether a strip can be heard in the mix, after everybody's mute and solo. */
  bool audible (const std::string& stripId) const;

  // ---------- time
  Player& player;
  std::function<void (Song&)> also; // adds something to what the player gets, which is not in the song yet,
  void again (bool all = false);    // and is another now. With `all`, it gets the whole song afresh
  /* Plays only one part of what an effect works on, such as one band, until it is told something else. Nothing for all of it again. It is not part of the song. */
  void listen (const std::string& strip, const std::string& effect, const std::string& part);
  const std::string& listening() const { return ear.part; }
  std::map<const void*, std::function<void()>> jumps; // called before the song stops, or goes on somewhere else, by who wants to know
  /* Called after an edit, with the song as it was, and whether that made a step for undo. Not for undo itself. */
  std::function<void (const Song& before, bool step)> edits;
  /* Whether somebody has something in hand that is not in the song yet, as while a knob is recorded, and what puts it there before the song is saved. */
  std::function<bool()> midway;
  std::function<void()> settled;
  /* Has all edits with the same number be one step, whoever made them, as long as no other step comes between. Call it from `edits`, or before a `turn`. */
  void gather (int number, const Song& before, bool step);
  void ungather (int number); // forgets that step if nothing came of it
  void setBpm (double);
  void setLoop (double start, double end);
  void loopOn (bool);
  bool snap = true, metronome = false, countIn = false;
  void setMetronome (bool on) { metronome = on; player.setMetronome (on); notify(); }
  void playPause();
  void pause(); // stops where it is
  /* A second stop goes to the beginning. */
  void stop();
  void seek (double seconds);
  /* While somebody drags the playhead: the song waits, and what lies under it is heard. `endScrub` lets it go on, if it was playing. */
  void scrub (double seconds);
  void endScrub();

  // ---------- files
  struct Fresh { std::string name = Song::UNNAMED; double bpm = 120; int beats = 4, unit = 4; std::vector<std::pair<std::string, std::string>> tracks {}; }; // type and name
  void create (const Fresh&);
  /* Opens a folder or a zip in the background. */
  void open (const juce::File&);
  /* The same with what `make` writes in the background and gives the folder of. It counts as a project that was never saved. */
  void openCopy (std::function<juce::File()> make);
  /* Saves into this folder in the background. `then` hears whether it worked. */
  void save (const juce::File& folder, std::function<void (bool)> then = {});
  /* Saves into the folder that it has. If somebody gave the project another name, the folder takes it. */
  void save (std::function<void (bool)> then = {});
  /* The folder of the project, if it was saved in one that is still there. */
  juce::File folder() const;
  /* Where it was saved, whatever has become of that. */
  juce::File savedAt() const;
  /* Whether it has changes that no file has. */
  bool changed() const;
  /* Where sounds go that are made here, until the project is saved. */
  juce::File room() const { return rescue.room (now.id); }
  /* Does something that takes time, and what the job gives back afterwards. */
  void inBackground (Worker::Job j) { worker.add (std::move (j)); }
  bool working() const { return worker.busy(); }
  void rename (const std::string&);
  /* What is going on, such as "Saving…", or empty. */
  const std::string& busy() const { return job; }
  bool loading() const { return pool.busy(); }

  /* Goes on where the app was when it closed, or was stopped. If it was stopped while it opened a project, that is not tried again, unless
     it is `sure`; `stuck` has what it was then. */
  void resume (bool sure = false);
  std::string stuck() const;
  /* Before the app closes on purpose, when it is settled what becomes of changes. */
  void close();
  std::vector<juce::File> recent;

  Pool pool;
  Rescue rescue;

private:
  struct Link { juce::File folder; Song saved; bool real = false; }; // `real`: there is a file. Otherwise `saved` is how the project began
  void step (bool back);
  void notify() { fresh = true; }
  void sync (std::optional<double> at = {});
  void edited();
  void tidy();
  void leave();
  struct { std::string strip, effect, part; } ear;
  std::string shown, pad, anchor;
  std::vector<std::string> marks, picks;
  std::optional<Area> part;
  mutable std::map<std::string, std::pair<Shared<Track>, Track>> single; // drums as strips, and the track that each was made from
  mutable std::optional<std::set<std::string>> silent; // the strips that are not
  void take (Opened, std::optional<Song> saved);
  void bring (std::function<Opened()>);
  void write (const juce::File& folder, std::function<void (bool)> then);
  void unlock (const std::function<bool()>&);
  bool free();
  void note (bool opening = false);
  Song now;
  History history;
  std::map<std::string, Link> links; // by the id of the project, so that undo after New or Open goes back to its file as well
  struct Hold { Song from, first; bool step = false; std::function<void (Step&)> about; };
  std::optional<Hold> held;
  struct { std::string key; juce::uint32 at = 0; } turned; // what `adjust` was about last
  std::optional<Song> sent;        // what the player has,
  std::optional<Song> bare;        // and that without what can be turned as it plays
  double rate = 0;
  struct { bool on = false, played = false, due = false; juce::uint32 last = 0; } dragged; // the playhead
  void grain();
public:
  double cardRate() const { return rate > 0 ? rate : 48000; }
private:
  std::string job;
  std::string opened;              // what to say once its sounds are there
  bool resumed = false;            // it is the one from last time
  bool fresh = true, reading = false, opening = false;
  juce::uint32 lastEdit = 0, openedAt = 0; // milliseconds
  bool kept = true;                // the rescue has everything
  Worker worker { "DAW files" };
};

/* The strips of a song as the player wants them. */
Levels levelsOf (const Song&);

} // namespace daw::edit
