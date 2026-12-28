#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "DarkMatteLookAndFeel.h"

#include <deque>

class PitchCraftAudioProcessorEditor : public juce::AudioProcessorEditor,
                                       private juce::Timer
{
public:
    explicit PitchCraftAudioProcessorEditor(PitchCraftAudioProcessor&);
    ~PitchCraftAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void syncFromProcessor();
    void pushToProcessor(bool recordUndo);

    PitchCraftAudioProcessor& processor_;
    SpectralSuite::Theme::DarkMatteLookAndFeel lnf_;

    struct HistoryPoint
    {
        double detectedMidi = 0.0;
        double targetMidi = 0.0;
        bool voiced = false;
    };
    std::deque<HistoryPoint> history_;

    // Top bar
    juce::TextButton undoBtn_ { "Undo" };
    juce::TextButton redoBtn_ { "Redo" };
    juce::TextButton autoBtn_ { "Auto Correct" };
    juce::TextButton savePresetBtn_ { "Save Preset" };
    juce::TextButton loadPresetBtn_ { "Load Preset" };
    juce::ComboBox algoBox_;
    juce::ComboBox scaleBox_;
    juce::ComboBox rootBox_;
    juce::ToggleButton scaleSnapBtn_ { "Scale Snap" };

    // Bottom sound editor knobs
    juce::Slider retuneSlider_;
    juce::Slider amountSlider_;
    juce::Slider formantSlider_;
    juce::Slider sibilanceSlider_;
    juce::Slider vibratoSlider_;
    juce::Slider refA4Slider_;
    juce::Slider mixSlider_;
    juce::Slider outGainSlider_;

    bool suppressCallbacks_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PitchCraftAudioProcessorEditor)
};
