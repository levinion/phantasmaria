#pragma once

#include <entt/entity/fwd.hpp>
#include <optional>
#include "phantasmaria/components/particle.hpp"
#include "phantasmaria/components/position.hpp"

namespace phantasmaria::component {

struct ManaSpec {
  std::optional<component::Position> position = std::nullopt;
  std::optional<component::Particle> particle = std::nullopt;
};

struct Mana {
  static void create(entt::registry& registry, ManaSpec&& spec);
};

struct ManaWell {
  float intensity = 1.f;
};

struct ManaProducer {
  // limit
  float density = 5.f;
  // detection
  int radius = 2;
  // mana particle per seconds
  float speed = 1.f;
  float stock = 0.f;
};
} // namespace phantasmaria::component
