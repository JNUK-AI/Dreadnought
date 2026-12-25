# Phase 004: Colour Management, Linear Blending, and Per-Output Calibration

[Back to Plan Index](../PLAN.md) | Previous: [Phase 003](./phase-003.MD) | Next: [Phase 005](./phase-005.MD)

## Metadata

| Field | Value |
| :--- | :--- |
| Phase | `004` |
| Title | Colour Management, Linear Blending, and Per-Output Calibration |
| Covered Regions | `R1` |
| Prerequisite Phases | `001`, `002`, `003` |
| Assigned Leaf Requirements | `REQ-DS-001-01`, `REQ-DS-001-02`, `REQ-DS-001-03`, `REQ-DS-001-04`, `REQ-DS-001-05`, `REQ-DS-001-06`, `REQ-DS-001-07` |
| Status | `COMPLETED` |

## Objective

This phase builds the `colour` and `calibrator` modules covering per-surface colour spaces, legacy `sRGB` fallback tagging, and `8`-bit and `10`-bit linear blending. It adds dirty-tile post-compositing calibration, boot-default identity tables with live in-session overrides, and independent per-output calibration bindings. It restricts table mutation strictly to one badge-authenticated `displaycal` service.

## Entry Criteria

- Phases `001`, `002`, and `003` exit criteria pass cleanly.
- `OutputRegistry` and `DamageAccumulator` interfaces stand stable for per-output tile passes.
- `Z3` `SMT`, `TLC`, and `ESBMC` solvers run cleanly inside resource caps.

## Regions and Assigned Requirements

| Requirement ID | Parent | Region | Verbatim `shall` Statement | Target File | Verification |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `REQ-DS-001-01` | `REQ-DS-001` | `R1` | The protocol shall assign exactly one colour space to each surface. | `include/dreadnought/colour/ColourSpace.hpp` | `unit`, `integration`, `coverage`, `Z3`, `TLA+` |
| `REQ-DS-001-02` | `REQ-DS-001` | `R1` | The compositor shall apply display calibration to each dirty composited tile before scanout. | `include/dreadnought/colour/CalibrationPipeline.hpp` | `unit`, `system`, `performance`, `coverage`, `Z3`, `TLA+` |
| `REQ-DS-001-03` | `REQ-DS-001` | `R1` | The protocol shall restrict calibration table loading to one authenticated service. | `include/dreadnought/calibrator/CalibrationAuthority.hpp` | `unit`, `security`, `resilience`, `coverage`, `Z3`, `TLA+` |
| `REQ-DS-001-04` | `REQ-DS-001` | `R1` | The protocol shall assign the default sRGB colour space to untagged client surfaces. | `include/dreadnought/colour/LegacyColourFallback.hpp` | `unit`, `integration`, `coverage`, `Z3` |
| `REQ-DS-001-05` | `REQ-DS-001` | `R1` | The colour pipeline shall convert 8-bit and 10-bit surface pixels into linear light before blending. | `include/dreadnought/colour/PixelEncoding.hpp` | `unit`, `fuzz`, `coverage`, `ESBMC` |
| `REQ-DS-001-06` | `REQ-DS-001` | `R1` | The calibration table store shall load a default identity table at startup and accept live in-session replacements. | `include/dreadnought/calibrator/CalibrationTableStore.hpp` | `unit`, `integration`, `system`, `coverage`, `Z3`, `TLA+` |
| `REQ-DS-001-07` | `REQ-DS-001` | `R1` | The calibration table store shall bind independent calibration tables to each connected display output. | `include/dreadnought/calibrator/OutputCalibrationMap.hpp` | `unit`, `integration`, `coverage`, `Z3` |

## Model-First and `SysML` v2 Deliverables

Update `SysML` v2 models and formal specifications before writing `C++23` headers:

- `models/sysml/dreadnought_requirements.sysml`: Add `REQ-DS-001` and `REQ-DS-001-01`..`07`, including legacy `sRGB` and live-override rules.
- `models/sysml/dreadnought_architecture.sysml`: Add `colour` and `calibrator` module definitions and `DAG` edges (`colour -> proto`, `calibrator -> proto, colour, isolation`).
- `models/sysml/dreadnought_verification.sysml`: Bind all seven leaves to `Z3` `SMT`, `TLA+`, `ESBMC`, performance, and security checks.
- `verification/tla/DisplayProtocol.tla`: Initialise `calibration` with a boot-identity table and allow repeated live in-session `LoadCalibration` updates.

## Implementation Work Packages

Each leaf targets one header file and at most ten symbols inside `namespace dreadnought::colour` or `namespace dreadnought::calibrator`. Keep functions within `<= 50` body lines, `<= 5` parameters, `<= 4` nesting levels, and `<= 12` cyclomatic complexity.

