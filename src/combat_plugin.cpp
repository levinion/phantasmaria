#include "phantasmaria/combat_plugin.hpp"

#include "phantasmaria/game_types.hpp"
#include "phantasmaria/game_util.hpp"

#include <hierro/core/app.hpp>
#include <hierro/core/input.hpp>
#include <hierro/core/time.hpp>
#include <hierro/core/world.hpp>
#include <hierro/scene/components.hpp>
#include <hierro/scene/gizmos_3d_plugin.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace phantasmaria {
namespace {

constexpr float kPlayerFlashDistance = 3.45f;
constexpr float kPlayerFlashCost = 2.6f;
constexpr float kPlayerSwordRange = 3.55f;
constexpr float kPlayerParryWindow = 0.25f;

void spawn_player(hierro::World& world) {
  auto* assets = world.try_resource<ArenaAssets>();
  if (!assets || !assets->player.valid()) {
    return;
  }
  if (game::find_player(world) != entt::null) {
    return;
  }
  const auto entity = world.spawn(
    Position2D { 0.f, 0.f },
    Velocity2D {},
    VisualHeight { 0.96f },
    VisualScale { 1.f },
    Facing2D { 0.f, false, 0.f },
    hierro::Transform::from_xyz(0.f, 0.96f, 0.f),
    hierro::MeshRenderer { assets->player, assets->player_mat, true },
    hierro::PointLight {
      .color = { 0.24f, 0.8f, 1.f },
      .intensity = 2.2f,
      .range = 5.8f,
    },
    PlayerTag {},
    Player {},
    PlayerMana {},
    ManaWell { .intensity = 6.8f, .capture_radius = 5.2f },
    game::make_inventory()
  );
  world.spawn(
    Position2D { 0.f, 0.f },
    Velocity2D {},
    VisualHeight { 0.055f },
    VisualScale { 0.78f },
    Facing2D { 0.f, true, 0.45f },
    hierro::Transform::from_xyz(0.f, 0.055f, 0.f),
    hierro::MeshRenderer { assets->torus, assets->ring_cyan, true },
    Follow2D { entity }
  );
  (void)entity;
}

void update_player_light(hierro::World& world, entt::entity player_entity, float time) {
  auto& registry = world.registry();
  auto* light = registry.try_get<hierro::PointLight>(player_entity);
  auto* player = registry.try_get<Player>(player_entity);
  if (!light || !player) {
    return;
  }
  const glm::vec3 pure { 0.24f, 0.8f, 1.f };
  const glm::vec3 corrupt { 1.f, 0.12f, 0.5f };
  light->color = glm::mix(pure, corrupt, player->corruption);
  light->intensity = 2.1f + std::sin(time * 3.1f) * 0.35f + player->corruption * 1.3f;
}

void tick_player_timers(hierro::World& world) {
  auto* time = world.try_resource<hierro::Time>();
  if (!time) {
    return;
  }
  const float dt = std::max(time->delta_seconds, 0.f);
  auto& registry = world.registry();
  const auto player_entity = game::find_player(world);
  if (player_entity == entt::null) {
    return;
  }
  auto* player = registry.try_get<Player>(player_entity);
  auto* inventory = registry.try_get<Inventory>(player_entity);
  if (!player) {
    return;
  }
  player->invulnerability = std::max(0.f, player->invulnerability - dt);
  player->flash_cooldown = std::max(0.f, player->flash_cooldown - dt);
  player->sword_cooldown = std::max(0.f, player->sword_cooldown - dt);
  player->parry_timer = std::max(0.f, player->parry_timer - dt);
  player->low_mana_flash = std::max(0.f, player->low_mana_flash - dt);
  if (auto* facing = registry.try_get<Facing2D>(player_entity); facing) {
    facing->radians = player->facing;
  }
  if (inventory) {
    for (auto& weapon : inventory->slots) {
      if (!weapon.broken || weapon.repair_timer <= 0.f) {
        continue;
      }
      weapon.repair_timer = std::max(0.f, weapon.repair_timer - dt);
      if (weapon.repair_timer <= 0.f) {
        weapon.broken = false;
        weapon.durability = weapon.max_durability * 0.42f;
        if (auto* wave = world.try_resource<WaveState>(); wave) {
          wave->sub_banner = game::format("%s REFORGED", game::weapon_name(weapon.kind));
          wave->banner_timer = std::max(wave->banner_timer, 1.4f);
        }
      }
    }
  }
  update_player_light(world, player_entity, float(time->elapsed_seconds));
}

void flash_player(hierro::World& world, glm::vec2 direction) {
  auto& registry = world.registry();
  const auto player_entity = game::find_player(world);
  if (player_entity == entt::null) {
    return;
  }
  auto* player = registry.try_get<Player>(player_entity);
  auto* position = registry.try_get<Position2D>(player_entity);
  auto* velocity = registry.try_get<Velocity2D>(player_entity);
  auto* mana = registry.try_get<PlayerMana>(player_entity);
  if (!player || !position || !velocity || !mana || player->dead) {
    return;
  }
  if (player->flash_cooldown > 0.f) {
    return;
  }
  if (mana->available + 1e-3f < kPlayerFlashCost) {
    player->low_mana_flash = 0.7f;
    play_sfx(world, Sfx::Error, 0.4f);
    return;
  }
  const auto normalized = game::safe_normalize(direction);
  const glm::vec2 old_position { position->x, position->y };
  position->x += normalized.x * kPlayerFlashDistance;
  position->y += normalized.y * kPlayerFlashDistance;
  game::clamp_to_arena(*position);
  velocity->vx = 0.f;
  velocity->vy = 0.f;
  player->facing = std::atan2(normalized.y, normalized.x);
  player->invulnerability = std::max(player->invulnerability, 0.15f);
  player->flash_cooldown = 0.075f;
  (void)game::consume_mana(world, old_position, 5.2f, kPlayerFlashCost);

  const glm::vec2 landing { position->x, position->y };
  for (int i = 0; i < 6; ++i) {
    const float t = float(i) / 5.f;
    const glm::vec2 point = old_position + (landing - old_position) * t;
    game::add_line(
      world,
      { point.x, 0.9f + std::sin(t * 4.f) * 0.2f, point.y },
      { point.x, 0.2f, point.y },
      { 0.35f, 0.9f, 1.f, 0.55f },
      0.22f + t * 0.12f
    );
  }
  game::add_ring(world, old_position, 0.18f, 0.2f, 1.25f, { 0.4f, 0.95f, 1.f, 0.65f }, 0.24f);
  game::add_ring(world, landing, 0.18f, 0.2f, 1.6f, { 0.65f, 1.f, 1.f, 0.7f }, 0.28f);
  play_sfx(world, Sfx::Flash, 0.55f);
}

void sword_attack(hierro::World& world) {
  auto& registry = world.registry();
  const auto player_entity = game::find_player(world);
  if (player_entity == entt::null) {
    return;
  }
  auto* player = registry.try_get<Player>(player_entity);
  auto* position = registry.try_get<Position2D>(player_entity);
  auto* inventory = registry.try_get<Inventory>(player_entity);
  if (!player || !position || !inventory || player->dead) {
    return;
  }
  auto& weapon = inventory->slots[static_cast<std::size_t>(inventory->active)];
  if (weapon.broken) {
    play_sfx(world, Sfx::Error, 0.5f);
    return;
  }
  if (player->sword_cooldown > 0.f) {
    return;
  }
  const glm::vec2 center { position->x, position->y };
  const auto target = game::nearest_enemy(world, center, 8.f);
  float facing = player->facing;
  if (target != entt::null) {
    const auto& target_position = registry.get<Position2D>(target);
    facing = std::atan2(
      target_position.y - center.y,
      target_position.x - center.x
    );
  }
  player->facing = facing;
  player->sword_cooldown = 0.27f;
  const float cos_half_arc = std::cos(glm::radians(70.f));
  std::vector<entt::entity> targets;
  for (const auto enemy_entity : registry.view<const Enemy, const Position2D>()) {
    const auto& enemy = registry.get<Enemy>(enemy_entity);
    if (enemy.dead) {
      continue;
    }
    const auto& enemy_position = registry.get<Position2D>(enemy_entity);
    const glm::vec2 delta { enemy_position.x - center.x, enemy_position.y - center.y };
    const float distance = std::sqrt(game::length_squared(delta));
    if (distance > kPlayerSwordRange) {
      continue;
    }
    const glm::vec2 direction = game::safe_normalize(delta);
    const glm::vec2 facing_vector { std::cos(facing), std::sin(facing) };
    if (glm::dot(direction, facing_vector) < cos_half_arc) {
      continue;
    }
    targets.push_back(enemy_entity);
  }
  for (const auto enemy_entity : targets) {
    game::damage_enemy(world, enemy_entity, 18.f + weapon.power * 8.f, true);
    if (auto* enemy = registry.try_get<Enemy>(enemy_entity); enemy) {
      enemy->stun = std::max(enemy->stun, 0.32f);
    }
    game::add_ring(
      world,
      { registry.get<Position2D>(enemy_entity).x, registry.get<Position2D>(enemy_entity).y },
      0.7f,
      0.2f,
      1.1f,
      { 1.f, 0.85f, 0.5f, 0.7f },
      0.2f
    );
  }
  (void)game::damage_weapon(world, *inventory, inventory->active, 1.8f);
  game::add_arc(
    world,
    center,
    0.82f,
    facing,
    kPlayerSwordRange * 0.92f,
    glm::radians(74.f),
    { 0.7f, 0.95f, 1.f, 0.85f },
    0.16f
  );
  game::add_line(
    world,
    { center.x, 0.8f, center.y },
    { center.x + std::cos(facing) * 2.8f, 0.9f, center.y + std::sin(facing) * 2.8f },
    { 0.8f, 1.f, 1.f, 0.75f },
    0.16f
  );
  play_sfx(world, Sfx::Sword, 0.62f);
  game::add_shake(world, 0.1f);
}

void start_parry(hierro::World& world) {
  auto& registry = world.registry();
  const auto player_entity = game::find_player(world);
  if (player_entity == entt::null) {
    return;
  }
  auto* player = registry.try_get<Player>(player_entity);
  auto* inventory = registry.try_get<Inventory>(player_entity);
  auto* position = registry.try_get<Position2D>(player_entity);
  if (!player || !inventory || !position || player->dead) {
    return;
  }
  const auto& weapon = inventory->slots[static_cast<std::size_t>(inventory->active)];
  if (weapon.broken) {
    play_sfx(world, Sfx::Error, 0.45f);
    return;
  }
  player->parry_timer = kPlayerParryWindow;
  game::add_ring(
    world,
    { position->x, position->y },
    0.6f,
    0.3f,
    2.2f,
    { 0.5f, 0.9f, 1.f, 0.7f },
    0.2f
  );
  play_sfx(world, Sfx::ParryReady, 0.28f);
}

void process_player_actions(hierro::World& world) {
  auto* input = world.try_resource<hierro::Input>();
  auto* wave = world.try_resource<WaveState>();
  auto* session = world.try_resource<ChantSession>();
  if (!input) {
    return;
  }
  const auto player_entity = game::find_player(world);
  if (player_entity == entt::null) {
    return;
  }
  auto& registry = world.registry();
  auto* player = registry.try_get<Player>(player_entity);
  if (!player || player->dead || (wave && wave->game_over)) {
    return;
  }
  if (session && (session->active || session->action_lock > 0.f)) {
    return;
  }

  if (
    input->just_pressed(hierro::Key::Num1) || input->just_pressed(hierro::Key::Num2)
    || input->just_pressed(hierro::Key::Num3)
  ) {
    auto* inventory = registry.try_get<Inventory>(player_entity);
    if (inventory) {
      if (input->just_pressed(hierro::Key::Num1)) {
        inventory->active = 0;
      } else if (input->just_pressed(hierro::Key::Num2)) {
        inventory->active = 1;
      } else {
        inventory->active = 2;
      }
      play_sfx(world, chant_tone(2 + inventory->active * 3), 0.28f);
      const auto& weapon = inventory->slots[static_cast<std::size_t>(inventory->active)];
      if (weapon.broken) {
        play_sfx(world, Sfx::Error, 0.45f);
      }
    }
  }

  glm::vec2 flash_direction { 0.f, 0.f };
  if (input->just_pressed(hierro::Key::W) || input->just_pressed(hierro::Key::Up)) {
    flash_direction.y -= 1.f;
  }
  if (input->just_pressed(hierro::Key::S) || input->just_pressed(hierro::Key::Down)) {
    flash_direction.y += 1.f;
  }
  if (input->just_pressed(hierro::Key::A) || input->just_pressed(hierro::Key::Left)) {
    flash_direction.x -= 1.f;
  }
  if (input->just_pressed(hierro::Key::D) || input->just_pressed(hierro::Key::Right)) {
    flash_direction.x += 1.f;
  }
  if (game::length_squared(flash_direction) > 0.f) {
    flash_player(world, flash_direction);
  }

  if (input->just_pressed(hierro::Key::Space)) {
    sword_attack(world);
  }
  if (
    input->just_pressed(hierro::Key::LeftShift)
    || input->just_pressed(hierro::Key::RightShift)
  ) {
    start_parry(world);
  }
}

void draw_cast_ring(
  hierro::World& world,
  const Position2D& position,
  const Enemy& enemy
) {
  auto* gizmos = world.try_resource<hierro::Gizmos3d>();
  if (!gizmos) {
    return;
  }
  const float y = 3.18f;
  const float radius = 0.48f + 0.12f * float(std::max(1, enemy.cast_tier));
  const glm::vec4 color = enemy.cast_tier >= 2 ? glm::vec4(1.f, 0.62f, 0.18f, 0.95f)
                                               : glm::vec4(0.9f, 0.22f, 1.f, 0.95f);
  constexpr int segments = 32;
  glm::vec3 previous {
    position.x + radius, y, position.y,
  };
  for (int i = 1; i <= segments; ++i) {
    const float angle = game::kTau * float(i) / float(segments);
    const glm::vec3 current {
      position.x + std::cos(angle) * radius,
      y,
      position.y + std::sin(angle) * radius,
    };
    const float fraction = float(i) / float(segments);
    auto faded = color;
    faded.a *= fraction <= std::clamp(enemy.cast_progress, 0.f, 1.f) ? 1.f : 0.16f;
    gizmos->line(previous, current, faded);
    previous = current;
  }
  // Tier II gets a second orbit to read at a glance.
  if (enemy.cast_tier >= 2) {
    previous = { position.x + radius * 1.45f, y + 0.08f, position.y };
    for (int i = 1; i <= segments; ++i) {
      const float angle = -game::kTau * float(i) / float(segments);
      const glm::vec3 current {
        position.x + std::cos(angle) * radius * 1.45f,
        y + 0.08f,
        position.y + std::sin(angle) * radius * 1.45f,
      };
      gizmos->line(previous, current, glm::vec4(color.x, color.y, color.z, 0.32f));
      previous = current;
    }
  }
}

void update_enemy_light(hierro::World& world, entt::entity entity, const Enemy& enemy) {
  auto* light = world.registry().try_get<hierro::PointLight>(entity);
  if (!light) {
    return;
  }
  if (enemy.kind == EnemyKind::Striker) {
    light->color = { 1.f, 0.16f, 0.05f };
    light->intensity = enemy.state == EnemyState::Windup ? 6.5f
      : (enemy.state == EnemyState::Dash ? 3.4f : 1.2f);
  } else {
    light->color = enemy.state == EnemyState::Cast ? glm::vec3(0.92f, 0.2f, 1.f)
                                                   : glm::vec3(0.55f, 0.17f, 1.f);
    light->intensity = enemy.state == EnemyState::Cast ? 7.5f : 2.4f;
  }
}

void cast_enemy_spell(hierro::World& world, entt::entity caster, const Enemy& enemy, int wave) {
  auto& registry = world.registry();
  const auto& position = registry.get<Position2D>(caster);
  const auto player_entity = game::find_player(world);
  if (player_entity == entt::null) {
    return;
  }
  const auto& player_position = registry.get<Position2D>(player_entity);
  const glm::vec2 direction = game::safe_normalize(
    { player_position.x - position.x, player_position.y - position.y }
  );
  const int tier = std::max(1, enemy.cast_tier);
  const float power = 20.f + float(wave) * 3.f + float(tier) * 12.f;
  const auto projectile = game::spawn_spell(
    world,
    false,
    { position.x + direction.x * 0.8f, position.y + direction.y * 0.8f },
    direction,
    Element::Void,
    tier,
    power,
    false,
    tier >= 2,
    false
  );
  if (projectile != entt::null) {
    if (auto* spell = registry.try_get<SpellProjectile>(projectile); spell) {
      spell->source = caster;
    }
  }
  game::add_ring(world, { position.x, position.y }, 0.8f, 0.4f, 2.4f, { 0.85f, 0.2f, 1.f, 0.8f }, 0.28f);
  play_sfx(world, Sfx::SpellHit, 0.4f);
}

void separate_enemies(hierro::World& world) {
  auto& registry = world.registry();
  auto view = registry.view<Enemy, Position2D>();
  std::vector<entt::entity> entities;
  for (const auto entity : view) {
    if (!registry.get<Enemy>(entity).dead) {
      entities.push_back(entity);
    }
  }
  for (std::size_t i = 0; i < entities.size(); ++i) {
    auto& a = registry.get<Position2D>(entities[i]);
    for (std::size_t j = i + 1; j < entities.size(); ++j) {
      auto& b = registry.get<Position2D>(entities[j]);
      glm::vec2 delta { b.x - a.x, b.y - a.y };
      const float distance_sq = game::length_squared(delta);
      constexpr float min_distance = 1.25f;
      if (distance_sq > min_distance * min_distance || distance_sq < 1e-6f) {
        continue;
      }
      const float distance = std::sqrt(distance_sq);
      const glm::vec2 push = delta / distance * (min_distance - distance) * 0.5f;
      a.x -= push.x;
      a.y -= push.y;
      b.x += push.x;
      b.y += push.y;
    }
    game::clamp_to_arena(a, 1.f);
  }
}

void step_enemy_ai(hierro::World& world) {
  auto* time = world.try_resource<hierro::Time>();
  auto* wave = world.try_resource<WaveState>();
  if (!time || (wave && wave->game_over)) {
    return;
  }
  const auto player_entity = game::find_player(world);
  if (player_entity == entt::null) {
    return;
  }
  auto& registry = world.registry();
  auto* player = registry.try_get<Player>(player_entity);
  auto* player_position = registry.try_get<Position2D>(player_entity);
  if (!player || !player_position || player->dead) {
    return;
  }
  const float dt = std::max(time->delta_seconds, 0.f);
  const int wave_number = wave ? wave->wave : 1;

  // Snapshot the enemies: spawning a caster projectile adds components to the
  // shared Position2D/Velocity2D/Facing2D pools and must not invalidate the
  // entity iteration set. Position values are kept locally and committed after
  // any possible structural change.
  std::vector<entt::entity> enemies;
  for (const auto entity : registry.view<Enemy>()) {
    enemies.push_back(entity);
  }
  for (const auto entity : enemies) {
    auto* enemy_ptr = registry.try_get<Enemy>(entity);
    auto* position_ptr = registry.try_get<Position2D>(entity);
    auto* velocity_ptr = registry.try_get<Velocity2D>(entity);
    auto* facing_ptr = registry.try_get<Facing2D>(entity);
    if (!enemy_ptr || !position_ptr || !velocity_ptr || !facing_ptr) {
      continue;
    }
    Enemy& enemy = *enemy_ptr;
    if (enemy.dead) {
      continue;
    }
    glm::vec2 position { position_ptr->x, position_ptr->y };
    glm::vec2 velocity { velocity_ptr->vx, velocity_ptr->vy };
    float facing_radians = facing_ptr->radians;
    const auto commit = [&] {
      auto* final_position = registry.try_get<Position2D>(entity);
      auto* final_velocity = registry.try_get<Velocity2D>(entity);
      auto* final_facing = registry.try_get<Facing2D>(entity);
      if (final_position) {
        final_position->x = position.x;
        final_position->y = position.y;
      }
      if (final_velocity) {
        final_velocity->vx = velocity.x;
        final_velocity->vy = velocity.y;
      }
      if (final_facing) {
        final_facing->radians = facing_radians;
      }
    };

    if (enemy.stun > 0.f) {
      enemy.stun = std::max(0.f, enemy.stun - dt);
      enemy.state = EnemyState::Stunned;
      velocity = {};
      commit();
      update_enemy_light(world, entity, enemy);
      if (enemy.stun <= 0.f) {
        enemy.state = EnemyState::Approach;
        enemy.timer = 0.f;
      }
      continue;
    }

    const glm::vec2 to_player {
      player_position->x - position.x,
      player_position->y - position.y,
    };
    const float distance = std::sqrt(game::length_squared(to_player));
    const glm::vec2 direction = game::safe_normalize(to_player);
    enemy.facing = std::atan2(direction.y, direction.x);
    facing_radians = enemy.facing;

    if (enemy.kind == EnemyKind::Striker) {
      switch (enemy.state) {
        case EnemyState::Approach: {
          if (distance > 2.15f) {
            velocity = direction * enemy.speed;
            position += velocity * dt;
          } else {
            velocity = {};
            enemy.state = EnemyState::Windup;
            enemy.timer = 0.72f;
          }
          break;
        }
        case EnemyState::Windup: {
          enemy.timer -= dt;
          velocity = {};
          if (enemy.timer <= 0.f) {
            enemy.state = EnemyState::Dash;
            enemy.timer = 0.33f;
            enemy.dash_direction = direction;
            enemy.dash_hit = false;
            play_sfx(world, Sfx::Sword, 0.22f);
          }
          break;
        }
        case EnemyState::Dash: {
          enemy.timer -= dt;
          velocity = enemy.dash_direction * 11.5f;
          position += velocity * dt;
          const float after_move = std::sqrt(game::length_squared(
            { player_position->x - position.x, player_position->y - position.y }
          ));
          if (!enemy.dash_hit && after_move < 1.25f) {
            enemy.dash_hit = true;
            game::damage_player(world, 13.f + float(wave_number) * 1.4f, false, entity);
          }
          if (enemy.state != EnemyState::Stunned && enemy.timer <= 0.f) {
            enemy.state = EnemyState::Recover;
            enemy.timer = 0.72f;
            velocity = {};
          }
          break;
        }
        case EnemyState::Recover: {
          enemy.timer -= dt;
          velocity = {};
          if (enemy.timer <= 0.f) {
            enemy.state = EnemyState::Approach;
          }
          break;
        }
        default:
          enemy.state = EnemyState::Approach;
          break;
      }
    } else {
      switch (enemy.state) {
        case EnemyState::Cast: {
          enemy.cast_progress += dt / (1.55f + 0.11f * float(wave_number));
          velocity = {};
          if (enemy.cast_progress >= 1.f) {
            cast_enemy_spell(world, entity, enemy, wave_number);
            enemy.state = EnemyState::Approach;
            enemy.cast_progress = 0.f;
            enemy.cast_tier = 0;
            enemy.attack_cooldown = 2.2f + game::rand01(world) * 1.7f;
          }
          break;
        }
        case EnemyState::Approach:
        default: {
          enemy.attack_cooldown = std::max(0.f, enemy.attack_cooldown - dt);
          if (distance > 10.5f) {
            velocity = direction * enemy.speed;
            position += velocity * dt;
          } else if (distance < 6.2f) {
            velocity = -direction * enemy.speed;
            position += velocity * dt;
          } else {
            const glm::vec2 strafe { -direction.y, direction.x };
            velocity = strafe * enemy.speed * 0.38f;
            position += velocity * dt;
          }
          if (enemy.attack_cooldown <= 0.f && distance < 22.f) {
            enemy.state = EnemyState::Cast;
            enemy.cast_progress = 0.f;
            enemy.cast_tier = 1 + ((wave_number >= 3 && game::rand01(world) < 0.55f) ? 1 : 0);
          }
          break;
        }
      }
    }
    position.x = game::clampf(position.x, -kArenaHalfX + 1.f, kArenaHalfX - 1.f);
    position.y = game::clampf(position.y, -kArenaHalfZ + 1.f, kArenaHalfZ - 1.f);
    commit();
    update_enemy_light(world, entity, enemy);
    if (enemy.kind == EnemyKind::Caster && enemy.state == EnemyState::Cast) {
      draw_cast_ring(world, Position2D { position.x, position.y }, enemy);
    }
  }
  separate_enemies(world);
}

float spell_radius(const SpellProjectile& projectile) {
  return projectile.radius;
}

void update_projectiles(hierro::World& world) {
  auto* time = world.try_resource<hierro::Time>();
  if (!time) {
    return;
  }
  const float dt = std::max(time->delta_seconds, 0.f);
  auto& registry = world.registry();
  std::vector<entt::entity> projectiles;
  for (const auto entity : registry.view<SpellProjectile, Position2D, Velocity2D>()) {
    auto& projectile = registry.get<SpellProjectile>(entity);
    if (projectile.dead) {
      continue;
    }
    auto& position = registry.get<Position2D>(entity);
    auto& velocity = registry.get<Velocity2D>(entity);
    position.x += velocity.vx * dt;
    position.y += velocity.vy * dt;
    projectile.life -= dt;
    if (
      projectile.life <= 0.f || position.x < -kArenaHalfX - 4.f
      || position.x > kArenaHalfX + 4.f || position.y < -kArenaHalfZ - 4.f
      || position.y > kArenaHalfZ + 4.f
    ) {
      projectile.dead = true;
    }
    projectiles.push_back(entity);
  }

  // Spell vs spell: resolve clashes before entity collisions.
  for (std::size_t i = 0; i < projectiles.size(); ++i) {
    const auto a_entity = projectiles[i];
    auto* a = registry.try_get<SpellProjectile>(a_entity);
    auto* a_position = registry.try_get<Position2D>(a_entity);
    if (!a || !a_position || a->dead) {
      continue;
    }
    for (std::size_t j = i + 1; j < projectiles.size(); ++j) {
      if (a->dead) {
        break;
      }
      const auto b_entity = projectiles[j];
      auto* b = registry.try_get<SpellProjectile>(b_entity);
      auto* b_position = registry.try_get<Position2D>(b_entity);
      if (!b || !b_position || b->dead || a->from_player == b->from_player) {
        continue;
      }
      const glm::vec2 delta { b_position->x - a_position->x, b_position->y - a_position->y };
      const float contact = spell_radius(*a) + spell_radius(*b) + 0.38f;
      if (game::length_squared(delta) > contact * contact) {
        continue;
      }
      const glm::vec2 impact {
        (a_position->x + b_position->x) * 0.5f,
        (a_position->y + b_position->y) * 0.5f,
      };
      const float a_power = a->power * game::element_advantage(a->element, b->element);
      const float b_power = b->power * game::element_advantage(b->element, a->element);
      if (a->tier == b->tier) {
        a->dead = true;
        b->dead = true;
        game::burst_mana(world, impact.x, impact.y, 24, 0.45f, 7.f, 1.8f);
        game::add_ring(world, impact, 0.8f, 0.3f, 4.f, { 0.9f, 0.8f, 1.f, 0.9f }, 0.5f);
        game::add_shake(world, 0.55f);
        play_sfx(world, Sfx::MagicBoom, 0.6f);
      } else if (a->tier > b->tier) {
        b->dead = true;
        a->power = std::max(0.f, a_power - b_power * 0.72f);
        if (a->power < 4.f) {
          a->dead = true;
        }
        game::burst_mana(world, impact.x, impact.y, 12, 0.35f, 5.f, 1.5f);
        game::add_ring(world, impact, 0.8f, 0.3f, 2.6f, { 0.8f, 0.95f, 1.f, 0.8f }, 0.32f);
        play_sfx(world, Sfx::SpellHit, 0.5f);
      } else {
        a->dead = true;
        b->power = std::max(0.f, b_power - a_power * 0.72f);
        if (b->power < 4.f) {
          b->dead = true;
        }
        game::burst_mana(world, impact.x, impact.y, 12, 0.6f, 5.f, 1.5f);
        game::add_ring(world, impact, 0.8f, 0.3f, 2.6f, { 1.f, 0.45f, 0.9f, 0.8f }, 0.32f);
        play_sfx(world, Sfx::SpellHit, 0.5f);
      }
    }
  }

  // Snapshot enemies before projectiles can spawn Verdant plants.
  std::vector<entt::entity> enemies;
  for (const auto entity : registry.view<const Enemy>()) {
    enemies.push_back(entity);
  }

  // Projectile vs enemies / player.
  for (const auto entity : projectiles) {
    auto* projectile = registry.try_get<SpellProjectile>(entity);
    auto* position_ptr = registry.try_get<Position2D>(entity);
    if (!projectile || !position_ptr || projectile->dead) {
      continue;
    }
    const glm::vec2 projectile_position { position_ptr->x, position_ptr->y };
    if (projectile->from_player) {
      for (const auto enemy_entity : enemies) {
        auto* enemy_ptr = registry.try_get<Enemy>(enemy_entity);
        auto* enemy_position_ptr = registry.try_get<Position2D>(enemy_entity);
        if (!enemy_ptr || !enemy_position_ptr) {
          continue;
        }
        if (projectile->dead) {
          break;
        }
        const auto& enemy = *enemy_ptr;
        if (enemy.dead || projectile->has_hit(enemy_entity)) {
          continue;
        }
        const auto& enemy_position = *enemy_position_ptr;
        const float contact = spell_radius(*projectile) + 0.78f;
        if (
          game::length_squared(
            { enemy_position.x - projectile_position.x, enemy_position.y - projectile_position.y }
          ) > contact * contact
        ) {
          continue;
        }
        const glm::vec2 impact { enemy_position.x, enemy_position.y };
        projectile->remember(enemy_entity);
        game::damage_enemy(world, enemy_entity, projectile->power, true);
        if (projectile->nova) {
          std::vector<entt::entity> splash;
          for (const auto other : enemies) {
            if (other == enemy_entity) {
              continue;
            }
            auto* other_position = registry.try_get<Position2D>(other);
            auto* other_enemy = registry.try_get<Enemy>(other);
            if (!other_position || !other_enemy || other_enemy->dead) {
              continue;
            }
            if (
              game::length_squared(
                { other_position->x - impact.x, other_position->y - impact.y }
              ) <= 4.2f * 4.2f
            ) {
              splash.push_back(other);
            }
          }
          for (const auto other : splash) {
            game::damage_enemy(world, other, projectile->power * 0.52f, true);
          }
          game::burst_mana(world, impact.x, impact.y, 18, 0.15f, 6.f, 1.6f);
          game::add_ring(world, impact, 0.6f, 0.3f, 4.2f, { 1.f, 0.7f, 0.3f, 0.8f }, 0.45f);
        }
        if (projectile->vortex) {
          game::compress_mana(world, impact, 4.4f, int(projectile->tier));
          game::add_ring(world, impact, 0.5f, 4.4f, 0.2f, { 0.65f, 0.95f, 1.f, 0.8f }, 0.38f);
        }
        if (projectile->element == Element::Verdant) {
          game::spawn_plant(world, impact.x + 0.8f, impact.y + 0.4f, true);
          play_sfx(world, Sfx::PlantBloom, 0.6f);
        }
        game::burst_mana(
          world,
          impact.x,
          impact.y,
          projectile->tier >= 2 ? 18 : 10,
          0.06f,
          5.f,
          1.5f
        );
        play_sfx(world, Sfx::SpellHit, 0.55f);
        if (projectile->pierce) {
          projectile->power *= 0.78f;
          if (projectile->power < 5.f) {
            projectile->dead = true;
          }
        } else {
          projectile->dead = true;
        }
      }
    } else {
      const auto player_entity = game::find_player(world);
      if (player_entity != entt::null) {
        if (auto* player_position = registry.try_get<Position2D>(player_entity); player_position) {
          const float contact = spell_radius(*projectile) + 0.58f;
          if (
            game::length_squared(
              { player_position->x - projectile_position.x, player_position->y - projectile_position.y }
            ) <= contact * contact
          ) {
            game::damage_player(world, projectile->power, true, projectile->source);
            game::burst_mana(
              world,
              projectile_position.x,
              projectile_position.y,
              14,
              0.9f,
              4.5f,
              1.5f
            );
            game::add_ring(
              world,
              { projectile_position.x, projectile_position.y },
              0.6f,
              0.3f,
              3.f,
              { 1.f, 0.2f, 0.75f, 0.9f },
              0.4f
            );
            projectile->dead = true;
          }
        }
      }
    }
    if (projectile->dead) {
      game::burst_mana(
        world,
        projectile_position.x,
        projectile_position.y,
        projectile->from_player ? 8 : 12,
        projectile->from_player ? 0.2f : 0.85f,
        3.5f,
        1.4f
      );
      if (
        projectile->from_player && projectile->element == Element::Verdant
        && projectile->life <= 0.f
      ) {
        game::spawn_plant(world, projectile_position.x, projectile_position.y, true);
        play_sfx(world, Sfx::PlantBloom, 0.5f);
      }
    }
  }

  // Corrupted spells that expire still leave a tainted gift behind.
  for (const auto entity : projectiles) {
    auto* projectile = registry.try_get<SpellProjectile>(entity);
    if (!projectile) {
      continue;
    }
    if (projectile->dead) {
      if (registry.valid(entity)) {
        world.despawn(entity);
      }
    }
  }
}

void cleanup_dead_enemies(hierro::World& world) {
  auto& registry = world.registry();
  std::vector<entt::entity> dead;
  for (const auto entity : registry.view<const Enemy>()) {
    if (registry.get<Enemy>(entity).dead) {
      dead.push_back(entity);
    }
  }
  for (const auto entity : dead) {
    auto* position = registry.try_get<Position2D>(entity);
    auto* enemy = registry.try_get<Enemy>(entity);
    if (position && enemy) {
      const float corruption = enemy->kind == EnemyKind::Caster ? 0.95f : 0.5f;
      game::burst_mana(
        world,
        position->x,
        position->y,
        enemy->kind == EnemyKind::Caster ? 26 : 17,
        corruption,
        5.2f,
        1.7f
      );
      game::add_ring(
        world,
        { position->x, position->y },
        0.2f,
        0.3f,
        enemy->kind == EnemyKind::Caster ? 3.7f : 2.6f,
        enemy->kind == EnemyKind::Caster ? glm::vec4(0.9f, 0.2f, 1.f, 0.8f)
                                          : glm::vec4(1.f, 0.35f, 0.08f, 0.8f),
        0.55f
      );
      play_sfx(world, Sfx::SpellHit, 0.5f);
      game::add_shake(world, 0.25f);
    }
    world.despawn(entity);
  }
}

int most_damaged_slot(const Inventory& inventory) {
  int best = -1;
  float best_ratio = 2.f;
  for (std::size_t i = 0; i < inventory.slots.size(); ++i) {
    const auto& weapon = inventory.slots[i];
    float ratio = weapon.broken ? -1.f : weapon.durability / weapon.max_durability;
    if (weapon.broken) {
      ratio = -0.5f - weapon.repair_timer;
    }
    if (ratio < best_ratio) {
      best_ratio = ratio;
      best = int(i);
    }
  }
  return best;
}

void update_wave(hierro::World& world) {
  auto* time = world.try_resource<hierro::Time>();
  auto* wave = world.try_resource<WaveState>();
  if (!time || !wave || wave->game_over) {
    return;
  }
  const float dt = std::max(time->delta_seconds, 0.f);
  wave->banner_timer = std::max(0.f, wave->banner_timer - dt);
  int alive = 0;
  for (const auto entity : world.registry().view<const Enemy>()) {
    if (!world.registry().get<Enemy>(entity).dead) {
      ++alive;
    }
  }
  wave->alive = alive;
  if (wave->waiting_next) {
    wave->intermission = std::max(0.f, wave->intermission - dt);
    if (wave->intermission <= 0.f) {
      game::start_wave(world, wave->wave + 1);
    }
    return;
  }
  if (alive > 0) {
    return;
  }
  wave->waiting_next = true;
  wave->intermission = 2.4f;
  wave->banner = game::format("WAVE %d CLEARED", wave->wave);
  wave->banner_timer = 2.4f;
  wave->sub_banner = "the wellsprings answer";
  play_sfx(world, Sfx::WaveClear, 0.65f);
  const auto player_entity = game::find_player(world);
  if (player_entity != entt::null) {
    if (auto* inventory = world.registry().try_get<Inventory>(player_entity); inventory) {
      const int slot = most_damaged_slot(*inventory);
      if (slot >= 0) {
        auto& weapon = inventory->slots[static_cast<std::size_t>(slot)];
        game::repair_weapon(*inventory, slot, weapon.max_durability);
        wave->sub_banner = game::format(
          "%s DURABILITY RESTORED",
          game::weapon_name(weapon.kind)
        );
      }
    }
  }
}

void handle_death_and_restart(hierro::World& world) {
  auto* input = world.try_resource<hierro::Input>();
  auto* wave = world.try_resource<WaveState>();
  auto& registry = world.registry();
  const auto player_entity = game::find_player(world);
  if (player_entity == entt::null) {
    return;
  }
  auto* player = registry.try_get<Player>(player_entity);
  if (!player) {
    return;
  }
  if (!player->dead && (!wave || !wave->game_over)) {
    return;
  }
  if (input && input->just_pressed(hierro::Key::R)) {
    game::reset_run(world);
  }
}

void draw_and_age_effects(hierro::World& world) {
  auto* time = world.try_resource<hierro::Time>();
  if (!time) {
    return;
  }
  game::update_effects(world, std::max(time->delta_seconds, 0.f));
}

} // namespace

