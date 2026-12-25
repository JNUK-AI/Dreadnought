"""Exclusive input focus delivers each raw input event to at most one focused surface."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

focused_surface = Int("focused_surface")
target_a = Bool("target_a")
target_b = Bool("target_b")

domain = And(
    focused_surface >= 0,
    focused_surface <= 2,
    Implies(target_a, focused_surface == 1),
    Implies(target_b, focused_surface == 2),
)

claim = Not(And(target_a, target_b))

witness = And(focused_surface == 1, target_a, Not(target_b))

# Faulty rule: broadcast raw input to both surfaces simultaneously.
mutant = And(target_a, target_b)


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
