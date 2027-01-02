#pragma once
/* The drums of a track that the drum machine plays: which there are, and their steps. The steps are another view of a block of notes, so patterns are arranged
   like any other blocks. Blocks that play the same are one pattern, called A, B, C and so on, and what is done to the steps of one is done to all of them,
   unless only that block is meant. A step can hold a roll: 2 to 8 notes that fill it. They are ordinary notes too; the later ones have `roll`, their place
   in it. See src/drum-view.js and src/drums.js in the Chrome version. */
#include "Edits.h"

namespace daw::edit::drums {

inline constexpr int MOST = 16;

// ---------- which drums
/* The color of a drum: all from the light row, one hue after the other from the track's own on, unless somebody chose one. */
int colorOf (const Track&, std::string_view drum);
/* A new drum on the first free note of the standard kit. Gives back its id, or nothing if there are 16. */
std::string add (Song&, const std::string& track);
/* Another one with the same sound and the same steps in every block, on a note of its own, right below. */
std::string twin (Song&, const std::string& strip);
/* Its hits, effects and automation go too. */
void remove (Song&, const std::string& strip);
/* How many hits it has in the whole song. */
int hitsOf (const Track&, std::string_view drum);
/* The kits that are built in. */
std::vector<std::string> kits();
/* Puts the drums of a kit in place of all there are: a built-in one, or `pads`. The hits and the effects go on to the drums on the same notes. Gives back how many
   of the notes that are played have no drum now. */
int loadKit (Song&, const std::string& track, const std::string& name, const Json* pads = nullptr);
/* What of a drum is its sound, for a kit that somebody saves: nothing of the project, such as where it plays. */
Json soundOf (const Json& pad);
/* Mutes and solos. A drum in solo is heard alone in the song, and not only among the drums. */
void mute (Song&, const std::string& strip, bool on);
void solo (Song&, const std::string& strip, bool on);
/* Another note for a drum. Its hits go along. */
void setNote (Song&, const std::string& strip, int note);

// ---------- patterns
struct Lettered { std::string clip, letter; };
/* All blocks of notes, in order, each with the letter of its pattern. A pattern has the C when most of the blocks called "Drums C" play it. */
std::vector<Lettered> patterns (const Track&);
/* The other blocks that play the same as this one. */
std::vector<std::string> twins (const std::vector<Lettered>&, std::string_view clip);

// ---------- the steps of one block
enum class Shape { even, up, down }; // how loud a roll is from its beginning to its end
inline constexpr int GRIDS[] { 2, 4, 8, 3, 6 }; // steps in a quarter note: 1/8, 1/16, 1/32, and triplets of 1/8 and 1/16
inline constexpr int ROLLS[] { 2, 3, 4, 6, 8 };

class Steps {
public:
  /* `swing` is from 0 to 1. At 1 every second sixteenth comes a third of its length later. */
  Steps (Clip block, double beat, int grid, double swing) : clip (std::move (block)), beat_ (beat), swing_ (swing), grid_ (grid) {}
  Clip clip;
  double length() const { return beat_ / grid_; }
  int count() const { return std::max (1, (int) std::lround (clip.length / length())); }
  double timeOf (int step) const;  // in what the block plays
  double spanOf (int step) const { return timeOf (step + 1) - timeOf (step); }
  int stepOf (const Note&) const;
  /* The notes that are heard, or all, of one drum or of each, in groups: a roll is one group, and any other hit is one by itself. */
  using Group = std::vector<size_t>; // places in the notes of the block
  std::vector<Group> strikes (std::optional<int> note = {}, bool all = false) const;
  std::vector<double> at (int note, int step) const; // how hard its notes are, or nothing
  void put (int note, int step, bool yes, double velocity = 100);
  /* Fills steps with so many notes each, in place of what is there. */
  void roll (int note, int from, int to, int many, Shape = Shape::even, double velocity = 100);
  /* How loud a step is. A roll keeps its shape. */
  void level (int note, int step, double velocity);
  /* The steps of one drum, with times from the start of the block. */
  Notes lift (int note) const;
  void lay (int note, const Notes&);
  void shift (int note, int by); // what goes out at one end comes in at the other
  void fill (int note, int every);
  void clear();
  void swing (double);           // moves the swung hits
private:
  bool heard (const Note& n) const { return n.t >= clip.offset - 1e-6 && n.t < clip.offset + clip.length - 1e-6; }
  double late() const { return swing_ * beat_ / 12; }
  double straight (double rel) const;
  void fit (Notes&, const Group&, double from, double to) const;
  void order();
  double beat_, swing_;
  int grid_;
};
Steps stepsOf (const Song&, const Track&, const Clip&, int grid);
double swingOf (const Track&);

/* Changes the steps of a block, and with it of the others with the same pattern, unless `alone`. One that is not in the song yet comes into it. */
void change (Song&, const std::string& track, const Clip& block, int grid, bool alone, const std::function<void (Steps&)>&);
void setSwing (Song&, const std::string& track, double);
/* An empty block of two bars, which is not in the song yet. */
Clip fresh (const Song&, const Track&, double start);
/* Where a new pattern goes: at the bar of `time`, or after the last block if there is one already. */
double roomFor (const Song&, const Track&, double time);
/* Makes the block twice as long, and plays it again in the new half. False if another one follows. */
bool twice (Song&, const std::string& track, const std::string& clip);

// ---------- what of the song is on show
/* 1, 2, 4 or 8 bars: as many as fill the width with steps that are easy to hit, but no more than twice what the track plays. */
struct Window {
  struct Column { const Clip* clip = nullptr; int step = 0; }; // which step of which block, or nothing between blocks
  int first = 0, many = 1, from = 0, pages = 1;                // the first bar and how many; where the block begins, and how many such windows it fills if it is longer
  bool paged = false;
  double start = 0, end = 0;
  std::vector<Column> columns;
  std::vector<int> bars;                                       // the columns in which they begin
  bool sees (double t) const { return t >= start - 1e-6 && t < end - 1e-6; }
};
/* `clip` is the block that is edited, `spot` a time in it that has to be seen, and `first` the bar that was the first, or -1. `wide` is in pixels. */
Window windowOf (const Song&, const Track&, const Clip& clip, int grid, double spot, int first, int many, double wide);
/* The block that a step between blocks would begin: up to two bars that fit in there. */
Clip between (const Song&, const Track&, double time, int grid);

} // namespace daw::edit::drums
