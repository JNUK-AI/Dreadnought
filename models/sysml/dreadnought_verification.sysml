package DreadnoughtVerification {
    doc /* Complete formal verification traces linking all Dreadnought requirements to headers, proofs, and zero-waiver gates. */
    private import VanguardNormative::*;

    verification def VerifyColourManagement {
        doc /* Parent trace covering colour spaces, linear-light blending, and per-output calibration. */
        @VerificationTrace {
            requirementId = "REQ-DS-001";
            subsystem = "Colour";
            status = "verified";
            targetPhase = "Phase 4";
            component = "include/dreadnought/colour/ColourSpace.hpp, include/dreadnought/colour/CalibrationPipeline.hpp, include/dreadnought/calibrator/CalibrationAuthority.hpp, include/dreadnought/colour/LegacyColourFallback.hpp, include/dreadnought/colour/PixelEncoding.hpp, include/dreadnought/calibrator/CalibrationTableStore.hpp, include/dreadnought/calibrator/OutputCalibrationMap.hpp";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase004Colour.cpp";
            testCategories = "unit, integration, system, performance, security, resilience";
            testTargets = "unit_colour, integration_colour_outputs, system_live_calibration, performance_tile_calibration, security_calibrator_auth, resilience_calibrator_faults";
        }
    }

    verification def VerifySurfaceColourSpace {
        doc /* Verifies unique colour space assignment for each active display surface. */
        @VerificationTrace {
            requirementId = "REQ-DS-001-01";
            parentRequirementId = "REQ-DS-001";
            subsystem = "Colour";
            status = "verified";
            targetPhase = "Phase 4";
            component = "include/dreadnought/colour/ColourSpace.hpp";
            smtProof = "verification/smt/REQ-DS-001-01.py";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase004Colour.cpp";
            testCategories = "unit, integration, coverage";
            testTargets = "unit_colour, integration_colour_outputs, coverage_gcov";
        }
    }

    verification def VerifyCalibrationOrdering {
        doc /* Verifies dirty-tile calibration runs after compositing and before scanout. */
        @VerificationTrace {
            requirementId = "REQ-DS-001-02";
            parentRequirementId = "REQ-DS-001";
            subsystem = "Colour";
            status = "verified";
            targetPhase = "Phase 4";
            component = "include/dreadnought/colour/CalibrationPipeline.hpp";
            smtProof = "verification/smt/REQ-DS-001-02.py";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase004Colour.cpp";
            testCategories = "unit, system, performance, resilience, fuzz, coverage";
            testTargets = "unit_colour, system_live_calibration, performance_tile_calibration, resilience_calibrator_faults, fuzz_sanitisers, coverage_gcov";
        }
    }

    verification def VerifyCalibratorPrivilege {
        doc /* Verifies badge-authenticated restriction of calibration table loading. */
        @VerificationTrace {
            requirementId = "REQ-DS-001-03";
            parentRequirementId = "REQ-DS-001";
            subsystem = "Calibrator";
            status = "verified";
            targetPhase = "Phase 4";
            component = "include/dreadnought/calibrator/CalibrationAuthority.hpp";
            smtProof = "verification/smt/REQ-DS-001-03.py";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase004Colour.cpp";
            testCategories = "unit, security, resilience, coverage";
            testTargets = "unit_colour, security_calibrator_auth, resilience_calibrator_faults, coverage_gcov";
        }
    }

    verification def VerifyLegacySrgbFallback {
        doc /* Verifies default sRGB colour space tagging for untagged client surfaces. */
        @VerificationTrace {
            requirementId = "REQ-DS-001-04";
            parentRequirementId = "REQ-DS-001";
            subsystem = "Colour";
            status = "verified";
            targetPhase = "Phase 4";
            component = "include/dreadnought/colour/LegacyColourFallback.hpp";
            smtProof = "verification/smt/REQ-DS-001-04.py";
            runtimeTest = "tests/host/TestPhase004Colour.cpp";
            testCategories = "unit, integration, coverage";
            testTargets = "unit_colour, integration_colour_outputs, coverage_gcov";
        }
    }

    verification def VerifyLinearLightBlending {
        doc /* Verifies bounded fixed-point linear-light conversion for 8-bit and 10-bit pixels. */
        @VerificationTrace {
            requirementId = "REQ-DS-001-05";
            parentRequirementId = "REQ-DS-001";
            subsystem = "Colour";
            status = "verified";
            targetPhase = "Phase 4";
            component = "include/dreadnought/colour/PixelEncoding.hpp";
            bmcProof = "verification/bmc/PixelEncodingBmc.cpp";
            runtimeTest = "tests/host/TestPhase004Colour.cpp";
            testCategories = "unit, fuzz, coverage";
            testTargets = "unit_colour, fuzz_sanitisers, coverage_gcov";
        }
    }

    verification def VerifyBootIdentityAndLiveOverride {
        doc /* Verifies boot-identity table availability and atomic live in-session replacements. */
        @VerificationTrace {
            requirementId = "REQ-DS-001-06";
            parentRequirementId = "REQ-DS-001";
            subsystem = "Calibrator";
            status = "verified";
            targetPhase = "Phase 4";
            component = "include/dreadnought/calibrator/CalibrationTableStore.hpp";
            smtProof = "verification/smt/REQ-DS-001-06.py";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase004Colour.cpp";
            testCategories = "unit, integration, system, coverage";
            testTargets = "unit_colour, integration_colour_outputs, system_live_calibration, coverage_gcov";
        }
    }

    verification def VerifyPerOutputCalibrationBinding {
        doc /* Verifies independent calibration table bindings per connected display output. */
        @VerificationTrace {
            requirementId = "REQ-DS-001-07";
            parentRequirementId = "REQ-DS-001";
            subsystem = "Calibrator";
            status = "verified";
            targetPhase = "Phase 4";
            component = "include/dreadnought/calibrator/OutputCalibrationMap.hpp";
            smtProof = "verification/smt/REQ-DS-001-07.py";
            runtimeTest = "tests/host/TestPhase004Colour.cpp";
            testCategories = "unit, integration, coverage";
            testTargets = "unit_colour, integration_colour_outputs, coverage_gcov";
        }
    }

    verification def VerifyClientIsolation {
        doc /* Parent trace covering capability isolation, focus exclusivity, and brokered shortcuts. */
        @VerificationTrace {
            requirementId = "REQ-DS-002";
            subsystem = "Isolation";
            status = "verified";
            targetPhase = "Phase 2";
            component = "include/dreadnought/isolation/CapabilityDescriptor.hpp, include/dreadnought/isolation/SurfaceRegistry.hpp, include/dreadnought/isolation/InputFocusRouter.hpp, include/dreadnought/isolation/ShortcutRegistry.hpp, include/dreadnought/isolation/ShortcutDispatcher.hpp, include/dreadnought/isolation/ShortcutArbitrator.hpp, include/dreadnought/isolation/FocusKeyState.hpp";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase002Isolation.cpp";
            testCategories = "unit, integration, security";
            testTargets = "unit_isolation, integration_input_shortcuts, security_isolation";
        }
    }

    verification def VerifyCapabilityDescriptors {
        doc /* Verifies monotonic rights attenuation and generation tags for capability descriptors. */
        @VerificationTrace {
            requirementId = "REQ-DS-002-01";
            parentRequirementId = "REQ-DS-002";
            subsystem = "Isolation";
            status = "verified";
            targetPhase = "Phase 2";
            component = "include/dreadnought/isolation/CapabilityDescriptor.hpp";
            smtProof = "verification/smt/REQ-DS-002-01.py";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase002Isolation.cpp";
            testCategories = "unit, security, fuzz, coverage";
            testTargets = "unit_isolation, security_isolation, fuzz_sanitisers, coverage_gcov";
        }
    }

    verification def VerifySurfaceConfidentiality {
        doc /* Verifies strict owner-badge checks blocking cross-client surface access. */
        @VerificationTrace {
            requirementId = "REQ-DS-002-02";
            parentRequirementId = "REQ-DS-002";
            subsystem = "Isolation";
            status = "verified";
            targetPhase = "Phase 2";
            component = "include/dreadnought/isolation/SurfaceRegistry.hpp";
            smtProof = "verification/smt/REQ-DS-002-02.py";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase002Isolation.cpp";
            testCategories = "unit, security, resilience, coverage";
            testTargets = "unit_isolation, security_isolation, resilience_isolation_faults, coverage_gcov";
        }
    }

    verification def VerifyInputFocusExclusive {
        doc /* Verifies single-surface exclusive routing of raw input events. */
        @VerificationTrace {
            requirementId = "REQ-DS-002-03";
            parentRequirementId = "REQ-DS-002";
            subsystem = "Isolation";
            status = "verified";
            targetPhase = "Phase 2";
            component = "include/dreadnought/isolation/InputFocusRouter.hpp";
            smtProof = "verification/smt/REQ-DS-002-03.py";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase002Isolation.cpp";
            testCategories = "unit, integration, security, coverage";
            testTargets = "unit_isolation, integration_input_shortcuts, security_isolation, coverage_gcov";
        }
    }

    verification def VerifyGlobalShortcutService {
        doc /* Verifies broker-authenticated registration of consented global shortcuts. */
        @VerificationTrace {
            requirementId = "REQ-DS-002-04";
            parentRequirementId = "REQ-DS-002";
            subsystem = "Isolation";
            status = "verified";
            targetPhase = "Phase 2";
            component = "include/dreadnought/isolation/ShortcutRegistry.hpp";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase002Isolation.cpp";
            testCategories = "unit, security, integration, coverage";
            testTargets = "unit_isolation, security_isolation, integration_input_shortcuts, coverage_gcov";
        }
    }

    verification def VerifyShortcutPrivacy {
        doc /* Verifies shortcut activation notifications expose zero unrelated input events. */
        @VerificationTrace {
            requirementId = "REQ-DS-002-05";
            parentRequirementId = "REQ-DS-002";
            subsystem = "Isolation";
            status = "verified";
            targetPhase = "Phase 2";
            component = "include/dreadnought/isolation/ShortcutDispatcher.hpp";
            smtProof = "verification/smt/REQ-DS-002-05.py";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase002Isolation.cpp";
            testCategories = "unit, security, coverage";
            testTargets = "unit_isolation, security_isolation, coverage_gcov";
        }
    }

    verification def VerifyShortcutArbitration {
        doc /* Verifies window manager priority and first-registered client precedence on duplicates. */
        @VerificationTrace {
            requirementId = "REQ-DS-002-06";
            parentRequirementId = "REQ-DS-002";
            subsystem = "Isolation";
            status = "verified";
            targetPhase = "Phase 2";
            component = "include/dreadnought/isolation/ShortcutArbitrator.hpp";
            smtProof = "verification/smt/REQ-DS-002-06.py";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase002Isolation.cpp";
            testCategories = "unit, integration, coverage";
            testTargets = "unit_isolation, integration_input_shortcuts, coverage_gcov";
        }
    }

    verification def VerifyFocusLossStateReset {
        doc /* Verifies pressed key state clears before transferring focus to a new surface. */
        @VerificationTrace {
            requirementId = "REQ-DS-002-07";
            parentRequirementId = "REQ-DS-002";
            subsystem = "Isolation";
            status = "verified";
            targetPhase = "Phase 2";
            component = "include/dreadnought/isolation/FocusKeyState.hpp";
            bmcProof = "verification/bmc/FocusKeyStateBmc.cpp";
            runtimeTest = "tests/host/TestPhase002Isolation.cpp";
            testCategories = "unit, integration, resilience, coverage";
            testTargets = "unit_isolation, integration_input_shortcuts, resilience_isolation_faults, coverage_gcov";
        }
    }

    verification def VerifyTransportBounds {
        doc /* Parent trace covering bounded IPC commits, multi-region buffers, arenas, quotas, and tile damage. */
        @VerificationTrace {
            requirementId = "REQ-DS-003";
            subsystem = "Transport";
            status = "verified";
            targetPhase = "Phase 3";
            component = "include/dreadnought/transport/FrameBatch.hpp, include/dreadnought/transport/SharedBuffer.hpp, include/dreadnought/transport/ControlEndpoint.hpp, include/dreadnought/transport/MultiRegionBuffer.hpp, include/dreadnought/transport/SubRegionArena.hpp, include/dreadnought/transport/RegionQuotaTracker.hpp, include/dreadnought/transport/DamageAccumulator.hpp";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase003Transport.cpp";
            testCategories = "unit, integration, performance, security, resilience";
            testTargets = "unit_transport, integration_transport_ipc, performance_transport_budget, security_transport_quota, resilience_transport_faults";
        }
    }

    verification def VerifyFrameBatching {
        doc /* Verifies single batched IPC commit per frame per surface. */
        @VerificationTrace {
            requirementId = "REQ-DS-003-01";
            parentRequirementId = "REQ-DS-003";
            subsystem = "Transport";
            status = "verified";
            targetPhase = "Phase 3";
            component = "include/dreadnought/transport/FrameBatch.hpp";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase003Transport.cpp";
            testCategories = "unit, performance, coverage";
            testTargets = "unit_transport, performance_transport_budget, coverage_gcov";
        }
    }

    verification def VerifySharedMemoryBuffers {
        doc /* Verifies shared-memory pixel views, stride bounds, and read-only sealing. */
        @VerificationTrace {
            requirementId = "REQ-DS-003-02";
            parentRequirementId = "REQ-DS-003";
            subsystem = "Transport";
            status = "verified";
            targetPhase = "Phase 3";
            component = "include/dreadnought/transport/SharedBuffer.hpp";
            bmcProof = "verification/bmc/SharedBufferBmc.cpp";
            runtimeTest = "tests/host/TestPhase003Transport.cpp";
            testCategories = "unit, integration, performance, coverage";
            testTargets = "unit_transport, integration_transport_ipc, performance_transport_budget, coverage_gcov";
        }
    }

    verification def VerifyCapabilityControlChannel {
        doc /* Verifies capability-checked control endpoint validation of kernel metadata and wire headers. */
        @VerificationTrace {
            requirementId = "REQ-DS-003-03";
            parentRequirementId = "REQ-DS-003";
            subsystem = "Transport";
            status = "verified";
            targetPhase = "Phase 3";
            component = "include/dreadnought/transport/ControlEndpoint.hpp";
            smtProof = "verification/smt/REQ-DS-003-03.py";
            runtimeTest = "tests/host/TestPhase003Transport.cpp";
            testCategories = "unit, integration, security, resilience, coverage";
            testTargets = "unit_transport, integration_transport_ipc, security_transport_quota, resilience_transport_faults, coverage_gcov";
        }
    }

    verification def VerifyMultiRegionFrameBuffers {
        doc /* Verifies multi-region frame composition across up to 16 bounded shared-memory segments. */
        @VerificationTrace {
            requirementId = "REQ-DS-003-04";
            parentRequirementId = "REQ-DS-003";
            subsystem = "Transport";
            status = "verified";
            targetPhase = "Phase 3";
            component = "include/dreadnought/transport/MultiRegionBuffer.hpp";
            smtProof = "verification/smt/REQ-DS-003-04.py";
            bmcProof = "verification/bmc/MultiRegionBufferBmc.cpp";
            runtimeTest = "tests/host/TestPhase003Transport.cpp";
            testCategories = "unit, integration, performance, coverage";
            testTargets = "unit_transport, integration_transport_ipc, performance_transport_budget, coverage_gcov";
        }
    }

    verification def VerifySubRegionSliceArenas {
        doc /* Verifies aligned, non-overlapping sub-region slice allocation inside one shared region. */
        @VerificationTrace {
            requirementId = "REQ-DS-003-05";
            parentRequirementId = "REQ-DS-003";
            subsystem = "Transport";
            status = "verified";
            targetPhase = "Phase 3";
            component = "include/dreadnought/transport/SubRegionArena.hpp";
            bmcProof = "verification/bmc/SubRegionArenaBmc.cpp";
            runtimeTest = "tests/host/TestPhase003Transport.cpp";
            testCategories = "unit, fuzz, coverage";
            testTargets = "unit_transport, fuzz_sanitisers, coverage_gcov";
        }
    }

    verification def VerifyDisplayRegionQuotas {
        doc /* Verifies the 48-region display pool cap and per-client shared-region quotas. */
        @VerificationTrace {
            requirementId = "REQ-DS-003-06";
            parentRequirementId = "REQ-DS-003";
            subsystem = "Transport";
            status = "verified";
            targetPhase = "Phase 3";
            component = "include/dreadnought/transport/RegionQuotaTracker.hpp";
            smtProof = "verification/smt/REQ-DS-003-06.py";
            runtimeTest = "tests/host/TestPhase003Transport.cpp";
            testCategories = "unit, security, resilience, coverage";
            testTargets = "unit_transport, security_transport_quota, resilience_transport_faults, coverage_gcov";
        }
    }

    verification def VerifyTileAlignedDamageCoalescing {
        doc /* Verifies outward 64x64 tile snapping and bounded coalescing into at most 32 damage rectangles. */
        @VerificationTrace {
            requirementId = "REQ-DS-003-07";
            parentRequirementId = "REQ-DS-003";
            subsystem = "Transport";
            status = "verified";
            targetPhase = "Phase 3";
            component = "include/dreadnought/transport/DamageAccumulator.hpp";
            bmcProof = "verification/bmc/DamageAccumulatorBmc.cpp";
            runtimeTest = "tests/host/TestPhase003Transport.cpp";
            testCategories = "unit, performance, fuzz, coverage";
            testTargets = "unit_transport, performance_transport_budget, fuzz_sanitisers, coverage_gcov";
        }
    }

    verification def VerifyVerifiableArchitecture {
        doc /* Parent trace covering Phase 001 architecture, wire IDL, and Ring-3 driver contracts. */
        @VerificationTrace {
            requirementId = "REQ-DS-004";
            subsystem = "Architecture";
            status = "verified";
            targetPhase = "Phase 1";
            component = "include/dreadnought/driver/FramebufferDriver.hpp, include/dreadnought/proto/IdlSchema.hpp, include/dreadnought/proto/Bindings.hpp, include/dreadnought/proto/OutputGeometryWire.hpp, include/dreadnought/driver/ScanoutBackend.hpp, include/dreadnought/driver/OutputRegistry.hpp, include/dreadnought/conformance/ConformanceRunner.hpp";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase001Foundation.cpp";
            testCategories = "unit, integration";
            testTargets = "unit_foundation, integration_driver_bindings";
        }
    }

    verification def VerifyUserspaceDrivers {
        doc /* Verifies that FramebufferDriver executes strictly at Ring-3 privilege level. */
        @VerificationTrace {
            requirementId = "REQ-DS-004-01";
            parentRequirementId = "REQ-DS-004";
            subsystem = "Driver";
            status = "verified";
            targetPhase = "Phase 1";
            component = "include/dreadnought/driver/FramebufferDriver.hpp";
            smtProof = "verification/smt/REQ-DS-004-01.py";
            runtimeTest = "tests/host/TestPhase001Foundation.cpp";
            testCategories = "unit, security, integration, coverage";
            testTargets = "unit_foundation, security_static, integration_driver_bindings, coverage_gcov";
        }
    }

    verification def VerifySingleInterfaceDefinition {
        doc /* Verifies that one authoritative IDL schema digest anchors the wire format. */
        @VerificationTrace {
            requirementId = "REQ-DS-004-02";
            parentRequirementId = "REQ-DS-004";
            subsystem = "Proto";
            status = "verified";
            targetPhase = "Phase 1";
            component = "include/dreadnought/proto/IdlSchema.hpp";
            smtProof = "verification/smt/REQ-DS-004-02.py";
            runtimeTest = "tests/host/TestPhase001Foundation.cpp";
            testCategories = "unit, fuzz, coverage";
            testTargets = "unit_foundation, fuzz_sanitisers, coverage_gcov";
        }
    }

    verification def VerifyGeneratedBindings {
        doc /* Verifies generated wire header encoding and decoding with ESBMC. */
        @VerificationTrace {
            requirementId = "REQ-DS-004-03";
            parentRequirementId = "REQ-DS-004";
            subsystem = "Proto";
            status = "verified";
            targetPhase = "Phase 1";
            component = "include/dreadnought/proto/Bindings.hpp";
            bmcProof = "verification/bmc/WireSerialiseBmc.cpp";
            runtimeTest = "tests/host/TestPhase001Foundation.cpp";
            testCategories = "unit, integration, fuzz, coverage";
            testTargets = "unit_foundation, integration_driver_bindings, fuzz_sanitisers, coverage_gcov";
        }
    }

    verification def VerifyConformanceSuite {
        doc /* Verifies the portable eight-domain conformance suite runner for independent implementations. */
        @VerificationTrace {
            requirementId = "REQ-DS-004-04";
            parentRequirementId = "REQ-DS-004";
            subsystem = "Conformance";
            status = "verified";
            targetPhase = "Phase 8";
            component = "include/dreadnought/conformance/ConformanceRunner.hpp";
            smtProof = "verification/smt/REQ-DS-004-04.py";
            runtimeTest = "tests/host/TestPhase008Release.cpp";
            testCategories = "unit, smoke, integration, system, resilience, coverage";
            testTargets = "unit_release, smoke_displayconf, integration_a11y_conformance, system_displayconf_all, resilience_conformance_faults, coverage_gcov";
        }
    }

    verification def VerifyWireScaleAndCoordinateBounds {
        doc /* Verifies 32-bit coordinate bounds and milli-scale density validation with Z3 and ESBMC. */
        @VerificationTrace {
            requirementId = "REQ-DS-004-05";
            parentRequirementId = "REQ-DS-004";
            subsystem = "Proto";
            status = "verified";
            targetPhase = "Phase 1";
            component = "include/dreadnought/proto/OutputGeometryWire.hpp";
            smtProof = "verification/smt/REQ-DS-004-05.py";
            bmcProof = "verification/bmc/OutputGeometryWireBmc.cpp";
            runtimeTest = "tests/host/TestPhase001Foundation.cpp";
            testCategories = "unit, fuzz, coverage";
            testTargets = "unit_foundation, fuzz_sanitisers, coverage_gcov";
        }
    }

    verification def VerifyScanoutBackendAbstraction {
        doc /* Verifies abstract scanout backend isolation from direct hardware register access. */
        @VerificationTrace {
            requirementId = "REQ-DS-004-06";
            parentRequirementId = "REQ-DS-004";
            subsystem = "Driver";
            status = "verified";
            targetPhase = "Phase 1";
            component = "include/dreadnought/driver/ScanoutBackend.hpp";
            smtProof = "verification/smt/REQ-DS-004-06.py";
            runtimeTest = "tests/host/TestPhase001Foundation.cpp";
            testCategories = "unit, integration, security, coverage";
            testTargets = "unit_foundation, integration_driver_bindings, security_static, coverage_gcov";
        }
    }

    verification def VerifyMultiOutputRegistryAndHotplug {
        doc /* Verifies multi-output registry capacity and topology event emission with TLC. */
        @VerificationTrace {
            requirementId = "REQ-DS-004-07";
            parentRequirementId = "REQ-DS-004";
            subsystem = "Driver";
            status = "verified";
            targetPhase = "Phase 1";
            component = "include/dreadnought/driver/OutputRegistry.hpp";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase001Foundation.cpp";
            testCategories = "unit, integration, resilience, coverage";
            testTargets = "unit_foundation, integration_driver_bindings, resilience_faults, coverage_gcov";
        }
    }

    verification def VerifyTearFreePresentation {
        doc /* Parent trace covering swapchain leases, off-screen composition, VBlank flips, and resize co-latching. */
        @VerificationTrace {
            requirementId = "REQ-DS-005";
            subsystem = "Compositor";
            status = "verified";
            targetPhase = "Phase 5";
            component = "include/dreadnought/compositor/SwapchainLease.hpp, include/dreadnought/compositor/BackbufferCompositor.hpp, include/dreadnought/compositor/VBlankScheduler.hpp, include/dreadnought/compositor/ResizeLatch.hpp, include/dreadnought/compositor/OutputTimeline.hpp, include/dreadnought/compositor/MultiOutputClipper.hpp";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase005Compositor.cpp";
            testCategories = "unit, integration, system, performance, security, resilience";
            testTargets = "unit_compositor, integration_tearfree_multimonitor, system_vblank_notearing, performance_compositor_budget, security_swapchain_lease, resilience_hung_resize_matte";
        }
    }

    verification def VerifySwapchainBufferLocking {
        doc /* Verifies exclusive swapchain lease locking that rejects writes to active buffers. */
        @VerificationTrace {
            requirementId = "REQ-DS-005-01";
            parentRequirementId = "REQ-DS-005";
            subsystem = "Compositor";
            status = "verified";
            targetPhase = "Phase 5";
            component = "include/dreadnought/compositor/SwapchainLease.hpp";
            smtProof = "verification/smt/REQ-DS-005-01.py";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase005Compositor.cpp";
            testCategories = "unit, security, resilience, coverage";
            testTargets = "unit_compositor, security_swapchain_lease, resilience_hung_resize_matte, coverage_gcov";
        }
    }

    verification def VerifyOffscreenBackbufferStaging {
        doc /* Verifies off-screen blending and dirty-tile calibration before scanout presentation. */
        @VerificationTrace {
            requirementId = "REQ-DS-005-02";
            parentRequirementId = "REQ-DS-005";
            subsystem = "Compositor";
            status = "verified";
            targetPhase = "Phase 5";
            component = "include/dreadnought/compositor/BackbufferCompositor.hpp";
            bmcProof = "verification/bmc/BackbufferCompositorBmc.cpp";
            runtimeTest = "tests/host/TestPhase005Compositor.cpp";
            testCategories = "unit, integration, performance, security, resilience, fuzz, coverage";
            testTargets = "unit_compositor, integration_tearfree_multimonitor, performance_compositor_budget, security_swapchain_lease, resilience_hung_resize_matte, fuzz_sanitisers, coverage_gcov";
        }
    }

    verification def VerifyVBlankAtomicFlips {
        doc /* Verifies vertical-blanking flip scheduling with asynchronous tearing modes rejected. */
        @VerificationTrace {
            requirementId = "REQ-DS-005-03";
            parentRequirementId = "REQ-DS-005";
            subsystem = "Compositor";
            status = "verified";
            targetPhase = "Phase 5";
            component = "include/dreadnought/compositor/VBlankScheduler.hpp";
            smtProof = "verification/smt/REQ-DS-005-03.py";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase005Compositor.cpp";
            testCategories = "unit, system, performance, coverage";
            testTargets = "unit_compositor, system_vblank_notearing, performance_compositor_budget, coverage_gcov";
        }
    }

    verification def VerifySynchronisedResizeCoLatch {
        doc /* Verifies atomic co-latching of decorations and acknowledged client resize buffers. */
        @VerificationTrace {
            requirementId = "REQ-DS-005-04";
            parentRequirementId = "REQ-DS-005";
            subsystem = "Compositor";
            status = "verified";
            targetPhase = "Phase 5";
            component = "include/dreadnought/compositor/ResizeLatch.hpp";
            smtProof = "verification/smt/REQ-DS-005-04.py";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase005Compositor.cpp";
            testCategories = "unit, integration, system, resilience, coverage";
            testTargets = "unit_compositor, integration_tearfree_multimonitor, system_vblank_notearing, resilience_hung_resize_matte, coverage_gcov";
        }
    }

    verification def VerifyIndependentOutputClocks {
        doc /* Verifies independent backbuffer slots and vertical blanking clocks across outputs. */
        @VerificationTrace {
            requirementId = "REQ-DS-005-05";
            parentRequirementId = "REQ-DS-005";
            subsystem = "Compositor";
            status = "verified";
            targetPhase = "Phase 5";
            component = "include/dreadnought/compositor/OutputTimeline.hpp";
            smtProof = "verification/smt/REQ-DS-005-05.py";
            runtimeTest = "tests/host/TestPhase005Compositor.cpp";
            testCategories = "unit, integration, performance, coverage";
            testTargets = "unit_compositor, integration_tearfree_multimonitor, performance_compositor_budget, coverage_gcov";
        }
    }

    verification def VerifyMultiOutputSurfaceClipping {
        doc /* Verifies multi-output clipping into scale-aware calibrated dirty tiles. */
        @VerificationTrace {
            requirementId = "REQ-DS-005-06";
            parentRequirementId = "REQ-DS-005";
            subsystem = "Compositor";
            status = "verified";
            targetPhase = "Phase 5";
            component = "include/dreadnought/compositor/MultiOutputClipper.hpp";
            bmcProof = "verification/bmc/MultiOutputClipperBmc.cpp";
            runtimeTest = "tests/host/TestPhase005Compositor.cpp";
            testCategories = "unit, integration, system, fuzz, coverage";
            testTargets = "unit_compositor, integration_tearfree_multimonitor, system_vblank_notearing, fuzz_sanitisers, coverage_gcov";
        }
    }

    verification def VerifyWindowManagerProtocol {
        doc /* Parent trace covering exclusive WM session authority, transactions, configure negotiation, and monitor evacuation. */
        @VerificationTrace {
            requirementId = "REQ-DS-006";
            subsystem = "Wm";
            status = "verified";
            targetPhase = "Phase 6";
            component = "include/dreadnought/wm/WmSessionAuthority.hpp, include/dreadnought/wm/LayoutTransaction.hpp, include/dreadnought/wm/ConfigureNegotiator.hpp, include/dreadnought/wm/OutputLayoutGraph.hpp, include/dreadnought/wm/OutputEvacuation.hpp";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase006Wm.cpp";
            testCategories = "unit, integration, system, performance, security, resilience";
            testTargets = "unit_wm, integration_wm_compositor, system_multimonitor_wm, performance_wm_layout, security_wm_authority, resilience_wm_evacuation";
        }
    }

    verification def VerifyExclusiveWmSession {
        doc /* Verifies badge-authenticated single-session window manager attachment. */
        @VerificationTrace {
            requirementId = "REQ-DS-006-01";
            parentRequirementId = "REQ-DS-006";
            subsystem = "Wm";
            status = "verified";
            targetPhase = "Phase 6";
            component = "include/dreadnought/wm/WmSessionAuthority.hpp";
            smtProof = "verification/smt/REQ-DS-006-01.py";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase006Wm.cpp";
            testCategories = "unit, security, resilience, coverage";
            testTargets = "unit_wm, security_wm_authority, resilience_wm_evacuation, coverage_gcov";
        }
    }

    verification def VerifyMonotonicLayoutTransactions {
        doc /* Verifies asynchronous layout commits with strictly increasing transaction serials. */
        @VerificationTrace {
            requirementId = "REQ-DS-006-02";
            parentRequirementId = "REQ-DS-006";
            subsystem = "Wm";
            status = "verified";
            targetPhase = "Phase 6";
            component = "include/dreadnought/wm/LayoutTransaction.hpp";
            smtProof = "verification/smt/REQ-DS-006-02.py";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase006Wm.cpp";
            testCategories = "unit, integration, performance, coverage";
            testTargets = "unit_wm, integration_wm_compositor, performance_wm_layout, coverage_gcov";
        }
    }

    verification def VerifyConfigureAckNegotiation {
        doc /* Verifies configure-ack serial pairing before latching resized surface dimensions. */
        @VerificationTrace {
            requirementId = "REQ-DS-006-03";
            parentRequirementId = "REQ-DS-006";
            subsystem = "Wm";
            status = "verified";
            targetPhase = "Phase 6";
            component = "include/dreadnought/wm/ConfigureNegotiator.hpp";
            smtProof = "verification/smt/REQ-DS-006-03.py";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase006Wm.cpp";
            testCategories = "unit, integration, coverage";
            testTargets = "unit_wm, integration_wm_compositor, coverage_gcov";
        }
    }

    verification def VerifyContiguousOutputLayout {
        doc /* Verifies contiguous non-overlapping desktop monitor coordinate graphs. */
        @VerificationTrace {
            requirementId = "REQ-DS-006-04";
            parentRequirementId = "REQ-DS-006";
            subsystem = "Wm";
            status = "verified";
            targetPhase = "Phase 6";
            component = "include/dreadnought/wm/OutputLayoutGraph.hpp";
            smtProof = "verification/smt/REQ-DS-006-04.py";
            runtimeTest = "tests/host/TestPhase006Wm.cpp";
            testCategories = "unit, integration, resilience, fuzz, coverage";
            testTargets = "unit_wm, integration_wm_compositor, resilience_wm_evacuation, fuzz_sanitisers, coverage_gcov";
        }
    }

    verification def VerifyDisconnectedOutputEvacuation {
        doc /* Verifies evacuation of workspaces and surfaces from disconnected monitors. */
        @VerificationTrace {
            requirementId = "REQ-DS-006-05";
            parentRequirementId = "REQ-DS-006";
            subsystem = "Wm";
            status = "verified";
            targetPhase = "Phase 6";
            component = "include/dreadnought/wm/OutputEvacuation.hpp";
            smtProof = "verification/smt/REQ-DS-006-05.py";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase006Wm.cpp";
            testCategories = "unit, integration, resilience, system, coverage";
            testTargets = "unit_wm, integration_wm_compositor, resilience_wm_evacuation, system_multimonitor_wm, coverage_gcov";
        }
    }

    verification def VerifyWorkspaceAndDecorationPolicy {
        doc /* Parent trace covering hybrid workspaces, placement policy, and server-side decorations. */
        @VerificationTrace {
            requirementId = "REQ-DS-007";
            subsystem = "Wm";
            status = "verified";
            targetPhase = "Phase 6";
            component = "include/dreadnought/wm/HybridWorkspaceTree.hpp, include/dreadnought/wm/MonitorWorkspaceMap.hpp, include/dreadnought/wm/PlacementPolicy.hpp, include/dreadnought/wm/SsdRenderer.hpp, include/dreadnought/wm/SurfaceRolePolicy.hpp";
            bmcProof = "verification/bmc/HybridWorkspaceTreeBmc.cpp";
            runtimeTest = "tests/host/TestPhase006Wm.cpp";
            testCategories = "unit, integration, system, performance, security, resilience";
            testTargets = "unit_wm, integration_wm_compositor, system_multimonitor_wm, performance_wm_layout, security_wm_authority, resilience_wm_evacuation";
        }
    }

    verification def VerifyHybridTilingAndFloating {
        doc /* Verifies deterministic binary split tiling and ordered floating layers. */
        @VerificationTrace {
            requirementId = "REQ-DS-007-01";
            parentRequirementId = "REQ-DS-007";
            subsystem = "Wm";
            status = "verified";
            targetPhase = "Phase 6";
            component = "include/dreadnought/wm/HybridWorkspaceTree.hpp";
            bmcProof = "verification/bmc/HybridWorkspaceTreeBmc.cpp";
            runtimeTest = "tests/host/TestPhase006Wm.cpp";
            testCategories = "unit, integration, performance, fuzz, coverage";
            testTargets = "unit_wm, integration_wm_compositor, performance_wm_layout, fuzz_sanitisers, coverage_gcov";
        }
    }

    verification def VerifyIndependentMonitorWorkspaces {
        doc /* Verifies independent per-monitor active workspace switching. */
        @VerificationTrace {
            requirementId = "REQ-DS-007-02";
            parentRequirementId = "REQ-DS-007";
            subsystem = "Wm";
            status = "verified";
            targetPhase = "Phase 6";
            component = "include/dreadnought/wm/MonitorWorkspaceMap.hpp";
            smtProof = "verification/smt/REQ-DS-007-02.py";
            runtimeTest = "tests/host/TestPhase006Wm.cpp";
            testCategories = "unit, integration, system, coverage";
            testTargets = "unit_wm, integration_wm_compositor, system_multimonitor_wm, coverage_gcov";
        }
    }

    verification def VerifyDeterministicPlacementPolicy {
        doc /* Verifies denial of unprivileged client global warps and saved placement restoration. */
        @VerificationTrace {
            requirementId = "REQ-DS-007-03";
            parentRequirementId = "REQ-DS-007";
            subsystem = "Wm";
            status = "verified";
            targetPhase = "Phase 6";
            component = "include/dreadnought/wm/PlacementPolicy.hpp";
            smtProof = "verification/smt/REQ-DS-007-03.py";
            runtimeTest = "tests/host/TestPhase006Wm.cpp";
            testCategories = "unit, security, integration, coverage";
            testTargets = "unit_wm, security_wm_authority, integration_wm_compositor, coverage_gcov";
        }
    }

    verification def VerifyResponsiveServerDecorations {
        doc /* Verifies responsive server-side decoration rendering and hit-testing when clients freeze. */
        @VerificationTrace {
            requirementId = "REQ-DS-007-04";
            parentRequirementId = "REQ-DS-007";
            subsystem = "Wm";
            status = "verified";
            targetPhase = "Phase 6";
            component = "include/dreadnought/wm/SsdRenderer.hpp";
            smtProof = "verification/smt/REQ-DS-007-04.py";
            runtimeTest = "tests/host/TestPhase006Wm.cpp";
            testCategories = "unit, integration, resilience, system, fuzz, coverage";
            testTargets = "unit_wm, integration_wm_compositor, resilience_wm_evacuation, system_multimonitor_wm, fuzz_sanitisers, coverage_gcov";
        }
    }

    verification def VerifyDefaultSsdRoleNegotiation {
        doc /* Verifies default server-side decoration policy unless exempt roles negotiate cleanly. */
        @VerificationTrace {
            requirementId = "REQ-DS-007-05";
            parentRequirementId = "REQ-DS-007";
            subsystem = "Wm";
            status = "verified";
            targetPhase = "Phase 6";
            component = "include/dreadnought/wm/SurfaceRolePolicy.hpp";
            smtProof = "verification/smt/REQ-DS-007-05.py";
            runtimeTest = "tests/host/TestPhase006Wm.cpp";
            testCategories = "unit, integration, security, coverage";
            testTargets = "unit_wm, integration_wm_compositor, security_wm_authority, coverage_gcov";
        }
    }

    verification def VerifySupervisionAndContinuity {
        doc /* Parent trace covering supervised restarts, session survival, orphan cleanup, snapshots, and calibration retention. */
        @VerificationTrace {
            requirementId = "REQ-DS-008";
            subsystem = "Supervision";
            status = "verified";
            targetPhase = "Phase 7";
            component = "include/dreadnought/supervision/DisplaySupervisor.hpp, include/dreadnought/supervision/SessionSurvivalTable.hpp, include/dreadnought/supervision/OrphanTransactionCleaner.hpp, include/dreadnought/supervision/WmSnapshotHandshake.hpp, include/dreadnought/supervision/CalibrationRetentionGuard.hpp";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase007Supervision.cpp";
            testCategories = "unit, integration, system, security, resilience";
            testTargets = "unit_supervision, integration_wm_hotswap, system_wm_crash_survival, security_supervisor_auth, resilience_supervision_restarts";
        }
    }

    verification def VerifySupervisedBackoffRestarts {
        doc /* Verifies badge-authenticated service restarts using bounded exponential backoff. */
        @VerificationTrace {
            requirementId = "REQ-DS-008-01";
            parentRequirementId = "REQ-DS-008";
            subsystem = "Supervision";
            status = "verified";
            targetPhase = "Phase 7";
            component = "include/dreadnought/supervision/DisplaySupervisor.hpp";
            smtProof = "verification/smt/REQ-DS-008-01.py";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase007Supervision.cpp";
            testCategories = "unit, security, resilience, fuzz, coverage";
            testTargets = "unit_supervision, security_supervisor_auth, resilience_supervision_restarts, fuzz_sanitisers, coverage_gcov";
        }
    }

    verification def VerifyWmDisconnectSurfaceSurvival {
        doc /* Verifies preservation of client capabilities, buffers, and latched geometry across WM disconnects. */
        @VerificationTrace {
            requirementId = "REQ-DS-008-02";
            parentRequirementId = "REQ-DS-008";
            subsystem = "Supervision";
            status = "verified";
            targetPhase = "Phase 7";
            component = "include/dreadnought/supervision/SessionSurvivalTable.hpp";
            smtProof = "verification/smt/REQ-DS-008-02.py";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase007Supervision.cpp";
            testCategories = "unit, resilience, system, coverage";
            testTargets = "unit_supervision, resilience_supervision_restarts, system_wm_crash_survival, coverage_gcov";
        }
    }

    verification def VerifyOrphanProposalCancellation {
        doc /* Verifies cancellation of orphan resize proposals and safe focus re-anchoring after WM exits. */
        @VerificationTrace {
            requirementId = "REQ-DS-008-03";
            parentRequirementId = "REQ-DS-008";
            subsystem = "Supervision";
            status = "verified";
            targetPhase = "Phase 7";
            component = "include/dreadnought/supervision/OrphanTransactionCleaner.hpp";
            bmcProof = "verification/bmc/OrphanTransactionCleanerBmc.cpp";
            runtimeTest = "tests/host/TestPhase007Supervision.cpp";
            testCategories = "unit, integration, resilience, fuzz, coverage";
            testTargets = "unit_supervision, integration_wm_hotswap, resilience_supervision_restarts, fuzz_sanitisers, coverage_gcov";
        }
    }

    verification def VerifyReplacementWmSnapshot {
        doc /* Verifies atomic topology and surface snapshot transmission when replacement WM sessions authenticate. */
        @VerificationTrace {
            requirementId = "REQ-DS-008-04";
            parentRequirementId = "REQ-DS-008";
            subsystem = "Supervision";
            status = "verified";
            targetPhase = "Phase 7";
            component = "include/dreadnought/supervision/WmSnapshotHandshake.hpp";
            smtProof = "verification/smt/REQ-DS-008-04.py";
            tlaModel = "verification/tla/DisplayProtocol.tla";
            runtimeTest = "tests/host/TestPhase007Supervision.cpp";
            testCategories = "unit, integration, resilience, system, coverage";
            testTargets = "unit_supervision, integration_wm_hotswap, resilience_supervision_restarts, system_wm_crash_survival, coverage_gcov";
        }
    }

    verification def VerifyCalibrationTableRetention {
        doc /* Verifies retention of committed per-output calibration tables across calibrator restarts. */
        @VerificationTrace {
            requirementId = "REQ-DS-008-05";
            parentRequirementId = "REQ-DS-008";
            subsystem = "Supervision";
            status = "verified";
            targetPhase = "Phase 7";
            component = "include/dreadnought/supervision/CalibrationRetentionGuard.hpp";
            smtProof = "verification/smt/REQ-DS-008-05.py";
            runtimeTest = "tests/host/TestPhase007Supervision.cpp";
            testCategories = "unit, security, resilience, fuzz, coverage";
            testTargets = "unit_supervision, security_supervisor_auth, resilience_supervision_restarts, fuzz_sanitisers, coverage_gcov";
        }
    }

    verification def VerifyAccessibilityAndUsability {
        doc /* Parent trace covering keyboard navigation, accessible themes, semantic trees, and operator diagnostics. */
        @VerificationTrace {
            requirementId = "REQ-DS-009";
            subsystem = "A11y";
            status = "verified";
            targetPhase = "Phase 8";
            component = "include/dreadnought/a11y/KeyboardNavigator.hpp, include/dreadnought/a11y/AccessibleTheme.hpp, include/dreadnought/a11y/SemanticSurfaceTree.hpp, include/dreadnought/a11y/OperatorDiagnostics.hpp";
            bmcProof = "verification/bmc/KeyboardNavigatorBmc.cpp";
            runtimeTest = "tests/host/TestPhase008Release.cpp";
            testCategories = "unit, smoke, integration, system, security, usability, accessibility";
            testTargets = "unit_release, smoke_dreadnoughtctl, integration_a11y_conformance, system_keyboard_only_workflow, security_semantic_tree, usability_dreadnoughtctl_cli, usability_operator_diagnostics, accessibility_monochrome_cli, accessibility_keyboard_theme_semantic";
        }
    }

    verification def VerifyKeyboardOnlyNavigation {
        doc /* Verifies pointer-free focus traversal, workspace switching, movement, and resizing. */
        @VerificationTrace {
            requirementId = "REQ-DS-009-01";
            parentRequirementId = "REQ-DS-009";
            subsystem = "A11y";
            status = "verified";
            targetPhase = "Phase 8";
            component = "include/dreadnought/a11y/KeyboardNavigator.hpp";
            smtProof = "verification/smt/REQ-DS-009-01.py";
            bmcProof = "verification/bmc/KeyboardNavigatorBmc.cpp";
            runtimeTest = "tests/host/TestPhase008Release.cpp";
            testCategories = "accessibility, usability, unit, system, fuzz, coverage";
            testTargets = "accessibility_keyboard_theme_semantic, usability_operator_diagnostics, unit_release, system_keyboard_only_workflow, fuzz_sanitisers, coverage_gcov";
        }
    }

    verification def VerifyHighContrastZeroAnimationTheme {
        doc /* Verifies high-contrast server-side borders and instant zero-motion transitions. */
        @VerificationTrace {
            requirementId = "REQ-DS-009-02";
            parentRequirementId = "REQ-DS-009";
            subsystem = "A11y";
            status = "verified";
            targetPhase = "Phase 8";
            component = "include/dreadnought/a11y/AccessibleTheme.hpp";
            smtProof = "verification/smt/REQ-DS-009-02.py";
            runtimeTest = "tests/host/TestPhase008Release.cpp";
            testCategories = "accessibility, unit, integration, fuzz, coverage";
            testTargets = "accessibility_keyboard_theme_semantic, unit_release, integration_a11y_conformance, fuzz_sanitisers, coverage_gcov";
        }
    }

    verification def VerifySemanticAccessibilityTree {
        doc /* Verifies authorised semantic metadata export without exposing pixel buffers. */
        @VerificationTrace {
            requirementId = "REQ-DS-009-03";
            parentRequirementId = "REQ-DS-009";
            subsystem = "A11y";
            status = "verified";
            targetPhase = "Phase 8";
            component = "include/dreadnought/a11y/SemanticSurfaceTree.hpp";
            smtProof = "verification/smt/REQ-DS-009-03.py";
            runtimeTest = "tests/host/TestPhase008Release.cpp";
            testCategories = "accessibility, security, unit, fuzz, coverage";
            testTargets = "accessibility_keyboard_theme_semantic, security_semantic_tree, unit_release, fuzz_sanitisers, coverage_gcov";
        }
    }

    verification def VerifyMonochromeOperatorDiagnostics {
        doc /* Verifies plain-text British English operator diagnostics respecting monochrome flags and exit codes. */
        @VerificationTrace {
            requirementId = "REQ-DS-009-04";
            parentRequirementId = "REQ-DS-009";
            subsystem = "A11y";
            status = "verified";
            targetPhase = "Phase 8";
            component = "include/dreadnought/a11y/OperatorDiagnostics.hpp";
            smtProof = "verification/smt/REQ-DS-009-04.py";
            runtimeTest = "tests/host/TestPhase008Release.cpp";
            testCategories = "usability, accessibility, smoke, unit, coverage";
            testTargets = "usability_dreadnoughtctl_cli, usability_operator_diagnostics, accessibility_monochrome_cli, accessibility_keyboard_theme_semantic, smoke_dreadnoughtctl, unit_release, coverage_gcov";
        }
    }
}
