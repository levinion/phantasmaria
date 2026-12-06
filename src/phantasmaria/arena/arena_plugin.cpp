#include "phantasmaria/arena/arena_plugin.hpp"

#include "phantasmaria/arena/pixel_art.hpp"
#include "phantasmaria/arena/pixel_canvas.hpp"
#include "phantasmaria/audio/audio_synth.hpp"
#include "phantasmaria/core/game_types.hpp"
#include "phantasmaria/core/game_util.hpp"

#include <hierro/core/app.hpp>
#include <hierro/core/debug_panel.hpp>
#include <hierro/core/time.hpp>
#include <hierro/core/world.hpp>
#include <hierro/render/render_plugin.hpp>
#include <hierro/scene2d/components_2d.hpp>
#include <hierro/scene2d/gizmos_2d_plugin.hpp>
#include <hierro/scene2d/particle_2d_plugin.hpp>
#include <hierro/scene2d/post_process_2d_plugin.hpp>
#include <hierro/scene2d/sprite_2d_plugin.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <cstdio>

namespace phantasmaria {
namespace {

constexpr float kCameraWorldHeight = 45.f;
constexpr float kCameraFollow = 0.12f;

void spawn_pixel_stage(hierro::World& world, const ArenaAssets& assets, PixelCanvas& canvas) {
  world.spawn(
    hierro::Transform2d {},
    hierro::Sprite {
      .texture = canvas.texture,
      .size = { kCanvasWorldWidth, kCanvasWorldHeight },
      .color = { 1.f, 1.f, 1.f, 1.f },
      .z_order = -90.f,
      .flip_y = true,
    }
  );
  (void)assets;
}

void spawn_anchor(hierro::World& world, const ArenaAssets& assets, float x, float y) {
  world.spawn(
    Position2D { x, y },
    hierro::Transform2d { .position = { x, y } },
    hierro::Sprite {
      .texture = assets.anchor,
      .size = { 2.5f, 3.35f },
      .color = { 1.f, 1.f, 1.f, 1.f },
      .z_order = 23.f,
      .flip_y = true,
    },
    TagEntity { .text = {}, .kind = TagKind::Pillar, .height = 3.2f }
  );
}

void spawn_ambient_motes(hierro::World& world, const ArenaAssets& assets) {
  if (!assets.spark.valid()) {
    return;
  }
  const std::array<glm::vec3, 3> colors = {
    glm::vec3(0.9f, 0.32f, 1.6f),
    glm::vec3(0.2f, 1.35f, 1.55f),
    glm::vec3(1.5f, 0.9f, 0.28f),
  };
  const std::array<glm::vec2, 3> centers = {
    glm::vec2(-11.5f, 7.2f),
    glm::vec2(12.4f, 5.1f),
    glm::vec2(0.f, -7.8f),
  };
  for (std::size_t index = 0; index < centers.size(); ++index) {
    const glm::vec2 center = centers[index];
    const glm::vec3 tint = colors[index];
    world.spawn(
      hierro::Transform2d { .position = center },
      hierro::ParticleEmitter2d {
        .active = true,
        .emit_rate = 5.f + float(index) * 1.5f,
        .max_particles = 72,
        .lifetime_min = 1.4f,
        .lifetime_max = 3.1f,
        .speed_min = 0.15f,
        .speed_max = 0.75f,
        .direction_rad = 0.f,
        .spread_rad = 6.2831853f,
        .gravity = { 0.f, 0.18f },
        .damping = 0.5f,
        .start_color = { tint.r, tint.g, tint.b, 0.32f },
        .end_color = { tint.r, tint.g, tint.b, 0.f },
        .start_size = 0.24f,
        .end_size = 0.02f,
        .blend = hierro::BlendMode::eAdditive,
        .z_order = 16.f,
        .texture = assets.spark,
      },
      FxBurst { .life = 100000.f }
    );
  }
}

void sync_sprites(hierro::World& world, float elapsed) {
  auto& registry = world.registry();
  for (const auto entity : registry.view<Position2D, hierro::Transform2d, hierro::Sprite>()) {
    const auto& position = registry.get<Position2D>(entity);
    auto& transform = registry.get<hierro::Transform2d>(entity);
    const auto* offset = registry.try_get<RenderOffset2D>(entity);
    const auto* scale = registry.try_get<VisualScale>(entity);
    const auto* facing = registry.try_get<Facing2D>(entity);
    transform.position = {
      position.x + (offset ? offset->x : 0.f),
      position.y + (offset ? offset->y + offset->height : 0.f),
    };
    const float visual_scale = scale ? std::max(scale->value, 0.001f) : 1.f;
    transform.scale = { visual_scale, visual_scale };
    if (facing) {
      if (registry.try_get<SpellProjectile>(entity)) {
        transform.rotation = facing->radians + (facing->spin ? elapsed * facing->spin_speed : 0.f);
      } else if (
        registry.all_of<PlayerTag>(entity) || registry.try_get<Enemy>(entity)
      ) {
        transform.rotation = 0.f;
      }
    }
  }
}

void follow_all(hierro::World& world, float elapsed) {
  auto& registry = world.registry();
  for (const auto entity : registry.view<Follow2D, Position2D, hierro::Transform2d>()) {
    const auto target = registry.get<Follow2D>(entity).target;
    if (target == entt::null || !registry.valid(target)) {
      continue;
    }
    const auto* target_position = registry.try_get<Position2D>(target);
    if (!target_position) {
      continue;
    }
    auto& position = registry.get<Position2D>(entity);
    position = *target_position;
    auto* sprite = registry.try_get<hierro::Sprite>(entity);
    if (auto* light = registry.try_get<SpawnedLight>(entity); light && sprite) {
      const float pulse = 0.72f + 0.28f * std::sin(elapsed * light->pulse_speed + 1.3f);
      const float intensity = light->base_intensity * pulse;
      sprite->color = {
        light->color.r * intensity,
        light->color.g * intensity,
        light->color.b * intensity,
        0.30f + 0.16f * pulse,
      };
    }
    if (sprite && registry.all_of<PlayerAuraTag>(entity)) {
      const auto player = game::find_player(world);
      float corruption = 0.f;
      if (player != entt::null) {
        if (auto* stats = registry.try_get<Player>(player); stats) {
          corruption = std::clamp(stats->corruption, 0.f, 1.f);
        }
      }
      const glm::vec4 color = game::mana_color(corruption);
      const float pulse = 0.85f + 0.15f * std::sin(elapsed * 3.2f);
      sprite->color = { color.r * pulse, color.g * pulse, color.b * pulse, 0.32f };
    }
  }
}

void update_camera(hierro::World& world, float dt) {
  auto* rig = world.try_resource<CameraRig>();
  auto* render = world.try_resource<hierro::RenderDevice>();
  auto* time = world.try_resource<hierro::Time>();
  if (!rig || !render || !time || rig->camera == entt::null) {
    return;
  }
  auto& registry = world.registry();
  auto* camera = registry.try_get<hierro::Camera2d>(rig->camera);
  if (!camera) {
    return;
  }
  const auto player = game::find_player(world);
  glm::vec2 target { 0.f, 0.f };
  if (player != entt::null) {
    if (auto* position = registry.try_get<Position2D>(player); position) {
      target = { position->x, position->y };
    }
  }
  target *= kCameraFollow;
  const float blend = 1.f - std::exp(-5.5f * std::max(dt, 0.f));
  rig->focus += (target - rig->focus) * blend;
  rig->shake = std::max(0.f, rig->shake - dt * 2.2f);
  const auto extent = render->get_renderer().get_extent();
  camera->zoom = std::clamp(float(std::max(extent.height, 1u)) / kCameraWorldHeight, 8.f, 34.f);
  camera->clear = false;
  const float shake = rig->shake;
  const float phase = float(time->elapsed_seconds);
  camera->position = rig->focus + glm::vec2(
    std::sin(phase * 28.f) * shake * 0.08f,
    std::cos(phase * 31.f) * shake * 0.06f
  );
  rig->elapsed = phase;
}

void update_plants(hierro::World& world, float dt) {
  auto& registry = world.registry();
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
    scale.value = 0.2f + ease * 0.8f;
  }
}

void age_visuals(hierro::World& world, float dt) {
  if (auto* flash = world.try_resource<ScreenFlash>(); flash && flash->life > 0.f) {
    flash->life = std::max(0.f, flash->life - dt);
  }
  auto& registry = world.registry();
  std::vector<entt::entity> expired;
  for (const auto entity : registry.view<FxBurst>()) {
    auto& burst = registry.get<FxBurst>(entity);
    burst.life -= dt;
    if (burst.life <= 0.f) {
      expired.push_back(entity);
    }
  }
  for (const auto entity : expired) {
    world.despawn(entity);
  }
}

void draw_ring(
  hierro::Gizmos2d& gizmos,
  glm::vec2 center,
  float radius,
  glm::vec4 color,
  int segments = 42
) {
  glm::vec2 previous { center.x + radius, center.y };
  for (int i = 1; i <= segments; ++i) {
    const float angle = float(i) / float(segments) * game::kTau;
    const glm::vec2 current {
      center.x + std::cos(angle) * radius,
      center.y + std::sin(angle) * radius,
    };
    gizmos.line(previous, current, color);
    previous = current;
  }
}

void draw_chant_circles(hierro::World& world, float elapsed) {
  auto* gizmos = world.try_resource<hierro::Gizmos2d>();
  auto* session = world.try_resource<ChantSession>();
  const auto player = game::find_player(world);
  if (!gizmos || !session || !session->active || player == entt::null) {
    return;
  }
  auto& registry = world.registry();
  const auto* position = registry.try_get<Position2D>(player);
  if (!position) {
    return;
  }
  const glm::vec2 center { position->x, position->y };
  const int tier = std::max(1, std::min(3, session->tier));
  const std::array<glm::vec4, 3> colors = {
    glm::vec4(0.2f, 2.4f, 3.0f, 0.85f),
    glm::vec4(2.8f, 1.35f, 0.35f, 0.85f),
    glm::vec4(3.0f, 0.35f, 1.8f, 0.9f),
  };
  for (int layer = 0; layer < tier; ++layer) {
    const float radius = 2.0f + float(layer) * 0.72f;
    const float speed = (layer % 2 == 0 ? 1.f : -1.f) * (0.52f + 0.16f * float(layer));
    auto color = colors[static_cast<std::size_t>(layer)];
    color.a = 0.48f + 0.18f * float(tier - layer);
    draw_ring(*gizmos, center, radius, color, 48);
    const int ticks = 6 + layer * 3;
    for (int tick = 0; tick < ticks; ++tick) {
      const float angle = elapsed * speed + float(tick) / float(ticks) * game::kTau;
      const glm::vec2 a {
        center.x + std::cos(angle) * (radius - 0.18f),
        center.y + std::sin(angle) * (radius - 0.18f),
      };
      const glm::vec2 b {
        center.x + std::cos(angle) * (radius + 0.24f),
        center.y + std::sin(angle) * (radius + 0.24f),
      };
      gizmos->line(a, b, { color.r, color.g, color.b, color.a * 0.8f });
    }
  }
  if (tier >= 2) {
    for (int i = 0; i < 6; ++i) {
      const float a0 = elapsed * 0.4f + float(i) / 6.f * game::kTau;
      const float a1 = a0 + game::kTau / 3.f;
      gizmos->line(
        { center.x + std::cos(a0) * 2.7f, center.y + std::sin(a0) * 2.7f },
        { center.x + std::cos(a1) * 2.7f, center.y + std::sin(a1) * 2.7f },
        { 2.2f, 1.4f, 3.0f, 0.28f }
      );
    }
  }
  if (tier >= 3) {
    for (int i = 0; i < 12; ++i) {
      const float angle = -elapsed * 0.7f + float(i) / 12.f * game::kTau;
      const glm::vec2 a {
        center.x + std::cos(angle) * 4.15f,
        center.y + std::sin(angle) * 4.15f,
      };
      const glm::vec2 b {
        center.x + std::cos(angle) * 4.55f,
        center.y + std::sin(angle) * 4.55f,
      };
      gizmos->line(a, b, { 3.2f, 2.1f, 0.5f, 0.85f });
    }
  }
}

void draw_enemy_telegraphs(hierro::World& world, float elapsed) {
  auto* gizmos = world.try_resource<hierro::Gizmos2d>();
  if (!gizmos) {
    return;
  }
  auto& registry = world.registry();
  for (const auto entity : registry.view<const Enemy, const Position2D>()) {
    const auto& enemy = registry.get<Enemy>(entity);
    if (enemy.dead) {
      continue;
    }
    const auto& position = registry.get<Position2D>(entity);
    const glm::vec2 center { position.x, position.y };
    if (enemy.kind == EnemyKind::Striker) {
      if (enemy.state == EnemyState::Windup) {
        const float pulse = 0.7f + 0.3f * std::sin(elapsed * 22.f);
        const float radius = 1.35f + pulse * 0.22f;
        draw_ring(*gizmos, center, radius, { 3.2f, 0.42f, 0.08f, 0.62f }, 32);
        draw_ring(*gizmos, center, radius - 0.18f, { 3.2f, 0.9f, 0.2f, 0.30f }, 32);
      } else if (enemy.state == EnemyState::Dash) {
        const glm::vec2 direction = enemy.dash_direction;
        gizmos->line(
          { center.x - direction.x * 1.3f, center.y - direction.y * 1.3f },
          { center.x + direction.x * 1.3f, center.y + direction.y * 1.3f },
          { 3.4f, 0.24f, 0.08f, 0.55f }
        );
      }
    } else if (enemy.state == EnemyState::Cast) {
      const float radius = 0.62f + 0.12f * float(std::max(enemy.cast_tier, 1));
      const glm::vec4 color = enemy.cast_tier >= 2
        ? glm::vec4(3.0f, 1.5f, 0.3f, 0.9f)
        : glm::vec4(2.5f, 0.4f, 3.0f, 0.9f);
      draw_ring(*gizmos, center, radius, color, 40);
      const int ticks = 18;
      for (int i = 0; i < ticks; ++i) {
        const bool lit = float(i) / float(ticks) <= enemy.cast_progress;
        if (!lit) {
          continue;
        }
        const float angle = -elapsed * 1.6f + float(i) / float(ticks) * game::kTau;
        gizmos->line(
          { center.x + std::cos(angle) * (radius + 0.10f),
            center.y + std::sin(angle) * (radius + 0.10f) },
          { center.x + std::cos(angle) * (radius + 0.36f),
            center.y + std::sin(angle) * (radius + 0.36f) },
          { color.r, color.g, color.b, 0.25f + 0.65f * enemy.cast_progress }
        );
      }
      if (enemy.cast_tier >= 2) {
        draw_ring(*gizmos, center, radius * 1.45f, { 2.8f, 0.7f, 3.2f, 0.24f }, 44);
      }
    } else if (enemy.state == EnemyState::Stunned) {
      for (int i = 0; i < 4; ++i) {
        const float angle = elapsed * 2.2f + float(i) / 4.f * game::kTau;
        gizmos->line(
          { center.x + std::cos(angle) * 0.72f, center.y + 1.05f + std::sin(angle) * 0.16f },
          { center.x + std::cos(angle) * 1.0f, center.y + 1.05f + std::sin(angle) * 0.24f },
          { 2.8f, 2.5f, 0.55f, 0.75f }
        );
      }
    }
  }
}

void upload_canvas(hierro::World& world, PixelCanvas& canvas) {
  auto* render = world.try_resource<hierro::RenderDevice>();
  if (!render || !canvas.texture.valid()) {
    return;
  }
  const auto& pixels = canvas.frame.pixels();
  (void)render->resources().update_texture(
    canvas.texture,
    std::span<const std::uint8_t>(pixels.data(), pixels.size())
  );
}

} // namespace

