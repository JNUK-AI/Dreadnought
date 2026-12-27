"""Each active surface holds exactly one valid colour space identifier."""

from z3 import And, Bool, If, Implies, Int, Not, Or, Solver, sat, unsat

# ColourSpaceId enumerators matching ColourSpace.hpp.
Unspecified = 0
Srgb = 1
DisplayP3 = 2
Rec2020 = 3
LinearSrgb = 4

# ColourPrimaries enumerators matching ColourSpace.hpp.
Bt709 = 1
DciP3D65 = 2
Bt2020 = 3

# TransferFunction enumerators matching ColourSpace.hpp.
Iec61966Srgb = 1
Linear = 2
Bt2020Oetf = 3

surface_active = Bool("surface_active")
raw_space = Int("raw_space")
assigned_spaces = Int("assigned_spaces")
colour_space_id = Int("colour_space_id")
primaries = Int("primaries")
transfer = Int("transfer")

normalised_space = If(And(raw_space >= Srgb, raw_space <= LinearSrgb), raw_space, Srgb)
mapped_primaries = If(
    colour_space_id == Srgb,
    Bt709,
    If(colour_space_id == DisplayP3, DciP3D65, If(colour_space_id == Rec2020, Bt2020, Bt709)),
)
mapped_transfer = If(
    colour_space_id == Rec2020,
    Bt2020Oetf,
    If(colour_space_id == LinearSrgb, Linear, Iec61966Srgb),
)

domain = And(
    assigned_spaces == If(surface_active, 1, 0),
    colour_space_id == If(surface_active, normalised_space, Unspecified),
    primaries == If(surface_active, mapped_primaries, 0),
    transfer == If(surface_active, mapped_transfer, 0),
)

claim = Implies(
    surface_active,
    And(
        assigned_spaces == 1,
        Or(
            colour_space_id == Srgb,
            colour_space_id == DisplayP3,
            colour_space_id == Rec2020,
            colour_space_id == LinearSrgb,
        ),
        primaries >= Bt709,
        primaries <= Bt2020,
        transfer >= Iec61966Srgb,
        transfer <= Bt2020Oetf,
    ),
)

witness = And(
    surface_active,
    raw_space == DisplayP3,
    assigned_spaces == 1,
    colour_space_id == DisplayP3,
    primaries == DciP3D65,
    transfer == Iec61966Srgb,
)

# Faulty rule: an active surface stores two conflicting colour space slots.
mutant_domain = And(
    assigned_spaces == If(surface_active, 2, 0),
    colour_space_id == If(surface_active, normalised_space, Unspecified),
    primaries == If(surface_active, mapped_primaries, 0),
    transfer == If(surface_active, mapped_transfer, 0),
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
