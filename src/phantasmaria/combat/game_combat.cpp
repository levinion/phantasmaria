#include "phantasmaria/core/game_util.hpp"
#include "phantasmaria/arena/pixel_canvas.hpp"

#include <hierro/core/world.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace phantasmaria::game {
namespace {

void mark_player_dead(hierro::World& world) {
  auto* wave = world.try_resource<WaveState>();
  if (wave) {
    wave->game_over = true;
    wave->waiting_next = false;
    wave->banner = "YOU DIED";
    wave->sub_banner = "THE MOON WATCHES. THE ARENA REMEMBERS.";
    wave->banner_timer = 9999.f;
  }
  add_shake(world, 1.4f);
  play_sfx(world, Sfx::Miscast, 0.9f);
}

void raw_damage_player(hierro::World& world, float damage) {
  const auto player_entity = find_player(world);
  if (player_entity == entt::null) {
    return;
  }
  auto& registry = world.registry();
  auto* player = registry.try_get<Player>(player_entity);
  if (!player || player->dead) {
    return;
  }
  player->health -= damage;
  if (player->health <= 0.f) {
    player->health = 0.f;
    player->dead = true;
    mark_player_dead(world);
  }
}

} // namespace

void damage_enemy(hierro::World& world, entt::entity entity, float damage, bool interrupt) {
  auto& registry = world.registry();
  auto* enemy = registry.try_get<Enemy>(entity);
  if (!enemy || enemy->dead) {
    return;
  }
  enemy->health -= damage;
  if (interrupt) {
    if (enemy->state == EnemyState::Cast || enemy->state == EnemyState::Windup) {
      enemy->state = EnemyState::Stunned;
      enemy->stun = std::max(enemy->stun, 1.15f);
      enemy->timer = 0.f;
      enemy->cast_progress = 0.f;
      enemy->cast_tier = 0;
    }
  }
  if (enemy->health <= 0.f) {
    enemy->health = 0.f;
    enemy->dead = true;
  }
  if (auto* position = registry.try_get<Position2D>(entity); position) {
    add_ring(
      world,
      { position->x, position->y },
      0.35f,
      0.15f,
      0.9f,
      { 1.f, 0.8f, 0.55f, 0.55f },
      0.18f
    );
  }
}

void damage_player(
  hierro::World& world,
  float damage,
  bool magical,
  entt::entity source
) {
  const auto player_entity = find_player(world);
  if (player_entity == entt::null) {
    return;
  }
  auto& registry = world.registry();
  auto* player = registry.try_get<Player>(player_entity);
  auto* inventory = registry.try_get<Inventory>(player_entity);
  auto* position = registry.try_get<Position2D>(player_entity);
  auto* session = world.try_resource<ChantSession>();
  if (!player || !inventory || !position || player->dead || player->invulnerability > 0.f) {
    return;
  }
  const glm::vec2 player_point { position->x, position->y };

  if (player->parry_timer > 0.f) {
    if (magical) {
      // A blade cannot parry a spell. The guard breaks and the arm takes the
      // brunt of the detonation.
      player->parry_timer = 0.f;
      player->invulnerability = 0.22f;
      (void)damage_weapon(world, *inventory, inventory->active, 38.f);
      raw_damage_player(world, damage * 0.55f);
      add_shake(world, 0.9f);
      add_ring(
        world,
        player_point,
        0.7f,
        0.3f,
        3.4f,
        { 1.f, 0.25f, 0.9f, 0.8f },
        0.42f
      );
      play_sfx(world, Sfx::Miscast, 0.75f);
      if (session && session->active) {
        abort_chant(world, true);
      }
      return;
    }

    // Perfect physical parry: stun the attacker and shake loose its mana.
    player->parry_timer = 0.f;
    player->invulnerability = 0.6f;
    add_shake(world, 0.55f);
    add_ring(
      world,
      player_point,
      0.65f,
      0.25f,
      3.8f,
      { 0.65f, 0.95f, 1.f, 0.95f },
      0.42f
    );
    spawn_effect_burst(world, player_point, { 1.6f, 1.7f, 1.9f, 0.85f }, 48, 7.5f, 0.8f);
    spawn_screen_flash(world, { 1.f, 0.98f, 0.86f, 0.34f }, 0.12f);
    if (source != entt::null) {
      auto* enemy = registry.try_get<Enemy>(source);
      auto* enemy_position = registry.try_get<Position2D>(source);
      if (enemy) {
        enemy->state = EnemyState::Stunned;
        enemy->stun = std::max(enemy->stun, 2.8f);
        enemy->timer = 0.f;
        enemy->cast_progress = 0.f;
        enemy->cast_tier = 0;
      }
      if (enemy_position) {
        burst_mana(world, enemy_position->x, enemy_position->y, 20, 0.16f, 5.2f, 1.6f);
        add_ring(
          world,
          { enemy_position->x, enemy_position->y },
          0.4f,
          0.3f,
          2.5f,
          { 0.8f, 1.f, 1.f, 0.75f },
          0.36f
        );
      }
    }
    play_sfx(world, Sfx::Parry, 0.9f);
    return;
  }

  raw_damage_player(world, damage);
  player->invulnerability = 0.58f;
  player->low_mana_flash = 0.5f;
  add_shake(world, magical ? 0.7f : 0.45f);
  play_sfx(world, Sfx::Hurt, 0.8f);
  if (session && session->active) {
    abort_chant(world, true);
  }
}

