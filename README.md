# Phantasmaria

A zero-external-asset, keyboard-only 2.5D PBR floating-temple combat whitebox
built on [`hierro`](../hierro). Gameplay remains pure 2D on the XZ plane; only
the render sync layer lifts `(x, y)` to `(x, height, y)` and adds visual-only
height, spiral lift and foreground parallax.

## Build

```sh
cmake -B build
cmake --build build
./build/phantasmaria
```

The build defaults to `Release` so it runs without the Vulkan validation
layer. A sibling `../hierro` checkout is preferred; otherwise CMake fetches
`gh:levinion/hierro#main` through CPM. Hierro embeds its shaders/font and this
project embeds its custom additive mana-cloud Slang shader, so no `.spv`, font,
art or audio files need copying.

## Source layout

```text
src/phantasmaria/
  main.cpp
  core/        game_types.hpp, utils.hpp, game_util.{hpp,cpp}
  arena/       arena_plugin.{hpp,cpp}, procedural_textures.{hpp,cpp}
  mana/        mana_plugin.{hpp,cpp}, particle_plugin.{hpp,cpp},
               mana_cloud.{hpp,cpp}, mana_cloud.slang
  combat/      combat_plugin.{hpp,cpp}, chant_plugin.{hpp,cpp},
               tag_plugin.{hpp,cpp}, game_combat.cpp
  ui/          hud_plugin.{hpp,cpp}
  audio/       audio_synth.{hpp,cpp}
```

`target_include_directories(... PRIVATE src)` is the only include root.

## Controls

| Input | Action |
| --- | --- |
| `WASD` / arrows | Short flash teleport (spends captured mana, 0.15s i-frames) |
| `F G H J K L` | Prefix-match a glowing tag and warp-strike / safe-warp to it |
| `Space` | Sword arc (interrupts casts, spends weapon durability) |
| `Shift` | 0.25s parry window. Perfect-parries physical attacks; spells break guard |
| `1` / `2` / `3` | Switch Pyre / Volt / Verdant |
| `Tab` or `/` | Enter chant mode |
| letters | Type the current true-word. `1` / `2` picks a revealed branch |
| `Space` (chant) | Release the spell at the current tier |
| `Esc` / arrows (chant) | Abort and detonate the gathered mana |
| `R` | Reweave after death |
| `F1` | Toggle native `Hierro Debug`; Mana and Particle panels are first |

## Systems

- `ArenaPlugin`: 44 x 32 m wet-basalt playfield on a thick five-tier floating
  foundation, broken parapets, a near-side stair flight, midground arches and
  toppled drums, a far abyss of bobbing obsidian monoliths and dim fractal
  halos, plus low foreground fragments. The roughly 37-degree camera follows
  with a slight lag.
- `procedural_textures`: startup-generated 512 x 512 albedo (sRGB), normal
  (linear Unorm) and metallic-roughness (linear Unorm) maps. The height field
  combines large slab bricks, fbm grain and sparse puddles; roughness is
  0.58-0.78 dry and 0.08-0.18 in wet pockets.
- `ManaPlugin` / `ParticlePlugin`: 1,100-particle pool, spatial grid,
  Lennard-Jones repulsion, mana wells/producers, purity mix, `TaskPool`
  parallel force integration and debug panels. Particles use camera-facing
  additive billboards with a radial soft-light shader, per-particle Y drift and
  a chant-driven rising spiral.
- `ManaCloudPlugin`: custom bindless Slang pass ordered after TAA and before
  bloom/tonemap, with additive blending and depth writes disabled.
- `TagPlugin`: stable shortest prefix-unambiguous `fghjkl` labels projected in
  world space through `hierro::ui`.
- `ChantPlugin`: dynamic three-word chants, compressed Volt vocabulary,
  branch modifiers, rising PCM tones, tiered mana compression and miscasts.
- `CombatPlugin`: flash, sword, parry, warp strikes, spell clash, two enemy
  archetypes, waves, weapon shatter/reforge, death/restart.
- `HudPlugin`: native glass HUD, weapon durability, chant strip, projected tags,
  enemy health/cast bars, higher-contrast controls legend and game-over overlay.

All audio is synthesized into short mono PCM buffers at startup and played with
`hierro::AudioEngine::play_pcm`. The temple textures, monoliths, arches,
fractal plants, mana glows and rubble are generated at runtime; there are no
external art/audio assets.

Element cycle used by spell clashes: Fire > Verdant > Volt > Fire (1.35x
advantage); Void is neutral.

## Capture harness

```sh
./build/phantasmaria --headless --demo --demo-wave \
  --capture=/tmp/phantasmaria.ppm --frames=350
```

`--debug-ui` opens the debug overlay, `--demo-warp` adds a tag warp-strike,
`--demo-reset` exercises `R` restart, and the capture is written as a binary PPM
after the requested frame.
