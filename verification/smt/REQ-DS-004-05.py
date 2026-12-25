"""Accepted output modes stay inside dimension, stride, refresh, and milli-scale bounds without overflow."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

output_id = Int("output_id")
width_px = Int("width_px")
height_px = Int("height_px")
stride_bytes = Int("stride_bytes")
refresh_hz = Int("refresh_hz")
scale_milli = Int("scale_milli")
mode_ok = Bool("mode_ok")

domain = And(
    output_id >= 0,
    width_px >= 0,
    height_px >= 0,
    stride_bytes >= 0,
    refresh_hz >= 0,
    scale_milli >= 0,
    Implies(
        mode_ok,
        And(
            output_id > 0,
            width_px >= 64,
            width_px <= 16384,
            height_px >= 64,
            height_px <= 16384,
            stride_bytes >= width_px * 4,
            (stride_bytes % 4) == 0,
            refresh_hz >= 24,
            refresh_hz <= 480,
            scale_milli >= 1000,
            scale_milli <= 4000,
        ),
    ),
)

claim = Implies(
    mode_ok,
    And(
        stride_bytes >= width_px * 4,
        scale_milli >= 1000,
        scale_milli <= 4000,
        width_px <= 16384,
        height_px <= 16384,
    ),
)

witness = And(
    mode_ok,
    output_id == 1,
    width_px == 3840,
    height_px == 2160,
    stride_bytes == 15360,
    refresh_hz == 60,
    scale_milli == 1500,
)

# Faulty rule: accept zero or undersized stride causing row corruption.
mutant = And(mode_ok, stride_bytes < width_px * 4)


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
