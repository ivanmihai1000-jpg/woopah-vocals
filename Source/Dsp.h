#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

// Small, allocation-free-after-prepare DSP building blocks for woopah vox.
// Everything here is written for a prototype: simple, robust, real-time safe.

namespace woopah
{

inline float clampf (float v, float lo, float hi) { return std::min (hi, std::max (lo, v)); }

//==============================================================================
// Circular delay line with linear-interpolated reads.
struct DelayLine
{
    void prepare (int maxSamples)
    {
        buffer.assign ((size_t) std::max (16, maxSamples), 0.0f);
        writePos = 0;
    }

    void reset() { std::fill (buffer.begin(), buffer.end(), 0.0f); writePos = 0; }

    void push (float x)
    {
        buffer[(size_t) writePos] = x;
        writePos = (writePos + 1) % (int) buffer.size();
    }

    // delaySamples >= 1
    float read (float delaySamples) const
    {
        const int size = (int) buffer.size();
        float pos = (float) writePos - delaySamples;
        while (pos < 0.0f) pos += (float) size;
        const int i0 = (int) pos % size;
        const int i1 = (i0 + 1) % size;
        const float frac = pos - std::floor (pos);
        return buffer[(size_t) i0] * (1.0f - frac) + buffer[(size_t) i1] * frac;
    }

    std::vector<float> buffer;
    int writePos = 0;
};

//==============================================================================
// Granular (crossfading delay-line) pitch shifter, stereo, shared ratio.
struct PitchShifter
{
    void prepare (double sampleRate)
    {
        const int size = 32768;
        left.prepare (size);
        right.prepare (size);
        grain = clampf ((float) (sampleRate * 0.045), 512.0f, 4096.0f); // ~45 ms
        phase = 0.0f;
    }

    void reset() { left.reset(); right.reset(); phase = 0.0f; }

    // ratio: 1 = no shift, 2 = octave up. Returns shifted sample pair.
    void process (float inL, float inR, float ratio, float& outL, float& outR)
    {
        left.push (inL);
        right.push (inR);

        const float p2 = phase >= 0.5f ? phase - 0.5f : phase + 0.5f;
        const float d1 = 1.0f + phase * grain;
        const float d2 = 1.0f + p2 * grain;

        // Complementary raised-cosine windows (sum to 1).
        const float w1 = 0.5f - 0.5f * std::cos (6.28318530718f * phase);
        const float w2 = 1.0f - w1;

        outL = left.read (d1) * w1 + left.read (d2) * w2;
        outR = right.read (d1) * w1 + right.read (d2) * w2;

        phase += (1.0f - ratio) / grain;
        phase -= std::floor (phase);
    }

    DelayLine left, right;
    float grain = 2048.0f;
    float phase = 0.0f;
};

//==============================================================================
// YIN-style pitch detector. Feed mono samples; analysis runs every hop.
struct PitchDetector
{
    static constexpr int windowSize = 1024;   // comparison window
    static constexpr int bufferSize = 4096;   // history kept
    static constexpr int hopSize    = 512;

    void prepare (double sr)
    {
        sampleRate = sr;
        history.assign (bufferSize, 0.0f);
        diff.assign (bufferSize, 0.0f);
        writePos = 0;
        sinceHop = 0;
        frequency = 0.0f;
        confidence = 0.0f;
    }

    void reset()
    {
        std::fill (history.begin(), history.end(), 0.0f);
        frequency = 0.0f;
        confidence = 0.0f;
        sinceHop = 0;
    }

    // Returns true when a fresh analysis just ran.
    bool push (float x)
    {
        history[(size_t) writePos] = x;
        writePos = (writePos + 1) % bufferSize;
        if (++sinceHop < hopSize)
            return false;
        sinceHop = 0;
        analyse();
        return true;
    }

    float frequency  = 0.0f;  // Hz, 0 = unvoiced
    float confidence = 0.0f;  // 0..1

private:
    float sampleAt (int age) const // age 0 = newest
    {
        int idx = (writePos - 1 - age) % bufferSize;
        if (idx < 0) idx += bufferSize;
        return history[(size_t) idx];
    }

