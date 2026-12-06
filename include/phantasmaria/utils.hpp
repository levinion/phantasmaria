#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace phantasmaria::utils {

// FF15 warp-strike / Flash.nvim style labels. The shortest fixed-width code is
// used so every label remains prefix-unambiguous: six one-letter labels, then
// two letters, then three, and so on.
inline std::string get_tag(std::size_t index, std::size_t total) {
  constexpr std::string_view charset = "fghjkl";
  const std::size_t base = charset.length();
  std::size_t length = 1;
  std::size_t capacity = base;
  while (capacity < total) {
    capacity *= base;
    ++length;
  }

  std::string result(length, charset[0]);
  for (std::size_t i = 0; i < length; ++i) {
    result[length - 1 - i] = charset[index % base];
    index /= base;
  }
  return result;
}

inline bool is_tag_character(char value) {
  return std::string_view("fghjkl").find(value) != std::string_view::npos;
}

} // namespace phantasmaria::utils
