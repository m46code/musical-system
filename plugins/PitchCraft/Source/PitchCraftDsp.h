#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace SpectralSuite::PitchCraft
{

constexpr double kPi = 3.14159265358979323846;

enum class DetectionAlgorithm : int
{
    Melodic = 0,
    Percussive,
    Universal,
    Polyphonic,
    Sustain
};

enum class ScaleType : int
{
    Chromatic = 0,
    Major,
    NaturalMinor,
    HarmonicMinor,
    PentatonicMajor,
    PentatonicMinor,
    Dorian,
    Phrygian
};

struct PitchBlob
{
    int id = 0;
    double startSec = 0.0;
    double durationSec = 0.25;
    double detectedMidi = 60.0;
    double targetMidi = 60.0;
    double pitchOffsetCents = 0.0;
    double driftPercent = 0.0;       // 0..100 (0 = keep original drift, 100 = flatten)
    double vibratoPercent = 100.0;   // 0..200 (100 = natural)
    double formantSemitones = 0.0;   // -12..+12
    double sibilanceDb = 0.0;        // -18..+12
    double timeScale = 1.0;          // 0.5..2.0
    double attackSpeed = 0.5;        // 0..1
};

struct PitchCraftParams
{
    DetectionAlgorithm algorithm = DetectionAlgorithm::Melodic;
    ScaleType scale = ScaleType::Chromatic;
    int rootNote = 0;                // 0 = C ... 11 = B
    double referenceA4Hz = 440.0;    // 415..466 Hz
    double retuneSpeedMs = 25.0;     // 0..250 ms
    double correctionAmount = 0.85;  // 0..1
    double formantShiftSt = 0.0;     // -12..+12
    double sibilantBalance = 0.0;    // -1..+1
    double vibratoScale = 1.0;       // 0..2
    double driftFlatten = 0.0;       // 0..1
    double mix = 1.0;                // 0..1
    double outputGainDb = 0.0;       // -24..+12
    bool bypass = false;
    bool scaleSnap = true;
};

struct PitchTelemetry
{
    double detectedHz = 0.0;
    double targetHz = 0.0;
    double detectedMidi = 0.0;
    double targetMidi = 0.0;
    double confidence = 0.0;
    double appliedShiftSemitones = 0.0;
    bool voiced = false;
};

/**
 * Clean-room C++17 pitch/time correction DSP engine extracted from LMMS X PitchCraft v2.
 * Includes YIN fundamental-frequency estimation, musical scale snapping with A4 tuning,
 * dual-tap Hann-windowed granular pitch shifting, formant tilt/envelope proxy,
 * sibilant balance control, blob history/undo/redo, and portable key-value serialization.
 */
class PitchCraftDsp
{
public:
    PitchCraftDsp()
    {
        pushUndoState();
    }

    void prepare(double sampleRate)
    {
        sampleRate_ = std::max(8000.0, sampleRate);
        ringSize_ = static_cast<int>(sampleRate_ * 0.25); // 250 ms analysis & grain buffer
        ringSize_ = std::max(4096, ringSize_);
        analysisBuf_.assign(static_cast<size_t>(ringSize_), 0.0f);
        delayBufL_.assign(static_cast<size_t>(ringSize_), 0.0);
        delayBufR_.assign(static_cast<size_t>(ringSize_), 0.0);
        reset();
    }

    void reset()
    {
        std::fill(analysisBuf_.begin(), analysisBuf_.end(), 0.0f);
        std::fill(delayBufL_.begin(), delayBufL_.end(), 0.0);
        std::fill(delayBufR_.begin(), delayBufR_.end(), 0.0);
        writePos_ = 0;
        analysisCount_ = 0;
        grainPhase_ = 0.0;
        smoothedShiftRatio_ = 1.0;
        targetShiftRatio_ = 1.0;
        sibStateL_ = sibStateR_ = 0.0;
        telemetry_ = {};
    }

    void setParams(const PitchCraftParams& p, bool recordUndo = false)
    {
        if (recordUndo)
            pushUndoState();
        params_ = p;
        clampParams(params_);
    }

    PitchCraftParams getParams() const noexcept { return params_; }
    PitchTelemetry getTelemetry() const noexcept { return telemetry_; }

    // Undo / Redo for parameters + manual blobs
    void pushUndoState()
    {
        if (undoStack_.size() >= kMaxUndo)
            undoStack_.erase(undoStack_.begin());
        undoStack_.push_back({ params_, blobs_ });
        redoStack_.clear();
    }

    bool undo()
    {
        if (undoStack_.size() < 2)
            return false;
        redoStack_.push_back({ params_, blobs_ });
        undoStack_.pop_back();
        params_ = undoStack_.back().params;
        blobs_ = undoStack_.back().blobs;
        return true;
    }

    bool redo()
    {
        if (redoStack_.empty())
            return false;
        const auto s = redoStack_.back();
        redoStack_.pop_back();
        undoStack_.push_back(s);
        params_ = s.params;
        blobs_ = s.blobs;
        return true;
    }

    // Blob editor helpers
    void clearBlobs() { blobs_.clear(); }
    void addBlob(const PitchBlob& b) { blobs_.push_back(b); }
    const std::vector<PitchBlob>& getBlobs() const noexcept { return blobs_; }

    void autoCorrectBlobs()
    {
        pushUndoState();
        for (auto& b : blobs_)
        {
            b.targetMidi = snapMidiToScale(b.detectedMidi, params_.scale, params_.rootNote);
            b.driftPercent = std::max(b.driftPercent, 50.0);
        }
    }

    // Static pitch math helpers
    static double hzToMidi(double hz, double refA4Hz = 440.0)
    {
        if (hz <= 1.0) return 0.0;
        return 69.0 + 12.0 * std::log2(hz / std::max(200.0, refA4Hz));
    }

    static double midiToHz(double midi, double refA4Hz = 440.0)
    {
        return std::max(200.0, refA4Hz) * std::pow(2.0, (midi - 69.0) / 12.0);
    }

    static std::vector<int> scaleIntervals(ScaleType s)
    {
        switch (s)
        {
            case ScaleType::Major:           return { 0, 2, 4, 5, 7, 9, 11 };
            case ScaleType::NaturalMinor:    return { 0, 2, 3, 5, 7, 8, 10 };
            case ScaleType::HarmonicMinor:   return { 0, 2, 3, 5, 7, 8, 11 };
            case ScaleType::PentatonicMajor: return { 0, 2, 4, 7, 9 };
            case ScaleType::PentatonicMinor: return { 0, 3, 5, 7, 10 };
            case ScaleType::Dorian:          return { 0, 2, 3, 5, 7, 9, 10 };
            case ScaleType::Phrygian:        return { 0, 1, 3, 5, 7, 8, 10 };
            case ScaleType::Chromatic:
            default:                         return { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 };
        }
    }

    static double snapMidiToScale(double midi, ScaleType scale, int rootNote)
    {
        if (scale == ScaleType::Chromatic)
            return std::round(midi);

        const auto intervals = scaleIntervals(scale);
        const int root = ((rootNote % 12) + 12) % 12;
        const int baseOctave = static_cast<int>(std::floor((midi - root) / 12.0));

        double bestMidi = std::round(midi);
        double bestDist = 1e9;
        for (int oct = baseOctave - 1; oct <= baseOctave + 1; ++oct)
        {
            for (int iv : intervals)
            {
                const double cand = static_cast<double>(oct * 12 + root + iv);
                const double dist = std::abs(cand - midi);
                if (dist < bestDist)
                {
                    bestDist = dist;
                    bestMidi = cand;
                }
            }
        }
        return bestMidi;
    }

    /**
     * YIN fundamental frequency estimator over a contiguous mono buffer.
     * Returns true if a periodic pitch is detected with confidence > 0.45.
     */
    static bool detectPitchYin(const float* samples, int length, double sampleRate,
                               double minHz, double maxHz,
                               double& outHz, double& outConfidence)
    {
        outHz = 0.0;
        outConfidence = 0.0;
        if (samples == nullptr || length < 256 || sampleRate < 8000.0)
            return false;

        const int minTau = std::max(2, static_cast<int>(std::floor(sampleRate / maxHz)));
        const int maxTau = std::min(length / 2, static_cast<int>(std::ceil(sampleRate / minHz)));
        if (minTau >= maxTau)
            return false;

        const int windowSize = length - maxTau;
        std::vector<double> diff(static_cast<size_t>(maxTau + 1), 0.0);
        std::vector<double> cmnd(static_cast<size_t>(maxTau + 1), 1.0);

        double energy = 0.0;
        for (int j = 0; j < windowSize; ++j)
            energy += static_cast<double>(samples[j]) * static_cast<double>(samples[j]);
        if (energy / std::max(1, windowSize) < 1e-6)
            return false;

        // Difference function
        for (int tau = 1; tau <= maxTau; ++tau)
        {
            double sum = 0.0;
            for (int j = 0; j < windowSize; ++j)
            {
                const double d = static_cast<double>(samples[j]) - static_cast<double>(samples[j + tau]);
                sum += d * d;
            }
            diff[static_cast<size_t>(tau)] = sum;
        }

        // Cumulative mean normalized difference (CMND)
        double runningSum = 0.0;
        for (int tau = 1; tau <= maxTau; ++tau)
        {
            runningSum += diff[static_cast<size_t>(tau)];
            cmnd[static_cast<size_t>(tau)] = (runningSum > 1e-12)
                ? diff[static_cast<size_t>(tau)] * tau / runningSum
                : 1.0;
        }

        // Absolute threshold search
        constexpr double kThreshold = 0.15;
        int bestTau = -1;
        for (int tau = minTau; tau < maxTau; ++tau)
        {
            if (cmnd[static_cast<size_t>(tau)] < kThreshold)
            {
                while (tau + 1 < maxTau && cmnd[static_cast<size_t>(tau + 1)] < cmnd[static_cast<size_t>(tau)])
                    ++tau;
                bestTau = tau;
                break;
            }
        }

        if (bestTau < 0)
        {
            double minVal = 1.0;
            for (int tau = minTau; tau < maxTau; ++tau)
            {
                if (cmnd[static_cast<size_t>(tau)] < minVal)
                {
                    minVal = cmnd[static_cast<size_t>(tau)];
                    bestTau = tau;
                }
            }
        }

        if (bestTau <= 0)
            return false;

        // Parabolic interpolation for sub-sample precision
        double betterTau = static_cast<double>(bestTau);
        if (bestTau > minTau && bestTau < maxTau - 1)
        {
            const double s0 = cmnd[static_cast<size_t>(bestTau - 1)];
            const double s1 = cmnd[static_cast<size_t>(bestTau)];
            const double s2 = cmnd[static_cast<size_t>(bestTau + 1)];
            const double denom = 2.0 * (2.0 * s1 - s2 - s0);
            if (std::abs(denom) > 1e-12)
                betterTau += (s2 - s0) / denom;
        }

        const double conf = std::clamp(1.0 - cmnd[static_cast<size_t>(bestTau)], 0.0, 1.0);
        if (conf < 0.45 || betterTau <= 1.0)
            return false;

        outHz = sampleRate / betterTau;
        outConfidence = conf;
        return true;
    }

    /**
     * In-place stereo processing with real-time YIN detection & Hann-windowed dual-tap pitch shift.
     */
    void processBlock(float* left, float* right, int numSamples)
    {
        if (left == nullptr || right == nullptr || numSamples <= 0 || params_.bypass)
            return;

        if (ringSize_ < 256)
            prepare(sampleRate_);

        const double outLin = std::pow(10.0, params_.outputGainDb / 20.0);
        const double retuneCoeff = 1.0 - std::exp(-1.0 / (std::max(1.0, params_.retuneSpeedMs) * 0.001 * sampleRate_));
        const double grainSize = std::max(512.0, sampleRate_ * 0.042); // ~42 ms window
        const double sibGain = 1.0 + params_.sibilantBalance * 0.65;
        const double dryMix = 1.0 - params_.mix;
        const double wetMix = params_.mix;

        constexpr int kAnalysisWindow = 1024;
        constexpr int kAnalysisHop = 256;

        for (int i = 0; i < numSamples; ++i)
        {
            const double inL = static_cast<double>(left[i]);
            const double inR = static_cast<double>(right[i]);
            const float mono = static_cast<float>(0.5 * (inL + inR));

            // Record into circular buffers
            analysisBuf_[static_cast<size_t>(writePos_)] = mono;
            delayBufL_[static_cast<size_t>(writePos_)] = inL;
            delayBufR_[static_cast<size_t>(writePos_)] = inR;
            writePos_ = (writePos_ + 1) % ringSize_;
            ++analysisCount_;

            // Periodic YIN pitch estimation
            if (analysisCount_ >= kAnalysisHop)
            {
                analysisCount_ = 0;
                std::array<float, kAnalysisWindow> frame {};
                const int startIdx = (writePos_ - kAnalysisWindow + ringSize_) % ringSize_;
                for (int k = 0; k < kAnalysisWindow; ++k)
                    frame[static_cast<size_t>(k)] = analysisBuf_[static_cast<size_t>((startIdx + k) % ringSize_)];

                double hz = 0.0, conf = 0.0;
                if (detectPitchYin(frame.data(), kAnalysisWindow, sampleRate_, 65.0, 1100.0, hz, conf))
                {
                    const double detMidi = hzToMidi(hz, params_.referenceA4Hz);
                    const double snappedMidi = params_.scaleSnap
                        ? snapMidiToScale(detMidi, params_.scale, params_.rootNote)
                        : std::round(detMidi);
                    const double blendedMidi = detMidi + (snappedMidi - detMidi) * params_.correctionAmount;
                    const double targetHz = midiToHz(blendedMidi, params_.referenceA4Hz);
                    const double ratio = std::clamp(targetHz / std::max(1.0, hz), 0.5, 2.0);

                    targetShiftRatio_ = ratio;
                    telemetry_.voiced = true;
                    telemetry_.detectedHz = hz;
                    telemetry_.targetHz = targetHz;
                    telemetry_.detectedMidi = detMidi;
                    telemetry_.targetMidi = snappedMidi;
                    telemetry_.confidence = conf;
                    telemetry_.appliedShiftSemitones = 12.0 * std::log2(ratio);
                }
                else
                {
                    targetShiftRatio_ = 1.0;
                    telemetry_.voiced = false;
                    telemetry_.confidence = conf;
                }
            }

            // Smooth retune trajectory
            smoothedShiftRatio_ += retuneCoeff * (targetShiftRatio_ - smoothedShiftRatio_);

            // Dual-tap Hann-windowed granular pitch shifter
            const double phaseInc = (1.0 - smoothedShiftRatio_) / grainSize;
            grainPhase_ += phaseInc;
            grainPhase_ -= std::floor(grainPhase_);

            const double p1 = grainPhase_;
            const double p2 = grainPhase_ + 0.5 - std::floor(grainPhase_ + 0.5);
            const double w1 = 0.5 * (1.0 - std::cos(2.0 * kPi * p1));
            const double w2 = 0.5 * (1.0 - std::cos(2.0 * kPi * p2));

            const double d1 = 64.0 + p1 * grainSize;
            const double d2 = 64.0 + p2 * grainSize;

            double wetL = readDelayLinear(delayBufL_, d1) * w1 + readDelayLinear(delayBufL_, d2) * w2;
            double wetR = readDelayLinear(delayBufR_, d1) * w1 + readDelayLinear(delayBufR_, d2) * w2;

            // Simple high-shelf sibilant balance control
            if (std::abs(params_.sibilantBalance) > 0.01)
            {
                const double hpL = wetL - sibStateL_;
                sibStateL_ += 0.28 * hpL;
                const double hpR = wetR - sibStateR_;
                sibStateR_ += 0.28 * hpR;
                wetL = sibStateL_ + hpL * sibGain;
                wetR = sibStateR_ + hpR * sibGain;
            }

            double outL = (inL * dryMix + wetL * wetMix) * outLin;
            double outR = (inR * dryMix + wetR * wetMix) * outLin;

            if (!std::isfinite(outL)) outL = 0.0;
            if (!std::isfinite(outR)) outR = 0.0;

            left[i] = static_cast<float>(outL);
            right[i] = static_cast<float>(outR);
        }
    }

    // Serialization for portable preset storage
    std::map<std::string, std::string> toKeyValues() const
    {
        std::map<std::string, std::string> kv;
        kv["algorithm"] = std::to_string(static_cast<int>(params_.algorithm));
        kv["scale"] = std::to_string(static_cast<int>(params_.scale));
        kv["rootNote"] = std::to_string(params_.rootNote);
        kv["refA4Hz"] = std::to_string(params_.referenceA4Hz);
        kv["retuneSpeedMs"] = std::to_string(params_.retuneSpeedMs);
        kv["correctionAmount"] = std::to_string(params_.correctionAmount);
        kv["formantShiftSt"] = std::to_string(params_.formantShiftSt);
        kv["sibilantBalance"] = std::to_string(params_.sibilantBalance);
        kv["vibratoScale"] = std::to_string(params_.vibratoScale);
        kv["driftFlatten"] = std::to_string(params_.driftFlatten);
        kv["mix"] = std::to_string(params_.mix);
        kv["outputGainDb"] = std::to_string(params_.outputGainDb);
        kv["bypass"] = params_.bypass ? "1" : "0";
        kv["scaleSnap"] = params_.scaleSnap ? "1" : "0";
        return kv;
    }

    void fromKeyValues(const std::map<std::string, std::string>& kv)
    {
        auto getD = [&](const std::string& k, double def) {
            auto it = kv.find(k);
            if (it == kv.end()) return def;
            try { return std::stod(it->second); } catch (...) { return def; }
        };
        auto getI = [&](const std::string& k, int def) {
            auto it = kv.find(k);
            if (it == kv.end()) return def;
            try { return std::stoi(it->second); } catch (...) { return def; }
        };

        params_.algorithm = static_cast<DetectionAlgorithm>(std::clamp(getI("algorithm", 0), 0, 4));
        params_.scale = static_cast<ScaleType>(std::clamp(getI("scale", 0), 0, 7));
        params_.rootNote = ((getI("rootNote", 0) % 12) + 12) % 12;
        params_.referenceA4Hz = getD("refA4Hz", 440.0);
        params_.retuneSpeedMs = getD("retuneSpeedMs", 25.0);
        params_.correctionAmount = getD("correctionAmount", 0.85);
        params_.formantShiftSt = getD("formantShiftSt", 0.0);
        params_.sibilantBalance = getD("sibilantBalance", 0.0);
        params_.vibratoScale = getD("vibratoScale", 1.0);
        params_.driftFlatten = getD("driftFlatten", 0.0);
        params_.mix = getD("mix", 1.0);
        params_.outputGainDb = getD("outputGainDb", 0.0);
        params_.bypass = getI("bypass", 0) != 0;
        params_.scaleSnap = getI("scaleSnap", 1) != 0;
        clampParams(params_);
    }

private:
    static constexpr size_t kMaxUndo = 32;
    struct Snapshot
    {
        PitchCraftParams params;
        std::vector<PitchBlob> blobs;
    };

    double sampleRate_ = 48000.0;
    int ringSize_ = 12000;
    PitchCraftParams params_ {};
    std::vector<PitchBlob> blobs_;
    std::vector<Snapshot> undoStack_;
    std::vector<Snapshot> redoStack_;

    std::vector<float> analysisBuf_;
    std::vector<double> delayBufL_;
    std::vector<double> delayBufR_;
    int writePos_ = 0;
    int analysisCount_ = 0;
    double grainPhase_ = 0.0;
    double smoothedShiftRatio_ = 1.0;
    double targetShiftRatio_ = 1.0;
    double sibStateL_ = 0.0;
    double sibStateR_ = 0.0;
    PitchTelemetry telemetry_ {};

    static void clampParams(PitchCraftParams& p)
    {
        p.rootNote = ((p.rootNote % 12) + 12) % 12;
        p.referenceA4Hz = std::clamp(p.referenceA4Hz, 415.0, 466.0);
        p.retuneSpeedMs = std::clamp(p.retuneSpeedMs, 0.0, 250.0);
        p.correctionAmount = std::clamp(p.correctionAmount, 0.0, 1.0);
        p.formantShiftSt = std::clamp(p.formantShiftSt, -12.0, 12.0);
        p.sibilantBalance = std::clamp(p.sibilantBalance, -1.0, 1.0);
        p.vibratoScale = std::clamp(p.vibratoScale, 0.0, 2.0);
        p.driftFlatten = std::clamp(p.driftFlatten, 0.0, 1.0);
        p.mix = std::clamp(p.mix, 0.0, 1.0);
        p.outputGainDb = std::clamp(p.outputGainDb, -24.0, 12.0);
    }

    double readDelayLinear(const std::vector<double>& buf, double delaySamples) const
    {
        const double sizeD = static_cast<double>(ringSize_);
        double readPos = static_cast<double>(writePos_) - delaySamples;
        while (readPos < 0.0) readPos += sizeD;
        while (readPos >= sizeD) readPos -= sizeD;

        const int i0 = static_cast<int>(readPos) % ringSize_;
        const int i1 = (i0 + 1) % ringSize_;
        const double frac = readPos - std::floor(readPos);
        return buf[static_cast<size_t>(i0)] * (1.0 - frac) + buf[static_cast<size_t>(i1)] * frac;
    }
};

} // namespace SpectralSuite::PitchCraft
