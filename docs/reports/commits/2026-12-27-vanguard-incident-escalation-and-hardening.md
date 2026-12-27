# Engineering Report: Vanguard Incident Escalation And Hardening

- **Date:** `2026-12-27`
- **Scope:** `11` non-report file(s), `+276` / `-41` lines (`Delta = +235` LOC)

## 1. Executive Summary

This commit bumps the `tools/vanguard` submodule from `e265fb2` to `4aaa70e` and adopts automatic incident escalation and escape-remediation gates. It installs the managed `vanguard:incident-response:start v1` block in `AGENTS.md` and adds `incident-policy --check` to mandatory verification commands. It updates the agent skill count from `15` to `16` (`engineering-incident-response`). It enables stricter ABI, formal-proof, `DAG`, code-standard, and stateful fuzzing policies in `vanguard.toml`. It tightens `ModuleDagSpec` edges in `models/sysml/dreadnought_architecture.sysml` and updates seven `Z3` `SMT` proof scripts for leaf-level isolation. All `16` mandatory checks and `51/51` test-matrix gates passed with zero waivers and `97.5%` line coverage.

## 2. Architectural and Behavioural Analysis

```mermaid
flowchart LR
    Commit["Repository Diff"]
    S0["verification (7 files, +239/-32)"]
    Commit --> S0
    S1["(root) (2 files, +30/-2)"]
    Commit --> S1
    S2["models (1 file, +6/-6)"]
    Commit --> S2
    S3["tools (1 file, +1/-1)"]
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
    participant Agent as Contributor or Agent
    participant Policy as incident-policy CLI
    participant Guide as AGENTS.md
    participant Gate as Vanguard Verification
    Agent->>Policy: Apply managed block (--vanguard-rel tools/vanguard)
    Policy->>Guide: Insert v1 incident-response policy block
    Agent->>Gate: Run 16 mandatory verification commands
    Gate-->>Agent: PASS (51/51 test-matrix gates, 0 waivers)
```

## 3. Mathematical and Scientific Formulation

Exact coverage ratios satisfy the configured thresholds with margin:

$$
\frac{3331}{3416} \approx 97.5\% \ge 90.0\%
$$

$$
\frac{444}{445} \approx 99.8\% \ge 95.0\%, \qquad \frac{2102}{2467} \approx 85.2\% \ge 70.0\%
$$

Across the `11` non-report files, net churn and per-file dispersion are:

$$
\Delta L = L_{\text{added}} - L_{\text{deleted}} = 276 - 41 = 235
$$

$$
\mu_L = \frac{317}{11} \approx 28.82\ \text{LOC/file}, \qquad \sigma_L \approx 19.39\ \text{LOC/file}
$$

## 4. Quantitative Findings and Visualisations

![Subsystem diff profile for vanguard-incident-escalation-and-hardening](figures/2026-12-27-vanguard-incident-escalation-and-hardening-diff-profile.svg)

```mermaid
xychart-beta
    title "Total Line Churn by Subsystem (LOC)"
    x-axis ["verification", "(root)", "models", "tools"]
    y-axis "Changed Lines" 0 --> 280
    bar [271, 32, 12, 2]
```

| Subsystem | Files | Added | Deleted | Total Churn |
| :--- | ---: | ---: | ---: | ---: |
| `verification` | 7 | +239 | -32 | 271 |
| `(root)` | 2 | +30 | -2 | 32 |
| `models` | 1 | +6 | -6 | 12 |
| `tools` | 1 | +1 | -1 | 2 |

## 5. Verification Evidence

| Gate | Command | Exit | Key Metric |
| :--- | :--- | ---: | :--- |
| Protocol bindings | `python3 tools/gen_bindings.py --check` | `0` | `PASS` (matches `idl/display.idl`) |
| Format | `python3 tools/vanguard/vanguard.py format .` | `0` | `PASS` (`75` files) |
| `DAG` isolation | `python3 tools/vanguard/vanguard.py dag .` | `0` | `PASS` |
| `Doxygen` | `python3 tools/vanguard/vanguard.py doxygen . build` | `0` | `PASS` (`509` HTML, `216` XML, `1252` declarations) |
| `ASD-STE100` | `python3 tools/vanguard/vanguard.py ste100 . build` | `0` | `PASS` (`126` files, `3292` sentences) |
| Code standards | `python3 tools/vanguard/vanguard.py code-standards . build` | `0` | `PASS` (`41` Python, `53` C++, `0` findings) |
| Coverage | `python3 tools/vanguard/vanguard.py coverage . build` | `0` | `PASS` (`97.5%` lines, `99.8%` functions, `85.2%` branches) |
| Sanitisers and fuzz | `python3 tools/vanguard/vanguard.py sanitisers . build` | `0` | `PASS` (`8/8` fuzzers, `8/8` suites, stateful `wm` fuzz) |
| Test matrix | `python3 tools/vanguard/vanguard.py test-matrix . build` | `0` | `PASS` (`51/51` gates, `11/11` categories, `0` waivers) |
| `SysML` verify | `python3 tools/vanguard/vanguard.py sysml-verify . build` | `0` | `PASS` (`SMT`, `TLA+`, `BMC`, and requirement traces) |
| Commit report | `python3 tools/vanguard/vanguard.py commit-report . --rev HEAD` | `0` | `PASS` |
| Environment check | `python3 tools/vanguard/vanguard.py environment-check .` | `0` | `PASS` (`6` tools pinned, `provider=oci`) |
| Escape check | `python3 tools/vanguard/vanguard.py escape-check .` | `0` | `PASS` (`0` records, `vanguard=4aaa70e59005`) |
| Assurance debt | `python3 tools/vanguard/vanguard.py assurance-debt .` | `0` | `PASS` (`1` item, `blockers=0`) |
| Assurance history | `python3 tools/vanguard/vanguard.py assurance-history . build` | `0` | `PASS` (`0` observations, `11` metrics) |
| Incident policy | `python3 tools/vanguard/vanguard.py incident-policy . --check --vanguard-rel tools/vanguard` | `0` | `PASS` (`status=current`, `skill_available=True`) |

## 6. Risks, Limitations, and Trade-Offs

- **Submodule pin coupling:** Reverting this commit restores `tools/vanguard` to `e265fb2` alongside `AGENTS.md`, `vanguard.toml`, `models/sysml/dreadnought_architecture.sysml`, and the seven updated `SMT` scripts.
- **Unrun container lanes:** Remote/hardware lanes not executed locally remain governed as `INCOMPLETE` in release evidence.
- **Incident policy drift protection:** When the managed block is removed, duplicated, or edited locally without a pinned Vanguard update, `incident-policy --check` fails immediately.
