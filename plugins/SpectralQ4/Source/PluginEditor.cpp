#include "PluginEditor.h"

#include <cmath>

using namespace SpectralSuite::Theme;
using namespace SpectralSuite::SpectralQ4;

SpectralQ4AudioProcessorEditor::SpectralQ4AudioProcessorEditor(SpectralQ4AudioProcessor& p)
    : AudioProcessorEditor(&p), processor_(p)
{
    setLookAndFeel(&lnf_);
    setSize(980, 580);
    setResizable(true, true);
    setResizeLimits(760, 440, 1600, 1000);

    // Top bar
    for (auto* b : { &undoBtn_, &redoBtn_, &abBtn_, &copyAbBtn_, &freezeBtn_, &savePresetBtn_, &loadPresetBtn_ })
        addAndMakeVisible(b);

    freezeBtn_.setClickingTogglesState(true);
    undoBtn_.onClick = [this] { processor_.undo(); syncControlsFromBand(selectedBand_); repaint(); };
    redoBtn_.onClick = [this] { processor_.redo(); syncControlsFromBand(selectedBand_); repaint(); };
    abBtn_.onClick = [this] {
        processor_.toggleAB();
        abBtn_.setButtonText(processor_.isSlotA() ? "A / b" : "a / B");
        syncControlsFromBand(selectedBand_);
        repaint();
    };
    copyAbBtn_.onClick = [this] { processor_.copyAB(); };
    freezeBtn_.onClick = [this] {
        auto g = processor_.getEqState().globals;
        g.analyzerFreeze = freezeBtn_.getToggleState();
        processor_.setGlobals(g, false);
    };
    savePresetBtn_.onClick = [this] { processor_.savePortablePreset("User_Preset_1"); };
    loadPresetBtn_.onClick = [this] {
        if (processor_.loadPortablePreset("User_Preset_1"))
        {
            syncControlsFromBand(selectedBand_);
            repaint();
        }
    };

    phaseBox_.addItemList({ "Zero Latency", "Natural Phase", "Linear Phase" }, 1);
    phaseBox_.setSelectedId(1, juce::dontSendNotification);
    phaseBox_.onChange = [this] {
        auto g = processor_.getEqState().globals;
        g.phaseMode = static_cast<PhaseMode>(phaseBox_.getSelectedItemIndex());
        processor_.setGlobals(g, true);
    };
    addAndMakeVisible(phaseBox_);

    charBox_.addItemList({ "Clean", "Subtle", "Warm" }, 1);
    charBox_.setSelectedId(1, juce::dontSendNotification);
    charBox_.onChange = [this] {
        auto g = processor_.getEqState().globals;
        g.character = static_cast<CharacterMode>(charBox_.getSelectedItemIndex());
        processor_.setGlobals(g, true);
    };
    addAndMakeVisible(charBox_);

    // Bottom inspector
    shapeBox_.addItemList({ "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut",
                            "Notch", "Band Pass", "Tilt", "Flat Tilt", "Brickwall LC", "Brickwall HC" }, 1);
    placementBox_.addItemList({ "Stereo", "Left", "Right", "Mid", "Side" }, 1);
    shapeBox_.onChange = [this] { pushBandFromControls(true); };
    placementBox_.onChange = [this] { pushBandFromControls(true); };
    addAndMakeVisible(shapeBox_);
    addAndMakeVisible(placementBox_);

    auto setupKnob = [this](juce::Slider& s, double minV, double maxV, double defV,
                            const juce::String& suffix, juce::Colour fill) {
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 18);
        s.setRange(minV, maxV, 0.01);
        s.setValue(defV, juce::dontSendNotification);
        s.setTextValueSuffix(suffix);
        s.setColour(juce::Slider::rotarySliderFillColourId, fill);
        addAndMakeVisible(s);
    };

    setupKnob(freqSlider_, 20.0, 20000.0, 420.0, " Hz", kAccentCyan);
    freqSlider_.setSkewFactorFromMidPoint(1000.0);
    setupKnob(gainSlider_, -30.0, 30.0, 0.0, " dB", kAccentCyan);
    setupKnob(qSlider_, 0.1, 20.0, 1.0, " Q", kAccentCyan);
    setupKnob(dynRangeSlider_, -30.0, 30.0, 0.0, " dB", kAccentAmber);
    setupKnob(outGainSlider_, -24.0, 12.0, 0.0, " dB", kAccentCoral);

    for (auto* s : { &freqSlider_, &gainSlider_, &qSlider_, &dynRangeSlider_ })
        s->onValueChange = [this] { pushBandFromControls(false); };

    outGainSlider_.onValueChange = [this] {
        auto g = processor_.getEqState().globals;
        g.outputGainDb = outGainSlider_.getValue();
        processor_.setGlobals(g, false);
    };

    dynToggle_.onClick = [this] { pushBandFromControls(true); };
    specToggle_.onClick = [this] { pushBandFromControls(true); };
    dynToggle_.setColour(juce::ToggleButton::tickColourId, kAccentAmber);
    specToggle_.setColour(juce::ToggleButton::tickColourId, kAccentCoral);
    addAndMakeVisible(dynToggle_);
    addAndMakeVisible(specToggle_);

    syncControlsFromBand(selectedBand_);
    startTimerHz(30);
}

