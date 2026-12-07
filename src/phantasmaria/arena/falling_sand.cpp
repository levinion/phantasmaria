#include "phantasmaria/arena/falling_sand.hpp"

#include "phantasmaria/core/game_types.hpp"
#include "phantasmaria/core/game_util.hpp"

#include <hierro/core/world.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace phantasmaria {
namespace {

uint32_t next_random(uint32_t& state) {
  state = state * 1664525u + 1013904223u;
  return state;
}

float random_unit(uint32_t& state) {
  return float(next_random(state) >> 8u) / 16777216.f;
}

uint8_t byte(float value) {
  return static_cast<uint8_t>(std::lround(std::clamp(value, 0.f, 1.f) * 255.f));
}

void swap_cells(FallingSand& sand, int ax, int ay, int bx, int by) {
  if (!sand.inside(ax, ay) || !sand.inside(bx, by)) {
    return;
  }
  const auto a = static_cast<std::size_t>(sand.index(ax, ay));
  const auto b = static_cast<std::size_t>(sand.index(bx, by));
  std::swap(sand.cells[a], sand.cells[b]);
  std::swap(sand.heat[a], sand.heat[b]);
  std::swap(sand.grain[a], sand.grain[b]);
}

void color_cell(FallingSand& sand, int x, int y, float elapsed) {
  const auto idx = static_cast<std::size_t>(sand.index(x, y));
  const auto cell = sand.cells[idx];
  const std::size_t pixel = idx * 4u;
  if (cell == SandCell::Empty || cell == SandCell::Solid) {
    sand.pixels[pixel + 0] = 0;
    sand.pixels[pixel + 1] = 0;
    sand.pixels[pixel + 2] = 0;
    sand.pixels[pixel + 3] = 0;
    return;
  }

  // Persistent per-grain variation (0..1) eliminates noisy frame-to-frame flicker.
  const float g = float(sand.grain[idx]) / 255.f;
  const bool top_exposed = sand.at(x, y - 1) == SandCell::Empty;
  const bool near_surface = top_exposed || sand.at(x, y - 2) == SandCell::Empty;
  const bool left_exposed = sand.at(x - 1, y) == SandCell::Empty;
  const bool right_exposed = sand.at(x + 1, y) == SandCell::Empty;

  glm::vec3 color { 0.45f, 0.42f, 0.46f };
  float alpha = 1.f;

  switch (cell) {
    case SandCell::Sand: {
      // ONI-clean weathered slate/sandstone grains with subtle depth AO and cool moonlight rim.
      const glm::vec3 dark_grain { 0.25f, 0.27f, 0.36f };
      const glm::vec3 warm_grain { 0.48f, 0.44f, 0.47f };
      color = glm::mix(dark_grain, warm_grain, 0.25f + g * 0.75f);
      if (top_exposed) {
        // Cool moonlit rim on surface grains
        color = glm::mix(color, glm::vec3(0.62f, 0.72f, 0.86f), 0.42f);
      } else if (near_surface) {
        color *= 1.06f;
      } else {
        // Subtle buried ambient occlusion
        color *= 0.78f;
      }
      if (left_exposed) {
        color += glm::vec3(0.05f, 0.07f, 0.11f);
      } else if (right_exposed) {
        color *= 0.88f;
      }
      alpha = 0.96f;
      break;
    }
    case SandCell::Ember: {
      const float h = std::clamp(sand.heat[idx] / 2.5f, 0.f, 1.f);
      const float flicker = 0.88f + 0.12f * std::sin(elapsed * 14.f + g * 24.f);
      const glm::vec3 cool_coal { 0.42f, 0.14f, 0.16f };
      const glm::vec3 hot_gold { 1.f, 0.78f, 0.32f };
      color = glm::mix(cool_coal, hot_gold, std::pow(h, 0.72f)) * flicker;
      alpha = 0.88f + h * 0.12f;
      break;
    }
    case SandCell::Ash: {
      const glm::vec3 deep_ash { 0.14f, 0.15f, 0.21f };
      const glm::vec3 pale_ash { 0.27f, 0.28f, 0.35f };
      color = glm::mix(deep_ash, pale_ash, g);
      if (top_exposed) {
        color += glm::vec3(0.06f, 0.08f, 0.12f);
      }
      alpha = 0.92f;
      break;
    }
    case SandCell::LiquidMana: {
      const float shimmer = 0.5f + 0.5f * std::sin(elapsed * 3.8f + float(x) * 0.32f + g * 6.28f);
      const glm::vec3 deep_mana { 0.10f, 0.56f, 0.78f };
      const glm::vec3 bright_mana { 0.48f, 0.95f, 1.0f };
      color = glm::mix(deep_mana, bright_mana, 0.32f + shimmer * 0.45f);
      if (top_exposed) {
        color = glm::mix(color, glm::vec3(0.84f, 0.99f, 1.0f), 0.55f);
        alpha = 0.92f;
      } else {
        alpha = 0.74f;
      }
      break;
    }
    default:
      break;
  }

  sand.pixels[pixel + 0] = byte(color.r);
  sand.pixels[pixel + 1] = byte(color.g);
  sand.pixels[pixel + 2] = byte(color.b);
  sand.pixels[pixel + 3] = byte(alpha);
}

} // namespace

