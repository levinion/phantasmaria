#include "phantasmaria/arena/arena_plugin.hpp"
#include "phantasmaria/arena/tower_bg.hpp"
#include "phantasmaria/combat/chant_plugin.hpp"
#include "phantasmaria/combat/combat_plugin.hpp"
#include "phantasmaria/combat/tag_plugin.hpp"
#include "phantasmaria/core/game_types.hpp"
#include "phantasmaria/core/game_util.hpp"
#include "phantasmaria/mana/mana_field.hpp"
#include "phantasmaria/mana/mana_plugin.hpp"
#include "phantasmaria/mana/particle_plugin.hpp"
#include "phantasmaria/ui/hud_plugin.hpp"

#include <hierro/audio/audio_plugin.hpp>
#include <hierro/core/app.hpp>
#include <hierro/core/debug_panel.hpp>
#include <hierro/core/input.hpp>
#include <hierro/core/plugin_group.hpp>
#include <hierro/core/status.hpp>
#include <hierro/core/time.hpp>
#include <hierro/hierro.hpp>
#include <hierro/render/render_plugin.hpp>
#include <hierro/render/shader_hot_reload_plugin.hpp>
#include <hierro/physics2d.hpp>
#include <hierro/scene2d.hpp>
#include <hierro/ui/ui_render_plugin.hpp>
#if PHANTASMARIA_HAS_DEBUG_UI
  #include <hierro/debug/debug_overlay_plugin.hpp>
#endif

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

struct CaptureRequest {
  std::string path;
  int frame = 300;
};

struct CaptureImage {
  hierro::ImageId id {};
};

struct DemoState {
  std::string warp_tag;
  std::size_t warp_index = 0;
};

hierro::Key key_for_letter(char value) {
  if (value < 'a' || value > 'z') {
    return hierro::Key::Unknown;
  }
  return static_cast<hierro::Key>(static_cast<uint16_t>(hierro::Key::A) + (value - 'a'));
}

// Allocates a normal graph image before PostProcess/UiRenderPlugin build. The
// capture build redirects both plugins to this image, so the same code path can
// be read back in headless mode or inspected in a windowed build.
class CaptureTargetPlugin final: public hierro::Plugin {
public:
  std::string_view name() const override {
    return "phantasmaria_capture_target";
  }

  std::vector<hierro::PluginId> requires_plugins() const override {
    return { hierro::plugin_id<hierro::RenderPlugin>() };
  }

  hierro::Status build(hierro::App& app) override {
    auto* render = app.world().try_resource<hierro::RenderDevice>();
    if (!render) {
      return hierro::FailedPrecondition("capture target requires RenderDevice");
    }
    auto& image = app.world().ensure_resource<CaptureImage>();
    image.id = render->graph().add_color_target(
      hierro::Format::eR8G8B8A8Srgb,
      hierro::Extent2D { 1600, 900 }
    );
    render->graph().bind_image("capture.final", image.id);
    return hierro::Ok();
  }
};

void write_ppm(const hierro::Snapshot& snapshot, const std::string& path) {
  std::ofstream output(path, std::ios::binary);
  if (!output) {
    return;
  }
  output << "P6\n" << snapshot.width << ' ' << snapshot.height << "\n255\n";
  const bool bgra = snapshot.format == hierro::Format::eB8G8R8A8Unorm
    || snapshot.format == hierro::Format::eB8G8R8A8Srgb;
  for (std::size_t i = 0; i + 3 < snapshot.pixels.size(); i += 4) {
    const auto r = snapshot.pixels[i + (bgra ? 2 : 0)];
    const auto g = snapshot.pixels[i + 1];
    const auto b = snapshot.pixels[i + (bgra ? 0 : 2)];
    output.put(static_cast<char>(r));
    output.put(static_cast<char>(g));
    output.put(static_cast<char>(b));
  }
}

// Registered last so its systems run after InputPlugin/TimePlugin and the
// capture readback happens after every other Last-stage system.
class CapturePlugin final: public hierro::Plugin {
public:
  CapturePlugin(
    CaptureRequest request,
    bool demo,
    bool debug_ui,
    bool demo_warp,
    bool demo_wave,
    bool demo_reset
  ) :
    request_(std::move(request)),
    demo_(demo),
    debug_ui_(debug_ui),
    demo_warp_(demo_warp),
    demo_wave_(demo_wave),
    demo_reset_(demo_reset) {}

  std::string_view name() const override {
    return "phantasmaria_capture";
  }

