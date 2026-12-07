#include "phantasmaria/arena/arena_art.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <string_view>
#include <vector>

namespace phantasmaria {
namespace {

float hash21(float x, float y) {
  const float h = std::sin(x * 127.1f + y * 311.7f) * 43758.5453123f;
  return h - std::floor(h);
}

float value_noise(float x, float y) {
  const float ix = std::floor(x);
  const float iy = std::floor(y);
  const float fx = x - ix;
  const float fy = y - iy;
  const float ux = fx * fx * (3.f - 2.f * fx);
  const float uy = fy * fy * (3.f - 2.f * fy);
  const float a = hash21(ix, iy);
  const float b = hash21(ix + 1.f, iy);
  const float c = hash21(ix, iy + 1.f);
  const float d = hash21(ix + 1.f, iy + 1.f);
  return glm::mix(glm::mix(a, b, ux), glm::mix(c, d, ux), uy);
}

float smoothstep(float edge0, float edge1, float x) {
  const float t = std::clamp((x - edge0) / std::max(edge1 - edge0, 1e-5f), 0.f, 1.f);
  return t * t * (3.f - 2.f * t);
}

float rounded_box_sdf(glm::vec2 p, glm::vec2 half_size, float radius) {
  const glm::vec2 q = glm::abs(p) - half_size + glm::vec2(radius);
  return glm::length(glm::max(q, glm::vec2(0.f))) + std::min(std::max(q.x, q.y), 0.f) - radius;
}

float circle_sdf(glm::vec2 p, glm::vec2 c, float r) {
  return glm::length(p - c) - r;
}

float segment_sdf(glm::vec2 p, glm::vec2 a, glm::vec2 b, float r) {
  const glm::vec2 pa = p - a;
  const glm::vec2 ba = b - a;
  const float h = std::clamp(glm::dot(pa, ba) / std::max(glm::dot(ba, ba), 1e-5f), 0.f, 1.f);
  return glm::length(pa - ba * h) - r;
}

float triangle_sdf(glm::vec2 p, glm::vec2 p0, glm::vec2 p1, glm::vec2 p2) {
  const glm::vec2 e0 = p1 - p0, e1 = p2 - p1, e2 = p0 - p2;
  const glm::vec2 v0 = p - p0, v1 = p - p1, v2 = p - p2;
  const glm::vec2 pq0 = v0 - e0 * std::clamp(glm::dot(v0, e0) / std::max(glm::dot(e0, e0), 1e-5f), 0.f, 1.f);
  const glm::vec2 pq1 = v1 - e1 * std::clamp(glm::dot(v1, e1) / std::max(glm::dot(e1, e1), 1e-5f), 0.f, 1.f);
  const glm::vec2 pq2 = v2 - e2 * std::clamp(glm::dot(v2, e2) / std::max(glm::dot(e2, e2), 1e-5f), 0.f, 1.f);
  const float s = (e0.x * e2.y - e0.y * e2.x) >= 0.f ? 1.f : -1.f;
  const glm::vec2 d0 { glm::dot(pq0, pq0), s * (v0.x * e0.y - v0.y * e0.x) };
  const glm::vec2 d1 { glm::dot(pq1, pq1), s * (v1.x * e1.y - v1.y * e1.x) };
  const glm::vec2 d2 { glm::dot(pq2, pq2), s * (v2.x * e2.y - v2.y * e2.x) };
  const glm::vec2 d = glm::min(glm::min(d0, d1), d2);
  return -std::sqrt(std::max(d.x, 0.f)) * (d.y >= 0.f ? 1.f : -1.f);
}

float smin(float a, float b, float k) {
  const float h = std::clamp(0.5f + 0.5f * (b - a) / k, 0.f, 1.f);
  return glm::mix(b, a, h) - k * h * (1.f - h);
}

void over_pixel(glm::vec4& dst, glm::vec4 src) {
  const float a = std::clamp(src.a, 0.f, 1.f);
  const float out_a = a + dst.a * (1.f - a);
  if (out_a > 1e-5f) {
    const glm::vec3 out_rgb = (glm::vec3(src) * a + glm::vec3(dst) * dst.a * (1.f - a)) / out_a;
    dst = { out_rgb, out_a };
  }
}

void paint_sdf_layer(
  glm::vec4& dst,
  float d,
  glm::vec3 fill_rgb,
  glm::vec3 ink_rgb,
  float outline_px,
  float fill_alpha = 1.f
) {
  const float outer_a = 1.f - smoothstep(outline_px - 0.85f, outline_px + 0.85f, d);
  if (outer_a <= 0.001f) {
    return;
  }
  const float inner_a = 1.f - smoothstep(-0.85f, 0.85f, d);
  const glm::vec3 col = glm::mix(ink_rgb, fill_rgb, inner_a);
  over_pixel(dst, { col, outer_a * fill_alpha });
}

uint8_t to_byte(float v) {
  return static_cast<uint8_t>(std::lround(std::clamp(v, 0.f, 1.f) * 255.f));
}

void write_pixel(std::vector<uint8_t>& buf, int width, int x, int y, glm::vec4 srgb) {
  const std::size_t idx = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + x) * 4u;
  buf[idx + 0] = to_byte(srgb.r);
  buf[idx + 1] = to_byte(srgb.g);
  buf[idx + 2] = to_byte(srgb.b);
  buf[idx + 3] = to_byte(srgb.a);
}

hierro::StatusOr<hierro::TextureHandle> upload_srgb_linear(
  hierro::ResourceManager& resources,
  std::string_view name,
  int width,
  int height,
  const std::vector<uint8_t>& pixels
) {
  return resources.create_texture(
    name,
    hierro::TextureDesc {
      .width = static_cast<uint32_t>(width),
      .height = static_cast<uint32_t>(height),
      .format = hierro::Format::eR8G8B8A8Srgb,
      .data = pixels.data(),
      .filter = hierro::TextureFilter::eLinear,
    },
    false
  );
}

// Oxygen Not Included-inspired carved dark basalt slab:
// Crisp outer ink outline, beveled top moonlight edge, subtle block masonry seams,
// inlaid arcane geometric trim, and gentle bottom shadow bevel.
std::vector<uint8_t> paint_platform_slab(int width, int height) {
  std::vector<uint8_t> pixels(static_cast<std::size_t>(width * height * 4), 0u);
  const glm::vec2 half { float(width) * 0.5f - 2.f, float(height) * 0.5f - 2.f };
  const float corner = 11.f;

  // sRGB illustrated palette (clean ONI stone tones, harmonious with Rain World lighting)
  const glm::vec3 ink { 0.045f, 0.058f, 0.105f };
  const glm::vec3 stone_top { 0.255f, 0.305f, 0.435f };
  const glm::vec3 stone_mid { 0.165f, 0.198f, 0.305f };
  const glm::vec3 stone_bot { 0.095f, 0.116f, 0.195f };
  const glm::vec3 moon_lip { 0.52f, 0.68f, 0.84f };
  const glm::vec3 trim_cyan { 0.30f, 0.72f, 0.80f };
  const glm::vec3 trim_gold { 0.78f, 0.62f, 0.34f };

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const float fx = float(x) + 0.5f;
      const float fy = float(y) + 0.5f;
      const glm::vec2 p { fx - float(width) * 0.5f, fy - float(height) * 0.5f };
      const float d = rounded_box_sdf(p, half, corner);
      const float alpha = 1.f - smoothstep(-0.75f, 0.75f, d);
      if (alpha <= 0.001f) {
        continue;
      }

      const float ny = fy / float(height); // 0 = top, 1 = bottom
      const float nx = fx / float(width);

      // Base top-to-bottom stone lighting gradient
      glm::vec3 col = glm::mix(stone_top, stone_mid, smoothstep(0.08f, 0.48f, ny));
      col = glm::mix(col, stone_bot, smoothstep(0.48f, 0.94f, ny));

      // Masonry block divisions (clean stylized blocks, 2 courses)
      const int row = ny < 0.54f ? 0 : 1;
      const float block_w = row == 0 ? 78.f : 64.f;
      const float x_shifted = fx + (row == 1 ? 32.f : 0.f);
      const float block_id = std::floor(x_shifted / block_w);
      const float local_x = std::fmod(x_shifted, block_w);

      // Subtle per-block tonal variance
      const float shade = (hash21(block_id, float(row) * 17.f) - 0.5f) * 0.065f;
      col += glm::vec3(shade * 0.9f, shade, shade * 1.15f);

      // Subtle painterly mineral grain (very smooth, low frequency)
      const float grain = (value_noise(fx * 0.07f, fy * 0.09f) - 0.5f) * 0.045f;
      col += glm::vec3(grain * 0.85f, grain, grain * 1.15f);

      // Recessed dark mortar seams + light top/left block bevel
      const float seam_v = 1.f - smoothstep(1.2f, 2.6f, std::min(local_x, block_w - local_x));
      const float seam_h = 1.f - smoothstep(1.0f, 2.3f, std::abs(fy - float(height) * 0.54f));
      const float seam = std::max(seam_v * 0.75f, seam_h * 0.82f);
      col = glm::mix(col, ink * 1.25f, seam * 0.72f);

      // Subtle bevel catch-light right below the horizontal mortar seam and right of vertical seam
      const float bevel_h = smoothstep(0.f, 2.f, fy - float(height) * 0.54f)
        * (1.f - smoothstep(2.f, 4.5f, fy - float(height) * 0.54f));
      const float bevel_v = smoothstep(1.8f, 3.2f, local_x) * (1.f - smoothstep(3.2f, 5.5f, local_x));
      col += glm::vec3(0.055f, 0.075f, 0.115f) * std::max(bevel_h, bevel_v * 0.5f);

      // Delicate ONI/arcane inlaid trim line & diamond studs in the upper stone band
      const float inlay_y = std::abs(ny - 0.30f);
      const float inlay_band = (1.f - smoothstep(0.018f, 0.042f, inlay_y))
        * smoothstep(0.04f, 0.09f, nx) * (1.f - smoothstep(0.91f, 0.96f, nx));
      const float stud_phase = std::abs(std::fmod(fx + 32.f, 64.f) - 32.f);
      const float stud = 1.f - smoothstep(2.5f, 5.5f, stud_phase + inlay_y * float(height) * 0.9f);
      col = glm::mix(col, trim_cyan, inlay_band * 0.24f);
      col = glm::mix(col, trim_gold, stud * inlay_band * 0.75f);

      // Crisp moonlight top cap highlight (gives readable walkable edge!)
      const float top_cap = (1.f - smoothstep(0.04f, 0.16f, ny)) * smoothstep(-3.f, -8.f, d);
      col = glm::mix(col, moon_lip, top_cap * 0.68f);

      // Crisp dark ink border (Oxygen Not Included signature linework)
      const float outline = smoothstep(-5.2f, -2.2f, d);
      col = glm::mix(col, ink, outline * 0.94f);

      write_pixel(pixels, width, x, y, { col, alpha });
    }
  }
  return pixels;
}

