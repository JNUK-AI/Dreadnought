"""Replacement WM adoption requires an authenticated sealed atomic snapshot."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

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
    live_outputs >= 0,
    live_surfaces >= 0,
    snapshot_version_prev >= 0,
    Implies(
        adoption_committed,
        And(
            wm_authenticated,
            snapshot_sealed,
            snap_outputs == live_outputs,
            snap_surfaces == live_surfaces,
            snapshot_version_next > snapshot_version_prev,
        ),
    ),
)

claim = Implies(
    adoption_committed,
    And(
        wm_authenticated,
        snapshot_sealed,
        snap_outputs == live_outputs,
        snap_surfaces == live_surfaces,
        snapshot_version_next > snapshot_version_prev,
    ),
)

witness = And(
    wm_authenticated,
    snapshot_sealed,
    adoption_committed,
    live_outputs == 2,
    snap_outputs == 2,
    live_surfaces == 4,
    snap_surfaces == 4,
    snapshot_version_prev == 1,
    snapshot_version_next == 2,
)

# Faulty rule: commit replacement WM adoption from an incomplete snapshot.
mutant = And(adoption_committed, snap_surfaces != live_surfaces)


def main() -> None:
    """Execute soundness, witness, and mutant checks under Z3."""
    for name, expr, expected in (
        ("counterexample", Not(claim), unsat),
        ("witness", And(claim, witness), sat),
        ("mutant", And(claim, Not(mutant)), sat),
    ):
        solver = Solver()
        solver.add(domain, expr)
        actual = solver.check()
        if actual != expected:
            raise RuntimeError(f"{name}: expected {expected}, got {actual}")


if __name__ == "__main__":
    main()
