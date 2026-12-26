![Dreadnought emblem](docs/assets/dreadnought-emblem.webp)

# Dreadnought

**Dreadnought** is a formally verified `C++23` display protocol standard and split-process window management stack targeting [VictoriOS](https://github.com/JNUK-AI/VictoriOS) and Linux host simulation. Development runs under [Vanguard](https://github.com/JNUK-AI/Vanguard) with `SysML` v2 traceability, `Z3` `SMT` proofs, `TLA+`/`TLC` models, and `ESBMC` bounded model checking.

The stack replaces legacy `X11` insecurity and monolithic `Wayland` coupling with compartmentalised `Ring-3` services. Open client surfaces keep presenting tear-free frames across window manager restarts or live policy replacements.

## Architectural Principles

- **Compartmentalised `Ring-3` bulkheads:** The minimal display server (`dreadnought-display`), window manager (`dreadnought-wm`), and calibration service (`dreadnought-displaycal`) run in separate processes. Zero code enters `Ring-0`.
- **Tear-free `VBlank` presentation:** Swapchain leases block in-flight buffer overwrites until vertical blanking retirement. Off-screen `64x64` dirty-tile composition and calibration commit atomically without asynchronous tearing flips.
- **Bounded `3840x2160` (`4K`) transport:** Steady-state frames transmit at most `1` batched `IPC` commit per surface with `wm` off the `60 Hz` hot path. Multi-region buffers join up to `16` segments of at most `4194304 B` each (`67108864 B` ceiling).
- **Calibrated multi-monitor colour and workspaces:** Untagged surfaces default to `sRGB` and linear-light blending covers `8`-bit and `10`-bit pixels. Monitors boot with an identity table that `displaycal` replaces live per output.
- **Single `IDL` and formal verification:** One authoritative `idl/display.idl` schema drives generated `C++23` bindings and the `displayconf` conformance runner. Every module obeys an acyclic `11`-module `DAG` and `MISRA C++:2023` rules.

## Build and Verification

Configure, build, and verify the repository from the root directory:

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
./build/displayconf --suite all
python3 tools/vanguard/vanguard.py sysml-verify . build
```

All `Vanguard` gates enforce WebKit formatting, `100%` Doxygen `AST` coverage, `ASD-STE100` British English, and metric `SI` units. Coverage floors require `90%` lines, `95%` functions, and `70%` branches (`80%` lines and `60%` branches per file).

## Implementation Roadmap

See [PLAN.md](PLAN.md) for the complete `8`-region, `9`-parent, `53`-leaf requirements registry and phase dependency graph.

| Phase | Scope | Status |
| :--- | :--- | :--- |
| `001` | Foundation, `SysML` models, wire `IDL`, and driver contracts | `COMPLETED` |
| `002` | Client session isolation, input focus, and shortcut broker | `COMPLETED` |
| `003` | Bounded `IPC` transport, multi-region buffers, and tile damage | `COMPLETED` |
| `004` | Colour management, linear blending, and per-output calibration | `COMPLETED` |
| `005` | Tear-free atomic presentation, swapchain leases, and multi-output `VBlank` | `COMPLETED` |
| `006` | Split-process window manager, multi-monitor workspaces, hybrid layout, and `SSD` chrome | `COMPLETED` |
| `007` | Crash-isolated supervision and hot-swap `WM` continuity | `COMPLETED` |
| `008` | Accessibility, operator diagnostics, conformance suite, and zero-waiver release | `COMPLETED` |

## Naming

**Dreadnought** takes its name from **`HMS` *Dreadnought* (`1906`)** (motto *Time Deum Et Ne Timeas* — *"Fear God and dread naught"*). The name continues the [JNUK-AI](https://github.com/JNUK-AI) Royal Navy battleship tradition alongside `VictoriOS`, `Vanguard`, `Warspite`, `Valiant`, `Orion`, `Centurion`, and `Resolution`.

Launched at Portsmouth Dockyard in `1906`, `HMS` *Dreadnought* made mixed-calibre pre-dreadnought fleets obsolete overnight. Its clean-slate design combined uniform all-big-gun armament, elevated central director fire control, and compartmentalised watertight bulkheads.

**Dreadnought** applies that same discipline to desktop display software. It replaces unisolated `X11` history and crash-coupled `Wayland` monoliths with isolated `Ring-3` bulkheads, one wire `IDL`, calibrated colour, and tear-free `VBlank` scanout.

## Licence

`Dreadnought` is released under the `MIT` licence. See [LICENSE](LICENSE) for full terms.
