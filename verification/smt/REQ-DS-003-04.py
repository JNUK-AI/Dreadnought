"""Multi-region surface frames compose 1 to 16 shared-memory segments of at most 4194304 B each."""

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
    Implies(
        accepted,
        And(
            segments >= 1,
            segments <= MAX_SEGMENTS,
            max_seg_bytes >= 1,
            max_seg_bytes <= MAX_SEGMENT_BYTES,
            total_frame_bytes > 0,
            total_frame_bytes <= segments * max_seg_bytes,
        ),
    ),
)

claim = Implies(
    accepted,
    And(
        segments <= MAX_SEGMENTS,
        max_seg_bytes <= MAX_SEGMENT_BYTES,
        total_frame_bytes <= MAX_TOTAL_BYTES,
    ),
)

# 3840x2160 32-bit frame (33177600 B) fits across 8 segments of 4194304 B each.
witness = And(
    accepted,
    segments == 8,
    max_seg_bytes == MAX_SEGMENT_BYTES,
    total_frame_bytes == 33177600,
)

# Faulty rule: accept a surface frame exceeding 16 segments.
mutant = And(accepted, segments == 17, max_seg_bytes == MAX_SEGMENT_BYTES)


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
