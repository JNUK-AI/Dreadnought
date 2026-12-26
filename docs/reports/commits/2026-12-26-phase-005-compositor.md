# Phase 005 Engineering Report — Tear-Free Atomic Presentation, Swapchain Leases, and Multi-Output `VBlank`

## Executive Summary

Phase `005` delivers the `Dreadnought` `compositor` module eliminating visual screen tearing across single-head and multi-monitor outputs. It provides exclusive swapchain buffer leases, off-screen linear-light backbuffer composition with dirty-tile calibration, and `VBlank`-only atomic flips rejecting asynchronous tearing modes. It also implements `100 ms`-bounded resize co-latching, independent per-output `VBlank` clocks, and scale-aware multi-output tile clipping. It satisfies `REQ-DS-005` and six leaf requirements (`REQ-DS-005-01` through `REQ-DS-005-06`) strictly in `Ring-3` with zero kernel edits. All `Z3`, `TLA+`/`TLC`, `ESBMC`, `ASan`/`UBSan`, `libFuzzer`, `gcov`, Doxygen `AST`, and `performance` gates pass cleanly.

## Architecture and Behaviour

Six headers under `include/dreadnought/compositor/` sit strictly within the acyclic `DAG` (`proto`, `colour`, `isolation`, `calibrator`, `transport`, and `driver`).

```mermaid
flowchart LR
    LEASE["SwapchainLease.hpp"] --> SCHED["VBlankScheduler.hpp"]
    COMP["BackbufferCompositor.hpp"] --> SCHED
    LATCH["ResizeLatch.hpp"]
    TIME["OutputTimeline.hpp"] --> SCHED
    CLIP["MultiOutputClipper.hpp"] --> COMP
    DRV["driver/ScanoutBackend.hpp"] --> SCHED
```

`SwapchainLeaseTable` blocks client submissions targeting `CompositorLocked` or `ScanoutLocked` buffers until `VBlank` retirement. `BackbufferCompositor` rejects active scanout pointer aliasing and uses compile-time `std::index_sequence` `sRGB` lookup tables to blend and calibrate dirty tiles off-screen inside `16.6 ms`. `DirtyTileBatchInput` stores a `const` snapshot pointer, cutting `ESBMC` proof runtime from `271 s` to `3.3 s`. `VBlankScheduler` commits staged frames strictly on `VBlank` edges across independent `OutputTimeline` clocks.

## Formal and Mathematical Analysis

For output refresh frequency $f_o \in [24, 480]\text{ Hz}$, the integer `VBlank` period $T_o$ in nanoseconds satisfies:

$$
T_o = \left\lfloor \frac{10^9}{f_o} \right\rfloor
$$

`ResizeLatch` preserves the prior geometry until client acknowledgement arrives or elapsed time crosses the `100 ms` grace bound:

$$
t_{\text{now}} - t_{\text{issue}} \ge 100\text{ ms}
$$

`MultiOutputClipper` scales logical overlap edge $x_{\text{log}}$ by output milli-scale density $s_m \in [1000, 4000]$ using integer ceiling division:

$$
x_{\text{phys}} = \left\lceil \frac{x_{\text{log}} \cdot s_m}{1000} \right\rceil
$$

## Quantitative Findings and Visualisations

![Phase 005 verification coverage and documentation metrics](./2026-12-26-phase-005-compositor.svg)

| Metric | Result | Floor | Status |
| :--- | :--- | :--- | :--- |
| `gcov` line coverage | `1712/1734` (`98.7%`) | `90.0%` | `PASS` |
| `gcov` function coverage | `233/234` (`99.6%`) | `95.0%` | `PASS` |
| `gcov` branch coverage | `1032/1168` (`88.4%`) | `70.0%` | `PASS` |
| Doxygen `AST` documentation | `688/688` (`100.0%`) | `100.0%` | `PASS` |
| `SysML` traceability | `38/38` verified | `100.0%` | `PASS` |
| `performance_compositor_budget` `RSS` | `46228 kB` (`0.064 s`) | `64000 kB` | `PASS` |
| `system_vblank_notearing` `RSS` | `12583 kB` (`0.054 s`) | `64000 kB` | `PASS` |

## Verification and Evidence

| Gate | Command | Result |
| :--- | :--- | :--- |
| Bindings check | `python3 tools/gen_bindings.py --check` | `PASS` |
| WebKit format | `python3 tools/vanguard/vanguard.py format .` | `PASS` (`43` files) |
| Module `DAG` | `python3 tools/vanguard/vanguard.py dag .` | `PASS` |
| Doxygen `AST` | `python3 tools/vanguard/vanguard.py doxygen . build` | `PASS` (`688` declarations) |
| `ASD-STE100` style | `python3 tools/vanguard/vanguard.py ste100 . build` | `PASS` (`1653` sentences) |
| Code standards | `python3 tools/vanguard/vanguard.py code-standards . build` | `PASS` (`0` findings) |
| Host coverage | `python3 tools/vanguard/vanguard.py coverage . build` | `PASS` (`98.7%` lines, `99.6%` functions, `88.4%` branches) |
| Sanitisers and fuzz | `python3 tools/vanguard/vanguard.py sanitisers . build` | `PASS` (`5` fuzz targets, `5` `ASan`/`UBSan` suites) |
| `SysML` and proofs | `python3 tools/vanguard/vanguard.py sysml-verify . build` | `PASS` (`22` `Z3`, `1` `TLA+`, `10` `ESBMC`, `27` matrix gates) |
