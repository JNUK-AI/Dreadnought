# Phase 007: Crash-Isolated Supervision and Hot-Swap `WM` Continuity

[Back to Plan Index](../PLAN.md) | Previous: [Phase 006](./phase-006.MD) | Next: [Phase 008](./phase-008.MD)

## Metadata

| Field | Value |
| :--- | :--- |
| Phase | `007` |
| Title | Crash-Isolated Supervision and Hot-Swap `WM` Continuity |
| Covered Regions | `R7` |
| Prerequisite Phases | `004`, `006` |
| Assigned Leaf Requirements | `REQ-DS-008-01`, `REQ-DS-008-02`, `REQ-DS-008-03`, `REQ-DS-008-04`, `REQ-DS-008-05` |
| Status | `COMPLETED` |

## Objective

This phase builds the `supervision` module connecting `display`, `wm`, and `displaycal` to `init.elf`-compatible badge-authenticated supervision with bounded exponential-backoff restarts. Open client windows keep rendering tear-free across `wm` crashes or live `wm` hot-swaps. Orphaned resize proposals cancel cleanly, and committed calibration tables survive `displaycal` restarts.

## Entry Criteria

- Phases `004` and `006` exit criteria pass cleanly.
- `VictoriOS` `InitSupervisor` spare slots `6`, `7`, and `8` (`kMaxSupervisedServices = 8`) stand verified.
- `CalibrationTableStore`, `ResizeLatch`, and `WmSessionAuthority` interfaces stand stable.

## Regions and Assigned Requirements

| Requirement ID | Parent | Region | Verbatim `shall` Statement | Target File | Verification |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `REQ-DS-008-01` | `REQ-DS-008` | `R7` | The service supervisor adapter shall restart display, window manager, and calibrator processes using badge authentication and bounded exponential backoff. | `include/dreadnought/supervision/DisplaySupervisor.hpp` | `unit`, `resilience`, `security`, `coverage`, `Z3`, `TLA+` |
| `REQ-DS-008-02` | `REQ-DS-008` | `R7` | The display server shall preserve active client capability descriptors, shared buffers, and last-latched geometry when the window manager disconnects. | `include/dreadnought/supervision/SessionSurvivalTable.hpp` | `unit`, `resilience`, `system`, `coverage`, `Z3`, `TLA+` |
| `REQ-DS-008-03` | `REQ-DS-008` | `R7` | The display server shall cancel unacknowledged resize proposals from a disconnected window manager while keeping focus on a valid surface. | `include/dreadnought/supervision/OrphanTransactionCleaner.hpp` | `unit`, `resilience`, `integration`, `coverage`, `ESBMC` |
| `REQ-DS-008-04` | `REQ-DS-008` | `R7` | The display server shall transmit an atomic topology and surface state snapshot when a replacement window manager authenticates. | `include/dreadnought/supervision/WmSnapshotHandshake.hpp` | `unit`, `integration`, `resilience`, `system`, `coverage`, `Z3`, `TLA+` |
| `REQ-DS-008-05` | `REQ-DS-008` | `R7` | The display server shall retain the last committed per-output calibration tables across calibration service disconnects or restarts. | `include/dreadnought/supervision/CalibrationRetentionGuard.hpp` | `unit`, `resilience`, `coverage`, `Z3` |

## Model-First and `SysML` v2 Deliverables

Update `SysML` v2 models and formal specifications before writing `C++23` headers:

- `models/sysml/dreadnought_requirements.sysml`: Add `REQ-DS-008` and `REQ-DS-008-01`..`05`.
- `models/sysml/dreadnought_architecture.sysml`: Add `supervision` module definitions and `DAG` edges (`supervision -> proto, colour, isolation, calibrator, transport, driver, compositor, wm`).
- `models/sysml/dreadnought_verification.sysml`: Bind all five leaves to `Z3` `SMT`, `TLA+`, `ESBMC`, resilience, security, and system targets.
- `verification/tla/DisplayProtocol.tla`: Add `WmDisconnect`, `SupervisorRestart`, and `SnapshotReconcile` actions preserving client surface survival.

## Implementation Work Packages

Each leaf targets one header file and at most ten symbols inside `namespace dreadnought::supervision`. Keep functions within `<= 50` body lines, `<= 5` parameters, `<= 4` nesting levels, and `<= 12` cyclomatic complexity.

