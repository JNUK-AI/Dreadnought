#include "dreadnought/calibrator/OutputCalibrationMap.hpp"
#include "dreadnought/isolation/CapabilityDescriptor.hpp"
#include "dreadnought/isolation/InputFocusRouter.hpp"
#include "dreadnought/proto/OutputGeometryWire.hpp"
#include "dreadnought/supervision/CalibrationRetentionGuard.hpp"
#include "dreadnought/supervision/DisplaySupervisor.hpp"
#include "dreadnought/supervision/OrphanTransactionCleaner.hpp"
#include "dreadnought/supervision/SessionSurvivalTable.hpp"
#include "dreadnought/supervision/WmSnapshotHandshake.hpp"
#include "dreadnought/wm/ConfigureNegotiator.hpp"
#include "dreadnought/wm/OutputLayoutGraph.hpp"
#include "dreadnought/wm/WmSessionAuthority.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>

/// @brief Bounded libFuzzer entry point exercising supervision, survival, and snapshot adoption.
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 16U) {
        return 0;
    }

    constexpr uint64_t kSupBadge = 0x10170001ULL;
    constexpr uint64_t kDisBadge = 0x10170006ULL;
    constexpr uint64_t kWmBadge  = 0x10170007ULL;
    constexpr uint64_t kCalBadge = 0x10170008ULL;

    dreadnought::supervision::DisplaySupervisor supervisor { kSupBadge, kDisBadge, kWmBadge, kCalBadge };
    const dreadnought::isolation::CapabilityDescriptor forgedCap {
        static_cast<uint32_t>(data[0]),
        static_cast<uint64_t>(data[1]),
        ((data[2] & 1U) != 0U) ? kSupBadge : static_cast<uint64_t>(data[2]),
        static_cast<uint32_t>(data[3] & 0x0FU),
        dreadnought::isolation::ObjectKind::Output,
    };
    const auto role      = static_cast<dreadnought::supervision::SupervisedRole>(6U + (data[4] % 4U));
    const auto forgedRes = dreadnought::supervision::requestSupervisedRestart(
        supervisor, ((data[5] & 1U) != 0U) ? kSupBadge : static_cast<uint64_t>(data[5]), forgedCap, role);
    assert(forgedRes.decision != dreadnought::supervision::SupervisorDecision::Scheduled);

    dreadnought::supervision::SessionSurvivalTable survival { };
    const auto clientCap = dreadnought::isolation::mintDescriptor(0U, static_cast<uint64_t>(data[7]) + 1ULL,
        static_cast<uint64_t>(data[8]) + 1ULL, dreadnought::isolation::kRightRead,
        dreadnought::isolation::ObjectKind::Surface);
    const dreadnought::supervision::SurvivingSurfaceRecord rec {
        static_cast<uint32_t>(data[6]) + 1U,
        clientCap,
        static_cast<uint32_t>(data[9]) + 1U,
        static_cast<uint32_t>(data[10]) + 1U,
        dreadnought::proto::PixelRect32 {
            0, 0, (static_cast<uint32_t>(data[11]) * 8U) + 64U, (static_cast<uint32_t>(data[12]) * 8U) + 64U },
        static_cast<uint64_t>(data[13]) + 1ULL,
        static_cast<uint32_t>(data[14] % 3U) + 1U,
        1U,
        false,
        true,
    };
    assert(survival.recordClientSurface(rec));

    dreadnought::wm::WmSessionAuthority wmAuth { kWmBadge };
    const auto wmCap = dreadnought::isolation::mintDescriptor(1U, 2ULL, kWmBadge,
        dreadnought::isolation::kRightRead | dreadnought::isolation::kRightWrite | dreadnought::isolation::kRightManage,
        dreadnought::isolation::ObjectKind::WindowManager);
    assert(dreadnought::wm::attachWmSession(wmAuth, kWmBadge, wmCap) == dreadnought::wm::WmAttachResult::Ok);
    const auto disconnect = dreadnought::supervision::preserveOnWmDisconnect(survival, wmAuth);
    assert(disconnect.wmDetachedCleanly);
    assert(disconnect.preservedSurfaceCount == 1U);

    assert(dreadnought::wm::attachWmSession(wmAuth, kWmBadge, wmCap) == dreadnought::wm::WmAttachResult::Ok);
    dreadnought::wm::OutputLayoutGraph layout { };
    dreadnought::supervision::WmSnapshotHandshake handshake { };
    dreadnought::supervision::SessionSnapshot snap { };
    const dreadnought::supervision::SnapshotAuthContext ctx { kWmBadge, 2ULL, 1ULL };
    const dreadnought::supervision::SnapshotWorldView world { &layout, &survival };
    assert(dreadnought::supervision::beginSnapshot(handshake, wmAuth, ctx, world, snap));
    assert(snap.sealed);
    assert(dreadnought::supervision::commitAdoption(handshake, wmAuth, kWmBadge, 2ULL, snap.snapshotVersion));

    dreadnought::calibrator::OutputCalibrationMap calMap { };
    const uint32_t outId = static_cast<uint32_t>(data[14] % 4U) + 1U;
    assert(calMap.registerOutput(outId));
    dreadnought::supervision::CalibrationRetentionGuard calGuard { };
    assert(calGuard.pinCommittedOutput(calMap, outId));
    dreadnought::calibrator::CalibrationAuthority calAuth { kCalBadge };
    const auto calCap = dreadnought::isolation::mintDescriptor(0U, 3ULL, kCalBadge,
        dreadnought::isolation::kRightWrite | dreadnought::isolation::kRightManage,
        dreadnought::isolation::ObjectKind::Calibrator);
    const dreadnought::calibrator::CalibratorCredentials calCreds { kCalBadge, calCap };
    dreadnought::colour::CalibrationLut updatedLut = dreadnought::calibrator::makeIdentityTable();
    updatedLut.vcgtRed[0]                          = data[15];
    assert(dreadnought::calibrator::bindOutputTable(calMap, outId, calAuth, calCreds, updatedLut));
    const auto retSummary = dreadnought::supervision::retainOnCalibratorExit(calGuard, calMap);
    assert(retSummary.allGenerationsIntact);
    assert(dreadnought::calibrator::clearOutputTable(calMap, outId));
    assert(calGuard.restorePinnedOutputs(calMap, calAuth, calCreds) == 1U);
    dreadnought::calibrator::CalibrationSnapshot restoredSnap { };
    assert(dreadnought::calibrator::lookupOutputTable(calMap, outId, restoredSnap));
    assert(restoredSnap.table.vcgtRed[0] == data[15]);

    dreadnought::wm::ConfigureNegotiator negotiator { };
    dreadnought::isolation::InputFocusRouter focusRouter { };
    dreadnought::supervision::OrphanTransactionCleaner cleaner { };
    const auto cleanupSummary
        = dreadnought::supervision::reconcileAfterWmExit(cleaner, negotiator, focusRouter, survival);
    assert(cleanupSummary.resolvedFocusSurfaceId == rec.surfaceId);

    // Near-UINT64_MAX timestamps must saturate instead of wrapping backoff windows.
    const auto supCap = dreadnought::isolation::mintDescriptor(
        0U, 1ULL, kSupBadge, dreadnought::isolation::kRightManage, dreadnought::isolation::ObjectKind::Control);
    const uint64_t nearMax = UINT64_MAX - static_cast<uint64_t>(data[15] % 200U);
    const auto sched       = dreadnought::supervision::requestSupervisedRestart(
        supervisor, kSupBadge, supCap, dreadnought::supervision::SupervisedRole::WindowManager, nearMax);
    assert(sched.decision == dreadnought::supervision::SupervisorDecision::Scheduled);
    dreadnought::supervision::SupervisedSlotState slotState { };
    assert(supervisor.inspectSlot(dreadnought::supervision::SupervisedRole::WindowManager, slotState));
    assert(slotState.nextAllowedRestartMs >= nearMax);
    return 0;
}
