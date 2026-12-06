# Phantasmaria

A zero-external-asset, keyboard-only 2.5D PBR arena combat whitebox built on
[`hierro`](../hierro). Gameplay is pure 2D on the XZ plane; only the render
sync layer lifts `(x, y)` to `(x, height, y)`.

## Build

```sh
cmake -B build
cmake --build build
./build/phantasmaria
```

The build defaults to `Release` so it runs without the Vulkan validation
layer. A sibling `../hierro` checkout is preferred; otherwise CMake fetches
`gh:levinion/hierro#main` through CPM. Shaders and the UI font are embedded by
Hierro, so no `.spv`/font/art/audio files need copying.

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
| `F1` | Toggle native `Hierro Debug`; the Mana and Particle panels expose fluid tuning |

## Systems

- `ArenaPlugin`: 44 x 32 m basalt arena, moonlit directional shadows, ritual
  rings, low walls, tagged stone anchors, fractal mana plants, smooth 45 degree
  camera, and the only 2D -> 3D transform sync.
- `ManaPlugin` / `ParticlePlugin`: 1,100-particle pool, spatial grid,
  Lennard-Jones repulsion, mana wells/producers, purity mix, `TaskPool`
  parallel force integration, emissive bloom flow and debug panels.
- `TagPlugin`: stable shortest prefix-unambiguous `fghjkl` labels and world
  space projection through `hierro::ui`.
- `ChantPlugin`: dynamic three-word chants, compressed Volt vocabulary,
  branch modifiers, rising PCM tones, tiered mana compression and miscasts.
- `CombatPlugin`: flash, sword, parry, warp strikes, spell clash, two enemy
  archetypes, waves, weapon shatter/reforge, death/restart.
- `HudPlugin`: native glass HUD, weapon durability, chant strip, projected tags,
  enemy health/cast bars, and game-over overlay.

All audio is synthesized into short mono PCM buffers at startup and played with
`hierro::AudioEngine::play_pcm`.

## Capture harness

The executable has a small optional regression harness:

```sh
./build/phantasmaria --headless --demo --demo-wave \
  --capture=/tmp/phantasmaria.ppm --frames=350
```

`--debug-ui` opens the debug overlay, `--demo-warp` adds a tag warp-strike,
`--demo-reset` exercises `R` restart, and the capture is written as a binary PPM
after the requested frame.

Element cycle used by spell clashes: Fire > Verdant > Volt > Fire (1.35x
advantage); Void is neutral.
