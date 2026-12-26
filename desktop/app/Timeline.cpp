#include "Timeline.h"
#include "Look.h"

#include <cmath>
#include <numbers>
#include <numeric>

Timeline::Timeline() : screen (this, [this] (double now) { frame (now); }) {
  setOpaque (true);
  juce::Random random (11);
  for (int n = 0; n < 12; n++) {
    std::vector<float> w ((size_t) POINTS);
    float loud = 0;
    const int beat = 180 + random.nextInt (400);
    for (int i = 0; i < POINTS; i++) { loud = i % beat == 0 ? .4f + .6f * random.nextFloat() : loud * (1 - .3f / (float) (20 + n * 12)); w[(size_t) i] = loud * (.55f + .45f * random.nextFloat()); }
    waves.push_back (std::move (w));
  }
  setTracks (100);
}
Timeline::~Timeline() { if (card) card->detach(); }

void Timeline::setTracks (int count) {
  const juce::ScopedLock sl (lock);
  juce::Random random (5);
  rows.clear();
  for (int i = 0; i < count; i++) {
    Row r { "Track " + juce::String (i + 1), look::paint (i), {} };
    for (double at = random.nextDouble() * 4; at < LENGTH; ) {
      const double length = std::min (LENGTH - at, 1 + random.nextInt (12) * .5 * (1 + i % 4));
      r.blocks.push_back ({ at, length, random.nextInt ((int) waves.size()) });
      at += length + (random.nextInt (4) ? 0 : random.nextDouble() * 6);
    }
    rows.push_back (std::move (r));
  }
  limit(); repaint();
}
void Timeline::useCard (bool on) {
  if (on == (card != nullptr)) return;
  if (card) card->detach();
  card = on ? std::make_unique<juce::OpenGLContext>() : nullptr;
  if (card) card->attachTo (*this);
  repaint();
}
void Timeline::limit() {
  scale = juce::jlimit (3.0, 2000.0, scale);
  left = juce::jlimit (0.0, std::max (0.0, LENGTH - (getWidth() - HEAD) / scale), left);
  top = juce::jlimit (0.0, std::max (0.0, (double) rows.size() * HEIGHT - (getHeight() - RULER)), top);
}

void Timeline::run (double seconds, std::function<void (Speed)> fn) {
  const juce::ScopedLock sl (lock);
  took.clear(); waits.clear(); last = 0; done = std::move (fn);
  from = 0; until = seconds;
  repaint();
}
void Timeline::frame (double) {
  if (! running()) return;
  std::function<void (Speed)> finished;
  Speed s;
  {
    const juce::ScopedLock sl (lock);
    const double now = juce::Time::getMillisecondCounterHiRes() / 1000;
    if (from == 0) { from = now; took.clear(); waits.clear(); last = 0; }
    const double t = now - from, part = t / until;
    if (t < until) {
      // along, then in and out, then down
      const auto wave = [] (double x) { return .5 - .5 * std::cos (2 * std::numbers::pi * x); };
      if (part < .4) { scale = 40; left = part / .4 * 150; }
      else if (part < .75) { scale = 40 * std::pow (12.0, 2 * wave ((part - .4) / .35) - .5 * wave ((part - .4) / .35 * 2)); left = 100; }
      else { scale = 60; left = 60 + (part - .75) * 40; top = wave ((part - .75) / .25) * (double) rows.size() * HEIGHT; }
      limit();
    } else {
      auto drawn = took;
      std::ranges::sort (drawn);
      s.frames = (double) took.size() / t;
      s.drawing = drawn.empty() ? 0 : std::accumulate (drawn.begin(), drawn.end(), 0.0) / (double) drawn.size();
      s.slowest = drawn.empty() ? 0 : drawn[(size_t) ((double) (drawn.size() - 1) * .99)];
      s.wait = waits.empty() ? 0 : *std::ranges::max_element (waits);
      if (const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds())) s.screen = d->verticalFrequencyHz.value_or (0);
      until = 0; left = 0; top = 0; scale = 40;
      finished = std::exchange (done, nullptr);
    }
  }
  repaint();
  if (finished) finished (s);
}

void Timeline::paintBlock (juce::Graphics& g, const Block& b, juce::Rectangle<float> r, juce::Colour c) const {
  g.setColour (c); g.fillRoundedRectangle (r, 4);
  const auto seen = r.getIntersection (juce::Rectangle<float> ((float) HEAD, r.getY(), (float) (getWidth() - HEAD), r.getHeight()));
  if (seen.getWidth() < 2) return;
  const auto& w = waves[(size_t) b.wave];
  /* One line for each pixel of the screen, as high as the loudest moment in it. */
  const float mid = r.getCentreY() + 6, half = r.getHeight() / 2 - 9;
  const double each = POINTS / 12.0 / scale; // points of the wave in one pixel, which hold twelve seconds
  juce::RectangleList<float> lines;
  lines.ensureStorageAllocated ((int) seen.getWidth() + 1);
  for (float x = std::floor (seen.getX()); x < seen.getRight(); x += 1) {
    const double at = (double) (x - r.getX()) * each;
    float high = 0;
    for (int i = (int) at, last_ = std::max (i + 1, (int) std::min (at + each, at + 64)); i < last_; i++) if (i >= 0) high = std::max (high, w[(size_t) (i % POINTS)]);
    lines.addWithoutMerging ({ x, mid - high * half, 1, std::max (1.f, 2 * high * half) });
  }
  g.setColour (look::black.withAlpha (.8f)); g.fillRectList (lines);
  if (seen.getWidth() > 60) { g.setFont (look::font (11)); g.setColour (look::black); g.drawText ("Sound " + juce::String (b.wave + 1), seen.withHeight (15).withTrimmedLeft (5), juce::Justification::centredLeft, false); }
}

