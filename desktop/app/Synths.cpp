#include "Synths.h"

namespace ui {

using namespace daw::edit;
using daw::Json;

namespace {
  constexpr int LINE = 24, TOOL = 24, GAP = 14; // the title of a block, what stands beside it, and between two of them
  const juce::String MINUS = "−"_u;
  juce::StringArray namesOf (const std::vector<patch::Socket>& all) { juce::StringArray out; for (const auto& s : all) out.add (str (s.name)); return out; }
  int placeOf (const std::vector<patch::Socket>& all, const std::string& id) { const auto it = std::ranges::find (all, id, &patch::Socket::id); return it == all.end() ? -1 : (int) (it - all.begin()); }
  std::string textOf (Voicing& fx, const std::string& id) { const auto v = fx.get (id); return v.is_string() ? v.get<std::string>() : std::string(); }
  /* One of the settings that are a list, as buttons. */
  std::unique_ptr<OneOf> listFor (Voicing& fx, const std::string& id, const juce::String& label, int most = 300) {
    const auto options = optionsIn (fx.type, id);
    juce::StringArray names; for (const auto& o : options) names.add (str (o.label));
    auto c = std::make_unique<OneOf> (label, names, [&fx, id, options] { const auto it = std::ranges::find (options, fx.get (id), &Option::value); return it == options.end() ? -1 : (int) (it - options.begin()); },
      [&fx, id, options] (int i) { if (i >= 0 && i < (int) options.size()) fx.turn ({ { id, options[(size_t) i].value } }, id); }, most);
    c->setTitle (str (fx.dial (id).label));
    return c;
  }
  /* A list that does something, and then says again what it is for. */
  std::unique_ptr<Choice> doer (const juce::String& words, const juce::String& name, const juce::StringArray& options, std::function<void (int)> act) {
    auto c = std::make_unique<Choice> (name, options, [] (int) {});
    auto* raw = c.get();
    c->setTextWhenNothingSelected (words);
    c->onChange = [raw, act = std::move (act)] { const int i = raw->getSelectedItemIndex(); raw->setSelectedItemIndex (-1, juce::dontSendNotification); if (i >= 0) act (i); };
    return c;
  }
}

// ---------- a title, what stands beside it, and a picture or a list under it
struct SynthView::Block {
  juce::String title;
  float share = 1;
  std::unique_ptr<juce::Component> body;
  std::vector<std::pair<std::unique_ptr<juce::Component>, int>> tools;
  std::vector<std::function<void()>> syncs {};
  juce::Rectangle<int> at {};
  /* How many lines the tools need. */
  int lines (int wide) const {
    int all = (int) textWidth (font (13, Weight::bold), title) + 12, rows = 1;
    for (const auto& t : tools) { if (all > 0 && all + t.second > wide) { rows++; all = 0; } all += t.second + 8; }
    return rows;
  }
  void place (juce::Rectangle<int> r, int rows) {
    at = r;
    auto head = r.removeFromTop (rows * (TOOL + 3)).withTrimmedTop (2);
    const int name = (int) textWidth (font (13, Weight::bold), title) + 12;
    size_t i = 0;
    for (int row = 0; row < rows; row++) { // each line ends at the right
      const auto line = head.withHeight (TOOL).translated (0, row * (TOOL + 3));
      int all = row ? 0 : name; const size_t first = i;
      while (i < tools.size() && (i == first && row > 0 ? true : all + tools[i].second <= line.getWidth())) { all += tools[i].second + 8; i++; if (all > line.getWidth() + 8) break; }
      int x = line.getRight();
      for (size_t k = i; k-- > first; ) { const int w = std::min (tools[k].second, line.getWidth()); x -= w; tools[k].first->setBounds (x, line.getY(), w, TOOL); x -= 8; }
    }
    body->setBounds (r);
  }
};

// ---------- the cables as a list, for exact choices
struct SynthView::List : juce::Component {
  struct Row { std::string slot; Colour hue; std::unique_ptr<Choice> from, to; std::unique_ptr<Slide> slide; std::unique_ptr<Press> drop; juce::String reads; int y = 0; };
  struct Page : juce::Component {
    explicit Page (List& l) : list (l) {}
    void paint (juce::Graphics& g) override {
      const auto c = findColour (on, true);
      g.setFont (font (12));
      for (const auto& r : list.rows) {
        g.setColour (c); g.fillEllipse (0, (float) r.y + 7, 11, 11); g.setColour (r.hue); g.fillEllipse (1.5f, (float) r.y + 8.5f, 8, 8);
        g.setColour (c); g.drawText (r.reads, getWidth() - 78, r.y, 52, 25, juce::Justification::centredRight, false);
      }
      g.setColour (c);
      int y = (int) list.rows.size() * 28;
      if (list.rows.empty()) { g.drawText ("No cables yet.", 0, 0, getWidth(), 18, juce::Justification::centredLeft); y = 22; }
      for (int i = 0; i < list.own.size(); i++) g.drawFittedText (list.own[i], 0, y + i * 17, getWidth(), 17, juce::Justification::centredLeft, 1, .8f);
    }
    List& list;
  };
  List (Host& h, Voicing& f) : host (h), fx (f) {
    view.setScrollBarsShown (true, false); view.setViewedComponent (&page, false); addAndMakeVisible (view);
    const auto froms = patch::sources (fx.type, fx.params()); const auto& tos = patch::targets (fx.type);
    for (const auto& c : patch::cables (fx.params())) {
      Row r; r.slot = c.slot; r.hue = cableHue (c.from);
      r.from = std::make_unique<Choice> ("From", namesOf (froms), [this, froms, k = c.slot + "From"] (int i) { if (i >= 0) fx.turn ({ { k, froms[(size_t) i].id } }, {}); });
      r.to = std::make_unique<Choice> ("To", namesOf (tos), [this, &tos, k = c.slot + "To"] (int i) { if (i >= 0) fx.turn ({ { k, tos[(size_t) i].id } }, {}); });
      r.from->setSelectedItemIndex (placeOf (froms, c.from), juce::dontSendNotification); r.to->setSelectedItemIndex (placeOf (tos, c.to), juce::dontSendNotification);
      r.slide = std::make_unique<Slide> ("Amount", -1, 1, [this, k = c.slot + "Amt"] { return fx[k]; }, [this, k = c.slot + "Amt"] (double v) { fx.turn ({ { k, std::abs (v) < .03 ? 0 : v } }, {}); }, [] {});
      r.slide->middle = true;
      r.drop = std::make_unique<Press> (Icon::close, "Remove this cable"); r.drop->framed = false; r.drop->iconSize = 13;
      r.drop->onClick = [this, slot = c.slot] { fx.edit ([&] (Json& p) { patch::unplug (p, slot); }); };
      for (juce::Component* x : std::initializer_list<juce::Component*> { r.from.get(), r.to.get(), r.slide.get(), r.drop.get() }) page.addAndMakeVisible (*x);
      rows.push_back (std::move (r));
    }
    sync();
  }
  void sync() {
    for (auto& r : rows) { r.slide->sync(); for (const auto& c : patch::cables (fx.params())) if (c.slot == r.slot) r.reads = str (patch::reading (fx.type, c)); }
    own.clear();
    const auto froms = patch::sources (fx.type, fx.params());
    for (const auto& l : patch::links (fx.type)) if (fx[l.knob] != 0) own.add (str (froms[(size_t) std::max (0, placeOf (froms, l.from))].name) + " to " + str (patch::targets (fx.type)[(size_t) std::max (0, placeOf (patch::targets (fx.type), l.to))].name).toLowerCase() + ": " + fx.say (l.knob));
    if (! own.isEmpty()) own.insert (0, "Dotted lines are set with knobs:");
    resized(); page.repaint();
  }
  void resized() override {
    view.setBounds (getLocalBounds());
    const int high = std::max (20, (int) rows.size() * 28 + (rows.empty() ? 22 : 0) + own.size() * 17);
    const int w = getWidth() - (high > getHeight() ? 12 : 0);
    page.setSize (std::max (60, w), high);
    int y = 0;
    for (auto& r : rows) {
      r.y = y;
      const int room = w - 15 - 78 - 12, each = std::max (20, room * 36 / 100);
      r.from->setBounds (15, y + 1, each, 23); r.to->setBounds (15 + each + 4, y + 1, each, 23);
      r.slide->setBounds (15 + each * 2 + 8, y + 3, std::max (10, room - each * 2), 19);
      r.drop->setBounds (w - 23, y + 1, 23, 23);
      y += 28;
    }
  }
  Host& host; Voicing& fx;
  std::vector<Row> rows;
  juce::StringArray own;
  juce::Viewport view;
  Page page { *this };
};

// ---------- a step sequencer or a macro knob
struct SynthView::Card : juce::Component {
  Card (Host& h, Voicing& f, const patch::Module& x) : host (h), fx (f), me (x) {
    const auto& m = me.id;
    const auto add = [this] (juce::Component& c) { addAndMakeVisible (c); };
    setTitle (str (me.name));
    drop = std::make_unique<Press> (Icon::close, "Remove " + str (me.name)); drop->framed = false; drop->iconSize = 13;
    drop->onClick = [this] { host.sure ("Are you sure you want to delete " + str (me.name) + "?", me.steps ? "Its pattern and its cables go too." : "Its cables go too.", "Delete", [&f = fx, id = me.id, alive = juce::Component::SafePointer<Card> (this)] { if (alive) f.edit ([&] (Json& p) { patch::remove (p, id); }); }); };
    add (*drop);
    /* What it moves: its first cable, set right here. More can be plugged in on the patch bay. */
    juce::StringArray names { "nothing yet" }; for (const auto& s : patch::targets (fx.type)) names.add (str (s.name));
    feeds = std::make_unique<Choice> (str (me.name) + " moves", names, [this] (int i) { send (i); }); add (*feeds);
    strength = std::make_unique<Slide> ("Amount of " + str (me.name), -1, 1, [this] { const auto c = mine(); return c.empty() ? 0 : c[0].amount; }, [this] (double v) { if (const auto c = mine(); ! c.empty()) fx.turn ({ { c[0].slot + "Amt", std::abs (v) < .03 ? 0 : v } }, {}); }, [] {});
    strength->middle = true; add (*strength);
    if (! me.steps) {
      auto d = fx.dial (m + "Value"); d.label = me.name; d.unit = "%"; d.bipolar = true;
      knob = std::make_unique<Knob> (d, Handle { [this] { return fx[me.id + "Value"]; }, [this] (double v) { fx.turn ({ { me.id + "Value", v } }, {}); }, {}, {} });
      knob->dial = 46; add (*knob); sync(); return;
    }
    plot = stepsPicture (fx, me); add (*plot);
    juce::StringArray lengths; for (const auto& n : fx.dial (m + "Note").names) lengths.add (str (n));
    note = std::make_unique<Choice> (str (me.name) + ", length of a step", lengths, [this] (int i) { if (i >= 0) fx.turn ({ { me.id + "Note", i } }, {}); }); add (*note);
    less = std::make_unique<Press> (MINUS); less->name ("One step less"); less->onClick = [this] { longer (-1); }; add (*less);
    more = std::make_unique<Press> ("+"); more->name ("One step more"); more->onClick = [this] { longer (1); }; add (*more);
    juce::StringArray patterns; for (const auto& n : patch::fills()) patterns.add (str (n));
    fill = doer ("Fill in", str (me.name) + ", fill in a pattern", patterns, [this] (int i) {
      auto v = patch::fill (patch::fills()[(size_t) i], (int) levels().size(), juce::Random::getSystemRandom());
      if (textOf (fx, me.id + "Snap") == "notes") for (auto& x_ : v) x_ = std::round (x_ * patch::OCTAVES) / patch::OCTAVES;
      fx.turn ({ { me.id + "Steps", patch::text (v) } }, {});
    }); add (*fill);
    for (const char* k : { "Shape", "Snap", "Run" }) { ways.push_back (listFor (fx, m + k, {})); add (*ways.back()); }
    sync();
  }
  std::vector<double> levels() const { return patch::levels (textOf (fx, me.id + "Steps")); }
  std::vector<patch::Cable> mine() const { auto all = patch::cables (fx.params()); std::erase_if (all, [&] (const auto& c) { return c.from != me.id; }); return all; }
  void send (int i) {
    const auto had = mine();
    bool full = false;
    fx.edit ([&] (Json& p) {
      if (i <= 0) { if (! had.empty()) patch::unplug (p, had[0].slot); return; }
      const auto& to = patch::targets (fx.type)[(size_t) i - 1].id;
      if (! had.empty()) p[had[0].slot + "To"] = to; else full = patch::plug (p, me.id, to, 1).empty();
    });
    if (full) { host.say ("A sound can have " + juce::String (patch::MOST) + " cables. Remove one first."); sync(); }
  }
  void longer (int by) {
    auto v = levels(); const auto had = v;
    const auto n = (size_t) std::clamp ((int) v.size() + by, 1, patch::LONGEST);
    while (v.size() < n) v.push_back (had.empty() ? 0 : had[v.size() % had.size()]);
    v.resize (n); fx.turn ({ { me.id + "Steps", patch::text (v) } }, {});
  }
  void sync() {
    const auto all = mine();
    feeds->setSelectedItemIndex (all.empty() ? 0 : placeOf (patch::targets (fx.type), all[0].to) + 1, juce::dontSendNotification);
    strength->setEnabled (! all.empty()); strength->setAlpha (all.empty() ? .5f : 1.f); strength->sync();
    reads = all.empty() ? juce::String() : str (patch::reading (fx.type, all[0]));
    others = all.size() > 1 ? "and " + juce::String (all.size() - 1) + " more" : juce::String();
    if (knob) knob->sync();
    if (plot) { plot->sync(); note->setSelectedItemIndex ((int) fx[me.id + "Note"], juce::dontSendNotification); for (auto& w : ways) w->sync(); count = juce::String (levels().size()) + " steps"; }
    repaint();
  }
  /* How high it is for a width and a room, and where everything stands. */
  int arrange (int w, int room) {
    drop->setBounds (w - 24, 3, 22, 22);
    const auto line = [&] (int x, int y, int right) { // what it moves
      words = { x, y, 40, 24 }; feeds->setBounds (x + 40, y, 104, 24);
      int at = x + 150; if (others.isNotEmpty()) { rest = { at, y, 66, 24 }; at += 70; }
      said = { right - 54, y, 54, 24 }; strength->setBounds (at, y + 2, std::max (20, right - 58 - at), 20);
    };
    if (knob) { knob->setBounds (0, 28, 72, 82); line (82, 54, std::min (w, 420)); return 112; }
    int x = (int) textWidth (font (13, Weight::bold), str (me.name)) + 12;
    note->setBounds (x, 3, 74, 23); x += 82; less->setBounds (x, 3, 24, 23); counts = { x + 24, 3, 60, 23 }; more->setBounds (x + 84, 3, 24, 23); x += 116; fill->setBounds (x, 3, 76, 23);
    int y = 0, at = 0, rows = 1, all = 0; // the buttons under the picture, and beside them what it moves, if that fits in
    for (const auto& c : ways) { if (all > 0 && all + c->wide() > w) { rows++; all = 0; } all += c->wide() + 10; }
    const bool beside = all + 270 <= w; if (! beside) rows++;
    const int high = std::max (92, room - 30 - rows * 30);
    plot->setBounds (0, 30, w, high); y = 30 + high + 5;
    for (auto& c : ways) { if (at > 0 && at + c->wide() > w) { at = 0; y += 30; } c->setBounds (at, y, c->wide(), OneOf::TALL); at += c->wide() + 10; }
    if (beside) line (at + 6, y + 1, w); else { y += 30; line (0, y, w); }
    return y + 27;
  }
  void paint (juce::Graphics& g) override {
    g.setColour (findColour (on, true)); g.fillRect (0, 0, getWidth(), 2);
    g.setFont (font (13, Weight::bold)); g.drawText (str (me.name), 0, 3, 120, 23, juce::Justification::centredLeft, false);
    g.setFont (font (12)); if (plot) g.drawText (count, counts, juce::Justification::centred, false);
    g.drawText ("Moves", words, juce::Justification::centredLeft, false); g.drawText (others, rest, juce::Justification::centredLeft, false); g.drawText (reads, said, juce::Justification::centredRight, false);
  }
  Host& host; Voicing& fx;
  const patch::Module me;
  std::unique_ptr<Press> drop, less, more;
  std::unique_ptr<Choice> feeds, note, fill;
  std::unique_ptr<Slide> strength;
  std::unique_ptr<Knob> knob;
  std::unique_ptr<Picture> plot;
  std::vector<std::unique_ptr<OneOf>> ways;
  juce::String reads, others, count;
  juce::Rectangle<int> words {}, rest {}, said {}, counts {};
};

/* A button that adds a module. Where there is none yet it also says what it is. */
struct SynthView::Offer : juce::Button {
  Offer (const juce::String& name, const juce::String& about_) : juce::Button (name), about (about_) { setTitle (name); setMouseClickGrabsKeyboardFocus (false); }
  void paintButton (juce::Graphics& g, bool over, bool down) override {
    const auto c = findColour (on, true);
    const auto r = getLocalBounds().toFloat().reduced (.75f);
    if (over || down) { g.setColour (c.withAlpha (down ? .2f : .1f)); g.fillRoundedRectangle (r, 7); }
    g.setColour (c); g.drawRoundedRectangle (r, 7, hasKeyboardFocus (false) ? 2.5f : 1.5f);
    if (! large) { g.setFont (font (12.5f)); g.drawText (getName(), getLocalBounds().reduced (10, 0), juce::Justification::centredLeft, true); return; }
    auto in = getLocalBounds().reduced (13, 10);
    g.setFont (font (13, Weight::bold)); g.drawText (getName(), in.removeFromTop (19), juce::Justification::centredLeft, true);
    g.setFont (font (12.5f)); g.drawFittedText (about, in, juce::Justification::topLeft, 4, 1.f);
  }
  const juce::String about;
  bool large = false;
};

// ---------- the whole
SynthView::SynthView (Host& h, const Track& t) : host (h), fx (h, t) {}
SynthView::~SynthView() = default;

SynthView::Block& SynthView::block (const juce::String& title, float share, std::unique_ptr<juce::Component> body) {
  auto b = std::make_unique<Block> ();
  b->title = title; b->share = share; b->body = std::move (body);
  addAndMakeVisible (*b->body);
  blocks.push_back (std::move (b));
  return *blocks.back();
}
void SynthView::build() {
  blocks.clear(); cards.clear(); offers.clear(); list = nullptr;
  const auto tool = [this] (Block& b, std::unique_ptr<juce::Component> c, int wide, std::function<void()> sync_) { addAndMakeVisible (*c); b.tools.emplace_back (std::move (c), wide); if (sync_) b.syncs.push_back (std::move (sync_)); };
  const auto buttons = [&] (Block& b, std::unique_ptr<OneOf> c) { auto* raw = c.get(); const int w = c->wide(); tool (b, std::move (c), w, [raw] { raw->sync(); }); };
  const auto list_ = [&] (Block& b, const std::string& id, int wide) {
    const auto options = optionsIn (fx.type, id);
    juce::StringArray names; for (const auto& o : options) names.add (str (o.label));
    auto c = std::make_unique<Choice> (str (fx.dial (id).label), names, [this, id, options] (int i) { if (i >= 0) fx.turn ({ { id, options[(size_t) i].value } }, {}); });
    auto* raw = c.get();
    tool (b, std::move (c), wide, [this, raw, id, options] { const auto it = std::ranges::find (options, fx.get (id), &Option::value); raw->setSelectedItemIndex (it == options.end() ? -1 : (int) (it - options.begin()), juce::dontSendNotification); });
  };
  const auto volume = [&] (const char* name, float share, Colour hue) { block (name, share, envelopePicture (fx, name, { "attack", "decay", "sustain", "release" }, hue)); };
  if (look == Look::graph && fx.type == "strings") {
    auto& b = block ("String", 4.6f, stringPicture (fx)); list_ (b, "exciter", 92); buttons (b, listFor (fx, "listen", "Heard at"));
    block ("Harmonics", 3, ringPicture (fx));
    list_ (block ("Body", 2.3f, bodyPicture (fx)), "body", 112);
    list_ (block ("Instrument", 1.7f, std::make_unique<OwnKnobs> (fx)), "kind", 82);
  } else if (look == Look::graph && fx.type == "sampler") {
    block ("Instrument", 1.5f, std::make_unique<Kits> (fx));
    block ("Keys and layers", 3.9f, mapPicture (fx));
    block ("A note", 3.4f, notePicture (fx));
    volume ("Volume envelope", 2.4f, Colour (0xffffa552));
  } else if (look == Look::graph) {
    if (fx.type == "synth") {
      auto& b = block ("Waves and filter", 5, filterPicture (fx));
      for (const std::string k : { "A", "B" }) { // the second one is off until it has a level
        const auto id = "osc" + k + "Shape", level = "osc" + k + "Level";
        const auto options = optionsIn (fx.type, id);
        juce::StringArray names { str (k) + ": Off" }; for (const auto& o : options) names.add (str (k + ": " + o.label));
        auto c = std::make_unique<Choice> ("Shape of oscillator " + str (k), names, [this, id, level, options] (int i) {
          if (i < 0) return;
          if (i == 0) { fx.turn ({ { level, 0 } }, {}); return; }
          Subject::Changes now { { id, options[(size_t) i - 1].value } }; if (fx[level] == 0) now.emplace_back (level, .6);
          fx.turn (now, {});
        });
        auto* raw = c.get();
        tool (b, std::move (c), 96, [this, raw, id, level, options] { const auto it = std::ranges::find (options, fx.get (id), &Option::value); raw->setSelectedItemIndex (fx[level] > 0 ? (int) (it - options.begin()) + 1 : 0, juce::dontSendNotification); });
      }
      buttons (b, listFor (fx, "filterType", {})); buttons (b, listFor (fx, "slope", {}));
    } else {
      auto& b = block ("Harmonics", 6, harmonicPicture (fx, tone));
      buttons (b, std::make_unique<OneOf> (juce::String(), juce::StringArray { "Tone A", "Tone B" }, [this] { return tone == 'B' ? 1 : 0; }, [this] (int i) { tone = i ? 'B' : 'A'; for (auto& x : blocks) { if (auto* p = dynamic_cast<Picture*> (x->body.get())) p->sync(); for (const auto& f : x->syncs) f(); } }));
      juce::StringArray names; for (const auto& [n, _] : patch::tones()) names.add (str (n));
      tool (b, doer ("Start from", "Start this tone from", names, [this] (int i) { fx.turn ({ { tone == 'B' ? "toneB" : "toneA", patch::tone (patch::tones()[(size_t) i].second) } }, {}); }), 96, {});
    }
    block ("Envelope 2", 2.6f, envelopePicture (fx, "Envelope 2", { "fAttack", "fDecay", "fSustain", "fRelease" }, Colour (0xffffa552)));
    volume ("Volume envelope", 2.6f, Colour (0xffffd84d));
  } else if (look == Look::routing) {
    block ("Patch bay", 5, std::make_unique<PatchBay> (fx));
    auto l = std::make_unique<List> (host, fx); list = l.get();
    block ("Cables", 2.5f, std::move (l));
  } else if (look == Look::modules) {
    for (const auto& m : patch::modules (fx.params())) { cards.push_back (std::make_unique<Card> (host, fx, m)); addAndMakeVisible (*cards.back()); }
    if (patch::room (fx.params())) for (const auto& [name, about, kind] : { std::tuple ("Add a step sequencer", "Up to 32 levels in time with the song. Send them to pitch, volume, or anything else that a cable reaches.", patch::Kind::steps),
        std::tuple ("Add a melody sequencer", "The same, in semitones and sent to pitch: a held note plays a pattern.", patch::Kind::melody), std::tuple ("Add a macro knob", "One knob that moves several settings together.", patch::Kind::knob) }) {
      auto o = std::make_unique<Offer> (name, about); o->large = cards.empty();
      o->onClick = [this, kind] { fx.edit ([&] (Json& p) { patch::add (p, kind); }); };
      addAndMakeVisible (*o); offers.push_back (std::move (o));
    }
  }
}
void SynthView::sync (Look l) {
  fx.refresh();
  /* What its parts are made of. Everything else in them only moves. */
  Json what { (int) l };
  if (l == Look::routing) for (const auto& c : patch::cables (fx.params())) what.push_back ({ c.slot, c.from, c.to });
  if (l == Look::routing || l == Look::modules) for (const auto& m : patch::modules (fx.params())) what.push_back ({ m.id, m.steps });
  if (const auto now = what.dump(); now != said) { said = now; look = l; build(); }
  for (auto& b : blocks) { if (auto* p = dynamic_cast<Picture*> (b->body.get())) p->sync(); for (const auto& f : b->syncs) f(); }
  if (auto* k = own()) k->sync();
  if (auto* k = kits()) k->sync();
  if (list) list->sync();
  for (auto& c : cards) c->sync();
}
void SynthView::follow() {
  for (auto& b : blocks) if (auto* p = dynamic_cast<Picture*> (b->body.get())) p->follow();
  for (auto& c : cards) if (c->plot) c->plot->follow();
  if (auto* k = own()) k->sync();
  if (auto* k = kits()) k->follow();
}
int SynthView::arrange (int width, int room) {
  int high = 0;
  if (! blocks.empty()) {
    high = std::max (174, room);
    float all = 0; for (const auto& b : blocks) all += b->share;
    const int wide = width - GAP * ((int) blocks.size() - 1);
    int x = 0, rows = 1;
    for (const auto& b : blocks) rows = std::max (rows, b->lines ((int) ((float) wide * b->share / all)));
    for (size_t i = 0; i < blocks.size(); i++) { auto& b = *blocks[i]; const int w = i + 1 == blocks.size() ? width - x : (int) ((float) wide * b.share / all); b.place ({ x, 0, w, high }, b.lines (w)); x += w + GAP; }
    juce::ignoreUnused (rows);
  } else if (cards.empty()) {
    const int n = std::max (1, (int) offers.size()), each = (width - 8 * (n - 1)) / n;
    for (size_t i = 0; i < offers.size(); i++) offers[i]->setBounds ((int) i * (each + 8), 4, each, 92);
    high = 100;
  } else {
    const int cells = (int) cards.size() + (offers.empty() ? 0 : 1), across = std::clamp ((width + GAP) / (400 + GAP), 1, std::max (1, cells)), each = (width - GAP * (across - 1)) / across;
    int y = 0, row = 0;
    for (int i = 0; i < cells; i++) {
      const int x = i % across * (each + GAP);
      if (i && i % across == 0) { y += row + 8; row = 0; }
      if (i < (int) cards.size()) { const int h = cards[(size_t) i]->arrange (each, room - 4); cards[(size_t) i]->setBounds (x, y, each, h); row = std::max (row, h); }
      else { for (size_t k = 0; k < offers.size(); k++) offers[k]->setBounds (x, y + 4 + (int) k * 33, std::min (each, 220), 28); row = std::max (row, 4 + (int) offers.size() * 33); }
    }
    high = y + row;
  }
  setSize (width, high); repaint();
  return high;
}
void SynthView::paint (juce::Graphics& g) {
  g.setColour (findColour (on, true)); g.setFont (font (13, Weight::bold));
  for (const auto& b : blocks) { g.fillRect (b->at.withHeight (2)); g.drawText (b->title, b->at.withTrimmedTop (3).withHeight (LINE - 2), juce::Justification::centredLeft, true); }
}
Picture* SynthView::find (const juce::String& name) const {
  for (const auto& b : blocks) if (auto* p = dynamic_cast<Picture*> (b->body.get()); p && p->getTitle() == name) return p;
  for (const auto& c : cards) if (c->plot && c->plot->getTitle() == name) return c->plot.get();
  return nullptr;
}
OwnKnobs* SynthView::own() const { for (const auto& b : blocks) if (auto* p = dynamic_cast<OwnKnobs*> (b->body.get())) return p; return nullptr; }
Kits* SynthView::kits() const { for (const auto& b : blocks) if (auto* p = dynamic_cast<Kits*> (b->body.get())) return p; return nullptr; }
PatchBay* SynthView::bay() const { return dynamic_cast<PatchBay*> (find ("Patch bay")); }

} // namespace ui
