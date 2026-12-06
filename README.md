[English](README.md) | [Русский](README.ru.md)

# Undine Demo

A Qt 6 desktop calculator for water and steam properties. The numbers come from **undine**, a private C++20 library that implements the industrial formulation IAPWS-IF97 (R7-97, 2012). Viscosity follows IAPWS 2008 (without the critical enhancement); thermal conductivity follows IAPWS 2011 (with the industrial critical enhancement).

The window can also start a local [llama.cpp](https://github.com/ggerganov/llama.cpp) `llama-server` and let the model call undine through tools: it does not invent property values, it asks the library.

A prebuilt Windows build is planned. Until then you need a local copy of undine to compile the app, plus `llama-server` and a GGUF model that you supply yourself if you want the AI tab.

## What the window does

On the left you enter the arguments (`P`, `T`, `h`, `s`, `x`); under them is a sight-glass view of the state. On the right is a property table. Input and each result row have their own unit list. The default units are MPa, °C, kJ/kg, kJ/(kg·K), and quality as a fraction. Changing a unit converts the displayed number and does not change the physical value.

| Tab | Query |
|-----|--------|
| P, T | `if97::at` |
| P, h | `if97::atPressureEnthalpy` |
| P, s | `if97::atPressureEntropy` |
| h, s | `if97::atEnthalpyEntropy` |
| P, x | `if97::twoPhase` |
| T, x | saturation in temperature, then `twoPhase` |
| sat. P | liquid and vapor on the saturation curve |
| sat. T | liquid and vapor on the saturation curve |
| AI | two profiles, *problems* and *theory*. It does not read the point from the other tabs |

Startup is 0.1 MPa and 25 °C. A point outside the IF97 domain shows the phase “Out of range” and dashes instead of numbers. The IF97 range is 273.15–2273.15 K, pressure from the triple point up to 100 MPa; above 1073.15 K the pressure is at most 50 MPa.

Inside 0 < x < 1, heat capacities and the speed of sound are undefined. Mixture viscosity and conductivity are taken from the saturation curve: the nearer branch if the enthalpy is within 0.1 kJ/kg of it, otherwise a harmonic mean in quality. Surface tension is defined on saturation and for the mixture. The heat of vaporization is the difference of the branch enthalpies at the point’s pressure. Slopes along the saturation curve appear on the derivatives sheet and are empty off the curve.

The demo evaluates `undine::if97` directly, without undine’s grid cache.

How the glass is drawn is described in [docs/vessel.md](docs/vessel.md). The AI formula catalog and its open references are in [docs/thermal-hydraulics.md](docs/thermal-hydraulics.md).

## Why undine

undine itself stays private; this section summarizes what the library does, from its own tests and measurements (not from the demo window). The source is not in this repository.

- **Industrial IAPWS-IF97**, plus IAPWS transport properties, in SI units inside the library (Pa, K, J/kg, …). A request does not throw: a point outside the domain is `Phase::OutOfRange`.
- **Inverse functions on the forward equation.** IAPWS backward equations for T(p, h) and T(p, s) allow 10–25 mK. undine uses them only as an initial guess and finishes with Newton on the forward equation. On a sample of about 300 000 single-phase states, the measured |ΔT| for T(p, h) is at most 5.8×10⁻¹¹ K (p99 9.1×10⁻¹³ K).
- **Explicit status** on inverse calls (`Converged`, `MultiplePreimages`, `JointGap`, `Inexact`, `OutOfRange`) instead of a silently wrong number in a gap or at a double preimage.
- **Two optional fast paths**, besides direct IF97:
  - `SteamTables` — a bilinear cache. On a single point (measurement v6) f(p, T) is about 3–12× cheaper than pure IF97, and f(p, h) about 8–23×. Against IF97, cache T(p, h) stayed within 2.34 mK on the same sample (p99 0.47 mK). Building the full cache takes about 3.2 s on 8 threads, or about 17.8 s on one core (GCC 15.2, Release, `-march=native`). The cache is C⁰ on cell faces and is not an SBTL implementation; it does not meet the SBTL limits on v, s and w.
  - `SplineTables` — bicubic Hermite interpolation in (ln p, h). First derivatives are C¹ on single-phase cell faces (jumps at rounding, about 10⁻¹⁶–10⁻¹⁸ relative) and C⁰ across the saturation line, where the derivatives jump as in IF97. On a 400 000-point (p, h) scan, liquid |ΔT| against IF97 was 0.47 µK; the worst two cells at region joints reached 34 mK, where IF97 itself is discontinuous and the spline stays C¹.
- **Tests.** The current suite is 47 `ctest` tests (36 `unit`, 11 `scan`). The same tests are run on GCC and clang, with and without FMA, and under MinGW-w64. A full-domain scan checks (p, T) → h → T on every grid node, not only a random sample. Mutation checks show that the tests catch deliberately injected errors. Passing tests do not prove the absence of errors.


## Comparison with other libraries

A side-by-side measurement of undine **1.0.0** (commit `683a99a`, tag `v1.0.0`) against CoolProp 8.1.0 and freesteam (`fff3a7d`) was taken on 6 December 2026 (MSK): gcc 15.2, `-O3 -march=native`, median of 7 rounds, 8 192 points per set, one virtual machine with background load. Absolute nanoseconds depend on the hardware; ratios travel better. The figures below are for version 1.0.0 — work is under way to speed up the spline on the mixture and the saturation line.

- Pure IF97 $(p,T)$ in undine is 3–9× faster than CoolProp IF97.h and 12–18× faster than freesteam (18× in region 3).
- The undine spline is the fastest $(p,h)$ and $(p,s)$ path measured: 74–136 ns and 109–252 ns, 3–7× faster than CoolProp `SVDSBTL&IF97`.
- Inverse $T(p,h)$ is finished to $2\cdot10^{-12}$ of the source point; CoolProp IF97 and freesteam stay at about $8\cdot10^{-5}$ (IAPWS backward equations without a Newton finish).
- On 8 192 points per set, undine had no failures (exception or NaN) in this run. CoolProp IF97 does not solve $(p,h)$ or $(p,s)$ in region 5.
- The weak spot in 1.0.0 is the spline on the mixture and saturation: 350–588 ns, no faster than pure IF97. The cache does those calls in 72–90 ns. Pure-IF97 $T_s(p)$ takes 103 ns versus 9 ns in IF97.h, because undine aligns $T_s$ to the last bit on the saturation face.

Times below are ns per call. A dash means the function is not supported.

| Query | undine IF97 | undine cache | undine spline | CoolProp IF97.h | CoolProp SVDSBTL | freesteam |
|-------------------:|-------------:|--------------:|----------------:|-----------------:|----------:|
| $(p,T)$ liquid | 118 | 162 | 180 | 870 | 459 | 1 363 |
| $(p,T)$ region 3 | 344 | 118 | 131 | 6 276 | 414 | 6 200 |
| $(p,h)$ liquid | 1 157 | 868 | 102 | 7 430 | 476 | 1 513 |
| $(p,h)$ VVER | 1 453 | 818 | 79 | 8 035 | 396 | 3 710 |
| $(p,h)$ mixture | 535 | 417 | 350 | 14 955 | 210 | 3 295 |
| $T_s(p)$ | 103 | 72 | 523 | 9.3 | 48 | 23 |

![Time per call on a log scale, undine 1.0.0 versus CoolProp and freesteam](docs/images/comparison-speed-1.0.0.png)

![Relative error of inverse T(p, h) on a log scale](docs/images/comparison-inverse-1.0.0.png)

The full tables, the method, and published SBTL ratios marked “not our measurement” are in the [undine comparison page](https://github.com/VadmanBat/undine/blob/main/docs/user/comparison.md).

## AI tab

The AI tab does not compute properties itself. The *problems* profile calls IF97 functions and a catalog of engineering formulas; the *theory* profile first opens a card from the built-in handbook and only then takes a number from the same functions. The reply is checked against the fields of the call. Formulas in `$...$` are rendered in the chat. “New chat” clears the session.

The app looks for a runtime next to the executable or in the source tree:

- `tools/llama/llama-server.exe` — not in the repository (see `.gitignore`)
- `models/DeepSeek-R1-0528-Qwen3-8B-Q4_K_M.gguf` — you supply this file
- optional `models/undine-lora.gguf` and `data/deepseek-r1-chat.jinja`

It starts the server on `127.0.0.1` (default port 17831), with no system proxy, and waits up to three minutes for the model to load. Without the server and the GGUF file the rest of the calculator still works; the AI tab reports that they were not found.

## Build

Requirements: CMake 3.21+, C++20, Qt 6 (Widgets, Network, Charts), and a compiler from **MSYS2 UCRT64** (`C:/msys64/ucrt64/bin/g++.exe`). Presets `debug` and `release` are in `CMakePresets.json`; they write to `cmake-build-debug` and `cmake-build-release`. In CLion, pick those presets or an equivalent kit: compiler `g++.exe` from UCRT64, `CMAKE_PREFIX_PATH=C:/msys64/ucrt64`.

undine is not in this repository. Point `UNDINE_ROOT` at a local checkout (the presets default to `C:/cpp/projects/static-libs/undine`):

```bash
cmake --preset release -DUNDINE_ROOT=path/to/undine
cmake --build --preset release
```

The window is `undine-demo.exe` in the build directory. The build copies the Qt DLLs next to it.

Headless checks (exit code 0 on success):

```bash
undine-demo --self-check
undine-demo --explain-smoke
undine-demo --ai-exam
```

`--self-check` does not need the language model: at 0.1 MPa and 25 °C the phase is liquid and the density is 900–1100 kg/m³; saturation at that pressure yields liquid and vapor; at 1 MPa and x = 0.4 the phase is two-phase; the inverse (P, h) of that liquid returns about 25 °C. It also checks several catalog formulas (LMTD, pump power, Kutateladze burnout at 0.1 MPa, Biasi for a round tube, Dittus–Boelter, a Rankine expansion, residual heat, a pellet temperature drop, and isobaric heating of steam).
