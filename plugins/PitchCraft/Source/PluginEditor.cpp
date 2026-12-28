#include "PluginEditor.h"

#include <cmath>

using namespace SpectralSuite::Theme;
using namespace SpectralSuite::PitchCraft;

PitchCraftAudioProcessorEditor::PitchCraftAudioProcessorEditor(PitchCraftAudioProcessor& p)
    : AudioProcessorEditor(&p), processor_(p)
{
    setLookAndFeel(&lnf_);
    setSize(960, 560);
    setResizable(true, true);
    setResizeLimits(760, 440, 1600, 1000);

    for (auto* b : { &undoBtn_, &redoBtn_, &autoBtn_, &savePresetBtn_, &loadPresetBtn_ })
        addAndMakeVisible(b);

    undoBtn_.onClick = [this] { processor_.undo(); syncFromProcessor(); repaint(); };
    redoBtn_.onClick = [this] { processor_.redo(); syncFromProcessor(); repaint(); };
    autoBtn_.onClick = [this] {
        auto pr = processor_.getParams();
        pr.correctionAmount = 1.0;
        pr.retuneSpeedMs = 12.0;
        pr.scaleSnap = true;
        processor_.setParams(pr, true);
        processor_.autoCorrectBlobs();
        syncFromProcessor();
        repaint();
    };
    savePresetBtn_.onClick = [this] { processor_.savePortablePreset("User_Vocal_1"); };
    loadPresetBtn_.onClick = [this] {
        if (processor_.loadPortablePreset("User_Vocal_1"))
        {
            syncFromProcessor();
            repaint();
        }
    };

    algoBox_.addItemList({ "Melodic", "Percussive", "Universal", "Polyphonic", "Sustain" }, 1);
    scaleBox_.addItemList({ "Chromatic", "Major", "Natural Minor", "Harmonic Minor",
                            "Pent. Major", "Pent. Minor", "Dorian", "Phrygian" }, 1);
    rootBox_.addItemList({ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 1);

    for (auto* cb : { &algoBox_, &scaleBox_, &rootBox_ })
    {
        cb->onChange = [this] { pushToProcessor(true); };
        addAndMakeVisible(cb);
    }

    scaleSnapBtn_.setColour(juce::ToggleButton::tickColourId, kAccentAmber);
    scaleSnapBtn_.onClick = [this] { pushToProcessor(true); };
    addAndMakeVisible(scaleSnapBtn_);

    auto setupKnob = [this](juce::Slider& s, double minV, double maxV, double defV,
                            const juce::String& suffix, juce::Colour fill) {
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 72, 18);
        s.setRange(minV, maxV, 0.01);
        s.setValue(defV, juce::dontSendNotification);
        s.setTextValueSuffix(suffix);
        s.setColour(juce::Slider::rotarySliderFillColourId, fill);
        s.onValueChange = [this] { pushToProcessor(false); };
        addAndMakeVisible(s);
    };

    setupKnob(retuneSlider_, 0.0, 250.0, 25.0, " ms", kAccentCyan);
    setupKnob(amountSlider_, 0.0, 100.0, 85.0, " %", kAccentCyan);
    setupKnob(formantSlider_, -12.0, 12.0, 0.0, " st", kBlobTerra);
    setupKnob(sibilanceSlider_, -100.0, 100.0, 0.0, " %", kAccentAmber);
    setupKnob(vibratoSlider_, 0.0, 200.0, 100.0, " %", kAccentAmber);
    setupKnob(refA4Slider_, 415.0, 466.0, 440.0, " Hz", kAccentCyan);
    setupKnob(mixSlider_, 0.0, 100.0, 100.0, " %", kAccentCoral);
    setupKnob(outGainSlider_, -24.0, 12.0, 0.0, " dB", kAccentCoral);

    syncFromProcessor();
    startTimerHz(30);
}

PitchCraftAudioProcessorEditor::~PitchCraftAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void PitchCraftAudioProcessorEditor::timerCallback()
{
    const auto t = processor_.getTelemetry();
    history_.push_back({ t.detectedMidi, t.targetMidi, t.voiced });
    while (history_.size() > 140)
        history_.pop_front();
    repaint();
}

