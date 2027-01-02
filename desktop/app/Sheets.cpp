#include "Sheets.h"
#include "../engine/Names.h"

#include <cmath>
#include <ranges>

namespace ui {

using namespace daw::edit;

namespace {
  constexpr int PAD = 20, LABEL = 84, GAP = 10, ROW = 9;
  const char* const SIGNS[] { "4/4", "3/4", "2/4", "5/4", "6/8", "7/8", "12/8" };
  std::pair<int, int> signOf (const juce::String& s) { return { s.upToFirstOccurrenceOf ("/", false, false).getIntValue(), s.fromFirstOccurrenceOf ("/", false, false).getIntValue() }; }
  void quiet (juce::Label& l) { l.setFont (font()); l.setMinimumHorizontalScale (1); l.setBorderSize ({ 0, 0, 0, 0 }); l.setInterceptsMouseClicks (false, false); }
}

juce::String nice (const juce::File& f) {
  const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
 #if JUCE_WINDOWS
  return f.isAChildOf (home) ? f.getRelativePathFrom (home) : f.getFullPathName();
 #else
  return f == home ? juce::String ("~") : f.isAChildOf (home) ? "~/" + f.getRelativePathFrom (home) : f.getFullPathName();
 #endif
}

// ---------- what they have in common
Sheet::Sheet (const juce::String& t, int width) : title (t), wide (width) {
  setTitle (t); setWantsKeyboardFocus (true); setFocusContainerType (FocusContainerType::keyboardFocusContainer);
  addChildComponent (words); addChildComponent (foot);
}
Sheet::~Sheet() = default;
juce::TextLayout Sheet::Words::laid (int width) const { juce::AttributedString s; s.append (text, font(), soft ? theme().soft : theme().ink); s.setLineSpacing (2); juce::TextLayout l; l.createLayout (s, (float) width); return l; }
void Sheet::Words::paint (juce::Graphics& g) { laid (getWidth()).draw (g, getLocalBounds().toFloat()); }
void Sheet::say (const juce::String& t) { words.text = t; words.soft = false; words.setVisible (t.isNotEmpty()); resized(); words.repaint(); }
void Sheet::note (const juce::String& t) { if (t == foot.text) return; foot.text = t; foot.setVisible (t.isNotEmpty()); resized(); repaint(); foot.repaint(); }
void Sheet::row (const juce::String& label, std::vector<Part> parts, int height, bool top) {
  for (auto& p : parts) { addAndMakeVisible (p.what); if (p.what->getTitle().isEmpty()) p.what->setTitle (label); }
  rows.push_back ({ label, std::move (parts), height, top });
}
void Sheet::hide (juce::Component& c, bool h) { for (auto& r : rows) for (auto& p : r.parts) if (p.what == &c) { r.hidden = h; for (auto& q : r.parts) q.what->setVisible (! h); resized(); repaint(); return; } }
Press& Sheet::button (const juce::String& text, std::function<void()> f, bool main, bool left) {
  auto b = std::make_unique<Press> (text);
  b->onClick = std::move (f);
  if (main) { b->ground = theme().ink; b->ink = theme().ground; b->setColour (edge, theme().ink); }
  addAndMakeVisible (*b);
  ends.push_back ({ std::move (b), main, left });
  return *ends.back().button;
}
juce::TextEditor& Sheet::field (juce::TextEditor& e, const juce::String& name, const juce::String& text) {
  e.setTitle (name); e.setFont (font()); e.setSelectAllWhenFocused (true); e.setIndents (8, 6); e.setBorder ({ 0, 1, 0, 1 }); e.setText (text, false);
  e.setColour (well, juce::Colours::transparentBlack);
  typed (e);
  return e;
}
void Sheet::typed (juce::TextEditor& e) { e.onReturnKey = [this] { keyPressed (juce::KeyPress (juce::KeyPress::returnKey)); }; e.onEscapeKey = [this] { keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); }; }
juce::TextLayout Sheet::heading (int width) const { juce::AttributedString s; s.append (title, font (21, Weight::bold), theme().ink); s.setWordWrap (juce::AttributedString::byWord); juce::TextLayout l; l.createLayout (s, (float) width); return l; }
int Sheet::arrange (int width, bool place) {
  const auto o = place ? frame.getPosition() : juce::Point<int>();
  const int in = width - 2 * PAD;
  int y = 19 + (int) std::ceil (heading (in).getHeight());
  if (words.isVisible()) { const int h = (int) std::ceil (words.laid (in).getHeight()) + 3; y += 8; if (place) words.setBounds (o.x + PAD, o.y + y, in, h); y += h + 6; }
  y += 12;
  for (auto& r : rows) {
    if (r.hidden) continue;
    const int left = r.label.isEmpty() ? 0 : LABEL;
    if (place) {
      r.at = { o.x + PAD, o.y + y, LABEL, r.top ? 29 : r.height };
      int rest = in - left - GAP * ((int) r.parts.size() - 1), wild = 0;
      for (const auto& p : r.parts) { rest -= p.width; wild += p.width == 0; }
      int x = o.x + PAD + left;
      for (const auto& p : r.parts) { const int w = p.width ? p.width : rest / std::max (1, wild); p.what->setBounds (x, o.y + y, w, r.height); x += w + GAP; }
    }
    y += r.height + ROW;
  }
  if (foot.isVisible()) { const int h = (int) std::ceil (foot.laid (in).getHeight()) + 3; y += 3; if (place) foot.setBounds (o.x + PAD, o.y + y, in, h); y += h + 6; }
  y += 6;
  if (place) {
    int right = o.x + width - PAD, l = o.x + PAD;
    for (auto& e : ends | std::views::reverse) { const int w = (int) textWidth (font(), e.button->getButtonText()) + 26; if (e.left) { e.button->setBounds (l, o.y + y, w, 29); l += w + 7; } else { e.button->setBounds (right - w, o.y + y, w, 29); right -= w + 7; } }
  }
  return y + 29 + 19;
}
void Sheet::resized() {
  if (getWidth() == 0) return;
  const int w = std::min (wide, getWidth() - 20);
  frame = getLocalBounds().withSizeKeepingCentre (w, arrange (w, false));
  frame.setY (std::max (8, frame.getY() - 20));
  arrange (w, true);
}
void Sheet::paint (juce::Graphics& g) {
  g.fillAll (juce::Colours::black.withAlpha (.6f));
  const auto& t = theme();
  const auto r = frame.toFloat();
  g.setColour (t.key); g.fillRoundedRectangle (r, 12); g.setColour (t.ink); g.drawRoundedRectangle (r.reduced (.75f), 12, 1.5f);
  heading (frame.getWidth() - 2 * PAD).draw (g, frame.reduced (PAD, 18).toFloat());
  g.setColour (t.ink);
  g.setFont (font());
  for (const auto& x : rows) if (! x.hidden && x.label.isNotEmpty()) g.drawText (x.label, x.at, juce::Justification::centredLeft, false);
}
bool Sheet::keyPressed (const juce::KeyPress& k) {
  if (k == juce::KeyPress::escapeKey) { cancel(); return true; }
  if (k == juce::KeyPress::returnKey && ! careful) { for (auto& e : ends) if (e.main && e.button->isEnabled()) { e.button->triggerClick(); return true; } }
  return k != juce::KeyPress::tabKey; // no shortcut works while it asks
}

