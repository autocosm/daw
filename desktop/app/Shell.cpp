#include "Shell.h"
#include "../engine/Names.h"
#include "../engine/instruments/Recordings.h"
#include "DawDemos.h"

#include <cmath>

namespace ui {

using namespace daw::edit;

namespace {
  constexpr int TOP = 54, RIBBON = 50;
}

Shell::Shell (Look& l, juce::PropertiesFile& s, const juce::File& data_) : audio (&s), look (l), settings_ (s), data (data_), desk_ (audio.player, data_), rhythm (*this, data_.getChildFile ("Kits")) {
  setWantsKeyboardFocus (true); setOpaque (true); setFocusContainerType (FocusContainerType::keyboardFocusContainer);
  setDark (s.containsKey ("dark") ? s.getBoolValue ("dark") : juce::Desktop::getInstance().isDarkModeActive()); // the computer's own the first time
  look.refresh();
  desk_.snap = s.getBoolValue ("snap", true); desk_.countIn = s.getBoolValue ("count"); desk_.setMetronome (s.getBoolValue ("click"));
  for (const auto& p : juce::StringArray::fromLines (s.getValue ("recent"))) if (juce::File::isAbsolutePath (p)) desk_.recent.emplace_back (p);
  top = std::make_unique<Display> (*this); ribbon = std::make_unique<Controls> (*this); rows = std::make_unique<Tracks> (*this);
  roll = std::make_unique<PianoRoll> (*this); console = std::make_unique<Mixer> (*this); bed = std::make_unique<Keybed> (*this);
  voice = std::make_unique<Sound> (*this, data.getChildFile ("presets.json")); effects_ = std::make_unique<Effects> (*this);
  panel = std::make_unique<Panel> (*this, *voice, *roll, *effects_, *console);
  voice->addMidi = [this] { chooseFiles (desk_.track()); }; voice->addSample = [this] (const std::string& t, const std::string& pad) { chooseSample (t, pad); };
  panel->moved = [this] { bed->keys = ! panel->mixing(); resized(); heard(); };
  bed->keys = ! panel->mixing();
  routes.opened = [this] (const std::string& id, const std::string& effect) {
    if (! id.empty()) desk_.show (id);
    panel->showEffect (id, effect);
  };
  routes.made = [this] (const std::string& id) { if (! panel->hidden()) panel->showMixer (true); console->reveal (id); };
  play = std::make_unique<PlayView> (*this); addChildComponent (*play);
  play->drums.load = [this] (const juce::File& f, const std::string& t, const std::string& drum) { loadSample (f, t, drum); };
  play->drums.arranged = [this] (const std::string& t) { rows->reveal (t); };
  rhythm.ask = [this] (std::unique_ptr<Sheet> x) { ask (std::move (x)); };
  for (const auto& [i, v] : { std::pair { 0, Panel::View::sound }, { 1, Panel::View::notes } }) rhythm.show[i] = [this, v = v] (const std::string& id) { desk_.show (id); panel->show (v); };
  rhythm.show[2] = [this] (const std::string& id) { routes.open (id); };
  mixing = std::make_unique<MixView> (*this); rows->cover (mixing.get());
  rows->pressed = [this] (const std::string& id) { mixing->chose (id); };
  for (juce::Component* c : std::initializer_list<juce::Component*> { top.get(), ribbon.get(), rows.get(), panel.get(), bed.get() }) addAndMakeVisible (c);
  touch_.changed = [this] { bed->light(); }; touch_.strip = [this] (bool pan, double v) { strip (pan, v); }; touch_.writing = [this] { return pen_.writing(); };
  audio.hearKeys = false; // the test app's own tones
  audio.played = [this] (const std::string& from, const juce::MidiMessage& m, int64_t at) { if (const auto* d = m.getRawData(); m.getRawDataSize() > 1) touch_.midi (from, d[0], d[1], m.getRawDataSize() > 2 ? d[2] : 0, at); };
  audio.midiChanged = [this] { touch_.releaseNotes(); bed->midi (audio.midiDevices); };
  desk_.heard = [this] { heard(); };
  desk_.say = [this] (const std::string& t) { say (str (t)); };
  desk_.arrived = [this] { missing(); };
  ice.changed = learner_.changed = [this] { heard(); };
  desk_.trouble = [this] (const std::string& t) { trouble (t); };
  audio.cardChanged = [this] { take_.finish(); take_.late = pen_.late = audio.late(); desk_.card (audio.sampleRate()); };
  auto& r = *ribbon;
  r.undo.onClick = [this] { undo (false); }; r.redo.onClick = [this] { undo (true); };
  r.copy.onClick = [this] { duplicate(); }; r.paste.onClick = [this] { paste(); }; r.remove.onClick = [this] { remove(); };
  r.split.onClick = [this] { rows->tools.bench.split(); };
  r.tool.onClick = [this] { rows->tools.menu (ribbon->tool); }; r.too.onClick = [this] { rows->tools.menu (ribbon->too, true); };
  rows->tools.changed = [this] { ribbon->show (rows->tools.tool(), rows->tools.second()); };
  rows->tools.changed();
  rows->dropped = [this] (const juce::StringArray& f, const std::string& row, double time) {
    const juce::File one (f[0]);
    const bool project = f.size() == 1 && (one.hasFileExtension ("zip") || one.getChildFile ("project.json").existsAsFile() || one.getFileName() == "project.json");
    if (project) leave ([this, one] { open (one.getFileName() == "project.json" ? one.getParentDirectory() : one); });
    else {
      std::vector<juce::File> all;
      for (const auto& p : f) all.emplace_back (p);
      importFiles (all, row, std::ranges::any_of (desk_.song().tracks, [] (const auto& t) { return ! t->clips.empty(); }) ? time : 0);
    }
  };
  if (s.getValue ("main") == "mix") main (Main::mix); else if (s.getValue ("main") == "play") main (Main::play);
  addMouseListener (this, true);
  setSize (1440, 860);
  heard();
  startTimerHz (30);
  frames = std::make_unique<juce::VBlankAttachment> (this, [this] {
    const auto now = juce::Time::getMillisecondCounter();
    if (now - drawnAt < 12) return; // 60 a second are enough on a faster screen
    drawnAt = now;
    follow();
  });
}
Shell::~Shell() {
  audio.deafen(); audio.played = nullptr; audio.midiChanged = nullptr;
  frames.reset(); stopTimer();
  audio.cardChanged = nullptr;
  ice.changed = learner_.changed = nullptr; ice.stop(); learner_.stop();
  fetch_.stop(); fetch_.arrived = nullptr; fetch_.over = nullptr;
  desk_.heard = nullptr; desk_.say = nullptr; desk_.arrived = nullptr; desk_.trouble = nullptr;
  if (callout) callout->dismiss();
  sheet.reset(); bed.reset(); panel.reset(); console.reset(); effects_.reset(); voice.reset(); roll.reset(); rows.reset(); play.reset(); mixing.reset(); ribbon.reset(); top.reset();
}

void Shell::begin() {
  openBank (settings_); openRecordings (settings_);
  const auto wrong = audio.open();
  if (! audio.devices.getCurrentAudioDevice()) say (wrong.isNotEmpty() ? wrong : juce::String ("No sound card was found, so nothing can be heard. Choose one under Sound card in the project menu."));
  if (const auto was = desk_.stuck(); ! was.empty()) {
    ask (std::make_unique<Question> ("Open " + str (was) + " again?", "The app closed while it was opening it. Nothing was lost.", std::vector<std::pair<juce::String, std::function<void()>>> {
      { "Start with an empty project", nullptr }, { "Open it again", [this] { desk_.resume (true); } } }));
  } else desk_.resume();
}

// ---------- what goes on
void Shell::timerCallback() {
  touch_.tick();
  pen_.tick (juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown());
  desk_.tick();
  ice.tick();
  learner_.tick();
  fetch_.tick();
  measure();
  if (const bool on_ = desk_.player.playing(); on_ != played) { played = on_; if (! on_) touch_.releaseNotes(); }
  if (const bool f = juce::Process::isForegroundProcess(); f != focused) { focused = f; if (! f) bed->lift (true); } // the keys come up elsewhere
  if (line.isNotEmpty() && juce::Time::getMillisecondCounter() - saidAt > 12000) { line.clear(); words(); }
  const auto now = audio.devices.getCurrentAudioDevice() ? juce::String() : juce::String ("No sound card is open");
  if (now != card) { card = now; words(); }
}
void Shell::measure() {
  auto& p = desk_.player;
  const auto& s = desk_.song();
  const double now = juce::Time::getMillisecondCounterHiRes() / 1000;
  const bool plays = p.playing() && ! p.counting();
  if (s.id != measured) { measured = s.id; work.clear(); measuredAt = 0; }
  work.look (now, plays, { p.gaps(), p.slow(), audio.dropouts() }, p.load(), p.longest());
  if (! plays) { measuredAt = 0; return; }
  if (measuredAt > 0 && now - measuredAt < .5) return;
  const auto ask = [&] (const std::string& id) { const double x = p.worked (id); if (measuredAt > 0) work.worked (id, x, now - measuredAt); };
  for (const auto* list : { &s.tracks, &s.buses }) for (const auto& t : *list) ask (t->id);
  ask ({});
  measuredAt = now;
}
void Shell::heard() {
  const auto& d = desk_;
  touch_.sync(); ears.sync();
  rhythm.sync();
  top->sync(); ribbon->sync(); rows->sync(); play->sync(); panel->sync(); voice->sync(); roll->sync(); console->sync(); bed->sync(); mixing->sync();
  auto& r = *ribbon;
  const auto& bench = rows->tools.bench;
  const bool some = inNotes() ? ! roll->roll.picked().empty() : bench.any() || ! d.marked().empty();
  r.copy.setEnabled (some); r.remove.setEnabled (some); r.paste.setEnabled (boardText().isNotEmpty()); r.split.setEnabled (bench.any());
  auto& s = settings_;
  s.setValue ("snap", d.snap); s.setValue ("count", d.countIn); s.setValue ("click", d.metronome);
  juce::StringArray list; for (const auto& f : d.recent) list.add (f.getFullPathName());
  s.setValue ("recent", list.joinIntoString ("\n"));
  if (auto* w = findParentComponentOfClass<juce::DocumentWindow>()) w->setName (str (d.song().name) + (d.changed() ? " *" : ""));
}
void Shell::follow() {
  const auto& s = desk_.song();
  peaks.clear(); peaks[{}] = desk_.player.peak ({});
  for (const auto* list : { &s.tracks, &s.buses }) for (const auto& t : *list) peaks[t->id] = desk_.player.peak (t->id);
  top->follow(); ribbon->follow(); rows->follow(); roll->follow(); console->follow(); voice->follow(); effects_->follow(); mixing->follow(); play->follow(); ears.follow();
}
void Shell::sure (const juce::String& title, const juce::String& lost, const juce::String& yes, std::function<void()> then) {
  ask (std::make_unique<Question> (title, lost, std::vector<std::pair<juce::String, std::function<void()>>> { { "Cancel", nullptr }, { yes, std::move (then) } }, true));
}
void Shell::say (const juce::String& t) { line = t; saidAt = juce::Time::getMillisecondCounter(); words(); }
void Shell::words() { bed->say (line, card); panel->say (line.isEmpty() ? card : line); }
void Shell::trouble (const std::string& t) { ask (std::make_unique<Question> ("That did not work", str (t), std::vector<std::pair<juce::String, std::function<void()>>> { { "OK", nullptr } })); }
void Shell::ask (std::unique_ptr<Sheet> s) {
  if (callout) callout->dismiss();
  juce::PopupMenu::dismissAllActiveMenus();
  const auto away = [this] {
    if (! sheet) return;
    sheet->setVisible (false); removeChildComponent (sheet.get());
    juce::MessageManager::callAsync ([old = std::shared_ptr<Sheet> (std::move (sheet))] {}); // it may be in the middle of something
    if (isShowing()) grabKeyboardFocus();
  };
  away();
  sheet = std::move (s);
  sheet->dismiss = away;
  addAndMakeVisible (*sheet);
  sheet->setBounds (getLocalBounds());
  if (isShowing()) sheet->appeared();
}

// ---------- files
juce::File Shell::home() const {
  if (const auto p = settings_.getValue ("home"); juce::File::isAbsolutePath (p)) return p;
  return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Homemade DAW");
}
void Shell::leave (std::function<void()> then) {
  if (! desk_.changed()) { then(); return; }
  ask (std::make_unique<Question> ("Save " + str (desk_.song().name) + " first?", desk_.savedAt() != juce::File() ? "It has changes since it was last saved." : "It has not been saved on your computer.", std::vector<std::pair<juce::String, std::function<void()>>> {
    { "Cancel", nullptr }, { "Don\u2019t save"_u, then }, { "Save", [this, then] { save (then); } } }));
}
void Shell::newProject() { leave ([this] { ask (std::make_unique<NewSheet> (settings_, [this] (Desk::Fresh f) { desk_.create (f); })); }); }
void Shell::open (const juce::File& f) { desk_.open (f); }
static std::vector<OpenSheet::Demo> demos() {
  std::vector<OpenSheet::Demo> out;
  const auto text_ = [] (const daw::Json& x, const char* k) { return str (x[k].get<std::string>()); };
  for (const auto& x : daw::Json::parse (DawDemos::demos_json, DawDemos::demos_json + DawDemos::demos_jsonSize)) {
    const int s = juce::roundToInt (x["seconds"].get<double>());
    out.push_back ({ text_ (x, "id"), text_ (x, "name"), text_ (x, "about"), juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2) + ", " + plain (x["bpm"].get<double>()) + " BPM" });
  }
  return out;
}
void Shell::openProject() {
  leave ([this] {
    std::vector<juce::File> all = desk_.recent;
    for (const auto& f : home().findChildFiles (juce::File::findDirectories, false)) if (std::ranges::find (all, f) == all.end()) all.push_back (f);
    ask (std::make_unique<OpenSheet> (all, home(), [this] (juce::File f) { open (f); }, demos(), [this] (juce::String id) { openDemo (id); }));
  });
}
void Shell::save (std::function<void()> then) {
  if (desk_.folder() == juce::File()) { saveAs (then); return; }
  desk_.save ([then] (bool well) { if (well && then) then(); });
}
void Shell::saveAs (std::function<void()> then) {
  const auto at = desk_.folder();
  ask (std::make_unique<SaveSheet> (str (desk_.song().name), at == juce::File() ? home() : at.getParentDirectory(), [this, then] (juce::String name, juce::File in) {
    settings_.setValue ("home", in.getFullPathName());
    desk_.rename (name.toStdString());
    desk_.save (in.getChildFile (daw::fileName (name, Song::UNNAMED)), [then] (bool well) { if (well && then) then(); });
  }));
}
void Shell::options() {
  ask (std::make_unique<OptionsSheet> (desk_, [this] (juce::String n) { desk_.rename (n.toStdString()); }, [this] { desk_.folder().revealToUser(); }, [this] { saveAs(); }));
}
void Shell::openDemo (const juce::String& id) {
  const auto at = data.getChildFile ("Demo songs").getChildFile (id + ".zip");
  desk_.openCopy ([at, id] {
    int size = 0;
    const auto* bytes = DawDemos::getNamedResource ((id + "_zip").toRawUTF8(), size);
    if (! bytes || ! at.getParentDirectory().createDirectory() || ! at.replaceWithData (bytes, (size_t) size)) throw std::runtime_error ("The demo song could not be written to " + at.getParentDirectory().getFullPathName().toStdString() + ".");
    return at;
  });
}
void Shell::missing() {
  std::function<void()> get; // for a song that plays recordings which are not here
  for (const auto& t : desk_.song().tracks) if (const auto* s = t->type == "sampler" && ! t->clips.empty() && ! t->isFrozen() ? t->source ("sampler") : nullptr) { // read before they are needed
    const auto name = daw::edit::settingOf ("sampler", s->value ("params", daw::Json::object()), "instrument");
    const auto& kit = daw::inst::Recordings::kit (name.is_string() ? name.get<std::string>() : std::string());
    daw::inst::Recordings::current()->load (kit);
    if (! daw::inst::Recordings::current()->has (kit) && ! get && ! fetch_.busy()) get = [this, id = kit.id] { getRecordings (*this, id); };
  }
  const auto what = daw::Project::from (desk_.song().json()).missing();
  if (! what.empty() && ! sheet) ask (std::make_unique<MissingSheet> (str (desk_.song().name), what, std::move (get)));
}
void Shell::projectMenu (juce::Component& under) {
  juce::PopupMenu m;
  const bool saved = desk_.folder() != juce::File();
  item (m, "New project\u2026"_u, {}, true, [this] { newProject(); });
  item (m, "Open\u2026"_u, keysOf ('O'), true, [this] { openProject(); });
  m.addSeparator();
  item (m, "Save", keysOf ('S'), true, [this] { save(); });
  item (m, "Save as\u2026"_u, keysOf ('S', true), true, [this] { saveAs(); });
  m.addSeparator();
  item (m, "Export the mix\u2026"_u, {}, true, [this] { exportMix(); });
  item (m, "Project options\u2026"_u, {}, true, [this] { options(); });
  item (m, "Sound card\u2026"_u, {}, true, [this] { soundCard(); });
  item (m, "Show in folder", {}, saved, [this] { desk_.folder().revealToUser(); });
  m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (under).withMinimumWidth (190).withParentComponent (this));
}

