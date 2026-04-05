#include "phantasmaria/plugins/window.hpp"
#include <raylib.h>

namespace phantasmaria::plugin {
void Window::build(App& app) {
  app.add_systems(Stage::Startup, [](auto& registry) {
    Camera2D camera = {};
    camera.target = { 0, 0 };
    camera.offset = { 0, 0 };
    camera.rotation = 0.0f;
    camera.zoom = 1.0f;
    registry.ctx().template emplace<Camera2D>(camera);

    SetConfigFlags(FLAG_FULLSCREEN_MODE | FLAG_WINDOW_HIGHDPI);
    InitWindow(0, 0, "Phantasmaria");
    SetTargetFPS(0);
    SetExitKey(KEY_NULL); // disable esc as a quit key
    ToggleFullscreen();
  });

  app.add_systems(Stage::PreUpdate, [](auto& registry) {
    const float width = 1920.0f;
    const float height = 1080.0f;
    float scale =
      fminf((float)GetScreenWidth() / width, (float)GetScreenHeight() / height);
    auto& camera = registry.ctx().template get<Camera2D>();
    camera.zoom = scale;
  });

  app.add_systems(Stage::PreRender, [](auto& registry) {
    BeginDrawing();
    ClearBackground(BLACK);
    auto& camera = registry.ctx().template get<Camera2D>();
    BeginMode2D(camera);
  });

  app.add_systems(Stage::Render, [](auto& registry) { DrawFPS(10, 10); });

  app.add_systems(Stage::PostRender, [](auto& registry) {
    EndMode2D();
    EndDrawing();
  });
  app.add_systems(Stage::End, [](auto& registry) { CloseWindow(); });
};
} // namespace phantasmaria::plugin
