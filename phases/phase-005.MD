# Phase 005: Tear-Free Atomic Presentation, Swapchain Leases, and Multi-Output `VBlank`

[Back to Plan Index](../PLAN.md) | Previous: [Phase 004](./phase-004.MD) | Next: [Phase 006](./phase-006.MD)

## Metadata

| Field | Value |
| :--- | :--- |
| Phase | `005` |
| Title | Tear-Free Atomic Presentation, Swapchain Leases, and Multi-Output `VBlank` |
| Covered Regions | `R5` |
| Prerequisite Phases | `003`, `004` |
| Assigned Leaf Requirements | `REQ-DS-005-01`, `REQ-DS-005-02`, `REQ-DS-005-03`, `REQ-DS-005-04`, `REQ-DS-005-05`, `REQ-DS-005-06` |
| Status | `COMPLETED` |

## Objective

This phase builds the `compositor` module to eliminate every cause of screen tearing across single-head and multi-monitor outputs. It enforces exclusive swapchain buffer leasing, off-screen backbuffer composition, and `VBlank`-only atomic flips without asynchronous tearing modes. It also enforces `100 ms`-bounded resize co-latching, independent per-output `VBlank` clocks, and multi-output tile clipping.

## Entry Criteria

- Phases `003` and `004` exit criteria pass cleanly.
- `MultiRegionBuffer`, `DamageAccumulator`, `CalibrationPipeline`, and `ScanoutBackend` interfaces stand stable.
- Host simulator supports deterministic multi-output `VBlank` clock injection.

## Regions and Assigned Requirements

| Requirement ID | Parent | Region | Verbatim `shall` Statement | Target File | Verification |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `REQ-DS-005-01` | `REQ-DS-005` | `R5` | The swapchain manager shall reject client submissions referencing any buffer locked for composition or scanout. | `include/dreadnought/compositor/SwapchainLease.hpp` | `unit`, `security`, `resilience`, `coverage`, `Z3`, `TLA+` |
| `REQ-DS-005-02` | `REQ-DS-005` | `R5` | The compositor shall blend and calibrate dirty tiles inside an off-screen backbuffer before scanout presentation. | `include/dreadnought/compositor/BackbufferCompositor.hpp` | `unit`, `integration`, `performance`, `coverage`, `ESBMC` |
| `REQ-DS-005-03` | `REQ-DS-005` | `R5` | The presentation scheduler shall commit completed backbuffers only at vertical blanking boundaries without asynchronous tearing flips. | `include/dreadnought/compositor/VBlankScheduler.hpp` | `unit`, `system`, `performance`, `coverage`, `Z3`, `TLA+` |
| `REQ-DS-005-04` | `REQ-DS-005` | `R5` | The compositor shall latch updated window decorations and acknowledged client resize buffers onto one shared frame. | `include/dreadnought/compositor/ResizeLatch.hpp` | `unit`, `integration`, `system`, `coverage`, `Z3`, `TLA+` |
| `REQ-DS-005-05` | `REQ-DS-005` | `R5` | The display server shall schedule independent backbuffers and vertical blanking clocks for each connected display output. | `include/dreadnought/compositor/OutputTimeline.hpp` | `unit`, `integration`, `performance`, `coverage`, `Z3` |
| `REQ-DS-005-06` | `REQ-DS-005` | `R5` | The compositor shall clip surfaces spanning multiple outputs into per-output dirty tiles using target output scale and calibration. | `include/dreadnought/compositor/MultiOutputClipper.hpp` | `unit`, `integration`, `system`, `coverage`, `ESBMC` |

## Model-First and `SysML` v2 Deliverables

Update `SysML` v2 models and formal specifications before writing `C++23` headers:

- `models/sysml/dreadnought_requirements.sysml`: Add `REQ-DS-005` and `REQ-DS-005-01`..`06`.
- `models/sysml/dreadnought_architecture.sysml`: Add `compositor` module definitions and `DAG` edges (`compositor -> proto, colour, isolation, calibrator, transport, driver`).
- `models/sysml/dreadnought_verification.sysml`: Bind all six leaves to `Z3` `SMT`, `TLA+`, `ESBMC`, performance, and system targets.
- `verification/tla/DisplayProtocol.tla`: Add swapchain lease state (`ClientWritable`, `CompositorLocked`, `ScanoutLocked`), `VBlank` flip transition, and resize co-latch invariants.

## Implementation Work Packages

Each leaf targets one header file and at most ten symbols inside `namespace dreadnought::compositor`. Keep functions within `<= 50` body lines, `<= 5` parameters, `<= 4` nesting levels, and `<= 12` cyclomatic complexity.

