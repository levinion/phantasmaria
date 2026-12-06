#include "phantasmaria/audio/audio_synth.hpp"

#include <hierro/audio/audio_plugin.hpp>
#include <hierro/core/world.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace phantasmaria {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTau = 2.f * kPi;

float sine(float phase) {
  return std::sin(phase);
}

float triangle(float phase) {
  const float wrapped = std::fmod(phase / kTau, 1.f);
  return 4.f * std::abs(wrapped - 0.5f) - 1.f;
}

float soft_clip(float value) {
  return std::tanh(value);
}

void normalize(std::vector<float>& samples, float peak = 0.72f) {
  float maximum = 0.f;
  for (const float sample : samples) {
    maximum = std::max(maximum, std::abs(sample));
  }
  if (maximum < 1e-6f) {
    return;
  }
  const float gain = peak / maximum;
  for (float& sample : samples) {
    sample = soft_clip(sample * gain);
  }
}

std::vector<float> make_chant_tone(int semitone) {
  const int count = static_cast<int>(0.115f * kSynthSampleRate);
  std::vector<float> samples(static_cast<std::size_t>(count), 0.f);
  const float frequency = 392.f * std::pow(2.f, float(semitone) / 12.f);
  float phase = 0.f;
  for (int i = 0; i < count; ++i) {
    const float t = float(i) / float(count);
    const float envelope = std::exp(-8.5f * t) * std::min(1.f, t * 180.f);
    const float wobble = 1.f + 0.012f * std::sin(t * 52.f);
    phase += kTau * frequency * wobble / float(kSynthSampleRate);
    const float body = 0.65f * sine(phase) + 0.22f * sine(phase * 2.f + 0.4f)
      + 0.13f * sine(phase * 3.f);
    samples[static_cast<std::size_t>(i)] = body * envelope;
  }
  normalize(samples, 0.38f);
  return samples;
}

uint32_t noise_state = 0x71a2b3c4u;
float noise() {
  noise_state ^= noise_state << 13u;
  noise_state ^= noise_state >> 17u;
  noise_state ^= noise_state << 5u;
  return float(noise_state & 0x00ffffffu) / float(0x00ffffffu) * 2.f - 1.f;
}

std::vector<float> make_flash() {
  const int count = static_cast<int>(0.24f * kSynthSampleRate);
  std::vector<float> samples(static_cast<std::size_t>(count), 0.f);
  float phase = 0.f;
  for (int i = 0; i < count; ++i) {
    const float t = float(i) / float(count);
    const float envelope = std::exp(-8.f * t) * std::min(1.f, t * 220.f);
    const float frequency = 1400.f * std::exp(-4.f * t) + 180.f;
    phase += kTau * frequency / float(kSynthSampleRate);
    const float air = noise() * 0.42f * std::exp(-6.f * t);
    samples[static_cast<std::size_t>(i)] = (sine(phase) * 0.48f + air) * envelope;
  }
  normalize(samples, 0.44f);
  return samples;
}

std::vector<float> make_sword() {
  const int count = static_cast<int>(0.19f * kSynthSampleRate);
  std::vector<float> samples(static_cast<std::size_t>(count), 0.f);
  for (int i = 0; i < count; ++i) {
    const float t = float(i) / float(count);
    const float envelope = std::exp(-15.f * t) * std::min(1.f, t * 300.f);
    const float ring = std::sin(kTau * (1250.f - 450.f * t) * float(i) / kSynthSampleRate);
    const float blade = noise() * std::exp(-35.f * t);
    samples[static_cast<std::size_t>(i)] = (ring * 0.45f + blade * 0.8f) * envelope;
  }
  normalize(samples, 0.5f);
  return samples;
}

std::vector<float> make_parry() {
  const int count = static_cast<int>(0.55f * kSynthSampleRate);
  std::vector<float> samples(static_cast<std::size_t>(count), 0.f);
  const float partials[5] = { 880.f, 1320.f, 1760.f, 2640.f, 3520.f };
  for (int i = 0; i < count; ++i) {
    const float t = float(i) / float(kSynthSampleRate);
    const float envelope = std::exp(-4.2f * t) * std::min(1.f, t * 250.f);
    float value = 0.f;
    for (int p = 0; p < 5; ++p) {
      const float decay = std::exp(-float(p) * 1.1f * t);
      value += std::sin(kTau * partials[p] * t) * decay / float(p + 1);
    }
    value += noise() * std::exp(-30.f * t) * 0.5f;
    samples[static_cast<std::size_t>(i)] = value * envelope * 0.52f;
  }
  normalize(samples, 0.55f);
  return samples;
}

