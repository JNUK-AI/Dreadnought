"""Disconnected monitor evacuation migrates surfaces cleanly onto a surviving output."""

from z3 import And, Bool, If, Implies, Int, Not, Solver, sat, unsat

removed_id = Int("removed_id")
survivor_id = Int("survivor_id")
migrated_output = Int("migrated_output")
stranded_count = Int("stranded_count")
output_removed = Bool("output_removed")
has_survivor = Bool("has_survivor")
bounds_clamped = Bool("bounds_clamped")

domain = And(
    removed_id >= 1, survivor_id >= 1, survivor_id != removed_id,
    migrated_output == If(And(output_removed, has_survivor), survivor_id, 0),
    stranded_count == If(migrated_output == removed_id, 1, 0),
    Implies(And(output_removed, has_survivor), bounds_clamped),
)

claim = Implies(
    And(output_removed, has_survivor),
    And(migrated_output != removed_id, stranded_count == 0, bounds_clamped),
)

witness = And(
    removed_id == 2, survivor_id == 1, migrated_output == 1, stranded_count == 0,
    output_removed, has_survivor, bounds_clamped,
)

# Faulty rule: leave evacuated surfaces bound to the removed monitor identifier.
mutant_domain = And(
    removed_id >= 1, survivor_id >= 1, survivor_id != removed_id,
    migrated_output == removed_id,
    stranded_count == 1,
    bounds_clamped,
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
