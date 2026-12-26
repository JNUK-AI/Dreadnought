# Phase 006: Split-Process Window Manager, Multi-Monitor Workspaces, Hybrid Layout, and `SSD` Chrome

[Back to Plan Index](../PLAN.md) | Previous: [Phase 005](./phase-005.MD) | Next: [Phase 007](./phase-007.MD)

## Metadata

| Field | Value |
| :--- | :--- |
| Phase | `006` |
| Title | Split-Process Window Manager, Multi-Monitor Workspaces, Hybrid Layout, and `SSD` Chrome |
| Covered Regions | `R6` |
| Prerequisite Phases | `002`, `005` |
| Assigned Leaf Requirements | `REQ-DS-006-01`, `REQ-DS-006-02`, `REQ-DS-006-03`, `REQ-DS-006-04`, `REQ-DS-006-05`, `REQ-DS-007-01`, `REQ-DS-007-02`, `REQ-DS-007-03`, `REQ-DS-007-04`, `REQ-DS-007-05` |
| Status | `COMPLETED` |

## Objective

This phase builds the `wm` module implementing the split-process badge-authenticated window manager keeping `wm` completely off the `60 Hz` steady-state frame path. It delivers asynchronous layout transactions, configure-ack negotiation, contiguous multi-monitor desktop layout, and hot-unplug evacuation. It also provides hybrid tiling and floating workspaces per monitor, deterministic placement, and responsive `SSD` chrome with toggleable focus modes.

## Entry Criteria

- Phases `002` and `005` exit criteria pass cleanly.
- `ResizeLatch`, `OutputRegistry`, `InputFocusRouter`, and `SubRegionArena` interfaces stand stable.
- `TLA+` model passes all Phase `005` tear-free presentation invariants.

## Regions and Assigned Requirements

| Requirement ID | Parent | Region | Verbatim `shall` Statement | Target File | Verification |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `REQ-DS-006-01` | `REQ-DS-006` | `R6` | The display server shall grant window management control to at most one badge-authenticated window manager session. | `include/dreadnought/wm/WmSessionAuthority.hpp` | `unit`, `security`, `resilience`, `coverage`, `Z3`, `TLA+` |
| `REQ-DS-006-02` | `REQ-DS-006` | `R6` | The window manager shall commit layout and focus updates asynchronously using monotonically increasing transaction serials. | `include/dreadnought/wm/LayoutTransaction.hpp` | `unit`, `integration`, `performance`, `coverage`, `Z3`, `TLA+` |
| `REQ-DS-006-03` | `REQ-DS-006` | `R6` | The protocol shall pair each surface resize proposal with a client acknowledgement serial before latching dimensions. | `include/dreadnought/wm/ConfigureNegotiator.hpp` | `unit`, `integration`, `coverage`, `Z3`, `TLA+` |
| `REQ-DS-006-04` | `REQ-DS-006` | `R6` | The output layout manager shall arrange active monitors into a contiguous non-overlapping desktop coordinate graph. | `include/dreadnought/wm/OutputLayoutGraph.hpp` | `unit`, `integration`, `coverage`, `Z3` |
| `REQ-DS-006-05` | `REQ-DS-006` | `R6` | The window manager shall migrate workspaces and surfaces from a disconnected monitor onto an active surviving output. | `include/dreadnought/wm/OutputEvacuation.hpp` | `unit`, `integration`, `resilience`, `system`, `coverage`, `Z3`, `TLA+` |
| `REQ-DS-007-01` | `REQ-DS-007` | `R6` | The workspace layout engine shall partition tiled surfaces deterministically while maintaining an ordered floating surface layer. | `include/dreadnought/wm/HybridWorkspaceTree.hpp` | `unit`, `integration`, `performance`, `coverage`, `ESBMC` |
| `REQ-DS-007-02` | `REQ-DS-007` | `R6` | The workspace router shall switch active workspaces independently on each connected monitor without disturbing other outputs. | `include/dreadnought/wm/MonitorWorkspaceMap.hpp` | `unit`, `integration`, `system`, `coverage`, `Z3` |
| `REQ-DS-007-03` | `REQ-DS-007` | `R6` | The placement policy shall reject unprivileged client global coordinate requests while restoring saved workspace placements deterministically. | `include/dreadnought/wm/PlacementPolicy.hpp` | `unit`, `security`, `integration`, `coverage`, `Z3` |
| `REQ-DS-007-04` | `REQ-DS-007` | `R6` | The decoration renderer shall draw server-side borders and titlebar controls that remain responsive when clients freeze. | `include/dreadnought/wm/SsdRenderer.hpp` | `unit`, `integration`, `resilience`, `system`, `coverage` |
| `REQ-DS-007-05` | `REQ-DS-007` | `R6` | The window manager shall apply server-side decorations by default unless a surface negotiates a borderless or fullscreen role. | `include/dreadnought/wm/SurfaceRolePolicy.hpp` | `unit`, `integration`, `coverage`, `Z3` |