SpectralQ4AudioProcessorEditor::~SpectralQ4AudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void SpectralQ4AudioProcessorEditor::timerCallback()
{
    spectrumCache_ = processor_.getSpectrumDb(128);
    repaint();
}

juce::Rectangle<float> SpectralQ4AudioProcessorEditor::getDisplayBounds() const
{
    return juce::Rectangle<float>(16.0f, 52.0f,
                                  static_cast<float>(getWidth() - 32),
                                  static_cast<float>(getHeight() - 186));
}

float SpectralQ4AudioProcessorEditor::freqToX(double freqHz, const juce::Rectangle<float>& area) const
{
    const double norm = std::log10(std::clamp(freqHz, 20.0, 20000.0) / 20.0) / 3.0;
    return area.getX() + static_cast<float>(norm) * area.getWidth();
}

double SpectralQ4AudioProcessorEditor::xToFreq(float x, const juce::Rectangle<float>& area) const
{
    const double norm = std::clamp(static_cast<double>((x - area.getX()) / std::max(1.0f, area.getWidth())), 0.0, 1.0);
    return 20.0 * std::pow(1000.0, norm);
}

float SpectralQ4AudioProcessorEditor::dbToY(double db, const juce::Rectangle<float>& area) const
{
    const double norm = (30.0 - std::clamp(db, -30.0, 30.0)) / 60.0;
    return area.getY() + static_cast<float>(norm) * area.getHeight();
}

double SpectralQ4AudioProcessorEditor::yToDb(float y, const juce::Rectangle<float>& area) const
{
    const double norm = std::clamp(static_cast<double>((y - area.getY()) / std::max(1.0f, area.getHeight())), 0.0, 1.0);
    return 30.0 - norm * 60.0;
}

