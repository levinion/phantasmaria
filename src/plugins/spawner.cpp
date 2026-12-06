#include "phantasmaria/plugins/spawner.hpp"
#include <entt/entity/fwd.hpp>
#include "phantasmaria/components/health.hpp"
#include "phantasmaria/components/mana.hpp"
#include "phantasmaria/components/position.hpp"
#include "phantasmaria/components/tag.hpp"
#include "phantasmaria/components/physics.hpp"
#include "phantasmaria/components/enermy.hpp"
#include "phantasmaria/components/plant.hpp"
#include "phantasmaria/components/player.hpp"

namespace phantasmaria::plugin {

namespace {
  void create_player(entt::registry& registry) {
    auto entity = registry.create();
    registry.emplace<component::Position>(entity, 200, 400);
    registry.emplace<component::Health>(entity, 5);
    registry.emplace<component::Physics>(
      entity,
      component::Physics { .shape = b2MakeBox(
                             10 / component::Physics::pixel_per_meter,
                             10 / component::Physics::pixel_per_meter
                           ) }
    );
    registry.emplace<component::ManaWell>(
      entity,
      component::ManaWell { .intensity = 10.f }
    );
    registry.emplace<component::Player>(entity);
  }

  void create_enermy(entt::registry& registry) {
    for (uint8_t i = 1; i < 10; i++) {
      auto entity = registry.create();
      registry.emplace<component::Position>(entity, i * 300, i * 200);
      registry.emplace<component::Tag>(entity);
      registry.emplace<component::Health>(entity, 1.);
      registry.emplace<component::Physics>(
        entity,
        component::Physics { .shape = b2MakeBox(
                               10 / component::Physics::pixel_per_meter,
                               10 / component::Physics::pixel_per_meter
                             ) }
      );
      registry.emplace<component::ManaWell>(entity);
      registry.emplace<component::Enermy>(entity);
    }
  }

  void create_plant(entt::registry& registry) {
    for (uint8_t i = 1; i < 10; i++) {
      auto entity = registry.create();
      auto x = static_cast<float>(rand()) / RAND_MAX * 1920;
      auto y = static_cast<float>(rand()) / RAND_MAX * 1080;
      registry.emplace<component::Position>(entity, x, y);
      registry.emplace<component::Tag>(entity);
      registry.emplace<component::ManaWell>(entity);
      registry.emplace<component::ManaProducer>(entity);
      registry.emplace<component::Plant>(entity);
    }
  }

  void create_walls(entt::registry& registry) {
    float offset = 1.0f / component::Physics::pixel_per_meter;
    float w = 1920.f / component::Physics::pixel_per_meter;
    float h = 1080.f / component::Physics::pixel_per_meter;

    b2Segment lines[4] = {
      { .point1 = { 0.0f, 0.0f }, .point2 = { w - offset, offset } }, // top
      { .point1 = { w - offset, 0 },
        .point2 = { w - offset, h - offset } }, // right
      { .point1 = { w - offset, h - offset },
        .point2 = { 0.0f, h - offset } }, // bottom
      { .point1 = { offset, h - offset }, .point2 = { offset, offset } } // left
    };

    for (auto line : lines) {
      auto entity = registry.create();
      registry.emplace<component::Position>(entity, 0.0f, 0.0f);
      registry.emplace<component::Physics>(
        entity,
        component::Physics {
          .dynamic = false,
          .shape = b2Segment { .point1 = line.point1, .point2 = line.point2 },
        }
      );
    }
  }
} // namespace

void Spawner::build(App& app) {
  app.add_systems(Stage::Startup, create_player);
  app.add_systems(Stage::Startup, create_enermy);
  app.add_systems(Stage::Startup, create_plant);
  app.add_systems(Stage::Startup, create_walls);
  // app.add_systems(Stage::Update, create_particles);
}

} // namespace phantasmaria::plugin
