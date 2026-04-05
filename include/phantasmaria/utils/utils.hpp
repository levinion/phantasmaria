#include <string>
#include <algorithm>

namespace phantasmaria::utils {
inline std::string get_tag(size_t index, size_t total) {
  auto charset = std::string("fghjkl");
  const size_t base = charset.length();

  size_t length = 1;
  size_t capacity = base;
  while (capacity < total) {
    capacity *= base;
    length++;
  }

  std::string res;
  for (size_t i = 0; i < length; ++i) {
    res.push_back(charset[index % base]);
    index /= base;
  }

  std::reverse(res.begin(), res.end());
  return res;
}
} // namespace phantasmaria::utils
