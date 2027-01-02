#include "Tools.h"
#include "Tracks.h"

#include <cmath>
#include <ranges>

namespace ui {

using namespace daw::edit;

namespace {
  constexpr Tools::Kind KINDS_[Tools::MANY] {
    { "pointer", "Pointer", 'T', Icon::pointer, -1, 0 }, { "pencil", "Pencil", 'P', Icon::pencil, 5, 19 }, { "eraser", "Eraser", 'E', Icon::eraser, 7, 18 }, { "scissors", "Scissors", 'I', Icon::cut, 19, 12 },
    { "glue", "Glue", 'G', Icon::glue, 12, 4 }, { "mute", "Mute", 'M', Icon::hush, 10, 12 }, { "fade", "Fade", 'A', Icon::fade, 12, 12 }, { "slip", "Slip", 'L', Icon::slip, -1, 0 }, { "marquee", "Marquee", 'R', Icon::marquee, -1, 0 } };
 #if JUCE_MAC
  const char *const ALT = "Option", *const OTHER = "Command";
 #else
  const char *const ALT = "Alt", *const OTHER = "Ctrl";
 #endif
  juce::String about (Tool t) {
    const juce::String alt = ALT;
    switch (t) {
      case Tool::pointer: return "Drag blocks to move them, their edges to trim, and their top corners to fade. " + alt + " copies, Shift selects several, and dragging over empty space frames blocks.";
      case Tool::pencil: return "Drag on a track that plays notes to make an empty block.";
      case Tool::eraser: return "Click a block to erase it, or drag across several.";
      case Tool::scissors: return "Click a block to cut it there. With " + alt + " it is cut into equal pieces.";
      case Tool::glue: return "Click a block to join it to the next one on its track, or to the others selected there.";
      case Tool::mute: return "Click a block to silence it, and again to hear it.";
      case Tool::fade: return "Drag across the start or the end of an audio block for a fade, or across two blocks that meet for a crossfade.";
      case Tool::slip: return "Drag a block to move what it plays, while the block itself stays where it is.";
      case Tool::marquee: return "Drag over one or more tracks to select a part of them, even in the middle of blocks.";
    }
    return {};
  }
  juce::String several (size_t n, const juce::String& one) { return n > 1 ? str (count (n)) : one; }
  double rise (double x, double bend) { return bend != 0 ? std::pow (x, std::exp2 (-2 * bend)) : x; }
  Tool toolOf (const juce::String& id, Tool other) { for (int i = 0; i < Tools::MANY; i++) if (id == KINDS_[i].id) return (Tool) i; return other; }
}

namespace {
  const double LOW = daw::slopePlace (blocks::QUIETEST), ALL = daw::slopePlace (blocks::LOUDEST) - LOW;
  constexpr float HEAD = 21; // above the line, for the name
  float room (float high) { return std::max (4.f, high - 26); }
}
float gainY (double dB, float high) { return HEAD + (float) (1 - (daw::slopePlace (std::clamp (dB, blocks::QUIETEST, blocks::LOUDEST)) - LOW) / ALL) * room (high); }
double gainAt (float y, float high) { return std::abs (y - gainY (0, high)) < 1 ? 0 : std::clamp (daw::slopeFrom ((1 - (y - HEAD) / room (high)) * ALL + LOW), blocks::QUIETEST, blocks::LOUDEST); }
double cornerX (const Clip& k, const blocks::Corner& p, double pps) { const double wide = k.length * pps; return std::clamp ((p.t - k.offset) * pps, 12., std::max (12., wide - 12)); }

const Tools::Kind& Tools::kind (Tool t) { return KINDS_[(int) t]; }

/* A name that is typed on its block. */
struct Tools::Typing : juce::TextEditor {
  explicit Typing (std::function<void (bool)> f) : done (std::move (f)) { onReturnKey = [this] { end (true); }; onEscapeKey = [this] { end (false); }; onFocusLost = [this] { end (true); }; }
  void end (bool keep) { if (auto f = std::exchange (done, nullptr)) juce::MessageManager::callAsync ([f, keep] { f (keep); }); }
  std::function<void (bool)> done;
};

Tools::Tools (Tracks& t, Host& h) : bench (h.desk()), view (t), host (h) {
  setInterceptsMouseClicks (false, true);
  tools[0] = toolOf (h.settings().getValue ("tool"), Tool::pointer); tools[1] = toolOf (h.settings().getValue ("tool2"), Tool::marquee);
}
Tools::~Tools() { if (box) box->dismiss(); }

void Tools::pick (Tool t, bool two) {
  tools[two] = t;
  line ({});
  host.say (two ? juce::String (kind (t).text) + " works while you hold " + OTHER + "." : about (t));
  host.settings().setValue (two ? "tool2" : "tool", kind (t).id);
  view.lanes.setMouseCursor (cursor (now()));
  repaint();
  if (changed) changed();
}
void Tools::menu (juce::Component& by, bool two) {
  juce::PopupMenu m;
  m.addSectionHeader (two ? "Tool for clicks with a key held" : "Tools");
  for (int i = 0; i < MANY; i++) {
    const auto& k = KINDS_[i];
    juce::PopupMenu::Item x (k.text);
    x.itemID = i + 1; x.isTicked = tools[two] == (Tool) i; x.shortcutKeyDescription = juce::String::charToString ((juce::juce_wchar) k.key); x.action = [this, i, two] { pick ((Tool) i, two); };
    auto picture = std::make_unique<juce::DrawablePath>();
    picture->setPath (iconPath (k.icon)); picture->setFill (juce::Colours::transparentBlack); picture->setStrokeFill (theme().ink); picture->setStrokeThickness (1.9f);
    x.image = std::move (picture);
    m.addItem (std::move (x));
  }
  menuOf = two ? 2 : 1; // while it is open a letter chooses its tool, see Shell::keyPressed
  m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (by).withMinimumWidth (150).withParentComponent (view.getParentComponent()), [this] (int) { menuOf = 0; });
}
bool Tools::letter (int key) {
  if (! menuOf) return false;
  for (int i = 0; i < MANY; i++) if (juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) key) == (juce::juce_wchar) KINDS_[i].key) { const bool two = menuOf == 2; juce::PopupMenu::dismissAllActiveMenus(); pick ((Tool) i, two); return true; }
  return false;
}
bool Tools::escape() {
  if (host.desk().area()) { host.desk().setArea ({}); return true; }
  if (tool() == Tool::pointer) return false;
  pick (Tool::pointer);
  return true;
}
void Tools::hold (bool b) { if (b == held) return; held = b; view.lanes.setMouseCursor (cursor (now())); if (now() != Tool::scissors) line ({}); repaint(); }

void Tools::sync() {
  const auto& d = host.desk();
  if (picks != d.blocks() || shown != d.area()) { picks = d.blocks(); shown = d.area(); }
  if (typing && ! find (typing->getName().toStdString())) typing.reset();
  repaint();
}

