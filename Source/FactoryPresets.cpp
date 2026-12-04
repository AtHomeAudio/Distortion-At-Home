#include "PluginProcessor.h"

namespace
{
    // fills the DRAW child of a preset with a generated curve
    template <typename Fn>
    std::function<void (juce::ValueTree&)> drawn (Fn f)
    {
        return [f] (juce::ValueTree& t)
        {
            dist::Curve c {};
            for (int i = 0; i < dist::curveSize; ++i)
            {
                const float x = -1.0f + 2.0f * (float) i / (float) (dist::curveSize - 1);
                c[(size_t) i] = juce::jlimit (-1.0f, 1.0f, f (x));
            }
            t.getOrCreateChildWithName ("DRAW", nullptr).setProperty ("curve", DistProcessor::curveToString (c), nullptr);
        };
    }
}

std::vector<aha::PresetManager::Factory> DistProcessor::factoryPresets()
{
    using namespace dist;
    return {
        { "Init", {} },
        { "Crank It", { { "mode", (float) HardClip }, { "drive", 30.0f }, { "shape", 0.0f } } },
        { "Warm Tape", { { "mode", (float) Saturation }, { "drive", 9.0f }, { "shape", 0.75f }, { "high_cut", 13000.0f } } },
        { "Kick Crunch", { { "mode", (float) Overdrive }, { "drive", 22.0f }, { "shape", 0.6f }, { "low_cut", 28.0f }, { "high_cut", 15000.0f } } },
        { "Rawstyle Clip", { { "mode", (float) HardClip }, { "drive", 26.0f }, { "shape", 0.0f }, { "out", -1.0f } } },
        { "Half-wave Grit", { { "mode", (float) HardClip }, { "drive", 18.0f }, { "shape", 1.0f } } },
        { "Parallel Glue", { { "mode", (float) SoftClip }, { "drive", 18.0f }, { "shape", 0.7f }, { "mix", 35.0f } } },
        { "Fold City", { { "mode", (float) Foldback }, { "drive", 24.0f }, { "shape", 0.25f } } },
        { "Soft Folds", { { "mode", (float) Foldback }, { "drive", 14.0f }, { "shape", 1.0f }, { "mix", 60.0f } } },
        { "Sine Grit", { { "mode", (float) Sine }, { "drive", 20.0f }, { "shape", 0.6f } } },
        { "Lopsided Sine", { { "mode", (float) Sine }, { "drive", 12.0f }, { "shape", 0.3f }, { "bias", 0.45f } } },
        { "8-bit Garbage", { { "mode", (float) Quantize }, { "drive", 6.0f }, { "shape", 0.6f }, { "crush", 0.35f } } },
        { "1-bit Horror", { { "mode", (float) Quantize }, { "drive", 18.0f }, { "shape", 1.0f }, { "crush", 0.15f }, { "mix", 70.0f } } },
        { "Drawn Staircase", { { "mode", (float) Draw }, { "drive", 8.0f }, { "shape", 0.1f } },
          drawn ([] (float x) { return std::round (x * 4.0f) / 4.0f + 0.12f * std::sin (x * 25.0f); }) },
        { "Drawn Wobble", { { "mode", (float) Draw }, { "drive", 14.0f }, { "shape", 0.2f } },
          drawn ([] (float x) { return std::tanh (3.0f * x) * 0.75f + 0.25f * std::sin (9.0f * x); }) },
        { "Drawn Gate", { { "mode", (float) Draw }, { "drive", 10.0f }, { "shape", 0.15f } },
          drawn ([] (float x) { return std::abs (x) < 0.12f ? 0.0f : std::tanh (4.0f * x); }) },
        { "HORSE", { { "horse_mode", 1.0f }, { "horse", 0.7f } } },
    };
}
