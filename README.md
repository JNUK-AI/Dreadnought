![Dreadnought emblem](docs/assets/dreadnought-emblem.webp)

# Dreadnought

**Dreadnought** is a formally verified `C++23` display protocol standard and split-process window management stack targeting [VictoriOS](https://github.com/JNUK-AI/VictoriOS) and Linux host simulation. Development runs under [Vanguard](https://github.com/JNUK-AI/Vanguard) with `SysML` v2 traceability, `Z3` `SMT` proofs, `TLA+`/`TLC` models, and `ESBMC` bounded model checking.

The stack replaces legacy `X11` insecurity and monolithic `Wayland` coupling with compartmentalised `Ring-3` services. Open client surfaces keep presenting tear-free frames across window manager restarts or live policy replacements.

## Architectural Principles

- **Compartmentalised `Ring-3` bulkheads:** The minimal display server (`dreadnought-display`), window manager (`dreadnought-wm`), and calibration service (`dreadnought-displaycal`) run in separate processes. Zero code enters `Ring-0`.
- **Hardened host `IPC` boundary:** Unix sockets enforce mode `0600`, same-user peer credentials, `50 ms` timeouts, role-gated opcodes, and verified regular shared-memory objects.
- **Tear-free `VBlank` presentation:** Swapchain leases block in-flight buffer overwrites until vertical blanking retirement. Off-screen `64x64` dirty-tile composition and calibration skip redundant clean frames, cache decoration chrome, and reject overlapping scanout buffers.
- **Bounded `3840x2160` (`4K`) transport:** Steady-state frames transmit at most `1` batched `IPC` commit per surface with `wm` off the `60 Hz` hot path. Multi-region buffers join up to `16` segments of at most `4194304 B` each (`67108864 B` ceiling).
- **Calibrated multi-monitor colour and workspaces:** Untagged surfaces default to `sRGB` and linear-light blending covers `8`-bit and `10`-bit pixels. Monitors boot with an identity table that `displaycal` replaces live per output, and retention guards preserve updated table payloads across restarts.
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

## Interactive Host Demo

Launch a live split-process `SDL2` desktop session with three `dreadnought-demo` clients:

```bash
./tools/run_demo.sh
```

Use `Tab` to cycle focus, `1`..`3` for workspaces, and `F` to float surfaces. Toggle high contrast with `H` and calibration with `C`. Kill and restart `dreadnought-wm` to observe live client survival without visual tearing.

### Capability Gallery

These screenshots are captured directly from the live `Ring-3` display stack with `python3 tools/capture_demo_screenshots.py`.

| Tiled Layout and `SSD` Chrome | Master-Top Split and Live Calibration |
| :---: | :---: |
| ![Master-left tiled layout with three demo clients](docs/assets/demo-tiled-layouts.png) | ![Master-top tiled layout with cool calibration preset](docs/assets/demo-calibration-cool.png) |
| Default master-left tiling with three independent `dreadnought-demo` clients and server-side decorations. | Press `S` to cycle splits and run `dreadnought-displaycal --preset cool` for live `CAL:G3` colour output. |
| **Floating Surface and High-Contrast Theme** | **Crash-Isolated `WM` Survival** |
| ![Floating window layered over tiled windows with high-contrast theme](docs/assets/demo-floating-high-contrast.png) | ![Three demo clients surviving window manager termination](docs/assets/demo-wm-survival.png) |
| Floating `SURF #1` layered over tiled windows with `HC` high-contrast zero-motion borders. | All three clients keep rendering after `dreadnought-wm` exits (`WM:DETACHED(SURVIVAL)`). |

### Architecture Overview

The diagram below shows how isolated clients, `dreadnought-display`, `dreadnought-wm`, and `dreadnought-displaycal` communicate across `Ring-3` bulkheads and the acyclic `11`-module `DAG`.

![Dreadnought compartmentalised Ring-3 display architecture](docs/assets/dreadnought-architecture.svg)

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

**Dreadnought** takes its name from **`HMS` *Dreadnought* (`1906`)** (motto *Time Deum Et Ne Timeas* — *"Fear God and dread naught"*).

Launched at Portsmouth Dockyard in `1906`, `HMS` *Dreadnought* made mixed-calibre pre-dreadnought fleets obsolete overnight. Its clean-slate design combined uniform all-big-gun armament, elevated central director fire control, and compartmentalised watertight bulkheads.

**Dreadnought** applies that same discipline to desktop display software. It replaces unisolated `X11` history and crash-coupled `Wayland` monoliths with isolated `Ring-3` bulkheads, one wire `IDL`, calibrated colour, and tear-free `VBlank` scanout.

## Licence

`Dreadnought` is released under the `MIT` licence. See [LICENSE](LICENSE) for full terms.
