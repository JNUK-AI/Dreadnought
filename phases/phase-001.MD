# Phase 001: Foundation, `SysML` Models, Wire `IDL`, and Driver Contracts

[Back to Plan Index](../PLAN.md) | Previous: None | Next: [Phase 002](./phase-002.MD)

## Metadata

| Field | Value |
| :--- | :--- |
| Phase | `001` |
| Title | Foundation, `SysML` Models, Wire `IDL`, and Driver Contracts |
| Covered Regions | `R4` |
| Prerequisite Phases | None |
| Assigned Leaf Requirements | `REQ-DS-004-01`, `REQ-DS-004-02`, `REQ-DS-004-03`, `REQ-DS-004-05`, `REQ-DS-004-06`, `REQ-DS-004-07` |
| Status | `COMPLETED` |

## Objective

This phase establishes the `Dreadnought` repository foundation, `SysML` v2 baseline models, single wire `IDL` schema, generated `C++23` bindings, and `Ring-3` framebuffer driver contracts. It resolves the initial open items covering `syster` validation, `DisplayOp` allocation above `VictoriOS` `BlkOp`, normative `URI` documentation, and acronym allowlists.

## Entry Criteria

- `PLAN.md` is locked with all `53` leaf requirements approved.
- `syster`, `python3`, `clang-format`, `doxygen`, `esbmc`, and `Vanguard` tools exist on the host machine.
- The `VictoriOS` baseline remains read-only with `BlkOp` ending at `0x5FFULL`.

## Regions and Assigned Requirements

| Requirement ID | Parent | Region | Verbatim `shall` Statement | Target File | Verification |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `REQ-DS-004-01` | `REQ-DS-004` | `R4` | The system shall run display drivers outside the kernel. | `include/dreadnought/driver/FramebufferDriver.hpp` | `unit`, `security`, `integration`, `coverage` |
| `REQ-DS-004-02` | `REQ-DS-004` | `R4` | The project shall define the wire format in one interface definition file. | `include/dreadnought/proto/IdlSchema.hpp` | `unit`, `fuzz`, `coverage` |
| `REQ-DS-004-03` | `REQ-DS-004` | `R4` | The build shall generate protocol bindings from the interface definition. | `include/dreadnought/proto/Bindings.hpp` | `unit`, `integration`, `fuzz`, `coverage`, `ESBMC` |
| `REQ-DS-004-05` | `REQ-DS-004` | `R4` | The wire schema shall encode 32-bit pixel coordinates and per-output milli-scale density factors in fixed-size messages. | `include/dreadnought/proto/OutputGeometryWire.hpp` | `unit`, `fuzz`, `coverage`, `Z3`, `ESBMC` |
| `REQ-DS-004-06` | `REQ-DS-004` | `R4` | The scanout driver interface shall isolate hardware register access behind an abstract mode-setting and presentation contract. | `include/dreadnought/driver/ScanoutBackend.hpp` | `unit`, `integration`, `security`, `coverage` |
| `REQ-DS-004-07` | `REQ-DS-004` | `R4` | The output registry shall track connected display outputs and emit topology events on monitor connection or removal. | `include/dreadnought/driver/OutputRegistry.hpp` | `unit`, `integration`, `resilience`, `coverage`, `TLA+` |

## Model-First and `SysML` v2 Deliverables

Update `SysML` v2 models and normative documents before adding `C++23` implementation code:

- `models/sysml/dreadnought_requirements.sysml`: Add `requirement def` blocks with direct `doc /* ... */` text and `@NormativeRef` tags for all assigned leaves.
- `models/sysml/dreadnought_architecture.sysml`: Declare the `11`-module acyclic `DAG` plus `proto` and `driver` parts, ports, and usages.
- `models/sysml/dreadnought_verification.sysml`: Add `@VerificationTrace` entries linking each leaf to one header, proof path, and test target.
- `models/sysml/abi/display_protocol.sysml`: Define `DisplayOp` opcodes in `0x601ULL..0x6FFULL` without touching core `VictoriOS` headers.
- `docs/display-standard.md`: Publish the normative `URI` target referenced by `@NormativeRef`.
- `docs/acronym-allowlist.json`: Add approved display acronyms (`ICC`, `VCGT`, `LUT`, `IDL`, `SSD`, `WM`, `VRAM`, `BOCHS`, `SRGB`, `HIDPI`, `DPI`, `BPP`, `VBLANK`, `VSYNC`).
- `verification/TCB.md`: Record `Ring-3` driver assumptions and confirm `0 B` `Ring-0` `TCB` growth.

## Implementation Work Packages

Each leaf requirement targets one header file and at most ten symbols. Keep functions within `<= 50` body lines, `<= 5` parameters, `<= 4` nesting levels, and `<= 12` cyclomatic complexity under `MISRA C++:2023`.

