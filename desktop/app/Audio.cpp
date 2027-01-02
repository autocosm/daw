#include "Audio.h"

#include <cmath>
#include <numbers>

namespace {
  constexpr int BURSTS = 5, BURST = 1200;
  constexpr double GAP = .6; // seconds from one burst to the next, more than any sound card is late
}

Audio::Audio (juce::PropertiesFile* p) : settings (p) {
  writing.startThread();
  formats.registerFormat (new juce::WavAudioFormat(), true);
  devices.addAudioCallback (this);
  devices.addMidiInputDeviceCallback ({}, this);
  keys.addListener (&collector);
}
Audio::~Audio() {
  deafen();
  keys.removeListener (&collector);
  devices.removeAudioCallback (this);
  devices.closeAudioDevice();
  if (recording()) stopRecording();
}

// ---------- the sound card
juce::String Audio::open() {
  const auto saved = settings ? settings->getXmlValue ("card") : nullptr;
  if (saved) saved->removeAttribute ("audioInputDeviceName"); // see openInput
  const auto problem = devices.initialise (0, 2, saved.get(), true);
  findMidi();
  watch = juce::MidiDeviceListConnection::make ([this] { findMidi(); });
  return problem;
}
juce::String Audio::use (const juce::AudioDeviceManager::AudioDeviceSetup& s) {
  const auto problem = devices.setAudioDeviceSetup (s, true);
  remember();
  return problem;
}
void Audio::remember() { if (settings) if (const auto x = devices.createStateXml()) settings->setValue ("card", x.get()); }
void Audio::openInput (std::function<void (juce::String)> done) {
  juce::RuntimePermissions::request (juce::RuntimePermissions::recordAudio, [this, done] (bool allowed) {
    if (! allowed) { done ("This app may not use the microphone. You can allow it in the system's privacy settings, under Microphone."); return; }
    auto s = devices.getAudioDeviceSetup();
    if (auto* type = devices.getCurrentDeviceTypeObject(); type && s.inputDeviceName.isEmpty()) {
      type->scanForDevices();
      const auto names = type->getDeviceNames (true);
      if (names.isEmpty()) { done ("No microphone or line input was found."); return; }
      s.inputDeviceName = names[juce::jlimit (0, names.size() - 1, type->getDefaultDeviceIndex (true))];
    }
    s.useDefaultInputChannels = false; s.inputChannels.setRange (0, 64, true);
    done (use (s));
  });
}

void Audio::audioDeviceAboutToStart (juce::AudioIODevice* d) {
  rate = d->getCurrentSampleRate();
  const int most = juce::jmax (4096, d->getCurrentBufferSizeSamples() * 2);
  mixL.assign ((size_t) most, 0); mixR.assign ((size_t) most, 0); silence.assign ((size_t) most, 0);
  player.prepare (rate, most, d->getWorkgroup(), d->getCurrentBufferSizeSamples());
  collector.reset (rate);
  for (auto& v : voices) v = {};
  juce::MessageManager::callAsync ([this, alive = std::weak_ptr<int> (life)] { if (alive.lock() && cardChanged) cardChanged(); });
}
void Audio::audioDeviceStopped() { probe.on = false; }

