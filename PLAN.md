# Dreadnought — Multi-Phase Implementation Plan

## Metadata

| Field | Value |
| :--- | :--- |
| Project Name | `Dreadnought` |
| Slug | `dreadnought` |
| Requirement Prefix | `REQ-DS` |
| Target Profile | `cpp23` |
| Date | `2026-12-25` |
| Capture Status | `LOCKED` |
| Total Regions | `8` |
| Total Parent Requirements | `9` |
| Total Leaf Requirements | `53` |
| Total Phases | `8` |

## Concept Brief

`Dreadnought` is a formally verified `C++23` display protocol standard and split-process window management stack that replaces `X11` and monolithic `Wayland` designs. The stack pairs a minimal `Ring-3` display server and atomic tile-damage compositor (`display`) with a separate badge-authenticated window manager (`wm`) and calibration service (`displaycal`). Active client surfaces survive `wm` crashes or policy hot-swaps without visual tearing. Multi-region shared buffers and dirty-tile calibration scale from `1920x1080` to `3840x2160` (`4K`) at `60 Hz` across multi-monitor setups.

### Target Users and Runtime Environment

- **Users:** Desktop operators, application developers, and colour-critical workflows.
- **Runtime:** `VictoriOS` (`x86_64` `SMP` `Ring-3`) and Linux host executables (`dreadnought-display`, `dreadnought-wm`, `dreadnought-displaycal`, `dreadnoughtctl`, `displayconf`).

### Constraints (`SI` Units)

- `0 B` `Ring-0` `TCB` growth; all drivers, compositor, `wm`, and `displaycal` execute in `Ring-3`.
- At most `4194304 B` (`1024` pages of `4 kB`) per shared-memory region (`VictoriOS` `kMaxSharedRegionPages` stays unchanged).
- At most `16` segments per surface buffer (`67108864 B` ceiling), `48` total display regions out of `64` system regions, and an `8`-region default per-client quota.
- At most `1` batched `IPC` commit per client surface per steady-state frame (`wm` stays off the `60 Hz` hot path).
- At most `32` coalesced `64x64` pixel damage rectangles per submission, and a `100 ms` hung-client resize grace limit.
- At most `16.6 ms` (`60 Hz`) host software composition and calibration budget at `1920x1080` full-frame and `3840x2160` partial-damage (`<= 25%` dirty tiles).
- At most `64 MB` host test `RSS` during verification runs.
- `gcov` floors of `>= 90%` lines, `>= 95%` functions, and `>= 70%` branches (`>= 80%` lines and `>= 60%` branches per file).
- Zero waivers across all `11` `Vanguard` testing disciplines at final release closure.

### Explicit Non-Goals

- Zero `Ring-0` kernel edits in the baseline implementation.
- Zero `DRM`, `KMS`, or `3D` `GPU` hardware drivers in the baseline implementation.
- Zero `X11` or `Wayland` wire-compatibility shims in the baseline implementation.
- Zero ambient client window-tree snooping or unprivileged client global self-positioning.

## Regions of Effort

| Region ID | Title | Responsibility Boundary | Parent Range | Leaf Count |
| :--- | :--- | :--- | :--- | :--- |
| `R1` | Colour Management and Calibration Pipeline | Per-surface colour spaces, `sRGB` fallback, linear blending, dirty-tile calibration, and per-output tables | `REQ-DS-001` | `7` |
| `R2` | Client Isolation, Input Focus, and Shortcut Broker | Unforgeable capability descriptors, surface confidentiality, exclusive focus, shortcut arbitration, and key cleanup | `REQ-DS-002` | `7` |
| `R3` | Bounded `IPC` Transport, Multi-Region Buffers, and Damage | Control endpoint, batched commits, multi-region buffers, sub-region arenas, quotas, and tile damage | `REQ-DS-003` | `7` |
| `R4` | Verifiable Architecture, `IDL` Bindings, and Framebuffer Driver | `Ring-3` driver contract, single `IDL`, generated bindings, geometry wire format, output registry, and conformance runner | `REQ-DS-004` | `7` |
| `R5` | Tear-Free Atomic Presentation and `VBlank` Synchronisation | Swapchain leases, off-screen staging, `VBlank` flips, resize co-latch, per-output clocks, and multi-output clipping | `REQ-DS-005` | `6` |
| `R6` | Split-Process Window Manager, Multi-Monitor Workspaces, Hybrid Layout, and `SSD` Chrome | Authenticated `wm` session, async transactions, configure-ack, output graph, evacuation, tiling, workspaces, placement, and `SSD` | `REQ-DS-006`..`REQ-DS-007` | `10` |
| `R7` | Crash-Isolated Supervision and Hot-Swap `WM` Continuity | Supervised backoff restarts, client session survival, orphan serial cleanup, snapshot handshake, and calibration retention | `REQ-DS-008` | `5` |
| `R8` | Accessibility and Operator Usability Tooling | Keyboard-only navigation, accessible `SSD` theme, semantic surface tree, and plain-text `CLI` diagnostics | `REQ-DS-009` | `4` |

