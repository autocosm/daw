#pragma once
/* The settings and presets of every instrument and effect, as in shared/catalog.json, which is made from the Chrome version. */
#include <nlohmann/json.hpp>

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace daw {

/* What a setting is at: a number, or one of some choices, by its name. */
struct Value {
  double number = 0;
  std::string text;
  bool operator== (const Value&) const = default;
};

struct Setting {
  std::string id, label;
  Value standard;
  double min = 0, max = 1;
  double step = 0;    // 0 for none
  bool log = false;   // its knob turns by ratios, not by steps of one size
  bool fader = false; // its knob is finer towards the top
  bool words = false; // any text at all
  bool fixed = false; // stays the same through a song
  bool hidden = false, late = false;
  std::vector<std::string> choices;
  /* A value from a file, or what it is by itself when that is impossible. */
  Value read (const nlohmann::ordered_json&) const;
};

class Schema {
public:
  std::vector<Setting> all;
  std::vector<std::pair<std::string, nlohmann::ordered_json>> presets; // name and settings
  int find (std::string_view id) const;
  static const Schema& effect (std::string_view type);  // an empty one if there is none by that name
  static const Schema& source (std::string_view type);
  static Setting setting (const nlohmann::ordered_json&); // as the catalog describes it
  static const nlohmann::ordered_json& catalog();
private:
  static const Schema& of (const char* part, std::string_view type);
  std::map<std::string, int, std::less<>> places;
};

/* The settings of one effect or instrument. */
class Settings {
public:
  explicit Settings (const Schema& s) : schema (&s) { for (const auto& x : s.all) values.push_back (x.standard); }
  void read (const nlohmann::ordered_json& params);
  void take (const nlohmann::ordered_json& params); // the same, but what is missing stays as it is
  double operator[] (std::string_view id) const { return at (id).number; }
  const std::string& text (std::string_view id) const { return at (id).text; }
  bool is (std::string_view id, std::string_view choice) const { return at (id).text == choice; }
  bool has (std::string_view id) const { return schema->find (id) >= 0; }
  const Value& at (std::string_view id) const;
  void set (std::string_view id, Value v) { if (const int i = schema->find (id); i >= 0) values[(size_t) i] = std::move (v); }
  void set (std::string_view id, double v) { set (id, Value { v, {} }); }
  const Schema* schema;
private:
  std::vector<Value> values;
};

} // namespace daw
