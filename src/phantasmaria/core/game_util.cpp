#include "phantasmaria/core/game_util.hpp"

#include <hierro/core/world.hpp>
#include "phantasmaria/arena/pixel_canvas.hpp"

#include <hierro/scene2d/components_2d.hpp>
#include <hierro/scene2d/gizmos_2d_plugin.hpp>
#include <hierro/scene2d/particle_2d_plugin.hpp>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <vector>

namespace phantasmaria::game {

float length_squared(glm::vec2 value) {
  return value.x * value.x + value.y * value.y;
}

glm::vec2 safe_normalize(glm::vec2 value) {
  const float length = std::sqrt(length_squared(value));
  if (length < 1e-5f) {
    return { 0.f, 1.f };
  }
  return value / length;
}

float clampf(float value, float lo, float hi) {
  return std::max(lo, std::min(hi, value));
}

void clamp_to_arena(Position2D& position, float margin) {
  position.x = clampf(position.x, -kArenaHalfX + margin, kArenaHalfX - margin);
  position.y = clampf(position.y, -kArenaHalfZ + margin, kArenaHalfZ - margin);
}

std::string format(const char* fmt, ...) {
  char buffer[512];
  va_list args;
  va_start(args, fmt);
  std::vsnprintf(buffer, sizeof(buffer), fmt, args);
  va_end(args);
  return buffer;
}

float rand01(hierro::World& world) {
  auto* rng = world.try_resource<Rng>();
  if (!rng) {
    return 0.5f;
  }
  rng->state ^= rng->state << 13u;
  rng->state ^= rng->state >> 17u;
  rng->state ^= rng->state << 5u;
  return float(rng->state & 0x00ffffffu) / float(0x00ffffffu);
}

int rand_int(hierro::World& world, int min_value, int max_value) {
  if (max_value <= min_value) {
    return min_value;
  }
  const float value = rand01(world);
  return min_value + int(value * float(max_value - min_value + 1));
}

const char* weapon_name(WeaponKind kind) {
  switch (kind) {
    case WeaponKind::Pyre:
      return "PYRE";
    case WeaponKind::Volt:
      return "VOLT";
    case WeaponKind::Verdant:
      return "VERDANT";
  }
  return "UNKNOWN";
}

const char* element_name(Element element) {
  switch (element) {
    case Element::Fire:
      return "FIRE";
    case Element::Volt:
      return "VOLT";
    case Element::Verdant:
      return "VERDANT";
    case Element::Void:
      return "VOID";
  }
  return "VOID";
}

glm::vec3 element_color(Element element) {
  switch (element) {
    case Element::Fire:
      return { 1.f, 0.34f, 0.08f };
    case Element::Volt:
      return { 0.35f, 0.9f, 1.f };
    case Element::Verdant:
      return { 0.22f, 1.f, 0.58f };
    case Element::Void:
      return { 0.82f, 0.18f, 1.f };
  }
  return { 1.f, 1.f, 1.f };
}

bool element_beats(Element attacker, Element defender) {
  if (attacker == Element::Void || defender == Element::Void) {
    return false;
  }
  return (attacker == Element::Fire && defender == Element::Verdant)
    || (attacker == Element::Verdant && defender == Element::Volt)
    || (attacker == Element::Volt && defender == Element::Fire);
}

float element_advantage(Element attacker, Element defender) {
  return element_beats(attacker, defender) ? 1.35f : 1.f;
}

Weapon make_weapon(WeaponKind kind) {
  Weapon weapon;
  weapon.kind = kind;
  switch (kind) {
    case WeaponKind::Pyre:
      weapon.element = Element::Fire;
      weapon.max_durability = 100.f;
      weapon.power = 1.18f;
      break;
    case WeaponKind::Volt:
      weapon.element = Element::Volt;
      weapon.max_durability = 74.f;
      weapon.power = 0.94f;
      break;
    case WeaponKind::Verdant:
      weapon.element = Element::Verdant;
      weapon.max_durability = 112.f;
      weapon.power = 1.06f;
      break;
  }
  weapon.durability = weapon.max_durability;
  return weapon;
}

Inventory make_inventory() {
  Inventory inventory;
  inventory.slots[0] = make_weapon(WeaponKind::Pyre);
  inventory.slots[1] = make_weapon(WeaponKind::Volt);
  inventory.slots[2] = make_weapon(WeaponKind::Verdant);
  return inventory;
}

entt::entity find_player(hierro::World& world) {
  auto view = world.registry().view<PlayerTag>();
  return view.empty() ? entt::null : *view.begin();
}

entt::entity nearest_enemy(hierro::World& world, glm::vec2 position, float max_distance) {
  entt::entity best = entt::null;
  float best_distance = max_distance * max_distance;
  auto& registry = world.registry();
  for (const auto entity : registry.view<const Enemy, const Position2D>()) {
    const auto& enemy = registry.get<Enemy>(entity);
    if (enemy.dead) {
      continue;
    }
    const auto& other = registry.get<Position2D>(entity);
    const float distance = length_squared({ other.x - position.x, other.y - position.y });
    if (distance <= best_distance) {
      best_distance = distance;
      best = entity;
    }
  }
  return best;
}

namespace {

void deactivate_particle(hierro::World& world, entt::entity entity) {
  auto& registry = world.registry();
  auto* particle = registry.try_get<ManaParticle>(entity);
  if (!particle || !particle->active) {
    return;
  }
  particle->active = false;
  if (auto* sprite = registry.try_get<hierro::Sprite>(entity); sprite) {
    sprite->visible = false;
  }
  if (auto* offset = registry.try_get<RenderOffset2D>(entity); offset) {
    offset->x = 0.f;
    offset->y = 0.f;
    offset->height = 0.f;
  }
  if (auto* pool = world.try_resource<ManaPool>(); pool && pool->active > 0) {
    --pool->active;
  }
}

} // namespace

glm::vec4 mana_color(float corruption) {
  const float t = clampf(corruption, 0.f, 1.f);
  const glm::vec4 pure { 0.14f, 1.0f, 1.22f, 0.115f };
  const glm::vec4 emerald { 0.15f, 0.92f, 0.62f, 0.115f };
  const glm::vec4 rose { 0.95f, 0.07f, 0.72f, 0.115f };
  const glm::vec4 violet { 0.68f, 0.025f, 1.08f, 0.115f };
  if (t < 0.28f) {
    return glm::mix(pure, emerald, t / 0.28f);
  }
  if (t < 0.62f) {
    return glm::mix(emerald, rose, (t - 0.28f) / 0.34f);
  }
  return glm::mix(rose, violet, (t - 0.62f) / 0.38f);
}

ManaParticle* spawn_mana(
  hierro::World& world,
  float x,
  float y,
  float energy,
  float corruption,
  float vx,
  float vy
) {
  auto* pool = world.try_resource<ManaPool>();
  auto* assets = world.try_resource<ArenaAssets>();
  if (!pool || !assets || !assets->glow.valid() || pool->entities.empty()) {
    return nullptr;
  }
  auto& registry = world.registry();
  entt::entity entity = entt::null;
  const std::size_t count = pool->entities.size();
  for (std::size_t i = 0; i < count; ++i) {
    const std::size_t index = (pool->cursor + i) % count;
    const auto candidate = pool->entities[index];
    auto* particle = registry.try_get<ManaParticle>(candidate);
    if (particle && !particle->active) {
      entity = candidate;
      pool->cursor = static_cast<uint32_t>((index + 1) % count);
      break;
    }
  }
  if (entity == entt::null) {
    float oldest = -1.f;
    for (const auto candidate : pool->entities) {
      auto* particle = registry.try_get<ManaParticle>(candidate);
      if (!particle) {
        continue;
      }
      if (particle->age > oldest) {
        oldest = particle->age;
        entity = candidate;
      }
    }
    if (entity == entt::null) {
      return nullptr;
    }
    deactivate_particle(world, entity);
  }

  auto* particle = registry.try_get<ManaParticle>(entity);
  auto* position = registry.try_get<Position2D>(entity);
  auto* velocity = registry.try_get<Velocity2D>(entity);
  auto* purity = registry.try_get<ManaPurity>(entity);
  auto* transform = registry.try_get<hierro::Transform2d>(entity);
  auto* sprite = registry.try_get<hierro::Sprite>(entity);
  auto* scale = registry.try_get<VisualScale>(entity);
  auto* offset = registry.try_get<RenderOffset2D>(entity);
  if (
    !particle || !position || !velocity || !purity || !transform || !sprite || !scale
    || !offset
  ) {
    return nullptr;
  }

  const float safe_energy = std::max(energy, 0.15f);
  const float safe_corruption = clampf(corruption, 0.f, 1.f);
  particle->active = true;
  particle->energy = safe_energy;
  particle->age = 0.f;
  particle->seed = rand01(world);
  particle->lift = 0.f;
  purity->corruption = safe_corruption;
  position->x = x;
  position->y = y;
  velocity->vx = vx;
  velocity->vy = vy;
  transform->position = { x, y };
  transform->scale = { 1.f, 1.f };
  sprite->texture = assets->glow;
  sprite->size = { 0.38f, 0.38f };
  sprite->color = mana_color(safe_corruption);
  sprite->blend = hierro::BlendMode::eAdditive;
  sprite->z_order = 18.f;
  sprite->flip_y = true;
  sprite->visible = false;
  scale->value = 0.55f + safe_energy * 0.18f;
  offset->x = 0.f;
  offset->y = 0.f;
  offset->height = 0.f;
  ++pool->active;
  return particle;
}

void burst_mana(
  hierro::World& world,
  float x,
  float y,
  int count,
  float corruption,
  float speed,
  float energy
) {
  count = std::max(count, 0);
  for (int i = 0; i < count; ++i) {
    const float angle = rand01(world) * kTau;
    const float magnitude = speed * (0.35f + rand01(world) * 0.9f);
    spawn_mana(
      world,
      x + std::cos(angle) * 0.15f,
      y + std::sin(angle) * 0.15f,
      energy * (0.75f + rand01(world) * 0.55f),
      clampf(corruption + (rand01(world) - 0.5f) * 0.15f, 0.f, 1.f),
      std::cos(angle) * magnitude,
      std::sin(angle) * magnitude
    );
  }
}

void reset_mana_field(hierro::World& world) {
  auto* pool = world.try_resource<ManaPool>();
  if (!pool) {
    return;
  }
  auto& registry = world.registry();
  for (const auto entity : pool->entities) {
    auto* particle = registry.try_get<ManaParticle>(entity);
    if (!particle || !particle->active) {
      continue;
    }
    particle->active = false;
    if (auto* sprite = registry.try_get<hierro::Sprite>(entity); sprite) {
      sprite->visible = false;
    }
    particle->lift = 0.f;
  }
  pool->active = 0;
  if (auto* grid = world.try_resource<ManaGrid>(); grid) {
    grid->clear();
  }
}

void seed_mana_field(hierro::World& world) {
  const auto player = find_player(world);
  glm::vec2 center { 0.f, 0.f };
  if (player != entt::null) {
    if (auto* position = world.registry().try_get<Position2D>(player); position) {
      center = { position->x, position->y };
    }
  }

  for (int i = 0; i < 300; ++i) {
    const float angle = rand01(world) * kTau;
    const float radius = 0.45f + std::sqrt(rand01(world)) * 8.2f;
    spawn_mana(
      world,
      center.x + std::cos(angle) * radius,
      center.y + std::sin(angle) * radius,
      1.2f + rand01(world) * 0.75f,
      rand01(world) * 0.05f,
      (rand01(world) - 0.5f) * 0.7f,
      (rand01(world) - 0.5f) * 0.7f
    );
  }

  auto& registry = world.registry();
  for (const auto plant : registry.view<const PlantTag, const Position2D>()) {
    const auto& position = registry.get<Position2D>(plant);
    for (int i = 0; i < 110; ++i) {
      const float angle = rand01(world) * kTau;
      const float radius = 0.4f + rand01(world) * 2.8f;
      spawn_mana(
        world,
        position.x + std::cos(angle) * radius,
        position.y + std::sin(angle) * radius,
        1.25f + rand01(world) * 0.6f,
        rand01(world) * 0.06f,
        0.f,
        0.f
      );
    }
  }

  for (int i = 0; i < 300; ++i) {
    const float x = (rand01(world) * 2.f - 1.f) * (kArenaHalfX - 2.f);
    const float y = (rand01(world) * 2.f - 1.f) * (kArenaHalfZ - 2.f);
    spawn_mana(
      world,
      x,
      y,
      0.9f + rand01(world) * 0.8f,
      0.48f + rand01(world) * 0.5f,
      (rand01(world) - 0.5f) * 0.8f,
      (rand01(world) - 0.5f) * 0.8f
    );
  }
}

float consume_mana(hierro::World& world, glm::vec2 center, float radius, float amount) {
  if (amount <= 0.f) {
    return 0.f;
  }
  const auto player_mana = sample_player_mana(world, center, radius);
  if (player_mana.available + 1e-3f < amount) {
    return 0.f;
  }
  auto* grid = world.try_resource<ManaGrid>();
  if (!grid) {
    return 0.f;
  }
  struct Candidate {
    float distance = 0.f;
    uint32_t index = 0;
  };
  std::vector<Candidate> candidates;
  const int cell_radius = int(std::ceil(radius / kManaGridCell)) + 1;
  auto& registry = world.registry();
  grid->for_neighbors(center.x, center.y, cell_radius, [&](uint32_t index) {
    if (index >= grid->refs.size()) {
      return;
    }
    const auto entity = grid->refs[index].entity;
    auto* position = registry.try_get<Position2D>(entity);
    auto* particle = registry.try_get<ManaParticle>(entity);
    if (!position || !particle || !particle->active) {
      return;
    }
    const float distance = length_squared(
      { position->x - center.x, position->y - center.y }
    );
    if (distance <= radius * radius) {
      candidates.push_back(Candidate { distance, index });
    }
  });
  std::stable_sort(
    candidates.begin(),
    candidates.end(),
    [](const Candidate& a, const Candidate& b) { return a.distance < b.distance; }
  );

  auto* tuning = world.try_resource<ManaTuning>();
  const float energy_scale = tuning ? std::max(tuning->energy_scale, 0.001f) : 1.f;
  float remaining = amount / energy_scale;
  for (const auto& candidate : candidates) {
    if (remaining <= 1e-4f) {
      break;
    }
    const auto entity = grid->refs[candidate.index].entity;
    auto* particle = registry.try_get<ManaParticle>(entity);
    if (!particle || !particle->active) {
      continue;
    }
    const float take = std::min(remaining, particle->energy);
    particle->energy -= take;
    remaining -= take;
    if (particle->energy <= 0.05f) {
      deactivate_particle(world, entity);
    }
  }
  return amount - remaining;
}

PlayerMana sample_player_mana(hierro::World& world, glm::vec2 center, float radius) {
  PlayerMana result;
  auto* grid = world.try_resource<ManaGrid>();
  auto* tuning = world.try_resource<ManaTuning>();
  if (!grid) {
    return result;
  }
  const float energy_scale = tuning ? tuning->energy_scale : 1.f;
  const int cell_radius = int(std::ceil(radius / kManaGridCell)) + 1;
  grid->for_neighbors(center.x, center.y, cell_radius, [&](uint32_t index) {
    if (index >= grid->refs.size()) {
      return;
    }
    const auto entity = grid->refs[index].entity;
    auto* position = world.registry().try_get<Position2D>(entity);
    auto* particle = world.registry().try_get<ManaParticle>(entity);
    auto* purity = world.registry().try_get<ManaPurity>(entity);
    if (!position || !particle || !purity || !particle->active) {
      return;
    }
    const float dx = position->x - center.x;
    const float dy = position->y - center.y;
    if (dx * dx + dy * dy > radius * radius) {
      return;
    }
    const float energy = particle->energy * energy_scale;
    result.available += energy;
    result.corruption += energy * purity->corruption;
    ++result.captured;
  });
  if (result.available > 1e-4f) {
    result.corruption /= result.available;
  }
  return result;
}

void compress_mana(hierro::World& world, glm::vec2 center, float radius, int tier) {
  auto* grid = world.try_resource<ManaGrid>();
  if (!grid) {
    return;
  }
  const int cell_radius = int(std::ceil(radius / kManaGridCell)) + 1;
  const float strength = 7.f + float(tier) * 2.8f;
  grid->for_neighbors(center.x, center.y, cell_radius, [&](uint32_t index) {
    if (index >= grid->refs.size()) {
      return;
    }
    const auto entity = grid->refs[index].entity;
    auto& registry = world.registry();
    auto* position = registry.try_get<Position2D>(entity);
    auto* velocity = registry.try_get<Velocity2D>(entity);
    auto* particle = registry.try_get<ManaParticle>(entity);
    if (!position || !velocity || !particle || !particle->active) {
      return;
    }
    const float dx = center.x - position->x;
    const float dy = center.y - position->y;
    const float distance = std::sqrt(dx * dx + dy * dy);
    if (distance > radius || distance < 0.05f) {
      return;
    }
    const float falloff = 1.f - distance / radius;
    velocity->vx += dx / distance * strength * (0.35f + falloff);
    velocity->vy += dy / distance * strength * (0.35f + falloff);
    particle->energy = std::min(3.5f, particle->energy + 0.02f * float(tier));
    particle->lift = std::min(2.6f, particle->lift + 0.5f + 0.16f * float(tier));
  });
  add_ring(
    world,
    center,
    0.3f,
    0.2f,
    radius * 0.72f,
    { 0.5f, 1.f, 1.f, 0.6f },
    0.28f
  );
}

void explode_mana(hierro::World& world, glm::vec2 center, float radius, int tier) {
  auto* grid = world.try_resource<ManaGrid>();
  if (!grid) {
    return;
  }
  const int cell_radius = int(std::ceil(radius / kManaGridCell)) + 1;
  grid->for_neighbors(center.x, center.y, cell_radius, [&](uint32_t index) {
    if (index >= grid->refs.size()) {
      return;
    }
    const auto entity = grid->refs[index].entity;
    auto& registry = world.registry();
    auto* position = registry.try_get<Position2D>(entity);
    auto* velocity = registry.try_get<Velocity2D>(entity);
    auto* particle = registry.try_get<ManaParticle>(entity);
    if (!position || !velocity || !particle || !particle->active) {
      return;
    }
    const float dx = position->x - center.x;
    const float dy = position->y - center.y;
    const float distance = std::sqrt(dx * dx + dy * dy);
    if (distance > radius) {
      return;
    }
    const float inv = distance < 0.05f ? 0.f : 1.f / distance;
    const float impulse = 7.f + float(tier) * 3.f;
    velocity->vx += dx * inv * impulse;
    velocity->vy += dy * inv * impulse;
  });
  burst_mana(world, center.x, center.y, 8 + tier * 8, 0.4f, 5.f + float(tier) * 1.5f, 1.4f);
}

void add_ring(
  hierro::World& world,
  glm::vec2 center,
  float height,
  float radius,
  float target_radius,
  glm::vec4 color,
  float life
) {
  auto& effects = world.ensure_resource<Effects>();
  effects.rings.push_back(
    EffectRing {
      .center = center,
      .height = height,
      .radius = radius,
      .target_radius = target_radius,
      .color = color,
      .life = std::max(life, 0.01f),
      .max_life = std::max(life, 0.01f),
    }
  );
  spawn_pixel_burst(
    world,
    center,
    color,
    8 + int(target_radius * 2.2f),
    2.2f + target_radius * 0.65f,
    -1.2f,
    color.a
  );
}

void add_arc(
  hierro::World& world,
  glm::vec2 center,
  float height,
  float facing,
  float radius,
  float half_angle,
  glm::vec4 color,
  float life
) {
  auto& effects = world.ensure_resource<Effects>();
  effects.arcs.push_back(
    EffectArc {
      .center = center,
      .height = height,
      .facing = facing,
      .radius = radius,
      .half_angle = half_angle,
      .color = color,
      .life = std::max(life, 0.01f),
      .max_life = std::max(life, 0.01f),
    }
  );
  spawn_pixel_burst(
    world,
    center + glm::vec2(std::cos(facing), std::sin(facing)) * radius * 0.55f,
    color,
    10,
    radius * 1.6f,
    -0.8f,
    color.a
  );
}

void add_line(
  hierro::World& world,
  glm::vec3 a,
  glm::vec3 b,
  glm::vec4 color,
  float life
) {
  auto& effects = world.ensure_resource<Effects>();
  effects.lines.push_back(
    EffectLine {
      .a = a,
      .b = b,
      .color = color,
      .life = std::max(life, 0.01f),
      .max_life = std::max(life, 0.01f),
    }
  );
  spawn_pixel_burst(
    world,
    glm::vec2((a.x + b.x) * 0.5f, (a.z + b.z) * 0.5f),
    color,
    4,
    1.8f,
    -0.5f,
    color.a
  );
}

void add_shake(hierro::World& world, float amount) {
  auto* rig = world.try_resource<CameraRig>();
  if (!rig) {
    return;
  }
  rig->shake = std::min(1.8f, rig->shake + amount);
}

entt::entity spawn_enemy(
  hierro::World& world,
  EnemyKind kind,
  float x,
  float y,
  int wave
) {
  auto* assets = world.try_resource<ArenaAssets>();
  if (!assets || !(kind == EnemyKind::Striker ? assets->striker : assets->caster).valid()) {
    return entt::null;
  }
  const bool striker = kind == EnemyKind::Striker;
  const float base_health = striker ? 54.f : 38.f;
  Enemy enemy;
  enemy.kind = kind;
  enemy.health = base_health + float(std::max(wave - 1, 0)) * 9.f;
  enemy.max_health = enemy.health;
  enemy.speed = striker ? 2.35f + float(wave) * 0.06f : 1.65f;
  enemy.attack_cooldown = 0.7f + rand01(world) * 1.2f;
  enemy.facing = rand01(world) * kTau;

  const auto entity = world.spawn(
    Position2D { x, y },
    Velocity2D {},
    VisualScale { 1.f },
    Facing2D { enemy.facing, false, 0.f },
    ManaWell { .intensity = 1.9f + float(wave) * 0.08f, .capture_radius = 3.1f },
    TagEntity { .text = {}, .kind = TagKind::Enemy, .height = striker ? 2.15f : 2.95f },
    enemy
  );
  return entity;
}

entt::entity spawn_plant(hierro::World& world, float x, float y, bool temporary) {
  auto* assets = world.try_resource<ArenaAssets>();
  if (!assets || !assets->glow.valid()) {
    return entt::null;
  }
  const float growth = temporary ? 0.08f : 1.f;
  const float spin = rand01(world) * kTau;
  const uint32_t seed = uint32_t(rand01(world) * 4294967295.f);
  const auto entity = world.spawn(
    Position2D { x, y },
    Velocity2D {},
    VisualScale { growth },
    Facing2D { spin, true, 0.18f + rand01(world) * 0.15f },
    hierro::Transform2d { .position = { x, y } },
    ManaWell { .intensity = 2.15f, .capture_radius = 3.2f },
    ManaProducer {
      .density = 7.5f,
      .radius = 2,
      .speed = temporary ? 3.2f : 2.15f,
      .stock = 0.f,
    },
    TagEntity { .text = {}, .kind = TagKind::Plant, .height = 2.55f },
    FractalPlant { .growth = growth, .temporary = temporary, .seed = seed },
    PlantTag {}
  );

  const auto glow = world.spawn(
    Position2D { x, y },
    hierro::Transform2d { .position = { x, y } },
    hierro::Sprite {
      .texture = assets->glow,
      .size = { 2.0f, 2.0f },
      .color = { 0.14f, 1.0f, 0.42f, 0.11f },
      .z_order = 8.f,
      .flip_y = true,
      .blend = hierro::BlendMode::eAdditive,
    },
    Follow2D { .target = entity },
    RenderOffset2D { .height = 0.45f },
    SpawnedLight {
      .owner = entity,
      .base_intensity = 1.65f,
      .pulse_speed = 1.7f + rand01(world) * 0.8f,
      .color = glm::vec3(0.2f, 1.f, 0.65f),
    }
  );
  (void)glow;
  (void)assets;
  burst_mana(world, x, y, temporary ? 10 : 4, 0.f, 2.4f, 1.3f);
  add_ring(world, { x, y }, 0.12f, 0.3f, 2.8f, { 0.25f, 1.f, 0.6f, 0.7f }, 0.6f);
  return entity;
}

entt::entity spawn_spell(
  hierro::World& world,
  bool from_player,
  glm::vec2 position,
  glm::vec2 direction,
  Element element,
  int tier,
  float power,
  bool pierce,
  bool nova,
  bool vortex
) {
  auto* assets = world.try_resource<ArenaAssets>();
  if (!assets) {
    return entt::null;
  }
  hierro::TextureHandle texture = assets->spell_void;
  float speed = 14.f;
  if (from_player) {
    switch (element) {
      case Element::Fire:
        texture = assets->spell_fire;
        speed = 28.f;
        break;
      case Element::Volt:
        texture = assets->spell_volt;
        speed = 35.f;
        break;
      case Element::Verdant:
        texture = assets->spell_verdant;
        speed = 20.f;
        break;
      case Element::Void:
        texture = assets->spell_void;
        speed = 16.f;
        break;
    }
  }
  if (!texture.valid()) {
    return entt::null;
  }
  const auto normalized = safe_normalize(direction);
  const float radius = from_player ? 0.42f + 0.06f * float(tier) : 0.52f;
  const auto entity = world.spawn(
    Position2D { position.x, position.y },
    Velocity2D { normalized.x * speed, normalized.y * speed },
    VisualScale { 1.f },
    SpellProjectile {
      .from_player = from_player,
      .tier = static_cast<uint8_t>(std::max(1, std::min(3, tier))),
      .power = power,
      .element = element,
      .radius = radius,
      .life = 5.5f,
      .corruption = from_player
        ? (element == Element::Verdant ? 0.f : 0.08f * float(tier))
        : 1.f,
      .pierce = pierce,
      .nova = nova,
      .vortex = vortex,
      .dead = false,
      .source = find_player(world),
    }
  );
  add_ring(
    world,
    position,
    0.2f,
    0.2f,
    1.3f,
    glm::vec4(element_color(element), 0.7f),
    0.24f
  );
  return entity;
}

void spawn_effect_burst(
  hierro::World& world,
  glm::vec2 center,
  glm::vec4 color,
  int count,
  float speed,
  float size
) {
  auto* assets = world.try_resource<ArenaAssets>();
  if (!assets || !assets->glow.valid()) {
    return;
  }
  const auto entity = world.spawn(
    hierro::Transform2d { .position = center },
    hierro::ParticleEmitter2d {
      .active = true,
      .emit_rate = 0.f,
      .max_particles = static_cast<uint32_t>(std::max(count, 1)),
      .lifetime_min = 0.22f,
      .lifetime_max = 0.7f,
      .speed_min = speed * 0.25f,
      .speed_max = speed,
      .direction_rad = 0.f,
      .spread_rad = kTau,
      .gravity = { 0.f, -1.5f },
      .damping = 1.7f,
      .start_color = color,
      .end_color = { color.r, color.g, color.b, 0.f },
      .start_size = size,
      .end_size = size * 0.08f,
      .blend = hierro::BlendMode::eAdditive,
      .z_order = 28.f,
      .texture = assets->glow,
    },
    FxBurst { .life = 0.9f }
  );
  auto* emitter = world.registry().try_get<hierro::ParticleEmitter2d>(entity);
  if (emitter) {
    emitter->burst(static_cast<uint32_t>(std::max(count, 1)));
  }
}

void spawn_screen_flash(hierro::World& world, glm::vec4 color, float duration) {
  auto& flash = world.ensure_resource<ScreenFlash>();
  flash.color = color;
  flash.life = std::max(duration, 0.01f);
  flash.max_life = std::max(duration, 0.01f);
}

void update_effects(hierro::World& world, float dt) {
  auto* effects = world.try_resource<Effects>();
  auto* gizmos = world.try_resource<hierro::Gizmos2d>();
  if (!effects) {
    return;
  }
  if (gizmos) {
    for (const auto& line : effects->lines) {
      const float alpha = clampf(line.life / line.max_life, 0.f, 1.f);
      auto color = line.color;
      color.a *= alpha;
      const float lift = (line.a.z + line.b.z) * 0.12f;
      gizmos->line(
        { line.a.x, line.a.y + lift },
        { line.b.x, line.b.y + lift },
        { color.r * 1.35f, color.g * 1.35f, color.b * 1.35f, color.a }
      );
    }
    for (auto& ring : effects->rings) {
      const float alpha = clampf(ring.life / ring.max_life, 0.f, 1.f);
      auto color = ring.color;
      color.a *= alpha;
      const float eased = 1.f - (1.f - alpha) * (1.f - alpha);
      const float radius = ring.radius + (ring.target_radius - ring.radius) * eased;
      const glm::vec2 center = ring.center + glm::vec2(0.f, ring.height * 0.12f);
      gizmos->circle(
        center,
        radius,
        { color.r * 1.45f, color.g * 1.45f, color.b * 1.45f, color.a },
        48
      );
      if (radius > 0.7f) {
        gizmos->circle(
          center,
          std::max(0.05f, radius - 0.08f),
          { color.r, color.g, color.b, color.a * 0.35f },
          40
        );
      }
    }
    for (const auto& arc : effects->arcs) {
      const float alpha = clampf(arc.life / arc.max_life, 0.f, 1.f);
      auto color = arc.color;
      color.a *= alpha;
      const glm::vec2 center = arc.center + glm::vec2(0.f, arc.height * 0.12f);
      constexpr int segments = 22;
      glm::vec2 previous {};
      for (int i = 0; i <= segments; ++i) {
        const float t = float(i) / float(segments);
        const float angle = arc.facing - arc.half_angle + arc.half_angle * 2.f * t;
        const glm::vec2 current {
          center.x + std::cos(angle) * arc.radius,
          center.y + std::sin(angle) * arc.radius,
        };
        if (i > 0) {
          gizmos->line(
            previous,
            current,
            { color.r * 1.8f, color.g * 1.55f, color.b * 1.2f, color.a }
          );
          if (i % 2 == 0) {
            gizmos->line(
              { previous.x, previous.y + 0.07f },
              { current.x, current.y + 0.07f },
              { color.r, color.g, color.b, color.a * 0.3f }
            );
          }
        }
        previous = current;
      }
    }
  }

  for (auto& line : effects->lines) {
    line.life -= dt;
  }
  for (auto& ring : effects->rings) {
    ring.life -= dt;
  }
  for (auto& arc : effects->arcs) {
    arc.life -= dt;
  }
  std::erase_if(effects->lines, [](const EffectLine& value) { return value.life <= 0.f; });
  std::erase_if(effects->rings, [](const EffectRing& value) { return value.life <= 0.f; });
  std::erase_if(effects->arcs, [](const EffectArc& value) { return value.life <= 0.f; });
}

} // namespace phantasmaria::game
