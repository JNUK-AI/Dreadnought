"""Resize dimensions latch via acknowledgement only when serial and size match."""

from z3 import And, Bool, Implies, Int, Not, Or, Solver, sat, unsat

proposal_serial = Int("proposal_serial")
ack_serial = Int("ack_serial")
proposal_width = Int("proposal_width")
ack_width = Int("ack_width")
proposal_height = Int("proposal_height")
ack_height = Int("ack_height")
ack_received = Bool("ack_received")
resize_latched_ack = Bool("resize_latched_ack")

domain = And(
    proposal_serial >= 1, proposal_width >= 1, proposal_height >= 1,
    resize_latched_ack == And(
        ack_received,
        ack_serial == proposal_serial,
        ack_width == proposal_width,
        ack_height == proposal_height,
    ),
)

claim = Implies(
    Or(ack_serial != proposal_serial, ack_width != proposal_width, ack_height != proposal_height),
    Not(resize_latched_ack),
)

witness = And(
    proposal_serial == 5, ack_serial == 5, proposal_width == 1280, ack_width == 1280,
    proposal_height == 720, ack_height == 720, ack_received, resize_latched_ack,
)

# Faulty rule: ignore serial mismatch when latching client resize acknowledgements.
mutant_domain = And(
    proposal_serial >= 1, proposal_width >= 1, proposal_height >= 1,
    resize_latched_ack == And(ack_received, ack_width == proposal_width, ack_height == proposal_height),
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
