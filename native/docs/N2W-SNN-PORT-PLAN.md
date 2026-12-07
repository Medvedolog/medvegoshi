# N2W — Original MedveGoshi Companion SNN → native C

**Status: numerical-kernel port and differential tests. All 10 original
inner loops now compile as portable C. The full SNN network, behavior
orchestration and learned-brain save are NOT yet integrated or enabled.**

The Python source of truth is `companion/`:

- `snn.py` / `nucleo.py` / `nucleo_viper.py` — integer LIF spiking
  neural network; input-to-hidden dense weights, hidden-to-hidden sparse
  CSR, excitatory hidden-to-output connections, output inhibition.
- `config.py` — 107 encoded inputs, 96 hidden units (80 excitatory and
  16 inhibitory), fixed 50ms tick, integer weights with fixed-point
  scaling and tunable thresholds.
- `encoder.py` — event, time, sensor and environmental input encoding.
- `learn.py` — spike-timing-dependent plasticity (STDP), reward-modulated
  eligibility traces (R-STDP), normalization, homeostasis and forgetting.
- `cerebro.py`, `drives.py`, `reward.py`, `relogio.py`,
  `actions.py` — per-second orchestration, intrinsic needs, reward
  attribution, learned time habits, decisions and behaviors.
- `placa.py` — per-pet `brain.bin` persistence, validated staging,
  separately retained `brain.bak` on publish; recovery does not erase
  a damaged current brain without checking backups.

## Implementation milestones

1. **Portable numerical C kernel, without LVGL or ESP-IDF.** Match
   `nucleo.py` for `soma_ih`, `oculta`, `soma_ho`, `saida`,
   `potenciar`, `deprimir`, `normalizar`, `recentes`,
   `elig_sobe` and `decair_col`. Preserve fixed-point shifts,
   overflow/clamping and signedness. Run deterministic recorded
   Python-versus-C traces for every kernel on Linux and ESP-IDF.
2. **Full SNN runtime and 50ms scheduler** with static sizes, heap
   budgets and memory allocation preferably in PSRAM, without
   blocking the single LVGL task. Use bounded queues between the
   renderer and neural worker.
3. **Encoder and drive/action parity**, preserving the original
   per-second logic and excluding unsupported sensors, mic and
   weather from physical behavior until their drivers are proven.
4. **Per-pet versioned learning state**, with CRC, alternate
   checkpoint and recovery. Archive and validate legacy `brain.bin`
   and `brain.bak` before any import; DO NOT share Pip/Ryska learning
   weights, auto-format LittleFS or overwrite an unreadable record.
   A separate import tool should validate dimensions, endianness and
   input schema before installing translated weights.
5. **UI integration / opt-in comparison**. Compare autonomous
   actions against the Python simulator on identical sensor/reward
   sequences, then enable in game only after full regression and
   physical performance testing.

## Integration boundaries

The new Native `pet_t` model currently owns food, energy, fun and
love, and Pip/Ryska have separate NVS snapshots. The Companion SNN
has **its own different state and learnable weight matrices**. These
are intentionally **not merged** into `pet_t` or the two MGP1 save
records. The neural checkpoint will have its own namespace/manifest
and independent validity gates.

Rough lower bound for input→hidden weights alone: 107×96×2 =
20,544 bytes (before other weights, CSR data, traces, action outputs
and backup records). Full resource budgets and I/O scheduling must be
measured on ES3C28P. Do not promise hardware FPS or fast flash writes
without measurements.

The goal is the **original local SNN**, not a cloud LLM, TensorFlow
dependency or a generic imitation of learning. No Wi-Fi is required
for the core neural calculations.


## N2X — First real portable C numerical kernel

This stage adds `native/components/snn_core/snn_kernel.c/.h` and makes
`snn_core` a declared dependency of the native ESP-IDF component.
The C source directly ports all ten **original** `companion/nucleo.py`
functions, in the same order and with the same numeric meaning:

`soma_ih`, `oculta`, `soma_ho`, `saida`, `potenciar`,
`deprimir`, `normalizar`, `recentes`, `elig_sobe` and
`decair_col`.

