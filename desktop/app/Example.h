#pragma once
#include <juce_core/juce_core.h>

/* Writes a small made-up project into a folder, the way both versions of the DAW save one: a minute of drums, bass, chords and a long
   sound that is played from the disk, together with four instruments that play notes, through effects on tracks, buses and the master. Returns its folder. Throws std::runtime_error. */
juce::File makeExample (const juce::File& folder);
