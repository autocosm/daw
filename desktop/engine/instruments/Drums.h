#pragma once
#include "Instrument.h"

namespace daw::inst {

/* The drum machine, for whoever has to know where its drums go. See Drums.cpp. */
class Drums final : public Instrument {
public:
  Drums (Hand&, Files);
  ~Drums() override;
  void load (const Json&) override;
  void apply (std::string_view id) override;
  void move (std::string_view key, const Value&) override;
  void moved (std::string_view group, const std::vector<std::string>& keys) override;
  bool struck (const How&) const override { return true; }
  VoicePtr start (int note, double velocity, double t, const How&) override;
  /* Where a drum comes out by itself, after its volume or before it. */
  Node* way (const std::string& pad, bool pre);
  // ----- for effects of single drums, see Kit.h. All before it plays, and nullptr for one that is not there
  Node* sound (const std::string& pad);                // what it plays, before its pan. Nothing else may take that
  bool mono (const std::string& pad) const;            // whether that is the same on both sides
  void place (const std::string& pad, Node& last);     // its pan gets this instead of what it plays
  void listen (const std::string& pad);                // somebody reacts to it, so it plays on unheard while it is muted
  Node* out (const std::string& pad);                  // after its volume, for a meter
  /* Turns what the strip of a drum has, at once where no automation moves it. */
  struct Strip { std::optional<double> volume, pan; };
  void strip (const std::string& pad, const Strip&, int64_t frame);
private:
  struct Pad;
  Pad* find (std::string_view id) const;
  bool open (const Pad&) const;
  void apply (Pad&);
  const Files files;
  std::vector<std::unique_ptr<Pad>> pads;
};

} // namespace daw::inst