Question::Question (const juce::String& t, const juce::String& text, std::vector<std::pair<juce::String, std::function<void()>>> answers, bool careful_) : Sheet (t, 400) {
  careful = careful_;
  say (text);
  for (size_t i = 0; i < answers.size(); i++) button (answers[i].first, [this, f = answers[i].second] { done(); if (f) f(); }, i + 1 == answers.size());
}

// ---------- parts of MIDI files
PartsSheet::PartsSheet (juce::PropertiesFile& settings, size_t parts, size_t files_, std::function<void (bool, bool)> go, std::function<void()> none)
  : Sheet (files_ == 1 ? "Import " + juce::String (parts) + " MIDI parts" : "Import " + juce::String (files_) + " MIDI files", 440), one (settings.getBoolValue ("partsOne", true)), chain (settings.getBoolValue ("partsChain")), files (files_) {
  say ("Every part keeps its own instrument, volume and pitch bends.");
  row ("Put them on", { { &together, 92 }, { &apart, 158 }, { &gaps[0], 0 } });
  row ("Files start", { { &atOnce, 92 }, { &inTurn, 158 }, { &gaps[1], 0 } });
  together.onClick = [this] { one = true; show(); }; apart.onClick = [this] { one = false; show(); };
  atOnce.onClick = [this] { chain = false; show(); }; inTurn.onClick = [this] { chain = true; show(); };
  onCancel = none;
  button ("Cancel", [this] { cancel(); });
  button ("Import", [this, &settings, go] { settings.setValue ("partsOne", one); settings.setValue ("partsChain", chain); const bool o = one, c = chain; done(); go (o, c); }, true);
  show();
}
void PartsSheet::show() {
  for (auto [b, on_] : { std::pair { &together, one }, { &apart, ! one }, { &atOnce, ! chain }, { &inTurn, chain } }) b->setToggleState (on_, juce::dontSendNotification);
  hide (atOnce, files < 2 || ! one);
}

