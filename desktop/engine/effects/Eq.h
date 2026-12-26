#pragma once
/* The bands of the EQ as they are saved. */
#include "../Catalog.h"

#include <array>

namespace daw::fx {

struct Band {
  enum class Type { lowcut, lowshelf, bell, notch, highshelf, highcut } type = Type::bell;
  enum class Place { both, left, right, mid, side } place = Place::both; // what it works on: both sides alike, one, what they share, or where they differ
  bool on = true;
  double freq = 1000, gain = 0, q = 1, slope = 12;
  double duck = 0, threshold = -30, attack = .005, release = .12; // which track (`key`) turns it down, by up to `duck`, and how it reacts
  std::string key;

  bool cuts() const { return type == Type::lowcut || type == Type::highcut; }
  bool round() const { return type == Type::bell || type == Type::notch; }
  bool hasGain() const { return type == Type::bell || type == Type::lowshelf || type == Type::highshelf; }
  bool dips() const { return duck > 0 && ! key.empty() && hasGain(); } // whether it is set to turn down when a track plays
  static Band read (const nlohmann::ordered_json&, const Band& standard);
};

/* Bands 0, 1, 6 and 7 are the low cut, the shelves and the high cut. Bands 2 to 5 are the numbered nodes, each a bell or a notch. A node can
   be split into two: band i then works on the left (or the mid), and band i + 6 on the right (or the side). */
constexpr int BANDS = 12;
using Bands = std::array<Band, BANDS>;
const Bands& flatBands();
/* All bands of a saved EQ, with anything missing or impossible as in a flat one. */
Bands readBands (const nlohmann::ordered_json& eq);

} // namespace daw::fx
