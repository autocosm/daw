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
private:
  struct Pad;
  void apply (Pad&);
  const Files files;
  std::vector<std::unique_ptr<Pad>> pads;
};

} // namespace daw::inst
