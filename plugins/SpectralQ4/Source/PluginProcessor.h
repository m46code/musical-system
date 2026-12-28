#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "SpectralQ4Dsp.h"
#include "PortablePresetStore.h"

#include <mutex>

class SpectralQ4AudioProcessor : public juce::AudioProcessor
{
public:
    SpectralQ4AudioProcessor();
    ~SpectralQ4AudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SpectralQ4"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // Thread-safe DSP bridge for editor
    SpectralSuite::SpectralQ4::EqState getEqState() const;
    void setBand(int index, const SpectralSuite::SpectralQ4::BandParams& params, bool recordUndo = false);
    void setGlobals(const SpectralSuite::SpectralQ4::GlobalParams& globals, bool recordUndo = false);
    void toggleAB();
    void copyAB();
    bool isSlotA() const;
    void undo();
    void redo();
    std::vector<float> getSpectrumDb(int numPoints = 128) const;
    SpectralSuite::SpectralQ4::MeterSnapshot getMeters() const;
    double evaluateMagnitudeDb(double freqHz) const;
    double getSampleRateSafe() const;

    // Portable storage strictly in <plugin_dir>\SpectralQ4_Data\
    bool savePortablePreset(const std::string& presetName);
    bool loadPortablePreset(const std::string& presetName);
    std::vector<std::string> listPortablePresets() const;
    std::string getPortableDataDirString() const;

private:
    mutable std::mutex dspMutex_;
    SpectralSuite::SpectralQ4::SpectralQ4Dsp dsp_;
    SpectralSuite::Portable::PortablePresetStore presetStore_ { "SpectralQ4_Data" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpectralQ4AudioProcessor)
};
