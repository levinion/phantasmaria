#include "phantasmaria/components/physics.hpp"

namespace phantasmaria::component {

void Physics::teleport(float x, float y) {
  b2Body_SetTransform(
    this->body,
    { x / component::Physics::pixel_per_meter,
      y / component::Physics::pixel_per_meter },
    b2Body_GetRotation(this->body)
  );
}

void Physics::pull(float x, float y, float seconds) {
  b2Body_SetTargetTransform(
    this->body,
    { { x / component::Physics::pixel_per_meter,
        y / component::Physics::pixel_per_meter },

      b2Body_GetRotation(this->body) },
    seconds
  );
}

void Physics::apply_force(float x, float y) {
  b2Body_ApplyForceToCenter(this->body, { x, y }, true);
}
} // namespace phantasmaria::component
