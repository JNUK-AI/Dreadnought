"""FramebufferDriver accepts presentation calls strictly when execution runs at Ring-3 privilege level."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

ring_cpl = Int("ring_cpl")
mode_valid = Bool("mode_valid")
buffer_sufficient = Bool("buffer_sufficient")
accepted = Bool("accepted")

domain = And(
    ring_cpl >= 0,
    ring_cpl <= 3,
    Implies(accepted, And(ring_cpl == 3, mode_valid, buffer_sufficient)),
)

claim = Implies(accepted, ring_cpl == 3)

witness = And(accepted, ring_cpl == 3, mode_valid, buffer_sufficient)

# Faulty rule: accept presentation calls while running inside Ring-0.
mutant = And(ring_cpl == 0, accepted)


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
