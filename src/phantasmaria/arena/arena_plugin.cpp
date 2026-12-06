#include "phantasmaria/arena/arena_plugin.hpp"

#include "phantasmaria/arena/procedural_textures.hpp"
#include "phantasmaria/audio/audio_synth.hpp"
#include "phantasmaria/core/game_types.hpp"
#include "phantasmaria/core/game_util.hpp"

#include <hierro/core/app.hpp>
#include <hierro/core/assets.hpp>
#include <hierro/core/debug_panel.hpp>
#include <hierro/core/time.hpp>
#include <hierro/render/geometry.hpp>
#include <hierro/render/render_plugin.hpp>
#include <hierro/scene/scene.hpp>
#include <hierro/scene/post/post_process_plugin.hpp>
#include <hierro/scene/scene_plugin.hpp>
#include <hierro/scene/transform_plugin.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_inverse.hpp>
#include <tuple>
#include <utility>

namespace phantasmaria {
namespace {

uint32_t next_random(uint32_t& state) {
  state ^= state << 13u;
  state ^= state >> 17u;
  state ^= state << 5u;
  return state;
}

float random_unit(uint32_t& state) {
  return float(next_random(state) & 0x00ffffffu) / float(0x00ffffffu);
}

void append_mesh(
  hierro::MeshData& destination,
  const hierro::MeshData& source,
  const glm::mat4& transform
) {
  const uint32_t offset = static_cast<uint32_t>(destination.vertices.size());
  const glm::mat3 normal_matrix = glm::transpose(glm::inverse(glm::mat3(transform)));
  for (const auto& vertex : source.vertices) {
    auto copy = vertex;
    copy.pos = glm::vec3(transform * glm::vec4(vertex.pos, 1.f));
    copy.normal = glm::normalize(normal_matrix * vertex.normal);
    destination.vertices.push_back(copy);
  }
  for (const uint32_t index : source.indices) {
    destination.indices.push_back(offset + index);
  }
}

void append_cylinder(
  hierro::MeshData& mesh,
  glm::vec3 start,
  glm::vec3 end,
  float start_radius,
  float end_radius,
  uint32_t segments
) {
  const glm::vec3 axis = end - start;
  const float length = glm::length(axis);
  if (length < 1e-4f) {
    return;
  }
  const glm::vec3 direction = axis / length;
  const glm::vec3 reference = std::abs(direction.y) < 0.92f ? glm::vec3(0.f, 1.f, 0.f)
                                                             : glm::vec3(1.f, 0.f, 0.f);
  const glm::vec3 right = glm::normalize(glm::cross(direction, reference));
  const glm::vec3 up = glm::cross(right, direction);
  const uint32_t first = static_cast<uint32_t>(mesh.vertices.size());
  for (uint32_t i = 0; i <= segments; ++i) {
    const float angle = float(i) / float(segments) * game::kTau;
    const glm::vec3 normal = right * std::cos(angle) + up * std::sin(angle);
    mesh.vertices.push_back(
      hierro::Vertex {
        .pos = start + normal * start_radius,
        .color = { 1.f, 1.f, 1.f },
        .tex_coord = { float(i) / float(segments), 0.f },
        .normal = normal,
        .tangent = { 1.f, 0.f, 0.f, 1.f },
      }
    );
    mesh.vertices.push_back(
      hierro::Vertex {
        .pos = end + normal * end_radius,
        .color = { 1.f, 1.f, 1.f },
        .tex_coord = { float(i) / float(segments), 1.f },
        .normal = normal,
        .tangent = { 1.f, 0.f, 0.f, 1.f },
      }
    );
  }
  for (uint32_t i = 0; i < segments; ++i) {
    const uint32_t a = first + i * 2;
    const uint32_t b = a + 2;
    mesh.indices.insert(mesh.indices.end(), { a, a + 1, b, a + 1, b + 1, b });
  }
}

void grow_fractal(
  hierro::MeshData& mesh,
  uint32_t& rng,
  glm::vec3 base,
  glm::vec3 direction,
  float length,
  float radius,
  int depth
) {
  const glm::vec3 end = base + direction * length;
  append_cylinder(mesh, base, end, radius, radius * 0.62f, 6);
  if (depth <= 0) {
    const auto tip = hierro::MeshData::sphere(6, 4);
    append_mesh(
      mesh,
      tip,
      glm::translate(glm::mat4(1.f), end)
        * glm::scale(glm::mat4(1.f), glm::vec3(radius * 2.8f))
    );
    return;
  }
  const int branches = depth >= 3 ? 3 : (random_unit(rng) < 0.5f ? 2 : 3);
  const glm::vec3 reference = std::abs(direction.y) < 0.9f ? glm::vec3(0.f, 1.f, 0.f)
                                                            : glm::vec3(1.f, 0.f, 0.f);
  const glm::vec3 right = glm::normalize(glm::cross(direction, reference));
  const glm::vec3 up = glm::cross(right, direction);
  for (int i = 0; i < branches; ++i) {
    const float angle = glm::radians(360.f) * (float(i) / float(branches))
      + random_unit(rng) * 0.9f;
    const glm::vec3 branch =
      glm::normalize(direction * 0.48f + right * std::cos(angle) * 0.8f
                     + up * std::sin(angle) * 0.8f + glm::vec3(0.f, 0.34f, 0.f));
    grow_fractal(
      mesh,
      rng,
      end,
      branch,
      length * (0.58f + random_unit(rng) * 0.08f),
      radius * 0.6f,
      depth - 1
    );
  }
}

hierro::MeshData make_plant_mesh() {
  hierro::MeshData mesh;
  uint32_t rng = 0x51f15e5u;
  grow_fractal(
    mesh,
    rng,
    { 0.f, 0.f, 0.f },
    { 0.1f, 1.f, 0.04f },
    0.82f,
    0.075f,
    3
  );
  hierro::compute_tangents(mesh);
  return mesh;
}

hierro::MeshData make_player_mesh() {
  hierro::MeshData mesh;
  const auto body = hierro::MeshData::capsule(0.34f, 1.45f, 14, 8);
  append_mesh(mesh, body, glm::translate(glm::mat4(1.f), glm::vec3(0.f, 0.f, 0.f)));
  const auto core = hierro::MeshData::sphere(12, 8);
  append_mesh(
    mesh,
    core,
    glm::translate(glm::mat4(1.f), glm::vec3(0.f, 0.12f, 0.26f))
      * glm::scale(glm::mat4(1.f), glm::vec3(0.38f))
  );
  const auto shoulder = hierro::MeshData::cube();
  append_mesh(
    mesh,
    shoulder,
    glm::translate(glm::mat4(1.f), glm::vec3(0.f, 0.48f, 0.f))
      * glm::scale(glm::mat4(1.f), glm::vec3(0.88f, 0.16f, 0.34f))
  );
  hierro::compute_tangents(mesh);
  return mesh;
}

hierro::MeshData make_striker_mesh() {
  hierro::MeshData mesh;
  const auto cube = hierro::MeshData::cube();
  const auto sphere = hierro::MeshData::sphere(10, 7);
  append_mesh(
    mesh,
    cube,
    glm::translate(glm::mat4(1.f), glm::vec3(0.f, 0.f, 0.f))
      * glm::scale(glm::mat4(1.f), glm::vec3(0.92f, 0.7f, 1.15f))
  );
  append_mesh(
    mesh,
    sphere,
    glm::translate(glm::mat4(1.f), glm::vec3(0.f, 0.48f, 0.42f))
      * glm::scale(glm::mat4(1.f), glm::vec3(0.62f))
  );
  const auto arm_transform = [](float side) {
    return glm::translate(glm::mat4(1.f), glm::vec3(side * 0.68f, 0.15f, 0.15f))
      * glm::rotate(glm::mat4(1.f), side * 0.55f, glm::vec3(0.f, 0.f, 1.f))
      * glm::scale(glm::mat4(1.f), glm::vec3(0.23f, 0.72f, 0.27f));
  };
  append_mesh(mesh, cube, arm_transform(-1.f));
  append_mesh(mesh, cube, arm_transform(1.f));
  append_mesh(
    mesh,
    cube,
    glm::translate(glm::mat4(1.f), glm::vec3(0.f, 0.8f, -0.1f))
      * glm::rotate(glm::mat4(1.f), 0.25f, glm::vec3(1.f, 0.f, 0.f))
      * glm::scale(glm::mat4(1.f), glm::vec3(0.18f, 0.58f, 0.68f))
  );
  hierro::compute_tangents(mesh);
  return mesh;
}

hierro::MeshData make_caster_mesh() {
  hierro::MeshData mesh;
  const auto body = hierro::MeshData::cylinder(0.46f, 1.55f, 10);
  append_mesh(mesh, body, glm::translate(glm::mat4(1.f), glm::vec3(0.f, 0.f, 0.f)));
  const auto sphere = hierro::MeshData::sphere(12, 8);
  append_mesh(
    mesh,
    sphere,
    glm::translate(glm::mat4(1.f), glm::vec3(0.f, 0.92f, 0.f))
      * glm::scale(glm::mat4(1.f), glm::vec3(0.58f))
  );
  const auto ring = hierro::MeshData::torus(0.63f, 0.045f, 24, 6);
  append_mesh(
    mesh,
    ring,
    glm::translate(glm::mat4(1.f), glm::vec3(0.f, 0.36f, 0.f))
  );
  append_mesh(
    mesh,
    ring,
    glm::translate(glm::mat4(1.f), glm::vec3(0.f, -0.25f, 0.f))
      * glm::rotate(glm::mat4(1.f), 0.7f, glm::vec3(1.f, 0.f, 0.f))
  );
  hierro::compute_tangents(mesh);
  return mesh;
}

void append_uv_face(
  hierro::MeshData& mesh,
  glm::vec3 a,
  glm::vec3 b,
  glm::vec3 c,
  glm::vec3 d,
  glm::vec2 uv_a,
  glm::vec2 uv_b,
  glm::vec2 uv_c,
  glm::vec2 uv_d
) {
  const uint32_t first = static_cast<uint32_t>(mesh.vertices.size());
  const glm::vec3 normal = glm::normalize(glm::cross(b - a, c - a));
  mesh.vertices.push_back(
    hierro::Vertex { a, { 1.f, 1.f, 1.f }, uv_a, normal, { 1.f, 0.f, 0.f, 1.f } }
  );
  mesh.vertices.push_back(
    hierro::Vertex { b, { 1.f, 1.f, 1.f }, uv_b, normal, { 1.f, 0.f, 0.f, 1.f } }
  );
  mesh.vertices.push_back(
    hierro::Vertex { c, { 1.f, 1.f, 1.f }, uv_c, normal, { 1.f, 0.f, 0.f, 1.f } }
  );
  mesh.vertices.push_back(
    hierro::Vertex { d, { 1.f, 1.f, 1.f }, uv_d, normal, { 1.f, 0.f, 0.f, 1.f } }
  );
  mesh.indices.insert(
    mesh.indices.end(),
    { first, first + 1, first + 2, first, first + 2, first + 3 }
  );
}

hierro::MeshData make_textured_box(
  float width,
  float height,
  float depth,
  float uv_per_meter
) {
  hierro::MeshData mesh;
  const float hx = width * 0.5f;
  const float hy = height * 0.5f;
  const float hz = depth * 0.5f;
  const float ux = width * uv_per_meter;
  const float uy = height * uv_per_meter;
  const float uz = depth * uv_per_meter;
  append_uv_face(
    mesh,
    { -hx, -hy, hz },
    { hx, -hy, hz },
    { hx, hy, hz },
    { -hx, hy, hz },
    { 0.f, 0.f },
    { ux, 0.f },
    { ux, uy },
    { 0.f, uy }
  );
  append_uv_face(
    mesh,
    { hx, -hy, -hz },
    { -hx, -hy, -hz },
    { -hx, hy, -hz },
    { hx, hy, -hz },
    { 0.f, 0.f },
    { ux, 0.f },
    { ux, uy },
    { 0.f, uy }
  );
  append_uv_face(
    mesh,
    { hx, -hy, hz },
    { hx, -hy, -hz },
    { hx, hy, -hz },
    { hx, hy, hz },
    { 0.f, 0.f },
    { uz, 0.f },
    { uz, uy },
    { 0.f, uy }
  );
  append_uv_face(
    mesh,
    { -hx, -hy, -hz },
    { -hx, -hy, hz },
    { -hx, hy, hz },
    { -hx, hy, -hz },
    { 0.f, 0.f },
    { uz, 0.f },
    { uz, uy },
    { 0.f, uy }
  );
  append_uv_face(
    mesh,
    { -hx, hy, hz },
    { hx, hy, hz },
    { hx, hy, -hz },
    { -hx, hy, -hz },
    { 0.f, 0.f },
    { ux, 0.f },
    { ux, uz },
    { 0.f, uz }
  );
  append_uv_face(
    mesh,
    { -hx, -hy, -hz },
    { hx, -hy, -hz },
    { hx, -hy, hz },
    { -hx, -hy, hz },
    { 0.f, 0.f },
    { ux, 0.f },
    { ux, uz },
    { 0.f, uz }
  );
  hierro::compute_tangents(mesh);
  return mesh;
}

void scale_uvs(hierro::MeshData& mesh, float u_scale, float v_scale) {
  for (auto& vertex : mesh.vertices) {
    vertex.tex_coord.x *= u_scale;
    vertex.tex_coord.y *= v_scale;
  }
  hierro::compute_tangents(mesh);
}

void spawn_static_mesh(
  hierro::World& world,
  hierro::MeshHandle mesh,
  hierro::MaterialHandle material,
  hierro::Transform transform
) {
  hierro::spawn_mesh(world, std::move(transform), mesh, material);
}

void spawn_pillar(hierro::World& world, const ArenaAssets& assets, float x, float z) {
  world.spawn(
    Position2D { x, z },
    Velocity2D {},
    VisualHeight { 1.6f },
    VisualScale { 1.f },
    Facing2D { 0.f, false, 0.f },
    hierro::Transform::from_xyz(x, 1.6f, z),
    hierro::MeshRenderer { assets.cylinder, assets.pillar, true },
    TagEntity { .text = {}, .kind = TagKind::Pillar, .height = 3.95f }
  );
  spawn_static_mesh(
    world,
    assets.cube,
    assets.ruin,
    hierro::Transform::from_xyz(x, 0.16f, z).with_scale({ 1.55f, 0.32f, 1.55f })
  );
  spawn_static_mesh(
    world,
    assets.cube,
    assets.ruin,
    hierro::Transform::from_xyz(x, 3.3f, z).with_scale({ 1.35f, 0.26f, 1.35f })
  );
}

} // namespace

std::string_view ArenaPlugin::name() const {
  return "phantasmaria_arena";
}

std::vector<hierro::PluginId> ArenaPlugin::requires_plugins() const {
  return {
    hierro::plugin_id<hierro::RenderPlugin>(),
    hierro::plugin_id<hierro::ScenePlugin>(),
  };
}

hierro::Status ArenaPlugin::build(hierro::App& app) {
  app.world().ensure_resource<ArenaAssets>();
  app.world().ensure_resource<Effects>();
  app.world().ensure_resource<CameraRig>();
  app.world().ensure_resource<Rng>();

  app.add_system(
    hierro::Stage::Startup,
    [](hierro::World& world) -> hierro::Status {
      auto* render = world.try_resource<hierro::RenderDevice>();
      if (!render) {
        return hierro::FailedPrecondition("arena requires a render device");
      }
      world.ensure_resource<hierro::DebugOverlayState>().visible = false;
      build_synth_bank(world.ensure_resource<SynthBank>());

      ASSIGN_OR_RETURN(auto textures, create_temple_textures(render->resources()));

      auto& assets = world.ensure_resource<ArenaAssets>();
      {
        auto floor = hierro::MeshData::plane(44.f, 32.f, 4, 4);
        scale_uvs(floor, 4.f, 3.f);
        ASSIGN_OR_RETURN(assets.floor, hierro::add_mesh(world, floor));
      }
      ASSIGN_OR_RETURN(assets.cube, hierro::add_mesh(world, hierro::MeshData::cube()));
      ASSIGN_OR_RETURN(assets.sphere, hierro::add_mesh(world, hierro::MeshData::sphere(12, 8)));
      {
        auto cylinder = hierro::MeshData::cylinder(0.64f, 3.2f, 12);
        scale_uvs(cylinder, 1.f, 1.f);
        ASSIGN_OR_RETURN(assets.cylinder, hierro::add_mesh(world, cylinder));
      }
      ASSIGN_OR_RETURN(
        assets.capsule,
        hierro::add_mesh(world, hierro::MeshData::capsule(0.34f, 1.45f, 14, 8))
      );
      ASSIGN_OR_RETURN(
        assets.torus,
        hierro::add_mesh(world, hierro::MeshData::torus(1.2f, 0.035f, 32, 8))
      );
      ASSIGN_OR_RETURN(assets.plant, hierro::add_mesh(world, make_plant_mesh()));
      ASSIGN_OR_RETURN(assets.player, hierro::add_mesh(world, make_player_mesh()));
      ASSIGN_OR_RETURN(assets.striker, hierro::add_mesh(world, make_striker_mesh()));
      ASSIGN_OR_RETURN(assets.caster, hierro::add_mesh(world, make_caster_mesh()));

      const auto make_stone = [&](glm::vec4 base_color, float metallic, float roughness, float normal_scale) {
        auto material = hierro::StandardMaterial::pbr(base_color, metallic, roughness);
        material.albedo_texture = textures.albedo;
        material.normal_texture = textures.normal;
        material.metallic_roughness_texture = textures.metallic_roughness;
        material.normal_scale = normal_scale;
        return hierro::add_material(world, material);
      };
      assets.basalt = make_stone({ 1.f, 1.f, 1.f, 1.f }, 0.04f, 0.68f, 0.95f);
      assets.pillar = make_stone({ 0.92f, 0.97f, 1.f, 1.f }, 0.04f, 0.65f, 0.9f);
      assets.ruin = make_stone({ 0.65f, 0.72f, 0.82f, 1.f }, 0.03f, 0.72f, 1.f);
      assets.base = make_stone({ 0.54f, 0.59f, 0.69f, 1.f }, 0.03f, 0.74f, 0.8f);
      assets.foreground = make_stone({ 0.28f, 0.32f, 0.4f, 1.f }, 0.02f, 0.78f, 0.9f);
      assets.abyss_stone = make_stone({ 0.24f, 0.29f, 0.38f, 1.f }, 0.18f, 0.34f, 0.65f);

      assets.abyss_glow_cool = hierro::add_material(
        world,
        hierro::StandardMaterial::pbr({ 0.002f, 0.005f, 0.012f, 1.f }, 0.f, 0.3f)
      );
      assets.abyss_glow_violet = hierro::add_material(
        world,
        hierro::StandardMaterial::pbr({ 0.01f, 0.002f, 0.018f, 1.f }, 0.f, 0.3f)
      );
      auto* materials = world.try_resource<hierro::Assets<hierro::StandardMaterial>>();
      if (!materials) {
        return hierro::FailedPrecondition("arena requires StandardMaterial assets");
      }
      if (auto* glow = materials->get(assets.abyss_glow_cool); glow) {
        glow->emissive = { 0.006f, 0.035f, 0.06f };
      }
      if (auto* glow = materials->get(assets.abyss_glow_violet); glow) {
        glow->emissive = { 0.035f, 0.004f, 0.07f };
      }

      assets.player_mat = hierro::add_material(
        world,
        hierro::StandardMaterial::pbr({ 0.09f, 0.42f, 0.62f, 1.f }, 0.16f, 0.2f)
      );
      if (auto* player_material = materials->get(assets.player_mat); player_material) {
        player_material->emissive = { 0.04f, 0.2f, 0.38f };
      }
      assets.striker_mat = hierro::add_material(
        world,
        hierro::StandardMaterial::pbr({ 0.16f, 0.025f, 0.018f, 1.f }, 0.12f, 0.3f)
      );
      if (auto* material = materials->get(assets.striker_mat); material) {
        material->emissive = { 0.4f, 0.012f, 0.004f };
      }
      assets.caster_mat = hierro::add_material(
        world,
        hierro::StandardMaterial::pbr({ 0.09f, 0.025f, 0.13f, 1.f }, 0.2f, 0.26f)
      );
      if (auto* material = materials->get(assets.caster_mat); material) {
        material->emissive = { 0.2f, 0.02f, 0.55f };
      }
      assets.plant_mat = hierro::add_material(
        world,
        hierro::StandardMaterial::pbr({ 0.025f, 0.13f, 0.08f, 1.f }, 0.1f, 0.26f)
      );
      if (auto* material = materials->get(assets.plant_mat); material) {
        material->emissive = { 0.05f, 0.95f, 0.42f };
      }

      const auto spell_material = [&](glm::vec3 color) {
        return hierro::add_material(
          world,
          hierro::StandardMaterial::pbr(
            { color.r * 0.12f, color.g * 0.12f, color.b * 0.12f, 1.f },
            0.05f,
            0.12f
          )
        );
      };
      assets.spell_fire = spell_material({ 1.f, 0.34f, 0.08f });
      assets.spell_volt = spell_material({ 0.35f, 0.9f, 1.f });
      assets.spell_verdant = spell_material({ 0.22f, 1.f, 0.58f });
      assets.spell_void = spell_material({ 0.82f, 0.18f, 1.f });
      const std::array<std::pair<hierro::MaterialHandle*, glm::vec3>, 4> spells = {
        std::pair { &assets.spell_fire, glm::vec3(3.2f, 0.55f, 0.05f) },
        std::pair { &assets.spell_volt, glm::vec3(0.45f, 2.4f, 3.2f) },
        std::pair { &assets.spell_verdant, glm::vec3(0.25f, 3.0f, 1.1f) },
        std::pair { &assets.spell_void, glm::vec3(2.4f, 0.2f, 3.2f) },
      };
      for (const auto& [handle, emissive] : spells) {
        if (auto* material = materials->get(*handle); material) {
          material->emissive = emissive;
        }
      }

      world.ensure_resource<hierro::Environment>().ibl_intensity = 0.32f;
      auto& environment = world.resource<hierro::Environment>();
      auto& post_settings = world.ensure_resource<hierro::PostProcessSettings>();
      post_settings.enabled = true;
      post_settings.bloom_enabled = true;
      post_settings.enable_bloom = true;
      post_settings.bloom_threshold = 0.88f;
      post_settings.bloom_soft_knee = 0.62f;
      post_settings.bloom_intensity = 0.075f;
      post_settings.exposure = 1.04f;
      environment.sky_zenith = { 0.008f, 0.014f, 0.034f };
      environment.sky_horizon = { 0.035f, 0.06f, 0.11f };
      environment.ground_color = { 0.004f, 0.006f, 0.012f };
      environment.draw_skybox = true;

      world.spawn(
        hierro::DirectionalLight {
          .direction = glm::normalize(glm::vec3(0.38f, -0.3f, 0.88f)),
          .color = { 0.6f, 0.72f, 1.f },
          .intensity = 4.6f,
          .cast_shadows = true,
          .shadow_max_distance = 100.f,
          .shadow_bias = 0.0007f,
        }
      );

      const auto yaw = [](float radians) {
        return glm::angleAxis(radians, glm::vec3(0.f, 1.f, 0.f));
      };
      const auto spawn_textured_box =
        [&](float width, float height, float depth, glm::vec3 center, glm::quat rotation,
            hierro::MaterialHandle material, float uv_scale) -> hierro::Status {
        ASSIGN_OR_RETURN(auto mesh, hierro::add_mesh(world, make_textured_box(width, height, depth, uv_scale)));
        hierro::spawn_mesh(
          world,
          hierro::Transform::from_translation(center).with_rotation(rotation),
          mesh,
          material
        );
        return hierro::Ok();
      };
      const auto spawn_abyss_box =
        [&](float width, float height, float depth, glm::vec3 center, glm::quat rotation,
            hierro::MaterialHandle material, float uv_scale, AbyssDecoration decoration)
          -> hierro::Status {
        ASSIGN_OR_RETURN(auto mesh, hierro::add_mesh(world, make_textured_box(width, height, depth, uv_scale)));
        const auto entity = hierro::spawn_mesh(
          world,
          hierro::Transform::from_translation(center).with_rotation(rotation),
          mesh,
          material
        );
        decoration.origin = center;
        world.registry().emplace<AbyssDecoration>(entity, decoration);
        return hierro::Ok();
      };
      const auto spawn_abyss_ring =
        [&](glm::vec3 center, float radius, hierro::MaterialHandle material,
            float tilt_x, float tilt_z, float phase) {
        const auto entity = hierro::spawn_mesh(
          world,
          hierro::Transform::from_translation(center).with_scale({ radius, radius, radius }),
          assets.torus,
          material
        );
        world.registry().emplace<AbyssDecoration>(
          entity,
          AbyssDecoration {
            .origin = center,
            .bob_amplitude = 0.35f + radius * 0.035f,
            .bob_speed = 0.12f + radius * 0.01f,
            .phase = phase,
            .spin_speed = 0.018f,
            .tilt_x = tilt_x,
            .tilt_z = tilt_z,
          }
        );
      };

      // Playfield rim and the thick floating foundation.
      RETURN_IF_ERROR(spawn_textured_box(
        46.f, 1.2f, 34.f, { 0.f, -0.63f, 0.f }, yaw(0.f), assets.base, 0.18f
      ));
      // The foundation flares outward as it descends, giving the floating
      // temple a readable stepped/heavy silhouette from the low camera.
      RETURN_IF_ERROR(spawn_textured_box(
        50.f, 1.8f, 38.f, { 0.f, -1.34f, 0.f }, yaw(0.f), assets.base, 0.18f
      ));
      RETURN_IF_ERROR(spawn_textured_box(
        54.f, 2.f, 42.f, { 0.f, -3.24f, 0.f }, yaw(0.f), assets.base, 0.18f
      ));
      RETURN_IF_ERROR(spawn_textured_box(
        58.f, 2.4f, 46.f, { 0.f, -5.44f, 0.f }, yaw(0.f), assets.base, 0.18f
      ));
      RETURN_IF_ERROR(spawn_textured_box(
        62.f, 2.8f, 50.f, { 0.f, -8.04f, 0.f }, yaw(0.f), assets.base, 0.18f
      ));
      // Thin lighter cornice bands catch the moon and separate each step.
      const std::array<std::tuple<float, float, float>, 3> cornices = {
        std::tuple { 47.f, 35.f, -0.08f },
        std::tuple { 51.f, 39.f, -0.5f },
        std::tuple { 55.f, 43.f, -2.35f },
      };
      for (const auto& [width, depth, y_value] : cornices) {
        RETURN_IF_ERROR(spawn_textured_box(
          width, 0.18f, 0.55f, { 0.f, y_value, depth * 0.5f }, yaw(0.f), assets.ruin, 0.25f
        ));
        RETURN_IF_ERROR(spawn_textured_box(
          width, 0.18f, 0.55f, { 0.f, y_value, -depth * 0.5f }, yaw(0.f), assets.ruin, 0.25f
        ));
        RETURN_IF_ERROR(spawn_textured_box(
          0.55f, 0.18f, depth, { width * 0.5f, y_value, 0.f }, yaw(0.f), assets.ruin, 0.25f
        ));
        RETURN_IF_ERROR(spawn_textured_box(
          0.55f, 0.18f, depth, { -width * 0.5f, y_value, 0.f }, yaw(0.f), assets.ruin, 0.25f
        ));
      }

      spawn_static_mesh(
        world,
        assets.floor,
        assets.basalt,
        hierro::Transform::from_xyz(0.f, 0.005f, 0.f)
      );

      // A broken stair flight anchors the near side of the foundation and
      // makes the stepped drop readable from the low camera.
      for (int step_index = 0; step_index < 4; ++step_index) {
        const float top = -0.12f - float(step_index) * 0.5f;
        RETURN_IF_ERROR(spawn_textured_box(
          9.5f - float(step_index) * 0.45f,
          0.42f,
          1.25f,
          { 12.5f, top - 0.21f, 17.45f + float(step_index) * 1.15f },
          yaw(0.f),
          assets.ruin,
          0.24f
        ));
      }

      // Broken parapet fragments around the open edge. The gaps are deliberate:
      // they let the low camera read the abyss beyond the slab.
      const std::array<glm::vec3, 5> north_parapet = {
        glm::vec3(-17.f, 0.26f, 17.1f),
        glm::vec3(-8.5f, 0.34f, 17.1f),
        glm::vec3(0.f, 0.22f, 17.1f),
        glm::vec3(8.5f, 0.31f, 17.1f),
        glm::vec3(17.f, 0.27f, 17.1f),
      };
      for (const auto& position : north_parapet) {
        RETURN_IF_ERROR(spawn_textured_box(
          6.2f, position.y * 2.f, 0.8f, position, yaw(0.f), assets.ruin, 0.24f
        ));
      }
      for (const auto& position : north_parapet) {
        RETURN_IF_ERROR(spawn_textured_box(
          6.2f, position.y * 2.f, 0.8f,
          { position.x, position.y, -17.1f }, yaw(0.f), assets.ruin, 0.24f
        ));
      }
      const std::array<glm::vec3, 4> east_parapet = {
        glm::vec3(22.1f, 0.28f, -12.f),
        glm::vec3(22.1f, 0.23f, -4.f),
        glm::vec3(22.1f, 0.33f, 4.f),
        glm::vec3(22.1f, 0.25f, 12.f),
      };
      for (const auto& position : east_parapet) {
        RETURN_IF_ERROR(spawn_textured_box(
          7.f, position.y * 2.f, 0.8f, position, yaw(glm::radians(90.f)), assets.ruin, 0.24f
        ));
        RETURN_IF_ERROR(spawn_textured_box(
          7.f, position.y * 2.f, 0.8f, { -position.x, position.y, position.z },
          yaw(glm::radians(90.f)), assets.ruin, 0.24f
        ));
      }

      uint32_t rubble_rng = 0x7e4a11u;
      for (int i = 0; i < 20; ++i) {
        const float side = i < 10 ? 1.f : -1.f;
        const float x = (random_unit(rubble_rng) * 2.f - 1.f) * 21.8f;
        const float z = side * (16.5f + random_unit(rubble_rng) * 1.8f);
        const float width = 0.5f + random_unit(rubble_rng) * 2.2f;
        const float height = 0.2f + random_unit(rubble_rng) * 0.9f;
        RETURN_IF_ERROR(spawn_textured_box(
          width, height, width * (0.6f + random_unit(rubble_rng) * 0.7f),
          { x, -0.02f + height * 0.5f, z },
          yaw(random_unit(rubble_rng) * game::kTau), assets.ruin, 0.28f
        ));
      }

      const std::array<glm::vec2, 6> pillars = {
        glm::vec2(-14.5f, -8.8f),
        glm::vec2(-8.2f, 0.f),
        glm::vec2(0.f, -9.8f),
        glm::vec2(8.2f, 0.f),
        glm::vec2(14.5f, -8.8f),
        glm::vec2(0.f, 9.8f),
      };
      for (const auto& position : pillars) {
        spawn_pillar(world, assets, position.x, position.y);
      }

      game::spawn_plant(world, -8.6f, 7.4f, false);
      game::spawn_plant(world, 9.4f, 6.4f, false);
      game::spawn_plant(world, 1.2f, -4.8f, false);
      game::spawn_plant(world, -13.4f, 10.f, false);

      // Midground ruin terrace: a lower, broken shelf that carries arches and
      // toppled masonry so the moonlight paints long shadows across the slab.
      RETURN_IF_ERROR(spawn_textured_box(
        74.f, 1.2f, 18.f, { 0.f, -2.45f, -25.5f }, yaw(0.f), assets.base, 0.16f
      ));
      RETURN_IF_ERROR(spawn_textured_box(
        13.f, 1.f, 24.f, { 29.5f, -2.5f, -6.f }, yaw(0.f), assets.base, 0.16f
      ));
      RETURN_IF_ERROR(spawn_textured_box(
        13.f, 1.f, 24.f, { -29.5f, -2.5f, -6.f }, yaw(0.f), assets.base, 0.16f
      ));

      const auto spawn_arch =
        [&](glm::vec3 base, float width, float height, float rotation_yaw, bool broken)
          -> hierro::Status {
        const glm::quat rotation = yaw(rotation_yaw);
        const glm::vec3 right = rotation * glm::vec3(1.f, 0.f, 0.f);
        const glm::vec3 forward = rotation * glm::vec3(0.f, 0.f, 1.f);
        const float left_height = height;
        const float right_height = broken ? height * 0.62f : height * 0.94f;
        RETURN_IF_ERROR(spawn_textured_box(
          1.1f, left_height, 1.1f,
          base + right * (-width * 0.5f) + glm::vec3(0.f, left_height * 0.5f, 0.f),
          rotation, assets.ruin, 0.23f
        ));
        RETURN_IF_ERROR(spawn_textured_box(
          1.1f, right_height, 1.1f,
          base + right * (width * 0.5f) + glm::vec3(0.f, right_height * 0.5f, 0.f),
          rotation, assets.ruin, 0.23f
        ));
        RETURN_IF_ERROR(spawn_textured_box(
          1.7f, 0.35f, 1.7f,
          base + right * (-width * 0.5f) + glm::vec3(0.f, left_height + 0.18f, 0.f),
          rotation, assets.ruin, 0.25f
        ));
        RETURN_IF_ERROR(spawn_textured_box(
          1.7f, 0.35f, 1.7f,
          base + right * (width * 0.5f) + glm::vec3(0.f, right_height + 0.18f, 0.f),
          rotation, assets.ruin, 0.25f
        ));
        if (!broken) {
          RETURN_IF_ERROR(spawn_textured_box(
            width + 2.2f, 0.6f, 1.2f,
            base + glm::vec3(0.f, std::min(left_height, right_height) + 0.56f, 0.f),
            rotation, assets.ruin, 0.2f
          ));
        } else {
          RETURN_IF_ERROR(spawn_textured_box(
            width * 0.9f, 0.55f, 1.f,
            base + right * (width * 0.1f) + forward * 2.2f + glm::vec3(0.f, 0.28f, 0.f),
            glm::angleAxis(0.18f, glm::vec3(1.f, 0.f, 0.f)) * rotation,
            assets.ruin,
            0.2f
          ));
        }
        return hierro::Ok();
      };

      RETURN_IF_ERROR(spawn_arch({ -15.f, -1.85f, -23.f }, 9.f, 8.f, 0.f, false));
      RETURN_IF_ERROR(spawn_arch({ 12.f, -1.85f, -27.f }, 8.f, 6.5f, 0.15f, true));
      RETURN_IF_ERROR(spawn_arch({ 29.5f, -2.f, -7.f }, 6.5f, 7.f, glm::radians(90.f), false));
      RETURN_IF_ERROR(spawn_arch({ -29.5f, -2.f, -11.f }, 6.f, 6.f, glm::radians(90.f), true));

      // Toppled drums and broken wall teeth.
      RETURN_IF_ERROR(spawn_textured_box(
        1.f, 1.f, 8.f, { -3.f, -1.35f, -22.f },
        glm::angleAxis(0.18f, glm::vec3(1.f, 0.f, 0.f)), assets.ruin, 0.22f
      ));
      RETURN_IF_ERROR(spawn_textured_box(
        1.f, 1.f, 6.f, { 7.f, -1.45f, -18.5f },
        glm::angleAxis(-0.12f, glm::vec3(0.f, 0.f, 1.f)), assets.ruin, 0.22f
      ));
      for (int i = 0; i < 8; ++i) {
        const float x = -31.f + float(i) * 9.f + random_unit(rubble_rng) * 2.f;
        const float z = -17.5f + random_unit(rubble_rng) * 3.f;
        RETURN_IF_ERROR(spawn_textured_box(
          1.8f + random_unit(rubble_rng) * 2.f,
          0.5f + random_unit(rubble_rng) * 3.2f,
          1.2f,
          { x, -1.45f, z },
          yaw((random_unit(rubble_rng) - 0.5f) * 0.8f),
          assets.ruin,
          0.25f
        ));
      }

      // Foreground: two broken pillar tips and one low slab just outside the
      // near edge. They sit in the bottom quarter of the frame and provide
      // parallax without ever occluding the playfield.
      RETURN_IF_ERROR(spawn_textured_box(
        1.7f, 3.4f, 1.7f, { -15.3f, 1.2f, 18.4f },
        yaw(0.28f), assets.ruin, 0.24f
      ));
      RETURN_IF_ERROR(spawn_textured_box(
        1.5f, 2.8f, 1.5f, { 15.5f, 1.0f, 18.6f },
        yaw(-0.48f), assets.ruin, 0.24f
      ));
      RETURN_IF_ERROR(spawn_textured_box(
        3.6f, 1.0f, 2.2f, { -9.2f, 0.2f, 18.9f },
        yaw(0.75f), assets.foreground, 0.28f
      ));

      // Abyss layer: large obsidian monoliths and dim fractal halos far below
      // and beyond the temple. These never receive logic components.
      RETURN_IF_ERROR(spawn_abyss_box(
        7.f, 20.f, 5.f, { -30.f, -5.f, -42.f },
        yaw(0.3f), assets.abyss_stone, 0.09f,
        AbyssDecoration { .bob_amplitude = 0.22f, .bob_speed = 0.15f, .phase = 0.2f, .spin_speed = 0.009f }
      ));
      RETURN_IF_ERROR(spawn_abyss_box(
        5.f, 16.f, 4.f, { 28.f, 4.f, -50.f },
        yaw(-0.4f), assets.abyss_stone, 0.09f,
        AbyssDecoration { .bob_amplitude = 0.3f, .bob_speed = 0.18f, .phase = 1.4f, .spin_speed = 0.012f }
      ));
      RETURN_IF_ERROR(spawn_abyss_box(
        4.f, 24.f, 4.f, { -12.f, 8.f, -58.f },
        yaw(0.1f), assets.abyss_stone, 0.09f,
        AbyssDecoration { .bob_amplitude = 0.4f, .bob_speed = 0.12f, .phase = 2.3f, .spin_speed = 0.007f }
      ));
      RETURN_IF_ERROR(spawn_abyss_box(
        6.f, 14.f, 5.f, { 10.f, -10.f, -45.f },
        yaw(0.7f), assets.abyss_stone, 0.09f,
        AbyssDecoration { .bob_amplitude = 0.25f, .bob_speed = 0.2f, .phase = 3.1f, .spin_speed = 0.014f }
      ));
      RETURN_IF_ERROR(spawn_abyss_box(
        5.f, 18.f, 4.f, { 42.f, -8.f, -35.f },
        yaw(-0.2f), assets.abyss_stone, 0.09f,
        AbyssDecoration { .bob_amplitude = 0.3f, .bob_speed = 0.16f, .phase = 4.5f, .spin_speed = 0.01f }
      ));
      RETURN_IF_ERROR(spawn_abyss_box(
        6.f, 12.f, 5.f, { -48.f, 6.f, -30.f },
        yaw(0.5f), assets.abyss_stone, 0.09f,
        AbyssDecoration { .bob_amplitude = 0.42f, .bob_speed = 0.13f, .phase = 5.1f, .spin_speed = 0.008f }
      ));
      RETURN_IF_ERROR(spawn_abyss_box(
        10.f, 8.f, 6.f, { 0.f, -15.f, -60.f },
        yaw(0.2f), assets.abyss_stone, 0.08f,
        AbyssDecoration { .bob_amplitude = 0.5f, .bob_speed = 0.1f, .phase = 1.2f, .spin_speed = 0.006f }
      ));

      spawn_abyss_ring({ -22.f, 0.5f, -38.f }, 7.f, assets.abyss_glow_cool, 0.55f, 0.12f, 0.4f);
      spawn_abyss_ring({ 25.f, 7.f, -52.f }, 10.f, assets.abyss_glow_violet, -0.42f, 0.3f, 2.1f);
      spawn_abyss_ring({ 0.f, 12.f, -66.f }, 14.f, assets.abyss_glow_cool, 0.2f, -0.5f, 4.2f);
      spawn_abyss_ring({ -22.f, 0.5f, -38.f }, 5.1f, assets.abyss_glow_violet, -0.55f, -0.18f, 1.7f);

      world.spawn(
        hierro::PointLight {
          .color = { 0.12f, 0.32f, 0.7f },
          .intensity = 3.2f,
          .range = 26.f,
        },
        hierro::Transform::from_xyz(0.f, 6.0f, 0.f)
      );
      world.spawn(
        hierro::PointLight {
          .color = { 0.2f, 0.34f, 0.7f },
          .intensity = 2.4f,
          .range = 20.f,
        },
        hierro::Transform::from_xyz(0.f, 7.f, 11.f)
      );
      world.spawn(
        hierro::PointLight {
          .color = { 0.14f, 0.26f, 0.58f },
          .intensity = 3.f,
          .range = 28.f,
        },
        hierro::Transform::from_xyz(0.f, 12.f, 19.f)
      );
      world.spawn(
        hierro::PointLight {
          .color = { 0.28f, 0.46f, 1.0f },
          .intensity = 20.f,
          .range = 34.f,
        },
        hierro::Transform::from_xyz(0.f, -4.5f, 21.5f)
      );
      world.spawn(
        hierro::PointLight {
          .color = { 1.f, 0.38f, 0.12f },
          .intensity = 2.4f,
          .range = 11.f,
        },
        hierro::Transform::from_xyz(-15.2f, 2.4f, 20.0f)
      );
      world.spawn(
        hierro::PointLight {
          .color = { 0.9f, 0.52f, 0.18f },
          .intensity = 2.0f,
          .range = 10.f,
        },
        hierro::Transform::from_xyz(15.2f, 2.2f, 20.2f)
      );
      world.spawn(
        hierro::PointLight {
          .color = { 0.16f, 0.3f, 0.72f },
          .intensity = 11.f,
          .range = 26.f,
        },
        hierro::Transform::from_xyz(-14.f, 5.f, -16.f)
      );
      world.spawn(
        hierro::PointLight {
          .color = { 0.22f, 0.20f, 0.65f },
          .intensity = 9.f,
          .range = 24.f,
        },
        hierro::Transform::from_xyz(12.f, 4.f, -17.f)
      );
      world.spawn(
        hierro::PointLight {
          .color = { 0.24f, 0.1f, 0.55f },
          .intensity = 4.6f,
          .range = 24.f,
        },
        hierro::Transform::from_xyz(24.f, 2.f, -43.f)
      );

      const auto camera = world.spawn(
        hierro::Transform::looking_at(
          { 0.f, 31.5f, 43.5f },
          { 0.f, -1.f, 0.f },
          { 0.f, 1.f, 0.f }
        ),
        hierro::Camera::perspective(42.f, 0.1f, 180.f),
        hierro::Bloom {
          .enabled = true,
          .intensity = 0.075f,
          .threshold = 0.88f,
        },
        hierro::ScreenSpaceReflections {},
        hierro::TemporalAntiAliasing {}
      );
      auto& rig = world.ensure_resource<CameraRig>();
      rig.camera = camera;
      rig.focus = { 0.f, -1.f, 0.f };
      return hierro::Ok();
    }
  );

  app.add_system(hierro::Stage::Update, [](hierro::World& world) {
    auto* rig = world.try_resource<CameraRig>();
    auto* time = world.try_resource<hierro::Time>();
    if (!rig || !time || rig->camera == entt::null) {
      return;
    }
    auto& registry = world.registry();
    if (!registry.valid(rig->camera)) {
      return;
    }
    glm::vec3 target { 0.f, -1.f, 0.f };
    const auto player_entity = game::find_player(world);
    if (
      player_entity != entt::null
      && registry.valid(player_entity)
      && registry.try_get<Position2D>(player_entity)
    ) {
      const auto& position = registry.get<Position2D>(player_entity);
      target = { position.x, -1.f, position.y };
    }
    const float dt = std::max(time->delta_seconds, 0.f);
    const float follow = 1.f - std::exp(-5.0f * dt);
    rig->focus += (target - rig->focus) * follow;
    rig->elapsed += dt;
    rig->shake = std::max(0.f, rig->shake - dt * 1.9f);
    const float shake = rig->shake * rig->shake * 0.34f;
    const glm::vec3 jitter {
      std::sin(rig->elapsed * 91.f) * shake,
      std::sin(rig->elapsed * 67.f + 1.2f) * shake * 0.35f,
      std::cos(rig->elapsed * 83.f + 0.7f) * shake,
    };
    const glm::vec3 eye = rig->focus + glm::vec3(0.f, 32.5f, 43.5f) + jitter;
    const glm::vec3 look = rig->focus + jitter * 0.35f;
    registry.get<hierro::Transform>(rig->camera) = hierro::Transform::looking_at(
      eye,
      look,
      { 0.f, 1.f, 0.f }
    );
  });

  app.add_system(hierro::Stage::Update, [](hierro::World& world) {
    auto* time = world.try_resource<hierro::Time>();
    if (!time) {
      return;
    }
    const float dt = std::max(time->delta_seconds, 0.f);
    const float elapsed = float(time->elapsed_seconds);
    auto& registry = world.registry();
    for (const auto entity : registry.view<SpawnedLight, hierro::PointLight>()) {
      auto& light = registry.get<hierro::PointLight>(entity);
      auto& glow = registry.get<SpawnedLight>(entity);
      light.intensity = glow.base_intensity
        * (0.82f + 0.18f * std::sin(elapsed * glow.pulse_speed + glow.pulse_speed));
    }
    for (const auto entity : registry.view<FractalPlant, VisualScale>()) {
      auto& plant = registry.get<FractalPlant>(entity);
      auto& scale = registry.get<VisualScale>(entity);
      if (!plant.temporary || plant.growth >= 1.f) {
        plant.growth = 1.f;
        scale.value = 1.f;
        continue;
      }
      plant.growth = std::min(1.f, plant.growth + dt * 2.6f);
      const float ease = 1.f - (1.f - plant.growth) * (1.f - plant.growth);
      scale.value = 0.08f + 0.92f * ease;
    }
    for (const auto entity : registry.view<AbyssDecoration, hierro::Transform>()) {
      const auto& decoration = registry.get<AbyssDecoration>(entity);
      auto& transform = registry.get<hierro::Transform>(entity);
      const float bob = std::sin(elapsed * decoration.bob_speed + decoration.phase)
        * decoration.bob_amplitude;
      transform.position = decoration.origin + glm::vec3(0.f, bob, 0.f);
      const glm::quat tilt =
        glm::angleAxis(decoration.tilt_z, glm::vec3(0.f, 0.f, 1.f))
        * glm::angleAxis(decoration.tilt_x, glm::vec3(1.f, 0.f, 0.f));
      transform.rotation = tilt
        * glm::angleAxis(
          elapsed * decoration.spin_speed + decoration.phase,
          glm::vec3(0.f, 1.f, 0.f)
        );
    }
  });

  app.add_system(hierro::Stage::PostUpdate, [](hierro::World& world) {
    auto* time = world.try_resource<hierro::Time>();
    const float dt = time ? time->delta_seconds : 0.f;
    auto& registry = world.registry();
    for (const auto entity : registry.view<Follow2D, Position2D>()) {
      auto& follow = registry.get<Follow2D>(entity);
      if (follow.target != entt::null && registry.valid(follow.target)) {
        if (auto* target = registry.try_get<Position2D>(follow.target); target) {
          auto& position = registry.get<Position2D>(entity);
          position = *target;
        }
      }
    }
    auto view = registry.view<Position2D, hierro::Transform>();
    for (const auto entity : view) {
      auto& position = registry.get<Position2D>(entity);
      auto& transform = registry.get<hierro::Transform>(entity);
      const auto* height = registry.try_get<VisualHeight>(entity);
      const auto* scale = registry.try_get<VisualScale>(entity);
      const auto* facing = registry.try_get<Facing2D>(entity);
      const auto* offset = registry.try_get<RenderOffset2D>(entity);
      const glm::vec2 render_position = offset
        ? glm::vec2(position.x + offset->x, position.y + offset->y)
        : glm::vec2(position.x, position.y);
      const float render_height = (height ? height->value : 0.45f)
        + (offset ? offset->height : 0.f);
      transform.position = { render_position.x, render_height, render_position.y };
      if (scale) {
        transform.scale = { scale->value, scale->value, scale->value };
      }
      if (facing) {
        auto* mutable_facing = registry.try_get<Facing2D>(entity);
        if (mutable_facing->spin) {
          mutable_facing->radians += mutable_facing->spin_speed * dt;
        }
        transform.rotation = glm::angleAxis(
          mutable_facing->radians,
          glm::vec3(0.f, 1.f, 0.f)
        );
      }
    }
    hierro::update_world_transforms(registry);
  });

  return hierro::Ok();
}

} // namespace phantasmaria
