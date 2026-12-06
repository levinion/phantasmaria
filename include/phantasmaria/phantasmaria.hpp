#pragma once

#include <raylib.h>
#include <entt/entity/fwd.hpp>
#include <entt/entt.hpp>
#include <magic_enum/magic_enum.hpp>

namespace phantasmaria {

enum class Stage : size_t {
  Startup,
  Update,
  PreUpdate,
  PostUpdate,
  Render,
  PreRender,
  PostRender,
  PreOverlay,
  Overlay,
  PostOverlay,
  End,
  __COUNT__
};

class App;

template<typename T>
concept IsPlugin = requires(T t, App& app) {
  { t.build(app) } -> std::same_as<void>;
};

using Callback = void (*)(entt::registry&);

template<typename T>
concept IsCallback = std::convertible_to<T, Callback>;

class App {
public:
  void run() {
    entt::registry registry;
    startup(registry);
    while (!WindowShouldClose()) {
      pre_update(registry);
      update(registry);
      post_update(registry);
      pre_render(registry);
      render(registry);
      post_render(registry);
      pre_overlay(registry);
      overlay(registry);
      post_overlay(registry);
    }
    end(registry);
  }

  template<IsCallback... T>
  void add_systems(Stage stage, T&&... callbacks) {
    auto& queue = this->schedules[static_cast<size_t>(stage)];
    queue.reserve(queue.size() + sizeof...(T));
    (queue.emplace_back(std::forward<T>(callbacks)), ...);
  }

  template<IsPlugin... T>
  void add_plugins() {
    (T {}.build(*this), ...);
  }

private:
  void startup(entt::registry& registry) {
    for (auto& callback :
         this->schedules[static_cast<size_t>(Stage::Startup)]) {
      callback(registry);
    }
  }

  void update(entt::registry& registry) {
    for (auto& callback : this->schedules[static_cast<size_t>(Stage::Update)]) {
      callback(registry);
    }
  }

  void render(entt::registry& registry) {
    for (auto& callback : this->schedules[static_cast<size_t>(Stage::Render)]) {
      callback(registry);
    }
  }

  void overlay(entt::registry& registry) {
    for (auto& callback :
         this->schedules[static_cast<size_t>(Stage::Overlay)]) {
      callback(registry);
    }
  }

  void pre_render(entt::registry& registry) {
    for (auto& callback :
         this->schedules[static_cast<size_t>(Stage::PreRender)]) {
      callback(registry);
    }
  }

  void post_render(entt::registry& registry) {
    for (auto& callback :
         this->schedules[static_cast<size_t>(Stage::PostRender)]) {
      callback(registry);
    }
  }

  void pre_update(entt::registry& registry) {
    for (auto& callback :
         this->schedules[static_cast<size_t>(Stage::PreUpdate)]) {
      callback(registry);
    }
  }

  void post_update(entt::registry& registry) {
    for (auto& callback :
         this->schedules[static_cast<size_t>(Stage::PostUpdate)]) {
      callback(registry);
    }
  }

  void pre_overlay(entt::registry& registry) {
    for (auto& callback :
         this->schedules[static_cast<size_t>(Stage::PreOverlay)]) {
      callback(registry);
    }
  }

  void post_overlay(entt::registry& registry) {
    for (auto& callback :
         this->schedules[static_cast<size_t>(Stage::PostOverlay)]) {
      callback(registry);
    }
  }

  void end(entt::registry& registry) {
    for (auto& callback : this->schedules[static_cast<size_t>(Stage::End)]) {
      callback(registry);
    }
  }

  std::array<std::vector<Callback>, static_cast<int>(Stage::__COUNT__)>
    schedules;
};

} // namespace phantasmaria