void SpectralQ4AudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(kBgObsidian);

    // Header bar background
    g.setColour(kSurfaceSlate);
    g.fillRect(0, 0, getWidth(), 44);
    g.setColour(kBorderMuted);
    g.drawHorizontalLine(44, 0.0f, static_cast<float>(getWidth()));

    // Title
    g.setColour(kAccentCyan);
    g.setFont(juce::FontOptions(17.0f, juce::Font::bold));
    g.drawText("SPECTRAL Q4", 16, 10, 140, 24, juce::Justification::centredLeft);

    // EQ Analyzer Area
    const auto area = getDisplayBounds();
    g.setColour(kSurfaceSlate.darker(0.25f));
    g.fillRoundedRectangle(area, 8.0f);
    g.setColour(kBorderMuted);
    g.drawRoundedRectangle(area, 8.0f, 1.0f);

    // Frequency grid
    const double gridFreqs[] = { 30, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 16000 };
    g.setFont(juce::FontOptions(10.0f));
    for (double f : gridFreqs)
    {
        const float x = freqToX(f, area);
        g.setColour(kGridLine);
        g.drawVerticalLine(static_cast<int>(x), area.getY() + 1.0f, area.getBottom() - 1.0f);
        g.setColour(kTextMuted);
        const auto lbl = (f >= 1000.0) ? juce::String(f / 1000.0, 0) + "k" : juce::String(static_cast<int>(f));
        g.drawText(lbl, static_cast<int>(x - 16), static_cast<int>(area.getBottom() - 16), 32, 14,
                   juce::Justification::centred);
    }

    // dB grid
    const double gridDbs[] = { -24, -12, 0, 12, 24 };
    for (double db : gridDbs)
    {
        const float y = dbToY(db, area);
        g.setColour(db == 0.0 ? kBorderMuted.brighter(0.2f) : kGridLine);
        g.drawHorizontalLine(static_cast<int>(y), area.getX() + 1.0f, area.getRight() - 1.0f);
    }

    // Live FFT analyzer trace
    if (spectrumCache_.size() > 2)
    {
        juce::Path specPath;
        specPath.startNewSubPath(area.getX(), area.getBottom());
        for (size_t i = 0; i < spectrumCache_.size(); ++i)
        {
            const float normX = static_cast<float>(i) / static_cast<float>(spectrumCache_.size() - 1);
            const float x = area.getX() + normX * area.getWidth();
            const float normY = std::clamp((12.0f - spectrumCache_[i]) / 102.0f, 0.0f, 1.0f);
            const float y = area.getY() + normY * area.getHeight();
            specPath.lineTo(x, y);
        }
        specPath.lineTo(area.getRight(), area.getBottom());
        specPath.closeSubPath();
        g.setColour(kAccentCyan.withAlpha(0.11f));
        g.fillPath(specPath);
        g.setColour(kAccentCyan.withAlpha(0.45f));
        g.strokePath(specPath, juce::PathStrokeType(1.2f));
    }

    // Combined EQ response curve
    juce::Path curve;
    constexpr int kCurvePts = 180;
    for (int i = 0; i < kCurvePts; ++i)
    {
        const double norm = static_cast<double>(i) / static_cast<double>(kCurvePts - 1);
        const double f = 20.0 * std::pow(1000.0, norm);
        const float x = area.getX() + static_cast<float>(norm) * area.getWidth();
        const float y = dbToY(processor_.evaluateMagnitudeDb(f), area);
        if (i == 0) curve.startNewSubPath(x, y);
        else curve.lineTo(x, y);
    }
    g.setColour(kAccentAmber);
    g.strokePath(curve, juce::PathStrokeType(2.2f));

    // Band nodes
    const auto st = processor_.getEqState();
    for (int i = 0; i < kMaxBands; ++i)
    {
        const auto& b = st.bands[static_cast<size_t>(i)];
        if (!b.enabled) continue;

        const float bx = freqToX(b.freqHz, area);
        const float by = dbToY(b.gainDb, area);
        const bool isSel = (i == selectedBand_);
        const auto col = b.spectralEnabled ? kAccentCoral
                       : (b.dynamicEnabled ? kAccentAmber : kAccentCyan);

        if (isSel)
        {
            g.setColour(col.withAlpha(0.28f));
            g.fillEllipse(bx - 13.0f, by - 13.0f, 26.0f, 26.0f);
        }
        g.setColour(col);
        g.fillEllipse(bx - 7.0f, by - 7.0f, 14.0f, 14.0f);
        g.setColour(kBgObsidian);
        g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
        g.drawText(juce::String(i + 1), static_cast<int>(bx - 7), static_cast<int>(by - 6), 14, 12,
                   juce::Justification::centred);
    }

    // Portable data footer label
    g.setColour(kTextMuted);
    g.setFont(juce::FontOptions(10.0f));
    g.drawText("PORTABLE DATA: " + juce::String(processor_.getPortableDataDirString()),
               16, getHeight() - 20, getWidth() - 32, 16, juce::Justification::centredLeft);

    // Bottom inspector card background
    g.setColour(kSurfaceSlate);
    g.fillRoundedRectangle(16.0f, static_cast<float>(getHeight() - 124),
                           static_cast<float>(getWidth() - 32), 100.0f, 8.0f);
    g.setColour(kBorderMuted);
    g.drawRoundedRectangle(16.0f, static_cast<float>(getHeight() - 124),
                           static_cast<float>(getWidth() - 32), 100.0f, 8.0f, 1.0f);
}

void SpectralQ4AudioProcessorEditor::resized()
{
    int x = 160;
    undoBtn_.setBounds(x, 9, 54, 26); x += 60;
    redoBtn_.setBounds(x, 9, 54, 26); x += 64;
    abBtn_.setBounds(x, 9, 58, 26); x += 64;
    copyAbBtn_.setBounds(x, 9, 54, 26); x += 64;
    freezeBtn_.setBounds(x, 9, 62, 26); x += 72;
    phaseBox_.setBounds(x, 9, 120, 26); x += 126;
    charBox_.setBounds(x, 9, 92, 26);

    loadPresetBtn_.setBounds(getWidth() - 102, 9, 86, 26);
    savePresetBtn_.setBounds(getWidth() - 196, 9, 88, 26);

    const int barY = getHeight() - 114;
    shapeBox_.setBounds(28, barY + 12, 130, 26);
    placementBox_.setBounds(28, barY + 46, 130, 26);

    int kx = 176;
    freqSlider_.setBounds(kx, barY + 2, 84, 78); kx += 92;
    gainSlider_.setBounds(kx, barY + 2, 84, 78); kx += 92;
    qSlider_.setBounds(kx, barY + 2, 84, 78); kx += 92;
    dynRangeSlider_.setBounds(kx, barY + 2, 84, 78); kx += 96;

    dynToggle_.setBounds(kx, barY + 14, 100, 24);
    specToggle_.setBounds(kx, barY + 44, 100, 24);

    outGainSlider_.setBounds(getWidth() - 116, barY + 2, 84, 78);
}