float damage_weapon(
  hierro::World& world,
  Inventory& inventory,
  int slot,
  float amount
) {
  if (slot < 0 || slot >= static_cast<int>(inventory.slots.size())) {
    return 0.f;
  }
  auto& weapon = inventory.slots[static_cast<std::size_t>(slot)];
  if (weapon.broken || amount <= 0.f) {
    return 0.f;
  }
  const float before = weapon.durability;
  weapon.durability = std::max(0.f, weapon.durability - amount);
  if (weapon.durability <= 0.f) {
    shatter_weapon(world, inventory, slot);
  }
  return before - weapon.durability;
}

void repair_weapon(Inventory& inventory, int slot, float amount) {
  if (slot < 0 || slot >= static_cast<int>(inventory.slots.size())) {
    return;
  }
  auto& weapon = inventory.slots[static_cast<std::size_t>(slot)];
  weapon.broken = false;
  weapon.repair_timer = 0.f;
  weapon.durability = std::min(weapon.max_durability, weapon.durability + amount);
  if (weapon.durability <= 0.f) {
    weapon.durability = weapon.max_durability * 0.55f;
  }
}

void shatter_weapon(hierro::World& world, Inventory& inventory, int slot) {
  if (slot < 0 || slot >= static_cast<int>(inventory.slots.size())) {
    return;
  }
  auto& weapon = inventory.slots[static_cast<std::size_t>(slot)];
  if (weapon.broken) {
    return;
  }
  weapon.broken = true;
  weapon.durability = 0.f;
  weapon.repair_timer = 12.f;

  const auto player_entity = find_player(world);
  if (player_entity == entt::null) {
    return;
  }
  auto& registry = world.registry();
  auto* position = registry.try_get<Position2D>(player_entity);
  if (!position) {
    return;
  }
  const glm::vec2 center { position->x, position->y };
  std::vector<entt::entity> targets;
  for (const auto entity : registry.view<const Enemy, const Position2D>()) {
    const auto& enemy = registry.get<Enemy>(entity);
    if (enemy.dead) {
      continue;
    }
    const auto& enemy_position = registry.get<Position2D>(entity);
    if (length_squared({ enemy_position.x - center.x, enemy_position.y - center.y }) <= 7.f * 7.f) {
      targets.push_back(entity);
    }
  }
  for (const auto target : targets) {
    damage_enemy(world, target, 180.f, true);
  }
  burst_mana(world, center.x, center.y, 34, 0.35f, 8.5f, 1.8f);
  add_ring(world, center, 0.18f, 0.5f, 7.5f, { 1.f, 0.72f, 0.35f, 0.9f }, 0.7f);
  add_ring(world, center, 0.9f, 0.3f, 4.2f, { 0.7f, 0.95f, 1.f, 0.8f }, 0.46f);
  add_arc(world, center, 0.6f, 0.f, 2.2f, kTau * 0.5f, { 1.f, 0.85f, 0.4f, 0.8f }, 0.35f);
  spawn_effect_burst(world, center, { 1.8f, 1.1f, 0.35f, 0.9f }, 64, 9.f, 0.9f);
  spawn_effect_burst(world, center, { 0.6f, 1.5f, 1.8f, 0.8f }, 32, 6.f, 0.7f);
  add_shake(world, 1.3f);
  play_sfx(world, Sfx::MagicBoom, 0.9f);
  play_sfx(world, Sfx::Miscast, 0.6f);
  if (weapon.element == Element::Verdant) {
    spawn_plant(world, center.x + 1.1f, center.y + 0.4f, true);
  }
  if (auto* wave = world.try_resource<WaveState>(); wave) {
    wave->sub_banner = format("%s SHATTERED", weapon_name(weapon.kind));
    wave->banner_timer = std::max(wave->banner_timer, 1.6f);
  }
}