## Acyclic Module `DAG` (`ARCH-001`)

The `11` modules under `include/dreadnought/<module>/` obey one strict topological order. Each module includes headers only from modules placed earlier in this chain:

`proto -> colour -> isolation -> calibrator -> transport -> driver -> compositor -> wm -> supervision -> a11y -> conformance`

## Phase Dependency Graph

```mermaid
flowchart LR
    P001["Phase 001: Foundation, IDL & Driver"] --> P002["Phase 002: Isolation, Focus & Shortcuts"]
    P001 --> P003["Phase 003: IPC, Multi-Region & Damage"]
    P002 --> P003
    P001 --> P004["Phase 004: Colour & Per-Output Calibration"]
    P002 --> P004
    P003 --> P004
    P003 --> P005["Phase 005: Tear-Free VBlank Compositor"]
    P004 --> P005
    P002 --> P006["Phase 006: Split WM, Multi-Monitor & SSD"]
    P005 --> P006
    P004 --> P007["Phase 007: Supervision & WM Hot-Swap"]
    P006 --> P007
    P007 --> P008["Phase 008: Accessibility, Conformance & Release"]
```

## Phase Index

| Phase | Title | Link | Covered Regions | Assigned Requirements | Depends On |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `001` | Foundation, `SysML` Models, Wire `IDL`, and Driver Contracts | [Phase 001: Foundation, `SysML` Models, Wire `IDL`, and Driver Contracts](./phases/phase-001.MD) | `R4` | `REQ-DS-004-01`..`REQ-DS-004-03`, `REQ-DS-004-05`..`REQ-DS-004-07` (`6` leaves) | None |
| `002` | Client Session Isolation, Input Focus, and Shortcut Broker | [Phase 002: Client Session Isolation, Input Focus, and Shortcut Broker](./phases/phase-002.MD) | `R2` | `REQ-DS-002-01`..`REQ-DS-002-07` (`7` leaves) | `001` |
| `003` | Bounded `IPC` Transport, Multi-Region Buffers, and Tile Damage | [Phase 003: Bounded `IPC` Transport, Multi-Region Buffers, and Tile Damage](./phases/phase-003.MD) | `R3` | `REQ-DS-003-01`..`REQ-DS-003-07` (`7` leaves) | `001`, `002` |
| `004` | Colour Management, Linear Blending, and Per-Output Calibration | [Phase 004: Colour Management, Linear Blending, and Per-Output Calibration](./phases/phase-004.MD) | `R1` | `REQ-DS-001-01`..`REQ-DS-001-07` (`7` leaves) | `001`, `002`, `003` |
| `005` | Tear-Free Atomic Presentation, Swapchain Leases, and Multi-Output `VBlank` | [Phase 005: Tear-Free Atomic Presentation, Swapchain Leases, and Multi-Output `VBlank`](./phases/phase-005.MD) | `R5` | `REQ-DS-005-01`..`REQ-DS-005-06` (`6` leaves) | `003`, `004` |
| `006` | Split-Process Window Manager, Multi-Monitor Workspaces, Hybrid Layout, and `SSD` Chrome | [Phase 006: Split-Process Window Manager, Multi-Monitor Workspaces, Hybrid Layout, and `SSD` Chrome](./phases/phase-006.MD) | `R6` | `REQ-DS-006-01`..`REQ-DS-006-05`, `REQ-DS-007-01`..`REQ-DS-007-05` (`10` leaves) | `002`, `005` |
| `007` | Crash-Isolated Supervision and Hot-Swap `WM` Continuity | [Phase 007: Crash-Isolated Supervision and Hot-Swap `WM` Continuity](./phases/phase-007.MD) | `R7` | `REQ-DS-008-01`..`REQ-DS-008-05` (`5` leaves) | `004`, `006` |
| `008` | Accessibility, Operator Diagnostics, Conformance Suite, and Zero-Waiver Release | [Phase 008: Accessibility, Operator Diagnostics, Conformance Suite, and Zero-Waiver Release](./phases/phase-008.MD) | `R8`, `R4` | `REQ-DS-009-01`..`REQ-DS-009-04`, `REQ-DS-004-04` (`5` leaves) | `007` |

