#pragma once

#include <hierro/core/status.hpp>
#include <hierro/render/resource_manager.hpp>
#include <hierro/render/texture.hpp>

namespace phantasmaria {

struct TempleTextures {
  hierro::TextureHandle albedo {};
  hierro::TextureHandle normal {};
  hierro::TextureHandle metallic_roughness {};
};

// Generates the three 512x512 wet-basalt PBR maps used by the temple floor,
// pillars and ruin masonry.
hierro::StatusOr<TempleTextures>
create_temple_textures(hierro::ResourceManager& resources);

} // namespace phantasmaria
