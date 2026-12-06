#pragma once

#include "phantasmaria/audio/audio_synth.hpp"
#include "phantasmaria/core/game_types.hpp"

#include <hierro/core/status.hpp>

#include <glm/glm.hpp>
#include <string>

namespace hierro {
class World;
}

namespace phantasmaria::game {

inline constexpr float kTau = 6.28318530717958647692f;

float length_squared(glm::vec2 value);
glm::vec2 safe_normalize(glm::vec2 value);
float clampf(float value, float lo, float hi);
void clamp_to_arena(Position2D& position, float margin = 0.45f);
std::string format(const char* fmt, ...);

float rand01(hierro::World& world);
int rand_int(hierro::World& world, int min_value, int max_value);

const char* weapon_name(WeaponKind kind);
const char* element_name(Element element);
glm::vec3 element_color(Element element);
bool element_beats(Element attacker, Element defender);
float element_advantage(Element attacker, Element defender);

Weapon make_weapon(WeaponKind kind);
Inventory make_inventory();

entt::entity find_player(hierro::World& world);
entt::entity nearest_enemy(hierro::World& world, glm::vec2 position, float max_distance);

ManaParticle* spawn_mana(
  hierro::World& world,
  float x,
  float y,
  float energy,
  float corruption,
  float vx = 0.f,
  float vy = 0.f
);
void burst_mana(
  hierro::World& world,
  float x,
  float y,
  int count,
  float corruption,
  float speed,
  float energy = 1.5f
);
void reset_mana_field(hierro::World& world);
void seed_mana_field(hierro::World& world);
float consume_mana(hierro::World& world, glm::vec2 center, float radius, float amount);
PlayerMana sample_player_mana(hierro::World& world, glm::vec2 center, float radius);
void compress_mana(hierro::World& world, glm::vec2 center, float radius, int tier);
void explode_mana(hierro::World& world, glm::vec2 center, float radius, int tier);

void add_ring(
  hierro::World& world,
  glm::vec2 center,
  float height,
  float radius,
  float target_radius,
  glm::vec4 color,
  float life
);
void add_arc(
  hierro::World& world,
  glm::vec2 center,
  float height,
  float facing,
  float radius,
  float half_angle,
  glm::vec4 color,
  float life
);
void add_line(
  hierro::World& world,
  glm::vec3 a,
  glm::vec3 b,
  glm::vec4 color,
  float life
);
void add_shake(hierro::World& world, float amount);
void spawn_effect_burst(
  hierro::World& world,
  glm::vec2 center,
  glm::vec4 color,
  int count,
  float speed,
  float size = 0.7f
);
void spawn_screen_flash(hierro::World& world, glm::vec4 color, float duration);
glm::vec4 mana_color(float corruption);

entt::entity spawn_enemy(
  hierro::World& world,
  EnemyKind kind,
  float x,
  float y,
  int wave
);
entt::entity spawn_plant(hierro::World& world, float x, float y, bool temporary);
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
);

void damage_enemy(hierro::World& world, entt::entity enemy, float damage, bool interrupt);
void damage_player(
  hierro::World& world,
  float damage,
  bool magical,
  entt::entity source
);
void warp_to_tag(hierro::World& world, entt::entity target);
float damage_weapon(hierro::World& world, Inventory& inventory, int slot, float amount);
void shatter_weapon(hierro::World& world, Inventory& inventory, int slot);
void repair_weapon(Inventory& inventory, int slot, float amount);

void abort_chant(hierro::World& world, bool forced);
void cast_chant_spell(hierro::World& world);
void start_wave(hierro::World& world, int wave);
void reset_run(hierro::World& world);
void update_effects(hierro::World& world, float dt);

} // namespace phantasmaria::game