## Model-First and `SysML` v2 Deliverables

Update `SysML` v2 models and formal specifications before writing `C++23` headers:

- `models/sysml/dreadnought_requirements.sysml`: Add `REQ-DS-006`, `REQ-DS-007`, and all ten leaf requirements.
- `models/sysml/dreadnought_architecture.sysml`: Add `wm` module definitions and `DAG` edges (`wm -> proto, colour, isolation, transport, driver, compositor`).
- `models/sysml/dreadnought_verification.sysml`: Bind all ten leaves to `Z3` `SMT`, `TLA+`, `ESBMC`, security, resilience, and system targets.
- `verification/tla/DisplayProtocol.tla`: Add exclusive `wm` session authority, monotonic layout serials, configure-ack transitions, and monitor evacuation actions.

## Implementation Work Packages

Each leaf targets one header file and at most ten symbols inside `namespace dreadnought::wm`. Keep functions within `<= 50` body lines, `<= 5` parameters, `<= 4` nesting levels, and `<= 12` cyclomatic complexity.

| Work Package | Requirement ID | Target File | Planned Symbols (`<= 10`) | Key Implementation Notes |
| :--- | :--- | :--- | :--- | :--- |
| `WP-006-01` | `REQ-DS-006-01` | `include/dreadnought/wm/WmSessionAuthority.hpp` | `WmSessionAuthority`, `WmAttachResult`, `attachWmSession`, `detachWmSession` | Admit at most one active `wm` matching the immutable `wm` badge. Add `@satisfies REQ-DS-006-01`. |
| `WP-006-02` | `REQ-DS-006-02` | `include/dreadnought/wm/LayoutTransaction.hpp` | `LayoutTransaction`, `LayoutOp`, `TransactionSerial`, `validateMonotonicSerial` | Reject stale or replayed serials without blocking steady-state client frames. Add `@satisfies REQ-DS-006-02`. |
| `WP-006-03` | `REQ-DS-006-03` | `include/dreadnought/wm/ConfigureNegotiator.hpp` | `ConfigureNegotiator`, `ConfigureProposal`, `AckConfigureEvent`, `FocusPolicyMode` | Track pending resize serials and toggle click-to-focus or focus-follows-pointer. Add `@satisfies REQ-DS-006-03`. |
| `WP-006-04` | `REQ-DS-006-04` | `include/dreadnought/wm/OutputLayoutGraph.hpp` | `OutputLayoutGraph`, `OutputPlacement`, `validateContiguousLayout` | Guarantee zero overlap and contiguous edges across active monitors. Add `@satisfies REQ-DS-006-04`. |
| `WP-006-05` | `REQ-DS-006-05` | `include/dreadnought/wm/OutputEvacuation.hpp` | `OutputEvacuation`, `EvacuationReport`, `evacuateDisconnectedOutput` | Move orphaned workspaces and windows onto surviving heads with clamped bounds. Add `@satisfies REQ-DS-006-05`. |
| `WP-006-06` | `REQ-DS-007-01` | `include/dreadnought/wm/HybridWorkspaceTree.hpp` | `HybridWorkspaceTree`, `TileNode`, `FloatingLayer`, `computeLayout` | Partition tiled binary splits cleanly above or below z-ordered floating layers. Add `@satisfies REQ-DS-007-01`. |
| `WP-006-07` | `REQ-DS-007-02` | `include/dreadnought/wm/MonitorWorkspaceMap.hpp` | `MonitorWorkspaceMap`, `WorkspaceId`, `switchMonitorWorkspace` | Switch active workspace per monitor independently with zero cross-head churn. Add `@satisfies REQ-DS-007-02`. |
| `WP-006-08` | `REQ-DS-007-03` | `include/dreadnought/wm/PlacementPolicy.hpp` | `PlacementPolicy`, `SavedPlacement`, `resolveInitialGeometry` | Deny client global warp requests while restoring saved workspace placements. Add `@satisfies REQ-DS-007-03`. |
| `WP-006-09` | `REQ-DS-007-04` | `include/dreadnought/wm/SsdRenderer.hpp` | `SsdRenderer`, `SsdChromeMetrics`, `SsdButtonKind`, `renderDecorationSlice` | Render uniform `SSD` frames in sub-region arenas independently of client loops. Add `@satisfies REQ-DS-007-04`. |
| `WP-006-10` | `REQ-DS-007-05` | `include/dreadnought/wm/SurfaceRolePolicy.hpp` | `SurfaceRolePolicy`, `SurfaceRole`, `resolveDecorationMode` | Default to `SSD` chrome unless borderless, popup, or fullscreen role applies. Add `@satisfies REQ-DS-007-05`. |

