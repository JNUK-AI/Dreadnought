"""Resize dimensions latch via acknowledgement only when serial and size match the proposal."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

proposal_serial = Int("proposal_serial")
ack_serial = Int("ack_serial")
proposal_width = Int("proposal_width")
ack_width = Int("ack_width")
proposal_height = Int("proposal_height")
ack_height = Int("ack_height")
ack_received = Bool("ack_received")
resize_latched_ack = Bool("resize_latched_ack")

domain = And(
    proposal_serial >= 1,
    proposal_width >= 1,
    proposal_height >= 1,
    Implies(
        resize_latched_ack,
        And(
            ack_received,
            ack_serial == proposal_serial,
            ack_width == proposal_width,
            ack_height == proposal_height,
        ),
    ),
)

claim = Implies(
    resize_latched_ack,
    And(
        ack_received,
        ack_serial == proposal_serial,
        ack_width == proposal_width,
        ack_height == proposal_height,
    ),
)

witness = And(
    proposal_serial == 5,
    ack_serial == 5,
    proposal_width == 1280,
    ack_width == 1280,
    proposal_height == 720,
    ack_height == 720,
    ack_received,
    resize_latched_ack,
)

# Faulty rule: latch a mismatched client acknowledgement serial.
mutant = And(resize_latched_ack, ack_serial != proposal_serial)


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
