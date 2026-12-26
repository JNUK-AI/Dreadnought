"""Replacement WM adoption requires an authenticated sealed atomic snapshot."""

from z3 import And, Bool, If, Implies, Int, Not, Solver, sat, unsat

wm_authenticated = Bool("wm_authenticated")
snapshot_sealed = Bool("snapshot_sealed")
adoption_committed = Bool("adoption_committed")
live_outputs = Int("live_outputs")
snap_outputs = Int("snap_outputs")
live_surfaces = Int("live_surfaces")
snap_surfaces = Int("snap_surfaces")
snapshot_version_prev = Int("snapshot_version_prev")
snapshot_version_next = Int("snapshot_version_next")

domain = And(
    live_outputs >= 0, live_surfaces >= 0, snapshot_version_prev >= 0,
    adoption_committed == And(
        wm_authenticated,
        snapshot_sealed,
        snap_outputs == live_outputs,
        snap_surfaces == live_surfaces,
    ),
    snapshot_version_next == If(adoption_committed, snapshot_version_prev + 1, snapshot_version_prev),
)

claim = Implies(
    adoption_committed,
    And(wm_authenticated, snapshot_sealed, snap_surfaces == live_surfaces, snapshot_version_next > snapshot_version_prev),
)

witness = And(
    wm_authenticated, snapshot_sealed, adoption_committed,
    live_outputs == 2, snap_outputs == 2, live_surfaces == 4, snap_surfaces == 4,
    snapshot_version_prev == 1, snapshot_version_next == 2,
)

# Faulty rule: commit replacement WM adoption without checking surface count parity.
mutant_domain = And(
    live_outputs >= 0, live_surfaces >= 0, snapshot_version_prev >= 0,
    adoption_committed == And(wm_authenticated, snapshot_sealed, snap_outputs == live_outputs),
    snapshot_version_next == If(adoption_committed, snapshot_version_prev + 1, snapshot_version_prev),
)

def main() -> None:
    """Execute soundness, witness, and relaxed mutant checks under Z3."""
    for name, expr_list, expected in (
        ("counterexample", [domain, Not(claim)], unsat),
        ("witness", [domain, claim, witness], sat),
        ("mutant", [mutant_domain, Not(claim)], sat),
    ):
        solver = Solver()
        for expr in expr_list:
            solver.add(expr)
        actual = solver.check()
        if actual != expected:
            raise RuntimeError(f"{name}: expected {expected}, got {actual}")


if __name__ == "__main__":
    main()
