/* daw-render: a project as a WAV file, without a window.

     daw-render "My song" song.wav
     daw-render project.zip part.wav --from 30 --to 45.5 --rate 48000 --bits 24 */
#include "../edit/Fetch.h"
#include "../engine/ProjectFile.h"
#include "../engine/Render.h"
#include "../engine/instruments/Dls.h"
#include "../engine/instruments/Recordings.h"

#include <cstdio>
#include <iostream>
#if JUCE_WINDOWS
  #define NOMINMAX
  #include <windows.h>
#endif

namespace {
  const char* const HELP =
    "Renders a Homemade DAW project to a WAV file.\n\n"
    "  daw-render <project> <file.wav> [options]\n\n"
    "<project> is a folder with a project.json, or a zip of one.\n\n"
    "  --rate <hz>      sample rate, 44100 if left out\n"
    "  --bits <n>       16, 24 or 32 (floating point). 24 if left out\n"
    "  --from <s>       start and end in the song, in seconds. Without --to, the last echoes are kept\n"
    "  --to <s>\n"
    "  --buses          one file for each bus that plays into the master, and one for the tracks that do\n"
    "  --threads <n>    how many processor cores to use. All of them if left out\n"
    "  --block <n>      samples at a time. Changes nothing but the speed\n"
    "  --bank <file>    a DLS file with the instruments of the MIDI tracks. On a Mac or Windows its own one if left out,\n"
    "                   elsewhere they play sounds that are made here\n"
    "  --samples <folder>   the recordings of the Sampler. Without them it is silent\n"
    "  --get-recordings     downloads those that the folder after --samples has not got, 47 MB from Open Samples by\n"
    "                       Jeffrey Brice and others. Free to use in music. Needs no project\n"
    "  --info           only says what is in the project\n"
    "  --like-chrome    has the few things that this does better done as in Chrome, for comparing\n";

  int fail (const std::string& why) { std::cerr << why << "\n"; return 1; }

  int recordings (const juce::File& folder) {
    daw::edit::Fetch fetch;
    std::optional<std::string> end;
    fetch.arrived = [] (const auto& k) { std::cout << k.name << " is there.\n"; };
    fetch.over = [&] (const std::string& wrong) { end = wrong; };
    for (fetch.begin (folder); ! end; fetch.tick()) juce::Thread::sleep (20);
    return end->empty() ? 0 : fail (*end);
  }

  int run (const std::vector<std::string>& args) {
    std::vector<std::string> names;
    std::map<std::string, std::string> set;
    for (size_t i = 0; i < args.size(); i++) {
      const auto& a = args[i];
      if (! a.starts_with ("--")) { names.push_back (a); continue; }
      const auto key = a.substr (2);
      const bool alone = key == "buses" || key == "info" || key == "like-chrome" || key == "help" || key == "get-recordings", known = alone || key == "rate" || key == "bits" || key == "from" || key == "to" || key == "threads" || key == "block" || key == "bank" || key == "samples";
      if (! known) return fail ("There is no option " + a + ".\n\n" + HELP);
      if (! alone && i + 1 >= args.size()) return fail (a + " needs a value.");
      set[key] = alone ? "yes" : args[++i];
    }
    if (set.contains ("get-recordings") && set.contains ("samples")) return recordings (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (set["samples"].c_str())));
    if (set.contains ("help") || names.empty()) { std::cout << HELP; return names.empty() && ! set.contains ("help") ? 1 : 0; }
    const auto number = [&] (const char* key, double other) {
      if (! set.contains (key)) return other;
      char* end = nullptr;
      const double v = std::strtod (set[key].c_str(), &end);
      if (*end || ! std::isfinite (v) || v < 0) throw std::runtime_error ("--" + std::string (key) + " needs a number.");
      return v;
    };

