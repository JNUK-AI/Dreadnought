# Phase 001 Engineering Report — Foundation, Wire `IDL`, and Driver Contracts

## Executive Summary

Phase `001` establishes the `Dreadnought` repository foundation, `SysML` v2 baseline models, single wire `IDL` definition, generated `C++23` bindings, and `Ring-3` framebuffer driver contracts. It implements `REQ-DS-004` and six leaf requirements (`REQ-DS-004-01`, `02`, `03`, `05`, `06`, `07`) with `0 B` `Ring-0` `TCB` growth. All formal proofs (`Z3` `SMT`, `TLA+`/`TLC`, and `ESBMC` with vacuity probes), `ASan`/`UBSan`, `libFuzzer`, `gcov`, Doxygen `AST`, and `ASD-STE100` gates pass cleanly.

## Architecture and Behaviour

One authoritative `idl/display.idl` file feeds `tools/gen_bindings.py`, emitting `IdlSchema.hpp` and `Bindings.hpp` formatted directly under WebKit rules. Downstream modules obey the `11`-module acyclic `DAG` anchored in `models/sysml/dreadnought_architecture.sysml`.

```mermaid
flowchart LR
    IDL["idl/display.idl"] --> GEN["tools/gen_bindings.py"]
    GEN --> SCHEMA["proto/IdlSchema.hpp"]
    GEN --> BIND["proto/Bindings.hpp"]
    GEOM["proto/OutputGeometryWire.hpp"] --> BACKEND["driver/ScanoutBackend.hpp"]
    GEOM --> REG["driver/OutputRegistry.hpp"]
    BACKEND --> FB["driver/FramebufferDriver.hpp"]
```

`DisplayOp` reserves opcodes `0x601` through `0x6FF` inside `Dreadnought`, preventing collisions with `VictoriOS` core services ending at `0x5FF`. `FramebufferDriver` accepts initialisation strictly at processor privilege level `3` (`Ring-3`) and copies completed off-screen buffers into the linear framebuffer span.

## Formal and Mathematical Analysis

For every accepted output mode with width $W$, height $H$, stride $S$, refresh rate $R$, and density scale $D$, `validateOutputMode` enforces:

$$
64 \le W, H \le 16384, \qquad S \ge 4 W, \qquad S \bmod 4 = 0
$$

$$
24 \le R \le 480, \qquad 1000 \le D \le 4000
$$

Computing required frame storage in unsigned `64`-bit arithmetic prevents `32`-bit multiplication overflow across `3840x2160` and `7680x4320` modes:

$$
B_{\text{frame}} = S \cdot H \le 1073741824\text{ B}
$$

For `IdlSchema.hpp`, schema acceptance requires both uniqueness of the source definition count $n$ and exact `SHA-256` digest equality:

$$
\text{verifyIdlDigest}(h, n) \iff (n = 1) \land \left(\forall i \in \{0,\dots,31\} : h_i = h_i^{\star}\right)
$$

## Quantitative Findings and Visualisations

![Phase 001 verification coverage and documentation metrics](./2026-12-25-phase-001-foundation.svg)

| Metric | Result | Floor | Status |
| :--- | :--- | :--- | :--- |
| `gcov` line coverage | `177/177` (`100.0%`) | `90.0%` | `PASS` |
| `gcov` function coverage | `28/29` (`96.6%`) | `95.0%` | `PASS` |
| `gcov` branch coverage | `106/106` (`100.0%`) | `70.0%` | `PASS` |
| Doxygen `AST` documentation | `101/101` (`100.0%`) | `100.0%` | `PASS` |
| `ABI` refinement (`DisplayOp` + sizes) | `15` opcodes, `4` constants | Exact match | `PASS` |
| Clean Code and `MISRA C++:2023` | `0` findings (`0` exemptions) | `0` findings | `PASS` |

## Verification and Evidence

| Gate | Command | Result |
| :--- | :--- | :--- |
| Bindings check | `python3 tools/gen_bindings.py --check` | `PASS` |
| WebKit format | `python3 tools/vanguard/vanguard.py format .` | `PASS` (`8` files) |
| Module `DAG` | `python3 tools/vanguard/vanguard.py dag .` | `PASS` |
| Doxygen `AST` | `python3 tools/vanguard/vanguard.py doxygen . build` | `PASS` (`101` declarations) |
| `ASD-STE100` style | `python3 tools/vanguard/vanguard.py ste100 . build` | `PASS` |
| Code standards | `python3 tools/vanguard/vanguard.py code-standards . build` | `PASS` (`0` findings) |
| Host coverage | `python3 tools/vanguard/vanguard.py coverage . build` | `PASS` (`100%` lines, `96.6%` functions, `100%` branches) |
| Sanitisers and fuzz | `python3 tools/vanguard/vanguard.py sanitisers . build` | `PASS` (`5000` `libFuzzer` runs + `ASan`/`UBSan`) |
| `SysML` and proofs | `python3 tools/vanguard/vanguard.py sysml-verify . build` | `PASS` (`4` `Z3`, `1` `TLA+`, `2` `ESBMC`) |
