# Phase 002: Client Session Isolation, Input Focus, and Shortcut Broker

[Back to Plan Index](../PLAN.md) | Previous: [Phase 001](./phase-001.MD) | Next: [Phase 003](./phase-003.MD)

## Metadata

| Field | Value |
| :--- | :--- |
| Phase | `002` |
| Title | Client Session Isolation, Input Focus, and Shortcut Broker |
| Covered Regions | `R2` |
| Prerequisite Phases | `001` |
| Assigned Leaf Requirements | `REQ-DS-002-01`, `REQ-DS-002-02`, `REQ-DS-002-03`, `REQ-DS-002-04`, `REQ-DS-002-05`, `REQ-DS-002-06`, `REQ-DS-002-07` |
| Status | `COMPLETED` |

## Objective

This phase builds the `isolation` module enforcing unforgeable capability descriptors, cross-client surface confidentiality, exclusive single-surface raw input focus, and brokered global shortcuts. It extends `DisplayProtocol.tla` with ownership-history invariants, focus exclusivity, and shortcut arbitration rules.

## Entry Criteria

- Phase `001` exit criteria pass with valid `proto` bindings and `SysML` v2 baseline models.
- `DisplayOp` encodes capability-descriptor slots and badge identifiers.
- `Z3`, `TLC`, and `ESBMC` solvers run cleanly from the configured workspace toolchain.

## Regions and Assigned Requirements

| Requirement ID | Parent | Region | Verbatim `shall` Statement | Target File | Verification |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `REQ-DS-002-01` | `REQ-DS-002` | `R2` | The protocol shall reference each object by an unforgeable capability descriptor. | `include/dreadnought/isolation/CapabilityDescriptor.hpp` | `unit`, `security`, `fuzz`, `coverage`, `Z3`, `TLA+` |
| `REQ-DS-002-02` | `REQ-DS-002` | `R2` | The protocol shall deny one client access to surfaces of another client. | `include/dreadnought/isolation/SurfaceRegistry.hpp` | `unit`, `security`, `resilience`, `coverage`, `Z3`, `TLA+` |
| `REQ-DS-002-03` | `REQ-DS-002` | `R2` | The protocol shall deliver raw input events to one focused surface at a time. | `include/dreadnought/isolation/InputFocusRouter.hpp` | `unit`, `integration`, `security`, `coverage`, `Z3`, `TLA+` |
| `REQ-DS-002-04` | `REQ-DS-002` | `R2` | The protocol shall deliver consented global shortcuts through one privileged shortcut service. | `include/dreadnought/isolation/ShortcutRegistry.hpp` | `unit`, `security`, `integration`, `coverage`, `TLA+` |
| `REQ-DS-002-05` | `REQ-DS-002` | `R2` | The protocol shall deliver shortcut activations without exposing other input events. | `include/dreadnought/isolation/ShortcutDispatcher.hpp` | `unit`, `security`, `coverage`, `Z3`, `TLA+` |
| `REQ-DS-002-06` | `REQ-DS-002` | `R2` | The protocol shall arbitrate duplicate shortcut bindings at the shortcut service. | `include/dreadnought/isolation/ShortcutArbitrator.hpp` | `unit`, `integration`, `coverage`, `Z3`, `TLA+` |
| `REQ-DS-002-07` | `REQ-DS-002` | `R2` | The input router shall clear pressed key state on the outgoing surface before transferring focus. | `include/dreadnought/isolation/FocusKeyState.hpp` | `unit`, `integration`, `resilience`, `coverage`, `ESBMC` |

## Model-First and `SysML` v2 Deliverables

Update `SysML` v2 models and formal specifications before writing `C++23` headers:

- `models/sysml/dreadnought_requirements.sysml`: Add `REQ-DS-002` and `REQ-DS-002-01`..`07` using `capability descriptor` wording aligned with `ASD-STE100`.
- `models/sysml/dreadnought_architecture.sysml`: Add `isolation` module definitions, ports, and `DAG` edges (`isolation -> proto`).
- `models/sysml/dreadnought_verification.sysml`: Bind all seven leaves to `Z3` `SMT`, `TLA+`, `ESBMC`, fuzz, and security targets.
- `verification/tla/DisplayProtocol.tla`: Add ownership-history state variable, `StealSurface` mutant, exclusive focus routing, and shortcut arbitration actions.

## Implementation Work Packages

Each leaf targets one header file and at most ten symbols inside `namespace dreadnought::isolation`. Keep functions within `<= 50` body lines, `<= 5` parameters, `<= 4` nesting levels, and `<= 12` cyclomatic complexity.