It uses exactly the integer type widths of the existing Python
`array('h'/'H'/'i'/'B')` buffers, fixed 107/96/80 dimensions
and 50ms tick constants. Negative signed shifts and negative floor
division are implemented **explicitly** (C truncating integer
division would otherwise silently differ from Python). No floating
point, heap allocation, LVGL calls, NVS writes, Python interpreter
or dependency on sensor hardware is involved. Callers remain
responsible for valid dimensions, indices and in-range weights.

`native/tools/test_snn_kernel_parity.py` compiles **the production
snn_kernel.c** as a host shared library via C11 GCC and executes
50 deterministic seeded vectors for each of five reference groups
against the **real** Python `companion.nucleo` routines. It compares
all outputs and mutating state arrays, including signed currents,
refractory times, active output masks, spike counts, STDP and
eligibility traces, normalization, and n-step decay (including n>20).
It also verifies the C constants against `companion/config.py` so
changing tuning parameters cannot silently leave the port stale.

Run locally from the repo root:

```bash
python3 native/tools/test_snn_kernel_parity.py
```

**Not integrated:** encoder of 107 sensations, CSR recurrent
connections, 96-neuron 50ms orchestration, reward/action policy,
fired-event history, R-STDP policy, habit scheduler, original
`brain.bin` import/export, and storage with verified rollback.
Until these are proven, no gameplay screen runs the SNN. This stage
does not modify the existing learned weights or pet saves.

## N2Y — Original network tick, recurrent CSR and output decisions

`native/components/snn_core/snn_runtime.c/.h` now ports the **exact
execution order** from `companion/snn.py::Rede.passo()` on top of
the ten existing `snn_kernel.c` functions. This includes:

- Recording current input spikes and updating their last tick.
- Feeding the 107×96 dense input matrix, plus previous-tick
  hidden→hidden **CSR** connections, including inhibitory negative
  weights scaled by `W_FRAC=4`.
- Hidden LIF integration/spiking, and excitatory (80 of 96)
  hidden→output current.
- Lateral output inhibition determined by **previous-tick output
  spikes**, masking unavailable output actions, LIF output spikes.
- Advance the exact 1024-entry pre-generated noise-table offset
  with one caller-supplied four-bit jitter (equivalent to Python
  `random.getrandbits(4)`), and preserve 50ms tick numbering.

The runtime uses caller-owned, statically sized typed buffers.
A separate initialiser/loaded brain must provide the network matrices,
CSR rows and columns, 1024-entry noise table and state. No dynamic
allocation, timer, Python interpreter or ESP-IDF dependency is needed
for each native C tick. Structural checks reject malformed input
indices and CSR topology **before touching the state**.

`native/tools/test_snn_runtime_parity.py` imports the **real**
`companion.snn.Rede`, supplies matching input spike streams, output
masks and random jitter, and compares 360 sequential 50ms ticks
against the **real** C runtime compiled as a Linux shared library.
Tests compare all persistent and scratch neuron arrays, hidden and
output spikes, tick counters, refractory values, prior-output marks,
and exact noise-ring positions. They also confirm invalid CSR/input
does not advance time or modify the network.

This is not yet a complete Companion brain. The encoder,
seed-compatible initialiser, reward eligibility learning loop,
clock/habits, action policies and persistent learned `brain.bin`
state are outstanding. Until these are ported/tested, the SNN
is compiled but **not scheduled or used by native Pip/Ryska**.

## N2Z — Original 107-channel sensory encoder in pure C

`native/components/snn_core/snn_encoder.h/.c` now ports the
genuine `companion/encoder.py::Codificador`, rather than designing a
new, incompatible input representation. The static 107-neuron layout
and all **20 original input groups** are preserved: time, weekday,
touch region/type/frequency, idle time, movement, orientation,
sound intensity/event, light, battery, other-pet proximity/state,
novelty, seven four-neuron drive groups, last-action hash,
response, weather and temperature.

Every call to `medve_snn_encoder_encode()` samples all continuous
inputs into the original integer tent/population curves, handles
circular time and discrete binary groups, and re-arms 3-tick event
bursts. `medve_snn_encoder_spikes()` then consumes exactly one
caller-supplied 8-bit draw for each nonzero activated input
*without* a pending burst, as in the original Python
`random.getrandbits(8)` code. Burst spikes take precedence over
probabilistic spikes and decrement on every 50ms tick. The C
engine leaves encoded state untouched if input event indices or
output-buffer capacity are invalid. No physical sensors, RNG
implementation, Python runtime, heap allocations or flash writes
are part of this module.

