#include "phantasmaria/core/game_util.hpp"
#include "phantasmaria/core/physics_util.hpp"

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
  enemy->hit_flash = 0.14f;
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
    player->mana_flash = std::max(player->mana_flash, 0.65f);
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
  auto* mana = registry.try_get<PlayerMana>(player_entity);
  auto* well = registry.try_get<ManaWell>(player_entity);
  auto* tag = registry.try_get<TagEntity>(target);
  auto* target_position = registry.try_get<Position2D>(target);
  if (!player || !player_position || !inventory || !tag || !target_position) {
    return;
  }

  // Rebalanced Warp-Strike: costs Mana & has a short cooldown so spamming `ff`
  // cannot stunlock the room for free. Rewards timing interrupts on Windup/Cast.
  if (player->warp_cooldown > 0.f) {
    play_sfx(world, Sfx::Error, 0.45f);
    if (auto* assignment = world.try_resource<TagAssignment>(); assignment) {
      assignment->buffer.clear();
    }
    return;
  }
  const float mana_cost = tag->kind == TagKind::Enemy ? 6.f : 3.f;
  const float available_mana = mana ? mana->available : 0.f;
  if (available_mana + 1e-3f < mana_cost) {
    player->low_mana_flash = 0.75f;
    player->mana_flash = std::max(player->mana_flash, 0.55f);
    play_sfx(world, Sfx::Error, 0.65f);
    if (auto* wave = world.try_resource<WaveState>(); wave) {
      wave->sub_banner = format("NEED %.0f MANA TO WARP - HOLD SPACE TO GATHER", mana_cost);
      wave->banner_timer = std::max(wave->banner_timer, 1.4f);
    }
    if (auto* assignment = world.try_resource<TagAssignment>(); assignment) {
      assignment->buffer.clear();
    }
    return;
  }

  const glm::vec2 old_position { player_position->x, player_position->y };
  const glm::vec2 target_point { target_position->x, target_position->y };
  const float consume_radius = well ? well->capture_radius : 5.5f;
  (void)consume_mana(world, old_position, consume_radius, mana_cost);
  player->warp_cooldown = tag->kind == TagKind::Enemy ? 0.65f : 0.35f;
  player->mana_flash = std::max(player->mana_flash, 0.25f);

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
  physics::move_to_logic(world, player_entity, { player_position->x, player_position->y });
  player->facing = std::atan2(direction.y, direction.x);
  player->invulnerability = std::max(player->invulnerability, 0.11f);

  // Afterimage silhouettes + piercing luminous warp thread in 2D side-view.
  const glm::vec2 old_render = render_from_logic(old_position);
  const glm::vec2 landing_render = render_from_logic(landing);
  const float warp_facing = direction.x >= 0.f ? 1.f : -1.f;
  if (auto* visual = world.try_resource<PlayerVisualState>(); visual) {
    for (int i = 0; i < 5; ++i) {
      const float t = float(i) / 4.f;
      visual->afterimages.push_back(
        Afterimage {
          .position = glm::mix(old_render, landing_render, t),
          .facing = warp_facing,
          .color = tag->kind == TagKind::Enemy
            ? glm::vec4(1.4f, 0.42f, 0.92f, 0.58f * (0.4f + 0.6f * t))
            : glm::vec4(0.35f, 1.35f, 1.65f, 0.55f * (0.4f + 0.6f * t)),
          .life = 0.22f + 0.08f * t,
          .max_life = 0.22f + 0.08f * t,
        }
      );
    }
    visual->scarf_ready = false;
  }
  add_line(
    world,
    { old_position.x, 0.f, old_position.y },
    { landing.x, 0.f, landing.y },
    tag->kind == TagKind::Enemy ? glm::vec4(1.5f, 0.55f, 1.25f, 0.92f)
                                : glm::vec4(0.45f, 1.45f, 1.75f, 0.92f),
    0.26f
  );
  add_ring(world, old_position, 0.2f, 0.25f, 1.5f, { 0.45f, 1.25f, 1.55f, 0.85f }, 0.28f);
  add_ring(world, landing, 0.2f, 0.2f, 2.3f, { 0.75f, 1.35f, 1.65f, 0.95f }, 0.34f);
  spawn_effect_burst(world, old_position, { 0.35f, 1.4f, 1.7f, 0.85f }, 22, 5.2f, 0.6f);
  spawn_effect_burst(world, landing, { 1.4f, 0.42f, 1.5f, 0.88f }, 32, 6.4f, 0.7f);
  play_sfx(world, Sfx::Flash, 0.65f);

  if (tag->kind == TagKind::Enemy) {
    auto* enemy = registry.try_get<Enemy>(target);
    if (enemy && !enemy->dead) {
      const bool interrupting =
        enemy->state == EnemyState::Windup || enemy->state == EnemyState::Cast;
      const auto& weapon = inventory->slots[static_cast<std::size_t>(inventory->active)];
      (void)damage_weapon(world, *inventory, inventory->active, 3.2f);
      if (interrupting) {
        // Skillful Counter-Break: heavy punish + long stun + pure Mana surge!
        const float damage = 32.f + weapon.power * 6.f;
        damage_enemy(world, target, damage, true);
        if (auto* stunned = registry.try_get<Enemy>(target); stunned) {
          stunned->state = EnemyState::Stunned;
          stunned->stun = std::max(stunned->stun, 2.0f);
        }
        burst_mana(world, target_point.x, target_point.y, 18, 0.08f, 5.6f, 1.7f);
        player->mana_flash = std::max(player->mana_flash, 0.65f);
        spawn_screen_flash(world, { 0.82f, 0.98f, 1.f, 0.22f }, 0.1f);
        if (auto* wave = world.try_resource<WaveState>(); wave) {
          wave->sub_banner = "COUNTER BREAK! +MANA SURGE";
          wave->banner_timer = std::max(wave->banner_timer, 1.35f);
        }
        add_shake(world, 0.55f);
        play_sfx(world, Sfx::Sword, 0.72f);
        play_sfx(world, Sfx::Parry, 0.75f);
      } else {
        // Raw gap-closer strike: moderate damage, no free stunlock.
        const float damage = 18.f + weapon.power * 4.f;
        damage_enemy(world, target, damage, false);
        burst_mana(world, target_point.x, target_point.y, 5, 0.25f, 4.2f, 1.3f);
        add_shake(world, 0.3f);
        play_sfx(world, Sfx::Sword, 0.65f);
      }
      add_arc(
        world,
        target_point,
        0.7f,
        player->facing,
        2.2f,
        1.25f,
        interrupting ? glm::vec4(0.65f, 0.98f, 1.f, 0.95f) : glm::vec4(1.f, 0.75f, 0.35f, 0.9f),
        0.22f
      );
    }
  } else if (tag->kind == TagKind::Plant) {
    burst_mana(world, landing.x, landing.y, 10, 0.f, 2.2f, 1.35f);
    player->mana_flash = std::max(player->mana_flash, 0.45f);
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
  session->held_by_space = false;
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
  const auto close_session = [&](float lock_time) {
    if (!session) {
      return;
    }
    session->active = false;
    session->held_by_space = false;
    session->tier = 0;
    session->segment_index = 0;
    session->char_index = 0;
    session->branches_visible = false;
    session->action_lock = lock_time;
    session->status.clear();
  };

  if (!session || !session->active || session->tier < 1) {
    if (session) {
      session->error_flash = 0.25f;
      close_session(0.14f);
    }
    play_sfx(world, Sfx::Error, 0.5f);
    return;
  }
  const auto player_entity = find_player(world);
  if (player_entity == entt::null) {
    close_session(0.14f);
    return;
  }
  auto& registry = world.registry();
  auto* player = registry.try_get<Player>(player_entity);
  auto* position = registry.try_get<Position2D>(player_entity);
  auto* mana = registry.try_get<PlayerMana>(player_entity);
  auto* well = registry.try_get<ManaWell>(player_entity);
  auto* inventory = registry.try_get<Inventory>(player_entity);
  if (!player || !position || !mana || !inventory || player->dead) {
    close_session(0.14f);
    return;
  }
  auto& weapon = inventory->slots[static_cast<std::size_t>(inventory->active)];
  if (weapon.broken) {
    if (auto* wave = world.try_resource<WaveState>(); wave) {
      wave->sub_banner = "ARM SHATTERED - SWITCH WEAPON SLOT";
      wave->banner_timer = std::max(wave->banner_timer, 1.4f);
    }
    play_sfx(world, Sfx::Error, 0.75f);
    close_session(0.16f);
    return;
  }

  constexpr float kTierCosts[4] = { 0.f, 6.f, 14.f, 24.f };
  const int requested_tier = std::clamp(session->tier, 1, 3);
  int cast_tier = requested_tier;
  while (cast_tier > 1 && mana->available + 1e-3f < kTierCosts[cast_tier]) {
    --cast_tier;
  }
  if (mana->available < 1.f) {
    player->low_mana_flash = 0.75f;
    player->mana_flash = std::max(player->mana_flash, 0.75f);
    if (auto* wave = world.try_resource<WaveState>(); wave) {
      wave->sub_banner = "NO MANA NEARBY - GATHER NEAR PLANTS OR POOLS";
      wave->banner_timer = std::max(wave->banner_timer, 1.6f);
    }
    play_sfx(world, Sfx::Error, 0.7f);
    close_session(0.16f);
    return;
  }

  const float mana_cost = std::min(mana->available, kTierCosts[cast_tier]);
  const float power_ratio =
    cast_tier == 1 ? std::clamp(mana->available / kTierCosts[1], 0.55f, 1.f) : 1.f;
  const float purity_bonus = mana->corruption < 0.28f ? 1.22f : 1.f;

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
  const bool nova = (cast_tier >= 3) || (session->branches_visible && selected_branch == "nova");
  const bool pierce_branch = session->branches_visible && selected_branch == "pierce";
  const bool vortex = session->branches_visible && selected_branch == "vortex";
  const bool pierce = weapon.kind == WeaponKind::Pyre || pierce_branch;
  const float tier_multiplier = cast_tier == 1 ? 1.f : (cast_tier == 2 ? 2.15f : 3.85f);
  const float power =
    (58.f + weapon.power * 24.f) * tier_multiplier * power_ratio * purity_bonus;
  const float consume_radius = well ? well->capture_radius : 6.5f;
  (void)consume_mana(world, center, consume_radius, mana_cost);
  player->mana_flash = std::max(player->mana_flash, 0.7f);
  spawn_spell(
    world,
    true,
    center + direction * 1.1f,
    direction,
    weapon.element,
    cast_tier,
    power,
    pierce,
    nova,
    vortex
  );
  (void)damage_weapon(world, *inventory, inventory->active, 4.f + 5.f * float(cast_tier));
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
  spawn_effect_burst(
    world,
    center,
    { 0.6f, 1.4f, 1.8f, 0.85f },
    24 + cast_tier * 16,
    5.f + float(cast_tier) * 1.5f,
    0.8f
  );
  add_shake(world, 0.35f + 0.18f * float(cast_tier));
  play_sfx(world, Sfx::MagicBoom, 0.7f + 0.1f * float(cast_tier));
  if (cast_tier < requested_tier) {
    if (auto* wave = world.try_resource<WaveState>(); wave) {
      wave->sub_banner = format("LOW MANA - CAST AT TIER %d", cast_tier);
      wave->banner_timer = std::max(wave->banner_timer, 1.3f);
    }
  }
  close_session(0.18f);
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
  (void)player_entity;
  for (int i = 0; i < total; ++i) {
    const bool caster = i < casters;
    float x = -15.f + (float(i) + 0.5f) / float(total) * 30.f
      + (rand01(world) - 0.5f) * 1.8f;
    x = clampf(x, -kArenaHalfX + 1.f, kArenaHalfX - 1.f);
    const float y = caster
      ? 3.0f + rand01(world) * 4.5f
      : 8.0f + rand01(world) * 1.2f;
    spawn_enemy(world, caster ? EnemyKind::Caster : EnemyKind::Striker, x, y, wave.wave);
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
    physics::move_to_logic(world, player_entity, { -11.2f, -4.2f });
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
    rig->focus = { 640.f, 360.f };
    rig->shake = 0.f;
  }
  if (auto* flash = world.try_resource<ScreenFlash>(); flash) {
    flash->life = 0.f;
  }
  if (auto* effects = world.try_resource<Effects>(); effects) {
    effects->sparks.clear();
  }
  if (auto* visual = world.try_resource<PlayerVisualState>(); visual) {
    visual->afterimages.clear();
    visual->scarf_ready = false;
    visual->squash = 0.f;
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