// ---------- where things are
const Track* Tools::row (int y) const { return view.lanes.trackAt (y); }
Tools::Hit Tools::under (juce::Point<int> p) const { const auto* t = row (p.y); return { t, t ? view.lanes.clipAt (p) : nullptr }; }
Tools::Hit Tools::find (const std::string& id) const { const auto f = host.desk().song().find (id); return f ? Hit { f->track, f->clip } : Hit(); }
double Tools::snap (double t, const juce::MouseEvent& e) const { return view.snap (t, byKey ? juce::ModifierKeys() : e.mods); } // the key chose the tool then, and does not mean "without the grid"
double Tools::seconds (const std::string& sound) const { return host.desk().pool.length (sound); }
juce::Rectangle<float> Tools::boxOf (const Track& t, const Clip& k) const {
  const int i = host.desk().song().place (t.id);
  return { (float) view.at.x (k.start), (float) (view.yOf (i) - view.at.top + 3), std::max (4.f, (float) (k.length * view.at.pps)), (float) view.at.row - 7 };
}
/* One where each fade ends, and one on its curve that bends it. */
std::vector<Tools::Handle> Tools::handles (const Track& t, const Clip& k) const {
  std::vector<Handle> out;
  const auto b = boxOf (t, k);
  if (! k.sound || t.isFrozen() || b.getWidth() < 34) return out; // no room for them
  constexpr float SIZE = 11;
  for (const bool in : { true, false }) {
    const float wide = (float) ((in ? k.fadeIn : k.fadeOut) * view.at.pps);
    const auto x = [&] (float w) { return in ? b.getX() + w : b.getRight() - w; };
    out.push_back ({ in ? Part::fadeIn : Part::fadeOut, { x (wide) - SIZE / 2, b.getY(), SIZE, SIZE } });
    if (wide >= 24) out.push_back ({ in ? Part::bowIn : Part::bowOut, juce::Rectangle<float> (SIZE, SIZE).withCentre ({ x (wide / 2), b.getY() + (float) (1 - rise (.5, in ? k.bendIn : k.bendOut)) * b.getHeight() }) });
  }
  return out;
}
Tools::Part Tools::partAt (const Track& t, const Clip& k, juce::Point<float> p) const {
  if (t.isFrozen()) return Part::body;
  const auto list = handles (t, k);
  for (const auto& h : list | std::views::reverse) if (h.at.contains (p)) return h.part;
  if (amountOf (t, k).contains (p)) return Part::loud;
  if (const auto l = lineAt (t, k, p)) return l->first;
  const auto b = boxOf (t, k);
  const float edge_ = std::min (7.f, b.getWidth() / 3);
  return p.x < b.getX() + edge_ ? Part::left : p.x >= b.getRight() - edge_ ? Part::right : Part::body;
}
std::optional<std::pair<Tools::Part, blocks::Corner>> Tools::lineAt (const Track& t, const Clip& k, juce::Point<float> p) const {
  const double wide = k.length * view.at.pps;
  if (! k.sound || t.isFrozen() || wide < LINED || view.moves.open()) return {}; // the gain has a lane then
  const auto b = boxOf (t, k);
  const double x = p.x - view.at.x (k.start);
  const float y = p.y - b.getY();
  std::optional<blocks::Corner> best;
  double least = 8;
  if (wide >= CORNERED) for (const auto& c : blocks::corners (k)) { const double at = cornerX (k, c, view.at.pps), d = std::hypot (at - x, gainY (blocks::dbAt (k, at / view.at.pps), b.getHeight()) - y); if (d < least) { least = d; best = c; } }
  if (best) return std::pair { Part::point, *best };
  if (std::abs (gainY (blocks::dbAt (k, x / view.at.pps), b.getHeight()) - y) > 4) return {};
  return std::pair { Part::line, blocks::Corner { k.offset + x / view.at.pps, 0 } };
}
juce::Rectangle<float> Tools::amountOf (const Track& t, const Clip& k) const {
  const auto b = boxOf (t, k);
  if (! k.sound || view.moves.open() || ! host.desk().isPicked (k.id) || host.desk().blocks().size() > 20 || b.getWidth() < 60 || b.getHeight() < 44 || now() != Tool::pointer) return {};
  const auto text = str (blocks::sayGain (k)) + (b.getWidth() < 84 ? "" : " dB");
  return { std::max (b.getX(), 0.f) + 5, b.getBottom() - 20, textWidth (font (11), text) + 10, 15 };
}
bool Tools::showsHandles (const Track&, const Clip& k) const { const auto& d = host.desk(); return now() == Tool::pointer && (k.id == over || (d.isPicked (k.id) && d.blocks().size() < 20)); }
Tools::Ids Tools::withIt (const Hit& h) const { return host.desk().isPicked (h.clip->id) ? bench.open() : bench.open (Ids { h.clip->id }); }

juce::MouseCursor Tools::cursor (Tool t) {
  auto& c = cursors[(int) t];
  if (c) return *c;
  const auto& k = kind (t);
  if (k.x < 0) c = t == Tool::pointer ? juce::MouseCursor::NormalCursor : t == Tool::slip ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::CrosshairCursor;
  else {
    juce::Image picture (juce::Image::ARGB, 48, 48, true);
    juce::Graphics g (picture);
    const auto way = iconPath (k.icon);
    const auto big = juce::AffineTransform::scale (2);
    for (const auto& [color, width] : { std::pair { WHITE, 5.f }, { INK, 1.9f } }) { g.setColour (color); g.strokePath (way, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), big); }
    c = juce::MouseCursor (juce::ScaledImage (picture, 2), { k.x, k.y });
  }
  return *c;
}

// ---------- the mouse
/* The cursor, the handles of the block under the mouse, and where the scissors would cut. */
void Tools::point (const juce::MouseEvent& e) {
  byKey = e.mods.isCommandDown();
  held = byKey;
  const auto t = tools[byKey];
  const auto hit = under (e.getPosition());
  const auto id = hit ? hit.clip->id : std::string();
  if (id != over) { over = id; repaint(); }
  juce::MouseCursor c = hit.track && hit.track->isFrozen() && t != Tool::marquee ? juce::MouseCursor (juce::MouseCursor::NormalCursor) : cursor (t);
  if (t == Tool::pointer && hit && ! hit.track->isFrozen()) switch (bench.covers (*hit.track, view.at.time (e.position.x)) ? Part::body : partAt (*hit.track, *hit.clip, e.position)) {
    case Part::body: c = juce::MouseCursor::DraggingHandCursor; break;
    case Part::bowIn: case Part::bowOut: case Part::line: case Part::point: case Part::loud: c = juce::MouseCursor::UpDownResizeCursor; break;
    case Part::left: case Part::right: case Part::fadeIn: case Part::fadeOut: c = juce::MouseCursor::LeftRightResizeCursor; break;
  }
  view.lanes.setMouseCursor (c);
  if (t == Tool::scissors && hit && ! hit.track->isFrozen()) line (snap (view.at.time (e.position.x), e), id); else line ({});
}
void Tools::hover (const juce::MouseEvent& e) { if (! act) point (e); }
void Tools::leave() { if (act) return; if (! over.empty()) { over.clear(); repaint(); } line ({}); }
void Tools::line (std::optional<double> t, const std::string& id) {
  if (t) if (const auto h = find (id); ! h || *t <= h.clip->start || *t >= h.clip->end()) t.reset();
  if (t == cut && (! t || id == cutIn)) return;
  cut = t; cutIn = id;
  repaint();
}

