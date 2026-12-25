"""Duplicate shortcut arbitration grants window manager priority and first-registered client precedence."""

from z3 import And, Bool, Implies, Int, Not, Or, Solver, sat, unsat

existing_is_wm = Bool("existing_is_wm")
candidate_is_wm = Bool("candidate_is_wm")
winner_is_existing = Bool("winner_is_existing")
winner_is_candidate = Bool("winner_is_candidate")
conflict_reported = Bool("conflict_reported")
chord_owners = Int("chord_owners")

domain = And(
    chord_owners == 1,
    winner_is_existing != winner_is_candidate,
    Implies(existing_is_wm, And(winner_is_existing, conflict_reported)),
    Implies(And(Not(existing_is_wm), Not(candidate_is_wm)), And(winner_is_existing, conflict_reported)),
    Implies(And(Not(existing_is_wm), candidate_is_wm), winner_is_candidate),
)

claim = And(
    Or(winner_is_existing, winner_is_candidate),
    Implies(existing_is_wm, winner_is_existing),
    Implies(And(Not(existing_is_wm), candidate_is_wm), winner_is_candidate),
)

witness = And(Not(existing_is_wm), candidate_is_wm, winner_is_candidate, Not(winner_is_existing))

# Faulty rule: allow a later client chord to pre-empt an active window manager chord.
mutant = And(existing_is_wm, Not(candidate_is_wm), winner_is_candidate)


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
