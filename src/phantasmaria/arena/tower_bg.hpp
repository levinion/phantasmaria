#pragma once

#include <hierro/core/assets.hpp>
#include <hierro/core/handle.hpp>
#include <hierro/core/plugin.hpp>
#include <hierro/core/status.hpp>
#include <hierro/render/resource_manager.hpp>
#include <hierro/scene2d/material_2d_plugin.hpp>

#include <entt/entt.hpp>
#include <filesystem>
#include <glm/glm.hpp>

namespace phantasmaria {

// Fullscreen NGNL-inspired iridescent tower backdrop. The material is updated
// every frame with the 2D camera offset, wave and pollution values.
struct TowerBgMaterial {
  struct UniformData {
    glm::vec4 sky_top { 0.f };
    glm::vec4 sky_mid { 0.f };
    glm::vec4 sky_bottom { 0.f };
    glm::vec4 aurora_rose { 0.f };
    glm::vec4 aurora_cyan { 0.f };
    glm::vec4 gold { 0.f };
    glm::vec4 params { 0.f }; // time, pollution, wave, 0
    glm::vec4 camera { 0.f }; // x, y, zoom, aspect
  };

  glm::vec4 sky_top { 0.035f, 0.012f, 0.105f, 1.f };
  glm::vec4 sky_mid { 0.09f, 0.024f, 0.22f, 1.f };
  glm::vec4 sky_bottom { 0.2f, 0.035f, 0.28f, 1.f };
  glm::vec4 aurora_rose { 0.82f, 0.11f, 0.5f, 1.f };
  glm::vec4 aurora_cyan { 0.f, 0.72f, 0.84f, 1.f };
  glm::vec4 gold { 0.86f, 0.58f, 0.2f, 1.f };
  glm::vec4 params { 0.f };
  glm::vec4 camera { 0.f };

  std::filesystem::path shader_path() const {
    return "shaders/phantasmaria_tower_bg.spv";
  }

  UniformData uniform_data(hierro::ResourceManager&) const {
    return UniformData {
      this->sky_top,
      this->sky_mid,
      this->sky_bottom,
      this->aurora_rose,
      this->aurora_cyan,
      this->gold,
      this->params,
      this->camera,
    };
  }
};

struct TowerBgState {
  hierro::Handle<TowerBgMaterial> material {};
  entt::entity quad = entt::null;
};

class TowerBgPlugin final: public hierro::Plugin {
public:
  std::string_view name() const override;
  std::vector<hierro::PluginId> requires_plugins() const override;
  hierro::Status build(hierro::App& app) override;
};

} // namespace phantasmaria