| Work Package | Requirement ID | Target File | Planned Symbols (`<= 10`) | Key Implementation Notes |
| :--- | :--- | :--- | :--- | :--- |
| `WP-007-01` | `REQ-DS-008-01` | `include/dreadnought/supervision/DisplaySupervisor.hpp` | `DisplaySupervisor`, `SupervisedRole`, `RestartSchedule`, `kBaseBackoffMs`, `kMaxBackoffShift` | Map `display`, `wm`, and `displaycal` to slots `6..8` with `100 ms` base backoff. Add `@satisfies REQ-DS-008-01`. |
| `WP-007-02` | `REQ-DS-008-02` | `include/dreadnought/supervision/SessionSurvivalTable.hpp` | `SessionSurvivalTable`, `SurvivingSurfaceRecord`, `preserveOnWmDisconnect` | Retain descriptors, shared buffers, and last-latched bounds across `wm` exit. Add `@satisfies REQ-DS-008-02`. |
| `WP-007-03` | `REQ-DS-008-03` | `include/dreadnought/supervision/OrphanTransactionCleaner.hpp` | `OrphanTransactionCleaner`, `CleanupSummary`, `reconcileAfterWmExit` | Cancel pending configure serials and re-anchor focus to a valid live surface. Add `@satisfies REQ-DS-008-03`. |
| `WP-007-04` | `REQ-DS-008-04` | `include/dreadnought/supervision/WmSnapshotHandshake.hpp` | `WmSnapshotHandshake`, `SessionSnapshot`, `beginSnapshot`, `commitAdoption` | Deliver atomic topology and surface inventory to replacement `wm` instances. Add `@satisfies REQ-DS-008-04`. |
| `WP-007-05` | `REQ-DS-008-05` | `include/dreadnought/supervision/CalibrationRetentionGuard.hpp` | `CalibrationRetentionGuard`, `retainOnCalibratorExit` | Pin active per-output calibration generations across `displaycal` restarts. Add `@satisfies REQ-DS-008-05`. |

## Verification and Testing Matrix Plan

| Discipline / Gate | Target / Command | Bound Requirements | Pass Criterion |
| :--- | :--- | :--- | :--- |
| `unit` | `dreadnought_supervision_tests` | `REQ-DS-008-01`..`05` | Non-zero executed tests and zero failures. |
| `integration` | `test_wm_hotswap_integration` | `REQ-DS-008-03`, `04` | Replacement `wm` adopts all live surfaces with zero stale serials. |
| `system` | `test_wm_crash_survival_e2e` | `REQ-DS-008-02`, `04` | Simulated `wm` kill and restart preserves `60 Hz` tear-free frames. |
| `security` | `test_supervisor_badge_auth` | `REQ-DS-008-01` | Unauthenticated restart commands fail closed with zero state change. |
| `resilience` | `test_restart_backoff_and_retention` | `REQ-DS-008-01`..`05` | Backoff caps at `1.6 s`, restart budget stops crash loops, tables persist. |
| `coverage` | `python3 vanguard.py coverage . build` | All phase leaves | `>= 90%` lines, `>= 95%` functions, `>= 70%` branches. |
| `ste100` | `python3 vanguard.py ste100 .` | Docs, models, code | Zero style, British English, or `SI` unit violations. |
| `code-standards` | `python3 vanguard.py code-standards .` | Implementation files | Zero Clean Code or `MISRA C++:2023` violations. |
| Formal Proof (`Z3`) | `verification/smt/REQ-DS-008-{01,02,04,05}.py` | `REQ-DS-008-01`, `02`, `04`, `05` | Soundness `unsat`, witness `sat`, relaxed mutant `sat`. |
| Formal Proof (`TLA+`) | `verification/tla/DisplayProtocol.tla` | `REQ-DS-008-01`, `02`, `04` | `TLC` proves client window survival across repeated `wm` restarts. |
| Formal Proof (`ESBMC`) | `verification/bmc/OrphanTransactionCleanerBmc.cpp` | `REQ-DS-008-03` | Zero dangling focus indices and failing `VANGUARD_VACUITY_PROBE`. |
| `sysml-verify` | `python3 vanguard.py sysml-verify . build` | All phase leaves | Zero orphan code and valid proof summaries. |
| Commit Report | `docs/reports/commits/YYYY-MM-DD-phase-007-supervision.md` | Phase commit | Executive Summary, Mermaid and `SVG` visuals, and LaTeX maths. |

Phase `007` records phase-scoped progression notes for `smoke`, `fuzz`, `performance`, `usability`, and `accessibility` until Phase `008` closes all `11` disciplines with zero waivers.

## Risks and Mitigations

| Risk | Impact | Mitigation |
| :--- | :--- | :--- |
| Crash-looping `wm` saturates `CPU` during restarts. | High | Cap exponential backoff at shift `4` (`1.6 s`) and halt in `Failed` after budget. |
| Replacement `wm` receives partial state during snapshot. | High | Seal snapshot version atomically before acknowledging `wm` activation. |
| `displaycal` restart resets monitors to raw uncalibrated output. | Medium | Retain pinned per-output table generations inside `CalibrationRetentionGuard`. |

## Exit Criteria Checklist

- [x] `SysML` v2 models updated and valid for all assigned requirements.
- [x] Every implementation file and top-level symbol carries `@satisfies REQ-DS-...` bindings.
- [x] All planned testing matrix gates pass with non-zero executed tests (or temporary phase progression recorded).
- [x] `ste100`, `code-standards`, and `sysml-verify` pass with exit code `0`.
- [x] Phase commit engineering report saved at `docs/reports/commits/YYYY-MM-DD-phase-007-supervision.md`.
