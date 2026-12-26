"""Resize latch co-latches decorations and content onto one shared frame serial."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

prior_serial = Int("prior_serial")
pending_serial = Int("pending_serial")
ack_received = Bool("ack_received")
elapsed_ms = Int("elapsed_ms")
grace_ms = Int("grace_ms")
latched_ssd_serial = Int("latched_ssd_serial")
latched_frame_serial = Int("latched_frame_serial")
matte_active = Bool("matte_active")

domain = And(
    prior_serial >= 1,
    pending_serial > prior_serial,
    elapsed_ms >= 0,
    grace_ms == 100,
    Implies(
        ack_received,
        And(
            latched_ssd_serial == pending_serial,
            latched_frame_serial == pending_serial,
            Not(matte_active),
        ),
    ),
    Implies(
        And(Not(ack_received), elapsed_ms < grace_ms),
        And(
            latched_ssd_serial == prior_serial,
            latched_frame_serial == prior_serial,
            Not(matte_active),
        ),
    ),
    Implies(
        And(Not(ack_received), elapsed_ms >= grace_ms),
        And(
            latched_ssd_serial == pending_serial,
            latched_frame_serial == pending_serial,
            matte_active,
        ),
    ),
)

claim = latched_ssd_serial == latched_frame_serial

witness = And(
    prior_serial == 1,
    pending_serial == 2,
    Not(ack_received),
    elapsed_ms == 100,
    matte_active,
    latched_ssd_serial == 2,
    latched_frame_serial == 2,
)

# Faulty rule: decorations latch the pending serial while content holds the prior serial.
mutant = And(latched_ssd_serial == pending_serial, latched_frame_serial == prior_serial)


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
