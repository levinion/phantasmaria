#pragma once

#include <hierro/core/handle.hpp>
#include <hierro/render/texture.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace phantasmaria {

// Side-view world: 1280 x 720 render pixels (hierro::scene2d has +Y downward).
// Gameplay logic stays in meters with +Y upward; render_from_logic flips Y.
inline constexpr float kWorldScale = 32.f;
inline constexpr float kWorldCenterX = 640.f;
inline constexpr float kWorldCenterY = 360.f;
inline constexpr float kArenaHalfX = 18.f;
inline constexpr float kArenaHalfZ = 10.f;

inline glm::vec2 render_from_logic(glm::vec2 logic) {
  return { kWorldCenterX + logic.x * kWorldScale, kWorldCenterY - logic.y * kWorldScale };
}

inline glm::vec2 logic_from_render(glm::vec2 render) {
  return { (render.x - kWorldCenterX) / kWorldScale, -(render.y - kWorldCenterY) / kWorldScale };
}
inline constexpr std::size_t kMaxManaParticles = 1100;
inline constexpr std::size_t kManaGridCols = 24;
inline constexpr std::size_t kManaGridRows = 18;
inline constexpr float kManaGridCell = 2.f;
inline constexpr float kManaGridMinX = -24.f;
inline constexpr float kManaGridMinZ = -18.f;

// ---------------------------------------------------------------------------
// Logic lives entirely on the XZ plane. Every gameplay entity carries these
// two components; the renderer-only sync step maps (x, y) to (x, height, y).
// ---------------------------------------------------------------------------

struct Position2D {
  float x = 0.f;
  float y = 0.f; // world Z
};

struct Velocity2D {
  float vx = 0.f;
  float vy = 0.f; // world Z velocity
};

struct VisualScale {
  float value = 1.f;
};

struct Facing2D {
  float radians = 0.f;
  bool spin = false;
  float spin_speed = 0.6f;
};

struct Follow2D {
  entt::entity target = entt::null;
};

// Visual-only offset layered on top of the authoritative 2D position. Used by
// mana clouds for the Y-rising spiral and foreground parallax props.
struct RenderOffset2D {
  float x = 0.f;
  float y = 0.f;
  float height = 0.f; // visual-only screen-up lift
};

// ---------------------------------------------------------------------------
// Mana field
// ---------------------------------------------------------------------------

struct ManaParticle {
  float energy = 1.5f;
  float age = 0.f;
  float seed = 0.f;
  float lift = 0.f;
  bool active = false;
};

struct ManaPurity {
  // 0 = pure cyan/white, 1 = heavily corrupted violet-red.
  float corruption = 0.f;
};

struct ManaWell {
  float intensity = 4.f;
  float capture_radius = 3.4f;
};

struct ManaProducer {
  float density = 7.f;
  int radius = 2;
  float speed = 2.4f; // particles per second
  float stock = 0.f;
};

struct ParticleTuning {
  float sigma = 0.82f;
  float G = 2.8f;
  float epsilon = 0.06f;
  int radius = 2;
  float max_v = 8.f;
  float damping = 0.82f;
};

struct ManaTuning {
  float sigma = 1.8f;
  float G = 4.2f;
  float epsilon = 0.08f;
  int radius = 2;
  float energy_scale = 0.38f;
  float well_pull = 1.05f;
  float swirl = 1.35f;
  float corruption_rate = 0.f;
};

struct ParticleRef {
  entt::entity entity = entt::null;
};

struct ManaGrid {
  std::array<std::vector<uint32_t>, kManaGridCols * kManaGridRows> cells;
  std::vector<ParticleRef> refs;

  void clear() {
    for (auto& cell : this->cells) {
      cell.clear();
    }
    this->refs.clear();
  }

  static int column(float x) {
    const int value = static_cast<int>((x - kManaGridMinX) / kManaGridCell);
    return value < 0 ? 0 : (value >= static_cast<int>(kManaGridCols)
                              ? static_cast<int>(kManaGridCols) - 1
                              : value);
  }

  static int row(float z) {
    const int value = static_cast<int>((z - kManaGridMinZ) / kManaGridCell);
    return value < 0 ? 0 : (value >= static_cast<int>(kManaGridRows)
                              ? static_cast<int>(kManaGridRows) - 1
                              : value);
  }

