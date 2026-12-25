// @esbmc-extra-flags: --unwind 4
#include "dreadnought/colour/PixelEncoding.hpp"

#include <assert.h>
#include <stdint.h>

extern "C" uint32_t __VERIFIER_nondet_uint(void);

using dreadnought::colour::blendLinearOver;
using dreadnought::colour::decodeToLinear;
using dreadnought::colour::encodeFromLinear;
using dreadnought::colour::kLinearChannelMax;
using dreadnought::colour::LinearRgba;
using dreadnought::colour::PixelEncodingKind;
using dreadnought::colour::srgb16ToLinear16;

int main()
{
    const uint32_t raw8  = __VERIFIER_nondet_uint();
    const uint32_t raw10 = __VERIFIER_nondet_uint();

    LinearRgba lin8 { };
    LinearRgba lin10 { };
    LinearRgba bad { };
    assert(!decodeToLinear(raw8, PixelEncodingKind::Invalid, bad));
    assert(decodeToLinear(raw8, PixelEncodingKind::A8R8G8B8, lin8));
    assert(decodeToLinear(raw10, PixelEncodingKind::A2R10G10B10, lin10));

    assert(lin8.r <= kLinearChannelMax);
    assert(lin8.g <= kLinearChannelMax);
    assert(lin8.b <= kLinearChannelMax);
    assert(lin8.a <= kLinearChannelMax);
    assert(lin10.r <= kLinearChannelMax);
    assert(lin10.g <= kLinearChannelMax);
    assert(lin10.b <= kLinearChannelMax);
    assert(lin10.a <= kLinearChannelMax);

    const LinearRgba blended = blendLinearOver(lin8, lin10);
    assert(blended.r <= kLinearChannelMax);
    assert(blended.g <= kLinearChannelMax);
    assert(blended.b <= kLinearChannelMax);
    assert(blended.a <= kLinearChannelMax);

    uint32_t outPacked = 0U;
    assert(!encodeFromLinear(blended, PixelEncodingKind::Invalid, outPacked));
    assert(encodeFromLinear(blended, PixelEncodingKind::A8R8G8B8, outPacked));
    assert(encodeFromLinear(blended, PixelEncodingKind::A2R10G10B10, outPacked));

    LinearRgba white { };
    uint32_t whiteOut = 0U;
    assert(decodeToLinear(0xFFFFFFFFU, PixelEncodingKind::A8R8G8B8, white));
    assert(encodeFromLinear(white, PixelEncodingKind::A8R8G8B8, whiteOut));
    assert(whiteOut == 0xFFFFFFFFU);
    assert(decodeToLinear(0xFFFFFFFFU, PixelEncodingKind::A2R10G10B10, white));
    assert(encodeFromLinear(white, PixelEncodingKind::A2R10G10B10, whiteOut));
    assert(whiteOut == 0xFFFFFFFFU);

    LinearRgba black { };
    uint32_t blackOut = 1U;
    assert(decodeToLinear(0x00000000U, PixelEncodingKind::A8R8G8B8, black));
    assert(encodeFromLinear(black, PixelEncodingKind::A8R8G8B8, blackOut));
    assert(blackOut == 0x00000000U);

    assert(srgb16ToLinear16(32768U) < 32768U);

#ifdef DREADNOUGHT_BMC_VACUITY_PROBE
    __ESBMC_assert(0, "VANGUARD_VACUITY_PROBE");
#endif
    return 0;
}
