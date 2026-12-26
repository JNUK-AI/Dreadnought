package DreadnoughtRequirements {
    doc /* Complete normative requirements for all eight phases of the Dreadnought display protocol standard. */
    private import VanguardNormative::*;

    requirement def <'REQ-DS-001'> ColourManagement {
        doc /* The standard shall support professional colour management workflows. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 1: Colour Management";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-001-01'> SurfaceColourSpace :> ColourManagement {
        doc /* The protocol shall assign exactly one colour space to each surface. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 1: Surface Colour Space";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-001-02'> CalibrationOrdering :> ColourManagement {
        doc /* The compositor shall apply display calibration to each dirty composited tile before scanout. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 1: Calibration Ordering";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-001-03'> CalibratorPrivilege :> ColourManagement {
        doc /* The protocol shall restrict calibration table loading to one authenticated service. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 1: Calibrator Privilege";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-001-04'> LegacySrgbFallback :> ColourManagement {
        doc /* The protocol shall assign the default sRGB colour space to untagged client surfaces. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 1: Legacy sRGB Fallback";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-001-05'> LinearLightBlending :> ColourManagement {
        doc /* The colour pipeline shall convert 8-bit and 10-bit surface pixels into linear light before blending. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 1: Linear-Light Blending";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-001-06'> BootIdentityAndLiveOverride :> ColourManagement {
        doc /* The calibration table store shall load a default identity table at startup and accept live in-session replacements. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 1: Boot Identity and Live Override";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-001-07'> PerOutputCalibrationBinding :> ColourManagement {
        doc /* The calibration table store shall bind independent calibration tables to each connected display output. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 1: Per-Output Calibration";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-002'> ClientIsolation {
        doc /* The standard shall isolate client sessions from each other. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 2: Client Isolation";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-002-01'> CapabilityDescriptors :> ClientIsolation {
        doc /* The protocol shall reference each object by an unforgeable capability descriptor. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 2: Capability Descriptors";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-002-02'> SurfaceConfidentiality :> ClientIsolation {
        doc /* The protocol shall deny one client access to surfaces of another client. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 2: Surface Confidentiality";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-002-03'> InputFocusExclusive :> ClientIsolation {
        doc /* The protocol shall deliver raw input events to one focused surface at a time. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 2: Input Focus";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-002-04'> GlobalShortcutService :> ClientIsolation {
        doc /* The protocol shall deliver consented global shortcuts through one privileged shortcut service. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 2: Global Shortcut Service";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-002-05'> ShortcutPrivacy :> ClientIsolation {
        doc /* The protocol shall deliver shortcut activations without exposing other input events. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 2: Shortcut Privacy";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-002-06'> ShortcutArbitration :> ClientIsolation {
        doc /* The protocol shall arbitrate duplicate shortcut bindings at the shortcut service. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 2: Shortcut Arbitration";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-002-07'> FocusLossStateReset :> ClientIsolation {
        doc /* The input router shall clear pressed key state on the outgoing surface before transferring focus. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 2: Focus Loss Reset";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-003'> TransportBounds {
        doc /* The standard shall bound inter-process communication messages per frame. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 3: Transport Bounds";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-003-01'> FrameBatching :> TransportBounds {
        doc /* The protocol shall batch drawing commands once per frame. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 3: Frame Batching";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-003-02'> SharedMemoryBuffers :> TransportBounds {
        doc /* The protocol shall transfer pixel buffers through shared memory. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 3: Shared Memory Buffers";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-003-03'> CapabilityControlChannel :> TransportBounds {
        doc /* The protocol shall carry control messages over one capability-checked inter-process communication endpoint. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 3: Capability Control Channel";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-003-04'> MultiRegionFrameBuffers :> TransportBounds {
        doc /* The buffer allocator shall compose surface frames from at most 16 shared-memory segments of at most 4194304 B each. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 3: Multi-Region Buffers";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-003-05'> SubRegionSliceArenas :> TransportBounds {
        doc /* The buffer arena shall pack multiple small surface slices within one shared-memory region using aligned byte offsets. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 3: Sub-Region Arenas";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-003-06'> DisplayRegionQuotas :> TransportBounds {
        doc /* The display server shall enforce a 48-region total display cap and a configurable per-client shared-region quota. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 3: Region Quotas";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-003-07'> TileAlignedDamageCoalescing :> TransportBounds {
        doc /* The frame batcher shall coalesce surface updates into at most 32 tile-aligned 64x64 pixel damage rectangles per submission. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 3: Tile Damage Coalescing";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-004'> VerifiableArchitecture {
        doc /* The standard shall keep the trusted computing base minimal. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 4: Verifiable Architecture";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-004-01'> UserspaceDrivers :> VerifiableArchitecture {
        doc /* The system shall run display drivers outside the kernel. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 4: Userspace Drivers";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-004-02'> SingleInterfaceDefinition :> VerifiableArchitecture {
        doc /* The project shall define the wire format in one interface definition file. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 4: Single Interface Definition";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-004-03'> GeneratedBindings :> VerifiableArchitecture {
        doc /* The build shall generate protocol bindings from the interface definition. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 4: Generated Bindings";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-004-04'> ConformanceSuite :> VerifiableArchitecture {
        doc /* The project shall provide a conformance test suite for independent implementations. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 4: Conformance Suite";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-004-05'> WireScaleAndCoordinateBounds :> VerifiableArchitecture {
        doc /* The wire schema shall encode 32-bit pixel coordinates and per-output milli-scale density factors in fixed-size messages. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 4: Wire Geometry Bounds";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-004-06'> ScanoutBackendAbstraction :> VerifiableArchitecture {
        doc /* The scanout driver interface shall isolate hardware register access behind an abstract mode-setting and presentation contract. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 4: Scanout Driver Boundary";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-004-07'> MultiOutputRegistryAndHotplug :> VerifiableArchitecture {
        doc /* The output registry shall track connected display outputs and emit topology events on monitor connection or removal. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 4: Multi-Output Registry";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-005'> TearFreePresentation {
        doc /* The display server shall present every output frame atomically without visual tearing. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 5: Tear-Free Presentation";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-005-01'> SwapchainBufferLocking :> TearFreePresentation {
        doc /* The swapchain manager shall reject client submissions referencing any buffer locked for composition or scanout. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 5: Swapchain Buffer Leases";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-005-02'> OffscreenBackbufferStaging :> TearFreePresentation {
        doc /* The compositor shall blend and calibrate dirty tiles inside an off-screen backbuffer before scanout presentation. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 5: Off-Screen Backbuffer Staging";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-005-03'> VBlankAtomicFlips :> TearFreePresentation {
        doc /* The presentation scheduler shall commit completed backbuffers only at vertical blanking boundaries without asynchronous tearing flips. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 5: VBlank Atomic Flips";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-005-04'> SynchronisedResizeCoLatch :> TearFreePresentation {
        doc /* The compositor shall latch updated window decorations and acknowledged client resize buffers onto one shared frame. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 5: Synchronised Resize Co-Latch";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-005-05'> IndependentOutputClocks :> TearFreePresentation {
        doc /* The display server shall schedule independent backbuffers and vertical blanking clocks for each connected display output. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 5: Per-Output VBlank Clocks";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-005-06'> MultiOutputSurfaceClipping :> TearFreePresentation {
        doc /* The compositor shall clip surfaces spanning multiple outputs into per-output dirty tiles using target output scale and calibration. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 5: Multi-Output Tile Clipping";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-006'> WindowManagerProtocol {
        doc /* The display server shall delegate window layout policy to one separate authenticated window manager process. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 6: Window Manager Protocol";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-006-01'> ExclusiveWmSession :> WindowManagerProtocol {
        doc /* The display server shall grant window management control to at most one badge-authenticated window manager session. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 6: Exclusive WM Session";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-006-02'> MonotonicLayoutTransactions :> WindowManagerProtocol {
        doc /* The window manager shall commit layout and focus updates asynchronously using monotonically increasing transaction serials. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 6: Layout Transactions";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-006-03'> ConfigureAckNegotiation :> WindowManagerProtocol {
        doc /* The protocol shall pair each surface resize proposal with a client acknowledgement serial before latching dimensions. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 6: Configure-Ack Negotiation";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-006-04'> ContiguousOutputLayout :> WindowManagerProtocol {
        doc /* The output layout manager shall arrange active monitors into a contiguous non-overlapping desktop coordinate graph. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 6: Output Coordinate Graph";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-006-05'> DisconnectedOutputEvacuation :> WindowManagerProtocol {
        doc /* The window manager shall migrate workspaces and surfaces from a disconnected monitor onto an active surviving output. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 6: Output Evacuation";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-007'> WorkspaceAndDecorationPolicy {
        doc /* The window manager shall organise client surfaces across hybrid workspaces with server-side window decorations. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 7: Workspace and Decoration Policy";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-007-01'> HybridTilingAndFloating :> WorkspaceAndDecorationPolicy {
        doc /* The workspace layout engine shall partition tiled surfaces deterministically while maintaining an ordered floating surface layer. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 7: Hybrid Workspaces";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-007-02'> IndependentMonitorWorkspaces :> WorkspaceAndDecorationPolicy {
        doc /* The workspace router shall switch active workspaces independently on each connected monitor without disturbing other outputs. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 7: Per-Monitor Workspaces";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-007-03'> DeterministicPlacementPolicy :> WorkspaceAndDecorationPolicy {
        doc /* The placement policy shall reject unprivileged client global coordinate requests while restoring saved workspace placements deterministically. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 7: Placement Policy";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-007-04'> ResponsiveServerDecorations :> WorkspaceAndDecorationPolicy {
        doc /* The decoration renderer shall draw server-side borders and titlebar controls that remain responsive when clients freeze. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 7: Responsive SSD Chrome";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-007-05'> DefaultSsdRoleNegotiation :> WorkspaceAndDecorationPolicy {
        doc /* The window manager shall apply server-side decorations by default unless a surface negotiates a borderless or fullscreen role. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 7: Surface Role Policy";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-008'> SupervisionAndContinuity {
        doc /* The display stack shall isolate service restarts so client windows survive window manager replacements. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 8: Supervision and Continuity";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-008-01'> SupervisedBackoffRestarts :> SupervisionAndContinuity {
        doc /* The service supervisor adapter shall restart display, window manager, and calibrator processes using badge authentication and bounded exponential backoff. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 8: Supervised Backoff Restarts";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-008-02'> WmDisconnectSurfaceSurvival :> SupervisionAndContinuity {
        doc /* The display server shall preserve active client capability descriptors, shared buffers, and last-latched geometry when the window manager disconnects. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 8: Client Session Survival";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-008-03'> OrphanProposalCancellation :> SupervisionAndContinuity {
        doc /* The display server shall cancel unacknowledged resize proposals from a disconnected window manager while keeping focus on a valid surface. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 8: Orphan Proposal Cleanup";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-008-04'> ReplacementWmSnapshot :> SupervisionAndContinuity {
        doc /* The display server shall transmit an atomic topology and surface state snapshot when a replacement window manager authenticates. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 8: Replacement WM Snapshot";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-008-05'> CalibrationTableRetention :> SupervisionAndContinuity {
        doc /* The display server shall retain the last committed per-output calibration tables across calibration service disconnects or restarts. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 8: Calibration Table Retention";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-009'> AccessibilityAndUsability {
        doc /* The display stack shall provide accessible keyboard operation, semantic inspection, and deterministic operator diagnostics. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 9: Accessibility and Operator Usability";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-009-01'> KeyboardOnlyNavigation :> AccessibilityAndUsability {
        doc /* The window manager shall execute focus traversal, workspace switching, surface movement, and resizing through keyboard commands without pointer input. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 9: Keyboard-Only Navigation";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-009-02'> HighContrastZeroAnimationTheme :> AccessibilityAndUsability {
        doc /* The decoration theme engine shall support high-contrast server-side borders and instant zero-animation layout transitions. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 9: High-Contrast Zero-Animation Theme";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-009-03'> SemanticAccessibilityTree :> AccessibilityAndUsability {
        doc /* The accessibility broker shall expose surface roles, titles, and logical bounds to authorised readers without exposing pixel buffers. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 9: Semantic Surface Tree";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }

    requirement def <'REQ-DS-009-04'> MonochromeOperatorDiagnostics :> AccessibilityAndUsability {
        doc /* The operator control utility shall emit plain-text British English diagnostics respecting monochrome environment flags and deterministic exit codes. */
        @NormativeRef {
            'standard' = "Display Standard";
            volume = "1";
            clause = "Clause 9: Operator Diagnostics";
            normType = "shall";
            uri = "docs/display-standard.md";
        }
    }
}