  static uint32_t cell_index(int col, int row_value) {
    return static_cast<uint32_t>(row_value) * kManaGridCols + static_cast<uint32_t>(col);
  }

  void insert(uint32_t ref_index, float x, float z) {
    this->cells[cell_index(column(x), row(z))].push_back(ref_index);
  }

  template<typename Fn>
  void for_neighbors(float x, float z, int radius, Fn&& fn) const {
    const int center_col = column(x);
    const int center_row = row(z);
    const int min_col = center_col - radius < 0 ? 0 : center_col - radius;
    const int max_col = center_col + radius >= static_cast<int>(kManaGridCols)
      ? static_cast<int>(kManaGridCols) - 1
      : center_col + radius;
    const int min_row = center_row - radius < 0 ? 0 : center_row - radius;
    const int max_row = center_row + radius >= static_cast<int>(kManaGridRows)
      ? static_cast<int>(kManaGridRows) - 1
      : center_row + radius;
    for (int r = min_row; r <= max_row; ++r) {
      for (int c = min_col; c <= max_col; ++c) {
        for (const uint32_t index : this->cells[cell_index(c, r)]) {
          fn(index);
        }
      }
    }
  }
};

struct ManaPool {
  std::vector<entt::entity> entities;
  uint32_t cursor = 0;
  uint32_t active = 0;
};

// ---------------------------------------------------------------------------
// Tags, player, weapons, chant
// ---------------------------------------------------------------------------

enum class TagKind : uint8_t { Enemy = 0, Plant, Pillar };

struct TagEntity {
  std::string text;
  TagKind kind = TagKind::Enemy;
  float height = 2.2f;
};

struct TagAssignment {
  std::vector<entt::entity> order;
  std::string buffer;
  float pulse = 0.f;
  entt::entity last_target = entt::null;
};

struct PlayerTag {};

struct Player {
  float health = 100.f;
  float max_health = 100.f;
  float facing = 0.f;
  float invulnerability = 0.f;
  float flash_cooldown = 0.f;
  float warp_cooldown = 0.f;
  float sword_cooldown = 0.f;
  float parry_timer = 0.f;
  float corruption = 0.f;
  float low_mana_flash = 0.f;
  float mana_sight = 0.f;
  float mana_flash = 0.f;
  float space_hold_time = 0.f;
  bool space_was_down = false;
  bool space_chant_triggered = false;
  bool dead = false;
  bool grounded = false;
  float coyote_time = 0.f;
  float jump_buffer = 0.f;
  int jump_count = 0;
  float dash_timer = 0.f;
};

struct PlayerMana {
  float available = 0.f;
  float corruption = 0.f;
  int captured = 0;
};

enum class Element : uint8_t { Fire = 0, Volt, Verdant, Void };
enum class WeaponKind : uint8_t { Pyre = 0, Volt, Verdant };

struct Weapon {
  WeaponKind kind = WeaponKind::Pyre;
  Element element = Element::Fire;
  float durability = 100.f;
  float max_durability = 100.f;
  float repair_timer = 0.f;
  float power = 1.f;
  bool broken = false;
};

struct Inventory {
  std::array<Weapon, 3> slots {};
  int active = 0;
};

struct ChantSession {
  bool active = false;
  bool held_by_space = false;
  int tier = 0;
  int segment_index = 0;
  std::size_t char_index = 0;
  std::array<std::string, 3> words {};
  std::array<std::string, 2> branches {};
  bool branches_visible = false;
  int branch_active = 0;
  int typed_count = 0;
  float pulse = 0.f;
  float error_flash = 0.f;
  float action_lock = 0.f;
  std::string status;
};

// ---------------------------------------------------------------------------
// Enemies, waves, projectiles
// ---------------------------------------------------------------------------

enum class EnemyKind : uint8_t { Striker = 0, Caster };
enum class EnemyState : uint8_t { Approach = 0, Windup, Dash, Recover, Cast, Stunned };