// Grand foundation ground floor slab with flagstone top, rune frieze, and chasm shadow base.
std::vector<uint8_t> paint_ground_slab(int width, int height) {
  std::vector<uint8_t> pixels(static_cast<std::size_t>(width * height * 4), 0u);
  const glm::vec2 half { float(width) * 0.5f - 2.f, float(height) * 0.5f - 2.f };
  const float corner = 8.f;

  const glm::vec3 ink { 0.038f, 0.048f, 0.092f };
  const glm::vec3 stone_top { 0.235f, 0.285f, 0.41f };
  const glm::vec3 stone_mid { 0.145f, 0.175f, 0.275f };
  const glm::vec3 stone_bot { 0.062f, 0.078f, 0.140f };
  const glm::vec3 moon_lip { 0.50f, 0.67f, 0.84f };
  const glm::vec3 gold_inlay { 0.78f, 0.61f, 0.34f };

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const float fx = float(x) + 0.5f;
      const float fy = float(y) + 0.5f;
      const glm::vec2 p { fx - float(width) * 0.5f, fy - float(height) * 0.5f };
      const float d = rounded_box_sdf(p, half, corner);
      const float alpha = 1.f - smoothstep(-0.75f, 0.75f, d);
      if (alpha <= 0.001f) {
        continue;
      }

      const float ny = fy / float(height);
      glm::vec3 col = glm::mix(stone_top, stone_mid, smoothstep(0.08f, 0.42f, ny));
      col = glm::mix(col, stone_bot, smoothstep(0.45f, 0.96f, ny));

      // Three staggered ashlar stone courses
      const int row = ny < 0.28f ? 0 : (ny < 0.64f ? 1 : 2);
      const float bw = row == 0 ? 64.f : (row == 1 ? 85.f : 72.f);
      const float shift = row == 1 ? 40.f : (row == 2 ? 18.f : 0.f);
      const float x_s = fx + shift;
      const float bid = std::floor(x_s / bw);
      const float lx = std::fmod(x_s, bw);
      const float shade = (hash21(bid, float(row) * 23.f) - 0.5f) * 0.06f;
      const float grain = (value_noise(fx * 0.055f, fy * 0.065f) - 0.5f) * 0.042f;
      col += glm::vec3(shade + grain);

      const float seam_v = 1.f - smoothstep(1.2f, 2.6f, std::min(lx, bw - lx));
      const float seam_h1 = 1.f - smoothstep(1.1f, 2.5f, std::abs(ny - 0.28f) * float(height));
      const float seam_h2 = 1.f - smoothstep(1.1f, 2.5f, std::abs(ny - 0.64f) * float(height));
      const float seam = std::max(seam_v * 0.7f, std::max(seam_h1, seam_h2) * 0.85f);
      col = glm::mix(col, ink, seam * 0.72f);

      // Subtle architectural fretwork / diamond frieze along the mid-course
      const float frieze_y = std::abs(ny - 0.46f);
      const float fx_cell = std::abs(std::fmod(fx, 32.f) - 16.f);
      const float diamond = 1.f - smoothstep(5.5f, 7.2f, fx_cell + frieze_y * float(height) * 1.15f);
      const float diamond_inner = 1.f - smoothstep(3.2f, 4.5f, fx_cell + frieze_y * float(height) * 1.15f);
      const float frieze_ring = std::max(0.f, diamond - diamond_inner);
      col = glm::mix(col, gold_inlay, frieze_ring * 0.34f);

      // Crisp moonlit walkable top rim
      const float top_cap = (1.f - smoothstep(0.02f, 0.11f, ny)) * smoothstep(-2.5f, -6.5f, d);
      col = glm::mix(col, moon_lip, top_cap * 0.72f);

      // Crisp ink outline
      const float outline = smoothstep(-4.8f, -1.8f, d);
      col = glm::mix(col, ink, outline * 0.94f);

      write_pixel(pixels, width, x, y, { col, alpha });
    }
  }
  return pixels;
}

