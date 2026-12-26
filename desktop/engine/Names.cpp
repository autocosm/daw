#include "Names.h"

#include <algorithm>
#include <iterator>

namespace daw {

namespace {
  struct Letter { uint16_t whole, base, mark; };
  const Letter letters[] = {
    #include "Decomposed.inc"
  };
  void take (juce::juce_wchar c, juce::String& out) {
    if (c >= 0xac00 && c <= 0xd7a3) { // Korean syllables follow a rule
      const auto n = c - 0xac00;
      out << juce::String::charToString (0x1100 + n / 588) << juce::String::charToString (0x1161 + n % 588 / 28);
      if (n % 28) out << juce::String::charToString (0x11a7 + n % 28);
      return;
    }
    const auto* x = std::lower_bound (std::begin (letters), std::end (letters), c, [] (const Letter& l, juce::juce_wchar w) { return (juce::juce_wchar) l.whole < w; });
    if (x == std::end (letters) || (juce::juce_wchar) x->whole != c) { out << juce::String::charToString (c); return; }
    take (x->base, out);
    out << juce::String::charToString (x->mark);
  }
}

juce::String decomposed (const juce::String& s) {
  juce::String out;
  for (auto p = s.getCharPointer(); ! p.isEmpty(); ) take (p.getAndAdvance(), out);
  return out;
}

juce::String fileName (const juce::String& text, const juce::String& other) {
  juce::String out;
  for (auto p = text.trim().getCharPointer(); ! p.isEmpty(); ) { const auto c = p.getAndAdvance(); out << juce::String::charToString (c < 32 || juce::String ("/\\:*?\"<>|").containsChar (c) ? '-' : c); }
  while (out.startsWithChar ('.')) out = out.substring (1);
  out = out.substring (0, 80);
 #if JUCE_WINDOWS
  out = out.trimCharactersAtEnd (". "); // which Windows takes away without a word
 #endif
  return out.isEmpty() ? other : out;
}

} // namespace daw
