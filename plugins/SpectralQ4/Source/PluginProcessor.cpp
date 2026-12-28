#include "PluginProcessor.h"
#include "PluginEditor.h"

SpectralQ4AudioProcessor::SpectralQ4AudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
    // Load portable settings if present next to SpectralQ4.vst3
    const auto settings = presetStore_.loadSettings();
    if (!settings.empty())
    {
        std::lock_guard<std::mutex> lock(dspMutex_);
        dsp_.fromKeyValues(settings);
    }
}

void SpectralQ4AudioProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/)
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    dsp_.prepare(sampleRate);
}

void SpectralQ4AudioProcessor::releaseResources()
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    dsp_.reset();
}

bool SpectralQ4AudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto mainOut = layouts.getMainOutputChannelSet();
    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == mainOut;
}

void SpectralQ4AudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const auto totalNumInputChannels = getTotalNumInputChannels();
    const auto totalNumOutputChannels = getTotalNumOutputChannels();

    for (auto i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear(i, 0, buffer.getNumSamples());

    if (buffer.getNumChannels() == 0 || buffer.getNumSamples() == 0)
        return;

    float* left = buffer.getWritePointer(0);
    float* right = (buffer.getNumChannels() > 1) ? buffer.getWritePointer(1) : left;

    std::lock_guard<std::mutex> lock(dspMutex_);
    dsp_.processBlock(left, right, buffer.getNumSamples());
}

juce::AudioProcessorEditor* SpectralQ4AudioProcessor::createEditor()
{
    return new SpectralQ4AudioProcessorEditor(*this);
}

void SpectralQ4AudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    const auto kv = dsp_.toKeyValues();
    juce::ValueTree tree("SpectralQ4State");
    for (const auto& [k, v] : kv)
        tree.setProperty(juce::Identifier(k), juce::String(v), nullptr);

    if (auto xml = tree.createXml())
        copyXmlToBinary(*xml, destData);
}

void SpectralQ4AudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (!xmlState)
        return;

    const auto tree = juce::ValueTree::fromXml(*xmlState);
    if (!tree.isValid())
        return;

    std::map<std::string, std::string> kv;
    for (int i = 0; i < tree.getNumProperties(); ++i)
    {
        const auto name = tree.getPropertyName(i);
        kv[name.toString().toStdString()] = tree.getProperty(name).toString().toStdString();
    }

    std::lock_guard<std::mutex> lock(dspMutex_);
    dsp_.fromKeyValues(kv);
}

SpectralSuite::SpectralQ4::EqState SpectralQ4AudioProcessor::getEqState() const
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    return dsp_.getState();
}

void SpectralQ4AudioProcessor::setBand(int index, const SpectralSuite::SpectralQ4::BandParams& params, bool recordUndo)
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    dsp_.setBand(index, params, recordUndo);
}

void SpectralQ4AudioProcessor::setGlobals(const SpectralSuite::SpectralQ4::GlobalParams& globals, bool recordUndo)
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    dsp_.setGlobals(globals, recordUndo);
}

void SpectralQ4AudioProcessor::toggleAB()
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    dsp_.toggleAB();
}

void SpectralQ4AudioProcessor::copyAB()
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    dsp_.copyActiveToOtherSlot();
}

bool SpectralQ4AudioProcessor::isSlotA() const
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    return dsp_.isSlotA();
}

void SpectralQ4AudioProcessor::undo()
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    dsp_.undo();
}

void SpectralQ4AudioProcessor::redo()
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    dsp_.redo();
}

std::vector<float> SpectralQ4AudioProcessor::getSpectrumDb(int numPoints) const
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    return dsp_.computeSpectrumDb(numPoints);
}

SpectralSuite::SpectralQ4::MeterSnapshot SpectralQ4AudioProcessor::getMeters() const
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    return dsp_.getMeters();
}

double SpectralQ4AudioProcessor::evaluateMagnitudeDb(double freqHz) const
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    return dsp_.evaluateMagnitudeDb(freqHz);
}

double SpectralQ4AudioProcessor::getSampleRateSafe() const
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    return dsp_.sampleRate();
}

bool SpectralQ4AudioProcessor::savePortablePreset(const std::string& presetName)
{
    std::map<std::string, std::string> kv;
    {
        std::lock_guard<std::mutex> lock(dspMutex_);
        kv = dsp_.toKeyValues();
    }
    presetStore_.saveSettings(kv);
    return presetStore_.savePreset(presetName, kv);
}

bool SpectralQ4AudioProcessor::loadPortablePreset(const std::string& presetName)
{
    const auto kv = presetStore_.loadPreset(presetName);
    if (kv.empty())
        return false;
    std::lock_guard<std::mutex> lock(dspMutex_);
    dsp_.fromKeyValues(kv);
    dsp_.pushUndoState();
    return true;
}

std::vector<std::string> SpectralQ4AudioProcessor::listPortablePresets() const
{
    return presetStore_.listPresets();
}

std::string SpectralQ4AudioProcessor::getPortableDataDirString() const
{
    return presetStore_.dataDir().string();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SpectralQ4AudioProcessor();
}
