#pragma once

#include "phantasmaria/core/game_types.hpp"

#include <entt/entt.hpp>
#include <glm/glm.hpp>

namespace hierro {
class World;
}

namespace phantasmaria::physics {

inline constexpr uint64_t kStaticCategory = 1ull;
inline constexpr uint64_t kActorCategory = 2ull;

glm::vec2 render_position(entt::entity entity, hierro::World& world);
void sync_logic_from_physics(hierro::World& world);
void drive_velocity(
  hierro::World& world,
  entt::entity entity,
  glm::vec2 desired_logic_velocity,
  float mass,
  float max_delta_px = 420.f
);
void jump(hierro::World& world, entt::entity entity, float upward_speed, float mass);
void move_to_logic(hierro::World& world, entt::entity entity, glm::vec2 logic_position);
bool grounded(hierro::World& world, entt::entity entity, float distance_px = 42.f);

} // namespace phantasmaria::physics
