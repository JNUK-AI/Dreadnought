"""Placement policy denies unprivileged client global warps and restores saved placements."""

from z3 import And, Bool, Implies, Not, Solver, sat, unsat

client_global_req = Bool("client_global_req")
wm_privileged = Bool("wm_privileged")
has_saved_entry = Bool("has_saved_entry")
placement_accepted = Bool("placement_accepted")
restored_saved = Bool("restored_saved")

domain = And(
    Implies(And(client_global_req, Not(wm_privileged)), Not(placement_accepted)),
    Implies(And(Not(client_global_req), has_saved_entry), And(placement_accepted, restored_saved)),
)

claim = And(
    Implies(And(client_global_req, Not(wm_privileged)), Not(placement_accepted)),
    Implies(And(Not(client_global_req), has_saved_entry), And(placement_accepted, restored_saved)),
)

witness = And(
    Not(client_global_req),
    Not(wm_privileged),
    has_saved_entry,
    placement_accepted,
    restored_saved,
)

# Faulty rule: accept an unprivileged client global coordinate placement request.
mutant = And(client_global_req, Not(wm_privileged), placement_accepted)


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
