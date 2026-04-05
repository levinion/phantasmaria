#include "phantasmaria/plugins/physics.hpp"
#include "phantasmaria/components/physics.hpp"
#include "phantasmaria/components/position.hpp"
#include <box2d/box2d.h>

namespace phantasmaria::plugin {

namespace {

  void listen_construct(entt::registry& registry, entt::entity entity) {
    auto& physics = registry.get<component::Physics>(entity);
    // create body
    {
      auto def = b2DefaultBodyDef();
      def.type = physics.dynamic ? b2_dynamicBody : b2_staticBody;
      auto& position = registry.get<component::Position>(entity);
      def.position = { position.x / component::Physics::pixel_per_meter,
                       position.y / component::Physics::pixel_per_meter };
      auto& world = registry.ctx().get<b2WorldId>();
      physics.body = b2CreateBody(world, &def);
    }
    // create shape
    {
      auto def = b2DefaultShapeDef();
      def.density = physics.density;
      def.material.friction = physics.friction;
      std::visit(
        [&](auto&& shape) {
          using T = std::decay_t<decltype(shape)>;
          if constexpr (std::is_same_v<T, b2Circle>) {
            b2CreateCircleShape(physics.body, &def, &shape);
          } else if constexpr (std::is_same_v<T, b2Polygon>) {
            b2CreatePolygonShape(physics.body, &def, &shape);
          } else if constexpr (std::is_same_v<T, b2Capsule>) {
            b2CreateCapsuleShape(physics.body, &def, &shape);
          } else if constexpr (std::is_same_v<T, b2Segment>) {
            b2CreateSegmentShape(physics.body, &def, &shape);
          }
        },
        physics.shape
      );
    }
  }

  void init(entt::registry& registry) {
    auto def = b2DefaultWorldDef();
    def.gravity = { 0.f, 9.8f };
    auto world = b2CreateWorld(&def);
    registry.ctx().emplace<b2WorldId>(world);
    registry.on_construct<component::Physics>().connect<&listen_construct>();
  }

  void step(entt::registry& registry) {
    auto& world = registry.ctx().get<b2WorldId>();
    b2World_Step(world, GetFrameTime(), 4);
    for (auto [entity, physics, position] :
         registry.view<component::Physics, component::Position>().each()) {
      b2Vec2 pos = b2Body_GetPosition(physics.body);
      position.x = pos.x * component::Physics::pixel_per_meter;
      position.y = pos.y * component::Physics::pixel_per_meter;
    }
  }

  // debug function
  void render_shapes(entt::registry& registry) {
    for (auto entity : registry.view<component::Physics>()) {
      auto& physics = registry.get<component::Physics>(entity);
      if (auto segment = std::get_if<b2Segment>(&physics.shape)) {
        DrawLine(
          segment->point1.x * component::Physics::pixel_per_meter,
          segment->point1.y * component::Physics::pixel_per_meter,
          segment->point2.x * component::Physics::pixel_per_meter,
          segment->point2.y * component::Physics::pixel_per_meter,
          GRAY
        );
      } else if (auto polygon = std::get_if<b2Polygon>(&physics.shape)) {
        b2Transform xf = b2Body_GetTransform(physics.body);
        float ptm = component::Physics::pixel_per_meter;

        std::vector<Vector2> screenVertices;
        screenVertices.reserve(polygon->count);

        for (int i = 0; i < polygon->count; ++i) {
          b2Vec2 worldPos = b2TransformPoint(xf, polygon->vertices[i]);
          screenVertices.push_back({ worldPos.x * ptm, worldPos.y * ptm });
        }

        for (int i = 0; i < polygon->count; ++i) {
          DrawLineV(
            screenVertices[i],
            screenVertices[(i + 1) % polygon->count],
            GRAY
          );
        }
      }
    }
  }
} // namespace

void Physics::build(App& app) {
  app.add_systems(Stage::Startup, init);
  app.add_systems(Stage::PostUpdate, step);
  app.add_systems(Stage::Render, render_shapes);
}

} // namespace phantasmaria::plugin
