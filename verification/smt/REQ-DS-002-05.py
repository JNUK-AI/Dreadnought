"""Shortcut activation emits only activation identity without exposing unrelated raw input."""

from z3 import And, Bool, Implies, Not, Solver, sat, unsat

chord_matched = Bool("chord_matched")
activation_emitted = Bool("activation_emitted")
raw_delivered = Bool("raw_delivered")
raw_fields_exposed = Bool("raw_fields_exposed")

domain = And(
    activation_emitted == chord_matched,
    raw_delivered == Not(chord_matched),
    raw_fields_exposed == raw_delivered,
)

claim = Implies(activation_emitted, And(Not(raw_delivered), Not(raw_fields_exposed)))

witness = And(chord_matched, activation_emitted, Not(raw_delivered), Not(raw_fields_exposed))

# Faulty rule: forward raw keystrokes even when a global shortcut matched.
mutant_domain = And(
    activation_emitted == chord_matched,
    raw_delivered,
    raw_fields_exposed,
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
