"""Swapchain lease manager rejects client submissions targeting locked buffers."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

# 1 = ClientWritable, 2 = CompositorLocked, 3 = ScanoutLocked
lease_state = Int("lease_state")
submission_accepted = Bool("submission_accepted")

domain = And(lease_state >= 1, lease_state <= 3, submission_accepted == (lease_state == 1))

claim = Not(And(submission_accepted, lease_state != 1))

witness = And(lease_state == 1, submission_accepted)

# Faulty rule: accept submissions while the buffer is locked for scanout.
mutant_domain = And(lease_state >= 1, lease_state <= 3, submission_accepted == (lease_state >= 1))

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
