#pragma once

#include <hierro/core/plugin.hpp>
#include <hierro/core/status.hpp>

#include <string_view>
#include <vector>

namespace phantasmaria {

class ParticlePlugin final: public hierro::Plugin {
public:
  std::string_view name() const override;
  std::vector<hierro::PluginId> requires_plugins() const override;
  hierro::Status build(hierro::App& app) override;
};

} // namespace phantasmaria
