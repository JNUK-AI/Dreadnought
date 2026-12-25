# Display Standard — Volume 1

This normative specification defines the `Dreadnought` display protocol standard (`REQ-DS`). Every `@NormativeRef` annotation in `models/sysml/` resolves to this document.

## Clause 1: Colour Management (`REQ-DS-001`)

Each surface owns exactly one colour space, defaulting to `sRGB` when untagged. Pixel blending converts `8`-bit and `10`-bit channels into linear light before composition. Display calibration executes on each dirty `64x64` composited tile before scanout, using an identity table at boot that `displaycal` replaces live per output.

## Clause 2: Client Isolation (`REQ-DS-002`)

Unforgeable capability descriptors address every display object. Clients cannot inspect or mutate surfaces owned by another client. Raw input routes strictly to one focused surface after clearing pressed keys on the outgoing target. Consented global shortcuts flow through one privileged broker that emits activation identifiers only and arbitrates duplicate bindings deterministically.

## Clause 3: Transport Bounds (`REQ-DS-003`)

Control traffic travels over one capability-checked `IPC` endpoint using `DisplayOp` opcodes (`0x601` to `0x6FF`). Steady-state frames transmit one batched commit per surface with pixel data in shared memory. Surface buffers combine up to `16` segments of at most `4194304 B` each and pack small slices in arenas. Allocation respects a `48`-region display cap and coalesces up to `32` `64x64` pixel damage rectangles.

## Clause 4: Verifiable Architecture (`REQ-DS-004`)

All display drivers run outside the kernel in `Ring-3` behind an abstract mode-setting and presentation contract. One interface definition file (`idl/display.idl`) anchors the wire format and generates fixed-size `C++23` bindings encoding `32`-bit coordinates and milli-scale density factors. An output registry tracks `1` to `8` connected monitors and emits topology events. A conformance runner validates independent implementations.

## Clause 5: Tear-Free Presentation (`REQ-DS-005`)

The swapchain manager rejects submissions targeting locked composition or scanout buffers. Composition and calibration execute inside an off-screen backbuffer before `VBlank`-gated atomic flips without asynchronous tearing modes. Window decorations and acknowledged client resize buffers latch together within a `100 ms` grace bound. Connected outputs run independent backbuffers, `VBlank` clocks, and clipped dirty tiles.

## Clause 6: Window Manager Protocol (`REQ-DS-006`)

At most one badge-authenticated window manager process governs layout policy using asynchronous monotonic transaction serials. Resize proposals carry configure-acknowledge serials before latching. Monitors form a contiguous non-overlapping coordinate graph, and disconnected outputs evacuate workspaces and surfaces onto surviving monitors.

## Clause 7: Workspace and Decoration Policy (`REQ-DS-007`)

Workspaces partition tiled surfaces deterministically alongside an ordered floating layer and switch independently per monitor. Placement rejects unprivileged global coordinate requests while restoring saved layouts. Server-side decorations render by default unless a surface negotiates a borderless or fullscreen role, staying responsive when clients freeze.

## Clause 8: Supervision and Continuity (`REQ-DS-008`)

Supervised restarts apply badge authentication and bounded exponential backoff for `display`, `wm`, and `displaycal`. Active client descriptors, shared buffers, and last-latched geometry survive `wm` disconnects while orphaned resize proposals cancel cleanly. Replacement `wm` instances receive an atomic snapshot, and active per-output calibration tables persist across `displaycal` restarts.

## Clause 9: Accessibility and Operator Usability (`REQ-DS-009`)

Keyboard commands provide complete focus, workspace, move, and resize control without pointer input. Decoration themes offer high-contrast borders and zero-animation transitions. Authorised readers inspect surface titles, roles, and bounds without pixel access. Operator diagnostics emit plain-text British English output respecting `NO_COLOR` and `NO_COLOUR` with deterministic exit codes.