  hierro::Status build(hierro::App& app) override {
    app.world().insert_resource<CaptureRequest>(this->request_);
    app.add_system(hierro::Stage::First, [](hierro::World& world) {
      if (auto* time = world.try_resource<hierro::Time>(); time) {
        time->delta_seconds = 1.f / 60.f;
      }
    });
    if (this->debug_ui_) {
      app.add_system(hierro::Stage::Startup, [](hierro::World& world) {
        world.ensure_resource<hierro::DebugOverlayState>().visible = true;
      });
    }

    if (this->demo_ || this->demo_wave_ || this->demo_reset_) {
      app.world().ensure_resource<DemoState>();
      app.add_system(hierro::Stage::PreUpdate, [this](hierro::World& world) {
        auto* time = world.try_resource<hierro::Time>();
        auto* input = world.try_resource<hierro::Input>();
        if (!time || !input) {
          return;
        }
        const auto frame = int(time->frame_count);
        const auto press = [input](hierro::Key key) {
          input->apply(hierro::KeyEvent { key, hierro::ButtonState::Pressed, false });
          input->apply(hierro::KeyEvent { key, hierro::ButtonState::Released, false });
        };
        if (this->demo_) {
        auto* demo_state = world.try_resource<DemoState>();
        if (frame == 6 && this->demo_warp_ && demo_state) {
          auto& registry = world.registry();
          for (const auto entity : registry.view<phantasmaria::TagEntity, phantasmaria::Enemy>()) {
            demo_state->warp_tag = registry.get<phantasmaria::TagEntity>(entity).text;
            break;
          }
        } else if (
          frame >= 7 && this->demo_warp_ && demo_state && !demo_state->warp_tag.empty()
          && demo_state->warp_index < demo_state->warp_tag.size()
        ) {
          press(key_for_letter(demo_state->warp_tag[demo_state->warp_index]));
          ++demo_state->warp_index;
        } else if (frame == 12) {
          press(hierro::Key::D);
        } else if (frame == 20) {
          press(hierro::Key::Space);
        } else if (frame == 30) {
          press(hierro::Key::LeftShift);
        } else if (frame == 34) {
          press(hierro::Key::Num2);
        } else if (frame == 40) {
          press(hierro::Key::Tab);
        } else if (frame >= 44 && frame % 3 == 0) {
          auto* session = world.try_resource<phantasmaria::ChantSession>();
          if (
            session && session->active && session->segment_index < 3
            && session->char_index
              < session->words[static_cast<std::size_t>(session->segment_index)].size()
          ) {
            const char letter = session->words[static_cast<std::size_t>(session->segment_index)]
                                  [session->char_index];
            press(key_for_letter(letter));
          }
        } else if (frame == 100) {
          press(hierro::Key::Space);
        }
        }
        if (this->demo_wave_ && frame == 150) {
          auto& registry = world.registry();
          std::vector<entt::entity> enemies;
          for (const auto entity : registry.view<phantasmaria::Enemy>()) {
            enemies.push_back(entity);
          }
          for (const auto entity : enemies) {
            phantasmaria::game::damage_enemy(world, entity, 9999.f, true);
          }
        }
        if (this->demo_reset_ && frame == 940) {
          press(hierro::Key::R);
        }
      });
    }

    app.add_system(hierro::Stage::Last, [](hierro::World& world) {
      auto* request = world.try_resource<CaptureRequest>();
      auto* time = world.try_resource<hierro::Time>();
      auto* render = world.try_resource<hierro::RenderDevice>();
      if (!request || !time || !render || int(time->frame_count) < request->frame) {
        return;
      }
      if (auto* registry = world.try_resource<hierro::DebugPanelRegistry>(); registry) {
        std::fprintf(stderr, "debug panels:");
        for (const auto& entry : registry->panels()) {
          std::fprintf(stderr, " [%s]", entry.title.c_str());
        }
        std::fprintf(stderr, "\n");
      }
      auto* capture_image = world.try_resource<CaptureImage>();
      hierro::StatusOr<hierro::Snapshot> snapshot = hierro::NotFound("no capture image");
      if (capture_image) {
        snapshot = render->renderer->snapshot(capture_image->id);
      }
      if (snapshot) {
        write_ppm(*snapshot, request->path);
        std::fprintf(
          stderr,
          "capture: wrote %s (%ux%u)\n",
          request->path.c_str(),
          snapshot->width,
          snapshot->height
        );
      } else {
        std::fprintf(
          stderr,
          "capture failed: %s: %s\n",
          hierro::to_string(snapshot.error().code),
          snapshot.error().message.c_str()
        );
      }
      world.send_event(hierro::AppExit {});
    });
    return hierro::Ok();
  }

private:
  CaptureRequest request_;
  bool demo_ = false;
  bool debug_ui_ = false;
  bool demo_warp_ = false;
  bool demo_wave_ = false;
  bool demo_reset_ = false;
};

} // namespace