void Tools::press (const juce::MouseEvent& e) {
  auto& d = host.desk();
  act.reset(); moved = false; pressed = Part::body;
  if (d.holding()) d.end();
  const auto hit = under (e.getPosition());
  const double t = view.at.time (e.position.x);
  if (e.mods.isPopupMenu()) {
    if (! hit.track) return;
    const auto id = hit.track->id;
    if (bench.covers (*hit.track, t)) { d.show (id); host.areaMenu(); return; }
    if (hit) { const auto clip = hit.clip->id; if (! d.isPicked (clip)) d.pick ({ clip }); d.show (id); host.blockMenu (clip); return; }
    d.show (id); host.laneMenu (id, snap (t, e));
    return;
  }
  byKey = e.mods.isCommandDown(); held = byKey;
  const auto which = tools[byKey];
  if (! hit.track) { if (which == Tool::pointer || which == Tool::marquee) { d.pick ({}); d.mark ({}); d.setArea ({}); if (which == Tool::pointer) act = frameAct (e, t); } return; }
  const Track row_ = *hit.track; // the song may change under it
  if (which == Tool::pointer && hit) { const Clip k = *hit.clip; act = grab (e, row_, k, t); return; }
  d.show (row_.id);
  if (row_.isFrozen() && which != Tool::pointer && which != Tool::marquee) { bench.cold (row_); return; }
  act = begin (which, e, row_, hit, t);
}
std::optional<Tools::Act> Tools::begin (Tool which, const juce::MouseEvent& e, const Track& t, Hit hit, double time) {
  switch (which) {
    case Tool::pointer: return frameAct (e, time);
    case Tool::pencil: return pencilAct (t, hit, time);
    case Tool::eraser: return eraseAct (hit);
    case Tool::scissors: return cutAct (e, hit);
    case Tool::glue: return glueAct (hit);
    case Tool::mute: if (! hit) return {}; return Act { {}, [this, id = hit.clip->id] (const juce::MouseEvent&, double, bool) { bench.hush (host.desk().isPicked (id) ? host.desk().blocks() : Ids { id }); } };
    case Tool::fade: return fadeAct (t, time);
    case Tool::slip: return slipAct (hit, time);
    case Tool::marquee: return marqueeAct (e, t, time);
  }
  return {};
}
void Tools::drag (const juce::MouseEvent& e) {
  if (! act || e.mods.isPopupMenu()) return;
  if (! moved && std::abs (e.getDistanceFromDragStartX()) < 4 && std::abs (e.getDistanceFromDragStartY()) < (act->sensitive ? 3 : 6)) return;
  moved = true;
  if (! act->move) return;
  if (pressed != Part::bowIn && pressed != Part::bowOut && pressed != Part::line && pressed != Part::point && pressed != Part::loud) view.nudge (e.getEventRelativeTo (&view).x);
  act->move (e, view.at.time (e.position.x));
  view.lanes.repaint(); repaint();
}
void Tools::release (const juce::MouseEvent& e) {
  if (! act) return;
  const auto was = std::move (*act);
  act.reset();
  if (was.up) was.up (e, view.at.time (e.position.x), moved);
  moved = false; riding = {};
  if (host.desk().holding()) host.desk().end();
  view.lanes.repaint(); repaint();
}
void Tools::drop() { act.reset(); moved = false; riding = {}; frame.reset(); line ({}); if (host.desk().holding()) host.desk().giveUp(); view.lanes.repaint(); repaint(); }
void Tools::again (const juce::MouseEvent& e) {
  auto& d = host.desk();
  if (now() != Tool::pointer || e.mods.isPopupMenu()) return;
  const auto hit = under (e.getPosition());
  if (! hit) return;
  act.reset();
  const auto track = hit.track->id, id = hit.clip->id;
  if (pressed == Part::body || pressed == Part::left || pressed == Part::right) { host.openBlock (id); return; }
  if (pressed == Part::loud) { bench.louder ({}); return; }
  if (pressed == Part::line || pressed == Part::point) { // a point more, or one less
    const auto& k = *hit.clip;
    const bool out = pressed == Part::point;
    auto [list, i] = blocks::withPoint (k, corner.t);
    if (out) { const auto own = blocks::points (k); if (std::ranges::none_of (own, [&, t = list[i].first] (const auto& p) { return p.first == t; })) return; list.erase (list.begin() + (std::ptrdiff_t) i); } // the end of a line may have none
    d.change ([&] (Song& s) { blocks::setLine (*s.edit (track)->clip (id), list); });
    host.say (out ? "Removed the gain point." : "Added a gain point. Drag it up, down or sideways, and double-click it to remove it.");
    return;
  }
  const bool in = pressed == Part::fadeIn || pressed == Part::bowIn, bow = pressed == Part::bowIn || pressed == Part::bowOut;
  d.change ([&] (Song& s) { auto& k = *s.edit (track)->clip (id); if (bow) blocks::setBend (k, in, 0); else blocks::setFade (k, in, 0); }); // a straight line, or no fade
}

// ---------- the pointer
/* A press on empty space places the playhead. A drag chooses the blocks that its frame touches. */
std::optional<Tools::Act> Tools::frameAct (const juce::MouseEvent& e, double t0) {
  auto& d = host.desk();
  const auto had = e.mods.isShiftDown() ? d.blocks() : Ids();
  if (! e.mods.isShiftDown()) { d.pick ({}); if (! d.marked().empty()) d.mark ({}); d.setArea ({}); }
  return Act {
    [this, had, t0, y0 = e.position.y + (float) view.at.top] (const juce::MouseEvent& m, double t) {
      const double a = std::min (t, t0), b = std::max (t, t0);
      const float y = m.position.y + (float) view.at.top, top = std::min (y, y0), low = std::max (y, y0);
      frame = juce::Rectangle<float>::leftTopRightBottom ((float) view.at.x (a), top - (float) view.at.top, (float) view.at.x (b), low - (float) view.at.top);
      auto ids = had;
      const auto& all = host.desk().song().tracks;
      for (size_t i = 0; i < all.size(); i++) if (const auto y1 = (float) view.yOf ((int) i); y1 < low && y1 + (float) view.at.row > top)
        for (const auto& k : all[i]->clips) if (k.start < b && k.end() > a && std::ranges::find (ids, k.id) == ids.end()) ids.push_back (k.id);
      host.desk().pick (ids);
    },
    [this, t0] (const juce::MouseEvent&, double, bool dragged) {
      frame.reset();
      auto& x = host.desk();
      if (! dragged) x.seek (t0);
      else if (! x.blocks().empty()) host.say ("Selected " + str (count (x.blocks().size())) + ".");
    } };
}