// ---------- tracks
std::vector<std::string> Shell::chosenTracks() const {
  std::vector<std::string> out;
  for (const auto& t : desk_.song().tracks) if (desk_.isMarked (t->id)) out.push_back (t->id);
  return out;
}
void Shell::addTrack() {
  std::string id;
  desk_.change ([&] (Song& s) { id = daw::edit::addTrack (s, "synth"); });
  desk_.mark (id);
  desk_.tick(); rows->reveal (id);
}
void Shell::removeTracks (const std::vector<std::string>& ids) {
  const auto& s = desk_.song();
  if (ids.empty()) return;
  size_t blocks = 0;
  for (const auto& id : ids) if (const auto* t = s.strip (id)) blocks += t->clips.size();
  const auto who = names (ids);
  const auto lost = ids.size() == 1 ? blocks == 0 ? juce::String ("The track is empty.") : "Its " + (blocks == 1 ? juce::String ("block") : juce::String (blocks) + " blocks") + " and effects go too."
                                    : "Their " + (blocks == 0 ? juce::String() : str (count (blocks)) + " and ") + "effects go too.";
  ask (std::make_unique<Question> ("Are you sure you want to delete " + who + "?", lost + " Undo can bring " + (ids.size() == 1 ? "it" : "them") + " back until you close the app.", std::vector<std::pair<juce::String, std::function<void()>>> {
    { "Cancel", nullptr }, { "Delete", [this, ids, who] {
      if (desk_.change ([&] (Song& x) { daw::edit::removeTracks (x, ids); })) say ("Deleted " + who + ". Undo brings " + (ids.size() == 1 ? "it" : "them") + " back.");
    } } }, true));
}
/* The menu of a strip, the same on its row and in the Mixer. What it does is done to all that are marked, if this is one of them. */
void Shell::trackMenu (const std::string& id) {
  const auto* t = desk_.at (id);
  if (t && t->type == "drum" && routes.several().size() < 2) { rhythm.menu (id, [this, id] { if (panel->mixing() && ! panel->hidden()) console->rename (id); else if (unfolded (*desk_.song().track (Place (id).track))) rows->rename (id); }, *rows); return; }
  juce::PopupMenu m;
  if (id.empty()) { m.addSectionHeader ("Master"); item (m, "Show effects", {}, true, [this] { routes.open ({}); }); item (m, "Export the mix\u2026"_u, {}, true, [this] { exportMix(); }); open (m, 170); return; }
  if (! t) return;
  auto list = routes.several();
  if (std::ranges::find (list, id) == list.end()) list = { id };
  const auto n = list.size();
  const bool all = std::ranges::all_of (list, [&] (const auto& x) { return desk_.song().track (x) != nullptr; });
  const auto some = n > 1 ? " " + str (count (n, all ? "track" : "strip")) : juce::String();
  const auto turn = [this, list] (bool daw::Strip::* what, bool to) { desk_.turn ([&] (Song& s) { for (const auto& x : list) turnStrip (s, x, [&] (daw::Strip& y) { y.*what = to; }); }); };
  const auto go = [this, id] (Panel::View v) { return [this, id, v] { desk_.show (id); panel->show (v); }; };
  m.addSectionHeader (str (t->name));
  item (m, "Rename", {}, true, [this, id] { if (panel->mixing()) console->rename (id); else rows->rename (id); });
  if (! t->bus && t->type != "drum") {
    item (m, "Duplicate" + some, keysOf ('D'), true, [this] { duplicateTracks(); });
    item (m, "Copy" + some, keysOf ('C'), true, [this] { copyTracks(); });
    item (m, boardText().isEmpty() ? juce::String ("Paste") : "Paste " + boardText(), keysOf ('V'), boardText().isNotEmpty() && ! std::holds_alternative<CopiedNotes> (board), [this] { paste(); });
    m.addSeparator();
    juce::PopupMenu kinds;
    for (const auto* k : KINDS) { juce::PopupMenu::Item i (str (kindName (k))); i.isTicked = t->type == k; i.isEnabled = ! t->isFrozen(); i.itemID = 80; i.action = [this, id, kind = std::string (k)] { desk_.change ([&] (Song& s) { if (auto* x = s.edit (id)) setKind (*x, kind); }); desk_.show (id); if (! panel->hidden()) panel->show (Panel::View::sound); }; kinds.addItem (std::move (i)); }
    m.addSubMenu ("Sound source", kinds);
    if (t->type != "audio" || t->isFrozen()) item (m, (t->isFrozen() ? "Unfreeze" : "Freeze") + (all ? some : juce::String()), {}, t->isFrozen() || canFreeze (*t), [this, id] { freeze (id); });
    if (t->isFrozen()) item (m, "Accept the freeze\u2026"_u, {}, true, [this, id] { acceptFreeze (id); });
  }
  item (m, "Color\u2026"_u, {}, true, [this, id] { colors (id, *rows); });
  m.addSeparator();
  item (m, "Mute", {}, true, [turn, on_ = ! t->strip.mute] { turn (&daw::Strip::mute, on_); }, t->strip.mute);
  item (m, "Solo", {}, true, [turn, on_ = ! t->strip.solo] { turn (&daw::Strip::solo, on_); }, t->strip.solo);
  m.addSeparator();
  item (m, t->bus ? "Show what plays into it" : "Show sound", {}, true, go (Panel::View::sound));
  if (! t->bus && t->type != "audio") item (m, "Show piano roll", {}, true, go (Panel::View::notes));
  item (m, "Show effects", {}, true, [this, id] { routes.open (id); });
  if (above == Main::arrange) item (m, "Show automation", "A", true, [this] { rows->showMoves (! rows->moves.open()); }, rows->moves.open());
  m.addSeparator();
  if (t->bus) item (m, "New bus", {}, true, [this] { routes.newBus ({}); });
  else item (m, n > 1 ? "New bus for" + some : juce::String ("New bus for this track"), {}, true, [this, list] { routes.newBus (list); });
  routes.sendItems (m, list);
  if (n > 1 && all) {
    const bool sides = n == 2 && std::ranges::all_of (list, [&] (const auto& x) { return desk_.song().track (x)->type == "audio"; });
    item (m, sides ? juce::String ("Join as left and right\u2026"_u) : "Consolidate" + some + "\u2026"_u, {}, true, [this, sides] { if (sides) joinSides(); else consolidate(); });
  }
  if (t->type == "drum") { open (m, 200); return; }
  m.addSeparator();
  if (t->bus) item (m, "Delete bus\u2026"_u, {}, true, [this, id] { routes.removeBus (id); });
  else item (m, n > 1 && all ? "Delete" + some + "\u2026"_u : "Delete track\u2026"_u, {}, true, [this, id, list, all] { removeTracks (all ? list : std::vector { id }); });
  open (m, 200);
}
void Shell::colors (const std::string& id, juce::Component& under) {
  const auto* t = desk_.at (id);
  if (! t) return;
  auto* strip = panel->mixing() && ! panel->hidden() && &under == rows.get() ? console->find (id, {}) : nullptr;
  int y = View::RULER + 31 - rows->at.top, high = rows->at.row;
  for (const auto& r : rows->plan()) if (r.kind == Tracks::Row::Kind::track ? desk_.song().tracks[(size_t) r.track]->id == id : r.kind == Tracks::Row::Kind::drum && r.strip == id) { y += r.y; high = r.high; }
  const auto area = strip ? getLocalArea (strip, strip->getLocalBounds().removeFromTop (20)) : t->bus ? getLocalArea (panel.get(), juce::Rectangle<int> (160, 8, 130, 27)) : &under == rows.get() || ! under.isShowing() ? getLocalArea (rows.get(), juce::Rectangle<int> (0, y, 12, high)) : getLocalArea (&under, under.getLocalBounds().withWidth (12));
  callout = &juce::CallOutBox::launchAsynchronously (std::make_unique<Swatches> (t->color, [this, id, t_ = t->type] (int c) {
    if (callout) callout->dismiss();
    if (t_ == "drum") { desk_.change ([&] (Step& s) { s.sounds.push_back (Place (id).track); }, [&] (Song& s) { dyeStrip (s, id, c); }); return; }
    desk_.change ([&] (Song& s) { // all that are marked, if it is one of them
      for (const auto* list : { &s.tracks, &s.buses }) for (const auto& x : *list) if (x->id == id || (desk_.isMarked (id) && desk_.isMarked (x->id))) s.edit (x->id)->color = c;
    });
  }), area, this);
}
void Shell::signature (const std::string& id, int bar, juce::Rectangle<int> under) {
  callout = &juce::CallOutBox::launchAsynchronously (std::make_unique<SignEditor> (*this, id, bar), getLocalArea (nullptr, under), this);
}
void Shell::exportMix() { if (take_.on()) record(); ask (std::make_unique<ExportSheet> (desk_, settings_, home())); }
void Shell::soundCard() { ask (std::make_unique<CardSheet> (audio, [this] (juce::String t) { say (t); })); }

