#pragma once
/* What somebody can do to buses, sends and effects, from wherever it is asked for: the Mixer, the views of a strip and the menus. It says what it did.
   See edit/Routes.h for how. */
#include "../edit/Routes.h"
#include "Host.h"

namespace ui {

class Routing {
public:
  using Strips = std::vector<std::string>;
  explicit Routing (Host& h) : host (h) {}
  std::function<void (const std::string& strip, const std::string& effect)> opened; // shows the effects of a strip, and this one if there is one
  std::function<void (const std::string& bus)> made;                                // shows a new bus in the Mixer

  /* The strips that are marked, if there are several. */
  Strips several() const;

  // ---------- buses and sends
  void newBus (const Strips&);
  void newEffectsBus (const std::string& effect, const Strips&);
  /* Asks first. */
  void removeBus (const std::string& id);
  void fold (const std::string& track); // shows or hides its drums. No step for undo
  void playInto (const std::string& strip, const std::string& bus);
  /* When the strip is marked along with others, they all send. */
  void send (const std::string& strip, const std::string& bus);
  void unsend (const std::string& strip, const std::string& bus);
  void outputs (const std::string& strip, juce::Component& under); // the menus
  void sends (const std::string& strip, juce::Component& under);
  /* A line for each effects bus, ticked when all of these send to it. */
  void sendItems (juce::PopupMenu&, const Strips&);
  void sendMenu (const std::string& strip, const std::string& bus);
  void effectsBuses (juce::Component& under);

  // ---------- effects
  void open (const std::string& strip, const std::string& effect = {}) { if (opened) opened (strip, effect); }
  void add (const std::string& strip, const std::string& type);
  void remove (const std::string& strip, const std::string& effect);
  void flip (const std::string& strip, const std::string& effect); // on or off
  /* To a place in the chain of a strip, counted without it. */
  void move (const std::string& strip, const std::string& effect, const std::string& to, int at);
  /* Up or down by one. */
  void shift (const std::string& strip, const std::string& effect, int by);
  /* A strip to another place among its own kind, counted without it. */
  void place (const std::string& strip, int to);
  void shift (const std::string& strip, int by);
  void effects (const std::string& strip, juce::Component& under);
  /* `across` where the chain goes from left to right, and not down. */
  void effectMenu (const std::string& strip, const std::string& effect, bool across = true);

private:
  juce::String name (const std::string& strip) const { return str (host.desk().song().stripName (strip)); }
  juce::String names (const Strips&) const;
  int placeOf (const std::string& strip, const std::string& effect) const;
  Host& host;
};

} // namespace ui
