#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "dsp/PitchEngine.h"

//==============================================================================
/** Audio processor for the VoxTune pitch corrector. */
class VoxTuneAudioProcessor : public juce::AudioProcessor
{
public:
    VoxTuneAudioProcessor();
    ~VoxTuneAudioProcessor() override;

    //==========================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==========================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==========================================================================
    const juce::String getName() const override { return "VoxTune"; }

    bool acceptsMidi()  const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    //==========================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==========================================================================
    juce::AudioProcessorValueTreeState apvts;

    /** Values published by the audio thread and polled by the editor. */
    struct LiveState
    {
        std::atomic<float> detectedHz     { 0.0f };
        std::atomic<float> detectionMidi  { 0.0f };
        std::atomic<float> outMidi        { 0.0f };
        std::atomic<float> targetMidi     { 0.0f };
        std::atomic<float> confidence     { 0.0f };
        std::atomic<float> inputRms       { 0.0f };
        std::atomic<bool>  voiced         { false };
    };
    LiveState live;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    //==========================================================================
    voxtune::PitchEngine engine;
    juce::AudioParameterBool* bypassParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoxTuneAudioProcessor)
};
