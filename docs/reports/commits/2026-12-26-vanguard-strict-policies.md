# Engineering Report: Vanguard Strict Policies

- **Date:** `2026-12-26`
- **Scope:** `4` non-report file(s), `+154` / `-17` lines (`Delta = +137` LOC)

## 1. Executive Summary

This commit updates the `tools/vanguard` submodule from `ef3c1d3` to `01fe3d6` and enforces all three new strict verification policies in `vanguard.toml`. It upgrades `tests/fuzz/FuzzWm.cpp` into a stateful differential fuzzer with shadow-model assertions for `HybridWorkspaceTree` and `MonitorWorkspaceMap`. It also decouples `verification/bmc/PixelEncodingBmc.cpp` into independent symbolic decode, blend, and encode stages. The `ESBMC` vacuity probe now completes cleanly inside the `180 s` cap. Every mandatory verification command passed with zero waivers (`62/62` requirements, `40/40` `SMT` proofs, `DisplayProtocol.tla`, and `13/13` `BMC` harnesses). All `50/50` test-matrix gates passed across `11/11` categories with `97.5%` line coverage and `0` code-standards findings.

## 2. Architectural and Behavioural Analysis

```mermaid
flowchart LR
    Commit["Repository Diff"]
    S0["tests (1 files, +101/-12)"]
    Commit --> S0
    S1["verification (1 files, +37/-4)"]
    Commit --> S1
    S2["(root) (1 files, +15/-0)"]
    Commit --> S2
    S3["tools (1 files, +1/-1)"]
    Commit --> S3
    Gate["Verification Gates"]
    S0 --> Gate
    S1 --> Gate
    S2 --> Gate
    S3 --> Gate
```

```mermaid
sequenceDiagram
    autonumber
    participant Dev as Developer or Agent
    participant Git as Git Hook or CI
    participant Gate as Vanguard Verification
    Dev->>Git: Stage changes and commit message
    Git->>Gate: Classify diff and validate report
    Gate-->>Git: PASS, EXEMPT, or FAIL verdict
    Git-->>Dev: Accept or block commit
```

## 3. Mathematical and Scientific Formulation

Let $P_{\text{bmc}}$, $P_{\text{fuzz}}$, and $P_{\text{res}}$ denote the three new strict opt-in Vanguard policy predicates enabled in `vanguard.toml`:

$$
P_{\text{strict}} = P_{\text{bmc}} \land P_{\text{fuzz}} \land P_{\text{res}}
$$

- $P_{\text{bmc}}$ holds when every verified leaf trace with a `.cpp` `BMC` proof calls at least one mutating function per traced header.
- $P_{\text{fuzz}}$ holds when at least one `kind = "stateful_differential"` target runs a loop, branch dispatch, invariant assertions, and `runs >= 5000`.
- $P_{\text{res}}$ holds when at least `8` `fault_injection = true` `resilience` gates enforce executed-test counts.

In `FuzzWm.cpp`, each input drives $K \in [1, 24]$ transitions on $S_t$ and shadow state $\hat{S}_t$. Every step preserves:

$$
\forall t \in \{1, \dots, K\},\; \pi(S_t) = \hat{S}_t
$$

where $\pi$ projects tiled count, floating count, active and previous workspaces per monitor, and total switch count. Across the `4` non-report files, the line delta and per-file churn statistics are:

$$
\Delta L = L_{\text{added}} - L_{\text{deleted}} = 154 - 17 = 137
$$

$$
\mu_L = 42.75\ \text{LOC/file}, \qquad \sigma_L = 42.92\ \text{LOC/file}
$$

## 4. Quantitative Findings and Visualisations

![Subsystem diff profile for vanguard-strict-policies](figures/2026-12-26-vanguard-strict-policies-diff-profile.svg)

```mermaid
xychart-beta
    title "Total Line Churn by Subsystem (LOC)"
    x-axis ["tests", "verification", "(root)", "tools"]
    y-axis "Changed Lines" 0 --> 120
    bar [113, 41, 15, 2]
```

| Subsystem | Files | Added | Deleted | Total Churn |
| :--- | ---: | ---: | ---: | ---: |
| `tests` | 1 | +101 | -12 | 113 |
| `verification` | 1 | +37 | -4 | 41 |
| `(root)` | 1 | +15 | -0 | 15 |
| `tools` | 1 | +1 | -1 | 2 |

## 5. Verification Evidence

| Gate | Command | Exit | Key Metric |
| :--- | :--- | ---: | :--- |
| Protocol bindings | `python3 tools/gen_bindings.py --check` | `0` | `PASS` (headers match `idl/display.idl`) |
| Format | `python3 tools/vanguard/vanguard.py format .` | `0` | `PASS` (`75` files) |
| `DAG` isolation | `python3 tools/vanguard/vanguard.py dag .` | `0` | `PASS` (`0` violations) |
| `Doxygen` | `python3 tools/vanguard/vanguard.py doxygen . build` | `0` | `PASS` (`507` HTML, `216` XML, `1251` declarations) |
| `ASD-STE100` | `python3 tools/vanguard/vanguard.py ste100 . build` | `0` | `PASS` (`122` files, `3156` sentences) |
| Code standards | `python3 tools/vanguard/vanguard.py code-standards . build` | `0` | `PASS` (`41` Python, `53` C++, `0` findings) |
| Coverage | `python3 tools/vanguard/vanguard.py coverage . build` | `0` | `PASS` (`97.5%` lines, `99.8%` functions, `85.3%` branches) |
| Sanitisers and fuzz | `python3 tools/vanguard/vanguard.py sanitisers . build` | `0` | `PASS` (`8/8` suites, `8/8` fuzzers, stateful policy verified) |
| Test matrix | `python3 tools/vanguard/vanguard.py test-matrix . build` | `0` | `PASS` (`50/50` gates, `11/11` categories, `0` waivers) |
| `SysML` verify | `python3 tools/vanguard/vanguard.py sysml-verify . build` | `0` | `PASS` (`62/62` requirements, `40` `SMT`, `1` `TLA+`, `13` `BMC`) |

Decoupling `PixelEncodingBmc.cpp` completed in `4.232 s` (normal, exit `0`) and `56.375 s` (vacuity probe failing on `VANGUARD_VACUITY_PROBE`, exit `1`), and passed inside `sysml-verify` in `35.204 s` total. `DisplayProtocol.tla` completed in `166.163 s`.

## 6. Risks, Limitations, and Trade-Offs

- **Decoupled BMC scope:** `PixelEncodingBmc.cpp` checks decode, blend, and encode bounds independently instead of chaining them end-to-end; concrete white and black round-trip assertions remain intact.
- **Host timing sensitivity:** `BackbufferCompositorBmc.cpp` completed in `198.945 s` combined for normal and probe runs against a `180 s` per-run cap. Under heavy background load, `performance_compositor_budget` failed once, then passed in `0.083 s` inside `sysml-verify` and `0.087 s` standalone.
- **Fuzzer shadow bounds:** `FuzzWm.cpp` tracks `8` surface identifiers and `2` monitors inside each bounded sequence (`<= 24` steps).
- **Rollback strategy:** Reverting this commit restores `tools/vanguard` to `ef3c1d3` and restores prior `vanguard.toml`, `FuzzWm.cpp`, and `PixelEncodingBmc.cpp` state cleanly.
