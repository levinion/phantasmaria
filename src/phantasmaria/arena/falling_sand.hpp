#pragma once

#include <hierro/core/status.hpp>
#include <hierro/render/resource_manager.hpp>
#include <hierro/render/texture.hpp>

#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace hierro {
class World;
}

namespace phantasmaria {

inline constexpr int kSandWidth = 320;
inline constexpr int kSandHeight = 180;
inline constexpr int kSandPageWidth = 1280;
inline constexpr int kSandPageHeight = 720;

enum class SandCell : uint8_t {
  Empty = 0,
  Sand,
  Ember,
  Ash,
  LiquidMana,
  Solid,
};

struct FallingSand {
  std::vector<SandCell> cells;
  std::vector<float> heat;
  std::vector<uint8_t> grain; // Persistent per-particle mineral shade (prevents flicker).
  std::vector<uint8_t> pixels;
  hierro::TextureHandle texture {};
  uint32_t random_state = 0x7f4a7c15u;
  float accumulator = 0.f;

  int index(int x, int y) const { return y * kSandWidth + x; }
  bool inside(int x, int y) const {
    return x >= 0 && y >= 0 && x < kSandWidth && y < kSandHeight;
  }
  SandCell at(int x, int y) const {
    return this->inside(x, y) ? this->cells[static_cast<std::size_t>(this->index(x, y))]
                              : SandCell::Solid;
  }
  void set(int x, int y, SandCell cell, float heat_value = 0.f, uint8_t grain_value = 128u) {
    if (!this->inside(x, y)) {
      return;
    }
    const auto idx = static_cast<std::size_t>(this->index(x, y));
    this->cells[idx] = cell;
    this->heat[idx] = heat_value;
    this->grain[idx] = grain_value;
  }
};

hierro::Status create_falling_sand(hierro::ResourceManager& resources, FallingSand& sand);
void falling_sand_add_solid_rect(
  FallingSand& sand,
  float center_x,
  float center_y,
  float width,
  float height
);
void falling_sand_seed_piles(FallingSand& sand);
void falling_sand_update(hierro::World& world, FallingSand& sand, float delta_seconds);
void falling_sand_blast(FallingSand& sand, glm::vec2 center, float radius);
void falling_sand_sprinkle(
  FallingSand& sand,
  glm::vec2 center,
  float radius,
  SandCell cell,
  int count,
  float heat_value = 0.f
);
void falling_sand_upload(hierro::ResourceManager& resources, FallingSand& sand, float elapsed);

glm::ivec2 falling_sand_cell(glm::vec2 world_render);
glm::vec2 falling_sand_world(glm::ivec2 cell);

} // namespace phantasmaria