void warp_to_tag(hierro::World& world, entt::entity target) {
  const auto player_entity = find_player(world);
  if (player_entity == entt::null || target == entt::null) {
    return;
  }
  auto& registry = world.registry();
  auto* player = registry.try_get<Player>(player_entity);
  auto* player_position = registry.try_get<Position2D>(player_entity);
  auto* inventory = registry.try_get<Inventory>(player_entity);
  auto* tag = registry.try_get<TagEntity>(target);
  auto* target_position = registry.try_get<Position2D>(target);
  if (!player || !player_position || !inventory || !tag || !target_position) {
    return;
  }
  const glm::vec2 old_position { player_position->x, player_position->y };
  const glm::vec2 target_point { target_position->x, target_position->y };
  const glm::vec2 direction = safe_normalize(target_point - old_position);
  glm::vec2 landing = target_point;
  if (tag->kind == TagKind::Enemy) {
    landing = target_point - direction * 1.42f;
  } else {
    landing = target_point - direction * 2.1f;
  }
  player_position->x = landing.x;
  player_position->y = landing.y;
  clamp_to_arena(*player_position);
  player->facing = std::atan2(direction.y, direction.x);
  player->invulnerability = std::max(player->invulnerability, 0.3f);

  // Afterimage / warp thread.
  for (int i = 0; i < 7; ++i) {
    const float t = float(i) / 6.f;
    const glm::vec2 point = old_position + (landing - old_position) * t;
    add_line(
      world,
      { point.x, 0.8f + 0.2f * std::sin(t * 3.f), point.y },
      { point.x, 0.15f, point.y },
      { 0.4f, 0.95f, 1.f, 0.75f },
      0.4f + 0.12f * t
    );
  }
  add_ring(world, old_position, 0.2f, 0.3f, 1.4f, { 0.5f, 1.f, 1.f, 0.8f }, 0.3f);
  add_ring(world, landing, 0.2f, 0.2f, 2.2f, { 0.7f, 1.f, 1.f, 0.9f }, 0.35f);
  spawn_effect_burst(world, old_position, { 0.35f, 1.4f, 1.7f, 0.8f }, 24, 4.8f, 0.6f);
  spawn_effect_burst(world, landing, { 1.4f, 0.35f, 1.5f, 0.8f }, 36, 6.2f, 0.7f);
  play_sfx(world, Sfx::Flash, 0.65f);
  (void)inventory;

  if (tag->kind == TagKind::Enemy) {
    auto* enemy = registry.try_get<Enemy>(target);
    if (enemy && !enemy->dead) {
      const float damage = 44.f + inventory->slots[static_cast<std::size_t>(inventory->active)]
                                    .power * 5.f;
      damage_enemy(world, target, damage, true);
      if (auto* stunned = registry.try_get<Enemy>(target); stunned) {
        stunned->state = EnemyState::Stunned;
        stunned->stun = std::max(stunned->stun, 1.45f);
      }
      burst_mana(world, target_point.x, target_point.y, 14, 0.25f, 5.5f, 1.7f);
      add_arc(
        world,
        target_point,
        0.7f,
        player->facing,
        2.2f,
        1.25f,
        { 1.f, 0.75f, 0.35f, 0.9f },
        0.22f
      );
      add_shake(world, 0.5f);
      play_sfx(world, Sfx::Sword, 0.7f);
      play_sfx(world, Sfx::Parry, 0.4f);
    }
  } else if (tag->kind == TagKind::Plant) {
    burst_mana(world, landing.x, landing.y, 8, 0.f, 2.1f, 1.25f);
    add_ring(world, landing, 0.1f, 0.2f, 2.6f, { 0.25f, 1.f, 0.55f, 0.65f }, 0.5f);
  } else {
    add_ring(world, landing, 0.15f, 0.3f, 3.f, { 0.45f, 0.8f, 1.f, 0.7f }, 0.5f);
  }
  if (auto* assignment = world.try_resource<TagAssignment>(); assignment) {
    assignment->buffer.clear();
    assignment->pulse = 0.6f;
  }
}

