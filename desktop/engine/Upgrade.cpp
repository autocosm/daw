#include "Upgrade.h"
#include "Catalog.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <set>

namespace daw {
namespace {

std::string word (const Json& d, const char* key, std::string other = {}) { const auto it = d.find (key); return it != d.end() && it->is_string() ? it->get<std::string>() : other; }
double number (const Json& d, const char* key, double other = 0) { const auto it = d.find (key); return it != d.end() && it->is_number() ? it->get<double>() : other; }

// ---------- EQ: `update` in src/effects.js

constexpr size_t HALF = 6; // from one half of a split node to the other
constexpr std::array<size_t, 4> NODES { 2, 3, 4, 5 };
const std::vector<std::pair<std::string, size_t>> FIXED { { "lowcut", 0 }, { "lowshelf", 1 }, { "highshelf", 6 }, { "highcut", 7 } };

const Json& flat() { return Schema::catalog().at ("effects").at ("eq").at ("bands").at ("flat"); }

std::string first (const std::string& place) { return place == "right" ? "left" : place == "side" ? "mid" : place; }
bool isRound (const Json& b) { const auto t = word (b, "type"); return t == "bell" || t == "notch"; }
bool works (const Json& b) {
  const auto t = word (b, "type");
  return b.at ("on").get<bool>() && ((t != "bell" && ! t.ends_with ("shelf")) || std::abs (number (b, "gain")) > .01 || number (b, "duck") > 0);
}
/* A band as saved, with anything missing or impossible as in `standard`. */
Json clean (const Json& s, const Json& standard) {
  static const std::map<std::string, std::pair<double, double>> ranges { { "freq", { 20, 20000 } }, { "gain", { -24, 24 } }, { "q", { .1, 30 } }, { "duck", { 0, 24 } }, { "threshold", { -60, 0 } }, { "attack", { .001, .2 } }, { "release", { .02, 1 } } };
  static const std::set<std::string> types { "lowcut", "lowshelf", "bell", "notch", "highshelf", "highcut" }, places { "both", "left", "right", "mid", "side" };
  Json out = standard;
  if (s.is_object()) for (auto& [k, v] : out.items()) if (const auto it = s.find (k); it != s.end() && (v.is_number() ? it->is_number() : v.type() == it->type())) v = *it;
  if (! types.contains (word (out, "type"))) out["type"] = standard["type"];
  if (const double n = number (out, "slope"); n != 12 && n != 24 && n != 48) out["slope"] = 12;
  if (! places.contains (word (out, "place"))) out["place"] = "both";
  for (const auto& [k, r] : ranges) out[k] = std::clamp (number (out, k.c_str()), r.first, r.second);
  return out;
}

struct Saved { Json band; size_t at; };
struct Node { std::string mode; bool busy; std::array<std::optional<Saved>, 2> parts; size_t at; const Json& any() const { return (parts[0] ? parts[0] : parts[1])->band; } };

/* EQs from before the nodes had fixed kinds had eight bands of any kind. Returns the same sound as one of today, followed by another if there
   were more bands of one kind than fit. For a short while a split node could be a bell on one side and a notch on the other: those become two. */
std::vector<Json> equalizer (Json d) {
  const auto it = d.find ("bands");
  if (it == d.end() || ! it->is_array() || it->empty()) return { d };
  Json saved = *it;
  if (const auto key = word (d, "key"); ! key.empty()) { // before version 12, all bands listened to one track, in one way
    for (auto& s : saved) if (s.is_object() && number (s, "duck") > 0) {
      Json all = Json::object();
      if (const auto how = d.find ("ducking"); how != d.end() && how->is_object()) for (const auto* k : { "threshold", "attack", "release" }) if (how->contains (k) && (*how)[k].is_number()) all[k] = (*how)[k];
      all["key"] = key;
      all.update (s);
      s = all;
    }
    d["key"] = "";
    d["bands"] = saved;
  }
  const auto placeOf = [&] (size_t i) { return i < saved.size() && saved[i].is_object() ? word (saved[i], "place", "both") : std::string ("both"); };
  const auto typeOf = [&] (size_t i) { return i < saved.size() && saved[i].is_object() ? word (saved[i], "type") : std::string(); };
  const bool mixed = saved.size() > 8 && std::ranges::any_of (NODES, [&] (size_t i) { return placeOf (i) != "both" && typeOf (i) != typeOf (i + HALF); });
  if (saved.size() > 8 && ! mixed) return { d };

  std::vector<Saved> list, extra;
  for (size_t i = 0; i < std::min (saved.size(), flat().size()); i++) list.push_back ({ clean (saved[i], flat()[i]), i });
  Json bands = flat();
  const auto rank = [] (const Json& b) { const auto p = first (word (b, "place")); return p == "left" ? 0 : p == "mid" ? 1 : 2; };
  const auto before = [&] (const Saved& a, const Saved& b) { const bool x = works (a.band), y = works (b.band); return x != y ? (x ? -1 : 1) : rank (a.band) - rank (b.band); };
  for (const auto& [type, place] : FIXED) {
    std::vector<Saved> all;
    for (const auto& b : list) if (word (b.band, "type") == type) all.push_back (b);
    std::ranges::stable_sort (all, [&] (const Saved& a, const Saved& b) { const int n = before (a, b); return n ? n < 0 : a.at == place && b.at != place; });
    if (! all.empty()) bands[place] = all[0].band;
    for (size_t i = 1; i < all.size(); i++) if (works (all[i].band)) extra.push_back (all[i]);
  }

  // numbered nodes: what works on the left pairs up with what works on the right, and mid with side
  const auto far = [] (const Json& a, const Json& b) { return std::abs (std::log (number (a, "freq") / number (b, "freq"))); };
  std::vector<Node> nodes;
  std::vector<Saved> numbered;
  for (const auto& b : list) if (isRound (b.band)) numbered.push_back (b);
  std::ranges::stable_sort (numbered, [&] (const Saved& a, const Saved& b) { return before (a, b) < 0; });
  for (const auto& b : numbered) {
    const auto place = word (b.band, "place"), mode = first (place);
    const size_t half = place == mode ? 0 : 1;
    const bool busy = works (b.band);
    Node* mate = nullptr;
    if (mode != "both") for (auto& n : nodes) if (n.mode == mode && n.busy == busy && ! n.parts[half] && word (n.parts[1 - half]->band, "type") == word (b.band, "type"))
      if (! mate || far (n.parts[1 - half]->band, b.band) < far (mate->parts[1 - half]->band, b.band)) mate = &n;
    if (mate) { mate->parts[half] = b; continue; }
    Node n { mode, busy, {}, b.at };
    n.parts[half] = b;
    nodes.push_back (std::move (n));
  }
  std::vector<size_t> open (NODES.begin(), NODES.end());
  const auto use = [&] (const Node& n, size_t i) {
    std::erase (open, i);
    Json still = flat()[i]; // does nothing
    still["freq"] = n.any()["freq"];
    if (word (n.any(), "type") == "notch") { still["type"] = "notch"; still["on"] = false; }
    bands[i] = n.parts[0] ? n.parts[0]->band : still;
    bands[i]["place"] = n.mode;
    if (n.mode != "both") { bands[i + HALF] = n.parts[1] ? n.parts[1]->band : still; bands[i + HALF]["place"] = n.mode == "left" ? "right" : "side"; }
  };
  const auto another = [&] (const char* name, const std::vector<Saved>& of, bool fresh = true) {
    Json x = d, all = Json::array();
    for (const auto& b : of) all.push_back (b.band);
    if (fresh) { x["id"] = word (d, "id") + name; x["preset"] = ""; x["gain"] = 0; }
    x["bands"] = all;
    return equalizer (x);
  };
  const auto busyOnes = (size_t) std::ranges::count_if (nodes, &Node::busy);
  if (! extra.empty() || busyOnes > NODES.size()) { // left and right come before mid and side, so if there are two EQs, those move to the second
    std::vector<Saved> later, sooner;
    for (const auto& b : list) (works (b.band) && first (word (b.band, "place")) == "mid" ? later : sooner).push_back (b);
    if (! later.empty() && std::ranges::any_of (sooner, [] (const Saved& b) { return works (b.band) && first (word (b.band, "place")) == "left"; })) {
      auto out = another ("", sooner, false);
      for (auto& x : another ("-ms", later)) out.push_back (std::move (x));
      return out;
    }
  }
  std::vector<const Node*> later;
  size_t kept = 0;
  for (const auto& n : nodes) if (n.busy) {
    if (kept++ >= NODES.size()) { for (const auto& p : n.parts) if (p) extra.push_back (*p); }
    else if (std::ranges::find (open, n.at) != open.end()) use (n, n.at);
    else later.push_back (&n);
  }
  for (const auto* n : later) use (*n, *std::ranges::min_element (open, {}, [&] (size_t i) { return far (flat()[i], n->any()); }));
  for (const auto& n : nodes) if (! n.busy && std::ranges::find (open, n.at) != open.end()) use (n, n.at);
  std::vector<Json> out { d };
  out[0]["bands"] = bands;
  if (! extra.empty()) for (auto& x : another ("-2", extra)) out.push_back (std::move (x));
  return out;
}

// ---------- Width: version 23 of the project had three ranges

const std::map<std::string, std::string, std::less<>> WIDTH { { "low", "width1" }, { "mid", "width2" }, { "high", "width3" }, { "lowSplit", "split1" }, { "highSplit", "split2" } };

Json width (Json d) {
  const auto p = d.find ("params");
  if (p == d.end() || ! p->is_object() || ! p->contains ("lowSplit")) return d;
  Json now { { "bands", 3 } };
  for (const auto& [was, is] : WIDTH) if (p->contains (was)) now[is] = (*p)[was];
  if (p->contains ("all")) now["all"] = (*p)["all"];
  if (word (d, "preset") != "Neutral") d["preset"] = "";
  d["params"] = now;
  return d;
}

}

std::vector<Json> upgraded (const Json& effect) {
  const auto type = effect.is_object() ? word (effect, "type") : std::string();
  if (type == "eq") return equalizer (effect);
  if (type == "width") return { width (effect) };
  return { effect };
}
std::string renamed (const Json& effect, const std::string& setting) {
  if (effect.is_object() && word (effect, "type") == "width") if (const auto it = WIDTH.find (setting); it != WIDTH.end()) return it->second;
  return setting;
}

} // namespace daw
