#include "phantasmaria/plugins/enermy.hpp"
#include "phantasmaria/components/physics.hpp"
#include "phantasmaria/components/position.hpp"
#include "phantasmaria/components/enermy.hpp"
#include "phantasmaria/components/player.hpp"

namespace phantasmaria::plugin {

namespace {

  void move(entt::registry& registry) {
    auto player = registry.view<component::Player>().front();
    auto& player_pos = registry.get<component::Position>(player);
    for (auto [enermy, pos, physics] :
         registry
           .view<component::Enermy, component::Position, component::Physics>()
           .each()) {
      auto force_x = (player_pos.x > pos.x) ? 1 : -1;
      auto force_y = (player_pos.y > pos.y) ? 1 : -1;
      physics.apply_force(force_x, force_y);
    }
  }

  void render(entt::registry& registry) {
    auto view = registry.view<component::Position, component::Enermy>();
    for (auto [entity, pos] : view.each()) {
      DrawCircle(pos.x, pos.y, 10, RED);
    }
  }
} // namespace

void Enermy::build(App& app) {
  app.add_systems(Stage::Update, move);
  app.add_systems(Stage::Render, render);
}

} // namespace phantasmaria::plugin