void abort_chant(hierro::World& world, bool forced) {
  auto* session = world.try_resource<ChantSession>();
  if (!session || !session->active) {
    return;
  }
  const int tier = session->tier;
  const auto player_entity = find_player(world);
  auto& registry = world.registry();
  auto* player = player_entity != entt::null ? registry.try_get<Player>(player_entity) : nullptr;
  auto* position = player_entity != entt::null ? registry.try_get<Position2D>(player_entity) : nullptr;
  auto* inventory = player_entity != entt::null ? registry.try_get<Inventory>(player_entity) : nullptr;
  session->active = false;
  session->tier = 0;
  session->segment_index = 0;
  session->char_index = 0;
  session->branches_visible = false;
  session->action_lock = 0.22f;
  session->status.clear();
  if (!player || !position) {
    return;
  }
  const glm::vec2 center { position->x, position->y };
  if (tier > 0) {
    explode_mana(world, center, 7.f, tier);
    raw_damage_player(world, 5.f + float(tier) * 5.f);
    if (inventory) {
      (void)damage_weapon(world, *inventory, inventory->active, 8.f * float(tier));
    }
    add_shake(world, 0.55f + 0.25f * float(tier));
    add_ring(world, center, 0.4f, 0.2f, 8.f, { 1.f, 0.2f, 0.65f, 0.9f }, 0.7f);
    play_sfx(world, Sfx::Miscast, 0.85f);
    if (auto* wave = world.try_resource<WaveState>(); wave) {
      wave->sub_banner = forced ? "CHANT INTERRUPTED - MANA BLOWBACK" : "CHANT ABANDONED - BLOWBACK";
      wave->banner_timer = std::max(wave->banner_timer, 1.6f);
    }
  } else {
    play_sfx(world, Sfx::Error, 0.5f);
  }
}

