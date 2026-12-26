#pragma once
/* What the tests of the app without its window begin with. */
#include "../edit/Desk.h"
#include "../edit/Edits.h"

namespace deskset {

using namespace daw;
using namespace daw::edit;

/* A folder that goes when this does. */
struct Room {
  juce::File at = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("daw-desk-" + juce::String (newId()));
  Room() { at.createDirectory(); }
  ~Room() { at.deleteRecursively(); }
};
inline void tone (const juce::File& f, double seconds, double hz, int sides = 1, double rate = 48000) {
  f.getParentDirectory().createDirectory();
  std::unique_ptr<juce::OutputStream> out = f.createOutputStream();
  const auto w = juce::WavAudioFormat().createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (sides).withBitsPerSample (24));
  juce::AudioBuffer<float> b (sides, (int) (seconds * rate));
  for (int c = 0; c < sides; c++) for (int i = 0; i < b.getNumSamples(); i++) b.setSample (c, i, (float) (.5 * std::sin (2 * juce::MathConstants<double>::pi * hz * i / rate)));
  w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}
/* The desk with a player, and what it has said. */
struct Set {
  explicit Set (const juce::File& data) : desk (player, data) {
    desk.say = [this] (auto& s) { said.push_back (s); }; desk.trouble = [this] (auto& s) { wrong.push_back (s); };
    player.prepare (44100, 512); desk.card (44100);
  }
  Player player;
  Desk desk;
  std::vector<std::string> said, wrong;
  /* Lets time pass until nothing is going on, or `more` milliseconds after that. */
  void settle (int more = 0) {
    for (int quiet = 0, i = 0; i < 4000 && quiet <= more / 5 + 2; i++) { desk.tick(); quiet = desk.busy().empty() && ! desk.loading() && ! desk.working() ? quiet + 1 : 0; juce::Thread::sleep (5); }
  }
  std::string last() const { return said.empty() ? std::string() : said.back(); }
};
/* A block of sound on a new track. */
inline std::string block (Desk& d, const juce::File& file, const std::string& name) {
  const auto id = newId();
  d.pool.put ({ id, name, file, {}, {} });
  d.change ([&] (Song& s) {
    const auto t = addTrack (s, "audio", "Track of " + name);
    Clip k; k.id = newId(); k.name = name; k.fileId = id; k.sound = true; k.length = 1;
    s.edit (t)->clips.push_back (k);
  });
  d.pool.want ({ id });
  return id;
}

} // namespace deskset
