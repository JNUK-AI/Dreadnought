"""Layout transactions advance monotonically without blocking steady-state client frames."""

from z3 import And, Bool, If, Implies, Int, Not, Solver, sat, unsat

wm_session_valid = Bool("wm_session_valid")
last_serial = Int("last_serial")
candidate_serial = Int("candidate_serial")
next_serial = Int("next_serial")
ops_valid = Bool("ops_valid")
tx_accepted = Bool("tx_accepted")
client_frame_blocked = Bool("client_frame_blocked")

domain = And(
    last_serial >= 0,
    Not(client_frame_blocked),
    tx_accepted == And(wm_session_valid, ops_valid, candidate_serial > last_serial),
    next_serial == If(tx_accepted, candidate_serial, last_serial),
)

claim = And(next_serial >= last_serial, Implies(tx_accepted, And(next_serial > last_serial, Not(client_frame_blocked))))

witness = And(
    wm_session_valid, ops_valid, last_serial == 3, candidate_serial == 4, next_serial == 4,
    tx_accepted, Not(client_frame_blocked),
)

# Faulty rule: accept stale or replayed transaction serials without strict increase.
mutant_domain = And(
    last_serial >= 0, Not(client_frame_blocked),
    tx_accepted == And(wm_session_valid, ops_valid, candidate_serial >= 0),
    next_serial == If(tx_accepted, candidate_serial, last_serial),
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
