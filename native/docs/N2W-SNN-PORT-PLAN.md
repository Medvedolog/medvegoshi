# N2W — Original MedveGoshi Companion SNN → native C

**Status: design/port mapping only. The original Companion brain has NOT
yet been ported, executed, or enabled in Native.**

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
