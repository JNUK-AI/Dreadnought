"""Shortcut activation emits only activation identity without exposing unrelated raw input events."""

from z3 import And, Bool, Implies, Not, Solver, sat, unsat

chord_matched = Bool("chord_matched")
activation_emitted = Bool("activation_emitted")
raw_delivered = Bool("raw_delivered")
raw_fields_exposed = Bool("raw_fields_exposed")

domain = And(
    Implies(activation_emitted, And(chord_matched, Not(raw_delivered), Not(raw_fields_exposed))),
    Implies(raw_delivered, Not(chord_matched)),
)

claim = Implies(activation_emitted, And(Not(raw_delivered), Not(raw_fields_exposed)))

witness = And(chord_matched, activation_emitted, Not(raw_delivered), Not(raw_fields_exposed))

# Faulty rule: leak raw keystrokes alongside a shortcut activation notice.
mutant = And(activation_emitted, raw_fields_exposed)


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
