#include "phantasmaria/plugins/particle.hpp"
#include "phantasmaria/components/mana.hpp"
#include "phantasmaria/components/particle.hpp"
#include "phantasmaria/components/position.hpp"
#include <box2d/box2d.h>

namespace phantasmaria::plugin {

namespace {
  using namespace particle;

  void startup(entt::registry& registry) {
    registry.ctx().emplace<Grids>();
  }

  // search and fill particle into grids
  void fill_particles(entt::registry& registry) {
    auto& grids = registry.ctx().get<Grids>();
    grids.clear();
    for (auto [entity, particle, position] :
         registry.view<component::Particle, component::Position>().each()) {
      auto* grid = grids.get_grid(position);
      if (grid)
        grid->particles.push_back(entity);
    }
  }

  void step(entt::registry& registry) {
    //TODO: G, m, f, sigma
    constexpr auto G = 10.f;
    constexpr auto m = 1.f;
    constexpr auto sigma = 60.f;
    constexpr auto f = 0.98f;
    constexpr auto epsilon = 1.f;
    auto dt = GetFrameTime();

    auto& grids = registry.ctx().get<Grids>();

    for (auto [entity, current, current_pos] :
         registry.view<component::Particle, component::Position>().each()) {
      current.v_x *= f;
      current.v_y *= f;
      // loop grids
      auto neighbors = grids.get_neighbor_grids(current_pos, 2);
      std::for_each(neighbors.begin(), neighbors.end(), [&](auto neighbor) {
        // loop particles in grid
        for (auto other_entity : neighbor->particles) {
          if (entity == other_entity)
            continue;
          auto other = registry.get<component::Particle>(other_entity);
          auto other_pos = registry.get<component::Position>(other_entity);
          float dx = other_pos.x - current_pos.x;
          float dy = other_pos.y - current_pos.y;
          auto dist = std::max(std::hypot(dx, dy), epsilon);
          float force = G * current.energy * other.energy / std::pow(dist, 2)
            * (1 - std::pow(sigma / dist, 2));
          auto force_x = force * dx / dist;
          auto force_y = force * dy / dist;
          auto a_x = force_x / (m * m);
          auto a_y = force_y / (m * m);

          current.v_x += a_x * dt;
          current.v_y += a_y * dt;
        }
      });
    }
  }

  void clamp(float& speed, float& pos, float lo, float hi) {
    if (pos < lo) {
      speed = -speed;
      pos = lo;
    } else if (pos > hi) {
      speed = -speed;
      pos = hi;
    }
  }

  void move(entt::registry& registry) {
    for (auto [entity, particle, pos] :
         registry.view<component::Particle, component::Position>().each()) {
      auto dt = GetFrameTime();
      pos.x += particle.v_x * dt;
      pos.y += particle.v_y * dt;
      clamp(particle.v_x, pos.x, 0.f, Grid::canvas_width - 1.f);
      clamp(particle.v_y, pos.y, 0.f, Grid::canvas_height - 1.f);
    }
  }

  void render_particles(entt::registry& registry) {
    for (auto [entity, pos, particle] :
         registry
           .view<component::Position, component::Particle, component::Mana>()
           .each()) {
      DrawCircle(pos.x, pos.y, particle.energy, particle.color);
    }
  }

  void render_grids(entt::registry& registry) {
    auto grids = registry.ctx().get<Grids>();
    for (auto grid : grids.grids) {
      auto l = Grid::length;
      auto x = grid.position.x;
      auto y = grid.position.y;
      b2Segment lines[4] = {
        // Top: (x, y) -> (x + l, y)
        { .point1 = { x, y }, .point2 = { x + l, y } },

        // Right: (x + l, y) -> (x + l, y + l)
        { .point1 = { x + l, y }, .point2 = { x + l, y + l } },

        // Bottom: (x + l, y + l) -> (x, y + l)
        { .point1 = { x + l, y + l }, .point2 = { x, y + l } },

        // Left: (x, y + l) -> (x, y)
        { .point1 = { x, y + l }, .point2 = { x, y } }
      };

      for (auto& line : lines) {
        DrawLineV(
          { line.point1.x, line.point1.y },
          { line.point2.x, line.point2.y },
          GRAY
        );
      }
    }
  }

} // namespace

void Particle::build(App& app) {
  app.add_systems(Stage::Startup, startup);
  app.add_systems(Stage::PreUpdate, fill_particles);
  app.add_systems(Stage::Update, step);
  app.add_systems(Stage::Update, move);
  // app.add_systems(Stage::Render, render_grids);
  app.add_systems(Stage::Render, render_particles);
}

} // namespace phantasmaria::plugin