struct Enemy {
  EnemyKind kind = EnemyKind::Striker;
  EnemyState state = EnemyState::Approach;
  float health = 60.f;
  float max_health = 60.f;
  float timer = 0.f;
  float stun = 0.f;
  float facing = 0.f;
  float attack_cooldown = 1.f;
  float speed = 2.5f;
  float cast_progress = 0.f;
  int cast_tier = 0;
  bool dead = false;
  bool dash_hit = false;
  float hit_flash = 0.f;
  glm::vec2 dash_direction { 0.f, 1.f };
};

struct WaveState {
  int wave = 1;
  int alive = 0;
  int spawned = 0;
  float intermission = 0.f;
  bool waiting_next = false;
  bool game_over = false;
  float game_over_timer = 0.f;
  float banner_timer = 0.f;
  std::string banner;
  std::string sub_banner;
};

struct SpellProjectile {
  bool from_player = false;
  uint8_t tier = 1;
  float power = 40.f;
  Element element = Element::Fire;
  float radius = 0.42f;
  float life = 5.f;
  float corruption = 0.f;
  bool pierce = false;
  bool nova = false;
  bool vortex = false;
  bool dead = false;
  entt::entity source = entt::null;
  std::array<entt::entity, 16> hits {};
  uint8_t hit_count = 0;

  bool has_hit(entt::entity entity) const {
    for (uint8_t i = 0; i < this->hit_count; ++i) {
      if (this->hits[i] == entity) {
        return true;
      }
    }
    return false;
  }

  void remember(entt::entity entity) {
    if (this->hit_count < this->hits.size()) {
      this->hits[this->hit_count++] = entity;
    }
  }
};

// ---------------------------------------------------------------------------
// Procedural arena / effect data
// ---------------------------------------------------------------------------

struct CameraRig {
  entt::entity camera = entt::null;
  glm::vec2 focus { kWorldCenterX, kWorldCenterY };
  float shake = 0.f;
  float elapsed = 0.f;
};

struct ScreenFlash {
  glm::vec4 color { 1.f };
  float life = 0.f;
  float max_life = 1.f;
};

struct FxBurst {
  float life = 1.f;
};

struct PlayerAuraTag {};

struct EffectLine {
  glm::vec3 a { 0.f };
  glm::vec3 b { 0.f };
  glm::vec4 color { 1.f };
  float life = 0.3f;
  float max_life = 0.3f;
};

struct EffectRing {
  glm::vec2 center { 0.f };
  float height = 0.1f;
  float radius = 1.f;
  float target_radius = 1.f;
  glm::vec4 color { 1.f };
  float life = 0.4f;
  float max_life = 0.4f;
};

struct EffectArc {
  glm::vec2 center { 0.f };
  float height = 0.7f;
  float facing = 0.f;
  float radius = 2.5f;
  float half_angle = 1.1f;
  glm::vec4 color { 1.f };
  float life = 0.18f;
  float max_life = 0.18f;
};

struct EffectSpark {
  glm::vec2 position { 0.f };
  glm::vec2 velocity { 0.f };
  glm::vec4 color { 1.f };
  float radius = 2.f;
  float life = 0.4f;
  float max_life = 0.4f;
  float gravity = 0.f;
};

struct Effects {
  std::vector<EffectLine> lines;
  std::vector<EffectRing> rings;
  std::vector<EffectArc> arcs;
  std::vector<EffectSpark> sparks;
};

struct FractalPlant {
  float growth = 1.f;
  bool temporary = false;
  uint32_t seed = 0x51ed270bu;
};

struct PlantTag {};

struct PhysicsActorTag {};

struct SpawnedLight {
  entt::entity owner = entt::null;
  float base_intensity = 2.f;
  float pulse_speed = 2.f;
  glm::vec3 color { 0.2f, 1.f, 0.7f };
};

struct Afterimage {
  glm::vec2 position { 0.f };
  float facing = 1.f;
  glm::vec4 color { 0.25f, 1.2f, 1.5f, 0.7f };
  float life = 0.24f;
  float max_life = 0.24f;
};

struct PlayerVisualState {
  std::array<glm::vec2, 7> scarf {};
  bool scarf_ready = false;
  std::vector<Afterimage> afterimages;
  float squash = 0.f;
  float afterimage_timer = 0.f;
  bool was_grounded = false;
};

struct Rng {
  uint32_t state = 0x2f6e2b1u;
};

} // namespace phantasmaria
