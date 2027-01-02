#pragma once
/* Chains of effects as audio blocks: that of a strip, and those of the single drums in a machine, which sit between the sound of a drum and its
   pan. A rack has both (Rack.h). What is played by hand has the drums' as well, since it only joins the others after them (Hands.h). */
#include "Lanes.h"
#include "effects/Effect.h"
#include "instruments/Drums.h"

#include <deque>

namespace daw {

/* One effect of a chain. */
struct Link {
  Effect saved;             // what it has been made from
  audio::Zone zone {};      // how far it is planned
  std::unique_ptr<fx::Effect> effect;
  std::string group;        // how the ids of the lanes that move it begin
  Glass::Name name = 0;
  bool adding = false;      // whether it brings something of its own, such as a reverb
};
using Links = std::deque<Link>; // they stay where they are

/* What moves in the effects of a chain. The ids begin with `before` and then "fx.<effect>.". */
std::map<std::string, std::vector<Line>> movesIn (const Chain&, const std::string& before = {});

/* Makes the effects of a chain behind a block, and gives back the last one, or that block if there are none. `ear` gives the sound that the nth of
   them reacts to, by its id. */
using Listen = std::function<audio::Node* (size_t n, const std::string& id)>;
audio::Node& chainOf (Links&, fx::Hand&, const Chain&, const std::map<std::string, std::vector<Line>>& moving, const std::string& before, const fx::Clock&, audio::Node& from, const Listen&);

/* The effects of single drums. `drums` are in the order of Channel::drums. */
class Kit {
public:
  /* When the sound of a drum is held back, in samples: by `held` for what its effects react to, and by `wait` after them, for those of the other drums. */
  struct Timing { int64_t held = 0, wait = 0; };
  Kit (Links&, fx::Hand&, inst::Drums&, const Channel&, const fx::Clock&, std::map<std::string, std::vector<Line>>& moving, const std::function<Timing (size_t)>&,
       const std::function<audio::Node* (Kit&, size_t drum, size_t n, const std::string& id)>& ear, const std::function<bool (const std::string&)>& eared);
  audio::Node* tap (size_t drum) const { return taps[drum]; } // what comes out of its effects, before its pan
  /* Whether the effects of every drum still make it as wide as they did. */
  bool fits (const Links&) const;
private:
  struct Part { size_t from, to; bool mono, wide; }; // its effects among the links
  static bool widens (const Links&, size_t from, size_t to);
  std::vector<audio::Gain*> taps;
  std::vector<Part> parts;
};

} // namespace daw
