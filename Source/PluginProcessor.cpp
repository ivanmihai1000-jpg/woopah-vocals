#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

namespace
{
    float snapToScale (float midiNote, int key, int scale)
    {
        static const int majorSteps[] = { 0, 2, 4, 5, 7, 9, 11 };
        static const int minorSteps[] = { 0, 2, 3, 5, 7, 8, 10 };
        if (scale == 0)
            return std::round (midiNote);
        const int* steps = (scale == 1) ? majorSteps : minorSteps;
        float best = std::round (midiNote);
        float bestDist = 1.0e9f;
        const int centre = (int) std::round (midiNote);
        for (int candidate = centre - 12; candidate <= centre + 12; ++candidate)
        {
            int pc = (candidate - key) % 12;
            if (pc < 0) pc += 12;
            bool allowed = false;
            for (int i = 0; i < 7; ++i)
                if (steps[i] == pc) { allowed = true; break; }
            if (! allowed) continue;
            const float dist = std::abs ((float) candidate - midiNote);
            if (dist < bestDist) { bestDist = dist; best = (float) candidate; }
        }
        return best;
    }

    float onePoleCoeff (float freq, double sr)
    {
        return 1.0f - (float) std::exp (-6.28318530718 * freq / sr);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout WoopahVoxProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> params;

    auto pct = [&] (const char* id, const char* name, float def)
    {
        params.push_back (std::make_unique<AudioParameterFloat> (
            ParameterID { id, 1 }, name,
            NormalisableRange<float> (0.0f, 100.0f, 0.1f), def));
    };
    auto range = [&] (const char* id, const char* name,
                      float lo, float hi, float step, float def)
    {
        params.push_back (std::make_unique<AudioParameterFloat> (
            ParameterID { id, 1 }, name,
            NormalisableRange<float> (lo, hi, step), def));
    };
    auto choice = [&] (const char* id, const char* name,
                       StringArray items, int def)
    {
        params.push_back (std::make_unique<AudioParameterChoice> (
            ParameterID { id, 1 }, name, items, def));
    };
    auto toggle = [&] (const char* id, const char* name, bool def)
    {
        params.push_back (std::make_unique<AudioParameterBool> (
            ParameterID { id, 1 }, name, def));
    };

    // ---- Global -----------------------------------------------------------
    choice ("mode", "Mode", { "Trap / Clean", "Scream" }, 0);
    choice ("key", "Root",
            { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0);
    choice ("scale", "Scale", { "Chromatic", "Major", "Minor" }, 0);
    pct ("inputGain", "Input Gain", 50.0f);    // 50 % = 0 dB, +/-24 dB span
    pct ("outputGain", "Output Gain", 65.0f);  // 50 % = 0 dB, +/-24 dB span
    choice ("inputMode", "Input Mode", { "Mono", "Stereo" }, 0);
    choice ("monitoring", "Monitoring", { "Tracking", "Mixing" }, 1);
    range ("limiterThresh", "Limiter Threshold", -12.0f, 0.0f, 0.1f, -1.0f);

    // ---- Correction: Tune --------------------------------------------------
    toggle ("tuneOn", "Tune On", true);
    pct ("autotune", "Tune Attack / Amount", 85.0f);
    pct ("retune", "Retune Speed", 70.0f);
    pct ("tolerance", "Tune Tolerance", 20.0f);
    pct ("humanize", "Tune Humanize", 10.0f);
    range ("pitchShift", "Pitch Shift", -12.0f, 12.0f, 1.0f, 0.0f);
    range ("formantShift", "Formant Shift", -12.0f, 12.0f, 0.1f, 0.0f);
    toggle ("retuneOn", "Retune On", true);

    // ---- Correction: Gate --------------------------------------------------
    toggle ("gateOn", "Gate On", true);
    range ("gateOpen", "Gate Opening", -70.0f, 0.0f, 0.1f, -48.0f);
    range ("gateClose", "Gate Closing", -80.0f, 0.0f, 0.1f, -56.0f);
    range ("gateHold", "Gate Hold Time", 0.0f, 500.0f, 1.0f, 60.0f);

    // ---- Correction: Sculpt ------------------------------------------------
    toggle ("sculptOn", "Sculpt On", true);
    choice ("sculptCurve", "Sculpt Target",
            { "Balanced", "Bright", "Warm", "Scooped", "Aggressive" }, 0);
    pct ("sculptAmount", "Sculpt EQ Amount", 50.0f);
    pct ("sculptTilt", "Sculpt Tilt", 50.0f); // 50 % = flat
    pct ("sculptDyn", "Sculpt Dyn", 30.0f);
    range ("sculptOutput", "Sculpt Output", -12.0f, 12.0f, 0.1f, 0.0f);

    // ---- Correction: De-Esser ----------------------------------------------
    toggle ("deessOn", "De-Esser On", true);
    pct ("deessAmount", "De-Esser Amount", 40.0f);
    choice ("deessIntensity", "De-Esser Intensity",
            { "Soft", "Medium", "Hard" }, 1);
    range ("deessLow", "De-Esser Low Cut", 1000.0f, 10000.0f, 10.0f, 4000.0f);
    range ("deessHigh", "De-Esser High Cut", 4000.0f, 18000.0f, 10.0f, 10000.0f);

    // ---- Correction: EQ ------------------------------------------------------
    toggle ("eqOn", "EQ On", true);
    struct Band { const char* id; const char* name; float freq; };
    const Band bands[] = {
        { "eqLow",   "Low Shelf",  100.0f },
        { "eqPeak1", "Peak 1",     250.0f },
        { "eqPeak2", "Peak 2",     800.0f },
        { "eqPeak3", "Peak 3",     2500.0f },
        { "eqPeak4", "Peak 4",     6000.0f },
        { "eqHigh",  "High Shelf", 10000.0f },
    };
    for (const auto& b : bands)
    {
        range ((String (b.id) + "Freq").toRawUTF8(),
               (String (b.name) + " Frequency").toRawUTF8(),
               20.0f, 20000.0f, 1.0f, b.freq);
        range ((String (b.id) + "Gain").toRawUTF8(),
               (String (b.name) + " Gain").toRawUTF8(),
               -18.0f, 18.0f, 0.1f, 0.0f);
        range ((String (b.id) + "Q").toRawUTF8(),
               (String (b.name) + " Q").toRawUTF8(),
               0.3f, 8.0f, 0.01f, 0.9f);
    }
    range ("eqHighCut", "EQ High Cut", 1000.0f, 20000.0f, 10.0f, 18000.0f);
    pct ("eqGainScale", "EQ Gain Scale", 100.0f);
    range ("eqOutput", "EQ Output", -12.0f, 12.0f, 0.1f, 0.0f);
    pct ("presence", "Presence", 60.0f); // 50 % = 0 dB, +/-12 dB span

    // ---- Correction: Compressor ---------------------------------------------
    toggle ("compOn", "Compressor On", true);
    choice ("compType", "Compressor Type", { "Tube", "Stress", "Multi" }, 0);
    pct ("comp", "Compression", 55.0f);
    range ("compRatio", "Compressor Ratio", 1.0f, 20.0f, 0.1f, 4.0f);
    pct ("compTime", "Compressor Time", 50.0f);
    range ("compOutput", "Compressor Output", -12.0f, 12.0f, 0.1f, 0.0f);

    // ---- Correction: Saturation ----------------------------------------------
    toggle ("satOn", "Saturation On", true);
    choice ("satType", "Saturation Type", { "Tape", "Tube", "Digital" }, 0);
    pct ("drive", "Saturation Gain", 20.0f);
    range ("satLowCut", "Saturation Low Cut", 20.0f, 1000.0f, 1.0f, 100.0f);
    pct ("satMix", "Saturation Mix", 100.0f);
    range ("satOutput", "Saturation Output", -12.0f, 12.0f, 0.1f, 0.0f);

    // ---- Harmonies -------------------------------------------------------------
    toggle ("harmOn", "Harmonies On", true);
    for (int i = 1; i <= 4; ++i)
    {
        const String p = "harm" + String (i);
        const String n = "Harmony " + String (i);
        toggle ((p + "On").toRawUTF8(), (n + " On").toRawUTF8(), false);
        range ((p + "Interval").toRawUTF8(), (n + " Interval").toRawUTF8(),
               -12.0f, 12.0f, 1.0f, i == 1 ? -12.0f : (i == 2 ? 7.0f : (i == 3 ? 12.0f : -5.0f)));
        pct ((p + "Level").toRawUTF8(), (n + " Level").toRawUTF8(), 40.0f);
        pct ((p + "Width").toRawUTF8(), (n + " Width").toRawUTF8(), 70.0f);
        pct ((p + "Formant").toRawUTF8(), (n + " Formant").toRawUTF8(), 50.0f);
    }
    pct ("harmLevel", "Harmonies Global Level", 70.0f);
    pct ("harmWidth", "Harmonies Global Width", 70.0f);
    pct ("harmRandPitch", "Harmonies Randomize Pitch", 10.0f);
    pct ("harmRandTime", "Harmonies Randomize Time", 10.0f);
    range ("harmLowCut", "Harmonies Low Cut", 20.0f, 1000.0f, 1.0f, 100.0f);
    range ("harmHighCut", "Harmonies High Cut", 1000.0f, 20000.0f, 10.0f, 12000.0f);

    // ---- Post FX: Delay ---------------------------------------------------------
    toggle ("delayOn", "Delay On", true);
    choice ("delayType", "Delay Type",
            { "Analog", "Circular", "Tape", "Digital" }, 0);
    range ("delayTime", "Delay Time", 50.0f, 1500.0f, 1.0f, 375.0f);
    pct ("delayFeedback", "Delay Feedback", 35.0f);
    pct ("delayMod", "Delay Mod", 20.0f);
    pct ("delayDrive", "Delay Drive", 20.0f);
    pct ("delayWidth", "Delay Width", 50.0f);
    range ("delayLowCut", "Delay Low Cut", 20.0f, 1000.0f, 1.0f, 100.0f);
    range ("delayHighCut", "Delay High Cut", 1000.0f, 20000.0f, 10.0f, 8000.0f);
    pct ("delayMix", "Delay Mix", 30.0f);
    pct ("delayDuck", "Delay Duck", 30.0f);

    // ---- Post FX: Reverb ---------------------------------------------------------
    toggle ("reverbOn", "Reverb On", true);
    choice ("reverbType", "Reverb Type", { "Hall", "Plate", "Ambience" }, 0);
    range ("reverbPredelay", "Reverb Pre-Delay", 0.0f, 200.0f, 1.0f, 20.0f);
    pct ("reverbDecay", "Reverb Decay", 60.0f);
    pct ("reverbSize", "Reverb Size", 60.0f);
    range ("reverbLowCut", "Reverb Low Cut", 20.0f, 1000.0f, 1.0f, 100.0f);
    range ("reverbHighCut", "Reverb High Cut", 1000.0f, 20000.0f, 10.0f, 10000.0f);
    pct ("reverbMix", "Reverb Mix", 40.0f);
    pct ("reverbDuck", "Reverb Duck", 20.0f);

    // ---- Post FX: Modulation ------------------------------------------------------
    toggle ("modOn", "Modulation On", false);
    choice ("modType", "Modulation Type", { "Chorus", "Flanger", "Phaser" }, 0);
    range ("modRate", "Modulation Rate", 0.05f, 8.0f, 0.01f, 0.5f);
    pct ("modDepth", "Modulation Depth", 40.0f);
    pct ("modWidth", "Modulation Width", 60.0f);
    pct ("modMix", "Modulation Mix", 25.0f);

    // ---- Post FX: Doubler -----------------------------------------------------------
    toggle ("doublerOn", "Doubler On", true);
    pct ("doublerSpread", "Doubler Spread", 50.0f);
    pct ("doubler", "Doubler Level", 35.0f);

    return { params.begin(), params.end() };
}

WoopahVoxProcessor::WoopahVoxProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createLayout())
{
    for (auto* param : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
            paramPtrs[ranged->getParameterID()] =
                apvts.getRawParameterValue (ranged->getParameterID());
}

bool WoopahVoxProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo())
        return false;
    return in == juce::AudioChannelSet::stereo()
        || in == juce::AudioChannelSet::mono();
}

void WoopahVoxProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    detector.prepare (sr);
    shifter.prepare (sr);
    reverb.prepare (sr);
    for (int ch = 0; ch < 2; ++ch)
    {
        doublerLine[ch].prepare ((int) (sr * 0.1));
        delayLine[ch].prepare ((int) (sr * 2.0));
        modLine[ch].prepare ((int) (sr * 0.1));
        predelayLine[ch].prepare ((int) (sr * 0.3));
        for (auto& b : sculptEq[ch]) b.reset();
        for (auto& b : eqBands[ch]) b.reset();
    }
    for (int i = 0; i < 4; ++i)
    {
        harmShifters[i].prepare (sr);
        harmDelay[i].prepare ((int) (sr * 0.1));
        harmLp[i] = 0.0f;
    }
    targetLogRatio = currentLogRatio = shiftMix = 0.0f;
    voiced = false;
    gateEnv = gateGain = 0.0f;
    gateHoldCounter = 0;
    compEnvelope = 0.0f;
    duckEnv = 0.0f;
    limiterEnv = 0.0f;
    limiterGain = 1.0f;
    timeSeconds = 0.0;
}

void WoopahVoxProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                       juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0 || buffer.getNumChannels() < 2)
        return;

    float* dataL = buffer.getWritePointer (0);
    float* dataR = buffer.getWritePointer (1);
    const float* inL = buffer.getReadPointer (0);
    const float* inR = (getTotalNumInputChannels() > 1)
                           ? buffer.getReadPointer (1) : inL;

    // ---- Global / mode character -------------------------------------------
    const bool scream = raw ("mode") > 0.5f;
    const bool tracking = raw ("monitoring") < 0.5f;
    const bool monoInput = raw ("inputMode") < 0.5f;
    auto pctGainDb = [] (float pctVal, float spanDb)
    {
        return juce::Decibels::decibelsToGain ((pctVal - 50.0f) / 50.0f * spanDb);
    };
    const float inputGain = pctGainDb (raw ("inputGain"), 24.0f)
                            * (scream ? 1.26f : 1.0f);   // +2 dB in Scream
    const float outputGain = pctGainDb (raw ("outputGain"), 24.0f);
    const float limiterThresh = juce::Decibels::decibelsToGain (raw ("limiterThresh"));

    // ---- Tune ---------------------------------------------------------------
    const bool tuneOn = raw ("tuneOn") > 0.5f;
    const bool retuneOn = raw ("retuneOn") > 0.5f;
    const float autotuneAmt = tuneOn && retuneOn
        ? (raw ("autotune") / 100.0f) * (scream ? 0.35f : 1.0f) : 0.0f;
    const float retuneSpeed = (raw ("retune") / 100.0f) * (scream ? 0.5f : 1.0f);
    const float toleranceCents = raw ("tolerance") * 0.5f;      // 0..50 cents
    const float humanizeCents = raw ("humanize") * 0.25f;       // 0..25 cents
    const float pitchShiftSt = tuneOn ? raw ("pitchShift") : 0.0f;
    const float formantSt = tuneOn ? raw ("formantShift") : 0.0f;
    const int key = (int) raw ("key");
    const int scale = (int) raw ("scale");
    const double tau = 0.400 * std::pow (0.010, (double) retuneSpeed);
    const float ratioCoeff = (float) (1.0 - std::exp (-1.0 / (tau * sampleRate)));
    const float mixCoeff = (float) (1.0 - std::exp (-1.0 / (0.020 * sampleRate)));

    // ---- Gate -----------------------------------------------------------------
    const bool gateOn = raw ("gateOn") > 0.5f;
    const float gateOpenLin = juce::Decibels::decibelsToGain (raw ("gateOpen"));
    const float gateCloseLin = juce::Decibels::decibelsToGain (
        std::min (raw ("gateClose"), raw ("gateOpen")));
    const int gateHoldSamples = (int) (raw ("gateHold") * 0.001 * sampleRate);

    // ---- Sculpt -----------------------------------------------------------------
    const bool sculptOn = raw ("sculptOn") > 0.5f;
    {
        // Target curves: low-shelf / mid-peak / high-shelf gains in dB.
        static const float curves[5][3] = {
            {  1.0f, -1.0f,  2.0f },  // Balanced
            { -1.0f,  0.0f,  5.0f },  // Bright
            {  3.0f,  1.0f, -2.0f },  // Warm
            {  3.0f, -4.0f,  3.0f },  // Scooped
            {  2.0f,  3.0f,  5.0f },  // Aggressive
        };
        const int curve = juce::jlimit (0, 4, (int) raw ("sculptCurve"));
        const float amt = (raw ("sculptAmount") / 100.0f) * (scream ? 1.2f : 1.0f);
        const float tilt = (raw ("sculptTilt") - 50.0f) / 50.0f; // -1..1
        const float dyn = raw ("sculptDyn") / 100.0f;
        // Dyn approximation: loud passages pull the top band back.
        const float dynCut = dyn * woopah::clampf (sculptEnv * 2.0f, 0.0f, 1.0f) * 4.0f;
        for (int ch = 0; ch < 2; ++ch)
        {
            sculptEq[ch][0].setLowShelf (sampleRate, 200.0f, 0.7f,
                                         (curves[curve][0] - tilt * 3.0f) * amt);
            sculptEq[ch][1].setPeaking (sampleRate, 1000.0f, 0.9f,
                                        curves[curve][1] * amt);
            sculptEq[ch][2].setHighShelf (sampleRate, 5000.0f, 0.7f,
                                          (curves[curve][2] + tilt * 3.0f) * amt - dynCut);
        }
    }
    const float sculptGain = juce::Decibels::decibelsToGain (raw ("sculptOutput"));

    // ---- De-esser ----------------------------------------------------------------
    const bool deessOn = raw ("deessOn") > 0.5f;
    const float deessAmt = (raw ("deessAmount") / 100.0f) * (scream ? 0.7f : 1.0f);
    const float deessRatio = raw ("deessIntensity") < 0.5f ? 2.0f
                             : (raw ("deessIntensity") < 1.5f ? 4.0f : 8.0f);
    const float deessLowC = onePoleCoeff (raw ("deessLow"), sampleRate);
    const float deessHighC = onePoleCoeff (
        std::max (raw ("deessHigh"), raw ("deessLow") + 500.0f), sampleRate);
    const float deessSplitC = onePoleCoeff (5000.0f, sampleRate);

    // ---- EQ ------------------------------------------------------------------------
    const bool eqOn = raw ("eqOn") > 0.5f;
    if (eqOn)
    {
        const char* ids[6] = { "eqLow", "eqPeak1", "eqPeak2",
                               "eqPeak3", "eqPeak4", "eqHigh" };
        const float gainScale = raw ("eqGainScale") / 100.0f;
        for (int ch = 0; ch < 2; ++ch)
        {
            for (int b = 0; b < 6; ++b)
            {
                const float freq = woopah::clampf (
                    raw ((juce::String (ids[b]) + "Freq").toRawUTF8()),
                    20.0f, (float) sampleRate * 0.45f);
                const float gain = raw ((juce::String (ids[b]) + "Gain").toRawUTF8())
                                   * gainScale;
                const float q = raw ((juce::String (ids[b]) + "Q").toRawUTF8());
                if (b == 0)      eqBands[ch][b].setLowShelf (sampleRate, freq, q, gain);
                else if (b == 5) eqBands[ch][b].setHighShelf (sampleRate, freq, q, gain);
                else             eqBands[ch][b].setPeaking (sampleRate, freq, q, gain);
            }
            eqBands[ch][6].setLowPass (sampleRate,
                woopah::clampf (raw ("eqHighCut"), 1000.0f, (float) sampleRate * 0.45f),
                0.707f);
            const float presenceDb = (raw ("presence") - 50.0f) / 50.0f * 12.0f
                                     + (scream ? 3.0f : 1.0f);
            eqBands[ch][7].setPeaking (sampleRate, 4200.0f, 0.9f, presenceDb);
        }
    }
    const float eqGain = juce::Decibels::decibelsToGain (raw ("eqOutput"));

    // ---- Compressor ------------------------------------------------------------------
    const bool compOn = raw ("compOn") > 0.5f;
    const int compType = (int) raw ("compType"); // 0 Tube, 1 Stress, 2 Multi
    const float compAmt = woopah::clampf (
        (raw ("comp") / 100.0f) * (scream ? 1.5f : 0.9f)
        + (scream ? 0.08f : 0.0f), 0.0f, 1.0f);
    const float compRatio = std::max (1.0f, raw ("compRatio")
                                      * (compType == 1 ? 1.6f : 1.0f));
    const float timeScale = 0.25f + (raw ("compTime") / 100.0f) * 3.0f;
    const float compAttack = (float) std::exp (
        -1.0 / ((compType == 1 ? 0.001 : 0.010) * timeScale * sampleRate));
    const float compRelease = (float) std::exp (
        -1.0 / ((compType == 1 ? 0.060 : 0.180) * timeScale * sampleRate));
    const float compThresholdDb = -6.0f - compAmt * 24.0f;
    const float compMakeup = juce::Decibels::decibelsToGain (
        compAmt * 6.0f + raw ("compOutput"));

    // ---- Saturation ---------------------------------------------------------------------
    const bool satOn = raw ("satOn") > 0.5f;
    const int satType = (int) raw ("satType"); // 0 Tape, 1 Tube, 2 Digital
    const float driveAmt = woopah::clampf (
        (raw ("drive") / 100.0f) * (scream ? 2.0f : 0.7f)
        + (scream ? 0.20f : 0.0f), 0.0f, 1.0f);
    const float satMix = raw ("satMix") / 100.0f;
    const float satGain = juce::Decibels::decibelsToGain (raw ("satOutput"));
    const float satHpCoeff = (float) std::exp (
        -6.28318530718 * raw ("satLowCut") / sampleRate);
    const float satPre = 1.0f + driveAmt * 9.0f;
    const int crushFactor = 1 + (int) (driveAmt * 24.0f);
    const float crushSteps = std::pow (2.0f, 16.0f - driveAmt * 12.0f);

    // ---- Harmonies -----------------------------------------------------------------------
    const bool harmOn = raw ("harmOn") > 0.5f && ! tracking;
    struct Voice { bool on; float ratio; float level; float width; float formant; };
    Voice voices[4];
    const float harmLevel = raw ("harmLevel") / 100.0f;
    const float harmWidth = raw ("harmWidth") / 100.0f;
    const float randPitchCents = raw ("harmRandPitch") * 0.3f;  // 0..30 cents
    const float randTimeMs = raw ("harmRandTime") * 0.08f;      // 0..8 ms
    for (int i = 0; i < 4; ++i)
    {
        const juce::String p = "harm" + juce::String (i + 1);
        voices[i].on = harmOn && raw ((p + "On").toRawUTF8()) > 0.5f;
        const float driftCents = randPitchCents
            * (float) std::sin (timeSeconds * (0.7 + 0.23 * i) + i * 1.7);
        voices[i].ratio = std::pow (2.0f,
            (raw ((p + "Interval").toRawUTF8()) + driftCents / 100.0f) / 12.0f);
        voices[i].level = raw ((p + "Level").toRawUTF8()) / 100.0f * harmLevel;
        voices[i].width = raw ((p + "Width").toRawUTF8()) / 100.0f * harmWidth;
        voices[i].formant = (raw ((p + "Formant").toRawUTF8()) - 50.0f) / 50.0f;
    }
    const float harmHpCoeff = (float) std::exp (
        -6.28318530718 * raw ("harmLowCut") / sampleRate);
    const float harmLpC = onePoleCoeff (raw ("harmHighCut"), sampleRate);

    // ---- Post: modulation ------------------------------------------------------------------
    const bool modOn = raw ("modOn") > 0.5f && ! tracking;
    const int modType = (int) raw ("modType"); // 0 Chorus, 1 Flanger, 2 Phaser
    const float modRate = raw ("modRate");
    const float modDepth = raw ("modDepth") / 100.0f;
    const float modWidth = raw ("modWidth") / 100.0f;
    const float modMix = raw ("modMix") / 100.0f * 0.7f;

    // ---- Post: doubler -----------------------------------------------------------------------
    const bool doublerOn = raw ("doublerOn") > 0.5f && ! tracking;
    const float doublerAmt = woopah::clampf (
        raw ("doubler") / 100.0f + (scream ? 0.15f : 0.0f), 0.0f, 1.0f);
    const float spread = 0.4f + (raw ("doublerSpread") / 100.0f) * 1.4f;
    const float doublerBaseL = (float) (sampleRate * 0.012 * spread);
    const float doublerBaseR = (float) (sampleRate * 0.019 * spread);

    // ---- Post: delay ----------------------------------------------------------------------------
    const bool delayOn = raw ("delayOn") > 0.5f;
    const int delayType = (int) raw ("delayType"); // Analog/Circular/Tape/Digital
    const float delaySamples = (float) (sampleRate * raw ("delayTime") / 1000.0);
    const float delayFeedback = woopah::clampf (
        raw ("delayFeedback") / 100.0f * 0.85f, 0.0f, 0.85f);
    const float delayModAmt = raw ("delayMod") / 100.0f
                              * (delayType == 2 ? 1.6f : 1.0f);
    const float delayDriveAmt = raw ("delayDrive") / 100.0f
                                * (delayType == 3 ? 0.3f : 1.0f);
    const float delayWidth = raw ("delayWidth") / 100.0f;
    const float delayMixAmt = raw ("delayMix") / 100.0f * 0.6f
                              * (scream ? 0.75f : 1.0f) * (tracking ? 0.5f : 1.0f);
    const float delayDuckAmt = raw ("delayDuck") / 100.0f;
    const float delayLpC = onePoleCoeff (
        raw ("delayHighCut") * (delayType == 0 ? 0.45f : 1.0f), sampleRate);
    const float delayHpCoeff = (float) std::exp (
        -6.28318530718 * raw ("delayLowCut") / sampleRate);

    // ---- Post: reverb ------------------------------------------------------------------------------
    const bool reverbOn = raw ("reverbOn") > 0.5f;
    const int reverbType = (int) raw ("reverbType"); // Hall/Plate/Ambience
    const float predelaySamples = std::max (1.0f,
        (float) (sampleRate * raw ("reverbPredelay") / 1000.0));
    float reverbFeedback = 0.45f + (raw ("reverbDecay") / 100.0f) * 0.47f;
    float reverbDamping = 0.35f;
    float reverbSize = 0.5f + (raw ("reverbSize") / 100.0f) * 1.1f;
    if (reverbType == 1) { reverbDamping = 0.15f; reverbFeedback *= 0.92f; }
    if (reverbType == 2) { reverbFeedback *= 0.65f; reverbSize *= 0.55f; }
    reverbFeedback = woopah::clampf (reverbFeedback, 0.0f, 0.92f);
    const float reverbMixAmt = raw ("reverbMix") / 100.0f * 0.7f
                               * (tracking ? 0.5f : 1.0f);
    const float reverbDuckAmt = raw ("reverbDuck") / 100.0f;
    const float reverbLpC = onePoleCoeff (raw ("reverbHighCut"), sampleRate);
    const float reverbHpCoeff = (float) std::exp (
        -6.28318530718 * raw ("reverbLowCut") / sampleRate);

    const float hpfCoeff = (float) std::exp (
        -6.28318530718 * (scream ? 120.0 : 80.0) / sampleRate);
    const float duckAttack = (float) std::exp (-1.0 / (0.005 * sampleRate));
    const float duckRelease = (float) std::exp (-1.0 / (0.250 * sampleRate));
    const float formantLpC = onePoleCoeff (
        woopah::clampf (4000.0f * std::pow (2.0f, formantSt / 12.0f),
                        500.0f, 16000.0f), sampleRate);

    float blockInPeak = 0.0f, blockOutPeak = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        float l = inL[i];
        float r = monoInput ? inL[i] : inR[i];
        blockInPeak = std::max (blockInPeak, std::max (std::abs (l), std::abs (r)));
        l *= inputGain;
        r *= inputGain;

        // Input high-pass.
        {
            const float ins[2] = { l, r };
            float outs[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                hpfState[ch] = hpfCoeff * (hpfState[ch] + ins[ch] - hpfPrevIn[ch]);
                hpfPrevIn[ch] = ins[ch];
                outs[ch] = hpfState[ch];
            }
            l = outs[0]; r = outs[1];
        }

        // ---- Tune ----------------------------------------------------------------
        if (detector.push ((l + r) * 0.5f))
        {
            voiced = detector.frequency > 0.0f && detector.confidence > 0.55f;
            if (voiced && autotuneAmt > 0.001f)
            {
                const float midi = 69.0f + 12.0f
                    * std::log2 (detector.frequency / 440.0f);
                const float target = snapToScale (midi, key, scale);
                float correctionSt = target - midi;
                // Tolerance deadband.
                const float tolSt = toleranceCents / 100.0f;
                if (std::abs (correctionSt) < tolSt)
                    correctionSt *= std::abs (correctionSt)
                                    / std::max (tolSt, 0.001f);
                correctionSt = woopah::clampf (correctionSt, -4.0f, 4.0f);
                targetLogRatio = correctionSt * autotuneAmt / 12.0f;
                correctionCents.store (correctionSt * autotuneAmt * 100.0f);
            }
            else
            {
                targetLogRatio = 0.0f;
                if (! voiced) correctionCents.store (0.0f);
            }
        }
        currentLogRatio += (targetLogRatio - currentLogRatio) * ratioCoeff;
        const float humanizeSt = humanizeCents / 100.0f
            * (float) (0.6 * std::sin (timeSeconds * 5.1)
                       + 0.4 * std::sin (timeSeconds * 8.7 + 1.3));
        const float totalRatio = std::pow (2.0f, currentLogRatio
                                           + (pitchShiftSt + humanizeSt) / 12.0f);
        const float mixTarget = tuneOn
            && ((voiced && autotuneAmt > 0.01f) || std::abs (pitchShiftSt) > 0.01f)
            ? woopah::clampf (std::max (autotuneAmt * 1.3f,
                                        std::abs (pitchShiftSt) > 0.01f ? 1.0f : 0.0f),
                              0.0f, 1.0f)
            : 0.0f;
        shiftMix += (mixTarget - shiftMix) * mixCoeff;
        {
            float shiftedL, shiftedR;
            shifter.process (l, r, totalRatio, shiftedL, shiftedR);
            l = l * (1.0f - shiftMix) + shiftedL * shiftMix;
            r = r * (1.0f - shiftMix) + shiftedR * shiftMix;
        }
        // Formant approximation: spectral tilt via low-pass blend.
        if (std::abs (formantSt) > 0.05f)
        {
            formantLp[0] += formantLpC * (l - formantLp[0]);
            formantLp[1] += formantLpC * (r - formantLp[1]);
            const float amt = woopah::clampf (std::abs (formantSt) / 12.0f, 0.0f, 0.8f);
            if (formantSt > 0.0f) // brighter: emphasise HF
            {
                l += (l - formantLp[0]) * amt;
                r += (r - formantLp[1]) * amt;
            }
            else                  // darker: blend toward LP
            {
                l = l * (1.0f - amt) + formantLp[0] * amt;
                r = r * (1.0f - amt) + formantLp[1] * amt;
            }
        }

        // ---- Gate ------------------------------------------------------------------
        if (gateOn)
        {
            const float peak = std::max (std::abs (l), std::abs (r));
            const float envCoeff = peak > gateEnv ? 0.5f : 0.999f;
            gateEnv = envCoeff * gateEnv + (1.0f - envCoeff) * peak;
            bool open = gateGain > 0.5f;
            if (gateEnv > gateOpenLin) { open = true; gateHoldCounter = gateHoldSamples; }
            else if (gateEnv < gateCloseLin && gateHoldCounter <= 0) open = false;
            if (gateHoldCounter > 0) --gateHoldCounter;
            const float target = open ? 1.0f : 0.0f;
            const float coeff = target > gateGain ? 0.02f : 0.002f; // fast open, slower close
            gateGain += (target - gateGain) * coeff * (float) (48000.0 / sampleRate) * 10.0f;
            gateGain = woopah::clampf (gateGain, 0.0f, 1.0f);
            l *= gateGain;
            r *= gateGain;
        }

        // ---- Sculpt ------------------------------------------------------------------
        if (sculptOn)
        {
            sculptEnv += 0.001f * (std::max (std::abs (l), std::abs (r)) - sculptEnv);
            for (int b = 0; b < 3; ++b)
            {
                l = sculptEq[0][b].process (l);
                r = sculptEq[1][b].process (r);
            }
            l *= sculptGain;
            r *= sculptGain;
        }

        // ---- De-esser ------------------------------------------------------------------
        if (deessOn && deessAmt > 0.001f)
        {
            const float mono = (l + r) * 0.5f;
            deessBandLp[0] += deessHighC * (mono - deessBandLp[0]);
            deessBandHp[0] = deessBandLp[0]; // band = LP(high) - LP(low)
            deessBandLp[1] += deessLowC * (mono - deessBandLp[1]);
            const float band = deessBandHp[0] - deessBandLp[1];
            const float envCoeff = std::abs (band) > deessEnv ? 0.3f : 0.995f;
            deessEnv = envCoeff * deessEnv + (1.0f - envCoeff) * std::abs (band);
            const float thresh = 0.08f / std::max (deessAmt, 0.05f);
            float targetGain = 1.0f;
            if (deessEnv > thresh)
            {
                const float overDb = juce::Decibels::gainToDecibels (deessEnv / thresh);
                const float redDb = overDb * (1.0f - 1.0f / deessRatio) * deessAmt;
                targetGain = juce::Decibels::decibelsToGain (-std::min (redDb, 18.0f));
            }
            deessGain += (targetGain - deessGain)
                         * (targetGain < deessGain ? 0.2f : 0.005f);
            deessLp[0] += deessSplitC * (l - deessLp[0]);
            deessLp[1] += deessSplitC * (r - deessLp[1]);
            l = deessLp[0] + (l - deessLp[0]) * deessGain;
            r = deessLp[1] + (r - deessLp[1]) * deessGain;
        }

        // ---- EQ --------------------------------------------------------------------------
        if (eqOn)
        {
            for (int b = 0; b < 8; ++b)
            {
                l = eqBands[0][b].process (l);
                r = eqBands[1][b].process (r);
            }
            l *= eqGain;
            r *= eqGain;
        }

        // ---- Compressor ---------------------------------------------------------------------
        if (compOn && compAmt > 0.001f)
        {
            if (compType == 2) // Multi: 3-band split compression
            {
                const float lp1C = onePoleCoeff (200.0f, sampleRate);
                const float lp2C = onePoleCoeff (3000.0f, sampleRate);
                float bandsL[3], bandsR[3];
                multiLp1[0] += lp1C * (l - multiLp1[0]);
                multiLp1[1] += lp1C * (r - multiLp1[1]);
                multiLp2[0] += lp2C * (l - multiLp2[0]);
                multiLp2[1] += lp2C * (r - multiLp2[1]);
                bandsL[0] = multiLp1[0]; bandsR[0] = multiLp1[1];
                bandsL[1] = multiLp2[0] - multiLp1[0];
                bandsR[1] = multiLp2[1] - multiLp1[1];
                bandsL[2] = l - multiLp2[0]; bandsR[2] = r - multiLp2[1];
                l = 0.0f; r = 0.0f;
                for (int b = 0; b < 3; ++b)
                {
                    const float peak = std::max (std::abs (bandsL[b]),
                                                 std::abs (bandsR[b]));
                    const float coeff = peak > multiEnv[b] ? compAttack : compRelease;
                    multiEnv[b] = coeff * multiEnv[b] + (1.0f - coeff) * peak;
                    const float envDb = juce::Decibels::gainToDecibels (
                        std::max (multiEnv[b], 1.0e-6f));
                    const float overDb = envDb - compThresholdDb;
                    const float gainDb = overDb > 0.0f
                        ? -overDb * (1.0f - 1.0f / compRatio) : 0.0f;
                    const float g = juce::Decibels::decibelsToGain (gainDb);
                    l += bandsL[b] * g;
                    r += bandsR[b] * g;
                }
                l *= compMakeup;
                r *= compMakeup;
            }
            else // Tube / Stress single-band
            {
                const float peak = std::max (std::abs (l), std::abs (r));
                const float coeff = peak > compEnvelope ? compAttack : compRelease;
                compEnvelope = coeff * compEnvelope + (1.0f - coeff) * peak;
                const float envDb = juce::Decibels::gainToDecibels (
                    std::max (compEnvelope, 1.0e-6f));
                const float overDb = envDb - compThresholdDb;
                float gainDb = 0.0f;
                if (overDb > 0.0f)
                {
                    // Tube = soft knee, Stress = hard/aggressive.
                    const float knee = compType == 0
                        ? overDb / (overDb + 6.0f) : 1.0f;
                    gainDb = -overDb * (1.0f - 1.0f / compRatio) * knee;
                }
                const float g = juce::Decibels::decibelsToGain (gainDb) * compMakeup;
                l *= g; r *= g;
                if (compType == 0) // gentle tube colour
                {
                    l = std::tanh (l * 1.15f) / std::tanh (1.15f);
                    r = std::tanh (r * 1.15f) / std::tanh (1.15f);
                }
            }
        }

        // ---- Saturation ------------------------------------------------------------------------
        if (satOn && driveAmt > 0.001f && satMix > 0.001f)
        {
            const float ins[2] = { l, r };
            float wet[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                // High-pass the wet path so lows stay clean.
                satHpState[ch] = satHpCoeff
                    * (satHpState[ch] + ins[ch] - satHpPrev[ch]);
                satHpPrev[ch] = ins[ch];
                const float x = satHpState[ch];
                float y = x;
                if (satType == 0)      // Tape: soft, slightly asymmetric, darkened
                {
                    y = std::tanh (x * satPre + 0.08f * driveAmt)
                        / std::tanh (std::max (0.2f, satPre * 0.55f));
                    satLp[ch] += 0.45f * (y - satLp[ch]);
                    y = satLp[ch] * 1.15f;
                }
                else if (satType == 1) // Tube: harder drive
                {
                    y = std::tanh (x * satPre * 1.4f)
                        / std::tanh (std::max (0.2f, satPre * 0.7f));
                }
                else                   // Digital: bitcrush + rate reduction
                {
                    if (crushCounter == 0)
                        crushHold[ch] = std::round (x * crushSteps) / crushSteps;
                    y = crushHold[ch] * (1.0f + driveAmt);
                }
                wet[ch] = y * 0.8f;
            }
            if (satType == 2)
                crushCounter = (crushCounter + 1) % std::max (1, crushFactor);
            l = (l * (1.0f - satMix) + wet[0] * satMix) * satGain;
            r = (r * (1.0f - satMix) + wet[1] * satMix) * satGain;
        }

        // Dry reference for ducking.
        {
            const float peak = std::max (std::abs (l), std::abs (r));
            const float coeff = peak > duckEnv ? duckAttack : duckRelease;
            duckEnv = coeff * duckEnv + (1.0f - coeff) * peak;
        }
        const float duckGainDelay = 1.0f - delayDuckAmt
            * woopah::clampf (duckEnv * 1.5f, 0.0f, 0.85f);
        const float duckGainReverb = 1.0f - reverbDuckAmt
            * woopah::clampf (duckEnv * 1.5f, 0.0f, 0.85f);

        // ---- Harmonies ----------------------------------------------------------------------------
        if (harmOn)
        {
            float harmL = 0.0f, harmR = 0.0f;
            const float mono = (l + r) * 0.5f;
            for (int v = 0; v < 4; ++v)
            {
                if (! voices[v].on || voices[v].level < 0.001f)
                    continue;
                float shiftedL, shiftedR;
                harmShifters[v].process (mono, mono, voices[v].ratio,
                                         shiftedL, shiftedR);
                float voice = (shiftedL + shiftedR) * 0.5f;
                // Formant approximation: tilt.
                harmLp[v] += 0.35f * (voice - harmLp[v]);
                voice += (voice - harmLp[v]) * voices[v].formant * 0.6f;
                // Randomize time: slow modulated micro-delay.
                harmDelay[v].push (voice);
                const float tDelay = 1.0f + (float) (sampleRate * 0.004)
                    + (float) (sampleRate * randTimeMs / 1000.0)
                      * (0.5f + 0.5f * (float) std::sin (
                            timeSeconds * (0.9 + 0.31 * v) + v * 2.1));
                voice = harmDelay[v].read (tDelay);
                // Pan the pair apart by width (alternate sides per voice).
                const float pan = voices[v].width * (v % 2 == 0 ? -0.8f : 0.8f);
                const float gL = std::sqrt (0.5f * (1.0f - pan));
                const float gR = std::sqrt (0.5f * (1.0f + pan));
                harmL += voice * gL * voices[v].level;
                harmR += voice * gR * voices[v].level;
            }
            // Harmony bus filters.
            const float hIns[2] = { harmL, harmR };
            float hOuts[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                harmBusHp[ch] = harmHpCoeff
                    * (harmBusHp[ch] + hIns[ch] - harmBusHpPrev[ch]);
                harmBusHpPrev[ch] = hIns[ch];
                harmBusLp[ch] += harmLpC * (harmBusHp[ch] - harmBusLp[ch]);
                hOuts[ch] = harmBusLp[ch];
            }
            l += hOuts[0] * 0.8f;
            r += hOuts[1] * 0.8f;
        }

        // ---- Post: modulation ------------------------------------------------------------------------
        if (modOn && modMix > 0.001f)
        {
            const float lfoL = (float) std::sin (modPhase);
            const float lfoR = (float) std::sin (modPhase
                                                 + 3.14159265 * modWidth);
            if (modType == 2) // Phaser: 4 one-pole allpasses
            {
                const float ins[2] = { l, r };
                float outs[2];
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float lfo = ch == 0 ? lfoL : lfoR;
                    const float freq = 600.0f
                        * std::pow (2.0f, lfo * modDepth * 1.5f);
                    const float c = (1.0f - std::tan (3.14159265f * freq
                                                      / (float) sampleRate))
                                  / (1.0f + std::tan (3.14159265f * freq
                                                      / (float) sampleRate));
                    float x = ins[ch] + modFeedback[ch] * 0.35f;
                    for (int s = 0; s < 4; ++s)
                    {
                        const float y = -c * x + phaserState[ch][s];
                        phaserState[ch][s] = x + c * y;
                        x = y;
                    }
                    modFeedback[ch] = x;
                    outs[ch] = x;
                }
                l = l * (1.0f - modMix) + outs[0] * modMix;
                r = r * (1.0f - modMix) + outs[1] * modMix;
            }
            else // Chorus / Flanger: modulated delay
            {
                const float baseMs = modType == 0 ? 18.0f : 3.5f;
                const float depthMs = (modType == 0 ? 6.0f : 2.5f) * modDepth;
                const float fb = modType == 1 ? 0.55f : 0.0f;
                modLine[0].push (l + modFeedback[0] * fb);
                modLine[1].push (r + modFeedback[1] * fb);
                const float wetL = modLine[0].read ((float) (sampleRate
                    * (baseMs + depthMs * lfoL) / 1000.0));
                const float wetR = modLine[1].read ((float) (sampleRate
                    * (baseMs + depthMs * lfoR) / 1000.0));
                modFeedback[0] = wetL;
                modFeedback[1] = wetR;
                l = l * (1.0f - modMix) + wetL * modMix;
                r = r * (1.0f - modMix) + wetR * modMix;
            }
            modPhase += 6.28318530718 * modRate / sampleRate;
            if (modPhase > 6.28318530718) modPhase -= 6.28318530718;
        }

        // ---- Post: doubler ------------------------------------------------------------------------------
        doublerLine[0].push (l);
        doublerLine[1].push (r);
        if (doublerOn && doublerAmt > 0.001f)
        {
            const float mod = (float) std::sin (lfoPhase)
                              * (float) (sampleRate * 0.0004);
            const float wetL = doublerLine[0].read (doublerBaseL + mod);
            const float wetR = doublerLine[1].read (doublerBaseR - mod);
            l += (wetL * 0.7f + wetR * 0.3f) * doublerAmt * 0.5f;
            r += (wetR * 0.7f + wetL * 0.3f) * doublerAmt * 0.5f;
        }
        lfoPhase += 6.28318530718 * 0.35 / sampleRate;
        if (lfoPhase > 6.28318530718) lfoPhase -= 6.28318530718;

        // ---- Post: delay -----------------------------------------------------------------------------------
        if (delayOn)
        {
            const float modSamples = (float) (sampleRate * 0.004)
                * delayModAmt * (float) std::sin (delayModPhase);
            const float echoL = delayLine[0].read (
                woopah::clampf (delaySamples + modSamples, 8.0f,
                                (float) sampleRate * 1.9f));
            const float echoR = delayLine[1].read (
                woopah::clampf (delaySamples - modSamples, 8.0f,
                                (float) sampleRate * 1.9f));
            delayLowpass[0] += delayLpC * (echoL - delayLowpass[0]);
            delayLowpass[1] += delayLpC * (echoR - delayLowpass[1]);
            float fbL = delayLowpass[0];
            float fbR = delayLowpass[1];
            // High-pass in the loop.
            {
                const float ins[2] = { fbL, fbR };
                float outs[2];
                for (int ch = 0; ch < 2; ++ch)
                {
                    delayHighpass[ch] = delayHpCoeff
                        * (delayHighpass[ch] + ins[ch] - delayHpPrev[ch]);
                    delayHpPrev[ch] = ins[ch];
                    outs[ch] = delayHighpass[ch];
                }
                fbL = outs[0]; fbR = outs[1];
            }
            if (delayDriveAmt > 0.001f)
            {
                const float pre = 1.0f + delayDriveAmt * 4.0f;
                fbL = std::tanh (fbL * pre) / std::tanh (pre * 0.7f);
                fbR = std::tanh (fbR * pre) / std::tanh (pre * 0.7f);
            }
            // Width: cross-feed amount. Circular = full ping-pong swap.
            const float cross = delayType == 1 ? 1.0f : delayWidth;
            delayLine[0].push (l + (fbL * (1.0f - cross) + fbR * cross)
                                   * delayFeedback);
            delayLine[1].push (r + (fbR * (1.0f - cross) + fbL * cross)
                                   * delayFeedback);
            l += echoL * delayMixAmt * duckGainDelay;
            r += echoR * delayMixAmt * duckGainDelay;
            delayModPhase += 6.28318530718 * 0.6 / sampleRate;
            if (delayModPhase > 6.28318530718) delayModPhase -= 6.28318530718;
        }

        // ---- Post: reverb -------------------------------------------------------------------------------------
        if (reverbOn)
        {
            predelayLine[0].push (l);
            predelayLine[1].push (r);
            const float preL = predelayLine[0].read (predelaySamples);
            const float preR = predelayLine[1].read (predelaySamples);
            float wetL, wetR;
            reverb.process (preL, preR, wetL, wetR,
                            reverbFeedback, reverbDamping, reverbSize);
            const float wIns[2] = { wetL, wetR };
            float wOuts[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                reverbHp[ch] = reverbHpCoeff
                    * (reverbHp[ch] + wIns[ch] - reverbHpPrev[ch]);
                reverbHpPrev[ch] = wIns[ch];
                reverbLp[ch] += reverbLpC * (reverbHp[ch] - reverbLp[ch]);
                wOuts[ch] = reverbLp[ch];
            }
            l += wOuts[0] * reverbMixAmt * duckGainReverb;
            r += wOuts[1] * reverbMixAmt * duckGainReverb;
        }

        // ---- Output gain, limiter, soft clip ----------------------------------------------------------------------
        l *= outputGain;
        r *= outputGain;
        {
            const float peak = std::max (std::abs (l), std::abs (r));
            const float coeff = peak > limiterEnv ? 0.0f : 0.9995f;
            limiterEnv = coeff * limiterEnv + (1.0f - coeff) * peak;
            const float targetGain = limiterEnv > limiterThresh
                ? limiterThresh / std::max (limiterEnv, 1.0e-6f) : 1.0f;
            limiterGain += (targetGain - limiterGain)
                           * (targetGain < limiterGain ? 0.5f : 0.001f);
            l *= limiterGain;
            r *= limiterGain;
        }
        l = std::tanh (l * 1.1f) / std::tanh (1.1f);
        r = std::tanh (r * 1.1f) / std::tanh (1.1f);
        dataL[i] = l;
        dataR[i] = r;
        blockOutPeak = std::max (blockOutPeak,
                                 std::max (std::abs (l), std::abs (r)));
        timeSeconds += 1.0 / sampleRate;
    }

    inputLevel.store (std::max (blockInPeak, inputLevel.load() * 0.85f));
    outputLevel.store (std::max (blockOutPeak, outputLevel.load() * 0.85f));

    for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);
}

juce::AudioProcessorEditor* WoopahVoxProcessor::createEditor()
{
    return new WoopahVoxEditor (*this);
}

void WoopahVoxProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void WoopahVoxProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new WoopahVoxProcessor();
}
