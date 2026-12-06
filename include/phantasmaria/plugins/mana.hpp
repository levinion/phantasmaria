#pragma once

#include "phantasmaria/phantasmaria.hpp"

namespace phantasmaria::plugin {

struct Mana {
  void build(App& app);

  inline static auto sigma = 60.f;
  inline static auto G = 3e3f;
  inline static auto epsilon = 1.f;
  inline static auto radius = 20;
  inline static auto energy_scale = 0.65f;
};

} // namespace phantasmaria::plugin