// Vertical framing stone walls with carved masonry courses and inner bevel highlight.
std::vector<uint8_t> paint_wall_column(int width, int height) {
  std::vector<uint8_t> pixels(static_cast<std::size_t>(width * height * 4), 0u);
  const glm::vec3 ink { 0.036f, 0.045f, 0.088f };
  const glm::vec3 stone_dark { 0.105f, 0.128f, 0.215f };
  const glm::vec3 stone_light { 0.21f, 0.255f, 0.375f };
  const glm::vec3 rim { 0.44f, 0.58f, 0.76f };

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const float fx = float(x) + 0.5f;
      const float fy = float(y) + 0.5f;
      const float nx = fx / float(width);
      const float edge_dist = std::min(fx, float(width) - fx);

      // Horizontal shading: slightly brighter near center-inner face
      glm::vec3 col = glm::mix(stone_dark, stone_light, smoothstep(0.08f, 0.5f, 1.f - std::abs(nx - 0.5f) * 2.f));

      // Horizontal stone courses
      const float course_h = 44.f;
      const float cid = std::floor(fy / course_h);
      const float ly = std::fmod(fy, course_h);
      const float shade = (hash21(cid, 3.1f) - 0.5f) * 0.06f;
      const float grain = (value_noise(fx * 0.09f, fy * 0.06f) - 0.5f) * 0.045f;
      col += glm::vec3(shade + grain);

      const float seam = 1.f - smoothstep(1.2f, 2.5f, std::min(ly, course_h - ly));
      col = glm::mix(col, ink, seam * 0.75f);

      // Subtle vertical bevel catch-light along both edges
      const float rim_mask = smoothstep(3.f, 5.f, edge_dist) * (1.f - smoothstep(6.f, 10.f, edge_dist));
      col = glm::mix(col, rim, rim_mask * 0.45f);

      const float outline = 1.f - smoothstep(2.2f, 4.2f, edge_dist);
      col = glm::mix(col, ink, outline * 0.94f);

      write_pixel(pixels, width, x, y, { col, 1.f });
    }
  }
  return pixels;
}

