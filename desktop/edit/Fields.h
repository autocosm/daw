#pragma once
/* Every setting of an effect or an instrument as something that can be turned or chosen, in the order and the groups in which the app shows them,
   and only those that do something as the others stand. The settings themselves stay as a project keeps them. */
#include "Dial.h"
#include "Song.h"

#include <juce_core/juce_core.h>

namespace daw::edit {

struct Option { Json value; std::string label; };
struct Field {
  std::string id;               // as automation names it: "drive", or "b2.freq" for a band of the EQ
  std::string group, label;
  Dial dial;
  std::vector<Option> options;  // a list to choose from, in place of a knob
  bool heeds = false;           // chooses another track. `options` has what it is without one
};

/* What the catalog says of a setting of an effect or an instrument, or nothing. */
const Json* described (const std::string& type, const std::string& field, bool instrument);
/* The group and the name that it is shown with. `data` is what a project keeps of the effect, and nothing for an instrument. */
std::pair<std::string, std::string> placed (const std::string& type, const Json& described, const Json& data);
/* Of an effect. `data` is what a project keeps of it. */
std::vector<Field> fieldsOf (const std::string& type, const Json& data);
/* How a setting of an effect is turned, whether or not it does anything now, and what there is to choose from if it is a list. */
Dial dialOf (const std::string& type, const std::string& field);
std::vector<Option> optionsOf (const std::string& type, const std::string& field);
Json valueOf (const std::string& type, const Json& data, const std::string& field);
/* A setting that somebody turned: it is brought into its range, and the preset is no longer that one. */
void setField (const std::string& type, Json& data, const std::string& field, Json value);

/* Of an instrument, whose settings are `params`. */
std::vector<Field> settingsOf (const std::string& type, const Json& params);
Dial dialIn (const std::string& type, const std::string& field); // of any of them, also of those that are drawn
std::vector<Option> optionsIn (const std::string& type, const std::string& field);
Json settingOf (const std::string& type, const Json& params, const std::string& field);
void setSetting (const std::string& type, Json& params, const std::string& field, Json value);
/* Of one drum: the knobs that belong to how it is made. */
std::vector<Field> drumFields (const Json& pad);
Json drumValue (const Json& pad, const std::string& field);
void setDrum (Json& pad, const std::string& field, Json value);

struct Preset { std::string group, name; Json params; bool own = false; };
const std::vector<Preset>& presetsOf (const std::string& effect);
/* Sets an effect as a preset says, and everything that the preset leaves out as it is by itself. On an effects bus the plain sound stays out. */
void usePreset (Fx&, const Preset&, bool onEffectsBus);
/* The instruments that a kind of source has built in: its presets, or the sounds of a drum. */
std::vector<Preset> libraryOf (const std::string& source, const Json& settings);
/* The place of the chosen instrument or drum among those of a source that has several, or -1. */
int chosenPart (const std::string& source, const Json& settings);
void useInstrument (const std::string& source, Json& settings, const Preset&);
/* The name of what plays: a preset, a file, a kit. Empty for a sound of one's own. */
std::string presetName (const std::string& source, const Json& settings);
/* Has a Sampler play other recordings. A preset that nobody has turned anything of makes way for the first one of those. Otherwise only the recordings change. */
void chooseRecordings (Json& settings, const std::string& instrument);
std::string partName (const Json& part); // of an instrument on a MIDI track

/* A file for an audio track to play from the keys, or for one of its drums, whose name is then the file's unless it has one of its own. */
void setSample (Track&, const std::string& pad, const std::string& sound, const std::string& name);

/* Several instruments on one MIDI track. */
constexpr size_t MOST_PARTS = 16;
std::string addPart (Json& settings, const std::string& preset = {});
/* Its notes go too, and blocks that have none left. */
void removePart (Track&, const std::string& id);

/* Presets that somebody has saved, for all projects: a file in the app's folder. */
class Shelf {
public:
  explicit Shelf (juce::File f) : file (std::move (f)) { read(); }
  std::vector<Preset> of (const std::string& source) const;
  /* Replaces one with the same name. False if the file could not be written. */
  bool save (const std::string& source, const std::string& name, const Json& params);
  bool remove (const std::string& source, const std::string& name);
private:
  void read();
  bool write() const;
  juce::File file;
  Json all = Json::object();
};

} // namespace daw::edit