SidesSheet::SidesSheet (const juce::StringArray& tracks, const juce::StringArray& texts, int left, std::function<void (int)> go)
  : Sheet ("Join two tracks as left and right?", 460), now (left), side (juce::String(), tracks, [this] { return now; }, [this, texts] (int i) { if (i < 0) return; now = i; say (texts[i]); side.sync(); resized(); repaint(); }, 330) {
  say (texts[now]);
  row ("Left side", { { &side, 0 } });
  button ("Keep them separate", [this] { cancel(); });
  button ("Join", [this, go] { const int l = now; done(); go (l); }, true);
  side.sync();
}

// ---------- a new project
NewSheet::NewSheet (juce::PropertiesFile& settings, std::function<void (Desk::Fresh)> make)
  : Sheet ("New project"), tempo ("Tempo", 20, 300, [this] { return bpm; }, [this] (double v) { bpm = v; }), signs ("Signature", [] { juce::StringArray a; for (const auto* s : SIGNS) a.add (s); return a; }(), [this] (int i) { sign = i; }) {
  field (name, "Name", Song::UNNAMED); name.setInputRestrictions (80);
  row ("Name", { { &name, 0 } });
  row ("Start with", { { &blank, 90 }, { &starter, 118 }, { &gap, 0 } });
  scroll.setViewedComponent (&list, false); scroll.setScrollBarsShown (true, false);
  row ("Tracks", { { &scroll, 0 } }, 205, true);
  row (" ", { { &more, 104 }, { &gap, 0 } }, 26);
  signName.setText ("Signature", juce::dontSendNotification); quiet (signName);
  tempo.size = 13; tempo.lookAndFeelChanged(); signs.setSelectedItemIndex (0, juce::dontSendNotification); tempo.sync();
  tempo.setColour (well, juce::Colours::transparentBlack); signs.setColour (well, juce::Colours::transparentBlack);
  row ("Tempo", { { &tempo, 88 }, { &signName, 62 }, { &signs, 88 } });
  note ("Mixes you export are named after the project.");
  for (int i = 0; i < (int) std::size (KINDS); i++) list.add (i);
  blank.onClick = [this] { start (false); }; starter.onClick = [this] { start (true); };
  more.onClick = [this] { list.add (4); size(); scroll.setViewPosition (0, list.getHeight()); };
  button ("Cancel", [this] { cancel(); });
  button ("Create", [this, &settings, make] { go (settings, make); }, true);
  start (settings.getValue ("start", "tracks") != "blank");
  size();
}
void NewSheet::start (bool with) { tracks = with; starter.setToggleState (with, juce::dontSendNotification); blank.setToggleState (! with, juce::dontSendNotification); hide (scroll, ! with); hide (more, ! with); }
void NewSheet::size() { list.setSize (std::max (100, 430 - 2 * PAD - LABEL - (list.lines.size() > 6 ? 12 : 0)), (int) list.lines.size() * 34); }
void NewSheet::go (juce::PropertiesFile& settings, const std::function<void (Desk::Fresh)>& make) {
  if (name.getText().trim().isEmpty()) { note ("Give the project a name."); name.grabKeyboardFocus(); return; }
  tempo.onFocusLost();
  Desk::Fresh f;
  f.name = name.getText().trim().toStdString(); f.bpm = bpm; std::tie (f.beats, f.unit) = signOf (SIGNS[sign]);
  if (tracks) for (const auto& l : list.lines) f.tracks.emplace_back (KINDS[l.kind->getSelectedItemIndex()], l.name->getText().trim().toStdString());
  settings.setValue ("start", tracks ? "tracks" : "blank");
  done();
  make (std::move (f));
}
void NewSheet::List::add (int kind) {
  Line l;
  l.kind = std::make_unique<Choice> ("Sound", [] { juce::StringArray a; for (const auto* k : KINDS) a.add (str (kindName (k))); return a; }(), [] (int) {});
  l.kind->setSelectedItemIndex (kind, juce::dontSendNotification);
  l.name = std::make_unique<juce::TextEditor>();
  l.name->setFont (font()); l.name->setInputRestrictions (40); l.name->setIndents (7, 5); l.name->setBorder ({ 0, 1, 0, 1 });
  sheet.typed (*l.name);
  l.close = std::make_unique<Press> (Icon::close, "Leave out"); l.close->framed = false; l.close->iconSize = 12;
  l.close->onClick = [this, b = l.close.get()] { juce::MessageManager::callAsync ([safe = SafePointer (this), b] { if (safe) { std::erase_if (safe->lines, [b] (auto& x) { return x.close.get() == b; }); safe->number(); safe->sheet.size(); } }); };
  for (juce::Component* c : std::initializer_list<juce::Component*> { l.kind.get(), l.name.get(), l.close.get() }) { c->setColour (well, juce::Colours::transparentBlack); addAndMakeVisible (c); }
  lines.push_back (std::move (l));
  number();
}
void NewSheet::List::number() {
  int i = 0;
  for (auto& l : lines) { const auto n = juce::String (++i); l.name->setTextToShowWhenEmpty ("Channel " + n, theme().soft); l.name->setTitle ("Name of track " + n); l.kind->setTitle ("Sound of track " + n); l.close->name ("Leave out track " + n); l.name->repaint(); }
  resized(); repaint();
}
void NewSheet::List::resized() { int y = 0; for (auto& l : lines) { l.kind->setBounds (4, y + 4, 122, 26); l.name->setBounds (131, y + 4, getWidth() - 131 - 30, 26); l.close->setBounds (getWidth() - 26, y + 8, 18, 18); y += 34; } }
void NewSheet::List::paint (juce::Graphics& g) { g.setColour (theme().line); for (size_t i = 1; i < lines.size(); i++) g.fillRect (0, (int) i * 34, getWidth(), 1); }

