#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace phantasmaria {

// Tiny CPU pixel surface used for the Noita-style arena canvas and for
// nearest-filtered procedural sprites. Colours are authored in sRGB space.
class PixelBuffer {
public:
  PixelBuffer() = default;
  PixelBuffer(int width, int height) : width_(width), height_(height) {
    this->pixels_.assign(
      static_cast<std::size_t>(std::max(width, 0)) * static_cast<std::size_t>(std::max(height, 0)) * 4u,
      0u
    );
  }

  int width() const { return this->width_; }
  int height() const { return this->height_; }
  const std::uint8_t* data() const { return this->pixels_.data(); }
  std::uint8_t* data() { return this->pixels_.data(); }
  const std::vector<std::uint8_t>& pixels() const { return this->pixels_; }
  std::vector<std::uint8_t>& pixels() { return this->pixels_; }

  bool inside(int x, int y) const {
    return x >= 0 && y >= 0 && x < this->width_ && y < this->height_;
  }

  void clear(glm::vec4 color = { 0.f, 0.f, 0.f, 0.f }) {
    const auto value = to_bytes(color);
    for (std::size_t index = 0; index + 3 < this->pixels_.size(); index += 4) {
      this->pixels_[index + 0] = value[0];
      this->pixels_[index + 1] = value[1];
      this->pixels_[index + 2] = value[2];
      this->pixels_[index + 3] = value[3];
    }
  }

  void set(int x, int y, glm::vec4 color) {
    if (!this->inside(x, y)) {
      return;
    }
    const auto value = to_bytes(color);
    const std::size_t index = (static_cast<std::size_t>(y) * this->width_ + x) * 4u;
    this->pixels_[index + 0] = value[0];
    this->pixels_[index + 1] = value[1];
    this->pixels_[index + 2] = value[2];
    this->pixels_[index + 3] = value[3];
  }

  void blend(int x, int y, glm::vec4 color) {
    if (!this->inside(x, y) || color.a <= 0.f) {
      return;
    }
    const std::size_t index = (static_cast<std::size_t>(y) * this->width_ + x) * 4u;
    const float src_a = std::clamp(color.a, 0.f, 1.f);
    const float dst_a = float(this->pixels_[index + 3]) / 255.f;
    const float out_a = src_a + dst_a * (1.f - src_a);
    if (out_a <= 1e-5f) {
      this->pixels_[index + 0] = 0;
      this->pixels_[index + 1] = 0;
      this->pixels_[index + 2] = 0;
      this->pixels_[index + 3] = 0;
      return;
    }
    const float dst_scale = dst_a * (1.f - src_a);
    this->pixels_[index + 0] = to_byte(
      (color.r * src_a + float(this->pixels_[index + 0]) / 255.f * dst_scale) / out_a
    );
    this->pixels_[index + 1] = to_byte(
      (color.g * src_a + float(this->pixels_[index + 1]) / 255.f * dst_scale) / out_a
    );
    this->pixels_[index + 2] = to_byte(
      (color.b * src_a + float(this->pixels_[index + 2]) / 255.f * dst_scale) / out_a
    );
    this->pixels_[index + 3] = to_byte(out_a);
  }

  // Additive pixels keep the canvas crisp while letting sparks glow into bloom.
  void add(int x, int y, glm::vec4 color) {
    if (!this->inside(x, y) || color.a <= 0.f) {
      return;
    }
    const std::size_t index = (static_cast<std::size_t>(y) * this->width_ + x) * 4u;
    const float scale = std::clamp(color.a, 0.f, 1.f);
    this->pixels_[index + 0] = to_byte(float(this->pixels_[index + 0]) / 255.f + color.r * scale);
    this->pixels_[index + 1] = to_byte(float(this->pixels_[index + 1]) / 255.f + color.g * scale);
    this->pixels_[index + 2] = to_byte(float(this->pixels_[index + 2]) / 255.f + color.b * scale);
    this->pixels_[index + 3] = std::max(
      this->pixels_[index + 3],
      static_cast<std::uint8_t>(std::clamp(255.f * scale, 0.f, 255.f))
    );
  }

  void fill_rect(int x, int y, int width, int height, glm::vec4 color) {
    for (int py = y; py < y + height; ++py) {
      for (int px = x; px < x + width; ++px) {
        this->set(px, py, color);
      }
    }
  }

