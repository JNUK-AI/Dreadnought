# Phase 003 Engineering Report — Bounded `IPC` Transport, Multi-Region Buffers, and Tile Damage

## Executive Summary

Phase `003` delivers the `Dreadnought` `transport` module for bounded per-frame `IPC` commits, shared-memory pixel views, and capability-checked control dispatch. It also adds multi-region frame buffers, sub-region arenas, display region quotas, and `64x64` pixel tile damage coalescing. It implements `REQ-DS-003` and seven leaf requirements (`REQ-DS-003-01` through `REQ-DS-003-07`) strictly in `Ring-3` with zero kernel edits. All `Z3`, `TLA+`/`TLC`, and `ESBMC` proofs, `ASan`/`UBSan`, `libFuzzer`, `gcov`, Doxygen `AST`, and `performance` budget gates pass cleanly.

## Architecture and Behaviour

Seven headers under `include/dreadnought/transport/` depend strictly on `proto` and `isolation` inside the acyclic `DAG`. Platform bounds stand recorded in `models/sysml/verification/assumptions.sysml` and `verification/TCB.md`.

```mermaid
flowchart LR
    DMG["DamageAccumulator.hpp"] --> BATCH["FrameBatch.hpp"]
    BUF["SharedBuffer.hpp"] --> MULTI["MultiRegionBuffer.hpp"]
    BUF --> ARENA["SubRegionArena.hpp"]
    ISO["isolation/CapabilityDescriptor.hpp"] --> CTRL["ControlEndpoint.hpp"]
    PROTO["proto/Bindings.hpp"] --> CTRL
    PROTO --> BATCH
```

`MultiRegionBuffer` joins up to `16` segments of at most `4194304 B` each without changing `VictoriOS` kernel limits. `SubRegionArena` packs `64 B`-aligned slices inside one shared region with exact-size hole reuse and constant-index slot updates. `RegionQuotaTracker` caps display allocations at `48` regions out of `64`, preserving `16` regions for `VFS`, `POSIX`, and network services.

## Formal and Mathematical Analysis

For aggregate frame size $B$ and segment capacity $C = 4194304\text{ B}$, minimum segment count $n$ satisfies:

$$
n = \left\lceil \frac{B}{C} \right\rceil \le 16
$$

Thus `1920x1080` (`8294400 B`) spans `2` segments and `3840x2160` (`33177600 B`) spans `8` segments within the `67108864 B` ceiling.

Display region accounting reserves $R_{\text{sys}} \ge 16$ regions for system services and bounds every client allocation $a_c$ by its quota $q_c$:

$$
\sum_c a_c \le 48, \qquad a_c \le q_c, \qquad R_{\text{sys}} = 64 - \sum_c a_c \ge 16
$$

Outward tile snapping maps any valid rectangle $(x, y, w, h)$ onto $64$-pixel boundaries containing the original pixels:

$$
x' = 64 \left\lfloor \frac{x}{64} \right\rfloor, \qquad x' + w' = 64 \left\lceil \frac{x + w}{64} \right\rceil
$$

## Quantitative Findings and Visualisations

![Phase 003 verification coverage and documentation metrics](./2026-12-25-phase-003-transport.svg)

| Metric | Result | Floor | Status |
| :--- | :--- | :--- | :--- |
| `gcov` line coverage | `883/891` (`99.1%`) | `90.0%` | `PASS` |
| `gcov` function coverage | `125/126` (`99.2%`) | `95.0%` | `PASS` |
| `gcov` branch coverage | `559/624` (`89.6%`) | `70.0%` | `PASS` |
| Doxygen `AST` documentation | `385/385` (`100.0%`) | `100.0%` | `PASS` |
| `SysML` traceability | `23/23` verified | `100.0%` | `PASS` |
| `performance_transport_budget` `RSS` | `12977 kB` (`0.031 s`) | `64000 kB` | `PASS` |
| `integration_transport_ipc` `RSS` | `38450 kB` (`0.053 s`) | `64000 kB` | `PASS` |

## Verification and Evidence

| Gate | Command | Result |
| :--- | :--- | :--- |
| Bindings check | `python3 tools/gen_bindings.py --check` | `PASS` |
| WebKit format | `python3 tools/vanguard/vanguard.py format .` | `PASS` (`26` files) |
| Module `DAG` | `python3 tools/vanguard/vanguard.py dag .` | `PASS` |
| Doxygen `AST` | `python3 tools/vanguard/vanguard.py doxygen . build` | `PASS` (`385` declarations) |
| `ASD-STE100` style | `python3 tools/vanguard/vanguard.py ste100 . build` | `PASS` (`964` sentences) |
| Code standards | `python3 tools/vanguard/vanguard.py code-standards . build` | `PASS` (`0` findings) |
| Host coverage | `python3 tools/vanguard/vanguard.py coverage . build` | `PASS` (`99.1%` lines, `99.2%` functions, `89.6%` branches) |
| Sanitisers and fuzz | `python3 tools/vanguard/vanguard.py sanitisers . build` | `PASS` (`3` fuzz targets, `3` `ASan`/`UBSan` suites) |
| `SysML` and proofs | `python3 tools/vanguard/vanguard.py sysml-verify . build` | `PASS` (`12` `Z3`, `1` `TLA+`, `7` `ESBMC`, `15` matrix gates) |
