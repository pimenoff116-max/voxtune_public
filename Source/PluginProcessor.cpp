#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
VoxTuneAudioProcessor::VoxTuneAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    bypassParam = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter ("bypass"));
}

VoxTuneAudioProcessor::~VoxTuneAudioProcessor()
{
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout VoxTuneAudioProcessor::createParameterLayout()
{
    juce::StringArray keys { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    int numScales = 0;
    const voxtune::ScaleInfo* scales = voxtune::getScaleTable (numScales);
    juce::StringArray scaleNames;
    for (int i = 0; i < numScales; ++i)
        scaleNames.add (scales[i].name);

    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "retune", 1 }, "Retune Speed",
        juce::NormalisableRange<float> (0.0f, 400.0f, 0.1f, 0.4f), 25.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "amount", 1 }, "Correction Amount",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "tolerance", 1 }, "Tolerance",
        juce::NormalisableRange<float> (0.0f, 50.0f, 0.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ct")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "mix", 1 }, "Mix",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "gain", 1 }, "Output Gain",
        juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    params.push_back (std::make_unique<juce::AudioParameterInt> (
        juce::ParameterID { "transpose", 1 }, "Transpose", -12, 12, 0));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "key", 1 }, "Key", keys, 0));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "scale", 1 }, "Scale", scaleNames, 1));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "bypass", 1 }, "Bypass", false));

    return { params.begin(), params.end() };
}

//==============================================================================
void VoxTuneAudioProcessor::prepareToPlay (double sampleRate, int /*samplesPerBlock*/)
{
    engine.prepare (sampleRate);
    setLatencySamples (engine.getLatencySamples());

    live.detectedHz.store (0.0f);
    live.detectionMidi.store (0.0f);
    live.outMidi.store (0.0f);
    live.targetMidi.store (0.0f);
    live.confidence.store (0.0f);
    live.inputRms.store (0.0f);
    live.voiced.store (false);
}

void VoxTuneAudioProcessor::releaseResources()
{
    engine.reset();
}

bool VoxTuneAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& mainIn  = layouts.getMainInputChannelSet();
    const auto& mainOut = layouts.getMainOutputChannelSet();

    if (mainIn != mainOut)
        return false;

    return mainOut == juce::AudioChannelSet::mono()
        || mainOut == juce::AudioChannelSet::stereo();
}

//==============================================================================
void VoxTuneAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numInputChannels  = getTotalNumInputChannels();
    const int numOutputChannels = getTotalNumOutputChannels();
    const int numSamples        = buffer.getNumSamples();

    for (int i = numInputChannels; i < numOutputChannels; ++i)
        buffer.clear (i, 0, numSamples);

    if (numInputChannels < 1 || numSamples <= 0)
        return;

    const auto fetch = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    voxtune::EngineParams p;
    p.retuneMs       = fetch ("retune");
    p.amount         = fetch ("amount") * 0.01f;
    p.toleranceCents = fetch ("tolerance");
    p.mix            = fetch ("mix") * 0.01f;
    p.gainDb         = fetch ("gain");
    p.transpose      = juce::roundToInt (fetch ("transpose"));
    p.key            = juce::roundToInt (fetch ("key"));
    p.scale          = juce::roundToInt (fetch ("scale"));
    p.bypass         = bypassParam != nullptr && bypassParam->get();

    const int numCh = juce::jmin (2, numInputChannels);
    const float* inPtrs[2]  = { buffer.getReadPointer (0), numCh > 1 ? buffer.getReadPointer (1) : nullptr };
    float*       outPtrs[2] = { buffer.getWritePointer (0), numCh > 1 ? buffer.getWritePointer (1) : nullptr };

    engine.processBlock (inPtrs, outPtrs, numCh, numSamples, p);

    const auto snap = engine.getSnapshot();
    live.detectedHz.store (snap.detectedHz);
    live.detectionMidi.store (snap.detectionMidi);
    live.outMidi.store (snap.outMidi);
    live.targetMidi.store (snap.targetMidi);
    live.confidence.store (snap.confidence);
    live.inputRms.store (snap.inputRms);
    live.voiced.store (snap.voiced);
}

//==============================================================================
juce::AudioProcessorEditor* VoxTuneAudioProcessor::createEditor()
{
    return new VoxTuneAudioProcessorEditor (*this);
}

//==============================================================================
void VoxTuneAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto state = apvts.copyState(); state.isValid())
        if (const auto xml = state.createXml())
            copyXmlToBinary (*xml, destData);
}

void VoxTuneAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (const auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VoxTuneAudioProcessor();
}
