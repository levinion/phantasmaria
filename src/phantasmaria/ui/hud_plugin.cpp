#include "phantasmaria/ui/hud_plugin.hpp"

#include "phantasmaria/core/game_types.hpp"
#include "phantasmaria/core/game_util.hpp"

#include <hierro/core/app.hpp>
#include <hierro/core/surface_provider.hpp>
#include <hierro/core/time.hpp>
#include <hierro/core/world.hpp>
#include <hierro/render/render_plugin.hpp>
#include <hierro/scene2d/components_2d.hpp>
#include <hierro/ui/font.hpp>
#include <hierro/ui/ui_builder.hpp>
#include <hierro/ui/ui_components.hpp>
#include <hierro/ui/ui_draw_list.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace phantasmaria {
namespace {

using hierro::ui_color::rgba;

struct HudContext {
  hierro::World& world;
  hierro::UiBuilder& builder;
  const hierro::FontAtlas* font = nullptr;
  float content_scale = 1.f;
  float scale = 1.f;
  float width = 1280.f;
  float height = 720.f;
};

hierro::UiRect rect(HudContext& ctx, float x, float y, float width, float height) {
  const auto px = [&](float value) {
    return static_cast<int32_t>(std::lround(value * ctx.content_scale));
  };
  const auto extent = [&](float value) {
    return static_cast<uint32_t>(std::max(0.f, std::round(value * ctx.content_scale)));
  };
  return hierro::UiRect { px(x), px(y), extent(width), extent(height) };
}

float text_scale(const HudContext& ctx, float multiplier = 1.f) {
  return ctx.content_scale * ctx.scale * multiplier;
}

glm::vec2 measure(HudContext& ctx, std::string_view text, float multiplier = 1.f) {
  if (!ctx.font || !ctx.font->valid()) {
    return {};
  }
  const auto size = ctx.font->measure_text(text);
  return size * text_scale(ctx, multiplier);
}

void text(
  HudContext& ctx,
  float x,
  float y,
  std::string_view value,
  uint32_t color,
  float multiplier = 1.f
) {
  if (!ctx.font || !ctx.font->valid() || value.empty()) {
    return;
  }
  ctx.builder.add_text_scaled(
    *ctx.font,
    { x * ctx.content_scale, y * ctx.content_scale },
    value,
    color,
    0.f,
    text_scale(ctx, multiplier)
  );
}

void text_centered(
  HudContext& ctx,
  float center_x,
  float y,
  std::string_view value,
  uint32_t color,
  float multiplier = 1.f
) {
  const float width = measure(ctx, value, multiplier).x;
  text(ctx, center_x - width * 0.5f / ctx.content_scale, y, value, color, multiplier);
}

void rounded(
  HudContext& ctx,
  float x,
  float y,
  float width,
  float height,
  float radius,
  uint32_t fill,
  uint32_t border = 0u,
  float border_width = 0.f
) {
  ctx.builder.add_rounded_rect(
    rect(ctx, x, y, width, height),
    glm::vec4(radius * ctx.content_scale),
    fill,
    border_width * ctx.content_scale,
    border
  );
}

void glass(
  HudContext& ctx,
  float x,
  float y,
  float width,
  float height,
  float radius = 12.f,
  uint32_t tint = 0x0a111accu
) {
  ctx.builder.add_backdrop_blur(
    rect(ctx, x, y, width, height),
    glm::vec4(radius * ctx.content_scale),
    9.f * ctx.content_scale,
    tint,
    1.f * ctx.content_scale,
    0xffffff28u
  );
  rounded(
    ctx,
    x,
    y,
    width,
    height,
    radius,
    0x0b121bb4u,
    0xffffff28u,
    1.f
  );
}

void bar(
  HudContext& ctx,
  float x,
  float y,
  float width,
  float height,
  float fraction,
  uint32_t fill,
  uint32_t background = 0x05080dc8u
) {
  rounded(ctx, x, y, width, height, height * 0.5f, background);
  const float clamped = std::clamp(fraction, 0.f, 1.f);
  if (clamped <= 0.f) {
    return;
  }
  rounded(ctx, x, y, width * clamped, height, height * 0.5f, fill);
}

uint32_t mix_color(uint32_t a, uint32_t b, float t) {
  const float clamped = std::clamp(t, 0.f, 1.f);
  const auto channel = [&](int shift) {
    const int av = (a >> shift) & 0xff;
    const int bv = (b >> shift) & 0xff;
    return static_cast<uint32_t>(std::lround(float(av) + float(bv - av) * clamped));
  };
  return rgba(
    static_cast<uint8_t>(channel(24)),
    static_cast<uint8_t>(channel(16)),
    static_cast<uint8_t>(channel(8)),
    static_cast<uint8_t>(channel(0))
  );
}

std::optional<glm::vec2> project_to_screen(
  hierro::World& world,
  glm::vec2 point,
  float logical_width,
  float logical_height
) {
  auto* rig = world.try_resource<CameraRig>();
  if (!rig || rig->camera == entt::null) {
    return std::nullopt;
  }
  auto& registry = world.registry();
  if (!registry.valid(rig->camera)) {
    return std::nullopt;
  }
  auto* camera = registry.try_get<hierro::Camera2d>(rig->camera);
  auto* render = world.try_resource<hierro::RenderDevice>();
  if (!camera || !render) {
    return std::nullopt;
  }
  auto extent = render->renderer->get_extent();
  if (extent.width == 0 || extent.height == 0) {
    extent = { 1600, 900 };
  }
  const glm::vec4 clip =
    hierro::view_proj_2d(*camera, extent) * glm::vec4(point.x, point.y, 0.f, 1.f);
  if (clip.w <= 0.0001f) {
    return std::nullopt;
  }
  const glm::vec2 ndc { clip.x / clip.w, clip.y / clip.w };
  if (ndc.x < -1.1f || ndc.x > 1.1f || ndc.y < -1.1f || ndc.y > 1.1f) {
    return std::nullopt;
  }
  return glm::vec2 {
    (ndc.x * 0.5f + 0.5f) * logical_width,
    (ndc.y * 0.5f + 0.5f) * logical_height,
  };
}


uint32_t tag_color(TagKind kind) {
  switch (kind) {
    case TagKind::Enemy:
      return rgba(255, 96, 150, 255);
    case TagKind::Plant:
      return rgba(92, 255, 188, 255);
    case TagKind::Pillar:
      return rgba(255, 212, 112, 255);
  }
  return 0xffffffffu;
}

void draw_tag_labels(hierro::World& world) {
  auto* queue = world.try_resource<hierro::UiDrawQueue>();
  auto* font_resource = world.try_resource<hierro::UiDefaultFont>();
  if (!queue || !font_resource || !font_resource->font.valid()) {
    return;
  }
  auto* render = world.try_resource<hierro::RenderDevice>();
  if (!render) {
    return;
  }
  auto* assignment = world.try_resource<TagAssignment>();
  auto* surface = world.try_resource<std::shared_ptr<hierro::SurfaceProvider>>();
  float content_scale = 1.f;
  if (surface && *surface) {
    content_scale = std::max((*surface)->content_scale(), 0.0001f);
  }
  auto extent = render->renderer->get_extent();
  if (extent.width == 0 || extent.height == 0) {
    extent = { 1280, 720 };
  }
  const float logical_width = float(extent.width) / content_scale;
  const float logical_height = float(extent.height) / content_scale;
  const float scale = std::max(0.78f, std::min(1.35f, logical_height / 810.f));
  const auto& font = font_resource->font;

  hierro::UiBuilder builder(hierro::ui_layer::kFloating);
  HudContext ctx {
    .world = world,
    .builder = builder,
    .font = &font,
    .content_scale = content_scale,
    .scale = scale,
    .width = logical_width,
    .height = logical_height,
  };

  auto& registry = world.registry();
  for (const auto entity : registry.view<const TagEntity, const Position2D>()) {
    const auto& tag = registry.get<TagEntity>(entity);
    if (tag.text.empty()) {
      continue;
    }
    if (auto* enemy = registry.try_get<Enemy>(entity); enemy && enemy->dead) {
      continue;
    }
    const auto& position = registry.get<Position2D>(entity);
    const auto projected = project_to_screen(
      world,
      render_from_logic({ position.x, position.y }),
      logical_width,
      logical_height
    );
    if (!projected) {
      continue;
    }
    const float x = projected->x;
    const float y = projected->y - tag.height * 7.5f * scale;
    const float measured = font.measure_text(tag.text).x;
    const float label_width = std::max(30.f * scale, measured * scale * 0.92f + 16.f * scale);
    const float label_height = 21.f * scale;
    const float label_x = x - label_width * 0.5f;
    const float label_y = y - label_height * 0.5f - 12.f * scale;
    const bool highlighted = assignment && !assignment->buffer.empty()
      && tag.text.starts_with(assignment->buffer);
    const uint32_t color = tag_color(tag.kind);
    const uint32_t border = highlighted ? rgba(255, 224, 138, 255) : color;

    builder.add_shadow(
      rect(ctx, label_x, label_y, label_width, label_height),
      glm::vec4(7.f * content_scale),
      { 0.f, 0.f },
      highlighted ? 9.f * content_scale : 5.f * content_scale,
      highlighted ? rgba(255, 210, 100, 115) : rgba(0, 0, 0, 90)
    );
    builder.add_rounded_rect(
      rect(ctx, label_x, label_y, label_width, label_height),
      glm::vec4(7.f * content_scale),
      highlighted ? 0x241b10ddu : 0x080c12ddu,
      (highlighted ? 2.f : 1.f) * content_scale,
      border
    );
    text(
      ctx,
      label_x + 8.f * scale,
      label_y + 3.f * scale,
      tag.text,
      highlighted ? rgba(255, 232, 160, 255) : color,
      0.9f
    );

    if (auto* enemy = registry.try_get<Enemy>(entity); enemy) {
      const float bar_width = 55.f * scale;
      const float bar_height = 3.5f * scale;
      const float bar_x = x - bar_width * 0.5f;
      const float bar_y = label_y + label_height + 3.f * scale;
      builder.add_rounded_rect(
        rect(ctx, bar_x, bar_y, bar_width, bar_height),
        glm::vec4(2.f * content_scale),
        0x05080dccu
      );
      const float fraction = enemy->max_health > 0.f ? enemy->health / enemy->max_health : 0.f;
      if (fraction > 0.f) {
        builder.add_rounded_rect(
          rect(ctx, bar_x, bar_y, bar_width * fraction, bar_height),
          glm::vec4(2.f * content_scale),
          enemy->kind == EnemyKind::Caster ? rgba(232, 62, 220, 255)
                                            : rgba(255, 83, 62, 255)
        );
      }
      if (enemy->state == EnemyState::Cast && enemy->cast_progress > 0.f) {
        const float cast_width = 72.f * scale;
        const float cast_height = 4.f * scale;
        const float cast_x = x - cast_width * 0.5f;
        const float cast_y = label_y - 12.f * scale;
        builder.add_rounded_rect(
          rect(ctx, cast_x, cast_y, cast_width, cast_height),
          glm::vec4(2.f * content_scale),
          0x080a10ddu
        );
        builder.add_rounded_rect(
          rect(
            ctx,
            cast_x,
            cast_y,
            cast_width * std::clamp(enemy->cast_progress, 0.f, 1.f),
            cast_height
          ),
          glm::vec4(2.f * content_scale),
          rgba(255, 186, 70, 255)
        );
      }
    }
  }
  builder.submit(*queue);
}

void draw_hud(hierro::World& world) {
  auto* queue = world.try_resource<hierro::UiDrawQueue>();
  auto* font_resource = world.try_resource<hierro::UiDefaultFont>();
  auto* render = world.try_resource<hierro::RenderDevice>();
  if (!queue || !font_resource || !font_resource->font.valid() || !render) {
    return;
  }
  auto* surface = world.try_resource<std::shared_ptr<hierro::SurfaceProvider>>();
  float content_scale = 1.f;
  if (surface && *surface) {
    content_scale = std::max((*surface)->content_scale(), 0.0001f);
  }
  auto extent = render->renderer->get_extent();
  if (extent.width == 0 || extent.height == 0) {
    extent = { 1280, 720 };
  }
  const float logical_width = float(extent.width) / content_scale;
  const float logical_height = float(extent.height) / content_scale;
  const float scale = std::max(0.68f, std::min(1.45f, std::min(logical_width / 1440.f, logical_height / 810.f)));
  const float margin = 22.f * scale;

  hierro::UiBuilder builder(hierro::ui_layer::kOverlay);
  HudContext ctx {
    .world = world,
    .builder = builder,
    .font = &font_resource->font,
    .content_scale = content_scale,
    .scale = scale,
    .width = logical_width,
    .height = logical_height,
  };

  const auto player_entity = game::find_player(world);
  auto& registry = world.registry();
  const auto* player = player_entity != entt::null ? registry.try_get<Player>(player_entity) : nullptr;
  const auto* mana = player_entity != entt::null ? registry.try_get<PlayerMana>(player_entity) : nullptr;
  const auto* inventory = player_entity != entt::null ? registry.try_get<Inventory>(player_entity) : nullptr;
  const auto* session = world.try_resource<ChantSession>();
  const auto* wave = world.try_resource<WaveState>();
  const auto* assignment = world.try_resource<TagAssignment>();
  const auto* time = world.try_resource<hierro::Time>();

  if (auto* flash = world.try_resource<ScreenFlash>(); flash && flash->life > 0.f) {
    const float alpha = std::clamp(flash->life / std::max(flash->max_life, 0.001f), 0.f, 1.f);
    builder.add_rect(
      rect(ctx, 0.f, 0.f, logical_width, logical_height),
      rgba(
        static_cast<uint8_t>(std::clamp(flash->color.r, 0.f, 1.f) * 255.f),
        static_cast<uint8_t>(std::clamp(flash->color.g, 0.f, 1.f) * 255.f),
        static_cast<uint8_t>(std::clamp(flash->color.b, 0.f, 1.f) * 255.f),
        static_cast<uint8_t>(std::clamp(flash->color.a * alpha, 0.f, 1.f) * 255.f)
      )
    );
  }
  if (wave && wave->game_over) {
    builder.add_rect(rect(ctx, 0.f, 0.f, logical_width, logical_height), rgba(3, 5, 9, 142));
  }

  // Top-left vitals card.
  const float vitals_width = 330.f * scale;
  const float vitals_height = 132.f * scale;
  glass(ctx, margin, margin, vitals_width, vitals_height, 14.f, 0x09121ed8u);
  text(ctx, margin + 16.f * scale, margin + 10.f * scale, "PHANTASMARIA // SPIRE XII", 0x9ce2ffccu, 0.84f);
  const float hp_fraction = player && player->max_health > 0.f ? player->health / player->max_health : 0.f;
  const float mana_available = mana ? mana->available : 0.f;
  const float mana_fraction = std::clamp(mana_available / 60.f, 0.f, 1.f);
  const float corruption = player ? player->corruption : 0.f;
  const uint32_t mana_color = mix_color(rgba(100, 242, 255, 255), rgba(255, 58, 146, 255), corruption);
  text(
    ctx,
    margin + 16.f * scale,
    margin + 30.f * scale,
    game::format("HP  %3.0f / %3.0f", player ? player->health : 0.f, player ? player->max_health : 0.f),
    0xffd5d9ffu,
    0.8f
  );
  bar(ctx, margin + 16.f * scale, margin + 45.f * scale, vitals_width - 32.f * scale, 9.f * scale, hp_fraction, rgba(255, 70, 91, 255));
  text(
    ctx,
    margin + 16.f * scale,
    margin + 61.f * scale,
    game::format("MANA %4.1f", mana_available),
    mana_color,
    0.8f
  );
  if (player && player->mana_sight > 0.25f) {
    text(ctx, margin + 132.f * scale, margin + 62.f * scale, "ARCANE SIGHT", 0x7ae8ffffu, 0.68f);
  } else if (player && player->warp_cooldown > 0.05f) {
    text(
      ctx,
      margin + 132.f * scale,
      margin + 62.f * scale,
      game::format("WARP CD %.1fs", player->warp_cooldown),
      0xffcf88ffu,
      0.68f
    );
  } else if (mana_available >= 6.f && corruption < 0.28f) {
    text(ctx, margin + 132.f * scale, margin + 62.f * scale, "PURE +22% SPELL", 0x8cf4e0ffu, 0.66f);
  }
  bar(ctx, margin + 16.f * scale, margin + 76.f * scale, vitals_width - 32.f * scale, 9.f * scale, mana_fraction, mana_color);
  text(
    ctx,
    margin + 16.f * scale,
    margin + 92.f * scale,
    game::format("POLLUTION %3.0f%%", corruption * 100.f),
    mix_color(0xb9e8ffffu, rgba(255, 80, 155, 255), corruption),
    0.74f
  );
  if (wave) {
    text(
      ctx,
      margin + 170.f * scale,
      margin + 92.f * scale,
      game::format("WAVE %d  |  %d HOSTILES", wave->wave, wave->alive),
      0xb6c9dcffu,
      0.74f
    );
  }
  if (player && player->low_mana_flash > 0.f) {
    rounded(
      ctx,
      margin + 16.f * scale,
      margin + 108.f * scale,
      vitals_width - 32.f * scale,
      3.f * scale,
      2.f * scale,
      rgba(255, 74, 120, static_cast<uint8_t>(120.f * player->low_mana_flash))
    );
  }

  // World-space tag labels are drawn by the floating-layer builder.

  // Wave / event banner.
  if (wave && (wave->banner_timer > 0.f || wave->game_over)) {
    const float banner_width = 460.f * scale;
    const float banner_height = wave->game_over ? 202.f * scale : 52.f * scale;
    const float banner_x = logical_width * 0.5f - banner_width * 0.5f;
    const float banner_y = margin + 4.f * scale;
    glass(ctx, banner_x, banner_y, banner_width, banner_height, 13.f, 0x0a1320d8u);
    if (wave->game_over) {
      text_centered(ctx, logical_width * 0.5f, banner_y + 28.f * scale, "YOU DIED", rgba(255, 96, 116, 255), 2.2f);
      text_centered(
        ctx,
        logical_width * 0.5f,
        banner_y + 92.f * scale,
        "THE WEAVE UNRAVELS",
        0xc5d7e8ffu,
        0.95f
      );
      text_centered(
        ctx,
        logical_width * 0.5f,
        banner_y + 128.f * scale,
        game::format("WAVE %d  |  PRESS R TO REWEAVE", wave->wave),
        0xffe09affu,
        1.05f
      );
      text_centered(
        ctx,
        logical_width * 0.5f,
        banner_y + 164.f * scale,
        wave->sub_banner,
        0x7f93aaffu,
        0.78f
      );
    } else {
      text_centered(
        ctx,
        logical_width * 0.5f,
        banner_y + 14.f * scale,
        wave->banner,
        0xffe2a1ffu,
        1.1f
      );
      text_centered(
        ctx,
        logical_width * 0.5f,
        banner_y + 34.f * scale,
        wave->sub_banner,
        0x91aac2ffu,
        0.7f
      );
    }
  }

  // Weapon slots.
  if (inventory) {
    const float slot_width = 176.f * scale;
    const float slot_height = 68.f * scale;
    const float gap = 12.f * scale;
    const float total = slot_width * 3.f + gap * 2.f;
    const float base_x = logical_width * 0.5f - total * 0.5f;
    const float base_y = logical_height - margin - slot_height;
    for (int i = 0; i < 3; ++i) {
      const auto& weapon = inventory->slots[static_cast<std::size_t>(i)];
      const bool active = inventory->active == i;
      const float x = base_x + float(i) * (slot_width + gap);
      const uint32_t element = rgba(
        static_cast<uint8_t>(game::element_color(weapon.element).r * 255.f),
        static_cast<uint8_t>(game::element_color(weapon.element).g * 255.f),
        static_cast<uint8_t>(game::element_color(weapon.element).b * 255.f),
        255
      );
      if (active) {
        builder.add_shadow(
          rect(ctx, x, base_y, slot_width, slot_height),
          glm::vec4(10.f * content_scale),
          { 0.f, 0.f },
          10.f * content_scale,
          rgba(255, 202, 88, 90)
        );
      }
      rounded(
        ctx,
        x,
        base_y,
        slot_width,
        slot_height,
        11.f * scale,
        active ? 0x18150eddu : 0x0a0f16ccu,
        active ? rgba(255, 202, 88, 220) : 0xffffff22u,
        active ? 1.6f : 1.f
      );
      text(
        ctx,
        x + 12.f * scale,
        base_y + 9.f * scale,
        game::format("%d  %s", i + 1, game::weapon_name(weapon.kind)),
        active ? 0xffe4a8ffu : element,
        0.86f
      );
      text(
        ctx,
        x + 12.f * scale,
        base_y + 27.f * scale,
        weapon.broken ? "SHATTERED" : game::element_name(weapon.element),
        weapon.broken ? rgba(255, 82, 116, 255) : 0x8ba2b8ffu,
        0.66f
      );
      const float durability = weapon.max_durability > 0.f
        ? weapon.durability / weapon.max_durability
        : 0.f;
      bar(
        ctx,
        x + 12.f * scale,
        base_y + 51.f * scale,
        slot_width - 24.f * scale,
        6.f * scale,
        durability,
        weapon.broken ? rgba(255, 66, 104, 255) : element
      );
      if (weapon.broken && weapon.repair_timer > 0.f) {
        text(
          ctx,
          x + slot_width - 42.f * scale,
          base_y + 28.f * scale,
          game::format("%.0fs", weapon.repair_timer),
          0xff8aa5ffu,
          0.62f
        );
      }
    }
  }

  // Chant strip.
  if (session && session->active) {
    const float chant_width = std::min(logical_width - margin * 2.f, 1010.f * scale);
    const float chant_height = 116.f * scale;
    const float chant_x = logical_width * 0.5f - chant_width * 0.5f;
    const float chant_y = logical_height - margin - 68.f * scale - 16.f * scale - chant_height;
    glass(ctx, chant_x, chant_y, chant_width, chant_height, 14.f, 0x0d1020dd);
    const uint32_t tier_color = session->tier >= 3 ? rgba(255, 148, 84, 255)
      : (session->tier == 2 ? rgba(143, 224, 255, 255)
                            : (session->tier == 1 ? rgba(190, 168, 255, 255) : rgba(124, 228, 255, 255)));
    const std::string chant_header = session->tier == 0
      ? game::format("ARCANE SIGHT  |  MANA %.0f  |  COST T1:6  T2:14  T3:24", mana_available)
      : game::format(
          "CHANT TIER %d  |  COST %d MANA (HAVE %.0f)  |  x%s",
          session->tier,
          session->tier == 1 ? 6 : (session->tier == 2 ? 14 : 24),
          mana_available,
          session->tier == 1 ? "1.0" : (session->tier == 2 ? "2.15" : "3.85")
        );
    text(
      ctx,
      chant_x + 18.f * scale,
      chant_y + 10.f * scale,
      chant_header,
      tier_color,
      0.8f
    );
    text(
      ctx,
      chant_x + chant_width - 270.f * scale,
      chant_y + 10.f * scale,
      session->status,
      session->error_flash > 0.f ? rgba(255, 96, 120, 255) : 0x7f97acffu,
      0.64f
    );

    const float word_scale = std::max(0.8f, 1.f) * 1.28f;
    const float word_font = text_scale(ctx, word_scale);
    float cursor_x = chant_x + 18.f * scale;
    const float word_y = chant_y + 38.f * scale;
    for (std::size_t segment = 0; segment < session->words.size(); ++segment) {
      const auto& word = session->words[segment];
      const bool current = int(segment) == session->segment_index;
      const bool complete = int(segment) < session->segment_index;
      const float bracket_width = measure(ctx, "[", word_scale).x / content_scale;
      text(ctx, cursor_x, word_y, "[", complete ? 0xffd27cffu : 0x6f8095ffu, word_scale);
      cursor_x += bracket_width;
      for (std::size_t index = 0; index < word.size(); ++index) {
        const char value[2] = { word[index], '\0' };
        uint32_t color = 0x586a7dffu;
        if (complete || (current && index < session->char_index)) {
          color = 0xffe3a0ffu;
        } else if (current) {
          color = 0xc8d8e6ffu;
        }
        const uint32_t glow = (current && index == session->char_index) ? 0xffb552ffu : color;
        text(ctx, cursor_x, word_y, value, glow, word_scale);
        const auto advance = ctx.font->measure_text(value).x * word_font / content_scale;
        cursor_x += advance;
      }
      text(ctx, cursor_x, word_y, "]", complete ? 0xffd27cffu : 0x6f8095ffu, word_scale);
      cursor_x += bracket_width;
      if (current && session->char_index < word.size()) {
        const float underline = 2.f * scale;
        rounded(
          ctx,
          cursor_x - 10.f * scale,
          word_y + 24.f * scale,
          10.f * scale,
          underline,
          1.f,
          rgba(255, 185, 82, 190)
        );
      }
      if (segment + 1 < session->words.size()) {
        text(ctx, cursor_x + 8.f * scale, word_y, "|", 0x53697effu, word_scale);
        cursor_x += 30.f * scale;
      }
    }

    if (session->branches_visible) {
      const float branch_x = chant_x + chant_width - 238.f * scale;
      const float branch_y = chant_y + 38.f * scale;
      text(ctx, branch_x, branch_y - 18.f * scale, "BRANCH", 0x8fa8bfffu, 0.62f);
      for (int i = 0; i < 2; ++i) {
        const bool selected = session->branch_active == i;
        const float y = branch_y + float(i) * 27.f * scale;
        rounded(
          ctx,
          branch_x,
          y,
          205.f * scale,
          22.f * scale,
          7.f * scale,
          selected ? 0x2b2110ddu : 0x0b1119bbu,
          selected ? rgba(255, 210, 108, 220) : 0xffffff1c
        );
        text(
          ctx,
          branch_x + 10.f * scale,
          y + 3.f * scale,
          game::format("%d  %s", i + 1, session->branches[static_cast<std::size_t>(i)].c_str()),
          selected ? 0xffe3a2ffu : 0x93a7b9ffu,
          0.72f
        );
      }
    }

    const float hint_y = chant_y + chant_height - 22.f * scale;
    text(
      ctx,
      chant_x + 18.f * scale,
      hint_y,
      session->held_by_space
        ? "RELEASE SPACE TO CAST (OR EXIT AT TIER 0)  |  TYPE TRUE WORDS  |  1/2 BRANCH  |  ESC ABORT"
        : "SPACE / ENTER  CAST  |  ESC / ARROWS  ABORT  |  TYPE TRUE WORDS  |  1/2 BRANCH",
      0x7d93a8ffu,
      0.62f
    );
    if (session->error_flash > 0.f) {
      rounded(
        ctx,
        chant_x + 14.f * scale,
        chant_y + 2.f * scale,
        chant_width - 28.f * scale,
        2.f * scale,
        1.f,
        rgba(255, 72, 104, 190)
      );
    }
  }

  // Tag warp buffer.
  if (assignment && !assignment->buffer.empty() && !(session && session->active)) {
    const std::string buffer = game::format("WARP  >  %s", assignment->buffer.c_str());
    const float width = measure(ctx, buffer, 1.f).x / content_scale + 34.f * scale;
    const float x = logical_width * 0.5f - width * 0.5f;
    const float y = logical_height - margin - 68.f * scale - 38.f * scale;
    glass(ctx, x, y, width, 28.f * scale, 9.f, 0x17110add);
    text_centered(ctx, logical_width * 0.5f, y + 5.f * scale, buffer, 0xffe3a1ffu, 0.86f);
  }

  // Compact control legend (sized to never overlap the bottom-center weapon slots).
  const float legend_x = margin;
  const float legend_y = logical_height - margin - 42.f * scale;
  rounded(
    ctx,
    legend_x - 8.f * scale,
    legend_y - 6.f * scale,
    392.f * scale,
    36.f * scale,
    8.f * scale,
    0x070b12b8u,
    0xffffff16u,
    1.f
  );
  text(
    ctx,
    legend_x,
    legend_y,
    "A/D MOVE | W JUMP | TAP SPACE BLADE | SHIFT PARRY",
    0xa9bed0ffu,
    0.56f
  );
  text(
    ctx,
    legend_x,
    legend_y + 15.f * scale,
    "HOLD SPACE MANA+CHANT | FGHJKL WARP(MANA) | 1-3",
    0xa9bed0ffu,
    0.56f
  );

  // Top-right status glyphs on a dark plaque so the backdrop cannot wash them out.
  const float status_width = 246.f * scale;
  const float status_x = logical_width - margin - status_width;
  rounded(
    ctx,
    status_x - 10.f * scale,
    margin - 4.f * scale,
    status_width,
    38.f * scale,
    8.f * scale,
    0x08111dccu,
    0x88c8ff28u,
    1.f
  );
  text(
    ctx,
    status_x,
    margin + 2.f * scale,
    "DEMON LORD'S TOWER // FLOOR XII",
    0x9fd8f0ffu,
    0.58f
  );
  if (time) {
    text(
      ctx,
      status_x,
      margin + 17.f * scale,
      game::format("T+%05.1fs   //   IRIDESCENCE", float(time->elapsed_seconds)),
      0x79b9c8ffu,
      0.55f
    );
  }

  builder.submit(*queue);
}

} // namespace

std::string_view HudPlugin::name() const {
  return "phantasmaria_hud";
}

hierro::Status HudPlugin::build(hierro::App& app) {
  app.add_system(hierro::Stage::PostUpdate, [](hierro::World& world) {
    draw_tag_labels(world);
    draw_hud(world);
  });
  return hierro::Ok();
}

} // namespace phantasmaria
