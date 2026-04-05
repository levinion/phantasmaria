
#include "phantasmaria/plugins/tag.hpp"
#include <entt/entity/fwd.hpp>
#include <ranges>
#include "phantasmaria/components/position.hpp"
#include "phantasmaria/components/tag.hpp"
#include "phantasmaria/utils/utils.hpp"

namespace phantasmaria::plugin {

namespace {
  void update(entt::registry& registry) {
    auto count = registry.storage<component::Tag>().size();
    for (auto [i, entity] : registry.view<phantasmaria::component::Tag>()
           | std::views::enumerate) {
      auto& tag = registry.get<component::Tag>(entity);
      tag.text = utils::get_tag(i, count);
    }
  }

  void render(entt::registry& registry) {
    for (auto entity : registry.view<component::Tag, component::Position>()) {
      auto& tag = registry.get<component::Tag>(entity);
      auto& pos = registry.get<component::Position>(entity);
      DrawText(tag.text.c_str(), pos.x - 100, pos.y - 100, 64, WHITE);
    }
  }
} // namespace

void Tag::build(App& app) {
  app.add_systems(Stage::Update, update);
  app.add_systems(Stage::Render, render);
}

} // namespace phantasmaria::plugin