void SpectralQ4AudioProcessorEditor::mouseDown(const juce::MouseEvent& e)
{
    const auto area = getDisplayBounds();
    if (!area.contains(e.position))
        return;

    const auto st = processor_.getEqState();
    for (int i = 0; i < kMaxBands; ++i)
    {
        const auto& b = st.bands[static_cast<size_t>(i)];
        if (!b.enabled) continue;
        const float dx = e.position.x - freqToX(b.freqHz, area);
        const float dy = e.position.y - dbToY(b.gainDb, area);
        if (dx * dx + dy * dy <= 16.0f * 16.0f)
        {
            selectedBand_ = i;
            draggingBand_ = i;
            syncControlsFromBand(i);
            repaint();
            return;
        }
    }
    draggingBand_ = -1;
}

void SpectralQ4AudioProcessorEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (draggingBand_ < 0)
        return;

    const auto area = getDisplayBounds();
    auto b = processor_.getEqState().bands[static_cast<size_t>(draggingBand_)];
    b.freqHz = xToFreq(e.position.x, area);
    b.gainDb = yToDb(e.position.y, area);
    processor_.setBand(draggingBand_, b, false);
    syncControlsFromBand(draggingBand_);
    repaint();
}

void SpectralQ4AudioProcessorEditor::mouseDoubleClick(const juce::MouseEvent& e)
{
    const auto area = getDisplayBounds();
    if (!area.contains(e.position))
        return;

    // Activate first free band at clicked position
    auto st = processor_.getEqState();
    for (int i = 0; i < kMaxBands; ++i)
    {
        auto& b = st.bands[static_cast<size_t>(i)];
        if (!b.enabled)
        {
            b.enabled = true;
            b.shape = FilterShape::Bell;
            b.freqHz = xToFreq(e.position.x, area);
            b.gainDb = yToDb(e.position.y, area);
            b.q = 1.0;
            processor_.setBand(i, b, true);
            selectedBand_ = i;
            syncControlsFromBand(i);
            repaint();
            return;
        }
    }
}

void SpectralQ4AudioProcessorEditor::syncControlsFromBand(int bandIdx)
{
    suppressCallbacks_ = true;
    const auto st = processor_.getEqState();
    const auto& b = st.bands[static_cast<size_t>(std::clamp(bandIdx, 0, kMaxBands - 1))];
    shapeBox_.setSelectedItemIndex(static_cast<int>(b.shape), juce::dontSendNotification);
    placementBox_.setSelectedItemIndex(static_cast<int>(b.placement), juce::dontSendNotification);
    freqSlider_.setValue(b.freqHz, juce::dontSendNotification);
    gainSlider_.setValue(b.gainDb, juce::dontSendNotification);
    qSlider_.setValue(b.q, juce::dontSendNotification);
    dynRangeSlider_.setValue(b.dynamicRangeDb, juce::dontSendNotification);
    dynToggle_.setToggleState(b.dynamicEnabled, juce::dontSendNotification);
    specToggle_.setToggleState(b.spectralEnabled, juce::dontSendNotification);
    outGainSlider_.setValue(st.globals.outputGainDb, juce::dontSendNotification);
    suppressCallbacks_ = false;
}

void SpectralQ4AudioProcessorEditor::pushBandFromControls(bool recordUndo)
{
    if (suppressCallbacks_)
        return;

    auto b = processor_.getEqState().bands[static_cast<size_t>(selectedBand_)];
    b.enabled = true;
    b.shape = static_cast<FilterShape>(std::max(0, shapeBox_.getSelectedItemIndex()));
    b.placement = static_cast<StereoPlacement>(std::max(0, placementBox_.getSelectedItemIndex()));
    b.freqHz = freqSlider_.getValue();
    b.gainDb = gainSlider_.getValue();
    b.q = qSlider_.getValue();
    b.dynamicRangeDb = dynRangeSlider_.getValue();
    b.dynamicEnabled = dynToggle_.getToggleState();
    b.spectralEnabled = specToggle_.getToggleState();
    processor_.setBand(selectedBand_, b, recordUndo);
    repaint();
}
