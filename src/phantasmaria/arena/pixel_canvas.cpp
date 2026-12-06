#include "phantasmaria/arena/pixel_canvas.hpp"

#include "phantasmaria/core/game_types.hpp"
#include "phantasmaria/core/game_util.hpp"
#include "phantasmaria/arena/pixel_art.hpp"

#include <hierro/core/time.hpp>
#include <hierro/core/world.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

namespace phantasmaria {
namespace {

constexpr glm::vec4 kOutline { 0.035f, 0.012f, 0.07f, 1.f };
constexpr glm::vec4 kGold { 1.f, 0.68f, 0.18f, 1.f };
constexpr glm::vec4 kPaleGold { 1.f, 0.9f, 0.58f, 1.f };
constexpr glm::vec4 kCyan { 0.0f, 0.9f, 1.f, 1.f };
constexpr glm::vec4 kRose { 1.f, 0.16f, 0.62f, 1.f };

uint32_t hash_u32(uint32_t value) {
  value ^= value >> 16u;
  value *= 0x7feb352du;
  value ^= value >> 15u;
  value *= 0x846ca68bu;
  value ^= value >> 16u;
  return value;
}

float hash01(uint32_t value) {
  return float(hash_u32(value) & 0x00ffffffu) / float(0x00ffffffu);
}

uint32_t next_random(uint32_t& state) {
  state = state * 1664525u + 1013904223u;
  return state;
}

float random_unit(uint32_t& state) {
  return float(next_random(state) >> 8u) / 16777216.f;
}

bool inside_octagon(float x, float y, float half_x, float half_y, float bevel) {
  const float ax = std::abs(x);
  const float ay = std::abs(y);
  if (ax > half_x || ay > half_y) {
    return false;
  }
  if (ax > half_x - bevel && ay > half_y - bevel) {
    return (ax - (half_x - bevel)) + (ay - (half_y - bevel)) <= bevel;
  }
  return true;
}

glm::vec4 tile_color(float x, float y, bool wet) {
  const float tile = 1.85f;
  const int ix = int(std::floor((x + 22.5f) / tile));
  const int iy = int(std::floor((y + 16.5f) / tile));
  const uint32_t cell = uint32_t(ix * 73856093 ^ iy * 19349663);
  const bool alternate = ((ix + iy) & 1) != 0;
  glm::vec4 base = alternate
    ? glm::vec4(0.12f, 0.055f, 0.25f, 1.f)
    : glm::vec4(0.075f, 0.035f, 0.17f, 1.f);
  const float variation = hash01(cell * 31u) * 0.055f - 0.018f;
  base += glm::vec4(variation, variation * 0.6f, variation * 1.25f, 0.f);
  if (wet) {
    base += glm::vec4(0.02f, 0.045f, 0.08f, 0.f);
  }
  return base;
}

void paint_crystal(PixelBuffer& buffer, int x, int y, glm::vec4 color, int scale, bool flip) {
  const int direction = flip ? -1 : 1;
  buffer.line(x - 2 * scale, y, x, y - 4 * scale * direction, { color.r, color.g, color.b, 0.9f });
  buffer.line(x, y - 4 * scale * direction, x + 2 * scale, y, { color.r, color.g, color.b, 0.9f });
  buffer.line(x - 1 * scale, y, x, y - 2 * scale * direction, { 1.f, 1.f, 1.f, 0.55f });
  buffer.set(x, y - 4 * scale * direction, { 1.f, 0.96f, 0.8f, 1.f });
  buffer.set(x + scale, y - 3 * scale * direction, { color.r, color.g, color.b, 0.7f });
}

void paint_platform(PixelBuffer& buffer) {
  for (int py = 0; py < kCanvasHeight; ++py) {
    for (int px = 0; px < kCanvasWidth; ++px) {
      const glm::vec2 world {
        (float(px) + 0.5f) / kCanvasPixelsPerUnit - kCanvasWorldWidth * 0.5f,
        kCanvasWorldHeight * 0.5f - (float(py) + 0.5f) / kCanvasPixelsPerUnit,
      };
      const bool outer = inside_octagon(world.x, world.y, 24.7f, 18.7f, 3.2f);
      if (!outer) {
        continue;
      }
      const bool platform = inside_octagon(world.x, world.y, 22.1f, 16.1f, 2.6f);
      const bool inner = inside_octagon(world.x, world.y, 21.75f, 15.75f, 2.45f);
      if (!platform) {
        // A dark stepped foundation with a thin gold inlay.
        const float grain = hash01(uint32_t(px) * 7u + uint32_t(py) * 131u) * 0.035f;
        glm::vec4 color = glm::vec4(0.045f, 0.025f, 0.085f, 1.f) + glm::vec4(grain);
        if (
          std::abs(world.x) > 23.5f || std::abs(world.y) > 17.5f
          || inside_octagon(world.x, world.y, 23.0f, 17.0f, 2.9f)
        ) {
          color = glm::mix(color, glm::vec4(0.11f, 0.05f, 0.2f, 1.f), 0.35f);
        }
        buffer.set(px, py, color);
        continue;
      }

      const bool wet = hash01(uint32_t(px / 13) * 977u + uint32_t(py / 9) * 31u) > 0.72f;
      glm::vec4 color = tile_color(world.x, world.y, wet);
      const float tile = 1.85f;
      const float seam_x = std::fmod(world.x + 22.5f + tile, tile);
      const float seam_y = std::fmod(world.y + 16.5f + tile, tile);
      if (seam_x < 0.075f || seam_y < 0.075f) {
        color = glm::mix(color, kGold, 0.28f);
      }
      const float boundary = std::max(std::abs(world.x) - 20.8f, std::abs(world.y) - 14.8f);
      if (boundary > 0.f) {
        color = glm::mix(color, kGold, 0.42f + std::min(boundary, 1.f) * 0.25f);
      }
      if (boundary > 1.0f) {
        color = glm::mix(kOutline, color, 0.7f);
      }

      // A restrained crystal-mosaic halo in the central duelling circle.
      const float radius = std::sqrt(world.x * world.x + world.y * world.y);
      const float angle = std::atan2(world.y, world.x);
      if (radius < 8.2f && radius > 1.4f) {
        const float ring_a = std::abs(radius - 7.55f);
        const float ring_b = std::abs(radius - 5.9f);
        const float ring_c = std::abs(radius - 2.4f);
        const float spoke = std::abs(std::sin(angle * 3.f + 0.4f));
        if (ring_a < 0.085f || ring_c < 0.06f) {
          color = glm::mix(color, kGold, 0.58f);
        } else if (ring_b < 0.055f) {
          color = glm::mix(color, kCyan, 0.42f);
        }
        if (spoke < 0.035f && radius > 2.4f) {
          color = glm::mix(color, kRose, 0.33f);
        }
        if (std::abs(std::sin(angle * 12.f + radius * 2.4f)) < 0.08f && radius < 6.1f) {
          color += glm::vec4(0.015f, 0.06f, 0.08f, 0.f);
        }
      }
      if (!inner) {
        color = glm::mix(color, kGold, 0.32f);
      }
      const float edge = std::max(std::abs(world.x) - 21.6f, std::abs(world.y) - 15.6f);
      if (edge > 0.f) {
        const float sparkle = std::sin(world.x * 3.1f + world.y * 2.7f);
        color = glm::mix(kGold, sparkle > 0.45f ? kCyan : kOutline, 0.42f);
      }
      buffer.set(px, py, color);
    }
  }

  // Crystal clusters and rune fragments on the rim.
  const std::array<glm::vec2, 12> crystals = {
    glm::vec2(-19.3f, 13.6f), glm::vec2(-11.2f, 15.3f), glm::vec2(0.0f, 15.8f),
    glm::vec2(11.8f, 15.1f), glm::vec2(19.7f, 13.1f), glm::vec2(21.3f, 4.2f),
    glm::vec2(20.4f, -8.9f), glm::vec2(13.8f, -14.3f), glm::vec2(2.1f, -15.7f),
    glm::vec2(-10.7f, -14.6f), glm::vec2(-20.1f, -9.6f), glm::vec2(-21.5f, 3.8f),
  };
  for (std::size_t index = 0; index < crystals.size(); ++index) {
    const auto pixel = world_to_canvas(crystals[index]);
    const glm::vec4 color = (index % 3 == 0) ? kRose : ((index % 3 == 1) ? kCyan : kPaleGold);
    paint_crystal(buffer, pixel.x, pixel.y, color, index % 2 == 0 ? 2 : 1, index % 4 < 2);
    paint_crystal(buffer, pixel.x + 5, pixel.y + 2, index % 2 == 0 ? kCyan : kRose, 1, index % 2);
  }

  // Broken gold trim wedges.
  for (int i = 0; i < 18; ++i) {
    const float angle = float(i) / 18.f * 6.28318f;
    const float radius = 22.1f;
    const auto pixel = world_to_canvas({ std::cos(angle) * radius, std::sin(angle) * radius * 0.73f });
    if ((i / 3) % 2 == 0) {
      buffer.fill_rect(pixel.x, pixel.y, 3, 1, kGold);
    } else {
      buffer.fill_rect(pixel.x, pixel.y, 2, 1, kCyan);
    }
  }

  // A few bright checkerboard inlays, visible at the edge of the sigil.
  for (int i = 0; i < 8; ++i) {
    const float angle = float(i) / 8.f * 6.28318f + 0.25f;
    const auto pixel = world_to_canvas({ std::cos(angle) * 12.2f, std::sin(angle) * 12.2f });
    buffer.fill_rect(pixel.x - 1, pixel.y - 1, 3, 3, i % 2 == 0 ? kPaleGold : kCyan);
  }
}

void draw_shadow(PixelBuffer& buffer, glm::vec2 position, float radius_x, float alpha) {
  const glm::ivec2 center = world_to_canvas(position);
  const int rx = std::max(2, int(std::lround(radius_x * kCanvasPixelsPerUnit)));
  const int ry = std::max(1, rx / 2);
  for (int y = -ry; y <= ry; ++y) {
    for (int x = -rx; x <= rx; ++x) {
      const float d = float(x * x) / float(rx * rx) + float(y * y) / float(ry * ry);
      if (d <= 1.f) {
        buffer.blend(center.x + x, center.y + y, { 0.015f, 0.005f, 0.03f, alpha * (1.f - d * 0.55f) });
      }
    }
  }
}

void draw_plant_branch(
  PixelBuffer& buffer,
  float x,
  float y,
  float angle,
  float length,
  int depth,
  float growth,
  uint32_t& rng
) {
  if (depth < 0 || length < 1.2f || growth < 0.04f) {
    return;
  }
  const float growth_cutoff = growth * 5.2f;
  if (float(depth) > growth_cutoff) {
    return;
  }
  const int x1 = int(std::lround(x + std::cos(angle) * length));
  const int y1 = int(std::lround(y - std::sin(angle) * length));
  const glm::vec4 trunk = depth > 2 ? glm::vec4(0.03f, 0.32f, 0.18f, 0.95f)
                                    : glm::vec4(0.06f, 0.8f, 0.4f, 0.95f);
  buffer.thick_line(
    int(std::lround(x)),
    int(std::lround(y)),
    x1,
    y1,
    depth > 2 ? 1 : 0,
    trunk
  );
  if (depth <= 1) {
    const glm::vec4 bud = (depth == 0) ? glm::vec4(1.f, 0.32f, 0.72f, 0.95f)
                                       : glm::vec4(1.f, 0.82f, 0.34f, 0.9f);
    buffer.set(x1, y1, bud);
    buffer.blend(x1 + 1, y1, { bud.r, bud.g, bud.b, 0.55f });
    buffer.blend(x1, y1 - 1, { 1.f, 1.f, 0.9f, 0.65f });
  }
  if (depth == 0) {
    return;
  }
  const float spread = 0.38f + random_unit(rng) * 0.35f;
  const float next_length = length * (0.62f + random_unit(rng) * 0.14f);
  draw_plant_branch(buffer, float(x1), float(y1), angle + spread, next_length, depth - 1, growth, rng);
  draw_plant_branch(buffer, float(x1), float(y1), angle - spread * 0.82f, next_length, depth - 1, growth, rng);
  if (depth >= 3 && random_unit(rng) > 0.5f) {
    draw_plant_branch(
      buffer,
      float(x1),
      float(y1),
      angle + (random_unit(rng) - 0.5f) * 0.5f,
      next_length * 0.8f,
      depth - 2,
      growth,
      rng
    );
  }
}

void draw_sprite_pixels(
  PixelBuffer& buffer,
  const PixelBuffer& source,
  glm::vec2 world_position,
  int width,
  int height,
  bool flip_x,
  bool additive = false
) {
  if (source.width() <= 0 || source.height() <= 0 || width <= 0 || height <= 0) {
    return;
  }
  const glm::ivec2 center = world_to_canvas(world_position);
  const int left = center.x - width / 2;
  const int top = center.y - height / 2;
  for (int y = 0; y < height; ++y) {
    const int sy = std::clamp(y * source.height() / height, 0, source.height() - 1);
    for (int x = 0; x < width; ++x) {
      const int dx = flip_x ? (width - 1 - x) : x;
      const int sx = std::clamp(dx * source.width() / width, 0, source.width() - 1);
      const std::size_t index =
        (static_cast<std::size_t>(sy) * static_cast<std::size_t>(source.width())
         + static_cast<std::size_t>(sx))
        * 4u;
      const float r = float(source.pixels()[index + 0]) / 255.f;
      const float g = float(source.pixels()[index + 1]) / 255.f;
      const float b = float(source.pixels()[index + 2]) / 255.f;
      const float a = float(source.pixels()[index + 3]) / 255.f;
      if (a <= 0.f) {
        continue;
      }
      if (additive) {
        buffer.add(left + x, top + y, { r, g, b, a });
      } else {
        buffer.blend(left + x, top + y, { r, g, b, a });
      }
    }
  }
}

void draw_actor_sprites(hierro::World& world, PixelBuffer& buffer) {
  auto* art = world.try_resource<PixelArt>();
  if (!art) {
    return;
  }
  auto& registry = world.registry();
  for (const auto entity : registry.view<const PlayerTag, const Position2D>()) {
    const auto& position = registry.get<Position2D>(entity);
    bool flip = false;
    if (auto* facing = registry.try_get<Facing2D>(entity); facing) {
      flip = std::cos(facing->radians) < 0.f;
    }
    draw_sprite_pixels(buffer, art->player_pixels, { position.x, position.y }, 29, 29, flip);
  }
  for (const auto entity : registry.view<const Enemy, const Position2D>()) {
    const auto& enemy = registry.get<Enemy>(entity);
    if (enemy.dead) {
      continue;
    }
    const auto& position = registry.get<Position2D>(entity);
    bool flip = false;
    if (auto* facing = registry.try_get<Facing2D>(entity); facing) {
      flip = std::cos(facing->radians) < 0.f;
    }
    const auto& pixels =
      enemy.kind == EnemyKind::Striker ? art->striker_pixels : art->caster_pixels;
    draw_sprite_pixels(buffer, pixels, { position.x, position.y }, 27, 27, flip);
    if (enemy.state == EnemyState::Windup || enemy.state == EnemyState::Cast) {
      const glm::ivec2 center = world_to_canvas({ position.x, position.y });
      const int radius = enemy.state == EnemyState::Cast ? 14 : 12;
      for (int i = 0; i < 28; ++i) {
        const float angle = float(i) / 28.f * 6.28318f;
        buffer.add(
          center.x + int(std::lround(std::cos(angle) * float(radius))),
          center.y + int(std::lround(std::sin(angle) * float(radius) * 0.65f)),
          enemy.state == EnemyState::Cast ? glm::vec4(1.2f, 0.2f, 1.4f, 0.5f)
                                           : glm::vec4(1.4f, 0.35f, 0.05f, 0.5f)
        );
      }
    }
  }
  for (const auto entity : registry.view<const SpellProjectile, const Position2D>()) {
    const auto& spell = registry.get<SpellProjectile>(entity);
    if (spell.dead) {
      continue;
    }
    const auto& position = registry.get<Position2D>(entity);
    const PixelBuffer* pixels = &art->spell_void_pixels;
    switch (spell.element) {
      case Element::Fire:
        pixels = &art->spell_fire_pixels;
        break;
      case Element::Volt:
        pixels = &art->spell_volt_pixels;
        break;
      case Element::Verdant:
        pixels = &art->spell_verdant_pixels;
        break;
      case Element::Void:
        pixels = &art->spell_void_pixels;
        break;
    }
    const int size = 10 + int(spell.tier) * 2;
    draw_sprite_pixels(buffer, *pixels, { position.x, position.y }, size, size, false, true);
  }
}

void draw_mana_fluid(hierro::World& world, PixelBuffer& buffer) {
  auto* art = world.try_resource<PixelArt>();
  if (!art || art->glow_pixels.width() <= 0) {
    return;
  }
  auto& registry = world.registry();
  const PixelBuffer& glow = art->glow_pixels;
  for (const auto entity : registry.view<const ManaParticle, const Position2D, const ManaPurity>()) {
    const auto& particle = registry.get<ManaParticle>(entity);
    if (!particle.active) {
      continue;
    }
    const auto& purity = registry.get<ManaPurity>(entity);
    const auto& position = registry.get<Position2D>(entity);
    const glm::ivec2 center = world_to_canvas({ position.x, position.y });
    const glm::vec4 tint = game::mana_color(purity.corruption);
    const int radius = 2 + int(std::min(particle.energy, 2.5f));
    for (int dy = -radius; dy <= radius; ++dy) {
      for (int dx = -radius; dx <= radius; ++dx) {
        const int gx = std::clamp((dx + radius) * glow.width() / (radius * 2 + 1), 0, glow.width() - 1);
        const int gy = std::clamp((dy + radius) * glow.height() / (radius * 2 + 1), 0, glow.height() - 1);
        const std::size_t index =
          (static_cast<std::size_t>(gy) * static_cast<std::size_t>(glow.width())
           + static_cast<std::size_t>(gx))
          * 4u;
        const float alpha = float(glow.pixels()[index + 3]) / 255.f;
        if (alpha <= 0.02f) {
          continue;
        }
        buffer.add(
          center.x + dx,
          center.y + dy,
          { tint.r, tint.g, tint.b, tint.a * alpha * 1.35f }
        );
      }
    }
  }
}

void draw_plants(hierro::World& world, PixelBuffer& buffer) {
  auto& registry = world.registry();
  for (const auto entity : registry.view<const PlantTag, const Position2D, const FractalPlant>()) {
    const auto& position = registry.get<Position2D>(entity);
    const auto& plant = registry.get<FractalPlant>(entity);
    const auto pixel = world_to_canvas({ position.x, position.y });
    uint32_t rng = uint32_t(entt::to_integral(entity)) * 1664525u + 1013904223u;
    const float growth = std::clamp(plant.growth, 0.f, 1.f);
    const float length = (4.f + growth * 8.f);
    draw_plant_branch(
      buffer,
      float(pixel.x),
      float(pixel.y),
      1.35f + random_unit(rng) * 0.2f,
      length,
      4,
      growth,
      rng
    );
    // A small luminous root ring keeps every plant readable at a glance.
    for (int i = 0; i < 9; ++i) {
      const float angle = float(i) / 9.f * 6.28318f;
      buffer.add(
        pixel.x + int(std::lround(std::cos(angle) * 4.f)),
        pixel.y + int(std::lround(std::sin(angle) * 2.f)),
        { 0.12f, 0.85f, 0.4f, 0.35f }
      );
    }
  }
}

void draw_sparks(PixelBuffer& buffer, const std::vector<PixelSpark>& sparks) {
  for (const auto& spark : sparks) {
    const float fade = std::clamp(spark.life / std::max(spark.max_life, 0.001f), 0.f, 1.f);
    glm::ivec2 center = world_to_canvas(spark.position);
    const int size = std::max(1, int(spark.size));
    const glm::vec4 color {
      spark.color.r,
      spark.color.g,
      spark.color.b,
      spark.color.a * fade,
    };
    for (int y = 0; y < size; ++y) {
      for (int x = 0; x < size; ++x) {
        if (spark.additive) {
          buffer.add(center.x + x, center.y + y, color);
        } else {
          buffer.blend(center.x + x, center.y + y, color);
        }
      }
    }
  }
}

} // namespace

glm::ivec2 world_to_canvas(glm::vec2 world) {
  return {
    int(std::lround((world.x + kCanvasWorldWidth * 0.5f) * kCanvasPixelsPerUnit)),
    int(std::lround((kCanvasWorldHeight * 0.5f - world.y) * kCanvasPixelsPerUnit)),
  };
}

glm::vec2 canvas_to_world(glm::ivec2 pixel) {
  return {
    float(pixel.x) / kCanvasPixelsPerUnit - kCanvasWorldWidth * 0.5f,
    kCanvasWorldHeight * 0.5f - float(pixel.y) / kCanvasPixelsPerUnit,
  };
}

hierro::Status create_pixel_canvas(hierro::ResourceManager& resources, PixelCanvas& canvas) {
  canvas.base = PixelBuffer(kCanvasWidth, kCanvasHeight);
  canvas.base.clear();
  paint_platform(canvas.base);
  canvas.frame = canvas.base;
  canvas.sparks.clear();
  ASSIGN_OR_RETURN(
    canvas.texture,
    resources.create_texture(
      "phantasmaria.arena.canvas",
      hierro::TextureDesc {
        .width = kCanvasWidth,
        .height = kCanvasHeight,
        .format = hierro::Format::eR8G8B8A8Srgb,
        .data = canvas.frame.data(),
        .filter = hierro::TextureFilter::eNearest,
      },
      false
    )
  );
  return hierro::Ok();
}

void step_pixel_sparks(hierro::World& world, PixelCanvas& canvas, float dt) {
  (void)world;
  const float clamped_dt = std::clamp(dt, 0.f, 0.05f);
  for (auto& spark : canvas.sparks) {
    spark.life -= clamped_dt;
    spark.velocity.y += spark.gravity * clamped_dt;
    spark.velocity *= std::max(0.f, 1.f - 1.8f * clamped_dt);
    spark.position += spark.velocity * clamped_dt;
  }
  std::erase_if(canvas.sparks, [](const PixelSpark& spark) { return spark.life <= 0.f; });
}

void redraw_pixel_canvas(hierro::World& world, PixelCanvas& canvas) {
  canvas.frame = canvas.base;
  auto& registry = world.registry();

  for (const auto entity : registry.view<const PlayerTag, const Position2D>()) {
    const auto& position = registry.get<Position2D>(entity);
    draw_shadow(canvas.frame, { position.x, position.y }, 1.0f, 0.58f);
  }
  for (const auto entity : registry.view<const Enemy, const Position2D>()) {
    if (registry.get<Enemy>(entity).dead) {
      continue;
    }
    const auto& position = registry.get<Position2D>(entity);
    draw_shadow(canvas.frame, { position.x, position.y }, 1.15f, 0.5f);
  }
  for (const auto entity : registry.view<const SpellProjectile, const Position2D>()) {
    if (registry.get<SpellProjectile>(entity).dead) {
      continue;
    }
    const auto& position = registry.get<Position2D>(entity);
    draw_shadow(canvas.frame, { position.x, position.y }, 0.42f, 0.35f);
  }
  draw_plants(world, canvas.frame);
  draw_mana_fluid(world, canvas.frame);
  draw_actor_sprites(world, canvas.frame);
  draw_sparks(canvas.frame, canvas.sparks);
}

void spawn_pixel_burst(
  hierro::World& world,
  glm::vec2 center,
  glm::vec4 color,
  int count,
  float speed,
  float gravity,
  float size
) {
  auto* canvas = world.try_resource<PixelCanvas>();
  if (!canvas) {
    return;
  }
  count = std::clamp(count, 0, 120);
  if (canvas->sparks.size() + std::size_t(count) > 2600u) {
    const std::size_t remove = canvas->sparks.size() + std::size_t(count) - 2600u;
    canvas->sparks.erase(canvas->sparks.begin(), canvas->sparks.begin() + std::ptrdiff_t(remove));
  }
  for (int i = 0; i < count; ++i) {
    const float angle = random_unit(canvas->random_state) * 6.2831853f;
    const float magnitude = speed * (0.18f + random_unit(canvas->random_state) * 0.95f);
    const float life = 0.28f + random_unit(canvas->random_state) * 0.72f;
    glm::vec4 tint = color;
    if (random_unit(canvas->random_state) > 0.76f) {
      tint = glm::vec4(1.f, 0.96f, 0.78f, color.a);
    } else if (random_unit(canvas->random_state) > 0.86f) {
      tint = glm::vec4(0.7f, 1.f, 1.f, color.a);
    }
    PixelSpark spark;
    spark.position = center;
    spark.velocity = {
      std::cos(angle) * magnitude,
      std::sin(angle) * magnitude * 0.75f,
    };
    spark.color = tint;
    spark.life = life;
    spark.max_life = life;
    spark.gravity = gravity;
    spark.size = uint8_t(std::max(1.f, size * (0.6f + random_unit(canvas->random_state) * 0.9f)));
    spark.additive = true;
    canvas->sparks.push_back(spark);
  }
}

} // namespace phantasmaria
