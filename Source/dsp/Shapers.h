#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <cmath>

// The distortion curves. All of them are memoryless: y = f(x), where x is the signal after DRIVE
// and BIAS. Shared by the audio code and the curve display.
namespace dist
{

enum Mode { Overdrive, Saturation, SoftClip, HardClip, Foldback, Sine, Quantize, Draw, NumModes };

inline const juce::StringArray& modeNames()
{
    static const juce::StringArray n { "Overdrive", "Saturation", "Soft Clip", "Hard Clip", "Foldback", "Sine", "Quantize", "Draw" };
    return n;
}

// what the SHAPE knob does in each mode
inline const char* shapeName (int mode)
{
    static const char* n[] = { "Asymmetry", "Warmth", "Knee", "Rectify", "Smooth", "Harmonics", "Bits", "Smooth" };
    return n[juce::jlimit (0, NumModes - 1, mode)];
}

inline const char* modeTip (int mode)
{
    static const char* n[] = {
        "Diode-style soft clipping. SHAPE makes the negative half clip earlier (more even harmonics).",
        "Smooth tape-ish saturation. SHAPE adds warmth (even harmonics).",
        "Soft clipper. SHAPE goes from a hard knee to a very soft one.",
        "Brick-wall clipping. SHAPE squashes the negative half, all the way to half-wave rectified.",
        "The signal folds back on itself instead of clipping. SHAPE rounds the corners off the folds.",
        "Runs the signal through a sine. SHAPE adds extra harmonics on top.",
        "Bit crushing: rounds the signal to fewer levels. SHAPE sets the bit depth.",
        "Your own curve: draw it in the box. SHAPE smooths it.",
    };
    return n[juce::jlimit (0, NumModes - 1, mode)];
}

// bit depth for the Quantize mode's SHAPE value
inline float quantizeBits (float shape) { return 12.0f - 11.0f * shape; }

constexpr int curveSize = 257;   // drawn curve: y values for x = -1 .. 1
using Curve = std::array<float, curveSize>;

inline Curve defaultCurve()
{
    Curve c {};
    for (int i = 0; i < curveSize; ++i)
    {
        const float x = -1.0f + 2.0f * (float) i / (float) (curveSize - 1);
        c[(size_t) i] = std::tanh (2.2f * x) / std::tanh (2.2f);
    }
    return c;
}

// Triangle fold with period 4: identity on [-1, 1], then reflects back and forth.
inline float triFold (float x)
{
    float t = x + 1.0f;
    t -= 4.0f * std::floor (t * 0.25f);
    return t < 2.0f ? t - 1.0f : 3.0f - t;
}

inline float shape (float x, int mode, float s, const float* curve)
{
    switch (mode)
    {
        case Overdrive:
        {
            // exponential "diode" clip; the negative side saturates at -1/g
            const float g = 1.0f + 3.0f * s;
            return x >= 0.0f ? 1.0f - std::exp (-x) : -(1.0f - std::exp (g * x)) / g;
        }
        case Saturation:
        {
            const float t = std::tanh (x);
            const float w = 0.4f * s;
            return (t + w * t * t) / (1.0f + w);
        }
        case SoftClip:
        {
            const float p = 10.0f - 8.5f * s;
            return x / std::pow (1.0f + std::pow (std::abs (x), p), 1.0f / p);
        }
        case HardClip:
            return juce::jlimit (-(1.0f - s), 1.0f, x);
        case Foldback:
        {
            const float t = triFold (x);
            return t + s * (std::sin (juce::MathConstants<float>::halfPi * t) - t);
        }
        case Sine:
            return std::sin (x + 0.9f * s * std::sin (2.0f * x));
        case Quantize:
        {
            const float levels = std::exp2 (quantizeBits (s) - 1.0f);
            return std::round (juce::jlimit (-1.0f, 1.0f, x) * levels) / levels;
        }
        case Draw:
        {
            const float pos = (juce::jlimit (-1.0f, 1.0f, x) + 1.0f) * 0.5f * (float) (curveSize - 1);
            const int i = juce::jmin ((int) pos, curveSize - 2);
            const float f = pos - (float) i;
            return curve[i] + f * (curve[i + 1] - curve[i]);
        }
        default:
            return x;
    }
}

// Disthorsetion. h = 0..1 (the HORSE knob). Two fold stages on top of each other, then a bit of
// clipping mixed back in so it still has a body.
inline float horse (float x, float h)
{
    const float g = juce::Decibels::decibelsToGain (18.0f + 42.0f * h);
    const float a = triFold (g * x + 0.15f * h);
    const float b = triFold (2.7f * a + 0.6f * h * std::sin (5.0f * a));
    return 0.6f * b + 0.4f * std::tanh (3.0f * a);
}

// Gaussian-ish smoothing of a drawn curve (three box-blur passes); amount 0..1.
inline Curve smoothCurve (const Curve& in, float amount)
{
    const int radius = juce::roundToInt (amount * amount * 24.0f);
    if (radius < 1)
        return in;

    Curve a = in, b {};
    for (int pass = 0; pass < 3; ++pass)
    {
        for (int i = 0; i < curveSize; ++i)
        {
            float sum = 0.0f;
            for (int k = -radius; k <= radius; ++k)
                sum += a[(size_t) juce::jlimit (0, curveSize - 1, i + k)];
            b[(size_t) i] = sum / (float) (2 * radius + 1);
        }
        a = b;
    }
    return a;
}

// Make-up gain that keeps a -12 dBFS sine at roughly the same loudness through the curve
// (what AUTO GAIN uses). Ignores DC, like the DC blocker after the shaper.
template <typename Fn>
inline float levelMatch (Fn&& f, float drive)
{
    constexpr int n = 64;
    constexpr float amp = 0.25f;
    float y[n], mean = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        y[i] = f (drive * amp * std::sin (juce::MathConstants<float>::twoPi * ((float) i + 0.5f) / (float) n));
        mean += y[i];
    }

    mean /= (float) n;
    float e = 0.0f;
    for (int i = 0; i < n; ++i)
        e += (y[i] - mean) * (y[i] - mean);

    const float outRms = std::sqrt (e / (float) n);
    const float inRms = amp * 0.70710678f;
    const float g = outRms > 1.0e-6f ? inRms / outRms : 4.0f;
    return juce::jlimit (juce::Decibels::decibelsToGain (-36.0f), juce::Decibels::decibelsToGain (12.0f), g);
}

} // namespace dist
