# Phase 009 Interactive Host Demo and Visual Architecture Report

## Executive Summary

This commit adds an interactive `SDL2` host desktop runtime, a standalone `dreadnought-demo` client, four capability screenshots, and a vector architecture diagram. Users can now launch a live split-process `Ring-3` desktop session with `./tools/run_demo.sh` and inspect every core capability visually. It adds double-buffered ping-pong `POSIX` `SHM` swaps and fixed `60 Hz` deadline pacing to eliminate flicker and stutter. It updates `HybridWorkspaceTree` so root splits follow `m_tiled[0].axis`, enabling four full-workspace split layouts. Headless defaults, backward-compatible `IPC`, and every tested `Vanguard` gate remain green.

## Architecture and Behaviour

The interactive demo wires five separate `Ring-3` executables over `AF_UNIX` sockets and `POSIX` shared memory.

```mermaid
flowchart LR
    DEMO["dreadnought-demo (x3)"] -- "Ping-pong POSIX SHM + <=1 IPC" --> DISP["dreadnought-display (--window)"]
    DISP -- "SDL2 60 Hz scanout" --> SCREEN["Host Desktop Window"]
    WM["dreadnought-wm"] -- "Snapshot / LayoutTx (async)" --> DISP
    CAL["dreadnought-displaycal"] -- "LoadCalibrationTable" --> DISP
    CTL["dreadnoughtctl"] -- "QueryOutputs" --> DISP
```

![Dreadnought compartmentalised Ring-3 display architecture](../../assets/dreadnought-architecture.svg)

Key additions span host `IPC`, windowed compositing, window management, and documentation:

- `apps/dreadnought_ipc.hpp` defines compact wire payloads bounded by `256 B` for shortcuts, frame submission, configure replies, scene snapshots, and layout updates.
- `apps/demo_font.hpp` supplies a zero-dependency `5x7` ASCII bitmap renderer with clipped rectangles and borders.
- `apps/display.cpp` adds optional `--window`, `--width`, `--height`, and `--capture-file` flags while keeping headless mode default.
- `apps/display.cpp` caches two mapped `SHM` slots per surface with an `acquire` fence to avoid per-frame mapping overhead.
- `apps/demo_client.cpp` renders animated content into a two-slot ping-pong `SHM` swapchain using a `360`-entry `HSV` lookup table and integer scaling.
- `apps/wm.cpp` runs `HybridWorkspaceTree`, `MonitorWorkspaceMap`, and `KeyboardNavigator` live and cycles four full-workspace split modes on `S`.
- `include/dreadnought/wm/HybridWorkspaceTree.hpp` respects `m_tiled[0].axis` on root splits so `SURF #1` participates in layout switches.
- `apps/displaycal.cpp` accepts `--preset identity`, `--preset warm`, and `--preset cool` for live per-output calibration updates.
- `tools/capture_demo_screenshots.py` captures four verified `PNG` screenshots into `docs/assets/` for the `README.md` capability gallery.
- `tools/run_demo.sh` launches the display server, window manager, calibrator, and three `60 Hz` demo clients with cleanup traps.

## Formal and Mathematical Analysis

`dreadnought-display` paces windowed `60 Hz` presentation against a fixed frame deadline $T_f$:

$$
T_f = \frac{1000\text{ ms}}{60\text{ Hz}} \approx 16.67\text{ ms}
$$

Each `dreadnought-demo` client alternates between two `POSIX` `SHM` slots $s_k \in \{0, 1\}$ with a `release` fence before submission:

$$
s_{k+1} = 1 - s_k
$$

`HybridWorkspaceTree` partitions workspace dimensions $(W, H)$ starting from root axis `m_tiled[0].axis` and alternates orientation with depth $d$:

$$
(w_d, h_d) = \left(\frac{W}{2^{\lceil d/2 \rceil}}, \frac{H}{2^{\lfloor d/2 \rfloor}}\right)
$$

## Quantitative Findings

| Metric | Result | Floor | Status |
| :--- | :--- | :--- | :--- |
| `gcov` line coverage | `97.5%` (`3326/3412`) | `90.0%` | `PASS` |
| `gcov` function coverage | `99.8%` (`443/444`) | `95.0%` | `PASS` |
| `gcov` branch coverage | `85.3%` (`2096/2457`) | `70.0%` | `PASS` |
| Doxygen `AST` documentation | `1251/1251` (`100.0%`) | `100.0%` | `PASS` |
| `Phase 006` unit and system tests | `14/14` | `100.0%` | `PASS` |
| Live conformance runner | `8/8` + multi-process | `8/8` | `PASS` |
| `demo-tiled-layouts.png` | `16655 B` | — | `VERIFIED` |
| `demo-calibration-cool.png` | `16787 B` | — | `VERIFIED` |
| `demo-floating-high-contrast.png` | `15710 B` | — | `VERIFIED` |
| `demo-wm-survival.png` | `15425 B` | — | `VERIFIED` |

## Verification and Evidence

| Gate | Command | Result |
| :--- | :--- | :--- |
| Bindings check | `python3 tools/gen_bindings.py --check` | `PASS` |
| WebKit format | `python3 tools/vanguard/vanguard.py format .` | `PASS` (`75` files) |
| Module `DAG` | `python3 tools/vanguard/vanguard.py dag .` | `PASS` |
| Doxygen `AST` | `python3 tools/vanguard/vanguard.py doxygen . build` | `PASS` (`1251` declarations) |
| `ASD-STE100` style | `python3 tools/vanguard/vanguard.py ste100 . build` | `PASS` (`121` files, `3133` sentences) |
| Code standards | `python3 tools/vanguard/vanguard.py code-standards . build` | `PASS` (`41` Python, `53` `C++`, `0` findings) |
| Host coverage | `python3 tools/vanguard/vanguard.py coverage . build` | `PASS` (`97.5%` lines, `99.8%` functions, `85.3%` branches) |
| Live conformance | `./build/displayconf --suite all` | `PASS` (`8/8` cases) |
| `Phase 006` suite | `./build/dreadnought_phase006_tests` | `PASS` (`14/14` tests) |
| Demo `WM` survival test | Three `60 Hz` clients + `SIGKILL` `WM` restart | `PASS` (`surfaces=3`, `snapshot_ver` `1 -> 2`) |