void Timeline::paint (juce::Graphics& g) {
  const juce::ScopedLock sl (lock);
  const double begun = juce::Time::getMillisecondCounterHiRes();
  const int w = getWidth(), h = getHeight();
  g.fillAll (juce::Colour (0xff17181d));
  const auto x = [&] (double seconds) { return (float) (HEAD + (seconds - left) * scale); };
  const double end = left + (w - HEAD) / scale;

  // lines for the bars, and their numbers
  double step = .5;
  while (step * scale < 14) step *= 2;
  g.setFont (look::font (11));
  for (double t = std::floor (left / step) * step; t < end; t += step) {
    const bool bar = std::fmod (t + 1e-6, step * 4) < 1e-3;
    g.setColour (bar ? look::line : look::line.withAlpha (.4f)); g.fillRect (x (t), (float) (bar ? 4 : RULER), 1.f, (float) h);
    if (bar) { g.setColour (look::soft); g.drawText (juce::String ((int) (t / 60)) + ":" + juce::String ((int) std::fmod (t, 60)).paddedLeft ('0', 2), juce::Rectangle<float> (x (t) + 4, 2, 60, RULER - 4), juce::Justification::centredLeft, false); }
  }
  {
    const juce::Graphics::ScopedSaveState below (g);
    g.reduceClipRegion (0, RULER, w, h - RULER);
    for (int i = (int) (top / HEIGHT); i < (int) rows.size(); i++) {
      const auto& row = rows[(size_t) i];
      const float y = (float) (RULER + i * HEIGHT - top);
      if (y > (float) h) break;
      for (const auto& b : row.blocks) if (b.start < end && b.start + b.length > left) paintBlock (g, b, { x (b.start) + .5f, y + 1, std::max (2.f, (float) (b.length * scale) - 1), (float) HEIGHT - 3 }, row.colour);
      g.setColour (look::line); g.fillRect (0.f, y + (float) HEIGHT - 1, (float) w, 1.f);
      g.setColour (look::ground); g.fillRect (0.f, y, (float) HEAD, (float) HEIGHT - 1);
      g.setColour (row.colour); g.fillRect (0.f, y, 8.f, (float) HEIGHT - 1);
      g.setColour (look::ink); g.setFont (look::font (13)); g.drawText (row.name, juce::Rectangle<float> (18, y + 6, 100, 18), juce::Justification::centredLeft, false);
      for (int k = 0; k < 2; k++) { const juce::Rectangle<float> button (18 + (float) k * 28, y + 28, 24, 20); g.setColour (look::line); g.drawRoundedRectangle (button, 5, 1.2f); g.setColour (look::ink); g.setFont (look::font (11)); g.drawText (k ? "S" : "M", button, juce::Justification::centred, false); }
      g.setColour (look::ink); g.drawEllipse (130, y + 14, 26, 26, 3); g.drawLine (143, y + 27, 143 + 9 * (float) std::sin (i), y + 27 - 9 * std::abs ((float) std::cos (i)), 2.5f);
      g.setColour (juce::Colour (0xff7fd88a)); g.fillRect (180.f, y + 8 + (float) (i * 7 % 20), 6.f, 40.f - (float) (i * 7 % 20));
    }
  }
  g.setColour (look::lamp); g.fillRect ((float) (HEAD + (w - HEAD) / 3), 0.f, 2.f, (float) h);

  const double now = juce::Time::getMillisecondCounterHiRes();
  if (running() && from > 0) { took.push_back (now - begun); if (last > 0) waits.push_back (now - last); last = now; }
}
void Timeline::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& m) {
  const juce::ScopedLock sl (lock);
  if (e.mods.isAltDown() || e.mods.isCommandDown()) { const double under = left + (e.x - HEAD) / scale; scale = juce::jlimit (3.0, 2000.0, scale * std::exp (m.deltaY * 2)); left = under - (e.x - HEAD) / scale; }
  else { const float dx = e.mods.isShiftDown() && m.deltaX == 0 ? m.deltaY : m.deltaX, dy = e.mods.isShiftDown() && m.deltaX == 0 ? 0 : m.deltaY; left -= dx * 300 / scale; top -= dy * 300; }
  limit(); repaint();
}
void Timeline::mouseMagnify (const juce::MouseEvent& e, float by) {
  const juce::ScopedLock sl (lock);
  const double under = left + (e.x - HEAD) / scale;
  scale = juce::jlimit (3.0, 2000.0, scale * by); left = under - (e.x - HEAD) / scale;
  limit(); repaint();
}
