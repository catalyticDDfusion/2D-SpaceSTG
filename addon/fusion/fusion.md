# CLAUDE.md — Fusion Reactor Simulator (聚变堆模拟)

## Project Overview

A C++17 0D (zero-dimensional) fusion plasma reactor simulator with nozzle propulsion analysis. Models a D-fueled magnetic confinement fusion reactor with time-resolved particle balance, energy balance, dual-loop PI control, setpoint filtering, and multi-mode operation (startup/steady/depress). Uses Bosch-Hale (1992) reactivity parameterizations. Includes a separate nozzle model for fusion propulsion exhaust analysis (continuum-to-free-molecular bridging).

**Target domain:** Game engines, interactive simulations, real-time visualizations that need physically-grounded fusion reactor behavior without full MHD/gyrokinetic fidelity.

## Build & Run

```bash
# Build
mkdir -p build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
cmake --build .

# Run (interactive CLI)
./fusion
```

**Requirements:** CMake ≥ 3.10, C++17 compiler (MSVC / GCC / Clang).

The executable is a single binary — no external dependencies beyond the standard library and OS (Windows: console UTF-8 via `windows.h`).

## Architecture

```
main.cpp         — CLI entry point, 4 operation modes, I/O formatting
fusion.hpp       — Public API: Reacter class, physics constants, reaction rate functions
fusion.cpp       — Core implementation: Bosch-Hale rates, particle/energy ODEs, PI control
nozzle.hpp       — FusionNozzle class: exhaust analysis, water injection, Knudsen bridging
nozzle.cpp       — Nozzle implementation: energy cascade, continuum/frozen limits, thrust
```

### Source file roles

| File | Responsibility | When to touch |
|---|---|---|
| `fusion.hpp` | Public interface, physics constants, class declaration | Adding new species, reactions, or API methods |
| `fusion.cpp` | Physics engine, particle balance, energy balance, PI controller | Changing reaction rates, escape model, control laws |
| `nozzle.hpp` | Nozzle class declaration, water ionization constants | Adding nozzle diagnostics or new propellant species |
| `nozzle.cpp` | Nozzle energy cascade, continuum/frozen velocity, thrust/ISP | Changing nozzle physics or bridging function |
| `main.cpp` | CLI modes, I/O formatting, output file generation | Adding new simulation modes or output formats |
| `CMakeLists.txt` | Build configuration, C++17 standard | Adding source files or build options |

## Physics Model

### Reactions (Bosch-Hale 1992)

| Reaction | Branch | Energy (MeV) | Products |
|---|---|---|---|
| D + D → T + p | DD1 | 4.03 | T, p |
| D + D → ³He + n | DD2 | 3.27 | ³He, n |
| D + T → ⁴He + n | DT | 17.6 | ⁴He, n |
| D + ³He → ⁴He + p | DHe3 | 18.3 | ⁴He, p |

### Time-step loop (`reacterForward(dt)`)

1. **Escape** — particle loss via differential pumping, weighted by velocity distribution (`~1/√m`). DEPRESS mode caches `a_esc_ref` to avoid `a×b=0` lock.
2. **Fusion** — reaction rates, particle creation/destruction, power deposition. **Injection fuel (cold D) added here** — dilution only, no energy cost.
3. **Temperature update** — from net energy balance: `E_new = E_old + (P_fus − P_esc)·dt`
4. **Pressure update** — ideal gas law with all species: `P = Σn · k_B · T`
5. **Setpoint filter** — smooth `goal` → `target` with time constants τ_T, τ_P (all non-SHUTDOWN modes)
6. **PI control** (STEADY mode only) — dual-loop: T→f_inj, P→f_esc, with first-order smoothing (τ=1ms / 2ms)
7. **Auto mode switch** — STARTUP → STEADY when `T_keV ≥ target_T × 0.90`

### Control system (STEADY mode)

- **Temperature loop:** `f_inj = 1.0 − (Kp·err_T + Ki·∫err_T) / target_T`
  - T too low → reduce injection → less cold fuel → T rises
  - Kp=1.5, Ki=3.0, smoothing τ=1ms
- **Pressure loop:** `f_esc = 1.0 − (Kp·err_P + Ki·∫err_P) / target_P`
  - P too low → reduce escape → P rises
  - Kp=1.5, Ki=3.0, smoothing τ=2ms
- **Anti-windup:** Conditional integration — if `f_inj_tgt` or `f_esc_tgt` hits [1e-6, 1e6] bounds, integrator is rolled back
- **Setpoint filter:** `target += (goal − target) × dt / τ` — smooths abrupt goal changes (default τ_T=1.0s, τ_P=1.5s)

### Key assumptions & limitations

- **0D model** — no spatial profiles; uniform temperature and density
- **Pure D fuel** — no initial T, ³He; no tritium breeding
- **Volume fixed at construction** (default 1.0 m³)
- **Ideal gas** — `P = Σn · k_B · T`
- **No radiation losses** (bremsstrahlung, cyclotron, impurities)
- **No alpha heating** — fusion products deposit energy instantaneously
- **No wall interaction** — no sputtering, recycling, or wall thermal mass
- **No neutral transport** — plasma is fully ionized