## Parent Requirements Catalogue

| Requirement ID | Name | Region | Normative `shall` Statement | Children |
| :--- | :--- | :--- | :--- | :--- |
| `REQ-DS-001` | `ColourManagement` | `R1` | The standard shall support professional colour management workflows. | `REQ-DS-001-01`..`REQ-DS-001-07` (`7`) |
| `REQ-DS-002` | `ClientIsolation` | `R2` | The standard shall isolate client sessions from each other. | `REQ-DS-002-01`..`REQ-DS-002-07` (`7`) |
| `REQ-DS-003` | `TransportBounds` | `R3` | The standard shall bound inter-process communication messages per frame. | `REQ-DS-003-01`..`REQ-DS-003-07` (`7`) |
| `REQ-DS-004` | `VerifiableArchitecture` | `R4` | The standard shall keep the trusted computing base minimal. | `REQ-DS-004-01`..`REQ-DS-004-07` (`7`) |
| `REQ-DS-005` | `TearFreePresentation` | `R5` | The display server shall present every output frame atomically without visual tearing. | `REQ-DS-005-01`..`REQ-DS-005-06` (`6`) |
| `REQ-DS-006` | `WindowManagerProtocol` | `R6` | The display server shall delegate window layout policy to one separate authenticated window manager process. | `REQ-DS-006-01`..`REQ-DS-006-05` (`5`) |
| `REQ-DS-007` | `WorkspaceAndDecorationPolicy` | `R6` | The window manager shall organise client surfaces across hybrid workspaces with server-side window decorations. | `REQ-DS-007-01`..`REQ-DS-007-05` (`5`) |
| `REQ-DS-008` | `SupervisionAndContinuity` | `R7` | The display stack shall isolate service restarts so client windows survive window manager replacements. | `REQ-DS-008-01`..`REQ-DS-008-05` (`5`) |
| `REQ-DS-009` | `AccessibilityAndUsability` | `R8` | The display stack shall provide accessible keyboard operation, semantic inspection, and deterministic operator diagnostics. | `REQ-DS-009-01`..`REQ-DS-009-04` (`4`) |

## Master Requirements Traceability Registry

