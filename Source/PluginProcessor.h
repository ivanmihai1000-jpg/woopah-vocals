#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "Dsp.h"
#include <map>

class WoopahVoxProcessor : public juce::AudioProcessor
{
public:
    WoopahVoxProcessor();
    ~WoopahVoxProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "woopah vox"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    int getMode() const { return (int) raw ("mode"); }
    float raw (const char* id) const
    {
        auto it = paramPtrs.find (id);
        return it != paramPtrs.end() ? it->second->load() : 0.0f;
    }

    // Editor meters / readouts.
    std::atomic<float> inputLevel { 0.0f };
    std::atomic<float> outputLevel { 0.0f };
    std::atomic<float> correctionCents { 0.0f };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    std::map<juce::String, std::atomic<float>*> paramPtrs;

    double sampleRate = 48000.0;

    // Tune
    woopah::PitchDetector detector;
    woopah::PitchShifter shifter;
    float targetLogRatio = 0.0f, currentLogRatio = 0.0f, shiftMix = 0.0f;
    bool voiced = false;
    float formantLp[2] = { 0, 0 };

    // Input HPF
    float hpfState[2] = { 0, 0 }, hpfPrevIn[2] = { 0, 0 };

    // Gate
    float gateEnv = 0.0f, gateGain = 0.0f;
    int gateHoldCounter = 0;

    // Sculpt (3 biquads/ch) + dyn envelope
    woopah::Biquad sculptEq[2][3];
    float sculptEnv = 0.0f;

    // De-esser
    float deessBandLp[2] = { 0, 0 }, deessBandHp[2] = { 0, 0 };
    float deessLp[2] = { 0, 0 }, deessEnv = 0.0f, deessGain = 1.0f;

    // EQ: low shelf, 4 peaks, high shelf, high cut, presence peak
    woopah::Biquad eqBands[2][8];

    // Compressor
    float compEnvelope = 0.0f;
    float multiEnv[3] = { 0, 0, 0 };
    float multiLp1[2] = { 0, 0 }, multiLp2[2] = { 0, 0 };

    // Saturation
    float satHpState[2] = { 0, 0 }, satHpPrev[2] = { 0, 0 };
    float satLp[2] = { 0, 0 };
    float crushHold[2] = { 0, 0 };
    int crushCounter = 0;

    // Harmonies
    woopah::PitchShifter harmShifters[4];
    woopah::DelayLine harmDelay[4];
    float harmLp[4] = { 0, 0, 0, 0 };
    float harmBusHp[2] = { 0, 0 }, harmBusHpPrev[2] = { 0, 0 }, harmBusLp[2] = { 0, 0 };

    // Modulation
    woopah::DelayLine modLine[2];
    float modFeedback[2] = { 0, 0 };
    float phaserState[2][4] = {};
    double modPhase = 0.0;

    // Doubler
    woopah::DelayLine doublerLine[2];
    double lfoPhase = 0.0;

    // Delay
    woopah::DelayLine delayLine[2];
    float delayLowpass[2] = { 0, 0 }, delayHighpass[2] = { 0, 0 }, delayHpPrev[2] = { 0, 0 };
    double delayModPhase = 0.0;

    // Reverb
    woopah::Reverb reverb;
    woopah::DelayLine predelayLine[2];
    float reverbLp[2] = { 0, 0 }, reverbHp[2] = { 0, 0 }, reverbHpPrev[2] = { 0, 0 };

    // Ducking / limiter envelopes
    float duckEnv = 0.0f;
    float limiterEnv = 0.0f, limiterGain = 1.0f;

    double timeSeconds = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WoopahVoxProcessor)
};
