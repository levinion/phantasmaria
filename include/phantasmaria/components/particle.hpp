#pragma once

#include <raylib.h>

namespace phantasmaria::component {

struct Particle {
  float energy = 2.f;
  float v_x = 0.f;
  float v_y = 0.f;
  Color color = BLUE;
};

} // namespace phantasmaria::component