/* A press on a block: moving, trimming and fading. */
std::optional<Tools::Act> Tools::grab (const juce::MouseEvent& e, const Track& track, const Clip& clip, double t0) {
  auto& d = host.desk();
  const bool area = bench.covers (track, t0);
  const auto part = pressed = area ? Part::body : partAt (track, clip, e.position);
  d.show (track.id);
  if (part == Part::line || part == Part::point || part == Part::loud) return gainAct (e, track, clip, part, t0);
  if (e.mods.isShiftDown() && part == Part::body && ! area) { auto ids = d.blocks(); if (std::erase (ids, clip.id) == 0) ids.push_back (clip.id); d.pick (ids); return {}; }
  if (! area && ! d.isPicked (clip.id)) d.pick ({ clip.id });

  struct Lift { std::vector<Item> items; size_t lead = 0; std::vector<blocks::Crossing> pairs; int rows = 0; bool begun = false, refused = false; };
  auto lift = std::make_shared<Lift>();
  const bool copy = e.mods.isAltDown(), fading = part != Part::body && part != Part::left && part != Part::right;
  /* Takes hold of the blocks, and cuts the part inside of the marquee out for it. */
  const auto begin_ = [this, lift, track = track.id, id = clip.id, area, copy, part, fading, t0] {
    auto& x = host.desk();
    lift->begun = true;
    if (const auto f = find (id); ! f || f.track->isFrozen()) { if (f) bench.cold (*f.track); lift->refused = true; return; }
    Ids list = bench.open();
    x.begin();
    if (area) { const auto a = *x.area(); x.settle ([&] (Song& s) { list = blocks::isolate (s, a.ids, a.from, a.to, x.cardRate()); }); }
    const auto& s = x.song();
    std::set<std::string> tracks;
    for (const auto& k : list) if (const auto f = s.find (k); f && (! fading || f->clip->sound)) { lift->items.push_back ({ k, f->track->id, s.place (f->track->id), *f->clip }); tracks.insert (f->track->id); }
    if (lift->items.empty()) { lift->refused = true; return; }
    for (size_t i = 0; i < lift->items.size(); i++) if (const auto& it = lift->items[i]; area ? it.from == track && it.was.start <= t0 && it.was.end() >= t0 : it.id == id) lift->lead = i;
    if (copy && part == Part::body) x.settle ([&] (Song& n) { for (const auto& it : lift->items) { auto twin = it.was; twin.id = newId(); n.edit (it.from)->clips.push_back (std::move (twin)); } }); // copies stay where the blocks were
    else for (const auto& id_ : tracks) for (auto& p : blocks::crossed (*s.track (id_))) lift->pairs.push_back (std::move (p));
    if (area) { Ids ids; for (const auto& it : lift->items) ids.push_back (it.id); std::swap (ids[lift->lead], ids.back()); x.pick (ids); }
  };
  const auto crossing = [lift] (bool in) -> const blocks::Crossing* { // the lead's, at its start or its end
    if (lift->items.size() == 1) for (const auto& p : lift->pairs) if ((in ? p.later : p.earlier) == lift->items[0].id) return &p;
    return nullptr;
  };

  /* Moves by some seconds, and some rows further down. */
  const auto carry = [lift] (Song& s, double by, bool adopt, std::vector<std::string>* full) {
    const int rows = lift->rows;
    for (const auto& it : lift->items) {
      auto& from = *s.edit (it.from);
      if (! rows) { from.clip (it.id)->start = it.was.start + by; continue; }
      const auto to = s.tracks[(size_t) (it.at + rows)]->id;
      Clip k = *from.clip (it.id);
      k.start = it.was.start + by;
      std::erase_if (from.clips, [&] (const auto& c) { return c.id == it.id; });
      if (adopt) { const Track was = from; auto& into = *s.edit (to); if (! blocks::adopt (k, was, into) && full) full->push_back (into.name); }
      s.edit (to)->clips.push_back (std::move (k));
    }
    blocks::recross (s, lift->pairs);
  };
  auto by = std::make_shared<double> (0);

  Act out;
  out.sensitive = part == Part::bowIn || part == Part::bowOut;
  out.move = [this, lift, begin_, crossing, carry, by, part, t0, y0 = e.position.y] (const juce::MouseEvent& m, double t) {
    if (! lift->begun) begin_();
    if (lift->refused) return;
    auto& x = host.desk();
    const auto& lead = lift->items[lift->lead];
    const auto& was = lead.was;
    const bool in = part == Part::left || part == Part::fadeIn || part == Part::bowIn;
    if (part == Part::body) {
      double first = was.start;
      for (const auto& it : lift->items) first = std::min (first, it.was.start);
      *by = std::max (-first, snap (t - (t0 - was.start), m) - was.start);
      if (const auto* to = row (m.y)) {
        const auto& s = x.song();
        const int rows = s.place (to->id) - lead.at;
        const auto fits = [&] (const Item& it) { const int i = it.at + rows; return i >= 0 && i < (int) s.tracks.size() && (rows == 0 || blocks::takes (*s.tracks[(size_t) i], it.was)); };
        if (rows != lift->rows && std::ranges::all_of (lift->items, fits)) { lift->rows = rows; x.show (to->id); }
      }
      x.keep ([&] (Song& s) { carry (s, *by, false, nullptr); });
    } else if (part == Part::left || part == Part::right) {
      const double d_ = snap (t, m) - (in ? was.start : was.end());
      x.keep ([&] (Song& s) {
        for (const auto& it : lift->items) {
          auto& k = *s.edit (it.from)->clip (it.id);
          const auto& w = it.was;
          if (in) { k.start = std::max (std::max (0., w.start - w.offset), std::min (w.end() - .02, w.start + d_)); k.offset = w.offset + k.start - w.start; k.length = w.end() - k.start; }
          else { k.length = std::max (.02, w.length + d_); if (k.sound) k.length = std::min (k.length, std::max (w.length, seconds (k.fileId) - w.offset)); }
          blocks::fit (k);
        }
        blocks::recross (s, lift->pairs);
      });
    } else if (part == Part::fadeIn || part == Part::fadeOut) {
      const double long_ = std::max (0., in ? t - was.start : was.end() - t);
      const auto* pair = crossing (in);
      x.keep ([&] (Song& s) {
        if (pair) {
          auto& tr = *s.edit (lead.from);
          const double least = std::max (long_, .005);
          if (in) blocks::crossfade (tr, pair->earlier, pair->later, was.start, was.start + least, bench.length()); else blocks::crossfade (tr, pair->earlier, pair->later, was.end() - least, was.end(), bench.length());
        } else for (const auto& it : lift->items) blocks::setFade (*s.edit (it.from)->clip (it.id), in, long_);
      });
      const auto* k = find (lead.id).clip;
      const double now_ = in ? k->fadeIn : k->fadeOut;
      host.say (juce::String (pair ? "Crossfade" : in ? "Fade in" : "Fade out") + ": " + (now_ > 0 ? str (daw::edit::seconds (now_)) : juce::String ("none")));
    } else {
      const double bend = std::clamp ((in ? was.bendIn : was.bendOut) + (y0 - m.position.y) / 70, -1., 1.);
      const auto* pair = crossing (in);
      x.keep ([&] (Song& s) {
        for (const auto& it : lift->items) blocks::setBend (*s.edit (it.from)->clip (it.id), in, bend);
        if (pair) if (auto* other = s.edit (lead.from)->clip (in ? pair->earlier : pair->later)) blocks::setBend (*other, ! in, bend);
      });
    }
  };
  out.up = [this, lift, carry, by, part, area, id = clip.id, x0 = t0] (const juce::MouseEvent&, double, bool dragged) {
    auto& x = host.desk();
    if (dragged) {
      if (lift->refused || ! lift->begun) return;
      if (part == Part::body && lift->rows) { // notes bring their instruments along
        std::vector<std::string> full;
        x.keep ([&] (Song& s) { carry (s, *by, true, &full); });
        if (! full.empty()) host.say (str (full[0]) + " already has 16 instruments, so some notes now play its first one.");
      }
      x.end();
      return;
    }
    if (part != Part::body && part != Part::left && part != Part::right) return;
    if (area) x.setArea ({});
    x.pick ({ id });
    x.seek (x0); // a plain press also places the playhead
  };
  return out;
}

