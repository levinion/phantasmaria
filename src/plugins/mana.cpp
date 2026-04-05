#include "phantasmaria/plugins/mana.hpp"
#include "phantasmaria/components/mana.hpp"
#include "phantasmaria/components/particle.hpp"
#include "phantasmaria/components/position.hpp"
#include "phantasmaria/plugins/particle.hpp"

namespace phantasmaria::plugin {

namespace {

  void init_renderer(entt::registry& registry) {
    Image img = GenImageGradientRadial(128, 128, 0.0f, WHITE, BLANK);
    Texture2D cloudSprite = LoadTextureFromImage(img);
    UnloadImage(img);
    registry.ctx().emplace<Texture2D>(cloudSprite);
  }

  void render_mana(entt::registry& registry) {
    auto cloudSprite = registry.ctx().get<Texture2D>();
    BeginBlendMode(BLEND_ADDITIVE);
    for (auto [entity, pos, p] :
         registry
           .view<component::Position, component::Particle, component::Mana>()
           .each()) {
      float scale = p.energy;
      DrawTextureEx(
        cloudSprite,
        { pos.x - 64 * scale, pos.y - 64 * scale },
        0,
        scale,
        Fade(p.color, 0.2f)
      );
    }
    EndBlendMode();
  }

  void step_mana_wells(entt::registry& registry) {
    // TODO: m
    auto G = 1e3f;
    auto m = 1.f;
    auto epsilon = 2.f;
    auto sigma = 30.f;
    auto dt = GetFrameTime();
    for (auto [entity, well, pos] :
         registry.view<component::ManaWell, component::Position>().each()) {
      auto grids = registry.ctx().get<particle::Grids>();
      auto neighbors = grids.get_neighbor_grids(pos, 2);
      for (auto neigh : neighbors) {
        for (auto e : neigh->particles) {
          auto& p = registry.get<component::Particle>(e);
          auto& p_pos = registry.get<component::Position>(e);
          float dx = p_pos.x - pos.x;
          float dy = p_pos.y - pos.y;
          auto dist = std::max(std::hypot(dx, dy), epsilon);
          auto f_t = -G * well.intensity * p.energy / dist
            * (1 - std::pow(sigma / dist, 2));
          auto f_x = f_t * dx;
          auto f_y = f_t * dy;
          auto a_x = f_x / (m * m);
          auto a_y = f_y / (m * m);

          p.v_x += a_x * dt;
          p.v_y += a_y * dt;
        }
      }
    }
  }

  void step_mana_producer(entt::registry& registry) {
    for (auto [entity, producer, pos] :
         registry.view<component::ManaProducer, component::Position>().each()) {
      auto grids = registry.ctx().get<particle::Grids>();
      // TODO: skip the producer outside the screen. this should be replaced by map level later.
      if (!grids.get_grid(pos))
        continue;
      auto neighbors = grids.get_neighbor_grids(pos, producer.radius);
      float sum_energy = 0;
      for (auto neigh : neighbors) {
        for (auto e : neigh->particles) {
          auto& p = registry.get<component::Particle>(e);
          sum_energy += p.energy;
        }
      }
      auto density = sum_energy / neighbors.size();
      if (density < producer.density) {
        producer.stock += producer.speed * GetFrameTime();
        for (int i = 0; i < floorf(producer.stock); i++)
          component::Mana::create(registry, { .position = pos });
        producer.stock -= floorf(producer.stock);
      }
    }
  }

} // namespace

void Mana::build(App& app) {
  app.add_systems(Stage::Startup, init_renderer);
  app.add_systems(Stage::Update, step_mana_wells);
  app.add_systems(Stage::Update, step_mana_producer);
  app.add_systems(Stage::Render, render_mana);
}

} // namespace phantasmaria::plugin