// Fluted decorative midground stone column with stepped capital and base.
std::vector<uint8_t> paint_bg_pillar(int width, int height) {
  std::vector<uint8_t> pixels(static_cast<std::size_t>(width * height * 4), 0u);
  const glm::vec3 ink { 0.032f, 0.042f, 0.082f };
  const glm::vec3 body_dark { 0.082f, 0.104f, 0.182f };
  const glm::vec3 body_light { 0.165f, 0.215f, 0.335f };
  const glm::vec3 cap_hi { 0.36f, 0.48f, 0.65f };

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const float fx = float(x) + 0.5f;
      const float fy = float(y) + 0.5f;
      const float nx = fx / float(width);
      const float ny = fy / float(height);

      // Wider capital at top (0..0.12) and plinth at bottom (0.88..1.0)
      float half_w = 0.32f;
      if (ny < 0.06f || ny > 0.94f) {
        half_w = 0.46f;
      } else if (ny < 0.12f || ny > 0.88f) {
        half_w = 0.39f;
      }
      const float dx = std::abs(nx - 0.5f) - half_w;
      const float alpha = 1.f - smoothstep(-0.02f, 0.02f, dx);
      if (alpha <= 0.001f) {
        continue;
      }

      // Cylindrical left-lit shading + subtle vertical fluting grooves
      const float cyl = std::clamp(0.5f - (nx - 0.5f) / std::max(half_w, 0.1f) * 0.55f, 0.f, 1.f);
      const float flute = (ny > 0.13f && ny < 0.87f)
        ? 0.5f + 0.5f * std::sin((nx - 0.5f) * 34.f)
        : 0.5f;
      glm::vec3 col = glm::mix(body_dark, body_light, cyl * 0.78f + flute * 0.22f);

      if (ny < 0.045f) {
        col = glm::mix(col, cap_hi, 0.48f);
      }

      const float seam = 1.f - smoothstep(0.004f, 0.012f, std::min(std::abs(ny - 0.12f), std::abs(ny - 0.88f)));
      col = glm::mix(col, ink, seam * 0.75f);

      const float outline = smoothstep(-0.05f, -0.015f, dx);
      col = glm::mix(col, ink, outline * 0.9f);

      write_pixel(pixels, width, x, y, { col, alpha * 0.86f });
    }
  }
  return pixels;
}

