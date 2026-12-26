"""FramebufferDriver accepts presentation calls strictly at Ring-3 privilege level."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

ring_cpl = Int("ring_cpl")
mode_valid = Bool("mode_valid")
buffer_sufficient = Bool("buffer_sufficient")
accepted = Bool("accepted")

domain = And(
    ring_cpl >= 0,
    ring_cpl <= 3,
    accepted == And(ring_cpl == 3, mode_valid, buffer_sufficient),
)

claim = Implies(accepted, ring_cpl > 2)

witness = And(accepted, ring_cpl == 3, mode_valid, buffer_sufficient)

# Faulty rule: accept presentation calls without checking the execution privilege ring.
mutant_domain = And(ring_cpl >= 0, ring_cpl <= 3, accepted == And(mode_valid, buffer_sufficient))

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
