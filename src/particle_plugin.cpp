#include "phantasmaria/particle_plugin.hpp"

#include "phantasmaria/game_types.hpp"
#include "phantasmaria/game_util.hpp"

#include <hierro/core/app.hpp>
#include <hierro/core/debug_panel.hpp>
#include <hierro/core/task_pool.hpp>
#include <hierro/core/time.hpp>
#include <hierro/core/world.hpp>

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
  const double elapsed = time->elapsed_seconds;
  auto& registry = world.registry();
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
    if (auto* height = registry.try_get<VisualHeight>(entity); height) {
      height->value = 0.25f
        + std::sin(float(elapsed) * 2.1f + particle.seed * game::kTau) * 0.035f;
    }
    if (auto* scale = registry.try_get<VisualScale>(entity); scale) {
      const float pulse = 1.f + std::sin(float(elapsed) * 3.4f + particle.seed * game::kTau) * 0.12f;
      scale->value = (0.105f + particle.energy * 0.026f) * pulse;
    }
    if (particle.age > 70.f) {
      // Very old free mana condenses back into the wellsprings over time.
      particle.energy -= dt * 0.12f;
      if (particle.energy <= 0.f) {
        particle.active = false;
        if (auto* pool = world.try_resource<ManaPool>(); pool && pool->active > 0) {
          --pool->active;
        }
        if (auto* renderer = registry.try_get<hierro::MeshRenderer>(entity); renderer) {
          renderer->visible = false;
        }
        world.mark_changed<hierro::MeshRenderer>(entity);
      }
    }
  }
}

} // namespace

std::string_view ParticlePlugin::name() const {
  return "phantasmaria_particles";
}

hierro::Status ParticlePlugin::build(hierro::App& app) {
  app.world().ensure_resource<ParticleTuning>();
  app.world().ensure_resource<ManaGrid>();
  app.world().ensure_resource<ManaPool>();

  app.add_system(
    hierro::Stage::Startup,
    [](hierro::World& world) -> hierro::Status {
      auto* assets = world.try_resource<ArenaAssets>();
      if (!assets || !assets->sphere.valid()) {
        return hierro::FailedPrecondition("particle pool requires arena meshes");
      }
      auto& registry = world.registry();
      auto& pool = world.ensure_resource<ManaPool>();
      pool.entities.reserve(kMaxManaParticles);
      for (std::size_t index = 0; index < kMaxManaParticles; ++index) {
        const auto entity = world.spawn(
          Position2D {},
          Velocity2D {},
          VisualHeight { 0.25f },
          VisualScale { 0.15f },
          hierro::Transform::from_xyz(0.f, 0.25f, 0.f),
          hierro::MeshRenderer { assets->sphere, assets->mana[0], false },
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
