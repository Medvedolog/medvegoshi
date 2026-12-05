# Native Pip: separation from Zoo (architecture and staged port)

Status: **architecture accepted; implementation incomplete**. Working branch: `feature/russian-game-ui`.
Reference: [NovikovVisuals/Pip-KeyPet](https://github.com/NovikovVisuals/Pip-KeyPet), upstream revision `b505d9393bd9b8c0b076c0ef7a4d46921db69071` (matching the vendored C-core tag).
Do not call the existing hybrid character a faithful native Pip.

## What upstream Pip actually is

The original Pip's main character is a large *pair of expressive, floating eyes* on a dark screen,
not a Zoo animal with a separately drawn torso, mouth and cheeks.
The original `ui/pip.c` defines the ~46 mood presets, look direction, blink, spring/sway,
head rotation, wake-up intro, weather/effects and their temporal transitions.
`ui/face.c` draws the two ellipsoid eyes, lids, pupils, hearts, blush and effects into RGB565.
The upstream LVGL layer handles canvas, invalidation and surrounding widgets.
The `face.c` alone does **not** implement the Pip animation/state machine.

Source files currently included in MedveGoshi:
- `zoo/upstream/pip/ui/{face.c,face.h,pet.c,pet.h,voice.c,voice.h,moods.h}`
- `ports/pip_native/{mod_pip_native.c,eyes_tile.c,eyes_tile.h}`
- `zoo/pip/{game.py,eyes.py,face.py}`

**Not yet ported:** the upstream `ui/pip.c` mood/animation/render driver,
its dynamic gaze/blink/springs/intro, and a direct scene-level display pipeline.
`zoo/pip/face.py` is a MedveGoshi adaptation with a body and mouth, **not upstream Pip**.
`ports/es3c28p_pip_entry.py` animates that Zoo body rather than the upstream wake-up sequence.

## Three different display geometries

| Target | Physical pixels | Existing game framebuffer | Display |
| --- | --- | --- | --- |
| ES3C28P | 240x320 | 240x284 + OSD margins | ILI9341 IPS SPI |
| Waveshare Touch AMOLED 1.8 V1 | 368x448 | 240x284 logical, scaled | SH8601 QSPI AMOLED |
| Original Pip-KeyPet target | 466x466 | upstream-specific full-screen canvas | round AMOLED |

Never present 466x466 as the ES3C28P or the AMOLED 1.8 V1 resolution.
The new renderer must receive the display's *actual* viewport and pixel format,
and calculate original eye placement with aspect-preserving transforms.
Performance and memory budgets depend on the target.

## Design contract

1. **Selection:** the same MedveGoshi menu selects either the native Pip backend
   or a Zoo animal. Preserve the existing `pip` slot ID and opt-in choice;
   do not create a second firmware or another character ID.
2. **State:** original `pet.c` owns needs, sleep, time and reactions for native Pip.
   `zoo/pip/game.py` remains the transactional storage adapter with a separate
   versioned native sidecar. Never apply the Capigoshi egg/age/death model to
   the native Pip state. A failed initialization must not overwrite native saves.
3. **Face and motion:** port the original `ui/pip.c` mood table and transition
   behavior, with the original `face.c` as the sole renderer of Pip's eyes.
   No Zoo/Python body, cheeks, mouth or generic `vida.py` movement in the
   native scene. Upstream graphical effects can be ported separately, but not
   silently replaced with generic Zoo effects.
4. **Scene:** target-specific native RGB565 drawing, correct byte order, bounds,
   clipping, and compositing. No full-size allocation per frame. Use a reusable
   framebuffer/tile, dirty-region union and a background-restore protocol.
   Do not assume `face_draw()` has preserved the old background.
5. **Audio:** keep original `voice.c` synthesis and share the platform audio
   interface with other animals; check PCM signed 16-bit mono little-endian,
   codec setup, sample rate, volume and I2S without blocking touch or render.
6. **Control:** share touch, menu, back-to-game/back-to-home, sensors, power and
   storage with MedveGoshi. Map Pip touches/shakes to original behavior, without
   silently duplicating the needs model.
7. **Isolation:** `zoo/registry.py`, other animals, their poses, sprites and
   save formats remain unchanged. The hybrid Zoo Pip can stay as an explicitly
   named *legacy fallback* until native parity and hardware testing complete.
8. **Availability:** when the native C module is absent or incompatible, report
   the unavailability; do not silently claim to run the original Pip.

## Implementation stages

- [x] Inventory original C face/pet/voice and existing adapters.
- [x] Fix the transitional `zoo/pip/eyes.py` 84x50 restriction: match the
      160x96 C tile ABI with overflow tests. **This does not complete native Pip.**
- [ ] Vendor or extract the *animation/mood* portions of original
      `ui/pip.c` at a pinned upstream revision, retaining copyright and license.
      Keep LVGL/device dependencies separate from portable motion math.
- [ ] Implement a pure-C `pip_face_state` (mood, blink, gaze, spring, wake-up,
      time tick) with deterministic host-clock input.
- [ ] Implement a scene-level native RGB565 renderer and stable dirty
      rectangles, with host golden-image/CRC and guard-buffer tests.
- [ ] Add a dedicated Pip backend selector in the game loop, leaving Zoo
      dispatch unchanged for all other characters. Start native Pip without
      the egg and without the custom Zoo-body intro.
- [ ] Connect C events to Pip-specific animations and the existing audio sink.
- [ ] Test persistence, switching, errors, memory and UI menu interactions
      in emulator/host tests; verify no extra per-frame allocations.
- [ ] Run separate physical smoke/soak tests on each explicitly supported
      display target. Do not mark the port complete on host tests alone.

## Acceptance checks

- Compare mood states, blink, gaze, blush, heart, sleep/wake, reactions
  and intro to upstream **visual behavior**; do not equate 'drawn in C'
  with upstream fidelity.
- Native Pip draws **no Zoo body or Python face**, while legacy Pip fallback
  remains identifiable and opt-in.
- Screen-coordinate mapping, framebuffer format and dirty rectangles are
  tested per target; no ghosts or invalid memory writes after repeated frames.
- Back to game/home works from the menu; the menu remains responsive while
  the native face animates.
- C synthesized sounds can be heard without distortion; touch/frame pacing
  are measured with audio enabled and disabled.
- Save/load and animal switching survive power cycles and interrupted writes.
- On devices without the C module the option reports the limitation and
  preserves stored state. Other Zoo characters are unaffected.

## Non-goals of the first changes

Removing the 84x50 tile cap is **not** a full native renderer, does not remove
the Python Zoo Pip body, does not make the animation match upstream, and is
not evidence of an acceptable frame rate or of physical hardware validation.
