#pragma once

#include <hierro/core/status.hpp>
#include <hierro/render/resource_manager.hpp>
#include <hierro/render/texture.hpp>

namespace phantasmaria {

struct ArenaTextures {
  hierro::TextureHandle platform_slab {};
  hierro::TextureHandle ground_slab {};
  hierro::TextureHandle wall_column {};
  hierro::TextureHandle bg_pillar {};
  hierro::TextureHandle anchor_cyan {};
  hierro::TextureHandle anchor_violet {};
  hierro::TextureHandle player {};
  hierro::TextureHandle striker {};
  hierro::TextureHandle caster {};
};

hierro::Status create_arena_textures(
  hierro::ResourceManager& resources,
  ArenaTextures& textures
);

} // namespace phantasmaria
