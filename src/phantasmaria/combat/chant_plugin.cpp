#include "phantasmaria/combat/chant_plugin.hpp"

#include "phantasmaria/core/game_types.hpp"
#include "phantasmaria/core/game_util.hpp"

#include <hierro/core/app.hpp>
#include <hierro/core/input.hpp>
#include <hierro/core/time.hpp>
#include <hierro/core/world.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace phantasmaria {
namespace {

struct WordPool {
  std::array<const char*, 5> words;
  int count = 0;
};

WordPool pool_for(Element element) {
  switch (element) {
    case Element::Fire:
      return { { "ignis", "vora", "astra", "cinder", "sol" }, 5 };
    case Element::Volt:
      // Volt compresses the chant: short, snappy true-words.
      return { { "arc", "ion", "vol", "zin", "kai" }, 5 };
    case Element::Verdant:
      return { { "virid", "sylva", "luma", "flora", "verd" }, 5 };
    case Element::Void:
      return { { "nihil", "void", "mora", "umbra", "teneb" }, 5 };
  }
  return { { "ignis", "vora", "astra", "cinder", "sol" }, 5 };
}

void choose_words(hierro::World& world, ChantSession& session, Element element) {
  const auto pool = pool_for(element);
  std::array<bool, 5> used { false, false, false, false, false };
  for (std::size_t i = 0; i < session.words.size(); ++i) {
    int index = game::rand_int(world, 0, pool.count - 1);
    int guard = 0;
    while (used[static_cast<std::size_t>(index)] && guard < 24) {
      index = game::rand_int(world, 0, pool.count - 1);
      ++guard;
    }
    used[static_cast<std::size_t>(index)] = true;
    session.words[i] = pool.words[static_cast<std::size_t>(index)];
  }
  session.segment_index = 0;
  session.char_index = 0;
  session.tier = 0;
  session.typed_count = 0;
  session.branches_visible = false;
  session.branch_active = 0;
  session.status = "TRACE THE TRUE WORDS";
}

void choose_branches(hierro::World& world, ChantSession& session) {
  constexpr std::array<std::string_view, 3> modifiers = { "nova", "pierce", "vortex" };
  const int first = game::rand_int(world, 0, 2);
  int second = game::rand_int(world, 0, 2);
  int guard = 0;
  while (second == first && guard < 12) {
    second = game::rand_int(world, 0, 2);
    ++guard;
  }
  session.branches[0] = modifiers[static_cast<std::size_t>(first)];
  session.branches[1] = modifiers[static_cast<std::size_t>(second)];
  session.branches_visible = true;
  session.branch_active = 0;
}

void enter_chant(hierro::World& world, bool held_by_space) {
  auto* session = world.try_resource<ChantSession>();
  auto& registry = world.registry();
  const auto player_entity = game::find_player(world);
  if (!session || player_entity == entt::null) {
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
    play_sfx(world, Sfx::Error, 0.7f);
    return;
  }
  *session = ChantSession {};
  session->active = true;
  session->held_by_space = held_by_space;
  choose_words(world, *session, weapon.element);
  if (held_by_space) {
    session->status = "HOLD SPACE: TYPE WORDS, RELEASE TO CAST";
  }
  play_sfx(world, chant_tone(0), 0.55f);
  game::add_ring(
    world,
    { position->x, position->y },
    0.2f,
    0.3f,
    2.4f,
    { 0.55f, 0.95f, 1.f, 0.75f },
    0.32f
  );
}

void complete_segment(hierro::World& world, ChantSession& session) {
  session.segment_index = std::min(session.segment_index + 1, 3);
  session.tier = session.segment_index;
  session.char_index = 0;
  const auto player_entity = game::find_player(world);
  if (player_entity == entt::null) {
    return;
  }
  auto* position = world.registry().try_get<Position2D>(player_entity);
  if (!position) {
    return;
  }
  game::compress_mana(
    world,
    { position->x, position->y },
    6.4f,
    std::max(1, session.tier)
  );
  game::add_ring(
    world,
    { position->x, position->y },
    0.45f,
    0.2f,
    1.4f,
    { 0.75f, 1.f, 1.f, 0.95f },
    0.28f
  );
  game::add_shake(world, 0.12f * float(session.tier));
  play_sfx(world, chant_tone(6 + session.tier * 2), 0.85f);
  if (session.segment_index == 1) {
    choose_branches(world, session);
    session.status = "BRANCHES REVEALED - 1/2 SELECT";
  } else if (session.segment_index == 2) {
    session.status = "TIER II - TYRANT PRECISION";
  } else {
    session.status = session.held_by_space
      ? "TIER III - RELEASE SPACE TO UNMAKE"
      : "TIER III - PRESS SPACE TO UNMAKE";
  }
}

void type_letter(hierro::World& world, ChantSession& session, char letter) {
  if (session.segment_index >= static_cast<int>(session.words.size())) {
    session.error_flash = 0.25f;
    play_sfx(world, Sfx::Error, 0.35f);
    return;
  }
  const auto& word = session.words[static_cast<std::size_t>(session.segment_index)];
  if (session.char_index >= word.size()) {
    return;
  }
  if (word[session.char_index] != letter) {
    session.error_flash = 0.32f;
    play_sfx(world, Sfx::Error, 0.4f);
    return;
  }
  ++session.char_index;
  ++session.typed_count;
  session.pulse = 1.f;
  play_sfx(world, chant_tone(session.typed_count + 1), 0.62f);
  if (session.char_index >= word.size()) {
    complete_segment(world, session);
  }
}

void process_chant(hierro::World& world) {
  auto* input = world.try_resource<hierro::Input>();
  auto* time = world.try_resource<hierro::Time>();
  auto* session = world.try_resource<ChantSession>();
  auto* wave = world.try_resource<WaveState>();
  if (!input || !time || !session) {
    return;
  }
  const float dt = std::max(time->delta_seconds, 0.f);
  session->pulse = std::max(0.f, session->pulse - dt * 4.f);
  session->error_flash = std::max(0.f, session->error_flash - dt * 3.2f);
  session->action_lock = std::max(0.f, session->action_lock - dt);

  const auto player_entity = game::find_player(world);
  auto* player = player_entity != entt::null ? world.registry().try_get<Player>(player_entity) : nullptr;

  if (!session->active) {
    bool slash = false;
    for (const uint32_t codepoint : input->text_inputs()) {
      if (codepoint == '/') {
        slash = true;
        break;
      }
    }
    const bool space_held_enter = player && !player->dead && input->pressed(hierro::Key::Space)
      && player->space_hold_time >= 0.16f && !player->space_chant_triggered;
    if (space_held_enter) {
      if (!wave || !wave->game_over) {
        player->space_chant_triggered = true;
        enter_chant(world, true);
      }
    } else if (input->just_pressed(hierro::Key::Tab) || slash) {
      if (!wave || !wave->game_over) {
        enter_chant(world, false);
      }
    }
    return;
  }

  if (wave && wave->game_over) {
    *session = ChantSession {};
    return;
  }

  // Primary hold-Space flow: releasing Space casts if tier >= 1, or cleanly exits
  // Arcane Sight without blowback if tier == 0 (pure Mana scouting / gathering!).
  if (session->held_by_space && !input->pressed(hierro::Key::Space)) {
    if (player) {
      player->space_hold_time = 0.f;
      player->space_was_down = false;
      player->space_chant_triggered = false;
    }
    if (session->tier >= 1) {
      game::cast_chant_spell(world);
    } else {
      session->active = false;
      session->held_by_space = false;
      session->status.clear();
    }
    return;
  }

  if (
    input->just_pressed(hierro::Key::Escape) || input->just_pressed(hierro::Key::Up)
    || input->just_pressed(hierro::Key::Down) || input->just_pressed(hierro::Key::Left)
    || input->just_pressed(hierro::Key::Right)
  ) {
    if (session->tier == 0) {
      session->active = false;
      session->held_by_space = false;
      session->action_lock = 0.14f;
      session->status.clear();
    } else {
      game::abort_chant(world, true);
    }
    return;
  }

  if (session->branches_visible) {
    if (input->just_pressed(hierro::Key::Num1)) {
      session->branch_active = 0;
      session->status = "BRANCH I SELECTED";
    } else if (input->just_pressed(hierro::Key::Num2)) {
      session->branch_active = 1;
      session->status = "BRANCH II SELECTED";
    }
  }

  // Toggle-mode (Tab / `/`) release via Space or Enter.
  if (
    !session->held_by_space
    && (input->just_pressed(hierro::Key::Space) || input->just_pressed(hierro::Key::Enter))
  ) {
    if (player && input->just_pressed(hierro::Key::Space)) {
      player->space_chant_triggered = true;
    }
    if (session->tier >= 1) {
      game::cast_chant_spell(world);
    } else {
      session->active = false;
      session->held_by_space = false;
      session->action_lock = 0.14f;
      session->status.clear();
    }
    return;
  }

  constexpr std::array<hierro::Key, 26> letter_keys = {
    hierro::Key::A, hierro::Key::B, hierro::Key::C, hierro::Key::D, hierro::Key::E,
    hierro::Key::F, hierro::Key::G, hierro::Key::H, hierro::Key::I, hierro::Key::J,
    hierro::Key::K, hierro::Key::L, hierro::Key::M, hierro::Key::N, hierro::Key::O,
    hierro::Key::P, hierro::Key::Q, hierro::Key::R, hierro::Key::S, hierro::Key::T,
    hierro::Key::U, hierro::Key::V, hierro::Key::W, hierro::Key::X, hierro::Key::Y,
    hierro::Key::Z,
  };
  for (std::size_t i = 0; i < letter_keys.size(); ++i) {
    if (input->just_pressed(letter_keys[i])) {
      type_letter(world, *session, char('a' + int(i)));
    }
  }
}

} // namespace

std::string_view ChantPlugin::name() const {
  return "phantasmaria_chant";
}

hierro::Status ChantPlugin::build(hierro::App& app) {
  app.world().ensure_resource<ChantSession>();
  app.add_system(hierro::Stage::Update, [](hierro::World& world) { process_chant(world); });
  return hierro::Ok();
}

} // namespace phantasmaria
