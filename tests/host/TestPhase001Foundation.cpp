#include "dreadnought/driver/FramebufferDriver.hpp"
#include "dreadnought/driver/OutputRegistry.hpp"
#include "dreadnought/driver/ScanoutBackend.hpp"
#include "dreadnought/proto/Bindings.hpp"
#include "dreadnought/proto/IdlSchema.hpp"
#include "dreadnought/proto/OutputGeometryWire.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

namespace {

using dreadnought::driver::DriverStatus;
using dreadnought::driver::FlipMode;
using dreadnought::driver::FlipResult;
using dreadnought::driver::FramebufferDriver;
using dreadnought::driver::kMaxOutputs;
using dreadnought::driver::kMaxTopologyEvents;
using dreadnought::driver::kUserspaceRingCpl;
using dreadnought::driver::LinearFramebufferInfo;
using dreadnought::driver::OutputDescriptor;
using dreadnought::driver::OutputModeConfig;
using dreadnought::driver::OutputRegistry;
using dreadnought::driver::OutputTopologyEvent;
using dreadnought::driver::RegistryStatus;
using dreadnought::driver::ScanoutBackend;
using dreadnought::driver::TopologyEventKind;
using dreadnought::proto::decodeHeader;
using dreadnought::proto::DisplayMessageHeader;
using dreadnought::proto::DisplayOp;
using dreadnought::proto::EncodedHeader;
using dreadnought::proto::encodeHeader;
using dreadnought::proto::IdlDigestBytes;
using dreadnought::proto::isKnownDisplayOp;
using dreadnought::proto::isValidScaleMilli;
using dreadnought::proto::kDisplayMaxInlineBytes;
using dreadnought::proto::kDisplayProtocolVersion;
using dreadnought::proto::kDisplayWireMagic;
using dreadnought::proto::kExpectedDisplayIdlSha256;
using dreadnought::proto::kMaxDimensionPx;
using dreadnought::proto::kMaxRefreshHz;
using dreadnought::proto::kMaxScaleMilli;
using dreadnought::proto::kMinDimensionPx;
using dreadnought::proto::kMinRefreshHz;
using dreadnought::proto::kMinScaleMilli;
using dreadnought::proto::OutputModeWire;
using dreadnought::proto::PixelRect32;
using dreadnought::proto::validateOutputMode;
using dreadnought::proto::verifyIdlDigest;

OutputModeWire makeValidMode(uint32_t outputId, uint32_t widthPx, uint32_t heightPx, uint32_t scaleMilli)
{
    OutputModeWire mode { };
    mode.outputId    = outputId;
    mode.widthPx     = widthPx;
    mode.heightPx    = heightPx;
    mode.strideBytes = widthPx * 4U;
    mode.refreshHz   = 60U;
    mode.scaleMilli  = scaleMilli;
    return mode;
}

TEST(Phase001Unit, IdlDigestAcceptsSingleMatchingSchemaAndRejectsMismatch)
{
    IdlDigestBytes valid = kExpectedDisplayIdlSha256;
    EXPECT_TRUE(verifyIdlDigest(valid, 1U));
    EXPECT_FALSE(verifyIdlDigest(valid, 0U));
    EXPECT_FALSE(verifyIdlDigest(valid, 2U));
    valid[0] = static_cast<uint8_t>(valid[0] ^ 0xFFU);
    EXPECT_FALSE(verifyIdlDigest(valid, 1U));
}

TEST(Phase001Unit, BindingsRecogniseAllOpcodesAndRoundTripHeaders)
{
    const std::array<DisplayOp, 16U> allOps = {
        DisplayOp::CreateSurface,
        DisplayOp::DestroySurface,
        DisplayOp::AssignColourSpace,
        DisplayOp::SubmitFrameBatch,
        DisplayOp::AcquireSwapchainBuffer,
        DisplayOp::ReleaseSwapchainBuffer,
        DisplayOp::RegisterShortcut,
        DisplayOp::LoadCalibrationTable,
        DisplayOp::AttachWindowManager,
        DisplayOp::CommitLayoutTransaction,
        DisplayOp::ConfigureSurface,
        DisplayOp::AckConfigure,
        DisplayOp::QueryOutputs,
        DisplayOp::QuerySemanticTree,
        DisplayOp::AdoptWmSnapshot,
        DisplayOp::Shutdown,
    };
    for (const DisplayOp op : allOps) {
        EXPECT_TRUE(isKnownDisplayOp(static_cast<uint64_t>(op)));
    }
    EXPECT_FALSE(isKnownDisplayOp(0x5FFULL));
    EXPECT_FALSE(isKnownDisplayOp(0x610ULL));
    EXPECT_FALSE(isKnownDisplayOp(0x700ULL));

    DisplayMessageHeader header { };
    header.flags        = 0x12345678U;
    header.payloadBytes = 128U;
    header.opcode       = static_cast<uint64_t>(DisplayOp::SubmitFrameBatch);
    header.objectId     = 0x0102030405060708ULL;

    EncodedHeader wire { };
    ASSERT_TRUE(encodeHeader(header, wire));
    DisplayMessageHeader decoded { };
    ASSERT_TRUE(decodeHeader(wire, decoded));
    EXPECT_EQ(decoded.magic, kDisplayWireMagic);
    EXPECT_EQ(decoded.version, kDisplayProtocolVersion);
    EXPECT_EQ(decoded.flags, header.flags);
    EXPECT_EQ(decoded.payloadBytes, header.payloadBytes);
    EXPECT_EQ(decoded.opcode, header.opcode);
    EXPECT_EQ(decoded.objectId, header.objectId);
}

TEST(Phase001Reject, BindingsRejectInvalidHeadersOnEncodeAndDecode)
{
    EncodedHeader wire { };
    DisplayMessageHeader badMagic { };
    badMagic.magic = 0xDEADBEEFU;
    EXPECT_FALSE(encodeHeader(badMagic, wire));

    DisplayMessageHeader badVersion { };
    badVersion.version = 99U;
    EXPECT_FALSE(encodeHeader(badVersion, wire));

    DisplayMessageHeader badSize { };
    badSize.payloadBytes = static_cast<uint32_t>(kDisplayMaxInlineBytes + 1U);
    EXPECT_FALSE(encodeHeader(badSize, wire));

    DisplayMessageHeader badOp { };
    badOp.opcode = 0x101ULL;
    EXPECT_FALSE(encodeHeader(badOp, wire));

    DisplayMessageHeader good { };
    ASSERT_TRUE(encodeHeader(good, wire));

    DisplayMessageHeader decoded { };
    EncodedHeader corrupt = wire;
    corrupt[0]            = 0x00U;
    EXPECT_FALSE(decodeHeader(corrupt, decoded));

    corrupt    = wire;
    corrupt[4] = 0x02U;
    EXPECT_FALSE(decodeHeader(corrupt, decoded));

    corrupt     = wire;
    corrupt[13] = 0x02U;
    EXPECT_FALSE(decodeHeader(corrupt, decoded));

    corrupt     = wire;
    corrupt[16] = 0xFEU;
    EXPECT_FALSE(decodeHeader(corrupt, decoded));
}

TEST(Phase001Unit, OutputGeometryWireValidates4KAndHiDpiBounds)
{
    const PixelRect32 rect { -1920, 0, 3840U, 2160U };
    EXPECT_EQ(rect.x, -1920);
    EXPECT_EQ(rect.width, 3840U);

    EXPECT_TRUE(validateOutputMode(makeValidMode(1U, 1920U, 1080U, 1000U)));
    EXPECT_TRUE(validateOutputMode(makeValidMode(2U, 3840U, 2160U, 1500U)));
    EXPECT_TRUE(validateOutputMode(makeValidMode(3U, 7680U, 4320U, 2000U)));
    EXPECT_TRUE(isValidScaleMilli(kMinScaleMilli));
    EXPECT_TRUE(isValidScaleMilli(kMaxScaleMilli));
    EXPECT_FALSE(isValidScaleMilli(kMinScaleMilli - 1U));
    EXPECT_FALSE(isValidScaleMilli(kMaxScaleMilli + 1U));

    OutputModeWire bad = makeValidMode(0U, 1920U, 1080U, 1000U);
    EXPECT_FALSE(validateOutputMode(bad));

    bad = makeValidMode(1U, kMinDimensionPx - 1U, 1080U, 1000U);
    EXPECT_FALSE(validateOutputMode(bad));

    bad = makeValidMode(1U, kMaxDimensionPx + 1U, 1080U, 1000U);
    EXPECT_FALSE(validateOutputMode(bad));

    bad = makeValidMode(1U, 1920U, kMinDimensionPx - 1U, 1000U);
    EXPECT_FALSE(validateOutputMode(bad));

    bad = makeValidMode(1U, 1920U, kMaxDimensionPx + 1U, 1000U);
    EXPECT_FALSE(validateOutputMode(bad));

    bad             = makeValidMode(1U, 1920U, 1080U, 1000U);
    bad.strideBytes = 1920U * 4U + 2U;
    EXPECT_FALSE(validateOutputMode(bad));

    bad.strideBytes = 1920U * 4U - 4U;
    EXPECT_FALSE(validateOutputMode(bad));

    bad           = makeValidMode(1U, 1920U, 1080U, 1000U);
    bad.refreshHz = kMinRefreshHz - 1U;
    EXPECT_FALSE(validateOutputMode(bad));

    bad.refreshHz = kMaxRefreshHz + 1U;
    EXPECT_FALSE(validateOutputMode(bad));

    bad            = makeValidMode(1U, 1920U, 1080U, 1000U);
    bad.scaleMilli = 500U;
    EXPECT_FALSE(validateOutputMode(bad));
}

TEST(Phase001Security, FramebufferDriverRejectsKernelRingAndBadBuffers)
{
    FramebufferDriver driver;
    EXPECT_FALSE(driver.isInitialised());
    std::vector<uint8_t> backing(64U * 64U * 4U, 0U);
    const OutputModeConfig cfg { makeValidMode(1U, 64U, 64U, 1000U), FlipMode::VBlankAtomic };

    EXPECT_EQ(driver.configureMode(cfg), FlipResult::DeviceFault);
    EXPECT_EQ(driver.presentBackbuffer(backing), FlipResult::DeviceFault);

    EXPECT_EQ(driver.initialise(LinearFramebufferInfo { cfg, 0U, backing }), DriverStatus::KernelRingRejected);

    OutputModeConfig invalidCfg { makeValidMode(0U, 64U, 64U, 1000U), FlipMode::VBlankAtomic };
    EXPECT_EQ(
        driver.initialise(LinearFramebufferInfo { invalidCfg, kUserspaceRingCpl, backing }), DriverStatus::InvalidMode);

    std::vector<uint8_t> tiny(16U, 0U);
    EXPECT_EQ(driver.initialise(LinearFramebufferInfo { cfg, kUserspaceRingCpl, tiny }), DriverStatus::BufferTooSmall);

    ASSERT_EQ(driver.initialise(LinearFramebufferInfo { cfg, kUserspaceRingCpl, backing }), DriverStatus::Ok);
    EXPECT_TRUE(driver.isInitialised());
    EXPECT_EQ(driver.configureMode(invalidCfg), FlipResult::InvalidMode);

    OutputModeConfig tooLargeCfg { makeValidMode(1U, 128U, 128U, 1000U), FlipMode::VBlankScanlineFlush };
    EXPECT_EQ(driver.configureMode(tooLargeCfg), FlipResult::BufferMismatch);
    EXPECT_EQ(driver.presentBackbuffer(tiny), FlipResult::BufferMismatch);

    const OutputModeConfig badFlipCfg { makeValidMode(1U, 64U, 64U, 1000U), static_cast<FlipMode>(99U) };
    EXPECT_EQ(driver.configureMode(badFlipCfg), FlipResult::InvalidMode);
    FramebufferDriver badInitDriver;
    EXPECT_EQ(badInitDriver.initialise(LinearFramebufferInfo { badFlipCfg, kUserspaceRingCpl, backing }),
        DriverStatus::InvalidMode);
}

TEST(Phase001Integration, GeneratedBindingsDriveScanoutBackendAndDriver)
{
    DisplayMessageHeader request { };
    request.opcode   = static_cast<uint64_t>(DisplayOp::SubmitFrameBatch);
    request.objectId = 1U;
    EncodedHeader wire { };
    ASSERT_TRUE(encodeHeader(request, wire));
    DisplayMessageHeader received { };
    ASSERT_TRUE(decodeHeader(wire, received));

    std::vector<uint8_t> backing(64U * 64U * 4U, 0U);
    std::vector<uint8_t> frame(64U * 64U * 4U, 0x5AU);
    const OutputModeConfig initialCfg { makeValidMode(1U, 64U, 64U, 1000U), FlipMode::VBlankAtomic };
    const OutputModeConfig nextCfg { makeValidMode(1U, 64U, 64U, 1500U), FlipMode::VBlankScanlineFlush };

    std::unique_ptr<FramebufferDriver> ownedDriver = std::make_unique<FramebufferDriver>();
    ASSERT_EQ(
        ownedDriver->initialise(LinearFramebufferInfo { initialCfg, kUserspaceRingCpl, backing }), DriverStatus::Ok);
    ScanoutBackend& backend = *ownedDriver;
    EXPECT_EQ(backend.configureMode(nextCfg), FlipResult::Ok);
    EXPECT_EQ(backend.activeMode().mode.scaleMilli, 1500U);
    EXPECT_EQ(backend.presentBackbuffer(frame), FlipResult::Ok);
    EXPECT_EQ(backend.presentCount(), 1ULL);
    EXPECT_EQ(backing[0], 0x5AU);
    EXPECT_EQ(backing.back(), 0x5AU);
    std::unique_ptr<ScanoutBackend> polymorphic = std::move(ownedDriver);
    polymorphic.reset();
}

TEST(Phase001Fault, OutputRegistryEnforcesHotplugCapacityAndEventBounds)
{
    OutputRegistry registry;
    OutputTopologyEvent evt { };
    OutputDescriptor desc { };
    EXPECT_FALSE(registry.popEvent(evt));
    EXPECT_FALSE(registry.findOutput(1U, desc));
    EXPECT_EQ(registry.connectOutput(makeValidMode(0U, 1920U, 1080U, 1000U)), RegistryStatus::InvalidOutput);
    EXPECT_EQ(registry.removeOutput(99U), RegistryStatus::UnknownOutput);

    for (uint32_t id = 1U; id <= static_cast<uint32_t>(kMaxOutputs); ++id) {
        ASSERT_EQ(registry.connectOutput(makeValidMode(id, 1920U, 1080U, 1000U)), RegistryStatus::Ok);
    }
    EXPECT_EQ(registry.connectedCount(), kMaxOutputs);
    EXPECT_EQ(registry.connectOutput(makeValidMode(1U, 1920U, 1080U, 1000U)), RegistryStatus::DuplicateOutput);
    EXPECT_EQ(registry.connectOutput(makeValidMode(9U, 1920U, 1080U, 1000U)), RegistryStatus::CapacityExhausted);
    EXPECT_TRUE(registry.findOutput(1U, desc));
    EXPECT_EQ(desc.generation, 1ULL);

    ASSERT_EQ(registry.removeOutput(1U), RegistryStatus::Ok);
    EXPECT_EQ(registry.connectedCount(), kMaxOutputs - 1U);
    EXPECT_FALSE(registry.findOutput(1U, desc));

    while (registry.pendingEventCount() < kMaxTopologyEvents) {
        ASSERT_EQ(registry.connectOutput(makeValidMode(1U, 1920U, 1080U, 1000U)), RegistryStatus::Ok);
        if (registry.pendingEventCount() < kMaxTopologyEvents) {
            ASSERT_EQ(registry.removeOutput(1U), RegistryStatus::Ok);
        }
    }
    EXPECT_EQ(registry.connectOutput(makeValidMode(1U, 1920U, 1080U, 1000U)), RegistryStatus::EventQueueFull);
    EXPECT_EQ(registry.removeOutput(2U), RegistryStatus::EventQueueFull);

    ASSERT_TRUE(registry.popEvent(evt));
    EXPECT_EQ(evt.outputId, 1U);
    EXPECT_EQ(evt.kind, TopologyEventKind::Connected);
    EXPECT_EQ(evt.generation, 1ULL);
}

} // namespace
