#pragma once
/* What can be done to blocks: the commands of src/tools.js in the Chrome version. They are about what lies inside the marquee, if there is one, and
   blocks are cut at its edges when that is needed. Otherwise they are about the chosen blocks. Frozen tracks are left alone. */
#include "Blocks.h"
#include "Desk.h"

namespace daw::edit {

/* "3 blocks" */
std::string count (size_t n, const std::string& what = "block");
/* "250 ms" */
std::string seconds (double);

/* Blocks that were copied, with the tracks that they came from, as those were. */
struct Copied {
  struct Item { Clip clip; Shared<Track> from; };
  std::vector<Item> items;
  double start = 0, length = 0;
};

class Bench {
public:
  explicit Bench (Desk& d) : desk (d) {}

  /* Whether there is anything that the commands could be about. */
  bool any() const { return desk.area() || ! desk.blocks().empty(); }
  /* The time that is chosen, from where to where. */
  std::optional<std::pair<double, double>> span() const;
  /* Whether the marquee has this place. */
  bool covers (const Track&, double time) const;
  /* The chosen blocks that can be changed. */
  blocks::Ids open() const;
  blocks::Ids open (const blocks::Ids&) const;
  /* Whether one of them has the playhead in it. */
  bool inside() const;
  void cold (const Track&) const; // says that it is frozen

  void remove (bool close = false);
  /* Cuts at the edges of the marquee, or the chosen blocks at the playhead. */
  void split();
  /* Takes away what is before the playhead, or after it. */
  void trimTo (bool start);
  /* Leaves only what is inside the marquee of the blocks that it touches. */
  void crop();
  std::optional<Copied> copied() const;
  /* Puts copies right after what is chosen. */
  void duplicate();
  /* Those from one track go on track `on`, those from several on their own again. Gives back the time after them. */
  std::optional<double> paste (const Copied&, const std::string& on, double at);
  /* Silences blocks, or lets them be heard again when all of them are silent. */
  void hush();
  void hush (const blocks::Ids&);
  /* Makes one block of several on each track. */
  void join() { join (desk.blocks()); }
  void join (const blocks::Ids&);
  std::vector<std::pair<std::string, std::string>> pairs() const; // of chosen blocks that meet
  void cross();
  void unfade();
  void normalize();
  /* Changes the gain of the chosen blocks by some decibels, or puts it back to 0 and makes its line flat. */
  void louder (std::optional<double> by);
  /* Says what gain a block has now that it was changed, with as many as there are in all. */
  void tellGain (const std::string& id, size_t all) const;
  void reverse();
  void selectAll();
  void selectAfter (const std::string& id);
  void loop();

  blocks::Length length() const { return [this] (const std::string& id) { return desk.pool.length (id); }; }

private:
  using Test = std::function<bool (const Clip&)>;
  bool ready (const Test& want = {}, const std::string& why = {}) const;
  blocks::Ids take (Song&) const;
  /* Makes a change that can be undone. What `f` gives back is chosen afterwards, or what it was about. */
  void edit (const std::function<std::optional<blocks::Ids> (Song&, const blocks::Ids&)>& f);
  void choose (const blocks::Ids&);
  void say (const std::string& t) const { if (desk.say) desk.say (t); }
  Desk& desk;
};

} // namespace daw::edit
