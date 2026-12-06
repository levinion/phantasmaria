#include "phantasmaria/mana_plugin.hpp"

#include "phantasmaria/game_types.hpp"
#include "phantasmaria/game_util.hpp"

#include <hierro/core/app.hpp>
#include <hierro/core/debug_panel.hpp>
#include <hierro/core/parallel.hpp>
#include <hierro/core/task_pool.hpp>
#include <hierro/core/time.hpp>
#include <hierro/core/world.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace phantasmaria {
namespace {

struct WellSample {
  float x = 0.f;
  float y = 0.f;
  float intensity = 1.f;
  float radius = 3.f;
};

struct ParticleRuntime {
  Position2D* position = nullptr;
  Velocity2D* velocity = nullptr;
  ManaParticle* particle = nullptr;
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
    };
  }
  return runtime;
}

void step_mana_wells(hierro::World& world) {
  auto* grid = world.try_resource<ManaGrid>();
  auto* tuning = world.try_resource<ManaTuning>();
  auto* time = world.try_resource<hierro::Time>();
  if (!grid || !tuning || !time) {
    return;
  }
  const float dt = std::max(time->delta_seconds, 0.f);
  if (dt <= 0.f) {
    return;
  }
  std::vector<WellSample> wells;
  auto& registry = world.registry();
  for (const auto entity : registry.view<const ManaWell, const Position2D>()) {
    const auto& well = registry.get<ManaWell>(entity);
    const auto& position = registry.get<Position2D>(entity);
    wells.push_back(
      WellSample {
        .x = position.x,
        .y = position.y,
        .intensity = well.intensity,
        .radius = well.capture_radius,
      }
    );
  }
  if (wells.empty()) {
    return;
  }

  const float sigma = std::max(tuning->sigma, 0.01f);
  const float epsilon = std::max(tuning->epsilon, 0.001f);
  const float G = tuning->G * tuning->well_pull;
  const float reach_scale = 1.f + 0.04f * float(std::max(tuning->radius, 0));
  const auto runtime = build_runtime(world, *grid);
  hierro::default_task_pool().parallel_for(
    runtime.size(),
    48,
    [&](std::size_t begin, std::size_t end) {
      for (std::size_t index = begin; index < end; ++index) {
        const auto& ref = runtime[index];
        if (!ref.particle || !ref.position || !ref.velocity || !ref.particle->active) {
          continue;
        }
        float ax = 0.f;
        float ay = 0.f;
        for (const auto& well : wells) {
          const float dx = ref.position->x - well.x;
          const float dy = ref.position->y - well.y;
          const float distance_sq = dx * dx + dy * dy;
          const float distance = std::sqrt(distance_sq);
          if (distance > well.radius * reach_scale || distance < 0.001f) {
            continue;
          }
          const float safe_distance = std::max(distance, epsilon);
          const float shoulder = 1.f - (sigma / safe_distance) * (sigma / safe_distance);
          float force = -G * well.intensity * ref.particle->energy
            / (safe_distance * safe_distance) * shoulder;
          force = std::max(-90.f, std::min(90.f, force));
          ax += force * dx / safe_distance;
          ay += force * dy / safe_distance;
          if (tuning->swirl > 0.f) {
            const float falloff = 1.f - std::min(1.f, distance / well.radius);
            const float swirl = tuning->swirl * well.intensity * (0.25f + falloff * 0.75f);
            ax += -dy / safe_distance * swirl;
            ay += dx / safe_distance * swirl;
          }
        }
        ref.velocity->vx += ax * dt;
        ref.velocity->vy += ay * dt;
      }
    }
  );
}

void step_mana_producers(hierro::World& world) {
  auto* grid = world.try_resource<ManaGrid>();
  auto* pool = world.try_resource<ManaPool>();
  auto* time = world.try_resource<hierro::Time>();
  if (!grid || !pool || !time) {
    return;
  }
  const float dt = std::max(time->delta_seconds, 0.f);
  if (dt <= 0.f) {
    return;
  }
  auto& registry = world.registry();
  for (const auto entity : registry.view<ManaProducer, Position2D>()) {
    auto& producer = registry.get<ManaProducer>(entity);
    auto& position = registry.get<Position2D>(entity);
    float sum_energy = 0.f;
    int cells = 0;
    grid->for_neighbors(position.x, position.y, std::max(producer.radius, 0), [&](uint32_t index) {
      if (index >= grid->refs.size()) {
        return;
      }
      auto* particle = registry.try_get<ManaParticle>(grid->refs[index].entity);
      if (particle && particle->active) {
        sum_energy += particle->energy;
      }
    });
    const int span = std::max(producer.radius, 0) * 2 + 1;
    cells = span * span;
    const float density = sum_energy / float(std::max(cells, 1));
    if (density >= producer.density) {
      producer.stock = 0.f;
      continue;
    }
    if (pool->active >= kMaxManaParticles) {
      producer.stock = 0.f;
      continue;
    }
    producer.stock += producer.speed * dt;
    const int spawn_count = int(std::floor(producer.stock));
    for (int i = 0; i < spawn_count && pool->active < kMaxManaParticles; ++i) {
      const float angle = game::rand01(world) * game::kTau;
      const float radius = 0.15f + game::rand01(world) * 0.35f;
      game::spawn_mana(
        world,
        position.x + std::cos(angle) * radius,
        position.y + std::sin(angle) * radius,
        1.25f + game::rand01(world) * 0.55f,
        0.f,
        std::cos(angle) * 1.2f,
        std::sin(angle) * 1.2f
      );
    }
    producer.stock -= float(spawn_count);
  }
}

