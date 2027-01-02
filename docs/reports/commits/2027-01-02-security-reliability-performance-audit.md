# Engineering Report: Security, Reliability, And Performance Audit

- **Date:** `2027-01-02`
- **Scope:** `64` non-report file(s), `+1066` / `-245` lines (`Delta = +821` LOC)

## 1. Executive Summary

This change remediates `10` findings (`F-001` to `F-010`) from a full security, reliability, and performance audit of **Dreadnought**. Five confirmed pre-release verification escapes (`ESC-2027-001` to `ESC-2027-005`) are closed with offline evidence records under `verification/escapes/`. Model updates in `models/sysml/` rename the top-level system, add geometry limits, and add missing `fuzz`, `security`, and `resilience` traces.

Core `C++23` headers eliminate tile aliasing, scanout overlap gaps, enum bypasses, integer overflows, and stale calibration retention payloads. Host runtime executables enforce mode `0600` Unix sockets, same-user credentials, `50 ms` timeouts, role-gated opcodes, verified shared memory, and cached composition. All local build, coverage, sanitiser, fuzz, and `51/51` test-matrix gates pass with zero waivers. Containerised `SysML` execution remains `INCOMPLETE` because the pinned `OCI` image digest is absent from this host.

## 2. Architectural and Behavioural Analysis

```mermaid
flowchart LR
    Commit["Audit Remediation"]
    S0["include (23 files, +280/-104)"]
    Commit --> S0
    S1["verification (18 files, +309/-44)"]
    Commit --> S1
    S2["apps (5 files, +250/-73)"]
    Commit --> S2
    S3["tests (13 files, +201/-1)"]
    Commit --> S3
    S4["models (3 files, +16/-14)"]
    Commit --> S4
    S5["docs (1 file, +7/-7)"]
    Commit --> S5
    S6["(root) (1 file, +3/-2)"]
    Commit --> S6
    Gate["Verification Gates"]
    S0 --> Gate
    S1 --> Gate
    S2 --> Gate
    S3 --> Gate
    S4 --> Gate
    S5 --> Gate
    S6 --> Gate
```

```mermaid
sequenceDiagram
    autonumber
    participant Client as Client or Service
    participant Disp as dreadnought-display
    participant Wm as dreadnought-wm
    participant Cal as Calibration Guard
    Client->>Disp: Connect over mode 0600 AF_UNIX socket
    Disp->>Disp: Verify same user identifier and apply 50 ms timeouts
    Client->>Disp: SubmitFrameBatch with POSIX SHM object
    Disp->>Disp: Verify regular file owner and byte size before mapping
    Wm->>Disp: QuerySemanticTree (WM role required)
    Disp-->>Wm: Scene snapshot with monotonic layoutRevision
    Wm->>Wm: Skip recompute when revision and key code stay unchanged
    Cal->>Cal: Copy snap.table payload on calibrator exit
```

## 3. Mathematical and Scientific Formulation

Exact host coverage ratios exceed every configured threshold:

$$
\frac{3438}{3519} \approx 97.7\% \ge 90.0\%
$$

$$
\frac{455}{456} \approx 99.8\% \ge 95.0\%, \qquad \frac{2250}{2653} \approx 84.8\% \ge 70.0\%
$$

Across the `64` non-report files, net churn and per-file dispersion are:

$$
\Delta L = L_{\text{added}} - L_{\text{deleted}} = 1066 - 245 = 821
$$

$$
\mu_L = \frac{1311}{64} \approx 20.48\ \text{LOC/file}, \qquad \sigma_L \approx 25.26\ \text{LOC/file}
$$

## 4. Quantitative Findings and Visualisations

![Subsystem diff profile for security-reliability-performance-audit](figures/2027-01-02-security-reliability-performance-audit-diff-profile.svg)

```mermaid
xychart-beta
    title "Total Line Churn by Subsystem (LOC)"
    x-axis ["include", "verification", "apps", "tests", "models", "docs", "(root)"]
    y-axis "Changed Lines" 0 --> 400
    bar [384, 353, 323, 202, 30, 14, 5]
```

| Subsystem | Files | Added | Deleted | Total Churn |
| :--- | ---: | ---: | ---: | ---: |
| `include` | 23 | +280 | -104 | 384 |
| `verification` | 18 | +309 | -44 | 353 |
| `apps` | 5 | +250 | -73 | 323 |
| `tests` | 13 | +201 | -1 | 202 |
| `models` | 3 | +16 | -14 | 30 |
| `docs` | 1 | +7 | -7 | 14 |
| `(root)` | 1 | +3 | -2 | 5 |

