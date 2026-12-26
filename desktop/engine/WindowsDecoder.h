#pragma once
/* Reads sounds with the decoders that Windows comes with (Media Foundation), for M4A files. Nothing of JUCE is in here. */
#include <functional>

namespace daw {

/* `begin` hears of the sides and the sample rate, and `some` gets the sound a bit at a time, the sides taking turns. False, with whatever has been
   said until then, if Windows cannot read the file or if either of them gives back false. */
bool decodeWithWindows (const wchar_t* file, const std::function<bool (int sides, double rate)>& begin, const std::function<bool (const float*, int frames)>& some);

} // namespace daw
