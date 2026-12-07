#include "phantasmaria/arena/arena_plugin.hpp"

#include "phantasmaria/arena/arena_art.hpp"
#include "phantasmaria/arena/falling_sand.hpp"
#include "phantasmaria/audio/audio_synth.hpp"
#include "phantasmaria/core/game_types.hpp"
#include "phantasmaria/core/game_util.hpp"
#include "phantasmaria/core/physics_util.hpp"
#include "phantasmaria/mana/mana_field.hpp"

#include <hierro/core/app.hpp>
#include <hierro/core/debug_panel.hpp>
#include <hierro/core/time.hpp>
#include <hierro/core/world.hpp>
#include <hierro/physics2d.hpp>
#include <hierro/render/render_plugin.hpp>
#include <hierro/scene2d/components_2d.hpp>
#include <hierro/scene2d/post_process_2d_plugin.hpp>
#include <hierro/scene2d/sprite_2d_plugin.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

namespace phantasmaria {
namespace {

constexpr float kLevelWidth = 1280.f;
constexpr float kLevelHeight = 720.f;

// Linear HDR-ready palette (ONI clean modern clarity + Rain World atmosphere).
// NOTE: Every Sprite and Shape2d submitted to Sprite2dPlugin uses BlendMode::eAlpha
// so Sprite2dPlugin stays in a single batch (first_instance = 0). All true-additive
// glows and mana clouds go through AdditiveGlowQueue (ManaFieldPlugin).
constexpr glm::vec4 kInk { 0.004f, 0.006f, 0.014f, 1.f };
constexpr glm::vec4 kSlateDark { 0.016f, 0.024f, 0.050f, 1.f };
constexpr glm::vec4 kSlateMid { 0.042f, 0.062f, 0.118f, 1.f };
constexpr glm::vec4 kIvory { 0.92f, 0.96f, 1.0f, 1.f };
constexpr glm::vec4 kCyanHdr { 0.42f, 1.65f, 2.05f, 1.f };
constexpr glm::vec4 kGoldHdr { 1.85f, 1.22f, 0.40f, 1.f };
constexpr glm::vec4 kRoseHdr { 1.85f, 0.28f, 0.52f, 1.f };
constexpr glm::vec4 kVioletHdr { 1.25f, 0.45f, 2.05f, 1.f };
constexpr glm::vec4 kEmerald { 0.055f, 0.52f, 0.42f, 1.f };
constexpr glm::vec4 kEmeraldBright { 0.18f, 0.92f, 0.68f, 1.f };
constexpr glm::vec4 kBlossomRose { 1.55f, 0.46f, 0.76f, 1.f };

struct PlatformDesc {
  glm::vec2 center;
  glm::vec2 size;
  bool wall = false;
  bool ground = false;
};

struct AnchorVisual {
  glm::vec2 base_position { 0.f };
  int index = 0;
  float phase = 0.f;
};

struct LanternProp {
  glm::vec2 anchor { 0.f };
  float chain_len = 42.f;
  float phase = 0.f;
};

// Native hierro::scene2d pixel space (+Y downward: 0 = top, 720 = bottom).
constexpr std::array<PlatformDesc, 9> kPlatforms = {{
  { { 640.f, 672.f }, { 1200.f, 64.f }, false, true },  // Ground floor (top = 640)
  { { 22.f, 360.f }, { 36.f, 740.f }, true, false },    // Left wall
  { { 1258.f, 360.f }, { 36.f, 740.f }, true, false },  // Right wall
  { { 282.f, 542.f }, { 230.f, 22.f }, false, false },  // Plat 1 (top = 531, bottom = 553)
  { { 708.f, 482.f }, { 238.f, 22.f }, false, false },  // Plat 2 (top = 471, bottom = 493)
  { { 1040.f, 402.f }, { 202.f, 22.f }, false, false }, // Plat 3 (top = 391, bottom = 413)
  { { 474.f, 316.f }, { 180.f, 22.f }, false, false },  // Plat 4 (top = 305, bottom = 327)
  { { 862.f, 224.f }, { 224.f, 22.f }, false, false },  // Plat 5 (top = 213, bottom = 235)
  { { 640.f, 102.f }, { 420.f, 24.f }, false, false },  // High altar (top = 90, bottom = 114)
}};

constexpr std::array<glm::vec2, 6> kAnchorPositions = {{
  { 498.f, 428.f },
  { 920.f, 310.f },
  { 172.f, 180.f },
  { 1118.f, 188.f },
  { 640.f, 196.f },
  { 356.f, 390.f },
}};

constexpr std::array<glm::vec2, 4> kPlantPositions = {{
  { 350.f, 531.f },
  { 704.f, 471.f },
  { 1024.f, 391.f },
  { 858.f, 213.f },
}};

constexpr std::array<LanternProp, 5> kLanterns = {{
  { { 205.f, 553.f }, 34.f, 0.4f },
  { { 788.f, 493.f }, 38.f, 1.7f },
  { { 474.f, 327.f }, 42.f, 2.9f },
  { { 925.f, 235.f }, 36.f, 4.1f },
  { { 640.f, 114.f }, 44.f, 5.2f },
}};

glm::vec4 weapon_hdr_color(Element element) {
  switch (element) {
    case Element::Fire:
      return { 2.0f, 0.72f, 0.18f, 1.f };
    case Element::Volt:
      return { 0.42f, 1.75f, 2.20f, 1.f };
    case Element::Verdant:
      return { 0.26f, 1.80f, 0.92f, 1.f };
    case Element::Void:
      return { 1.45f, 0.35f, 2.10f, 1.f };
  }
  return kCyanHdr;
}

void push_shape(
  hierro::Shape2dQueue& shapes,
  const hierro::Shape2d& shape,
  glm::vec2 pos,
  float rotation = 0.f,
  glm::vec2 scale = { 1.f, 1.f }
) {
  shapes.items.push_back(
    hierro::Shape2dItem {
      shape,
      hierro::Transform2d { .position = pos, .rotation = rotation, .scale = scale },
    }
  );
}

void add_platform(
  hierro::World& world,
  FallingSand& sand,
  const ArenaTextures& textures,
  const PlatformDesc& desc
) {
  const hierro::TextureHandle tex = desc.wall
    ? textures.wall_column
    : (desc.ground ? textures.ground_slab : textures.platform_slab);

  world.spawn(
    hierro::Transform2d { .position = desc.center },
    hierro::Sprite {
      .texture = tex,
      .size = desc.size,
      .color = { 1.f, 1.f, 1.f, 1.f },
      .z_order = desc.wall ? 3.f : 2.f,
      .flip_y = false,
    },
    hierro::RigidBody2d { .type = hierro::BodyType2d::Static },
    hierro::Collider2d {
      .shape = hierro::ColliderShape2d::box(desc.size * 0.5f),
      .category_bits = physics::kStaticCategory,
      .mask_bits = ~0ULL,
    }
  );

  if (!desc.wall && !desc.ground) {
    const float bottom = desc.center.y + desc.size.y * 0.5f;
    const float half_w = desc.size.x * 0.5f;

    auto under_shadow = hierro::Shape2d::rounded_rect(
      { desc.size.x - 16.f, 10.f },
      5.f,
      { 0.002f, 0.004f, 0.012f, 0.58f }
    );
    under_shadow.z_order = 0.8f;
    world.spawn(
      hierro::Transform2d { .position = { desc.center.x, bottom + 3.f } },
      under_shadow
    );

    for (const float side : { -1.f, 1.f }) {
      const float bx = desc.center.x + side * (half_w - 28.f);
      auto corbel = hierro::Shape2d::diamond({ 22.f, 22.f }, kSlateDark, kInk, 1.8f);
      corbel.z_order = 1.2f;
      world.spawn(hierro::Transform2d { .position = { bx, bottom + 4.f } }, corbel);
      auto accent = hierro::Shape2d::diamond({ 9.f, 9.f }, kSlateMid);
      accent.z_order = 1.3f;
      world.spawn(hierro::Transform2d { .position = { bx, bottom + 4.f } }, accent);
    }

    if (desc.size.x >= 210.f) {
      auto keystone = hierro::Shape2d::diamond({ 20.f, 20.f }, kSlateDark, kInk, 1.8f);
      keystone.z_order = 1.2f;
      world.spawn(hierro::Transform2d { .position = { desc.center.x, bottom + 6.f } }, keystone);
    }
  }

  falling_sand_add_solid_rect(sand, desc.center.x, desc.center.y, desc.size.x, desc.size.y);
}

void add_anchor(
  hierro::World& world,
  const ArenaTextures& textures,
  glm::vec2 render_position,
  int index
) {
  const glm::vec2 logic = logic_from_render(render_position);
  const bool cyan = (index % 2) == 0;
  world.spawn(
    Position2D { logic.x, logic.y },
    hierro::Transform2d { .position = render_position },
    hierro::Sprite {
      .texture = cyan ? textures.anchor_cyan : textures.anchor_violet,
      .size = { 44.f, 66.f },
      .color = { 1.f, 1.f, 1.f, 1.f },
      .z_order = 12.f,
      .flip_y = false,
    },
    AnchorVisual { .base_position = render_position, .index = index, .phase = float(index) * 1.17f },
    TagEntity { .text = {}, .kind = TagKind::Pillar, .height = 3.2f }
  );
}

void draw_lanterns(hierro::Shape2dQueue& shapes, AdditiveGlowQueue& glows, float elapsed) {
  for (const auto& lantern : kLanterns) {
    const float sway = std::sin(elapsed * 1.45f + lantern.phase) * 0.085f;
    const glm::vec2 tip = lantern.anchor
      + glm::vec2(std::sin(sway), std::cos(sway)) * lantern.chain_len;

    shapes.line(lantern.anchor, tip - glm::vec2(0.f, 7.f), 2.f, kInk, 4.2f);
    shapes.line(lantern.anchor, tip - glm::vec2(0.f, 7.f), 0.9f, kSlateMid, 4.3f);

    auto cap = hierro::Shape2d::diamond({ 12.f, 12.f }, kSlateDark, kInk, 1.5f);
    cap.z_order = 4.6f;
    push_shape(shapes, cap, tip - glm::vec2(0.f, 6.f));

    auto frame = hierro::Shape2d::rounded_rect({ 10.f, 14.f }, 3.f, kSlateDark, kInk, 1.8f);
    frame.z_order = 4.5f;
    push_shape(shapes, frame, tip + glm::vec2(0.f, 1.f));

    const float flicker = 0.90f + 0.10f * std::sin(elapsed * 8.5f + lantern.phase * 3.1f)
      + 0.04f * std::sin(elapsed * 19.f + lantern.phase);
    shapes.circle(tip + glm::vec2(0.f, 1.f), 3.2f, kGoldHdr * flicker, 4.7f);
    shapes.circle(tip + glm::vec2(0.f, 1.f), 1.6f, { 2.1f, 1.9f, 1.3f, 1.f }, 4.8f);

    // True-additive Rain World warm lantern pools
    glows.push(tip, 88.f * flicker, { 0.24f * flicker, 0.12f * flicker, 0.032f * flicker }, 2.3f);
    glows.push(tip, 28.f * flicker, { 0.45f * flicker, 0.25f * flicker, 0.075f * flicker }, 2.6f);
  }
}

void sync_and_draw_anchors(
  hierro::Shape2dQueue& shapes,
  AdditiveGlowQueue& glows,
  hierro::World& world,
  float elapsed
) {
  auto& registry = world.registry();
  for (const auto entity : registry.view<const AnchorVisual, hierro::Transform2d>()) {
    const auto& anchor = registry.get<AnchorVisual>(entity);
    auto& transform = registry.get<hierro::Transform2d>(entity);
    const float bob = std::sin(elapsed * 2.2f + anchor.phase) * 4.5f;
    const glm::vec2 pos = anchor.base_position + glm::vec2(0.f, bob);
    transform.position = pos;

    const bool cyan = (anchor.index % 2) == 0;
    const glm::vec4 hdr_col = cyan ? kCyanHdr : kVioletHdr;
    const float pulse = 0.85f + 0.15f * std::sin(elapsed * 3.6f + anchor.phase);

    glows.push(
      pos - glm::vec2(0.f, 3.f),
      64.f,
      glm::vec3(hdr_col) * (0.14f * pulse),
      2.4f
    );

    // Crisp rotating arcane rings (eAlpha single-batch -> razor-sharp arcs, zero white boxes!)
    shapes.arc(
      pos - glm::vec2(0.f, 3.f),
      27.f,
      1.7f,
      elapsed * 1.15f + anchor.phase,
      3.5f,
      { hdr_col.r * 0.85f, hdr_col.g * 0.85f, hdr_col.b * 0.85f, 0.68f },
      11.6f
    );
    shapes.arc(
      pos - glm::vec2(0.f, 3.f),
      33.f,
      1.2f,
      -elapsed * 0.8f + anchor.phase + 1.4f,
      2.3f,
      { kGoldHdr.r * 0.72f, kGoldHdr.g * 0.72f, kGoldHdr.b * 0.72f, 0.48f },
      11.7f
    );
  }
}

void update_player_visuals(hierro::World& world, float dt) {
  auto& visual = world.ensure_resource<PlayerVisualState>();
  const auto player = game::find_player(world);
  if (player == entt::null) {
    return;
  }
  auto& registry = world.registry();
  const auto* stats = registry.try_get<Player>(player);
  const auto* transform = registry.try_get<hierro::Transform2d>(player);
  if (!stats || !transform) {
    return;
  }

  if (stats->grounded && !visual.was_grounded) {
    visual.squash = -0.20f;
  } else if (!stats->grounded && visual.was_grounded) {
    visual.squash = 0.16f;
  }
  visual.was_grounded = stats->grounded;
  visual.squash *= std::exp(-12.f * dt);

  const float dir = std::cos(stats->facing) >= 0.f ? 1.f : -1.f;
  const glm::vec2 anchor = transform->position + glm::vec2(-dir * 5.f, -5.f);
  if (!visual.scarf_ready || glm::length(visual.scarf[0] - anchor) > 140.f) {
    for (std::size_t i = 0; i < visual.scarf.size(); ++i) {
      visual.scarf[i] = anchor + glm::vec2(-dir * float(i) * 6.5f, float(i) * 1.5f);
    }
    visual.scarf_ready = true;
  } else {
    visual.scarf[0] = anchor;
    const float seg_len = 6.6f;
    const glm::vec2 wind { -dir * 48.f, 22.f };
    for (std::size_t i = 1; i < visual.scarf.size(); ++i) {
      visual.scarf[i] += wind * dt;
      const glm::vec2 delta = visual.scarf[i] - visual.scarf[i - 1];
      const float len = glm::length(delta);
      if (len > 0.001f) {
        visual.scarf[i] = visual.scarf[i - 1] + (delta / len) * seg_len;
      }
    }
  }

  visual.afterimage_timer = std::max(0.f, visual.afterimage_timer - dt);
  if (stats->dash_timer > 0.f && visual.afterimage_timer <= 0.f) {
    visual.afterimage_timer = 0.032f;
    visual.afterimages.push_back(
      Afterimage {
        .position = transform->position,
        .facing = dir,
        .color = { 0.45f, 1.45f, 1.80f, 0.55f },
        .life = 0.22f,
        .max_life = 0.22f,
      }
    );
  }

  for (auto& img : visual.afterimages) {
    img.life -= dt;
  }
  std::erase_if(visual.afterimages, [](const Afterimage& img) { return img.life <= 0.f; });

  for (const auto entity : registry.view<Enemy>()) {
    auto& enemy = registry.get<Enemy>(entity);
    if (enemy.hit_flash > 0.f) {
      enemy.hit_flash = std::max(0.f, enemy.hit_flash - dt);
    }
  }
}

void draw_afterimages(hierro::Shape2dQueue& shapes, hierro::World& world) {
  const auto* visual = world.try_resource<PlayerVisualState>();
  if (!visual) {
    return;
  }
  for (const auto& img : visual->afterimages) {
    const float t = std::clamp(img.life / std::max(img.max_life, 0.001f), 0.f, 1.f);
    const glm::vec4 c { img.color.r, img.color.g, img.color.b, img.color.a * t * t };
    const glm::vec2 pos = img.position;
    auto body = hierro::Shape2d::rounded_rect({ 22.f, 34.f }, 10.f, c);
    body.z_order = 24.5f;
    push_shape(shapes, body, pos + glm::vec2(0.f, 3.f));
    auto head = hierro::Shape2d::circle(11.f, c);
    head.z_order = 24.6f;
    push_shape(shapes, head, pos + glm::vec2(img.facing * 1.5f, -16.f));
  }
}

void sync_and_draw_player(
  hierro::Shape2dQueue& shapes,
  AdditiveGlowQueue& glows,
  hierro::World& world,
  const ArenaTextures& textures,
  float elapsed
) {
  const auto player = game::find_player(world);
  if (player == entt::null) {
    return;
  }
  auto& registry = world.registry();
  const auto* stats = registry.try_get<Player>(player);
  const auto* transform = registry.try_get<hierro::Transform2d>(player);
  const auto* velocity = registry.try_get<Velocity2D>(player);
  const auto* inventory = registry.try_get<Inventory>(player);
  const auto* mana = registry.try_get<PlayerMana>(player);
  const auto* visual = world.try_resource<PlayerVisualState>();
  if (!stats || !transform) {
    return;
  }

  auto* sprite = registry.try_get<hierro::Sprite>(player);
  if (!sprite && textures.player.valid()) {
    sprite = &registry.emplace<hierro::Sprite>(
      player,
      hierro::Sprite {
        .texture = textures.player,
        .size = { 54.f, 67.5f },
        .color = { 1.f, 1.f, 1.f, 1.f },
        .z_order = 26.f,
        .flip_y = false,
      }
    );
  }

  const bool blink_hide = stats->invulnerability > 0.f && std::fmod(elapsed * 24.f, 2.f) < 0.35f;
  const bool visible = !stats->dead && !blink_hide;
  if (sprite) {
    sprite->visible = visible;
  }
  if (!visible) {
    return;
  }

  const glm::vec2 pos = transform->position;
  const float dir = std::cos(stats->facing) >= 0.f ? 1.f : -1.f;
  const float vx = velocity ? velocity->vx : 0.f;
  const float squash = visual ? visual->squash : 0.f;
  const float sx = 1.f - squash * 0.38f;
  const float sy = 1.f + squash * 0.42f;
  const float run_bob = stats->grounded
    ? std::abs(std::sin(elapsed * 12.f)) * std::clamp(std::abs(vx) / 4.2f, 0.f, 1.f) * 2.5f
    : 0.f;
  const float z = 26.f;

  if (sprite) {
    sprite->texture = textures.player;
    sprite->size = { 54.f * sx, 67.5f * sy };
    sprite->flip_x = dir < 0.f;
    sprite->flip_y = false;
    sprite->z_order = z;
    sprite->color = { 1.08f, 1.10f, 1.15f, 1.f };
  }

  Element active_element = Element::Fire;
  if (inventory) {
    active_element = inventory->slots[static_cast<std::size_t>(inventory->active)].element;
  }
  const glm::vec4 elem_hdr = weapon_hdr_color(active_element);

  // Soft warm-cyan beacon spotlight behind player so player ALWAYS stands out clearly
  glows.push(pos - glm::vec2(0.f, 4.f), 68.f, { 0.08f, 0.24f, 0.34f }, 2.4f);

  if (mana && mana->available > 4.f) {
    const float mana_ring_a = std::clamp(mana->available / 80.f, 0.14f, 0.38f);
    shapes.arc(
      pos - glm::vec2(0.f, 2.f),
      34.f,
      1.4f,
      elapsed * 1.3f,
      2.3f,
      { kCyanHdr.r * 0.8f, kCyanHdr.g * 0.8f, kCyanHdr.b * 0.8f, mana_ring_a },
      z - 0.8f
    );
  }

  // Arcane Sight Mana-Well inhalation boundary (visible while holding Space / chanting).
  if (stats->mana_sight > 0.04f) {
    const auto* well = registry.try_get<ManaWell>(player);
    const float sight = std::clamp(stats->mana_sight, 0.f, 1.f);
    const float capture_px = (well ? well->capture_radius : 5.4f) * kWorldScale;
    const float breathe = 1.f + 0.025f * std::sin(elapsed * 4.5f);
    const float r = capture_px * (0.84f + 0.16f * sight) * breathe;
    for (int seg = 0; seg < 4; ++seg) {
      const float a0 = elapsed * 0.45f + float(seg) * 1.5707963f;
      shapes.arc(
        pos - glm::vec2(0.f, 2.f),
        r,
        1.35f,
        a0,
        1.05f,
        { kCyanHdr.r * 0.65f, kCyanHdr.g * 0.75f, kCyanHdr.b * 0.95f, 0.28f * sight },
        z - 0.9f
      );
    }
    glows.push(
      pos - glm::vec2(0.f, 2.f),
      r * 0.55f,
      { 0.025f * sight, 0.095f * sight, 0.19f * sight },
      2.5f
    );
  }

  // Flowing 7-node physics scarf behind player sprite
  if (visual && visual->scarf_ready) {
    for (std::size_t i = 0; i + 1 < visual->scarf.size(); ++i) {
      const float t = float(i) / float(visual->scarf.size() - 1);
      const float w = glm::mix(8.5f, 2.8f, t);
      const float wave = std::sin(elapsed * 8.f - float(i) * 0.9f) * (1.2f + t * 2.2f);
      const glm::vec2 wa = visual->scarf[i] + glm::vec2(0.f, wave);
      const glm::vec2 wb = visual->scarf[i + 1] + glm::vec2(0.f, wave * 1.15f);
      shapes.line(wa, wb, w + 3.2f, kInk, z - 0.55f);
      const glm::vec4 seg_col = glm::mix(
        glm::vec4(0.18f, 0.68f, 0.92f, 1.f),
        glm::vec4(0.45f, 1.30f, 1.60f, 1.f),
        t * 0.7f
      );
      shapes.line(wa, wb, w, seg_col, z - 0.5f);
    }
  }

  // Floating element-attuned arcane blade
  const float render_facing = -stats->facing;
  const bool swinging = stats->sword_cooldown > 0.08f;
  const float blade_angle = swinging
    ? render_facing - dir * (0.85f - (0.27f - stats->sword_cooldown) * 9.f)
    : (dir > 0.f ? -0.22f : -2.92f) + std::sin(elapsed * 3.2f) * 0.08f;
  const glm::vec2 hilt = pos + glm::vec2(dir * 16.f, -2.f - run_bob);
  const glm::vec2 tip = hilt + glm::vec2(std::cos(blade_angle), std::sin(blade_angle)) * 34.f;
  const glm::vec2 mid = glm::mix(hilt, tip, 0.45f);

  shapes.line(hilt, tip, 6.2f, kInk, z + 0.30f);
  shapes.line(hilt, mid, 3.6f, kIvory, z + 0.35f);
  shapes.line(mid, tip, 3.0f, elem_hdr, z + 0.38f);
  auto guard = hierro::Shape2d::diamond({ 9.f, 9.f }, kGoldHdr, kInk, 1.4f);
  guard.z_order = z + 0.42f;
  push_shape(shapes, guard, hilt, blade_angle);
  glows.push(tip, 22.f, glm::vec3(elem_hdr) * 0.14f, 2.5f);

  // Layered luminous crescent blade slash wave
  if (swinging) {
    const float t = std::clamp((stats->sword_cooldown - 0.08f) / 0.19f, 0.f, 1.f);
    shapes.arc(
      pos - glm::vec2(0.f, 2.f),
      72.f,
      13.f * t + 3.f,
      render_facing - 0.88f,
      1.76f,
      { elem_hdr.r * 0.85f, elem_hdr.g * 0.85f, elem_hdr.b * 0.85f, 0.48f * t },
      z + 0.50f
    );
    shapes.arc(
      pos - glm::vec2(0.f, 2.f),
      68.f,
      5.0f * t + 1.5f,
      render_facing - 0.78f,
      1.56f,
      { 2.0f, 1.98f, 1.85f, 0.92f * t },
      z + 0.55f
    );
  }

  // Crisp luminous parry ward shield
  if (stats->parry_timer > 0.f) {
    const float pt = std::clamp(stats->parry_timer / 0.25f, 0.f, 1.f);
    shapes.ring(
      pos - glm::vec2(0.f, 2.f),
      38.f + (1.f - pt) * 8.f,
      3.5f,
      { kCyanHdr.r, kCyanHdr.g, kCyanHdr.b, 0.88f * pt },
      z + 0.65f
    );
    glows.push(pos - glm::vec2(0.f, 2.f), 58.f, glm::vec3(kCyanHdr) * (0.20f * pt), 2.2f);
  }
}

void sync_and_draw_enemy(
  hierro::Shape2dQueue& shapes,
  AdditiveGlowQueue& glows,
  hierro::World& world,
  const ArenaTextures& textures,
  entt::entity entity,
  float elapsed
) {
  auto& registry = world.registry();
  const auto* enemy = registry.try_get<Enemy>(entity);
  const auto* transform = registry.try_get<hierro::Transform2d>(entity);
  if (!enemy || !transform) {
    return;
  }

  const bool striker = enemy->kind == EnemyKind::Striker;
  const hierro::TextureHandle tex = striker ? textures.striker : textures.caster;
  auto* sprite = registry.try_get<hierro::Sprite>(entity);
  if (!sprite && tex.valid()) {
    sprite = &registry.emplace<hierro::Sprite>(
      entity,
      hierro::Sprite {
        .texture = tex,
        .size = { 56.f, 70.f },
        .color = { 1.f, 1.f, 1.f, 1.f },
        .z_order = 22.f,
        .flip_y = false,
      }
    );
  }

  if (enemy->dead) {
    if (sprite) {
      sprite->visible = false;
    }
    return;
  }

  const glm::vec2 pos = transform->position;
  const float dir = std::cos(enemy->facing) >= 0.f ? 1.f : -1.f;
  const float flash = std::clamp(enemy->hit_flash / 0.14f, 0.f, 1.f);
  const float z = 22.f;

  if (sprite) {
    sprite->visible = true;
    sprite->texture = tex;
    sprite->flip_x = dir < 0.f;
    sprite->flip_y = false;
    sprite->z_order = z;
    const float bob = std::sin(elapsed * (striker ? 4.5f : 2.8f) + float(entt::to_integral(entity))) * 2.f;
    sprite->size = { 56.f, 70.f + bob };
    sprite->color = glm::mix(glm::vec4(1.f, 1.f, 1.f, 1.f), glm::vec4(2.6f, 2.2f, 1.8f, 1.f), flash);
  }

  if (striker) {
    const bool windup = enemy->state == EnemyState::Windup;
    glows.push(
      pos - glm::vec2(0.f, 4.f),
      56.f,
      { 0.28f * (windup ? 1.7f : 0.7f), 0.05f, 0.09f },
      2.4f
    );
    // Wicked crimson blade held forward
    const glm::vec2 blade_a = pos + glm::vec2(dir * 10.f, 0.f);
    const glm::vec2 blade_b = pos + glm::vec2(dir * (windup ? 30.f : 40.f), windup ? -10.f : 2.f);
    shapes.line(blade_a, blade_b, 6.f, kInk, z + 0.30f);
    shapes.line(blade_a, blade_b, 3.f, windup ? kGoldHdr : kRoseHdr, z + 0.35f);
  } else {
    const float phase = float(entt::to_integral(entity)) * 1.7f;
    glows.push(pos - glm::vec2(0.f, 2.f), 64.f, { 0.14f, 0.05f, 0.28f }, 2.4f);

    // 3 orbiting crystalline focus shards
    const float orbit_speed = enemy->state == EnemyState::Cast ? 4.2f : 1.5f;
    const float orbit_rad = enemy->state == EnemyState::Cast ? 36.f : 30.f;
    for (int i = 0; i < 3; ++i) {
      const float a = elapsed * orbit_speed + phase + float(i) * 2.094395f;
      const glm::vec2 shard_pos = pos + glm::vec2(std::cos(a) * orbit_rad, std::sin(a) * orbit_rad * 0.56f);
      auto shard = hierro::Shape2d::diamond(
        { 9.f, 9.f },
        enemy->state == EnemyState::Cast ? kGoldHdr : kVioletHdr,
        kInk,
        1.4f
      );
      shard.z_order = std::sin(a) < 0.f ? z - 0.15f : z + 0.35f;
      push_shape(shapes, shard, shard_pos, a);
    }
  }

  // Readable combat telegraphs
  if (enemy->state == EnemyState::Windup) {
    const float pulse = 0.65f + 0.35f * std::sin(elapsed * 26.f);
    const float shrink = std::clamp(enemy->timer / 0.58f, 0.f, 1.f);
    shapes.ring(
      pos - glm::vec2(0.f, 4.f),
      26.f + shrink * 30.f,
      2.6f,
      { kRoseHdr.r, kRoseHdr.g * 0.8f, kGoldHdr.b, 0.85f * pulse },
      44.f
    );
    shapes.line(
      pos + glm::vec2(dir * 18.f, -4.f),
      pos + glm::vec2(dir * 135.f, -4.f),
      2.4f,
      { kRoseHdr.r, 0.32f, 0.18f, 0.55f * pulse },
      43.8f
    );
  } else if (enemy->state == EnemyState::Dash) {
    shapes.line(
      pos - glm::vec2(enemy->dash_direction.x * 78.f, 0.f),
      pos + glm::vec2(enemy->dash_direction.x * 36.f, 0.f),
      10.f,
      { kRoseHdr.r * 0.85f, 0.25f, 0.12f, 0.48f },
      43.8f
    );
    shapes.line(
      pos - glm::vec2(enemy->dash_direction.x * 58.f, 0.f),
      pos + glm::vec2(enemy->dash_direction.x * 28.f, 0.f),
      3.5f,
      { kGoldHdr.r, kGoldHdr.g, kGoldHdr.b, 0.85f },
      44.f
    );
  } else if (enemy->state == EnemyState::Cast) {
    const float progress = std::clamp(enemy->cast_progress, 0.f, 1.f);
    const float r = 40.f + float(enemy->cast_tier) * 10.f;
    shapes.arc(
      pos,
      r,
      3.2f,
      -elapsed * 2.1f,
      6.28318f * progress,
      { kVioletHdr.r, kVioletHdr.g * 0.85f, kGoldHdr.b, 0.92f },
      44.f
    );
    shapes.ring(
      pos,
      r + 6.f,
      1.2f,
      { kGoldHdr.r * 0.7f, kGoldHdr.g * 0.7f, kGoldHdr.b * 0.7f, 0.35f + 0.35f * progress },
      43.9f
    );
    glows.push(pos, 52.f + progress * 24.f, { 0.28f * progress, 0.12f * progress, 0.36f * progress }, 2.2f);
  } else if (enemy->state == EnemyState::Stunned) {
    for (int i = 0; i < 3; ++i) {
      const float a = elapsed * 5.f + float(i) * 2.094f;
      const glm::vec2 star = pos + glm::vec2(std::cos(a) * 16.f, -42.f + std::sin(a) * 5.f);
      auto s = hierro::Shape2d::diamond({ 7.f, 7.f }, kGoldHdr);
      s.z_order = 44.2f;
      push_shape(shapes, s, star, a);
    }
  }
}

void draw_plant(
  hierro::Shape2dQueue& shapes,
  AdditiveGlowQueue& glows,
  hierro::World& world,
  entt::entity entity,
  float elapsed
) {
  auto& registry = world.registry();
  const auto* plant = registry.try_get<FractalPlant>(entity);
  const auto* position = registry.try_get<Position2D>(entity);
  if (!plant || !position) {
    return;
  }
  const glm::vec2 root = render_from_logic({ position->x, position->y });
  uint32_t rng = plant->seed;
  const float growth = std::clamp(plant->growth, 0.f, 1.f);
  const float phase = float(plant->seed & 0xffu) * 0.05f;

  // Soft bioluminescent emerald bounce glow above the plant
  glows.push(
    root + glm::vec2(0.f, -24.f),
    56.f * (0.4f + 0.6f * growth),
    { 0.03f, 0.19f, 0.14f },
    2.4f
  );

  // Graceful depth-3 organic branching (clean silhouette, uncluttered glowing blossoms)
  const auto branch = [&](glm::vec2 base, float angle, float length, int depth, auto&& self) -> void {
    if (depth < 0 || length < 4.f) {
      return;
    }
    const float sway = std::sin(elapsed * 1.75f + phase + float(3 - depth) * 0.78f)
      * (0.045f + float(3 - depth) * 0.03f);
    const float a = angle + sway;
    const glm::vec2 tip = base + glm::vec2(std::cos(a), std::sin(a)) * length;
    const float thickness = 1.6f + float(depth) * 0.95f;
    const float z = 16.f + float(3 - depth) * 0.06f;

    shapes.line(base, tip, thickness + 2.2f, kInk, z - 0.02f);
    const glm::vec4 stem_col = glm::mix(kEmeraldBright, kEmerald, float(depth) / 3.f);
    shapes.line(base, tip, thickness, stem_col, z);

    if (depth == 1) {
      const glm::vec2 mid = glm::mix(base, tip, 0.5f);
      auto leaf = hierro::Shape2d::diamond({ 6.5f * growth, 6.5f * growth }, kEmeraldBright, kInk, 1.0f);
      leaf.z_order = z + 0.04f;
      push_shape(shapes, leaf, mid, a + 0.6f);
    }

    if (depth == 0) {
      const float pulse = 0.85f + 0.15f * std::sin(elapsed * 3.0f + phase + tip.x * 0.06f);
      const bool rose_bud = (rng & 1u) == 0u;
      const glm::vec4 bud_hdr = rose_bud ? kBlossomRose : kCyanHdr;
      glows.push(tip, 18.f * growth * pulse, glm::vec3(bud_hdr) * 0.16f, 2.4f);
      shapes.circle(tip, 3.6f * growth, bud_hdr * pulse, 17.2f);
      shapes.circle(tip, 1.6f * growth, { 2.0f, 2.0f, 1.9f, 1.f }, 17.3f);
      return;
    }

    rng = rng * 1664525u + 1013904223u;
    const float spread = 0.42f + float(rng & 0xffffu) / 65535.f * 0.26f;
    self(tip, a + spread, length * 0.72f, depth - 1, self);
    self(tip, a - spread * 0.88f, length * 0.66f, depth - 1, self);
  };

  rng = rng * 1664525u + 1013904223u;
  const float base_angle = -1.570796f + (float(rng & 0xffffu) / 65535.f - 0.5f) * 0.16f;
  branch(root, base_angle, 16.f + growth * 18.f, 3, branch);
}

void draw_spell(
  hierro::Shape2dQueue& shapes,
  AdditiveGlowQueue& glows,
  hierro::World& world,
  entt::entity entity,
  float elapsed
) {
  auto& registry = world.registry();
  const auto* spell = registry.try_get<SpellProjectile>(entity);
  const auto* position = registry.try_get<Position2D>(entity);
  if (!spell || spell->dead || !position) {
    return;
  }
  const glm::vec2 pos = render_from_logic({ position->x, position->y });
  const glm::vec2 vel_logic = registry.try_get<Velocity2D>(entity)
    ? glm::vec2 { registry.get<Velocity2D>(entity).vx, registry.get<Velocity2D>(entity).vy }
    : glm::vec2 { 1.f, 0.f };
  const glm::vec2 dir = game::safe_normalize({ vel_logic.x, -vel_logic.y });
  const float angle = std::atan2(dir.y, dir.x);
  const float r = 7.f + float(spell->tier) * 4.5f;
  const glm::vec4 hdr = weapon_hdr_color(spell->element);
  const float z = 32.f;

  glows.push(pos, r * 3.8f, glm::vec3(hdr) * 0.28f, 2.2f);

  shapes.line(
    pos - dir * (r * 3.4f),
    pos,
    r * 0.9f,
    { hdr.r * 0.8f, hdr.g * 0.8f, hdr.b * 0.8f, 0.45f },
    z - 0.1f
  );
  shapes.line(
    pos - dir * (r * 2.1f),
    pos,
    r * 0.42f,
    { 1.9f, 1.9f, 1.85f, 0.78f },
    z + 0.05f
  );

  if (spell->element == Element::Void) {
    shapes.circle(pos, r * 0.72f, kInk, z + 0.2f);
    shapes.ring(pos, r * 0.95f, 2.8f, hdr * 1.2f, z + 0.25f);
    shapes.arc(pos, r * 1.45f, 1.8f, elapsed * 5.f, 3.8f, { hdr.r, hdr.g, hdr.b, 0.8f }, z + 0.3f);
  } else if (spell->element == Element::Volt) {
    auto core = hierro::Shape2d::diamond({ r * 1.6f, r * 1.6f }, hdr * 1.15f, kInk, 1.2f);
    core.z_order = z + 0.2f;
    push_shape(shapes, core, pos, angle);
    shapes.circle(pos, r * 0.38f, { 2.3f, 2.4f, 2.5f, 1.f }, z + 0.3f);
    shapes.arc(pos, r * 1.35f, 1.6f, elapsed * 14.f, 2.2f, hdr, z + 0.28f);
  } else if (spell->element == Element::Verdant) {
    shapes.circle(pos, r * 0.68f, hdr, z + 0.2f);
    shapes.circle(pos, r * 0.35f, { 1.85f, 2.3f, 1.95f, 1.f }, z + 0.3f);
    for (int i = 0; i < 2; ++i) {
      const float a = elapsed * 6.5f + float(i) * 3.14159f;
      const glm::vec2 petal_p = pos + glm::vec2(std::cos(a), std::sin(a)) * (r * 1.15f);
      auto petal = hierro::Shape2d::diamond({ 7.5f, 7.5f }, hdr);
      petal.z_order = z + 0.25f;
      push_shape(shapes, petal, petal_p, a);
    }
  } else {
    shapes.circle(pos, r * 0.72f, hdr * 1.1f, z + 0.2f);
    shapes.circle(pos, r * 0.42f, { 2.4f, 2.2f, 1.6f, 1.f }, z + 0.3f);
    shapes.arc(pos, r * 1.35f, 2.4f, angle + 2.35f, 1.58f, { hdr.r, hdr.g, hdr.b, 0.85f }, z + 0.25f);
  }
}

// True-additive 30f40d2-faithful velvety sapphire-azure mana nebula clouds + sparkling hearts.
// Hidden from mortal eyes until the player holds Space (Arcane Sight) or briefly flashed
// by combat Mana surges / parries / low-Mana warnings.
void draw_mana(AdditiveGlowQueue& glows, hierro::World& world, float elapsed) {
  auto& registry = world.registry();
  float vis = 0.f;
  const auto player_entity = game::find_player(world);
  if (player_entity != entt::null) {
    if (const auto* player = registry.try_get<Player>(player_entity); player) {
      vis = std::clamp(std::max(player->mana_sight, player->mana_flash * 0.78f), 0.f, 1.f);
    }
  }
  if (vis <= 0.005f) {
    return;
  }

  for (const auto entity : registry.view<const ManaParticle, const Position2D, const ManaPurity>()) {
    const auto& particle = registry.get<ManaParticle>(entity);
    if (!particle.active) {
      continue;
    }
    const auto& purity = registry.get<ManaPurity>(entity);
    const auto& position = registry.get<Position2D>(entity);
    const auto* offset = registry.try_get<RenderOffset2D>(entity);

    glm::vec2 logic_pos { position.x, position.y };
    if (offset) {
      logic_pos.x += offset->x * 0.35f;
      logic_pos.y += offset->y * 0.35f + offset->height * 0.22f;
    }
    const glm::vec2 pos = render_from_logic(logic_pos);
    const float corruption = std::clamp(purity.corruption, 0.f, 1.f);
    const float breath = 0.90f + 0.10f * std::sin(elapsed * 2.2f + particle.seed * 29.f);

    // Pure mana: luminous sapphire-cobalt -> cyan nebula (matches 30f40d2's iconic blue glow).
    // Corrupted mana: transitions smoothly through mystic amethyst to crimson-orchid.
    const glm::vec3 pure_cloud { 0.0032f, 0.022f, 0.092f };
    const glm::vec3 mid_cloud { 0.028f, 0.014f, 0.082f };
    const glm::vec3 corrupt_cloud { 0.075f, 0.008f, 0.036f };
    const glm::vec3 cloud_rgb = (corruption < 0.5f
      ? glm::mix(pure_cloud, mid_cloud, corruption * 2.f)
      : glm::mix(mid_cloud, corrupt_cloud, (corruption - 0.5f) * 2.f)) * vis;

    const float radius = (36.f + std::clamp(particle.energy, 0.4f, 2.5f) * 22.f)
      * breath * (0.78f + 0.22f * vis);
    glows.push(pos, radius, cloud_rgb, 2.15f, 0.55f * vis);
  }
}

void draw_chant(
  hierro::Shape2dQueue& shapes,
  AdditiveGlowQueue& glows,
  hierro::World& world,
  float elapsed
) {
  auto* session = world.try_resource<ChantSession>();
  if (!session || !session->active) {
    return;
  }
  const auto player = game::find_player(world);
  if (player == entt::null) {
    return;
  }
  const auto* transform = world.registry().try_get<hierro::Transform2d>(player);
  if (!transform) {
    return;
  }
  const glm::vec2 pos = transform->position - glm::vec2(0.f, 2.f);
  const int tier = std::clamp(session->tier, 0, 3);
  const int active_layers = std::max(1, tier);
  const float pulse = 1.f + session->pulse * 0.45f;

  const std::array<glm::vec4, 3> colors = {
    glm::vec4(0.38f, 1.50f, 1.85f, 0.78f),
    glm::vec4(1.85f, 1.25f, 0.42f, 0.82f),
    glm::vec4(1.90f, 0.42f, 1.35f, 0.88f),
  };

  glows.push(
    pos,
    84.f + float(active_layers) * 26.f,
    glm::vec3(colors[static_cast<std::size_t>(active_layers - 1)]) * (0.14f * pulse),
    2.2f
  );

  for (int layer = 0; layer < active_layers; ++layer) {
    const float radius = (44.f + float(layer) * 20.f) * (1.f + session->pulse * 0.04f);
    const float spin = (layer % 2 == 0 ? 1.f : -1.f) * (0.42f + float(layer) * 0.22f);
    const glm::vec4 col = colors[static_cast<std::size_t>(layer)] * pulse;

    shapes.ring(pos, radius, 1.8f, col, 45.f);
    shapes.ring(pos, radius + 4.5f, 0.9f, { col.r * 0.65f, col.g * 0.65f, col.b * 0.65f, col.a * 0.55f }, 45.05f);

    const int nodes = 6 + layer * 3;
    for (int i = 0; i < nodes; ++i) {
      const float angle = elapsed * spin + float(i) / float(nodes) * 6.2831853f;
      const glm::vec2 dir { std::cos(angle), std::sin(angle) };
      shapes.line(pos + dir * (radius - 4.5f), pos + dir * (radius + 6.5f), 1.4f, col, 45.1f);
      if (i % 2 == 0) {
        auto bead = hierro::Shape2d::diamond({ 5.f, 5.f }, col * 1.15f);
        bead.z_order = 45.15f;
        push_shape(shapes, bead, pos + dir * radius, angle);
      }
    }
  }

  const int sides = tier >= 3 ? 8 : (tier >= 2 ? 6 : 3);
  const int step = tier >= 3 ? 3 : (tier >= 2 ? 2 : 1);
  const float star_r = 44.f + float(active_layers - 1) * 18.f;
  const glm::vec4 star_col = colors[static_cast<std::size_t>(active_layers - 1)];
  for (int i = 0; i < sides; ++i) {
    const float a = elapsed * 0.35f + float(i) / float(sides) * 6.2831853f;
    const float b = elapsed * 0.35f + float(i + step) / float(sides) * 6.2831853f;
    shapes.line(
      pos + glm::vec2(std::cos(a), std::sin(a)) * star_r,
      pos + glm::vec2(std::cos(b), std::sin(b)) * star_r,
      1.25f,
      { star_col.r * 0.85f, star_col.g * 0.85f, star_col.b * 0.85f, 0.42f * pulse },
      45.2f
    );
  }
}

void draw_world_shapes(hierro::World& world, float elapsed) {
  auto* shapes = world.try_resource<hierro::Shape2dQueue>();
  auto* glows = world.try_resource<AdditiveGlowQueue>();
  auto* textures = world.try_resource<ArenaTextures>();
  if (!shapes || !glows || !textures) {
    return;
  }
  auto& registry = world.registry();
  draw_lanterns(*shapes, *glows, elapsed);
  sync_and_draw_anchors(*shapes, *glows, world, elapsed);
  for (const auto entity : registry.view<const PlantTag, const Position2D>()) {
    draw_plant(*shapes, *glows, world, entity, elapsed);
  }
  draw_mana(*glows, world, elapsed);
  for (const auto entity : registry.view<const Enemy, const hierro::Transform2d>()) {
    sync_and_draw_enemy(*shapes, *glows, world, *textures, entity, elapsed);
  }
  draw_afterimages(*shapes, world);
  sync_and_draw_player(*shapes, *glows, world, *textures, elapsed);
  for (const auto entity : registry.view<const SpellProjectile, const Position2D>()) {
    draw_spell(*shapes, *glows, world, entity, elapsed);
  }
  draw_chant(*shapes, *glows, world, elapsed);
}

void update_camera(hierro::World& world, float dt, float elapsed) {
  auto* rig = world.try_resource<CameraRig>();
  auto* render = world.try_resource<hierro::RenderDevice>();
  if (!rig || !render || rig->camera == entt::null) {
    return;
  }
  auto& registry = world.registry();
  auto* camera = registry.try_get<hierro::Camera2d>(rig->camera);
  if (!camera) {
    return;
  }
  const auto extent = render->get_renderer().get_extent();
  const auto* session = world.try_resource<ChantSession>();
  const float base_zoom = std::clamp(float(std::max(extent.height, 1u)) / 640.f, 1.10f, 2.0f);
  const float target_zoom = (session && session->active) ? base_zoom * 1.07f : base_zoom;
  const float zoom_blend = 1.f - std::exp(-5.f * std::max(dt, 0.f));
  const float zoom = camera->zoom > 0.1f
    ? camera->zoom + (target_zoom - camera->zoom) * zoom_blend
    : target_zoom;

  const float view_w = float(extent.width) / zoom;
  const float view_h = float(extent.height) / zoom;
  glm::vec2 target { kLevelWidth * 0.5f, kLevelHeight * 0.5f };
  const auto player = game::find_player(world);
  if (player != entt::null) {
    if (auto* position = registry.try_get<Position2D>(player); position) {
      const auto* stats = registry.try_get<Player>(player);
      const float look = stats && std::cos(stats->facing) < 0.f ? -58.f : 58.f;
      target = render_from_logic({ position->x, position->y }) + glm::vec2(look, -44.f);
    }
  }
  const float min_x = std::min(view_w * 0.5f, kLevelWidth * 0.5f);
  const float max_x = std::max(kLevelWidth - view_w * 0.5f, kLevelWidth * 0.5f);
  const float min_y = std::min(view_h * 0.5f, kLevelHeight * 0.5f);
  const float max_y = std::max(kLevelHeight - view_h * 0.5f, kLevelHeight * 0.5f);
  target.x = std::clamp(target.x, min_x, max_x);
  target.y = std::clamp(target.y, min_y, max_y);

  const float blend = 1.f - std::exp(-6.5f * std::max(dt, 0.f));
  rig->focus += (target - rig->focus) * blend;
  rig->shake = std::max(0.f, rig->shake - dt * 2.8f);
  const glm::vec2 shake {
    std::sin(elapsed * 37.f) * rig->shake * 8.5f,
    std::cos(elapsed * 31.f) * rig->shake * 6.5f,
  };
  camera->zoom = zoom;
  camera->position = rig->focus + shake;
  camera->clear = false;
  rig->elapsed = elapsed;
}

void update_screen_flash(hierro::World& world, float dt) {
  if (auto* flash = world.try_resource<ScreenFlash>(); flash && flash->life > 0.f) {
    flash->life = std::max(0.f, flash->life - dt);
  }
}

} // namespace

std::string_view ArenaPlugin::name() const {
  return "phantasmaria_arena";
}

std::vector<hierro::PluginId> ArenaPlugin::requires_plugins() const {
  return {
    hierro::plugin_id<hierro::RenderPlugin>(),
    hierro::plugin_id<hierro::Sprite2dPlugin>(),
    hierro::plugin_id<ManaFieldPlugin>(),
    hierro::plugin_id<hierro::Physics2dPlugin>(),
    hierro::plugin_id<hierro::PostProcess2dPlugin>(),
  };
}

hierro::Status ArenaPlugin::build(hierro::App& app) {
  app.world().ensure_resource<CameraRig>();
  app.world().ensure_resource<FallingSand>();
  app.world().ensure_resource<ArenaTextures>();
  app.world().ensure_resource<PlayerVisualState>();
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

      auto& textures = world.ensure_resource<ArenaTextures>();
      RETURN_IF_ERROR(create_arena_textures(render->resources(), textures));

      auto& sand = world.ensure_resource<FallingSand>();
      RETURN_IF_ERROR(create_falling_sand(render->resources(), sand));
      for (const auto& platform : kPlatforms) {
        add_platform(world, sand, textures, platform);
      }
      falling_sand_seed_piles(sand);
      falling_sand_upload(render->resources(), sand, 0.f);

      world.spawn(
        hierro::Transform2d { .position = { kLevelWidth * 0.5f, kLevelHeight * 0.5f } },
        hierro::Sprite {
          .texture = sand.texture,
          .size = { kLevelWidth, kLevelHeight },
          .color = { 1.f, 1.f, 1.f, 1.f },
          .z_order = 8.f,
          .flip_y = false,
        }
      );

      for (const float x : { 170.f, 440.f, 840.f, 1110.f }) {
        world.spawn(
          hierro::Transform2d { .position = { x, 480.f } },
          hierro::Sprite {
            .texture = textures.bg_pillar,
            .size = { 46.f, 320.f },
            .color = { 0.85f, 0.90f, 1.f, 0.72f },
            .z_order = -5.f,
            .flip_y = false,
          }
        );
      }

      for (std::size_t index = 0; index < kAnchorPositions.size(); ++index) {
        add_anchor(world, textures, kAnchorPositions[index], int(index));
      }

      for (const auto& render_position : kPlantPositions) {
        const glm::vec2 logic = logic_from_render(render_position);
        game::spawn_plant(world, logic.x, logic.y + 0.04f, false);
      }

      const auto camera = world.spawn(
        hierro::Camera2d {
          .position = { 640.f, 360.f },
          .zoom = 1.4f,
          .active = true,
          .clear_color = { 0.008f, 0.012f, 0.028f, 1.f },
          .clear = false,
        }
      );
      auto& rig = world.ensure_resource<CameraRig>();
      rig.camera = camera;
      rig.focus = { 640.f, 360.f };

      auto& settings = world.ensure_resource<hierro::PostProcess2dSettings>();
      settings.enabled = true;
      settings.enable_bloom = true;
      settings.exposure = 1.08f;
      settings.bloom_threshold = 0.92f;
      settings.bloom_intensity = 0.32f;

      hierro::register_debug_panel_if_present(
        world,
        "Side 2D",
        6,
        false,
        [](hierro::World& current, hierro::DebugUi& ui) {
          auto* sand_state = current.try_resource<FallingSand>();
          auto* physics = current.try_resource<hierro::Physics2dWorld>();
          auto* rig_ptr = current.try_resource<CameraRig>();
          ui.text("1280 x 720 stylized arcane tower");
          if (physics) {
            ui.text("Bodies: " + std::to_string(physics->body_count()));
          }
          if (sand_state) {
            ui.text("Sand grid: 320 x 180 (non-flickering)");
          }
          if (rig_ptr) {
            ui.text(
              "Camera: " + std::to_string(rig_ptr->focus.x) + ", "
              + std::to_string(rig_ptr->focus.y)
            );
          }
          if (auto* post = current.try_resource<hierro::PostProcess2dSettings>(); post) {
            ui.slider_float("Exposure", post->exposure, 0.5f, 2.f);
            ui.slider_float("Bloom threshold", post->bloom_threshold, 0.f, 3.f);
            ui.slider_float("Bloom intensity", post->bloom_intensity, 0.f, 1.f);
          }
        }
      );
      return hierro::Ok();
    }
  );

  app.add_system(hierro::Stage::FixedUpdate, [](hierro::World& world) {
    auto* time = world.try_resource<hierro::Time>();
    auto* sand = world.try_resource<FallingSand>();
    if (!time || !sand) {
      return;
    }
    const float dt = time->fixed_delta.value_or(time->delta_seconds);
    falling_sand_update(world, *sand, dt);
  });

  app.add_system(hierro::Stage::Update, [](hierro::World& world) {
    auto* time = world.try_resource<hierro::Time>();
    const float dt = time ? std::max(time->delta_seconds, 0.f) : 0.f;
    physics::sync_logic_from_physics(world);
    auto& registry = world.registry();
    const auto player = game::find_player(world);
    if (player != entt::null) {
      if (auto* stats = registry.try_get<Player>(player); stats) {
        stats->grounded = physics::grounded(world, player, 36.f);
        if (stats->grounded) {
          stats->coyote_time = 0.1f;
          stats->jump_count = 0;
        } else {
          stats->coyote_time = std::max(0.f, stats->coyote_time - dt);
        }
        stats->jump_buffer = std::max(0.f, stats->jump_buffer - dt);
        stats->dash_timer = std::max(0.f, stats->dash_timer - dt);
      }
    }
    update_player_visuals(world, dt);
    for (const auto entity : registry.view<FractalPlant>()) {
      auto& plant = registry.get<FractalPlant>(entity);
      if (plant.temporary && plant.growth < 1.f) {
        plant.growth = std::min(1.f, plant.growth + dt * 2.6f);
      } else {
        plant.growth = 1.f;
      }
    }
    update_screen_flash(world, dt);
  });

  app.add_system(hierro::Stage::PostUpdate, [](hierro::World& world) {
    auto* time = world.try_resource<hierro::Time>();
    auto* render = world.try_resource<hierro::RenderDevice>();
    auto* sand = world.try_resource<FallingSand>();
    const float dt = time ? std::max(time->delta_seconds, 0.f) : 0.f;
    const float elapsed = time ? float(time->elapsed_seconds) : 0.f;
    update_camera(world, dt, elapsed);
    draw_world_shapes(world, elapsed);
    if (render && sand) {
      falling_sand_upload(render->resources(), *sand, elapsed);
    }
  });

  return hierro::Ok();
}

} // namespace phantasmaria
