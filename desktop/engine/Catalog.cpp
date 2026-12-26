#include "Catalog.h"
#include "DawData.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <stdexcept>

namespace daw {

using Json = nlohmann::ordered_json;

namespace {
  /* Choices are words, but some are numbers or yes and no in a file. */
  Value choice (const Json& v) {
    if (v.is_string()) return { 0, v.get<std::string>() };
    if (v.is_boolean()) return { v.get<bool>() ? 1. : 0., v.get<bool>() ? "true" : "false" };
    return { v.get<double>(), v.dump() };
  }
}

Value Setting::read (const Json& v) const {
  if (words) return v.is_string() ? Value { 0, v.get<std::string>() } : standard;
  if (! choices.empty()) {
    if (! v.is_primitive() || v.is_null()) return standard;
    auto x = choice (v);
    return std::ranges::find (choices, x.text) != choices.end() ? x : standard;
  }
  return v.is_number() ? Value { std::clamp (v.get<double>(), min, max), {} } : standard;
}

int Schema::find (std::string_view id) const { const auto it = places.find (id); return it == places.end() ? -1 : it->second; }

const Json& Schema::catalog() {
  static const Json all = Json::parse (DawData::catalog_json, DawData::catalog_json + DawData::catalog_jsonSize);
  return all;
}

Setting Schema::setting (const Json& d) {
  Setting x;
  x.id = d.at ("id"); x.label = d.value ("label", ""); x.min = d.value ("min", -1e9); x.max = d.value ("max", 1e9);
  const auto curve = d.value ("curve", "");
  x.log = curve == "log"; x.fader = curve == "fader";
  x.step = d.value ("step", 0.); x.fixed = d.value ("fixed", false); x.hidden = d.value ("hidden", false); x.late = d.value ("late", false);
  if (const auto options = d.find ("options"); options != d.end()) for (const auto& o : *options) x.choices.push_back (choice (o[0]).text);
  x.words = d.at ("def").is_string() && x.choices.empty();
  x.standard = d.at ("def").is_number() && x.choices.empty() ? Value { d.at ("def").get<double>(), {} } : choice (d.at ("def"));
  return x;
}

const Schema& Schema::of (const char* part, std::string_view type) {
  static std::mutex lock;
  static std::map<std::string, Schema> all;
  const std::scoped_lock hold (lock);
  const auto [it, fresh] = all.try_emplace (std::string (part) + "." + std::string (type));
  auto& s = it->second;
  if (! fresh) return s;
  const auto& list = catalog().at (part);
  const auto found = list.find (std::string (type));
  if (found == list.end()) return s;
  if (const auto settings = found->find ("settings"); settings != found->end()) for (const auto& d : *settings) {
    Setting x = setting (d);
    s.places.emplace (x.id, (int) s.all.size());
    s.all.push_back (std::move (x));
  }
  if (const auto presets = found->find ("presets"); presets != found->end()) for (const auto& p : *presets) s.presets.emplace_back (p.at ("name").get<std::string>(), p.value ("params", Json::object()));
  return s;
}
const Schema& Schema::effect (std::string_view type) { return of ("effects", type); }
const Schema& Schema::source (std::string_view type) { return of ("sources", type); }

void Settings::read (const Json& params) {
  for (size_t i = 0; i < values.size(); i++) {
    const auto& s = schema->all[i];
    const auto it = params.is_object() ? params.find (s.id) : params.end();
    values[i] = params.is_object() && it != params.end() ? s.read (*it) : s.standard;
  }
}
void Settings::take (const Json& params) {
  if (params.is_object()) for (const auto& [id, v] : params.items()) if (const int i = schema->find (id); i >= 0) {
    auto s = schema->all[(size_t) i];
    s.standard = values[(size_t) i];
    values[(size_t) i] = s.read (v);
  }
}
const Value& Settings::at (std::string_view id) const {
  const int i = schema->find (id);
  if (i < 0) throw std::out_of_range ("There is no setting " + std::string (id));
  return values[(size_t) i];
}

} // namespace daw
