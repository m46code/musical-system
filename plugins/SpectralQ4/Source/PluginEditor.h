#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "DarkMatteLookAndFeel.h"

class SpectralQ4AudioProcessorEditor : public juce::AudioProcessorEditor,
                                       private juce::Timer
{
public:
    explicit SpectralQ4AudioProcessorEditor(SpectralQ4AudioProcessor&);
    ~SpectralQ4AudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void syncControlsFromBand(int bandIdx);
    void pushBandFromControls(bool recordUndo);

    juce::Rectangle<float> getDisplayBounds() const;
    float freqToX(double freqHz, const juce::Rectangle<float>& area) const;
    double xToFreq(float x, const juce::Rectangle<float>& area) const;
    float dbToY(double db, const juce::Rectangle<float>& area) const;
    double yToDb(float y, const juce::Rectangle<float>& area) const;

    SpectralQ4AudioProcessor& processor_;
    SpectralSuite::Theme::DarkMatteLookAndFeel lnf_;

    int selectedBand_ = 1;
    int draggingBand_ = -1;
    std::vector<float> spectrumCache_;

    // Top bar controls
    juce::TextButton undoBtn_ { "Undo" };
    juce::TextButton redoBtn_ { "Redo" };
    juce::TextButton abBtn_ { "A / B" };
    juce::TextButton copyAbBtn_ { "Copy" };
    juce::TextButton freezeBtn_ { "Freeze" };
    juce::TextButton savePresetBtn_ { "Save Preset" };
    juce::TextButton loadPresetBtn_ { "Load Preset" };
    juce::ComboBox phaseBox_;
    juce::ComboBox charBox_;

    // Bottom band inspector
    juce::ComboBox shapeBox_;
    juce::ComboBox placementBox_;
    juce::Slider freqSlider_;
    juce::Slider gainSlider_;
    juce::Slider qSlider_;
    juce::Slider dynRangeSlider_;
    juce::ToggleButton dynToggle_ { "Dynamic" };
    juce::ToggleButton specToggle_ { "Spectral" };
    juce::Slider outGainSlider_;

    bool suppressCallbacks_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpectralQ4AudioProcessorEditor)
};