/* The gain line and the number for the gain, up and down. All chosen blocks go along, until one of them can go no further. A point moves alone, and
   also sideways. With Shift it is slower. */
std::optional<Tools::Act> Tools::gainAct (const juce::MouseEvent& e, const Track& track, const Clip& clip, Part part, double t0) {
  auto& d = host.desk();
  const auto at = lineAt (track, clip, e.position);
  corner = at ? at->second : blocks::Corner {};
  const bool had = d.isPicked (clip.id), shift = e.mods.isShiftDown();
  if (! had) { auto ids = shift ? d.blocks() : Ids(); ids.push_back (clip.id); d.pick (ids); }
  struct Ride { std::vector<Item> items; float last; double by = 0; bool begun = false, sideways = false; };
  auto ride = std::make_shared<Ride>();
  ride->last = e.position.y;
  Act out;
  out.sensitive = true;
  out.move = [this, ride, part, id = clip.id, track = track.id, was = clip, c = corner, x0 = e.position.x, high = boxOf (track, clip).getHeight()] (const juce::MouseEvent& m, double) {
    auto& x = host.desk();
    if (! ride->begun) {
      ride->begun = true;
      const auto ids = part == Part::point ? Ids { id } : bench.open();
      for (const auto& k : ids) if (const auto f = x.song().find (k); f && f->clip->sound) ride->items.push_back ({ k, f->track->id, 0, *f->clip });
    }
    const float went = m.position.y - ride->last;
    ride->last = m.position.y;
    /* The gain that is dragged from `v`. In low rows it moves slower than the mouse. */
    const float scale = std::max (70.f, high);
    const auto pulled = [&] (double v) { ride->by += went * (m.mods.isShiftDown() ? .15 : 1); return daw::whole (gainAt (gainY (v, scale) + (float) ride->by, scale) * 10) / 10; };
    const auto lift = [&] (double by, bool tenths = false) {
      double lo = 1e9, hi = -1e9;
      for (const auto& it : ride->items) for (const auto& p : blocks::corners (it.was)) { lo = std::min (lo, p.dB); hi = std::max (hi, p.dB); }
      by = std::clamp (by, std::min (0., blocks::QUIETEST - lo), std::max (0., blocks::LOUDEST - hi));
      x.keep ([&] (Song& s) { for (const auto& it : ride->items) blocks::setGain (*s.edit (it.from)->clip (it.id), it.was.gain + (tenths ? daw::whole (by * 10) / 10 : by)); });
      bench.tellGain (id, ride->items.size());
      return by;
    };
    if (part == Part::loud) { ride->by -= went * (m.mods.isShiftDown() ? .02 : .2); ride->by = lift (ride->by, true); return; }
    if (part == Part::line) { const double v = blocks::dbAt (was, c.t - was.offset); riding = { id, c.t }; lift (pulled (v) - v); return; }
    auto [list, i] = blocks::withPoint (was, c.t);
    const double a = was.offset, gap = .005;
    double to = list[i].first;
    if (c.edge == blocks::Corner::Edge::none && (ride->sideways = ride->sideways || std::abs (m.position.x - x0) > 4)) {
      const double least = std::max (a, i > 0 ? list[i - 1].first : a) + gap, most = std::min (a + was.length, i + 1 < list.size() ? list[i + 1].first : 1e12) - gap;
      to = std::max (least, std::min (most, snap (was.start + c.t - a + (m.position.x - x0) / view.at.pps, m) - was.start + a));
    }
    list[i] = std::pair { to, pulled (c.dB) };
    const double v = list[i].second;
    x.keep ([&] (Song& s) { blocks::setLine (*s.edit (track)->clip (id), list); });
    riding = { id, to };
    host.say ("Gain at " + str (x.song().bars().say (was.start + to - a)) + ": " + str (blocks::sayDb (v)) + " dB");
  };
  out.up = [this, part, had, shift, id = clip.id, t0] (const juce::MouseEvent&, double, bool dragged) {
    auto& x = host.desk();
    if (dragged) { x.end(); return; }
    if (part != Part::line) return;
    if (shift) { if (had) { auto ids = x.blocks(); std::erase (ids, id); x.pick (ids); } return; }
    x.pick ({ id });
    x.seek (t0); // as a plain press on the block does
  };
  return out;
}

void Tools::nudge (int by, bool fine) {
  auto& d = host.desk();
  const auto ids = bench.open();
  if (ids.empty()) { if (! d.blocks().empty()) if (const auto h = find (d.blocks().back())) bench.cold (*h.track); return; }
  const auto lead = std::ranges::find (ids, d.blocks().back()) == ids.end() ? ids.back() : d.blocks().back();
  d.change ([&] (Song& s) {
    std::set<std::string> tracks;
    double first = 1e9;
    for (const auto& id : ids) { const auto f = *s.find (id); tracks.insert (f.track->id); first = std::min (first, f.clip->start); }
    std::vector<blocks::Crossing> pairs;
    for (const auto& id : tracks) for (auto& p : blocks::crossed (*s.track (id))) pairs.push_back (std::move (p));
    const auto m = s.bars();
    const double step = std::max (-first, by * (fine ? .01 : m.step (m.at (s.find (lead)->clip->start), 10 / view.at.pps)));
    for (const auto& id : ids) s.edit (s.find (id)->track->id)->clip (id)->start += step;
    blocks::recross (s, pairs);
  });
}

