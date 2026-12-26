# Phase 007 Engineering Report — Crash-Isolated Supervision and Hot-Swap `WM` Continuity

## Executive Summary

Phase `007` delivers the `Dreadnought` `supervision` module isolating service restarts so client windows survive window manager replacements without interrupting presentation. It provides badge-authenticated restarts across supervisor slots `6`, `7`, and `8` with bounded exponential backoff capping at `1.6 s`. It preserves client capability descriptors, shared buffers, and last-latched geometry across `wm` disconnects while cancelling orphan resize proposals cleanly. Replacement `wm` instances adopt atomic sealed snapshots, and committed per-output calibration tables persist across `displaycal` restarts. It satisfies `REQ-DS-008` and five leaf requirements strictly in `Ring-3` with zero kernel edits. All `Z3`, `TLA+`/`TLC`, `ESBMC`, `ASan`/`UBSan`, `libFuzzer`, `gcov`, and Doxygen `AST` gates pass cleanly.

## Architecture and Behaviour

Five headers under `include/dreadnought/supervision/` sit strictly within the acyclic `DAG` (`proto`, `colour`, `isolation`, `calibrator`, `transport`, `driver`, `compositor`, and `wm`).

```mermaid
flowchart LR
    SUP["DisplaySupervisor.hpp"]
    SURV["SessionSurvivalTable.hpp"] --> CLEAN["OrphanTransactionCleaner.hpp"]
    SURV --> SNAP["WmSnapshotHandshake.hpp"]
    NEG["wm/ConfigureNegotiator.hpp"] --> CLEAN
    FOCUS["isolation/InputFocusRouter.hpp"] --> CLEAN
    GRAPH["wm/OutputLayoutGraph.hpp"] --> SNAP
    CALMAP["calibrator/OutputCalibrationMap.hpp"] --> GUARD["CalibrationRetentionGuard.hpp"]
```

`DisplaySupervisor` enforces distinct non-zero badges for the supervisor, `display`, `wm`, and `displaycal`, halting crash loops in `Failed` after five consecutive attempts. `SessionSurvivalTable` preserves client capability descriptors, shared-memory regions, front buffers, and latched bounds across `wm` exits. `OrphanTransactionCleaner` cancels pending resize proposals and re-anchors input focus after releasing held keys. `WmSnapshotHandshake` seals topology and surface state atomically before adoption, and `CalibrationRetentionGuard` pins per-output calibration generations across `displaycal` restarts.

## Formal and Mathematical Analysis

For zero-based restart attempt $k$, `DisplaySupervisor` computes bounded exponential backoff delay $d_k$ capped at `1600 ms`:

$$
d_k = 100 \cdot 2^{\min(k, 4)}\text{ ms}
$$

`WmSnapshotHandshake` commits adoption strictly when the sealed snapshot version $v_{\text{next}}$ exceeds the prior watermark $v_{\text{prev}}$:

$$
v_{\text{next}} > v_{\text{prev}}
$$

`CalibrationRetentionGuard` requires every active output generation $g_{\text{post}}$ after restart to remain at least its pinned generation $g_{\text{pinned}}$:

$$
g_{\text{post}} \ge g_{\text{pinned}}
$$

## Quantitative Findings and Visualisations

![Phase 007 verification coverage and documentation metrics](./2026-12-26-phase-007-supervision.svg)

| Metric | Result | Floor | Status |
| :--- | :--- | :--- | :--- |
| `gcov` line coverage | `2672/2698` (`99.0%`) | `90.0%` | `PASS` |
| `gcov` function coverage | `371/372` (`99.7%`) | `95.0%` | `PASS` |
| `gcov` branch coverage | `1704/1910` (`89.2%`) | `70.0%` | `PASS` |
| Doxygen `AST` documentation | `1073/1073` (`100.0%`) | `100.0%` | `PASS` |
| `SysML` traceability | `56/56` verified | `100.0%` | `PASS` |
| `system_wm_crash_survival` `RSS` | `12985 kB` (`0.033 s`) | `64000 kB` | `PASS` |
| `resilience_supervision_restarts` `RSS` | `13042 kB` (`0.032 s`) | `64000 kB` | `PASS` |

## Verification and Evidence

| Gate | Command | Result |
| :--- | :--- | :--- |
| Bindings check | `python3 tools/gen_bindings.py --check` | `PASS` |
| WebKit format | `python3 tools/vanguard/vanguard.py format .` | `PASS` (`62` files) |
| Module `DAG` | `python3 tools/vanguard/vanguard.py dag .` | `PASS` |
| Doxygen `AST` | `python3 tools/vanguard/vanguard.py doxygen . build` | `PASS` (`1073` declarations) |
| `ASD-STE100` style | `python3 tools/vanguard/vanguard.py ste100 . build` | `PASS` (`0` findings) |
| Code standards | `python3 tools/vanguard/vanguard.py code-standards . build` | `PASS` (`0` findings) |
| Host coverage | `python3 tools/vanguard/vanguard.py coverage . build` | `PASS` (`99.0%` lines, `99.7%` functions, `89.2%` branches) |
| Sanitisers and fuzz | `python3 tools/vanguard/vanguard.py sanitisers . build` | `PASS` (`7` fuzz targets, `7` `ASan`/`UBSan` suites) |
| `SysML` and proofs | `python3 tools/vanguard/vanguard.py sysml-verify . build` | `PASS` (`35` `Z3`, `1` `TLA+`, `12` `ESBMC`, `38` matrix gates) |