## Reactor Modes

| Mode | Enum | a | b | Behavior |
|---|---|---|---|---|
| SHUTDOWN (0) | `ReactorMode::SHUTDOWN` | 0 | 0 | No injection, no escape — dead reactor |
| STARTUP (1) | `ReactorMode::STARTUP` | 0 | 0 | Closed box, self-heating ramp via fusion only |
| STEADY (2) | `ReactorMode::STEADY` | a0·f_inj | f_esc | PI control active — modulates injection & escape to hold T/P targets |
| DEPRESS (3) | `ReactorMode::DEPRESS` | 0 | k·a0 | Emergency depressurization — injection off, escape wide open. Uses cached `a_esc_ref` to drive particle loss |

**Auto-transition:** STARTUP → STEADY triggers automatically in `reacterForward()` when `T_keV ≥ target_T × 0.90`. No manual trigger needed.

## Public API Quick Reference

```cpp
Reacter r(1.0);                              // Construct with volume (m³)

// Initialization
r.reacterInit(T_keV, P_Pa, a_kg_per_m3_s);   // Set initial state (pure D plasma)
r.reacterTarget(T_keV, P_Pa);                // Set PI control targets
r.reacterSetGoal(T_keV, P_Pa);               // Set player goal (smoothed via setpoint filter)
r.reacterCtrlTrigger(mode);                  // 0=SHUTDOWN, 1=STARTUP, 2=STEADY, 3=DEPRESS

// Nozzle configuration
r.reacterSetNozzle(expansion_ratio, water_kg_s);

// Mode shortcuts
r.reacterShutdown();                         // Trigger SHUTDOWN
// 模式切换直接用 reacterSetGoal + reacterCtrlTrigger, 不再封装为 EnterCombat/EnterStandby

// Simulation
r.reacterForward(dt_seconds);                // Advance one timestep

// Queries
r.reacterGetTemp();                          // T (keV)
r.reacterGetPressure();                      // P (Pa)
r.reacterGetPfus();                          // Fusion power (W)
r.reacterGetEfficiency();                    // P_fus / (mass_flow_inj × DD_max_J_per_kg)
r.reacterGetMassFlowInj();                   // Injection mass flow (kg/s)
r.reacterGetMassFlowEsc();                   // Escape mass flow (kg/s)
r.reacterGetTotalDensity();                  // Σn (m⁻³)
r.reacterGetGoalT();                         // Goal T (keV)
r.reacterGetGoalP();                         // Goal P (Pa)
r.reacterIsAtTarget(dead_zone);              // T & P within dead_zone fraction of targets

// Diagnostics (public members)
r.nD, r.nT, r.nHe3, r.nHe4, r.np, r.nn, r.ne;  // Species densities (m⁻³)
r.P_DD1, r.P_DD2, r.P_DT, r.P_DHe3;            // Per-reaction power (W)
r.a, r.b, r.a0;                                  // Injection rate, escape ratio, base injection
r.mode;                                          // Current ReactorMode enum
r.goal_T, r.goal_P;                              // Player-set goals
r.target_T, r.target_P;                          // Filtered setpoints (PI tracks these)
r.mass_flow_inj, r.mass_flow_esc;                // Mass flow rates (kg/s)
r.expansion_ratio, r.water_injection;            // Nozzle parameters
```

## Nozzle Model (FusionNozzle)

The `FusionNozzle` class takes a reactor snapshot (escape mass flow + thermal power) and computes exhaust properties for fusion propulsion. It models:

### Energy cascade
1. **Water complete ionization** — H₂O → 2H⁺ + O⁸⁺ + 10e⁻ (~1.1×10¹⁰ J/kg). Liquid heating & vaporization neglected (<0.02%).
2. **Available power** — `P_avail = η × (P_plasma − P_water_total)`
3. **Mixture stagnation temperature** — from enthalpy balance of plasma + water, with full particle count (13 particles/H₂O + plasma electrons from quasineutrality)

### Velocity model (Knudsen bridging)
- **Continuum limit** `v_cont` — all stagnation enthalpy → kinetic energy (is entropic expansion)
- **Frozen limit** `v_frozen` — throat freezes at sonic condition (T* = 0.75·T_mix for γ=5/3)
- **Bridging function** — `v_ex = v_frozen + (v_cont − v_frozen) / (1 + Kn/Kn_crit)`
  - Kn < 0.01 → continuum (full expansion)
  - Kn > 10 → free-molecular (frozen at throat)
  - 0.01–10 → transition regime

### Key outputs
- Exhaust velocity (km/s), Specific impulse (s), Thrust (N)
- Exit plane: temperature, density, Mach number, Knudsen number
- Mass fractions: D / H / O
- Energy audit: plasma in → water processing → kinetic → residual thermal

