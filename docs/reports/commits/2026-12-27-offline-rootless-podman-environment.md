# Engineering Report: Offline Rootless Podman Environment

- **Date:** `2026-12-27`
- **Scope:** `3` non-report file(s), `+148` / `-0` lines (`Delta = +148` LOC)

## 1. Executive Summary

This commit adds an offline rootless Podman verification image recipe and pins it in `vanguard.toml`. `containers/dreadnought/Containerfile` derives from `localhost/vanguard-full@sha256:cfdda24389296ca634a8735d16cd9f4b6927ab577be3e01a26419844e78eec22`. The built image `localhost/dreadnought-verify@sha256:6d85ce3f50e1f6427e0e88db58757cbe3a52d0e0a7495dbf38836e4ac28e9b07` verifies all `6` pinned tool `SHA-256` digests offline. `verification/environment_inventory.json` records image, recipe, tool, and host metadata without altering `verification/toolchain.lock`. Dual offline read-only `podman_rootless` runs passed `51/51` gates across `11/11` categories with `0` waivers and identical canonical verdicts.

## 2. Architectural and Behavioural Analysis

```mermaid
flowchart LR
    Commit["Repository Diff"]
    S0["containers (1 files, +74/-0)"]
    Commit --> S0
    S1["verification (1 files, +61/-0)"]
    Commit --> S1
    S2["(root) (1 files, +13/-0)"]
    Commit --> S2
    Gate["Verification Gates"]
    S0 --> Gate
    S1 --> Gate
    S2 --> Gate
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

Let $R_a$ and $R_b$ denote two independent offline container runs with distinct identifiers $u_a \neq u_b$. Each run verifies source stability and canonical verdict equality across deterministic projection $\pi$:

$$
H_{\text{pre}}(R_i) = H_{\text{post}}(R_i) = \text{e25959d80495}\dots, \qquad i \in \{a, b\}
$$

$$
u_a \neq u_b \;\land\; \pi(R_a) = \pi(R_b)
$$

Container resource budgets enforce explicit `SI` limits ($4$ `CPU` cores, $8 \times 10^9\ \text{B}$ memory, $2048$ `PID`s). Across the `3` non-report files, net churn and dispersion are:

$$
\Delta L = L_{\text{added}} - L_{\text{deleted}} = 148 - 0 = 148
$$

$$
\mu_L = 49.33\ \text{LOC/file}, \qquad \sigma_L = 26.23\ \text{LOC/file}
$$

## 4. Quantitative Findings and Visualisations

![Subsystem diff profile for offline-rootless-podman-environment](figures/2026-12-27-offline-rootless-podman-environment-diff-profile.svg)

```mermaid
xychart-beta
    title "Total Line Churn by Subsystem (LOC)"
    x-axis ["containers", "verification", "(root)"]
    y-axis "Changed Lines" 0 --> 80
    bar [74, 61, 13]
```

| Subsystem | Files | Added | Deleted | Total Churn |
| :--- | ---: | ---: | ---: | ---: |
| `containers` | 1 | +74 | -0 | 74 |
| `verification` | 1 | +61 | -0 | 61 |
| `(root)` | 1 | +13 | -0 | 13 |

## 5. Verification Evidence

| Check | Command or Scope | Exit | Key Metric |
| :--- | :--- | ---: | :--- |
| Image build | `podman build --pull=never --network=none` | `0` | `19 s`, `6/6` `SHA-256` digests verified |
| Host environment | `python3 tools/vanguard/vanguard.py environment-check .` | `0` | `PASS` (`6` tools pinned, `provider=oci`) |
| Dual `CMake` builds | `cmake -S /work -B /out -G Ninja && cmake --build /out` | `0` | `28/28` targets in `podman_out_a` and `podman_out_b` (`65 s` total) |
| Matrix run A | `vanguard.py test-matrix . build/podman_out_a --container` | `0` | `PASS` (`51/51` gates, `11/11` categories, `0` waivers) |
| Matrix run B | `vanguard.py test-matrix . build/podman_out_b --container` | `0` | `PASS` (`51/51` gates, `11/11` categories, `0` waivers) |
| Canonical parity | `split_canonical_bundle(R_a)` vs `split_canonical_bundle(R_b)` | `0` | `distinct_run_ids=true`, `canonical_verdict_match=true` |
| In-container tools | `verify_toolchain_lock`, `format`, `dag`, `ste100`, `code-standards` | `0` | `6/6` tools, `75` formatted, `125` `ASD-STE100`, `0` findings |
| In-container proofs | `REQ-DS-001-01.py` (`Z3`) and `OutputGeometryWireBmc.cpp` (`ESBMC`) | `0` | `Z3` pass, `ESBMC` `35/35` properties (`--overflow-check`) |
| Host regressions | `format`, `dag`, `ste100`, `code-standards`, `escape-check`, `assurance-debt` | `0` | `PASS` (`0` findings, `0` debt blockers) |

Observed run identifiers were `41211980e09e47359369e25b37421b5f` (run A) and `39b32114c3c14669b4983d96125f550b` (run B). Both runs recorded `status = "COMPLETE"` and `source_digest = e25959d80495`. Key container metrics included `fuzz_sanitisers` (`37.264 s`, `366068 kB` `RSS` and `37.042 s`, `365200 kB` `RSS`) and `accessibility_svgs` (`13/13` checks at run time, `0.007 s`). The recipe digest is `757248d98e0f4f4a7b242c65296dfbb2c98da3c3f7abd5cfc5d658fbaa7157f3`.

## 6. Risks, Limitations, and Trade-Offs

- **Unrun qualification lanes:** `native` and `podman_rootless` are `PASS`. `docker`, `victorios_qemu_tcg`, `independent_host`, and `kvm_or_hardware` remain `INCOMPLETE`.
- **Nested runtime check:** `environment-check` fails inside the container under `provider = "oci"` because Podman is absent inside the container. Use `verify_toolchain_lock` inside containers and `environment-check` on the host.
- **Unprivileged `OCI` isolation:** Container runs pass `--pull=never`, `--network=none`, `--read-only`, `--security-opt no-new-privileges`, and `USER 65532:65532`. `KVM` remains disabled (`allow_kvm = false` default).
- **Local image storage:** `localhost/dreadnought-verify@sha256:6d85ce3f50e1f6427e0e88db58757cbe3a52d0e0a7495dbf38836e4ac28e9b07` resides in local Podman storage; CI hosts rebuild it from `containers/dreadnought/Containerfile` and pinned artefacts.
- **Rollback strategy:** Reverting this commit restores native default execution in `vanguard.toml` and removes `containers/dreadnought/Containerfile` and `verification/environment_inventory.json`.
