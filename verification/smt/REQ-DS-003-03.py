"""Capability-checked control endpoint accepts messages only with valid metadata, header, and object authority."""

from z3 import And, Bool, Implies, Not, Or, Solver, sat, unsat

endpoint_open = Bool("endpoint_open")
metadata_valid = Bool("metadata_valid")
header_valid = Bool("header_valid")
payload_matches = Bool("payload_matches")
session_op = Bool("session_op")
cap_valid = Bool("cap_valid")
accepted = Bool("accepted")

domain = And(
    Implies(
        accepted,
        And(
            endpoint_open,
            metadata_valid,
            header_valid,
            payload_matches,
            Or(session_op, cap_valid),
        ),
    ),
)

claim = Implies(
    accepted,
    And(endpoint_open, metadata_valid, header_valid, payload_matches, Or(session_op, cap_valid)),
)

witness = And(
    endpoint_open,
    metadata_valid,
    header_valid,
    payload_matches,
    Not(session_op),
    cap_valid,
    accepted,
)

# Faulty rule: accept an object control message without a valid capability or metadata.
mutant = And(accepted, Not(session_op), Not(cap_valid))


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
