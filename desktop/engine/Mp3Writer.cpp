#include "Mp3Writer.h"

#include <lame.h>

#include <algorithm>
#include <stdexcept>

namespace daw {

struct Mp3Writer::Lame { lame_t it = lame_init(); ~Lame() { if (it) lame_close (it); } };

Mp3Writer::Mp3Writer (const juce::File& f, double rate, int kbps) : lame (std::make_unique<Lame>()), out (f) {
  if (! out.openedOk() || ! out.setPosition (0) || out.truncate().failed()) throw std::runtime_error ("Nothing can be written to " + f.getFullPathName().toStdString() + ".");
  auto* x = lame->it;
  if (! x) throw std::runtime_error ("There is not enough memory for an MP3.");
  lame_set_errorf (x, nullptr); lame_set_debugf (x, nullptr); lame_set_msgf (x, nullptr);
  lame_set_num_channels (x, 2); lame_set_in_samplerate (x, juce::roundToInt (rate)); lame_set_out_samplerate (x, juce::roundToInt (rate));
  lame_set_VBR (x, vbr_off); lame_set_brate (x, kbps); lame_set_quality (x, 2); lame_set_mode (x, kbps >= 256 ? STEREO : JOINT_STEREO);
  lame_set_bWriteVbrTag (x, 1); lame_set_write_id3tag_automatic (x, 0);
  if (lame_init_params (x) < 0) throw std::runtime_error ("An MP3 cannot have these settings.");
}
Mp3Writer::~Mp3Writer() { try { close(); } catch (...) { /* said by close() itself, where somebody listens */ } }

void Mp3Writer::put (int n) { if (n < 0 || (n > 0 && ! out.write (bytes.data(), (size_t) n))) throw std::runtime_error (n < 0 ? "The MP3 could not be made." : "The disk is full."); }
void Mp3Writer::write (const float* left, const float* right, int n) {
  constexpr int MOST = 1152 * 8;
  for (int at = 0; at < n; at += MOST) {
    const int some = std::min (MOST, n - at);
    l.assign (left + at, left + at + some); r.assign (right + at, right + at + some);
    for (auto* d : { &l, &r }) for (auto& x : *d) x = std::clamp (x, -1.f, 1.f);
    bytes.resize ((size_t) (some * 5 / 4 + 7200));
    put (lame_encode_buffer_ieee_float (lame->it, l.data(), r.data(), some, bytes.data(), (int) bytes.size()));
  }
}
void Mp3Writer::close() {
  if (! std::exchange (open, false)) return;
  bytes.resize (std::max<size_t> (bytes.size(), 7200));
  put (lame_encode_flush (lame->it, bytes.data(), (int) bytes.size()));
  const size_t head = lame_get_lametag_frame (lame->it, bytes.data(), bytes.size()); // takes the place of the empty first frame
  out.flush();
  if (head > 0 && head <= bytes.size() && out.setPosition (0)) put ((int) head);
  out.flush();
  if (out.getStatus().failed()) throw std::runtime_error ("The disk is full.");
}

} // namespace daw
