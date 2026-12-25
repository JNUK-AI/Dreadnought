# Phase 003: Bounded `IPC` Transport, Multi-Region Buffers, and Tile Damage

[Back to Plan Index](../PLAN.md) | Previous: [Phase 002](./phase-002.MD) | Next: [Phase 004](./phase-004.MD)

## Metadata

| Field | Value |
| :--- | :--- |
| Phase | `003` |
| Title | Bounded `IPC` Transport, Multi-Region Buffers, and Tile Damage |
| Covered Regions | `R3` |
| Prerequisite Phases | `001`, `002` |
| Assigned Leaf Requirements | `REQ-DS-003-01`, `REQ-DS-003-02`, `REQ-DS-003-03`, `REQ-DS-003-04`, `REQ-DS-003-05`, `REQ-DS-003-06`, `REQ-DS-003-07` |
| Status | `COMPLETED` |

## Objective

This phase builds the `transport` module supporting bounded per-frame `IPC` commits and multi-region pixel buffers for `1920x1080` and `3840x2160` (`4K`) frames. It also adds sub-region arenas, region quotas, and `64x64` pixel dirty-tile damage coalescing. It documents the untouched `VictoriOS` kernel limits (`4194304 B` per region, `64` system regions) in `assumptions.sysml` and `TCB.md`.

## Entry Criteria

- Phases `001` and `002` exit criteria pass cleanly.
- `VictoriOS` `SharedRegion.hpp` caps (`kMaxSharedRegionPages = 1024`, `kMaxSharedRegions = 64`) stand confirmed.
- `proto` and `isolation` modules compile cleanly under `ASan`/`UBSan`.

## Regions and Assigned Requirements

| Requirement ID | Parent | Region | Verbatim `shall` Statement | Target File | Verification |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `REQ-DS-003-01` | `REQ-DS-003` | `R3` | The protocol shall batch drawing commands once per frame. | `include/dreadnought/transport/FrameBatch.hpp` | `unit`, `performance`, `coverage`, `TLA+` |
| `REQ-DS-003-02` | `REQ-DS-003` | `R3` | The protocol shall transfer pixel buffers through shared memory. | `include/dreadnought/transport/SharedBuffer.hpp` | `unit`, `integration`, `performance`, `coverage`, `ESBMC` |
| `REQ-DS-003-03` | `REQ-DS-003` | `R3` | The protocol shall carry control messages over one capability-checked inter-process communication endpoint. | `include/dreadnought/transport/ControlEndpoint.hpp` | `unit`, `integration`, `resilience`, `coverage` |
| `REQ-DS-003-04` | `REQ-DS-003` | `R3` | The buffer allocator shall compose surface frames from at most 16 shared-memory segments of at most 4194304 B each. | `include/dreadnought/transport/MultiRegionBuffer.hpp` | `unit`, `integration`, `performance`, `coverage`, `Z3`, `ESBMC` |
| `REQ-DS-003-05` | `REQ-DS-003` | `R3` | The buffer arena shall pack multiple small surface slices within one shared-memory region using aligned byte offsets. | `include/dreadnought/transport/SubRegionArena.hpp` | `unit`, `fuzz`, `coverage`, `ESBMC` |
| `REQ-DS-003-06` | `REQ-DS-003` | `R3` | The display server shall enforce a 48-region total display cap and a configurable per-client shared-region quota. | `include/dreadnought/transport/RegionQuotaTracker.hpp` | `unit`, `security`, `resilience`, `coverage`, `Z3` |
| `REQ-DS-003-07` | `REQ-DS-003` | `R3` | The frame batcher shall coalesce surface updates into at most 32 tile-aligned 64x64 pixel damage rectangles per submission. | `include/dreadnought/transport/DamageAccumulator.hpp` | `unit`, `performance`, `fuzz`, `coverage`, `ESBMC` |

## Model-First and `SysML` v2 Deliverables

Update `SysML` v2 models and assumptions before adding `C++23` headers:

- `models/sysml/dreadnought_requirements.sysml`: Add `REQ-DS-003` and `REQ-DS-003-01`..`07`.
- `models/sysml/dreadnought_architecture.sysml`: Add `transport` module definitions and `DAG` edges (`transport -> proto, isolation`).
- `models/sysml/verification/assumptions.sysml`: Record `4194304 B` region cap, `64`-region system pool, `48`-region display pool, and multi-region strategy.
- `models/sysml/dreadnought_verification.sysml`: Bind all seven leaves to `Z3` `SMT`, `TLA+`, `ESBMC`, fuzz, and performance targets.

## Implementation Work Packages

Each leaf targets one header file and at most ten symbols inside `namespace dreadnought::transport`. Keep functions within `<= 50` body lines, `<= 5` parameters, `<= 4` nesting levels, and `<= 12` cyclomatic complexity.