std::string_view ArenaPlugin::name() const {
  return "phantasmaria_arena";
}

std::vector<hierro::PluginId> ArenaPlugin::requires_plugins() const {
  return {
    hierro::plugin_id<hierro::RenderPlugin>(),
    hierro::plugin_id<hierro::Sprite2dPlugin>(),
    hierro::plugin_id<hierro::Particle2dPlugin>(),
    hierro::plugin_id<hierro::Gizmos2dPlugin>(),
    hierro::plugin_id<hierro::PostProcess2dPlugin>(),
  };
}

hierro::Status ArenaPlugin::build(hierro::App& app) {
  app.world().ensure_resource<ArenaAssets>();
  app.world().ensure_resource<CameraRig>();
  app.world().ensure_resource<PixelCanvas>();
  app.world().ensure_resource<Effects>();
  app.world().ensure_resource<Rng>();
  app.world().ensure_resource<ScreenFlash>();

  app.add_system(
    hierro::Stage::Startup,
    [](hierro::World& world) -> hierro::Status {
      auto* render = world.try_resource<hierro::RenderDevice>();
      if (!render) {
        return hierro::FailedPrecondition("arena requires a render device");
      }
      build_synth_bank(world.ensure_resource<SynthBank>());
      world.ensure_resource<hierro::DebugOverlayState>().visible = false;
      ASSIGN_OR_RETURN(auto art, create_pixel_art(render->resources()));
      auto& stored = world.insert_resource<PixelArt>(std::move(art));
      auto& assets = world.ensure_resource<ArenaAssets>();
      assets.player = stored.player;
      assets.striker = stored.striker;
      assets.caster = stored.caster;
      assets.anchor = stored.anchor;
      assets.spell_fire = stored.spell_fire;
      assets.spell_volt = stored.spell_volt;
      assets.spell_verdant = stored.spell_verdant;
      assets.spell_void = stored.spell_void;
      assets.glow = stored.glow;
      assets.spark = stored.spark;

      auto& canvas = world.ensure_resource<PixelCanvas>();
      RETURN_IF_ERROR(create_pixel_canvas(render->resources(), canvas));
      spawn_pixel_stage(world, assets, canvas);

      const auto camera = world.spawn(
        hierro::Camera2d {
          .position = { 0.f, 0.f },
          .zoom = 20.f,
          .rotation = 0.f,
          .active = true,
          .clear_color = { 0.015f, 0.004f, 0.04f, 1.f },
          .clear = false,
        }
      );
      auto& rig = world.ensure_resource<CameraRig>();
      rig.camera = camera;
      rig.focus = { 0.f, 0.f };

      const std::array<glm::vec2, 6> anchors = {
        glm::vec2(-14.5f, -8.8f),
        glm::vec2(-8.2f, 0.f),
        glm::vec2(0.f, -9.8f),
        glm::vec2(8.2f, 0.f),
        glm::vec2(14.5f, -8.8f),
        glm::vec2(0.f, 9.8f),
      };
      for (const auto& position : anchors) {
        spawn_anchor(world, assets, position.x, position.y);
      }
      game::spawn_plant(world, -8.6f, 7.4f, false);
      game::spawn_plant(world, 9.4f, 6.4f, false);
      game::spawn_plant(world, 1.2f, -4.8f, false);
      game::spawn_plant(world, -13.4f, 10.f, false);
      spawn_ambient_motes(world, assets);

      auto& settings = world.ensure_resource<hierro::PostProcess2dSettings>();
      settings.enabled = true;
      settings.enable_bloom = true;
      settings.exposure = 1.12f;
      settings.bloom_threshold = 0.82f;
      settings.bloom_intensity = 0.42f;

      hierro::register_debug_panel_if_present(
        world,
        "Canvas 2D",
        6,
        false,
        [](hierro::World& current, hierro::DebugUi& ui) {
          auto* canvas_state = current.try_resource<PixelCanvas>();
          auto* rig = current.try_resource<CameraRig>();
          if (!canvas_state) {
            ui.text_muted("pixel canvas unavailable");
            return;
          }
          ui.text("480 x 270 nearest-filtered canvas");
          ui.text("sparks: " + std::to_string(canvas_state->sparks.size()));
          if (rig) {
            ui.text(
              "camera focus: " + std::to_string(rig->focus.x) + ", "
              + std::to_string(rig->focus.y)
            );
            ui.text("shake: " + std::to_string(rig->shake));
          }
          if (auto* settings = current.try_resource<hierro::PostProcess2dSettings>(); settings) {
            ui.slider_float("Exposure", settings->exposure, 0.2f, 3.f);
            ui.slider_float("Bloom threshold", settings->bloom_threshold, 0.f, 3.f);
            ui.slider_float("Bloom intensity", settings->bloom_intensity, 0.f, 2.f);
          }
        }
      );
      return hierro::Ok();
    }
  );

  app.add_system(hierro::Stage::Update, [](hierro::World& world) {
    auto* time = world.try_resource<hierro::Time>();
    const float dt = time ? std::max(time->delta_seconds, 0.f) : 0.f;
    update_plants(world, dt);
    age_visuals(world, dt);
    if (auto* canvas = world.try_resource<PixelCanvas>(); canvas) {
      step_pixel_sparks(world, *canvas, dt);
    }
  });

  app.add_system(hierro::Stage::PostUpdate, [](hierro::World& world) {
    auto* time = world.try_resource<hierro::Time>();
    const float dt = time ? std::max(time->delta_seconds, 0.f) : 0.f;
    const float elapsed = time ? float(time->elapsed_seconds) : 0.f;
    update_camera(world, dt);
    follow_all(world, elapsed);
    sync_sprites(world, elapsed);
    draw_chant_circles(world, elapsed);
    draw_enemy_telegraphs(world, elapsed);
    if (auto* canvas = world.try_resource<PixelCanvas>(); canvas) {
      redraw_pixel_canvas(world, *canvas);
      upload_canvas(world, *canvas);
    }
  });

  return hierro::Ok();
}

} // namespace phantasmaria
