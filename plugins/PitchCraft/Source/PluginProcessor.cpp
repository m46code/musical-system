#include "PluginProcessor.h"
#include "PluginEditor.h"

PitchCraftAudioProcessor::PitchCraftAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
    // Load portable settings strictly from <plugin_dir>\PitchCraft_Data\settings.ini
    const auto settings = presetStore_.loadSettings();
    if (!settings.empty())
    {
        std::lock_guard<std::mutex> lock(dspMutex_);
        dsp_.fromKeyValues(settings);
    }
}

void PitchCraftAudioProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/)
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    dsp_.prepare(sampleRate);
}

void PitchCraftAudioProcessor::releaseResources()
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    dsp_.reset();
}

bool PitchCraftAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto mainOut = layouts.getMainOutputChannelSet();
    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == mainOut;
}

void PitchCraftAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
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

juce::AudioProcessorEditor* PitchCraftAudioProcessor::createEditor()
{
    return new PitchCraftAudioProcessorEditor(*this);
}

void PitchCraftAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    const auto kv = dsp_.toKeyValues();
    juce::ValueTree tree("PitchCraftState");
    for (const auto& [k, v] : kv)
        tree.setProperty(juce::Identifier(k), juce::String(v), nullptr);

    if (auto xml = tree.createXml())
        copyXmlToBinary(*xml, destData);
}

void PitchCraftAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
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

SpectralSuite::PitchCraft::PitchCraftParams PitchCraftAudioProcessor::getParams() const
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    return dsp_.getParams();
}

void PitchCraftAudioProcessor::setParams(const SpectralSuite::PitchCraft::PitchCraftParams& p, bool recordUndo)
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    dsp_.setParams(p, recordUndo);
}

SpectralSuite::PitchCraft::PitchTelemetry PitchCraftAudioProcessor::getTelemetry() const
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    return dsp_.getTelemetry();
}

void PitchCraftAudioProcessor::autoCorrectBlobs()
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    dsp_.autoCorrectBlobs();
}

void PitchCraftAudioProcessor::undo()
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    dsp_.undo();
}

void PitchCraftAudioProcessor::redo()
{
    std::lock_guard<std::mutex> lock(dspMutex_);
    dsp_.redo();
}

bool PitchCraftAudioProcessor::savePortablePreset(const std::string& presetName)
{
    std::map<std::string, std::string> kv;
    {
        std::lock_guard<std::mutex> lock(dspMutex_);
        kv = dsp_.toKeyValues();
    }
    presetStore_.saveSettings(kv);
    return presetStore_.savePreset(presetName, kv);
}

bool PitchCraftAudioProcessor::loadPortablePreset(const std::string& presetName)
{
    const auto kv = presetStore_.loadPreset(presetName);
    if (kv.empty())
        return false;
    std::lock_guard<std::mutex> lock(dspMutex_);
    dsp_.fromKeyValues(kv);
    dsp_.pushUndoState();
    return true;
}

std::vector<std::string> PitchCraftAudioProcessor::listPortablePresets() const
{
    return presetStore_.listPresets();
}

std::string PitchCraftAudioProcessor::getPortableDataDirString() const
{
    return presetStore_.dataDir().string();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PitchCraftAudioProcessor();
}
