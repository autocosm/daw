#pragma once
/* A setting as somebody turns it: how far its knob is for a value, and how the value reads and is typed. Ported from src/controls.js. All text
   is UTF-8. */
#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <vector>

namespace daw::edit {

struct Dial {
  std::string id, group, label, shorter, unit;
  double standard = 0, min = 0, max = 1, step = 0;
  enum class Curve { even, log, fader } curve = Curve::even;
  bool bipolar = false;
  int digits = 0;
  std::string top, none;          // what its highest and its lowest place read as, where those mean something else
  std::vector<std::string> names; // of the values 0, 1, …

  double position (double value) const; // from 0 to 1
  double value (double position) const;
  std::string say (double value) const;
  /* Reads what somebody types: "2.5k", "-3 dB", "40 ms", "30 L". */
  std::optional<double> read (const std::string&) const;

  static Dial from (const nlohmann::ordered_json&); // as the catalog has it
  static const Dial volume, send, pan;
};

/* "C#4" for a MIDI note. */
std::string noteName (int note);
/* A time as minutes, seconds and thousandths. */
std::string clock (double seconds);

} // namespace daw::edit
