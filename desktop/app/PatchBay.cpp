#include "Synths.h"

namespace ui {

using namespace pic;
using namespace daw::edit;
using daw::Json;

Colour cableHue (const std::string& source) {
  static const std::map<std::string, Colour> HUES_ { { "lfo1", Colour (0xff6fd3ff) }, { "lfo2", Colour (0xff74e0a8) }, { "env2", Colour (0xffffa552) }, { "env1", Colour (0xffffd84d) }, { "velocity", Colour (0xffff9a8f) }, { "key", Colour (0xffd9a2ff) }, { "random", Colour (0xffd5d3de) },
    { "oscB", Colour (0xffb8ea6a) }, { "m1", Colour (0xffff7bc5) }, { "m2", Colour (0xff8fa8ff) }, { "m3", Colour (0xff5fe0e0) }, { "m4", Colour (0xfff0c3a0) } };
  const auto it = HUES_.find (source);
  return it == HUES_.end() ? GREY : it->second;
}

namespace {
  constexpr float EDGE = 27; // from the top and the foot to the middle of the sockets
  juce::String shorter (const patch::Socket& s, bool from) {
    static const std::map<std::string, const char*> SHORT { { "env2", "Env 2" }, { "env1", "Vol env" }, { "oscB", "Osc B" }, { "width", "Width" }, { "resonance", "Reso" }, { "pitchB", "Pitch B" }, { "lfo1", "LFO 1 rate" }, { "bright", "Bright" } };
    const auto it = SHORT.find (s.id);
    return it == SHORT.end() || (from && s.id == "lfo1") ? str (s.name) : juce::String (it->second);
  }
}

PatchBay::PatchBay (Voicing& v) : Picture (v, "Patch bay"), sound (v) { deaf = true; sync(); }
juce::Point<float> PatchBay::socket (bool from, const std::string& id) const {
  const auto& all = from ? froms : tos;
  const auto it = std::ranges::find (all, id, &patch::Socket::id);
  if (it == all.end()) return { -1, -1 };
  return { ((float) (it - all.begin()) + .5f) / (float) all.size() * (float) getWidth(), from ? EDGE : (float) getHeight() - EDGE };
}
std::optional<PatchBay::Jack> PatchBay::jackAt (juce::Point<float> p) const {
  const bool from = p.y < EDGE + 15, to = p.y > (float) getHeight() - EDGE - 15;
  const auto& all = from ? froms : tos;
  if ((! from && ! to) || all.empty() || p.x < 0 || p.x >= (float) getWidth()) return {};
  return Jack { from, all[(size_t) (p.x / (float) getWidth() * (float) all.size())].id };
}
void PatchBay::synced() {
  froms = patch::sources (sound.type, sound.params()); tos = patch::targets (sound.type);
  auto next = patch::cables (sound.params());
  std::erase_if (next, [&] (const Cable& c) { return std::ranges::find (froms, c.from, &patch::Socket::id) == froms.end() || std::ranges::find (tos, c.to, &patch::Socket::id) == tos.end(); });
  const auto alike = [] (const Cable& a, const Cable& b) { return a.slot == b.slot && a.from == b.from && a.to == b.to; };
  const bool same = std::ranges::equal (now, next, alike);
  now = std::move (next);
  if (same) return;
  std::vector<Point> all;
  for (size_t i = 0; i < now.size(); i++) {
    const auto& c = now[i];
    const auto name = [] (const auto& list_, const std::string& id) { return str (std::ranges::find (list_, id, &patch::Socket::id)->name); };
    all.push_back ({ "Cable from " + name (froms, c.from) + " to " + name (tos, c.to), cableHue (c.from), Point::Look::dot, {}, c.slot + "Amt",
      [this, i] { if (i >= now.size()) return std::pair (0., 0.); const auto p = middle (now[i]); return std::pair (p.x / std::max (1, getWidth()), p.y / std::max (1, getHeight())); }, [] (double, double) { return Changes(); } });
  }
  points (std::move (all));
}
/* Beads sit at different heights, so that they don't hide each other. */
juce::Point<double> PatchBay::middle (const Cable& c) const {
  const auto a = socket (true, c.from).toDouble(), b = socket (false, c.to).toDouble();
  const auto i = std::ranges::find (now, c.slot, &Cable::slot) - now.begin();
  const double k = .38 + .24 * (double) (i % 4) / 3, q = 1 - k, sag = (b.y - a.y) * .55;
  return { a.x * (q * q * q + 3 * q * q * k) + b.x * (3 * q * k * k + k * k * k), q * q * q * a.y + 3 * q * q * k * (a.y + sag) + 3 * q * k * k * (b.y - sag * .7) + k * k * k * b.y };
}
/* It hangs a little, as a cable does. */
void PatchBay::wire (const Pen& p, juce::Point<float> a, juce::Point<float> b, Colour c, double wide, std::initializer_list<float> dash) const {
  const float sag = std::abs (b.y - a.y) * .55f;
  juce::Path s; s.startNewSubPath (a); s.cubicTo (a.x, a.y + sag, b.x, b.y - sag * .7f, b.x, b.y);
  p.line (c, wide, s, dash);
}
void PatchBay::draw (Pen& p) {
  for (const auto& l : patch::links (sound.type)) if (fx[l.knob] != 0) wire (p, socket (true, l.from), socket (false, l.to), faint (cableHue (l.from), 0x80), 1.3, { 2, 5 });
  for (const auto& c : now) {
    const auto a = socket (true, c.from), b = socket (false, c.to);
    const double strong = std::abs (c.amount);
    wire (p, a, b, Colour (0x99000000), 6.5 + strong * 2); wire (p, a, b, c.amount != 0 ? cableHue (c.from) : faint (cableHue (c.from), 0x70), (picked == c.slot ? 3.4 : 2.2) + strong * 2.2);
  }
  for (const bool from : { true, false }) {
    const auto& all = from ? froms : tos;
    const float wide = (float) getWidth() / (float) all.size();
    for (const auto& s : all) {
      const auto at = socket (from, s.id);
      const bool used = std::ranges::any_of (now, [&] (const Cable& c) { return (from ? c.from : c.to) == s.id; }) || std::ranges::any_of (patch::links (sound.type), [&] (const patch::Link& l) { return (from ? l.from : l.to) == s.id && fx[l.knob] != 0; });
      const auto hue = from ? cableHue (s.id) : used ? WHITE : Colour (0xff8d8a9c);
      const bool near = over && over->from == from && over->id == s.id, free = pulled && pulled->from != from;
      if (near || free) p.dot (near ? WHITE : WHITE.withAlpha (.25f), at.x, at.y, near ? 13.5 : 12.5);
      p.dot (Colour (0x88000000), at.x, at.y, 11); p.dot (hue, at.x, at.y, 9.5); if (! used) p.dot (Colour (0xff0c0b12), at.x, at.y, 6.5);
      p.g.setColour (used ? WHITE : Colour (0xffd5d3de)); p.g.setFont (font (11.5f));
      p.g.drawFittedText (shorter (s, from), juce::Rectangle<float> (at.x - wide / 2, from ? 2.f : (float) getHeight() - 16, wide, 14).toNearestInt(), juce::Justification::centred, 1, .75f);
    }
  }
  if (pulled) {
    const auto a = socket (pulled->from, pulled->id), b = over ? socket (over->from, over->id) : mouse;
    wire (p, pulled->from ? a : b, pulled->from ? b : a, pulled->from ? cableHue (pulled->id) : WHITE, 3, { 7, 5 });
  } else if (now.empty()) p.words ("Drag from a source to what it should move", getWidth() / 2., getHeight() / 2. + 4, GREY, Pen::middle);
  for (const auto& c : now) if (picked == c.slot) { const auto m = middle (c); const bool right = m.x > getWidth() * .85; p.words (str (patch::reading (sound.type, c)), m.x + (right ? -15 : 15), m.y + 4, WHITE, right ? Pen::right : Pen::left); }
}
void PatchBay::mouseMove (const juce::MouseEvent& e) { setMouseCursor (jackAt (e.position) ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor); }
void PatchBay::mouseDown (const juce::MouseEvent& e) { if (e.mods.isPopupMenu()) return; pulled = jackAt (e.position); over.reset(); mouse = e.position; repaint(); }
void PatchBay::mouseDrag (const juce::MouseEvent& e) {
  if (! pulled) return;
  mouse = e.position; over = jackAt (mouse); if (over && over->from == pulled->from) over.reset();
  repaint();
}
void PatchBay::mouseUp (const juce::MouseEvent&) {
  const auto a = std::exchange (pulled, {}), b = std::exchange (over, {});
  repaint();
  if (! a || ! b) return;
  std::string slot;
  sound.edit ([&] (Json& p) { slot = patch::plug (p, a->from ? a->id : b->id, a->from ? b->id : a->id); });
  if (slot.empty()) { fx.host.say ("A sound can have " + juce::String (patch::MOST) + " cables. Remove one first."); return; }
  picked = slot; sync();
}
void PatchBay::chosen (int i) { if (i >= (int) now.size()) return; picked = now[(size_t) i].slot; held = now[(size_t) i].amount; moved = true; repaint(); }
void PatchBay::drag (int i, double, double dy, const juce::ModifierKeys&, const std::string&) {
  if (i >= (int) now.size()) return;
  held = std::clamp (held - dy * getHeight() / 120, -1., 1.);
  const double v = std::abs (held) < .02 ? 0 : std::round (held * 1000) / 1000;
  sound.turn ({ { now[(size_t) i].slot + "Amt", v } }, {});
  sync();
}
bool PatchBay::key (int i, const juce::KeyPress& k) {
  if (i >= (int) now.size()) return false;
  const auto slot = now[(size_t) i].slot;
  if (! k.isKeyCode (juce::KeyPress::deleteKey) && ! k.isKeyCode (juce::KeyPress::backspaceKey)) { juce::MessageManager::callAsync ([me = juce::Component::SafePointer<PatchBay> (this)] { if (me) me->sync(); }); return false; }
  juce::MessageManager::callAsync ([me = juce::Component::SafePointer<PatchBay> (this), slot] { if (me) me->sound.edit ([&] (Json& p) { patch::unplug (p, slot); }); }); // the bead that has the keyboard goes as well
  return true;
}

} // namespace ui