// ---------- saving
SaveSheet::SaveSheet (const juce::String& now, const juce::File& in, std::function<void (juce::String, juce::File)> save) : Sheet ("Save the project"), folder (in) {
  field (name, "Name", now); name.setInputRestrictions (80);
  row ("Name", { { &name, 0 } });
  quiet (place); place.setText (nice (folder), juce::dontSendNotification);
  row ("In", { { &place, 0 }, { &other, 82 } });
  note ("It gets a folder of its own, with its sounds inside.");
  other.onClick = [this] {
    auto at = folder; while (! at.isDirectory() && at.getParentDirectory() != at) at = at.getParentDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Choose a folder for your projects", at);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [safe = SafePointer (this)] (const juce::FileChooser& c) { if (safe && c.getResult() != juce::File()) { safe->folder = c.getResult(); safe->place.setText (nice (safe->folder), juce::dontSendNotification); } });
  };
  button ("Cancel", [this] { cancel(); });
  button ("Save", [this, save] { go (save); }, true);
}
void SaveSheet::go (const std::function<void (juce::String, juce::File)>& save) {
  const auto n = name.getText().trim();
  if (n.isEmpty()) { note ("Give the project a name."); name.grabKeyboardFocus(); return; }
  if (folder.getChildFile (daw::fileName (n, Song::UNNAMED)).exists()) { note ("There is already something with that name in this folder. Choose another name."); name.grabKeyboardFocus(); return; }
  const auto f = folder; const auto s = save;
  done();
  s (n, f);
}

OptionsSheet::OptionsSheet (const Desk& d, std::function<void (juce::String)> renamed, std::function<void()> show_, std::function<void()> move_) : Sheet ("Project options") {
  const auto at = d.folder();
  const bool saved = at != juce::File();
  field (name, "Name", str (d.song().name)); name.setInputRestrictions (80);
  row ("Name", { { &name, 0 } });
  quiet (place); place.setText (saved ? nice (at) : juce::String ("Not saved on your computer yet"), juce::dontSendNotification);
  if (saved) row ("Saved in", { { &place, 0 }, { &show, 116 } }); else row ("Saved in", { { &place, 0 } });
  move.setButtonText (saved ? "Save somewhere else\u2026"_u : "Choose where to save\u2026"_u);
  row (" ", { { &move, 170 } });
  note ("Mixes you export take this name. A saved project\u2019s folder takes it at the next save."_u);
  show.onClick = show_;
  move.onClick = [this, move_] { const auto f = move_; done(); f(); };
  button ("Done", [this, renamed] { const auto n = name.getText().trim(); if (n.isEmpty()) { note ("Give the project a name."); return; } const auto f = renamed; done(); f (n); }, true);
}