std::vector<float> make_magic_boom() {
  const int count = static_cast<int>(0.8f * kSynthSampleRate);
  std::vector<float> samples(static_cast<std::size_t>(count), 0.f);
  float phase = 0.f;
  for (int i = 0; i < count; ++i) {
    const float t = float(i) / float(kSynthSampleRate);
    const float u = t / 0.8f;
    const float envelope = std::exp(-3.6f * u) * std::min(1.f, t * 90.f);
    const float frequency = 72.f * std::exp(-1.8f * u) + 32.f;
    phase += kTau * frequency / float(kSynthSampleRate);
    const float sub = sine(phase);
    const float crack = noise() * std::exp(-9.f * u) * 0.7f;
    const float shimmer = sine(kTau * 520.f * t) * 0.13f * std::exp(-3.f * u);
    samples[static_cast<std::size_t>(i)] = (sub * 0.92f + crack + shimmer) * envelope;
  }
  normalize(samples, 0.66f);
  return samples;
}

std::vector<float> make_miscast() {
  const int count = static_cast<int>(0.72f * kSynthSampleRate);
  std::vector<float> samples(static_cast<std::size_t>(count), 0.f);
  float phase = 0.f;
  for (int i = 0; i < count; ++i) {
    const float t = float(i) / float(kSynthSampleRate);
    const float u = t / 0.72f;
    const float envelope = std::exp(-4.4f * u) * std::min(1.f, t * 130.f);
    const float frequency = 190.f * (1.f - 0.55f * u);
    phase += kTau * frequency / float(kSynthSampleRate);
    const float saw = 2.f * std::fmod(phase / kTau, 1.f) - 1.f;
    const float detune = triangle(phase * 1.035f + 0.7f);
    const float shatter = noise() * std::exp(-12.f * u) * 0.9f;
    samples[static_cast<std::size_t>(i)] = (saw * 0.45f + detune * 0.3f + shatter) * envelope;
  }
  normalize(samples, 0.58f);
  return samples;
}

std::vector<float> make_hurt() {
  const int count = static_cast<int>(0.2f * kSynthSampleRate);
  std::vector<float> samples(static_cast<std::size_t>(count), 0.f);
  for (int i = 0; i < count; ++i) {
    const float t = float(i) / float(kSynthSampleRate);
    const float u = t / 0.2f;
    const float envelope = std::exp(-13.f * u) * std::min(1.f, t * 260.f);
    const float thump = std::sin(kTau * (120.f - 60.f * u) * t);
    samples[static_cast<std::size_t>(i)] = (thump * 0.8f + noise() * 0.25f) * envelope;
  }
  normalize(samples, 0.48f);
  return samples;
}

std::vector<float> make_wave(bool clear) {
  const int count = static_cast<int>((clear ? 1.0f : 0.7f) * kSynthSampleRate);
  std::vector<float> samples(static_cast<std::size_t>(count), 0.f);
  const int notes = clear ? 4 : 3;
  const float base = clear ? 261.63f : 196.f;
  const int semitones[4] = { 0, 4, 7, 12 };
  for (int note = 0; note < notes; ++note) {
    const int start = int(float(note) * 0.12f * kSynthSampleRate);
    const int length = count - start;
    const float frequency = base * std::pow(2.f, float(semitones[note]) / 12.f);
    for (int i = 0; i < length; ++i) {
      const float t = float(i) / float(kSynthSampleRate);
      const float envelope = std::exp(-6.f * t) * std::min(1.f, t * 160.f);
      const float value = 0.55f * std::sin(kTau * frequency * t)
        + 0.22f * std::sin(kTau * frequency * 2.f * t)
        + 0.12f * std::sin(kTau * frequency * 3.f * t);
      samples[static_cast<std::size_t>(start + i)] += value * envelope * 0.45f;
    }
  }
  normalize(samples, clear ? 0.5f : 0.42f);
  return samples;
}

