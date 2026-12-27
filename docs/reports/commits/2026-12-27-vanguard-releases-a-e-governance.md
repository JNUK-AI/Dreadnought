# Engineering Report: Vanguard Releases A E Governance

- **Date:** `2026-12-27`
- **Scope:** `3` non-report file(s), `+19` / `-1` lines (`Delta = +18` LOC)

## 1. Executive Summary

This commit bumps the `tools/vanguard` submodule from `978aa0b` to `e265fb2` (Releases A–E) and aligns Dreadnought with the updated verification and governance rules. It enables `enforce_in_sysml_verify = true` under `[commit_report]` in `vanguard.toml` so `sysml-verify` enforces commit report compliance on `HEAD`. It updates `AGENTS.md` with manifest schema compliance, Release A–E assurance governance commands, and the `15` Vanguard agent skills. All mandatory checks passed with zero waivers (`62/62` requirements, `40` `SMT`, `1` `TLA+`, `13` `BMC`, and `51/51` test-matrix gates). Line coverage is `97.5%` with `0` code-standards findings and `0` assurance-debt blockers.

## 2. Architectural and Behavioural Analysis

```mermaid
flowchart LR
    Commit["Repository Diff"]
    S0["(root) (2 files, +18/-0)"]
    Commit --> S0
    S1["tools (1 files, +1/-1)"]
    Commit --> S1
    Gate["Verification Gates"]
    S0 --> Gate
    S1 --> Gate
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

Let $H_{\text{pre}}$ and $H_{\text{post}}$ denote the workspace source digests recorded in `build/verification/run_manifest.json` before and after `test-matrix` execution. Run-manifest integrity requires zero source drift across the verification window:

$$
H_{\text{pre}} = H_{\text{post}} = \text{fefb2a323db2}\dots
$$

Exact coverage ratios satisfy the configured thresholds without rounding loss:

$$
\frac{3331}{3416} \approx 97.5\% \ge 90.0\%
$$

$$
\frac{444}{445} \approx 99.8\% \ge 95.0\%, \qquad \frac{2102}{2467} \approx 85.2\% \ge 70.0\%
$$

Across the `3` non-report files, net churn and per-file dispersion are:

$$
\Delta L = L_{\text{added}} - L_{\text{deleted}} = 19 - 1 = 18
$$

$$
\mu_L = 6.67\ \text{LOC/file}, \qquad \sigma_L = 7.32\ \text{LOC/file}
$$

## 4. Quantitative Findings and Visualisations

![Subsystem diff profile for vanguard-releases-a-e-governance](figures/2026-12-27-vanguard-releases-a-e-governance-diff-profile.svg)

```mermaid
xychart-beta
    title "Total Line Churn by Subsystem (LOC)"
    x-axis ["(root)", "tools"]
    y-axis "Changed Lines" 0 --> 20
    bar [18, 2]
