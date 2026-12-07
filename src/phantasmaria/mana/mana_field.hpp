#pragma once

#include <hierro/core/plugin.hpp>
#include <hierro/core/status.hpp>

#include <glm/glm.hpp>
#include <string_view>
#include <vector>

namespace phantasmaria {

struct alignas(16) GlowInstanceGpu {
  glm::vec4 pos_radius_falloff { 0.f }; // xy = world pos, z = radius, w = falloff power
  glm::vec4 color_core { 0.f };         // rgb = linear HDR additive tint, w = core dot strength
};

static_assert(sizeof(GlowInstanceGpu) == 32);

// Per-frame queue of true-additive radial glows & mana nebula clouds, rendered in
// one single GPU instanced draw call (first_instance = 0) into scene2d.hdr.
struct AdditiveGlowQueue {
  std::vector<GlowInstanceGpu> items;

  void clear() {
    this->items.clear();
  }

  void push(
    glm::vec2 center,
    float radius,
    glm::vec3 rgb,
    float falloff = 2.2f,
    float core_strength = 0.f
  ) {
    if (radius <= 0.1f) {
      return;
    }
    this->items.push_back(
      GlowInstanceGpu {
        .pos_radius_falloff = { center.x, center.y, radius, falloff },
        .color_core = { rgb.r, rgb.g, rgb.b, core_strength },
      }
    );
  }
};

class ManaFieldPlugin final: public hierro::Plugin {
public:
  std::string_view name() const override;
  std::vector<hierro::PluginId> requires_plugins() const override;
  std::vector<hierro::PluginId> after_plugins() const override;
  hierro::Status build(hierro::App& app) override;
};

} // namespace phantasmaria
