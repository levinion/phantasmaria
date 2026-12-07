#include "phantasmaria/core/physics_util.hpp"

#include <hierro/core/world.hpp>
#include <hierro/physics2d.hpp>

#include <algorithm>

namespace phantasmaria::physics {

glm::vec2 render_position(entt::entity entity, hierro::World& world) {
  auto& registry = world.registry();
  if (auto* position = registry.try_get<Position2D>(entity); position) {
    return render_from_logic({ position->x, position->y });
  }
  return { kWorldCenterX, kWorldCenterY };
}

void sync_logic_from_physics(hierro::World& world) {
  auto& registry = world.registry();
  for (const auto entity : registry.view<Position2D, hierro::Transform2d, hierro::RigidBody2d>()) {
    const auto& transform = registry.get<hierro::Transform2d>(entity);
    auto& position = registry.get<Position2D>(entity);
    position.x = (transform.position.x - kWorldCenterX) / kWorldScale;
    position.y = -(transform.position.y - kWorldCenterY) / kWorldScale;
    if (auto* velocity = registry.try_get<Velocity2D>(entity); velocity) {
      if (auto* body_velocity = registry.try_get<hierro::Velocity2d>(entity); body_velocity) {
        velocity->vx = body_velocity->linear.x / kWorldScale;
        velocity->vy = -body_velocity->linear.y / kWorldScale;
      }
    }
  }
}

void drive_velocity(
  hierro::World& world,
  entt::entity entity,
  glm::vec2 desired_logic_velocity,
  float mass,
  float max_delta_px
) {
  auto* physics = world.try_resource<hierro::Physics2dWorld>();
  auto* body_velocity = world.registry().try_get<hierro::Velocity2d>(entity);
  if (!physics || !body_velocity) {
    return;
  }
  // Box2D / scene2d uses +Y downward while gameplay logic uses +Y upward.
  const glm::vec2 target {
    desired_logic_velocity.x * kWorldScale,
    -desired_logic_velocity.y * kWorldScale,
  };
  glm::vec2 delta = target - body_velocity->linear;
  if (glm::length(delta) > max_delta_px) {
    delta = glm::normalize(delta) * max_delta_px;
  }
  physics->apply_impulse(entity, delta * std::max(mass, 0.05f));
}

void jump(hierro::World& world, entt::entity entity, float upward_speed, float mass) {
  auto* physics = world.try_resource<hierro::Physics2dWorld>();
  auto* body_velocity = world.registry().try_get<hierro::Velocity2d>(entity);
  if (!physics || !body_velocity) {
    return;
  }
  // Upward jump is negative Y in scene2d / Box2D pixel space.
  const float target = -upward_speed * kWorldScale;
  const float delta = std::min(0.f, target - body_velocity->linear.y);
  physics->apply_impulse(entity, { 0.f, delta * std::max(mass, 0.05f) });
}

void move_to_logic(hierro::World& world, entt::entity entity, glm::vec2 logic_position) {
  auto* physics = world.try_resource<hierro::Physics2dWorld>();
  auto& registry = world.registry();
  if (auto* position = registry.try_get<Position2D>(entity); position) {
    position->x = logic_position.x;
    position->y = logic_position.y;
  }
  if (auto* transform = registry.try_get<hierro::Transform2d>(entity); transform) {
    transform->position = render_from_logic(logic_position);
  }
  if (physics) {
    physics->set_position(entity, render_from_logic(logic_position));
  }
  if (auto* velocity = registry.try_get<hierro::Velocity2d>(entity); velocity) {
    velocity->linear = {};
  }
  if (auto* velocity = registry.try_get<Velocity2D>(entity); velocity) {
    *velocity = {};
  }
}

bool grounded(hierro::World& world, entt::entity entity, float distance_px) {
  auto* physics = world.try_resource<hierro::Physics2dWorld>();
  auto* transform = world.registry().try_get<hierro::Transform2d>(entity);
  if (!physics || !transform) {
    return false;
  }
  // Downward raycast is +Y in scene2d / Box2D space.
  const auto hit = physics->raycast(
    transform->position,
    { 0.f, std::max(distance_px, 4.f) },
    kStaticCategory
  );
  return hit.has_value();
}

} // namespace phantasmaria::physics
