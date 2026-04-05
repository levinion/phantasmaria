#include "phantasmaria/plugins/player.hpp"
#include "phantasmaria/components/health.hpp"
#include "phantasmaria/components/physics.hpp"
#include "phantasmaria/components/position.hpp"
#include "phantasmaria/components/tag.hpp"
#include "phantasmaria/components/enermy.hpp"
#include "phantasmaria/components/player.hpp"
#include "raylib.h"

namespace phantasmaria::plugin {

namespace {

  static std::string tag_buffer = "";

  void step(entt::registry& registry) {
    char c;
    while ((c = GetCharPressed()) != 0) {
      for (auto [player, player_pos, physics] :
           registry
             .view<component::Player, component::Position, component::Physics>()
             .each()) {
        auto force = 100;
        if (c == 'a') {
          physics.apply_force(-force, 0);
          continue;
        } else if (c == 'd') {
          physics.apply_force(force, 0);
          continue;
        } else if (c == 's') {
          physics.apply_force(0, force);
          continue;
        } else if (c == 'w') {
          physics.apply_force(0, -force);
          continue;
        } else {
          tag_buffer += c;
          auto prefix_matched = false;
          for (auto [entity, tag, pos] :
               registry.view<component::Tag, component::Position>().each()) {
            if (tag.text.starts_with(tag_buffer))
              prefix_matched = true;
            if (tag.text == tag_buffer) {
              tag_buffer.clear();

              physics.pull(pos.x, pos.y, 0.5);

              // attack
              if (registry.all_of<component::Enermy, component::Health>(
                    entity
                  )) {
                auto& health = registry.get<component::Health>(entity);
                health.value -= 1;
                if (health.value <= 0) {
                  registry.destroy(entity);
                }
              }
            }
          }
          if (!prefix_matched)
            tag_buffer.clear();
        }
      }
    }
  }

  void render(entt::registry& registry) {
    auto view = registry.view<component::Position, component::Player>();
    for (auto [entity, pos] : view.each()) {
      DrawCircle(pos.x, pos.y, 10, BLUE);
    }
  }

  void render_tag_buffer(entt::registry& registry) {
    DrawText(tag_buffer.c_str(), 1800, 100, 24, WHITE);
  }
} // namespace

void Player::build(App& app) {
  app.add_systems(Stage::Update, step);
  app.add_systems(Stage::Render, render);
  app.add_systems(Stage::Render, render_tag_buffer);
}
} // namespace phantasmaria::plugin
