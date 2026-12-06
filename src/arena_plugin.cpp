#include "phantasmaria/arena_plugin.hpp"

#include "phantasmaria/audio_synth.hpp"
#include "phantasmaria/game_types.hpp"
#include "phantasmaria/game_util.hpp"

#include <hierro/core/app.hpp>
#include <hierro/core/assets.hpp>
#include <hierro/core/debug_panel.hpp>
#include <hierro/core/time.hpp>
#include <hierro/render/geometry.hpp>
#include <hierro/render/render_plugin.hpp>
#include <hierro/scene/scene.hpp>
#include <hierro/scene/scene_plugin.hpp>
#include <hierro/scene/transform_plugin.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_inverse.hpp>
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

void spawn_static_mesh(
  hierro::World& world,
  hierro::MeshHandle mesh,
  hierro::MaterialHandle material,
  hierro::Transform transform
) {
  hierro::spawn_mesh(world, std::move(transform), mesh, material);
}

void spawn_pillar(hierro::World& world, const ArenaAssets& assets, float x, float z) {
  const auto entity = world.spawn(
    Position2D { x, z },
    Velocity2D {},
    VisualHeight { 1.6f },
    VisualScale { 1.f },
    Facing2D { 0.f, false, 0.f },
    hierro::Transform::from_xyz(x, 1.6f, z),
    hierro::MeshRenderer { assets.cylinder, assets.pillar, true },
    TagEntity { .text = {}, .kind = TagKind::Pillar, .height = 3.85f }
  );
  (void)entity;
  spawn_static_mesh(
    world,
    assets.torus,
    assets.rune,
    hierro::Transform::from_xyz(x, 0.06f, z)
  );
}

} // namespace

std::string_view ArenaPlugin::name() const {
  return "phantasmaria_arena";
}

