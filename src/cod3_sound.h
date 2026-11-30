// The achievement cue: an original synthesized sound in a WWII field style.
// A snare roll builds, a rubber stamp lands (a low thump with the snare's
// accent), then a short bugle figure on the instrument's natural notes.
// Played on an output of its own beside the game's audio.
#pragma once

#include <cstdint>
#include <vector>

namespace cod3 {

// The cue as interleaved 48 kHz stereo samples (also used by the host preview).
std::vector<int16_t> SynthesizeAchievementCue();
// When the stamp lands, in seconds from the start of the cue.
constexpr float kStampSeconds = 0.55f;

// Synthesizes the cue (once) and opens the output.
void PrepareAchievementSound();
// Any thread; restarts the cue.
void PlayAchievementSound();

}  // namespace cod3
