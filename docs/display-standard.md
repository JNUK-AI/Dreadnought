# Display Standard — Volume 1

This normative specification defines the `Dreadnought` display protocol standard (`REQ-DS`). Every `@NormativeRef` annotation in `models/sysml/` resolves to this document.

## Clause 1: Colour Management (`REQ-DS-001`)

Each surface owns exactly one colour space, defaulting to `sRGB` when untagged. Pixel blending converts `8`-bit and `10`-bit channels into linear light before composition. Display calibration executes on each dirty `64x64` composited tile before scanout, using an identity table at boot that `displaycal` replaces live per output. Tile deduplication tracks distinct coordinates across `256x256` grids up to `16384x16384` pixels.

## Clause 2: Client Isolation (`REQ-DS-002`)

Unforgeable capability descriptors address every display object and reject out-of-range kinds. Clients cannot inspect or mutate surfaces owned by another client. Raw input rejects invalid event kinds, suppresses unmatched key releases, and routes strictly to one focused surface after clearing pressed keys. Consented global shortcuts enforce valid owner kinds, track up to `32` concurrent intercepted keys, and arbitrate duplicate bindings deterministically.

## Clause 3: Transport Bounds (`REQ-DS-003`)

Control traffic travels over one capability-checked `IPC` endpoint using `DisplayOp` opcodes (`0x601` to `0x6FF`). Steady-state frames transmit one batched commit per surface with pixel data in shared memory. Surface buffers combine up to `16` segments of at most `4194304 B` each and pack small slices in arenas. Allocation respects a `48`-region display cap and coalesces up to `32` `64x64` pixel damage rectangles.

## Clause 4: Verifiable Architecture (`REQ-DS-004`)

All display drivers run outside the kernel in `Ring-3` behind an abstract mode-setting and presentation contract. One interface definition file (`idl/display.idl`) anchors the wire format and generates fixed-size `C++23` bindings encoding `32`-bit coordinates and milli-scale density factors. An output registry tracks `1` to `8` connected monitors and emits topology events. A conformance runner validates independent implementations.

## Clause 5: Tear-Free Presentation (`REQ-DS-005`)

The swapchain manager rejects submissions targeting locked composition or scanout buffers. Composition and calibration reject unsupported pixel encodings, overlapping scanout address ranges, and duplicate dirty tiles before modifying pixels. Window decorations and acknowledged client resize buffers latch together within a `100 ms` grace bound. Connected outputs run independent backbuffers, `VBlank` clocks, and clipped dirty tiles within signed coordinate bounds.

## Clause 6: Window Manager Protocol (`REQ-DS-006`)

At most one badge-authenticated window manager process governs layout policy using asynchronous monotonic transaction serials. Layout operations reject invalid kinds and zero-sized bounds. Resize proposals carry configure-acknowledge serials before latching. Monitors form a contiguous non-overlapping coordinate graph bounded by signed `32`-bit edges, and disconnected outputs evacuate workspaces and surfaces onto surviving monitors.

## Clause 7: Workspace and Decoration Policy (`REQ-DS-007`)

Workspaces partition tiled surfaces deterministically alongside an ordered floating layer using overflow-safe split arithmetic and switch independently per monitor. Placement rejects unprivileged global coordinate requests and signed-edge overflow while restoring saved layouts. Server-side decorations render by default unless a surface negotiates a borderless or fullscreen role, staying responsive with narrow-window close hit-testing when clients freeze.

## Clause 8: Supervision and Continuity (`REQ-DS-008`)

Supervised restarts apply badge authentication and bounded exponential backoff with saturation at `UINT64_MAX` for `display`, `wm`, and `displaycal`. Active client descriptors, shared buffers, and last-latched geometry survive `wm` disconnects while orphaned resize proposals cancel cleanly. Replacement `wm` instances receive an atomic snapshot, and active per-output calibration tables including their table payloads persist across `displaycal` restarts.

## Clause 9: Accessibility and Operator Usability (`REQ-DS-009`)

Keyboard commands provide complete focus, workspace, move, and resize control without pointer input while guarding against signed coordinate overflow. Decoration themes offer high-contrast borders and zero-animation transitions. Authorised readers inspect surface titles, valid roles, and bounds without pixel access. Operator diagnostics emit plain-text British English output respecting `NO_COLOR` and `NO_COLOUR` with deterministic exit codes.
