#include "phantasmaria/arena/procedural_textures.hpp"

#include <hierro/core/procedural.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace phantasmaria {
namespace {

constexpr uint32_t kTextureSize = 512;
constexpr uint32_t kTextureBytes = kTextureSize * kTextureSize * 4;

float clamp01(float value) {
  return std::clamp(value, 0.f, 1.f);
}

float smoothstep01(float edge0, float edge1, float value) {
  const float t = clamp01((value - edge0) / std::max(edge1 - edge0, 1e-5f));
  return t * t * (3.f - 2.f * t);
}

uint8_t byte_from_unit(float value) {
  return static_cast<uint8_t>(std::lround(clamp01(value) * 255.f));
}

uint8_t byte_from_signed(float value) {
  return byte_from_unit(value * 0.5f + 0.5f);
}

float linear_to_srgb(float value) {
  const float linear = clamp01(value);
  return linear <= 0.0031308f
    ? linear * 12.92f
    : 1.055f * std::pow(linear, 1.f / 2.4f) - 0.055f;
}

uint32_t hash_u32(uint32_t value) {
  value ^= value >> 16u;
  value *= 0x7feb352du;
  value ^= value >> 15u;
  value *= 0x846ca68bu;
  value ^= value >> 16u;
  return value;
}

float hash01(uint32_t x, uint32_t y, uint32_t seed) {
  return float(hash_u32(x * 0x8da6b343u ^ y * 0xd8163841u ^ seed) & 0x00ffffffu)
    / float(0x00ffffffu);
}

struct BrickSample {
  float local_x = 0.f;
  float local_y = 0.f;
  float edge = 0.f; // 0 at mortar seam, 1 inside the brick.
  float mortar = 0.f;
  float variation = 0.f;
  glm::vec2 cell { 0.f };
};

BrickSample sample_brick(glm::vec2 uv) {
  constexpr float bricks_x = 4.f;
  constexpr float bricks_y = 6.f;
  const float row_f = uv.y * bricks_y;
  const float row = std::floor(row_f);
  const float offset = std::fmod(row, 2.f) * 0.5f;
  const float col_f = uv.x * bricks_x + offset;
  const float col = std::floor(col_f);
  BrickSample result;
  result.local_x = col_f - col;
  result.local_y = row_f - row;
  const float seam_x = std::min(result.local_x, 1.f - result.local_x);
  const float seam_y = std::min(result.local_y, 1.f - result.local_y);
  result.edge = std::min(seam_x, seam_y);
  result.mortar = 1.f - smoothstep01(0.015f, 0.07f, result.edge);
  result.variation = hash01(static_cast<uint32_t>(col) & 0xffffu, static_cast<uint32_t>(row) & 0xffffu, 0x91f2a3u);
  result.cell = { col, row };
  return result;
}

struct SurfaceSample {
  float height = 0.f;
  float wetness = 0.f;
  float moss = 0.f;
  float grain = 0.f;
  BrickSample brick;
};

SurfaceSample sample_surface(glm::vec2 uv) {
  SurfaceSample sample;
  sample.brick = sample_brick(uv);
  const float broad = hierro::noise::fbm2d(uv * 3.1f + glm::vec2(4.2f, 1.7f), 4, 2.f, 0.5f, 0x31a4u);
  const float fine = hierro::noise::perlin2d(uv * 34.f + glm::vec2(2.3f, 7.1f), 0x77b5u);
  const float micro = hierro::noise::value2d(uv * 118.f, 0x4a1fu);
  sample.grain = broad * 0.55f + fine * 0.28f + (micro - 0.5f) * 0.17f;
  const float wet_basin = hierro::noise::fbm2d(uv * 2.1f + glm::vec2(8.f, 2.f), 3, 2.f, 0.55f, 0xab12u);
  const float wet_shape = clamp01(0.5f + wet_basin * 1.35f);
  sample.wetness = smoothstep01(0.62f, 0.82f, wet_shape + sample.brick.mortar * 0.06f);
  sample.moss = smoothstep01(0.62f, 0.8f, broad + 0.25f)
    * smoothstep01(0.2f, 0.45f, sample.brick.edge)
    * (0.35f + 0.65f * sample.brick.variation);
  sample.height = 0.58f
    + sample.grain * 0.16f
    + sample.brick.variation * 0.035f
    - sample.brick.mortar * 0.16f
    - sample.wetness * 0.035f;
  return sample;
}

void generate_albedo(std::vector<uint8_t>& pixels) {
  pixels.resize(kTextureBytes);
  constexpr glm::vec3 dark { 0.027f, 0.032f, 0.042f };
  constexpr glm::vec3 light { 0.052f, 0.061f, 0.073f };
  constexpr glm::vec3 mortar { 0.014f, 0.017f, 0.022f };
  constexpr glm::vec3 moss { 0.018f, 0.05f, 0.031f };
  for (uint32_t y = 0; y < kTextureSize; ++y) {
    for (uint32_t x = 0; x < kTextureSize; ++x) {
      const glm::vec2 uv {
        (float(x) + 0.5f) / float(kTextureSize),
        (float(y) + 0.5f) / float(kTextureSize),
      };
      const SurfaceSample sample = sample_surface(uv);
      const float brick_value = sample.brick.variation;
      glm::vec3 color = glm::mix(dark, light, 0.18f + brick_value * 0.55f);
      color += sample.grain * 0.018f;
      color = glm::mix(color, mortar, sample.brick.mortar * 0.64f);
      color = glm::mix(color, moss, sample.moss * 0.42f);
      color *= 1.f - sample.wetness * 0.26f;
      color += glm::vec3(0.003f, 0.008f, 0.013f) * sample.wetness;
      const std::size_t index = (std::size_t(y) * kTextureSize + x) * 4;
      pixels[index + 0] = byte_from_unit(linear_to_srgb(color.r));
      pixels[index + 1] = byte_from_unit(linear_to_srgb(color.g));
      pixels[index + 2] = byte_from_unit(linear_to_srgb(color.b));
      pixels[index + 3] = 255;
    }
  }
}

void generate_normal(std::vector<uint8_t>& pixels, const std::vector<float>& heights) {
  pixels.resize(kTextureBytes);
  constexpr float strength = 5.0f;
  const auto height_at = [&](int32_t x, int32_t y) {
    const int32_t wrapped_x = (x + int32_t(kTextureSize)) % int32_t(kTextureSize);
    const int32_t wrapped_y = (y + int32_t(kTextureSize)) % int32_t(kTextureSize);
    return heights[std::size_t(wrapped_y) * kTextureSize + std::size_t(wrapped_x)];
  };
  for (uint32_t y = 0; y < kTextureSize; ++y) {
    for (uint32_t x = 0; x < kTextureSize; ++x) {
      const float dx = (height_at(int32_t(x) + 1, int32_t(y)) - height_at(int32_t(x) - 1, int32_t(y)))
        * strength;
      const float dy = (height_at(int32_t(x), int32_t(y) + 1) - height_at(int32_t(x), int32_t(y) - 1))
        * strength;
      const glm::vec3 normal = glm::normalize(glm::vec3(-dx, dy, 1.f));
      const std::size_t index = (std::size_t(y) * kTextureSize + x) * 4;
      pixels[index + 0] = byte_from_signed(normal.x);
      pixels[index + 1] = byte_from_signed(normal.y);
      pixels[index + 2] = byte_from_signed(normal.z);
      pixels[index + 3] = 255;
    }
  }
}

void generate_metallic_roughness(std::vector<uint8_t>& pixels) {
  pixels.resize(kTextureBytes);
  for (uint32_t y = 0; y < kTextureSize; ++y) {
    for (uint32_t x = 0; x < kTextureSize; ++x) {
      const glm::vec2 uv {
        (float(x) + 0.5f) / float(kTextureSize),
        (float(y) + 0.5f) / float(kTextureSize),
      };
      const SurfaceSample sample = sample_surface(uv);
      const float dry = 0.58f + sample.grain * 0.13f + sample.brick.variation * 0.07f;
      const float rough = glm::mix(
        std::clamp(dry, 0.58f, 0.78f),
        0.08f + sample.wetness * 0.10f,
        sample.wetness
      );
      const float metallic = 0.035f + sample.wetness * 0.09f;
      const std::size_t index = (std::size_t(y) * kTextureSize + x) * 4;
      pixels[index + 0] = 255;
      pixels[index + 1] = byte_from_unit(rough);
      pixels[index + 2] = byte_from_unit(metallic);
      pixels[index + 3] = 255;
    }
  }
}

} // namespace