| Work Package | Requirement ID | Target File | Planned Symbols (`<= 10`) | Key Implementation Notes |
| :--- | :--- | :--- | :--- | :--- |
| `WP-001-01` | `REQ-DS-004-01` | `include/dreadnought/driver/FramebufferDriver.hpp` | `FramebufferDriver`, `LinearFramebufferInfo`, `DriverStatus`, `presentFrame` | Implement `Ring-3` mode-setting and linear blit adapter for `QEMU` `VGA`, `BOCHS`, `ramfb`, and host simulator. Add `@satisfies REQ-DS-004-01`. |
| `WP-001-02` | `REQ-DS-004-02` | `include/dreadnought/proto/IdlSchema.hpp` | `IdlSchemaDigest`, `kDisplayIdlVersion`, `kDisplayIdlSha256`, `verifyIdlDigest` | Anchor single authoritative `idl/display.idl` file and verify schema version and digest. Add `@satisfies REQ-DS-004-02`. |
| `WP-001-03` | `REQ-DS-004-03` | `include/dreadnought/proto/Bindings.hpp` | `DisplayOp`, `DisplayMessageHeader`, `encodeHeader`, `decodeHeader`, `kDisplayMessageBytes` | Generate fixed-layout `C++23` bindings from `idl/display.idl` with `DisplayOp` at `0x601ULL..0x6FFULL`. Add `@satisfies REQ-DS-004-03`. |
| `WP-001-04` | `REQ-DS-004-05` | `include/dreadnought/proto/OutputGeometryWire.hpp` | `PixelRect32`, `OutputModeWire`, `OutputScaleMilli`, `validateOutputMode`, `isValidScale` | Encode `32`-bit pixel coordinates and milli-scale `HiDPI` factors (`1000` to `4000`) for `1080p`, `4K`, and `8K`. Add `@satisfies REQ-DS-004-05`. |
| `WP-001-05` | `REQ-DS-004-06` | `include/dreadnought/driver/ScanoutBackend.hpp` | `ScanoutBackend`, `OutputModeConfig`, `FlipMode`, `FlipResult` | Isolate register `MMIO` access behind pure abstract mode-setting and presentation methods. Add `@satisfies REQ-DS-004-06`. |
| `WP-001-06` | `REQ-DS-004-07` | `include/dreadnought/driver/OutputRegistry.hpp` | `OutputRegistry`, `OutputDescriptor`, `OutputTopologyEvent`, `TopologyEventKind`, `kMaxOutputs` | Track `1` to `8` connected heads and emit hotplug connection or removal events. Add `@satisfies REQ-DS-004-07`. |

## Verification and Testing Matrix Plan

| Discipline / Gate | Target / Command | Bound Requirements | Pass Criterion |
| :--- | :--- | :--- | :--- |
| `unit` | `dreadnought_proto_tests`, `dreadnought_driver_tests` | `REQ-DS-004-01`..`03`, `REQ-DS-004-05`..`07` | Non-zero executed tests and zero failures. |
| `integration` | `test_driver_binding_integration` | `REQ-DS-004-01`, `03`, `06`, `07` | Generated bindings round-trip through host simulator backend. |
| `fuzz` | `fuzz_idl_wire` (`libFuzzer` + `ASan`/`UBSan`) | `REQ-DS-004-02`, `03`, `05` | Zero crashes or undefined behaviour across mutated frames. |
| `security` | `security_static` + `TCB` boundary audit | `REQ-DS-004-01`, `06` | Zero kernel edits and zero raw `MMIO` leaks outside driver backends. |
| `resilience` | `test_output_hotplug_faults` | `REQ-DS-004-07` | Duplicate connect and unknown disconnect events fail closed cleanly. |
| `coverage` | `python3 vanguard.py coverage . build` | All phase leaves | `>= 90%` lines, `>= 95%` functions, `>= 70%` branches. |
| `ste100` | `python3 vanguard.py ste100 .` | Docs, models, code | Zero style, British English, or `SI` unit violations. |
| `code-standards` | `python3 vanguard.py code-standards .` | Implementation files | Zero Clean Code or `MISRA C++:2023` violations. |
| Formal Proof (`Z3`) | `verification/smt/REQ-DS-004-05.py` | `REQ-DS-004-05` | Soundness `unsat`, valid witness `sat`, relaxed mutant `sat`. |
| Formal Proof (`TLA+`) | `verification/tla/DisplayProtocol.tla` | `REQ-DS-004-07` | `TLC` passes initial topology invariants with zero violations. |
| Formal Proof (`ESBMC`) | `verification/bmc/WireSerialiseBmc.cpp`, `OutputGeometryWireBmc.cpp` | `REQ-DS-004-03`, `05` | Zero assertion failures and failing `VANGUARD_VACUITY_PROBE`. |
| `sysml-verify` | `python3 vanguard.py sysml-verify . build` | All phase leaves | `syster` valid, zero orphan code, and `ABI` refinement green. |
| Commit Report | `docs/reports/commits/YYYY-MM-DD-phase-001-foundation.md` | Phase commit | Executive Summary, Mermaid and `SVG` visuals, and LaTeX maths. |

Phase `001` records phase-scoped progression notes for `smoke`, `system`, `performance`, `usability`, and `accessibility` until Phase `008` closes all `11` disciplines with zero waivers.

## Risks and Mitigations

| Risk | Impact | Mitigation |
| :--- | :--- | :--- |
| Hand-edited bindings drift from `idl/display.idl`. | High | Verify `kDisplayIdlSha256` inside `IdlSchema.hpp` and regenerate bindings in `CMake`. |
| `DisplayOp` collides with future `VictoriOS` opcodes. | Medium | Keep `DisplayOp` at `0x601ULL..0x6FFULL` and validate via `[[abi.enums]]`. |
| `syster` rejects normative metadata syntax. | Medium | Run `sysml-verify` before writing any `C++23` header files. |

## Exit Criteria Checklist

- [x] `SysML` v2 models updated and valid for all assigned requirements.
- [x] Every implementation file and top-level symbol carries `@satisfies REQ-DS-...` bindings.
- [x] All planned testing matrix gates pass with non-zero executed tests (or temporary phase progression recorded).
- [x] `ste100`, `code-standards`, and `sysml-verify` pass with exit code `0`.
- [x] Phase commit engineering report saved at `docs/reports/commits/YYYY-MM-DD-phase-001-foundation.md`.
