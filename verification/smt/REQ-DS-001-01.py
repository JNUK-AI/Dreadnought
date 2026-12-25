"""Each active surface holds exactly one valid colour space identifier."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

surface_active = Bool("surface_active")
assigned_spaces = Int("assigned_spaces")
colour_space_id = Int("colour_space_id")

domain = And(
    Implies(
        surface_active,
        And(assigned_spaces == 1, colour_space_id >= 1, colour_space_id <= 4),
    ),
    Implies(Not(surface_active), And(assigned_spaces == 0, colour_space_id == 0)),
)

claim = Implies(
    surface_active,
    And(assigned_spaces == 1, colour_space_id >= 1, colour_space_id <= 4),
)

witness = And(surface_active, assigned_spaces == 1, colour_space_id == 2)

# Faulty rule: an active surface carries two conflicting colour spaces at once.
mutant = And(surface_active, assigned_spaces == 2)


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
