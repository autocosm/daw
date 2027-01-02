#pragma once
#include "Shell.h"

/* Uses every tool for blocks with a pretended mouse on the example, and looks at what becomes of the song. Everything is undone again. `picture`
   is called with a name where there is something to see. Gives back what went wrong, or nothing. */
juce::String tryTools (ui::Shell&, const std::function<void (const juce::String&)>& picture);
/* The same for notes in the piano roll. */
juce::String tryNotes (ui::Shell&, const std::function<void (const juce::String&)>& picture);
/* Drags everything in the Field, where this track has been heard. */
juce::String tryField (ui::Shell&, const std::string& strip, const std::function<void (const juce::String&)>& picture);
/* A drum machine in the Play view, in the panel and in the Mixer. */
juce::String tryDrums (ui::Shell&, const std::function<void (const juce::String&)>& picture);
/* The Mixer, the settings of every effect and every kind of sound, and what is done to several tracks at once. */
juce::String tryMixer (ui::Shell&, const std::function<void (const juce::String&)>& picture);
/* Writes two sounds and a MIDI file that can be brought in. */
std::vector<juce::File> makeArrivals (const juce::File& folder);
/* Made-up recordings for the Sampler in the place of real ones: plain tones that fade, or stand still where it goes round. */
void makeRecordings (const juce::File& folder);