// Sharp faceted arcane crystal obelisk (ONI crisp ink linework + crystal bevel facets).
std::vector<uint8_t> paint_anchor_crystal(int width, int height, bool cyan) {
  std::vector<uint8_t> pixels(static_cast<std::size_t>(width * height * 4), 0u);
  const glm::vec3 ink { 0.04f, 0.055f, 0.11f };
  const glm::vec3 dark_col = cyan ? glm::vec3(0.11f, 0.44f, 0.64f) : glm::vec3(0.36f, 0.15f, 0.66f);
  const glm::vec3 mid_col = cyan ? glm::vec3(0.28f, 0.82f, 0.94f) : glm::vec3(0.72f, 0.36f, 0.96f);
  const glm::vec3 bright_col = cyan ? glm::vec3(0.78f, 0.98f, 1.0f) : glm::vec3(0.95f, 0.78f, 1.0f);
  const glm::vec3 stone_dark { 0.12f, 0.15f, 0.24f };
  const glm::vec3 stone_hi { 0.28f, 0.34f, 0.48f };

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const glm::vec2 p { float(x) + 0.5f - float(width) * 0.5f, float(y) + 0.5f - float(height) * 0.5f };
      glm::vec4 dst { 0.f };

      // Floating dark stone shard plinth below the crystal (+Y)
      const float plinth_top = triangle_sdf(p, { -15.f, 44.f }, { 15.f, 44.f }, { 0.f, 36.f });
      const float plinth_bot = triangle_sdf(p, { -15.f, 44.f }, { 0.f, 62.f }, { 15.f, 44.f });
      const float d_plinth = std::min(plinth_top, plinth_bot);
      const glm::vec3 plinth_col = glm::mix(stone_hi, stone_dark, smoothstep(-10.f, 12.f, p.x));
      paint_sdf_layer(dst, d_plinth, plinth_col, ink, 2.8f);

      // Side small crystal twin shards
      const float d_shard_l = std::min(
        triangle_sdf(p, { -26.f, 10.f }, { -14.f, 10.f }, { -20.f, -14.f }),
        triangle_sdf(p, { -26.f, 10.f }, { -20.f, 24.f }, { -14.f, 10.f })
      );
      const float d_shard_r = std::min(
        triangle_sdf(p, { 14.f, 12.f }, { 26.f, 12.f }, { 20.f, -10.f }),
        triangle_sdf(p, { 14.f, 12.f }, { 20.f, 25.f }, { 26.f, 12.f })
      );
      paint_sdf_layer(dst, d_shard_l, dark_col * 0.9f, ink, 2.4f);
      paint_sdf_layer(dst, d_shard_r, dark_col * 0.8f, ink, 2.4f);

      // Main elongated hexagonal crystal spire
      const float top_tri = triangle_sdf(p, { -18.f, -14.f }, { 18.f, -14.f }, { 0.f, -54.f });
      const float mid_box = rounded_box_sdf(p - glm::vec2(0.f, 1.f), { 18.f, 16.f }, 1.f);
      const float bot_tri = triangle_sdf(p, { -18.f, 16.f }, { 0.f, 38.f }, { 18.f, 16.f });
      const float d_main = std::min(std::min(top_tri, mid_box), bot_tri);

      // Faceted shading: bright left-top facet, vivid center ridge, deeper right facet
      glm::vec3 crystal_col = p.x < -3.f ? mid_col : (p.x > 6.f ? dark_col : glm::mix(mid_col, dark_col, 0.35f));
      if (p.y < -14.f && p.x < 2.f) {
        crystal_col = glm::mix(crystal_col, bright_col, 0.58f);
      }
      // Crisp specular center ridge & inner core diamond
      const float ridge = 1.f - smoothstep(0.f, 4.5f, std::abs(p.x + 2.f));
      crystal_col = glm::mix(crystal_col, bright_col, ridge * 0.55f * (1.f - smoothstep(18.f, 34.f, std::abs(p.y + 4.f))));
      paint_sdf_layer(dst, d_main, crystal_col, ink, 3.2f);

      // Floating crown diamond spark above crystal tip
      const float d_crown = std::min(
        triangle_sdf(p, { -5.f, -61.f }, { 5.f, -61.f }, { 0.f, -68.f }),
        triangle_sdf(p, { -5.f, -61.f }, { 0.f, -54.f }, { 5.f, -61.f })
      );
      paint_sdf_layer(dst, d_crown, bright_col, ink, 1.8f);

      write_pixel(pixels, width, x, y, dst);
    }
  }
  return pixels;
}

