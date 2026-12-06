#pragma once

#include "phantasmaria/phantasmaria.hpp"
#include "phantasmaria/components/position.hpp"

namespace phantasmaria::plugin {

struct Particle {
  void build(App& app);

  inline static auto sigma = 500.f;
  inline static auto G = 1e3f;
  inline static auto epsilon = 1.f;
  inline static auto radius = 3;
  inline static auto max_v = 200.f;
};

namespace particle {
  struct Grid {
    static constexpr auto canvas_width = 1920;
    static constexpr auto canvas_height = 1080;
    static constexpr auto length = 60;
    static constexpr auto rows = canvas_height / length;
    static constexpr auto cols = canvas_width / length;
    static constexpr auto cells = rows * cols;
    Grid(int index);
    Grid() = default;
    std::vector<entt::entity> particles;
    component::Position position;
  };

  struct Grids {
    Grids();
    Grid* get_grid(component::Position& pos);
    std::vector<Grid*> get_neighbor_grids(component::Position& pos, int radius);
    void clear();
    std::array<Grid, Grid::cells> grids;
  };
} // namespace particle

} // namespace phantasmaria::plugin
