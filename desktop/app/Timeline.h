#pragma once
/* A timeline with many made-up tracks, to find out how fast this computer draws one. Nothing in it can be heard. */
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_opengl/juce_opengl.h>

class Timeline : public juce::Component {
public:
  Timeline();
  ~Timeline() override;

  void setTracks (int);
  int tracks() const { return (int) rows.size(); }
  /* Draws with the graphics card instead of the processor. */
  void useCard (bool);

  struct Speed { double frames = 0, screen = 0, drawing = 0, slowest = 0, wait = 0; }; // a second, of the screen; milliseconds to draw one, the slowest of a hundred, the longest between two
  /* Scrolls and zooms by itself for a while. */
  void run (double seconds, std::function<void (Speed)>);
  bool running() const { return until > 0; }

  void paint (juce::Graphics&) override;
  void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
  void mouseMagnify (const juce::MouseEvent&, float) override;

private:
  struct Block { double start, length; int wave; };
  struct Row { juce::String name; juce::Colour colour; std::vector<Block> blocks; };
  static constexpr double LENGTH = 240; // seconds
  static constexpr int HEAD = 200, RULER = 22, HEIGHT = 56, POINTS = 1 << 14;

  void frame (double now);
  void paintBlock (juce::Graphics&, const Block&, juce::Rectangle<float>, juce::Colour) const;
  void limit();

  std::vector<Row> rows;
  std::vector<std::vector<float>> waves; // the peaks of made-up sounds
  double left = 0, top = 0, scale = 40; // seconds, pixels, and pixels in a second
  std::unique_ptr<juce::OpenGLContext> card;
  juce::VBlankAttachment screen;

  double from = 0, until = 0, last = 0;
  std::function<void (Speed)> done;
  juce::CriticalSection lock; // with the graphics card, drawing happens on another thread
  std::vector<double> took, waits;
};
