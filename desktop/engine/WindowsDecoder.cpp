#ifdef _WIN32
#include "WindowsDecoder.h"

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
 #define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

namespace daw {

namespace {
  template <typename T> struct Held {
    T* it = nullptr;
    Held() = default;
    Held (const Held&) = delete;
    Held& operator= (const Held&) = delete;
    ~Held() { if (it) it->Release(); }
    T* operator->() const { return it; }
  };
  struct Com { const HRESULT is = CoInitializeEx (nullptr, COINIT_MULTITHREADED); ~Com() { if (SUCCEEDED (is)) CoUninitialize(); } }; // it may be there already, in another way, which does as well

  /* It is looked for while the app runs, since some kinds of Windows come without it, and the app should start there too. */
  struct Foundation {
    HMODULE base = LoadLibraryExW (L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), reading = LoadLibraryExW (L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    template <typename F> static F* find (HMODULE m, const char* name) { return m ? reinterpret_cast<F*> (reinterpret_cast<void*> (GetProcAddress (m, name))) : nullptr; }
    decltype (MFStartup)* start = find<decltype (MFStartup)> (base, "MFStartup");
    decltype (MFShutdown)* stop = find<decltype (MFShutdown)> (base, "MFShutdown");
    decltype (MFCreateMediaType)* type = find<decltype (MFCreateMediaType)> (base, "MFCreateMediaType");
    decltype (MFCreateSourceReaderFromURL)* open = find<decltype (MFCreateSourceReaderFromURL)> (reading, "MFCreateSourceReaderFromURL");
    const bool fine = start && stop && type && open && SUCCEEDED (start (MF_VERSION, MFSTARTUP_LITE));
    ~Foundation() { if (fine) stop(); if (reading) FreeLibrary (reading); if (base) FreeLibrary (base); }
  };
}

bool decodeWithWindows (const wchar_t* file, const std::function<bool (int, double)>& begin, const std::function<bool (const float*, int)>& some) {
  const Com com;
  const Foundation mf;
  if (! mf.fine) return false;
  constexpr auto FIRST = (DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM, ALL = (DWORD) MF_SOURCE_READER_ALL_STREAMS;
  Held<IMFSourceReader> reader;
  if (FAILED (mf.open (file, nullptr, &reader.it))) return false;
  reader->SetStreamSelection (ALL, FALSE);
  if (FAILED (reader->SetStreamSelection (FIRST, TRUE))) return false;
  Held<IMFMediaType> plain, got;
  if (FAILED (mf.type (&plain.it)) || FAILED (plain->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio)) || FAILED (plain->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_Float))
      || FAILED (reader->SetCurrentMediaType (FIRST, nullptr, plain.it)) || FAILED (reader->GetCurrentMediaType (FIRST, &got.it))) return false;
  UINT32 sides = 0, rate = 0;
  if (FAILED (got->GetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, &sides)) || FAILED (got->GetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate)) || sides < 1 || rate < 1) return false;
  if (! begin ((int) sides, (double) rate)) return false;
  for (;;) {
    DWORD flags = 0;
    Held<IMFSample> sample;
    if (FAILED (reader->ReadSample (FIRST, 0, nullptr, &flags, nullptr, &sample.it)) || (flags & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED))) return false;
    if (sample.it) {
      Held<IMFMediaBuffer> buffer;
      BYTE* bytes = nullptr;
      DWORD size = 0;
      if (FAILED (sample->ConvertToContiguousBuffer (&buffer.it)) || FAILED (buffer->Lock (&bytes, nullptr, &size))) return false;
      const bool on = some (reinterpret_cast<const float*> (bytes), (int) (size / (sides * sizeof (float))));
      buffer->Unlock();
      if (! on) return false;
    }
    if (flags & MF_SOURCE_READERF_ENDOFSTREAM) return true;
  }
}

} // namespace daw
#endif