    void analyse()
    {
        // RMS gate over the newest window.
        double sumSq = 0.0;
        for (int i = 0; i < windowSize; ++i)
        {
            const float s = sampleAt (i);
            sumSq += (double) s * s;
        }
        const float rms = (float) std::sqrt (sumSq / windowSize);
        if (rms < 0.004f)
        {
            frequency = 0.0f;
            confidence = 0.0f;
            return;
        }

        const int minLag = std::max (8, (int) (sampleRate / 1100.0));
        const int maxLag = std::min (bufferSize - windowSize - 2,
                                     (int) (sampleRate / 55.0));

        // YIN difference function + cumulative mean normalisation.
        diff[0] = 1.0f;
        double running = 0.0;
        for (int lag = 1; lag <= maxLag; ++lag)
        {
            double d = 0.0;
            for (int i = 0; i < windowSize; ++i)
            {
                const float delta = sampleAt (windowSize - 1 - i)
                                  - sampleAt (windowSize - 1 - i + lag);
                d += (double) delta * delta;
            }
            running += d;
            diff[(size_t) lag] = running > 0.0
                ? (float) (d * lag / running)
                : 1.0f;
        }

        // First dip below threshold, then walk to its local minimum.
        const float threshold = 0.15f;
        int bestLag = -1;
        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            if (diff[(size_t) lag] < threshold)
            {
                while (lag + 1 <= maxLag && diff[(size_t) (lag + 1)] < diff[(size_t) lag])
                    ++lag;
                bestLag = lag;
                break;
            }
        }
        if (bestLag < 0)
        {
            // Fall back to the global minimum if it is convincing enough.
            float best = 1.0f;
            for (int lag = minLag; lag <= maxLag; ++lag)
                if (diff[(size_t) lag] < best) { best = diff[(size_t) lag]; bestLag = lag; }
            if (best > 0.35f)
            {
                frequency = 0.0f;
                confidence = 0.0f;
                return;
            }
        }

        // Parabolic interpolation for sub-sample lag.
        float refined = (float) bestLag;
        if (bestLag > 1 && bestLag < maxLag)
        {
            const float a = diff[(size_t) (bestLag - 1)];
            const float b = diff[(size_t) bestLag];
            const float c = diff[(size_t) (bestLag + 1)];
            const float denom = a - 2.0f * b + c;
            if (std::abs (denom) > 1.0e-9f)
                refined += 0.5f * (a - c) / denom;
        }

        frequency = (float) (sampleRate / refined);
        confidence = clampf (1.0f - diff[(size_t) bestLag], 0.0f, 1.0f);
    }

    double sampleRate = 48000.0;
    std::vector<float> history, diff;
    int writePos = 0;
    int sinceHop = 0;
};

//==============================================================================
// Schroeder-style reverb: 4 damped combs -> 2 allpasses, per channel.
struct Reverb
{
    struct Comb
    {
        DelayLine line;
        float filterState = 0.0f;
        float process (float in, float feedback, float damping)
        {
            const float out = line.read ((float) delay);
            filterState = out * (1.0f - damping) + filterState * damping;
            line.push (in + filterState * feedback);
            return out;
        }
        int delay = 1000;
    };

    struct Allpass
    {
        DelayLine line;
        float process (float in, float g)
        {
            const float delayed = line.read ((float) delay);
            const float out = -in + delayed;
            line.push (in + delayed * g);
            return out;
        }
        int delay = 300;
    };

    void prepare (double sampleRate)
    {
        const double scale = sampleRate / 44100.0;
        const int combBase[4] = { 1557, 1617, 1491, 1422 };
        const int apBase[2]   = { 556, 441 };
        for (int ch = 0; ch < 2; ++ch)
        {
            for (int i = 0; i < 4; ++i)
            {
                combs[ch][i].delay = (int) ((combBase[i] + ch * 23) * scale) + 1;
                combs[ch][i].line.prepare (combs[ch][i].delay * 2 + 64);
            }
            for (int i = 0; i < 2; ++i)
            {
                allpasses[ch][i].delay = (int) ((apBase[i] + ch * 17) * scale) + 1;
                allpasses[ch][i].line.prepare (allpasses[ch][i].delay + 64);
            }
        }
        reset();
    }