CI runs `native/tools/test_snn_encoder_parity.py`. That script
directly imports the production `companion.encoder.Codificador`
and `companion.clima.indice`, and calls the compiled, production
C implementation on the same input readings. It compares all
107 activations, burst counters, output spike indices and the
*exact number and order* of random draws over 80 sets of
readings × 7 successive SNN ticks, plus invalid-input
fail-closed tests. Weather aliases and absent readings are
covered.

**Still outstanding:** physical sensor adapters, original
`snn.Rede` seed-compatible weights/CSR initialisation,
recurrent SNN ↔ encoder scheduler, original reward and
STDP/R-STDP learning orchestrator, decision/action system,
and import/export of each animal's backed-up `brain.bin`.
This C encoder is compiled but not yet used to drive Pip/Ryska.

## N3A — Original Companion learning (STDP + R-STDP) in portable C

`native/components/snn_core/snn_learning.c/.h` ports the entire
learning policy in `companion/learn.py::Aprendizado`:

- Spike-timing-dependent input synapse potentiation/depression
  after the original 50ms C network tick.
- Original fixed-point 16-entry trace curve, recent-spike search,
  post-synaptic eligibility additions and reverse-timing depression.
- Decay of active action eligibility columns every 16 network ticks,
  including the source's >20-batch wipe.
- Action reward/penalty with R-STDP and the original per-output
  learned-weight floor, plus recorded recently active neurons
  for delayed reward and punishment.
- Every 100-tick network homeostasis: normalize 107×96 synapses and
  adjust hidden firing thresholds, then reset measured spike counts.
- Original 1%-per-day forgetting toward initial synaptic weights.
  The calling brain coordinator will decide real day boundaries.

C arithmetic preserves Python's signed floor division, even for
negative reward and negative eligibility traces. The learning
implementation uses the already independently verified
`snn_kernel.c` operations and takes caller-owned buffers for
eligibility, active columns, birth weights, target synapse totals
and per-action delayed marks. There is NO heap, Python runtime,
NVS, LittleFS or GUI dependency and NO writes to existing saves.

Host CI executes `native/tools/test_snn_learning_parity.py`:
it runs the ORIGINAL `companion.snn.Rede` and
`companion.learn.Aprendizado` side by side with their real C
runtime/learning implementations over two 220-tick sessions
(440 consecutive 50ms ticks). It verifies every input/output
weight, eligibility trace, active output column, adaptive
threshold, spike counter, delayed memory mark and decay timestamp
after each tick. The test delivers both positive and negative
rewards, delayed reinforcement, normalization and forgetting.
Malformed input/action indices are checked to leave the C state
unchanged.

**Not yet active in games:** Companion's full `Cerebro`
scheduler, action semantics/preconditions, battery and IMU
sensor acquisition, seeded first-time neural weight/CSR
initialization compatible with `random.seed`, and the separately
versioned backup-safe import/export of existing `brain.bin`.
No learned state is stored in either Pip's or Ryska's MGP1
NVS pet snapshot. The SNN remains compiled but **disabled for
autonomous behavior until these remaining gates pass**.

## N3B — Original CAPB brain format, per-pet recovery and safe I/O gate

**Implementation:** `native/components/snn_core/brain_codec.c/.h`
ports the exact `companion/placa.py` version-1 `brain.bin`
wire format: 24-byte little-endian `CAPB` header
(`<4sHIIIIBB`), eight exact-length array blocks,
length prefixes and final zlib-compatible CRC32. For the current
107→96→100-action SNN, the complete file is exactly **52,402 bytes**.

The eight source blocks are: learned input weights (20,544 B),
hidden→output weights (16,000 B), hidden thresholds (384 B),
72×100 clock-habit weights (14,400 B), seven drives (14 B),
100 recent-action counters (200 B), and today/yesterday
action counts (400 B each). The portable codec validates **both**
CRC32 and every block dimension, version and boolean flag
before returning a view. It decodes the original little-endian
signed data without host-endianness assumptions, and can re-encode
an original Python snapshot **byte-for-byte identically**.