    try {
      const auto here = juce::File::getCurrentWorkingDirectory();
      const auto path = [&] (const std::string& s) { return here.getChildFile (juce::String::fromUTF8 (s.c_str())); };
      if (set.contains ("samples")) daw::inst::Recordings::use (std::make_shared<const daw::inst::Recordings> (path (set["samples"])));
      daw::ProjectFile file (path (names[0]));
      const auto& p = file.project;
      int tracks = 0, blocks = 0, buses = 0;
      for (const auto& c : p.channels) { if (c.kind == daw::Channel::Kind::bus) ++buses; else ++tracks; blocks += (int) c.blocks.size() + (int) c.notes.size(); }
      std::cout << p.name << ": " << tracks << (tracks == 1 ? " track, " : " tracks, ") << blocks << (blocks == 1 ? " block, " : " blocks, ") << buses << (buses == 1 ? " bus, " : " buses, ") << juce::String (p.end(), 1) << " seconds\n";
      for (const auto& m : p.missing()) std::cout << "  " << m << "\n";
      if (set.contains ("info")) return 0;
      if (names.size() != 2) return fail (HELP);

      daw::RenderOptions o;
      o.rate = number ("rate", 44100); o.from = number ("from", 0);
      if (set.contains ("to")) o.to = number ("to", 0);
      o.threads = (int) number ("threads", 0); o.block = std::clamp ((int) number ("block", 512), 1, 65536);
      if (o.rate < 8000 || o.rate > 384000) return fail ("The sample rate can be 8000 to 384000.");
      const int bits = (int) number ("bits", 24);
      if (set.contains ("bank")) daw::inst::DlsBank::use (daw::inst::DlsBank::open (path (set["bank"])));
      else if (! set.contains ("like-chrome")) daw::inst::DlsBank::use (daw::inst::DlsBank::own());
      const auto began = juce::Time::getMillisecondCounterHiRes();
      o.likeChrome = set.contains ("like-chrome");
      const auto sounds = file.sounds (o.rate, o.likeChrome);
      for (const auto& name : file.lost) std::cout << "  " << name << " is missing or cannot be read, so it is left out.\n";

      const auto target = path (names[1]);
      std::vector<juce::File> files { target };
      if (set.contains ("buses")) {
        files.clear();
        std::vector<std::string> titles;
        for (const auto& c : p.channels) if (c.kind == daw::Channel::Kind::bus && c.to.empty()) { o.parts.push_back (c.id); titles.push_back (c.name); }
        o.parts.push_back (daw::REST); titles.push_back ("Other tracks");
        for (const auto& t : titles) files.push_back (target.getSiblingFile (target.getFileNameWithoutExtension() + " - " + juce::File::createLegalFileName (juce::String::fromUTF8 (t.c_str())) + ".wav"));
      }
      std::vector<std::unique_ptr<daw::WavWriter>> writers;
      for (const auto& f : files) writers.push_back (std::make_unique<daw::WavWriter> (f, o.rate, bits));
      const auto done = daw::render (p, sounds, o, [&] (int part, const float* l, const float* r, int n) { writers[(size_t) part]->write (l, r, n); });
      for (auto& w : writers) w->close();
      const double took = (juce::Time::getMillisecondCounterHiRes() - began) / 1000;
      for (size_t i = 0; i < files.size(); i++)
        std::cout << files[i].getFileName() << ": " << juce::String ((double) done[i].length / o.rate, 2) << " seconds, peak " << (done[i].peak > 0 ? juce::String (20 * std::log10 (done[i].peak), 1) + " dB" : juce::String ("silent")) << "\n";
      std::cout << "Took " << juce::String (took, 2) << " seconds\n";
      return 0;
    } catch (const std::exception& e) { return fail (e.what()); }
  }
}

/* Windows hands over names with other letters than ours only this way. */
#if JUCE_WINDOWS
int wmain (int argc, wchar_t* argv[]) {
  SetConsoleOutputCP (CP_UTF8);
  std::vector<std::string> all;
  for (int i = 1; i < argc; i++) all.push_back (juce::String (argv[i]).toStdString());
  return run (all);
}
#else
int main (int argc, char* argv[]) { return run ({ argv + 1, argv + argc }); }
#endif