// ---------- the others
std::optional<Tools::Act> Tools::marqueeAct (const juce::MouseEvent& e, const Track& track, double t0) {
  auto& d = host.desk();
  const double from = snap (t0, e);
  const int first = d.song().place (track.id);
  d.setArea ({}); d.pick ({}); if (! d.marked().empty()) d.mark ({});
  auto last = std::make_shared<int> (first);
  return Act {
    [this, from, first, last] (const juce::MouseEvent& m, double t) {
      const double to = snap (t, m);
      auto& x = host.desk();
      if (const auto* r = row (m.y)) *last = x.song().place (r->id);
      if (std::abs (to - from) <= 1e-3) { x.setArea ({}); return; }
      Desk::Area a { std::min (from, to), std::max (from, to), {} };
      for (int i = std::min (first, *last); i <= std::max (first, *last); i++) a.ids.push_back (x.song().tracks[(size_t) i]->id);
      x.setArea (std::move (a));
    },
    [this, from] (const juce::MouseEvent&, double, bool) {
      auto& x = host.desk();
      const auto& a = x.area();
      if (! x.player.playing()) x.seek (a ? a->from : from);
      if (a) host.say ("Selected " + str (daw::edit::seconds (a->to - a->from)) + " on " + str (count (a->ids.size(), "track")) + ". Copy, cut, delete, split or drag that part.");
    } };
}
std::optional<Tools::Act> Tools::eraseAct (Hit hit) {
  struct Gone { size_t n = 0; juce::String name; };
  auto gone = std::make_shared<Gone>();
  const auto rub = [this, gone] (const Hit& h) {
    if (! h || h.track->isFrozen()) return;
    const auto ids = withIt (h);
    if (! gone->n) { gone->name = str (h.clip->name); host.desk().begin(); }
    gone->n += ids.size();
    host.desk().settle ([&] (Song& s) { blocks::remove (s, ids); });
    host.desk().pick ({});
  };
  rub (hit);
  return Act { [this, rub] (const juce::MouseEvent& m, double) { rub (under (m.getPosition())); },
    [this, gone] (const juce::MouseEvent&, double, bool) { if (gone->n) { host.desk().end(); host.say ("Erased " + several (gone->n, gone->name) + ". Undo brings " + (gone->n > 1 ? "them" : "it") + " back."); } } };
}
std::optional<Tools::Act> Tools::cutAct (const juce::MouseEvent& e, Hit hit) {
  if (! hit) return {};
  const auto id = hit.clip->id;
  line (snap (view.at.time (e.position.x), e), id);
  return Act { [this, id] (const juce::MouseEvent& m, double t) { line (snap (t, m), id); },
    [this, id] (const juce::MouseEvent& m, double at, bool) {
      const auto h = find (id);
      line ({});
      if (! h) return;
      auto& d = host.desk();
      const double t = snap (at, m), piece = t - h.clip->start, length = h.clip->length;
      const auto name = str (h.clip->name);
      const auto all = withIt (h);
      if (std::ranges::none_of (all, [&] (const auto& k) { const auto* c = find (k).clip; return t > c->start + .01 && t < c->end() - .01; })) return;
      const bool equal = m.mods.isAltDown();
      if (equal && length / piece > 500) { host.say ("These pieces would be too short."); return; }
      Ids made;
      d.change ([&] (Song& s) { for (const auto& k : all) for (auto right = blocks::split (s, k, t, d.cardRate()); ! right.empty(); right = equal ? blocks::split (s, right, s.find (right)->clip->start + piece, d.cardRate()) : std::string()) made.push_back (right); });
      d.pick (made);
      host.say (equal ? "Cut " + name + " into " + str (count (made.size() + 1, "piece")) + "." : "Cut " + several (all.size(), name) + " at " + str (d.song().bars().say (t)) + ".");
    } };
}
std::optional<Tools::Act> Tools::glueAct (Hit hit) {
  if (! hit) return {};
  return Act { {}, [this, id = hit.clip->id] (const juce::MouseEvent&, double, bool) {
    const auto h = find (id);
    if (! h) return;
    Ids mine;
    for (const auto& k : host.desk().blocks()) if (h.track->clip (k)) mine.push_back (k);
    if (mine.size() > 1 && std::ranges::find (mine, id) != mine.end()) { bench.join (mine); return; }
    const Clip* next = nullptr;
    for (const auto& k : h.track->clips) if (k.id != id && k.start >= h.clip->start && k.sound == h.clip->sound && (! next || k.start < next->start)) next = &k;
    if (next) bench.join (Ids { id, next->id }); else host.say ("There is no block after " + str (h.clip->name) + " to join it to.");
  } };
}
std::optional<Tools::Act> Tools::fadeAct (const Track& track, double t0) {
  if (std::ranges::none_of (track.clips, &Clip::sound)) { host.say (track.type == "audio" ? str (track.name) + " has no block to fade." : juce::String ("Fades are for audio blocks. Freeze this track, or draw its volume as automation.")); return {}; }
  auto said = std::make_shared<juce::String>();
  return Act {
    [this, said, t0, id = track.id] (const juce::MouseEvent&, double t) {
      const double from = std::min (t, t0), to = std::max (t, t0);
      host.desk().keep ([&] (Song& s) { // each move of the mouse begins with what was there
        auto& tr = *s.edit (id);
        std::vector<Clip*> own;
        Ids ids;
        for (auto& k : tr.clips) if (k.sound) { own.push_back (&k); ids.push_back (k.id); }
        std::ranges::stable_sort (own, {}, [] (const Clip* k) { return k->start; });
        for (const auto& [one, two] : blocks::meeting (tr, ids)) {
          const auto &a = *tr.clip (one), &b = *tr.clip (two);
          if (! (from < std::max (a.end(), b.start) && to > std::min (a.end(), b.start))) continue;
          const auto first = str (a.name), second_ = str (b.name);
          const double long_ = blocks::crossfade (tr, one, two, from, to, bench.length());
          *said = long_ > 0 ? "Crossfade: " + str (daw::edit::seconds (long_)) : "Neither file goes on past the cut, so " + first + " and " + second_ + " can\u2019t fade into each other."_u;
          return;
        }
        Clip *x = nullptr;
        bool in = false;
        for (auto* k : own) if (! x && from < k->start + .01 && to > k->start) { x = k; in = true; }
        if (! x) for (auto* k : own) if (! x && from < k->end() && to > k->end() - .01) x = k;
        if (! x) for (auto* k : own) if (! x && from >= k->start && to <= k->end()) { x = k; in = (from + to) / 2 < k->start + k->length / 2; } // inside a block it reaches from the nearer edge
        if (! x) { said->clear(); return; }
        blocks::setFade (*x, in, in ? to - x->start : x->end() - from);
        *said = juce::String (in ? "Fade in: " : "Fade out: ") + str (daw::edit::seconds (in ? x->fadeIn : x->fadeOut));
      });
      if (said->isNotEmpty()) host.say (*said);
    },
    {} };
}
std::optional<Tools::Act> Tools::slipAct (Hit hit, double t0) {
  if (! hit) return {};
  auto& d = host.desk();
  const auto ids = withIt (hit);
  const auto lead = hit.clip->id;
  struct One { std::string track, id; double was, least, most; };
  std::vector<One> all;
  for (const auto& id : ids) { const auto h = find (id); const auto [a, b] = blocks::slack (*h.clip, bench.length()); all.push_back ({ h.track->id, id, h.clip->offset, a, b }); }
  if (! d.isPicked (lead)) d.pick ({ lead });
  return Act {
    [this, all, lead, t0] (const juce::MouseEvent& m, double t) {
      const auto h = find (lead);
      if (! h) return;
      const double by = h.clip->sound ? t - t0 : snap (h.clip->start + std::max (0., t - t0), m) - snap (h.clip->start + std::max (0., t0 - t), m);
      host.desk().keep ([&] (Song& s) { for (const auto& x : all) s.edit (x.track)->clip (x.id)->offset = std::clamp (x.was - by, x.least, x.most); });
      double was = 0;
      for (const auto& x : all) if (x.id == lead) was = x.was;
      const double moved_ = was - find (lead).clip->offset;
      host.say (moved_ != 0 ? "Slipped " + str (daw::edit::seconds (std::abs (moved_))) + (moved_ > 0 ? " later" : " earlier") : juce::String ("There is nothing more on this side of the block."));
    },
    {} };
}
std::optional<Tools::Act> Tools::pencilAct (const Track& track, Hit hit, double t0) {
  auto& d = host.desk();
  if (hit) { d.pick ({ hit.clip->id }); return {}; }
  if (track.type == "audio") { host.say ("An audio track gets its blocks from sound files. Import one, or draw on a track that plays notes."); return {}; }
  double before = 0, after = 1e12;
  for (const auto& k : track.clips) { if (k.end() <= t0 + 1e-6) before = std::max (before, k.end()); if (k.start > t0) after = std::min (after, k.start); }
  const auto id = newId();
  const auto put = [this, before, after, id, track = track.id, name = track.name] (double from, double to) {
    const double start = std::max (before, std::min (after, from)), length = std::min (to, after) - start;
    if (length < .05) return;
    host.desk().keep ([&] (Song& s) { Clip k; k.id = id; k.name = name; k.start = start; k.length = length; s.edit (track)->clips.push_back (std::move (k)); });
    host.desk().pick ({ id });
  };
  return Act {
    [this, put, t0] (const juce::MouseEvent& m, double t) { const double a = snap (t0, m), b = snap (t, m); put (std::min (a, b), std::max (a, b)); },
    [this, put, t0, id] (const juce::MouseEvent&, double, bool dragged) {
      if (! dragged) { const auto bars = host.desk().song().bars(); const auto w = bars.where (t0); put (w.start, w.start + w.span->len); }
      if (find (id)) { host.desk().end(); host.say ("Made an empty block. Double-click it to write notes, or record into it."); }
    } };
}

