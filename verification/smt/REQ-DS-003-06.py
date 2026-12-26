"""Display region quotas cap allocations at 48 of 64 system regions and bound each client."""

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
    granted == And(
        client_allocated + request_count <= client_quota,
        total_display + request_count <= MAX_DISPLAY,
    ),
)

claim = Implies(granted, SYSTEM_POOL - (total_display + request_count) >= MIN_RESERVED)

witness = And(total_display == 40, client_allocated == 4, client_quota == 8, request_count == 4, granted)

# Faulty rule: enforce per-client quota but ignore the global 48-region display cap.
mutant_domain = And(
    total_display >= 0, total_display <= MAX_DISPLAY, client_allocated >= 0,
    client_quota >= 1, client_quota <= MAX_DISPLAY, request_count >= 1,
    granted == (client_allocated + request_count <= client_quota),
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
