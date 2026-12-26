#include "Shell.h"
#include "../engine/Names.h"
#include "Example.h"

#include <cmath>

namespace ui {

using namespace daw::edit;

namespace {
  constexpr int TOP = 54, RIBBON = 50;
  juce::String count (size_t n, const char* what) { return juce::String (n) + " " + what + (n == 1 ? "" : "s"); }
  juce::String names (const Song& s, const std::vector<std::string>& ids) {
    juce::StringArray all;
    for (const auto& id : ids) all.add (str (s.stripName (id)));
    if (all.size() < 3) return all.joinIntoString (" and ");
    return all.joinIntoString (", ", 0, all.size() - 1) + ", and " + all[all.size() - 1];
  }
  /* What stands beside a command in a menu, as this computer writes it. */
  juce::String keys (int key, bool shift = false) { return juce::KeyPress (key, juce::ModifierKeys (juce::ModifierKeys::commandModifier | (shift ? juce::ModifierKeys::shiftModifier : 0)), 0).getTextDescriptionWithIcons(); }
  void item (juce::PopupMenu& m, const juce::String& text, const juce::String& shortcut, bool active, std::function<void()> f) {
    juce::PopupMenu::Item i (text);
    i.shortcutKeyDescription = shortcut; i.isEnabled = active; i.action = std::move (f); i.itemID = m.getNumItems() + 1;
    m.addItem (std::move (i));
  }
}

Shell::Shell (Look& l, juce::PropertiesFile& s, const juce::File& data_) : audio (&s), look (l), settings_ (s), data (data_), desk_ (audio.player, data_) {
  setWantsKeyboardFocus (true); setOpaque (true); setFocusContainerType (FocusContainerType::keyboardFocusContainer);
  setDark (s.containsKey ("dark") ? s.getBoolValue ("dark") : juce::Desktop::getInstance().isDarkModeActive()); // the computer's own the first time
  look.refresh();
  desk_.snap = s.getBoolValue ("snap", true); desk_.countIn = s.getBoolValue ("count"); desk_.setMetronome (s.getBoolValue ("click"));
  for (const auto& p : juce::StringArray::fromLines (s.getValue ("recent"))) if (juce::File::isAbsolutePath (p)) desk_.recent.emplace_back (p);
  top = std::make_unique<Display> (*this); ribbon = std::make_unique<Controls> (*this); rows = std::make_unique<Tracks> (*this);
  for (juce::Component* c : std::initializer_list<juce::Component*> { top.get(), ribbon.get(), rows.get() }) addAndMakeVisible (c);
  desk_.heard = [this] { heard(); };
  desk_.say = [this] (const std::string& t) { say (str (t)); };
  desk_.trouble = [this] (const std::string& t) { trouble (t); };
  audio.cardChanged = [this] { desk_.card (audio.sampleRate()); };
  auto& r = *ribbon;
  r.copy.onClick = [this] { duplicate(); }; r.paste.onClick = [this] { paste(); }; r.remove.onClick = [this] { remove(); };
  rows->dropped = [this] (const juce::StringArray& f, const std::string&, double) {
    const juce::File one (f[0]);
    const bool project = f.size() == 1 && (one.hasFileExtension ("zip") || one.getChildFile ("project.json").existsAsFile() || one.getFileName() == "project.json");
    if (project) leave ([this, one] { open (one.getFileName() == "project.json" ? one.getParentDirectory() : one); });
    else say ("Drop a project folder or its zip here to open it. Sounds can be brought in here in a later version.");
  };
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
  frames.reset(); stopTimer();
  audio.cardChanged = nullptr;
  desk_.heard = nullptr; desk_.say = nullptr; desk_.trouble = nullptr;
  if (callout) callout->dismiss();
  sheet.reset(); rows.reset(); ribbon.reset(); top.reset();
}

void Shell::begin() {
  const auto wrong = audio.open();
  if (! audio.devices.getCurrentAudioDevice()) say (wrong.isNotEmpty() ? wrong : juce::String ("No sound card was found, so nothing can be heard. Click Load to choose one."));
  if (const auto was = desk_.stuck(); ! was.empty()) {
    ask (std::make_unique<Question> ("Open " + str (was) + " again?", "The app closed while it was opening it. Nothing was lost.", std::vector<std::pair<juce::String, std::function<void()>>> {
      { "Start with an empty project", nullptr }, { "Open it again", [this] { desk_.resume (true); } } }));
  } else desk_.resume();
}

// ---------- what goes on
void Shell::timerCallback() {
  desk_.tick();
  if (line.isNotEmpty() && juce::Time::getMillisecondCounter() - saidAt > 12000) { line.clear(); repaint (foot()); }
  const auto now = audio.devices.getCurrentAudioDevice() ? juce::String() : juce::String ("No sound card is open");
  if (now != card) { card = now; repaint (foot()); }
}
void Shell::heard() {
  const auto& d = desk_;
  top->sync(); ribbon->sync(); rows->sync();
  auto& r = *ribbon;
  const bool tracks_ = ! d.marked().empty(), blocks = ! d.blocks().empty();
  r.copy.setEnabled (tracks_); r.remove.setEnabled (tracks_ || blocks); r.paste.setEnabled (! board.empty());
  auto& s = settings_;
  s.setValue ("snap", d.snap); s.setValue ("count", d.countIn); s.setValue ("click", d.metronome);
  juce::StringArray list; for (const auto& f : d.recent) list.add (f.getFullPathName());
  s.setValue ("recent", list.joinIntoString ("\n"));
  if (auto* w = findParentComponentOfClass<juce::DocumentWindow>()) w->setName (str (d.song().name) + (d.changed() ? " *" : ""));
}
void Shell::say (const juce::String& t) { line = t; saidAt = juce::Time::getMillisecondCounter(); repaint (foot()); }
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
void Shell::openProject() {
  leave ([this] {
    std::vector<juce::File> all = desk_.recent;
    for (const auto& f : home().findChildFiles (juce::File::findDirectories, false)) if (std::ranges::find (all, f) == all.end()) all.push_back (f);
    ask (std::make_unique<OpenSheet> (all, home(), [this] (juce::File f) { open (f); }));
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
void Shell::loadExample() {
  leave ([this] {
    const auto at = data.getChildFile ("Example").getChildFile (JUCE_APPLICATION_VERSION_STRING);
    desk_.openCopy ([at] {
      const auto there = at.getChildFile ("Example song");
      if (there.getChildFile ("project.json").existsAsFile()) return there;
      at.deleteRecursively(); // half of one
      return makeExample (at);
    });
  });
}
void Shell::projectMenu (juce::Component& under) {
  juce::PopupMenu m;
  const bool saved = desk_.folder() != juce::File();
  item (m, "New project\u2026"_u, {}, true, [this] { newProject(); });
  item (m, "Open\u2026"_u, keys ('O'), true, [this] { openProject(); });
  m.addSeparator();
  item (m, "Save", keys ('S'), true, [this] { save(); });
  item (m, "Save as\u2026"_u, keys ('S', true), true, [this] { saveAs(); });
  m.addSeparator();
  item (m, "Project options\u2026"_u, {}, true, [this] { options(); });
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
  const auto who = names (s, ids);
  const auto lost = ids.size() == 1 ? blocks == 0 ? juce::String ("The track is empty.") : "Its " + (blocks == 1 ? juce::String ("block") : juce::String (blocks) + " blocks") + " and effects go too."
                                    : "Their " + (blocks == 0 ? juce::String() : count (blocks, "block") + " and ") + "effects go too.";
  ask (std::make_unique<Question> ("Are you sure you want to delete " + who + "?", lost + " Undo can bring " + (ids.size() == 1 ? "it" : "them") + " back until you close the app.", std::vector<std::pair<juce::String, std::function<void()>>> {
    { "Cancel", nullptr }, { "Delete", [this, ids, who] {
      if (desk_.change ([&] (Song& x) { daw::edit::removeTracks (x, ids); })) say ("Deleted " + who + ". Undo brings " + (ids.size() == 1 ? "it" : "them") + " back.");
    } } }, true));
}
void Shell::trackMenu (const std::string& id) {
  const auto* t = desk_.song().strip (id);
  if (! t) return;
  juce::PopupMenu m;
  const auto many = std::max<size_t> (1, chosenTracks().size());
  const auto turn = [this, id] (bool daw::Strip::* what) { desk_.turn ([&] (Song& s) { if (auto* x = s.edit (id)) x->strip.*what = ! (x->strip.*what); }); };
  item (m, "Rename", {}, true, [this, id] { rows->rename (id); });
  item (m, "Color\u2026"_u, {}, true, [this, id] { colors (id, *rows); });
  if (! t->bus) {
    juce::PopupMenu kinds;
    for (const auto* k : KINDS) { juce::PopupMenu::Item i (str (kindName (k))); i.isTicked = t->type == k; i.isEnabled = ! t->isFrozen(); i.itemID = 80; i.action = [this, id, kind = std::string (k)] { desk_.change ([&] (Song& s) { if (auto* x = s.edit (id)) setKind (*x, kind); }); }; kinds.addItem (std::move (i)); }
    m.addSubMenu ("Sound source", kinds);
  }
  m.addSeparator();
  for (auto [text, what, on_] : { std::tuple { "Mute", &daw::Strip::mute, t->strip.mute }, { "Solo", &daw::Strip::solo, t->strip.solo } }) {
    juce::PopupMenu::Item i (text); i.isTicked = on_; i.itemID = 90; i.action = [turn, w = what] { turn (w); }; m.addItem (std::move (i));
  }
  m.addSeparator();
  item (m, "Duplicate", keys ('D'), true, [this] { duplicate(); });
  item (m, "Copy", keys ('C'), true, [this] { copy(); });
  item (m, board.size() > 1 ? "Paste " + count (board.size(), "track") : juce::String ("Paste"), keys ('V'), ! board.empty(), [this] { paste(); });
  m.addSeparator();
  item (m, many > 1 ? "Delete " + count (many, "track") + "\u2026"_u : "Delete\u2026"_u, {}, true, [this] { removeTracks (chosenTracks()); });
  m.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (170).withParentComponent (this));
}
void Shell::colors (const std::string& id, juce::Component& under) {
  const auto* t = desk_.song().strip (id);
  if (! t || t->bus) return;
  const int place = desk_.song().place (id), y = View::RULER + 31 + place * rows->at.row - rows->at.top;
  const auto area = &under == rows.get() || ! under.isShowing() ? getLocalArea (rows.get(), juce::Rectangle<int> (0, y, 12, rows->at.row)) : getLocalArea (&under, under.getLocalBounds().withWidth (12));
  callout = &juce::CallOutBox::launchAsynchronously (std::make_unique<Swatches> (t->color, [this, id] (int c) {
    if (callout) callout->dismiss();
    desk_.change ([&] (Song& s) { // all that are marked, if it is one of them
      for (const auto& x : s.tracks) if (x->id == id || (desk_.isMarked (id) && desk_.isMarked (x->id))) s.edit (x->id)->color = c;
    });
  }), area, this);
}
void Shell::signature (const std::string& id, int bar, juce::Rectangle<int> under) {
  callout = &juce::CallOutBox::launchAsynchronously (std::make_unique<SignEditor> (*this, id, bar), getLocalArea (nullptr, under), this);
}
void Shell::soundCard() { ask (std::make_unique<CardSheet> (audio, [this] (juce::String t) { say (t); })); }

// ---------- editing
void Shell::undo (bool redo) { auto& d = desk_; if (redo ? ! d.canRedo() : ! d.canUndo()) return; say (redo ? "Redone" : "Undone"); if (redo) d.redo(); else d.undo(); }
void Shell::copy() {
  const auto ids = chosenTracks();
  if (ids.empty()) return;
  board.clear();
  for (const auto& id : ids) board.push_back (*desk_.song().track (id));
  say ("Copied " + names (desk_.song(), ids) + ". Paste adds " + (ids.size() == 1 ? "it" : "them") + " as new.");
  heard();
}
void Shell::addCopies (const std::vector<Track>& list, const juce::String& did) {
  if (list.empty()) return;
  const auto ids = chosenTracks();
  const auto after = ids.empty() ? desk_.track() : ids.back();
  int at = desk_.song().place (after) + 1;
  if (at == 0) at = (int) desk_.song().tracks.size();
  std::vector<std::string> made;
  desk_.change ([&] (Song& s) { for (const auto& t : list) made.push_back (addCopy (s, t, at++)); });
  desk_.mark (made[0]);
  for (size_t i = 1; i < made.size(); i++) desk_.mark (made[i], true);
  desk_.show (made[0]);
  desk_.tick(); rows->reveal (made[0]);
  say (did + " " + count (made.size(), "track") + ": " + names (desk_.song(), made) + ".");
}
void Shell::paste() { if (board.empty()) say ("Nothing has been copied yet."); else addCopies (board, "Pasted"); }
void Shell::duplicate() { std::vector<Track> list; for (const auto& id : chosenTracks()) list.push_back (*desk_.song().track (id)); addCopies (list, "Duplicated"); }
void Shell::remove() {
  const auto ids = desk_.blocks();
  if (ids.empty()) { removeTracks (chosenTracks()); return; }
  juce::StringArray iced;
  for (const auto& id : ids) if (const auto f = desk_.song().find (id); f && f->track->isFrozen()) iced.addIfNotAlreadyThere (str (f->track->name));
  if (! iced.isEmpty()) { say (iced[0] + " is frozen. Unfreeze it to change its notes."); return; }
  desk_.change ([&] (Song& s) { for (const auto& id : ids) if (const auto f = s.find (id)) { auto& clips = s.edit (f->track->id)->clips; std::erase_if (clips, [&] (const auto& k) { return k.id == id; }); } });
  say ("Deleted " + count (ids.size(), "block") + ". Undo brings " + (ids.size() == 1 ? "it" : "them") + " back.");
}

// ---------- the window
void Shell::mode (bool dark) { setDark (dark); look.refresh(); sendLookAndFeelChange(); heard(); repaint(); }
void Shell::switchMode() { mode (! theme().dark); settings_.setValue ("dark", theme().dark); }

void Shell::resized() {
  auto r = getLocalBounds();
  top->setBounds (r.removeFromTop (TOP).withTrimmedTop (8).reduced (12, 0));
  ribbon->setBounds (r.removeFromTop (RIBBON));
  r.removeFromTop (1);
  r.removeFromBottom (foot().getHeight());
  rows->setBounds (r);
  if (sheet) sheet->setBounds (getLocalBounds());
}
void Shell::paint (juce::Graphics& g) {
  const auto& t = theme();
  g.fillAll (t.ground);
  g.setColour (t.line); g.fillRect (0, TOP + RIBBON, getWidth(), 1);
  auto f = foot().reduced (14, 0);
  g.setFont (font (12)); g.setColour (t.soft);
  if (card.isNotEmpty()) g.drawText (card, f.removeFromRight ((int) textWidth (font (12), card) + 4), juce::Justification::centredRight, false);
  g.setColour (t.ink); g.drawText (line, f, juce::Justification::centredLeft, true);
}
void Shell::mouseDown (const juce::MouseEvent& e) { // a click anywhere else ends typing
  auto* f = getCurrentlyFocusedComponent();
  if (auto* text = dynamic_cast<juce::TextEditor*> (f); text && ! sheet && e.eventComponent != text && ! text->isParentOf (e.eventComponent) && ! dynamic_cast<juce::TextEditor*> (e.eventComponent)) grabKeyboardFocus();
}
bool Shell::keyPressed (const juce::KeyPress& k) {
  if (sheet) return true;
  const auto m = k.getModifiers();
  const int c = juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) k.getKeyCode());
  const bool shift = m.isShiftDown();
  auto& d = desk_;
  if (m.isCommandDown() && ! m.isAltDown()) {
    switch (c) {
      case 's': grabKeyboardFocus(); if (shift) saveAs(); else save(); return true;
      case 'o': openProject(); return true;
      case 'z': undo (shift); return true;
      case 'y': undo (true); return true;
      case 'd': duplicate(); return true;
      case 'c': copy(); return true;
      case 'x': if (! chosenTracks().empty()) say ("Tracks can be copied, but not cut."); return true;
      case 'v': paste(); return true;
      case 'l': d.loopOn (! d.song().loop.on); return true;
      default: break;
    }
    if (k.getKeyCode() == juce::KeyPress::rightKey) { rows->zoom (rows->at.pps * 1.25); return true; }
    if (k.getKeyCode() == juce::KeyPress::leftKey) { rows->zoom (rows->at.pps * .8); return true; }
    if (k.getKeyCode() == juce::KeyPress::upKey) { rows->zoomRows (rows->at.row * .8); return true; }
    if (k.getKeyCode() == juce::KeyPress::downKey) { rows->zoomRows (rows->at.row * 1.25); return true; }
    return false;
  }
  if (k.isKeyCode (juce::KeyPress::spaceKey)) { if (shift) d.stop(); else d.playPause(); return true; }
  if (k.isKeyCode (juce::KeyPress::deleteKey) || k.isKeyCode (juce::KeyPress::backspaceKey)) { if (! d.blocks().empty()) remove(); return true; } // a track has its own question, from its X
  if (k.isKeyCode (juce::KeyPress::escapeKey)) { if (d.holding()) d.giveUp(); else if (d.player.playing()) d.player.stop(); else { d.pick ({}); if (d.marked().size() > 1) d.mark (d.track()); } return true; }
  return false;
}

} // namespace ui