| Work Package | Requirement ID | Target File | Planned Symbols (`<= 10`) | Key Implementation Notes |
| :--- | :--- | :--- | :--- | :--- |
| `WP-003-01` | `REQ-DS-003-01` | `include/dreadnought/transport/FrameBatch.hpp` | `FrameBatch`, `BatchCommand`, `BatchCommitStatus`, `kMaxBatchCommands` | Coalesce one surface frame submission into one `IPC` commit message. Add `@satisfies REQ-DS-003-01`. |
| `WP-003-02` | `REQ-DS-003-02` | `include/dreadnought/transport/SharedBuffer.hpp` | `SharedBuffer`, `BufferAccessMode`, `PixelFormat`, `kMaxSharedRegionBytes` | Wrap shared-memory pixel views and reject out-of-bounds stride arithmetic. Add `@satisfies REQ-DS-003-02`. |
| `WP-003-03` | `REQ-DS-003-03` | `include/dreadnought/transport/ControlEndpoint.hpp` | `ControlEndpoint`, `IpcEnvelope`, `EndpointStatus`, `dispatchControlMessage` | Validate kernel-stamped `badge`, `senderTid`, `senderTgid`, and `DisplayOp`. Add `@satisfies REQ-DS-003-03`. |
| `WP-003-04` | `REQ-DS-003-04` | `include/dreadnought/transport/MultiRegionBuffer.hpp` | `MultiRegionBuffer`, `BufferSegment`, `kMaxSegmentsPerFrame`, `resolvePixelSpan` | Support `1920x1080` (`2` segments) and `3840x2160` (`9` segments) up to `67108864 B`. Add `@satisfies REQ-DS-003-04`. |
| `WP-003-05` | `REQ-DS-003-05` | `include/dreadnought/transport/SubRegionArena.hpp` | `SubRegionArena`, `ArenaSlice`, `allocateSlice`, `releaseSlice`, `kArenaAlignmentBytes` | Pack cursors, popups, and `SSD` chrome inside aligned byte offsets. Add `@satisfies REQ-DS-003-05`. |
| `WP-003-06` | `REQ-DS-003-06` | `include/dreadnought/transport/RegionQuotaTracker.hpp` | `RegionQuotaTracker`, `QuotaDecision`, `kMaxDisplayRegions`, `kDefaultClientQuota` | Reserve `16` system regions for `VFS`, `POSIX`, and networking services. Add `@satisfies REQ-DS-003-06`. |
| `WP-003-07` | `REQ-DS-003-07` | `include/dreadnought/transport/DamageAccumulator.hpp` | `DamageAccumulator`, `DamageRect`, `kDamageTilePx`, `kMaxDamageRects`, `recordRect` | Snap coordinates outward to `64x64` tiles and merge excess rectangles deterministically. Add `@satisfies REQ-DS-003-07`. |

## Verification and Testing Matrix Plan

| Discipline / Gate | Target / Command | Bound Requirements | Pass Criterion |
| :--- | :--- | :--- | :--- |
| `unit` | `dreadnought_transport_tests` | `REQ-DS-003-01`..`07` | Non-zero executed tests and zero failures. |
| `integration` | `test_ipc_multiregion_integration` | `REQ-DS-003-02`, `03`, `04` | `1080p` and `3840x2160` buffers transfer across control endpoint. |
| `fuzz` | `fuzz_arena_and_damage` | `REQ-DS-003-05`, `07` | Zero integer overflows or overlapping slice corruptions. |
| `performance` | `bench_transport_budget` | `REQ-DS-003-01`, `02`, `04`, `07` | `1` commit per surface per frame within `<= 64 MB` `RSS`. |
| `security` | `test_region_quota_exhaustion` | `REQ-DS-003-06` | Misbehaving client hits `8`-region quota without starving peers. |
| `resilience` | `test_transport_faults` | `REQ-DS-003-03`, `06` | Malformed envelopes and exhausted quotas fail closed cleanly. |
| `coverage` | `python3 vanguard.py coverage . build` | All phase leaves | `>= 90%` lines, `>= 95%` functions, `>= 70%` branches. |
| `ste100` | `python3 vanguard.py ste100 .` | Docs, models, code | Zero style, British English, or `SI` unit violations. |
| `code-standards` | `python3 vanguard.py code-standards .` | Implementation files | Zero Clean Code or `MISRA C++:2023` violations. |
| Formal Proof (`Z3`) | `verification/smt/REQ-DS-003-{04,06}.py` | `REQ-DS-003-04`, `06` | Soundness `unsat`, witness `sat`, relaxed mutant `sat`. |
| Formal Proof (`TLA+`) | `verification/tla/DisplayProtocol.tla` | `REQ-DS-003-01` | One batched frame commit transitions surface state atomically. |
| Formal Proof (`ESBMC`) | `verification/bmc/{SharedBuffer,MultiRegionBuffer,SubRegionArena,DamageAccumulator}Bmc.cpp` | `REQ-DS-003-02`, `04`, `05`, `07` | Zero bounds violations and failing `VANGUARD_VACUITY_PROBE`. |
| `sysml-verify` | `python3 vanguard.py sysml-verify . build` | All phase leaves | Zero orphan code and valid assumption links. |
| Commit Report | `docs/reports/commits/YYYY-MM-DD-phase-003-transport.md` | Phase commit | Executive Summary, Mermaid and `SVG` visuals, and LaTeX maths. |

Phase `003` records phase-scoped progression notes for `smoke`, `system`, `usability`, and `accessibility` until Phase `008` closes all `11` disciplines with zero waivers.

## Risks and Mitigations

| Risk | Impact | Mitigation |
| :--- | :--- | :--- |
| Multiple `3840x2160` windows exhaust the `48`-region display pool. | High | Enforce quotas in `RegionQuotaTracker` and pack small slices in `SubRegionArena`. |
| Unaligned stride or height overflows `uint32_t` byte offset maths. | High | Compute spans in checked `uint64_t` arithmetic verified by `ESBMC`. |
| Dense micro-invalidations exceed `32` damage rectangles. | Medium | Merge overlapping or nearest rectangles deterministically inside `DamageAccumulator`. |

## Exit Criteria Checklist

- [x] `SysML` v2 models updated and valid for all assigned requirements.
- [x] Every implementation file and top-level symbol carries `@satisfies REQ-DS-...` bindings.
- [x] All planned testing matrix gates pass with non-zero executed tests (or temporary phase progression recorded).
- [x] `ste100`, `code-standards`, and `sysml-verify` pass with exit code `0`.
- [x] Phase commit engineering report saved at `docs/reports/commits/YYYY-MM-DD-phase-003-transport.md`.
