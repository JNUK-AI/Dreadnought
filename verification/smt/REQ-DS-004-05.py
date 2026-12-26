"""Accepted output modes stay inside dimension, stride, refresh, and scale bounds."""

from z3 import And, Bool, Implies, Int, Not, Solver, sat, unsat

output_id = Int("output_id")
width_px = Int("width_px")
height_px = Int("height_px")
stride_bytes = Int("stride_bytes")
refresh_hz = Int("refresh_hz")
scale_milli = Int("scale_milli")
mode_ok = Bool("mode_ok")

domain = And(
    output_id >= 0, width_px >= 0, height_px >= 0, stride_bytes >= 0, refresh_hz >= 0, scale_milli >= 0,
    mode_ok == And(
        output_id > 0,
        width_px >= 64, width_px <= 16384,
        height_px >= 64, height_px <= 16384,
        stride_bytes >= width_px * 4,
        (stride_bytes % 4) == 0,
        stride_bytes * height_px <= 1073741824,
        refresh_hz >= 24, refresh_hz <= 480,
        scale_milli >= 1000, scale_milli <= 4000,
    ),
)

claim = Implies(mode_ok, And(stride_bytes >= 256, stride_bytes * height_px <= 1073741824, scale_milli >= 1000))

witness = And(
    mode_ok, output_id == 1, width_px == 3840, height_px == 2160,
    stride_bytes == 15360, refresh_hz == 60, scale_milli == 1500,
)

# Faulty rule: omit the frame byte cap allowing excessive framebuffer allocations.
mutant_domain = And(
    output_id >= 0, width_px >= 0, height_px >= 0, stride_bytes >= 0, refresh_hz >= 0, scale_milli >= 0,
    mode_ok == And(
        output_id > 0, width_px >= 64, width_px <= 16384, height_px >= 64, height_px <= 16384,
        stride_bytes >= width_px * 4, (stride_bytes % 4) == 0,
        refresh_hz >= 24, refresh_hz <= 480, scale_milli >= 1000, scale_milli <= 4000,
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
