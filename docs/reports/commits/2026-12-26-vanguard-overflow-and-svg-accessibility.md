# Engineering Report: Vanguard Overflow And Svg Accessibility

- **Date:** `2026-12-26`
- **Scope:** `16` non-report file(s), `+144` / `-92` lines (`Delta = +52` LOC)

## 1. Executive Summary

This commit updates `tools/vanguard` from `01fe3d6` to `978aa0b` and enforces all new strict assurance rules in `vanguard.toml`. It enables `MISRA-M23-039`, `MISRA-M23-040`, `MISRA-M23-041`, `MISRA-M23-042`, `unsigned-integer-overflow` sanitisers, measured `tests_run_regex` counts, and the `svg_accessibility` gate. It fixes all `4` void-cast calls, all `5` overflow-prone ceiling divisions, and one real wrap in `FuzzTransport.cpp`. It also resolves all `80` accessibility issues across existing `SVG` assets. Production `-O2` binaries show zero sanitiser or solver overhead. All `11` mandatory verification commands passed with zero waivers (`51/51` test-matrix gates, `62/62` requirements, `40` `SMT`, `1` `TLA+`, and `13` `BMC`).

## 2. Architectural and Behavioural Analysis

```mermaid
flowchart LR
    Commit["Repository Diff"]
    S0["docs (1 files, +51/-51)"]
    Commit --> S0
    S1["(root) (2 files, +48/-17)"]
    Commit --> S1
    S2["include (5 files, +36/-17)"]
    Commit --> S2
    S3["verification (6 files, +7/-5)"]
    Commit --> S3
    S4["tools (1 files, +1/-1)"]
    Commit --> S4
    S5["tests (1 files, +1/-1)"]
    Commit --> S5
    Gate["Verification Gates"]
    S0 --> Gate
    S1 --> Gate
    S2 --> Gate
    S3 --> Gate
    S4 --> Gate
    S5 --> Gate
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

For non-negative integer $a$ and positive divisor $b$, the overflow-safe ceiling quotient avoids intermediate addition overflow:

$$
\left\lceil \frac{a}{b} \right\rceil = \left\lfloor \frac{a}{b} \right\rfloor + [a \bmod b \neq 0]
$$

For power-of-two constants (`64` and `4194304`), `clang++ -O2` lowers this expression to `5` branchless shift, mask, compare, and subtract instructions. It emits zero division instructions. The explicit return checks in `blendRow10Bit` constant-fold away completely at `-O2`.

For `SVG` accessibility, contrast follows `WCAG` 2.1 relative luminance:

$$
C_{\text{ratio}} = \frac{\max(L_1, L_2) + 0.05}{\min(L_1, L_2) + 0.05}
$$

Categorical accents must also stay separated by Euclidean distance $\Delta \ge 30.0$ across Viénot protanopia, deuteranopia, and tritanopia matrices. Across the `16` non-report files, net churn and dispersion are:

$$
\Delta L = L_{\text{added}} - L_{\text{deleted}} = 144 - 92 = 52
$$

$$
\mu_L = 14.75\ \text{LOC/file}, \qquad \sigma_L = 27.03\ \text{LOC/file}
$$

## 4. Quantitative Findings and Visualisations

![Subsystem diff profile for vanguard-overflow-and-svg-accessibility](figures/2026-12-26-vanguard-overflow-and-svg-accessibility-diff-profile.svg)

```mermaid
xychart-beta
    title "Total Line Churn by Subsystem (LOC)"
    x-axis ["docs", "(root)", "include", "verification", "tools", "tests"]
    y-axis "Changed Lines" 0 --> 110
    bar [102, 65, 53, 12, 2, 2]
```

| Subsystem | Files | Added | Deleted | Total Churn |
| :--- | ---: | ---: | ---: | ---: |
| `docs` | 1 | +51 | -51 | 102 |
| `(root)` | 2 | +48 | -17 | 65 |
| `include` | 5 | +36 | -17 | 53 |
| `verification` | 6 | +7 | -5 | 12 |
| `tools` | 1 | +1 | -1 | 2 |
| `tests` | 1 | +1 | -1 | 2 |

## 5. Verification Evidence

| Gate | Command | Exit | Key Metric |
| :--- | :--- | ---: | :--- |
| Protocol bindings | `python3 tools/gen_bindings.py --check` | `0` | `PASS` |
| Format | `python3 tools/vanguard/vanguard.py format .` | `0` | `PASS` (`75` files) |
| `DAG` isolation | `python3 tools/vanguard/vanguard.py dag .` | `0` | `PASS` |
| `Doxygen` | `python3 tools/vanguard/vanguard.py doxygen . build` | `0` | `PASS` (`509` HTML, `216` XML, `1252` declarations) |
| `ASD-STE100` | `python3 tools/vanguard/vanguard.py ste100 . build` | `0` | `PASS` (`123` files, `3187` sentences) |
| Code standards | `python3 tools/vanguard/vanguard.py code-standards . build` | `0` | `PASS` (`41` Python, `53` C++, `0` findings) |
| Coverage | `python3 tools/vanguard/vanguard.py coverage . build` | `0` | `PASS` (`97.5%` lines, `99.8%` functions, `85.2%` branches) |
| Sanitisers and fuzz | `python3 tools/vanguard/vanguard.py sanitisers . build` | `0` | `PASS` (`8/8` fuzzers, `8/8` suites, `unsigned-integer-overflow`) |
| Test matrix | `python3 tools/vanguard/vanguard.py test-matrix . build` | `0` | `PASS` (`51/51` gates, `11/11` categories, `0` waivers) |
| `SVG` accessibility | `accessibility_svgs` (`svg_accessibility`) | `0` | `PASS` (`11/11` files, `0.013 s`, `check_cvd = true`) |
| `SysML` verify | `python3 tools/vanguard/vanguard.py sysml-verify . build` | `0` | `PASS` (`62/62` requirements, `40` `SMT`, `1` `TLA+`, `13` `BMC`) |

Host `-O2` performance suites completed in `0 ms` (`Phase003Perf`), `46 ms` (`Phase004Perf`), `53 ms` (`Phase005Perf`), and `0 ms` (`Phase006Perf`). Enabling `-fsanitize=unsigned-integer-overflow` increases `blend_one` assembly from `698` to `1115` lines (`+60%`), so it remains strictly in verification builds. `fuzz_sanitisers` ran in `35.855 s` to `39.654 s` warm inside the matrix and `58.030 s` cold standalone. `DisplayProtocol.tla` completed in `112.503 s`. Five `BMC` harnesses ran `--overflow-check --unsigned-overflow-check` (`0.862 s` to `96.212 s` combined).

## 6. Risks, Limitations, and Trade-Offs

- **`ESBMC` 8.9.0 limits:** Five `BMC` harnesses trigger spurious struct-alignment failures under overflow flags. Three arithmetic-heavy harnesses time out in `Z3`, so global `bmc_overflow_check` stays `false`.
- **`libstdc++` 16 ignorelist:** `verification/ubsan_unsigned_ignorelist.txt` excludes only `src:*/bits/stl_uninitialized.h` for GCC 16's benign loop decrement wrap. All Dreadnought headers and tests keep strict checking enabled.
- **Intentional hash wrap:** `DREADNOUGHT_ALLOW_UNSIGNED_WRAP` annotates only `computeCapabilityTag` for `SplitMix64` modulo $2^{64}$ arithmetic.
- **Rollback strategy:** Reverting this commit restores `tools/vanguard` to `01fe3d6` and restores prior manifests, headers, harnesses, and `SVG` assets cleanly.
