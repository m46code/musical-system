#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PitchCraftDsp.h"
#include "PortablePresetStore.h"

#include <mutex>

class PitchCraftAudioProcessor : public juce::AudioProcessor
{
public:
    PitchCraftAudioProcessor();
    ~PitchCraftAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "PitchCraft"; }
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

    // Thread-safe DSP bridge
    SpectralSuite::PitchCraft::PitchCraftParams getParams() const;
    void setParams(const SpectralSuite::PitchCraft::PitchCraftParams& p, bool recordUndo = false);
    SpectralSuite::PitchCraft::PitchTelemetry getTelemetry() const;
    void autoCorrectBlobs();
    void undo();
    void redo();

    // Portable storage strictly in <plugin_dir>\PitchCraft_Data\
    bool savePortablePreset(const std::string& presetName);
    bool loadPortablePreset(const std::string& presetName);
    std::vector<std::string> listPortablePresets() const;
    std::string getPortableDataDirString() const;

private:
    mutable std::mutex dspMutex_;
    SpectralSuite::PitchCraft::PitchCraftDsp dsp_;
    SpectralSuite::Portable::PortablePresetStore presetStore_ { "PitchCraft_Data" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PitchCraftAudioProcessor)
};
