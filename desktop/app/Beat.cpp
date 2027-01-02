#include "Beat.h"
#include "Shell.h"

namespace ui {

using namespace daw::edit;
using daw::Json;

namespace {
  juce::String s_ (size_t n, const char* one, const char* many) { return n == 1 ? juce::String (one) : juce::String ((int) n) + many; }
  bool builtIn (const juce::String& name) { return std::ranges::any_of (drums::kits(), [&] (const auto& k) { return str (k).equalsIgnoreCase (name); }); }
}

/* Asks for the name of a kit, and says what becomes of it. */
struct KitSheet : Sheet {
  KitSheet (Beat& b, const juce::String& name_, std::function<bool (juce::String)> f) : Sheet ("Save the kit", 410), beat (b), keep (std::move (f)) {
    say ("Saves the sound, volume, pan, pitch and decay of every drum, for all your projects on this computer. Steps, outputs and sends stay with this project.");
    row ("Name", { { &field (name, "Name of the kit", name_), 0 } });
    row ({}, { { &state, 0 } }, 20);
    state.setFont (font (12)); state.setMinimumHorizontalScale (.9f);
    button ("Cancel", [this] { cancel(); });
    go = &button ("Save", [this] { save(); }, true);
    name.onTextChange = [this] { look(); };
    typed (name);
    look();
  }
  void appeared() override { name.grabKeyboardFocus(); name.selectAll(); }
  void look() {
    const auto n = name.getText().trim();
    const auto had = beat.kits.find (n.toStdString());
    const bool taken = builtIn (n);
    go->setEnabled (n.isNotEmpty() && ! taken); go->setButtonText (had ? "Replace" : "Save");
    state.setText (taken ? juce::String ("That is the name of a built-in kit. Choose another one.") : had ? "This replaces your kit " + str (*had) + "." : juce::String(), juce::dontSendNotification);
  }
  void save() {
    const auto n = name.getText().trim();
    if (n.isEmpty() || builtIn (n)) return;
    if (keep (n)) { done(); return; }
    state.setText ("The kit could not be saved in the app\u2019s folder."_u, juce::dontSendNotification);
  }
  Beat& beat;
  std::function<bool (juce::String)> keep;
  juce::TextEditor name;
  juce::Label state;
  Press* go = nullptr;
};

Beat::Beat (Host& h, const juce::File& f) : kits (f), host (h) {}

// ---------- what is edited
std::vector<const Track*> Beat::groups() const { std::vector<const Track*> out; for (const auto& t : host.desk().song().tracks) if (t->type == "drums") out.push_back (t.get()); return out; }
std::string Beat::blockOf (const Track& t) const {
  const auto& d = host.desk();
  std::vector<const Clip*> own;
  for (const auto& k : t.clips) if (! k.sound) own.push_back (&k);
  if (own.empty()) return {};
  std::ranges::stable_sort (own, {}, [] (const Clip* k) { return k->start; });
  const auto find = [&] (auto f) { const auto it = std::ranges::find_if (own, f); return it == own.end() ? nullptr : *it; };
  if (! d.blocks().empty()) if (const auto* k = find ([&] (const Clip* c) { return c->id == d.blocks().back(); })) return k->id;
  const double at = d.player.position();
  if (const auto* k = find ([&] (const Clip* c) { return at >= c->start && at < c->end(); })) return k->id;
  return own[0]->id;
}
void Beat::sync() {
  const auto all = groups();
  const auto is = [&] (const std::string& id) { return std::ranges::any_of (all, [&] (const auto* t) { return t->id == id; }); };
  const auto was = track_;
  if (const auto& now = host.desk().track(); is (now)) track_ = now; else if (! is (track_)) track_ = all.empty() ? std::string() : all.front()->id;
  const auto* g = group();
  if (! g) { clip.clear(); between.reset(); return; }
  if (track_ != was) between.reset();
  if (between && g->clip (between->id)) between.reset(); // it is in the song now
  if (between) return;
  if (const auto* k = clip.empty() ? nullptr : g->clip (clip); ! k || k->sound) { clip = blockOf (*g); if (const auto* b = block()) spot = b->start; }
}
const Clip& Beat::sketch() const {
  const auto& d = host.desk();
  const auto& g = *group();
  const double start = d.song().bars().where (d.player.position()).start;
  if (! sketched || of != g.id || (! held && sketched->start != start)) { sketched = drums::fresh (d.song(), g, start); of = g.id; }
  return *sketched;
}
const Clip* Beat::block() const {
  const auto* g = group();
  if (! g) return nullptr;
  if (between) return &*between;
  const auto* k = clip.empty() ? nullptr : g->clip (clip);
  return k ? k : &sketch();
}
bool Beat::draft() const { const auto* g = group(); const auto* k = block(); return ! g || ! k || ! g->clip (k->id); }
const std::vector<drums::Lettered>& Beat::patterns() const {
  const auto& all = host.desk().song().tracks;
  const auto it = std::ranges::find (all, track_, [] (const auto& t) -> const std::string& { return t->id; });
  if (it == all.end()) letters.clear(); else if (! it->same (seen)) { seen = *it; letters = drums::patterns (**it); }
  return letters;
}
std::string Beat::letter() const { const auto* k = block(); if (k) for (const auto& x : patterns()) if (x.clip == k->id) return x.letter; return {}; }
size_t Beat::alike() const { const auto l = letter(); return l.empty() ? 0 : (size_t) std::ranges::count (patterns(), l, &drums::Lettered::letter); }
void Beat::go (const std::string& track, const std::string& block_, std::optional<double> time) {
  track_ = track; clip = block_; between.reset();
  if (const auto* k = block()) spot = time.value_or (k->start);
  if (Place (host.desk().strip()).track != track) host.desk().show (track);
}
void Beat::begin (const Clip& k) { between = k; clip = k.id; spot = k.start; }

// ---------- steps
drums::Steps Beat::steps() const { return drums::stepsOf (host.desk().song(), *group(), *block(), grid); }
bool Beat::cold() { const auto* g = group(); if (! g || ! g->isFrozen()) return false; host.say (str (g->name) + " is frozen. Unfreeze it to change its drums."); return true; }
void Beat::edit (const std::function<void (drums::Steps&)>& f) {
  const auto* g = group();
  if (! g || cold()) return;
  rest (4000);
  const Clip k = *block();
  host.desk().change ([&] (Song& s) { drums::change (s, track_, k, grid, alone, f); });
  clip = k.id; sync();
}
void Beat::press() { from = *block(); held = true; rest (4000); host.desk().begin(); }
void Beat::drag (const std::function<void (drums::Steps&)>& f) { held = held && host.desk().holding(); if (! held) return; host.desk().keep ([&] (Song& s) { drums::change (s, track_, from, grid, alone, f); }); clip = from.id; }
void Beat::release() { if (! std::exchange (held, false)) return; rest (4000); if (host.desk().holding()) host.desk().end(); sync(); }
void Beat::hit (const std::string& strip, double velocity) {
  const Place at (strip);
  const auto* t = host.desk().song().track (at.track);
  const auto* p = t ? t->drum (at.drum) : nullptr;
  if (! p || t->isFrozen()) return;
  const int note = p->value ("note", 36);
  host.desk().player.hands.on (at.track, note, velocity, {});
  juce::Timer::callAfterDelay (120, [safe = juce::WeakReference<Beat> (this), track = at.track, note] { if (safe) safe->host.desk().player.hands.off (track, note, {}); });
}
void Beat::sample (int note, int step) {
  const auto* g = group();
  if (! g || g->isFrozen() || host.desk().player.playing()) return;
  const auto all = steps();
  std::string strip;
  for (const auto& p : g->drums()) if (p.value ("note", 36) == note) strip = g->id + "/" + p.value ("id", std::string());
  double first = -1;
  for (const auto& group_ : all.strikes (note)) if (all.stepOf ((*all.clip.notes)[group_[0]]) == step) for (const auto i : group_) {
    const auto& n = (*all.clip.notes)[i];
    if (first < 0) first = n.t;
    const int ms = juce::roundToInt ((n.t - first) * 1000);
    if (! ms) hit (strip, n.vel); else juce::Timer::callAfterDelay (ms, [safe = juce::WeakReference<Beat> (this), strip, v = n.vel] { if (safe) safe->hit (strip, v); });
  }
}
void Beat::fresh() {
  const auto* g = group();
  if (! g || cold()) return;
  auto& d = host.desk();
  const auto k = drums::fresh (d.song(), *g, drums::roomFor (d.song(), *g, d.player.position()));
  d.change ([&] (Song& s) { s.edit (track_)->clips.push_back (k); });
  go (track_, k.id); rest (4000);
}
void Beat::twice() {
  if (! group() || draft() || cold()) return;
  bool can = true;
  host.desk().change ([&] (Song& s) { can = drums::twice (s, track_, clip); });
  if (! can) host.say ("There is no room: another block follows this one.");
}
void Beat::clear() {
  if (! group() || draft() || cold()) return;
  edit ([] (drums::Steps& x) { x.clear(); });
  host.say ("Cleared the pattern. Undo brings it back.");
}
void Beat::repeat (const std::string& id) {
  const auto* g = group();
  const auto* k = g ? g->clip (id) : nullptr;
  if (! k || cold()) return;
  auto copy = *k;
  copy.id = newId(); copy.start = k->end();
  host.desk().change ([&] (Song& s) { s.edit (track_)->clips.push_back (copy); });
  go (track_, copy.id); rest (4000);
}
void Beat::drop (const std::string& id) {
  const auto* g = group();
  if (! g || ! g->clip (id) || cold()) return;
  const auto name = str (g->name);
  host.desk().change ([&] (Song& s) { std::erase_if (s.edit (track_)->clips, [&] (const Clip& c) { return c.id == id; }); });
  host.say ("Deleted a block of " + name + ". Undo brings it back.");
}

// ---------- drums
void Beat::add() {
  sync();
  const auto* g = group();
  if (! g || cold()) return;
  if (g->drums().size() >= (size_t) drums::MOST) { host.say ("A group of drums has up to 16."); return; }
  std::string id;
  host.desk().change ([&] (Step& s) { s.sounds.push_back (track_); }, [&] (Song& s) { id = drums::add (s, track_); });
  if (! id.empty()) host.desk().show (track_ + "/" + id);
}
void Beat::twin (const std::string& strip) {
  const Place at (strip);
  std::string id;
  host.desk().change ([&] (Step& s) { s.sounds.push_back (at.track); }, [&] (Song& s) { id = drums::twin (s, strip); });
  if (! id.empty()) host.desk().show (at.track + "/" + id);
}
void Beat::remove (const std::string& strip) {
  const Place at (strip);
  const auto* t = host.desk().song().track (at.track);
  if (! t || ! t->drum (at.drum)) return;
  if (t->drums().size() < 2) { host.say ("A drum machine needs at least one drum."); return; }
  const auto n = (size_t) drums::hitsOf (*t, at.drum);
  const auto who = str (host.desk().song().stripName (strip));
  host.sure ("Are you sure you want to delete " + who + "?", (n ? "Its " + s_ (n, "hit goes", " hits go") + " too." : juce::String ("It has no hits yet.")) + " Undo can bring it back until you close the app.", "Delete", [this, strip, track = at.track, who] {
    if (host.desk().change ([&] (Step& s) { s.sounds.push_back (track); }, [&] (Song& s) { drums::remove (s, strip); })) host.say ("Deleted " + who + ". Undo brings it back.");
  });
}
void Beat::newBus (const std::string& strip) {
  const Place at (strip);
  const auto& d = host.desk();
  const auto who = str (d.song().stripName (strip)), on = str (d.song().stripName (at.track));
  host.routing().newBus ({ strip });
  host.say (who + " now plays into a bus of its own, past the effects of " + on + ".");
}
void Beat::menu (const std::string& strip, std::function<void()> rename, juce::Component& under) {
  auto& d = host.desk();
  const Place at (strip);
  d.show (strip); sync();
  const auto* g = group();
  const auto* t = d.at (strip);
  const auto* pad = g ? g->drum (at.drum) : nullptr;
  if (! t || ! pad) return;
  const auto who = str (t->name);
  const int note = pad->value ("note", 36);
  const auto now = steps();
  const auto lifted = now.lift (note);
  const bool own = ! lifted.empty(), only = g->drums().size() < 2, frozen = g->isFrozen();
  const auto turn = [this, strip] (bool daw::Strip::* what) { return [this, strip, what] { host.desk().turn ([&] (Song& s) { turnStrip (s, strip, [&] (daw::Strip& x) { x.*what = ! (x.*what); }); }); }; };
  const auto act = [this] (std::function<void (drums::Steps&)> f) { return [this, f] { edit (f); }; };
  juce::PopupMenu m;
  m.addSectionHeader (who);
  if (rename) item (m, "Rename", {}, true, std::move (rename));
  item (m, "Color\u2026"_u, {}, true, [this, strip, safe = juce::Component::SafePointer<juce::Component> (&under)] { if (safe) host.colors (strip, *safe); });
  m.addSeparator();
  item (m, "Mute", {}, true, turn (&daw::Strip::mute), t->strip.mute);
  item (m, "Solo", {}, true, turn (&daw::Strip::solo), t->strip.solo);
  m.addSeparator();
  const char* views[] { "Show sound", "Show piano roll", "Show effects" };
  for (int i = 0; i < 3; i++) item (m, views[i], {}, show[i] != nullptr, [this, i, strip] { show[i] (strip); });
  m.addSeparator();
  item (m, "New bus for this drum", {}, true, [this, strip] { newBus (strip); });
  if (! t->to.empty()) item (m, "Play in " + str (g->name) + " again", {}, true, [this, strip] { host.routing().playInto (strip, {}); });
  host.routing().sendItems (m, { strip });
  m.addSeparator();
  item (m, "Split out as a MIDI track", {}, ! only && ! frozen, [this, strip] { host.freezer().split (strip, false); });
  item (m, "Split out as an audio track", {}, ! only && ! frozen, [this, strip] { host.freezer().split (strip, true); });
  m.addSeparator();
  juce::PopupMenu more;
  item (more, "Copy its steps", {}, own, [this, lifted, who] { copied = lifted; host.say ("Copied the steps of " + who + ". Paste them on any drum."); });
  item (more, "Paste steps", {}, copied && ! frozen, act ([this, note] (drums::Steps& x) { x.lay (note, *copied); }));
  more.addSeparator();
  item (more, "Shift steps left", {}, own && ! frozen, act ([note] (drums::Steps& x) { x.shift (note, -1); }));
  item (more, "Shift steps right", {}, own && ! frozen, act ([note] (drums::Steps& x) { x.shift (note, 1); }));
  more.addSeparator();
  for (const int n : { 1, 2, 4 }) item (more, n == 1 ? juce::String ("Fill every step") : "Fill every " + juce::String (n) + " steps", {}, ! frozen, act ([note, n] (drums::Steps& x) { x.fill (note, n); }));
  item (more, "Clear its steps", {}, own && ! frozen, act ([note] (drums::Steps& x) { x.lay (note, {}); }));
  m.addSubMenu ("Steps", more);
  m.addSeparator();
  item (m, "Duplicate the drum", {}, ! frozen && g->drums().size() < (size_t) drums::MOST, [this, strip] { twin (strip); });
  item (m, "Delete the drum\u2026"_u, {}, ! only && ! frozen, [this, strip] { remove (strip); });
  host.open (m, 220);
}

// ---------- kits
juce::String Beat::kit() const { const auto* g = group(); const auto* s = g ? g->source ("drums") : nullptr; return s && s->is_object() ? str (s->value ("preset", std::string())) : juce::String(); }
bool Beat::ownKit() const { const auto k = kit(); return k.isNotEmpty() && ! builtIn (k) && kits.find (k.toStdString()).has_value(); }
void Beat::useKit (const std::string& name) {
  const auto* g = group();
  if (! g || cold()) return;
  Json pads;
  if (! builtIn (str (name))) { pads = kits.open (name, host.desk().pool, host.desk().room()); if (! pads.is_array()) return; }
  int lost = 0;
  host.desk().change ([&] (Step& s) { s.sounds.push_back (track_); }, [&] (Song& s) { lost = drums::loadKit (s, track_, name, pads.is_array() ? &pads : nullptr); });
  host.say (str (name) + "." + (lost ? " Some hits have no drum in this kit and are silent." : "") + " Undo brings the last kit back.");
}
void Beat::keepKit() {
  const auto* g = group();
  if (! g || ! ask) return;
  const auto now = kit();
  ask (std::make_unique<KitSheet> (*this, now.isEmpty() ? str (g->name) : builtIn (now) ? "My " + now.substring (0, 1).toLowerCase() + now.substring (1) : now, [this, id = track_] (const juce::String& n) {
    const auto* t = host.desk().song().track (id);
    const auto name = n.toStdString();
    if (! t || ! kits.save (name, t->drums(), host.desk().pool)) return false;
    host.desk().turn ([&] (Song& s) { for (auto& [type, d] : s.edit (id)->sources) if (type == "drums") d.edit()["preset"] = name; });
    host.say ("Saved " + n + ". It is under Yours in the list of kits.");
    return true;
  }));
}
void Beat::forgetKit (const std::string& name) {
  host.sure ("Are you sure you want to delete the kit " + str (name) + "?", "Undo does not bring it back. Tracks that use it keep their drums.", "Delete", [this, name] {
    host.say (kits.remove (name) ? "Deleted the kit " + str (name) + "." : juce::String ("The kit could not be deleted."));
    if (host.desk().heard) host.desk().heard();
  });
}
void Beat::kitMenu (juce::Component& under) {
  juce::PopupMenu m;
  const auto now = kit();
  const auto line = [&] (const std::string& k) { item (m, str (k), {}, true, [this, k] { useKit (k); }, str (k) == now); };
  m.addSectionHeader ("Built in");
  for (const auto& k : drums::kits()) line (k);
  bool first = true;
  for (const auto& k : kits.names()) if (! builtIn (str (k))) { if (std::exchange (first, false)) m.addSectionHeader ("Yours"); line (k); }
  host.open (m, 170, &under);
}

} // namespace ui