`native/components/snn_core/brain_store.c/.h` contains an
explicitly invoked POSIX/VFS backend (no mount/format):
`<root>/pip/{brain.bin,brain.bak}` and
`<root>/ryska/{brain.bin,brain.bak}`.
A save stages `brain.tmp`, flushes and fsyncs, reloads and
validates it, stages a **previously CRC-valid** main as
`brain.bak.tmp`, then atomically renames backup followed by
main. The loader prefers a fully valid main and falls back
read-only to a fully valid backup. Neither temporary file
is considered authoritative. Invalid or unreadable existing
records block new writes; an orphaned valid backup also blocks
replacement until explicitly recovered. All I/O uses caller-
owned 52,402-byte PSRAM-capable scratch buffers, **not** task stack.

`native/main/snn_brain_adapter.c/.h` gates every operation on
an already-mounted fresh-layout LittleFS with exact partition
verification; creating dedicated per-pet directories or
saving also requires explicit caller authorization. The
fixed root is `/data/brains`. The current game screens and
firmware startup do NOT call these APIs. No auto import from
an old MicroPython FAT filesystem, no formatting, no Flash
erase, no implicit replacement of learned state.

Host CI compiles the **actual** C codec, file store, and native
guard using a fake storage gate. It calls
`companion/placa.py::gravar(Cerebro)` to generate authentic
`brain.bin` snapshots; checks decoding and re-encoding
byte-for-byte, verifies CRC and all eight lengths, and uses
the original `placa.carregar` to re-open C-saved files.
It simulates Pip/Ryska namespace isolation, torn temp files,
corrupted main, backup recovery, orphaned backup, and
legacy-layout/manual-authorization refusals.

**Still outstanding:** SNN's complete Cerebro coordinator,
per-pet deterministic/randomized initialisation, runtime
allocation and action selection, actual calling of this
adapter from a verified game build, and the hardware power-cut
matrix on real ESP32-S3. This code offers a verified COMPATIBLE
PERSISTENCE INTERFACE, not an installed/activated neural brain.

## N3C — Original 100-action policy and preconditions in native C

`native/components/snn_core/snn_actions.c/.h` implements the pure,
allocation-free decision policy in `companion/actions.py::Acoes`.

**Source of truth**: `native/tools/gen_snn_actions_catalog.py`
imports the exact source Python `CATALOGO` and compiled `PRECOND`
on the **build host**, producing a gitignored
`snn_actions_catalog.inc`. The ESP-IDF component's CMake
configuration automatically regenerates it when the source
catalogue changes; no MicroPython interpreter or text parser is
present on the ESP32-S3. Exactly 100 action indices, all
categories, names, energy costs, durations, cooldowns and sound
flags are preserved in immutable tables.

The C policy evaluates the original conditions as **OR of ANDs**
(`|` and `,`) with source-compatible absent-key=0,
strict `<`/`>` semantics, 40% battery-equivalent energy gate
(`energy*10 < 400` for cost>=3), and mandatory quiet action.
It preserves per-action cooldown timestamps, indefinite sleeping
locks (`duration=-1`), time-bounded locks, explicit unlock and
spike-count selection with potential as tie-breaker; fewer than
four spikes selects the quiet action.

The differential host regression
`native/tools/test_snn_actions_parity.py` imports the genuine
`companion.actions` and compiles **production** `snn_actions.c`.
It checks every catalogue record and condition field, 800
randomized source contexts (80,000 individual DNF decisions),
800 availability masks, 800 winner selections and 200
successive execute/lock/cooldown transitions; malformed
action IDs are fail-closed. No source Python files are edited.

**Still not an active autonomous game.** Native has not yet
ported `Cerebro.segundo` coordination, real board sensor
adapters, all per-action animated/audio executions, reward
event scheduling or explicit user-approved activation.
The computed action indices are not yet displayed by or
scheduled into Pip/Ryska. Existing learned brain saves
remain unchanged.


## N3D — Original time-habit learning and reward attribution in native C

The original source modules companion/relogio.py and companion/reward.py
are now ported into portable C11 components snn_clock.c/.h and
snn_reward.c/.h, with no heap allocation, RTC, filesystem or LVGL.

