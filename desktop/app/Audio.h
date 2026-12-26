#pragma once
/* All the sound of the test app: the sound card, a tone, recording, measuring the delay, notes from a keyboard, and the engine. */
#include "../engine/Player.h"

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <deque>

class Audio : private juce::AudioIODeviceCallback, private juce::MidiInputCallback, private juce::Timer {
public:
  explicit Audio (juce::PropertiesFile*);
  ~Audio() override;

  juce::AudioDeviceManager devices;
  daw::Player player;
  std::function<void()> cardChanged; // before the engine can play anything again, it has to get its project once more

  /* Opens the sound card that was used last, or the usual one. Without a microphone, which is asked for when somebody wants to use it. */
  juce::String open();
  juce::String use (const juce::AudioDeviceManager::AudioDeviceSetup&);
  /* Lets the inputs in, after asking the system. */
  void openInput (std::function<void (juce::String problem)> done);

  std::atomic<bool> tone { false };
  std::atomic<float> toneLevel { .1f };

  // ---------- input
  /* Which inputs to listen to, from 0. The second is -1 for one side. */
  void listen (int first, int second) { inputs[0] = first; inputs[1] = second; }
  int sides() const { return inputs[1] >= 0 ? 2 : 1; }
  /* The loudest since the last call. */
  float inputPeak (int side) { return peaks[side].exchange (0); }
  float outputPeak (int side) { return peaks[2 + side].exchange (0); }

  struct Take { juce::File file; double seconds = 0; float peak = 0; int lost = 0; juce::String problem; }; // `lost`: blocks that the disk was too slow for
  juce::String record (const juce::File& folder); // empty, or what is wrong
  bool recording() const { return recorder.load() != nullptr; }
  double recorded() const { return (double) recordedSamples / rate; }
  Take stopRecording();
  juce::AudioFormatManager formats;
  juce::AudioThumbnailCache cache { 1 };
  juce::AudioThumbnail picture { 256, formats, cache }; // of what is being recorded

  // ---------- delay
  /* Plays a few short bursts and listens for them. */
  struct Delay { int found = 0, bursts = 0, samples = 0, spread = 0, reported = 0; double rate = 0; };
  void measure (std::function<void (Delay)>);
  bool measuring() const { return probe.on; }

  // ---------- notes
  struct Note { juce::String device, text; };
  juce::MidiKeyboardState keys;
  std::deque<Note> takeNotes(); // what came in since the last call
  std::atomic<bool> hearKeys { true };
  /* Who gets all of it at once, on the thread that it comes in on. Set it before `open`, and call `deafen` before it goes. */
  std::function<void (const std::string& device, const juce::MidiMessage&, int64_t ticks)> played;
  juce::StringArray midiDevices; // those that are open
  std::function<void()> midiChanged;

  void deafen(); // no notes come in any more
  double late() const; // seconds until what is played comes out of the speakers, as the sound card has it

  double sampleRate() const { return rate; }
  juce::String describe() const;
  int dropouts() const;

private:
  void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
  void audioDeviceAboutToStart (juce::AudioIODevice*) override;
  void audioDeviceStopped() override;
  void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
  void timerCallback() override;
  void findMidi();
  void remember();

  juce::PropertiesFile* settings;
  std::atomic<double> rate { 44100 };
  std::vector<float> mixL, mixR, silence;
  double tonePlace = 0; float toneNow = 0;

  std::atomic<int> inputs[2] { 0, 1 };
  std::atomic<float> peaks[4] {};

  juce::TimeSliceThread writing { "DAW recording" };
  std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer;
  std::atomic<juce::AudioFormatWriter::ThreadedWriter*> recorder { nullptr };
  std::atomic<bool> busyWriting { false };
  int recordedSides = 1;
  std::atomic<juce::int64> recordedSamples { 0 };
  std::atomic<float> recordedPeak { 0 };
  std::atomic<int> lost { 0 };
  juce::File recordingTo;

  struct { std::atomic<bool> on { false }, full { false }; std::vector<float> burst, heard; int gap = 0, at = 0; std::function<void (Delay)> done; } probe;

  struct Voice { int note = -1; double place = 0; float level = 0, aim = 0; };
  std::array<Voice, 16> voices;
  juce::MidiMessageCollector collector;
  juce::CriticalSection noteLock;
  std::deque<Note> notes;
  juce::MidiDeviceListConnection watch;
  std::shared_ptr<int> life = std::make_shared<int> (0); // gone when this is
};