void update_player_mana(hierro::World& world) {
  auto* tuning = world.try_resource<ManaTuning>();
  auto* grid = world.try_resource<ManaGrid>();
  auto* time = world.try_resource<hierro::Time>();
  auto& registry = world.registry();
  const auto player_entity = game::find_player(world);
  if (player_entity == entt::null) {
    return;
  }
  auto* player = registry.try_get<Player>(player_entity);
  auto* mana = registry.try_get<PlayerMana>(player_entity);
  auto* position = registry.try_get<Position2D>(player_entity);
  auto* well = registry.try_get<ManaWell>(player_entity);
  if (!player || !mana || !position || !well) {
    return;
  }
  *mana = game::sample_player_mana(world, { position->x, position->y }, well->capture_radius);
  player->corruption = mana->corruption;

  if (tuning && grid && time && tuning->corruption_rate > 0.f) {
    const float rate = tuning->corruption_rate * 3.6f * std::max(time->delta_seconds, 0.f);
    auto* assets = world.try_resource<ArenaAssets>();
    for (const auto& ref : grid->refs) {
      auto* purity = registry.try_get<ManaPurity>(ref.entity);
      auto* particle = registry.try_get<ManaParticle>(ref.entity);
      if (!purity || !particle || !particle->active) {
        continue;
      }
      purity->corruption = std::min(1.f, purity->corruption + rate);
      if (assets) {
        const int bucket = purity->corruption < 0.12f ? 0
          : (purity->corruption < 0.42f ? 1 : (purity->corruption < 0.72f ? 2 : 3));
        if (auto* renderer = registry.try_get<hierro::MeshRenderer>(ref.entity); renderer) {
          const auto wanted = assets->mana[static_cast<std::size_t>(bucket)];
          if (renderer->material != wanted) {
            renderer->material = wanted;
            world.mark_changed<hierro::MeshRenderer>(ref.entity);
          }
        }
      }
    }
  }
}

} // namespace

std::string_view ManaPlugin::name() const {
  return "phantasmaria_mana";
}

hierro::Status ManaPlugin::build(hierro::App& app) {
  app.world().ensure_resource<ManaTuning>();

  app.add_system(hierro::Stage::Startup, [](hierro::World& world) {
    hierro::register_debug_panel_if_present(
      world,
      "Mana",
      -10,
      true,
      [](hierro::World& current, hierro::DebugUi& ui) {
        auto* tuning = current.try_resource<ManaTuning>();
        if (!tuning) {
          ui.text_muted("mana tuning unavailable");
          return;
        }
        ui.text("ManaWell attraction field");
        ui.slider_float("sigma", tuning->sigma, 0.05f, 3.f);
        ui.slider_float("G", tuning->G, 0.f, 18.f);
        ui.slider_float("epsilon", tuning->epsilon, 0.001f, 1.f);
        ui.slider_int("radius", tuning->radius, 0, 6);
        ui.slider_float("well_pull", tuning->well_pull, 0.f, 4.f);
        ui.slider_float("swirl", tuning->swirl, 0.f, 4.f);
        ui.slider_float("energy_scale", tuning->energy_scale, 0.1f, 4.f);
        ui.slider_float("corruption_rate", tuning->corruption_rate, 0.f, 0.2f);
        if (ui.button("reset mana field")) {
          game::reset_mana_field(current);
          game::seed_mana_field(current);
        }
        if (auto* pool = current.try_resource<ManaPool>(); pool) {
          ui.text(game::format("active particles: %u / %zu", pool->active, kMaxManaParticles));
        }
        if (auto* grid = current.try_resource<ManaGrid>(); grid) {
          ui.text(game::format("physics refs: %zu", grid->refs.size()));
        }
      }
    );
  });

  app.add_system(hierro::Stage::Update, [](hierro::World& world) { step_mana_wells(world); });
  app.add_system(hierro::Stage::Update, [](hierro::World& world) { step_mana_producers(world); });
  app.add_system(hierro::Stage::Update, [](hierro::World& world) { update_player_mana(world); });

  return hierro::Ok();
}

} // namespace phantasmaria
