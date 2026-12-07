#pragma once

#include <hierro/core/assets.hpp>
#include <hierro/core/handle.hpp>
#include <hierro/core/plugin.hpp>
#include <hierro/core/status.hpp>
#include <hierro/render/pipeline.hpp>
#include <hierro/render/resource_manager.hpp>
#include <hierro/scene2d/material_2d_plugin.hpp>

#include <entt/entt.hpp>
#include <filesystem>
#include <glm/glm.hpp>

namespace phantasmaria {

// Fullscreen Rain World-inspired nocturnal arcane tower backdrop.
struct TowerBgMaterial {
  struct UniformData {
    glm::vec4 sky_top { 0.f };
    glm::vec4 sky_mid { 0.f };
    glm::vec4 sky_bottom { 0.f };
    glm::vec4 mist_color { 0.f };
    glm::vec4 accent_cyan { 0.f };
    glm::vec4 accent_warm { 0.f };
    glm::vec4 params { 0.f }; // time, pollution, wave, chant_intensity
    glm::vec4 camera { 0.f }; // x, y, zoom, aspect
  };

  // Linear HDR-ready palette tuned for Rain World atmospheric depth + ONI clarity.
  glm::vec4 sky_top { 0.0055f, 0.0085f, 0.022f, 1.f };
  glm::vec4 sky_mid { 0.015f, 0.028f, 0.058f, 1.f };
  glm::vec4 sky_bottom { 0.028f, 0.044f, 0.082f, 1.f };
  glm::vec4 mist_color { 0.042f, 0.088f, 0.145f, 1.f };
  glm::vec4 accent_cyan { 0.14f, 0.68f, 0.85f, 1.f };
  glm::vec4 accent_warm { 0.95f, 0.62f, 0.24f, 1.f };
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
      this->mist_color,
      this->accent_cyan,
      this->accent_warm,
      this->params,
      this->camera,
    };
  }
};

// Fullscreen foreground atmospheric haze, volumetric shafts, and drifting light-spores.
struct AtmosphereFgMaterial {
  struct UniformData {
    glm::vec4 light_color { 0.f };
    glm::vec4 mist_color { 0.f };
    glm::vec4 params { 0.f }; // time, pollution, chant_intensity, flash_intensity
    glm::vec4 camera { 0.f }; // x, y, zoom, aspect
  };

  glm::vec4 light_color { 0.42f, 0.82f, 0.98f, 1.f };
  glm::vec4 mist_color { 0.022f, 0.052f, 0.095f, 1.f };
  glm::vec4 params { 0.f };
  glm::vec4 camera { 0.f };

  std::filesystem::path shader_path() const {
    return "shaders/phantasmaria_atmosphere_fg.spv";
  }

  hierro::BlendMode blend_mode() const {
    return hierro::BlendMode::eAlpha;
  }

  UniformData uniform_data(hierro::ResourceManager&) const {
    return UniformData {
      this->light_color,
      this->mist_color,
      this->params,
      this->camera,
    };
  }
};

struct TowerBgState {
  hierro::Handle<TowerBgMaterial> material {};
  entt::entity quad = entt::null;
  hierro::Handle<AtmosphereFgMaterial> fg_material {};
  entt::entity fg_quad = entt::null;
  float chant_blend = 0.f;
};

class TowerBgPlugin final: public hierro::Plugin {
public:
  std::string_view name() const override;
  std::vector<hierro::PluginId> requires_plugins() const override;
  hierro::Status build(hierro::App& app) override;
};

} // namespace phantasmaria