// ---------- opening
struct OpenSheet::Song : juce::Button {
  Song (const Demo& d) : juce::Button (d.name), demo (d) { setMouseClickGrabsKeyboardFocus (false); }
  void paintButton (juce::Graphics& g, bool over, bool) override {
    const auto& t = theme();
    const auto box = getLocalBounds().toFloat();
    if (over) { g.setColour (t.ink.withAlpha (.09f)); g.fillRoundedRectangle (box, 6); }
    auto r = getLocalBounds().reduced (10, 5);
    auto line = r.removeFromTop (18);
    g.setColour (t.soft); g.setFont (font (12)); g.drawText (demo.long_, line, juce::Justification::centredRight, false);
    g.drawText (demo.about, r, juce::Justification::centredLeft, true);
    g.setColour (t.ink); g.setFont (font (13, Weight::bold)); g.drawText (demo.name, line.withTrimmedRight (110), juce::Justification::centredLeft, true);
    if (hasKeyboardFocus (false)) g.drawRoundedRectangle (box.reduced (1), 5, 1.2f);
  }
  const Demo demo;
};
OpenSheet::OpenSheet (std::vector<juce::File> projects, const juce::File& home, std::function<void (juce::File)> f, std::vector<Demo> songs, std::function<void (juce::String)> s) : Sheet ("Open a project", 620), open (std::move (f)), start (std::move (s)) {
  for (const auto& p : projects) if (const auto index = p.getChildFile ("project.json"); index.existsAsFile()) all.emplace_back (p, index.getLastModificationTime());
  std::ranges::sort (all, [] (auto& a, auto& b) { return a.second > b.second; });
  list.setModel (this); list.setRowHeight (44); list.setTitle ("Projects"); list.setOutlineThickness (1); list.setColour (juce::ListBox::outlineColourId, theme().line); list.setColour (juce::ListBox::backgroundColourId, theme().key);
  if (! all.empty()) { row ({}, { { &list, 0 } }, std::min (4 * 44 + 22, (int) all.size() * 44 + 2)); list.selectRow (0); }
  else { heads[0].text = "There are no projects in " + nice (home) + " yet."; row ({}, { { &heads[0], 0 } }, 17); }
  heads[1].text = "Demo songs"; heads[1].soft = false; row ({}, { { &heads[1], 0 } }, 17);
  for (const auto& d : songs) { demos.push_back (std::make_unique<Song> (d)); demos.back()->onClick = [this, id = d.id] { demo (id); }; row ({}, { { demos.back().get(), 0 } }, 42); }
  button ("Another folder\u2026"_u, [this, home] { look (false, home); }, false, true);
  button ("Zip file\u2026"_u, [this, home] { look (true, home); }, false, true);
  button ("Cancel", [this] { cancel(); });
  if (! all.empty()) opener = &button ("Open", [this] { go (list.getSelectedRow()); }, true);
}
OpenSheet::~OpenSheet() = default;
void OpenSheet::paintListBoxItem (int i, juce::Graphics& g, int w, int h, bool picked) {
  if (i < 0 || i >= (int) all.size()) return;
  const auto& t = theme();
  const auto& [file, when] = all[(size_t) i];
  if (picked) g.fillAll (t.ink);
  else if (i > 0) { g.setColour (t.line); g.fillRect (0, 0, w, 1); }
  auto r = juce::Rectangle<int> (w, h).reduced (10, 5);
  auto line = r.removeFromTop (18);
  g.setColour (picked ? t.ground : t.soft); g.setFont (font (12));
  const auto day = when.formatted ("%b ") + juce::String (when.getDayOfMonth()) + when.formatted (", %Y, ") + juce::String (when.getHoursInAmPmFormat()) + when.formatted (":%M ") + (when.isAfternoon() ? "PM" : "AM");
  g.drawText (day, line, juce::Justification::centredRight, false);
  g.drawText (nice (file.getParentDirectory()), r, juce::Justification::centredLeft, true);
  g.setColour (picked ? t.ground : t.ink); g.setFont (font (13, Weight::bold)); g.drawText (file.getFileName(), line.withTrimmedRight (150), juce::Justification::centredLeft, true);
}
void OpenSheet::go (int i) { if (i < 0 || i >= (int) all.size()) return; const auto f = all[(size_t) i].first; const auto o = open; done(); o (f); }
void OpenSheet::look (bool zip, const juce::File& home) {
  chooser = std::make_unique<juce::FileChooser> (zip ? "Choose a project zip" : "Choose a project folder", home.isDirectory() ? home : juce::File::getSpecialLocation (juce::File::userHomeDirectory), zip ? "*.zip" : juce::String());
  chooser->launchAsync (juce::FileBrowserComponent::openMode | (zip ? juce::FileBrowserComponent::canSelectFiles : juce::FileBrowserComponent::canSelectDirectories), [safe = SafePointer (this), zip] (const juce::FileChooser& c) {
    const auto f = c.getResult();
    if (! safe || f == juce::File()) return;
    if (! zip && ! f.getChildFile ("project.json").existsAsFile()) { safe->note (f.getFileName() + " is not a project folder. Choose the folder that has project.json in it."); return; }
    const auto o = safe->open; safe->done(); o (f);
  });
}

