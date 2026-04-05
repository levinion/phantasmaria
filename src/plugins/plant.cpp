#include "phantasmaria/plugins/plant.hpp"
#include "phantasmaria/components/plant.hpp"
#include "phantasmaria/components/position.hpp"

namespace phantasmaria::plugin {

namespace {

  void render(entt::registry& registry) {
    auto view = registry.view<component::Position, component::Plant>();
    for (auto [entity, pos] : view.each()) {
      DrawCircle(pos.x, pos.y, 10, GREEN);
    }
  }
} // namespace

void Plant::build(App& app) {
  app.add_systems(Stage::Render, render);
}

} // namespace phantasmaria::plugin