void cast_chant_spell(hierro::World& world) {
  auto* session = world.try_resource<ChantSession>();
  if (!session || !session->active || session->tier < 1) {
    if (session) {
      session->error_flash = 0.25f;
    }
    play_sfx(world, Sfx::Error, 0.5f);
    return;
  }
  const auto player_entity = find_player(world);
  if (player_entity == entt::null) {
    return;
  }
  auto& registry = world.registry();
  auto* player = registry.try_get<Player>(player_entity);
  auto* position = registry.try_get<Position2D>(player_entity);
  auto* mana = registry.try_get<PlayerMana>(player_entity);
  auto* inventory = registry.try_get<Inventory>(player_entity);
  if (!player || !position || !mana || !inventory || player->dead) {
    return;
  }
  auto& weapon = inventory->slots[static_cast<std::size_t>(inventory->active)];
  if (weapon.broken) {
    session->error_flash = 0.4f;
    session->status = "ARM SHATTERED - CHOOSE ANOTHER SLOT";
    play_sfx(world, Sfx::Error, 0.75f);
    return;
  }
  const int tier = std::max(1, std::min(3, session->tier));
  const float mana_cost = tier == 1 ? 8.f : (tier == 2 ? 17.f : 31.f);
  if (mana->available + 1e-3f < mana_cost) {
    session->error_flash = 0.4f;
    session->status = format("NEED %.0f MANA", mana_cost);
    player->low_mana_flash = 0.7f;
    play_sfx(world, Sfx::Error, 0.7f);
    return;
  }

  const glm::vec2 center { position->x, position->y };
  const auto target = nearest_enemy(world, center, 32.f);
  glm::vec2 direction { std::cos(player->facing), std::sin(player->facing) };
  if (target != entt::null) {
    const auto& target_position = registry.get<Position2D>(target);
    direction = safe_normalize({ target_position.x - center.x, target_position.y - center.y });
  }
  player->facing = std::atan2(direction.y, direction.x);

  const std::string& selected_branch = session->branches[
    static_cast<std::size_t>(std::clamp(session->branch_active, 0, 1))
  ];
  const bool nova = session->branches_visible && selected_branch == "nova";
  const bool pierce_branch = session->branches_visible && selected_branch == "pierce";
  const bool vortex = session->branches_visible && selected_branch == "vortex";
  const bool pierce = weapon.kind == WeaponKind::Pyre || pierce_branch;
  const float tier_multiplier = tier == 1 ? 1.f : (tier == 2 ? 2.2f : 4.5f);
  const float power = (42.f + weapon.power * 22.f) * tier_multiplier;
  (void)consume_mana(world, center, 5.5f, mana_cost);
  spawn_spell(
    world,
    true,
    center + direction * 1.1f,
    direction,
    weapon.element,
    tier,
    power,
    pierce,
    nova,
    vortex
  );
  (void)damage_weapon(world, *inventory, inventory->active, 4.f + 5.f * float(tier));
  add_arc(
    world,
    center,
    0.8f,
    player->facing,
    2.8f,
    0.9f,
    { 0.8f, 1.f, 1.f, 0.85f },
    0.22f
  );
  add_ring(world, center, 0.2f, 0.35f, 5.5f, { 0.65f, 0.95f, 1.f, 0.8f }, 0.5f);
  spawn_effect_burst(world, center, { 0.6f, 1.4f, 1.8f, 0.85f }, 24 + tier * 16, 5.f + float(tier) * 1.5f, 0.8f);
  add_shake(world, 0.35f + 0.18f * float(tier));
  play_sfx(world, Sfx::MagicBoom, 0.7f + 0.1f * float(tier));
  session->active = false;
  session->tier = 0;
  session->segment_index = 0;
  session->char_index = 0;
  session->branches_visible = false;
  session->action_lock = 0.22f;
  session->status.clear();
}

void start_wave(hierro::World& world, int requested_wave) {
  auto& wave = world.ensure_resource<WaveState>();
  wave.wave = std::max(1, requested_wave);
  wave.waiting_next = false;
  wave.intermission = 0.f;
  wave.spawned = 0;
  wave.banner = format("WAVE %d", wave.wave);
  wave.banner_timer = 3.2f;

  const int total = 3 + std::min(wave.wave - 1, 10);
  const int casters = std::max(1, total / 3);
  const int strikers = total - casters;
  (void)strikers;
  const auto player_entity = find_player(world);
  glm::vec2 player_position { 0.f, 0.f };
  if (player_entity != entt::null) {
    if (auto* position = world.registry().try_get<Position2D>(player_entity); position) {
      player_position = { position->x, position->y };
    }
  }
  float base_angle = rand01(world) * kTau;
  for (int i = 0; i < total; ++i) {
    const float angle = base_angle + float(i) / float(total) * kTau
      + (rand01(world) - 0.5f) * 0.45f;
    float radius_x = 16.5f;
    float radius_z = 11.2f;
    glm::vec2 point {
      std::cos(angle) * radius_x,
      std::sin(angle) * radius_z,
    };
    if (length_squared(point - player_position) < 6.f * 6.f) {
      point = -point;
    }
    point.x = clampf(point.x, -kArenaHalfX + 1.4f, kArenaHalfX - 1.4f);
    point.y = clampf(point.y, -kArenaHalfZ + 1.4f, kArenaHalfZ - 1.4f);
    spawn_enemy(
      world,
      i < casters ? EnemyKind::Caster : EnemyKind::Striker,
      point.x,
      point.y,
      wave.wave
    );
    ++wave.spawned;
  }
  wave.sub_banner = format("%d HOSTILES | PURITY PRESSURE %d%%", total, wave.wave * 6);
  if (auto* tuning = world.try_resource<ManaTuning>(); tuning) {
    tuning->corruption_rate = 0.0012f * float(wave.wave);
  }
  if (wave.wave > 1) {
    play_sfx(world, Sfx::WaveStart, 0.55f);
  }
}