void Shell::showLoad (juce::Component& under) {
  if (callout) { callout->dismiss(); return; }
  callout = &juce::CallOutBox::launchAsynchronously (std::make_unique<LoadBox> (*this), getLocalArea (&under, under.getLocalBounds()), this);
}
void Shell::sizes (juce::Component& under) {
  if (callout) { callout->dismiss(); return; }
  callout = &juce::CallOutBox::launchAsynchronously (std::make_unique<SizeBox> ([this] { return size(); }, [this, safe = SafePointer (&under)] (int n) {
    zoom (n);
    if (callout && safe) callout->updatePosition (getLocalArea (safe, safe->getLocalBounds()), getLocalBounds());
  }), getLocalArea (&under, under.getLocalBounds()), this);
}

// ---------- the window
void Shell::main (Main to) {
  if (to == Main::mix) desk_.pick ({}); // nobody sees what is chosen there
  above = to; settings_.setValue ("main", to == Main::mix ? "mix" : to == Main::play ? "play" : "arrange");
  play->setVisible (to == Main::play); rows->setVisible (to != Main::play);
  rows->covered (to == Main::mix);
  ribbon->sync(); resized();
}
void Shell::zoom (int percent) { settings_.setValue ("size", percent); if (sized) sized(); }
void Shell::mode (bool dark) { setDark (dark); look.refresh(); sendLookAndFeelChange(); heard(); repaint(); }
void Shell::switchMode() { mode (! theme().dark); settings_.setValue ("dark", theme().dark); }

