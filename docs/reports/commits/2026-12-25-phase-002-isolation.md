# Phase 002 Engineering Report — Client Isolation, Input Focus, and Shortcut Broker

## Executive Summary

Phase `002` delivers the `Dreadnought` `isolation` module enforcing unforgeable capability descriptors, cross-client surface confidentiality, exclusive raw input focus, and brokered global shortcuts. It implements `REQ-DS-002` and seven leaf requirements (`REQ-DS-002-01` through `REQ-DS-002-07`) strictly in `Ring-3` with zero kernel growth. All formal proofs (`Z3` `SMT`, `TLA+`/`TLC`, and `ESBMC` with vacuity probes), `ASan`/`UBSan`, `libFuzzer`, `gcov`, Doxygen `AST`, and `ASD-STE100` gates pass cleanly.

## Architecture and Behaviour

Seven headers under `include/dreadnought/isolation/` implement the isolation bulkhead with zero cross-module dependencies beyond `proto` in the acyclic `DAG`.

```mermaid
flowchart LR
    CAP["CapabilityDescriptor.hpp"] --> SURF["SurfaceRegistry.hpp"]
    KEYS["FocusKeyState.hpp"] --> FOCUS["InputFocusRouter.hpp"]
    SREG["ShortcutRegistry.hpp"] --> SARB["ShortcutArbitrator.hpp"]
    SREG --> SDISP["ShortcutDispatcher.hpp"]
    FOCUS --> SDISP
```

`SurfaceRegistry` pairs each slot with a monotonic generation counter and checks the authenticated caller badge on every lookup. `InputFocusRouter` clears pressed keys inside `FocusKeyState` before switching focus to a new surface. `ShortcutArbitrator` grants window manager system chords highest priority and gives first-registered consented clients precedence on duplicates.

## Formal and Mathematical Analysis

For every capability descriptor with generation $g$, owner badge $b_o$, caller badge $b_c$, and rights mask $r$, validation enforces:

$$
\text{valid}(g, b_o, b_c, r) \iff (g > 0) \land (b_o > 0) \land (b_c = b_o) \land (r \ne 0)
$$

Monotonic rights attenuation requires every requested child bitmask $r_c$ to remain within parent bitmask $r_p$:

$$
r_c \subseteq r_p \iff (r_c \land \neg r_p) = 0
$$

For `ShortcutDispatcher`, every incoming key event yields at most one delivery channel (activation notice $a$ or raw surface delivery $d$):

$$
\neg (a \land d)
$$

In `DisplayProtocol.tla`, monotonic history variable `creatorHistory` proves surface ownership never transfers across clients:

$$
\forall s \in S : (\text{creatorHistory}[s] \ne \bot) \implies (\text{surfOwner}[s] = \text{creatorHistory}[s])
$$

## Quantitative Findings and Visualisations

![Phase 002 verification coverage and documentation metrics](./2026-12-25-phase-002-isolation.svg)

| Metric | Result | Floor | Status |
| :--- | :--- | :--- | :--- |
| `gcov` line coverage | `400/402` (`99.5%`) | `90.0%` | `PASS` |
| `gcov` function coverage | `60/61` (`98.4%`) | `95.0%` | `PASS` |
| `gcov` branch coverage | `269/286` (`94.1%`) | `70.0%` | `PASS` |
| Doxygen `AST` documentation | `200/200` (`100.0%`) | `100.0%` | `PASS` |
| `SysML` traceability | `15/15` verified | `100.0%` | `PASS` |
| Clean Code and `MISRA C++:2023` | `0` findings (`0` exemptions) | `0` findings | `PASS` |

## Verification and Evidence

| Gate | Command | Result |
| :--- | :--- | :--- |
| Bindings check | `python3 tools/gen_bindings.py --check` | `PASS` |
| WebKit format | `python3 tools/vanguard/vanguard.py format .` | `PASS` (`17` files) |
| Module `DAG` | `python3 tools/vanguard/vanguard.py dag .` | `PASS` |
| Doxygen `AST` | `python3 tools/vanguard/vanguard.py doxygen . build` | `PASS` (`200` declarations) |
| `ASD-STE100` style | `python3 tools/vanguard/vanguard.py ste100 . build` | `PASS` (`561` sentences) |
| Code standards | `python3 tools/vanguard/vanguard.py code-standards . build` | `PASS` (`0` findings) |
| Host coverage | `python3 tools/vanguard/vanguard.py coverage . build` | `PASS` (`99.5%` lines, `98.4%` functions, `94.1%` branches) |
| Sanitisers and fuzz | `python3 tools/vanguard/vanguard.py sanitisers . build` | `PASS` (`2` fuzz targets, `2` `ASan`/`UBSan` suites) |
| `SysML` and proofs | `python3 tools/vanguard/vanguard.py sysml-verify . build` | `PASS` (`9` `Z3`, `1` `TLA+`, `3` `ESBMC`, `10` matrix gates) |
