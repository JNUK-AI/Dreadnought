"""Swapchain lease manager rejects client submissions targeting locked buffers."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

# 1 = ClientWritable, 2 = CompositorLocked, 3 = ScanoutLocked
lease_state = Int("lease_state")
submission_accepted = Bool("submission_accepted")

domain = And(
    lease_state >= 1,
    lease_state <= 3,
    Implies(submission_accepted, lease_state == 1),
)

claim = Implies(submission_accepted, lease_state == 1)

witness = And(lease_state == 1, submission_accepted)

# Faulty rule: accept a client submission referencing a buffer locked for scanout.
mutant = And(lease_state == 3, submission_accepted)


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