    void reset()
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            for (auto& c : combs[ch]) { c.line.reset(); c.filterState = 0.0f; }
            for (auto& a : allpasses[ch]) a.line.reset();
        }
    }

    void process (float inL, float inR, float& wetL, float& wetR,
                  float feedback = 0.78f, float damping = 0.35f,
                  float sizeFactor = 1.0f)
    {
        const float ins[2] = { inL, inR };
        float outs[2];
        for (int ch = 0; ch < 2; ++ch)
        {
            float sum = 0.0f;
            for (auto& c : combs[ch])
            {
                const float d = std::max (16.0f, (float) c.delay * sizeFactor);
                const float out = c.line.read (d);
                c.filterState = out * (1.0f - damping) + c.filterState * damping;
                c.line.push (ins[ch] * 0.25f + c.filterState * feedback);
                sum += out;
            }
            float y = sum * 0.25f;
            for (auto& a : allpasses[ch])
                y = a.process (y, 0.5f);
            outs[ch] = y;
        }
        wetL = outs[0];
        wetR = outs[1];
    }

    Comb combs[2][4];
    Allpass allpasses[2][2];
};

//==============================================================================
struct Biquad
{
    void setPeaking (double sr, float freq, float q, float gainDb)
    {
        const double a = std::pow (10.0, gainDb / 40.0);
        const double w = 6.283185307179586 * freq / sr;
        const double alpha = std::sin (w) / (2.0 * q);
        const double cosw = std::cos (w);
        setCoeffs (1.0 + alpha * a, -2.0 * cosw, 1.0 - alpha * a,
                   1.0 + alpha / a, -2.0 * cosw, 1.0 - alpha / a);
    }

    void setLowShelf (double sr, float freq, float q, float gainDb)
    {
        const double a = std::pow (10.0, gainDb / 40.0);
        const double w = 6.283185307179586 * freq / sr;
        const double alpha = std::sin (w) / (2.0 * q);
        const double cosw = std::cos (w);
        const double sq = 2.0 * std::sqrt (a) * alpha;
        setCoeffs (a * ((a + 1) - (a - 1) * cosw + sq),
                   2 * a * ((a - 1) - (a + 1) * cosw),
                   a * ((a + 1) - (a - 1) * cosw - sq),
                   (a + 1) + (a - 1) * cosw + sq,
                   -2 * ((a - 1) + (a + 1) * cosw),
                   (a + 1) + (a - 1) * cosw - sq);
    }

    void setHighShelf (double sr, float freq, float q, float gainDb)
    {
        const double a = std::pow (10.0, gainDb / 40.0);
        const double w = 6.283185307179586 * freq / sr;
        const double alpha = std::sin (w) / (2.0 * q);
        const double cosw = std::cos (w);
        const double sq = 2.0 * std::sqrt (a) * alpha;
        setCoeffs (a * ((a + 1) + (a - 1) * cosw + sq),
                   -2 * a * ((a - 1) + (a + 1) * cosw),
                   a * ((a + 1) + (a - 1) * cosw - sq),
                   (a + 1) - (a - 1) * cosw + sq,
                   2 * ((a - 1) - (a + 1) * cosw),
                   (a + 1) - (a - 1) * cosw - sq);
    }

    void setLowPass (double sr, float freq, float q)
    {
        const double w = 6.283185307179586 * freq / sr;
        const double alpha = std::sin (w) / (2.0 * q);
        const double cosw = std::cos (w);
        setCoeffs ((1 - cosw) / 2, 1 - cosw, (1 - cosw) / 2,
                   1 + alpha, -2 * cosw, 1 - alpha);
    }

    void setHighPass (double sr, float freq, float q)
    {
        const double w = 6.283185307179586 * freq / sr;
        const double alpha = std::sin (w) / (2.0 * q);
        const double cosw = std::cos (w);
        setCoeffs ((1 + cosw) / 2, -(1 + cosw), (1 + cosw) / 2,
                   1 + alpha, -2 * cosw, 1 - alpha);
    }

    void setCoeffs (double b0, double b1, double b2,
                    double a0, double a1, double a2)
    {
        nb0 = (float) (b0 / a0); nb1 = (float) (b1 / a0); nb2 = (float) (b2 / a0);
        na1 = (float) (a1 / a0); na2 = (float) (a2 / a0);
    }

    float process (float x)
    {
        const float y = nb0 * x + nb1 * x1 + nb2 * x2 - na1 * y1 - na2 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        return y;
    }

    void reset() { x1 = x2 = y1 = y2 = 0.0f; }

    float nb0 = 1, nb1 = 0, nb2 = 0, na1 = 0, na2 = 0;
    float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
};

} // namespace woopah
