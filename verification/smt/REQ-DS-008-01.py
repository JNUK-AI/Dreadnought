"""Badge-authenticated supervisor restarts enforce bounded exponential backoff."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

expected_sup_badge = Int("expected_sup_badge")
caller_badge = Int("caller_badge")
cap_valid = Bool("cap_valid")
attempt_index = Int("attempt_index")
max_attempts = Int("max_attempts")
delay_ms = Int("delay_ms")
restart_scheduled = Bool("restart_scheduled")
halted_failed = Bool("halted_failed")

domain = And(
    max_attempts == 5,
    attempt_index >= 0,
    Implies(
        restart_scheduled,
        And(
            expected_sup_badge != 0,
            caller_badge == expected_sup_badge,
            cap_valid,
            attempt_index < max_attempts,
            delay_ms >= 100,
            delay_ms <= 1600,
            Not(halted_failed),
        ),
    ),
    Implies(
        halted_failed,
        And(attempt_index >= max_attempts, Not(restart_scheduled)),
    ),
)

claim = And(
    Implies(
        restart_scheduled,
        And(
            expected_sup_badge != 0,
            caller_badge == expected_sup_badge,
            cap_valid,
            attempt_index < max_attempts,
            delay_ms >= 100,
            delay_ms <= 1600,
        ),
    ),
    Implies(attempt_index >= max_attempts, Not(restart_scheduled)),
)

witness = And(
    expected_sup_badge == 42,
    caller_badge == 42,
    cap_valid,
    attempt_index == 4,
    delay_ms == 1600,
    restart_scheduled,
    Not(halted_failed),
)

# Faulty rule: schedule an unauthenticated restart beyond the backoff cap.
mutant = And(restart_scheduled, delay_ms > 1600)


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
