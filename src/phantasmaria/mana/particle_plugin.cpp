#include "phantasmaria/mana/particle_plugin.hpp"

#include "phantasmaria/core/game_types.hpp"
#include "phantasmaria/core/game_util.hpp"
#include "phantasmaria/arena/arena_plugin.hpp"

#include <hierro/core/app.hpp>
#include <hierro/core/debug_panel.hpp>
#include <hierro/core/task_pool.hpp>
#include <hierro/core/time.hpp>
#include <hierro/core/world.hpp>
#include <hierro/scene2d/components_2d.hpp>

#include <algorithm>
#include <cmath>

namespace phantasmaria {
namespace {

void fill_grid(hierro::World& world) {
  auto* grid = world.try_resource<ManaGrid>();
  if (!grid) {
    return;
  }
  grid->clear();
  auto& registry = world.registry();
  for (const auto entity : registry.view<ManaParticle, Position2D>()) {
    auto& particle = registry.get<ManaParticle>(entity);
    if (!particle.active) {
      continue;
    }
    auto& position = registry.get<Position2D>(entity);
    const uint32_t index = static_cast<uint32_t>(grid->refs.size());
    grid->refs.push_back(ParticleRef { entity });
    grid->insert(index, position.x, position.y);
  }
}

struct ParticleRuntime {
  Position2D* position = nullptr;
  Velocity2D* velocity = nullptr;
  ManaParticle* particle = nullptr;
  ManaPurity* purity = nullptr;
};

std::vector<ParticleRuntime> build_runtime(hierro::World& world, const ManaGrid& grid) {
  std::vector<ParticleRuntime> runtime(grid.refs.size());
  auto& registry = world.registry();
  for (std::size_t i = 0; i < grid.refs.size(); ++i) {
    const auto entity = grid.refs[i].entity;
    if (entity == entt::null || !registry.valid(entity)) {
      continue;
    }
    runtime[i] = ParticleRuntime {
      .position = registry.try_get<Position2D>(entity),
      .velocity = registry.try_get<Velocity2D>(entity),
      .particle = registry.try_get<ManaParticle>(entity),
      .purity = registry.try_get<ManaPurity>(entity),
    };
  }
  return runtime;
}

void step_particles(hierro::World& world) {
  auto* grid = world.try_resource<ManaGrid>();
  auto* tuning = world.try_resource<ParticleTuning>();
  auto* time = world.try_resource<hierro::Time>();
  if (!grid || !tuning || !time) {
    return;
  }
  const float dt = std::max(time->delta_seconds, 0.f);
  if (dt <= 0.f) {
    return;
  }
  const float sigma = std::max(tuning->sigma, 0.01f);
  const float epsilon = std::max(tuning->epsilon, 0.001f);
  const float sigma_sq = sigma * sigma;
  const int radius = std::max(tuning->radius, 0);
  const float G = tuning->G;
  const auto runtime = build_runtime(world, *grid);

  hierro::default_task_pool().parallel_for(
    runtime.size(),
    48,
    [&](std::size_t begin, std::size_t end) {
      for (std::size_t index = begin; index < end; ++index) {
        const auto& current = runtime[index];
        if (!current.particle || !current.position || !current.velocity || !current.particle->active) {
          continue;
        }
        float ax = 0.f;
        float ay = 0.f;
        const float current_x = current.position->x;
        const float current_y = current.position->y;
        const float current_energy = current.particle->energy;
        grid->for_neighbors(current_x, current_y, radius, [&](uint32_t other_index) {
          if (other_index == index || other_index >= runtime.size()) {
            return;
          }
          const auto& other = runtime[other_index];
          if (!other.particle || !other.position || !other.particle->active) {
            return;
          }
          const float dx = other.position->x - current_x;
          const float dy = other.position->y - current_y;
          const float distance_sq = dx * dx + dy * dy;
          if (distance_sq < 1e-8f) {
            return;
          }
          const float distance = std::max(std::sqrt(distance_sq), epsilon);
          const float force = G * current_energy * other.particle->energy
            / (distance * distance) * (1.f - sigma_sq / (distance * distance));
          const float clamped = std::max(-120.f, std::min(120.f, force));
          ax += clamped * dx / distance;
          ay += clamped * dy / distance;
        });
        current.velocity->vx += ax * dt;
        current.velocity->vy += ay * dt;
        const float damping = std::exp(-tuning->damping * dt);
        current.velocity->vx *= damping;
        current.velocity->vy *= damping;
        const float speed = std::sqrt(
          current.velocity->vx * current.velocity->vx
          + current.velocity->vy * current.velocity->vy
        );
        if (speed > tuning->max_v) {
          const float scale = tuning->max_v / speed;
          current.velocity->vx *= scale;
          current.velocity->vy *= scale;
        }
      }
    }
  );
}

void move_and_animate(hierro::World& world) {
  auto* time = world.try_resource<hierro::Time>();
  if (!time) {
    return;
  }
  const float dt = std::max(time->delta_seconds, 0.f);
  const float elapsed = float(time->elapsed_seconds);
  auto& registry = world.registry();
  auto* session = world.try_resource<ChantSession>();
  const auto player_entity = game::find_player(world);
  glm::vec2 player_position { 0.f, 0.f };
  bool has_player_position = false;
  if (player_entity != entt::null) {
    if (auto* position = registry.try_get<Position2D>(player_entity); position) {
      player_position = { position->x, position->y };
      has_player_position = true;
    }
  }
  const bool chanting = session && session->active && has_player_position;
  const float chant_tier = session ? float(std::max(session->tier, 1)) : 1.f;

  for (const auto entity : registry.view<ManaParticle, Position2D, Velocity2D, ManaPurity>()) {
    auto& particle = registry.get<ManaParticle>(entity);
    if (!particle.active) {
      continue;
    }
    auto& position = registry.get<Position2D>(entity);
    auto& velocity = registry.get<Velocity2D>(entity);
    position.x += velocity.vx * dt;
    position.y += velocity.vy * dt;
    particle.age += dt;
    if (position.x < -kArenaHalfX + 0.25f) {
      position.x = -kArenaHalfX + 0.25f;
      velocity.vx = std::abs(velocity.vx) * 0.55f;
    } else if (position.x > kArenaHalfX - 0.25f) {
      position.x = kArenaHalfX - 0.25f;
      velocity.vx = -std::abs(velocity.vx) * 0.55f;
    }
    if (position.y < -kArenaHalfZ + 0.25f) {
      position.y = -kArenaHalfZ + 0.25f;
      velocity.vy = std::abs(velocity.vy) * 0.55f;
    } else if (position.y > kArenaHalfZ - 0.25f) {
      position.y = kArenaHalfZ - 0.25f;
      velocity.vy = -std::abs(velocity.vy) * 0.55f;
    }
    if (chanting) {
      const float dx = position.x - player_position.x;
      const float dy = position.y - player_position.y;
      if (dx * dx + dy * dy < 7.5f * 7.5f) {
        particle.lift = std::max(particle.lift, 0.1f + 0.16f * chant_tier);
      }
    }
    particle.lift *= std::exp(-0.72f * dt);
    const float phase = elapsed * 2.15f + particle.seed * game::kTau;
    if (auto* offset = registry.try_get<RenderOffset2D>(entity); offset) {
      const float orbit = particle.lift * 0.48f;
      offset->x = std::cos(phase * 1.37f) * orbit;
      offset->y = std::sin(phase * 1.37f) * orbit;
      offset->height = 0.07f + std::sin(phase) * 0.10f + particle.lift;
    }
    if (auto* scale = registry.try_get<VisualScale>(entity); scale) {
      const float pulse = 1.f + std::sin(phase * 1.6f) * 0.12f;
      scale->value = (0.42f + particle.energy * 0.12f) * pulse;
    }
    if (auto* purity = registry.try_get<ManaPurity>(entity); purity) {
      if (auto* sprite = registry.try_get<hierro::Sprite>(entity); sprite) {
        sprite->color = game::mana_color(purity->corruption);
        sprite->visible = false;
      }
    }
    if (particle.age > 70.f) {
      // Very old free mana condenses back into the wellsprings over time.
      particle.energy -= dt * 0.12f;
      if (particle.energy <= 0.f) {
        particle.active = false;
        if (auto* pool = world.try_resource<ManaPool>(); pool && pool->active > 0) {
          --pool->active;
        }
        if (auto* sprite = registry.try_get<hierro::Sprite>(entity); sprite) {
          sprite->visible = false;
        }
      }
    }
  }
}

} // namespace

std::string_view ParticlePlugin::name() const {
  return "phantasmaria_particles";
}

std::vector<hierro::PluginId> ParticlePlugin::requires_plugins() const {
  return { hierro::plugin_id<ArenaPlugin>() };
}

hierro::Status ParticlePlugin::build(hierro::App& app) {
  app.world().ensure_resource<ParticleTuning>();
  app.world().ensure_resource<ManaGrid>();
  app.world().ensure_resource<ManaPool>();

  app.add_system(
    hierro::Stage::Startup,
    [](hierro::World& world) -> hierro::Status {
      auto* assets = world.try_resource<ArenaAssets>();
      if (!assets || !assets->glow.valid()) {
        return hierro::FailedPrecondition("particle pool requires generated pixel art");
      }
      auto& registry = world.registry();
      auto& pool = world.ensure_resource<ManaPool>();
      pool.entities.reserve(kMaxManaParticles);
      for (std::size_t index = 0; index < kMaxManaParticles; ++index) {
        const auto entity = world.spawn(
          Position2D {},
          Velocity2D {},
          RenderOffset2D {},
          VisualScale { 0.62f },
          hierro::Transform2d {},
          hierro::Sprite {
            .texture = assets->glow,
            .size = { 0.38f, 0.38f },
            .color = { 0.14f, 1.0f, 1.22f, 0.115f },
            .z_order = 18.f,
            .flip_y = true,
            .visible = false,
            .blend = hierro::BlendMode::eAdditive,
          },
          ManaParticle {},
          ManaPurity {}
        );
        pool.entities.push_back(entity);
      }
      pool.cursor = 0;
      pool.active = 0;
      game::seed_mana_field(world);

      hierro::register_debug_panel_if_present(
        world,
        "Particle",
        -9,
        true,
        [](hierro::World& current, hierro::DebugUi& ui) {
          auto* tuning = current.try_resource<ParticleTuning>();
          if (!tuning) {
            ui.text_muted("particle tuning unavailable");
            return;
          }
          ui.text("Lennard-Jones mana fluid");
          ui.slider_float("sigma", tuning->sigma, 0.05f, 3.f);
          ui.slider_float("G", tuning->G, 0.f, 18.f);
          ui.slider_float("epsilon", tuning->epsilon, 0.001f, 1.f);
          ui.slider_int("radius", tuning->radius, 0, 6);
          ui.slider_float("max_v", tuning->max_v, 0.5f, 30.f);
          ui.slider_float("damping", tuning->damping, 0.f, 5.f);
          if (ui.button("reset particle field")) {
            game::reset_mana_field(current);
            game::seed_mana_field(current);
          }
          if (auto* pool = current.try_resource<ManaPool>(); pool) {
            ui.text(game::format("active particles: %u / %zu", pool->active, kMaxManaParticles));
          }
        }
      );
      (void)registry;
      return hierro::Ok();
    }
  );

  app.add_system(hierro::Stage::PreUpdate, [](hierro::World& world) { fill_grid(world); });
  app.add_system(hierro::Stage::Update, [](hierro::World& world) { step_particles(world); });
  app.add_system(hierro::Stage::Update, [](hierro::World& world) { move_and_animate(world); });

  return hierro::Ok();
}

} // namespace phantasmaria
