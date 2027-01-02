"""Duplicate shortcut arbitration grants window manager priority and first client precedence."""

from z3 import And, Bool, Implies, Not, Or, Solver, sat, unsat

existing_is_wm = Bool("existing_is_wm")
candidate_is_wm = Bool("candidate_is_wm")
candidate_kind_valid = Bool("candidate_kind_valid")
winner_is_existing = Bool("winner_is_existing")
winner_is_candidate = Bool("winner_is_candidate")
conflict_reported = Bool("conflict_reported")

candidate_preempts = And(candidate_kind_valid, Not(existing_is_wm), candidate_is_wm)

domain = And(
    winner_is_candidate == candidate_preempts,
    winner_is_existing == Not(candidate_preempts),
    conflict_reported == Or(Not(candidate_kind_valid), existing_is_wm, Not(candidate_is_wm)),
)

claim = And(
    winner_is_existing != winner_is_candidate,
    Implies(Not(candidate_kind_valid), And(winner_is_existing, conflict_reported)),
    Implies(existing_is_wm, winner_is_existing),
    Implies(And(candidate_kind_valid, Not(existing_is_wm), candidate_is_wm), winner_is_candidate),
    Implies(
        And(candidate_kind_valid, Not(existing_is_wm), Not(candidate_is_wm)),
        And(winner_is_existing, conflict_reported),
    ),
)

witness = And(
    candidate_kind_valid,
    Not(existing_is_wm),
    candidate_is_wm,
    winner_is_candidate,
    Not(winner_is_existing),
    Not(conflict_reported),
)

# Faulty rule: let an invalid or later registrant override an existing binding.
mutant_domain = And(
    Not(candidate_kind_valid),
    winner_is_candidate,
    Not(winner_is_existing),
    Not(conflict_reported),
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