| Work Package | Requirement ID | Target File | Planned Symbols (`<= 10`) | Key Implementation Notes |
| :--- | :--- | :--- | :--- | :--- |
| `WP-004-01` | `REQ-DS-001-01` | `include/dreadnought/colour/ColourSpace.hpp` | `ColourSpaceId`, `ColourPrimaries`, `TransferFunction`, `ColourSpaceDescriptor`, `isValidColourSpace` | Represent `sRGB`, `DisplayP3`, `Rec2020`, and linear spaces uniquely. Add `@satisfies REQ-DS-001-01`. |
| `WP-004-02` | `REQ-DS-001-02` | `include/dreadnought/colour/CalibrationPipeline.hpp` | `CalibrationPipeline`, `CalibrationLut`, `applyTileCalibration` | Apply `1D` `VCGT` and `3D` `LUT` transforms to dirty `64x64` tiles before scanout. Add `@satisfies REQ-DS-001-02`. |
| `WP-004-03` | `REQ-DS-001-03` | `include/dreadnought/calibrator/CalibrationAuthority.hpp` | `CalibrationAuthority`, `CalibratorDecision`, `authoriseTableUpdate` | Check immutable `displaycal` badge and reject unprivileged callers fail closed. Add `@satisfies REQ-DS-001-03`. |
| `WP-004-04` | `REQ-DS-001-04` | `include/dreadnought/colour/LegacyColourFallback.hpp` | `resolveSurfaceColourSpace`, `kDefaultLegacyColourSpace` | Tag surfaces lacking explicit colour metadata with `IEC 61966-2-1` `sRGB`. Add `@satisfies REQ-DS-001-04`. |
| `WP-004-05` | `REQ-DS-001-05` | `include/dreadnought/colour/PixelEncoding.hpp` | `PixelEncodingKind`, `LinearRgba`, `decodeToLinear`, `encodeFromLinear` | Support `A8R8G8B8` and `A2R10G10B10` (`32`-bit) with clamped linear-light blending. Add `@satisfies REQ-DS-001-05`. |
| `WP-004-06` | `REQ-DS-001-06` | `include/dreadnought/calibrator/CalibrationTableStore.hpp` | `CalibrationTableStore`, `TableGeneration`, `makeIdentityTable`, `replaceTable` | Boot with verified identity table and swap generations atomically mid-session. Add `@satisfies REQ-DS-001-06`. |
| `WP-004-07` | `REQ-DS-001-07` | `include/dreadnought/calibrator/OutputCalibrationMap.hpp` | `OutputCalibrationMap`, `lookupOutputTable`, `bindOutputTable`, `clearOutputTable` | Bind isolated calibration tables per connected output identifier (`1..8`). Add `@satisfies REQ-DS-001-07`. |

## Verification and Testing Matrix Plan

| Discipline / Gate | Target / Command | Bound Requirements | Pass Criterion |
| :--- | :--- | :--- | :--- |
| `unit` | `dreadnought_colour_tests`, `dreadnought_calibrator_tests` | `REQ-DS-001-01`..`07` | Non-zero executed tests and zero failures. |
| `integration` | `test_colour_output_integration` | `REQ-DS-001-01`, `04`, `06`, `07` | Updating output `A` leaves output `B` table unchanged. |
| `system` | `test_live_calibration_override` | `REQ-DS-001-02`, `06` | Boot identity scans out immediately and live replacement takes effect. |
| `fuzz` | `fuzz_pixel_encoding` | `REQ-DS-001-05` | Zero `NaN`, infinity, or out-of-range channel outputs. |
| `performance` | `bench_tile_calibration` | `REQ-DS-001-02` | `1080p` full-frame and `3840x2160` `25%` dirty tiles stay `<= 16.6 ms`. |
| `security` | `test_calibrator_badge_denial` | `REQ-DS-001-03` | Non-calibrator badges fail closed with zero table changes. |
| `resilience` | `test_calibrator_faults` | `REQ-DS-001-03` | Corrupt or truncated table payloads retain previous active table. |
| `coverage` | `python3 vanguard.py coverage . build` | All phase leaves | `>= 90%` lines, `>= 95%` functions, `>= 70%` branches. |
| `ste100` | `python3 vanguard.py ste100 .` | Docs, models, code | Zero style, British English, or `SI` unit violations. |
| `code-standards` | `python3 vanguard.py code-standards .` | Implementation files | Zero Clean Code or `MISRA C++:2023` violations. |
| Formal Proof (`Z3`) | `verification/smt/REQ-DS-001-{01,02,03,04,06,07}.py` | `REQ-DS-001-01`..`04`, `06`, `07` | Soundness `unsat`, witness `sat`, relaxed mutant `sat`. |
| Formal Proof (`TLA+`) | `verification/tla/DisplayProtocol.tla` | `REQ-DS-001-01`, `02`, `03`, `06` | `TLC` proves calibration precedes scanout across repeated updates. |
| Formal Proof (`ESBMC`) | `verification/bmc/PixelEncodingBmc.cpp` | `REQ-DS-001-05` | Zero bounds or shift UB and failing `VANGUARD_VACUITY_PROBE`. |
| `sysml-verify` | `python3 vanguard.py sysml-verify . build` | All phase leaves | Zero orphan code and valid proof summaries. |
| Commit Report | `docs/reports/commits/YYYY-MM-DD-phase-004-colour.md` | Phase commit | Executive Summary, Mermaid and `SVG` visuals, and LaTeX maths. |

Phase `004` records phase-scoped progression notes for `smoke`, `usability`, and `accessibility` until Phase `008` closes all `11` disciplines with zero waivers.

## Risks and Mitigations

| Risk | Impact | Mitigation |
| :--- | :--- | :--- |
| Full-frame software `3D` `LUT` exceeds `16.6 ms` at `3840x2160`. | High | Restrict calibration passes strictly to dirty `64x64` tiles with precomputed `1D` tables. |
| Mid-frame table swap mixes old and new colours on one output. | Medium | Snapshot the active `TableGeneration` once per output frame before compositing. |
| Unauthenticated clients overwrite monitor calibration. | High | Require `CalibrationAuthority` badge verification before calling `replaceTable`. |

## Exit Criteria Checklist

- [x] `SysML` v2 models updated and valid for all assigned requirements.
- [x] Every implementation file and top-level symbol carries `@satisfies REQ-DS-...` bindings.
- [x] All planned testing matrix gates pass with non-zero executed tests (or temporary phase progression recorded).
- [x] `ste100`, `code-standards`, and `sysml-verify` pass with exit code `0`.
- [x] Phase commit engineering report saved at `docs/reports/commits/YYYY-MM-DD-phase-004-colour.md`.
