#include "phantasmaria/arena/pixel_art.hpp"

#include "phantasmaria/arena/pixel_draw.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <vector>

namespace phantasmaria {
namespace {

hierro::StatusOr<hierro::TextureHandle> upload(
  hierro::ResourceManager& resources,
  std::string_view name,
  const PixelBuffer& buffer,
  hierro::TextureFilter filter = hierro::TextureFilter::eNearest
) {
  return resources.create_texture(
    name,
    hierro::TextureDesc {
      .width = static_cast<uint32_t>(buffer.width()),
      .height = static_cast<uint32_t>(buffer.height()),
      .format = hierro::Format::eR8G8B8A8Srgb,
      .data = buffer.data(),
      .filter = filter,
    },
    false
  );
}

glm::vec4 color(float r, float g, float b, float a = 1.f) {
  return { r, g, b, a };
}

void make_player(PixelBuffer& buffer) {
  const glm::vec4 outline = color(0.015f, 0.01f, 0.055f);
  const glm::vec4 deep = color(0.06f, 0.12f, 0.34f);
  const glm::vec4 cloak = color(0.08f, 0.46f, 0.82f);
  const glm::vec4 cyan = color(0.0f, 0.95f, 1.0f);
  const glm::vec4 ivory = color(1.0f, 0.94f, 0.77f);
  const glm::vec4 gold = color(1.0f, 0.72f, 0.22f);
  const glm::vec4 rose = color(1.0f, 0.18f, 0.62f);

  // Staff behind the silhouette.
  buffer.thick_line(19, 4, 19, 23, 1, outline);
  buffer.line(19, 4, 19, 22, gold);
  buffer.disc(19, 3, 2, outline);
  buffer.disc(19, 3, 1, cyan);
  buffer.set(18, 2, ivory);

  // Hat and cloak silhouettes.
  buffer.fill_triangle({ 12.f, 8.f }, { 5.f, 22.f }, { 19.f, 22.f }, outline);
  buffer.fill_triangle({ 12.f, 10.f }, { 7.f, 21.f }, { 18.f, 21.f }, deep);
  buffer.fill_triangle({ 12.f, 10.f }, { 11.f, 21.f }, { 18.f, 21.f }, cloak);
  buffer.fill_triangle({ 7.f, 9.f }, { 18.f, 9.f }, { 14.f, 1.f }, outline);
  buffer.fill_triangle({ 8.2f, 8.2f }, { 16.6f, 8.2f }, { 13.5f, 2.5f }, deep);
  buffer.fill_triangle({ 10.2f, 7.8f }, { 16.f, 7.8f }, { 13.5f, 3.f }, cloak);
  buffer.line(7, 9, 18, 9, gold);
  buffer.set(14, 5, cyan);
  buffer.set(15, 5, ivory);
  buffer.set(13, 5, rose);

  // Face and chest core.
  buffer.disc(12, 9, 4, outline);
  buffer.disc(12, 9, 3, ivory);
  buffer.set(11, 9, cyan);
  buffer.set(13, 9, cyan);
  buffer.set(12, 10, deep);
  buffer.disc(12, 15, 2, outline);
  buffer.set(12, 15, ivory);
  buffer.set(11, 15, cyan);
  buffer.set(13, 15, cyan);
  buffer.line(9, 18, 15, 18, gold);
  buffer.set(8, 21, rose);
  buffer.set(9, 20, rose);
  buffer.set(17, 20, cyan);
  buffer.set(16, 21, ivory);
  buffer.set(5, 20, cloak);
  buffer.set(6, 19, cyan);
}

void make_striker(PixelBuffer& buffer) {
  const glm::vec4 outline = color(0.025f, 0.005f, 0.01f);
  const glm::vec4 black = color(0.08f, 0.015f, 0.02f);
  const glm::vec4 crimson = color(0.72f, 0.035f, 0.045f);
  const glm::vec4 ember = color(1.0f, 0.22f, 0.04f);
  const glm::vec4 gold = color(1.0f, 0.66f, 0.12f);
  const glm::vec4 ivory = color(1.0f, 0.82f, 0.64f);

  // Horned helm.
  buffer.disc(12, 8, 6, outline);
  buffer.disc(12, 8, 5, black);
  buffer.fill_triangle({ 6.f, 5.f }, { 4.f, 0.f }, { 10.f, 4.f }, gold);
  buffer.fill_triangle({ 18.f, 5.f }, { 20.f, 0.f }, { 14.f, 4.f }, gold);
  buffer.fill_triangle({ 7.f, 5.f }, { 5.5f, 1.5f }, { 10.f, 4.5f }, crimson);
  buffer.fill_triangle({ 17.f, 5.f }, { 18.5f, 1.5f }, { 14.f, 4.5f }, crimson);
  buffer.line(8, 8, 11, 8, ember);
  buffer.line(13, 8, 16, 8, ember);
  buffer.set(9, 9, ivory);
  buffer.set(15, 9, ivory);
  buffer.line(11, 11, 13, 11, gold);

  // Cuirass and cloak.
  buffer.fill_triangle({ 12.f, 10.f }, { 3.f, 23.f }, { 21.f, 23.f }, outline);
  buffer.fill_triangle({ 12.f, 12.f }, { 5.f, 22.f }, { 19.f, 22.f }, black);
  buffer.fill_triangle({ 12.f, 12.f }, { 7.f, 22.f }, { 17.f, 22.f }, crimson);
  buffer.line(8, 16, 16, 16, gold);
  buffer.line(9, 18, 15, 18, gold);
  buffer.line(12, 12, 12, 22, gold);
  buffer.set(7, 20, ember);
  buffer.set(17, 20, ember);
  buffer.set(5, 22, crimson);
  buffer.set(19, 22, crimson);
  // Sword.
  buffer.thick_line(3, 20, 0, 14, 1, outline);
  buffer.line(3, 20, 1, 15, ivory);
  buffer.line(2, 20, 4, 18, gold);
}

void make_caster(PixelBuffer& buffer) {
  const glm::vec4 outline = color(0.025f, 0.005f, 0.055f);
  const glm::vec4 deep = color(0.16f, 0.025f, 0.28f);
  const glm::vec4 violet = color(0.44f, 0.06f, 0.72f);
  const glm::vec4 magenta = color(1.0f, 0.12f, 0.72f);
  const glm::vec4 cyan = color(0.0f, 0.9f, 1.0f);
  const glm::vec4 ivory = color(1.0f, 0.9f, 0.76f);

  // Floating robe.
  buffer.fill_triangle({ 12.f, 7.f }, { 3.f, 23.f }, { 21.f, 23.f }, outline);
  buffer.fill_triangle({ 12.f, 9.f }, { 5.f, 22.f }, { 19.f, 22.f }, deep);
  buffer.fill_triangle({ 12.f, 9.f }, { 8.f, 22.f }, { 17.f, 22.f }, violet);
  buffer.disc(12, 8, 5, outline);
  buffer.disc(12, 8, 4, deep);
  buffer.disc(12, 8, 3, ivory);
  buffer.set(10, 8, magenta);
  buffer.set(14, 8, magenta);
  buffer.set(12, 9, deep);
  buffer.set(12, 11, cyan);
  buffer.set(12, 12, magenta);
  buffer.line(9, 15, 15, 15, magenta);
  buffer.line(7, 20, 17, 20, cyan);
  // Orbiting motes.
  buffer.set(4, 9, cyan);
  buffer.set(20, 12, magenta);
  buffer.set(18, 4, cyan);
  buffer.set(6, 4, ivory);
  buffer.set(3, 23, magenta);
  buffer.set(20, 23, magenta);
  buffer.set(12, 24, violet);
}

void make_anchor(PixelBuffer& buffer) {
  const glm::vec4 outline = color(0.045f, 0.02f, 0.075f);
  const glm::vec4 ivory = color(0.95f, 0.88f, 0.72f);
  const glm::vec4 pale = color(1.0f, 0.98f, 0.88f);
  const glm::vec4 gold = color(1.0f, 0.72f, 0.22f);
  const glm::vec4 rose = color(1.0f, 0.18f, 0.64f);
  const glm::vec4 violet = color(0.42f, 0.08f, 0.68f);

  // Base.
  buffer.fill_rect(4, 27, 16, 3, outline);
  buffer.fill_rect(5, 26, 14, 3, ivory);
  buffer.fill_rect(7, 26, 10, 1, pale);
  buffer.line(5, 26, 18, 26, gold);
  buffer.set(6, 26, rose);
  // Stem and shoulders.
  buffer.fill_rect(9, 14, 6, 12, outline);
  buffer.fill_rect(10, 14, 4, 12, ivory);
  buffer.fill_rect(11, 14, 2, 10, pale);
  buffer.line(7, 22, 17, 22, gold);
  buffer.fill_triangle({ 7.f, 17.f }, { 5.f, 22.f }, { 9.f, 21.f }, outline);
  buffer.fill_triangle({ 17.f, 17.f }, { 15.f, 21.f }, { 19.f, 22.f }, outline);
  buffer.fill_triangle({ 7.5f, 17.5f }, { 6.f, 21.f }, { 9.f, 20.5f }, ivory);
  buffer.fill_triangle({ 16.5f, 17.5f }, { 15.f, 20.5f }, { 18.f, 21.f }, ivory);
  // Crown / head.
  buffer.disc(12, 11, 6, outline);
  buffer.disc(12, 11, 5, ivory);
  buffer.disc(12, 10, 3, pale);
  buffer.set(10, 10, violet);
  buffer.set(14, 10, violet);
  buffer.set(12, 9, rose);
  buffer.line(8, 13, 16, 13, gold);
  buffer.set(12, 5, rose);
  buffer.set(12, 4, pale);
  buffer.set(12, 6, gold);
}

void make_spell(PixelBuffer& buffer, glm::vec4 outer, glm::vec4 inner, glm::vec4 core) {
  const glm::vec4 outline = color(0.02f, 0.005f, 0.03f, 0.95f);
  buffer.disc(8, 8, 7, outline);
  buffer.disc(8, 8, 6, { outer.r, outer.g, outer.b, 0.75f });
  buffer.disc(8, 8, 4, { inner.r, inner.g, inner.b, 0.9f });
  buffer.disc(8, 8, 2, { core.r, core.g, core.b, 1.f });
  buffer.set(8, 1, { core.r, core.g, core.b, 0.9f });
  buffer.set(8, 15, { core.r, core.g, core.b, 0.9f });
  buffer.set(1, 8, { core.r, core.g, core.b, 0.9f });
  buffer.set(15, 8, { core.r, core.g, core.b, 0.9f });
}

void make_glow(PixelBuffer& buffer) {
  buffer = PixelBuffer(64, 64);
  for (int y = 0; y < 64; ++y) {
    for (int x = 0; x < 64; ++x) {
      const glm::vec2 centered {
        (float(x) + 0.5f) / 64.f * 2.f - 1.f,
        (float(y) + 0.5f) / 64.f * 2.f - 1.f,
      };
      const float radius = std::sqrt(centered.x * centered.x + centered.y * centered.y);
      const float core = std::max(0.f, 1.f - radius);
      const float alpha = std::pow(core, 2.15f);
      const float highlight = std::pow(core, 5.f);
      buffer.set(
        x,
        y,
        glm::vec4(1.f, 1.f, 1.f, std::clamp(alpha * 0.9f + highlight * 0.1f, 0.f, 1.f))
      );
    }
  }
}

void make_spark(PixelBuffer& buffer) {
  const glm::vec4 white = color(1.f, 1.f, 1.f);
  buffer.line(4, 0, 4, 8, { white.r, white.g, white.b, 0.8f });
  buffer.line(0, 4, 8, 4, { white.r, white.g, white.b, 0.8f });
  buffer.set(4, 4, white);
  buffer.set(3, 3, { 1.f, 0.95f, 0.8f, 0.6f });
  buffer.set(5, 5, { 1.f, 0.95f, 0.8f, 0.6f });
}

} // namespace

hierro::StatusOr<PixelArt>
create_pixel_art(hierro::ResourceManager& resources) {
  PixelArt art;

  PixelBuffer player(24, 24);
  player.clear();
  make_player(player);
  ASSIGN_OR_RETURN(art.player, upload(resources, "phantasmaria.pixel.player", player));

  PixelBuffer striker(24, 24);
  striker.clear();
  make_striker(striker);
  ASSIGN_OR_RETURN(art.striker, upload(resources, "phantasmaria.pixel.striker", striker));

  PixelBuffer caster(24, 24);
  caster.clear();
  make_caster(caster);
  ASSIGN_OR_RETURN(art.caster, upload(resources, "phantasmaria.pixel.caster", caster));

  PixelBuffer anchor(24, 32);
  anchor.clear();
  make_anchor(anchor);
  ASSIGN_OR_RETURN(art.anchor, upload(resources, "phantasmaria.pixel.anchor", anchor));

  PixelBuffer fire(16, 16);
  fire.clear();
  make_spell(fire, color(1.f, 0.16f, 0.02f), color(1.f, 0.55f, 0.06f), color(1.f, 1.f, 0.85f));
  ASSIGN_OR_RETURN(art.spell_fire, upload(resources, "phantasmaria.pixel.spell.fire", fire));

  PixelBuffer volt(16, 16);
  volt.clear();
  make_spell(volt, color(0.0f, 0.42f, 1.f), color(0.15f, 0.9f, 1.f), color(0.9f, 1.f, 1.f));
  ASSIGN_OR_RETURN(art.spell_volt, upload(resources, "phantasmaria.pixel.spell.volt", volt));

  PixelBuffer verdant(16, 16);
  verdant.clear();
  make_spell(verdant, color(0.0f, 0.52f, 0.18f), color(0.25f, 1.f, 0.5f), color(0.9f, 1.f, 0.82f));
  ASSIGN_OR_RETURN(
    art.spell_verdant,
    upload(resources, "phantasmaria.pixel.spell.verdant", verdant)
  );

  PixelBuffer void_spell(16, 16);
  void_spell.clear();
  make_spell(void_spell, color(0.35f, 0.03f, 0.62f), color(0.9f, 0.1f, 1.f), color(1.f, 0.82f, 1.f));
  ASSIGN_OR_RETURN(art.spell_void, upload(resources, "phantasmaria.pixel.spell.void", void_spell));

  PixelBuffer glow(64, 64);
  make_glow(glow);
  ASSIGN_OR_RETURN(
    art.glow,
    upload(resources, "phantasmaria.pixel.glow", glow, hierro::TextureFilter::eLinear)
  );

  PixelBuffer spark(8, 8);
  spark.clear();
  make_spark(spark);
  ASSIGN_OR_RETURN(art.spark, upload(resources, "phantasmaria.pixel.spark", spark));

  art.player_pixels = std::move(player);
  art.striker_pixels = std::move(striker);
  art.caster_pixels = std::move(caster);
  art.anchor_pixels = std::move(anchor);
  art.spell_fire_pixels = std::move(fire);
  art.spell_volt_pixels = std::move(volt);
  art.spell_verdant_pixels = std::move(verdant);
  art.spell_void_pixels = std::move(void_spell);
  art.glow_pixels = std::move(glow);
  return art;
}

} // namespace phantasmaria