std::string_view CombatPlugin::name() const {
  return "phantasmaria_combat";
}

hierro::Status CombatPlugin::build(hierro::App& app) {
  app.world().ensure_resource<WaveState>();
  app.world().ensure_resource<Rng>();
  app.world().ensure_resource<Effects>();

  app.add_system(
    hierro::Stage::Startup,
    [](hierro::World& world) -> hierro::Status {
      spawn_player(world);
      if (auto* tuning = world.try_resource<ManaTuning>(); tuning) {
        tuning->corruption_rate = 0.0012f;
      }
      game::start_wave(world, 1);
      return hierro::Ok();
    }
  );

  app.add_system(hierro::Stage::Update, [](hierro::World& world) { tick_player_timers(world); });
  app.add_system(hierro::Stage::Update, [](hierro::World& world) { process_player_actions(world); });
  app.add_system(hierro::Stage::Update, [](hierro::World& world) { step_enemy_ai(world); });
  app.add_system(hierro::Stage::Update, [](hierro::World& world) { update_projectiles(world); });
  app.add_system(hierro::Stage::Update, [](hierro::World& world) { cleanup_dead_enemies(world); });
  app.add_system(hierro::Stage::Update, [](hierro::World& world) { update_wave(world); });
  app.add_system(hierro::Stage::Update, [](hierro::World& world) { handle_death_and_restart(world); });
  app.add_system(hierro::Stage::Update, [](hierro::World& world) { draw_and_age_effects(world); });

  return hierro::Ok();
}

} // namespace phantasmaria
