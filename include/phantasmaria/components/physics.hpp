#pragma once

#include <box2d/box2d.h>
#include <raylib.h>
#include <variant>

namespace phantasmaria::component {

struct Physics {
  inline static auto pixel_per_meter = 60.f;

  b2BodyId body = b2_nullBodyId;
  bool dynamic = true;
  float density = 1.0f;
  float friction = 0.3f;
  std::variant<b2Circle, b2Polygon, b2Capsule, b2Segment> shape;

  void teleport(float x, float y);
  void pull(float x, float y, float seconds);
  void apply_force(float x, float y);
};
} // namespace phantasmaria::component
