#pragma once

#include <hierro/core/status.hpp>
#include <hierro/render/resource_manager.hpp>
#include <hierro/render/texture.hpp>

#include "phantasmaria/arena/pixel_draw.hpp"

namespace phantasmaria {

// All runtime art is generated here. Every sprite uses nearest filtering so
// the result stays crisp at any window size; the radial glow uses linear
// filtering to blend seamlessly into a liquid mana cloud.
struct PixelArt {
  hierro::TextureHandle player {};
  hierro::TextureHandle striker {};
  hierro::TextureHandle caster {};
  hierro::TextureHandle anchor {};
  hierro::TextureHandle spell_fire {};
  hierro::TextureHandle spell_volt {};
  hierro::TextureHandle spell_verdant {};
  hierro::TextureHandle spell_void {};
  hierro::TextureHandle glow {};
  hierro::TextureHandle spark {};

  // CPU copies are stamped into the dynamic arena canvas so actors remain
  // crisp Noita pixels even while the Sprite2d layers stay bindless.
  PixelBuffer player_pixels;
  PixelBuffer striker_pixels;
  PixelBuffer caster_pixels;
  PixelBuffer anchor_pixels;
  PixelBuffer spell_fire_pixels;
  PixelBuffer spell_volt_pixels;
  PixelBuffer spell_verdant_pixels;
  PixelBuffer spell_void_pixels;
  PixelBuffer glow_pixels;
};

hierro::StatusOr<PixelArt> create_pixel_art(hierro::ResourceManager& resources);

} // namespace phantasmaria
