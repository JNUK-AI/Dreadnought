"""Surface role policy applies server-side decorations unless an exempt role is negotiated."""

from z3 import And, Bool, Implies, Not, Solver, sat, unsat

valid_role = Bool("valid_role")
exempt_role = Bool("exempt_role")
wm_negotiated = Bool("wm_negotiated")
ssd_applied = Bool("ssd_applied")

domain = And(
    Implies(valid_role, Implies(Not(And(exempt_role, wm_negotiated)), ssd_applied)),
    Implies(And(valid_role, exempt_role, wm_negotiated), Not(ssd_applied)),
)

claim = Implies(
    And(valid_role, Not(And(exempt_role, wm_negotiated))),
    ssd_applied,
)

witness = And(valid_role, exempt_role, Not(wm_negotiated), ssd_applied)

# Faulty rule: drop server-side decorations on an unnegotiated borderless request.
mutant = And(valid_role, exempt_role, Not(wm_negotiated), Not(ssd_applied))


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
