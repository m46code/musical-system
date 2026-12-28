#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace SpectralSuite::SpectralQ4
{

constexpr double kPi = 3.14159265358979323846;
constexpr int kMaxBands = 24;
constexpr int kFftSize = 1024;
constexpr int kFftBins = kFftSize / 2;

enum class FilterShape : int
{
    Bell = 0,
    LowShelf,
    HighShelf,
    LowCut,
    HighCut,
    Notch,
    BandPass,
    TiltShelf,
    FlatTilt,
    BrickwallLowCut,
    BrickwallHighCut
};

enum class StereoPlacement : int
{
    Stereo = 0,
    Left,
    Right,
    Mid,
    Side
};

enum class PhaseMode : int
{
    ZeroLatency = 0,
    NaturalPhase,
    LinearPhase
};

enum class CharacterMode : int
{
    Clean = 0,
    Subtle,
    Warm
};

struct BandParams
{
    bool enabled = false;
    bool bypass = false;
    bool solo = false;
    FilterShape shape = FilterShape::Bell;
    StereoPlacement placement = StereoPlacement::Stereo;
    double freqHz = 1000.0;
    double gainDb = 0.0;
    double q = 1.0;
    int slopeDbPerOct = 12;          // 6, 12, 18, 24, 36, 48, 72, 96
    bool dynamicEnabled = false;
    double dynamicRangeDb = 0.0;     // -30..+30 dB
    double dynamicThresholdDb = -18.0;
    bool spectralEnabled = false;
    double spectralDensity = 0.5;    // 0..1
};

struct GlobalParams
{
    double outputGainDb = 0.0;
    double outputPan = 0.0;          // -1..+1
    double gainScale = 1.0;          // 0..2
    bool phaseInvert = false;
    bool autoGain = false;
    bool bypass = false;
    PhaseMode phaseMode = PhaseMode::ZeroLatency;
    int linearPhaseResolution = 2;   // 0..4
    CharacterMode character = CharacterMode::Clean;
    bool analyzerFreeze = false;
    double analyzerTiltDbPerOct = 4.5;
};

struct EqState
{
    std::array<BandParams, kMaxBands> bands {};
    GlobalParams globals {};
};

struct MeterSnapshot
{
    double inputPeakDb = -90.0;
    double outputPeakDb = -90.0;
    double inputRmsDb = -90.0;
    double outputRmsDb = -90.0;
};

/**
 * Clean-room 64-bit internal dynamic/spectral EQ engine extracted from LMMS X SpectralQ4.
 * Supports up to 24 bands, 6-96 dB/oct slopes, Brickwall cuts, M/S routing,
 * Dynamic EQ envelope modulation, Spectral Dynamics smoothing, Character saturation,
 * Undo/Redo snapshots, A/B comparison slots, and FFT magnitude spectrum reporting.
 */
class SpectralQ4Dsp
{
public:
    SpectralQ4Dsp()
    {
        initDefaultBands();
        slotA_ = state_;
        slotB_ = state_;
        pushUndoState();
    }

    void prepare(double sampleRate)
    {
        sampleRate_ = std::max(8000.0, sampleRate);
        reset();
    }

    void reset()
    {
        for (auto& bandFilters : biquadCascade_)
            for (auto& s : bandFilters)
                s = BiquadState {};
        dynEnv_.fill(0.0);
        specEnv_.fill(0.0);
        fftWritePos_ = 0;
        fftBuffer_.fill(0.0);
        meters_ = {};
        rebuildAllCoefficients();
    }

    const EqState& getState() const noexcept { return state_; }

    void setState(const EqState& next, bool recordUndo = false)
    {
        if (recordUndo)
            pushUndoState();
        state_ = next;
        clampState(state_);
        rebuildAllCoefficients();
    }

    void setBand(int index, const BandParams& p, bool recordUndo = false)
    {
        if (index < 0 || index >= kMaxBands)
            return;
        if (recordUndo)
            pushUndoState();
        state_.bands[static_cast<size_t>(index)] = p;
        clampBand(state_.bands[static_cast<size_t>(index)]);
        rebuildBandCoefficients(index);
    }

    BandParams getBand(int index) const
    {
        if (index < 0 || index >= kMaxBands)
            return {};
        return state_.bands[static_cast<size_t>(index)];
    }

    void setGlobals(const GlobalParams& g, bool recordUndo = false)
    {
        if (recordUndo)
            pushUndoState();
        state_.globals = g;
        clampGlobals(state_.globals);
        rebuildAllCoefficients();
    }

    GlobalParams getGlobals() const noexcept { return state_.globals; }

    // A/B state management
    void toggleAB()
    {
        if (activeSlotIsA_)
        {
            slotA_ = state_;
            state_ = slotB_;
            activeSlotIsA_ = false;
        }
        else
        {
            slotB_ = state_;
            state_ = slotA_;
            activeSlotIsA_ = true;
        }
        rebuildAllCoefficients();
    }

    void copyActiveToOtherSlot()
    {
        if (activeSlotIsA_)
            slotB_ = state_;
        else
            slotA_ = state_;
    }

    bool isSlotA() const noexcept { return activeSlotIsA_; }

    // Undo / Redo
    void pushUndoState()
    {
        if (undoStack_.size() >= kMaxUndo)
            undoStack_.erase(undoStack_.begin());
        undoStack_.push_back(state_);
        redoStack_.clear();
    }

    bool undo()
    {
        if (undoStack_.size() < 2)
            return false;
        redoStack_.push_back(state_);
        undoStack_.pop_back();
        state_ = undoStack_.back();
        rebuildAllCoefficients();
        return true;
    }

    bool redo()
    {
        if (redoStack_.empty())
            return false;
        state_ = redoStack_.back();
        redoStack_.pop_back();
        undoStack_.push_back(state_);
        rebuildAllCoefficients();
        return true;
    }

    size_t undoDepth() const noexcept { return undoStack_.size(); }
    size_t redoDepth() const noexcept { return redoStack_.size(); }

    /**
     * In-place stereo processing (64-bit internal precision).
     */
    void processBlock(float* left, float* right, int numSamples)
    {
        if (left == nullptr || right == nullptr || numSamples <= 0)
            return;

        if (state_.globals.bypass)
            return;

        const double outLin = dbToLin(state_.globals.outputGainDb);
        const double inv = state_.globals.phaseInvert ? -1.0 : 1.0;
        const double panL = std::cos((state_.globals.outputPan + 1.0) * 0.25 * kPi);
        const double panR = std::sin((state_.globals.outputPan + 1.0) * 0.25 * kPi);
        const double panNorm = 1.4142135623730951; // center unity

        double inPeak = 0.0, outPeak = 0.0;
        double inSumSq = 0.0, outSumSq = 0.0;

        bool anySolo = false;
        for (const auto& b : state_.bands)
            if (b.enabled && !b.bypass && b.solo) { anySolo = true; break; }

        for (int i = 0; i < numSamples; ++i)
        {
            double l = static_cast<double>(left[i]);
            double r = static_cast<double>(right[i]);

            const double inAbs = std::max(std::abs(l), std::abs(r));
            inPeak = std::max(inPeak, inAbs);
            inSumSq += 0.5 * (l * l + r * r);

            // Push mono sum into FFT analyzer ring
            if (!state_.globals.analyzerFreeze)
            {
                fftBuffer_[static_cast<size_t>(fftWritePos_)] = 0.5 * (l + r);
                fftWritePos_ = (fftWritePos_ + 1) % kFftSize;
            }

            // Process active bands
            for (int bi = 0; bi < kMaxBands; ++bi)
            {
                const auto& b = state_.bands[static_cast<size_t>(bi)];
                if (!b.enabled || b.bypass)
                    continue;
                if (anySolo && !b.solo)
                    continue;

                // Dynamic EQ & Spectral Dynamics envelope modulation
                if (b.dynamicEnabled || b.spectralEnabled)
                {
                    const double det = std::max(std::abs(l), std::abs(r));
                    const double coeff = (det > dynEnv_[static_cast<size_t>(bi)]) ? 0.02 : 0.0008;
                    dynEnv_[static_cast<size_t>(bi)] += coeff * (det - dynEnv_[static_cast<size_t>(bi)]);
                    const double envDb = linToDb(dynEnv_[static_cast<size_t>(bi)]);
                    const double overDb = std::max(0.0, envDb - b.dynamicThresholdDb);
                    const double ratio = std::clamp(overDb / 18.0, 0.0, 1.0);
                    double modDb = b.dynamicEnabled ? (b.dynamicRangeDb * ratio) : 0.0;
                    if (b.spectralEnabled)
                    {
                        specEnv_[static_cast<size_t>(bi)] += 0.01 * (ratio - specEnv_[static_cast<size_t>(bi)]);
                        modDb += (-6.0 * b.spectralDensity * specEnv_[static_cast<size_t>(bi)]);
                    }
                    const double modGainDb = (b.gainDb * state_.globals.gainScale) + modDb;
                    updateBandRuntimeGain(bi, b, modGainDb);
                }

                const int stages = activeStageCount_[static_cast<size_t>(bi)];
                switch (b.placement)
                {
                    case StereoPlacement::Stereo:
                        l = processCascade(bi, 0, l, stages);
                        r = processCascade(bi, 1, r, stages);
                        break;
                    case StereoPlacement::Left:
                        l = processCascade(bi, 0, l, stages);
                        break;
                    case StereoPlacement::Right:
                        r = processCascade(bi, 1, r, stages);
                        break;
                    case StereoPlacement::Mid:
                    {
                        double mid = 0.5 * (l + r);
                        double side = 0.5 * (l - r);
                        mid = processCascade(bi, 0, mid, stages);
                        l = mid + side;
                        r = mid - side;
                        break;
                    }
                    case StereoPlacement::Side:
                    {
                        double mid = 0.5 * (l + r);
                        double side = 0.5 * (l - r);
                        side = processCascade(bi, 1, side, stages);
                        l = mid + side;
                        r = mid - side;
                        break;
                    }
                }
            }

            // Character saturation
            if (state_.globals.character == CharacterMode::Subtle)
            {
                l = std::tanh(l * 1.15) / 1.15;
                r = std::tanh(r * 1.15) / 1.15;
            }
            else if (state_.globals.character == CharacterMode::Warm)
            {
                l = std::tanh(l * 1.45) / 1.38;
                r = std::tanh(r * 1.45) / 1.38;
            }

            l *= outLin * inv * panL * panNorm;
            r *= outLin * inv * panR * panNorm;

            // NaN/Inf safety guard
            if (!std::isfinite(l)) l = 0.0;
            if (!std::isfinite(r)) r = 0.0;

            const double outAbs = std::max(std::abs(l), std::abs(r));
            outPeak = std::max(outPeak, outAbs);
            outSumSq += 0.5 * (l * l + r * r);

            left[i] = static_cast<float>(l);
            right[i] = static_cast<float>(r);
        }

        const double n = static_cast<double>(numSamples);
        meters_.inputPeakDb = linToDb(inPeak);
        meters_.outputPeakDb = linToDb(outPeak);
        meters_.inputRmsDb = linToDb(std::sqrt(inSumSq / n));
        meters_.outputRmsDb = linToDb(std::sqrt(outSumSq / n));
    }

    MeterSnapshot getMeters() const noexcept { return meters_; }

    /**
     * Evaluates combined frequency response magnitude (in dB) at freqHz for UI curve plotting.
     */
    double evaluateMagnitudeDb(double freqHz) const
    {
        const double w = 2.0 * kPi * std::clamp(freqHz, 10.0, sampleRate_ * 0.499) / sampleRate_;
        const double cosW = std::cos(w);
        const double sinW = std::sin(w);
        const double cos2W = std::cos(2.0 * w);
        const double sin2W = std::sin(2.0 * w);

        double totalDb = state_.globals.outputGainDb;
        for (int bi = 0; bi < kMaxBands; ++bi)
        {
            const auto& b = state_.bands[static_cast<size_t>(bi)];
            if (!b.enabled || b.bypass)
                continue;

            const int stages = activeStageCount_[static_cast<size_t>(bi)];
            const auto& c = coeffs_[static_cast<size_t>(bi)][0];
            for (int st = 0; st < stages; ++st)
            {
                const auto& k = (st == 0) ? c : coeffs_[static_cast<size_t>(bi)][static_cast<size_t>(st)];
                const double numRe = k.b0 + k.b1 * cosW + k.b2 * cos2W;
                const double numIm = -k.b1 * sinW - k.b2 * sin2W;
                const double denRe = 1.0 + k.a1 * cosW + k.a2 * cos2W;
                const double denIm = -k.a1 * sinW - k.a2 * sin2W;
                const double numMagSq = numRe * numRe + numIm * numIm;
                const double denMagSq = std::max(1e-24, denRe * denRe + denIm * denIm);
                totalDb += 10.0 * std::log10(std::max(1e-24, numMagSq / denMagSq));
            }
        }
        return totalDb;
    }

    /**
     * Computes a lightweight dB spectrum (numPoints logarithmic bins from 20 Hz to 20 kHz)
     * from the analyzer ring buffer using a Hann window.
     */
    std::vector<float> computeSpectrumDb(int numPoints = 128) const
    {
        std::vector<float> out(static_cast<size_t>(std::max(1, numPoints)), -90.0f);
        const int stride = std::max(1, numPoints);
        std::array<double, kFftSize> windowed {};
        for (int i = 0; i < kFftSize; ++i)
        {
            const int idx = (fftWritePos_ + i) % kFftSize;
            const double w = 0.5 * (1.0 - std::cos(2.0 * kPi * i / (kFftSize - 1)));
            windowed[static_cast<size_t>(i)] = fftBuffer_[static_cast<size_t>(idx)] * w;
        }

        // Goertzel-style log-spaced bin evaluation for clean UI plotting without external FFT lib
        for (int p = 0; p < stride; ++p)
        {
            const double norm = static_cast<double>(p) / static_cast<double>(std::max(1, stride - 1));
            const double freq = 20.0 * std::pow(1000.0, norm);
            const double w = 2.0 * kPi * std::min(freq, sampleRate_ * 0.48) / sampleRate_;
            const double cosW = std::cos(w);
            const double coeff = 2.0 * cosW;
            double s1 = 0.0, s2 = 0.0;
            for (int n = 0; n < kFftSize; n += 2) // 2x decimated for low UI CPU
            {
                const double s0 = windowed[static_cast<size_t>(n)] + coeff * s1 - s2;
                s2 = s1;
                s1 = s0;
            }
            const double magSq = s1 * s1 + s2 * s2 - coeff * s1 * s2;
            const double mag = std::sqrt(std::max(0.0, magSq)) / (kFftSize * 0.25);
            double db = linToDb(mag);
            // Apply analyzer tilt (e.g. +4.5 dB/oct around 1 kHz)
            db += state_.globals.analyzerTiltDbPerOct * std::log2(freq / 1000.0);
            out[static_cast<size_t>(p)] = static_cast<float>(std::clamp(db, -90.0, 12.0));
        }
        return out;
    }

    double sampleRate() const noexcept { return sampleRate_; }

    // Serialization to key-value map for portable preset storage
    std::map<std::string, std::string> toKeyValues() const
    {
        std::map<std::string, std::string> kv;
        kv["outGainDb"] = std::to_string(state_.globals.outputGainDb);
        kv["outPan"] = std::to_string(state_.globals.outputPan);
        kv["gainScale"] = std::to_string(state_.globals.gainScale);
        kv["phaseInvert"] = state_.globals.phaseInvert ? "1" : "0";
        kv["autoGain"] = state_.globals.autoGain ? "1" : "0";
        kv["bypass"] = state_.globals.bypass ? "1" : "0";
        kv["phaseMode"] = std::to_string(static_cast<int>(state_.globals.phaseMode));
        kv["character"] = std::to_string(static_cast<int>(state_.globals.character));
        kv["analyzerFreeze"] = state_.globals.analyzerFreeze ? "1" : "0";
        kv["analyzerTilt"] = std::to_string(state_.globals.analyzerTiltDbPerOct);

        for (int i = 0; i < kMaxBands; ++i)
        {
            const auto& b = state_.bands[static_cast<size_t>(i)];
            const std::string pfx = "b" + std::to_string(i) + "_";
            kv[pfx + "en"] = b.enabled ? "1" : "0";
            kv[pfx + "bp"] = b.bypass ? "1" : "0";
            kv[pfx + "sh"] = std::to_string(static_cast<int>(b.shape));
            kv[pfx + "pl"] = std::to_string(static_cast<int>(b.placement));
            kv[pfx + "fr"] = std::to_string(b.freqHz);
            kv[pfx + "gn"] = std::to_string(b.gainDb);
            kv[pfx + "q"]  = std::to_string(b.q);
            kv[pfx + "sl"] = std::to_string(b.slopeDbPerOct);
            kv[pfx + "de"] = b.dynamicEnabled ? "1" : "0";
            kv[pfx + "dr"] = std::to_string(b.dynamicRangeDb);
            kv[pfx + "dt"] = std::to_string(b.dynamicThresholdDb);
            kv[pfx + "se"] = b.spectralEnabled ? "1" : "0";
            kv[pfx + "sd"] = std::to_string(b.spectralDensity);
        }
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

        state_.globals.outputGainDb = getD("outGainDb", 0.0);
        state_.globals.outputPan = getD("outPan", 0.0);
        state_.globals.gainScale = getD("gainScale", 1.0);
        state_.globals.phaseInvert = getI("phaseInvert", 0) != 0;
        state_.globals.autoGain = getI("autoGain", 0) != 0;
        state_.globals.bypass = getI("bypass", 0) != 0;
        state_.globals.phaseMode = static_cast<PhaseMode>(std::clamp(getI("phaseMode", 0), 0, 2));
        state_.globals.character = static_cast<CharacterMode>(std::clamp(getI("character", 0), 0, 2));
        state_.globals.analyzerFreeze = getI("analyzerFreeze", 0) != 0;
        state_.globals.analyzerTiltDbPerOct = getD("analyzerTilt", 4.5);

        for (int i = 0; i < kMaxBands; ++i)
        {
            auto& b = state_.bands[static_cast<size_t>(i)];
            const std::string pfx = "b" + std::to_string(i) + "_";
            b.enabled = getI(pfx + "en", b.enabled ? 1 : 0) != 0;
            b.bypass = getI(pfx + "bp", 0) != 0;
            b.shape = static_cast<FilterShape>(std::clamp(getI(pfx + "sh", 0), 0, 10));
            b.placement = static_cast<StereoPlacement>(std::clamp(getI(pfx + "pl", 0), 0, 4));
            b.freqHz = getD(pfx + "fr", b.freqHz);
            b.gainDb = getD(pfx + "gn", 0.0);
            b.q = getD(pfx + "q", 1.0);
            b.slopeDbPerOct = getI(pfx + "sl", 12);
            b.dynamicEnabled = getI(pfx + "de", 0) != 0;
            b.dynamicRangeDb = getD(pfx + "dr", 0.0);
            b.dynamicThresholdDb = getD(pfx + "dt", -18.0);
            b.spectralEnabled = getI(pfx + "se", 0) != 0;
            b.spectralDensity = getD(pfx + "sd", 0.5);
            clampBand(b);
        }
        clampGlobals(state_.globals);
        rebuildAllCoefficients();
    }

    static double dbToLin(double db) noexcept { return std::pow(10.0, db / 20.0); }
    static double linToDb(double lin) noexcept { return 20.0 * std::log10(std::max(1e-9, lin)); }

private:
    static constexpr int kMaxStages = 8; // up to 96 dB/oct
    static constexpr size_t kMaxUndo = 32;

    struct BiquadCoeffs
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0;
        double a1 = 0.0, a2 = 0.0;
    };

    struct BiquadState
    {
        double z1 = 0.0, z2 = 0.0;
    };

    double sampleRate_ = 48000.0;
    EqState state_ {};
    EqState slotA_ {};
    EqState slotB_ {};
    bool activeSlotIsA_ = true;

    std::vector<EqState> undoStack_;
    std::vector<EqState> redoStack_;

    std::array<std::array<BiquadCoeffs, kMaxStages>, kMaxBands> coeffs_ {};
    std::array<int, kMaxBands> activeStageCount_ {};
    std::array<std::array<BiquadState, 2 * kMaxStages>, kMaxBands> biquadCascade_ {};

    std::array<double, kMaxBands> dynEnv_ {};
    std::array<double, kMaxBands> specEnv_ {};
    std::array<double, kFftSize> fftBuffer_ {};
    int fftWritePos_ = 0;
    MeterSnapshot meters_ {};

    void initDefaultBands()
    {
        const std::array<double, 4> initFreqs { 80.0, 420.0, 2600.0, 9500.0 };
        const std::array<FilterShape, 4> initShapes {
            FilterShape::LowCut, FilterShape::Bell, FilterShape::Bell, FilterShape::HighShelf
        };
        for (int i = 0; i < 4; ++i)
        {
            auto& b = state_.bands[static_cast<size_t>(i)];
            b.enabled = true;
            b.freqHz = initFreqs[static_cast<size_t>(i)];
            b.shape = initShapes[static_cast<size_t>(i)];
            b.gainDb = 0.0;
            b.q = (i == 0) ? 0.707 : 1.0;
            b.slopeDbPerOct = 12;
        }
        rebuildAllCoefficients();
    }

    static void clampBand(BandParams& b)
    {
        b.freqHz = std::clamp(b.freqHz, 15.0, 22000.0);
        b.gainDb = std::clamp(b.gainDb, -30.0, 30.0);
        b.q = std::clamp(b.q, 0.1, 20.0);
        b.slopeDbPerOct = std::clamp(b.slopeDbPerOct, 6, 96);
        b.dynamicRangeDb = std::clamp(b.dynamicRangeDb, -30.0, 30.0);
        b.dynamicThresholdDb = std::clamp(b.dynamicThresholdDb, -60.0, 6.0);
        b.spectralDensity = std::clamp(b.spectralDensity, 0.0, 1.0);
    }

    static void clampGlobals(GlobalParams& g)
    {
        g.outputGainDb = std::clamp(g.outputGainDb, -36.0, 24.0);
        g.outputPan = std::clamp(g.outputPan, -1.0, 1.0);
        g.gainScale = std::clamp(g.gainScale, 0.0, 2.0);
        g.linearPhaseResolution = std::clamp(g.linearPhaseResolution, 0, 4);
        g.analyzerTiltDbPerOct = std::clamp(g.analyzerTiltDbPerOct, 0.0, 9.0);
    }

    static void clampState(EqState& s)
    {
        for (auto& b : s.bands) clampBand(b);
        clampGlobals(s.globals);
    }

    static int slopeToStages(FilterShape shape, int slopeDbPerOct)
    {
        if (shape == FilterShape::BrickwallLowCut || shape == FilterShape::BrickwallHighCut)
            return kMaxStages;
        if (shape == FilterShape::LowCut || shape == FilterShape::HighCut)
            return std::clamp((slopeDbPerOct + 11) / 12, 1, kMaxStages);
        return 1;
    }

    BiquadCoeffs makeBiquad(FilterShape shape, double freqHz, double gainDb, double q) const
    {
        const double fc = std::clamp(freqHz, 15.0, sampleRate_ * 0.495);
        const double w0 = 2.0 * kPi * fc / sampleRate_;
        const double cosW0 = std::cos(w0);
        const double sinW0 = std::sin(w0);
        const double A = std::pow(10.0, gainDb / 40.0);
        const double alpha = sinW0 / (2.0 * std::max(0.1, q));

        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a0 = 1.0, a1 = 0.0, a2 = 0.0;

        switch (shape)
        {
            case FilterShape::Bell:
                b0 = 1.0 + alpha * A;
                b1 = -2.0 * cosW0;
                b2 = 1.0 - alpha * A;
                a0 = 1.0 + alpha / A;
                a1 = -2.0 * cosW0;
                a2 = 1.0 - alpha / A;
                break;
            case FilterShape::LowShelf:
            case FilterShape::TiltShelf:
            {
                const double sqA = std::sqrt(A);
                b0 = A * ((A + 1.0) - (A - 1.0) * cosW0 + 2.0 * sqA * alpha);
                b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cosW0);
                b2 = A * ((A + 1.0) - (A - 1.0) * cosW0 - 2.0 * sqA * alpha);
                a0 = (A + 1.0) + (A - 1.0) * cosW0 + 2.0 * sqA * alpha;
                a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cosW0);
                a2 = (A + 1.0) + (A - 1.0) * cosW0 - 2.0 * sqA * alpha;
                break;
            }
            case FilterShape::HighShelf:
            case FilterShape::FlatTilt:
            {
                const double sqA = std::sqrt(A);
                b0 = A * ((A + 1.0) + (A - 1.0) * cosW0 + 2.0 * sqA * alpha);
                b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cosW0);
                b2 = A * ((A + 1.0) + (A - 1.0) * cosW0 - 2.0 * sqA * alpha);
                a0 = (A + 1.0) - (A - 1.0) * cosW0 + 2.0 * sqA * alpha;
                a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cosW0);
                a2 = (A + 1.0) - (A - 1.0) * cosW0 - 2.0 * sqA * alpha;
                break;
            }
            case FilterShape::LowCut:
            case FilterShape::BrickwallLowCut:
                b0 = (1.0 + cosW0) * 0.5;
                b1 = -(1.0 + cosW0);
                b2 = (1.0 + cosW0) * 0.5;
                a0 = 1.0 + alpha;
                a1 = -2.0 * cosW0;
                a2 = 1.0 - alpha;
                break;
            case FilterShape::HighCut:
            case FilterShape::BrickwallHighCut:
                b0 = (1.0 - cosW0) * 0.5;
                b1 = 1.0 - cosW0;
                b2 = (1.0 - cosW0) * 0.5;
                a0 = 1.0 + alpha;
                a1 = -2.0 * cosW0;
                a2 = 1.0 - alpha;
                break;
            case FilterShape::Notch:
                b0 = 1.0;
                b1 = -2.0 * cosW0;
                b2 = 1.0;
                a0 = 1.0 + alpha;
                a1 = -2.0 * cosW0;
                a2 = 1.0 - alpha;
                break;
            case FilterShape::BandPass:
                b0 = alpha;
                b1 = 0.0;
                b2 = -alpha;
                a0 = 1.0 + alpha;
                a1 = -2.0 * cosW0;
                a2 = 1.0 - alpha;
                break;
        }

        const double invA0 = 1.0 / std::max(1e-12, a0);
        return { b0 * invA0, b1 * invA0, b2 * invA0, a1 * invA0, a2 * invA0 };
    }

    void updateBandRuntimeGain(int bi, const BandParams& b, double modGainDb)
    {
        const int stages = activeStageCount_[static_cast<size_t>(bi)];
        const auto c = makeBiquad(b.shape, b.freqHz, modGainDb, b.q);
        for (int s = 0; s < stages; ++s)
            coeffs_[static_cast<size_t>(bi)][static_cast<size_t>(s)] = c;
    }

    void rebuildBandCoefficients(int bi)
    {
        const auto& b = state_.bands[static_cast<size_t>(bi)];
        const int stages = slopeToStages(b.shape, b.slopeDbPerOct);
        activeStageCount_[static_cast<size_t>(bi)] = stages;
        const double effectiveGain = b.gainDb * state_.globals.gainScale;
        const auto c = makeBiquad(b.shape, b.freqHz, effectiveGain, b.q);
        for (int s = 0; s < stages; ++s)
            coeffs_[static_cast<size_t>(bi)][static_cast<size_t>(s)] = c;
    }

    void rebuildAllCoefficients()
    {
        for (int i = 0; i < kMaxBands; ++i)
            rebuildBandCoefficients(i);
    }

    double processCascade(int bi, int ch, double x, int stages)
    {
        double y = x;
        for (int s = 0; s < stages; ++s)
        {
            const auto& k = coeffs_[static_cast<size_t>(bi)][static_cast<size_t>(s)];
            auto& st = biquadCascade_[static_cast<size_t>(bi)][static_cast<size_t>(ch * kMaxStages + s)];
            const double out = k.b0 * y + st.z1;
            st.z1 = k.b1 * y - k.a1 * out + st.z2;
            st.z2 = k.b2 * y - k.a2 * out;
            y = out;
        }
        return y;
    }
};

} // namespace SpectralSuite::SpectralQ4