// ---------- what a song has that this version cannot play
MissingSheet::MissingSheet (const juce::String& song, const std::vector<std::string>& what, std::function<void()> get) : Sheet ("Some of " + song + " can\u2019t be played yet"_u, 520) {
  say ("This app does not have every sound of the Chrome version yet. All of it stays in the project and is saved with it. A track that was frozen in the Chrome version plays here as well.");
  for (const auto& w : what) {
    auto x = std::make_unique<Words>();
    x->text = str (w); x->soft = false;
    const int high = (int) std::ceil (x->laid (480).getHeight()) + 3;
    lines.push_back (std::move (x));
    row ({}, { { lines.back().get(), 0 } }, high);
  }
  if (get) button ("Get the recordings", [this, get] { const auto go = get; done(); go(); });
  button ("OK", [this] { done(); }, true);
}

// ---------- the size of everything
namespace { constexpr int STEPS[] { 75, 80, 85, 90, 95, 100, 105, 110, 120, 130, 140, 150 }; }
int SizeBox::next (int now, int by) {
  if (by > 0) { for (const int s : STEPS) if (s > now) return s; return now; }
  for (const int s : STEPS | std::views::reverse) if (s < now) return s;
  return now;
}
SizeBox::SizeBox (std::function<int()> g, std::function<void (int)> set) : get (std::move (g)) {
  for (auto* b : { &less, &usual, &more }) { addAndMakeVisible (*b); b->weight = Weight::bold; }
  less.size = more.size = 16; less.name ("Smaller"); more.name ("Larger");
  less.onClick = [this, set] { set (next (get(), -1)); sync(); }; more.onClick = [this, set] { set (next (get(), 1)); sync(); }; usual.onClick = [this, set] { set (100); sync(); };
  setSize (146, 46); sync();
}
void SizeBox::sync() { usual.setButtonText (juce::String (get()) + "%"); usual.setTitle ("Interface size " + usual.getButtonText() + ", back to 100%"); less.setEnabled (next (get(), -1) != get()); more.setEnabled (next (get(), 1) != get()); }

