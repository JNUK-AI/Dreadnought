#include "dreadnought/proto/Bindings.hpp"
#include "dreadnought/proto/OutputGeometryWire.hpp"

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
            (void)dreadnought::proto::encodeHeader(decoded, roundTrip);
        }
    }
    if (size >= dreadnought::proto::kOutputModeWireBytes) {
        dreadnought::proto::OutputModeWire mode { };
        std::memcpy(&mode, data, dreadnought::proto::kOutputModeWireBytes);
        (void)dreadnought::proto::validateOutputMode(mode);
    }
    return 0;
}