// Expressive ONI + Hollow Knight-inspired porcelain-ivory arcane traveler (facing right).
std::vector<uint8_t> paint_player_sprite(int width, int height) {
  std::vector<uint8_t> pixels(static_cast<std::size_t>(width * height * 4), 0u);
  const glm::vec3 ink { 0.038f, 0.048f, 0.095f };
  const glm::vec3 ivory_hi { 0.96f, 0.98f, 1.0f };
  const glm::vec3 ivory_mid { 0.80f, 0.87f, 0.95f };
  const glm::vec3 ivory_shd { 0.56f, 0.66f, 0.80f };
  const glm::vec3 tunic_hi { 0.16f, 0.46f, 0.68f };
  const glm::vec3 tunic_dark { 0.08f, 0.24f, 0.42f };
  const glm::vec3 gold_hi { 0.99f, 0.82f, 0.36f };
  const glm::vec3 cyan_eye { 0.45f, 0.98f, 1.0f };

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const glm::vec2 p { float(x) + 0.5f - float(width) * 0.5f, float(y) + 0.5f - float(height) * 0.5f };
      glm::vec4 dst { 0.f };

      // 1. Pointed back hood tail sweeping back-left & up
      const float d_hood = triangle_sdf(p, { -6.f, -44.f }, { -38.f, -52.f }, { -12.f, -14.f });
      const glm::vec3 hood_col = glm::mix(ivory_mid, ivory_shd, smoothstep(-48.f, -14.f, p.y));
      paint_sdf_layer(dst, d_hood, hood_col, ink, 3.4f);

      // 2. Boots at bottom (+Y)
      const float d_boot_l = rounded_box_sdf(p - glm::vec2(-11.f, 58.f), { 8.f, 9.f }, 5.f);
      const float d_boot_r = rounded_box_sdf(p - glm::vec2(12.f, 58.f), { 8.f, 9.f }, 5.f);
      paint_sdf_layer(dst, std::min(d_boot_l, d_boot_r), tunic_dark, ink, 3.2f);

      // 3. Lower flared teal arcane tunic with gold hem trim
      const float d_tunic = smin(
        triangle_sdf(p, { 0.f, -12.f }, { -27.f, 54.f }, { 25.f, 54.f }),
        rounded_box_sdf(p - glm::vec2(-1.f, 24.f), { 20.f, 28.f }, 10.f),
        6.f
      );
      glm::vec3 tunic_col = glm::mix(tunic_hi, tunic_dark, smoothstep(-16.f, 22.f, p.x));
      if (p.y > 44.f && p.y < 51.f) {
        tunic_col = glm::mix(tunic_col, gold_hi, 0.85f);
      }
      paint_sdf_layer(dst, d_tunic, tunic_col, ink, 3.4f);

      // 4. Crisp porcelain-ivory layered shoulder mantle (instant contrast against dark cavern!)
      const float d_mantle = smin(
        triangle_sdf(p, { 0.f, -20.f }, { -34.f, 22.f }, { 32.f, 18.f }),
        rounded_box_sdf(p - glm::vec2(-1.f, 4.f), { 26.f, 16.f }, 12.f),
        7.f
      );
      glm::vec3 mantle_col = glm::mix(ivory_hi, ivory_mid, smoothstep(-16.f, 22.f, p.y));
      mantle_col = glm::mix(mantle_col, ivory_shd, smoothstep(8.f, 30.f, p.x) * 0.55f);
      // Subtle fold line
      const float fold = 1.f - smoothstep(0.f, 2.2f, std::abs(p.x + 6.f - p.y * 0.2f));
      mantle_col = glm::mix(mantle_col, ivory_shd, fold * 0.45f * smoothstep(-8.f, 16.f, p.y));
      paint_sdf_layer(dst, d_mantle, mantle_col, ink, 3.5f);

      // Golden diamond clasp at collar
      const float d_clasp = std::min(
        triangle_sdf(p, { -3.f, -10.f }, { 15.f, -10.f }, { 6.f, -19.f }),
        triangle_sdf(p, { -3.f, -10.f }, { 6.f, -1.f }, { 15.f, -10.f })
      );
      paint_sdf_layer(dst, d_clasp, gold_hi, ink, 2.4f);

      // 5. Large expressive porcelain mage head / mask (ONI readable proportions)
      const glm::vec2 hc { 2.f, -34.f };
      const float d_head = smin(
        circle_sdf(p, hc, 24.f),
        rounded_box_sdf(p - (hc + glm::vec2(2.f, 4.f)), { 20.f, 18.f }, 14.f),
        6.f
      );
      glm::vec3 head_col = glm::mix(ivory_hi, ivory_mid, smoothstep(-52.f, -14.f, p.y));
      head_col = glm::mix(head_col, ivory_shd, smoothstep(10.f, 26.f, p.x) * 0.42f);
      paint_sdf_layer(dst, d_head, head_col, ink, 3.6f);

      // Dark visor recess + twin glowing luminous cyan eyes facing right
      const float d_visor = rounded_box_sdf(p - glm::vec2(10.f, -31.f), { 15.f, 7.5f }, 6.f);
      paint_sdf_layer(dst, d_visor, ink, ink, 0.8f);

      const float d_eye_l = segment_sdf(p, { 5.f, -33.f }, { 5.f, -29.f }, 2.8f);
      const float d_eye_r = segment_sdf(p, { 16.f, -33.f }, { 16.f, -29.f }, 3.1f);
      const float d_eyes = std::min(d_eye_l, d_eye_r);
      const float eye_a = 1.f - smoothstep(-0.8f, 0.9f, d_eyes);
      if (eye_a > 0.001f) {
        const float core = 1.f - smoothstep(-1.6f, 0.f, d_eyes);
        over_pixel(dst, { glm::mix(cyan_eye, ivory_hi, core * 0.65f), eye_a });
      }

      // Delicate gold arcane crown emblem above forehead
      const float d_gem = std::min(
        triangle_sdf(p, { -3.f, -52.f }, { 7.f, -52.f }, { 2.f, -59.f }),
        triangle_sdf(p, { -3.f, -52.f }, { 2.f, -46.f }, { 7.f, -52.f })
      );
      paint_sdf_layer(dst, d_gem, gold_hi, ink, 2.0f);

      write_pixel(pixels, width, x, y, dst);
    }
  }
  return pixels;
}

