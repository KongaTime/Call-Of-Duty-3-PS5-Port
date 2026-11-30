// The achievement cue (see cod3_sound.h).
#include "cod3_sound.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <numbers>
#include <random>

#ifndef COD3_SOUND_HOST_PREVIEW
#include "platform.h"
#endif

namespace cod3 {
namespace {

constexpr int kRate = 48000;
constexpr float kPi = std::numbers::pi_v<float>;

// One-pole filters with a per-sample cutoff.
struct LowPass {
  float state = 0;
  float operator()(float x, float cutoff) {
    state += (1 - std::exp(-2 * kPi * cutoff / kRate)) * (x - state);
    return state;
  }
};
struct HighPass {
  LowPass low;
  float operator()(float x, float cutoff) { return x - low(x, cutoff); }
};

}  // namespace

std::vector<int16_t> SynthesizeAchievementCue() {
  const size_t frames = size_t(2.1 * kRate);
  std::vector<float> left(frames), right(frames);
  auto add = [&](const std::vector<float>& sig, float start, float pan, float gain) {
    const size_t at = size_t(start * kRate);
    for (size_t i = 0; i < sig.size() && at + i < frames; ++i) {
      left[at + i] += sig[i] * gain * (1 - pan);
      right[at + i] += sig[i] * gain * (1 + pan);
    }
  };
  std::mt19937 rng(1944);
  std::normal_distribution<float> noise;

  // A snare hit: a bright noise burst with a short body tone.
  auto snare = [&](float length, float decay) {
    std::vector<float> sig(size_t(length * kRate));
    HighPass hp;
    LowPass lp;
    for (size_t i = 0; i < sig.size(); ++i) {
      const float t = float(i) / kRate;
      const float wires = lp(hp(noise(rng), 1800), 9000) * std::exp(-t * decay);
      const float body = std::sin(2 * kPi * 190 * t) * std::exp(-t * 45);
      sig[i] = (0.8f * wires + 0.45f * body) * std::min(t / 0.0008f, 1.0f);
    }
    return sig;
  };

  // 1. A snare roll that quickens and swells into the stamp.
  {
    float t = 0.04f, gap = 0.085f, gain = 0.10f;
    while (t < kStampSeconds - 0.03f) {
      add(snare(0.09f, 38), t, ((int(t * 100) & 1) ? 0.12f : -0.12f), gain);
      t += gap;
      gap = std::max(0.028f, gap * 0.86f);
      gain = std::min(0.42f, gain * 1.13f);
    }
  }
  // 2. The stamp: the snare's accent over a low thump and a dull slap.
  {
    add(snare(0.28f, 14), kStampSeconds, 0, 0.75f);
    const size_t n = size_t(0.35f * kRate);
    std::vector<float> thump(n);
    LowPass lp;
    float phase = 0;
    for (size_t i = 0; i < n; ++i) {
      const float t = float(i) / kRate;
      phase += (55 + 70 * std::exp(-t * 30)) / kRate;  // pitch falls as it lands
      const float tone = std::sin(2 * kPi * phase) * std::exp(-t * 11);
      const float slap = lp(noise(rng), 700) * std::exp(-t * 60) * 2.5f;
      thump[i] = (tone + slap) * std::min(t / 0.001f, 1.0f);
    }
    add(thump, kStampSeconds, 0, 0.95f);
  }
  // 3. A bugle figure on the natural notes (G4 C5 E5, then a held G5).
  {
    struct Note {
      float freq, start, length;
    };
    const Note notes[] = {{392.00f, 0.66f, 0.13f},
                          {523.25f, 0.80f, 0.13f},
                          {659.25f, 0.94f, 0.13f},
                          {783.99f, 1.08f, 0.82f}};
    for (const Note& note : notes) {
      const size_t n = size_t((note.length + 0.08f) * kRate);
      std::vector<float> sig(n);
      LowPass brightness, breath;
      float phase = 0;
      for (size_t i = 0; i < n; ++i) {
        const float t = float(i) / kRate;
        // Lip into the note from slightly flat; a little vibrato on the long one.
        const float scoop = 1 - 0.035f * std::exp(-t * 55);
        const float vibrato = note.length > 0.5f
                                  ? 1 + 0.006f * std::sin(2 * kPi * 5.2f * t) * std::min(t / 0.3f, 1.0f)
                                  : 1;
        phase += note.freq * scoop * vibrato / kRate;
        float x = 0;
        for (int h = 1; h <= 8; ++h) x += std::sin(2 * kPi * h * phase) / float(h);
        const float attack = std::min(t / 0.02f, 1.0f);
        const float release = t > note.length ? std::exp(-(t - note.length) * 40) : 1.0f;
        const float swell = note.length > 0.5f ? 0.85f + 0.15f * std::min(t / 0.25f, 1.0f) : 1.0f;
        const float env = attack * release * swell;
        // Brighter as the note blows in, with a puff of breath at the start.
        const float cutoff = 1200 + 3600 * env * (0.7f + 0.3f * std::exp(-t * 6));
        const float air = breath(noise(rng), 2500) * 0.25f * std::exp(-t * 30);
        sig[i] = (brightness(x, cutoff) + air) * env;
      }
      add(sig, note.start, 0.05f, 0.33f);
    }
  }
  // A small room: a few soft early reflections and a fading tail.
  {
    std::vector<float> dry_l = left, dry_r = right;
    const float taps[][3] = {{0.023f, 0.22f, -0.3f}, {0.041f, 0.17f, 0.35f},
                             {0.067f, 0.12f, -0.2f}, {0.113f, 0.08f, 0.25f}};
    for (const auto& tap : taps) {
      const size_t delay = size_t(tap[0] * kRate);
      for (size_t i = delay; i < frames; ++i) {
        const float mono = 0.5f * (dry_l[i - delay] + dry_r[i - delay]);
        left[i] += mono * tap[1] * (1 - tap[2]);
        right[i] += mono * tap[1] * (1 + tap[2]);
      }
    }
  }
  // Master: soft clip, normalize to 0.7, fade the tail.
  float peak = 0;
  for (size_t i = 0; i < frames; ++i) {
    left[i] = std::tanh(left[i] * 1.2f);
    right[i] = std::tanh(right[i] * 1.2f);
    peak = std::max({peak, std::abs(left[i]), std::abs(right[i])});
  }
  std::vector<int16_t> out(frames * 2);
  const float scale = peak > 0 ? 0.7f / peak : 0;
  for (size_t i = 0; i < frames; ++i) {
    const float fade = std::min(1.0f, float(frames - i) / (0.08f * kRate));
    out[i * 2] = int16_t(std::clamp(left[i] * scale * fade, -1.0f, 1.0f) * 32767);
    out[i * 2 + 1] = int16_t(std::clamp(right[i] * scale * fade, -1.0f, 1.0f) * 32767);
  }
  return out;
}

#ifndef COD3_SOUND_HOST_PREVIEW
namespace {

std::vector<int16_t> g_cue;          // interleaved stereo
std::atomic<bool> g_restart{false};  // set by PlayAchievementSound
size_t g_position = ~size_t(0);       // audio thread only: frame playing, or idle
std::once_flag g_prepared;
bool g_output = false;

void Fill(int16_t* frames, int count, void*) {
  if (g_restart.exchange(false, std::memory_order_acq_rel)) g_position = 0;
  const size_t total = g_cue.size() / 2;
  for (int i = 0; i < count; ++i) {
    if (g_position < total) {
      frames[i * 2] = g_cue[g_position * 2];
      frames[i * 2 + 1] = g_cue[g_position * 2 + 1];
      ++g_position;
    } else {
      frames[i * 2] = frames[i * 2 + 1] = 0;
    }
  }
}

}  // namespace

void PrepareAchievementSound() {
  std::call_once(g_prepared, [] {
    g_cue = SynthesizeAchievementCue();
    g_output = audio_start(Fill, nullptr);
  });
}

void PlayAchievementSound() {
  PrepareAchievementSound();
  if (g_output) g_restart.store(true, std::memory_order_release);
}
#endif

}  // namespace cod3
