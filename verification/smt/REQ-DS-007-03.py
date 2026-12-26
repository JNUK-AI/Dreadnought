"""Placement policy denies unprivileged client global warps and restores saved entries."""

from z3 import And, Bool, Implies, Not, Or, Solver, sat, unsat

client_global_req = Bool("client_global_req")
wm_privileged = Bool("wm_privileged")
has_saved_entry = Bool("has_saved_entry")
placement_accepted = Bool("placement_accepted")
restored_saved = Bool("restored_saved")

allowed = Or(Not(client_global_req), wm_privileged)

domain = And(
    placement_accepted == allowed,
    restored_saved == And(Not(client_global_req), has_saved_entry),
)

claim = And(
    Implies(And(client_global_req, Not(wm_privileged)), Not(placement_accepted)),
    Implies(And(Not(client_global_req), has_saved_entry), And(placement_accepted, restored_saved)),
)

witness = And(Not(client_global_req), Not(wm_privileged), has_saved_entry, placement_accepted, restored_saved)

# Faulty rule: accept explicit global coordinate requests from unprivileged clients.
mutant_domain = And(
    placement_accepted,
    restored_saved == And(Not(client_global_req), has_saved_entry),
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
