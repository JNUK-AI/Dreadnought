# Dreadnought Hardening and Linux Host Runtime Report

## Executive Summary

This commit hardens the `Dreadnought` protocol stack, formal proofs, fuzz targets, and Linux host runtime. It replaces stub assumptions with real split-process `Ring-3` executables using `AF_UNIX` `SO_PEERCRED` authentication and `POSIX` `SHM` buffers. It resolves core correctness defects across compositing, cancellation, capability checking, `WCAG` luminance, and balanced tiling. Every `Z3` `SMT`, `TLA+`, and `ESBMC` proof passes without vacuity or tautology across all `50` `Vanguard` gates. All `19` `CTest` targets, `8` `libFuzzer` suites, and `8` `ASan`/`UBSan` suites pass with zero waivers.

## Architecture and Behaviour

Five compiled `Ring-3` executables now implement live multi-process Linux host execution and conformance testing.

```mermaid
flowchart LR
    WM["dreadnought-wm"] -- "AF_UNIX + SO_PEERCRED" --> DISP["dreadnought-display"]
    CAL["dreadnought-displaycal"] -- "AF_UNIX + SO_PEERCRED" --> DISP
    CTL["dreadnoughtctl"] -- "AF_UNIX Control IPC" --> DISP
    CONF["displayconf --suite all"] -- "AF_UNIX + POSIX SHM" --> DISP
```

`dreadnought-display` hosts the capability-checked `IPC` endpoint, shared buffers, and atomic scanout pipeline. `dreadnought-wm` connects as the single authenticated window manager process and manages layout policy. `dreadnought-displaycal` loads live per-output calibration tables across independent restarts. `dreadnoughtctl` queries live status over the control socket with monochrome British English output. `displayconf` drives live multi-process conformance checks alongside the eight protocol domains.

Core hardening updates span protocol, rendering, window management, and verification layers:

- `idl/display.idl` and regenerated bindings include `AdoptWmSnapshot` (`0x60F`), raising the opcode table to `16` commands.
- `ConfigureNegotiator` checks `latch.cancelPendingProposal()` before clearing pending resize state and incrementing cancelled counters.
- `HybridWorkspaceTree` alternates split axes by depth so balanced `64`-node trees yield uniform `480x270` tiles.
- `BackbufferCompositor` replaces `reinterpret_cast` and pointer ordering with `if consteval` and `std::bit_cast<std::uintptr_t>`.
- `DamageAccumulator` uses tile-aligned bitmask coalescing and bounded unwinding for clean `ESBMC` verification.
- `AccessibleTheme` splits validation helpers to keep cyclomatic complexity within `<= 12`.
- `DisplayProtocol.tla` verifies two-output evacuation with `Outputs = {o1, o2}` rather than a single-output stub.
- The `tools/vanguard` submodule advances to `ef3c1d3` with hardened proof, fuzz, and `CLI` gates.

## Formal and Mathematical Analysis

`AccessibleTheme` computes exact `WCAG` `2.1` `sRGB` linearised channel values $c_{\text{lin}}$ for dark and bright channels:

$$
c_{\text{lin}} = c / 12.92 \quad (c \le 0.04045)
$$

$$
c_{\text{lin}} = ((c + 0.055) / 1.055)^{2.4} \quad (c > 0.04045)
$$

It enforces integer milli-unit contrast ratio $C \ge 7000$ (`7.0:1`) from lighter luminance $L_1$ and darker luminance $L_2$:

$$
C = \left\lfloor \frac{1000 \cdot (L_1 + 50)}{L_2 + 50} \right\rfloor \ge 7000
$$

`BackbufferCompositor` blends linear-light straight-alpha foreground colour $C_s$ over background $C_d$ with Porter-Duff Source-Over:

$$
C_{\text{out}} = \alpha_s C_s + (1 - \alpha_s) C_d
$$

`HybridWorkspaceTree` alternates vertical and horizontal splits by tree depth $d$ across output dimensions $(W, H)$:

$$
(w_d, h_d) = \left(\frac{W}{2^{\lceil d/2 \rceil}}, \frac{H}{2^{\lfloor d/2 \rfloor}}\right)
$$

Every `Z3` `SMT` proof enforces non-tautological soundness, satisfiable witness, and relaxed mutant checks:

$$
\text{domain} \land \neg\text{claim} \Rightarrow \text{unsat}
$$

$$
\text{domain} \land \text{claim} \Rightarrow \text{sat}
$$

$$
\text{mutant\_domain} \land \neg\text{claim} \Rightarrow \text{sat}
$$

## Quantitative Findings and Visualisations

![Dreadnought hardening and host runtime verification metrics](./2026-12-26-dreadnought-hardening-and-host-runtime.svg)

| Metric | Result | Floor | Status |
| :--- | :--- | :--- | :--- |
| `gcov` line coverage | `97.4%` | `90.0%` | `PASS` |
| `gcov` function coverage | `99.8%` | `95.0%` | `PASS` |
| `gcov` branch coverage | `85.4%` | `70.0%` | `PASS` |
| Doxygen `AST` documentation | `1250/1250` (`100.0%`) | `100.0%` | `PASS` |
| `Z3` `SMT` proofs | `40/40` verified | `100.0%` | `PASS` |
| `ESBMC` bounded model checks | `13/13` + vacuity probes | `100.0%` | `PASS` |
| `TLA+` model checker | `Outputs = {o1, o2}` | `2` outputs | `PASS` |
| Testing matrix gates | `50/50` (`11/11`, `0` waivers) | `11/11` | `PASS` |
| `CTest` suite | `19/19` (`100.0%`) | `100.0%` | `PASS` |

## Verification and Evidence

| Gate | Command | Result |
| :--- | :--- | :--- |
| Bindings check | `python3 tools/gen_bindings.py --check` | `PASS` |
| WebKit format | `python3 tools/vanguard/vanguard.py format .` | `PASS` (`74` files) |
| Module `DAG` | `python3 tools/vanguard/vanguard.py dag .` | `PASS` |
| Doxygen `AST` | `python3 tools/vanguard/vanguard.py doxygen . build` | `PASS` (`507` `HTML`, `216` `XML`, `1250` declarations) |
| `ASD-STE100` style | `python3 tools/vanguard/vanguard.py ste100 . build` | `PASS` (`120` files, `3089` sentences) |
| Code standards | `python3 tools/vanguard/vanguard.py code-standards . build` | `PASS` (`41` Python, `53` `C++`, `0` findings) |
| Host coverage | `python3 tools/vanguard/vanguard.py coverage . build` | `PASS` (`97.4%` lines, `99.8%` functions, `85.4%` branches) |
| Sanitisers and fuzz | `python3 tools/vanguard/vanguard.py sanitisers . build` | `PASS` (`8/8` `libFuzzer`, `8/8` `ASan`/`UBSan`) |
| Testing matrix | `python3 tools/vanguard/vanguard.py test-matrix . build` | `PASS` (`50/50` gates, `0` waivers) |
| `SysML` and proofs | `python3 tools/vanguard/vanguard.py sysml-verify . build` | `PASS` (`40/40` `Z3`, `TLA+`, `13/13` `ESBMC`, `345` symbols) |
| `CTest` | `ctest --test-dir build --output-on-failure` | `PASS` (`19/19`) |
