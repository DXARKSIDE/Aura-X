// =============================================================================
//  Aura X — dsp/oscillators/SubOscillator.h
//  Sub oscillator: sine / triangle / square, one or two octaves below the
//  main pitch. Square uses PolyBLEP; sine/triangle are inherently bandlimited
//  at sub frequencies.
// =============================================================================
#pragma once

#include "AnalogOscillator.h"

namespace aura::dsp {

class SubOscillator
{
public:
    enum class Shape { Sine, Triangle, Square };

    void prepare (double sampleRate) noexcept { osc_.prepare (sampleRate); }

    void setShape (Shape s) noexcept
    {
        shape_ = s;
        osc_.setWave (s == Shape::Sine     ? AnalogWave::Sine
                    : s == Shape::Triangle ? AnalogWave::Triangle
                                           : AnalogWave::Square);
    }

    /// octaveDown: 1 or 2.
    void setOctave (int octaveDown) noexcept { octave_ = std::clamp (octaveDown, 1, 2); }

    void setNoteFrequency (float mainHz) noexcept
    {
        osc_.setFrequency (mainHz / static_cast<float> (1 << octave_));
    }

    void resetPhase() noexcept { osc_.resetPhase(); }

    float process() noexcept { return osc_.process(); }

private:
    AnalogOscillator osc_;
    Shape shape_ = Shape::Sine;
    int octave_ = 1;
};

} // namespace aura::dsp
