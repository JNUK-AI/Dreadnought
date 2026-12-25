"""Display region quotas cap display allocations at 48 of 64 system regions and bound each client."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

SYSTEM_POOL = 64
MAX_DISPLAY = 48
MIN_RESERVED = SYSTEM_POOL - MAX_DISPLAY

total_display = Int("total_display")
client_allocated = Int("client_allocated")
client_quota = Int("client_quota")
request_count = Int("request_count")
granted = Bool("granted")

domain = And(
    total_display >= 0,
    total_display <= MAX_DISPLAY,
    client_allocated >= 0,
    client_quota >= 1,
    client_quota <= MAX_DISPLAY,
    request_count >= 1,
    Implies(
        granted,
        And(
            client_allocated + request_count <= client_quota,
            total_display + request_count <= MAX_DISPLAY,
        ),
    ),
)

claim = Implies(
    granted,
    And(
        client_allocated + request_count <= client_quota,
        SYSTEM_POOL - (total_display + request_count) >= MIN_RESERVED,
    ),
)

witness = And(
    total_display == 40,
    client_allocated == 4,
    client_quota == 8,
    request_count == 4,
    granted,
)

# Faulty rule: grant regions beyond the 48-region display cap, starving system services.
mutant = And(total_display == 48, request_count == 1, granted)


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