// Menacing ONI-illustrated crimson-and-obsidian horned striker knight (facing right).
std::vector<uint8_t> paint_striker_sprite(int width, int height) {
  std::vector<uint8_t> pixels(static_cast<std::size_t>(width * height * 4), 0u);
  const glm::vec3 ink { 0.032f, 0.022f, 0.052f };
  const glm::vec3 obsidian_hi { 0.24f, 0.16f, 0.26f };
  const glm::vec3 obsidian_dark { 0.11f, 0.075f, 0.14f };
  const glm::vec3 crimson_hi { 0.96f, 0.24f, 0.34f };
  const glm::vec3 crimson_dark { 0.58f, 0.08f, 0.18f };
  const glm::vec3 horn_gold { 0.98f, 0.78f, 0.42f };
  const glm::vec3 eye_glow { 1.0f, 0.88f, 0.48f };

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const glm::vec2 p { float(x) + 0.5f - float(width) * 0.5f, float(y) + 0.5f - float(height) * 0.5f };
      glm::vec4 dst { 0.f };

      // 1. Tattered crimson cape trailing left-down
      const float d_cape = triangle_sdf(p, { -8.f, -16.f }, { -44.f, 44.f }, { -6.f, 48.f });
      paint_sdf_layer(dst, d_cape, crimson_dark, ink, 3.2f);

      // 2. Curved sweeping golden horns above helm
      const float d_horn_l = triangle_sdf(p, { -12.f, -44.f }, { -32.f, -72.f }, { -1.f, -50.f });
      const float d_horn_r = triangle_sdf(p, { 10.f, -44.f }, { 32.f, -70.f }, { 2.f, -50.f });
      paint_sdf_layer(dst, std::min(d_horn_l, d_horn_r), horn_gold, ink, 3.0f);

      // 3. Armored obsidian knight torso & greaves
      const float d_body = smin(
        triangle_sdf(p, { 0.f, 58.f }, { -26.f, -14.f }, { 26.f, -14.f }),
        rounded_box_sdf(p - glm::vec2(0.f, 12.f), { 22.f, 34.f }, 10.f),
        6.f
      );
      const glm::vec3 body_col = glm::mix(obsidian_hi, obsidian_dark, smoothstep(-18.f, 18.f, p.x));
      paint_sdf_layer(dst, d_body, body_col, ink, 3.5f);

      // Glowing crimson chest core diamond
      const float d_core = std::min(
        triangle_sdf(p, { -9.f, 4.f }, { 13.f, 4.f }, { 2.f, -12.f }),
        triangle_sdf(p, { -9.f, 4.f }, { 2.f, 22.f }, { 13.f, 4.f })
      );
      paint_sdf_layer(dst, d_core, crimson_hi, ink, 2.6f);

      // Jagged crimson shoulder pauldron
      const float d_pauldron = triangle_sdf(p, { -32.f, -16.f }, { 16.f, -18.f }, { -8.f, 4.f });
      paint_sdf_layer(dst, d_pauldron, glm::mix(crimson_hi, crimson_dark, smoothstep(-18.f, 4.f, p.y)), ink, 3.2f);

      // 4. Horned obsidian helm + piercing amber eye slit
      const float d_helm = circle_sdf(p, { 4.f, -34.f }, 21.f);
      paint_sdf_layer(dst, d_helm, glm::mix(obsidian_hi, obsidian_dark, smoothstep(-50.f, -18.f, p.y)), ink, 3.5f);

      const float d_slit = segment_sdf(p, { 4.f, -33.f }, { 19.f, -37.f }, 3.4f);
      const float slit_a = 1.f - smoothstep(-0.8f, 0.9f, d_slit);
      if (slit_a > 0.001f) {
        over_pixel(dst, { glm::mix(crimson_hi, eye_glow, 1.f - smoothstep(-2.f, 0.5f, d_slit)), slit_a });
      }

      write_pixel(pixels, width, x, y, dst);
    }
  }
  return pixels;
}

