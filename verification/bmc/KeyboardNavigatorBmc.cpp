// @esbmc-extra-flags: --unwind 18 --overflow-check --unsigned-overflow-check
// @esbmc-no-irep2-adjust
#include "dreadnought/a11y/KeyboardNavigator.hpp"
#include "dreadnought/isolation/InputFocusRouter.hpp"
#include "dreadnought/proto/OutputGeometryWire.hpp"
#include "dreadnought/wm/MonitorWorkspaceMap.hpp"

#include <cassert>
#include <cstdint>

extern "C" int32_t __VERIFIER_nondet_int(void);

int main()
{
    const dreadnought::proto::PixelRect32 screen { 0, 0, 1920U, 1080U };
    const dreadnought::proto::PixelRect32 badScreen { 2147483640, 0, 100U, 100U };
    const dreadnought::proto::PixelRect32 initial { 100, 100, 640U, 480U };

    const dreadnought::proto::PixelRect32 unchangedMove
        = dreadnought::a11y::KeyboardNavigator::applyClampedMove(initial, 10, 10, badScreen);
    assert((unchangedMove.x == initial.x) && (unchangedMove.y == initial.y));
    const dreadnought::proto::PixelRect32 unchangedResize
        = dreadnought::a11y::KeyboardNavigator::applyClampedResize(initial, 10, 10, badScreen);
    assert((unchangedResize.width == initial.width) && (unchangedResize.height == initial.height));

    const int32_t moveDx = __VERIFIER_nondet_int();
    const int32_t moveDy = __VERIFIER_nondet_int();
    const dreadnought::proto::PixelRect32 moved
        = dreadnought::a11y::KeyboardNavigator::applyClampedMove(initial, moveDx, moveDy, screen);
    assert((moved.x >= 0) && (moved.y >= 0));
    assert((moved.width >= dreadnought::a11y::kMinKeyboardExtentPx)
        && (moved.height >= dreadnought::a11y::kMinKeyboardExtentPx));
    assert((static_cast<uint64_t>(moved.x) + static_cast<uint64_t>(moved.width)) <= 1920ULL);
    assert((static_cast<uint64_t>(moved.y) + static_cast<uint64_t>(moved.height)) <= 1080ULL);

    const int32_t resDw = __VERIFIER_nondet_int();
    const int32_t resDh = __VERIFIER_nondet_int();
    const dreadnought::proto::PixelRect32 resized
        = dreadnought::a11y::KeyboardNavigator::applyClampedResize(initial, resDw, resDh, screen);
    assert((resized.x >= 0) && (resized.y >= 0));
    assert((resized.width >= dreadnought::a11y::kMinKeyboardExtentPx)
        && (resized.height >= dreadnought::a11y::kMinKeyboardExtentPx));
    assert((static_cast<uint64_t>(resized.x) + static_cast<uint64_t>(resized.width)) <= 1920ULL);
    assert((static_cast<uint64_t>(resized.y) + static_cast<uint64_t>(resized.height)) <= 1080ULL);

    dreadnought::a11y::KeyboardNavigator nav { };
    dreadnought::isolation::InputFocusRouter focusRouter { };
    dreadnought::wm::MonitorWorkspaceMap workspaces { };
    assert(workspaces.bindMonitor(1U, 1U));
    assert(nav.bindSurface(10U, 1U, initial));
    assert(nav.bindSurface(20U, 1U, dreadnought::proto::PixelRect32 { 200, 120, 640U, 480U }));

    const dreadnought::a11y::NavResult f1 = dreadnought::a11y::dispatchNavCommand(nav,
        dreadnought::a11y::NavCommand { dreadnought::a11y::NavActionKind::FocusNext, 1U, 1U, 0, 0, screen },
        focusRouter, workspaces);
    assert(f1.accepted && (f1.focusedSurfaceId == 10U));

    const dreadnought::a11y::NavResult f2 = dreadnought::a11y::dispatchNavCommand(nav,
        dreadnought::a11y::NavCommand { dreadnought::a11y::NavActionKind::FocusNext, 1U, 1U, 0, 0, screen },
        focusRouter, workspaces);
    assert(f2.accepted && (f2.focusedSurfaceId == 20U));

    const dreadnought::a11y::NavResult ws = dreadnought::a11y::dispatchNavCommand(nav,
        dreadnought::a11y::NavCommand { dreadnought::a11y::NavActionKind::SwitchWorkspace, 1U, 3U, 0, 0, screen },
        focusRouter, workspaces);
    assert(ws.accepted && (ws.activeWorkspace == 3U));

#ifdef DREADNOUGHT_BMC_VACUITY_PROBE
    __ESBMC_assert(0, "VANGUARD_VACUITY_PROBE");
#endif
    return 0;
}
