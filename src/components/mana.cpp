#include "phantasmaria/components/mana.hpp"
#include <entt/entt.hpp>
#include "phantasmaria/components/particle.hpp"
#include "phantasmaria/components/position.hpp"

namespace phantasmaria::component {

void Mana::create(entt::registry& registry, ManaSpec&& spec) {
  auto entity = registry.create();
  registry.emplace<component::Position>(
    entity,
    spec.position.value_or(component::Position {})
  );
  registry.emplace<component::Particle>(
    entity,
    spec.particle.value_or(component::Particle {})
  );
  registry.emplace<component::Mana>(entity);
}

} // namespace phantasmaria::component
