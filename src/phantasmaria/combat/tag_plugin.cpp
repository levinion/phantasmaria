#include "phantasmaria/combat/tag_plugin.hpp"

#include "phantasmaria/core/game_types.hpp"
#include "phantasmaria/core/game_util.hpp"
#include "phantasmaria/core/utils.hpp"

#include <hierro/core/app.hpp>
#include <hierro/core/input.hpp>
#include <hierro/core/time.hpp>
#include <hierro/core/world.hpp>

#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include <vector>

namespace phantasmaria {
namespace {

int tag_priority(TagKind kind) {
  switch (kind) {
    case TagKind::Enemy:
      return 0;
    case TagKind::Plant:
      return 1;
    case TagKind::Pillar:
      return 2;
  }
  return 3;
}

void assign_tags(hierro::World& world) {
  auto& registry = world.registry();
  const auto player_entity = game::find_player(world);
  glm::vec2 player_position { 0.f, 0.f };
  if (player_entity != entt::null) {
    if (auto* position = registry.try_get<Position2D>(player_entity); position) {
      player_position = { position->x, position->y };
    }
  }

  std::vector<entt::entity> candidates;
  for (const auto entity : registry.view<const TagEntity, const Position2D>()) {
    if (auto* enemy = registry.try_get<Enemy>(entity); enemy && enemy->dead) {
      continue;
    }
    candidates.push_back(entity);
  }
  std::sort(candidates.begin(), candidates.end(), [&](entt::entity a, entt::entity b) {
    const auto& tag_a = registry.get<TagEntity>(a);
    const auto& tag_b = registry.get<TagEntity>(b);
    const int priority_a = tag_priority(tag_a.kind);
    const int priority_b = tag_priority(tag_b.kind);
    if (priority_a != priority_b) {
      return priority_a < priority_b;
    }
    const auto& position_a = registry.get<Position2D>(a);
    const auto& position_b = registry.get<Position2D>(b);
    const float distance_a = game::length_squared(
      { position_a.x - player_position.x, position_a.y - player_position.y }
    );
    const float distance_b = game::length_squared(
      { position_b.x - player_position.x, position_b.y - player_position.y }
    );
    if (distance_a != distance_b) {
      return distance_a < distance_b;
    }
    return entt::to_integral(a) < entt::to_integral(b);
  });

  auto& assignment = world.ensure_resource<TagAssignment>();
  bool changed = assignment.order.size() != candidates.size();
  if (!changed) {
    for (std::size_t i = 0; i < candidates.size(); ++i) {
      if (assignment.order[i] != candidates[i]) {
        changed = true;
        break;
      }
      if (registry.get<TagEntity>(candidates[i]).text.empty()) {
        changed = true;
        break;
      }
    }
  }
  if (!changed) {
    return;
  }
  assignment.order = candidates;
  for (std::size_t i = 0; i < candidates.size(); ++i) {
    auto& tag = registry.get<TagEntity>(candidates[i]);
    tag.text = utils::get_tag(i, candidates.size());
  }
}

void process_tag_input(hierro::World& world) {
  auto* input = world.try_resource<hierro::Input>();
  auto& assignment = world.ensure_resource<TagAssignment>();
  auto* session = world.try_resource<ChantSession>();
  auto* wave = world.try_resource<WaveState>();
  if (!input || (session && session->active) || (wave && wave->game_over)) {
    assignment.buffer.clear();
    return;
  }
  const auto player_entity = game::find_player(world);
  if (player_entity == entt::null) {
    return;
  }
  auto* player = world.registry().try_get<Player>(player_entity);
  if (!player || player->dead) {
    assignment.buffer.clear();
    return;
  }

  if (input->just_pressed(hierro::Key::Backspace) && !assignment.buffer.empty()) {
    assignment.buffer.pop_back();
    assignment.pulse = 0.18f;
  }
  if (input->just_pressed(hierro::Key::Escape)) {
    assignment.buffer.clear();
  }

  constexpr std::array<std::pair<hierro::Key, char>, 6> keys = {
    std::pair { hierro::Key::F, 'f' },
    std::pair { hierro::Key::G, 'g' },
    std::pair { hierro::Key::H, 'h' },
    std::pair { hierro::Key::J, 'j' },
    std::pair { hierro::Key::K, 'k' },
    std::pair { hierro::Key::L, 'l' },
  };
  for (const auto& [key, character] : keys) {
    if (!input->just_pressed(key)) {
      continue;
    }
    assignment.buffer.push_back(character);
    assignment.pulse = 0.28f;
    bool prefix = false;
    entt::entity exact = entt::null;
    for (const auto entity : assignment.order) {
      const auto& tag = world.registry().get<TagEntity>(entity);
      if (tag.text == assignment.buffer) {
        exact = entity;
        prefix = true;
        break;
      }
      if (tag.text.starts_with(assignment.buffer)) {
        prefix = true;
      }
    }
    if (exact != entt::null) {
      assignment.last_target = exact;
      game::warp_to_tag(world, exact);
      assignment.buffer.clear();
      return;
    }
    if (!prefix) {
      assignment.buffer.clear();
      play_sfx(world, Sfx::Error, 0.32f);
      return;
    }
  }
}

} // namespace

std::string_view TagPlugin::name() const {
  return "phantasmaria_tags";
}

hierro::Status TagPlugin::build(hierro::App& app) {
  app.world().ensure_resource<TagAssignment>();
  app.add_system(hierro::Stage::Update, [](hierro::World& world) {
    assign_tags(world);
    process_tag_input(world);
    if (auto* assignment = world.try_resource<TagAssignment>(); assignment) {
      if (auto* time = world.try_resource<hierro::Time>()) {
        assignment->pulse = std::max(
          0.f,
          assignment->pulse - std::max(time->delta_seconds, 0.f) * 2.5f
        );
      }
    }
  });
  return hierro::Ok();
}

} // namespace phantasmaria
