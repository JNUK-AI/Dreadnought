"""Resize latch co-latches decorations and content onto one shared frame serial."""

from z3 import And, Bool, If, Implies, Int, Not, Solver, sat, unsat

# LatchState enumerators matching ResizeLatch.hpp.
Steady = 0
AwaitingClientAck = 1
CoLatchedAck = 2
CoLatchedMatteFallback = 3

prior_serial = Int("prior_serial")
pending_serial = Int("pending_serial")
ack_received = Bool("ack_received")
elapsed_ms = Int("elapsed_ms")
grace_ms = Int("grace_ms")
latch_state = Int("latch_state")
latched_ssd_serial = Int("latched_ssd_serial")
latched_frame_serial = Int("latched_frame_serial")
matte_active = Bool("matte_active")

advance = If(ack_received, True, elapsed_ms >= grace_ms)

domain = And(
    prior_serial >= 1,
    pending_serial > prior_serial,
    elapsed_ms >= 0,
    grace_ms == 100,
    latch_state == If(ack_received, CoLatchedAck, If(elapsed_ms >= grace_ms, CoLatchedMatteFallback, AwaitingClientAck)),
    latched_ssd_serial == If(advance, pending_serial, prior_serial),
    latched_frame_serial == If(advance, pending_serial, prior_serial),
    matte_active == (latch_state == CoLatchedMatteFallback),
)

claim = And(
    latched_ssd_serial == latched_frame_serial,
    Implies(latch_state == CoLatchedMatteFallback, matte_active),
)

witness = And(
    prior_serial == 1,
    pending_serial == 2,
    Not(ack_received),
    elapsed_ms == 100,
    grace_ms == 100,
    latch_state == CoLatchedMatteFallback,
    matte_active,
    latched_ssd_serial == 2,
    latched_frame_serial == 2,
)

# Faulty rule: latch decorations immediately before the client serial advances.
mutant_domain = And(
    prior_serial >= 1, pending_serial > prior_serial, elapsed_ms >= 0, grace_ms == 100,
    latched_ssd_serial == pending_serial,
    latched_frame_serial == If(advance, pending_serial, prior_serial),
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