void Audio::audioDeviceIOCallbackWithContext (const float* const* in, int ins, float* const* out, int outs, int total, const juce::AudioIODeviceCallbackContext&) {
  const juce::ScopedNoDenormals fast;
  for (int from = 0; from < total; ) {
    const int n = juce::jmin (total - from, (int) mixL.size());
    float *const l = mixL.data(), *const r = mixR.data();

    // ---------- what comes in
    const float* heard[2];
    for (int c = 0; c < 2; c++) {
      const int i = inputs[c] >= 0 ? inputs[c].load() : inputs[0].load();
      heard[c] = i < ins && in[i] ? in[i] + from : silence.data();
      const auto range = juce::FloatVectorOperations::findMinAndMax (heard[c], n);
      const float p = juce::jmax (-range.getStart(), range.getEnd());
      if (p > peaks[c]) peaks[c] = p;
      if (recorder.load() && p > recordedPeak) recordedPeak = p;
    }
    busyWriting = true;
    if (auto* w = recorder.load()) { if (! w->write (heard, n)) ++lost; recordedSamples += n; }
    busyWriting = false;

    // ---------- what goes out
    player.process (l, r, n);
    const double step = 2 * std::numbers::pi * 440 / rate;
    const float aim = tone ? toneLevel.load() : 0;
    for (int i = 0; i < n; i++) {
      toneNow += (aim - toneNow) * .002f;
      if (toneNow < 1e-6f) continue;
      const float x = toneNow * (float) std::sin (tonePlace);
      tonePlace = std::fmod (tonePlace + step, 2 * std::numbers::pi);
      l[i] += x; r[i] += x;
    }

    juce::MidiBuffer events;
    collector.removeNextBlockOfMessages (events, n);
    int done = 0;
    const auto sing = [&] (int until) { // up to a sample
      for (auto& v : voices) if (v.note >= 0) {
        const double turn = 2 * std::numbers::pi * juce::MidiMessage::getMidiNoteInHertz (v.note) / rate;
        for (int i = done; i < until; i++) {
          v.level += (v.aim - v.level) * (v.aim > v.level ? .01f : .0008f);
          v.aim *= .99997f;
          const float x = v.level * (float) (std::sin (v.place) + .3 * std::sin (2 * v.place) + .1 * std::sin (3 * v.place));
          v.place += turn;
          l[i] += x; r[i] += x;
        }
        if (v.aim == 0 && v.level < 1e-5f) v.note = -1;
      }
      done = until;
    };
    for (const auto event : events) {
      const auto m = event.getMessage();
      sing (juce::jlimit (done, n, event.samplePosition));
      if (m.isNoteOn() && hearKeys) {
        auto* v = &voices[0];
        for (auto& x : voices) { if (x.note == m.getNoteNumber()) { v = &x; break; } if (v->note >= 0 && (x.note < 0 || x.level < v->level)) v = &x; }
        if (v->note != m.getNoteNumber()) v->place = 0;
        v->note = m.getNoteNumber(); v->aim = m.getFloatVelocity() * .18f;
      } else if (m.isNoteOff()) { for (auto& v : voices) if (v.note == m.getNoteNumber()) v.aim = 0; }
      else if (m.isAllNotesOff() || m.isAllSoundOff()) for (auto& v : voices) v.aim = 0;
    }
    sing (n);

    // ---------- how late is what comes back?
    if (probe.on && ! probe.full) for (int i = 0; i < n && ! probe.full; i++) {
      const int inside = probe.at % probe.gap;
      if (inside < (int) probe.burst.size()) { l[i] += probe.burst[(size_t) inside]; r[i] += probe.burst[(size_t) inside]; }
      probe.heard[(size_t) probe.at] = sides() == 2 ? heard[0][i] + heard[1][i] : heard[0][i];
      if (++probe.at == (int) probe.heard.size()) probe.full = true;
    }

    for (int c = 0; c < 2; c++) {
      float* const x = c ? r : l;
      for (int i = 0; i < n; i++) if (! std::isfinite (x[i])) x[i] = 0;
      juce::FloatVectorOperations::clip (x, x, -1, 1, n); // never louder than full scale
      const auto range = juce::FloatVectorOperations::findMinAndMax (x, n);
      const float p = juce::jmax (-range.getStart(), range.getEnd());
      if (p > peaks[2 + c]) peaks[2 + c] = p;
    }
    for (int c = 0; c < outs; c++) if (out[c]) {
      if (outs == 1) { for (int i = 0; i < n; i++) out[c][from + i] = (l[i] + r[i]) * .5f; }
      else if (c < 2) juce::FloatVectorOperations::copy (out[c] + from, c ? r : l, n);
      else juce::FloatVectorOperations::clear (out[c] + from, n);
    }
    from += n;
  }
}

juce::String Audio::describe() const {
  auto* d = devices.getCurrentAudioDevice();
  if (! d) return "No sound card is open";
  const double hz = d->getCurrentSampleRate();
  return d->getName() + ", " + juce::String (hz / 1000, hz == std::floor (hz / 1000) * 1000 ? 0 : 1) + " kHz, " + juce::String (d->getCurrentBufferSizeSamples()) + " samples at a time";
}
int Audio::dropouts() const { auto* d = devices.getCurrentAudioDevice(); return d ? juce::jmax (0, d->getXRunCount()) : 0; }

// ---------- recording
juce::String Audio::record (const juce::File& folder) {
  if (recording()) return {};
  auto* d = devices.getCurrentAudioDevice();
  if (! d || d->getActiveInputChannels().isZero()) return "No input is open.";
  if (folder.createDirectory().failed()) return "Nothing can be saved in " + folder.getFullPathName() + ".";
  const auto file = folder.getNonexistentChildFile (juce::Time::getCurrentTime().formatted ("Recording %Y-%m-%d %H.%M.%S"), ".wav", false);
  std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
  if (! stream) return "Nothing can be saved in " + folder.getFullPathName() + ".";
  recordedSides = sides();
  auto made = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (recordedSides).withBitsPerSample (24));
  if (! made) return "The recording could not be started.";
  writer = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (made.release(), writing, 1 << 17);
  picture.reset (recordedSides, rate);
  writer->setDataReceiver (&picture);
  writer->setFlushInterval ((int) rate.load()); // so that a crash costs no more than a second
  recordingTo = file; recordedSamples = 0; recordedPeak = 0; lost = 0;
  recorder = writer.get();
  return {};
}
Audio::Take Audio::stopRecording() {
  Take t;
  recorder = nullptr;
  while (busyWriting) juce::Thread::yield(); // the sound card's thread may be in the middle of a block
  if (! writer) return t;
  writer.reset(); // writes what is left
  t.file = recordingTo; t.seconds = recorded(); t.peak = recordedPeak; t.lost = lost;
  const std::unique_ptr<juce::AudioFormatReader> check (formats.createReaderFor (recordingTo));
  if (! check || std::abs ((double) check->lengthInSamples - (double) recordedSamples) > 1) t.problem = lost > 0 ? "The disk was too slow, and parts are missing." : "The file is not complete. Is the disk full?";
  return t;
}

