"""Exclusive input focus delivers each raw input event to at most one focused surface."""

from z3 import And, Bool, Int, Not, Solver, sat, unsat

focused_surface = Int("focused_surface")
target_a = Bool("target_a")
target_b = Bool("target_b")

domain = And(
    focused_surface >= 0,
    focused_surface <= 2,
    target_a == (focused_surface == 1),
    target_b == (focused_surface == 2),
)

claim = Not(And(target_a, target_b))

witness = And(focused_surface == 1, target_a, Not(target_b))

# Faulty rule: deliver raw events to both surfaces whenever focus is non-zero.
mutant_domain = And(
    focused_surface >= 0,
    focused_surface <= 2,
    target_a == (focused_surface > 0),
    target_b == (focused_surface > 0),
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
