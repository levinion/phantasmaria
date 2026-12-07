#include "phantasmaria/arena/tower_bg.hpp"

#include "phantasmaria/core/game_types.hpp"
#include "phantasmaria/core/game_util.hpp"

#include <hierro/core/app.hpp>
#include <hierro/core/time.hpp>
#include <hierro/core/world.hpp>
#include <hierro/render/render_plugin.hpp>
#include <hierro/scene2d/components_2d.hpp>
#include <hierro/scene2d/material_2d_plugin.hpp>

#include <algorithm>
#include <cmath>

namespace phantasmaria {

std::string_view TowerBgPlugin::name() const {
  return "phantasmaria_tower_bg";
}

std::vector<hierro::PluginId> TowerBgPlugin::requires_plugins() const {
  return {
    hierro::plugin_id<hierro::RenderPlugin>(),
    hierro::plugin_id<hierro::Sprite2dPlugin>(),
    hierro::plugin_id<hierro::Material2dPlugin<TowerBgMaterial>>(),
    hierro::plugin_id<hierro::Material2dPlugin<AtmosphereFgMaterial>>(),
  };
}

hierro::Status TowerBgPlugin::build(hierro::App& app) {
  app.world().ensure_resource<hierro::Assets<TowerBgMaterial>>();
  app.world().ensure_resource<hierro::Assets<AtmosphereFgMaterial>>();
  app.world().ensure_resource<TowerBgState>();

  app.add_system(hierro::Stage::Startup, [](hierro::World& world) {
    auto& bg_materials = world.ensure_resource<hierro::Assets<TowerBgMaterial>>();
    auto& fg_materials = world.ensure_resource<hierro::Assets<AtmosphereFgMaterial>>();
    auto& state = world.ensure_resource<TowerBgState>();
    if (!state.material.valid()) {
      state.material = bg_materials.add(TowerBgMaterial {});
    }
    if (state.quad == entt::null) {
      state.quad = world.spawn(
        hierro::Transform2d {},
        hierro::Quad2d<TowerBgMaterial> {
          .material = state.material,
          .size = { 0.f, 0.f },
          .z_order = -100.f,
          .fullscreen = true,
          .visible = true,
        }
      );
    }
    if (!state.fg_material.valid()) {
      state.fg_material = fg_materials.add(AtmosphereFgMaterial {});
    }
    if (state.fg_quad == entt::null) {
      state.fg_quad = world.spawn(
        hierro::Transform2d {},
        hierro::Quad2d<AtmosphereFgMaterial> {
          .material = state.fg_material,
          .size = { 0.f, 0.f },
          .z_order = 100.f,
          .fullscreen = true,
          .visible = true,
        }
      );
    }
  });

  app.add_system(hierro::Stage::PostUpdate, [](hierro::World& world) {
    auto* state = world.try_resource<TowerBgState>();
    auto* time = world.try_resource<hierro::Time>();
    auto* rig = world.try_resource<CameraRig>();
    auto* wave = world.try_resource<WaveState>();
    auto* render = world.try_resource<hierro::RenderDevice>();
    if (!state || !time || !render) {
      return;
    }

    float aspect = 16.f / 9.f;
    const auto extent = render->get_renderer().get_extent();
    if (extent.height > 0) {
      aspect = float(extent.width) / float(extent.height);
    }
    glm::vec2 camera_position { kWorldCenterX, kWorldCenterY };
    float zoom = 1.f;
    if (rig && rig->camera != entt::null) {
      if (auto* camera = world.registry().try_get<hierro::Camera2d>(rig->camera); camera) {
        camera_position = camera->position;
        zoom = camera->zoom;
      }
    }
    float pollution = 0.f;
    float mana_sight = 0.f;
    const auto player = game::find_player(world);
    if (player != entt::null) {
      if (auto* stats = world.registry().try_get<Player>(player); stats) {
        pollution = std::clamp(stats->corruption, 0.f, 1.f);
        mana_sight = std::clamp(stats->mana_sight, 0.f, 1.f);
      }
    }

    const auto* session = world.try_resource<ChantSession>();
    const float session_chant = (session && session->active)
      ? (0.45f + 0.18f * float(std::clamp(session->tier, 0, 3)))
      : 0.f;
    const float chant_target = std::max(session_chant, mana_sight * 0.42f);
    const float dt = std::max(time->delta_seconds, 0.f);
    state->chant_blend += (chant_target - state->chant_blend) * (1.f - std::exp(-6.f * dt));

    const float elapsed = float(time->elapsed_seconds);
    const glm::vec4 camera_vec { camera_position.x, camera_position.y, zoom, aspect };

    if (state->material.valid()) {
      if (auto* assets = world.try_resource<hierro::Assets<TowerBgMaterial>>(); assets) {
        if (auto* material = assets->get(state->material); material) {
          material->params = {
            elapsed,
            pollution,
            wave ? float(wave->wave) : 1.f,
            state->chant_blend,
          };
          material->camera = camera_vec;
        }
      }
    }

    if (state->fg_material.valid()) {
      if (auto* assets = world.try_resource<hierro::Assets<AtmosphereFgMaterial>>(); assets) {
        if (auto* fg = assets->get(state->fg_material); fg) {
          float flash_intensity = 0.f;
          if (const auto* flash = world.try_resource<ScreenFlash>(); flash && flash->life > 0.f) {
            flash_intensity = std::clamp(flash->life / std::max(flash->max_life, 0.001f), 0.f, 1.f);
          }
          fg->params = {
            elapsed,
            pollution,
            state->chant_blend,
            flash_intensity,
          };
          fg->camera = camera_vec;
        }
      }
    }
  });

  return hierro::Ok();
}

} // namespace phantasmaria