// ---------- the sound card
CardSheet::CardSheet (Audio& a, std::function<void (juce::String)> say__) : Sheet ("Sound card"), audio (a), say_ (std::move (say__)),
  type ("System", {}, [this] (int) { audio.devices.setCurrentAudioDeviceType (type.getText(), true); fill(); }),
  output ("Output", {}, [this] (int) { use ([this] (auto& s) { s.outputDeviceName = output.getText(); s.sampleRate = 0; s.bufferSize = 0; }); }),
  rate ("Sample rate", {}, [this] (int i) { use ([this, i] (auto& s) { s.sampleRate = rates[i]; }); }),
  size ("Buffer", {}, [this] (int i) { use ([this, i] (auto& s) { s.bufferSize = sizes[i]; }); }) {
  if (audio.devices.getAvailableDeviceTypes().size() > 1) row ("System", { { &type, 0 } });
  row ("Output", { { &output, 0 } });
  row ("Sample rate", { { &rate, 130 } });
  row ("Buffer", { { &size, 200 } });
  quiet (state);
  row ("Load", { { &state, 0 } });
  note ("A small buffer lets notes you play sound sooner. A large one gives a heavy song more room, and is the one to choose if it stutters.");
  button ("Done", [this] { done(); }, true);
  fill(); timerCallback(); startTimerHz (4);
}
void CardSheet::use (std::function<void (juce::AudioDeviceManager::AudioDeviceSetup&)> change) {
  auto s = audio.devices.getAudioDeviceSetup();
  change (s);
  if (const auto wrong = audio.use (s); wrong.isNotEmpty()) note (wrong);
  fill();
}
void CardSheet::fill() {
  const auto quietly = juce::dontSendNotification;
  type.clear (quietly);
  for (auto* t : audio.devices.getAvailableDeviceTypes()) type.addItem (t->getTypeName(), type.getNumItems() + 1);
  type.setText (audio.devices.getCurrentAudioDeviceType(), quietly);
  output.clear (quietly);
  if (auto* t = audio.devices.getCurrentDeviceTypeObject()) { t->scanForDevices(); output.addItemList (t->getDeviceNames (false), 1); }
  output.setText (audio.devices.getAudioDeviceSetup().outputDeviceName, quietly);
  output.setTextWhenNothingSelected ("No sound card is open"); output.setTextWhenNoChoicesAvailable ("No sound card was found");
  rate.clear (quietly); size.clear (quietly); rates.clear(); sizes.clear();
  auto* d = audio.devices.getCurrentAudioDevice();
  rate.setEnabled (d != nullptr); size.setEnabled (d != nullptr);
  if (! d) return;
  for (const double r : d->getAvailableSampleRates()) if (r <= 192000) { rates.add (r); rate.addItem (plain (r / 1000) + " kHz", rates.size()); }
  for (const int n : d->getAvailableBufferSizes()) if (n >= 32 && n <= 4096 && (juce::isPowerOfTwo (n) || n == d->getCurrentBufferSizeSamples())) { sizes.add (n); size.addItem (juce::String (n) + " samples, " + juce::String (n / d->getCurrentSampleRate() * 1000, 1) + " ms", sizes.size()); }
  for (int i = 0; i < rates.size(); i++) if (std::abs (rates[i] - d->getCurrentSampleRate()) < 1) rate.setSelectedItemIndex (i, quietly);
  size.setSelectedItemIndex (sizes.indexOf (d->getCurrentBufferSizeSamples()), quietly);
}
void CardSheet::timerCallback() {
  const int late = audio.player.gaps() + audio.dropouts();
  state.setText (juce::String (juce::roundToInt (audio.player.load() * 100)) + "% now" + (late ? ", and " + juce::String (late) + (late == 1 ? " gap" : " gaps") + " since the app was opened" : juce::String (", without gaps")), juce::dontSendNotification);
}

