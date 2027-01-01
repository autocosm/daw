#pragma once
/* Several things side by side, one of which is dragged to another place: it goes along with the mouse, and the others make room for it. As
   DAW.carry in src/controls.js of the Chrome version. */
#include <juce_gui_basics/juce_gui_basics.h>

namespace ui {

class Carry {
public:
  /* `all` from left to right, `which` of them is taken, and where the mouse is in what holds them. */
  void take (const std::vector<juce::Component*>& list, size_t which, int space, int mouse) {
    all.clear();
    for (auto* c : list) all.push_back ({ c, c->getX() });
    from = to = which; gap = space; grip = mouse - list[which]->getX();
    list[which]->toFront (false);
  }
  bool on() const { return ! all.empty(); }
  size_t was() const { return from; }
  size_t at() const { return to; } // where it would go, counted without it
  void move (int mouse) {
    auto* c = all[from].what.getComponent();
    if (! c) return;
    auto* last = all.back().what.getComponent();
    const int end = all.back().x + (last ? last->getWidth() : 0) - c->getWidth();
    const int x = std::clamp (mouse - grip, all[0].x, std::max (all[0].x, end));
    c->setTopLeftPosition (x, c->getY());
    to = from;
    for (size_t i = 0; i < all.size(); i++) if (auto* o = all[i].what.getComponent(); o && i != from) {
      const int middle = all[i].x + o->getWidth() / 2;
      if (i > from && x + c->getWidth() > middle) to++;
      if (i < from && x < middle) to--;
    }
    for (size_t i = 0; i < all.size(); i++) if (auto* o = all[i].what.getComponent(); o && i != from) {
      const int room = c->getWidth() + gap, next = all[i].x + (i > from && i <= to ? -room : i < from && i >= to ? room : 0);
      auto& a = juce::Desktop::getInstance().getAnimator();
      const auto r = o->getBounds().withX (next);
      if (a.getComponentDestination (o) != r) a.animateComponent (o, r, 1, 110, false, 1, 0);
    }
  }
  /* Everything can be put into its place again. */
  void end() { for (auto& x : all) if (x.what) juce::Desktop::getInstance().getAnimator().cancelAnimation (x.what, false); all.clear(); }
private:
  struct Item { juce::Component::SafePointer<juce::Component> what; int x; };
  std::vector<Item> all;
  size_t from = 0, to = 0;
  int gap = 0, grip = 0;
};

} // namespace ui
