#include "phantasmaria/plugins/particle.hpp"

namespace phantasmaria::plugin::particle {

Grid::Grid(int index) {
  int col = index % cols;
  int row = index / cols;
  this->position = component::Position { static_cast<float>(col * length),
                                         static_cast<float>(row * length) };
}

Grids::Grids() {
  for (size_t i = 0; i < this->grids.size(); i++) {
    grids[i] = Grid(i);
  }
}

Grid* Grids::get_grid(component::Position& pos) {
  int col = static_cast<int>(pos.x) / Grid::length;
  int row = static_cast<int>(pos.y) / Grid::length;
  if (col >= 0 && col < Grid::cols && row >= 0 && row < Grid::rows) {
    return &this->grids[row * Grid::cols + col];
  }
  return nullptr;
}

std::vector<Grid*>
Grids::get_neighbor_grids(component::Position& pos, int radius) {
  std::vector<Grid*> result;
  result.reserve(std::pow(radius * 2 + 1, 2));

  int center_col = static_cast<int>(pos.x) / Grid::length;
  int center_row = static_cast<int>(pos.y) / Grid::length;

  for (int dr = -radius; dr <= radius; ++dr) {
    for (int dc = -radius; dc <= radius; ++dc) {
      int col = center_col + dc;
      int row = center_row + dr;

      if (col >= 0 && col < Grid::cols && row >= 0 && row < Grid::rows) {
        result.push_back(&this->grids[row * Grid::cols + col]);
      }
    }
  }
  return result;
}

void Grids::clear() {
  for (auto& grid : this->grids) {
    grid.particles.clear();
  }
}

} // namespace phantasmaria::plugin::particle