| Work Package | Requirement ID | Target File | Planned Symbols (`<= 10`) | Key Implementation Notes |
| :--- | :--- | :--- | :--- | :--- |
| `WP-005-01` | `REQ-DS-005-01` | `include/dreadnought/compositor/SwapchainLease.hpp` | `SwapchainLeaseTable`, `LeaseState`, `acquireForComposite`, `promoteToScanout`, `retireOnVBlank` | Reject double submission of locked buffers and release only after `VBlank` retirement. Add `@satisfies REQ-DS-005-01`. |
| `WP-005-02` | `REQ-DS-005-02` | `include/dreadnought/compositor/BackbufferCompositor.hpp` | `BackbufferCompositor`, `CompositedFrame`, `compositeDirtyTiles` | Blend and calibrate dirty `64x64` tiles strictly inside an off-screen backbuffer. Add `@satisfies REQ-DS-005-02`. |
| `WP-005-03` | `REQ-DS-005-03` | `include/dreadnought/compositor/VBlankScheduler.hpp` | `VBlankScheduler`, `CommitTicket`, `scheduleFlip`, `onVBlankTick` | Gate `BOCHS` virtual-`VRAM` flips or monotonic `ramfb` flushes on `VBlank` with zero `async` mode. Add `@satisfies REQ-DS-005-03`. |
| `WP-005-04` | `REQ-DS-005-04` | `include/dreadnought/compositor/ResizeLatch.hpp` | `ResizeLatch`, `LatchState`, `kHungResizeGraceMs`, `evaluateLatch` | Hold prior `(size, SSD)` frame until `ackSerial` arrives or `100 ms` grace expires. Add `@satisfies REQ-DS-005-04`. |
| `WP-005-05` | `REQ-DS-005-05` | `include/dreadnought/compositor/OutputTimeline.hpp` | `OutputTimeline`, `OutputClockState`, `advanceOutputClock` | Drive independent backbuffers and `VBlank` phases across `1..8` outputs. Add `@satisfies REQ-DS-005-05`. |
| `WP-005-06` | `REQ-DS-005-06` | `include/dreadnought/compositor/MultiOutputClipper.hpp` | `MultiOutputClipper`, `ClippedTileBatch`, `clipSurfaceToOutput` | Split spanning surfaces across mixed `DPI` and calibration heads cleanly. Add `@satisfies REQ-DS-005-06`. |

## Verification and Testing Matrix Plan

| Discipline / Gate | Target / Command | Bound Requirements | Pass Criterion |
| :--- | :--- | :--- | :--- |
| `unit` | `dreadnought_compositor_tests` | `REQ-DS-005-01`..`06` | Non-zero executed tests and zero failures. |
| `integration` | `test_tearfree_multimonitor_integration` | `REQ-DS-005-02`, `04`, `05`, `06` | Mixed `60 Hz` and `120 Hz` outputs flip independently without shear. |
| `system` | `test_vblank_no_tearing_e2e` | `REQ-DS-005-03`, `04`, `06` | Zero split-frame checksums across `1000` simulated `VBlank` ticks. |
| `performance` | `bench_compositor_frame_budget` | `REQ-DS-005-02`, `03`, `05` | `1080p` full-frame and `3840x2160` `25%` dirty tiles stay `<= 16.6 ms`. |
| `security` | `test_swapchain_overwrite_denial` | `REQ-DS-005-01` | Re-submitting an active scanout buffer returns explicit rejection. |
| `resilience` | `test_hung_resize_matte_fallback` | `REQ-DS-005-01`, `04` | Frozen client hits `100 ms` grace and latches matte padding cleanly. |
| `coverage` | `python3 vanguard.py coverage . build` | All phase leaves | `>= 90%` lines, `>= 95%` functions, `>= 70%` branches. |
| `ste100` | `python3 vanguard.py ste100 .` | Docs, models, code | Zero style, British English, or `SI` unit violations. |
| `code-standards` | `python3 vanguard.py code-standards .` | Implementation files | Zero Clean Code or `MISRA C++:2023` violations. |
| Formal Proof (`Z3`) | `verification/smt/REQ-DS-005-{01,03,04,05}.py` | `REQ-DS-005-01`, `03`, `04`, `05` | Soundness `unsat`, witness `sat`, relaxed mutant `sat`. |
| Formal Proof (`TLA+`) | `verification/tla/DisplayProtocol.tla` | `REQ-DS-005-01`, `03`, `04` | `TLC` proves zero mid-scanout buffer reuse and atomic co-latch. |
| Formal Proof (`ESBMC`) | `verification/bmc/{BackbufferCompositor,MultiOutputClipper}Bmc.cpp` | `REQ-DS-005-02`, `06` | Zero out-of-bounds tile writes and failing `VANGUARD_VACUITY_PROBE`. |
| `sysml-verify` | `python3 vanguard.py sysml-verify . build` | All phase leaves | Zero orphan code and valid proof summaries. |
| Commit Report | `docs/reports/commits/YYYY-MM-DD-phase-005-compositor.md` | Phase commit | Executive Summary, Mermaid and `SVG` visuals, and LaTeX maths. |

Phase `005` records phase-scoped progression notes for `smoke`, `fuzz`, `usability`, and `accessibility` until Phase `008` closes all `11` disciplines with zero waivers.

## Risks and Mitigations

| Risk | Impact | Mitigation |
| :--- | :--- | :--- |
| Single-buffered `ramfb` lacks hardware page-flip registers. | Medium | Execute monotonic top-to-bottom scanline blits anchored to the `VBlank` epoch. |
| Hung client stalls resize animations across the desktop. | Medium | Expire `ResizeLatch` after `100 ms` with solid matte padding instead of stretched pixels. |
| Fast secondary output waits on slow primary output. | High | Maintain separate `OutputTimeline` backbuffers and `VBlank` tickets per output. |

## Exit Criteria Checklist

- [x] `SysML` v2 models updated and valid for all assigned requirements.
- [x] Every implementation file and top-level symbol carries `@satisfies REQ-DS-...` bindings.
- [x] All planned testing matrix gates pass with non-zero executed tests (or temporary phase progression recorded).
- [x] `ste100`, `code-standards`, and `sysml-verify` pass with exit code `0`.
- [x] Phase commit engineering report saved at `docs/reports/commits/YYYY-MM-DD-phase-005-compositor.md`.
