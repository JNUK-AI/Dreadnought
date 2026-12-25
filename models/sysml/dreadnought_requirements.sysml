package DreadnoughtRequirements {
    doc /* Normative Phase 001 and Phase 002 requirements for the Dreadnought display protocol standard. */
    private import VanguardNormative::*;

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
}