hierro::StatusOr<TempleTextures>
create_temple_textures(hierro::ResourceManager& resources) {
  std::vector<uint8_t> albedo;
  std::vector<uint8_t> normal;
  std::vector<uint8_t> metallic_roughness;
  std::vector<float> heights(kTextureSize * kTextureSize, 0.f);
  for (uint32_t y = 0; y < kTextureSize; ++y) {
    for (uint32_t x = 0; x < kTextureSize; ++x) {
      const glm::vec2 uv {
        (float(x) + 0.5f) / float(kTextureSize),
        (float(y) + 0.5f) / float(kTextureSize),
      };
      heights[std::size_t(y) * kTextureSize + x] = sample_surface(uv).height;
    }
  }
  generate_albedo(albedo);
  generate_normal(normal, heights);
  generate_metallic_roughness(metallic_roughness);

  TempleTextures textures;
  ASSIGN_OR_RETURN(
    textures.albedo,
    resources.create_texture(
      "phantasmaria.temple.albedo",
      hierro::TextureDesc {
        .width = kTextureSize,
        .height = kTextureSize,
        .format = hierro::Format::eR8G8B8A8Srgb,
        .data = albedo.data(),
        .filter = hierro::TextureFilter::eLinear,
      },
      true
    )
  );
  ASSIGN_OR_RETURN(
    textures.normal,
    resources.create_texture(
      "phantasmaria.temple.normal",
      hierro::TextureDesc {
        .width = kTextureSize,
        .height = kTextureSize,
        .format = hierro::Format::eR8G8B8A8Unorm,
        .data = normal.data(),
        .filter = hierro::TextureFilter::eLinear,
      },
      true
    )
  );
  ASSIGN_OR_RETURN(
    textures.metallic_roughness,
    resources.create_texture(
      "phantasmaria.temple.metallic_roughness",
      hierro::TextureDesc {
        .width = kTextureSize,
        .height = kTextureSize,
        .format = hierro::Format::eR8G8B8A8Unorm,
        .data = metallic_roughness.data(),
        .filter = hierro::TextureFilter::eLinear,
      },
      true
    )
  );
  return textures;
}

} // namespace phantasmaria