**Time habits:** 72 cells of 20 minutes per action, 100 original actions.
The original two-neighbour linear interpolation, separate negative
and positive reward multipliers (8 and 24), 1500 absolute weight
limit, action-start-minute credit (including later penalties), and
one-percent daily forgetting all match the Python implementation.
Signed floor division is explicit to avoid the C/Python difference
for negative rewards and negative time offsets.

**Rewards:** original habituation counters, sound costs and quiet
hours; owner events with drive-modulated positive reinforcement;
pending touch and sound replies, ignored requests, expired requests
and corresponding delayed penalties. Event outputs retain original
action attribution; up to two independently attributed rewards
per event or expiration tick. Only original source action metadata
from the generated 100-action catalogue is used.

Host verification in native/tools/test_snn_clock_reward_parity.py
compiles production C and compares it to the original Python
Relogio and Recompensa across deterministic time/event histories.
It checks all 7200 clock weights, current outputs, reward credits,
habituation, pending deadlines and positive/negative reinforcement.
The test checks original calibration constants against config.py and
rejects invalid action/event IDs without changing state.

**Important:** these are standalone kernel submodules, not the
complete per-second Cerebro coordinator. They are compiled into
ESP-IDF but are not scheduled into Pip/Ryska until brain activation,
drive dynamics, actual sensors and action animations are implemented
and tested. No pet or brain save is modified by this stage.


## N3E — Original Cerebro one-second control loop in pure native C

New components:
- snn_drives.c/.h: all 7 original x10 integer needs, one-minute
  decay/update, mood weather target, 60% affection memory and 50%
  mature affection floor, energy effects of sleeping, owner-event
  modulation and real encoder values. C never uses floating point.
- snn_cerebro.c/.h: complete in-memory one-second orchestration
  using the previously ported encoder, 100-action catalogue,
  96-neuron SNN, 20×50ms neural ticks, STDP/R-STDP learning,
  72-cell time clock, and reward/habituation windows.

The C coordinator follows companion/cerebro.py state ordering:
1. Age, minute, hourly/600-second/24-hour maintenance and weather
   update; every-second expired sound/touch credits.
2. Forced wake and sleep based on the original energy thresholds,
   strong-event interrupts and indefinite/temporary action locks;
   locked actions advance neural time WITHOUT running 20 ticks.
3. Build the original full 34-field action eligibility context.
4. Choose original child/adult noise, zero direct currents, add
   time-habit current, hunger/stress overrides and loneliness.
5. Encode the original 107 inputs once, then run twenty 50ms
   random-driven encoder/SNN/STDP steps and every 100th-tick
   homeostatic adjustment.
6. Select a 100-action winner and apply original action execution,
   request mark, intrinsic sound cost, credit timing and counts.
7. For events: score owner response with PRE-EVENT needs, apply
   reward to SNN eligibility, delayed marks and time-habit
   learning, then update mood/affection and physical needs.

All neural buffers must be owned and initialized externally:
the new coordinator does NOT allocate or initialize the random
SNN weights, allocate a FreeRTOS task, bind physical sensors,
generate wall-clock timestamps or write any brain/pet records.
It takes caller-provided 8/4-bit random samples and a bounded
noise initializer for testable stochastic reproducibility.
The 100-action 72-cell learned clock is the same memory
layout as the original CAPB brain.bin.

Regression:
- native/tools/test_snn_drives_parity.py: 1,000 minutes, with
  both real Python and production C needs; drives, climate,
  signed rounding, interaction, sleep and neural normalization.
- native/tools/test_snn_cerebro_parity.py: true original Python
  Cerebro.segundo() + evento() versus the complete production
  C coordinator, pre-initialized with the same original Python
  neural weights and CSR topology. Both receive identical
  sensory data, events and recorded 8/4-bit/noise random draws.
  Test compares every second's action, seven needs, all input
  and output weights, clock habits, spike and decay times,
  encoder state, pending reward deadlines, learned action times
  and selection/cooldown history.

Important limits: source Cerebro assumes imu=mic=1
in candidate context, regardless of board reality. That source
assumption is reproduced only for parity and must be replaced
with actual capability detection for physical operation.
The trusted RTC, real weather/audio/touch adapters, generated
first-run neural random initialization, safe brain startup load
and neural-to-original-animation mapping have NOT been enabled.
The native game remains under its existing tested C pet model.
No new board Flash I/O occurs in this milestone.


