#pragma once
#include <juce_core/juce_core.h>

namespace daw {

/* A file name with every accent apart from its letter, to tell whether two names are the same. A Mac writes "é" as an e with an accent
   after it, and most others as one letter. */
juce::String decomposed (const juce::String&);

} // namespace daw
