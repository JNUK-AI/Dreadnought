# Agent Engineering Guide

This guide defines mandatory rules for contributors and automated agents working on **Dreadnought**. The project delivers a formally verified `C++23` display protocol standard and split-process window management stack driven by `SysML` v2 and `Vanguard`.

<!-- vanguard:incident-response:start v1 -->
## Mandatory incident escalation

When a credible defect, near-miss, or verification omission emerges, start incident triage immediately.
Read `tools/vanguard/.agents/skills/engineering-incident-response/SKILL.md`.
Do not wait for a request to investigate why verification missed the defect.

Keep the original task in scope. Separate suspected defects from confirmed escapes.
For each finding, report expected behaviour, observed evidence, first failed obligation, and prevention decision.

For read-only reviews, report provisional records inline. Preserve local approval rules for edits.
If the skill is unavailable, run this triage inline and report the missing path.
A test that catches an ordinary defect as intended needs no escape record.
<!-- vanguard:incident-response:end -->

## Mandatory Engineering Rules

- **Model-First `SysML` v2:** Update `models/sysml/` before adding or changing headers. Add direct `doc /* ... */` text to every `package` and `def`, and wire every definition to a usage.
- **Normative Citations:** Tag every `requirement def` with `@NormativeRef` (`standard`, `volume`, `clause`, `normType`, `uri`) pointing to `docs/display-standard.md`.
- **Single Wire `IDL`:** Edit `idl/display.idl` first and regenerate `IdlSchema.hpp` and `Bindings.hpp` with `python3 tools/gen_bindings.py --write`.
- **Zero `Ring-0` Growth:** Keep all drivers, compositor logic, `wm` policy, and `displaycal` authentication in `Ring-3`.
- **Formal Proofs:** Pair every requirement with `Z3` `SMT` (`unsat`, `sat`, mutant `sat`), `TLA+`/`TLC`, or `ESBMC` (`VANGUARD_VACUITY_PROBE`) proofs.
- **Clean Code and `MISRA C++:2023`:** Follow `tools/vanguard/rules/CODING_STANDARDS.md`. Keep functions `<= 50` lines, `<= 5` parameters, `<= 4` nesting levels, and `<= 12` complexity. Match namespaces to directory paths.
- **Acyclic `DAG`:** Keep all `include/dreadnought/<module>/` headers strictly within the `ModuleDagSpec` topological order.
- **Doxygen and Style:** Add `///` Doxygen comments to every declaration. Write active British English `ASD-STE100` prose of `<= 25` words (`<= 20` procedural) with metric `SI` units (`B`, `kB`, `MB`, `ms`, `s`, `Hz`).
- **Coverage and Sanitisers:** Maintain `gcov` at `>= 90%` lines, `>= 95%` functions, and `>= 70%` branches (`>= 80%` lines and `>= 60%` branches per file). Keep `ASan`/`UBSan` and `libFuzzer` suites green.
- **Commit Reports:** Include a `docs/reports/commits/YYYY-MM-DD-<slug>.md` report with an Executive Summary, Mermaid and `SVG` visuals, and LaTeX maths for substantive commits.
- **Manifest Schema Compliance:** Keep `vanguard.toml` free of unknown sections, unrecognised keys, alias conflicts, and invalid value types.
- **Release Evidence and Assurance Governance:** Keep `run_manifest.json`, `environment-check`, `escape-check`, `assurance-debt`, and `assurance-history` green. Record unrun container lanes as `INCOMPLETE`.

## Mandatory Verification Commands

```bash
python3 tools/gen_bindings.py --check
python3 tools/vanguard/vanguard.py format .
python3 tools/vanguard/vanguard.py dag .
python3 tools/vanguard/vanguard.py doxygen . build
python3 tools/vanguard/vanguard.py ste100 . build
python3 tools/vanguard/vanguard.py code-standards . build
python3 tools/vanguard/vanguard.py coverage . build
python3 tools/vanguard/vanguard.py sanitisers . build
python3 tools/vanguard/vanguard.py test-matrix . build
python3 tools/vanguard/vanguard.py sysml-verify . build
python3 tools/vanguard/vanguard.py commit-report . --rev HEAD
python3 tools/vanguard/vanguard.py environment-check .
python3 tools/vanguard/vanguard.py escape-check .
python3 tools/vanguard/vanguard.py assurance-debt .
python3 tools/vanguard/vanguard.py assurance-history . build
python3 tools/vanguard/vanguard.py incident-policy . --check --vanguard-rel tools/vanguard
```

## Agent Skills

Discover Vanguard skills under `tools/vanguard/.agents/skills/*/SKILL.md` (`16` skills):

- **Incident Response:** `engineering-incident-response`.

- **Requirements Capture:** `greenfield-requirements-capture`, `feature-requirements-capture`.
- **Environments and Reproducibility:** `verification-environment-provisioning`, `verification-environment-diagnosis`, `toolchain-upgrade-assessment`, `reproducibility-assessment`.
- **Escapes and Rule Governance:** `defect-escape-analysis`, `verification-rule-development`, `verification-integrity-review`.
- **Corpus and History:** `regression-corpus-maintenance`, `post-release-assessment`.
- **Portfolio, Impact, Debt, and Releases:** `cross-project-validation`, `change-impact-analysis`, `assurance-debt-review`, `release-assurance-review`.