## N3F1 — PSRAM ownership and authentic seeded birth state

Native Cerebro now has a real, bounded, single-allocation neural owner:

- `native/components/snn_core/snn_birth.c/.h`: parses **MBI1**,
  a new CRC32-checked, fixed-layout (107 inputs / 96 hidden /
  80 excitatory / 100 outputs) *birth blueprint*. This blueprint
  stores the real original seed-derived **unlearned weights,
  hidden-to-hidden CSR edges and 1024-entry noise table**.
  It is NOT a saved brain, and cannot replace `brain.bin`.
- `native/tools/gen_snn_birth.py --seed 123 --output birth-123.mbi`
  imports the real `companion/snn.py::Rede(100, 123)` on the BUILD
  HOST and produces exactly matching little-endian arrays and CRC.
  It refuses seed=0, oversized dimensions and overwriting a file.
  A second invocation with `--check` verifies reproducibility.
  No Python interpreter or source Python PRNG is used on ESP32.
- `native/components/snn_core/snn_owner.c/.h`: allocates the
  controller, 7 drives, 107-input encoder, recurrent network,
  weights, birth weights, learned traces, current 100-action
  policy state and 72×100 clock habits in **one aligned block**.
  It rejects malformed CSR topology before allocating and
  never allocates more than 1 MiB. All allocations/frees use
  caller-injected functions, with no second heap allocation.
- `native/main/snn_psram.c/.h`: the actual ESP32-S3 allocator
  requires `MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT`. No silent
  internal-RAM fallback; a PSRAM capacity check fails closed.
  It does NOT run on boot or auto-allocate a background task.
- `medve_snn_owner_restore()` overlays an AUTHENTIC CRC-valid
  `brain.bin` onto the source-correct birth network, checking
  that the seeds match and refusing restoring a running neural
  instance. It restores exactly the eight fields, age, decision
  count and sleep flags that Python `placa._ler` restores;
  network `Rede.t` is correctly reset to zero like Python.
- `medve_snn_owner_snapshot()` creates the **original CAPB v1**
  learned-brain record byte-for-byte, in the caller's supplied
  buffer, without any implicit filesystem writes. The existing
  gated `brain_store` remains the only approved persistence
  layer, and requires a manually verified fresh LittleFS profile.

### Host acceptance

`native/tools/test_snn_owner_birth.py` generates two exact birth
blueprints from original Python seeds (1 and 1337), creates
genuine fresh and learned `brain.bin` snapshots using
`companion/placa.py::gravar`, compiles ALL actual C neural
modules and asserts:
- both fresh and restored learned C snapshots are **byte-for-byte
  identical** to the real Python CAPB records (52,402 bytes);
- independent pet instances have independent weights and clock;
- wrong-seed, truncated, corrupted CRC and valid-CRC/invalid-CSR
  blueprints are rejected without modifying an initialized brain;
- a forced allocation failure does not leak memory;
- the exact production ESP-IDF PSRAM wrapper requests
  `SPIRAM|8BIT` and rejects insufficient/absent memory.

This stage **does not** create a birth file on the MCU or select
a user's seed automatically. Dynamic arbitrary-seed reproduction
on ESP32 needs either a verified matching original PRNG or
an explicitly supplied MBI1 file generated by the source host
tool. There is NO automatic brain import, no Flash erase,
no default SNN activation, no I/O task and no animation mapping.
Hardware Q/A and a protected one-second neural worker remain.


### N3F1.1 — Explicit birth provenance gate and live MicroPython exporter

A `brain.bin` contains a seed and CRC but **no fingerprint of
its hidden-to-hidden CSR topology**. CPython and MicroPython can
generate DIFFERENT random networks from the same seed. Therefore
the seed + valid CAPB checksum alone can NOT establish migration
compatibility. `medve_snn_owner_restore()` now requires an
additional explicit `same_birth_topology_verified=true` argument.
Its default/unauthorized use must pass FALSE and fails without
touching weights. The test verifies both cases.

