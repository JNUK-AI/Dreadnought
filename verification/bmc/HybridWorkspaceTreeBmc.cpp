// @esbmc-extra-flags: --unwind 6 --overflow-check --unsigned-overflow-check
// @esbmc-no-irep2-adjust
#include "dreadnought/proto/OutputGeometryWire.hpp"
#include "dreadnought/wm/HybridWorkspaceTree.hpp"

#include <cassert>
#include <cstdint>

extern "C" uint32_t __VERIFIER_nondet_uint(void);

int main()
{
    const uint32_t symTotal = __VERIFIER_nondet_uint();
    const uint32_t symRatio = __VERIFIER_nondet_uint();
    const uint32_t anyShare = dreadnought::wm::HybridWorkspaceTree::clampSplit(symTotal, symRatio);
    assert((symTotal <= 1U) ? (anyShare == symTotal) : ((anyShare >= 1U) && (anyShare < symTotal)));
    if ((symTotal >= dreadnought::wm::kMinTileExtentPx) && (symTotal <= dreadnought::proto::kMaxDimensionPx)
        && (symRatio >= 100U) && (symRatio <= 900U)) {
        const uint32_t share = dreadnought::wm::HybridWorkspaceTree::clampSplit(symTotal, symRatio);
        assert((share >= 1U) && (share < symTotal));
        assert((share + (symTotal - share)) == symTotal);
    }

    dreadnought::wm::HybridWorkspaceTree tree { };
    assert(!dreadnought::wm::computeLayout(tree, dreadnought::proto::PixelRect32 { 0, 0, 16U, 1080U }));
    assert(!dreadnought::wm::computeLayout(tree, dreadnought::proto::PixelRect32 { 0, 0, 32768U, 1080U }));
    assert(!tree.insertTiled(99U, dreadnought::wm::SplitAxis::Vertical, 50U));
    assert(!tree.insertTiled(99U, dreadnought::wm::SplitAxis::Vertical, 950U));

    assert(tree.insertTiled(1U, dreadnought::wm::SplitAxis::Vertical, 500U));
    assert(tree.insertTiled(2U, dreadnought::wm::SplitAxis::Horizontal, 400U));
    assert(tree.insertTiled(3U, dreadnought::wm::SplitAxis::Vertical, 600U));
    assert(tree.floatingLayer().insertFloating(10U, dreadnought::proto::PixelRect32 { 10, 20, 100U, 80U }));
    assert(tree.floatingLayer().insertFloating(11U, dreadnought::proto::PixelRect32 { 40, 60, 120U, 90U }));
    assert(dreadnought::wm::computeLayout(tree, dreadnought::proto::PixelRect32 { 0, 0, 1920U, 1080U }));

    dreadnought::wm::TileNode n0 { };
    dreadnought::wm::TileNode n1 { };
    dreadnought::wm::TileNode n2 { };
    assert(tree.tiledNodeAt(0U, n0) && tree.tiledNodeAt(1U, n1) && tree.tiledNodeAt(2U, n2));
    assert((n0.bounds.width > 0U) && (n1.bounds.width > 0U) && (n2.bounds.width > 0U));
    assert((n0.bounds.width + n1.bounds.width) == 1920U);
    assert((n1.bounds.height + n2.bounds.height) == 1080U);
    const uint32_t areaSum = (n0.bounds.width * n0.bounds.height) + (n1.bounds.width * n1.bounds.height)
        + (n2.bounds.width * n2.bounds.height);
    assert(areaSum == (1920U * 1080U));
    assert(tree.floatingLayer().count() == 2U);

#ifdef DREADNOUGHT_BMC_VACUITY_PROBE
    __ESBMC_assert(0, "VANGUARD_VACUITY_PROBE");
#endif
    return 0;
}
