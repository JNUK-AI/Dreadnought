"""Surface role policy applies server-side decorations unless an exempt role is negotiated."""

from z3 import And, Bool, Implies, Not, Or, Solver, sat, unsat

valid_role = Bool("valid_role")
exempt_role = Bool("exempt_role")
wm_negotiated = Bool("wm_negotiated")
ssd_applied = Bool("ssd_applied")

domain = ssd_applied == And(valid_role, Or(Not(exempt_role), Not(wm_negotiated)))

claim = Implies(valid_role, ssd_applied == Not(And(exempt_role, wm_negotiated)))

witness = And(valid_role, exempt_role, Not(wm_negotiated), ssd_applied)

# Faulty rule: skip SSD chrome whenever a client claims an exempt role without WM consent.
mutant_domain = ssd_applied == And(valid_role, Not(exempt_role))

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