glm::ivec2 falling_sand_cell(glm::vec2 world_render) {
  const int x = std::clamp(int(world_render.x / kSandPageWidth * kSandWidth), 0, kSandWidth - 1);
  const int y = std::clamp(int(world_render.y / kSandPageHeight * kSandHeight), 0, kSandHeight - 1);
  return { x, y };
}

glm::vec2 falling_sand_world(glm::ivec2 cell) {
  return {
    (float(cell.x) + 0.5f) / kSandWidth * kSandPageWidth,
    (float(cell.y) + 0.5f) / kSandHeight * kSandPageHeight,
  };
}

hierro::Status create_falling_sand(hierro::ResourceManager& resources, FallingSand& sand) {
  const auto total = static_cast<std::size_t>(kSandWidth * kSandHeight);
  sand.cells.assign(total, SandCell::Empty);
  sand.heat.assign(total, 0.f);
  sand.grain.assign(total, 128u);
  sand.pixels.assign(total * 4u, 0u);
  ASSIGN_OR_RETURN(
    sand.texture,
    resources.create_texture(
      "phantasmaria.falling_sand",
      hierro::TextureDesc {
        .width = kSandWidth,
        .height = kSandHeight,
        .format = hierro::Format::eR8G8B8A8Srgb,
        .data = sand.pixels.data(),
        .filter = hierro::TextureFilter::eNearest,
      },
      false
    )
  );
  return hierro::Ok();
}

void falling_sand_add_solid_rect(
  FallingSand& sand,
  float center_x,
  float center_y,
  float width,
  float height
) {
  const int left = std::clamp(int((center_x - width * 0.5f) / kSandPageWidth * kSandWidth), 0, kSandWidth);
  const int right = std::clamp(int((center_x + width * 0.5f) / kSandPageWidth * kSandWidth), 0, kSandWidth);
  const int top = std::clamp(int((center_y - height * 0.5f) / kSandPageHeight * kSandHeight), 0, kSandHeight);
  const int bottom = std::clamp(int((center_y + height * 0.5f) / kSandPageHeight * kSandHeight), 0, kSandHeight);
  for (int y = top; y < bottom; ++y) {
    for (int x = left; x < right; ++x) {
      sand.set(x, y, SandCell::Solid);
    }
  }
}

