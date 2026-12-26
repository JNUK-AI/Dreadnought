"""Badge-authenticated supervisor restarts enforce bounded exponential backoff."""

from z3 import And, Bool, If, Implies, Int, Not, Solver, sat, unsat

expected_sup_badge = Int("expected_sup_badge")
caller_badge = Int("caller_badge")
cap_valid = Bool("cap_valid")
attempt_index = Int("attempt_index")
max_attempts = Int("max_attempts")
delay_ms = Int("delay_ms")
restart_scheduled = Bool("restart_scheduled")
halted_failed = Bool("halted_failed")

backoff = If(
    attempt_index == 0, 100,
    If(attempt_index == 1, 200,
       If(attempt_index == 2, 400,
          If(attempt_index == 3, 800, 1600))),
)

domain = And(
    max_attempts == 5,
    attempt_index >= 0,
    delay_ms == backoff,
    restart_scheduled == And(
        expected_sup_badge > 0,
        caller_badge == expected_sup_badge,
        cap_valid,
        attempt_index < max_attempts,
    ),
    halted_failed == (attempt_index >= max_attempts),
)

claim = And(
    Implies(restart_scheduled, And(delay_ms >= 100, delay_ms <= 1600, Not(halted_failed))),
    Implies(attempt_index >= max_attempts, Not(restart_scheduled)),
)

witness = And(
    expected_sup_badge == 42, caller_badge == 42, cap_valid, attempt_index == 4,
    max_attempts == 5, delay_ms == 1600, restart_scheduled, Not(halted_failed),
)

# Faulty rule: schedule unbounded restarts with uncapped backoff delays.
mutant_domain = And(
    max_attempts == 5, attempt_index >= 0, delay_ms == 3200,
    restart_scheduled == And(expected_sup_badge > 0, caller_badge == expected_sup_badge, cap_valid),
    halted_failed == False,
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
