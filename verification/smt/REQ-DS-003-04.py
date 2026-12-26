"""Multi-region surface frames compose 1 to 16 shared-memory segments of at most 4194304 B."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

MAX_SEGMENTS = 16
MAX_SEGMENT_BYTES = 4194304
MAX_TOTAL_BYTES = MAX_SEGMENTS * MAX_SEGMENT_BYTES

segments = Int("segments")
max_seg_bytes = Int("max_seg_bytes")
total_frame_bytes = Int("total_frame_bytes")
accepted = Bool("accepted")

domain = And(
    segments >= 0,
    max_seg_bytes >= 0,
    total_frame_bytes >= 0,
    accepted == And(
        segments >= 1,
        segments <= MAX_SEGMENTS,
        max_seg_bytes >= 1,
        max_seg_bytes <= MAX_SEGMENT_BYTES,
        total_frame_bytes > 0,
        total_frame_bytes <= segments * max_seg_bytes,
    ),
)

claim = Implies(accepted, total_frame_bytes <= MAX_TOTAL_BYTES)

witness = And(accepted, segments == 8, max_seg_bytes == MAX_SEGMENT_BYTES, total_frame_bytes == 33177600)

# Faulty rule: omit the upper bound on segment count per surface frame.
mutant_domain = And(
    segments >= 0, max_seg_bytes >= 0, total_frame_bytes >= 0,
    accepted == And(
        segments >= 1, max_seg_bytes >= 1, max_seg_bytes <= MAX_SEGMENT_BYTES,
        total_frame_bytes > 0, total_frame_bytes <= segments * max_seg_bytes,
    ),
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