  void rect(int x, int y, int width, int height, glm::vec4 color) {
    if (width <= 0 || height <= 0) {
      return;
    }
    this->line(x, y, x + width - 1, y, color);
    this->line(x, y + height - 1, x + width - 1, y + height - 1, color);
    this->line(x, y, x, y + height - 1, color);
    this->line(x + width - 1, y, x + width - 1, y + height - 1, color);
  }

  void line(int x0, int y0, int x1, int y1, glm::vec4 color) {
    int dx = std::abs(x1 - x0);
    int dy = -std::abs(y1 - y0);
    const int sx = x0 < x1 ? 1 : -1;
    const int sy = y0 < y1 ? 1 : -1;
    int error = dx + dy;
    while (true) {
      this->blend(x0, y0, color);
      if (x0 == x1 && y0 == y1) {
        break;
      }
      const int doubled = error * 2;
      if (doubled >= dy) {
        error += dy;
        x0 += sx;
      }
      if (doubled <= dx) {
        error += dx;
        y0 += sy;
      }
    }
  }

  void thick_line(int x0, int y0, int x1, int y1, int radius, glm::vec4 color) {
    const int steps = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
    for (int step = 0; step <= steps; ++step) {
      const float t = steps > 0 ? float(step) / float(steps) : 0.f;
      const int x = int(std::lround(float(x0) + float(x1 - x0) * t));
      const int y = int(std::lround(float(y0) + float(y1 - y0) * t));
      this->disc(x, y, radius, color);
    }
  }

  void disc(int center_x, int center_y, int radius, glm::vec4 color) {
    const int clamped = std::max(radius, 0);
    for (int y = -clamped; y <= clamped; ++y) {
      for (int x = -clamped; x <= clamped; ++x) {
        if (x * x + y * y <= clamped * clamped) {
          this->blend(center_x + x, center_y + y, color);
        }
      }
    }
  }

  void ring(int center_x, int center_y, int radius, glm::vec4 color) {
    if (radius <= 0) {
      this->blend(center_x, center_y, color);
      return;
    }
    int x = radius;
    int y = 0;
    int error = 1 - radius;
    while (x >= y) {
      this->blend(center_x + x, center_y + y, color);
      this->blend(center_x + y, center_y + x, color);
      this->blend(center_x - y, center_y + x, color);
      this->blend(center_x - x, center_y + y, color);
      this->blend(center_x - x, center_y - y, color);
      this->blend(center_x - y, center_y - x, color);
      this->blend(center_x + y, center_y - x, color);
      this->blend(center_x + x, center_y - y, color);
      ++y;
      if (error < 0) {
        error += 2 * y + 1;
      } else {
        --x;
        error += 2 * (y - x) + 1;
      }
    }
  }

  void fill_triangle(
    glm::vec2 a,
    glm::vec2 b,
    glm::vec2 c,
    glm::vec4 color
  ) {
    const int min_x = std::max(0, int(std::floor(std::min({ a.x, b.x, c.x }))));
    const int max_x = std::min(this->width_ - 1, int(std::ceil(std::max({ a.x, b.x, c.x }))));
    const int min_y = std::max(0, int(std::floor(std::min({ a.y, b.y, c.y }))));
    const int max_y = std::min(this->height_ - 1, int(std::ceil(std::max({ a.y, b.y, c.y }))));
    const auto edge = [](glm::vec2 p, glm::vec2 q, glm::vec2 point) {
      return (q.x - p.x) * (point.y - p.y) - (q.y - p.y) * (point.x - p.x);
    };
    const float area = edge(a, b, c);
    if (std::abs(area) < 1e-5f) {
      return;
    }
    for (int y = min_y; y <= max_y; ++y) {
      for (int x = min_x; x <= max_x; ++x) {
        const glm::vec2 point { float(x) + 0.5f, float(y) + 0.5f };
        const float w0 = edge(b, c, point) / area;
        const float w1 = edge(c, a, point) / area;
        const float w2 = edge(a, b, point) / area;
        if (w0 >= 0.f && w1 >= 0.f && w2 >= 0.f) {
          this->set(x, y, color);
        }
      }
    }
  }

private:
  static std::uint8_t to_byte(float value) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.f, 1.f) * 255.f));
  }

  static std::array<std::uint8_t, 4> to_bytes(glm::vec4 color) {
    return { to_byte(color.r), to_byte(color.g), to_byte(color.b), to_byte(color.a) };
  }

  int width_ = 0;
  int height_ = 0;
  std::vector<std::uint8_t> pixels_;
};

} // namespace phantasmaria
