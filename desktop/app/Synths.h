#pragma once
/* The pictures of an instrument, in place of its knobs: Graph (points to drag on the filter and the envelopes, and harmonics to draw), Routing (the patch
   bay) and Modules (step sequencers and macro knobs). As src/synth-view.js of the Chrome version. Also the small ones: the wave of what is heard, and
   the sample of an audio track. */
#include "../edit/Patching.h"
#include "Picture.h"

namespace ui {

/* The sound of a track, for a picture. As with its knobs, turning it is no step to undo. */
class Voicing : public Subject {
public:
  Voicing (Host&, const daw::edit::Track&);
  bool refresh() override;
  const daw::edit::Dial& dial (const std::string& field) const override;
  double value (const std::string& field) const override;
  void turn (const Changes&, const std::string& key) override;
  const Json& params() const;
  Json get (const std::string& field) const { return daw::edit::settingOf (type, params(), field); }
  void edit (const std::function<void (Json& params)>&);
private:
  mutable std::map<std::string, daw::edit::Dial> known_;
};

/* Levels in a row, which somebody draws with the mouse, or sets with the arrow keys. Heights go from 0 to 1. */
class Drawing : public Picture {
public:
  void mouseDown (const juce::MouseEvent&) override;
  void mouseDrag (const juce::MouseEvent&) override;
  bool keyPressed (const juce::KeyPress&) override;
  void focusLost (FocusChangeType) override { byKey = false; repaint(); }
protected:
  using Heights = std::vector<std::pair<int, double>>;
  Drawing (Subject&, const juce::String& what, float above, float below);
  virtual int count() const = 0;
  virtual double height (int) const = 0;
  virtual void raise (const Heights&) = 0;
  virtual juce::String words (int) const = 0;
  virtual double step() const { return .02; }
  bool marked (int i) const { return byKey && hasKeyboardFocus (false) && i == now; }
  const float above, below; // pixels that are not part of the field
private:
  std::pair<int, double> spot (juce::Point<float>) const;
  std::pair<int, double> last;
  int now = 0;
  bool byKey = false;
};

std::unique_ptr<Picture> envelopePicture (Voicing&, const juce::String& name, const std::array<std::string, 4>& ids, Colour);
std::unique_ptr<Picture> filterPicture (Voicing&);
std::unique_ptr<Picture> harmonicPicture (Voicing&, const char& tone); // 'A' or 'B', which is drawn
std::unique_ptr<Picture> stepsPicture (Voicing&, const daw::edit::patch::Module&);

// ---------- String Model: the string and what plays it, how long its harmonics ring, and the body. Below them the knobs that only the chosen instrument has
std::unique_ptr<Picture> stringPicture (Voicing&);
std::unique_ptr<Picture> ringPicture (Voicing&);
std::unique_ptr<Picture> bodyPicture (Voicing&);
class OwnKnobs : public juce::Component {
public:
  OwnKnobs (Voicing& v) : fx (v) { setTitle ("Instrument"); sync(); }
  void sync();
  void resized() override;
  Knob* find (const std::string& id) const;
private:
  Voicing& fx;
  std::string kind;
  std::vector<std::pair<std::string, std::unique_ptr<Knob>>> knobs;
};

// ---------- Sampler: which instrument, its recordings by key and velocity, which a press plays, and the note that comes out of one
std::unique_ptr<Picture> mapPicture (Voicing&);
std::unique_ptr<Picture> notePicture (Voicing&);
class Kits : public juce::Component {
public:
  explicit Kits (Voicing&);
  ~Kits() override;
  void sync();
  void follow(); // while they load
  void resized() override;
  void choose (const std::string& instrument);
private:
  struct One;
  Voicing& fx;
  std::vector<std::unique_ptr<One>> all;
  Press get, folder;
};
/* Where the Sampler finds its recordings: the folder that somebody chose, or "Samples" beside the projects. */
void openRecordings (juce::PropertiesFile&);
/* Asks for that folder. */
void findRecordings (Host&, std::function<void()> done = {});
/* Gets those that are missing from Open Samples, beside the ones that are there, and this instrument first. Stops if it does so already. */
void getRecordings (Host&, const std::string& first);

/* What a cable is drawn in, by where it comes from. */
Colour cableHue (const std::string& source);

/* Sources above, what they can move below, and cables between them to pull with the mouse. A bead on each says how strong it is. */
class PatchBay : public Picture {
public:
  explicit PatchBay (Voicing&);
  juce::Point<float> socket (bool from, const std::string& id) const; // where it is, or below 0
  void mouseDown (const juce::MouseEvent&) override;
  void mouseDrag (const juce::MouseEvent&) override;
  void mouseUp (const juce::MouseEvent&) override;
  void mouseMove (const juce::MouseEvent&) override;
protected:
  void draw (Pen&) override;
  void synced() override;
  void drag (int, double, double, const juce::ModifierKeys&, const std::string&) override;
  void chosen (int) override;
  bool key (int, const juce::KeyPress&) override;
private:
  using Cable = daw::edit::patch::Cable;
  struct Jack { bool from = true; std::string id; };
  std::optional<Jack> jackAt (juce::Point<float>) const;
  juce::Point<double> middle (const Cable&) const; // where its bead is, in pixels
  void wire (const Pen&, juce::Point<float>, juce::Point<float>, Colour, double wide, std::initializer_list<float> dash = {}) const;
  Voicing& sound;
  std::vector<daw::edit::patch::Socket> froms, tos;
  std::vector<Cable> now;
  std::optional<Jack> pulled, over;
  juce::Point<float> mouse;
  std::string picked; // the slot of a cable
  double held = 0;
};

class SynthView : public juce::Component {
public:
  enum class Look { graph, knobs, routing, modules };
  SynthView (Host&, const daw::edit::Track&);
  ~SynthView() override;
  bool of (const daw::edit::Track& t) const { return t.id == fx.strip && t.type == fx.type; }
  void sync (Look);
  void follow();
  /* Puts everything into its place, and gives back how high that is: as high as there is room, and no less than it needs. */
  int arrange (int width, int room);
  void paint (juce::Graphics&) override;
  /* A picture by what it is called. */
  Picture* find (const juce::String& name) const;
  PatchBay* bay() const;
  OwnKnobs* own() const;
  Kits* kits() const;
private:
  struct Block; struct List; struct Card; struct Offer;
  void build();
  Block& block (const juce::String& title, float share, std::unique_ptr<juce::Component> body);
  Host& host;
  Voicing fx;
  Look look = Look::graph;
  char tone = 'A';
  std::string said;
  std::vector<std::unique_ptr<Block>> blocks;
  std::vector<std::unique_ptr<Card>> cards;
  std::vector<std::unique_ptr<Offer>> offers;
  List* list = nullptr;
};

/* The last moment of what a track plays, as a line that stands still. */
class Oscilloscope : public juce::Component {
public:
  explicit Oscilloscope (Host&);
  void follow();
  void paint (juce::Graphics&) override;
private:
  static constexpr int WIDE = 1024;
  Host& host;
  Scope scope;
  double before = 0;
  bool loud = true;
};

/* The sample that an audio track plays from the keys. What the keys leave out is darker. */
class SamplePicture : public juce::Component {
public:
  SamplePicture() { setTitle ("The sample"); }
  void show (std::shared_ptr<const daw::edit::Peaks>, double start, double end);
  void paint (juce::Graphics&) override;
private:
  std::shared_ptr<const daw::edit::Peaks> peaks;
  double start = 0, end = 1;
};

} // namespace ui
