package DreadnoughtPlatformAssumptions {
    doc /* Platform shared-memory kernel bounds assumed by the Dreadnought transport module. */
    private import ScalarValues::*;

    part def SharedMemoryKernelAssumptions {
        doc /* Untouched VictoriOS shared-region pool limits and Dreadnought multi-region sizing constants. */
        attribute maxRegionPages : Integer = 1024;
        attribute maxRegionBytes : Integer = 4194304;
        attribute maxSystemRegions : Integer = 64;
        attribute maxDisplayRegions : Integer = 48;
        attribute reservedSystemRegions : Integer = 16;
        attribute defaultClientQuota : Integer = 8;
        attribute maxSegmentsPerFrame : Integer = 16;
        attribute maxMultiRegionFrameBytes : Integer = 67108864;
        attribute damageTilePx : Integer = 64;
        attribute maxDamageRects : Integer = 32;
        attribute maxDimensionPx : Integer = 16384;
        attribute maxSignedCoordinateEdge : Integer = 2147483647;
    }

    part platformAssumptions : SharedMemoryKernelAssumptions;
}