For an existing, actually trained MicroPython pet, the reliable
provenance path is the new optional `companion/export_birth.py`
function `export_live(cer, output_path)` run on the **original
MicroPython runtime** with the correct already-loaded `Cerebro`.
It copies the exact original untrained weights `w_ih0/w_ho0`,
fixed recurrent CSR and current noise table, WITHOUT modifying
the in-memory training, `brain.bin` or `brain.bak`. It
writes a new MBI1 file using a CRC-verified `.tmp` and refuses
all existing destinations/staging files. It is not executed by
the firmware without a user's explicit invocation.

Example in the ORIGINAL MicroPython environment, only after
making an independent full firmware/filesystem backup:

```python
from companion.export_birth import export_live
export_live(ponte.cer, '/birth-from-live-pet.mbi')
```

Here `ponte` represents the user's actual original
`companion.placa.Ponte` instance and is NOT automatically
created by the helper. The exporter works on a LIVE object,
so there is no attempt to replay a CPython-generated seed on
a different MicroPython RNG. The table's noise can reflect
the live adult noise amplitude, which is not the same as
fresh Python Rede(seed) reset noise. It is therefore a
migration provenance file, NOT necessarily a bit-for-bit
reproduction of the pet's first life tick.

Host CI verifies the live exporter matches `gen_snn_birth.py`
for untouched newborn networks, that learned weights do NOT
alter its immutable birth metadata, and that existing files
or partial `.tmp` files are never overwritten.

WARNING: do not activate or flash the new Native SNN just from
a matching numeric seed. Verify the actual MicroPython
runtime origin and test behavior with a copy of the saved
`brain.bin` first. The current native firmware has no
automatic activation or user-confirmation UI for this operation.

## N3F2 — Isolated FreeRTOS neural shadow task and real touch input

This is a **manual laboratory diagnostic**, not autonomous pet control.

- Compile with `CONFIG_MEDVE_NATIVE_SNN_LAB=y` (default: **off**).
  GitHub Actions compiles the optional mode for verification but does
  **not** archive it as a normal firmware or factory-flasher image.
- `native/tools/gen_snn_lab_birth.py` generates an MBI1 seed=1
  newborn profile from the actual original `companion/snn.py`
  during the optional CMake configuration, included as an
  immutable binary constant. No user brain is loaded or replaced.
- `native/main/snn_lab.c`: after a **manual Start** on the
  Diagnostics page, creates a single PSRAM-owned Cerebro and a
  low-priority 8192-byte-stack FreeRTOS worker. A bounded 12-slot
  input queue carries complete sensory snapshots and events.
  A one-slot latest-result queue delivers action indices and
  execution time to the LVGL thread. No worker operation calls
  LVGL, FT6336, ES8311, SPI, NVS or the filesystem. Input-queue
  overflow, a model error or a >750ms compute tick causes the
  lab to stop processing rather than silently lose events.
  Pausing retains the PSRAM allocation until reboot.
- `native/components/snn_core/snn_lab_sensor.c` accepts contacts
  from the existing FT6336 LVGL reader, tracks contact region,
  short/long release, a 60-second touch window and idle seconds.
  Pip/Ryska's existing tap, stroke, feed and play callbacks
  *also* submit real user events. This merely observes existing
  game interactions; it does not change pet state or persistence.
  It never creates a second I2C bus reader.
- `native/components/snn_core/snn_expression.c` maps each
  of the original 100 neural action IDs to its exact
  `companion/expressao.py` movement, Russian speech and source
  sound identifier. The source-to-C catalogue is regenerated
  automatically at build configuration. In N3F2, expressions
  appear **only** on the Diagnostics screen as text. Sounds
  and character animations are **not executed**.
- A 1-second sample is generated by the LVGL owner **before**
  `lv_timer_handler`, to preserve the order of queued user
  events and second ticks. Random draws use ESP-IDF's
  hardware-based `esp_random()`, with rejection sampling
  for uniform noise.

**Sensor honesty / hard blocker:** the current ES3C28P firmware
has verified FT6336 contacts, but no integrated RTC,
microphone, IMU, power-monitor driver, weather or local-time
configuration. Therefore the LAB labels its simulated
`uptime-minute` clock and neutral battery=100/sound=0,
orientation=0, weekday/night=false explicitly. They are
NOT valid real sensor measurements. The original source
`Cerebro.contexto` also hardcodes `imu=mic=1`; this remains
an original-source parity limitation. The LAB is unsuitable
for real-world habit training or production autonomy.