std::vector<hierro::PluginId> ArenaPlugin::requires_plugins() const {
  // Arena builds after the scene graph/asset registry but deliberately before
  // TransformPlugin so its PostUpdate 2D->3D sync is ordered ahead of the
  // engine's world-transform propagation.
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

      auto& assets = world.ensure_resource<ArenaAssets>();
      ASSIGN_OR_RETURN(assets.floor, hierro::add_mesh(world, hierro::MeshData::plane(44.f, 32.f, 4, 4)));
      ASSIGN_OR_RETURN(assets.cube, hierro::add_mesh(world, hierro::MeshData::cube()));
      ASSIGN_OR_RETURN(assets.sphere, hierro::add_mesh(world, hierro::MeshData::sphere(12, 8)));
      ASSIGN_OR_RETURN(
        assets.cylinder,
        hierro::add_mesh(world, hierro::MeshData::cylinder(0.64f, 3.2f, 12))
      );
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

      assets.basalt = hierro::add_material(
        world,
        hierro::StandardMaterial::pbr({ 0.032f, 0.041f, 0.058f, 1.f }, 0.2f, 0.27f)
      );
      assets.ritual = hierro::add_material(
        world,
        hierro::StandardMaterial::pbr({ 0.028f, 0.05f, 0.065f, 1.f }, 0.28f, 0.16f)
      );
      auto* materials = world.try_resource<hierro::Assets<hierro::StandardMaterial>>();
      if (!materials) {
        return hierro::FailedPrecondition("arena requires StandardMaterial assets");
      }
      if (auto* ritual = materials->get(assets.ritual); ritual) {
        ritual->emissive = { 0.006f, 0.022f, 0.038f };
      }
      assets.wall = hierro::add_material(
        world,
        hierro::StandardMaterial::pbr({ 0.033f, 0.038f, 0.052f, 1.f }, 0.1f, 0.5f)
      );
      assets.pillar = hierro::add_material(
        world,
        hierro::StandardMaterial::pbr({ 0.055f, 0.065f, 0.082f, 1.f }, 0.18f, 0.32f)
      );
      assets.rune = hierro::add_material(
        world,
        hierro::StandardMaterial::pbr({ 0.015f, 0.08f, 0.11f, 1.f }, 0.24f, 0.12f)
      );
      if (auto* rune = materials->get(assets.rune); rune) {
        rune->emissive = { 0.18f, 0.85f, 1.3f };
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

      const auto ring_material = [&](glm::vec3 color) {
        auto material = hierro::StandardMaterial::glass(
          { color.r, color.g, color.b, 0.5f },
          0.08f,
          color * 1.8f
        );
        return hierro::add_material(world, material);
      };
      assets.ring_cyan = ring_material({ 0.3f, 0.9f, 1.f });
      assets.ring_violet = ring_material({ 0.8f, 0.2f, 1.f });
      assets.ring_gold = ring_material({ 1.f, 0.62f, 0.16f });

      const std::array<glm::vec3, 4> mana_emissive = {
        glm::vec3(0.35f, 2.1f, 2.8f),
        glm::vec3(0.3f, 1.55f, 1.25f),
        glm::vec3(1.8f, 0.3f, 1.05f),
        glm::vec3(2.4f, 0.12f, 0.65f),
      };
      for (std::size_t i = 0; i < assets.mana.size(); ++i) {
        assets.mana[i] = hierro::add_material(
          world,
          hierro::StandardMaterial::pbr({ 0.01f, 0.012f, 0.018f, 1.f }, 0.05f, 0.18f)
        );
        if (auto* material = materials->get(assets.mana[i]); material) {
          material->emissive = mana_emissive[i];
        }
      }

      world.ensure_resource<hierro::Environment>().ibl_intensity = 0.42f;
      auto& environment = world.resource<hierro::Environment>();
      environment.sky_zenith = { 0.012f, 0.02f, 0.042f };
      environment.sky_horizon = { 0.055f, 0.08f, 0.12f };
      environment.ground_color = { 0.008f, 0.012f, 0.018f };
      environment.draw_skybox = true;

      world.spawn(
        hierro::DirectionalLight {
          .direction = glm::normalize(glm::vec3(0.35f, -1.f, -0.25f)),
          .color = { 0.58f, 0.72f, 1.f },
          .intensity = 3.5f,
          .cast_shadows = true,
          .shadow_max_distance = 48.f,
          .shadow_bias = 0.0006f,
        }
      );

      spawn_static_mesh(
        world,
        assets.floor,
        assets.basalt,
        hierro::Transform::from_xyz(0.f, 0.f, 0.f)
      );
      spawn_static_mesh(
        world,
        assets.floor,
        assets.ritual,
        hierro::Transform::from_xyz(0.f, 0.012f, 0.f)
          .with_scale({ 22.f / 44.f, 1.f, 14.f / 32.f })
      );
      spawn_static_mesh(
        world,
        assets.torus,
        assets.rune,
        hierro::Transform::from_xyz(0.f, 0.035f, 0.f)
          .with_scale({ 5.8f / 1.2f, 1.f, 5.8f / 1.2f })
      );
      spawn_static_mesh(
        world,
        assets.torus,
        assets.ring_violet,
        hierro::Transform::from_xyz(0.f, 0.05f, 0.f)
          .with_scale({ 8.3f / 1.2f, 1.f, 8.3f / 1.2f })
      );

      // Low walls frame the basalt slab.
      spawn_static_mesh(
        world,
        assets.cube,
        assets.wall,
        hierro::Transform::from_xyz(-22.3f, 0.7f, 0.f)
          .with_scale({ 0.45f, 1.4f, 33.f })
      );
      spawn_static_mesh(
        world,
        assets.cube,
        assets.wall,
        hierro::Transform::from_xyz(22.3f, 0.7f, 0.f)
          .with_scale({ 0.45f, 1.4f, 33.f })
      );
      spawn_static_mesh(
        world,
        assets.cube,
        assets.wall,
        hierro::Transform::from_xyz(0.f, 0.7f, -16.3f)
          .with_scale({ 45.f, 1.4f, 0.45f })
      );
      spawn_static_mesh(
        world,
        assets.cube,
        assets.wall,
        hierro::Transform::from_xyz(0.f, 0.7f, 16.3f)
          .with_scale({ 45.f, 1.4f, 0.45f })
      );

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

      world.spawn(
        hierro::PointLight {
          .color = { 0.2f, 0.55f, 1.f },
          .intensity = 5.f,
          .range = 18.f,
        },
        hierro::Transform::from_xyz(0.f, 4.2f, 0.f)
      );

      const auto camera = world.spawn(
        hierro::Transform::looking_at(
          { 0.f, 26.f, 26.f },
          { 0.f, 0.f, 0.f },
          { 0.f, 1.f, 0.f }
        ),
        hierro::Camera::perspective(42.f, 0.1f, 110.f),
        hierro::Bloom {},
        hierro::ScreenSpaceReflections {},
        hierro::TemporalAntiAliasing {}
      );
      auto& rig = world.ensure_resource<CameraRig>();
      rig.camera = camera;
      rig.focus = { 0.f, 0.f, 0.f };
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
    glm::vec3 target { 0.f, 0.f, 0.f };
    const auto player_entity = game::find_player(world);
    if (
      player_entity != entt::null
      && registry.valid(player_entity)
      && registry.try_get<Position2D>(player_entity)
    ) {
      const auto& position = registry.get<Position2D>(player_entity);
      target = { position.x, 0.f, position.y };
    }
    const float follow = 1.f - std::exp(-7.5f * std::max(time->delta_seconds, 0.f));
    rig->focus += (target - rig->focus) * follow;
    rig->elapsed += std::max(time->delta_seconds, 0.f);
    rig->shake = std::max(0.f, rig->shake - std::max(time->delta_seconds, 0.f) * 1.9f);
    const float shake = rig->shake * rig->shake * 0.34f;
    const glm::vec3 jitter {
      std::sin(rig->elapsed * 91.f) * shake,
      std::sin(rig->elapsed * 67.f + 1.2f) * shake * 0.35f,
      std::cos(rig->elapsed * 83.f + 0.7f) * shake,
    };
    const glm::vec3 eye = rig->focus + glm::vec3(0.f, 26.f, 26.f) + jitter;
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
      transform.position = { position.x, height ? height->value : 0.45f, position.y };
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