// ---------- a time signature
SignEditor::SignEditor (Host& h, std::string id_, int bar_) : host (h), id (std::move (id_)), bar (bar_),
  beats ("Beats in a bar", 1, Meter::MOST, [this] { return now().beats; }, [this] (double v) { set (juce::roundToInt (v), now().unit); }),
  from ("From bar", 1, 9999, [this] { return bar + 1; }, [this] (double v) {
    const int to = juce::roundToInt (v) - 1;
    if (had()) { host.desk().change ([&] (Song& s) { moveSign (s, id, to, to >= bar ? 1 : -1); }); if (const auto* m = had()) bar = m->bar; }
    else if (std::ranges::none_of (host.desk().song().meter, [&] (auto& m) { return m.bar == to; })) bar = to;
    fill();
  }),
  unit ("Length of a beat", [] { juce::StringArray a; for (const int u : Meter::UNITS) a.add (juce::String (u)); return a; }(), [this] (int i) { set (now().beats, Meter::UNITS[i]); }) {
  for (const auto* s : SIGNS) { auto b = std::make_unique<Press> (s); b->onClick = [this, s] { const auto [n, u] = signOf (s); set (n, u); }; b->weight = Weight::bold; addAndMakeVisible (*b); common.push_back (std::move (b)); }
  for (juce::Component* c : std::initializer_list<juce::Component*> { &beats, &unit, &from, &drop }) addAndMakeVisible (c);
  beats.size = from.size = 13; beats.lookAndFeelChanged(); from.lookAndFeelChanged();
  drop.onClick = [this] { auto& d = host.desk(); const int b = bar; d.change ([&] (Song& s) { removeSign (s, id); }); host.say ("Removed the change at bar " + juce::String (b + 1) + ". Undo brings it back."); if (auto* c = findParentComponentOfClass<juce::CallOutBox>()) c->dismiss(); };
  setSize (292, bar ? 178 : 142);
  fill();
}
const Sign* SignEditor::had() const { for (const auto& m : host.desk().song().meter) if (m.id == id) return &m; return nullptr; }
Sign SignEditor::now() const { if (const auto* m = had()) return *m; Sign s; for (const auto& m : host.desk().song().meter) if (m.bar <= bar) s = m; return s; }
void SignEditor::set (int b, int u) {
  if (had() && now().beats == b && now().unit == u) return;
  host.desk().change ([&] (Song& s) { id = setSign (s, bar, b, u); });
  fill();
}
void SignEditor::fill() {
  const auto m = now();
  const bool have = had() != nullptr;
  for (auto& b : common) b->setToggleState (have && b->getButtonText() == str (m.text()), juce::dontSendNotification);
  beats.sync(); from.sync(); from.setVisible (bar > 0); drop.setVisible (bar > 0 && have);
  for (int i = 0; i < (int) std::size (Meter::UNITS); i++) if (Meter::UNITS[i] == m.unit) unit.setSelectedItemIndex (i, juce::dontSendNotification);
  repaint();
}
void SignEditor::resized() {
  auto r = getLocalBounds().reduced (12, 10).withTrimmedTop (27);
  join ({ common[0].get(), common[1].get(), common[2].get(), common[3].get(), common[4].get(), common[5].get(), common[6].get() }, r.removeFromTop (28));
  r.removeFromTop (9);
  auto l = r.removeFromTop (28);
  beats.setBounds (l.removeFromLeft (44)); l.removeFromLeft (16); unit.setBounds (l.removeFromLeft (56)); from.setBounds (l.removeFromRight (56));
  r.removeFromTop (28);
  drop.setBounds (r.removeFromTop (28).withWidth (150));
}
void SignEditor::paint (juce::Graphics& g) {
  const auto& t = theme();
  g.setColour (t.ink); g.setFont (font (15, Weight::bold)); g.drawText (had() ? "Time signature" : "New time signature", 12, 10, getWidth() - 24, 20, juce::Justification::centredLeft, false);
  g.drawText ("/", beats.getRight(), beats.getY(), 16, 28, juce::Justification::centred, false);
  g.setFont (font());
  if (bar > 0) g.drawText ("From bar", from.getX() - 70, from.getY(), 62, 28, juce::Justification::centredRight, false);
  int next = 0;
  for (const auto& m : host.desk().song().meter) if (m.bar > bar && ! next) next = m.bar + 1;
  const auto n = juce::String (next);
  g.setColour (t.soft); g.drawText (bar ? next ? "Until bar " + n + "." : juce::String ("To the end of the song.") : next ? "From the start until bar " + n + "." : juce::String ("For the whole song."), 12, beats.getBottom() + 4, getWidth() - 24, 20, juce::Justification::centredLeft, false);
}

// ---------- colors
Swatches::Swatches (int n, std::function<void (int)> f) : now (n), pick (std::move (f)) { setTitle ("Track color"); setSize (HUES * CELL + 12, ROWS * CELL + 12); }
void Swatches::paint (juce::Graphics& g) {
  for (int i = 0; i < HUES * ROWS; i++) {
    const auto r = juce::Rectangle<int> (6 + i % HUES * CELL, 6 + i / HUES * CELL, CELL, CELL).toFloat().reduced (1.5f);
    g.setColour (palette (i)); g.fillRoundedRectangle (r, 4);
    if (i == now || i == over) { g.setColour (i == now ? theme().ink : theme().ink.withAlpha (.5f)); g.drawRoundedRectangle (r.expanded (.75f), 4.5f, 2); }
    if (i == now) { g.setColour (inkOn (i)); g.fillEllipse (r.withSizeKeepingCentre (6, 6)); }
  }
}

} // namespace ui