// ---------- delay
void Audio::measure (std::function<void (Delay)> done) {
  if (probe.on) return;
  const double r = rate;
  probe.gap = (int) (GAP * r); probe.at = 0; probe.full = false; probe.done = std::move (done);
  probe.heard.assign ((size_t) (probe.gap * BURSTS), 0);
  /* Noise between about 1 and 6 kHz, which small speakers and microphones can do, and which is like itself at one place only. */
  probe.burst.resize (BURST);
  juce::Random random (7);
  double low = 0, high = 0;
  for (int i = 0; i < BURST; i++) {
    high += (random.nextDouble() * 2 - 1 - high) * std::min (1.0, 2 * std::numbers::pi * 6000 / r);
    low += (high - low) * (2 * std::numbers::pi * 1000 / r);
    probe.burst[(size_t) i] = (float) ((high - low) * std::sin (std::numbers::pi * i / BURST));
  }
  juce::FloatVectorOperations::multiply (probe.burst.data(), .5f / juce::FloatVectorOperations::findMaximum (probe.burst.data(), BURST), BURST);
  probe.on = true;
  startTimer (50);
}
void Audio::timerCallback() {
  if (probe.on && ! probe.full) return;
  stopTimer();
  Delay d;
  d.bursts = BURSTS; d.rate = rate;
  if (auto* card = devices.getCurrentAudioDevice()) d.reported = card->getInputLatencyInSamples() + card->getOutputLatencyInSamples();
  std::vector<int> late;
  if (probe.full) for (int k = 0; k < BURSTS; k++) {
    /* Where what was heard is most like the burst. It counts if it stands out clearly from every other place. */
    const float* x = probe.heard.data() + k * probe.gap;
    const int places = probe.gap - BURST;
    double best = 0, sum = 0;
    int at = 0;
    for (int i = 0; i < places; i++) {
      double like = 0;
      for (int s = 0; s < BURST; s++) like += (double) x[i + s] * probe.burst[(size_t) s];
      sum += like * like;
      if (std::abs (like) > best) { best = std::abs (like); at = i; }
    }
    if (best > 1e-5 && best > 12 * std::sqrt (sum / places)) late.push_back (at);
  }
  probe.on = false;
  if (! late.empty()) {
    std::ranges::sort (late);
    d.samples = late[late.size() / 2];
    for (int v : late) if (std::abs (v - d.samples) <= 4) d.found++;
    d.spread = late.back() - late.front();
  }
  if (auto done = std::exchange (probe.done, nullptr)) done (d);
}

// ---------- notes
void Audio::deafen() { watch.reset(); devices.removeMidiInputDeviceCallback ({}, this); }
double Audio::late() const { auto* d = devices.getCurrentAudioDevice(); return d && d->getCurrentSampleRate() > 0 ? d->getOutputLatencyInSamples() / d->getCurrentSampleRate() : 0; }
void Audio::findMidi() {
  juce::StringArray names;
  for (const auto& d : juce::MidiInput::getAvailableDevices()) {
    if (! devices.isMidiInputDeviceEnabled (d.identifier)) devices.setMidiInputDeviceEnabled (d.identifier, true);
    if (devices.isMidiInputDeviceEnabled (d.identifier)) names.add (d.name);
  }
  if (names != midiDevices) { midiDevices = names; keys.reset(); if (midiChanged) midiChanged(); }
}
void Audio::handleIncomingMidiMessage (juce::MidiInput* from, const juce::MidiMessage& m) {
  if (m.isActiveSense() || m.isMidiClock()) return;
  if (played) played (from ? from->getIdentifier().toStdString() : std::string(), m, (int64_t) std::llround (m.getTimeStamp() * (double) juce::Time::getHighResolutionTicksPerSecond()));
  keys.processNextMidiEvent (m); // which also hands notes to the collector
  const auto name = [&] { return juce::MidiMessage::getMidiNoteName (m.getNoteNumber(), true, true, 4); };
  const auto channel = juce::String (m.getChannel());
  juce::String text;
  if (m.isNoteOn()) text = name() + " down, velocity " + juce::String (m.getVelocity());
  else if (m.isNoteOff()) text = name() + " up";
  else if (m.isPitchWheel()) text = "Pitch bend " + juce::String (m.getPitchWheelValue() - 8192);
  else if (m.isController()) { const auto* n = juce::MidiMessage::getControllerName (m.getControllerNumber()); text = (n ? juce::String (n) : "Controller " + juce::String (m.getControllerNumber())) + " " + juce::String (m.getControllerValue()); }
  else text = m.getDescription();
  const juce::ScopedLock sl (noteLock);
  notes.push_back ({ from ? from->getName() : juce::String(), text + (m.getChannel() > 0 ? ", channel " + channel : juce::String()) });
  if (notes.size() > 200) notes.pop_front();
}
std::deque<Audio::Note> Audio::takeNotes() { const juce::ScopedLock sl (noteLock); return std::exchange (notes, {}); }