void reset_run(hierro::World& world) {
  auto& registry = world.registry();

  std::vector<entt::entity> doomed;
  for (const auto entity : registry.view<const Enemy>()) {
    doomed.push_back(entity);
  }
  for (const auto entity : registry.view<const SpellProjectile>()) {
    doomed.push_back(entity);
  }
  for (const auto entity : registry.view<const FractalPlant>()) {
    if (registry.get<FractalPlant>(entity).temporary) {
      doomed.push_back(entity);
    }
  }
  for (const auto entity : registry.view<const SpawnedLight>()) {
    const auto owner = registry.get<SpawnedLight>(entity).owner;
    if (owner == entt::null || !registry.valid(owner)) {
      doomed.push_back(entity);
    } else if (
      auto* plant = registry.try_get<FractalPlant>(owner); plant && plant->temporary
    ) {
      doomed.push_back(entity);
    }
  }
  std::sort(doomed.begin(), doomed.end());
  doomed.erase(std::unique(doomed.begin(), doomed.end()), doomed.end());
  for (const auto entity : doomed) {
    if (registry.valid(entity)) {
      world.despawn(entity);
    }
  }

  if (auto* effects = world.try_resource<Effects>(); effects) {
    effects->lines.clear();
    effects->rings.clear();
    effects->arcs.clear();
  }

  const auto player_entity = find_player(world);
  if (player_entity != entt::null) {
    if (auto* player = registry.try_get<Player>(player_entity); player) {
      *player = Player {};
    }
    if (auto* position = registry.try_get<Position2D>(player_entity); position) {
      position->x = 0.f;
      position->y = 0.f;
    }
    if (auto* velocity = registry.try_get<Velocity2D>(player_entity); velocity) {
      *velocity = Velocity2D {};
    }
    if (auto* mana = registry.try_get<PlayerMana>(player_entity); mana) {
      *mana = PlayerMana {};
    }
    if (auto* inventory = registry.try_get<Inventory>(player_entity); inventory) {
      *inventory = make_inventory();
    }
  }
  if (auto* session = world.try_resource<ChantSession>(); session) {
    *session = ChantSession {};
  }
  if (auto* assignment = world.try_resource<TagAssignment>(); assignment) {
    assignment->order.clear();
    assignment->buffer.clear();
    assignment->pulse = 0.f;
    assignment->last_target = entt::null;
  }
  if (auto* rig = world.try_resource<CameraRig>(); rig) {
    rig->focus = { 0.f, 0.f };
    rig->shake = 0.f;
  }
  if (auto* flash = world.try_resource<ScreenFlash>(); flash) {
    flash->life = 0.f;
  }
  if (auto* canvas = world.try_resource<PixelCanvas>(); canvas) {
    canvas->sparks.clear();
  }
  reset_mana_field(world);
  seed_mana_field(world);
  {
    auto& wave = world.ensure_resource<WaveState>();
    wave = WaveState {};
  }
  start_wave(world, 1);
}

} // namespace phantasmaria::game
