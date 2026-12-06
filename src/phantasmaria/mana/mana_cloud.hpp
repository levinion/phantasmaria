#pragma once

#include <hierro/core/assets.hpp>
#include <hierro/core/handle.hpp>
#include <hierro/core/plugin.hpp>
#include <hierro/core/status.hpp>
#include <hierro/render/resource_manager.hpp>
#include <hierro/render/vertex.hpp>
#include <hierro/scene/pbr/material_plugin.hpp>

#include <array>
#include <filesystem>
#include <glm/glm.hpp>
#include <string_view>
#include <vector>

namespace phantasmaria {

// Additive camera-facing mana glow. The material stays deliberately tiny: the
// fragment shader turns the quad UV into a soft radial core, so no external
// sprite is required.
struct ManaCloudMaterial {
  struct UniformData {
    glm::vec4 tint { 1.f };
    glm::vec4 params { 1.f, 1.f, 0.f, 0.f };
  };

  glm::vec4 tint { 1.f };
  float intensity = 1.f;
  float softness = 1.f;

  std::filesystem::path shader_path() const {
    return "shaders/phantasmaria_mana_cloud.spv";
  }

  UniformData uniform_data(hierro::ResourceManager&) const {
    return UniformData { tint, glm::vec4(intensity, softness, 0.f, 0.f) };
  }

  hierro::AlphaMode alpha_mode() const {
    return hierro::AlphaMode::Blend;
  }

  bool depth_write() const {
    return false;
  }
};

struct ManaCloudAssets {
  std::array<hierro::Handle<ManaCloudMaterial>, 4> materials {};
  hierro::MeshHandle quad {};
};

struct ManaCloudDraw {
  glm::mat4 model { 1.f };
  hierro::MeshAddress mesh {};
  uint32_t index_count = 0;
  hierro::Handle<ManaCloudMaterial> material {};
  float camera_distance = 0.f;
};

struct ManaCloudDraws {
  std::vector<ManaCloudDraw> items;
};

class ManaCloudPlugin final: public hierro::Plugin {
public:
  std::string_view name() const override;
  std::vector<hierro::PluginId> requires_plugins() const override;
  std::vector<std::string_view> after_slots() const override;
  hierro::Status build(hierro::App& app) override;
};

} // namespace phantasmaria
