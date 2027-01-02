// @esbmc-extra-flags: --unwind 40 --overflow-check --unsigned-overflow-check
#include "dreadnought/proto/Bindings.hpp"

#include <assert.h>
#include <stdint.h>

extern "C" uint32_t __VERIFIER_nondet_uint(void);
extern "C" unsigned long long __VERIFIER_nondet_ulonglong(void);

using dreadnought::proto::decodeHeader;
using dreadnought::proto::DisplayMessageHeader;
using dreadnought::proto::DisplayOp;
using dreadnought::proto::EncodedHeader;
using dreadnought::proto::encodeHeader;
using dreadnought::proto::isKnownDisplayOp;
using dreadnought::proto::kDisplayMaxInlineBytes;
using dreadnought::proto::kDisplayProtocolVersion;
using dreadnought::proto::kDisplayWireMagic;

int main()
{
    static_assert(sizeof(DisplayMessageHeader) == 32U);

    DisplayMessageHeader input { };
    input.magic        = __VERIFIER_nondet_uint();
    input.version      = __VERIFIER_nondet_uint();
    input.flags        = __VERIFIER_nondet_uint();
    input.payloadBytes = __VERIFIER_nondet_uint();
    input.opcode       = __VERIFIER_nondet_ulonglong();
    input.objectId     = __VERIFIER_nondet_ulonglong();

    EncodedHeader wire { };
    const bool encoded = encodeHeader(input, wire);
    if (encoded) {
        assert(input.magic == kDisplayWireMagic);
        assert(input.version == kDisplayProtocolVersion);
        assert(input.payloadBytes <= kDisplayMaxInlineBytes);
        assert(isKnownDisplayOp(input.opcode));

        DisplayMessageHeader roundTrip { };
        assert(decodeHeader(wire, roundTrip));
        assert(roundTrip.magic == input.magic);
        assert(roundTrip.version == input.version);
        assert(roundTrip.flags == input.flags);
        assert(roundTrip.payloadBytes == input.payloadBytes);
        assert(roundTrip.opcode == input.opcode);
        assert(roundTrip.objectId == input.objectId);
    }

    assert(isKnownDisplayOp(static_cast<uint64_t>(DisplayOp::CreateSurface)));
    assert(!isKnownDisplayOp(0x5FFULL));

#ifdef DREADNOUGHT_BMC_VACUITY_PROBE
    __ESBMC_assert(0, "VANGUARD_VACUITY_PROBE");
#endif
    return 0;
}
