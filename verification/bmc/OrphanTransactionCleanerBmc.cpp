// @esbmc-extra-flags: --unwind 66
// @esbmc-no-irep2-adjust
#include "dreadnought/isolation/CapabilityDescriptor.hpp"
#include "dreadnought/isolation/InputFocusRouter.hpp"
#include "dreadnought/proto/OutputGeometryWire.hpp"
#include "dreadnought/supervision/OrphanTransactionCleaner.hpp"
#include "dreadnought/supervision/SessionSurvivalTable.hpp"
#include "dreadnought/wm/ConfigureNegotiator.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <span>

extern "C" uint32_t __VERIFIER_nondet_uint(void);

int main()
{
    const std::array<uint32_t, 3U> live { 11U, 22U, 33U };
    const uint32_t symFocus = __VERIFIER_nondet_uint();
    const uint32_t resolved = dreadnought::supervision::OrphanTransactionCleaner::selectFallbackFocus(
        symFocus, std::span<const uint32_t>(live.data(), live.size()));
    assert((resolved == 11U) || (resolved == 22U) || (resolved == 33U));
    if ((symFocus == 11U) || (symFocus == 22U) || (symFocus == 33U)) {
        assert(resolved == symFocus);
    } else {
        assert(resolved == 11U);
    }

    const uint32_t emptyResolved = dreadnought::supervision::OrphanTransactionCleaner::selectFallbackFocus(
        symFocus, std::span<const uint32_t> { });
    assert(emptyResolved == 0U);

    dreadnought::wm::ConfigureNegotiator negotiator { };
    assert(negotiator.registerSurface(11U, 640U, 480U));
    assert(negotiator.registerSurface(22U, 800U, 600U));
    assert(negotiator.issueConfigure(dreadnought::wm::ConfigureProposal { 11U, 2ULL, 1024U, 768U, 10ULL }));
    assert(negotiator.issueConfigure(dreadnought::wm::ConfigureProposal { 22U, 3ULL, 900U, 700U, 10ULL }));
    assert(negotiator.receiveAckConfigure(dreadnought::wm::AckConfigureEvent { 22U, 3ULL, 900U, 700U }));

    dreadnought::supervision::SessionSurvivalTable survival { };
    const dreadnought::isolation::CapabilityDescriptor cap11
        = dreadnought::isolation::mintDescriptor(0U, 1ULL, 100ULL, dreadnought::isolation::kRightRead,
            dreadnought::isolation::ObjectKind::Surface);
    const dreadnought::isolation::CapabilityDescriptor cap22
        = dreadnought::isolation::mintDescriptor(1U, 2ULL, 101ULL, dreadnought::isolation::kRightRead,
            dreadnought::isolation::ObjectKind::Surface);
    assert(survival.recordClientSurface(dreadnought::supervision::SurvivingSurfaceRecord {
        11U, cap11, 1U, 1U, dreadnought::proto::PixelRect32 { 0, 0, 640U, 480U }, 1ULL, 1U, 1U, false, true }));
    assert(survival.recordClientSurface(dreadnought::supervision::SurvivingSurfaceRecord {
        22U, cap22, 2U, 1U, dreadnought::proto::PixelRect32 { 10, 10, 800U, 600U }, 1ULL, 1U, 1U, false, true }));

    dreadnought::isolation::InputFocusRouter focusRouter { };
    static_cast<void>(focusRouter.setFocusedSurface(99U));
    const dreadnought::isolation::FocusDelivery delivered = focusRouter.routeRawEvent(
        dreadnought::isolation::RawInputEvent { dreadnought::isolation::InputEventKind::KeyDown, 42U, 0, 0 });
    assert(delivered.delivered && delivered.keyStateAccepted);

    dreadnought::supervision::OrphanTransactionCleaner cleaner { };
    const dreadnought::supervision::CleanupSummary summary
        = dreadnought::supervision::reconcileAfterWmExit(cleaner, negotiator, focusRouter, survival);
    assert(summary.cancelledProposals == 1U);
    assert(summary.resolvedFocusSurfaceId == 11U);
    assert(summary.releasedKeyCount == 1U);
    assert(focusRouter.focusedSurface() == 11U);

    dreadnought::compositor::LatchedFrameGeometry geom { };
    assert(negotiator.evaluateSurfaceLatch(11U, 200ULL, geom));
    assert((geom.widthPx == 640U) && (geom.heightPx == 480U));
    assert(negotiator.evaluateSurfaceLatch(22U, 15ULL, geom));
    assert((geom.widthPx == 900U) && (geom.heightPx == 700U));

#ifdef DREADNOUGHT_BMC_VACUITY_PROBE
    __ESBMC_assert(0, "VANGUARD_VACUITY_PROBE");
#endif
    return 0;
}
