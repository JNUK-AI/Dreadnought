"""Each active surface holds exactly one valid colour space identifier."""

from z3 import And, Bool, If, Implies, Int, Not, Solver, sat, unsat

surface_active = Bool("surface_active")
raw_space = Int("raw_space")
assigned_spaces = Int("assigned_spaces")
colour_space_id = Int("colour_space_id")

normalised_space = If(And(raw_space >= 1, raw_space <= 4), raw_space, 1)

domain = And(
    assigned_spaces == If(surface_active, 1, 0),
    colour_space_id == If(surface_active, normalised_space, 0),
)

claim = Implies(
    surface_active,
    And(assigned_spaces == 1, colour_space_id >= 1, colour_space_id <= 4),
)

witness = And(surface_active, raw_space == 2, assigned_spaces == 1, colour_space_id == 2)

# Faulty rule: an active surface stores two conflicting colour space slots.
mutant_domain = And(
    assigned_spaces == If(surface_active, 2, 0),
    colour_space_id == If(surface_active, normalised_space, 0),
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