void falling_sand_seed_piles(FallingSand& sand) {
  uint32_t rng = 0x51ed270bu;
  const auto next_grain = [&]() -> uint8_t {
    return static_cast<uint8_t>(next_random(rng) >> 24u);
  };
  const auto pile = [&](float center_x, float top_y, int half_width, int max_height, SandCell cell) {
    const auto base = falling_sand_cell({ center_x, top_y });
    for (int ox = -half_width; ox <= half_width; ++ox) {
      const float norm = float(ox) / float(std::max(half_width, 1));
      const float bell = std::max(0.f, 1.f - norm * norm);
      const int col_height = std::max(1, int(std::round(bell * float(max_height))));
      for (int oy = 1; oy <= col_height; ++oy) {
        const int px = base.x + ox;
        const int py = base.y - oy;
        if (sand.inside(px, py) && sand.at(px, py) == SandCell::Empty) {
          sand.set(px, py, cell, 0.f, next_grain());
        }
      }
    }
  };

  // Placed directly on actual platform top edges (aligned with Y-down kPlatforms).
  pile(240.f, 531.f, 18, 8, SandCell::Sand);
  pile(760.f, 471.f, 15, 7, SandCell::Sand);
  pile(1065.f, 391.f, 14, 6, SandCell::Sand);
  pile(456.f, 305.f, 13, 6, SandCell::Sand);
  pile(895.f, 213.f, 15, 7, SandCell::Sand);
  pile(560.f, 90.f, 20, 7, SandCell::Sand);

  // Weathered dust drifts and shallow luminous mana pools on the main ground slab (top Y = 640).
  pile(180.f, 640.f, 26, 11, SandCell::Sand);
  pile(1080.f, 640.f, 28, 12, SandCell::Sand);
  pile(510.f, 640.f, 22, 4, SandCell::LiquidMana);
  pile(820.f, 640.f, 18, 3, SandCell::LiquidMana);
}

void falling_sand_update(hierro::World& world, FallingSand& sand, float delta_seconds) {
  const int steps = std::clamp(int(delta_seconds / (1.f / 120.f)), 1, 3);
  for (int step = 0; step < steps; ++step) {
    for (int y = kSandHeight - 1; y >= 0; --y) {
      const bool scan_right = ((y + step) & 1) == 0;
      for (int offset = 0; offset < kSandWidth; ++offset) {
        const int x = scan_right ? offset : kSandWidth - 1 - offset;
        const auto cell = sand.at(x, y);
        if (cell == SandCell::Empty || cell == SandCell::Solid) {
          continue;
        }
        if (cell == SandCell::LiquidMana) {
          if (sand.at(x, y + 1) == SandCell::Empty) {
            swap_cells(sand, x, y, x, y + 1);
            continue;
          }
          const bool left_diag = sand.at(x - 1, y + 1) == SandCell::Empty;
          const bool right_diag = sand.at(x + 1, y + 1) == SandCell::Empty;
          if (left_diag || right_diag) {
            const int target = left_diag && (!right_diag || random_unit(sand.random_state) < 0.5f)
              ? x - 1
              : x + 1;
            swap_cells(sand, x, y, target, y + 1);
            continue;
          }
          const bool left = sand.at(x - 1, y) == SandCell::Empty;
          const bool right = sand.at(x + 1, y) == SandCell::Empty;
          if (left || right) {
            const int target = left && (!right || random_unit(sand.random_state) < 0.5f)
              ? x - 1
              : x + 1;
            swap_cells(sand, x, y, target, y);
          }
          continue;
        }
        if (cell == SandCell::Ember) {
          const auto idx = static_cast<std::size_t>(sand.index(x, y));
          sand.heat[idx] -= delta_seconds * 0.45f;
          if (sand.heat[idx] <= 0.f) {
            sand.cells[idx] = SandCell::Ash;
          }
        }
        if (sand.at(x, y + 1) == SandCell::Empty) {
          swap_cells(sand, x, y, x, y + 1);
        } else {
          const bool can_left = sand.at(x - 1, y + 1) == SandCell::Empty
            && sand.at(x - 1, y) == SandCell::Empty;
          const bool can_right = sand.at(x + 1, y + 1) == SandCell::Empty
            && sand.at(x + 1, y) == SandCell::Empty;
          if (can_left && can_right) {
            const int target = random_unit(sand.random_state) < 0.5f ? x - 1 : x + 1;
            swap_cells(sand, x, y, target, y + 1);
          } else if (can_left) {
            swap_cells(sand, x, y, x - 1, y + 1);
          } else if (can_right) {
            swap_cells(sand, x, y, x + 1, y + 1);
          } else if (
            cell == SandCell::Sand && sand.at(x, y + 1) == SandCell::LiquidMana
            && random_unit(sand.random_state) < 0.16f
          ) {
            swap_cells(sand, x, y, x, y + 1);
          }
        }
      }
    }
  }

  // A nearby bath of liquid mana slowly condenses into live mana particles.
  if (const auto player = game::find_player(world); player != entt::null) {
    if (auto* position = world.registry().try_get<Position2D>(player); position) {
      const glm::vec2 render = render_from_logic({ position->x, position->y });
      const auto cell = falling_sand_cell(render);
      int liquid = 0;
      for (int oy = -3; oy <= 3; ++oy) {
        for (int ox = -3; ox <= 3; ++ox) {
          if (sand.at(cell.x + ox, cell.y + oy) == SandCell::LiquidMana) {
            ++liquid;
          }
        }
      }
      if (liquid > 0 && random_unit(sand.random_state) < 0.24f) {
        game::spawn_mana(world, position->x, position->y, 0.25f, 0.02f, 0.f, 0.7f);
      }
    }
  }
}