**Tests:** `test_snn_expression_parity.py` compares all 100
source animation/speech/sound tuples against the compiled C
catalogue; `test_snn_lab_sensor.py` checks the real touch
adapter, gesture boundaries, rolling contacts, uptime-clock
rollover and unknown-sensor sentinels. ESP-IDF CI compiles
both default disabled firmware and the optional LAB mode,
without including LAB in its archived normal or fresh images.

**Next exit criteria:** real sensor capability reporting
(including trusted local time and battery), task latency/heap
measurements on ES3C28P, rate-limited animation/sound routing
on LVGL and the existing audio queue, plus an opt-in safe
migration UI that separately validates actual MicroPython
birth topology and `brain.bin`. Neither learned state nor
hardware behavior is activated in production by this step.


## N3F3 — Hardware instrumentation and explicit manual expression routing

The previous N3F2 full ESP-IDF CI compilation succeeded for both
the default firmware and the **optional** FreeRTOS SNN shadow LAB;
no physical ES3C28P measurements are claimed yet.

**Measurements, available after physical device test:**

- `native/components/snn_core/snn_perf.c/.h` keeps a bounded,
  allocation-free 32-second rolling window of worker wall-time,
  mean, P95, maximum and 750ms-budget violations.
- The worker publishes current largest PSRAM block, free PSRAM,
  internal free memory, its original complete-owner allocation
  size and FreeRTOS task stack high-water mark with each result.
  The Diagnostics page shows these values while the shadow runs.
  Measured calculation time / 1 second is only a single-worker
  **duty proxy**, not actual global CPU utilization. LVGL frame
  rate and simultaneous I/O require a physical hardware run.

**Original expression routing:**

- New portable `snn_action_route.c/.h` combines the generated
  original 100-action expression catalogue with a documented
  *best-effort* mapping onto the ALREADY PORTED Pip eye-moods
  (46 upstream moods) and Ryska 12 source-art frames.
  Original `Vida` animation sequences are NOT in this adapter.
- The Diagnostics LAB panel includes a manual `Показать на Пипе`
  and `Показать на Рыське` button. Each button only accepts a
  fresh, successful shadow neural decision, requires a live LAB,
  rejects action replay and has a 1.5-second cooldown. The source
  Russian phrase appears on the pet for 1.8 seconds and then
  the normal native game resumes. Physical pet interaction
  preempts the preview. Neither preview calls `pet_event`,
  modifies the pet statistics, or marks NVS dirty.
- Only if the separate experimental
  `CONFIG_MEDVE_NATIVE_PIP_AUDIO=y` was compiled, the panel
  shows an additional explicitly pressed
  `Пип со звуком (разово)` button. It submits ONE mapped,
  permitted synthesized Pip sound into the EXISTING Pip
  ES8311/audio queue, not from the neural FreeRTOS worker.
  Original source sounds without matching upstream Pip voice
  (e.g. `moeda`) are deliberately silent. NO automatic playback,
  no unattended speaker activation, no Ryska audio mapping.
- The voice/audio producer is the LVGL owner thread only; the
  SNN worker continues to own exclusively its private Cerebro,
  and cannot modify any page or perform peripheral I/O.
- LAB-only generated clean seed=1 MBI1 still never imports or
  persists trained brains. The default firmware has no active
  neural worker and no manual LAB controls.

Regression `native/tools/test_snn_action_route.py` compiles the
PRODUCTION C router, generated expression map and performance
calculator; it checks all 100 actions, manual consent,
freshness, no replay, cooldown, source phrase/movement/sound
identity, unsupported voice silence, mean/P95/worst window and
missed-budget counts. CI compiles both LAB+audio and LAB-only
configurations (neither archived).

**Still outstanding:** physical FT6336 and ES8311 validation,
verified battery/RTC/sensor acquisition, measurement of actual
CPU and LVGL frame timing under workload, source-authentic
`Vida` motion/audio sequences, and gated migration/activation
of a real pet's original trained `brain.bin`. None are
enabled automatically by N3F3.
