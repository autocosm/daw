#pragma once
/* The patch bay of a synth: cables that take a source, such as a slow wave or an envelope, to something that they move, and the step sequencers and
   macro knobs that feed them. All of it is in the settings of the sound, as src/routing.js of the Chrome version has it: `params` is what a project
   keeps of them. What sounds is in engine/instruments/Cables.cpp. */
#include "Fields.h"

namespace daw::edit::patch {

constexpr size_t MOST = 8;   // cables in a sound
constexpr int LONGEST = 32;  // steps of a sequencer
constexpr int OCTAVES = 24;  // semitones that a level of 1 stands for

/* A socket: where a cable begins, or what it can move. `span` is what an amount of 1 comes to. */
struct Socket { std::string id, name; double span = 0; const char* unit = ""; };
/* A connection that has a knob of its own. */
struct Link { std::string from, to, knob; };
struct Cable { std::string slot, from, to; double amount = 0; };

/* Whether a kind of sound has a patch bay. */
bool has (const std::string& type);
std::vector<Socket> sources (const std::string& type, const Json& params); // its modules come last
const std::vector<Socket>& targets (const std::string& type);
const std::vector<Link>& links (const std::string& type);

std::vector<Cable> cables (const Json& params);
/* A new cable, or the one that is there already. An empty name when there is no room for another. */
std::string plug (Json& params, const std::string& from, const std::string& to, std::optional<double> amount = {});
void unplug (Json& params, const std::string& slot);
/* What a cable's amount comes to: "+3 oct". */
std::string reading (const std::string& type, const Cable&);

/* A step sequencer or a macro knob. */
struct Module { std::string id, name; bool steps = false; };
std::vector<Module> modules (const Json& params);
enum class Kind { steps, melody, knob };
bool room (const Json& params); // for another one
/* Its name, or nothing if there is no room. A melody is sent to the pitch right away. */
std::string add (Json& params, Kind);
/* With its cables. */
void remove (Json& params, const std::string& module);
std::vector<double> levels (const std::string& text);
std::string text (const std::vector<double>& levels);
/* How long a step is, in quarter notes. */
double length (int note);
/* Ready-made patterns: their names, and what each step of one is at. */
const std::vector<std::string>& fills();
std::vector<double> fill (const std::string& name, int steps, juce::Random&);

/* The levels of harmonics to start from, and how a tone is written down. */
const std::vector<std::pair<std::string, std::vector<double>>>& tones();
std::string tone (const std::vector<double>& levels);

} // namespace daw::edit::patch
