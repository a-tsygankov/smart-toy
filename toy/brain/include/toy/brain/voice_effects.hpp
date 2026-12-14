// Effects on finished speech, so every engine can sound like the same
// cartoon character. Plain C++17 on 16-bit PCM, no engine involved.
#pragma once

#include <cstdint>
#include <vector>

namespace toy::brain {

// Raises (or lowers) the pitch by `semitones` without changing the length:
// the speech is time-stretched (WSOLA) and then resampled. Formants move with
// the pitch, which is what makes a voice sound smaller and more cartoonish.
// Returns the input unchanged for 0 or for very short clips.
std::vector<int16_t> shiftPitch(const std::vector<int16_t>& pcm, uint32_t sampleRate, double semitones);

}  // namespace toy::brain
