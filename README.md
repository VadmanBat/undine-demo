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
- **Tests.** The current suite is 54 `ctest` tests (43 `unit`, 11 `scan`). The same tests are run on GCC and clang, with and without FMA, and under MinGW-w64. A full-domain scan checks (p, T) → h → T on every grid node, not only a random sample. Mutation checks show that the tests catch deliberately injected errors. Passing tests do not prove the absence of errors.


## Comparison with other libraries

<!-- comparison:begin -->
A side-by-side measurement of undine **1.1.0** (release; code of commit `1e54452`, based on 1.0.0) against CoolProp 8.1.0 and freesteam (`fff3a7d`) was taken on 15 December 2026 (MSK). Every library is built the same way (gcc 15.2.0 (conda-forge); flags -O3 -march=native, LTO); time is the median of 7 rounds that interleave the libraries, 8 192 points per set, on a virtual machine with background load (loadavg 0.4–3.9). Absolute nanoseconds depend on the hardware; ratios travel better. Accuracy is measured against an independent reference: IF97 (R7-97) in quadruple precision, written separately from undine and checked against the R7-97 verification tables. The figures are for version 1.1.0, where the spline on the mixture, the pure-IF97 inverses $(p,h)$, $(p,s)$ and $T_s(p)$ alone (`saturationTemperature`) are sped up and the spline on the full saturation pair is not.

- Pure IF97 $(p,T)$ in undine is 7.6–13× faster than CoolProp IF97.h and 7.0–12× faster than freesteam.
- Pure IF97 inverse $(p,h)$ and $(p,s)$ in undine are 2.7–6.6× faster than IF97.h (its cheapest public-API call: one inverse solve). On $(p,h)$ in region 3 the medians of undine and freesteam are close: 2 060 vs 2 198 ns; in the liquid undine is faster: 503 vs 1 000 ns; on $(p,s)$ undine is 6.1–13× faster than freesteam.
- The undine spline is the fastest $(p,h)$ and $(p,s)$ path measured: 91–132 and 125–249 ns, 2.8–6.3× and 2.0–4.3× faster than CoolProp `SVDSBTL&IF97`.
- Accuracy of $T(p,h)$ against the reference: pure IF97 in undine has median $2.2\cdot10^{-16}$, maximum $7\cdot10^{-14}$; CoolProp IF97.h and freesteam reach $8.3\cdot10^{-5}$ (IAPWS backward equations without a Newton finish); the spline reaches $2.1\cdot10^{-5}$.
- CoolProp `BICUBIC&HEOS` with default tables silently returns gross errors: $(p,T)$ density differs from the reference by more than $10^{-3}$ at 831 of 32 744 points (more than 50 % at 122); liquid $T(p,s)$ is off by more than 50 % at 428 points.
- The weak spot in 1.1.0 is the spline on the full saturation pair: 617 ns against 82 ns for the cache; the $(p,x)$ mixture on the spline takes 402 ns against 98 ns for the cache. $T_s(p)$ alone (`saturationTemperature`): pure IF97 107 ns, spline 106 ns, cache 9.2 ns; IF97.h 9.7 ns, freesteam 26 ns.

Times below are ns per call. CoolProp IF97.h is called through the cheapest public-API path.

| Query | undine IF97 | undine cache | undine spline | CoolProp IF97.h | CoolProp SVDSBTL | freesteam |
|---|---:|---:|---:|---:|---:|---:|
| $(p,T)$ liquid | 128 | 157 | 189 | 973 | 519 | 902 |
| $(p,T)$ region 3 | 366 | 115 | 145 | 4 702 | 444 | 4 230 |
| $(p,h)$ liquid | 503 | 664 | 119 | 2 399 | 536 | 1 000 |
| $(p,h)$ VVER | 581 | 679 | 95 | 2 993 | 443 | 2 595 |
| $(p,h)$ mixture | 535 | 459 | 321 | 15 419 | 224 | 2 444 |
| $(p,s)$ liquid | 504 | 686 | 224 | 3 090 | 523 | 4 437 |
| $T_s(p)$ | 107 | 9.2 | 106 | 9.7 | 48 | 26 |
| saturation: $T_s, h', h'', \rho'$ | 587 | 82 | 617 | 821 | 209 | 1 451 |
<!-- comparison:end -->

![Time per call on a log scale, undine 1.1.0 versus CoolProp and freesteam](docs/images/comparison-speed-1.1.0.png)

![Relative error of inverse T(p, h) against an independent quadruple-precision IF97 reference, log scale](docs/images/comparison-inverse-1.1.0.png)

The full tables, the method, and published SBTL ratios marked “not our measurement” are linked from the [undine comparison page](https://github.com/VadmanBat/undine/blob/main/docs/user/comparison.md).

## AI tab

The AI tab does not compute properties itself. The *problems* profile calls IF97 functions and a catalog of engineering formulas; the *theory* profile first opens a card from the built-in handbook and only then takes a number from the same functions. The reply is checked against the fields of the call. Formulas in `$...$` are rendered in the chat. “New chat” clears the session.

The app looks for a runtime next to the executable or in the source tree:

- `tools/llama/llama-server.exe` — not in the repository (see `.gitignore`)
- `models/DeepSeek-R1-0528-Qwen3-8B-Q4_K_M.gguf` — you supply this file
- optional `models/undine-lora.gguf` and `data/deepseek-r1-chat.jinja`

It starts the server on `127.0.0.1` (default port 17831), with no system proxy, and waits up to three minutes for the model to load. Without the server and the GGUF file the rest of the calculator still works; the AI tab reports that they were not found.

## Build

Requirements: CMake 3.21+, C++20, Qt 6 (Widgets, Network, Charts), and a compiler from **MSYS2 UCRT64** (`C:/msys64/ucrt64/bin/g++.exe`). Presets `debug` and `release` are in `CMakePresets.json`; they write to `cmake-build-debug` and `cmake-build-release`. In CLion, pick those presets or an equivalent kit: compiler `g++.exe` from UCRT64, `CMAKE_PREFIX_PATH=C:/msys64/ucrt64`.

undine is not in this repository; version **1.1.0 or newer** (tag `v1.1.0`) is required, CMake warns about an older checkout. Point `UNDINE_ROOT` at a local checkout (the presets default to `C:/cpp/projects/static-libs/undine`):

```bash
cmake --preset release -DUNDINE_ROOT=path/to/undine
cmake --build --preset release
```

The window is `undine.exe` in the build directory. The build copies the Qt DLLs next to it.

Headless checks (exit code 0 on success):

```bash
undine --self-check
undine --explain-smoke
undine --ai-exam
```

`--self-check` does not need the language model: at 0.1 MPa and 25 °C the phase is liquid and the density is 900–1100 kg/m³; saturation at that pressure yields liquid and vapor; at 1 MPa and x = 0.4 the phase is two-phase; the inverse (P, h) of that liquid returns about 25 °C. It also checks several catalog formulas (LMTD, pump power, Kutateladze burnout at 0.1 MPa, Biasi for a round tube, Dittus–Boelter, a Rankine expansion, residual heat, a pellet temperature drop, and isobaric heating of steam).
