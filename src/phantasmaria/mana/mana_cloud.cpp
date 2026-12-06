#include "phantasmaria/mana/mana_cloud.hpp"


#include <hierro/core/app.hpp>
#include <hierro/core/time.hpp>
#include <hierro/core/world.hpp>
#include <hierro/render/context.hpp>
#include <hierro/render/pass.hpp>
#include <hierro/render/render_plugin.hpp>
#include <hierro/scene/extract.hpp>
#include <hierro/scene/render_data.hpp>
#include <hierro/scene/scene_plugin.hpp>

#include <algorithm>
#include <array>
#include <cstdint>

namespace phantasmaria {
namespace {

struct ManaCloudFrameUbo {
  glm::mat4 view { 1.f };
  glm::mat4 proj { 1.f };
  glm::vec4 camera_pos { 0.f };
};

} // namespace

std::string_view ManaCloudPlugin::name() const {
  return "phantasmaria_mana_cloud";
}

std::vector<hierro::PluginId> ManaCloudPlugin::requires_plugins() const {
  return {
    hierro::plugin_id<hierro::RenderPlugin>(),
    hierro::plugin_id<hierro::ScenePlugin>(),
  };
}

std::vector<std::string_view> ManaCloudPlugin::after_slots() const {
  return { "main_renderer", "skybox", "transparent_renderer" };
}

hierro::Status ManaCloudPlugin::build(hierro::App& app) {
  app.world().ensure_resource<hierro::Assets<ManaCloudMaterial>>();
  app.world().ensure_resource<ManaCloudAssets>();
  app.world().ensure_resource<ManaCloudDraws>();

  app.add_system(
    hierro::Stage::Startup,
    [](hierro::World& world) -> hierro::Status {
      auto* render = world.try_resource<hierro::RenderDevice>();
      if (!render) {
        return hierro::FailedPrecondition("mana cloud requires a render device");
      }
      auto& assets = world.ensure_resource<ManaCloudAssets>();
      ASSIGN_OR_RETURN(
        assets.quad,
        hierro::add_mesh(world, hierro::MeshData::quad())
      );
      auto* materials = world.try_resource<hierro::Assets<ManaCloudMaterial>>();
      if (!materials) {
        return hierro::FailedPrecondition("mana cloud material registry is missing");
      }
      const std::array<ManaCloudMaterial, 4> definitions = {
        ManaCloudMaterial {
          .tint = { 0.12f, 0.85f, 1.15f, 1.f },
          .intensity = 0.46f,
          .softness = 0.85f,
        },
        ManaCloudMaterial {
          .tint = { 0.16f, 1.0f, 0.5f, 1.f },
          .intensity = 0.4f,
          .softness = 0.9f,
        },
        ManaCloudMaterial {
          .tint = { 1.0f, 0.18f, 0.54f, 1.f },
          .intensity = 0.44f,
          .softness = 0.82f,
        },
        ManaCloudMaterial {
          .tint = { 0.8f, 0.06f, 1.0f, 1.f },
          .intensity = 0.4f,
          .softness = 0.8f,
        },
      };
      for (std::size_t i = 0; i < definitions.size(); ++i) {
        assets.materials[i] = materials->add(definitions[i]);
      }

      auto& graph = render->graph();
      auto color_target = graph.find_image(std::string(hierro::graph_slots::kHdrColor));
      if (!color_target) {
        graph.add_diagnostic("mana cloud skipped: missing scene HDR target");
        return hierro::Ok();
      }
      const auto depth_target = graph.find_image(std::string(hierro::graph_slots::kMainDepth));
      const auto msaa_target = graph.find_image(std::string(hierro::graph_slots::kMsaaColor));
      const bool use_msaa = msaa_target && graph.image_samples(*msaa_target) != hierro::SampleCount::e1;
      const hierro::SampleCount samples = use_msaa ? graph.image_samples(*msaa_target)
                                                   : hierro::SampleCount::e1;

      auto& pass = graph.add_pass("mana_cloud");
      if (auto* transparent = graph.find_pass("transparent_pbr"); transparent) {
        pass.after(*transparent);
      }
      if (auto* skybox = graph.find_pass("mesh_skybox"); skybox) {
        pass.after(*skybox);
      }
      if (use_msaa) {
        pass.write_color(hierro::ColorAttachment {
          *msaa_target,
          hierro::LoadOp::eLoad,
          {},
          *color_target,
        });
      } else {
        pass.write_color(hierro::ColorAttachment { *color_target, hierro::LoadOp::eLoad, {} });
      }
      if (depth_target) {
        pass.write_depth(hierro::DepthAttachment { *depth_target, hierro::LoadOp::eLoad, 1.f, 0 });
      }
      RETURN_IF_ERROR(pass.attach_pipeline(
        "shaders/phantasmaria_mana_cloud.spv",
        hierro::GraphicsPipelineState {
          .cull_mode = hierro::CullMode::eNone,
          .depth_compare = hierro::CompareOp::eLessOrEqual,
          .depth_test = depth_target.has_value(),
          .depth_write = false,
          .blend = hierro::BlendMode::eAdditive,
          .samples = samples,
        }
      ));
      // This pass is registered after TAA/PostProcess because the plugin is
      // assembled after DefaultPlugins. Reverse the declaration-order hazard
      // with explicit dependencies so the additive glow is composited before
      // bloom and the final tonemap. TAA intentionally stays untouched: adding
      // it here would create a write-after-read dependency cycle.
      if (auto* bloom = graph.find_pass("bloom_prefilter"); bloom) {
        bloom->after(pass);
      }
      if (auto* post = graph.find_pass("post_tonemap"); post) {
        post->after(pass);
      }

      auto* world_ptr = &world;
      pass.on_execute([world_ptr](hierro::RenderContext& ctx) -> hierro::Status {
        auto* draws = world_ptr->try_resource<ManaCloudDraws>();
        auto* assets = world_ptr->try_resource<hierro::Assets<ManaCloudMaterial>>();
        auto* render_ptr = world_ptr->try_resource<hierro::RenderDevice>();
        const auto* time = world_ptr->try_resource<hierro::Time>();
        if (!draws || draws->items.empty() || !assets || !render_ptr) {
          return hierro::Ok();
        }
        const auto& camera = world_ptr->resource<hierro::FrameCamera>();
        if (!camera.valid) {
          return hierro::Ok();
        }
        ManaCloudFrameUbo frame;
        frame.view = camera.view;
        frame.proj = camera.proj;
        frame.camera_pos = glm::vec4(camera.camera_pos, time ? float(time->elapsed_seconds) : 0.f);
        ASSIGN_OR_RETURN(auto frame_address, ctx.upload_transient(frame));

        std::array<hierro::GpuAddress, 16> material_addresses {};
        std::array<uint8_t, 16> material_cached {};
        for (const auto& draw : draws->items) {
          const auto* material = assets->get(draw.material);
          if (!material) {
            continue;
          }
          hierro::GpuAddress material_address = 0;
          const uint32_t material_index = draw.material.index;
          if (material_index < material_addresses.size() && material_cached[material_index]) {
            material_address = material_addresses[material_index];
          } else {
            ASSIGN_OR_RETURN(
              material_address,
              ctx.upload_transient(material->uniform_data(render_ptr->resources()))
            );
            if (material_index < material_addresses.size()) {
              material_addresses[material_index] = material_address;
              material_cached[material_index] = 1;
            }
          }
          ctx.push_data(hierro::CustomMaterialDrawPush {
            .material = hierro::CustomMaterialPush {
              draw.model,
              frame_address,
              material_address,
            },
            .vertices = draw.mesh.verts,
            .indices = draw.mesh.indices,
          });
          ctx.draw(draw.index_count);
        }
        return hierro::Ok();
      });
      return hierro::Ok();
    }
  );

  app
    .add_system(
      hierro::Stage::RenderExtract,
      [](hierro::World& world) {
        auto* render = world.try_resource<hierro::RenderDevice>();
        auto* camera = world.try_resource<hierro::FrameCamera>();
        auto* assets = world.try_resource<hierro::Assets<ManaCloudMaterial>>();
        auto* output = world.try_resource<ManaCloudDraws>();
        if (!render || !camera || !assets || !output) {
          return;
        }
        output->items.clear();
        auto& registry = world.registry();
        auto& resources = render->resources();
        for (const auto entity :
             registry.view<const hierro::WorldTransform, const hierro::MaterialMesh<ManaCloudMaterial>>()) {
          const auto& mesh = registry.get<hierro::MaterialMesh<ManaCloudMaterial>>(entity);
          if (!mesh.visible || !hierro::material_detail::entity_visible(registry, entity)) {
            continue;
          }
          const auto* layers = registry.try_get<hierro::RenderLayers>(entity);
          const auto entity_layers = layers ? *layers : hierro::RenderLayers::layer(0);
          if (!entity_layers.intersects(camera->layers)) {
            continue;
          }
          if (!assets->get(mesh.material)) {
            continue;
          }
          const auto address = resources.mesh_address(mesh.mesh);
          if (!address) {
            continue;
          }
          const auto& transform = registry.get<hierro::WorldTransform>(entity);
          output->items.push_back(
            ManaCloudDraw {
              .model = transform.matrix,
              .mesh = *address,
              .index_count = address->index_count,
              .material = mesh.material,
              .camera_distance = glm::length(glm::vec3(transform.matrix[3]) - camera->camera_pos),
            }
          );
        }
        std::stable_sort(
          output->items.begin(),
          output->items.end(),
          [](const ManaCloudDraw& left, const ManaCloudDraw& right) {
            return left.camera_distance > right.camera_distance;
          }
        );
      }
    )
    .after_system("scene_extract");

  return hierro::Ok();
}

} // namespace phantasmaria
