"""Disconnected monitor evacuation migrates surfaces cleanly onto an active surviving output."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

removed_id = Int("removed_id")
survivor_id = Int("survivor_id")
migrated_output = Int("migrated_output")
stranded_count = Int("stranded_count")
output_removed = Bool("output_removed")
has_survivor = Bool("has_survivor")
bounds_clamped = Bool("bounds_clamped")

domain = And(
    removed_id >= 1,
    survivor_id >= 1,
    survivor_id != removed_id,
    Implies(
        And(output_removed, has_survivor),
        And(migrated_output == survivor_id, bounds_clamped, stranded_count == 0),
    ),
)

claim = Implies(
    And(output_removed, has_survivor),
    And(migrated_output == survivor_id, migrated_output != removed_id, bounds_clamped, stranded_count == 0),
)

witness = And(
    removed_id == 2,
    survivor_id == 1,
    migrated_output == 1,
    stranded_count == 0,
    output_removed,
    has_survivor,
    bounds_clamped,
)

# Faulty rule: leave surfaces stranded on the disconnected output identifier.
mutant = And(output_removed, has_survivor, migrated_output == removed_id)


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
