"""Connected display outputs maintain disjoint backbuffers and independent VBlank clocks."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

out_a = Int("out_a")
out_b = Int("out_b")
hz_a = Int("hz_a")
hz_b = Int("hz_b")
buf_a0 = Int("buf_a0")
buf_a1 = Int("buf_a1")
buf_b0 = Int("buf_b0")
buf_b1 = Int("buf_b1")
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
    out_a >= 1,
    out_b >= 1,
    out_a != out_b,
    hz_a == 60,
    hz_b == 120,
    buf_a0 != buf_a1,
    buf_b0 != buf_b1,
    buf_a0 != buf_b0,
    buf_a0 != buf_b1,
    buf_a1 != buf_b0,
    buf_a1 != buf_b1,
    vblank_a >= 0,
    vblank_b >= 0,
    slot_a >= 0,
    slot_a <= 1,
    slot_b >= 0,
    slot_b <= 1,
    Implies(
        tick_b,
        And(
            vblank_b_next == vblank_b + 1,
            slot_b_next == 1 - slot_b,
            vblank_a_next == vblank_a,
            slot_a_next == slot_a,
        ),
    ),
)

claim = Implies(
    tick_b,
    And(vblank_b_next == vblank_b + 1, vblank_a_next == vblank_a, slot_a_next == slot_a),
)

witness = And(
    out_a == 1,
    out_b == 2,
    buf_a0 == 10,
    buf_a1 == 11,
    buf_b0 == 20,
    buf_b1 == 21,
    vblank_a == 4,
    vblank_b == 8,
    slot_a == 0,
    slot_b == 1,
    tick_b,
    vblank_a_next == 4,
    vblank_b_next == 9,
    slot_a_next == 0,
    slot_b_next == 0,
)

# Faulty rule: ticking output B also flips the backbuffer slot on output A.
mutant = And(tick_b, slot_a_next != slot_a)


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
