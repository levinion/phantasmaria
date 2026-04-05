
#include "phantasmaria/plugins/ui.hpp"
#include "phantasmaria/components/particle.hpp"

namespace phantasmaria::plugin {

namespace {
  void entity_count(entt::registry& registry) {
    DrawText(
      std::format("{}", registry.storage<component::Particle>().size()).c_str(),
      1000,
      200,
      32,
      WHITE
    );
  }
} // namespace

void Ui::build(App& app) {
  app.add_systems(Stage::Update, entity_count);
}

} // namespace phantasmaria::plugin
