#include "dreadnought/isolation/CapabilityDescriptor.hpp"
#include "dreadnought/transport/ControlEndpoint.hpp"
#include "dreadnought/transport/DamageAccumulator.hpp"
#include "dreadnought/transport/FrameBatch.hpp"
#include "dreadnought/transport/MultiRegionBuffer.hpp"
#include "dreadnought/transport/RegionQuotaTracker.hpp"
#include "dreadnought/transport/SharedBuffer.hpp"
#include "dreadnought/transport/SubRegionArena.hpp"

#include <array>
#include <chrono>
#include <gtest/gtest.h>
#include <vector>

namespace {

using dreadnought::isolation::attenuateRights;
using dreadnought::isolation::CapabilityDescriptor;
using dreadnought::isolation::kAllRightsMask;
using dreadnought::isolation::kRightManage;
using dreadnought::isolation::kRightRead;
using dreadnought::isolation::kRightSubmit;
using dreadnought::isolation::kRightWrite;
using dreadnought::isolation::mintDescriptor;
using dreadnought::isolation::ObjectKind;
using dreadnought::proto::DisplayMessageHeader;
using dreadnought::proto::DisplayOp;
using dreadnought::proto::encodeHeader;
using dreadnought::transport::alignUpBytes;
using dreadnought::transport::ArenaSlice;
using dreadnought::transport::BatchCommand;
using dreadnought::transport::BatchCommandKind;
using dreadnought::transport::BatchCommitStatus;
using dreadnought::transport::BufferAccessMode;
using dreadnought::transport::CommittedFrameMessage;
using dreadnought::transport::ControlEndpoint;
using dreadnought::transport::DamageAccumulator;
using dreadnought::transport::DamageRect;
using dreadnought::transport::DecodedControlRequest;
using dreadnought::transport::EndpointStatus;
using dreadnought::transport::FrameBatch;
using dreadnought::transport::IpcEnvelope;
using dreadnought::transport::kArenaAlignmentBytes;
using dreadnought::transport::kDamageTilePx;
using dreadnought::transport::kDefaultClientQuota;
using dreadnought::transport::kMaxArenaSlices;
using dreadnought::transport::kMaxBatchCommands;
using dreadnought::transport::kMaxDisplayRegions;
using dreadnought::transport::kMaxSegmentsPerFrame;
using dreadnought::transport::kMaxSharedRegionBytes;
using dreadnought::transport::kMaxTrackedClients;
using dreadnought::transport::kReservedSystemRegions;
using dreadnought::transport::MultiRegionBuffer;
using dreadnought::transport::PixelFormat;
using dreadnought::transport::PixelSpanLocation;
using dreadnought::transport::QuotaDecision;
using dreadnought::transport::RegionQuotaTracker;
using dreadnought::transport::requiredRightsForOp;
using dreadnought::transport::requiredSegmentsForBytes;
using dreadnought::transport::SharedBuffer;
using dreadnought::transport::SharedBufferDesc;
using dreadnought::transport::snapRectToTileGrid;
using dreadnought::transport::SubRegionArena;

constexpr uint64_t kClientA = 101ULL;
constexpr uint64_t kClientB = 202ULL;

IpcEnvelope makeEnvelope(uint64_t badge, DisplayOp op, uint64_t objectId, uint32_t payloadBytes)
{
    IpcEnvelope env { };
    env.senderBadge   = badge;
    env.senderTid     = 10ULL;
    env.senderTgid    = 20ULL;
    env.payloadLength = payloadBytes;
    DisplayMessageHeader hdr { };
    hdr.opcode       = static_cast<uint64_t>(op);
    hdr.objectId     = objectId;
    hdr.payloadBytes = payloadBytes;
    EXPECT_TRUE(encodeHeader(hdr, env.rawHeader));
    return env;
}

TEST(Phase003Unit, DamageSnappingAndBoundedCoalescing)
{
    DamageRect snapped { };
    EXPECT_FALSE(snapRectToTileGrid(0U, 0U, 0U, 10U, snapped));
    EXPECT_FALSE(snapRectToTileGrid(0U, 0U, 10U, 0U, snapped));
    EXPECT_FALSE(snapRectToTileGrid(16380U, 0U, 10U, 10U, snapped));
    EXPECT_TRUE(snapRectToTileGrid(10U, 15U, 70U, 60U, snapped));
    EXPECT_EQ(snapped.x, 0U);
    EXPECT_EQ(snapped.y, 0U);
    EXPECT_EQ(snapped.width, 128U);
    EXPECT_EQ(snapped.height, 128U);

    DamageAccumulator acc { };
    EXPECT_FALSE(acc.recordRect(0U, 0U, 0U, 10U));
    EXPECT_FALSE(acc.rectAt(0U, snapped));

    // Place 40 disjoint single-tile rectangles on a sparse grid to force merging at 32.
    for (uint32_t i = 0U; i < 40U; ++i) {
        const uint32_t col = (i % 10U) * 192U;
        const uint32_t row = (i / 10U) * 192U;
        EXPECT_TRUE(acc.recordRect(col + 1U, row + 1U, 16U, 16U));
    }
    EXPECT_EQ(acc.rectCount(), 32U);
    EXPECT_TRUE(acc.recordRect(2U, 2U, 10U, 10U));
    EXPECT_TRUE(acc.rectAt(0U, snapped));
    EXPECT_EQ(snapped.x % kDamageTilePx, 0U);
    EXPECT_EQ(snapped.y % kDamageTilePx, 0U);
    acc.clear();
    EXPECT_EQ(acc.rectCount(), 0U);
}

TEST(Phase003Unit, FrameBatchSingleCommitPerFrameAndValidation)
{
    FrameBatch invalidBatch { 0U };
    CommittedFrameMessage msg { };
    EXPECT_EQ(invalidBatch.beginFrame(1ULL), BatchCommitStatus::InvalidSurface);
    EXPECT_EQ(invalidBatch.appendCommand(BatchCommand { }), BatchCommitStatus::InvalidSurface);
    EXPECT_EQ(invalidBatch.commitFrame(msg), BatchCommitStatus::InvalidSurface);

    FrameBatch batch { 1U };
    EXPECT_EQ(batch.beginFrame(0ULL), BatchCommitStatus::InvalidSurface);
    EXPECT_EQ(batch.beginFrame(1ULL), BatchCommitStatus::Ok);
    EXPECT_EQ(batch.commitFrame(msg), BatchCommitStatus::EmptyBatch);
    EXPECT_EQ(batch.appendCommand(BatchCommand { BatchCommandKind::DamageRegion, 0U, DamageRect { 0U, 0U, 0U, 4U } }),
        BatchCommitStatus::InvalidDamage);
    EXPECT_EQ(batch.appendCommand(BatchCommand { BatchCommandKind::AttachBuffer, 7U, { } }), BatchCommitStatus::Ok);
    EXPECT_EQ(batch.appendCommand(BatchCommand { BatchCommandKind::DamageRegion, 0U, DamageRect { 5U, 5U, 10U, 10U } }),
        BatchCommitStatus::Ok);
    EXPECT_EQ(
        batch.appendCommand(BatchCommand { BatchCommandKind::SetOpaqueRegion, 0U, DamageRect { 0U, 0U, 64U, 64U } }),
        BatchCommitStatus::Ok);
    EXPECT_EQ(
        batch.appendCommand(BatchCommand { BatchCommandKind::SetOpaqueRegion, 0U, DamageRect { 0U, 0U, 0U, 64U } }),
        BatchCommitStatus::InvalidDamage);
    EXPECT_EQ(batch.appendCommand(BatchCommand { static_cast<BatchCommandKind>(99U), 0U, DamageRect { } }),
        BatchCommitStatus::InvalidDamage);
    EXPECT_EQ(batch.commandCount(), 3U);
    EXPECT_EQ(batch.damageCount(), 1U);
    EXPECT_EQ(batch.commitFrame(msg), BatchCommitStatus::Ok);
    EXPECT_EQ(msg.ipcMessageCount, 1U);
    EXPECT_EQ(msg.attachedBufferId, 7U);
    EXPECT_TRUE(batch.isCommitted());
    EXPECT_EQ(batch.totalCommits(), 1ULL);
    EXPECT_EQ(batch.commitFrame(msg), BatchCommitStatus::AlreadyCommittedInFrame);
    EXPECT_EQ(batch.appendCommand(BatchCommand { }), BatchCommitStatus::AlreadyCommittedInFrame);

    EXPECT_EQ(batch.beginFrame(2ULL), BatchCommitStatus::Ok);
    for (size_t i = 0U; i < kMaxBatchCommands; ++i) {
        EXPECT_EQ(batch.appendCommand(BatchCommand { BatchCommandKind::Present, 0U, { } }), BatchCommitStatus::Ok);
    }
    EXPECT_EQ(batch.appendCommand(BatchCommand { BatchCommandKind::Present, 0U, { } }),
        BatchCommitStatus::CommandLimitExceeded);
}

TEST(Phase003Unit, SharedBufferAndSubRegionArenaBounds)
{
    std::array<uint8_t, 512U> mem { };
    SharedBuffer buf { };
    EXPECT_FALSE(buf.sealReadOnly());
    EXPECT_FALSE(buf.writePixel32(0U, 0U, 1U));
    uint32_t px = 0U;
    EXPECT_FALSE(buf.readPixel32(0U, 0U, px));

    SharedBufferDesc badDesc { 0U, 4U, 4U, 16U, 0U, PixelFormat::A8R8G8B8, BufferAccessMode::ReadWrite };
    EXPECT_FALSE(buf.bind(badDesc, mem));
    badDesc.regionId = 1U;
    badDesc.widthPx  = 0U;
    EXPECT_FALSE(buf.bind(badDesc, mem));
    badDesc.widthPx     = 4U;
    badDesc.strideBytes = 8U;
    EXPECT_FALSE(buf.bind(badDesc, mem));
    badDesc.strideBytes = 16U;
    badDesc.byteOffset  = 500U;
    EXPECT_FALSE(buf.bind(badDesc, mem));
    badDesc.byteOffset = 0U;
    badDesc.format     = static_cast<PixelFormat>(99U);
    EXPECT_FALSE(buf.bind(badDesc, mem));
    badDesc.format     = PixelFormat::A8R8G8B8;
    badDesc.accessMode = static_cast<BufferAccessMode>(99U);
    EXPECT_FALSE(buf.bind(badDesc, mem));

    const SharedBufferDesc good { 1U, 4U, 4U, 16U, 0U, PixelFormat::A8R8G8B8, BufferAccessMode::ReadWrite };
    ASSERT_TRUE(buf.bind(good, mem));
    EXPECT_TRUE(buf.isValid());
    EXPECT_EQ(buf.byteLength(), 64U);
    EXPECT_EQ(buf.descriptor().regionId, 1U);
    EXPECT_TRUE(buf.writePixel32(2U, 3U, 0x11223344U));
    EXPECT_EQ(buf.writeCount(), 1ULL);
    EXPECT_FALSE(buf.writePixel32(4U, 0U, 0U));
    EXPECT_TRUE(buf.readPixel32(2U, 3U, px));
    EXPECT_EQ(px, 0x11223344U);
    EXPECT_TRUE(buf.sealReadOnly());
    EXPECT_EQ(buf.accessMode(), BufferAccessMode::SealedReadOnly);
    EXPECT_FALSE(buf.writePixel32(0U, 0U, 0x55U));
    EXPECT_FALSE(buf.bind(good, mem));
    buf.releaseAfterRetirement();
    EXPECT_FALSE(buf.isValid());

    EXPECT_EQ(alignUpBytes(0U, kArenaAlignmentBytes), 0U);
    EXPECT_EQ(alignUpBytes(10U, 3U), 0U);
    EXPECT_EQ(alignUpBytes(static_cast<uint32_t>(kMaxSharedRegionBytes) + 1U, kArenaAlignmentBytes), 0U);
    EXPECT_EQ(alignUpBytes(65U, kArenaAlignmentBytes), 128U);

    SubRegionArena arena { };
    ArenaSlice s1 { };
    EXPECT_FALSE(arena.allocateSlice(64U, s1));
    EXPECT_FALSE(arena.releaseSlice(1U));
    EXPECT_FALSE(arena.init(0U, 512U));
    EXPECT_FALSE(arena.init(1U, 0U));
    EXPECT_FALSE(arena.init(1U, 500U));
    ASSERT_TRUE(arena.init(1U, 512U));
    EXPECT_FALSE(arena.allocateSlice(0U, s1));
    EXPECT_FALSE(arena.allocateSlice(600U, s1));
    ASSERT_TRUE(arena.allocateSlice(50U, s1));
    ArenaSlice s2 { };
    ASSERT_TRUE(arena.allocateSlice(64U, s2));
    EXPECT_EQ(s1.byteOffset, 0U);
    EXPECT_EQ(s2.byteOffset, 64U);
    ArenaSlice inspect { };
    EXPECT_TRUE(arena.releaseSlice(s1.sliceId));
    EXPECT_FALSE(arena.sliceAt(0U, inspect));
    EXPECT_FALSE(arena.releaseSlice(999U));
    ArenaSlice s3 { };
    ASSERT_TRUE(arena.allocateSlice(48U, s3));
    EXPECT_EQ(s3.byteOffset, 0U);
    EXPECT_EQ(arena.capacityBytes(), 512U);
    EXPECT_EQ(arena.usedBytes(), 128U);
    EXPECT_TRUE(arena.sliceAt(0U, inspect));
    EXPECT_FALSE(arena.sliceAt(5U, inspect));
    EXPECT_TRUE(arena.releaseSlice(s2.sliceId));
    EXPECT_TRUE(arena.releaseSlice(s3.sliceId));
    ArenaSlice full { };
    ASSERT_TRUE(arena.allocateSlice(512U, full));
    EXPECT_EQ(full.byteOffset, 0U);
    EXPECT_TRUE(arena.releaseSlice(full.sliceId));

    SubRegionArena fullArena { };
    ASSERT_TRUE(fullArena.init(2U, static_cast<uint32_t>(kMaxArenaSlices * kArenaAlignmentBytes)));
    for (size_t i = 0U; i < kMaxArenaSlices; ++i) {
        ASSERT_TRUE(fullArena.allocateSlice(32U, inspect));
    }
    EXPECT_FALSE(fullArena.allocateSlice(32U, inspect));
    EXPECT_EQ(fullArena.activeSliceCount(), kMaxArenaSlices);
}

TEST(Phase003Unit, MultiRegionLayoutValidationAndSpanResolution)
{
    EXPECT_EQ(requiredSegmentsForBytes(0ULL), 0U);
    EXPECT_EQ(requiredSegmentsForBytes(8294400ULL), 2U);
    EXPECT_EQ(requiredSegmentsForBytes(33177600ULL), 8U);

    MultiRegionBuffer buf { };
    EXPECT_FALSE(buf.configureLayout(0U, 4U, 16U, 1U, PixelFormat::A8R8G8B8));
    EXPECT_FALSE(buf.configureLayout(20000U, 4U, 80000U, 1U, PixelFormat::A8R8G8B8));
    EXPECT_FALSE(buf.configureLayout(4U, 4U, 16U, 1U, static_cast<PixelFormat>(99U)));
    EXPECT_FALSE(buf.configureLayout(4U, 4U, 8U, 1U, PixelFormat::A8R8G8B8));
    EXPECT_FALSE(buf.configureLayout(4U, 4U, 16U, kMaxSegmentsPerFrame + 1U, PixelFormat::A8R8G8B8));

    std::array<uint8_t, 64U> seg0 { };
    std::array<uint8_t, 64U> seg1 { };
    std::array<uint8_t, 3U> unaligned { };
    ASSERT_TRUE(buf.configureLayout(8U, 4U, 32U, 2U, PixelFormat::A8R8G8B8));
    EXPECT_EQ(buf.totalFrameBytes(), 128ULL);
    EXPECT_EQ(buf.segmentCount(), 2U);
    EXPECT_FALSE(buf.attachSegment(2U, 1U, seg0));
    EXPECT_FALSE(buf.attachSegment(0U, 0U, seg0));
    EXPECT_FALSE(buf.attachSegment(0U, 1U, unaligned));
    ASSERT_TRUE(buf.attachSegment(0U, 1U, seg0));
    EXPECT_FALSE(buf.attachSegment(0U, 2U, seg1));
    EXPECT_FALSE(buf.attachSegment(1U, 1U, seg1));
    EXPECT_FALSE(buf.isComplete());
    ASSERT_TRUE(buf.attachSegment(1U, 2U, seg1));
    EXPECT_TRUE(buf.isComplete());

    PixelSpanLocation loc { };
    EXPECT_FALSE(buf.resolvePixelSpan(128ULL, loc));
    ASSERT_TRUE(buf.resolvePixelSpan(64ULL, loc));
    EXPECT_EQ(loc.segmentIndex, 1U);
    EXPECT_EQ(loc.segmentByteOffset, 0U);
    EXPECT_EQ(loc.contiguousBytes, 64U);
    EXPECT_TRUE(buf.writePixel32(0U, 2U, 0xAABBCCDDU));
    EXPECT_EQ(buf.writeCount(), 1ULL);
    uint32_t got = 0U;
    EXPECT_TRUE(buf.readPixel32(0U, 2U, got));
    EXPECT_EQ(got, 0xAABBCCDDU);
    EXPECT_FALSE(buf.writePixel32(8U, 0U, 0U));
    EXPECT_FALSE(buf.readPixel32(0U, 4U, got));
}

TEST(Phase003Integration, FullHdAndControlEndpointWithAttenuatedCapability)
{
    ControlEndpoint endpoint { 42ULL };
    EXPECT_TRUE(endpoint.isOpen());
    EXPECT_EQ(endpoint.endpointId(), 42ULL);

    const CapabilityDescriptor root = mintDescriptor(0U, 1ULL, kClientA, kAllRightsMask, ObjectKind::Surface);
    CapabilityDescriptor submitOnly { };
    ASSERT_TRUE(attenuateRights(root, kRightSubmit, submitOnly));

    DecodedControlRequest req { };
    EXPECT_EQ(
        endpoint.dispatchControlMessage(makeEnvelope(kClientA, DisplayOp::CreateSurface, 0ULL, 0U), root, false, req),
        EndpointStatus::Ok);
    EXPECT_EQ(endpoint.dispatchControlMessage(
                  makeEnvelope(kClientA, DisplayOp::SubmitFrameBatch, 1ULL, 0U), submitOnly, true, req),
        EndpointStatus::Ok);
    EXPECT_EQ(endpoint.dispatchedCount(), 2ULL);
    EXPECT_EQ(requiredRightsForOp(DisplayOp::DestroySurface), kRightManage);
    EXPECT_EQ(requiredRightsForOp(DisplayOp::AcquireSwapchainBuffer), kRightWrite);
    EXPECT_EQ(requiredRightsForOp(DisplayOp::QueryOutputs), kRightRead);

    // 1920x1080 32-bit frame across 2 bounded shared-memory segments.
    std::vector<uint8_t> s0(kMaxSharedRegionBytes, 0U);
    std::vector<uint8_t> s1(kMaxSharedRegionBytes, 0U);
    MultiRegionBuffer fullHd { };
    ASSERT_TRUE(fullHd.configureLayout(1920U, 1080U, 1920U * 4U, 2U, PixelFormat::X8R8G8B8));
    ASSERT_TRUE(fullHd.attachSegment(0U, 100U, s0));
    ASSERT_TRUE(fullHd.attachSegment(1U, 101U, s1));
    EXPECT_TRUE(fullHd.writePixel32(1919U, 1079U, 0x00FF8040U));
    uint32_t corner = 0U;
    EXPECT_TRUE(fullHd.readPixel32(1919U, 1079U, corner));
    EXPECT_EQ(corner, 0x00FF8040U);
}

TEST(Phase003Integration, FourKMultiRegionFrameAcrossEightSegments)
{
    const size_t segCount = requiredSegmentsForBytes(3840ULL * 2160ULL * 4ULL);
    EXPECT_EQ(segCount, 8U);
    std::vector<std::vector<uint8_t>> pools;
    pools.reserve(segCount);
    MultiRegionBuffer fourK { };
    ASSERT_TRUE(fourK.configureLayout(3840U, 2160U, 3840U * 4U, segCount, PixelFormat::A2R10G10B10));
    for (size_t i = 0U; i < segCount; ++i) {
        pools.emplace_back(kMaxSharedRegionBytes, 0U);
        ASSERT_TRUE(fourK.attachSegment(i, static_cast<uint32_t>(200U + i), pools.back()));
    }
    EXPECT_TRUE(fourK.isComplete());
    EXPECT_TRUE(fourK.writePixel32(3839U, 2159U, 0x3FF00123U));
    uint32_t got = 0U;
    EXPECT_TRUE(fourK.readPixel32(3839U, 2159U, got));
    EXPECT_EQ(got, 0x3FF00123U);
}

TEST(Phase003Perf, SixtyFrameCommitBudgetAndFourKTileCoalescing)
{
    FrameBatch batch { 5U };
    CommittedFrameMessage msg { };
    const auto start = std::chrono::steady_clock::now();
    for (uint64_t frame = 1ULL; frame <= 60ULL; ++frame) {
        ASSERT_EQ(batch.beginFrame(frame), BatchCommitStatus::Ok);
        ASSERT_EQ(batch.appendCommand(BatchCommand { BatchCommandKind::AttachBuffer, 1U, { } }), BatchCommitStatus::Ok);
        for (uint32_t t = 0U; t < 36U; ++t) {
            const uint32_t tx = (t % 9U) * 128U;
            const uint32_t ty = (t / 9U) * 128U;
            ASSERT_EQ(batch.appendCommand(BatchCommand {
                          BatchCommandKind::DamageRegion, 0U, DamageRect { tx + 3U, ty + 3U, 48U, 48U } }),
                BatchCommitStatus::Ok);
        }
        ASSERT_EQ(batch.commitFrame(msg), BatchCommitStatus::Ok);
        EXPECT_EQ(msg.ipcMessageCount, 1U);
        EXPECT_LE(msg.damageCount, 32U);
    }
    const auto elapsedMs
        = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    EXPECT_EQ(batch.totalCommits(), 60ULL);
    EXPECT_LT(elapsedMs, 1000);
}

TEST(Phase003Security, ClientQuotaPreventsPoolStarvation)
{
    RegionQuotaTracker tracker { };
    EXPECT_EQ(tracker.clientQuota(kClientA), kDefaultClientQuota);
    EXPECT_EQ(tracker.acquireRegions(kClientA, 8U), QuotaDecision::Granted);
    EXPECT_EQ(tracker.acquireRegions(kClientA, 1U), QuotaDecision::ClientQuotaExceeded);
    EXPECT_EQ(tracker.clientAllocated(kClientA), 8U);

    // Peers keep full access to the remaining 40 display regions while 16 stay reserved.
    EXPECT_EQ(tracker.acquireRegions(kClientB, 8U), QuotaDecision::Granted);
    EXPECT_EQ(tracker.availableDisplayRegions(), kMaxDisplayRegions - 16U);
    for (uint64_t c = 1ULL; c <= 4ULL; ++c) {
        ASSERT_EQ(tracker.acquireRegions(500ULL + c, 8U), QuotaDecision::Granted);
    }
    EXPECT_EQ(tracker.totalAllocated(), kMaxDisplayRegions);
    EXPECT_EQ(kReservedSystemRegions, 16U);
    EXPECT_EQ(tracker.setClientQuota(999ULL, 16U), QuotaDecision::Granted);
    EXPECT_EQ(tracker.acquireRegions(999ULL, 1U), QuotaDecision::DisplayCapExceeded);
}

TEST(Phase003Security, ForgedAndUnauthorisedControlMessagesRejected)
{
    ControlEndpoint endpoint { 7ULL };
    const CapabilityDescriptor capA = mintDescriptor(0U, 1ULL, kClientA, kRightRead, ObjectKind::Surface);
    DecodedControlRequest req { };

    EXPECT_EQ(
        endpoint.dispatchControlMessage(makeEnvelope(kClientB, DisplayOp::SubmitFrameBatch, 1ULL, 0U), capA, true, req),
        EndpointStatus::CapabilityDenied);
    EXPECT_EQ(
        endpoint.dispatchControlMessage(makeEnvelope(kClientA, DisplayOp::SubmitFrameBatch, 2ULL, 0U), capA, true, req),
        EndpointStatus::CapabilityDenied);
    EXPECT_EQ(endpoint.dispatchControlMessage(
                  makeEnvelope(kClientA, DisplayOp::SubmitFrameBatch, 1ULL, 0U), capA, false, req),
        EndpointStatus::CapabilityDenied);
    EXPECT_EQ(
        endpoint.dispatchControlMessage(makeEnvelope(kClientA, DisplayOp::DestroySurface, 1ULL, 0U), capA, true, req),
        EndpointStatus::CapabilityDenied);
}

TEST(Phase003Fault, ClosedEndpointAndMalformedEnvelopesFailClosed)
{
    ControlEndpoint closed { 0ULL };
    EXPECT_FALSE(closed.isOpen());
    DecodedControlRequest req { };
    const CapabilityDescriptor cap { };
    EXPECT_EQ(closed.dispatchControlMessage(IpcEnvelope { }, cap, false, req), EndpointStatus::EndpointClosed);

    ControlEndpoint endpoint { 9ULL };
    IpcEnvelope badMeta = makeEnvelope(kClientA, DisplayOp::CreateSurface, 0ULL, 0U);
    badMeta.senderTid   = 0ULL;
    EXPECT_EQ(endpoint.dispatchControlMessage(badMeta, cap, false, req), EndpointStatus::InvalidKernelMetadata);

    IpcEnvelope badHeader  = makeEnvelope(kClientA, DisplayOp::CreateSurface, 0ULL, 0U);
    badHeader.rawHeader[0] = 0x00U;
    EXPECT_EQ(endpoint.dispatchControlMessage(badHeader, cap, false, req), EndpointStatus::InvalidWireHeader);

    IpcEnvelope badLen   = makeEnvelope(kClientA, DisplayOp::CreateSurface, 0ULL, 4U);
    badLen.payloadLength = 8U;
    EXPECT_EQ(endpoint.dispatchControlMessage(badLen, cap, false, req), EndpointStatus::PayloadLengthMismatch);

    endpoint.close();
    EXPECT_FALSE(endpoint.isOpen());
    EXPECT_EQ(
        endpoint.dispatchControlMessage(makeEnvelope(kClientA, DisplayOp::CreateSurface, 0ULL, 0U), cap, false, req),
        EndpointStatus::EndpointClosed);
}

TEST(Phase003Fault, QuotaInvalidArgumentsUnderflowAndClientTableFull)
{
    RegionQuotaTracker tracker { };
    EXPECT_EQ(tracker.setClientQuota(0ULL, 4U), QuotaDecision::InvalidArguments);
    EXPECT_EQ(tracker.setClientQuota(kClientA, 0U), QuotaDecision::InvalidArguments);
    EXPECT_EQ(tracker.setClientQuota(kClientA, kMaxDisplayRegions + 1U), QuotaDecision::InvalidArguments);
    EXPECT_EQ(tracker.acquireRegions(0ULL, 1U), QuotaDecision::InvalidArguments);
    EXPECT_EQ(tracker.acquireRegions(kClientA, 0U), QuotaDecision::InvalidArguments);
    EXPECT_EQ(tracker.releaseRegions(0ULL, 1U), QuotaDecision::InvalidArguments);
    EXPECT_EQ(tracker.releaseRegions(kClientA, 0U), QuotaDecision::InvalidArguments);
    EXPECT_EQ(tracker.releaseRegions(kClientA, 1U), QuotaDecision::UnknownAllocation);

    for (size_t i = 0U; i < kMaxTrackedClients; ++i) {
        ASSERT_EQ(tracker.setClientQuota(1000ULL + i, 2U), QuotaDecision::Granted);
    }
    EXPECT_EQ(tracker.setClientQuota(9999ULL, 2U), QuotaDecision::ClientTableFull);
    EXPECT_EQ(tracker.acquireRegions(9999ULL, 1U), QuotaDecision::ClientTableFull);
    ASSERT_EQ(tracker.acquireRegions(1000ULL, 2U), QuotaDecision::Granted);
    EXPECT_EQ(tracker.releaseRegions(1000ULL, 3U), QuotaDecision::UnknownAllocation);
    EXPECT_EQ(tracker.releaseRegions(1000ULL, 1U), QuotaDecision::Granted);
    EXPECT_EQ(tracker.clientAllocated(1000ULL), 1U);
    EXPECT_EQ(tracker.setClientQuota(1000ULL, 0U), QuotaDecision::InvalidArguments);
    EXPECT_EQ(tracker.releaseRegions(1000ULL, 1U), QuotaDecision::Granted);
    EXPECT_EQ(tracker.setClientQuota(1000ULL, kDefaultClientQuota), QuotaDecision::Granted);
    EXPECT_EQ(tracker.acquireRegions(1000ULL, 4U), QuotaDecision::Granted);
    EXPECT_EQ(tracker.setClientQuota(1000ULL, 2U), QuotaDecision::ClientQuotaExceeded);
}

} // namespace