// ---------- names
void Tools::rename (const std::string& id) {
  const auto h = find (id);
  if (! h) return;
  view.reveal (h.track->id);
  const auto b = boxOf (*h.track, *h.clip);
  typing = std::make_unique<Typing> ([this, id] (bool keep) {
    if (! typing) return;
    const auto text = typing->getText().trim().substring (0, 80).toStdString();
    typing.reset();
    if (auto* w = view.getParentComponent(); w && w->isShowing()) w->grabKeyboardFocus();
    if (const auto x = find (id); keep && x && ! text.empty()) host.desk().change ([&] (Song& s) { s.edit (x.track->id)->clip (id)->name = text; });
  });
  auto& e = *typing;
  e.setName (id); e.setTitle ("Block name"); e.setFont (font (11.5f)); e.setIndents (4, 1); e.setBorder ({ 0, 0, 0, 0 });
  e.setColour (well, WHITE); e.setColour (juce::TextEditor::textColourId, INK); e.setColour (juce::CaretComponent::caretColourId, INK); e.setColour (juce::TextEditor::highlightColourId, INK.withAlpha (.2f)); e.setColour (juce::TextEditor::highlightedTextColourId, INK);
  addAndMakeVisible (e);
  e.setBounds (juce::Rectangle<float> (std::max (0.f, b.getX()) + 3, b.getY() + 1, std::clamp (std::min (b.getRight(), (float) getWidth()) - std::max (0.f, b.getX()) - 6, 60.f, 180.f), 17).toNearestInt());
  e.setText (str (h.clip->name), false); e.applyFontToAllText (font (11.5f)); e.selectAll(); e.grabKeyboardFocus();
}
void Tools::settings (const std::string& id) {
  const auto h = find (id);
  if (! h) return;
  if (h.track->isFrozen()) { bench.cold (*h.track); return; }
  auto* top = getTopLevelComponent();
  if (auto* shell = view.getParentComponent()) top = shell;
  const auto b = boxOf (*h.track, *h.clip).getIntersection (getLocalBounds().toFloat()).toNearestInt();
  box = &juce::CallOutBox::launchAsynchronously (std::make_unique<BlockBox> (host, bench, id), top->getLocalArea (this, b.withWidth (std::min (b.getWidth(), 310))), top);
}

// ---------- what lies over the blocks
/* The number for the gain of a chosen block, and what a gain is set to beside the mouse. */
void Tools::paintGain (juce::Graphics& g, const Track& t, const Clip& k) const {
  const auto chip = [&] (juce::Rectangle<float> r, const juce::String& text) { g.setColour (INK); g.fillRoundedRectangle (r, 3); g.setColour (WHITE); g.setFont (font (11)); g.drawText (text, r, juce::Justification::centred, false); };
  const auto b = boxOf (t, k);
  if (const auto r = amountOf (t, k); ! r.isEmpty()) chip (r, str (blocks::sayGain (k)) + (b.getWidth() < 84 ? "" : " dB"));
  if (riding.id != k.id) return;
  const double at = riding.t - k.offset, v = blocks::dbAt (k, at);
  const auto text = str (blocks::sayDb (v)) + " dB";
  const float w = textWidth (font (11), text) + 10, x = (float) view.at.x (k.start + at), y = b.getY() + std::max (1.f, std::min (b.getHeight() - 17, gainY (v, b.getHeight()) - 8));
  chip ({ x + 10 + w > (float) getWidth() ? x - w - 10 : x + 10, y, w, 16 }, text);
}
void Tools::paint (juce::Graphics& g) {
  const auto& d = host.desk();
  const auto& all = d.song().tracks;
  const auto ink = theme().dark ? WHITE : INK;
  const auto clip = g.getClipBounds();
  for (const auto& row_ : view.plan()) if (row_.kind == Tracks::Row::Kind::track) {
    const auto& t = *all[(size_t) row_.track];
    const auto y = (float) (row_.y - view.at.top);
    if (y + (float) view.at.row < (float) clip.getY()) continue;
    if (y > (float) clip.getBottom()) break;
    if (d.area() && std::ranges::find (d.area()->ids, t.id) != d.area()->ids.end()) {
      const auto r = juce::Rectangle<float>::leftTopRightBottom ((float) view.at.x (d.area()->from), y, (float) view.at.x (d.area()->to), y + (float) view.at.row - 1);
      g.setColour (ink.withAlpha (theme().dark ? .18f : .15f)); g.fillRect (r);
      g.setColour (ink); g.fillRect (r.withWidth (1.5f)); g.fillRect (r.withLeft (r.getRight() - 1.5f));
    }
    if (now() == Tool::pointer) for (const auto& k : t.clips) if (k.sound) paintGain (g, t, k);
    if (now() == Tool::pointer) for (const auto& k : t.clips) if (k.sound && showsHandles (t, k)) {
      g.saveState();
      g.reduceClipRegion (boxOf (t, k).getSmallestIntegerContainer());
      for (const auto& h : handles (t, k)) {
        const auto r = h.at.reduced (1.75f);
        const bool round = h.part == Part::bowIn || h.part == Part::bowOut;
        g.setColour (WHITE); if (round) g.fillEllipse (r); else g.fillRoundedRectangle (r, 1.5f);
        g.setColour (INK); if (round) g.drawEllipse (r, 1.5f); else g.drawRoundedRectangle (r, 1.5f, 1.5f);
      }
      g.restoreState();
    }
    if (cut && t.clip (cutIn)) { const float x = (float) view.at.x (*cut); const float dashes[] { 4, 3 }; g.setColour (INK); g.drawDashedLine ({ x, y, x, y + (float) view.at.row - 1 }, dashes, 2, 1.5f); }
  }
  if (frame) {
    g.setColour (ink.withAlpha (theme().dark ? .12f : .08f)); g.fillRect (*frame);
    juce::Path p; p.addRectangle (frame->reduced (.75f));
    const float dashes[] { 5, 4 };
    juce::Path dashed; juce::PathStrokeType (1.5f).createDashedStroke (dashed, p, dashes, 2);
    g.setColour (ink); g.fillPath (dashed);
  }
}

