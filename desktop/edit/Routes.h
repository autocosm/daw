#pragma once
/* Where strips play and what else they send: buses, effects buses, sends, and the effects in a chain. A strip is a track, a bus or a single drum;
   an empty id is the master. See Engine.send, Project.addBus and Channel.setSends in the Chrome version. */
#include "Edits.h"

namespace daw::edit {

// ---------- ways
/* Whether a strip can play into a bus, or send to it: not a bus into itself, or into one that comes back to it. The master is always free. */
bool canSend (const Song&, std::string_view strip, std::string_view bus);
/* Has strips play into a bus, or into the master, where they can. */
void playInto (Song&, const std::vector<std::string>& strips, const std::string& bus);
/* Adds a bus to the left of the others, and has strips play into it. It goes between them and where they all played before. */
std::string addBus (Song&, const std::vector<std::string>& strips = {}, const std::string& name = {});
/* Adds an effects bus with one effect, which it is named after, and gives strips a send to it. */
std::string addEffectsBus (Song&, const std::string& effect, const std::vector<std::string>& strips = {});
/* What played into it goes on to where the bus played. What was only sent to it does not. */
void removeBus (Song&, const std::string& id);
/* The strips that one stands among, in order: tracks, buses, or effects buses. */
std::vector<std::string> peersOf (const Song&, std::string_view strip);
/* Puts a strip at a place among them, counted without it. Nothing sounds different. */
void placeStrip (Song&, const std::string& strip, int to);
const Send* sendOf (const Track&, std::string_view bus);
/* A single drum as if it were a track: its name, color, strip, sends and effects, where it plays, and the lanes that move those. */
Track drumStrip (const Track& host, const std::string& drum);
/* Changes the fader, the pan, mute and solo of a strip. A drum in solo is heard alone in the song, and not only among the drums. */
void turnStrip (Song&, const std::string& strip, const std::function<void (Strip&)>&);
void nameStrip (Song&, const std::string& strip, const std::string& name);
void dyeStrip (Song&, const std::string& strip, int color);
/* Where a strip plays: a bus, or nothing for the master. A single drum plays in its track then. */
std::string outOf (const Song&, std::string_view strip);
std::vector<Send> sendsOf (const Song&, std::string_view strip);
void addSend (Song&, const std::string& strip, const std::string& bus);
void removeSend (Song&, const std::string& strip, const std::string& bus);
void setSend (Song&, const std::string& strip, const std::string& bus, double level);
void setSendPre (Song&, const std::string& strip, const std::string& bus, bool pre);

// ---------- effects
const std::vector<Fx>& chainOf (const Song&, std::string_view strip);
const Fx* effectOf (const Song&, std::string_view strip, std::string_view effect);
/* To change one. */
Fx* effectOf (Song&, std::string_view strip, std::string_view effect);
/* All that there are, in the order in which they are offered: type and name. */
const std::vector<std::pair<std::string, std::string>>& effectKinds();
std::string effectName (std::string_view type, bool brief = false);
/* The names of the effects in a chain, numbered where there are several of a kind. */
std::vector<std::string> effectNames (const std::vector<Fx>&);
/* The effects that an effects bus can begin with, those that buses are made for most first. */
std::vector<std::pair<std::string, std::string>> busKinds();
/* Puts a new effect at the end, or where one of its kind belongs, and gives back its id. */
std::string addEffect (Song&, const std::string& strip, const std::string& type);
void removeEffect (Song&, const std::string& strip, const std::string& effect);
/* Moves an effect with its automation to a place in this chain, or in that of another strip. `at` counts without it. */
void moveEffect (Song&, const std::string& strip, const std::string& effect, const std::string& to, int at);

// ---------- several tracks as one
/* What is lost when note tracks become one, a sentence for each, or why it cannot be done. */
struct Merge { std::string refusal; std::vector<std::string> lost; };
Merge canConsolidate (const Song&, const std::vector<std::string>& tracks);
/* Replaces several MIDI tracks with one that has all their instruments and notes. The volumes stay balanced: the loudest goes on the new fader, and the
   difference into the level of each instrument. More than one track comes of it only past 16 different instruments. */
std::vector<std::string> consolidate (Song&, const std::vector<std::string>& tracks);
/* Why two audio tracks cannot be joined as left and right, or nothing. */
std::string cannotJoin (const Song&, const std::string& left, const std::string& right);
/* Replaces two audio tracks with a stereo one. It keeps the effects, bus and sends of the left one. If the two were not equally loud it starts split, so
   that each side keeps its level. `pair` makes the sound of two others, with a name, and gives back its id and how long it is. */
using Pairing = std::function<std::pair<std::string, double> (const std::string& left, const std::string& right, const std::string& name)>;
std::string joinSides (Song&, const std::string& left, const std::string& right, const Pairing& pair);
/* Effects that react to tracks which are gone react to another one from now on. */
void heedInstead (Song&, const std::vector<std::string>& gone, const std::string& now);

} // namespace daw::edit