void PitchCraftAudioProcessorEditor::paint(juce::Graphics& g)
{
    // Dark matte obsidian background (NOT light gray)
    g.fillAll(kBgObsidian);

    // Header
    g.setColour(kSurfaceSlate);
    g.fillRect(0, 0, getWidth(), 44);
    g.setColour(kBorderMuted);
    g.drawHorizontalLine(44, 0.0f, static_cast<float>(getWidth()));

    g.setColour(kBlobTerra);
    g.setFont(juce::FontOptions(17.0f, juce::Font::bold));
    g.drawText("PITCHCRAFT", 16, 10, 130, 24, juce::Justification::centredLeft);

    // Main pitch canvas
    const juce::Rectangle<float> area(16.0f, 54.0f,
                                      static_cast<float>(getWidth() - 32),
                                      static_cast<float>(getHeight() - 196));
    g.setColour(kSurfaceSlate.darker(0.25f));
    g.fillRoundedRectangle(area, 8.0f);
    g.setColour(kBorderMuted);
    g.drawRoundedRectangle(area, 8.0f, 1.0f);

    // Piano ruler (left edge) + horizontal note grid (C3..C5 = MIDI 48..72)
    constexpr double kMinMidi = 48.0;
    constexpr double kMaxMidi = 72.0;
    constexpr float kRulerW = 44.0f;
    const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    g.setFont(juce::FontOptions(10.0f));
    for (int m = static_cast<int>(kMinMidi); m <= static_cast<int>(kMaxMidi); ++m)
    {
        const float normY = static_cast<float>((kMaxMidi - m) / (kMaxMidi - kMinMidi));
        const float y = area.getY() + normY * area.getHeight();
        const int pc = m % 12;
        const bool isBlack = (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);

        g.setColour(isBlack ? kBgObsidian : kSurfaceRaise);
        g.fillRect(area.getX() + 1.0f, y - 6.0f, kRulerW, 12.0f);
        g.setColour(kGridLine);
        g.drawHorizontalLine(static_cast<int>(y), area.getX() + kRulerW, area.getRight() - 1.0f);

        if (pc == 0 || pc == 9)
        {
            const int oct = (m / 12) - 1;
            g.setColour(kTextMuted);
            g.drawText(juce::String(noteNames[pc]) + juce::String(oct),
                       static_cast<int>(area.getX() + 4), static_cast<int>(y - 6), 36, 12,
                       juce::Justification::centredLeft);
        }
    }

    // Draw YIN pitch history blobs (terracotta) and target line (cyan)
    if (!history_.empty())
    {
        const float plotX = area.getX() + kRulerW + 6.0f;
        const float plotW = std::max(10.0f, area.getWidth() - kRulerW - 14.0f);

        juce::Path targetLine;
        bool startedTarget = false;
        for (size_t i = 0; i < history_.size(); ++i)
        {
            const auto& pt = history_[i];
            if (!pt.voiced) { startedTarget = false; continue; }

            const float normX = static_cast<float>(i) / 139.0f;
            const float x = plotX + normX * plotW;

            const double detClamped = std::clamp(pt.detectedMidi, kMinMidi, kMaxMidi);
            const float dy = area.getY() + static_cast<float>((kMaxMidi - detClamped) / (kMaxMidi - kMinMidi)) * area.getHeight();
            g.setColour(kBlobTerra.withAlpha(0.75f));
            g.fillRoundedRectangle(x - 3.0f, dy - 5.0f, 7.0f, 10.0f, 3.0f);

            const double tgtClamped = std::clamp(pt.targetMidi, kMinMidi, kMaxMidi);
            const float ty = area.getY() + static_cast<float>((kMaxMidi - tgtClamped) / (kMaxMidi - kMinMidi)) * area.getHeight();
            if (!startedTarget) { targetLine.startNewSubPath(x, ty); startedTarget = true; }
            else targetLine.lineTo(x, ty);
        }
        g.setColour(kAccentCyan);
        g.strokePath(targetLine, juce::PathStrokeType(1.6f));
    }

    // Numeric telemetry overlay (top-right inside canvas)
    const auto t = processor_.getTelemetry();
    const juce::String teleText = t.voiced
        ? "YIN: " + juce::String(t.detectedHz, 1) + " Hz  |  Target: " + juce::String(t.targetHz, 1)
          + " Hz  |  Shift: " + juce::String(t.appliedShiftSemitones, 2) + " st"
        : "YIN: Waiting for voiced input...";
    g.setColour(kBgObsidian.withAlpha(0.8f));
    g.fillRoundedRectangle(area.getRight() - 320.0f, area.getY() + 8.0f, 310.0f, 24.0f, 5.0f);
    g.setColour(t.voiced ? kAccentCyan : kTextMuted);
    g.setFont(juce::FontOptions(11.0f));
    g.drawText(teleText, static_cast<int>(area.getRight() - 314), static_cast<int>(area.getY() + 10),
               298, 20, juce::Justification::centredRight);

    // Bottom sound editor card
    g.setColour(kSurfaceSlate);
    g.fillRoundedRectangle(16.0f, static_cast<float>(getHeight() - 130),
                           static_cast<float>(getWidth() - 32), 104.0f, 8.0f);
    g.setColour(kBorderMuted);
    g.drawRoundedRectangle(16.0f, static_cast<float>(getHeight() - 130),
                           static_cast<float>(getWidth() - 32), 104.0f, 8.0f, 1.0f);

    // Knob labels
    const char* labels[] = { "RETUNE", "AMOUNT", "FORMANT", "SIBILANCE", "VIBRATO", "A4 REF", "MIX", "OUT GAIN" };
    const int startX = 28;
    const int stepX = (getWidth() - 56) / 8;
    g.setColour(kTextMuted);
    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    for (int i = 0; i < 8; ++i)
        g.drawText(labels[i], startX + i * stepX, getHeight() - 125, stepX - 6, 14, juce::Justification::centred);

    // Portable data footer
    g.setColour(kTextMuted);
    g.setFont(juce::FontOptions(10.0f));
    g.drawText("PORTABLE DATA: " + juce::String(processor_.getPortableDataDirString()),
               16, getHeight() - 20, getWidth() - 32, 16, juce::Justification::centredLeft);
}

