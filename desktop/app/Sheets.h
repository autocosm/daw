#pragma once
/* The windows that ask for something. They lie inside of the app's own window and keep everything else waiting. */
#include "Audio.h"
#include "Host.h"

namespace ui {

class Sheet : public juce::Component {
public:
  explicit Sheet (const juce::String& title, int width = 430);
  ~Sheet() override;
  std::function<void()> dismiss; // takes it away, set by whoever shows it
  void resized() override;
  void paint (juce::Graphics&) override;
  bool keyPressed (const juce::KeyPress&) override;
  void mouseDown (const juce::MouseEvent&) override {} // nothing behind it hears of it
  juce::Rectangle<int> box() const { return frame; }
  virtual void appeared() { grabKeyboardFocus(); }

protected:
  /* Text over as many lines as it takes. */
  struct Words : juce::Component {
    juce::String text; bool soft = true;
    void paint (juce::Graphics&) override;
    juce::TextLayout laid (int width) const;
  };
  struct Part { juce::Component* what; int width; }; // 0 for what is left
  void say (const juce::String&);                    // the text under the title
  void row (const juce::String& label, std::vector<Part>, int height = 29, bool top = false);
  void note (const juce::String&);                   // a small text above the buttons
  Press& button (const juce::String&, std::function<void()>, bool main = false, bool left = false);
  void cancel() { if (onCancel) onCancel(); if (dismiss) dismiss(); }
  void done() { if (dismiss) dismiss(); }
  void typed (juce::TextEditor&);                    // Return and Escape mean the same as elsewhere
  void hide (juce::Component& ofRow, bool);          // the row that it is in
  std::function<void()> onCancel;
  juce::TextEditor& field (juce::TextEditor&, const juce::String& name, const juce::String& text);

private:
  struct Row { juce::String label; std::vector<Part> parts; int height; bool top, hidden = false; juce::Rectangle<int> at {}; };
  int arrange (int width, bool place);
  juce::TextLayout heading (int width) const;
  juce::String title;
  int wide;
protected:
  bool careful = false; // Return does nothing
private:
  juce::Rectangle<int> frame;
  Words words, foot;
  std::vector<Row> rows;
  struct End { std::unique_ptr<Press> button; bool main, left; };
  std::vector<End> ends;
};

/* A question with some answers. The first one is what Escape means, and the last one what Return does, unless something would be lost by it. */
class Question : public Sheet {
public:
  Question (const juce::String& title, const juce::String& text, std::vector<std::pair<juce::String, std::function<void()>>> answers, bool careful = false);
};

/* Where the parts of MIDI files should go. */
class PartsSheet : public Sheet {
public:
  PartsSheet (juce::PropertiesFile&, size_t parts, size_t files, std::function<void (bool one, bool chain)>, std::function<void()> none);
private:
  void show();
  bool one, chain;
  const size_t files;
  Press together { "One track" }, apart { "A track for each part" }, atOnce { "Together" }, inTurn { "One after another" };
  juce::Component gaps[2];
};

/* Which of two tracks is the left side of the one that they become. `texts` says what comes of it for each choice. */
class SidesSheet : public Sheet {
public:
  SidesSheet (const juce::StringArray& tracks, const juce::StringArray& texts, int left, std::function<void (int left)>);
private:
  int now;
  OneOf side;
};

class NewSheet : public Sheet {
public:
  NewSheet (juce::PropertiesFile&, std::function<void (daw::edit::Desk::Fresh)>);
  void appeared() override { name.grabKeyboardFocus(); }
private:
  struct List : juce::Component {
    explicit List (NewSheet& s) : sheet (s) {}
    struct Line { std::unique_ptr<Choice> kind; std::unique_ptr<juce::TextEditor> name; std::unique_ptr<Press> close; };
    void add (int kind);
    void number();
    void resized() override;
    void paint (juce::Graphics&) override;
    std::vector<Line> lines;
    NewSheet& sheet;
  };
  void go (juce::PropertiesFile&, const std::function<void (daw::edit::Desk::Fresh)>&);
  void start (bool withTracks);
  void size();
  juce::TextEditor name;
  Press blank { "No tracks" }, starter { "Starter tracks" };
  List list { *this };
  juce::Viewport scroll;
  Press more { "Add a track" };
  juce::Component gap;
  double bpm = 120;
  int sign = 0;
  NumberField tempo;
  juce::Label signName;
  Choice signs;
  bool tracks = true;
};

/* Where a project goes when it is saved for the first time, or as another one. */
class SaveSheet : public Sheet {
public:
  SaveSheet (const juce::String& name, const juce::File& folder, std::function<void (juce::String name, juce::File parent)>);
  void appeared() override { name.grabKeyboardFocus(); }
private:
  void go (const std::function<void (juce::String, juce::File)>&);
  juce::TextEditor name;
  juce::File folder;
  juce::Label place;
  Press other { "Change\u2026"_u };
  std::unique_ptr<juce::FileChooser> chooser;
};

class OptionsSheet : public Sheet {
public:
  OptionsSheet (const daw::edit::Desk&, std::function<void (juce::String)> renamed, std::function<void()> show, std::function<void()> move);
  void appeared() override { name.grabKeyboardFocus(); }
private:
  juce::TextEditor name;
  juce::Label place;
  Press show { "Show in folder" }, move { "" };
};

class OpenSheet : public Sheet, private juce::ListBoxModel {
public:
  struct Demo { juce::String id, name, about, long_; };
  OpenSheet (std::vector<juce::File> projects, const juce::File& home, std::function<void (juce::File)>, std::vector<Demo>, std::function<void (juce::String id)>);
  ~OpenSheet() override;
  void appeared() override { if (list.isVisible()) list.grabKeyboardFocus(); else grabKeyboardFocus(); }
  void demo (const juce::String& id) { const auto f = start; done(); f (id); }
private:
  struct Song;
  int getNumRows() override { return (int) all.size(); }
  void paintListBoxItem (int, juce::Graphics&, int w, int h, bool picked) override;
  void listBoxItemClicked (int, const juce::MouseEvent&) override {}
  void listBoxItemDoubleClicked (int i, const juce::MouseEvent&) override { go (i); }
  void returnKeyPressed (int i) override { go (i); }
  void selectedRowsChanged (int) override { if (opener) opener->setEnabled (list.getSelectedRow() >= 0); }
  juce::String getNameForRow (int i) override { return i >= 0 && i < (int) all.size() ? all[(size_t) i].first.getFileName() : juce::String(); }
  void go (int);
  void look (bool zip, const juce::File& home);
  std::vector<std::pair<juce::File, juce::Time>> all;
  juce::ListBox list;
  std::function<void (juce::File)> open;
  std::function<void (juce::String)> start;
  std::vector<std::unique_ptr<Song>> demos;
  Words heads[2];
  Press* opener = nullptr;
  std::unique_ptr<juce::FileChooser> chooser;
};

/* What this version cannot play of a song that was just opened. */
class MissingSheet : public Sheet {
public:
  MissingSheet (const juce::String& song, const std::vector<std::string>& what, std::function<void()> get); // `get`: gets the recordings of the Sampler, if they are missing
private:
  std::vector<std::unique_ptr<Words>> lines;
};

/* A small box for the size of everything: smaller, back to 100%, larger. */
class SizeBox : public juce::Component {
public:
  SizeBox (std::function<int()> get, std::function<void (int)> set);
  void sync();
  void resized() override { join ({ &less, &usual, &more }, getLocalBounds().reduced (8), { 34, 62, 34 }); }
  static int next (int now, int by); // the steps there are
private:
  std::function<int()> get;
  Press less { "\u2212"_u }, usual { "100%" }, more { "+" };
};

/* Which sound card plays, and how much of a hurry it is in. */
class CardSheet : public Sheet, private juce::Timer {
public:
  CardSheet (Audio&, std::function<void (juce::String)> say);
private:
  void fill();
  void use (std::function<void (juce::AudioDeviceManager::AudioDeviceSetup&)>);
  void timerCallback() override;
  Audio& audio;
  std::function<void (juce::String)> say_;
  Choice type, output, rate, size;
  juce::Array<double> rates;
  juce::Array<int> sizes;
  juce::Label state;
};

/* Edits a time signature, in a small window that points at it. */
class SignEditor : public juce::Component {
public:
  SignEditor (Host&, std::string id, int bar);
  void paint (juce::Graphics&) override;
  void resized() override;
private:
  void set (int beats, int unit);
  void fill();
  daw::edit::Sign now() const;
  const daw::edit::Sign* had() const;
  Host& host;
  std::string id;
  int bar;
  std::vector<std::unique_ptr<Press>> common;
  NumberField beats, from;
  Choice unit;
  Press drop { "Remove this change" };
};

/* The 72 colors of tracks: hues across, lightnesses down. */
class Swatches : public juce::Component {
public:
  Swatches (int now, std::function<void (int)> pick);
  void paint (juce::Graphics&) override;
  void mouseMove (const juce::MouseEvent& e) override { const int i = at (e.getPosition()); if (i != over) { over = i; repaint(); } }
  void mouseExit (const juce::MouseEvent&) override { over = -1; repaint(); }
  void mouseUp (const juce::MouseEvent& e) override { if (const int i = at (e.getPosition()); i >= 0) pick (i); }
private:
  static constexpr int CELL = 22;
  int at (juce::Point<int> p) const { const int x = (p.x - 6) / CELL, y = (p.y - 6) / CELL; return p.x >= 6 && p.y >= 6 && x < HUES && y < ROWS ? y * HUES + x : -1; }
  int now, over = -1;
  std::function<void (int)> pick;
};

/* A folder as somebody would say it: from their own one on. */
juce::String nice (const juce::File&);

} // namespace ui