## 5. Verification Evidence

| Gate | Command | Exit | Key Metric |
| :--- | :--- | ---: | :--- |
| Protocol bindings | `python3 tools/gen_bindings.py --check` | `0` | `PASS` (matches `idl/display.idl`) |
| Format | `python3 tools/vanguard/vanguard.py format .` | `0` | `PASS` (`75` files) |
| `DAG` isolation | `python3 tools/vanguard/vanguard.py dag .` | `0` | `PASS` |
| `Doxygen` | `python3 tools/vanguard/vanguard.py doxygen . build` | `0` | `PASS` (`541` HTML, `216` XML, `1265` declarations) |
| `ASD-STE100` | `python3 tools/vanguard/vanguard.py ste100 . build` | `0` | `PASS` (`127` files, `3351` sentences) |
| Code standards | `python3 tools/vanguard/vanguard.py code-standards . build` | `0` | `PASS` (`41` Python, `53` C++, `0` findings) |
| Coverage | `python3 tools/vanguard/vanguard.py coverage . build` | `0` | `PASS` (`97.7%` lines, `99.8%` functions, `84.8%` branches) |
| Sanitisers and fuzz | `python3 tools/vanguard/vanguard.py sanitisers . build` | `0` | `PASS` (`8/8` fuzzers, `8/8` suites, stateful `wm` fuzz) |
| Test matrix | `python3 tools/vanguard/vanguard.py test-matrix . build` | `0` | `PASS` (`51/51` gates, `0` waivers) |
| Proof hygiene (offline) | Inline Python Vanguard audit | `0` | `PASS` (`62` requirements, `40` `SMT`, `13` `BMC`, `1` `TLA+`) |
| Container `SysML` verify | `python3 tools/vanguard/vanguard.py sysml-verify . build --container` | `125` | `INCOMPLETE` (pinned `OCI` image absent locally) |
| Conformance binary | `./build/displayconf --suite all` | `0` | `PASS` (`8/8` cases plus live multi-process check) |
| Escape check | `python3 tools/vanguard/vanguard.py escape-check .` | `0` | `PASS` (`5` closed records) |
| Assurance debt | `python3 tools/vanguard/vanguard.py assurance-debt .` | `0` | `PASS` (`1` item, `blockers=0`) |
| Assurance history | `python3 tools/vanguard/vanguard.py assurance-history . build` | `0` | `PASS` |
| Incident policy | `python3 tools/vanguard/vanguard.py incident-policy . --check --vanguard-rel tools/vanguard` | `0` | `PASS` (`status=current`, `skill_available=True`) |

## 6. Risks, Limitations, and Trade-Offs

- **Unrun container lane:** The pinned `localhost/dreadnought-verify` `OCI` image is absent on this host. Containerised `Z3`, `TLC`, `ESBMC`, and `Syster` execution stays `INCOMPLETE` until the image is provisioned offline.
- **Host toolchain divergence:** `verification/toolchain.lock` remains untouched and still pins the Fedora container toolchain digest. Native host checks ran with Debian `clang 22.1.8` and `g++ 14.2.0`.
- **Submodule update:** `tools/vanguard` advances from `4aaa70e` to `8f48bb2` with opt-in rules `MISRA-M23-045`, `BMC_MISSING_OVERFLOW_CHECK`, and `FUZZ_UNUSED_PROJECT_INCLUDE`. Escape records retain `4aaa70e` as the observed baseline revision.
- **Role-gating compatibility:** Control commands such as `Shutdown` continue to open a fresh same-user socket rather than reusing a client surface connection.

## 7. Escape Triage and Vanguard Prevention

All five escape records (`ESC-2027-001` to `ESC-2027-005`) received root-cause triage inside `tools/vanguard`. Three reusable opt-in rules were added, registered, and enabled in `vanguard.toml`. Domain-specific geometry, stride, and state-transition invariants stay covered by `Z3`, `ESBMC`, fuzz, and host tests.

| Vanguard Rule | Config Toggle | Linked Dreadnought Escapes | Status |
| :--- | :--- | :--- | :--- |
| `MISRA-M23-045` | `forbid_sentinel_only_enum_check = true` | `ESC-2027-001`, `ESC-2027-002`, `ESC-2027-005` | Enabled |
| `BMC_MISSING_OVERFLOW_CHECK` | `bmc_overflow_check = true`, `require_bmc_overflow_checks = true` | `ESC-2027-003`, `ESC-2027-004` | Enabled |
| `FUZZ_UNUSED_PROJECT_INCLUDE` | `forbid_unused_fuzz_includes = true` | `ESC-2027-005` | Enabled |
