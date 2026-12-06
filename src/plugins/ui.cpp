
#include "phantasmaria/plugins/ui.hpp"
#include "imgui.h"
#include "phantasmaria/components/particle.hpp"

namespace phantasmaria::plugin {

namespace {
  void debug_entity_count(entt::registry& registry) {
    auto count = registry.storage<component::Particle>().size();
    ImGui::Text("%s", std::format("particle number: {}", count).c_str());
  }

  void draw_fps(entt::registry& registry) {
    auto& camera = registry.ctx().template get<Camera2D>();
    BeginMode2D(camera);
    DrawFPS(10, 10);
    EndMode2D();
  }
} // namespace

void Ui::build(App& app) {
  app.add_systems(Stage::Overlay, draw_fps);
  app.add_systems(Stage::Overlay, debug_entity_count);
}

} // namespace phantasmaria::plugin
