#pragma once
/* A project as it is edited: everything that a file holds, so that nothing is lost when it is saved again. The engine makes what it plays out
   of it (engine/Project.h). It is the same as in the Chrome version, see Project.toJSON in src/project.js, and older files are mended in the
   same way. Times are in seconds.

   A song is a value. Copies share what they have in common (see Shared.h), so an undo step is simply a copy. */
#include "../engine/Project.h"
#include "Meter.h"
#include "Shared.h"

#include <map>
#include <optional>

namespace daw::edit {

/* A new id, as the Chrome version makes them. */
std::string newId();

struct Note {
  double t = 0, d = 0;
  int note = 60;
  double vel = 100;
  std::string part;                 // the instrument, on a track with several
  std::shared_ptr<const Json> more; // what few notes have, such as a bend
  bool operator== (const Note&) const;
};
using Notes = std::vector<Note>;

/* A block on the timeline, of sound or of notes: it shows `length` seconds of its content, beginning `offset` in. */
struct Clip {
  std::string id, name, fileId;
  bool sound = false;
  double start = 0, offset = 0, length = 0;
  double gain = 0, fadeIn = 0, fadeOut = 0, bendIn = 0, bendOut = 0; // of a block of sound
  Slope curve; // its gain line
  bool mute = false;
  Shared<Notes> notes;
  Shared<Json> more; // `ctl`, which is what the pedal and the wheels did, and whatever a newer version has added
  double end() const { return start + length; }
  bool operator== (const Clip&) const = default;
};

struct Fx {
  std::string id, type;
  bool on = true;
  Shared<Json> data; // all that is saved of it. `id`, `type` and `on` above win
  bool operator== (const Fx&) const = default;
};

/* A track, or a bus. */
struct Track {
  std::string id, name, to, type; // `to` is a bus, or empty for the master. `type` is what plays a track
  bool bus = false, fx = false;   // `fx`: an effects bus
  int color = 0;                  // -1 for none, as an effects bus has
  Strip strip;
  std::vector<Clip> clips;
  std::vector<Fx> effects;
  std::map<std::string, std::vector<Fx>> kit; // those of single drums, by drum, where one has any. A file has them in the settings of the drum
  std::vector<Send> sends;
  std::vector<std::pair<std::string, Shared<Json>>> sources; // the settings of every instrument that it has had, by type
  Shared<Json> frozen, lanes; // null, or a list
  Shared<Json> more;

  bool isFrozen() const { return frozen->is_array() && ! frozen->empty(); }
  const Json* source (std::string_view kind) const { for (const auto& [t, s] : sources) if (t == kind) return s.get(); return nullptr; }
  const Clip* clip (std::string_view clipId) const { for (const auto& k : clips) if (k.id == clipId) return &k; return nullptr; }
  Clip* clip (std::string_view clipId) { for (auto& k : clips) if (k.id == clipId) return &k; return nullptr; }
  bool lane (std::string_view laneId) const; // whether automation moves it
  /* The drums of a track that a drum machine plays, as its settings have them, or nothing. */
  const Json& drums() const;
  const Json* drum (std::string_view drumId) const;
  bool operator== (const Track&) const;
};

/* A strip is a track, a bus, or a single drum of a track, which is written "track/drum". Nothing is the master. */
struct Place {
  std::string track, drum;
  Place (std::string_view strip) : track (strip.substr (0, strip.find ('/'))), drum (strip.find ('/') == strip.npos ? std::string_view() : strip.substr (strip.find ('/') + 1)) {}
  Place (std::string t, std::string d) : track (std::move (t)), drum (std::move (d)) {}
  std::string id() const { return drum.empty() ? track : track + "/" + drum; }
  /* How the lanes of its effects begin among those of the track. */
  std::string lanes() const { return drum.empty() ? std::string() : "snd.drums." + drum + "."; }
};

/* Whether the drums of a track have rows of their own. */
bool unfolded (const Track&);
void unfold (Track&, bool);
/* The drums of a track, as strips. */
std::vector<std::string> drumStrips (const Track&);

/* The color of the nth new track, as a project keeps it: 18 times the lightness plus the hue. See src/colors.js. */
int nthColor (int n);
/* That of the nth new bus, always from the dark row. Effects buses have none. */
int busColor (int n);

struct Loop { double start = 0, end = 0; bool on = false; bool has() const { return end > start; } bool operator== (const Loop&) const = default; };

struct Song {
  static constexpr const char* UNNAMED = "Untitled";

  std::string id = newId(), name = UNNAMED;
  double volume = .8;  // the master fader, as a gain
  double bpm = 120;    // quarter notes a minute
  std::vector<Sign> meter { {} };
  Loop loop;
  int dyed = 0, dyedBuses = 0; // how many tracks have taken a color, and how many buses
  std::vector<Shared<Track>> tracks, buses;
  std::vector<Fx> effects; // of the master
  Shared<Json> lanes;
  Shared<Json> more;       // cues, mastering, and whatever a newer version has added

  /* Reads what `json` gave, or the Chrome version. Throws std::runtime_error where nothing can be made of it. */
  static Song from (const Json&);
  Json json() const;

  Meter bars() const { return Meter (meter, bpm); }
  double beat() const { return 60 / bpm; }
  double end() const;      // where the last block ends
  int clips() const;
  bool operator== (const Song&) const;

  // ----- by id, or null
  const Track* track (std::string_view) const;  // a track, and not a bus
  const Track* strip (std::string_view) const;  // either
  Track* edit (std::string_view);               // either, to change it
  Json* editDrum (const std::string& strip);    // the settings of a single drum, as "track/drum"
  int place (std::string_view) const;           // of a track among the tracks, or -1
  struct Found { const Track* track; const Clip* clip; };
  std::optional<Found> find (std::string_view clip) const;

  bool has (std::string_view strip) const;        // a track, a bus or a single drum
  std::string stripName (std::string_view) const; // "Master" for none
};

} // namespace daw::edit
