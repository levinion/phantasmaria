#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace hierro {
class World;
}

namespace phantasmaria {

enum class Sfx : uint8_t {
  ChantTone0 = 0,
  ChantTone1,
  ChantTone2,
  ChantTone3,
  ChantTone4,
  ChantTone5,
  ChantTone6,
  ChantTone7,
  ChantTone8,
  ChantTone9,
  ChantTone10,
  ChantTone11,
  ChantTone12,
  ChantTone13,
  ChantTone14,
  ChantTone15,
  Flash,
  Sword,
  Parry,
  ParryReady,
  MagicBoom,
  Miscast,
  Hurt,
  WaveStart,
  WaveClear,
  Error,
  PlantBloom,
  SpellHit,
  Count,
};

inline constexpr uint32_t kSynthSampleRate = 48000;

struct SynthBank {
  std::array<std::vector<float>, static_cast<std::size_t>(Sfx::Count)> clips;
};

void build_synth_bank(SynthBank& bank);
void play_sfx(hierro::World& world, Sfx id, float volume = 1.f);
Sfx chant_tone(int index);

} // namespace phantasmaria
