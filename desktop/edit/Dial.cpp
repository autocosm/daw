#include "Dial.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace daw::edit {

namespace {
  const std::string MINUS = "\u2212";
  /* As a browser writes a number: only the digits that it needs, with a real minus sign. */
  std::string fixed (double v, int places, bool trim) {
    char text[64];
    if (places == 0) v = std::floor (v + .5);
    std::snprintf (text, sizeof text, "%.*f", places, std::nextafter (std::abs (v), 1e30)); // a half goes up, also where it is one exactly
    if (std::strtod (text, nullptr) == 0) v = 0;
    std::string s = text;
    if (trim && s.find ('.') != std::string::npos) { while (s.back() == '0') s.pop_back(); if (s.back() == '.') s.pop_back(); }
    return v < 0 ? MINUS + s : s;
  }
  std::string brief (double x) { return std::abs (x) < 10 ? fixed (x, 1, true) : fixed (x, 0, true); }
  std::string lower (std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c = (char) (c + 32); return s; }
  bool has (const std::string& s, const char* part) { return s.find (part) != std::string::npos; }
}

double Dial::position (double v) const {
  if (max <= min) return 0;
  v = std::clamp (v, min, max);
  return curve == Curve::fader ? 1 - std::sqrt ((max - v) / (max - min)) : curve == Curve::log ? std::log (v / min) / std::log (max / min) : (v - min) / (max - min);
}
double Dial::value (double x) const {
  x = std::clamp (x, 0., 1.);
  const double v = curve == Curve::fader ? max - (max - min) * (1 - x) * (1 - x) : curve == Curve::log ? min * std::pow (max / min, x) : min + x * (max - min);
  return step > 0 ? std::floor (v / step + .5) * step : v;
}

std::string Dial::say (double v) const {
  const std::string sign = bipolar && v > 0 ? "+" : "";
  if (! top.empty() && v >= max) return top;
  if (! none.empty() && v <= min) return none;
  if (! names.empty()) return names[(size_t) std::clamp ((int) std::lround (v), 0, (int) names.size() - 1)];
  if (digits > 0 && v < 10) return fixed (v, digits, true) + " " + unit;
  if (unit == "%") return fixed (v * 100, 0, true) + "%";
  if (unit == "s") return v < .9995 ? (v < .01 ? fixed (v * 1000, 1, true) : fixed (v * 1000, 0, true)) + " ms" : fixed (v, 2, false) + " s";
  if (unit == "Hz") return v >= 1000 ? fixed (v / 1000, 1, false) + " kHz" : brief (v) + " Hz";
  if (unit == "\u00b0") return sign + fixed (v, 0, true) + unit;
  if (unit == "ms") return sign + fixed (v, std::abs (v) < 10 ? 2 : 1, true) + " ms";
  if (unit == "ct" || unit == "st" || unit == "oct" || unit == "dB") return sign + brief (v) + " " + unit;
  if (unit == ":1") return fixed (v, 1, true) + ":1";
  if (unit == "q") return fixed (v, v < 10 ? 2 : 1, false);
  if (unit == "vol" || unit == "level") {
    const std::string end = unit == "vol" ? " dB" : "";
    return v <= -60 ? MINUS + "\u221e" + end : (v > .04 ? "+" : "") + brief (std::abs (v) < .05 ? 0 : v) + end;
  }
  if (unit == "pan") return std::abs (v) < .005 ? "Center" : fixed (std::abs (v) * 100, 0, true) + (v < 0 ? " L" : " R");
  if (unit == "\u00d7") return unit + fixed (v, 1, true);
  if (unit == "note") return noteName ((int) std::lround (v));
  return sign + brief (v);
}

