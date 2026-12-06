#pragma once

#include "phantasmaria/arena/pixel_draw.hpp"

#include <hierro/core/status.hpp>
#include <hierro/render/resource_manager.hpp>
#include <hierro/render/texture.hpp>

#include <cstdint>
#include <vector>

namespace hierro {
class World;
}

namespace phantasmaria {

inline constexpr int kCanvasWidth = 480;
inline constexpr int kCanvasHeight = 270;
inline constexpr float kCanvasWorldWidth = 80.f;
inline constexpr float kCanvasWorldHeight = 45.f;
inline constexpr float kCanvasPixelsPerUnit = 6.f;

struct PixelSpark {
  glm::vec2 position { 0.f };
  glm::vec2 velocity { 0.f };
  glm::vec4 color { 1.f };
  float life = 0.5f;
  float max_life = 0.5f;
  float gravity = 0.f;
  uint8_t size = 1;
  bool additive = true;
};

struct PixelCanvas {
  hierro::TextureHandle texture {};
  PixelBuffer base;
  PixelBuffer frame;
  std::vector<PixelSpark> sparks;
  uint32_t random_state = 0x51ed270bu;
};

// The arena is a 480x270 pixel canvas mapped over an 80x45 world-unit stage.
// The platform and crystal edges live in the static base; shadows, growing
// fractal plants and spell debris are stamped every frame.
glm::ivec2 world_to_canvas(glm::vec2 world);
glm::vec2 canvas_to_world(glm::ivec2 pixel);

hierro::Status create_pixel_canvas(hierro::ResourceManager& resources, PixelCanvas& canvas);
void step_pixel_sparks(hierro::World& world, PixelCanvas& canvas, float dt);
void redraw_pixel_canvas(hierro::World& world, PixelCanvas& canvas);
void spawn_pixel_burst(
  hierro::World& world,
  glm::vec2 center,
  glm::vec4 color,
  int count,
  float speed,
  float gravity = 0.f,
  float size = 1.f
);

} // namespace phantasmaria
