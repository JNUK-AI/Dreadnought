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
#include <cstddef>
#include <cstdint>
#include <span>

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
    const dreadnought::isolation::CapabilityDescriptor cap {
        static_cast<uint32_t>(data[0]),
        static_cast<uint64_t>(data[1]),
        ((data[2] & 1U) != 0U) ? kSupBadge : static_cast<uint64_t>(data[2]),
        static_cast<uint32_t>(data[3] & 0x0FU),
        dreadnought::isolation::ObjectKind::Output,
    };
    const auto role = static_cast<dreadnought::supervision::SupervisedRole>(6U + (data[4] % 4U));
    static_cast<void>(dreadnought::supervision::requestSupervisedRestart(
        supervisor, ((data[5] & 1U) != 0U) ? kSupBadge : static_cast<uint64_t>(data[5]), cap, role));

    dreadnought::supervision::SessionSurvivalTable survival { };
    const dreadnought::supervision::SurvivingSurfaceRecord rec {
        static_cast<uint32_t>(data[6]),
        dreadnought::isolation::CapabilityDescriptor {
            0U,
            static_cast<uint64_t>(data[7]),
            static_cast<uint64_t>(data[8]) + 1ULL,
            dreadnought::isolation::kRightRead,
            dreadnought::isolation::ObjectKind::Surface,
        },
        static_cast<uint32_t>(data[9]),
        static_cast<uint32_t>(data[10]),
        dreadnought::proto::PixelRect32 {
            0, 0, static_cast<uint32_t>(data[11]) * 8U, static_cast<uint32_t>(data[12]) * 8U },
        static_cast<uint64_t>(data[13]),
        static_cast<uint32_t>(data[14] % 3U),
        1U,
        false,
        true,
    };
    static_cast<void>(survival.recordClientSurface(rec));

    const std::array<uint32_t, 4U> liveIds {
        static_cast<uint32_t>(data[6]),
        static_cast<uint32_t>(data[7]),
        static_cast<uint32_t>(data[8]),
        static_cast<uint32_t>(data[9]),
    };
    static_cast<void>(dreadnought::supervision::OrphanTransactionCleaner::selectFallbackFocus(
        static_cast<uint32_t>(data[15]), std::span<const uint32_t>(liveIds.data(), liveIds.size())));

    dreadnought::wm::WmSessionAuthority wmAuth { kWmBadge };
    static_cast<void>(dreadnought::supervision::preserveOnWmDisconnect(survival, wmAuth));

    dreadnought::wm::OutputLayoutGraph layout { };
    dreadnought::supervision::WmSnapshotHandshake handshake { };
    dreadnought::supervision::SessionSnapshot snap { };
    static_cast<void>(dreadnought::supervision::beginSnapshot(handshake, wmAuth,
        dreadnought::supervision::SnapshotAuthContext { kWmBadge, static_cast<uint64_t>(data[1]), data[6] },
        dreadnought::supervision::SnapshotWorldView { &layout, &survival }, snap));

    dreadnought::calibrator::OutputCalibrationMap calMap { };
    static_cast<void>(calMap.registerOutput(static_cast<uint32_t>(data[14] % 4U)));
    dreadnought::supervision::CalibrationRetentionGuard calGuard { };
    static_cast<void>(calGuard.pinCommittedOutput(calMap, static_cast<uint32_t>(data[14] % 4U)));
    static_cast<void>(dreadnought::supervision::retainOnCalibratorExit(calGuard, calMap));

    return 0;
}
