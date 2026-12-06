# Phantasmaria

A zero-external-asset, keyboard-only 2.5D combat game rebuilt as a sharp
Noita-style 2D pixel world with an iridescent demon-lord-tower backdrop. The
gameplay plane is still pure 2D (`Position2D` / `Velocity2D`); the renderer no
longer uses `hierro::scene`, 3D meshes, PBR lights or a 3D camera.

## Build

```sh
cmake -B build
cmake --build build
./build/phantasmaria
```

The build configures `HIERRO_BUILD_SCENE=OFF` and links only
`hierro::core`, `hierro::window`, `hierro`, `hierro::scene2d`, `hierro::ui`,
`hierro::debug` and `hierro::audio`. Release is the default so the local loader
does not need the Vulkan validation layer. A sibling `../hierro` checkout is
preferred, otherwise CMake fetches `gh:levinion/hierro#main` through CPM.

## Source layout

```text
src/phantasmaria/
  main.cpp
  core/        game_types.hpp, utils.hpp, game_util.{hpp,cpp}
  arena/       arena_plugin.{hpp,cpp}, pixel_draw.hpp,
               pixel_art.{hpp,cpp}, pixel_canvas.{hpp,cpp},
               tower_bg.{hpp,cpp,slang}
  mana/        mana_plugin.{hpp,cpp}, particle_plugin.{hpp,cpp}
  combat/      combat_plugin.{hpp,cpp}, chant_plugin.{hpp,cpp},
               tag_plugin.{hpp,cpp}, game_combat.cpp
  ui/          hud_plugin.{hpp,cpp}
  audio/       audio_synth.{hpp,cpp}
```

All headers sit next to their implementations under `src/phantasmaria/`; there
is no top-level `include/`.

## Render pipeline

- `Sprite2dPlugin({ .hdr_target = true })` owns the bindless pixel canvas,
  anchors, additive glow followers and `Particle2dPlugin` bursts.
- `TowerBgPlugin` renders `TowerBgMaterial` into `scene2d.hdr` before the sprite
  pass, then `PostProcess2dPlugin` applies exposure, bloom and tone mapping.
  The early custom pass is deliberate: Material2dPlugin's stock HDR pass uses
  `eLoad` and cannot be ordered ahead of Sprite2d without a render-graph cycle.
- The arena is a 480 x 270 `TextureFilter::eNearest` CPU canvas covering an
  80 x 45 world-unit stage. A 16:9 camera follows the player with a slight lag;
  the tower shader receives the camera position for parallax and the current
  wave/pollution for the red-black corruption transition.
- The static canvas contains purple crystal brickwork, gold inlay, a checker
  floor and a central sigil. Every frame the dynamic canvas is rebuilt with
  actor shadows, recursively grown emerald/rose fractal plants, 64 x 64 radial
  mana light and pixel sparks, then uploaded with `update_texture`.
- The backdrop uses deep violet / indigo, rose, cyber-cyan and amber aurora
  bands, gothic side towers, star trails and giant rotating magic circles.

## Art and audio

Everything is generated at startup:

- 24 x 24 player / striker / caster sprites and 24 x 32 ivory-purple-gold chess
  anchor sprites, all nearest-filtered;
- 64 x 64 radial mana texture, spell orbs, fractal plants and crystals;
- short mono PCM SFX synthesized at runtime.

The only shader file compiled into the executable is
`arena/tower_bg.slang`; the engine embeds its own scene2d/UI shaders.

## Controls

| Input | Action |
| --- | --- |
| `WASD` / arrows | Flash teleport (spends captured mana, 0.15s i-frames) |
| `F G H J K L` | Prefix-match a glowing tag and warp-strike / safe-warp |
| `Space` | Sword arc |
| `Shift` | 0.25s parry window |
| `1` / `2` / `3` | Switch Pyre / Volt / Verdant |
| `Tab` or `/` | Enter chant mode |
| letters | Type the true word; `1` / `2` selects a branch |
| `Space` (chant) | Release the spell |
| `Esc` / arrows (chant) | Abort and detonate the gathered mana |
| `R` | Reweave after death |
| `F1` | Toggle Hierro Debug; Mana, Particle and Canvas 2D panels |

## Capture harness

```sh
./build/phantasmaria --headless --demo --demo-wave \
  --capture=/tmp/phantasmaria.ppm --frames=350
```

`--debug-ui` opens the debug overlay, `--demo-warp` adds a tag warp-strike,
`--demo-reset` exercises restart, and captures are written as binary PPM.