void Shell::resized() {
  auto r = getLocalBounds();
  top->setBounds (r.removeFromTop (TOP).withTrimmedTop (8).reduced (12, 0));
  ribbon->setBounds (r.removeFromTop (RIBBON));
  r.removeFromTop (1);
  bed->setVisible (! panel->hidden());
  if (bed->isVisible()) bed->setBounds (r.removeFromBottom (bed->tall()));
  panel->most = r.getHeight() - (above == Main::arrange ? 170 : std::max (170, std::min (350, getHeight() * 48 / 100)));
  panel->setBounds (r.removeFromBottom (std::clamp (panel->tall (getHeight()), panel->least(), std::max (panel->least(), panel->most))));
  rows->setBounds (r); play->setBounds (r);
  if (sheet) sheet->setBounds (getLocalBounds());
}
void Shell::paint (juce::Graphics& g) {
  const auto& t = theme();
  g.fillAll (t.ground);
  g.setColour (t.line); g.fillRect (0, TOP + RIBBON, getWidth(), 1);
}
void Shell::mouseDown (const juce::MouseEvent& e) {
  // commands are about notes once one has clicked into the piano roll, and about blocks and tracks after a click into the Tracks view
  const auto in = [&] (const juce::Component& c) { return e.eventComponent == &c || c.isParentOf (e.eventComponent); };
  if (const bool now = in (*roll) || (! in (*rows) && roll->active); now != roll->active) { roll->active = now; heard(); }
  if (panel->ofMaster() && in (*rows) && desk_.current()) { panel->leaveMaster(); }
  // a click anywhere else ends typing
  auto* f = getCurrentlyFocusedComponent();
  if (auto* text = dynamic_cast<juce::TextEditor*> (f); text && ! sheet && e.eventComponent != text && ! text->isParentOf (e.eventComponent) && ! dynamic_cast<juce::TextEditor*> (e.eventComponent)) grabKeyboardFocus();
}
bool Shell::keyPressed (const juce::KeyPress& k) {
  if (sheet) return true;
  const auto m = k.getModifiers();
  const int c = juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) k.getKeyCode());
  const bool shift = m.isShiftDown();
  auto& d = desk_;
  auto& notes = *roll;
  if (m.isCommandDown() && ! m.isAltDown()) {
    switch (c) {
      case 's': grabKeyboardFocus(); if (shift) saveAs(); else save(); return true;
      case 'o': openProject(); return true;
      case 'z': undo (shift); return true;
      case 'y': undo (true); return true;
      case 'd': duplicate(); return true;
      case 'c': copy(); return true;
      case 'x': cut(); return true;
      case 'e': rows->tools.bench.split(); return true;
      case 'j': rows->tools.bench.join(); return true;
      case 'a': if (inNotes()) { notes.roll.selectAll(); heard(); } else rows->tools.bench.selectAll(); return true;
      case 'v': paste(); return true;
      case 'l': d.loopOn (! d.song().loop.on); return true;
      default: break;
    }
    if (inNotes()) {
      if (k.isKeyCode (juce::KeyPress::rightKey)) { notes.zoom (notes.pps * 1.25); return true; }
      if (k.isKeyCode (juce::KeyPress::leftKey)) { notes.zoom (notes.pps * .8); return true; }
      if (k.isKeyCode (juce::KeyPress::upKey)) { notes.setKey (notes.key * .8); return true; }
      if (k.isKeyCode (juce::KeyPress::downKey)) { notes.setKey (notes.key * 1.25); return true; }
    }
    if (k.getKeyCode() == juce::KeyPress::rightKey) { rows->zoom (rows->at.pps * 1.25); return true; }
    if (k.getKeyCode() == juce::KeyPress::leftKey) { rows->zoom (rows->at.pps * .8); return true; }
    if (k.getKeyCode() == juce::KeyPress::upKey) { rows->zoomRows (rows->at.row * .8); return true; }
    if (k.getKeyCode() == juce::KeyPress::downKey) { rows->zoomRows (rows->at.row * 1.25); return true; }
    return false;
  }
  if (above == Main::play && ! m.isAnyModifierKeyDown() && ! roll->active && play->drums.key (k)) return true;
  if (bed->press (k)) return true;
  if (k.isKeyCode (juce::KeyPress::spaceKey)) { if (shift) d.stop(); else d.playPause(); return true; }
  if (k.isKeyCode (juce::KeyPress::deleteKey) || k.isKeyCode (juce::KeyPress::backspaceKey)) { if (inNotes() || rows->tools.bench.any()) remove (shift); return true; } // a track has its own question, from its X
  if (k.isKeyCode (juce::KeyPress::escapeKey)) { touch_.silence(); if (rows->tools.busy()) rows->tools.drop(); else if (console->drop() || panel->drop() || notes.drop()) {} else if (d.holding()) d.giveUp(); else if (d.player.playing()) d.pause(); else if (inNotes() && ! notes.roll.picked().empty()) { notes.roll.pick ({}); heard(); } else if (! rows->tools.escape()) { d.pick ({}); if (d.marked().size() > 1) d.mark (d.track()); } return true; }
  if (inNotes()) {
    const int side = k.isKeyCode (juce::KeyPress::rightKey) ? 1 : k.isKeyCode (juce::KeyPress::leftKey) ? -1 : 0, up_ = k.isKeyCode (juce::KeyPress::upKey) ? 1 : k.isKeyCode (juce::KeyPress::downKey) ? -1 : 0;
    if (side || up_) { notes.arrow (side, up_, shift); notes.sync(); return true; }
  }
  if (const int by = k.isKeyCode (juce::KeyPress::rightKey) ? 1 : k.isKeyCode (juce::KeyPress::leftKey) ? -1 : 0) { if (d.blocks().empty()) return false; rows->tools.nudge (by, shift); return true; }
  if (const int up_ = k.isKeyCode (juce::KeyPress::upKey) ? 1 : k.isKeyCode (juce::KeyPress::downKey) ? -1 : 0; up_ && m.isAltDown() && ! d.blocks().empty()) { rows->tools.bench.louder (up_ * (shift ? .1 : 1)); return true; }
  if (! m.isAnyModifierKeyDown()) {
    if (rows->tools.letter (k.getKeyCode())) return true;
    if (c == 'r') { record(); return true; }
    if (c == 'a') { rows->showMoves (! rows->moves.open()); return true; }
    if (c == 't') { rows->tools.menu (ribbon->tool); return true; }
    if (c == 'x') { panel->showMixer (! panel->mixing()); if (panel->mixing()) console->reveal (d.track()); return true; }
  }
  return false;
}
void Shell::modifierKeysChanged (const juce::ModifierKeys& m) { if (! sheet && ! rows->tools.busy()) rows->tools.hold (m.isCommandDown() && ! m.isAltDown()); }

} // namespace ui