void falling_sand_blast(FallingSand& sand, glm::vec2 center, float radius) {
  const auto cell = falling_sand_cell(center);
  const int cell_radius = std::max(1, int(radius / (kSandPageWidth / float(kSandWidth))));
  for (int oy = -cell_radius; oy <= cell_radius; ++oy) {
    for (int ox = -cell_radius; ox <= cell_radius; ++ox) {
      if (ox * ox + oy * oy > cell_radius * cell_radius) {
        continue;
      }
      const int x = cell.x + ox;
      const int y = cell.y + oy;
      if (!sand.inside(x, y)) {
        continue;
      }
      const auto current = sand.at(x, y);
      if (current == SandCell::Solid || current == SandCell::Empty) {
        continue;
      }
      const float roll = random_unit(sand.random_state);
      const uint8_t grain = static_cast<uint8_t>(next_random(sand.random_state) >> 24u);
      if (roll < 0.20f) {
        sand.set(x, y, SandCell::LiquidMana, 0.f, grain);
      } else if (roll < 0.52f) {
        sand.set(x, y, SandCell::Ember, 2.5f, grain);
      } else if (roll < 0.78f) {
        sand.set(x, y, SandCell::Empty, 0.f, grain);
      } else {
        sand.set(x, y, SandCell::Ash, 0.f, grain);
      }
    }
  }
}

void falling_sand_sprinkle(
  FallingSand& sand,
  glm::vec2 center,
  float radius,
  SandCell cell,
  int count,
  float heat_value
) {
  const auto base = falling_sand_cell(center);
  const int rad = std::max(1, int(radius / (kSandPageWidth / float(kSandWidth))));
  for (int i = 0; i < count; ++i) {
    const float angle = random_unit(sand.random_state) * 6.2831853f;
    const float dist = std::sqrt(random_unit(sand.random_state)) * float(rad);
    const int x = base.x + int(std::round(std::cos(angle) * dist));
    const int y = base.y + int(std::round(std::sin(angle) * dist));
    if (sand.inside(x, y) && sand.at(x, y) == SandCell::Empty) {
      const uint8_t grain = static_cast<uint8_t>(next_random(sand.random_state) >> 24u);
      sand.set(x, y, cell, heat_value, grain);
    }
  }
}

void falling_sand_upload(hierro::ResourceManager& resources, FallingSand& sand, float elapsed) {
  for (int y = 0; y < kSandHeight; ++y) {
    for (int x = 0; x < kSandWidth; ++x) {
      color_cell(sand, x, y, elapsed);
    }
  }
  if (sand.texture.valid()) {
    (void)resources.update_texture(sand.texture, sand.pixels);
  }
}

} // namespace phantasmaria
