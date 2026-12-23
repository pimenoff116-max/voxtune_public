/*
    VoxTune - realtime monophonic pitch correction (auto-tune style)
    DSP core: no JUCE dependency, usable from the plugin and from unit tests.

    Signal flow (per sample):
      input -> ring buffer -> [YIN pitch detector on a decimated stream]
                            -> quantize to key/scale -> target ratio
                            -> smoothed ratio -> two-tap granular pitch shifter
                            -> mix with (latency compensated) dry -> gain -> output
*/
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace voxtune
{

struct EngineParams
{
    float retuneMs       = 25.0f;   // 0 = instant snap, 400 = slow glide
    float amount         = 1.0f;    // 0..1, how much of the way to the target note
    float toleranceCents = 0.0f;    // deviations smaller than this are left untouched
    float mix            = 1.0f;    // 0..1 dry/wet
    float gainDb         = 0.0f;    // output gain in dB
    int   transpose      = 0;       // semitones added to the target note
    int   key            = 0;       // 0 = C ... 11 = B
    int   scale          = 1;       // index into getScaleTable()
    bool  bypass         = false;
};

struct EngineSnapshot
{
    float detectedHz    = 0.0f;
    float detectionMidi = 0.0f;  // continuous MIDI number of detected pitch (median filtered)
    float outMidi       = 0.0f;  // continuous MIDI number of the corrected pitch
    float targetMidi    = 0.0f;  // quantized target note (incl. transpose)
    float confidence    = 0.0f;
    float inputRms      = 0.0f;
    bool  voiced        = false;
};

struct ScaleInfo
{
    const char* name;
    const int*  intervals;
    int         count;
};

/** Scale table (first entry is always chromatic, index 0). */
const ScaleInfo* getScaleTable (int& numScales);

bool  scaleContainsPitchClass (int key, int scale, int pitchClass);
float quantizeMidiToScale (float midi, int key, int scale);
inline float midiToHz (float midi) { return 440.0f * std::exp2 ((midi - 69.0f) / 12.0f); }
inline float hzToMidi (float hz)   { return 69.0f + 12.0f * std::log2 (hz / 440.0f); }

class PitchEngine
{
public:
    static constexpr int kMaxChannels = 2;

    void prepare (double sampleRate);
    void reset();

    /** Processes numSamples for numChannels (1 or 2). Inputs/outputs may alias (in-place). */
    void processBlock (const float* const* inputs, float* const* outputs,
                       int numChannels, int numSamples, const EngineParams& params);

    int getLatencySamples() const noexcept { return latencyD0_ + grainL_ / 2; }
    double getSampleRate() const noexcept  { return sr_; }
    EngineSnapshot getSnapshot() const noexcept { return snap_; }

private:
    struct Yin
    {
        void prepare (double sampleRate);
        void reset();
        bool push (float x);   // true when a new frame has been analysed
        void analyse();

        double sr = 48000.0, srA = 24000.0;
        int maxLag = 1, minLag = 1, W = 1, frameN = 2, hopA = 128;
        std::vector<float> frameRing, buf, diff, cmnd;
        int framePos = 0, hopCount = 0, decimCount = 0;
        float decimSum = 0.0f;
        float hz = 0.0f, confidence = 0.0f, rms = 0.0f;
        bool  voiced = false;
    };

    void  updateControl (const EngineParams& p);
    float readRing (int ch, double absoluteIndex) const;

    double sr_ = 48000.0;
    int    latencyD0_ = 0;
    int    grainL_ = 1;
    int    ringSize_ = 0, ringMask_ = 0;
    std::vector<float> ring_[kMaxChannels];
    int64_t written_ = 0;

    Yin yin_;

    // control-rate state
    float  ratio_ = 1.0f, targetRatio_ = 1.0f, ratioCoeff_ = 0.0f;
    double tapPhase_ = 0.0;
    float  shiftBlend_ = 0.0f, blendCoeff_ = 0.0f;
    float  gainLin_ = 1.0f, mixLin_ = 1.0f;
    float  medHist_[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    int    medCount_ = 0, medPos_ = 0;

    EngineSnapshot snap_;
};

} // namespace voxtune
