#include "PitchCraftDsp.h"

#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

using namespace SpectralSuite::PitchCraft;

int main()
{
    PitchCraftDsp pc;
    pc.prepare(48000.0);

    // 1. Pitch conversion round-trip with custom A4
    const double midi = PitchCraftDsp::hzToMidi(440.0, 440.0);
    assert(std::abs(midi - 69.0) < 1e-6);
    assert(std::abs(PitchCraftDsp::midiToHz(69.0, 432.0) - 432.0) < 1e-6);

    // 2. Scale snapping (C Major)
    const double snapped = PitchCraftDsp::snapMidiToScale(61.1, ScaleType::Major, 0);
    assert(std::abs(snapped - 60.0) < 1e-6 || std::abs(snapped - 62.0) < 1e-6);

    // 3. YIN pitch detection on synthetic 220 Hz sine wave
    constexpr int kLen = 2048;
    std::vector<float> sine(kLen);
    for (int i = 0; i < kLen; ++i)
        sine[static_cast<size_t>(i)] = static_cast<float>(0.6 * std::sin(2.0 * kPi * 220.0 * i / 48000.0));

    double detHz = 0.0, conf = 0.0;
    const bool found = PitchCraftDsp::detectPitchYin(sine.data(), kLen, 48000.0, 65.0, 1000.0, detHz, conf);
    assert(found);
    assert(conf > 0.85);
    assert(std::abs(detHz - 220.0) < 2.0);

    // 4. Real-time block processing & telemetry (detuned A3 ~226 Hz -> should snap toward 220 Hz)
    PitchCraftParams p;
    p.scale = ScaleType::Major;
    p.rootNote = 0; // C Major contains A (220 Hz)
    p.correctionAmount = 1.0;
    p.retuneSpeedMs = 15.0;
    p.sibilantBalance = 0.2;
    pc.setParams(p, true);

    constexpr int kBlock = 4096;
    std::vector<float> left(kBlock), right(kBlock);
    for (int i = 0; i < kBlock; ++i)
    {
        const float s = static_cast<float>(0.5 * std::sin(2.0 * kPi * 226.0 * i / 48000.0));
        left[static_cast<size_t>(i)] = s;
        right[static_cast<size_t>(i)] = s;
    }
    pc.processBlock(left.data(), right.data(), kBlock);
    const auto t = pc.getTelemetry();
    assert(t.voiced);
    assert(std::abs(t.detectedHz - 226.0) < 4.0);
    assert(std::abs(t.targetHz - 220.0) < 2.0);
    for (float s : left)
        assert(std::isfinite(s));

    // 5. Blob Auto Correct + Undo/Redo
    PitchBlob blob;
    blob.id = 1;
    blob.detectedMidi = 61.2;
    pc.addBlob(blob);
    pc.autoCorrectBlobs();
    assert(std::abs(pc.getBlobs()[0].targetMidi - 60.0) < 1e-6 || std::abs(pc.getBlobs()[0].targetMidi - 62.0) < 1e-6);
    assert(pc.undo());
    assert(pc.redo());

    // 6. Serialization round-trip
    const auto kv = pc.toKeyValues();
    PitchCraftDsp pc2;
    pc2.fromKeyValues(kv);
    assert(pc2.getParams().scale == ScaleType::Major);
    assert(std::abs(pc2.getParams().retuneSpeedMs - 15.0) < 1e-4);

    std::cout << "[PASS] pitchcraft_unit_test: all 6 checks passed.\n";
    return 0;
}
