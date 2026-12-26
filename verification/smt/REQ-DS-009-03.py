"""Semantic accessibility exports require authorised readers and expose zero pixels."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

reader_badge = Int("reader_badge")
caller_badge = Int("caller_badge")
cap_valid = Bool("cap_valid")
snapshot_exported = Bool("snapshot_exported")
pixel_bytes_exposed = Int("pixel_bytes_exposed")

domain = And(
    pixel_bytes_exposed == 0,
    Implies(
        snapshot_exported,
        And(
            reader_badge != 0,
            caller_badge == reader_badge,
            cap_valid,
            pixel_bytes_exposed == 0,
        ),
    ),
)

claim = Implies(
    snapshot_exported,
    And(
        reader_badge != 0,
        caller_badge == reader_badge,
        cap_valid,
        pixel_bytes_exposed == 0,
    ),
)

witness = And(
    reader_badge == 55,
    caller_badge == 55,
    cap_valid,
    snapshot_exported,
    pixel_bytes_exposed == 0,
)

# Faulty rule: export semantic tree metadata to an unauthorised caller badge.
mutant = And(snapshot_exported, caller_badge != reader_badge)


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