| Requirement ID | Parent | Region | Normative `shall` Statement | Target File | Verification | Phase |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `REQ-DS-001-01` | `REQ-DS-001` | `R1` | The protocol shall assign exactly one colour space to each surface. | `include/dreadnought/colour/ColourSpace.hpp` | `unit`, `integration`, `coverage`, `Z3`, `TLA+` | `004` |
| `REQ-DS-001-02` | `REQ-DS-001` | `R1` | The compositor shall apply display calibration to each dirty composited tile before scanout. | `include/dreadnought/colour/CalibrationPipeline.hpp` | `unit`, `system`, `performance`, `coverage`, `Z3`, `TLA+` | `004` |
| `REQ-DS-001-03` | `REQ-DS-001` | `R1` | The protocol shall restrict calibration table loading to one authenticated service. | `include/dreadnought/calibrator/CalibrationAuthority.hpp` | `unit`, `security`, `resilience`, `coverage`, `Z3`, `TLA+` | `004` |
| `REQ-DS-001-04` | `REQ-DS-001` | `R1` | The protocol shall assign the default sRGB colour space to untagged client surfaces. | `include/dreadnought/colour/LegacyColourFallback.hpp` | `unit`, `integration`, `coverage`, `Z3` | `004` |
| `REQ-DS-001-05` | `REQ-DS-001` | `R1` | The colour pipeline shall convert 8-bit and 10-bit surface pixels into linear light before blending. | `include/dreadnought/colour/PixelEncoding.hpp` | `unit`, `fuzz`, `coverage`, `ESBMC` | `004` |
| `REQ-DS-001-06` | `REQ-DS-001` | `R1` | The calibration table store shall load a default identity table at startup and accept live in-session replacements. | `include/dreadnought/calibrator/CalibrationTableStore.hpp` | `unit`, `integration`, `system`, `coverage`, `Z3`, `TLA+` | `004` |
| `REQ-DS-001-07` | `REQ-DS-001` | `R1` | The calibration table store shall bind independent calibration tables to each connected display output. | `include/dreadnought/calibrator/OutputCalibrationMap.hpp` | `unit`, `integration`, `coverage`, `Z3` | `004` |
| `REQ-DS-002-01` | `REQ-DS-002` | `R2` | The protocol shall reference each object by an unforgeable capability descriptor. | `include/dreadnought/isolation/CapabilityDescriptor.hpp` | `unit`, `security`, `fuzz`, `coverage`, `Z3`, `TLA+` | `002` |
| `REQ-DS-002-02` | `REQ-DS-002` | `R2` | The protocol shall deny one client access to surfaces of another client. | `include/dreadnought/isolation/SurfaceRegistry.hpp` | `unit`, `security`, `resilience`, `coverage`, `Z3`, `TLA+` | `002` |
| `REQ-DS-002-03` | `REQ-DS-002` | `R2` | The protocol shall deliver raw input events to one focused surface at a time. | `include/dreadnought/isolation/InputFocusRouter.hpp` | `unit`, `integration`, `security`, `coverage`, `Z3`, `TLA+` | `002` |
| `REQ-DS-002-04` | `REQ-DS-002` | `R2` | The protocol shall deliver consented global shortcuts through one privileged shortcut service. | `include/dreadnought/isolation/ShortcutRegistry.hpp` | `unit`, `security`, `integration`, `coverage`, `TLA+` | `002` |
| `REQ-DS-002-05` | `REQ-DS-002` | `R2` | The protocol shall deliver shortcut activations without exposing other input events. | `include/dreadnought/isolation/ShortcutDispatcher.hpp` | `unit`, `security`, `coverage`, `Z3`, `TLA+` | `002` |
| `REQ-DS-002-06` | `REQ-DS-002` | `R2` | The protocol shall arbitrate duplicate shortcut bindings at the shortcut service. | `include/dreadnought/isolation/ShortcutArbitrator.hpp` | `unit`, `integration`, `coverage`, `Z3`, `TLA+` | `002` |
| `REQ-DS-002-07` | `REQ-DS-002` | `R2` | The input router shall clear pressed key state on the outgoing surface before transferring focus. | `include/dreadnought/isolation/FocusKeyState.hpp` | `unit`, `integration`, `resilience`, `coverage`, `ESBMC` | `002` |
| `REQ-DS-003-01` | `REQ-DS-003` | `R3` | The protocol shall batch drawing commands once per frame. | `include/dreadnought/transport/FrameBatch.hpp` | `unit`, `performance`, `coverage`, `TLA+` | `003` |
| `REQ-DS-003-02` | `REQ-DS-003` | `R3` | The protocol shall transfer pixel buffers through shared memory. | `include/dreadnought/transport/SharedBuffer.hpp` | `unit`, `integration`, `performance`, `coverage`, `ESBMC` | `003` |
| `REQ-DS-003-03` | `REQ-DS-003` | `R3` | The protocol shall carry control messages over one capability-checked inter-process communication endpoint. | `include/dreadnought/transport/ControlEndpoint.hpp` | `unit`, `integration`, `resilience`, `coverage` | `003` |
| `REQ-DS-003-04` | `REQ-DS-003` | `R3` | The buffer allocator shall compose surface frames from at most 16 shared-memory segments of at most 4194304 B each. | `include/dreadnought/transport/MultiRegionBuffer.hpp` | `unit`, `integration`, `performance`, `coverage`, `Z3`, `ESBMC` | `003` |
| `REQ-DS-003-05` | `REQ-DS-003` | `R3` | The buffer arena shall pack multiple small surface slices within one shared-memory region using aligned byte offsets. | `include/dreadnought/transport/SubRegionArena.hpp` | `unit`, `fuzz`, `coverage`, `ESBMC` | `003` |
| `REQ-DS-003-06` | `REQ-DS-003` | `R3` | The display server shall enforce a 48-region total display cap and a configurable per-client shared-region quota. | `include/dreadnought/transport/RegionQuotaTracker.hpp` | `unit`, `security`, `resilience`, `coverage`, `Z3` | `003` |
| `REQ-DS-003-07` | `REQ-DS-003` | `R3` | The frame batcher shall coalesce surface updates into at most 32 tile-aligned 64x64 pixel damage rectangles per submission. | `include/dreadnought/transport/DamageAccumulator.hpp` | `unit`, `performance`, `fuzz`, `coverage`, `ESBMC` | `003` |
| `REQ-DS-004-01` | `REQ-DS-004` | `R4` | The system shall run display drivers outside the kernel. | `include/dreadnought/driver/FramebufferDriver.hpp` | `unit`, `security`, `integration`, `coverage` | `001` |
| `REQ-DS-004-02` | `REQ-DS-004` | `R4` | The project shall define the wire format in one interface definition file. | `include/dreadnought/proto/IdlSchema.hpp` | `unit`, `fuzz`, `coverage` | `001` |
| `REQ-DS-004-03` | `REQ-DS-004` | `R4` | The build shall generate protocol bindings from the interface definition. | `include/dreadnought/proto/Bindings.hpp` | `unit`, `integration`, `fuzz`, `coverage`, `ESBMC` | `001` |
| `REQ-DS-004-04` | `REQ-DS-004` | `R4` | The project shall provide a conformance test suite for independent implementations. | `include/dreadnought/conformance/ConformanceRunner.hpp` | `system`, `integration`, `smoke`, `coverage` | `008` |
| `REQ-DS-004-05` | `REQ-DS-004` | `R4` | The wire schema shall encode 32-bit pixel coordinates and per-output milli-scale density factors in fixed-size messages. | `include/dreadnought/proto/OutputGeometryWire.hpp` | `unit`, `fuzz`, `coverage`, `Z3`, `ESBMC` | `001` |
| `REQ-DS-004-06` | `REQ-DS-004` | `R4` | The scanout driver interface shall isolate hardware register access behind an abstract mode-setting and presentation contract. | `include/dreadnought/driver/ScanoutBackend.hpp` | `unit`, `integration`, `security`, `coverage` | `001` |
| `REQ-DS-004-07` | `REQ-DS-004` | `R4` | The output registry shall track connected display outputs and emit topology events on monitor connection or removal. | `include/dreadnought/driver/OutputRegistry.hpp` | `unit`, `integration`, `resilience`, `coverage`, `TLA+` | `001` |
| `REQ-DS-005-01` | `REQ-DS-005` | `R5` | The swapchain manager shall reject client submissions referencing any buffer locked for composition or scanout. | `include/dreadnought/compositor/SwapchainLease.hpp` | `unit`, `security`, `resilience`, `coverage`, `Z3`, `TLA+` | `005` |
| `REQ-DS-005-02` | `REQ-DS-005` | `R5` | The compositor shall blend and calibrate dirty tiles inside an off-screen backbuffer before scanout presentation. | `include/dreadnought/compositor/BackbufferCompositor.hpp` | `unit`, `integration`, `performance`, `coverage`, `ESBMC` | `005` |
| `REQ-DS-005-03` | `REQ-DS-005` | `R5` | The presentation scheduler shall commit completed backbuffers only at vertical blanking boundaries without asynchronous tearing flips. | `include/dreadnought/compositor/VBlankScheduler.hpp` | `unit`, `system`, `performance`, `coverage`, `Z3`, `TLA+` | `005` |
| `REQ-DS-005-04` | `REQ-DS-005` | `R5` | The compositor shall latch updated window decorations and acknowledged client resize buffers onto one shared frame. | `include/dreadnought/compositor/ResizeLatch.hpp` | `unit`, `integration`, `system`, `coverage`, `Z3`, `TLA+` | `005` |
| `REQ-DS-005-05` | `REQ-DS-005` | `R5` | The display server shall schedule independent backbuffers and vertical blanking clocks for each connected display output. | `include/dreadnought/compositor/OutputTimeline.hpp` | `unit`, `integration`, `performance`, `coverage`, `Z3` | `005` |
| `REQ-DS-005-06` | `REQ-DS-005` | `R5` | The compositor shall clip surfaces spanning multiple outputs into per-output dirty tiles using target output scale and calibration. | `include/dreadnought/compositor/MultiOutputClipper.hpp` | `unit`, `integration`, `system`, `coverage`, `ESBMC` | `005` |
| `REQ-DS-006-01` | `REQ-DS-006` | `R6` | The display server shall grant window management control to at most one badge-authenticated window manager session. | `include/dreadnought/wm/WmSessionAuthority.hpp` | `unit`, `security`, `resilience`, `coverage`, `Z3`, `TLA+` | `006` |
| `REQ-DS-006-02` | `REQ-DS-006` | `R6` | The window manager shall commit layout and focus updates asynchronously using monotonically increasing transaction serials. | `include/dreadnought/wm/LayoutTransaction.hpp` | `unit`, `integration`, `performance`, `coverage`, `Z3`, `TLA+` | `006` |
| `REQ-DS-006-03` | `REQ-DS-006` | `R6` | The protocol shall pair each surface resize proposal with a client acknowledgement serial before latching dimensions. | `include/dreadnought/wm/ConfigureNegotiator.hpp` | `unit`, `integration`, `coverage`, `Z3`, `TLA+` | `006` |
| `REQ-DS-006-04` | `REQ-DS-006` | `R6` | The output layout manager shall arrange active monitors into a contiguous non-overlapping desktop coordinate graph. | `include/dreadnought/wm/OutputLayoutGraph.hpp` | `unit`, `integration`, `coverage`, `Z3` | `006` |
| `REQ-DS-006-05` | `REQ-DS-006` | `R6` | The window manager shall migrate workspaces and surfaces from a disconnected monitor onto an active surviving output. | `include/dreadnought/wm/OutputEvacuation.hpp` | `unit`, `integration`, `resilience`, `system`, `coverage`, `Z3`, `TLA+` | `006` |
| `REQ-DS-007-01` | `REQ-DS-007` | `R6` | The workspace layout engine shall partition tiled surfaces deterministically while maintaining an ordered floating surface layer. | `include/dreadnought/wm/HybridWorkspaceTree.hpp` | `unit`, `integration`, `performance`, `coverage`, `ESBMC` | `006` |
| `REQ-DS-007-02` | `REQ-DS-007` | `R6` | The workspace router shall switch active workspaces independently on each connected monitor without disturbing other outputs. | `include/dreadnought/wm/MonitorWorkspaceMap.hpp` | `unit`, `integration`, `system`, `coverage`, `Z3` | `006` |
| `REQ-DS-007-03` | `REQ-DS-007` | `R6` | The placement policy shall reject unprivileged client global coordinate requests while restoring saved workspace placements deterministically. | `include/dreadnought/wm/PlacementPolicy.hpp` | `unit`, `security`, `integration`, `coverage`, `Z3` | `006` |
| `REQ-DS-007-04` | `REQ-DS-007` | `R6` | The decoration renderer shall draw server-side borders and titlebar controls that remain responsive when clients freeze. | `include/dreadnought/wm/SsdRenderer.hpp` | `unit`, `integration`, `resilience`, `system`, `coverage` | `006` |
| `REQ-DS-007-05` | `REQ-DS-007` | `R6` | The window manager shall apply server-side decorations by default unless a surface negotiates a borderless or fullscreen role. | `include/dreadnought/wm/SurfaceRolePolicy.hpp` | `unit`, `integration`, `coverage`, `Z3` | `006` |
| `REQ-DS-008-01` | `REQ-DS-008` | `R7` | The service supervisor adapter shall restart display, window manager, and calibrator processes using badge authentication and bounded exponential backoff. | `include/dreadnought/supervision/DisplaySupervisor.hpp` | `unit`, `resilience`, `security`, `coverage`, `Z3`, `TLA+` | `007` |
| `REQ-DS-008-02` | `REQ-DS-008` | `R7` | The display server shall preserve active client capability descriptors, shared buffers, and last-latched geometry when the window manager disconnects. | `include/dreadnought/supervision/SessionSurvivalTable.hpp` | `unit`, `resilience`, `system`, `coverage`, `Z3`, `TLA+` | `007` |
| `REQ-DS-008-03` | `REQ-DS-008` | `R7` | The display server shall cancel unacknowledged resize proposals from a disconnected window manager while keeping focus on a valid surface. | `include/dreadnought/supervision/OrphanTransactionCleaner.hpp` | `unit`, `resilience`, `integration`, `coverage`, `ESBMC` | `007` |
| `REQ-DS-008-04` | `REQ-DS-008` | `R7` | The display server shall transmit an atomic topology and surface state snapshot when a replacement window manager authenticates. | `include/dreadnought/supervision/WmSnapshotHandshake.hpp` | `unit`, `integration`, `resilience`, `system`, `coverage`, `Z3`, `TLA+` | `007` |
| `REQ-DS-008-05` | `REQ-DS-008` | `R7` | The display server shall retain the last committed per-output calibration tables across calibration service disconnects or restarts. | `include/dreadnought/supervision/CalibrationRetentionGuard.hpp` | `unit`, `resilience`, `coverage`, `Z3` | `007` |
| `REQ-DS-009-01` | `REQ-DS-009` | `R8` | The window manager shall execute focus traversal, workspace switching, surface movement, and resizing through keyboard commands without pointer input. | `include/dreadnought/a11y/KeyboardNavigator.hpp` | `accessibility`, `usability`, `unit`, `system`, `coverage` | `008` |
| `REQ-DS-009-02` | `REQ-DS-009` | `R8` | The decoration theme engine shall support high-contrast server-side borders and instant zero-animation layout transitions. | `include/dreadnought/a11y/AccessibleTheme.hpp` | `accessibility`, `unit`, `integration`, `coverage`, `Z3` | `008` |
| `REQ-DS-009-03` | `REQ-DS-009` | `R8` | The accessibility broker shall expose surface roles, titles, and logical bounds to authorised readers without exposing pixel buffers. | `include/dreadnought/a11y/SemanticSurfaceTree.hpp` | `accessibility`, `security`, `unit`, `coverage`, `Z3` | `008` |
| `REQ-DS-009-04` | `REQ-DS-009` | `R8` | The operator control utility shall emit plain-text British English diagnostics respecting monochrome environment flags and deterministic exit codes. | `include/dreadnought/a11y/OperatorDiagnostics.hpp` | `usability`, `accessibility`, `smoke`, `unit`, `coverage` | `008` |

## Optional Vanguard Bootstrap and Model-First Handoff

Execute these commands from the repository root when starting Phase `001`:

```bash
# Bootstrap target repository with uniform Vanguard standards and hooks
python3 vanguard.py init-project . --profile cpp23 --install-hooks

# Verify prose, coding standards, test matrix, and formal models
python3 vanguard.py ste100 .
python3 vanguard.py code-standards .
python3 vanguard.py test-matrix . build
python3 vanguard.py sysml-verify . build
```

Translate the Master Requirements Traceability Registry into these normative artefacts during Phase `001`:

- `models/sysml/dreadnought_requirements.sysml`
- `models/sysml/dreadnought_architecture.sysml`
- `models/sysml/dreadnought_verification.sysml`
- `models/sysml/abi/display_protocol.sysml`
- `docs/display-standard.md`
- `docs/acronym-allowlist.json`
- `verification/TCB.md`
