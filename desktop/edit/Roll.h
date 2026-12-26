#pragma once
/* The notes of one block and what can be done to them, as in src/piano-roll.js of the Chrome version. The piano roll shows it. */
#include "Desk.h"

namespace daw::edit {

/* Notes that were copied, timed from the first of them, which was `at` seconds after the start of its block. */
struct CopiedNotes { double at = 0; Notes notes; };

/* The instruments of a track that has several, and the one that notes get which are played or drawn now. */
struct Part { std::string id, name; };
std::vector<Part> partsOf (const Track&);   // none if there is only one
std::string partNow (const Track&);         // empty as well then

class Roll {
public:
  static constexpr double LEAST = .02; // seconds: no note is shorter

  explicit Roll (Desk& d) : desk (d) {}

  /* Shows a block, or none. */
  void show (const std::string& block);
  /* The song may be another one: notes that are still there stay chosen. */
  void sync();
  const std::string& block() const { return id; }
  const Clip* clip() const;
  const Track* track() const;

  /* Places in the notes of the block, of those inside the part that the timeline shows. */
  using Places = std::vector<size_t>;
  Places visible() const;
  const Places& picked() const { return picks; }
  bool isPicked (size_t i) const { return std::ranges::find (picks, i) != picks.end(); }
  void pick (Places);
  void selectAll() { pick (visible()); }
  const Note& note (size_t i) const { return (*clip()->notes)[i]; }

  double velocity = 100;             // of notes that are drawn,
  std::optional<double> length = {}; // and how long the last one was that somebody made longer or shorter

  /* The grid at the start of the block, whose steps take `least` seconds or more, and a time in the block on it. */
  double step (double least) const;
  double snap (double t, double least, bool down = false) const;

  void remove();
  std::optional<CopiedNotes> copied() const;
  /* At the playhead, or where they were in their own block when it is not over this one. */
  void paste (const CopiedNotes&, std::optional<double> songTime = {});
  /* Copies the chosen notes to the next free stretch of the grid after them. */
  void duplicate (double least);
  void add (double t, int pitch);
  /* The instrument of the chosen notes, or of those that come from now on. */
  void setPart (const std::string& part);

  // ----- while the mouse is held. Desk::end, or Desk::giveUp, ends it
  void begin();
  void setVelocity (double);         // of the chosen notes, which keep their differences, or of those that are drawn
  double velocityShown() const;
  /* The whole selection stops at the edges, so that its shape stays. */
  void move (double seconds, int up);
  void size (double seconds);
  const Notes& before() const { return was; } // the notes as they were at `begin`

  /* The arrow keys: one step of the grid, or a semitone. With `far` it is the length, or an octave. False if there is no room. */
  bool arrow (int side, int up, bool far, double least);

private:
  void write (const std::function<void (Note&, const Note& was)>&);
  void put (Notes added); // as one step, and chooses them
  Desk& desk;
  std::string id;
  Places picks;
  Shared<Notes> seen;
  Notes was;
  double loud = 0;        // the velocity that was shown at `begin`
};

} // namespace daw::edit
