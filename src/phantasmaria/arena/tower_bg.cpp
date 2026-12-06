#include "phantasmaria/arena/tower_bg.hpp"

#include "phantasmaria/core/game_types.hpp"
#include "phantasmaria/core/game_util.hpp"

#include <hierro/core/app.hpp>
#include <hierro/core/time.hpp>
#include <hierro/core/world.hpp>
#include <hierro/render/context.hpp>
#include <hierro/render/pass.hpp>
#include <hierro/render/render_plugin.hpp>
#include <hierro/scene2d/components_2d.hpp>
#include <hierro/scene2d/gizmos_2d_plugin.hpp>
#include <hierro/scene2d/post_process_2d_plugin.hpp>
#include <hierro/scene2d/sprite_2d_plugin.hpp>
#include <hierro/ui/ui_render_plugin.hpp>

#include <algorithm>
#include <string>

namespace phantasmaria {
namespace {

std::string_view tower_shader_path() {
  return "shaders/phantasmaria_tower_bg.spv";
}

} // namespace

std::string_view TowerBgPlugin::name() const {
  return "phantasmaria_tower_bg";
}

std::vector<hierro::PluginId> TowerBgPlugin::requires_plugins() const {
  return {
    hierro::plugin_id<hierro::RenderPlugin>(),
    hierro::plugin_id<hierro::Sprite2dPlugin>(),
    hierro::plugin_id<hierro::Gizmos2dPlugin>(),
    hierro::plugin_id<hierro::PostProcess2dPlugin>(),
    hierro::plugin_id<hierro::UiRenderPlugin>(),
  };
}

hierro::Status TowerBgPlugin::build(hierro::App& app) {
  app.world().ensure_resource<hierro::Assets<TowerBgMaterial>>();
  app.world().ensure_resource<TowerBgState>();

  // The backdrop is an early custom 2D material pass. Material2dPlugin's own
  // HDR pass uses eLoad and cannot be safely ordered ahead of Sprite2d without
  // a graph cycle; this pass clears the HDR target and then renders the tower
  // shader before the pixel canvas, actors and mana particles.
  app.add_system(
    hierro::Stage::Startup,
    [](hierro::World& world) -> hierro::Status {
      auto* render = world.try_resource<hierro::RenderDevice>();
      if (!render) {
        return hierro::FailedPrecondition("tower background requires a render device");
      }
      auto& materials = world.ensure_resource<hierro::Assets<TowerBgMaterial>>();
      auto& state = world.ensure_resource<TowerBgState>();
      state.material = materials.add(TowerBgMaterial {});
      state.quad = entt::null;

      auto& graph = render->graph();
      const auto hdr = graph.find_image("scene2d.hdr");
      auto* sprite = graph.find_pass("sprite_2d");
      if (!hdr || !sprite) {
        graph.add_diagnostic("tower background skipped: missing scene2d HDR target");
        return hierro::Ok();
      }

      auto& background = graph.add_pass("tower_background");
      background.write_color(hierro::ColorAttachment {
        *hdr,
        hierro::LoadOp::eClear,
        { 0.015f, 0.004f, 0.04f, 1.f },
      });
      RETURN_IF_ERROR(background.attach_pipeline(
        tower_shader_path(),
        hierro::GraphicsPipelineState {
          .cull_mode = hierro::CullMode::eNone,
          .depth_test = false,
          .depth_write = false,
          .blend = hierro::BlendMode::eAlpha,
        }
      ));
      // Pass::after() also works for a producer declared later in the frame;
      // this is what makes the clear+background precede the sprite pass.
      sprite->after(background);

      auto* world_ptr = &world;
      background.on_execute([world_ptr](hierro::RenderContext& ctx) -> hierro::Status {
        auto* state_ptr = world_ptr->try_resource<TowerBgState>();
        auto* assets = world_ptr->try_resource<hierro::Assets<TowerBgMaterial>>();
        auto* render_ptr = world_ptr->try_resource<hierro::RenderDevice>();
        if (!state_ptr || !assets || !state_ptr->material.valid() || !render_ptr) {
          return hierro::Ok();
        }
        const auto* material = assets->get(state_ptr->material);
        if (!material) {
          return hierro::Ok();
        }
        const auto extent = ctx.extent();
        hierro::Material2dFrameUbo frame;
        frame.view_proj = glm::mat4(1.f);
        frame.viewport_time = glm::vec4(
          float(std::max(extent.width, 1u)),
          float(std::max(extent.height, 1u)),
          world_ptr->try_resource<hierro::Time>()
            ? float(world_ptr->resource<hierro::Time>().elapsed_seconds)
            : 0.f,
          0.f
        );
        ASSIGN_OR_RETURN(auto frame_address, ctx.upload_transient(frame));
        ASSIGN_OR_RETURN(
          auto material_address,
          ctx.upload_transient(material->uniform_data(render_ptr->resources()))
        );
        ctx.push_data(hierro::Material2dPush {
          .frame = frame_address,
          .material = material_address,
          .params = { 0.f, 0.f, 0.f, 1.f },
          .size = { 0.f, 0.f },
          .pad = { 0.f, 0.f },
        });
        ctx.draw(6);
        return hierro::Ok();
      });

      if (auto* gizmos = graph.find_pass("gizmos_2d"); gizmos) {
        if (auto* prefilter = graph.find_pass("post2d_bloom_prefilter"); prefilter) {
          prefilter->after(*gizmos);
        }
        if (auto* composite = graph.find_pass("post2d_composite"); composite) {
          composite->after(*gizmos);
        }
      }
      if (auto* composite = graph.find_pass("post2d_composite"); composite) {
        if (auto* ui = graph.find_pass("ui_overlay"); ui) {
          ui->after(*composite);
        }
      }
      return hierro::Ok();
    }
  );

  app.add_system(hierro::Stage::PostUpdate, [](hierro::World& world) {
    auto* state = world.try_resource<TowerBgState>();
    auto* time = world.try_resource<hierro::Time>();
    auto* rig = world.try_resource<CameraRig>();
    auto* wave = world.try_resource<WaveState>();
    auto* render = world.try_resource<hierro::RenderDevice>();
    if (!state || !time || !render || !state->material.valid()) {
      return;
    }
    auto* assets = world.try_resource<hierro::Assets<TowerBgMaterial>>();
    if (!assets) {
      return;
    }
    auto* material = assets->get(state->material);
    if (!material) {
      return;
    }
    float aspect = 16.f / 9.f;
    const auto extent = render->get_renderer().get_extent();
    if (extent.height > 0) {
      aspect = float(extent.width) / float(extent.height);
    }
    glm::vec2 camera_position { 0.f };
    float zoom = 20.f;
    if (rig && rig->camera != entt::null) {
      if (auto* camera = world.registry().try_get<hierro::Camera2d>(rig->camera); camera) {
        camera_position = camera->position;
        zoom = camera->zoom;
      }
    }
    float pollution = 0.f;
    const auto player = game::find_player(world);
    if (player != entt::null) {
      if (auto* stats = world.registry().try_get<Player>(player); stats) {
        pollution = std::clamp(stats->corruption, 0.f, 1.f);
      }
    }
    material->params = {
      float(time->elapsed_seconds),
      pollution,
      wave ? float(wave->wave) : 1.f,
      0.f,
    };
    material->camera = { camera_position.x, camera_position.y, zoom, aspect };
  });

  return hierro::Ok();
}

} // namespace phantasmaria
