package DreadnoughtArchitecture {
    doc /* Complete eleven-module acyclic architecture DAG for the Dreadnought display protocol stack. */
    private import ScalarValues::*;

    part def ModuleDagSpec {
        doc /* Allowed direct dependency edges for all eleven Dreadnought modules. */
        attribute protoDeps : String = "";
        attribute colourDeps : String = "proto";
        attribute isolationDeps : String = "proto";
        attribute calibratorDeps : String = "proto, colour, isolation";
        attribute transportDeps : String = "proto, isolation";
        attribute driverDeps : String = "proto, transport";
        attribute compositorDeps : String = "proto, colour, isolation, calibrator, transport, driver";
        attribute wmDeps : String = "proto, colour, isolation, transport, driver, compositor";
        attribute supervisionDeps : String = "proto, colour, isolation, calibrator, transport, driver, compositor, wm";
        attribute a11yDeps : String = "proto, isolation, wm";
        attribute conformanceDeps : String = "proto, colour, isolation, calibrator, transport, driver, compositor, wm, supervision, a11y";
    }

    part def ProtoModule {
        doc /* Single IDL schema anchor, generated protocol bindings, and wire geometry validators. */
    }

    part def ColourModule {
        doc /* Colour space descriptors, legacy sRGB fallback, linear-light blending, and dirty-tile calibration pipeline. */
    }

    part def IsolationModule {
        doc /* Capability descriptors, surface confidentiality, exclusive input focus, and shortcut broker. */
    }

    part def CalibratorModule {
        doc /* Badge-authenticated calibration authority, identity-boot table store, and per-output calibration bindings. */
    }

    part def TransportModule {
        doc /* Batched frame commits, shared-memory views, control endpoint, multi-region buffers, arenas, quotas, and tile damage. */
    }

    part def DriverModule {
        doc /* Abstract scanout contract, Ring-3 linear framebuffer driver, and output registry. */
    }

    part def CompositorModule {
        doc /* Swapchain buffer leases, off-screen dirty-tile compositor, VBlank scheduler, resize latch, output clocks, and multi-output clipper. */
    }

    part def WmModule {
        doc /* Exclusive WM session authority, monotonic layout transactions, configure negotiation, output graph, workspaces, placement, and SSD chrome. */
    }

    part def SupervisionModule {
        doc /* Badge-authenticated service supervision, bounded backoff restarts, client session survival, orphan cleanup, WM snapshot handshakes, and calibration retention. */
    }

    part def A11yModule {
        doc /* Pointer-free keyboard navigation, high-contrast zero-motion SSD themes, authorised semantic surface trees, and monochrome operator diagnostics. */
    }

    part def ConformanceModule {
        doc /* Portable protocol, colour, isolation, transport, compositor, WM, supervision, and accessibility conformance suite runner. */
    }

    part def DreadnoughtPhase001System {
        doc /* Top-level composition wiring the architecture DAG and all eleven Dreadnought modules. */
        part dag : ModuleDagSpec;
        part proto : ProtoModule;
        part colour : ColourModule;
        part isolation : IsolationModule;
        part calibrator : CalibratorModule;
        part transport : TransportModule;
        part driver : DriverModule;
        part compositor : CompositorModule;
        part wm : WmModule;
        part supervision : SupervisionModule;
        part a11y : A11yModule;
        part conformance : ConformanceModule;
    }

    part dreadnoughtPhase001 : DreadnoughtPhase001System;
}