void PitchCraftAudioProcessorEditor::resized()
{
    int x = 148;
    undoBtn_.setBounds(x, 9, 52, 26); x += 58;
    redoBtn_.setBounds(x, 9, 52, 26); x += 58;
    algoBox_.setBounds(x, 9, 108, 26); x += 114;
    scaleBox_.setBounds(x, 9, 122, 26); x += 128;
    rootBox_.setBounds(x, 9, 60, 26); x += 66;
    scaleSnapBtn_.setBounds(x, 9, 98, 26); x += 102;
    autoBtn_.setBounds(x, 9, 96, 26);

    loadPresetBtn_.setBounds(getWidth() - 102, 9, 86, 26);
    savePresetBtn_.setBounds(getWidth() - 196, 9, 88, 26);

    const int startX = 28;
    const int stepX = (getWidth() - 56) / 8;
    const int ky = getHeight() - 110;
    juce::Slider* knobs[] = { &retuneSlider_, &amountSlider_, &formantSlider_, &sibilanceSlider_,
                              &vibratoSlider_, &refA4Slider_, &mixSlider_, &outGainSlider_ };
    for (int i = 0; i < 8; ++i)
        knobs[i]->setBounds(startX + i * stepX, ky, stepX - 6, 78);
}

void PitchCraftAudioProcessorEditor::syncFromProcessor()
{
    suppressCallbacks_ = true;
    const auto p = processor_.getParams();
    algoBox_.setSelectedItemIndex(static_cast<int>(p.algorithm), juce::dontSendNotification);
    scaleBox_.setSelectedItemIndex(static_cast<int>(p.scale), juce::dontSendNotification);
    rootBox_.setSelectedItemIndex(p.rootNote, juce::dontSendNotification);
    scaleSnapBtn_.setToggleState(p.scaleSnap, juce::dontSendNotification);
    retuneSlider_.setValue(p.retuneSpeedMs, juce::dontSendNotification);
    amountSlider_.setValue(p.correctionAmount * 100.0, juce::dontSendNotification);
    formantSlider_.setValue(p.formantShiftSt, juce::dontSendNotification);
    sibilanceSlider_.setValue(p.sibilantBalance * 100.0, juce::dontSendNotification);
    vibratoSlider_.setValue(p.vibratoScale * 100.0, juce::dontSendNotification);
    refA4Slider_.setValue(p.referenceA4Hz, juce::dontSendNotification);
    mixSlider_.setValue(p.mix * 100.0, juce::dontSendNotification);
    outGainSlider_.setValue(p.outputGainDb, juce::dontSendNotification);
    suppressCallbacks_ = false;
}

void PitchCraftAudioProcessorEditor::pushToProcessor(bool recordUndo)
{
    if (suppressCallbacks_)
        return;

    PitchCraftParams p;
    p.algorithm = static_cast<DetectionAlgorithm>(std::max(0, algoBox_.getSelectedItemIndex()));
    p.scale = static_cast<ScaleType>(std::max(0, scaleBox_.getSelectedItemIndex()));
    p.rootNote = std::max(0, rootBox_.getSelectedItemIndex());
    p.scaleSnap = scaleSnapBtn_.getToggleState();
    p.retuneSpeedMs = retuneSlider_.getValue();
    p.correctionAmount = amountSlider_.getValue() / 100.0;
    p.formantShiftSt = formantSlider_.getValue();
    p.sibilantBalance = sibilanceSlider_.getValue() / 100.0;
    p.vibratoScale = vibratoSlider_.getValue() / 100.0;
    p.referenceA4Hz = refA4Slider_.getValue();
    p.mix = mixSlider_.getValue() / 100.0;
    p.outputGainDb = outGainSlider_.getValue();
    processor_.setParams(p, recordUndo);
}
