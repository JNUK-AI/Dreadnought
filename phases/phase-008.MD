# Phase 008: Accessibility, Operator Diagnostics, Conformance Suite, and Zero-Waiver Release

[Back to Plan Index](../PLAN.md) | Previous: [Phase 007](./phase-007.MD) | Next: None

## Metadata

| Field | Value |
| :--- | :--- |
| Phase | `008` |
| Title | Accessibility, Operator Diagnostics, Conformance Suite, and Zero-Waiver Release |
| Covered Regions | `R8`, `R4` |
| Prerequisite Phases | `007` |
| Assigned Leaf Requirements | `REQ-DS-009-01`, `REQ-DS-009-02`, `REQ-DS-009-03`, `REQ-DS-009-04`, `REQ-DS-004-04` |
| Status | `COMPLETED` |

## Objective

This final phase builds the `a11y` and `conformance` modules for keyboard-only window control, high-contrast zero-animation `SSD` themes, and semantic surface trees. It adds plain-text British English `CLI` diagnostics and the `displayconf` conformance runner. It closes all `11` `Vanguard` testing disciplines with zero waivers and prepares `Dreadnought` for `VictoriOS` `userspace/` mounting.

## Entry Criteria

- Phases `001` through `007` exit criteria pass cleanly.
- All `48` earlier leaf requirements carry verified `SysML` v2 traces and passing formal proofs.
- Full-stack host simulator executes multi-monitor `display`, `wm`, and `displaycal` workflows deterministically.

## Regions and Assigned Requirements

| Requirement ID | Parent | Region | Verbatim `shall` Statement | Target File | Verification |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `REQ-DS-009-01` | `REQ-DS-009` | `R8` | The window manager shall execute focus traversal, workspace switching, surface movement, and resizing through keyboard commands without pointer input. | `include/dreadnought/a11y/KeyboardNavigator.hpp` | `accessibility`, `usability`, `unit`, `system`, `coverage` |
| `REQ-DS-009-02` | `REQ-DS-009` | `R8` | The decoration theme engine shall support high-contrast server-side borders and instant zero-animation layout transitions. | `include/dreadnought/a11y/AccessibleTheme.hpp` | `accessibility`, `unit`, `integration`, `coverage`, `Z3` |
| `REQ-DS-009-03` | `REQ-DS-009` | `R8` | The accessibility broker shall expose surface roles, titles, and logical bounds to authorised readers without exposing pixel buffers. | `include/dreadnought/a11y/SemanticSurfaceTree.hpp` | `accessibility`, `security`, `unit`, `coverage`, `Z3` |
| `REQ-DS-009-04` | `REQ-DS-009` | `R8` | The operator control utility shall emit plain-text British English diagnostics respecting monochrome environment flags and deterministic exit codes. | `include/dreadnought/a11y/OperatorDiagnostics.hpp` | `usability`, `accessibility`, `smoke`, `unit`, `coverage` |
| `REQ-DS-004-04` | `REQ-DS-004` | `R4` | The project shall provide a conformance test suite for independent implementations. | `include/dreadnought/conformance/ConformanceRunner.hpp` | `system`, `integration`, `smoke`, `coverage` |

## Model-First and `SysML` v2 Deliverables

Update `SysML` v2 models and release verification records before adding final `C++23` headers:

- `models/sysml/dreadnought_requirements.sysml`: Add `REQ-DS-009`, `REQ-DS-009-01`..`04`, and `REQ-DS-004-04`.
- `models/sysml/dreadnought_architecture.sysml`: Add `a11y` and `conformance` module definitions closing the `11`-module acyclic `DAG`.
- `models/sysml/dreadnought_verification.sysml`: Close all `53` leaf traces with zero waivers across all `11` disciplines.
- `verification/TCB.md`: Finalise the minimal `TCB` audit proving `0 B` `Ring-0` kernel growth.

## Implementation Work Packages

Each leaf targets one header file and at most ten symbols inside `namespace dreadnought::a11y` or `namespace dreadnought::conformance`. Keep functions within `<= 50` body lines, `<= 5` parameters, `<= 4` nesting levels, and `<= 12` cyclomatic complexity.

| Work Package | Requirement ID | Target File | Planned Symbols (`<= 10`) | Key Implementation Notes |
| :--- | :--- | :--- | :--- | :--- |
| `WP-008-01` | `REQ-DS-009-01` | `include/dreadnought/a11y/KeyboardNavigator.hpp` | `KeyboardNavigator`, `NavCommand`, `dispatchNavCommand` | Provide complete focus, workspace, move, and resize control without pointer input. Add `@satisfies REQ-DS-009-01`. |
| `WP-008-02` | `REQ-DS-009-02` | `include/dreadnought/a11y/AccessibleTheme.hpp` | `AccessibleTheme`, `ThemeProfile`, `contrastRatioMilli`, `kMinHighContrastMilli` | Enforce `>= 7:1` (`7000` milli-units) border contrast and zero-motion mode. Add `@satisfies REQ-DS-009-02`. |
| `WP-008-03` | `REQ-DS-009-03` | `include/dreadnought/a11y/SemanticSurfaceTree.hpp` | `SemanticSurfaceTree`, `SemanticNode`, `exportSnapshotForReader` | Export titles, roles, bounds, and focus only to authorised badges with zero pixels. Add `@satisfies REQ-DS-009-03`. |
| `WP-008-04` | `REQ-DS-009-04` | `include/dreadnought/a11y/OperatorDiagnostics.hpp` | `OperatorDiagnostics`, `DiagnosticCode`, `formatPlainDiagnostic`, `parseMonochromeEnv` | Honour `NO_COLOR=1` and `NO_COLOUR=1` with zero `ANSI` escape sequences. Add `@satisfies REQ-DS-009-04`. |
| `WP-008-05` | `REQ-DS-004-04` | `include/dreadnought/conformance/ConformanceRunner.hpp` | `ConformanceRunner`, `ConformanceCase`, `ConformanceReport`, `runAllCases` | Execute identical protocol checks on host simulator and `VictoriOS` `QEMU` targets. Add `@satisfies REQ-DS-004-04`. |