int main(int argc, char** argv) {
  CaptureRequest capture;
  bool headless = false;
  bool demo = false;
  bool debug_ui = false;
  bool demo_warp = false;
  bool demo_wave = false;
  bool demo_reset = false;
  for (int i = 1; i < argc; ++i) {
    const std::string_view argument(argv[i]);
    if (argument.starts_with("--capture=")) {
      capture.path = std::string(argument.substr(10));
    } else if (argument.starts_with("--frames=")) {
      capture.frame = std::atoi(std::string(argument.substr(9)).c_str());
    } else if (argument == "--headless") {
      headless = true;
    } else if (argument == "--demo") {
      demo = true;
    } else if (argument == "--debug-ui") {
      debug_ui = true;
    } else if (argument == "--demo-warp") {
      demo_warp = true;
    } else if (argument == "--demo-wave") {
      demo_wave = true;
    } else if (argument == "--demo-reset") {
      demo_reset = true;
    }
  }

  const hierro::ImageId output_target = capture.path.empty()
    ? hierro::SWAPCHAIN_ID
    : hierro::ImageId { 1 };

  hierro::App app;
  app.add_plugins(hierro::MinimalPlugins {})
    .add_plugin<hierro::ShaderHotReloadPlugin>();
  if (!headless) {
    app.add_plugin<hierro::WindowPlugin>(
      hierro::WindowConfig {
        .width = 1600,
        .height = 900,
        .title = "Phantasmaria",
      }
    );
  }
  app.add_plugin<hierro::RenderPlugin>(
    hierro::RenderConfig {
      .width = 1600,
      .height = 900,
      .headless_format = hierro::Format::eR8G8B8A8Srgb,
    }
  );
  if (!capture.path.empty()) {
    // Add the fixed readback target before Sprite2d's HDR target so ImageId 1
    // remains the stable output used by PostProcess2d and the UI overlay.
    app.add_plugin<CaptureTargetPlugin>();
  }
  app.add_plugin<hierro::Sprite2dPlugin>(
    hierro::Sprite2dConfig {
      .target = output_target,
      .clear_color = { 0.015f, 0.004f, 0.04f, 1.f },
      .hdr_target = true,
    }
  );
  app.add_plugin<hierro::Material2dPlugin<phantasmaria::TowerBgMaterial>>(
    output_target,
    glm::vec4 { 0.008f, 0.012f, 0.028f, 1.f },
    hierro::Material2dLayer::Background
  );
  app.add_plugin<hierro::Material2dPlugin<phantasmaria::AtmosphereFgMaterial>>(
    output_target,
    glm::vec4 { 0.f, 0.f, 0.f, 0.f },
    hierro::Material2dLayer::Foreground
  );
  app.add_plugin<phantasmaria::ManaFieldPlugin>();
  app.add_plugin<hierro::Physics2dPlugin>(
    hierro::Physics2dConfig {
      .gravity = { 0.f, 1500.f },
      .pixels_per_meter = 32.f,
      .substep_count = 4,
    }
  );
  app.add_plugin<hierro::PostProcess2dPlugin>(
    hierro::PostProcess2dConfig {
      .target = output_target,
      .shader_path = "shaders/phantasmaria_post_2d.spv",
    }
  );
  app.add_plugin<hierro::UiRenderPlugin>(
    hierro::UiRenderConfig {
      .target = output_target,
      .blur_input_name = "scene2d.hdr",
      .blur_fallback_input_name = "scene2d.hdr",
    }
  );
#if PHANTASMARIA_HAS_DEBUG_UI
  app.add_plugin<hierro::DebugOverlayPlugin>();
#endif
  app.add_plugin<hierro::AudioPlugin>();

  app.add_plugin<phantasmaria::ArenaPlugin>();
  app.add_plugin<phantasmaria::TowerBgPlugin>();
  app.add_plugin<phantasmaria::ManaPlugin>();
  app.add_plugin<phantasmaria::ParticlePlugin>();
  app.add_plugin<phantasmaria::TagPlugin>();
  app.add_plugin<phantasmaria::ChantPlugin>();
  app.add_plugin<phantasmaria::CombatPlugin>();
  app.add_plugin<phantasmaria::HudPlugin>();
  if (!capture.path.empty()) {
    app.add_plugin<CapturePlugin>(std::move(capture), demo, debug_ui, demo_warp, demo_wave, demo_reset);
  }

  EXIT_IF_ERROR(app.run());
  return 0;
}