// ---------- gain and fades
namespace {
  constexpr std::pair<double, const char*> SHAPES[] { { 0, "Straight" }, { blocks::EVEN, "Equal power" }, { -blocks::EVEN, "Slow start" } };
  constexpr int LABELS = 56;
  constexpr double NONE = .005; // seconds, where the knob of a fade ends
  Dial gainDial() { Dial d; d.id = "gain"; d.label = "Gain"; d.min = blocks::QUIETEST; d.max = blocks::LOUDEST; d.unit = "dB"; d.bipolar = true; return d; }
  Dial fadeDial (bool in) { Dial d; d.id = in ? "fadeIn" : "fadeOut"; d.label = in ? "Fade in" : "Fade out"; d.standard = d.min = NONE; d.max = 20; d.curve = Dial::Curve::log; d.unit = "s"; d.none = "None"; return d; }
}
BlockBox::BlockBox (Host& h, Bench& b, const std::string& id_) : host (h), bench (b), id (id_) {
  size_t n = 0;
  for (const auto& k : bench.open()) if (const auto f = h.desk().song().find (k); f && f->clip->sound) n++;
  title = "Gain and fades of " + (n > 1 ? str (count (n)) : first() ? str (first()->name) : juce::String());
  setTitle (title);
  const auto each = [] (Song& s, const std::vector<std::string>& ids, const std::function<void (Clip&)>& f) { for (const auto& k : ids) f (*s.edit (s.find (k)->track->id)->clip (k)); };
  gain = std::make_unique<Knob> (gainDial(), Handle { [this] { const auto* k = first(); return k ? k->gain : 0; }, [this, each] (double v) { turn ([&] (Song& s, auto& ids) { each (s, ids, [&] (Clip& k) { blocks::setGain (k, v); }); }); }, {}, {} });
  addAndMakeVisible (*gain);
  for (const bool in : { true, false }) {
    auto& knob = fades[! in];
    knob = std::make_unique<Knob> (fadeDial (in), Handle { [this, in] { const auto* k = first(); return std::max (NONE, k ? in ? k->fadeIn : k->fadeOut : 0); }, [this, in, each] (double v) {
      turn ([&] (Song& s, auto& ids) {
        if (ids.size() == 1 && v > NONE) { // in a crossfade the other block follows
          const auto f = *s.find (id);
          for (const auto& p : blocks::crossed (*f.track)) if ((in ? p.later : p.earlier) == id) {
            const double a = f.clip->start, z = f.clip->end();
            blocks::crossfade (*s.edit (f.track->id), p.earlier, p.later, in ? a : z - v, in ? a + v : z, bench.length());
            return;
          }
        }
        each (s, ids, [&] (Clip& k) { blocks::setFade (k, in, v <= NONE ? 0 : v); });
      });
    }, {}, {} });
    addAndMakeVisible (*knob);
    for (int i = 0; i < 3; i++) {
      auto& p = shapes[! in][i];
      p = std::make_unique<Press> (juce::String (SHAPES[i].second));
      p->size = 11.5f; p->round = 6;
      p->onClick = [this, in, i, each] { turn ([&] (Song& s, auto& ids) { each (s, ids, [&] (Clip& k) { blocks::setBend (k, in, SHAPES[i].first); }); }); };
      addAndMakeVisible (*p);
    }
  }
  normalize.onClick = [this] { host.desk().end(); bench.normalize(); sync(); };
  plain.onClick = [this] { host.desk().end(); bench.unfade(); sync(); };
  addAndMakeVisible (normalize); addAndMakeVisible (plain);
  sync();
  setSize (24 + LABELS + 230, 218);
}
BlockBox::~BlockBox() { if (host.desk().holding()) host.desk().end(); }
const Clip* BlockBox::first() const { const auto f = host.desk().song().find (id); return f ? f->clip : nullptr; }
/* What is turned in one go is one step for undo, and the player hears of it when that rests. */
void BlockBox::turn (const std::function<void (Song&, const std::vector<std::string>&)>& f) {
  auto& d = host.desk();
  std::vector<std::string> ids;
  for (const auto& k : bench.open()) if (const auto x = d.song().find (k); x && x->clip->sound) ids.push_back (k);
  if (ids.empty() || ! first()) return;
  if (! d.holding()) d.begin();
  d.settle ([&] (Song& s) { f (s, ids); });
  startTimer (350);
  sync();
}
void BlockBox::timerCallback() { stopTimer(); if (host.desk().holding()) host.desk().end(); }
void BlockBox::sync() {
  gain->sync();
  const auto* k = first();
  for (const bool in : { true, false }) {
    fades[! in]->sync();
    const double wide = k ? in ? k->fadeIn : k->fadeOut : 0, bend = k ? in ? k->bendIn : k->bendOut : 0;
    for (int i = 0; i < 3; i++) { auto& p = *shapes[! in][i]; p.setEnabled (wide > 0); p.setToggleState (wide > 0 && std::abs (bend - SHAPES[i].first) < 1e-6, juce::dontSendNotification); }
  }
}
void BlockBox::resized() {
  auto r = getLocalBounds().reduced (12, 10);
  r.removeFromTop (27);
  auto knobs = r.removeFromTop (66);
  const int w = knobs.getWidth() / 3;
  for (auto* k : { gain.get(), fades[0].get(), fades[1].get() }) k->setBounds (knobs.removeFromLeft (w).withSizeKeepingCentre (74, 66));
  r.removeFromTop (8);
  for (auto& line : shapes) { join ({ line[0].get(), line[1].get(), line[2].get() }, r.removeFromTop (25).withTrimmedLeft (LABELS), { 64, 88, 78 }); r.removeFromTop (6); }
  r.removeFromTop (3);
  auto ends = r.removeFromTop (28);
  normalize.setBounds (ends.removeFromLeft ((ends.getWidth() - 6) / 2)); ends.removeFromLeft (6); plain.setBounds (ends);
}
void BlockBox::paint (juce::Graphics& g) {
  g.setColour (theme().ink); g.setFont (font (15, Weight::bold)); g.drawText (title, getLocalBounds().reduced (12, 10).removeFromTop (20), juce::Justification::centredLeft, true);
  g.setFont (font (12));
  for (int i = 0; i < 2; i++) g.drawText (i ? "Fade out" : "Fade in", 12, shapes[i][0]->getY(), LABELS, shapes[i][0]->getHeight(), juce::Justification::centredLeft, false);
}

} // namespace ui
