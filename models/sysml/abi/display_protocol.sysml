package DreadnoughtAbiProtocol {
    doc /* Normative ABI opcodes and wire sizes for the Dreadnought display control protocol. */
    private import ScalarValues::*;

    part def DisplayOps {
        doc /* Exact 1-to-1 mirror of dreadnought::proto::DisplayOp starting at 0x601. */
        attribute CreateSurface : Integer = 1537; // 0x601
        attribute DestroySurface : Integer = 1538; // 0x602
        attribute AssignColourSpace : Integer = 1539; // 0x603
        attribute SubmitFrameBatch : Integer = 1540; // 0x604
        attribute AcquireSwapchainBuffer : Integer = 1541; // 0x605
        attribute ReleaseSwapchainBuffer : Integer = 1542; // 0x606
        attribute RegisterShortcut : Integer = 1543; // 0x607
        attribute LoadCalibrationTable : Integer = 1544; // 0x608
        attribute AttachWindowManager : Integer = 1545; // 0x609
        attribute CommitLayoutTransaction : Integer = 1546; // 0x60a
        attribute ConfigureSurface : Integer = 1547; // 0x60b
        attribute AckConfigure : Integer = 1548; // 0x60c
        attribute QueryOutputs : Integer = 1549; // 0x60d
        attribute QuerySemanticTree : Integer = 1550; // 0x60e
        attribute AdoptWmSnapshot : Integer = 1551; // 0x60f
        attribute Shutdown : Integer = 1791; // 0x6ff
    }

    part def DisplayWireSizes {
        doc /* Fixed wire protocol constants and struct byte sizes for generated bindings. */
        attribute kDisplayProtocolVersion : Integer = 1;
        attribute kDisplayMessageHeaderBytes : Integer = 32;
        attribute kDisplayMaxInlineBytes : Integer = 256;
    }

    part def OutputGeometryWireSizes {
        doc /* Fixed wire byte sizes for output geometry descriptors. */
        attribute kOutputModeWireBytes : Integer = 24;
    }

    part def DisplayAbiBundle {
        doc /* Wired ABI container uniting DisplayOps opcodes and wire layout constants. */
        part ops : DisplayOps;
        part sizes : DisplayWireSizes;
        part geometrySizes : OutputGeometryWireSizes;
    }

    part displayAbi : DisplayAbiBundle;
}
