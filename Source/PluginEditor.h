#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"

//==============================================================================
/** The VoxTune editor: custom-painted tuner arc, live note display, target
    scale keyboard and rotary knobs. All child widgets live in an Impl so that
    the header stays light. */
class VoxTuneAudioProcessorEditor : public juce::AudioProcessorEditor,
                                    private juce::Timer
{
public:
    explicit VoxTuneAudioProcessorEditor (VoxTuneAudioProcessor&);
    ~VoxTuneAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    struct Impl;
    std::unique_ptr<Impl> impl;
    VoxTuneAudioProcessor& processor;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoxTuneAudioProcessorEditor)
};
