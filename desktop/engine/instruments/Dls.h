#pragma once
/* DLS (Downloadable Sounds) banks: src/dls.js. macOS keeps its General MIDI instruments in a file of this format.
   Units follow the DLS 2.2 spec: times are timecents, gains are 1/655360 dB. */
#include "Tone.h"

#include <juce_core/juce_core.h>

#include <mutex>

namespace daw::inst {

class DlsBank {
public:
  /* Throws std::runtime_error with a readable reason. */
  explicit DlsBank (std::vector<uint8_t> file);
  static std::shared_ptr<const DlsBank> open (const juce::File&); // the same
  struct Wsmp { int root = 60, fine = 0; double gain = 0; bool loops = false; uint32_t start = 0, length = 0; };
  struct Wave { std::optional<Wsmp> wsmp; size_t from = 0, to = 0; int tag = 0, sides = 1, rate = 22050, bits = 16; };
  struct Joint { int src, ctl, dst; double scale; }; // what moves what
  struct Region { int klo, khi, vlo, vhi; const Wave* wave; Wsmp wsmp; std::vector<Joint> art; };
  struct Sound { std::string name; bool drum; int bank, program; std::vector<Region> regions; };
  std::string name;
  std::vector<Sound> sounds;
  int unreadable = 0; // waves in a form that this can't read
  const Sound* find (int program, bool drum) const;
  /* The samples of a wave, or nullptr if they can't be read. */
  SamplePtr sample (const Wave&) const;

  /* The bank that all MIDI instruments play. Without one they have sounds of their own. A change counts from the next time playing begins. */
  static std::shared_ptr<const DlsBank> current();
  static void use (std::shared_ptr<const DlsBank>);
  /* The one that comes with macOS, or nullptr on other computers. */
  static std::shared_ptr<const DlsBank> own();

private:
  std::vector<uint8_t> data;
  std::vector<std::unique_ptr<Wave>> waves;
  mutable std::mutex lock;
  mutable std::map<const Wave*, SamplePtr> made;
};

/* One region of one note, in the group of blocks that is open. */
class DlsVoice {
public:
  struct Changes { double tune, vibrato, attack, release; }; // the person's own
  DlsVoice (Hand&, Node& dest, SamplePtr, const DlsBank::Region&, int note, double velocity, double t, const Changes&);
  void release (double t) { end (t, rel); }
  void kill (double t) { end (t, .03); }
  void bend (double most) { bent = std::max (bent, most * 100); }
  double over() const;
  Tape& src;
private:
  double level (double t) const;
  void end (double t, double r);
  void stop (double t) { for (auto* s : stops) s->stop (t); ends = t; }
  Gain& vca;
  std::vector<Source*> stops;
  std::unique_ptr<Env> fenv, penv;
  struct { double t0, t1, t2, t3, peak, sus; } e;
  struct { double t = FOREVER, v = 0, tau = 1; } off;
  double rel, ends = FOREVER, started, lasts = FOREVER, down = 0, bent = 0; // `down`: hundredths of a semitone that something may lower its pitch by
};

} // namespace daw::inst