```cpp
FusionNozzle nozzle(8.0, 0.85);              // Exit diameter (m), efficiency (0-1)
nozzle.setReactorState(r);                   // Snapshot from Reacter
nozzle.compute();                             // Run full calculation
nozzle.logState();                            // Print formatted report
nozzle.getExhaustVelocityKms();              // km/s
nozzle.getSpecificImpulse();                 // s
nozzle.getThrust();                          // N
```

## CLI Modes (main.cpp)

| Mode | Description | Output file |
|---|---|---|
| 1 — Batch scan | Sweep temperature range, find steady-state at each T | `fusion_result.txt` |
| 2 — Single-point | Time series at fixed T/P target | `fusion_output.txt` |
| 3 — Startup | Ramp from preheat T to target, then sustain | `fusion_startup.txt` |
| 4 — Propulsion | **冷启动→待机→战斗** full cycle with nozzle analysis | `fusion_nozzle.txt` |

### Mode 4 flow

```
Phase 1: 冷启动 → 待机 (standby)
  - Fill to standby density, preheat, STARTUP → auto STEADY (绝热线爬升)
  - Wait for standby steady state, then nozzle analysis

Phase 2: 待机 → 战斗 (combat)
  - reacterSetGoal(T_combat, P_combat), a0 不变 (全程统一)
  - 保持 STEADY, P 环收紧 f_esc → 恒温升压 (不走 STARTUP)
  - Wait for combat steady state, then nozzle analysis
```

Output files are tab-separated, header lines prefixed with `#`.

## Integration Guide (for other projects)

### As a shared library (recommended for game engines)

1. Add `fusion.hpp`, `fusion.cpp`, `nozzle.hpp`, `nozzle.cpp` to your project
2. Link with C++17 standard
3. Instantiate `Reacter` per simulated reactor
4. Call `reacterForward(dt)` each game tick / physics frame

```cpp
// Example: game engine integration
Reacter r(100.0);                     // 100 m³ reactor
double a0 = 1e-6;                     // Single base injection rate (kg/m³/s), PI 自行调节 f_inj

// Cold start → standby
r.reacterInit(5.0, 3.3e7, a0);       // 5 keV, 33 MPa
r.reacterSetGoal(10.0, 1e7);         // Standby: 10 keV, 10 MPa
r.reacterCtrlTrigger(1);             // STARTUP → auto STEADY

// Each frame:
float dt = GetFrameDeltaTime();
r.reacterForward(dt);
float reactorPower_MW = r.reacterGetPfus() * 1e-6;

// Switch to combat when ready (恒温升压, 不触发 STARTUP)
if (r.mode == ReactorMode::STEADY && r.reacterIsAtTarget(0.001)) {
    r.reacterSetGoal(20.0, 100e6);   // Combat: 20 keV, 100 MPa, a0 不变
}

// Nozzle analysis
FusionNozzle nozzle(8.0, 0.85);
nozzle.setReactorState(r);
nozzle.compute();
float thrust_N = nozzle.getThrust();
float isp_s    = nozzle.getSpecificImpulse();
```

### Data I/O contract

- **Input format:** SI units throughout (Pa, K, m³, W, kg, s)
- **Output format:** SI internally; main.cpp displays in keV, MPa, MW, mg/m³/s for human readability
- **State serialization:** No built-in serialize/deserialize. Save/load by reading/writing all public member variables.

### Stability notes

- The PI controller expects `dt ≤ 2ms` (τ_smooth = 1ms). Larger timesteps may cause oscillation.
- `reacterIsAtTarget(dead_zone=0.001)` checks 0.1% relative tolerance.
- The integrator is simple forward Euler — stiff at very high powers; consider sub-stepping if `P_fus > 1e9 W`.
- Setpoint filter time constants (τ_T=1.0s, τ_P=1.5s) can be tuned per application.

## Naming Conventions

- SI units unless suffix indicates otherwise (e.g., `T_keV`, `P_fus` not `P_fus_W`)
- Reactor: `reacter` (deliberate misspelling to distinguish from nuclear fission "reactor")
- Member variables: `snake_case` (e.g., `target_T`, `err_T_int`)
- Methods: `camelCase` with prefix `reacter` (e.g., `reacterForward`, `reacterGetPfus`)
- Constants: `UPPER_SNAKE` (e.g., `k_B`, `E_DT`)

## Future Extension Points

- **Radiation losses:** Add bremsstrahlung and cyclotron terms in `reacterForward` energy balance
- **Alpha heating:** Track fast alpha slowing-down; currently all fusion power is instant
- **Tritium breeding:** Li blanket model → n capture → T injection
- **Impurity transport:** Additional species (C, W, Be) with sputtering source terms
- **Neutral gas:** Volume recombination, wall recycling with pumping speed
- **Spatial profiles:** Upgrade from 0D to 1D radial (diffusion + sources)
- **Runaway detection:** Add safety interlocks when T or P exceed limits
- **Multi-stage nozzle:** Add throat area, variable expansion ratio, regenerative cooling
- **Pulsed operation:** Model repetitively pulsed fusion (ICF) alongside steady-state (MCF)