## Verification and Testing Matrix Plan

| Discipline / Gate | Target / Command | Bound Requirements | Pass Criterion |
| :--- | :--- | :--- | :--- |
| `unit` | `dreadnought_a11y_tests`, `dreadnought_conformance_tests` | `REQ-DS-009-01`..`04`, `REQ-DS-004-04` | Non-zero executed tests and zero failures. |
| `smoke` | `dreadnoughtctl --help`, `displayconf --list` | `REQ-DS-009-04`, `REQ-DS-004-04` | Exit code `0` with concise British English usage text. |
| `integration` | `test_a11y_and_conformance_integration` | `REQ-DS-009-02`, `REQ-DS-004-04` | Theme switches and conformance runner pass against live simulator. |
| `system` | `displayconf --suite all` | `REQ-DS-009-01`, `REQ-DS-004-04` | All protocol, tearing, multi-monitor, and hot-swap cases pass. |
| `security` | `test_semantic_tree_confidentiality` | `REQ-DS-009-03` | Unauthorised badges fail closed and zero pixel pointers appear. |
| `usability` | `usability_cli` (`dreadnoughtctl`) | `REQ-DS-009-01`, `04` | Deterministic exit codes and actionable British English error messages. |
| `accessibility` | `accessibility_cli` + keyboard-only suite | `REQ-DS-009-01`..`04` | Zero `ANSI` escapes under `NO_COLOR=1` and `NO_COLOUR=1`; contrast `>= 7:1`. |
| `coverage` | `python3 vanguard.py coverage . build` | All `53` leaves | `>= 90%` lines, `>= 95%` functions, `>= 70%` branches (`>= 80%`/`60%` per file). |
| `fuzz` | Full `libFuzzer` + `ASan`/`UBSan` target suite | All fuzz targets | Zero crashes or undefined behaviour across release corpus. |
| `performance` | Full `1080p` and `3840x2160` benchmark suite | All performance targets | `<= 16.6 ms` frame budget and `<= 64 MB` host `RSS`. |
| `resilience` | Full fault-injection suite | All resilience targets | Clean recovery under disconnects, hangs, and exhausted quotas. |
| `ste100` | `python3 vanguard.py ste100 .` | Docs, models, code | Zero style, British English, or `SI` unit violations. |
| `code-standards` | `python3 vanguard.py code-standards .` | Implementation files | Zero Clean Code or `MISRA C++:2023` violations. |
| Formal Proof (`Z3`) | `verification/smt/REQ-DS-009-{02,03}.py` | `REQ-DS-009-02`, `03` | Soundness `unsat`, witness `sat`, relaxed mutant `sat`. |
| `sysml-verify` | `python3 vanguard.py sysml-verify . build` | All `53` leaves | Zero orphan code, zero waivers, and green release report. |
| Commit Report | `docs/reports/commits/YYYY-MM-DD-phase-008-release.md` | Phase commit | Executive Summary, Mermaid and `SVG` visuals, and LaTeX maths. |

Phase `008` completes the `11`-discipline `Vanguard` testing matrix (`unit`, `smoke`, `integration`, `system`, `coverage`, `fuzz`, `performance`, `security`, `resilience`, `usability`, `accessibility`) with **zero waivers**.

## Risks and Mitigations

| Risk | Impact | Mitigation |
| :--- | :--- | :--- |
| Colour escape codes leak into redirected diagnostic logs. | Medium | Check `NO_COLOR`, `NO_COLOUR`, and non-terminal output before formatting text. |
| Semantic accessibility tree leaks private buffer addresses. | High | Restrict `SemanticNode` strictly to plain-text role, title, bounds, and focus fields. |
| `displayconf` diverges between Linux host and `VictoriOS` `QEMU`. | Medium | Drive both targets from identical compiled `ConformanceCase` definitions. |

## Exit Criteria Checklist

- [x] `SysML` v2 models updated and valid for all `53` leaf requirements.
- [x] Every implementation file and top-level symbol carries `@satisfies REQ-DS-...` bindings.
- [x] All `11` testing matrix disciplines pass with non-zero executed tests and zero waivers.
- [x] `ste100`, `code-standards`, and `sysml-verify` pass with exit code `0`.
- [x] Phase commit engineering report saved at `docs/reports/commits/YYYY-MM-DD-phase-008-release.md`.
