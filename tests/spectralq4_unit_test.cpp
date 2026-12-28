#include "SpectralQ4Dsp.h"

#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

using namespace SpectralSuite::SpectralQ4;

int main()
{
    SpectralQ4Dsp eq;
    eq.prepare(48000.0);

    // 1. Default band configuration & curve evaluation
    BandParams b1;
    b1.enabled = true;
    b1.shape = FilterShape::Bell;
    b1.freqHz = 1000.0;
    b1.gainDb = 6.0;
    b1.q = 1.4;
    eq.setBand(1, b1, true);

    const double mag1k = eq.evaluateMagnitudeDb(1000.0);
    assert(mag1k > 4.5 && mag1k < 7.5);

    // 2. Undo / Redo
    assert(eq.undo());
    const double magUndo = eq.evaluateMagnitudeDb(1000.0);
    assert(std::abs(magUndo) < 1.0);
    assert(eq.redo());
    assert(eq.evaluateMagnitudeDb(1000.0) > 4.5);

    // 3. A/B slot toggle
    assert(eq.isSlotA());
    eq.copyActiveToOtherSlot();
    eq.toggleAB();
    assert(!eq.isSlotA());
    b1.gainDb = -6.0;
    eq.setBand(1, b1, false);
    assert(eq.evaluateMagnitudeDb(1000.0) < -4.0);
    eq.toggleAB();
    assert(eq.isSlotA());
    assert(eq.evaluateMagnitudeDb(1000.0) > 4.0);

    // 4. Audio processing (64-bit internal, M/S, Dynamic, Spectral, Character)
    BandParams bDyn;
    bDyn.enabled = true;
    bDyn.shape = FilterShape::Bell;
    bDyn.placement = StereoPlacement::Mid;
    bDyn.freqHz = 2500.0;
    bDyn.gainDb = 0.0;
    bDyn.q = 1.0;
    bDyn.dynamicEnabled = true;
    bDyn.dynamicRangeDb = -8.0;
    bDyn.dynamicThresholdDb = -20.0;
    bDyn.spectralEnabled = true;
    bDyn.spectralDensity = 0.7;
    eq.setBand(2, bDyn, false);

    auto g = eq.getGlobals();
    g.character = CharacterMode::Warm;
    eq.setGlobals(g, false);

    constexpr int kBlock = 1024;
    std::vector<float> left(kBlock), right(kBlock);
    for (int i = 0; i < kBlock; ++i)
    {
        const float s = static_cast<float>(0.45 * std::sin(2.0 * kPi * 1000.0 * i / 48000.0));
        left[static_cast<size_t>(i)] = s;
        right[static_cast<size_t>(i)] = s;
    }
    eq.processBlock(left.data(), right.data(), kBlock);
    const auto meters = eq.getMeters();
    assert(std::isfinite(meters.outputPeakDb));
    assert(meters.outputPeakDb > -30.0);

    // 5. Spectrum analyzer output
    const auto spec = eq.computeSpectrumDb(64);
    assert(spec.size() == 64);

    // 6. Serialization round-trip
    const auto kv = eq.toKeyValues();
    SpectralQ4Dsp eq2;
    eq2.prepare(48000.0);
    eq2.fromKeyValues(kv);
    assert(std::abs(eq2.getBand(1).gainDb - eq.getBand(1).gainDb) < 1e-4);
    assert(eq2.getBand(2).spectralEnabled == true);

    std::cout << "[PASS] spectralq4_unit_test: all 6 checks passed.\n";
    return 0;
}