std::vector<float> make_error() {
  const int count = static_cast<int>(0.16f * kSynthSampleRate);
  std::vector<float> samples(static_cast<std::size_t>(count), 0.f);
  float phase = 0.f;
  for (int i = 0; i < count; ++i) {
    const float t = float(i) / float(kSynthSampleRate);
    const float u = t / 0.16f;
    const float envelope = std::exp(-9.f * u) * std::min(1.f, t * 220.f);
    phase += kTau * 92.f / float(kSynthSampleRate);
    samples[static_cast<std::size_t>(i)] = (triangle(phase) * 0.6f + noise() * 0.12f) * envelope;
  }
  normalize(samples, 0.36f);
  return samples;
}

std::vector<float> make_plant() {
  const int count = static_cast<int>(1.1f * kSynthSampleRate);
  std::vector<float> samples(static_cast<std::size_t>(count), 0.f);
  const float base = 523.25f;
  for (int note = 0; note < 5; ++note) {
    const int start = int(float(note) * 0.09f * kSynthSampleRate);
    const float frequency = base * std::pow(2.f, float(note * 3) / 12.f);
    for (int i = start; i < count; ++i) {
      const float t = float(i - start) / float(kSynthSampleRate);
      const float envelope = std::exp(-7.f * t);
      const float value = std::sin(kTau * frequency * t) * 0.55f
        + std::sin(kTau * frequency * 2.f * t) * 0.15f;
      samples[static_cast<std::size_t>(i)] += value * envelope * 0.28f;
    }
  }
  normalize(samples, 0.4f);
  return samples;
}

std::vector<float> make_spell_hit() {
  const int count = static_cast<int>(0.28f * kSynthSampleRate);
  std::vector<float> samples(static_cast<std::size_t>(count), 0.f);
  for (int i = 0; i < count; ++i) {
    const float t = float(i) / float(kSynthSampleRate);
    const float u = t / 0.28f;
    const float envelope = std::exp(-9.f * u);
    const float body = std::sin(kTau * (340.f - 180.f * u) * t);
    samples[static_cast<std::size_t>(i)] = (body * 0.6f + noise() * 0.45f) * envelope;
  }
  normalize(samples, 0.46f);
  return samples;
}

} // namespace

void build_synth_bank(SynthBank& bank) {
  for (int index = 0; index < 16; ++index) {
    bank.clips[static_cast<std::size_t>(Sfx::ChantTone0) + static_cast<std::size_t>(index)] =
      make_chant_tone(index * 2 + 3);
  }
  bank.clips[static_cast<std::size_t>(Sfx::Flash)] = make_flash();
  bank.clips[static_cast<std::size_t>(Sfx::Sword)] = make_sword();
  bank.clips[static_cast<std::size_t>(Sfx::Parry)] = make_parry();
  bank.clips[static_cast<std::size_t>(Sfx::ParryReady)] = make_sword();
  bank.clips[static_cast<std::size_t>(Sfx::MagicBoom)] = make_magic_boom();
  bank.clips[static_cast<std::size_t>(Sfx::Miscast)] = make_miscast();
  bank.clips[static_cast<std::size_t>(Sfx::Hurt)] = make_hurt();
  bank.clips[static_cast<std::size_t>(Sfx::WaveStart)] = make_wave(false);
  bank.clips[static_cast<std::size_t>(Sfx::WaveClear)] = make_wave(true);
  bank.clips[static_cast<std::size_t>(Sfx::Error)] = make_error();
  bank.clips[static_cast<std::size_t>(Sfx::PlantBloom)] = make_plant();
  bank.clips[static_cast<std::size_t>(Sfx::SpellHit)] = make_spell_hit();
}

void play_sfx(hierro::World& world, Sfx id, float volume) {
  auto* engine = world.try_resource<hierro::AudioEngine>();
  auto* bank = world.try_resource<SynthBank>();
  if (!engine || !bank) {
    return;
  }
  const auto& samples = bank->clips[static_cast<std::size_t>(id)];
  if (samples.empty()) {
    return;
  }
  const auto status = engine->play_pcm(
    std::span<const float>(samples.data(), samples.size()),
    kSynthSampleRate,
    1,
    volume,
    hierro::AudioBus::Sfx
  );
  (void)status;
}

Sfx chant_tone(int index) {
  const int clamped = index < 0 ? 0 : (index > 15 ? 15 : index);
  return static_cast<Sfx>(
    static_cast<int>(Sfx::ChantTone0) + clamped
  );
}

} // namespace phantasmaria
