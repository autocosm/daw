/* What the commands for tracks and blocks do, their menus, and files that are brought in: the rest of Shell. */
#include "Shell.h"
#include "../edit/Import.h"

#include <cmath>
#include <set>

namespace ui {

using namespace daw::edit;

// ---------- what they share
juce::String Shell::names (const std::vector<std::string>& ids) const {
  juce::StringArray all;
  for (const auto& id : ids) all.add (str (desk_.song().stripName (id)));
  return listed (all);
}
juce::String listed (const juce::StringArray& all) { return all.size() < 3 ? all.joinIntoString (" and ") : all.joinIntoString (", ", 0, all.size() - 1) + ", and " + all[all.size() - 1]; }
juce::String keysOf (int key, bool shift) {
  const bool erase = key == juce::KeyPress::deleteKey; // the one key that does without the other
 #if JUCE_MAC
  return (shift ? "\u21e7"_u : juce::String()) + (erase ? "\u232b"_u : "\u2318"_u + juce::String::charToString ((juce::juce_wchar) key));
 #else
  return juce::String (erase ? "" : "Ctrl+") + (shift ? "Shift+" : "") + (erase ? juce::String ("Del") : juce::String::charToString ((juce::juce_wchar) key));
 #endif
}
void item (juce::PopupMenu& m, const juce::String& text, const juce::String& shortcut, bool active, std::function<void()> f, bool on) {
  juce::PopupMenu::Item i (text);
  i.shortcutKeyDescription = shortcut; i.isEnabled = active; i.isTicked = on; i.action = std::move (f); i.itemID = m.getNumItems() + 1;
  m.addItem (std::move (i));
}
void Shell::open (juce::PopupMenu& m, int width, juce::Component* under) {
  const auto o = juce::PopupMenu::Options().withMinimumWidth (width).withParentComponent (this);
  m.showMenuAsync (under ? o.withTargetComponent (under) : o.withMousePosition());
}

/* The clipboard, in words. */
juce::String Shell::boardText() const {
  if (const auto* c = std::get_if<Copied> (&board)) return c->items.size() == 1 ? juce::String ("block") : str (count (c->items.size()));
  if (const auto* t = std::get_if<std::vector<Track>> (&board)) return t->size() == 1 ? juce::String ("track") : str (count (t->size(), "track"));
  if (const auto* n = std::get_if<CopiedNotes> (&board)) return n->notes.size() == 1 ? juce::String ("note") : str (count (n->notes.size(), "note"));
  return {};
}

// ---------- commands
void Shell::undo (bool redo) { auto& d = desk_; if (redo ? ! d.canRedo() : ! d.canUndo()) return; say (redo ? "Redone" : "Undone"); if (redo) d.redo(); else d.undo(); }
/* Copies the chosen blocks or the marked tracks, whichever there are. Says whether there was anything. */
bool Shell::copy() {
  if (inNotes()) {
    auto got = roll->roll.copied();
    if (! got) return false;
    say ("Copied " + (got->notes.size() == 1 ? juce::String ("the note") : str (count (got->notes.size(), "note"))) + ". Paste puts " + (got->notes.size() == 1 ? "it" : "them") + " at the playhead.");
    board = std::move (*got);
    heard();
    return true;
  }
  auto& bench = rows->tools.bench;
  if (auto got = bench.copied()) {
    const auto& items = got->items;
    const bool one = std::ranges::all_of (items, [&] (const auto& x) { return x.from->id == items[0].from->id; });
    const auto what = items.size() == 1 ? str (items[0].clip.name) : str (count (items.size()));
    say ("Copied " + what + ". Paste puts " + (items.size() == 1 ? "it" : "them") + " at the playhead, on " + (one ? "the selected track" : "the same tracks") + ".");
    board = std::move (*got);
    heard();
    return true;
  }
  if (desk_.area()) { say ("There is no block inside the marquee."); return false; }
  return copyTracks();
}
bool Shell::copyTracks() {
  const auto ids = chosenTracks();
  if (ids.empty()) return false;
  std::vector<Track> list;
  for (const auto& id : ids) list.push_back (*desk_.song().track (id));
  board = std::move (list);
  say ("Copied " + names (ids) + ". Paste adds " + (ids.size() == 1 ? "it" : "them") + " as new.");
  heard();
  return true;
}
/* A track is not cut, since deleting one is asked about first. */
void Shell::cut() {
  if (inNotes()) { if (copy()) roll->roll.remove(); return; }
  auto& bench = rows->tools.bench;
  if (! bench.any()) { if (! chosenTracks().empty()) say ("Tracks can be copied, but not cut."); return; }
  if (! desk_.area() && bench.open().empty()) { bench.remove(); return; } // it says why not
  if (copy()) bench.remove();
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
  say (did + " " + str (count (made.size(), "track")) + ": " + names (made) + ".");
}
/* At the playhead, unless a time is given. */
void Shell::paste (std::optional<double> time) {
  if (std::holds_alternative<std::monostate> (board)) { say ("Nothing has been copied yet."); return; }
  if (const auto* t = std::get_if<std::vector<Track>> (&board)) { addCopies (*t, "Pasted"); return; }
  if (const auto* n = std::get_if<CopiedNotes> (&board)) { if (roll->roll.clip()) roll->roll.paste (*n, time); else say ("Notes go into a block of notes. Choose one first."); return; }
  if (! desk_.song().track (desk_.track())) { say ("A bus holds no blocks. Select a track first."); return; }
  const auto after = rows->tools.bench.paste (std::get<Copied> (board), desk_.track(), time.value_or (rows->position()));
  if (after && ! time && ! desk_.player.playing()) desk_.seek (*after); // so that another paste goes after it
}
void Shell::duplicate() {
  if (inNotes()) { roll->roll.duplicate (roll->least()); return; }
  if (rows->tools.bench.any()) { rows->tools.bench.duplicate(); return; }
  duplicateTracks();
}
void Shell::duplicateTracks() {
  std::vector<Track> list;
  for (const auto& id : chosenTracks()) list.push_back (*desk_.song().track (id));
  addCopies (list, "Duplicated");
}
void Shell::remove (bool close) { if (inNotes()) roll->roll.remove(); else if (rows->tools.bench.any()) rows->tools.bench.remove (close); else removeTracks (chosenTracks()); }

// ---------- several tracks as one
void Shell::consolidate() {
  const auto ids = chosenTracks();
  if (ids.size() < 2) return;
  const auto merge = canConsolidate (desk_.song(), ids);
  if (! merge.refusal.empty()) { say (str (merge.refusal)); return; }
  const auto go = [this, ids] {
    if (take_.on()) take_.finish();
    touch_.releaseNotes();
    std::vector<std::string> made;
    if (! desk_.change ([&] (Song& s) { made = daw::edit::consolidate (s, ids); }) || made.empty()) return;
    desk_.mark (made[0]); if (! panel->hidden()) panel->show (Panel::View::sound);
    desk_.tick(); rows->reveal (made[0]);
    say ((made.size() == 1 ? juce::String (ids.size()) + " tracks are now " + str (desk_.song().stripName (made[0])) : "There were more than 16 instruments, so they are now " + juce::String (made.size()) + " tracks") + ". Undo brings them back.");
  };
  if (merge.lost.empty()) { go(); return; }
  juce::StringArray lost;
  for (const auto& l : merge.lost) lost.add (str (l));
  ask (std::make_unique<Question> ("Consolidate " + juce::String (ids.size()) + " tracks?", lost.joinIntoString ("\n"), std::vector<std::pair<juce::String, std::function<void()>>> { { "Keep them separate", nullptr }, { "Consolidate", go } }));
}
void Shell::joinSides() {
  const auto ids = chosenTracks();
  if (ids.size() != 2) return;
  const auto& s = desk_.song();
  if (const auto why = cannotJoin (s, ids[0], ids[1]); ! why.empty()) { say (str (why)); return; }
  const Track *a = s.track (ids[0]), *b = s.track (ids[1]);
  auto sides = findSides ({ a->name, b->name });
  if (sides.empty()) sides = findSides ({ a->clips[0].name, b->clips[0].name });
  const auto text = [] (const Track& left, const Track& right) {
    auto t = "The new track has one pan, volume and effects chain. It starts with the effects" + juce::String (left.sends.empty() ? "" : " and sends") + " of " + str (left.name) + ".";
    if (std::ranges::any_of (right.effects, works)) t << " Those on " << str (right.name) << " are left behind.";
    const auto moves = [] (const Track& x) { return x.lanes->is_array() && ! x.lanes->empty(); };
    if (moves (left) || moves (right)) t << " Automation of volume and pan is left behind.";
    return t;
  };
  ask (std::make_unique<SidesSheet> (juce::StringArray { str (a->name), str (b->name) }, juce::StringArray { text (*a, *b), text (*b, *a) }, sides.empty() ? 0 : (int) sides[0].left, [this, ids] (int left) { joinThese (ids[(size_t) left], ids[(size_t) (1 - left)]); }));
}
void Shell::joinThese (const std::string& left, const std::string& right) {
  const auto who = names ({ left, right });
  for (const auto& id : { left, right }) if (const auto* t = desk_.song().track (id)) for (const auto& k : t->clips) if (desk_.pool.length (k.fileId) <= 0) { say ("The sound of " + str (t->name) + " cannot be read, or not yet."); return; }
  if (take_.on()) take_.finish();
  touch_.releaseNotes();
  std::string made;
  desk_.change ([&] (Song& s) { made = daw::edit::joinSides (s, left, right, [&] (const std::string& l, const std::string& r, const std::string& name) { return std::pair (desk_.pool.pair (l, r, name), std::max (desk_.pool.length (l), desk_.pool.length (r))); }); });
  if (made.empty()) return;
  desk_.mark (made); desk_.tick(); rows->reveal (made);
  if (const auto* t = desk_.song().track (made)) say (who + " are now one stereo track, " + str (t->name) + "." + (modeOf (t->strip) == Mode::split ? " They were not equally loud, so the Mixer shows a fader for each side." : "") + " Undo brings them back.");
}

// ---------- menus
void Shell::blockMenu (const std::string& id) {
  auto& b = rows->tools.bench;
  auto& d = desk_;
  const auto at_ = d.song().find (id);
  if (! at_) return;
  std::vector<Song::Found> all;
  for (const auto& k : d.blocks()) if (const auto f = d.song().find (k)) all.push_back (*f);
  const size_t n = all.size();
  const auto any = [&] (auto f) { return std::ranges::any_of (all, f); };
  const bool can = ! b.open().empty(), inside = can && b.inside(), sound = any ([] (const Song::Found& x) { return x.clip->sound; }), faded = any ([] (const Song::Found& x) { return x.clip->fadeIn > 0 || x.clip->fadeOut > 0; });
  std::map<std::string, int> on;
  for (const auto& x : all) on[x.track->id]++;
  const bool same = std::ranges::any_of (on, [] (const auto& x) { return x.second > 1; });
  juce::PopupMenu m;
  m.addSectionHeader (n > 1 ? str (count (n)) : str (at_->clip->name));
  item (m, "Cut", keysOf ('X'), can, [this] { cut(); });
  item (m, "Copy", keysOf ('C'), true, [this] { copy(); });
  item (m, boardText().isEmpty() ? juce::String ("Paste") : "Paste " + boardText() + " at the playhead", keysOf ('V'), boardText().isNotEmpty(), [this] { paste(); });
  item (m, "Duplicate", keysOf ('D'), can, [this] { duplicate(); });
  m.addSeparator();
  item (m, "Split at the playhead", keysOf ('E'), inside, [&b] { b.split(); });
  item (m, "Trim the start to the playhead", {}, inside, [&b] { b.trimTo (true); });
  item (m, "Trim the end to the playhead", {}, inside, [&b] { b.trimTo (false); });
  if (n > 1) item (m, "Join " + str (count (n)), keysOf ('J'), can && same, [&b] { b.join(); });
  item (m, n > 1 ? "Mute " + str (count (n)) : juce::String ("Mute"), {}, can, [&b] { b.hush(); }, std::ranges::all_of (all, [] (const Song::Found& x) { return x.clip->mute; }));
  m.addSeparator();
  if (! at_->clip->sound && n == 1) {
    if (at_->track->type == "drums") item (m, "Open in Play", {}, true, [this, id] { openPattern (id); });
    item (m, "Open in the piano roll", {}, can, [this, id] { desk_.show (desk_.song().find (id)->track->id); desk_.pick ({ id }); panel->show (Panel::View::notes); heard(); }); m.addSeparator(); }
  if (sound) {
    item (m, "Gain and fades\u2026"_u, {}, can, [this, id] { rows->tools.settings (id); });
    if (n > 1) item (m, "Crossfade", {}, ! b.pairs().empty(), [&b] { b.cross(); });
    if (faded) item (m, "Remove fades", {}, can, [&b] { b.unfade(); });
    item (m, "Normalize", {}, can, [&b] { b.normalize(); });
    item (m, "Reverse", {}, can, [&b] { b.reverse(); });
    m.addSeparator();
  }
  item (m, "Rename\u2026"_u, {}, ! at_->track->isFrozen(), [this, id] { rows->tools.rename (id); });
  if (at_->track->clips.size() > 1) item (m, "Select all from here on", {}, true, [&b, id] { b.selectAfter (id); });
  item (m, n > 1 ? "Loop these blocks" : "Loop this block", {}, true, [&b] { b.loop(); });
  m.addSeparator();
  item (m, "Delete", keysOf (juce::KeyPress::deleteKey), can, [this] { remove(); });
  item (m, "Delete and close the gap", keysOf (juce::KeyPress::deleteKey, true), can, [this] { remove (true); });
  open (m, 230);
}
void Shell::areaMenu() {
  auto& b = rows->tools.bench;
  juce::PopupMenu m;
  m.addSectionHeader ("Marquee");
  item (m, "Cut", keysOf ('X'), true, [this] { cut(); });
  item (m, "Copy", keysOf ('C'), true, [this] { copy(); });
  item (m, "Duplicate", keysOf ('D'), true, [this] { duplicate(); });
  m.addSeparator();
  item (m, "Split at both edges", keysOf ('E'), true, [&b] { b.split(); });
  item (m, "Keep only this part", {}, true, [&b] { b.crop(); });
  item (m, "Mute this part", {}, true, [&b] { b.hush(); });
  m.addSeparator();
  item (m, "Loop this part", {}, true, [&b] { b.loop(); });
  m.addSeparator();
  item (m, "Delete", keysOf (juce::KeyPress::deleteKey), true, [this] { remove(); });
  item (m, "Delete and close the gap", keysOf (juce::KeyPress::deleteKey, true), true, [this] { remove (true); });
  open (m, 230);
}
void Shell::laneMenu (const std::string& id, double at) {
  auto& d = desk_;
  const auto* t = d.song().track (id);
  if (! t) return;
  const auto w = d.song().bars().where (at + 1e-6);
  const auto here = "bar " + juce::String (w.bar + 1) + (w.beat ? ", beat " + juce::String (w.beat + 1) : juce::String());
  const bool blocks = std::holds_alternative<Copied> (board), some = boardText().isNotEmpty();
  juce::PopupMenu m;
  m.addSectionHeader (str (t->name));
  item (m, blocks ? "Paste " + boardText() + " at " + here : some ? "Paste " + boardText() : juce::String ("Paste"), blocks ? juce::String() : keysOf ('V'), some, [this, blocks, at] { paste (blocks ? std::optional (at) : std::nullopt); });
  if (blocks) item (m, "Paste at the playhead", keysOf ('V'), true, [this] { paste(); });
  m.addSeparator();
  item (m, "Select all on this track", {}, ! t->clips.empty(), [this, id] { std::vector<std::string> ids; if (const auto* x = desk_.song().track (id)) for (const auto& k : x->clips) ids.push_back (k.id); desk_.pick (ids); });
  item (m, "Move the playhead to " + here, {}, true, [this, at] { desk_.seek (at); });
  item (m, "Loop", keysOf ('L'), true, [this] { desk_.loopOn (! desk_.song().loop.on); }, d.song().loop.on);
  m.addSeparator();
  item (m, "Add a track", {}, true, [this] { addTrack(); });
  item (m, "Import files\u2026"_u, {}, true, [this] { chooseFiles(); });
  open (m, 220);
}
void Shell::openBlock (const std::string& id) {
  const auto f = desk_.song().find (id);
  if (! f) return;
  if (f->clip->sound) { rows->tools.settings (id); return; }
  if (f->track->type == "drums") { openPattern (id); return; }
  desk_.show (f->track->id); desk_.pick ({ id });
  panel->show (Panel::View::notes);
  heard();
}
/* Goes to Play, and to this block there if one is given. */
void Shell::openPattern (const std::string& id) {
  const auto f = id.empty() ? std::nullopt : desk_.song().find (id);
  main (Main::play);
  if (f) { rhythm.go (f->track->id, id); rhythm.rest (4000); play->drums.reveal(); }
  heard();
}
/* Four bars at the playhead, named after the track. */
void Shell::newBlock() {
  const auto* t = desk_.current();
  if (! t || t->bus || t->isFrozen()) return;
  const auto bars = desk_.song().bars();
  const auto w = bars.where (desk_.player.position());
  Clip k;
  k.id = newId(); k.name = t->name; k.start = w.start; k.length = bars.timeOf (w.bar + 4) - w.start;
  desk_.change ([&] (Song& s) { s.edit (t->id)->clips.push_back (k); });
  desk_.pick ({ k.id });
}
void Shell::notesMenu (double at) {
  auto& r = roll->roll;
  const auto* k = r.clip();
  if (! k) return;
  const bool some = ! r.picked().empty(), notes = std::holds_alternative<CopiedNotes> (board);
  const double time = std::clamp (k->start + at - k->offset, k->start, k->end());
  juce::PopupMenu m;
  m.addSectionHeader (some ? str (count (r.picked().size(), "note")) : juce::String ("Notes"));
  item (m, "Cut", keysOf ('X'), some, [this] { cut(); });
  item (m, "Copy", keysOf ('C'), some, [this] { copy(); });
  item (m, notes ? "Paste " + boardText() + " at the playhead" : juce::String ("Paste"), keysOf ('V'), notes, [this] { paste(); });
  item (m, "Paste here", {}, notes, [this, time] { paste (time); });
  item (m, "Duplicate", keysOf ('D'), some, [this] { duplicate(); });
  m.addSeparator();
  item (m, "Select all", keysOf ('A'), ! r.visible().empty(), [this] { roll->roll.selectAll(); heard(); });
  item (m, "Move the playhead here", {}, true, [this, time] { desk_.seek (time); });
  m.addSeparator();
  item (m, "Delete", keysOf (juce::KeyPress::deleteKey), some, [this] { remove(); });
  open (m, 200);
}

// ---------- playing by hand
void Shell::record() {
  if (take_.recording()) { take_.finish(); return; }
  take_.finish();
  const auto* t = desk_.current();
  if (! t || t->bus) { say (t ? "A bus has no sound of its own to play. Select a track first." : "Add a track first."); return; }
  if (t->isFrozen()) { say (str (t->name) + " is frozen, so it plays a recording of its notes. Unfreeze it to record more."); return; }
  rows->reveal (t->id);
  if (! bed->typing()) bed->setTyping (true); // so that the computer's keyboard works straight away
  const auto name = str (t->name);
  take_.start (t->id);
  if (take_.on()) say ("Recording on " + name + (desk_.player.counting() ? " after the count-in" : "") + ". Play some notes.");
  heard();
}
void Shell::freeze (const std::string& id) {
  if (! ice.busy()) take_.finish();
  ice.press (id);
}
void Shell::acceptFreeze (const std::string& id) {
  const auto* t = desk_.song().track (id);
  if (! t || ! t->isFrozen()) return;
  sure ("Accept the freeze on " + str (t->name) + "?", "The recorded sound becomes audio blocks, and the notes and instrument settings leave the track. Undo can bring them back until you close the app.", "Accept the freeze", [this, id] { take_.finish(); ice.accept (id); });
}
void Shell::strip (bool pan, double v) {
  const auto* t = desk_.current();
  if (! t) return;
  const auto id = t->id;
  if (! pan) { if (pen_.may (id, "volume")) desk_.turn ([&] (Song& s) { s.edit (id)->strip.volume = Dial::volume.value (v); }); return; }
  if (t->strip.stereo) { if (! pen_.could (id, "left") || ! pen_.could (id, "right")) return; pen_.may (id, "left"); pen_.may (id, "right"); } else if (! pen_.may (id, "pan")) return;
  desk_.turn ([&] (Song& s) {
    auto& x = s.edit (id)->strip;
    if (! x.stereo) { x.pan = v; return; }
    const double by = std::clamp (v - (x.left + x.right) / 2, -1 - std::min (x.left, x.right), 1 - std::max (x.left, x.right));
    x.left += by; x.right += by;
  });
}

// ---------- files that are brought in
void Shell::chooseFiles (const std::string& row) {
  const juce::File was (settings_.getValue ("imports", juce::File::getSpecialLocation (juce::File::userMusicDirectory).getFullPathName()));
  chooser = std::make_unique<juce::FileChooser> ("Import files", was, (row.empty() ? "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.opus;*.m4a;" : "") + juce::String ("*.mid;*.midi"));
  chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems, [this, row] (const juce::FileChooser& c) {
    std::vector<juce::File> files;
    for (const auto& f : c.getResults()) files.push_back (f);
    if (files.empty()) return;
    settings_.setValue ("imports", files[0].getParentDirectory().getFullPathName());
    importFiles (files, row, rows->position());
  });
}
/* What comes in, while it is being asked about. */
struct Shell::Incoming {
  Read read;
  std::string song, row;
  double time = 0;
  bool one = false, chain = false;
  size_t files() const { return (size_t) std::ranges::count_if (read.list, [] (const Arrival& a) { return a.midi.has_value(); }); }
  size_t parts() const { size_t n = 0; for (const auto& a : read.list) if (a.midi) n += a.midi->parts.size(); return n; }
};
/* A file for the keys of an audio track, or for a drum. */
void Shell::chooseSample (const std::string& id, const std::string& pad) {
  chooser = std::make_unique<juce::FileChooser> ("Choose a sample", juce::File (settings_.getValue ("imports", juce::File::getSpecialLocation (juce::File::userMusicDirectory).getFullPathName())), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.opus;*.m4a");
  chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, id, pad] (const juce::FileChooser& c) {
    const auto f = c.getResult();
    if (f == juce::File()) return;
    settings_.setValue ("imports", f.getParentDirectory().getFullPathName());
    loadSample (f, id, pad);
  });
}
void Shell::loadSample (const juce::File& f, const std::string& id, const std::string& pad) {
  if (desk_.working()) { say ("Wait until it is done with the last thing."); return; }
  say ("Reading " + f.getFileName() + "\u2026"_u);
  auto in = std::make_shared<Incoming>();
  in->song = desk_.song().id;
  desk_.inBackground ([this, in, f, id, pad, cache = desk_.pool.unpacked(), safe = SafePointer<Shell> (this)] {
    in->read = readFiles ({ f }, cache);
    return [this, in, id, pad, safe] {
      if (! safe || desk_.song().id != in->song || ! desk_.song().track (id)) return;
      if (in->read.list.empty() || in->read.list[0].midi) { say (in->read.problems.empty() ? juce::String ("That is no sound file.") : str (in->read.problems[0])); return; }
      const auto& a = in->read.list[0];
      for (const auto& e : in->read.sounds) desk_.pool.put (e);
      if (const auto* i = desk_.pool.get (a.sound); i && i->seconds <= 0) desk_.pool.put (*i, a.seconds);
      desk_.change ([&] (Step& s) { s.sounds.push_back (id); }, [&] (Song& s) { setSample (*s.edit (id), pad, a.sound, a.name); });
      say (pad.empty() ? "Playing " + str (a.name) + " from the keys." : str (desk_.song().stripName (id + "/" + pad)) + " now plays " + str (a.name) + ".");
    };
  });
}
void Shell::importFiles (const std::vector<juce::File>& files, const std::string& row, double time) {
  if (files.empty()) return;
  if (desk_.working()) { say ("Wait until it is done with " + (desk_.busy().empty() ? juce::String ("the last thing") : str (desk_.busy())) + "."); return; }
  say (files.size() == 1 ? "Reading " + files[0].getFileName() + "\u2026"_u : "Reading " + juce::String (files.size()) + " files\u2026"_u);
  auto in = std::make_shared<Incoming>();
  in->song = desk_.song().id; in->row = row; in->time = time;
  desk_.inBackground ([this, in, files, cache = desk_.pool.unpacked(), safe = SafePointer<Shell> (this)] {
    in->read = readFiles (files, cache);
    return [this, in, safe] { if (safe && desk_.song().id == in->song) partsOf (in); };
  });
}
/* Asks where the parts of MIDI files should go. */
void Shell::partsOf (std::shared_ptr<Incoming> in) {
  if (in->parts() < 2) { sidesOf (in); return; }
  ask (std::make_unique<PartsSheet> (settings_, in->parts(), in->files(), [this, in] (bool one, bool chain) { in->one = one; in->chain = chain; sidesOf (in); }, [this, in] {
    std::erase_if (in->read.list, [] (const Arrival& a) { return a.midi.has_value(); });
    if (in->read.list.empty()) say ("Nothing was imported."); else sidesOf (in);
  }));
}
/* Asks about files whose names say that they are two sides of one recording. */
void Shell::sidesOf (std::shared_ptr<Incoming> in) {
  std::vector<size_t> sounds;
  std::vector<std::string> called;
  for (size_t i = 0; i < in->read.list.size(); i++) if (! in->read.list[i].midi) { sounds.push_back (i); called.push_back (in->read.list[i].name); }
  const auto pairs = findSides (called);
  if (pairs.empty()) { arrive (in); return; }
  const bool single = pairs.size() == 1;
  juce::StringArray all;
  for (const auto& p : pairs) all.add (str (stemOf (p.name)));
  ask (std::make_unique<Question> (single ? juce::String ("Left and right of one recording?") : juce::String (pairs.size()) + " pairs of left and right files?",
    single ? str (called[pairs[0].left]) + " and " + str (called[pairs[0].right]) + " can share one stereo track, with one pan and one volume." : "Each pair can share one stereo track, with one pan and one volume: " + listed (all) + ".",
    std::vector<std::pair<juce::String, std::function<void()>>> { { "Separate tracks", [this, in] { arrive (in); } }, { "One stereo track", [this, in, pairs, sounds] {
      auto& list = in->read.list;
      for (const auto& e : in->read.sounds) desk_.pool.put (e);
      std::set<size_t> gone;
      for (const auto& p : pairs) {
        auto &l = list[sounds[p.left]], &r = list[sounds[p.right]];
        const auto both = desk_.pool.pair (l.sound, r.sound, p.name);
        l = { p.name, both, std::max (l.seconds, r.seconds), {} };
        gone.insert (sounds[p.right]);
      }
      for (auto i = list.size(); i-- > 0;) if (gone.contains (i)) list.erase (list.begin() + (std::ptrdiff_t) i);
      arrive (in);
    } } }));
}
void Shell::arrive (std::shared_ptr<Incoming> in) {
  auto& list = in->read.list;
  auto problems = in->read.problems;
  if (! list.empty()) {
    for (const auto& e : in->read.sounds) desk_.pool.put (e);
    for (const auto& a : list) if (! a.midi) if (const auto* i = desk_.pool.get (a.sound); i && i->seconds <= 0) desk_.pool.put (*i, a.seconds);
    Landed got;
    desk_.change ([&] (Song& s) { got = land (s, list, { in->time, in->row, desk_.track(), in->one, in->chain }); });
    if (got.tracks.size() == 1) desk_.mark (got.tracks[0]);
    if (got.spilled) problems.push_back (std::string ("That is more than 16 instruments, so ") + (got.spilled == 1 ? "the rest are on another track." : "the rest are on " + std::to_string (got.spilled) + " more tracks."));
    if (! got.tracks.empty()) { desk_.tick(); rows->reveal (got.tracks[0]); }
    if (desk_.song().end() * rows->at.pps > rows->getWidth() - View::GUTTER) rows->fitAll();
  }
  juce::StringArray said;
  for (const auto& p : problems) said.add (str (p));
  say (! said.isEmpty() ? said.joinIntoString (" ") : list.size() == 1 ? "Added " + str (list[0].name) : "Added " + juce::String (list.size()) + " files");
}

} // namespace ui
