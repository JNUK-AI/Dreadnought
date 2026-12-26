"""Semantic accessibility exports require authorised readers and expose zero pixels."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

reader_badge = Int("reader_badge")
caller_badge = Int("caller_badge")
cap_valid = Bool("cap_valid")
snapshot_exported = Bool("snapshot_exported")
pixel_bytes_exposed = Int("pixel_bytes_exposed")

domain = And(
    pixel_bytes_exposed == 0,
    snapshot_exported == And(reader_badge > 0, caller_badge == reader_badge, cap_valid),
)

claim = Implies(
    snapshot_exported,
    And(caller_badge > 0, caller_badge == reader_badge, pixel_bytes_exposed == 0),
)

witness = And(reader_badge == 55, caller_badge == 55, cap_valid, snapshot_exported, pixel_bytes_exposed == 0)

# Faulty rule: export semantic tree metadata without checking the reader badge.
mutant_domain = And(pixel_bytes_exposed == 0, snapshot_exported == cap_valid)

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
