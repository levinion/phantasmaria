#include "phantasmaria/mana/mana_field.hpp"

#include <hierro/core/app.hpp>
#include <hierro/core/time.hpp>
#include <hierro/core/world.hpp>
#include <hierro/render/context.hpp>
#include <hierro/render/pass.hpp>
#include <hierro/render/pipeline.hpp>
#include <hierro/render/render_plugin.hpp>
#include <hierro/scene2d/components_2d.hpp>
#include <hierro/scene2d/sprite_2d_plugin.hpp>

#include <algorithm>
#include <glm/glm.hpp>

namespace phantasmaria {
namespace {

struct alignas(16) ManaFieldFrameUbo {
  glm::mat4 view_proj { 1.f };
  glm::vec4 viewport_time { 0.f };
};

static_assert(sizeof(ManaFieldFrameUbo) == 80);

struct ManaFieldPush {
  hierro::GpuAddress instances = 0;
  hierro::GpuAddress frame = 0;
};

static_assert(sizeof(ManaFieldPush) == 16);

} // namespace

std::string_view ManaFieldPlugin::name() const {
  return "phantasmaria_mana_field";
}

std::vector<hierro::PluginId> ManaFieldPlugin::requires_plugins() const {
  return {
    hierro::plugin_id<hierro::RenderPlugin>(),
    hierro::plugin_id<hierro::Sprite2dPlugin>(),
  };
}

std::vector<hierro::PluginId> ManaFieldPlugin::after_plugins() const {
  return { hierro::plugin_id<hierro::Sprite2dPlugin>() };
}

hierro::Status ManaFieldPlugin::build(hierro::App& app) {
  app.world().ensure_resource<AdditiveGlowQueue>();

  app.add_system(hierro::Stage::First, [](hierro::World& world) {
    world.ensure_resource<AdditiveGlowQueue>().clear();
  });

  app.add_system(hierro::Stage::Startup, [](hierro::World& world) -> hierro::Status {
    auto* render = world.try_resource<hierro::RenderDevice>();
    if (!render) {
      return hierro::Ok();
    }
    auto& graph = render->graph();
    const auto hdr = graph.find_image("scene2d.hdr");
    if (!hdr) {
      return hierro::FailedPrecondition("mana_field requires scene2d.hdr");
    }
    // Naming the pass "material_2d_*" makes PostProcess2dPlugin automatically wait for it.
    // Order strictly after sprite_2d and any foreground material_2d passes so the
    // render graph has a single deterministic chain on scene2d.hdr.
    std::vector<std::string> existing_passes;
    for (const auto& info : graph.pass_infos()) {
      if (info.name == "sprite_2d" || info.name.starts_with("material_2d_")) {
        existing_passes.push_back(info.name);
      }
    }
    auto& pass = graph.add_pass("material_2d_mana_field");
    for (const auto& dep_name : existing_passes) {
      if (auto* dep = graph.find_pass(dep_name); dep) {
        pass.after(*dep);
      }
    }
    pass.write_color(hierro::ColorAttachment { *hdr, hierro::LoadOp::eLoad, {} });
    RETURN_IF_ERROR(pass.attach_pipeline(
      "shaders/phantasmaria_mana_field.spv",
      hierro::GraphicsPipelineState {
        .cull_mode = hierro::CullMode::eNone,
        .depth_test = false,
        .depth_write = false,
        .blend = hierro::BlendMode::eAdditive,
      }
    ));

    auto* world_ptr = &world;
    pass.on_execute([world_ptr](hierro::RenderContext& ctx) -> hierro::Status {
      auto* queue = world_ptr->try_resource<AdditiveGlowQueue>();
      if (!queue || queue->items.empty()) {
        return hierro::Ok();
      }
      hierro::Camera2d camera;
      bool found_camera = false;
      for (const auto entity : world_ptr->registry().view<const hierro::Camera2d>()) {
        const auto& candidate = world_ptr->registry().get<hierro::Camera2d>(entity);
        if (candidate.active) {
          camera = candidate;
          found_camera = true;
          break;
        }
      }
      if (!found_camera) {
        return hierro::Ok();
      }
      const auto extent = ctx.extent();
      ManaFieldFrameUbo frame;
      frame.view_proj = hierro::view_proj_2d(camera, extent);
      frame.viewport_time = glm::vec4(
        float(std::max(extent.width, 1u)),
        float(std::max(extent.height, 1u)),
        world_ptr->try_resource<hierro::Time>()
          ? float(world_ptr->resource<hierro::Time>().elapsed_seconds)
          : 0.f,
        0.f
      );
      ASSIGN_OR_RETURN(auto frame_addr, ctx.upload_transient(frame));
      ASSIGN_OR_RETURN(
        auto inst_addr,
        ctx.upload_transient(
          queue->items.data(),
          queue->items.size() * sizeof(GlowInstanceGpu),
          16
        )
      );
      ctx.push_data(ManaFieldPush { inst_addr, frame_addr });
      // Single instanced draw with first_instance = 0 (100% exact SV_InstanceID).
      ctx.draw(6, static_cast<uint32_t>(queue->items.size()), 0, 0);
      return hierro::Ok();
    });
    return hierro::Ok();
  });

  return hierro::Ok();
}

} // namespace phantasmaria