## Verification and Testing Matrix Plan

| Discipline / Gate | Target / Command | Bound Requirements | Pass Criterion |
| :--- | :--- | :--- | :--- |
| `unit` | `dreadnought_wm_tests` | `REQ-DS-006-01`..`05`, `REQ-DS-007-01`..`05` | Non-zero executed tests and zero failures. |
| `integration` | `test_wm_compositor_integration` | `REQ-DS-006-02`..`05`, `REQ-DS-007-01`..`05` | Layout commits drive `ResizeLatch` and `SSD` redraws cleanly. |
| `system` | `test_multimonitor_workspace_e2e` | `REQ-DS-006-05`, `REQ-DS-007-02`, `04` | Hot-unplug migrates windows cleanly and `SSD` closes frozen clients. |
| `performance` | `bench_wm_layout_recompute` | `REQ-DS-006-02`, `REQ-DS-007-01` | Re-tiling `64` surfaces completes well inside `16.6 ms` with zero hot-path `wm` hops. |
| `security` | `test_wm_authority_and_placement` | `REQ-DS-006-01`, `REQ-DS-007-03` | Rival `wm` attaches and client global self-warps fail closed. |
| `resilience` | `test_wm_unplug_and_frozen_client` | `REQ-DS-006-01`, `05`, `REQ-DS-007-04` | Zero stranded windows after monitor removal or client hang. |
| `coverage` | `python3 vanguard.py coverage . build` | All phase leaves | `>= 90%` lines, `>= 95%` functions, `>= 70%` branches. |
| `ste100` | `python3 vanguard.py ste100 .` | Docs, models, code | Zero style, British English, or `SI` unit violations. |
| `code-standards` | `python3 vanguard.py code-standards .` | Implementation files | Zero Clean Code or `MISRA C++:2023` violations. |
| Formal Proof (`Z3`) | `verification/smt/REQ-DS-006-{01..05}.py`, `REQ-DS-007-{02,03,05}.py` | Eight stateful `wm` leaves | Soundness `unsat`, witness `sat`, relaxed mutant `sat`. |
| Formal Proof (`TLA+`) | `verification/tla/DisplayProtocol.tla` | `REQ-DS-006-01`, `02`, `03`, `05` | `TLC` proves single `wm`, monotonic serials, and safe evacuation. |
| Formal Proof (`ESBMC`) | `verification/bmc/HybridWorkspaceTreeBmc.cpp` | `REQ-DS-007-01` | Zero tree-depth or array bounds violations and failing vacuity probe. |
| `sysml-verify` | `python3 vanguard.py sysml-verify . build` | All phase leaves | Zero orphan code and valid proof summaries. |
| Commit Report | `docs/reports/commits/YYYY-MM-DD-phase-006-wm.md` | Phase commit | Executive Summary, Mermaid and `SVG` visuals, and LaTeX maths. |

Phase `006` records phase-scoped progression notes for `smoke`, `fuzz`, `usability`, and `accessibility` until Phase `008` closes all `11` disciplines with zero waivers.

## Risks and Mitigations

| Risk | Impact | Mitigation |
| :--- | :--- | :--- |
| Simultaneous hot-unplug of all monitors leaves zero targets. | High | Park detached surfaces in a headless survival bucket until reconnect. |
| Deep binary split trees exceed stack bounds on small tiles. | Medium | Enforce static node cap and minimum tile pixel size in `HybridWorkspaceTree`. |
| Client ignores `SSD` negotiation to spoof system chrome. | Medium | Require `SurfaceRolePolicy` validation before suppressing `SSD` borders. |

## Exit Criteria Checklist

- [x] `SysML` v2 models updated and valid for all assigned requirements.
- [x] Every implementation file and top-level symbol carries `@satisfies REQ-DS-...` bindings.
- [x] All planned testing matrix gates pass with non-zero executed tests (or temporary phase progression recorded).
- [x] `ste100`, `code-standards`, and `sysml-verify` pass with exit code `0`.
- [x] Phase commit engineering report saved at `docs/reports/commits/YYYY-MM-DD-phase-006-wm.md`.