```

| Subsystem | Files | Added | Deleted | Total Churn |
| :--- | ---: | ---: | ---: | ---: |
| `(root)` | 2 | +18 | -0 | 18 |
| `tools` | 1 | +1 | -1 | 2 |

## 5. Verification Evidence

| Gate | Command | Exit | Key Metric |
| :--- | :--- | ---: | :--- |
| Protocol bindings | `python3 tools/gen_bindings.py --check` | `0` | `PASS` (matches `idl/display.idl`) |
| Format | `python3 tools/vanguard/vanguard.py format .` | `0` | `PASS` (`75` files) |
| `DAG` isolation | `python3 tools/vanguard/vanguard.py dag .` | `0` | `PASS` |
| `Doxygen` | `python3 tools/vanguard/vanguard.py doxygen . build` | `0` | `PASS` (`509` HTML, `216` XML, `1252` declarations) |
| `ASD-STE100` | `python3 tools/vanguard/vanguard.py ste100 . build` | `0` | `PASS` (`124` files, `3225` sentences) |
| Code standards | `python3 tools/vanguard/vanguard.py code-standards . build` | `0` | `PASS` (`41` Python, `53` C++, `0` findings) |
| Coverage | `python3 tools/vanguard/vanguard.py coverage . build` | `0` | `PASS` (`97.5%` lines, `99.8%` functions, `85.2%` branches) |
| Sanitisers and fuzz | `python3 tools/vanguard/vanguard.py sanitisers . build` | `0` | `PASS` (`8/8` fuzzers, `8/8` suites) |
| Test matrix | `python3 tools/vanguard/vanguard.py test-matrix . build` | `0` | `PASS` (`51/51` gates, `11/11` categories, `0` waivers) |
| `SysML` verify | `python3 tools/vanguard/vanguard.py sysml-verify . build` | `0` | `PASS` (`62/62` requirements, `40` `SMT`, `1` `TLA+`, `13` `BMC`) |
| Commit report | `python3 tools/vanguard/vanguard.py commit-report . --rev HEAD` | `0` | `PASS` |
| Environment check | `python3 tools/vanguard/vanguard.py environment-check .` | `0` | `PASS` (`6` tools pinned, `provider=native`) |
| Escape check | `python3 tools/vanguard/vanguard.py escape-check .` | `0` | `PASS` (`0` records, `vanguard=e265fb2cd6ad`) |
| Assurance debt | `python3 tools/vanguard/vanguard.py assurance-debt .` | `0` | `PASS` (`1` item, `blockers=0`) |
| Assurance history | `python3 tools/vanguard/vanguard.py assurance-history . build` | `0` | `PASS` (`0` observations, `11` metrics) |

New Vanguard skill verdicts verified during this adoption:

- **`change-impact-analysis`:** `map_diff_to_obligations` returned `advisory_only = true`, `unresolved_edge_detected = true`, and `full_fallback_applied = true` across all `51` gates.
- **`assurance-debt-review`:** Inventoried `1` non-mandatory `TCB` entry (`include/dreadnought/driver/FramebufferDriver.hpp`) with `blockers = 0` and `auto_renewal_allowed = false`.
- **`verification-integrity-review`:** Verified `build/verification/run_manifest.json` reports `status = "COMPLETE"`, identical pre- and post-run digests (`fefb2a323db2`), `vanguard_revision.head = "e265fb2cd6ad5988b3ef773fd94f8b63da7c6dc3"`, and `coverage_coverage_gcov.json` records `meets_thresholds = true`.
- **`release-assurance-review`:** Generated schema v2 `build/verification/release_bundle.json` with zero provenance, manifest, or gate blockers.

Observed timings inside the matrix included `DisplayProtocol.tla` (`86.764 s`), `BackbufferCompositorBmc.cpp` (`127.479 s`), `SubRegionArenaBmc.cpp` (`82.521 s`), `coverage_gcov` (`19.739 s`, `409846 kB` `RSS`), and `fuzz_sanitisers` (`35.353 s`, `364405 kB` `RSS`).

## 6. Risks, Limitations, and Trade-Offs

- **`release-bundle` readiness sections:** `release_assurance.py` currently reads `python_coverage_summary.json` rather than C++ `coverage_coverage_gcov.json` and requires `--evidence-json` for `traceability`, `formal_verification`, and `negative_fixtures`. Because Dreadnought does not fabricate Python coverage files, those four sections remain reported as `MISSING_EVIDENCE_SECTION` until upstream adds C++ coverage binding.
- **Rule registry and corpus scope:** `rule-audit` and `rule-test` require `verification/rules/registry.json` and `verification/rules/corpus_manifest.json`. Dreadnought consumes Vanguard rules without defining project-local detectors.
- **Unrun container lanes:** `podman_rootless`, `docker`, `victorios_qemu_tcg`, `independent_host`, and `kvm_or_hardware` remain `INCOMPLETE` because no offline `OCI` image digest is pinned in `vanguard.toml`.
- **Transient manifest edit:** A duplicate `enforce_in_sysml_verify = true` line was removed before re-running `environment-check`, `escape-check`, `assurance-debt`, `sanitisers`, `sysml-verify`, and `assurance-history`.
- **Rollback strategy:** Reverting this commit restores `tools/vanguard` to `978aa0b` and restores prior `vanguard.toml` and `AGENTS.md` content cleanly.