| Work Package | Requirement ID | Target File | Planned Symbols (`<= 10`) | Key Implementation Notes |
| :--- | :--- | :--- | :--- | :--- |
| `WP-002-01` | `REQ-DS-002-01` | `include/dreadnought/isolation/CapabilityDescriptor.hpp` | `CapabilityDescriptor`, `ObjectKind`, `RightsMask`, `attenuateRights`, `validateDescriptor` | Enforce monotonic rights attenuation and non-zero generation tags. Add `@satisfies REQ-DS-002-01`. |
| `WP-002-02` | `REQ-DS-002-02` | `include/dreadnought/isolation/SurfaceRegistry.hpp` | `SurfaceRegistry`, `SurfaceEntry`, `SurfaceId`, `AccessResult`, `kMaxSurfaces` | Check owner badge on every surface lookup and deny cross-client access. Add `@satisfies REQ-DS-002-02`. |
| `WP-002-03` | `REQ-DS-002-03` | `include/dreadnought/isolation/InputFocusRouter.hpp` | `InputFocusRouter`, `RawInputEvent`, `InputEventKind`, `FocusDelivery` | Route raw keyboard and pointer events strictly to one focused surface. Add `@satisfies REQ-DS-002-03`. |
| `WP-002-04` | `REQ-DS-002-04` | `include/dreadnought/isolation/ShortcutRegistry.hpp` | `ShortcutRegistry`, `ShortcutBinding`, `ShortcutChord`, `ShortcutOwnerKind` | Store consented global bindings with client badge, chord, and description. Add `@satisfies REQ-DS-002-04`. |
| `WP-002-05` | `REQ-DS-002-05` | `include/dreadnought/isolation/ShortcutDispatcher.hpp` | `ShortcutDispatcher`, `ShortcutActivation`, `dispatchEvent` | Emit activation identifiers only without copying unrelated raw keystrokes. Add `@satisfies REQ-DS-002-05`. |
| `WP-002-06` | `REQ-DS-002-06` | `include/dreadnought/isolation/ShortcutArbitrator.hpp` | `ShortcutArbitrator`, `ArbitrationStatus`, `arbitrateRegistration` | Give `WM` system chords highest priority and first-registered consented clients precedence. Add `@satisfies REQ-DS-002-06`. |
| `WP-002-07` | `REQ-DS-002-07` | `include/dreadnought/isolation/FocusKeyState.hpp` | `FocusKeyState`, `KeyReleaseBatch`, `kMaxPressedKeys`, `releaseAllForFocusLoss` | Emit synthetic key-up events and clear pressed bitmaps on focus change. Add `@satisfies REQ-DS-002-07`. |

## Verification and Testing Matrix Plan

| Discipline / Gate | Target / Command | Bound Requirements | Pass Criterion |
| :--- | :--- | :--- | :--- |
| `unit` | `dreadnought_isolation_tests` | `REQ-DS-002-01`..`07` | Non-zero executed tests and zero failures. |
| `integration` | `test_input_shortcut_integration` | `REQ-DS-002-03`, `04`, `06`, `07` | Focus switches release pressed keys before routing new events. |
| `fuzz` | `fuzz_capability_descriptor` | `REQ-DS-002-01` | Zero forged descriptors accepted across mutated inputs. |
| `security` | `test_isolation_security` + `security_static` | `REQ-DS-002-01`..`05` | Cross-client reads, spoofs, and keystream leaks fail closed. |
| `resilience` | `test_isolation_faults` | `REQ-DS-002-02`, `07` | Full tables and overflowing pressed-key sets recover deterministically. |
| `coverage` | `python3 vanguard.py coverage . build` | All phase leaves | `>= 90%` lines, `>= 95%` functions, `>= 70%` branches. |
| `ste100` | `python3 vanguard.py ste100 .` | Docs, models, code | Zero style, British English, or `SI` unit violations. |
| `code-standards` | `python3 vanguard.py code-standards .` | Implementation files | Zero Clean Code or `MISRA C++:2023` violations. |
| Formal Proof (`Z3`) | `verification/smt/REQ-DS-002-{01,02,03,05,06}.py` | `REQ-DS-002-01`, `02`, `03`, `05`, `06` | Each script proves soundness `unsat`, witness `sat`, mutant `sat`. |
| Formal Proof (`TLA+`) | `verification/tla/DisplayProtocol.tla` | `REQ-DS-002-01`..`06` | `TLC` verifies ownership-history, focus, and arbitration invariants. |
| Formal Proof (`ESBMC`) | `verification/bmc/FocusKeyStateBmc.cpp` | `REQ-DS-002-07` | Zero out-of-bounds writes and failing `VANGUARD_VACUITY_PROBE`. |
| `sysml-verify` | `python3 vanguard.py sysml-verify . build` | All phase leaves | Zero orphan code and valid traceability report. |
| Commit Report | `docs/reports/commits/YYYY-MM-DD-phase-002-isolation.md` | Phase commit | Executive Summary, Mermaid and `SVG` visuals, and LaTeX maths. |

Phase `002` records phase-scoped progression notes for `smoke`, `system`, `performance`, `usability`, and `accessibility` until Phase `008` closes all `11` disciplines with zero waivers.

## Risks and Mitigations

| Risk | Impact | Mitigation |
| :--- | :--- | :--- |
| Stale descriptor slot lets a recreated surface inherit old rights. | High | Pair every slot index with a monotonic generation counter. |
| `WM` chord blocks client shortcut silently. | Medium | Return explicit `ConflictWithSystemChord` status on duplicate registration. |
| Missing key-up events leave modifiers stuck after focus change. | Medium | Clear `FocusKeyState` atomically before assigning the incoming focus target. |

## Exit Criteria Checklist

- [x] `SysML` v2 models updated and valid for all assigned requirements.
- [x] Every implementation file and top-level symbol carries `@satisfies REQ-DS-...` bindings.
- [x] All planned testing matrix gates pass with non-zero executed tests (or temporary phase progression recorded).
- [x] `ste100`, `code-standards`, and `sysml-verify` pass with exit code `0`.
- [x] Phase commit engineering report saved at `docs/reports/commits/YYYY-MM-DD-phase-002-isolation.md`.