// Regal floating void acolyte caster (facing right).
std::vector<uint8_t> paint_caster_sprite(int width, int height) {
  std::vector<uint8_t> pixels(static_cast<std::size_t>(width * height * 4), 0u);
  const glm::vec3 ink { 0.032f, 0.024f, 0.072f };
  const glm::vec3 robe_hi { 0.34f, 0.18f, 0.56f };
  const glm::vec3 robe_dark { 0.14f, 0.075f, 0.28f };
  const glm::vec3 violet_glow { 0.74f, 0.42f, 0.98f };
  const glm::vec3 gold_hi { 0.99f, 0.80f, 0.38f };
  const glm::vec3 mask_pale { 0.78f, 0.80f, 0.92f };

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const glm::vec2 p { float(x) + 0.5f - float(width) * 0.5f, float(y) + 0.5f - float(height) * 0.5f };
      glm::vec4 dst { 0.f };

      // 1. Ethereal floating robe tails at bottom (+Y)
      const float t1 = triangle_sdf(p, { -22.f, 22.f }, { -28.f, 66.f }, { -8.f, 34.f });
      const float t2 = triangle_sdf(p, { -10.f, 24.f }, { 0.f, 70.f }, { 10.f, 24.f });
      const float t3 = triangle_sdf(p, { 8.f, 34.f }, { 26.f, 64.f }, { 22.f, 22.f });
      paint_sdf_layer(dst, std::min(t1, std::min(t2, t3)), robe_dark, ink, 3.0f);

      // 2. Tall regal acolyte cloak silhouette
      const float d_robe = smin(
        triangle_sdf(p, { 0.f, -38.f }, { -32.f, 38.f }, { 32.f, 38.f }),
        rounded_box_sdf(p - glm::vec2(0.f, 8.f), { 22.f, 30.f }, 12.f),
        6.f
      );
      glm::vec3 robe_col = glm::mix(robe_hi, robe_dark, smoothstep(-20.f, 20.f, p.x));
      // Ornate gold center stole stripe
      if (std::abs(p.x - 2.f) < 5.5f && p.y > -12.f && p.y < 36.f) {
        robe_col = glm::mix(robe_col, gold_hi, 0.88f);
      }
      paint_sdf_layer(dst, d_robe, robe_col, ink, 3.5f);

      // Ornate gold collar chevron
      const float d_collar = triangle_sdf(p, { -26.f, -14.f }, { 26.f, -14.f }, { 2.f, 2.f });
      paint_sdf_layer(dst, d_collar, gold_hi, ink, 2.8f);

      // 3. Pointed cowled hood & pale enigmatic mask with glowing golden third eye
      const float d_cowl = smin(
        circle_sdf(p, { 0.f, -34.f }, 22.f),
        triangle_sdf(p, { -22.f, -34.f }, { 22.f, -34.f }, { -4.f, -66.f }),
        5.f
      );
      paint_sdf_layer(dst, d_cowl, glm::mix(robe_hi, robe_dark, smoothstep(-58.f, -18.f, p.y)), ink, 3.5f);

      const float d_mask = rounded_box_sdf(p - glm::vec2(7.f, -32.f), { 12.f, 14.f }, 8.f);
      paint_sdf_layer(dst, d_mask, mask_pale, ink, 2.6f);

      // Single radiant third-eye rune diamond
      const float d_eye = std::min(
        triangle_sdf(p, { 3.f, -32.f }, { 15.f, -32.f }, { 9.f, -41.f }),
        triangle_sdf(p, { 3.f, -32.f }, { 9.f, -23.f }, { 15.f, -32.f })
      );
      paint_sdf_layer(dst, d_eye, glm::mix(violet_glow, gold_hi, 0.75f), ink, 1.8f);

      write_pixel(pixels, width, x, y, dst);
    }
  }
  return pixels;
}

} // namespace

hierro::Status create_arena_textures(
  hierro::ResourceManager& resources,
  ArenaTextures& textures
) {
  {
    const auto pixels = paint_platform_slab(512, 48);
    ASSIGN_OR_RETURN(
      textures.platform_slab,
      upload_srgb_linear(resources, "phantasmaria.platform_slab", 512, 48, pixels)
    );
  }
  {
    const auto pixels = paint_ground_slab(1024, 64);
    ASSIGN_OR_RETURN(
      textures.ground_slab,
      upload_srgb_linear(resources, "phantasmaria.ground_slab", 1024, 64, pixels)
    );
  }
  {
    const auto pixels = paint_wall_column(64, 1024);
    ASSIGN_OR_RETURN(
      textures.wall_column,
      upload_srgb_linear(resources, "phantasmaria.wall_column", 64, 1024, pixels)
    );
  }
  {
    const auto pixels = paint_bg_pillar(64, 384);
    ASSIGN_OR_RETURN(
      textures.bg_pillar,
      upload_srgb_linear(resources, "phantasmaria.bg_pillar", 64, 384, pixels)
    );
  }
  {
    const auto pixels = paint_anchor_crystal(96, 144, true);
    ASSIGN_OR_RETURN(
      textures.anchor_cyan,
      upload_srgb_linear(resources, "phantasmaria.anchor_cyan", 96, 144, pixels)
    );
  }
  {
    const auto pixels = paint_anchor_crystal(96, 144, false);
    ASSIGN_OR_RETURN(
      textures.anchor_violet,
      upload_srgb_linear(resources, "phantasmaria.anchor_violet", 96, 144, pixels)
    );
  }
  {
    const auto pixels = paint_player_sprite(128, 160);
    ASSIGN_OR_RETURN(
      textures.player,
      upload_srgb_linear(resources, "phantasmaria.player", 128, 160, pixels)
    );
  }
  {
    const auto pixels = paint_striker_sprite(128, 160);
    ASSIGN_OR_RETURN(
      textures.striker,
      upload_srgb_linear(resources, "phantasmaria.striker", 128, 160, pixels)
    );
  }
  {
    const auto pixels = paint_caster_sprite(128, 160);
    ASSIGN_OR_RETURN(
      textures.caster,
      upload_srgb_linear(resources, "phantasmaria.caster", 128, 160, pixels)
    );
  }
  return hierro::Ok();
}

} // namespace phantasmaria
