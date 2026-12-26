#include "dreadnought/proto/Bindings.hpp"
#include "dreadnought/proto/OutputGeometryWire.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>

/// @brief Bounded libFuzzer entry point exercising wire header and output mode decoders.
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size >= dreadnought::proto::kDisplayMessageHeaderBytes) {
        dreadnought::proto::EncodedHeader raw { };
        std::memcpy(raw.data(), data, dreadnought::proto::kDisplayMessageHeaderBytes);
        dreadnought::proto::DisplayMessageHeader decoded { };
        if (dreadnought::proto::decodeHeader(raw, decoded)) {
            dreadnought::proto::EncodedHeader roundTrip { };
            assert(dreadnought::proto::encodeHeader(decoded, roundTrip));
            dreadnought::proto::DisplayMessageHeader decodedAgain { };
            assert(dreadnought::proto::decodeHeader(roundTrip, decodedAgain));
            assert(decodedAgain.magic == decoded.magic);
            assert(decodedAgain.version == decoded.version);
            assert(decodedAgain.flags == decoded.flags);
            assert(decodedAgain.opcode == decoded.opcode);
            assert(decodedAgain.payloadBytes == decoded.payloadBytes);
            assert(decodedAgain.objectId == decoded.objectId);
            assert(decodedAgain.payloadBytes <= dreadnought::proto::kDisplayMaxInlineBytes);
        }
    }
    if (size >= dreadnought::proto::kOutputModeWireBytes) {
        dreadnought::proto::OutputModeWire mode { };
        std::memcpy(&mode, data, dreadnought::proto::kOutputModeWireBytes);
        if (dreadnought::proto::validateOutputMode(mode)) {
            assert(mode.widthPx >= dreadnought::proto::kMinDimensionPx);
            assert(mode.widthPx <= dreadnought::proto::kMaxDimensionPx);
            assert(mode.heightPx >= dreadnought::proto::kMinDimensionPx);
            assert(mode.heightPx <= dreadnought::proto::kMaxDimensionPx);
            assert(mode.strideBytes >= (static_cast<uint64_t>(mode.widthPx) * 4ULL));
            const uint64_t totalBytes = static_cast<uint64_t>(mode.strideBytes) * static_cast<uint64_t>(mode.heightPx);
            assert(totalBytes <= dreadnought::proto::kMaxOutputFrameBytes);
        }
    }
    return 0;
}
