"""Layout transactions advance monotonically without blocking steady-state client frames."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

wm_session_valid = Bool("wm_session_valid")
last_serial = Int("last_serial")
candidate_serial = Int("candidate_serial")
next_serial = Int("next_serial")
tx_accepted = Bool("tx_accepted")
client_frame_blocked = Bool("client_frame_blocked")

domain = And(
    last_serial >= 0,
    Not(client_frame_blocked),
    Implies(
        tx_accepted,
        And(wm_session_valid, candidate_serial > last_serial, next_serial == candidate_serial),
    ),
    Implies(Not(tx_accepted), next_serial == last_serial),
)

claim = Implies(
    tx_accepted,
    And(wm_session_valid, candidate_serial > last_serial, next_serial == candidate_serial, Not(client_frame_blocked)),
)

witness = And(
    wm_session_valid,
    last_serial == 3,
    candidate_serial == 4,
    next_serial == 4,
    tx_accepted,
    Not(client_frame_blocked),
)

# Faulty rule: accept a replayed or stale layout transaction serial.
mutant = And(tx_accepted, candidate_serial <= last_serial)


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
