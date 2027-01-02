#include "dreadnought/isolation/CapabilityDescriptor.hpp"
#include "dreadnought/isolation/FocusKeyState.hpp"
#include "dreadnought/isolation/InputFocusRouter.hpp"
#include "dreadnought/isolation/ShortcutArbitrator.hpp"
#include "dreadnought/isolation/ShortcutDispatcher.hpp"
#include "dreadnought/isolation/ShortcutRegistry.hpp"
#include "dreadnought/isolation/SurfaceRegistry.hpp"

#include <gtest/gtest.h>

namespace {

using dreadnought::isolation::AccessResult;
using dreadnought::isolation::ArbitrationStatus;
using dreadnought::isolation::attenuateRights;
using dreadnought::isolation::CapabilityDescriptor;
using dreadnought::isolation::DispatchOutcome;
using dreadnought::isolation::FocusDelivery;
using dreadnought::isolation::FocusKeyState;
using dreadnought::isolation::InputEventKind;
using dreadnought::isolation::InputFocusRouter;
using dreadnought::isolation::isValidChord;
using dreadnought::isolation::kAllRightsMask;
using dreadnought::isolation::KeyReleaseBatch;
using dreadnought::isolation::kMaxPressedKeys;
using dreadnought::isolation::kMaxShortcuts;
using dreadnought::isolation::kMaxSurfaces;
using dreadnought::isolation::kRightManage;
using dreadnought::isolation::kRightRead;
using dreadnought::isolation::kRightSubmit;
using dreadnought::isolation::kRightWrite;
using dreadnought::isolation::mintDescriptor;
using dreadnought::isolation::ObjectKind;
using dreadnought::isolation::RawInputEvent;
using dreadnought::isolation::ShortcutArbitrator;
using dreadnought::isolation::ShortcutBinding;
using dreadnought::isolation::ShortcutChord;
using dreadnought::isolation::ShortcutDispatcher;
using dreadnought::isolation::ShortcutOwnerKind;
using dreadnought::isolation::ShortcutRegistry;
using dreadnought::isolation::SurfaceId;
using dreadnought::isolation::SurfaceRegistry;
using dreadnought::isolation::validateDescriptor;

constexpr uint64_t kBrokerBadge = 900ULL;
constexpr uint64_t kClientA     = 101ULL;
constexpr uint64_t kClientB     = 202ULL;
constexpr uint64_t kWmBadge     = 303ULL;

TEST(Phase002Unit, CapabilityAttenuationAndValidation)
{
    const CapabilityDescriptor root = mintDescriptor(0U, 1ULL, kClientA, kAllRightsMask, ObjectKind::Surface);
    CapabilityDescriptor forgedTag  = root;
    forgedTag.authTag               = 0ULL;
    EXPECT_FALSE(validateDescriptor(forgedTag, kClientA, kRightRead));
    EXPECT_TRUE(validateDescriptor(root, kClientA, kRightRead | kRightSubmit));
    EXPECT_FALSE(validateDescriptor(root, kClientB, kRightRead));
    EXPECT_FALSE(validateDescriptor(root, kClientA, 0U));
    EXPECT_FALSE(validateDescriptor(root, kClientA, 1U << 8U));

    CapabilityDescriptor badGen = root;
    badGen.generation           = 0ULL;
    EXPECT_FALSE(validateDescriptor(badGen, kClientA, kRightRead));

    CapabilityDescriptor badKind = root;
    badKind.kind                 = ObjectKind::Invalid;
    EXPECT_FALSE(validateDescriptor(badKind, kClientA, kRightRead));
    CapabilityDescriptor outOfRangeKind = mintDescriptor(0U, 1ULL, kClientA, kRightRead, static_cast<ObjectKind>(99U));
    EXPECT_FALSE(validateDescriptor(outOfRangeKind, kClientA, kRightRead));

    CapabilityDescriptor badBadge = root;
    badBadge.ownerBadge           = 0ULL;
    EXPECT_FALSE(validateDescriptor(badBadge, 0ULL, kRightRead));

    CapabilityDescriptor badRights = root;
    badRights.rights               = 0U;
    EXPECT_FALSE(validateDescriptor(badRights, kClientA, kRightRead));
    badRights.rights = kAllRightsMask | (1U << 5U);
    EXPECT_FALSE(validateDescriptor(badRights, kClientA, kRightRead));

    CapabilityDescriptor child { };
    EXPECT_TRUE(attenuateRights(root, kRightRead | kRightWrite, child));
    EXPECT_EQ(child.rights, kRightRead | kRightWrite);
    CapabilityDescriptor rejectedChild { };
    EXPECT_FALSE(attenuateRights(child, kRightManage, rejectedChild));
}

TEST(Phase002Unit, SurfaceRegistryLifecycleAndValidation)
{
    SurfaceRegistry registry { };
    CapabilityDescriptor descA { };
    EXPECT_EQ(registry.createSurface(kClientA, kAllRightsMask, descA), AccessResult::Ok);
    EXPECT_EQ(registry.activeCount(), 1U);

    SurfaceId surfId = 0U;
    EXPECT_EQ(registry.authoriseAccess(descA, kClientA, kRightSubmit, surfId), AccessResult::Ok);
    EXPECT_TRUE(registry.isActiveSurface(surfId));
    EXPECT_FALSE(registry.isActiveSurface(0U));
    EXPECT_FALSE(registry.isActiveSurface(static_cast<SurfaceId>(kMaxSurfaces + 1U)));

    EXPECT_EQ(registry.destroySurface(descA, kClientA), AccessResult::Ok);
    EXPECT_EQ(registry.activeCount(), 0U);
    EXPECT_FALSE(registry.isActiveSurface(surfId));
    EXPECT_EQ(registry.authoriseAccess(descA, kClientA, kRightRead, surfId), AccessResult::UnknownSurface);

    CapabilityDescriptor descB { };
    EXPECT_EQ(registry.createSurface(kClientA, kAllRightsMask, descB), AccessResult::Ok);
    EXPECT_EQ(registry.authoriseAccess(descA, kClientA, kRightRead, surfId), AccessResult::InvalidDescriptor);
}

TEST(Phase002Unit, ShortcutRegistryAndArbitrationPrecedence)
{
    ShortcutRegistry registry { kBrokerBadge };
    ShortcutArbitrator arbitrator { };
    EXPECT_EQ(registry.brokerBadge(), kBrokerBadge);
    EXPECT_FALSE(isValidChord(ShortcutChord { 0U, 10U }));
    EXPECT_FALSE(isValidChord(ShortcutChord { 1U, 0U }));

    const ShortcutBinding clientOne { 1U, kClientA, ShortcutOwnerKind::Client, ShortcutChord { 4U, 30U }, true, false };
    const ShortcutBinding clientTwo { 2U, kClientB, ShortcutOwnerKind::Client, ShortcutChord { 4U, 30U }, true, false };
    const ShortcutBinding wmChord { 3U, kWmBadge, ShortcutOwnerKind::WindowManager, ShortcutChord { 4U, 30U }, true,
        false };
    const ShortcutBinding clientThree { 4U, kClientA, ShortcutOwnerKind::Client, ShortcutChord { 4U, 30U }, true,
        false };

    uint32_t preempted = 99U;
    EXPECT_EQ(
        arbitrator.arbitrateRegistration(registry, kBrokerBadge, clientOne, preempted), ArbitrationStatus::Registered);
    EXPECT_EQ(preempted, 0U);
    EXPECT_EQ(arbitrator.arbitrateRegistration(registry, kBrokerBadge, clientTwo, preempted),
        ArbitrationStatus::ConflictWithExistingClient);
    EXPECT_EQ(arbitrator.arbitrateRegistration(registry, kBrokerBadge, wmChord, preempted),
        ArbitrationStatus::PreemptedClientForSystem);
    EXPECT_EQ(preempted, 1U);
    EXPECT_EQ(arbitrator.arbitrateRegistration(registry, kBrokerBadge, clientThree, preempted),
        ArbitrationStatus::ConflictWithSystemChord);

    const ShortcutBinding dupId { 3U, kClientA, ShortcutOwnerKind::Client, ShortcutChord { 4U, 31U }, true, false };
    EXPECT_EQ(arbitrator.arbitrateRegistration(registry, kBrokerBadge, dupId, preempted),
        ArbitrationStatus::RejectedInvalidChord);
    const ShortcutBinding badOwnerKind { 9U, kClientA, static_cast<ShortcutOwnerKind>(9U), ShortcutChord { 4U, 32U },
        true, false };
    EXPECT_EQ(arbitrator.arbitrateRegistration(registry, kBrokerBadge, badOwnerKind, preempted),
        ArbitrationStatus::RejectedInvalidChord);
    EXPECT_FALSE(registry.insertConsented(kBrokerBadge, badOwnerKind));
    EXPECT_FALSE(registry.insertConsented(kBrokerBadge, dupId));
    EXPECT_FALSE(registry.revokeShortcut(kClientA, 3U));
    EXPECT_FALSE(registry.revokeShortcut(kBrokerBadge, 999U));
    EXPECT_TRUE(registry.revokeShortcut(kBrokerBadge, 3U));
    EXPECT_EQ(registry.activeCount(), 0U);
}

TEST(Phase002Security, SurfaceConfidentialityBlocksCrossClientAccess)
{
    SurfaceRegistry registry { };
    CapabilityDescriptor descA { };
    ASSERT_EQ(registry.createSurface(kClientA, kRightRead | kRightSubmit, descA), AccessResult::Ok);

    SurfaceId surfId = 0U;
    EXPECT_EQ(registry.authoriseAccess(descA, kClientB, kRightRead, surfId), AccessResult::DeniedCrossClient);
    EXPECT_EQ(surfId, 0U);

    CapabilityDescriptor forged = descA;
    forged.ownerBadge           = kClientB;
    EXPECT_EQ(registry.authoriseAccess(forged, kClientB, kRightRead, surfId), AccessResult::InsufficientRights);

    EXPECT_EQ(registry.authoriseAccess(descA, kClientA, kRightManage, surfId), AccessResult::InsufficientRights);
    EXPECT_EQ(registry.destroySurface(descA, kClientA), AccessResult::InsufficientRights);

    CapabilityDescriptor badKind = descA;
    badKind.kind                 = ObjectKind::Buffer;
    EXPECT_EQ(registry.authoriseAccess(badKind, kClientA, kRightRead, surfId), AccessResult::InvalidDescriptor);

    CapabilityDescriptor badGen = descA;
    badGen.generation           = 0ULL;
    EXPECT_EQ(registry.authoriseAccess(badGen, kClientA, kRightRead, surfId), AccessResult::InvalidDescriptor);

    CapabilityDescriptor escalated = descA;
    escalated.rights               = kAllRightsMask;
    EXPECT_EQ(registry.authoriseAccess(escalated, kClientA, kRightWrite, surfId), AccessResult::InsufficientRights);

    CapabilityDescriptor badSlot = descA;
    badSlot.slotIndex            = static_cast<uint32_t>(kMaxSurfaces);
    EXPECT_EQ(registry.authoriseAccess(badSlot, kClientA, kRightRead, surfId), AccessResult::InvalidDescriptor);
}

TEST(Phase002Security, ShortcutPrivacyAndUnprivilegedBrokerRejection)
{
    ShortcutRegistry registry { kBrokerBadge };
    ShortcutArbitrator arbitrator { };
    InputFocusRouter router { };
    ShortcutDispatcher dispatcher { };

    uint32_t preempted = 0U;
    const ShortcutBinding unconsented { 1U, kClientA, ShortcutOwnerKind::Client, ShortcutChord { 2U, 40U }, false,
        false };
    const ShortcutBinding badChord { 2U, kClientA, ShortcutOwnerKind::Client, ShortcutChord { 0U, 40U }, true, false };
    const ShortcutBinding valid { 3U, kClientB, ShortcutOwnerKind::Client, ShortcutChord { 2U, 40U }, true, false };
    EXPECT_EQ(arbitrator.arbitrateRegistration(registry, kClientA, valid, preempted),
        ArbitrationStatus::RejectedUnprivilegedBroker);
    EXPECT_EQ(arbitrator.arbitrateRegistration(registry, 0ULL, valid, preempted),
        ArbitrationStatus::RejectedUnprivilegedBroker);
    EXPECT_EQ(arbitrator.arbitrateRegistration(registry, kBrokerBadge, unconsented, preempted),
        ArbitrationStatus::RejectedUnconsented);
    EXPECT_EQ(arbitrator.arbitrateRegistration(registry, kBrokerBadge, badChord, preempted),
        ArbitrationStatus::RejectedInvalidChord);
    ASSERT_EQ(
        arbitrator.arbitrateRegistration(registry, kBrokerBadge, valid, preempted), ArbitrationStatus::Registered);

    EXPECT_FALSE(registry.insertConsented(kClientA, valid));
    EXPECT_FALSE(registry.insertConsented(kBrokerBadge, unconsented));

    (void)router.setFocusedSurface(1U);
    const RawInputEvent shortcutKey { InputEventKind::KeyDown, 40U, 10, 20 };
    const DispatchOutcome hit = dispatcher.dispatchInput(registry, router, shortcutKey, 2U);
    EXPECT_TRUE(hit.activation.matched);
    EXPECT_EQ(hit.activation.targetBadge, kClientB);
    EXPECT_EQ(hit.activation.shortcutId, 3U);
    EXPECT_FALSE(hit.rawDelivered);
    EXPECT_EQ(hit.rawDelivery.targetSurfaceId, 0U);
    const RawInputEvent shortcutUp { InputEventKind::KeyUp, 40U, 10, 20 };
    const DispatchOutcome hitUp = dispatcher.dispatchInput(registry, router, shortcutUp, 2U);
    EXPECT_FALSE(hitUp.rawDelivered);
    EXPECT_EQ(router.pressedKeyCount(), 0U);

    const RawInputEvent normalKey { InputEventKind::KeyDown, 41U, 10, 20 };
    const DispatchOutcome miss = dispatcher.dispatchInput(registry, router, normalKey, 2U);
    EXPECT_FALSE(miss.activation.matched);
    EXPECT_TRUE(miss.rawDelivered);
    EXPECT_EQ(miss.rawDelivery.targetSurfaceId, 1U);
}

TEST(Phase002Integration, FocusSwitchReleasesKeysBeforeNewRouting)
{
    InputFocusRouter router { };
    ShortcutRegistry registry { kBrokerBadge };
    ShortcutDispatcher dispatcher { };

    const FocusDelivery unfocused = router.routeRawEvent(RawInputEvent { InputEventKind::PointerMove, 0U, 5, 5 });
    EXPECT_FALSE(unfocused.delivered);

    const KeyReleaseBatch initial = router.setFocusedSurface(1U);
    EXPECT_EQ(initial.count, 0U);
    EXPECT_EQ(router.focusedSurface(), 1U);

    EXPECT_TRUE(router.routeRawEvent(RawInputEvent { InputEventKind::KeyDown, 17U, 0, 0 }).keyStateAccepted);
    EXPECT_TRUE(router.routeRawEvent(RawInputEvent { InputEventKind::KeyDown, 18U, 0, 0 }).keyStateAccepted);
    EXPECT_TRUE(router.routeRawEvent(RawInputEvent { InputEventKind::KeyDown, 18U, 0, 0 }).keyStateAccepted);
    EXPECT_EQ(router.pressedKeyCount(), 2U);
    EXPECT_TRUE(router.routeRawEvent(RawInputEvent { InputEventKind::KeyUp, 17U, 0, 0 }).keyStateAccepted);
    const FocusDelivery unmatchedUp = router.routeRawEvent(RawInputEvent { InputEventKind::KeyUp, 99U, 0, 0 });
    EXPECT_FALSE(unmatchedUp.keyStateAccepted);
    EXPECT_FALSE(unmatchedUp.delivered);
    EXPECT_EQ(unmatchedUp.targetSurfaceId, 0U);
    const FocusDelivery badEvent = router.routeRawEvent(RawInputEvent { static_cast<InputEventKind>(9U), 10U, 0, 0 });
    EXPECT_FALSE(badEvent.delivered);
    EXPECT_TRUE(router.routeRawEvent(RawInputEvent { InputEventKind::PointerButton, 1U, 12, 34 }).delivered);

    const KeyReleaseBatch switched = router.setFocusedSurface(2U);
    EXPECT_EQ(switched.outgoingSurfaceId, 1U);
    ASSERT_EQ(switched.count, 1U);
    EXPECT_EQ(switched.keyCodes[0], 18U);
    EXPECT_EQ(router.pressedKeyCount(), 0U);
    EXPECT_EQ(router.focusedSurface(), 2U);

    const DispatchOutcome pointer
        = dispatcher.dispatchInput(registry, router, RawInputEvent { InputEventKind::PointerMove, 0U, 1, 2 }, 0U);
    EXPECT_TRUE(pointer.rawDelivered);
    EXPECT_EQ(pointer.rawDelivery.targetSurfaceId, 2U);
}

TEST(Phase002Fault, CapacityExhaustionAndKeyOverflowRecoverCleanly)
{
    SurfaceRegistry surfaces { };
    CapabilityDescriptor invalidOut { };
    EXPECT_EQ(surfaces.createSurface(0ULL, kRightRead, invalidOut), AccessResult::InvalidDescriptor);
    for (size_t i = 0U; i < kMaxSurfaces; ++i) {
        CapabilityDescriptor desc { };
        ASSERT_EQ(surfaces.createSurface(kClientA, kAllRightsMask, desc), AccessResult::Ok);
    }
    CapabilityDescriptor extra { };
    EXPECT_EQ(surfaces.createSurface(kClientA, kAllRightsMask, extra), AccessResult::CapacityExhausted);

    ShortcutRegistry shortcuts { kBrokerBadge };
    ShortcutArbitrator arbitrator { };
    uint32_t preempted = 0U;
    for (size_t i = 0U; i < kMaxShortcuts; ++i) {
        const ShortcutBinding binding {
            static_cast<uint32_t>(i + 1U),
            kClientA,
            ShortcutOwnerKind::Client,
            ShortcutChord { 1U, static_cast<uint32_t>(i + 1U) },
            true,
            false,
        };
        ASSERT_EQ(arbitrator.arbitrateRegistration(shortcuts, kBrokerBadge, binding, preempted),
            ArbitrationStatus::Registered);
    }
    const ShortcutBinding overflow { 999U, kClientB, ShortcutOwnerKind::Client, ShortcutChord { 2U, 1U }, true, false };
    EXPECT_EQ(arbitrator.arbitrateRegistration(shortcuts, kBrokerBadge, overflow, preempted),
        ArbitrationStatus::CapacityExhausted);
    EXPECT_FALSE(shortcuts.insertConsented(kBrokerBadge, overflow));
    EXPECT_EQ(dreadnought::isolation::kMaxActiveShortcutKeys, kMaxShortcuts);

    FocusKeyState keys { };
    EXPECT_FALSE(keys.recordKeyDown(1U, 10U));
    EXPECT_FALSE(keys.recordKeyUp(1U, 10U));
    (void)keys.releaseAllForFocusLoss(1U);
    for (uint32_t k = 1U; k <= kMaxPressedKeys; ++k) {
        EXPECT_TRUE(keys.recordKeyDown(1U, k));
    }
    EXPECT_FALSE(keys.recordKeyDown(1U, 99U));
    EXPECT_FALSE(keys.recordKeyDown(2U, 1U));
    EXPECT_FALSE(keys.recordKeyDown(1U, 0U));
    const KeyReleaseBatch cleared = keys.releaseAllForFocusLoss(0U);
    EXPECT_EQ(cleared.count, kMaxPressedKeys);
    EXPECT_EQ(keys.pressedCount(), 0U);
    EXPECT_EQ(keys.focusedSurfaceId(), 0U);

    InputFocusRouter router { };
    EXPECT_EQ(router.setFocusedSurface(1U).count, 0U);
    for (uint32_t k = 1U; k <= kMaxPressedKeys; ++k) {
        EXPECT_TRUE(router.routeRawEvent(RawInputEvent { InputEventKind::KeyDown, k, 0, 0 }).delivered);
    }
    const FocusDelivery overflowKey = router.routeRawEvent(RawInputEvent { InputEventKind::KeyDown, 99U, 0, 0 });
    EXPECT_FALSE(overflowKey.keyStateAccepted);
    EXPECT_FALSE(overflowKey.delivered);
    EXPECT_EQ(router.setFocusedSurface(1U).count, 0U);
    EXPECT_EQ(router.pressedKeyCount(), kMaxPressedKeys);
}

} // namespace
