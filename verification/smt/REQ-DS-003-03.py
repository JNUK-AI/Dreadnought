"""Capability-checked control endpoint accepts messages only with valid header and authority."""

from z3 import And, Bool, Implies, Not, Or, Solver, sat, unsat

endpoint_open = Bool("endpoint_open")
metadata_valid = Bool("metadata_valid")
header_valid = Bool("header_valid")
payload_matches = Bool("payload_matches")
session_op = Bool("session_op")
cap_valid = Bool("cap_valid")
kind_matches = Bool("kind_matches")
accepted = Bool("accepted")

domain = accepted == And(
    endpoint_open,
    metadata_valid,
    header_valid,
    payload_matches,
    Or(session_op, And(cap_valid, kind_matches)),
)

claim = Implies(
    accepted,
    And(endpoint_open, metadata_valid, header_valid, payload_matches, Or(session_op, kind_matches)),
)

witness = And(
    endpoint_open, metadata_valid, header_valid, payload_matches,
    Not(session_op), cap_valid, kind_matches, accepted,
)

# Faulty rule: accept object messages without checking object kind match.
mutant_domain = accepted == And(
    endpoint_open, metadata_valid, header_valid, payload_matches, Or(session_op, cap_valid),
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