std::optional<double> Dial::read (const std::string& typed) const {
  auto t = lower (typed);
  t.erase (0, std::min (t.find_first_not_of (" \t"), t.size()));
  while (! t.empty() && (t.back() == ' ' || t.back() == '\t')) t.pop_back();
  if (! names.empty()) { for (size_t i = 0; i < names.size(); i++) if (lower (names[i]) == t) return (double) i; return {}; }
  for (size_t at; (at = t.find (MINUS)) != std::string::npos; ) t.replace (at, MINUS.size(), "-");
  std::ranges::replace (t, ',', '.');
  if ((unit == "vol" || unit == "level") && has (t, "\u221e")) return min;
  size_t i = 0;
  if (i < t.size() && (t[i] == '+' || t[i] == '-')) i++;
  const auto first = i;
  while (i < t.size() && ((t[i] >= '0' && t[i] <= '9') || (t[i] == '.' && t.find ('.') == i))) i++;
  if (i == first || t.substr (first, i - first) == ".") return unit == "pan" && ! t.empty() && t[0] == 'c' ? std::optional (0.) : std::nullopt;
  double v = 0, place = 0;
  for (size_t k = first; k < i; k++) { if (t[k] == '.') { place = 1; continue; } if (place > 0) { place /= 10; v += (t[k] - '0') * place; } else v = v * 10 + (t[k] - '0'); } // whatever the computer's language takes for a point
  if (t[0] == '-') v = -v;
  const auto rest = t.substr (std::min (t.size(), t.find_first_not_of (' ', i)));
  if (! rest.empty() && rest[0] == 'k') v *= 1000;
  if (unit == "%") v /= 100;
  if (unit == "s" && (has (t, "ms") || (! has (t, "s") && v > max))) v /= 1000;
  if (unit == "pan") v = std::abs (v) / 100 * (has (t, "l") || (v < 0 && ! has (t, "r")) ? -1 : 1);
  if (step > 0) v = std::floor (v / step + .5) * step;
  return std::clamp (v, min, max);
}

Dial Dial::from (const nlohmann::ordered_json& d) {
  Dial x;
  const auto text = [&] (const char* k) { const auto it = d.find (k); return it != d.end() && it->is_string() ? it->get<std::string>() : std::string(); };
  const auto number = [&] (const char* k, double other) { const auto it = d.find (k); return it != d.end() && it->is_number() ? it->get<double>() : other; };
  x.id = text ("id"); x.group = text ("group"); x.label = text ("label"); x.shorter = text ("short"); x.unit = text ("unit");
  x.standard = number ("def", 0); x.min = number ("min", 0); x.max = number ("max", 1); x.step = number ("step", 0); x.digits = (int) number ("digits", 0);
  x.curve = text ("curve") == "log" ? Curve::log : text ("curve") == "fader" ? Curve::fader : Curve::even;
  if (const auto it = d.find ("bipolar"); it != d.end() && it->is_boolean()) x.bipolar = it->get<bool>();
  x.top = text ("top"); x.none = text ("none");
  if (const auto it = d.find ("names"); it != d.end() && it->is_array()) for (const auto& n : *it) if (n.is_string()) x.names.push_back (n.get<std::string>());
  return x;
}
const Dial Dial::volume { "volume", "Channel", "Volume", "", "vol", 0, -60, 6, 0, Curve::fader, false, 0, "", "", {} };
const Dial Dial::send { "send", "Channel", "Send", "", "vol", -12, -60, 6, 0, Curve::fader, false, 0, "", "", {} };
const Dial Dial::pan { "pan", "Channel", "Pan", "", "pan", 0, -1, 1, 0, Curve::even, true, 0, "", "", {} };

std::string noteName (int n) { static const char* const names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return names[((n % 12) + 12) % 12] + std::to_string (n / 12 - 1); }
std::string clock (double s) {
  s = std::max (0., s);
  const auto ms = (long long) std::floor (s * 1000 + 1e-6);
  char text[48];
  std::snprintf (text, sizeof text, "%lld:%02lld.%03lld", ms / 60000, ms / 1000 % 60, ms % 1000);
  return text;
}

} // namespace daw::edit
