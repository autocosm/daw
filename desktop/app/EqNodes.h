#pragma once
/* What the nodes of an EQ look like and how they are called, wherever they are drawn. The cuts and shelves at either end show an icon. The bells and notches
   between them are numbered 1 to 4. A split one has two nodes, such as 2.L and 2.R: the second half of band i is band i + 6. */
#include "../engine/effects/Eq.h"
#include "Theme.h"

namespace ui::eq {

using Part = daw::fx::Band::Place;
constexpr int HALF = 6;
inline const Colour DYES[] { Colour (0xffff7b7b), Colour (0xffffa552), Colour (0xffffd84d), Colour (0xffa5e36a), Colour (0xff55dcc7), Colour (0xff74bdff), Colour (0xffbba5ff), Colour (0xffff97d3), Colour (0xffffd84d), Colour (0xffa5e36a), Colour (0xff55dcc7), Colour (0xff74bdff) };
inline const char* signOf (int i) { return i == 0 ? "M4 20C4.5 11 7 7 12 7h9" : i == 1 ? "M3 7h4c5 0 5 10 10 10h4" : i == 6 ? "M3 17h4c5 0 5-10 10-10h4" : i == 7 ? "M3 7h9c5 0 7.5 4 8 13" : nullptr; }
inline bool numbered (int i) { return i > 1 && i != 6 && i != 7; }
inline int whole (int i) { return i > 7 ? i - HALF : i; }
inline const char* letter (Part p) { switch (p) { case Part::left: return "L"; case Part::right: return "R"; case Part::mid: return "M"; case Part::side: return "S"; default: return ""; } }
inline bool halved (const daw::fx::Bands& b, int i) { return numbered (i) && b[(size_t) whole (i)].place != Part::both; }
inline juce::String face (const daw::fx::Bands& b, int i) { return numbered (i) ? juce::String (whole (i) - 1) + (halved (b, i) ? "." + juce::String (letter (b[(size_t) i].place)) : juce::String()) : juce::String(); }
inline juce::String title (const daw::fx::Bands& b, int i) {
  constexpr const char* fixed[] { "Low cut", "Low shelf", "", "", "", "", "High shelf", "High cut" };
  return numbered (i) ? "Band " + juce::String (whole (i) - 1) + (i > 7 || halved (b, i) ? "." + juce::String (i > 7 && ! halved (b, i) ? "2" : letter (b[(size_t) i].place)) : juce::String()) : juce::String (fixed[i]);
}
inline Colour lineOf (Part p) { switch (p) { case Part::left: return Colour (0xff6fd3ff); case Part::right: return Colour (0xffff9a8f); case Part::mid: return Colour (0xfff4e9c8); case Part::side: return Colour (0xffd9a2ff); default: return WHITE; } }

} // namespace ui::eq
