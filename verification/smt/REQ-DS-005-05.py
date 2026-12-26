"""Connected display outputs maintain disjoint backbuffers and independent VBlank clocks."""

from z3 import And, Bool, If, Implies, Int, Not, Solver, sat, unsat

out_a = Int("out_a")
out_b = Int("out_b")
vblank_a = Int("vblank_a")
vblank_b = Int("vblank_b")
vblank_a_next = Int("vblank_a_next")
vblank_b_next = Int("vblank_b_next")
slot_a = Int("slot_a")
slot_b = Int("slot_b")
slot_a_next = Int("slot_a_next")
slot_b_next = Int("slot_b_next")
tick_b = Bool("tick_b")

domain = And(
    out_a >= 1, out_b >= 1, out_a != out_b,
    vblank_a >= 0, vblank_b >= 0,
    slot_a >= 0, slot_a <= 1, slot_b >= 0, slot_b <= 1,
    vblank_b_next == If(tick_b, vblank_b + 1, vblank_b),
    slot_b_next == If(tick_b, 1 - slot_b, slot_b),
    vblank_a_next == If(And(tick_b, out_a == out_b), vblank_a + 1, vblank_a),
    slot_a_next == If(And(tick_b, out_a == out_b), 1 - slot_a, slot_a),
)

claim = Implies(tick_b, And(vblank_b_next > vblank_b, vblank_a_next == vblank_a, slot_a_next == slot_a))

witness = And(
    out_a == 1, out_b == 2, vblank_a == 4, vblank_b == 8, slot_a == 0, slot_b == 1,
    tick_b, vblank_a_next == 4, vblank_b_next == 9, slot_a_next == 0, slot_b_next == 0,
)

# Faulty rule: ticking output B also toggles the backbuffer slot on output A.
mutant_domain = And(
    out_a >= 1, out_b >= 1, out_a != out_b,
    vblank_a >= 0, vblank_b >= 0, slot_a >= 0, slot_a <= 1, slot_b >= 0, slot_b <= 1,
    vblank_b_next == If(tick_b, vblank_b + 1, vblank_b),
    slot_b_next == If(tick_b, 1 - slot_b, slot_b),
    vblank_a_next == If(tick_b, vblank_a + 1, vblank_a),
    slot_a_next == If(tick_b, 1 - slot_a, slot_a),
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
