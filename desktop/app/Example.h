#pragma once
#include <juce_core/juce_core.h>

/* Writes a small made-up project into a folder, the way both versions of the DAW save one: a minute of drums, bass, chords and a long
   sound that is played from the disk, on eight tracks and two buses. Returns its folder. Throws std::runtime_error. */
juce::File makeExample (const juce::File& folder);
