#include "Sound.h"
#include "../engine/instruments/Dls.h"
#include "../engine/instruments/Recordings.h"
#include "Beat.h"
#include "Shell.h"

namespace ui {

using namespace daw::edit;
using daw::Json;

namespace {
  constexpr int SIDE = 200, HEAD = 32, GAP = 6;
  using Bank = daw::inst::DlsBank;
  using daw::inst::Recordings;
  std::string text (const Json& o, const char* key) { if (! o.is_object()) return {}; const auto it = o.find (key); return it != o.end() && it->is_string() ? it->get<std::string>() : std::string(); }
  bool yes (const Json& o, const char* key) { if (! o.is_object()) return false; const auto it = o.find (key); return it != o.end() && it->is_boolean() && it->get<bool>(); }
  const Json* listOf (const std::string& type, const Json& s) { const auto it = s.is_object() ? s.find (type == "midi" ? "parts" : "pads") : s.end(); return s.is_object() && it != s.end() && it->is_array() ? &*it : nullptr; }
  const char* aboutOf (const std::string& type) {
    for (const auto& [t, words] : { std::pair { "audio", "Blocks on the timeline play as they are. The settings shape this file when you play it from the keys." }, { "midi", "Plays General MIDI instruments by name, up to 16 on one track." },
                                    { "waveform", "One oscillator and a volume envelope." }, { "synth", "Bright waves, shaped by a filter that takes away from them." }, { "additive", "Up to 32 harmonics, each with a level of its own." }, { "drums", "Up to 16 drums, each with its own sound, effects and place in the mix." },
                                    { "strings", "Strings modeled by physics." }, { "sampler", "Recorded pianos, from a folder on this computer." } }) if (type == t) return words;
    return "";
  }
}

void openBank (juce::PropertiesFile& s) {
  const auto wish = s.getValue ("bank");
  std::shared_ptr<const Bank> b;
  try { if (wish == "own") b = Bank::own(); else if (juce::File::isAbsolutePath (wish)) b = Bank::open (wish); } catch (const std::exception&) {}
  Bank::use (b);
}

// ---------- the list of instruments
void Library::show (std::vector<Preset> list, const juce::String& f, const std::string& now_) {
  const bool same = f == filter && std::ranges::equal (list, all, [] (const auto& a, const auto& b) { return a.name == b.name && a.group == b.group && a.own == b.own; });
  if (same && now_ == now) return;
  all = std::move (list); filter = f;
  const bool other = now_ != now || ! same;
  now = now_;
  if (! same || lines.empty()) {
    lines.clear();
    int y = 0;
    std::vector<std::string> groups;
    const auto fits = [&] (const Preset& p) { return filter.isEmpty() || str (p.name + " " + p.group).containsIgnoreCase (filter); };
    for (const auto& p : all) if (fits (p) && std::ranges::find (groups, p.group) == groups.end()) groups.push_back (p.group);
    for (const auto& g : groups) {
      if (! g.empty()) { lines.push_back ({ y, HEAD, -1, str (g) }); y += HEAD; }
      for (size_t i = 0; i < all.size(); i++) if (all[i].group == g && fits (all[i])) { lines.push_back ({ y, LINE, (int) i, str (all[i].name) }); y += LINE; }
      y += 6;
    }
    setSize (getWidth(), std::max (60, y));
  }
  if (other) reveal();
  repaint();
}
/* Brings the current one into view. */
void Library::reveal() {
  auto* v = findParentComponentOfClass<juce::Viewport>();
  if (! v) return;
  for (const auto& l : lines) if (l.item >= 0 && all[(size_t) l.item].name == now) {
    const auto r = v->getViewArea();
    if (l.y < r.getY() || l.y + l.high > r.getBottom()) v->setViewPosition (0, std::max (0, l.y - r.getHeight() / 2));
    return;
  }
}
int Library::at (int y) const { for (size_t i = 0; i < lines.size(); i++) if (y >= lines[i].y && y < lines[i].y + lines[i].high) return lines[i].item >= 0 ? (int) i : -1; return -1; }
void Library::paint (juce::Graphics& g) {
  const auto c = findColour (on, true);
  const auto clip = g.getClipBounds();
  if (lines.empty()) { g.setColour (c); g.setFont (font (13)); g.drawFittedText (none, getLocalBounds().reduced (8, 6), juce::Justification::topLeft, 4); return; }
  for (size_t i = 0; i < lines.size(); i++) {
    const auto& l = lines[i];
    const auto r = juce::Rectangle<int> (0, l.y, getWidth(), l.high);
    if (! r.intersects (clip)) continue;
    if (l.item < 0) { g.setColour (c); g.setFont (font (13, Weight::bold)); g.drawText (l.text, r.reduced (8, 0), juce::Justification::centredLeft, true); continue; }
    const auto& p = all[(size_t) l.item];
    const bool lit = p.name == now;
    if (lit || (int) i == over) { g.setColour (lit ? c : c.withAlpha (.11f)); g.fillRoundedRectangle (r.toFloat(), 6); }
    g.setColour (lit ? findColour (off, true) : c); g.setFont (font (13));
    g.drawText (l.text, r.withTrimmedLeft (8).withTrimmedRight (p.own ? 30 : 4), juce::Justification::centredLeft, true);
    if (p.own) drawIcon (g, Icon::close, r.withTrimmedLeft (r.getWidth() - 26).withSizeKeepingCentre (12, 12).toFloat(), lit ? findColour (off, true) : c);
  }
  if (hasKeyboardFocus (false)) { g.setColour (c); g.drawRoundedRectangle (clip.toFloat().reduced (1), 5, 1.2f); }
}
void Library::mouseMove (const juce::MouseEvent& e) { if (const int i = at (e.y); i != over) { over = i; repaint(); } }
void Library::mouseUp (const juce::MouseEvent& e) {
  const int i = at (e.y);
  if (i < 0 || e.mods.isPopupMenu() || i != at (e.getMouseDownY())) return;
  const auto p = all[(size_t) lines[(size_t) i].item];
  if (p.own && e.x > getWidth() - 28) { if (drop) drop (p); } else if (pick) pick (p);
}
bool Library::keyPressed (const juce::KeyPress& k) {
  const int by = k.isKeyCode (juce::KeyPress::downKey) ? 1 : k.isKeyCode (juce::KeyPress::upKey) ? -1 : 0;
  if (! by || k.getModifiers().isAnyModifierKeyDown()) return false;
  std::vector<int> items;
  for (const auto& l : lines) if (l.item >= 0) items.push_back (l.item);
  if (items.empty()) return true;
  const auto had = std::ranges::find_if (items, [&] (int i) { return all[(size_t) i].name == now; });
  const int next = had == items.end() ? 0 : std::clamp ((int) (had - items.begin()) + by, 0, (int) items.size() - 1);
  if (pick) pick (all[(size_t) items[(size_t) next]]);
  return true;
}

// ---------- the view
Sound::Sound (Host& h, const juce::File& own) : settings ({
    [this] (const std::string& id) {
      const auto* t = track(); const auto* s = source();
      if (! t || ! s) return Json();
      Json copy = *s;
      const auto* p = paramsIn (t->type, copy);
      return ! p ? Json() : t->type == "drums" && single() ? drumValue (*p, id) : settingOf (t->type, *p, id);
    },
    [this] (const std::string& id, const Json& v) { edit ([&] (const std::string& type, Json& s) { if (auto* p = paramsIn (type, s)) { if (type == "drums" && single()) setDrum (*p, id, v); else setSetting (type, *p, id, v); } }); },
    [this] (const Field& f) { const auto* t = track(); return t ? led (host, t->id, lane (f.id)) : std::nullopt; },
    [this] (const Field& f, bool now) { const auto* t = track(); return ! t || (now ? may (host, t->id, lane (f.id), str (f.label)) : ! stuck (host, t->id, lane (f.id), str (f.label))); },
    [this] (const Field& f) { const auto* t = track(); return t && ! host.pen().could (t->id, lane (f.id)); } }),
  host (h), shelf (own),
  views ({}, { "Graph", "Knobs", "Routing", "Modules" }, [this] { return (int) looks(); }, [this] (int i) { look ((SynthView::Look) i); }, 400), wave (h) {
  views.setTitle ("View"); addChildComponent (views); addAndMakeVisible (wave); page.addChildComponent (sampled);
  setTitle ("Sound"); setOpaque (true);
  for (auto* v : { &left, &right }) { v->setScrollBarsShown (true, false); addAndMakeVisible (*v); }
  left.setViewedComponent (&library, false); right.setViewedComponent (&page, false);
  page.addAndMakeVisible (settings); addChildComponent (cold);
  addAndMakeVisible (search); addAndMakeVisible (name); addAndMakeVisible (keep);
  const auto field = [] (juce::TextEditor& e, const juce::String& label) { e.setTitle (label); e.setIndents (6, 5); e.setBorder ({ 0, 1, 0, 1 }); e.setInputRestrictions (40); };
  field (search, "Find an instrument"); field (name, "Name of the preset");
  search.onTextChange = [this] { sync(); };
  search.onEscapeKey = [this] { search.clear(); sync(); giveAwayKeyboardFocus(); };
  search.onReturnKey = [this] { library.grabKeyboardFocus(); };
  name.onReturnKey = [this] { save(); }; name.onEscapeKey = [this] { name.clear(); name.giveAwayKeyboardFocus(); };
  keep.size = 12.5f; keep.onClick = [this] { save(); };
  library.pick = [this] (const Preset& p) { use (p); };
  library.drop = [this] (const Preset& p) {
    if (track() && track()->type == "drums") { host.beat().forgetKit (p.name); return; }
    host.sure ("Are you sure you want to delete " + str (p.name) + "?", "Undo does not bring it back. Tracks that use it keep their sound.", "Delete", [this, n = p.name, type = track() ? track()->type : std::string()] { shelf.remove (type, n); sync(); host.say ("Deleted the preset " + str (n) + "."); });
  };
}
Sound::~Sound() = default;
SynthView::Look Sound::looks() const { return (SynthView::Look) std::clamp (host.settings().getIntValue ("sound view", 0), 0, 3); }
void Sound::look (SynthView::Look l) { host.settings().setValue ("sound view", (int) l); right.setViewPosition (0, 0); sync(); }
void Sound::visibilityChanged() { if (! isVisible() && track()) host.desk().player.glass.leave (daw::Glass::instrument (track()->id)); }

int Sound::part (const Track& t, const Json& s) const { return t.type == "drums" && ! single() ? -1 : chosenPart (t.type, s); }
Json* Sound::paramsIn (const std::string& type, Json& s) const {
  if (! s.is_object()) return nullptr;
  if ((type != "midi" && type != "drums") || (type == "drums" && ! single())) return &s["params"];
  const int at = chosenPart (type, s);
  if (at < 0) return nullptr;
  auto& x = s[type == "midi" ? "parts" : "pads"][(size_t) at];
  return type == "midi" ? &x["params"] : &x;
}
std::string Sound::lane (const std::string& field) const {
  const auto* t = track(); const auto* s = source();
  if (! t || ! s) return {};
  const int at = part (*t, *s);
  return "snd." + t->type + "." + (at >= 0 ? text ((*listOf (t->type, *s))[(size_t) at], "id") + "." : std::string()) + field;
}
void Sound::edit (const std::function<void (const std::string&, Json&)>& f) {
  const auto* t = track();
  if (! t || t->bus) return;
  host.desk().turn ([&, id = t->id] (Song& s) { auto& x = *s.edit (id); for (auto& [type, d] : x.sources) if (type == x.type) f (type, d.edit()); });
}
void Sound::change (const std::function<void (Track&, Json&)>& f) {
  const auto* t = track();
  if (! t || t->bus) return;
  const auto id = t->id;
  host.desk().change ([&] (Step& s) { s.sounds.push_back (id); }, [&] (Song& s) { auto& x = *s.edit (id); for (auto& [type, d] : x.sources) if (type == x.type) { f (x, d.edit()); break; } });
}
void Sound::use (const Preset& p) {
  if (track() && track()->type == "drums" && ! single()) { host.beat().sync(); host.beat().useKit (p.name); return; }
  edit ([&] (const std::string& type, Json& s) { useInstrument (type, s, p); });
  if (single()) host.beat().hit (host.desk().strip());
}
void Sound::save() {
  const auto* t = track(); const auto* s = source();
  const auto n = name.getText().trim();
  if (! t || ! s) return;
  if (n.isEmpty()) { name.grabKeyboardFocus(); return; }
  const auto called = n.toStdString();
  if (! shelf.save (t->type, called, s->value ("params", Json::object()))) { host.say ("The preset could not be saved in the app\u2019s folder."_u); return; }
  edit ([&] (const std::string&, Json& x) { x["preset"] = called; });
  name.clear(); name.giveAwayKeyboardFocus();
  said.clear(); sync();
  host.say ("Saved " + n + ". It is under Yours in the list, in all projects.");
}

// ---------- what stands beside the knobs
Sound::Section& Sound::section (const juce::String& t, const juce::String& words) { sections.push_back (std::make_unique<Section>()); auto& s = *sections.back(); s.title = t; s.text = words; return s; }
void Sound::press (Section& s, const juce::String& words, std::function<void()> f, bool can) {
  auto b = std::make_unique<Press> (words);
  b->size = 12.5f; b->onClick = std::move (f); b->setEnabled (can);
  page.addAndMakeVisible (*b);
  const int w = (int) textWidth (font (12.5f), words) + 20;
  s.parts.emplace_back (std::move (b), w);
}
void Sound::instruments() {
  const auto& parts = *listOf ("midi", *source());
  const bool several = parts.size() > 1;
  auto& s = section ({}, several ? juce::String (parts.size()) + " instruments. The keys, recording and the settings below use the one selected." : juce::String());
  const int now = chosenPart ("midi", *source());
  for (size_t i = 0; i < parts.size(); i++) {
    const auto own = text (parts[i], "name"), sound = partName (parts[i]), id = text (parts[i], "id");
    auto c = std::make_unique<Chip> (several && ! own.empty() && own != sound ? str (own) + ", " + str (sound) : str (sound), several ? partInk ((int) i, track()->isFrozen() ? 0 : track()->color) : Colour());
    c->setToggleState ((int) i == now, juce::dontSendNotification);
    c->onClick = [this, id] { host.touch().releaseNotes(); edit ([&] (const std::string&, Json& x) { x["now"] = id; }); };
    page.addAndMakeVisible (*c);
    const int w = c->wide();
    s.parts.emplace_back (std::move (c), w);
  }
  auto& more = section();
  press (more, "Add an instrument", [this] { host.touch().releaseNotes(); change ([] (Track&, Json& x) { addPart (x); }); host.say ("Pick its sound from the list on the left."); }, parts.size() < MOST_PARTS);
  press (more, "Add MIDI files at the playhead", [this] { if (addMidi) addMidi(); });
  if (several) press (more, "Remove the selected instrument", [this] {
    const auto& all = *listOf ("midi", *source());
    const auto& p = all[(size_t) std::max (0, chosenPart ("midi", *source()))];
    const auto who = str (text (p, "name").empty() ? partName (p) : text (p, "name")), id = str (text (p, "id"));
    host.touch().releaseNotes();
    const auto t = track()->id;
    host.desk().change ([&] (Step& x) { x.sounds.push_back (t); }, [&] (Song& x) { removePart (*x.edit (t), id.toStdString()); });
    host.say ("Removed " + who + " and its notes. Undo brings them back.");
  });
}
void Sound::bank() {
  auto& set = host.settings();
  const auto wish = set.getValue ("bank");
  static const bool own = Bank::own() != nullptr;
  auto& s = section();
  juce::StringArray names { "The app\u2019s own"_u };
  std::vector<juce::String> values { {} };
  if (own) { names.add ("This computer\u2019s"_u); values.push_back ("own"); }
  if (juce::File::isAbsolutePath (wish)) { names.add (juce::File (wish).getFileName()); values.push_back (wish); }
  names.add ("Choose a file\u2026"_u); values.push_back ("?");
  auto c = std::make_unique<OneOf> ("All MIDI instruments", names, [&set, values] { const auto it = std::ranges::find (values, set.getValue ("bank")); return it == values.end() ? 0 : (int) (it - values.begin()); }, [this, values] (int i) {
    const auto go = [this] (const juce::String& v) {
      host.settings().setValue ("bank", v);
      openBank (host.settings());
      if (v.isNotEmpty() && ! Bank::current()) { host.say (juce::File (v).getFileName() + " is no bank of instruments (DLS)."); host.settings().removeValue ("bank"); }
      host.desk().again (true); said.clear(); sync();
    };
    if (i < 0 || i >= (int) values.size()) return;
    if (values[(size_t) i] != "?") { go (values[(size_t) i]); return; }
    said.clear();
    chooser = std::make_unique<juce::FileChooser> ("Choose a bank of instruments", juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.dls");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, go] (const juce::FileChooser& f) { if (f.getResult() != juce::File()) go (f.getResult().getFullPathName()); else sync(); });
  }, 420);
  page.addAndMakeVisible (*c);
  const int w = c->wide();
  s.parts.emplace_back (std::move (c), w);
}
void Sound::sample() {
  const auto id = text (*source(), "fileId");
  const auto* item_ = id.empty() ? nullptr : host.desk().pool.get (id);
  auto& s = section();
  press (s, item_ ? "Change the sample" : "Choose a sample", [this, t = track()->id] { if (addSample) addSample (t, {}); });
}
/* All drums of a track: the kit, and which drum to go to. */
void Sound::drums() {
  auto& beat = host.beat();
  const auto& t = *track();
  auto& s = section();
  press (s, "Open in Play", [this, id = t.id] { host.desk().show (id); host.beat().sync(); host.openPattern ({}); });
  press (s, "Save this kit\u2026"_u, [this] { host.beat().sync(); host.beat().keepKit(); });
  if (beat.ownKit()) press (s, "Delete this kit\u2026"_u, [this] { host.beat().forgetKit (host.beat().kit().toStdString()); });
  auto& all = section (juce::String ((int) t.drums().size()) + (t.drums().size() == 1 ? " drum" : " drums"));
  for (const auto& id : drumStrips (t)) {
    const auto* d = host.desk().at (id);
    auto c = std::make_unique<Chip> (str (d->name), palette (d->color));
    if (d->strip.mute) c->setAlpha (.5f);
    c->onClick = [this, id] { host.desk().show (id); host.beat().hit (id); };
    c->menu = [this, id] { host.beat().menu (id, {}, *this); };
    page.addAndMakeVisible (*c);
    const int w = c->wide();
    all.parts.emplace_back (std::move (c), w);
  }
  press (all, "Add a drum", [this] { host.beat().add(); }, t.drums().size() < (size_t) daw::edit::drums::MOST);
}
/* One drum: what it is made of, and where it goes. */
void Sound::drum() {
  const auto strip = host.desk().strip();
  const auto& t = *track();
  const auto& pad = *t.drum (host.desk().drum());
  const auto* one_ = host.desk().at (strip);
  const auto& song = host.desk().song();
  const auto now = [this] () -> const Json* { const auto* x = track(); return x ? x->drum (host.desk().drum()) : nullptr; };
  const auto put = [this, strip] (std::function<void (Song&)> f) { host.desk().change ([&] (Step& s) { s.sounds.push_back (Place (strip).track); }, f); };
  const auto add = [&] (Section& s, std::unique_ptr<OneOf> c) { page.addAndMakeVisible (*c); const int w = c->wide(); s.parts.emplace_back (std::move (c), w); };

  auto& ways = section();
  const auto kind = [now] { const auto* p = now(); const auto k = p ? text (*p, "kind") : std::string(); return k == "synth" ? 1 : k == "file" ? 2 : 0; };
  add (ways, std::make_unique<OneOf> ("Sound", juce::StringArray { "General MIDI", "Synth", "Sound file" }, kind, [kind, put, strip] (int i) { if (i >= 0 && i != kind()) put ([&] (Song& s) { if (auto* y = s.editDrum (strip)) (*y)["kind"] = std::array { "bank", "synth", "file" }[(size_t) i]; }); }, 420));
  if (text (pad, "kind") == "file") press (ways, pad.contains ("file") && ! text (pad["file"], "fileId").empty() ? "Change the sample" : "Choose a sample", [this, at = Place (strip)] { if (addSample) addSample (at.track, at.drum); });

  auto& cut = section();
  add (cut, std::make_unique<OneOf> ("Cuts off", juce::StringArray { "None", "Group 1", "Group 2", "Group 3" }, [now] { const auto* p = now(); return p ? std::clamp (p->value ("group", 0), 0, 3) : 0; }, [put, strip] (int i) { if (i >= 0) put ([&] (Song& s) { if (auto* y = s.editDrum (strip)) (*y)["group"] = i; }); }, 300));
  auto& key = section ({}, "MIDI note");
  auto note = std::make_unique<Opener> ("MIDI note");
  note->arrow = true; note->say (str (noteName (pad.value ("note", 36))));
  note->onClick = [this, put, strip, now, b = note.get()] {
    const auto* p = now();
    if (! p) return;
    std::set<int> taken;
    for (const auto& x : track()->drums()) taken.insert (x.value ("note", 36));
    const int is = p->value ("note", 36);
    juce::PopupMenu m;
    for (int octave = 10; octave >= 0; octave--) {
      juce::PopupMenu some;
      for (int n = std::min (127, octave * 12 + 11); n >= octave * 12; n--) item (some, str (noteName (n)), {}, n == is || ! taken.contains (n), [put, strip, n] { put ([&] (Song& s) { daw::edit::drums::setNote (s, strip, n); }); }, n == is);
      m.addSubMenu (str (noteName (octave * 12)) + " \u2026 "_u + str (noteName (std::min (127, octave * 12 + 11))), some, true, nullptr, is / 12 == octave);
    }
    host.open (m, 110, b);
  };
  page.addAndMakeVisible (*note);
  key.parts.emplace_back (std::move (note), 64);

  auto& goes = section ({}, "Plays into");
  auto out = std::make_unique<Opener> ("Plays into");
  out->arrow = true; out->say (str (song.stripName (one_->to.empty() ? t.id : one_->to)));
  out->onClick = [this, strip, b = out.get()] { host.routing().outputs (strip, *b); };
  page.addAndMakeVisible (*out);
  goes.parts.emplace_back (std::move (out), 116);
  auto more = std::make_unique<Opener> ("Add a send");
  more->setButtonText ("+ Send"); more->onClick = [this, strip, b = more.get()] { host.routing().sends (strip, *b); };
  page.addAndMakeVisible (*more);
  goes.parts.emplace_back (std::move (more), 70);
  for (const auto& x : one_->sends) {
    auto d = Dial::send;
    d.label = song.stripName (x.to);
    auto k = std::make_unique<Knob> (d, Handle {
      [this, strip, to = x.to] { const auto* y = host.desk().at (strip); const auto* z = y ? sendOf (*y, to) : nullptr; return z ? heard (host.desk(), *y, ("send." + to).c_str(), z->level) : 0; },
      [this, strip, to = x.to] (double v) { if (host.pen().may (strip, "send." + to)) host.desk().turn ([&] (Song& s) { setSend (s, strip, to, v); }); },
      [this, strip, to = x.to] { return ! host.pen().could (strip, "send." + to); },
      [this] { host.say ("The send follows its automation."); } });
    k->dial = 42;
    page.addAndMakeVisible (*k);
    goes.knobs.push_back (std::move (k));
  }
}
void Sound::bus() {
  const auto& b = *track();
  const auto& all = host.desk().song();
  std::vector<const Track*> could, sending;
  size_t feeds = 0;
  for (const auto* list : { &all.tracks, &all.buses }) for (const auto& t : *list) { if (canSend (all, t->id, b.id)) could.push_back (t.get()); if (sendOf (*t, b.id)) sending.push_back (t.get()); feeds += t->to == b.id; }
  std::vector<std::pair<const Track*, std::string>> single;
  for (const auto& t : all.tracks) for (const auto& id : drumStrips (*t)) single.emplace_back (t.get(), id);
  for (const auto& [t, id] : single) { const auto* x = host.desk().at (id); if (sendOf (*x, b.id)) sending.push_back (x); feeds += x->to == b.id; }
  const auto chips = [&] (const char* title_, bool sends) {
    auto& s = section (title_, could.empty() ? "There are no tracks yet." : "");
    for (const auto* t : could) {
      auto c = std::make_unique<Chip> (str (t->name), paperOf (*t));
      const bool is = sends ? sendOf (*t, b.id) != nullptr : t->to == b.id;
      c->setToggleState (is, juce::dontSendNotification);
      c->onClick = [this, is, sends, id = t->id, to = b.id, on_ = b.to] {
        if (! sends) host.routing().playInto (id, is ? on_ : to);
        else if (is) host.routing().unsend (id, to);
        else host.desk().change ([&] (Song& x) { addSend (x, id, to); });
      };
      page.addAndMakeVisible (*c);
      const int w = c->wide();
      s.parts.emplace_back (std::move (c), w);
    }
    for (const auto& [t, id] : single) { // drums that play here, or send here, by themselves: a press takes one away
      const auto& x = *host.desk().at (id);
      if (sends ? ! sendOf (x, b.id) : x.to != b.id) continue;
      auto c = std::make_unique<Chip> (str (t->name + ": " + x.name), paperOf (*t));
      c->setToggleState (true, juce::dontSendNotification);
      c->onClick = [this, sends, id, to = b.id] { if (sends) host.routing().unsend (id, to); else host.routing().playInto (id, {}); };
      page.addAndMakeVisible (*c);
      const int w = c->wide();
      s.parts.emplace_back (std::move (c), w);
    }
    return &s;
  };
  if (b.fx || ! sending.empty()) {
    auto* s = chips ("Sends to this bus", true);
    for (const auto* t : sending) {
      auto d = Dial::send;
      d.label = t->name;
      auto k = std::make_unique<Knob> (d, Handle {
        [this, id = t->id, to = b.id] { const auto* x = host.desk().at (id); const auto* y = x ? sendOf (*x, to) : nullptr; return y ? heard (host.desk(), *x, ("send." + to).c_str(), y->level) : 0; },
        [this, id = t->id, to = b.id] (double v) { if (host.pen().may (id, "send." + to)) host.desk().turn ([&] (Song& x) { setSend (x, id, to, v); }); },
        [this, id = t->id, to = b.id] { return ! host.pen().could (id, "send." + to); },
        [this] { host.say ("The send follows its automation."); } });
      k->dial = 42;
      page.addAndMakeVisible (*k);
      s->knobs.push_back (std::move (k));
    }
  }
  if (! b.fx || feeds) chips ("Tracks in this bus", false);
  auto& s = section ("Plays into");
  juce::StringArray names { "Master" };
  std::vector<std::string> ids { {} };
  for (const auto& x : all.buses) if (canSend (all, b.id, x->id)) { names.add (str (x->name)); ids.push_back (x->id); }
  auto c = std::make_unique<OneOf> (juce::String(), names, [this, ids] { const auto* t = track(); const auto it = t ? std::ranges::find (ids, t->to) : ids.end(); return it == ids.end() ? -1 : (int) (it - ids.begin()); }, [this, ids, id = b.id] (int i) { if (i >= 0 && i < (int) ids.size()) host.routing().playInto (id, ids[(size_t) i]); }, 420);
  page.addAndMakeVisible (*c);
  const int w = c->wide();
  s.parts.emplace_back (std::move (c), w);
}

void Sound::build() {
  sections.clear();
  const auto* t = track();
  if (! t) return;
  if (t->bus) bus();
  else if (t->isFrozen()) return; // there is a card for it
  else if (const auto* s = source()) {
    if (t->type == "midi" && listOf ("midi", *s)) { instruments(); bank(); }
    if (t->type == "drums" && listOf ("drums", *s)) { host.beat().sync(); if (single()) drum(); else drums(); }
    if (t->type == "audio") sample();
    if (t->type == "sampler" && looks() == SynthView::Look::knobs && ! Recordings::current()->has (Recordings::kit (text (s->value ("params", Json::object()), "instrument")))) {
      auto& x = section ({}, "The recordings of this instrument are not on this computer, so the track is silent.");
      press (x, host.fetch().busy() ? "Stop getting them" : "Get the recordings", [this, id = text (s->value ("params", Json::object()), "instrument")] { getRecordings (host, id); });
      press (x, "Choose their folder\u2026"_u, [this] { findRecordings (host, [this] { said.clear(); sync(); }); });
    }
  }
}
void Sound::sync() {
  if (! isVisible()) return;
  const auto* t = track();
  const auto& song = host.desk().song();
  wave.setVisible (t != nullptr);
  if (! t) { view.reset(); views.setVisible (false); sampled.setVisible (false); cold.sync (t); if (said != "none") { said = "none"; sections.clear(); settings.clear(); settings.show ({}); paper = BUS; tint (*this, BUS); title = about = {}; for (juce::Component* c : std::initializer_list<juce::Component*> { &left, &search, &name, &keep }) c->setVisible (false); resized(); repaint(); } return; }
  const auto* s = source();
  const bool plays = ! t->bus && ! t->isFrozen() && s;
  const int part = plays ? this->part (*t, *s) : -1;
  const auto* shows = host.desk().at (host.desk().strip()); // the drum, or the track

  // everything that the parts beside the knobs are made of
  Json what { t->id, t->type, t->name, t->color, t->isFrozen(), t->bus, theme().dark, part };
  if (t->type == "drums") what.push_back ({ host.desk().drum(), host.beat().kit().toStdString(), host.beat().ownKit() });
  if (plays && (part >= 0 || t->type == "drums")) for (const auto& p : *listOf (t->type, *s)) { what.push_back ({ p.value ("note", 0), p.value ("group", 0), p.value ("color", -1), text (p, "id"), text (p, "name"), text (p, "preset"), text (p, "kind"), text (p, "out"), yes (p, "mute"), p.contains ("file") ? text (p["file"], "fileId") : std::string() }); if (p.contains ("sends")) for (const auto& x : p["sends"]) what.push_back (text (x, "to")); }
  if (plays && t->type == "sampler") what.push_back ({ Recordings::current()->has (Recordings::kit (text (s->value ("params", Json::object()), "instrument"))), host.fetch().busy(), (int) looks() });
  if (plays && t->type == "audio") { const auto id = text (*s, "fileId"); const auto* i = host.desk().pool.get (id); what.push_back (id); what.push_back (i ? i->name : ""); }
  if (t->bus || t->type == "drums") for (const auto* list : { &song.tracks, &song.buses }) for (const auto& x : *list) { what.push_back ({ x->id, x->name, x->to, x->color }); if (t->bus) for (const auto& y : x->sends) what.push_back (y.to); }
  const auto now = what.dump (-1, ' ', false, Json::error_handler_t::replace);
  const bool other = now != said;
  if (other) { said = now; build(); }

  const auto who = t->id + t->type + std::to_string (part);
  if (who != shown) { settings.clear(); if (! shown.starts_with (t->id + t->type)) { search.clear(); right.setViewPosition (0, 0); } shown = who; }
  std::vector<Field> fields;
  if (plays) { Json copy = *s; if (const auto* p = paramsIn (t->type, copy)) fields = t->type == "drums" && single() ? drumFields (*p) : settingsOf (t->type, *p); }
  if (t->type == "drums" && ! single()) { std::erase_if (fields, [] (const Field& f) { return f.id != "level"; }); for (auto& f : fields) f.group = "All drums"; } // the swing stands beside the steps
  const bool patched = plays && patch::has (t->type), pictured = patched && looks() != SynthView::Look::knobs;
  if (! pictured || (view && ! view->of (*t))) view.reset();
  if (pictured && ! view) { view = std::make_unique<SynthView> (host, *t); page.addAndMakeVisible (*view); }
  if (view) view->sync (looks());
  views.setVisible (patched); views.sync();
  settings.setVisible (! pictured); settings.show (fields);
  sampled.setVisible (plays && t->type == "audio");
  if (sampled.isVisible()) { const auto* i = host.desk().pool.get (text (*s, "fileId")); const auto at = [&] (const char* id) { const auto v = settingOf ("audio", s->value ("params", Json::object()), id); return v.is_number() ? v.get<double>() : 0; }; sampled.show (i ? i->peaks : nullptr, at ("start"), at ("end")); }
  host.desk().player.glass.look (daw::Glass::instrument (t->id), t->id);
  for (const auto& x : sections) { for (const auto& k : x->knobs) k->sync(); for (const auto& p : x->parts) if (auto* c = dynamic_cast<OneOf*> (p.first.get())) c->sync(); }

  const bool named = plays && t->type != "midi" && t->type != "audio" && t->type != "drums", list = plays;
  const bool file = plays && t->type == "drums" && part >= 0 && text ((*listOf ("drums", *s))[(size_t) part], "kind") == "file";
  const bool finds = plays && (t->type == "midi" || (t->type == "drums" && single() && ! file));
  left.setVisible (list); search.setVisible (finds); name.setVisible (named); keep.setVisible (named);
  title = t->isFrozen() ? juce::String() : ! plays ? str (t->name) : t->type == "audio" ? [&] { const auto* i = host.desk().pool.get (text (*s, "fileId")); return i ? str (i->name) : juce::String ("No file loaded"); }() : single() ? str (shows->name) : t->type == "drums" ? str (text (*s, "preset")) : str (presetName (t->type, *s));
  if (title.isEmpty() && ! t->isFrozen()) title = t->type == "drums" ? "Your own kit" : "Your own sound";
  about = t->bus ? t->fx ? "Tracks send some of their sound here and go on playing where they play. Its effects work on what they send." : "Adds up what plays into it. Its effects, pan and volume then work on all of it together." : t->isFrozen() ? "" : single() ? "A drum of " + str (t->name) + "." : aboutOf (t->type);
  if (plays) {
    auto all = shelf.of (t->type);
    const bool kit = t->type == "drums" && ! single();
    if (kit) { all.clear(); for (const auto& k : host.beat().kits.names()) all.push_back ({ "Yours", k, {}, true }); for (const auto& k : daw::edit::drums::kits()) all.push_back ({ "Kits", k, {} }); }
    else for (auto& p : libraryOf (t->type, *s)) all.push_back (std::move (p));
    const auto find = finds ? search.getText().trim() : juce::String();
    library.none = find.isEmpty() ? juce::String ("There is nothing to choose from here.") : "No instrument matches \u201c"_u + find + "\u201d."_u;
    library.show (std::move (all), find, kit ? host.beat().kit().toStdString() : presetName (t->type, *s));
  }
  if (other) {
    paper = paperOf (shows ? *shows : *t); tint (*this, shows ? *shows : *t);
    for (auto* e : { &search, &name }) {
      const auto c = findColour (on);
      e->setColour (juce::TextEditor::textColourId, c); e->setColour (juce::CaretComponent::caretColourId, c); e->setColour (juce::TextEditor::highlightedTextColourId, c);
      e->applyFontToAllText (font (13)); e->applyColourToAllText (c); e->setTextToShowWhenEmpty (e == &search ? "Find" : "Name a preset", c.withAlpha (.7f));
    }
    cold.sync (t);
    resized();
  } else arrange();
  repaint();
}
void Sound::follow() {
  const auto* t = isVisible() ? track() : nullptr;
  if (t) wave.follow();
  if (view && t) view->follow();
  if (t && t->lanes->is_array() && ! t->lanes->empty()) settings.sync();
}
void Sound::arrange() {
  const int all_ = std::max (200, right.getWidth() - 12), deck = sampled.isVisible() ? std::clamp (all_ * 35 / 100, 220, 380) : 0, wide = deck ? deck : all_;
  int y = 0, x = 0, row = 0;
  if (view) { page.setSize (all_, view->arrange (all_, right.getHeight())); return; }
  if (deck) { sampled.setBounds (0, 0, deck, std::clamp (right.getHeight() - 62, 63, 190)); y = sampled.getBottom() + 6; }
  for (auto& s : sections) {
    const auto f = font (13);
    const auto text_ = textWidth (f, s->text);
    /* What only has buttons goes beside what came before it, where there is room. */
    int all = (int) text_ + (s->text.isEmpty() ? 0 : 12);
    for (const auto& p : s->parts) all += p.second + GAP;
    if (x > 0 && (s->title.isNotEmpty() || x + all > wide)) { y += row + 8; x = row = 0; }
    s->at = { x, y, s->title.isEmpty() ? std::min (all, wide - x) : wide, 0 };
    int at = x, down = y + (s->title.isEmpty() ? 0 : 22);
    if (s->text.isNotEmpty()) { const int lines = std::max (1, (int) std::ceil (text_ / (float) (wide - x))); at += (int) text_ + 12; if (lines > 1) { down += lines * 18 + 4; at = x; } }
    for (const auto& p : s->parts) { if (at > x && at + p.second > wide) { at = x; down += Chip::TALL + GAP; } p.first->setBounds (at, down, std::min (p.second, wide), Chip::TALL); at += p.second + GAP; }
    down += Chip::TALL;
    if (! s->knobs.empty()) { down += 8; at = 0; for (const auto& k : s->knobs) { if (at + 72 > wide) { at = 0; down += 76; } k->setBounds (at, down, 72, 76); at += 72; } down += 76; }
    s->at.setBottom (down);
    row = std::max (row, down - y); x += all + 14;
  }
  if (! sections.empty()) y += row + 10;
  if (deck) { const int high = settings.arrange (std::max (200, all_ - deck - 18)); settings.setTopLeftPosition (deck + 18, 0); page.setSize (all_, std::max (y, high)); return; }
  y += settings.arrange (wide);
  settings.setTopLeftPosition (0, y - settings.getHeight());
  page.setSize (wide, y);
}
void Sound::resized() {
  auto r = getLocalBounds().reduced (12, 7);
  if (left.isVisible()) {
    auto side = r.removeFromLeft (SIDE - 12);
    if (search.isVisible()) { search.setBounds (side.removeFromTop (27).withTrimmedRight (12)); side.removeFromTop (6); }
    left.setBounds (side); library.setSize (side.getWidth() - 14, library.getHeight());
    r.removeFromLeft (16);
  }
  auto head = r.removeFromTop (HEAD);
  wave.setBounds (head.removeFromRight (std::clamp (getWidth() / 9, 80, 180)).withHeight (27)); head.removeFromRight (8);
  if (views.isVisible()) { views.setBounds (head.removeFromRight (views.wide()).withHeight (27)); head.removeFromRight (8); }
  if (keep.isVisible()) { keep.setBounds (head.removeFromRight (50).withHeight (27)); head.removeFromRight (5); name.setBounds (head.removeFromRight (144).withHeight (27)); }
  right.setBounds (r);
  cold.place (getLocalBounds());
  arrange();
}
void Sound::paint (juce::Graphics& g) {
  g.fillAll (paper);
  auto r = getLocalBounds().reduced (12, 7).removeFromTop (27).withTrimmedLeft (left.isVisible() ? SIDE + 4 : 0).withTrimmedRight (getWidth() - 12 - (keep.isVisible() ? name.getX() : views.isVisible() ? views.getX() : wave.getX()) + 8);
  const auto f = font (17, Weight::bold);
  g.setColour (findColour (on)); g.setFont (f);
  const int w = std::min (r.getWidth(), (int) textWidth (f, title) + 12);
  g.drawText (title, r.removeFromLeft (w), juce::Justification::centredLeft, true);
  g.setFont (font (12)); g.drawText (about, r, juce::Justification::centredLeft, true);
}
void Sound::Page::paint (juce::Graphics& g) {
  g.setColour (findColour (on, true));
  for (const auto& s : view.sections) {
    auto r = s->at;
    if (s->title.isNotEmpty()) { g.fillRect (r.withHeight (2)); g.setFont (font (13, Weight::bold)); g.drawText (s->title, r.removeFromTop (22).withTrimmedTop (3), juce::Justification::centredLeft, true); }
    if (s->text.isEmpty()) continue;
    const int lines = std::max (1, (int) std::ceil (textWidth (font (13), s->text) / (float) (getWidth() - r.getX())));
    g.setFont (font (13)); g.drawFittedText (s->text, r.withWidth (getWidth() - r.getX()).withHeight (lines > 1 ? lines * 18 : Chip::TALL), juce::Justification::centredLeft, lines + 1, 1.f);
  }
}

} // namespace ui
