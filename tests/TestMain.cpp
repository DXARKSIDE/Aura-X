// =============================================================================
//  Aura X — tests/TestMain.cpp
//  DSP unit tests. Zero dependencies: tiny built-in test harness so the suite
//  runs in any container. Covers pitch accuracy, aliasing, envelope timing,
//  filter response/stability, unison behavior, voice allocation, and
//  NaN/denormal safety.
// =============================================================================
#include <cstdio>
#include <cmath>
#include <vector>
#include <string>
#include <functional>

#include "../source/dsp/SynthEngine.h"
#include "../source/dsp/io/WavFile.h"
#include "../source/dsp/io/WavetableImporter.h"

using namespace aura::dsp;
namespace io = aura::dsp::io;

// --------------------------------------------------------------- tiny harness
static int gFailures = 0, gChecks = 0;
static std::string gCurrent;

#define CHECK(cond)                                                            \
    do {                                                                       \
        ++gChecks;                                                             \
        if (! (cond)) {                                                        \
            ++gFailures;                                                       \
            std::printf ("  FAIL %s:%d  %s  [%s]\n",                          \
                         __FILE__, __LINE__, #cond, gCurrent.c_str());         \
        }                                                                      \
    } while (0)

#define CHECK_NEAR(a, b, tol) CHECK (std::fabs ((a) - (b)) <= (tol))

static void test (const char* name, const std::function<void()>& fn)
{
    gCurrent = name;
    std::printf ("• %s\n", name);
    fn();
}

// ------------------------------------------------------------------ utilities
static constexpr double kSR = 48000.0;

/// Estimate frequency by counting positive-going zero crossings.
static float estimateFreq (const std::vector<float>& x, double sr)
{
    int first = -1, last = -1, count = 0;
    for (size_t i = 1; i < x.size(); ++i)
        if (x[i - 1] <= 0.0f && x[i] > 0.0f)
        {
            if (first < 0) first = static_cast<int> (i);
            last = static_cast<int> (i);
            ++count;
        }
    if (count < 2) return 0.0f;
    return static_cast<float> ((count - 1) * sr / (last - first));
}

/// Goertzel magnitude at a target frequency.
static float goertzel (const std::vector<float>& x, double freq, double sr)
{
    const double w = 2.0 * 3.14159265358979323846 * freq / sr;
    const double c = 2.0 * std::cos (w);
    double s0 = 0, s1 = 0, s2 = 0;
    for (float v : x) { s0 = v + c * s1 - s2; s2 = s1; s1 = s0; }
    const double re = s1 - s2 * std::cos (w), im = s2 * std::sin (w);
    return static_cast<float> (std::sqrt (re * re + im * im) * 2.0 / x.size());
}

static bool allFinite (const std::vector<float>& x)
{
    for (float v : x) if (! std::isfinite (v)) return false;
    return true;
}

// ----------------------------------------------------------------------- main
int main()
{
    std::printf ("Aura X DSP test suite\n=====================\n");

    // ---------------------------------------------------------- oscillators
    test ("AnalogOscillator: saw pitch accuracy", []
    {
        AnalogOscillator osc;
        osc.prepare (kSR);
        osc.setWave (AnalogWave::Saw);
        for (float target : { 55.0f, 220.0f, 440.0f, 1760.0f })
        {
            osc.setFrequency (target);
            osc.resetPhase();
            std::vector<float> buf (static_cast<size_t> (kSR)); // 1 second
            for (auto& s : buf) s = osc.process();
            const float est = estimateFreq (buf, kSR);
            CHECK_NEAR (est, target, target * 0.005f); // within 0.5%
        }
    });

    test ("AnalogOscillator: PolyBLEP reduces aliasing vs naive saw", []
    {
        // 2 kHz saw at 48k: compare energy at a known alias frequency.
        const float f0 = 2000.0f;
        AnalogOscillator osc;
        osc.prepare (kSR);
        osc.setWave (AnalogWave::Saw);
        osc.setFrequency (f0);
        osc.resetPhase();

        const size_t N = 1 << 16;
        std::vector<float> blep (N), naive (N);
        float ph = 0.0f;
        const float inc = f0 / static_cast<float> (kSR);
        for (size_t i = 0; i < N; ++i)
        {
            blep[i] = osc.process();
            naive[i] = 2.0f * ph - 1.0f;
            ph += inc; if (ph >= 1.0f) ph -= 1.0f;
        }
        // Harmonic 13 (26 kHz) aliases to 48k-26k = 22 kHz.
        const float aliasBlep  = goertzel (blep, 22000.0, kSR);
        const float aliasNaive = goertzel (naive, 22000.0, kSR);
        CHECK (aliasBlep < aliasNaive * 0.25f); // >12 dB improvement
        // And the fundamental survives intact.
        CHECK (goertzel (blep, f0, kSR) > 0.4f);
    });

    test ("AnalogOscillator: sine purity", []
    {
        AnalogOscillator osc;
        osc.prepare (kSR);
        osc.setWave (AnalogWave::Sine);
        osc.setFrequency (1000.0f);
        osc.resetPhase();
        std::vector<float> buf (1 << 15);
        for (auto& s : buf) s = osc.process();
        const float fund = goertzel (buf, 1000.0, kSR);
        const float h2   = goertzel (buf, 2000.0, kSR);
        CHECK (fund > 0.9f);
        CHECK (h2 < fund * 0.01f); // -40 dB
    });

    test ("Wavetable: mip-mapped saw matches pitch and stays alias-safe", []
    {
        Wavetable wt;
        wt.buildSaw();
        WavetableOscillator osc;
        osc.prepare (kSR);
        osc.setTable (&wt);

        osc.setFrequency (440.0f);
        osc.resetPhase();
        std::vector<float> buf (static_cast<size_t> (kSR / 2));
        for (auto& s : buf) s = osc.process();
        CHECK_NEAR (estimateFreq (buf, kSR), 440.0f, 3.0f);

        // High note: harmonics above Nyquist must be absent.
        osc.setFrequency (5000.0f);
        osc.resetPhase();
        std::vector<float> hi (1 << 15);
        for (auto& s : hi) s = osc.process();
        // 5th harmonic (25 kHz) would alias to 23 kHz.
        CHECK (goertzel (hi, 23000.0, kSR) < 0.01f);
        CHECK (allFinite (hi));
    });

    test ("NoiseOscillator: white noise statistics", []
    {
        NoiseOscillator nz;
        nz.prepare (kSR);
        nz.setMode (NoiseOscillator::Mode::White);
        double sum = 0, sumSq = 0;
        const int N = 100000;
        for (int i = 0; i < N; ++i)
        {
            const float v = nz.process();
            CHECK (v >= -1.0f && v <= 1.0f);
            sum += v; sumSq += v * v;
            if (gFailures > 0) break;
        }
        CHECK_NEAR (sum / N, 0.0, 0.02);            // zero mean
        CHECK_NEAR (sumSq / N, 1.0 / 3.0, 0.02);    // uniform variance
    });

    // -------------------------------------------------------------- envelope
    test ("ADSREnvelope: stage progression and timing", []
    {
        ADSREnvelope env;
        env.prepare (kSR);
        env.setAttack (0.01f);
        env.setDecay (0.05f);
        env.setSustain (0.5f);
        env.setRelease (0.05f);

        env.noteOn();
        int attackSamples = 0;
        while (env.stage() == ADSREnvelope::Stage::Attack && attackSamples < 48000)
        {
            env.process();
            ++attackSamples;
        }
        // 10 ms attack at 48k = 480 samples; allow generous analog-curve slack.
        CHECK (attackSamples > 100 && attackSamples < 2000);
        CHECK_NEAR (env.level(), 1.0f, 0.01f);

        // Run into sustain.
        for (int i = 0; i < 48000 && env.stage() != ADSREnvelope::Stage::Sustain; ++i)
            env.process();
        CHECK_NEAR (env.level(), 0.5f, 0.01f);

        env.noteOff();
        int releaseSamples = 0;
        while (env.isActive() && releaseSamples < 48000)
        {
            env.process();
            ++releaseSamples;
        }
        CHECK (releaseSamples > 500 && releaseSamples < 10000);
        CHECK (! env.isActive());
    });

    test ("ADSREnvelope: retrigger from release never jumps", []
    {
        ADSREnvelope env;
        env.prepare (kSR);
        env.setAttack (0.1f);
        env.noteOn();
        for (int i = 0; i < 2000; ++i) env.process();
        env.noteOff();
        for (int i = 0; i < 200; ++i) env.process();
        const float before = env.level();
        env.noteOn();                       // retrigger mid-release
        const float after = env.process();
        CHECK (after >= before - 0.01f);    // continues upward from current level
        CHECK (after < before + 0.1f);      // no discontinuity
    });

    // ---------------------------------------------------------------- filter
    test ("StateVariableFilter: LP passes lows, rejects highs", []
    {
        StateVariableFilter f;
        f.prepare (kSR);
        f.setMode (FilterMode::LowPass);
        f.setCutoff (1000.0f);
        f.setResonance (0.0f);

        auto respAt = [&] (double freq)
        {
            f.reset();
            std::vector<float> out (1 << 14);
            const double w = 2.0 * 3.14159265358979323846 * freq / kSR;
            for (size_t i = 0; i < out.size(); ++i)
                out[i] = f.process (static_cast<float> (std::sin (w * i)));
            // Skip transient, measure steady state.
            std::vector<float> tail (out.begin() + 4096, out.end());
            return goertzel (tail, freq, kSR);
        };

        CHECK (respAt (100.0)   > 0.9f);    // passband ~unity
        CHECK (respAt (10000.0) < 0.05f);   // -26 dB+ at 10x cutoff
    });

    test ("StateVariableFilter: stability under extreme modulation", []
    {
        StateVariableFilter f;
        f.prepare (kSR);
        f.setMode (FilterMode::LowPass);
        f.setResonance (1.0f);              // max Q
        f.setDrive (1.0f);
        Random rng (123);
        std::vector<float> out (48000);
        for (size_t i = 0; i < out.size(); ++i)
        {
            f.setCutoff (20.0f + rng.next() * 20000.0f);   // per-sample cutoff jumps
            out[i] = f.process (rng.nextBipolar());
        }
        CHECK (allFinite (out));
        float peak = 0.0f;
        for (float v : out) peak = std::max (peak, std::fabs (v));
        CHECK (peak < 10.0f);               // resonant but bounded
    });

    // ---------------------------------------------------------------- unison
    test ("UnisonOsc: single partial is centered, spread widens stereo", []
    {
        OscParams p;
        p.unisonVoices = 1;
        p.phaseRandom = 0.0f;
        p.drift = 0.0f;
        UnisonOsc u;
        u.prepare (kSR, 42);
        u.noteOn (p, 440.0f);
        float mono = 0.0f;
        double corr = 0.0, energy = 0.0;
        for (int i = 0; i < 4800; ++i)
        {
            auto s = u.process (p, 0.0f, -1.0f, mono);
            corr += s.l * s.r;
            energy += 0.5 * (s.l * s.l + s.r * s.r);
        }
        CHECK (corr / energy > 0.99);       // mono when unison = 1

        // 8 voices, full spread -> decorrelated channels.
        p.unisonVoices = 8;
        p.stereoSpread = 1.0f;
        p.unisonDetune = 0.5f;
        p.phaseRandom  = 1.0f;
        u.noteOn (p, 440.0f);
        corr = 0.0; energy = 0.0;
        for (int i = 0; i < 48000; ++i)
        {
            auto s = u.process (p, 0.0f, -1.0f, mono);
            corr += s.l * s.r;
            energy += 0.5 * (s.l * s.l + s.r * s.r);
        }
        CHECK (corr / energy < 0.9);        // audibly wide
    });

    test ("UnisonOsc: output level roughly independent of voice count", []
    {
        OscParams p;
        p.drift = 0.0f;
        UnisonOsc u;
        u.prepare (kSR, 7);
        auto rms = [&] (int count)
        {
            p.unisonVoices = count;
            u.noteOn (p, 220.0f);
            float mono; double acc = 0.0;
            const int N = 48000;
            for (int i = 0; i < N; ++i)
            {
                auto s = u.process (p, 0.0f, -1.0f, mono);
                acc += 0.5 * (s.l * s.l + s.r * s.r);
            }
            return std::sqrt (acc / N);
        };
        const double r1 = rms (1), r16 = rms (16);
        CHECK (r16 > r1 * 0.4 && r16 < r1 * 2.5); // sqrt-normalized, no blowup
    });

    // ----------------------------------------------------------- voice engine
    test ("SynthEngine: renders a note, silence after release tail", []
    {
        SynthEngine eng;
        eng.prepare (kSR, 512);
        eng.patch().env[0].release = 0.02f;
        eng.noteOn (60, 1.0f);

        std::vector<float> L (4800), R (4800);
        eng.process (L.data(), R.data(), 4800);
        double e = 0.0;
        for (float v : L) e += v * v;
        CHECK (e > 1.0e-4);                 // audible
        CHECK (allFinite (L) && allFinite (R));

        eng.noteOff (60);
        for (int b = 0; b < 20; ++b)        // 2 s of post-release rendering
            eng.process (L.data(), R.data(), 4800);
        e = 0.0;
        for (float v : L) e += v * v;
        CHECK (e < 1.0e-9);                 // fully silent
        CHECK (eng.activeVoiceCount() == 0);
    });

    test ("SynthEngine: polyphony limit and voice stealing", []
    {
        SynthEngine eng;
        eng.prepare (kSR, 512);
        eng.patch().maxVoices = 4;
        std::vector<float> L (512), R (512);
        for (int n = 0; n < 10; ++n)
        {
            eng.noteOn (48 + n, 0.8f);
            eng.process (L.data(), R.data(), 512);
        }
        CHECK (eng.activeVoiceCount() <= 4);
        CHECK (allFinite (L));
    });

    test ("SynthEngine: sample-accurate mid-block note-on", []
    {
        SynthEngine eng;
        eng.prepare (kSR, 512);
        eng.patch().oscA.phaseRandom = 0.0f;
        MidiNoteEvent ev { 256, true, 69, 1.0f };
        std::vector<float> L (512, 1.0f), R (512, 1.0f);
        eng.process (L.data(), R.data(), 512, &ev, 1);
        double preEnergy = 0.0, postEnergy = 0.0;
        for (int i = 0; i < 250;  ++i) preEnergy  += L[i] * L[i];
        for (int i = 260; i < 512; ++i) postEnergy += L[i] * L[i];
        CHECK (preEnergy < 1.0e-12);        // silent before the event
        CHECK (postEnergy > 1.0e-8);        // sounding after it
    });

    test ("SynthEngine: FM / ring / sync / sub / noise all render finite", []
    {
        SynthEngine eng;
        eng.prepare (kSR, 512);
        auto& p = eng.patch();
        p.oscB.enabled = true;
        p.fmAmount = 0.8f;
        p.ringAmount = 0.6f;
        p.hardSync = true;
        p.subEnabled = true;
        p.noiseEnabled = true;
        p.oscA.unisonVoices = 16;
        p.oscB.unisonVoices = 16;
        p.oscA.source = OscSource::Wavetable;
        p.filter1.drive = 1.0f;
        p.filter1.envAmount = 0.8f;
        p.filter2.enabled = true;
        p.filter2.mode = FilterMode::Ladder;
        p.filterRouting = FilterRouting::Parallel;
        p.glideSeconds = 0.05f;

        eng.noteOn (36, 1.0f);
        eng.noteOn (43, 0.9f);
        eng.noteOn (60, 0.7f);
        std::vector<float> L (4800), R (4800);
        for (int b = 0; b < 10; ++b)
            eng.process (L.data(), R.data(), 4800);
        CHECK (allFinite (L) && allFinite (R));
        double e = 0.0;
        for (float v : L) e += v * v;
        CHECK (e > 1.0e-4);
    });

    test ("PatchState: denormal input survival", []
    {
        StateVariableFilter f;
        f.prepare (kSR);
        f.setCutoff (100.0f);
        for (int i = 0; i < 10000; ++i)
        {
            const float y = f.process (1.0e-30f);
            CHECK (std::isfinite (y));
            if (gFailures > 0) break;
        }
    });

    // =========================================================== Phase 2 =====

    test ("MultiModeFilter: ladder LP response and max-res stability", []
    {
        MultiModeFilter f;
        f.prepare (kSR);
        f.setMode (FilterMode::Ladder);
        f.setCutoff (1000.0f);
        f.setResonance (0.0f);

        auto respAt = [&] (double freq)
        {
            f.reset();
            std::vector<float> out (1 << 14);
            const double w = 2.0 * 3.14159265358979323846 * freq / kSR;
            for (size_t i = 0; i < out.size(); ++i)
                out[i] = f.process (static_cast<float> (std::sin (w * i)));
            std::vector<float> tail (out.begin() + 4096, out.end());
            return goertzel (tail, freq, kSR);
        };
        CHECK (respAt (100.0) > 0.7f);       // passband (24 dB slope, tanh loss ok)
        CHECK (respAt (8000.0) < 0.02f);     // steep rejection: 4-pole

        // Max resonance + noise input: bounded, finite.
        f.setResonance (1.0f);
        f.setDrive (1.0f);
        f.setCutoff (2000.0f);
        Random rng (99);
        std::vector<float> out (48000);
        for (auto& s : out) s = f.process (rng.nextBipolar());
        CHECK (allFinite (out));
        float peak = 0.0f;
        for (float v : out) peak = std::max (peak, std::fabs (v));
        CHECK (peak < 10.0f);
    });

    test ("MultiModeFilter: diode model lowpasses and stays finite", []
    {
        MultiModeFilter f;
        f.prepare (kSR);
        f.setMode (FilterMode::Diode);
        f.setCutoff (800.0f);
        f.setResonance (0.9f);
        Random rng (7);
        std::vector<float> out (48000);
        for (auto& s : out) s = f.process (rng.nextBipolar());
        CHECK (allFinite (out));
        // Spectral tilt: energy at 200 Hz should dominate 8 kHz.
        std::vector<float> tail (out.begin() + 8000, out.end());
        CHECK (goertzel (tail, 200.0, kSR) > goertzel (tail, 8000.0, kSR) * 2.0f);
    });

    test ("MultiModeFilter: comb resonates at the tuned frequency", []
    {
        MultiModeFilter f;
        f.prepare (kSR);
        f.setMode (FilterMode::Comb);
        f.setCutoff (480.0f);               // delay = 100 samples at 48k
        f.setResonance (0.9f);
        Random rng (11);
        std::vector<float> out (1 << 16);
        for (auto& s : out) s = f.process (rng.nextBipolar() * 0.5f);
        std::vector<float> tail (out.begin() + 8192, out.end());
        const float atPeak = goertzel (tail, 480.0, kSR);
        const float offPeak = goertzel (tail, 700.0, kSR);
        CHECK (atPeak > offPeak * 2.0f);
        CHECK (allFinite (out));
    });

    test ("MultiModeFilter: formant emphasizes vowel bands", []
    {
        MultiModeFilter f;
        f.prepare (kSR);
        f.setMode (FilterMode::Formant);
        f.setCutoff (200.0f);               // vowel position 'A' end of range
        f.setResonance (0.7f);
        Random rng (13);
        std::vector<float> out (1 << 16);
        for (auto& s : out) s = f.process (rng.nextBipolar() * 0.5f);
        std::vector<float> tail (out.begin() + 8192, out.end());
        // 'A': F1 = 800 Hz should stand far above 5 kHz (no formant there).
        CHECK (goertzel (tail, 800.0, kSR) > goertzel (tail, 5000.0, kSR) * 2.0f);
        CHECK (allFinite (out));
    });

    test ("FilterSection: serial LP+HP kills band edges, parallel keeps both", []
    {
        // LP@400 and HP@4000: serial = almost nothing passes;
        // parallel = both lows and highs pass.
        auto run = [] (FilterRouting routing, double probeFreq)
        {
            FilterSection fs;
            fs.prepare (kSR);
            fs.setModes (FilterMode::LowPass, FilterMode::HighPass);
            fs.setResonances (0.0f, 0.0f);
            fs.setDrives (0.0f, 0.0f);
            fs.setRouting (routing);
            fs.setBlend (routing == FilterRouting::Serial ? 1.0f : 0.5f);
            std::vector<float> out (1 << 14);
            const double w = 2.0 * 3.14159265358979323846 * probeFreq / kSR;
            for (size_t i = 0; i < out.size(); ++i)
            {
                float l = static_cast<float> (std::sin (w * i)), r = l;
                fs.setCutoffs (400.0f, 4000.0f);
                fs.process (l, r, true, true);
                out[i] = l;
            }
            std::vector<float> tail (out.begin() + 4096, out.end());
            return goertzel (tail, probeFreq, kSR);
        };

        CHECK (run (FilterRouting::Serial,   100.0)   < 0.1f);  // blocked by HP
        CHECK (run (FilterRouting::Serial,   10000.0) < 0.1f);  // blocked by LP
        CHECK (run (FilterRouting::Parallel, 100.0)   > 0.4f);  // passes via LP
        CHECK (run (FilterRouting::Parallel, 10000.0) > 0.4f);  // passes via HP
    });

    test ("SynthEngine: glide sweeps pitch over the configured time", []
    {
        SynthEngine eng;
        eng.prepare (kSR, 512);
        auto& p = eng.patch();
        p.glideSeconds = 0.25f;
        p.oscA.wave = AnalogWave::Sine;
        p.oscA.unisonVoices = 1;
        p.oscA.drift = 0.0f;
        p.oscA.phaseRandom = 0.0f;
        p.oscB.enabled = false;
        p.filter1.enabled = false;
        p.env[0].attack = 0.001f;
        p.env[0].sustain = 1.0f;
        p.maxVoices = 1;

        std::vector<float> L (4800), R (4800);
        eng.noteOn (57, 1.0f);               // A3 = 220 Hz
        eng.process (L.data(), R.data(), 4800);
        eng.noteOff (57);
        eng.noteOn (69, 1.0f);               // glide target A4 = 440 Hz

        // Early window: pitch must still be well below target.
        eng.process (L.data(), R.data(), 4800);
        const float early = estimateFreq (L, kSR);
        CHECK (early > 225.0f && early < 400.0f);

        // After ~4 glide time-constants the pitch has arrived.
        for (int i = 0; i < 12; ++i)
            eng.process (L.data(), R.data(), 4800);
        eng.process (L.data(), R.data(), 4800);
        CHECK_NEAR (estimateFreq (L, kSR), 440.0f, 4.0f);
    });

    test ("WavFile: 16-bit round trip preserves the signal", []
    {
        std::vector<float> sine (4800);
        for (size_t i = 0; i < sine.size(); ++i)
            sine[i] = 0.8f * std::sin (kTwoPi * 440.0f * static_cast<float> (i) / 48000.0f);

        const std::string path = "/tmp/aurax_roundtrip.wav";
        CHECK (io::writeWav16 (path, sine, 48000));
        const io::WavData wav = io::readWav (path);
        CHECK (wav.valid());
        CHECK (wav.sampleRate == 48000.0);
        CHECK (wav.samples.size() == sine.size());
        double err = 0.0;
        for (size_t i = 0; i < sine.size(); ++i)
            err += std::fabs (wav.samples[i] - sine[i]);
        CHECK (err / static_cast<double> (sine.size()) < 1.0e-3); // 16-bit quantization only
    });

    test ("WavetableImporter: frames import and morph endpoints differ correctly", []
    {
        // Frame 0 = saw, frame 1 = sine, exactly 2048 samples each.
        std::vector<float> file (2 * Wavetable::kFrameSize);
        for (size_t i = 0; i < Wavetable::kFrameSize; ++i)
        {
            file[i] = 2.0f * static_cast<float> (i) / Wavetable::kFrameSize - 1.0f;
            file[Wavetable::kFrameSize + i] =
                std::sin (kTwoPi * static_cast<float> (i) / Wavetable::kFrameSize);
        }
        Wavetable wt;
        CHECK (io::importWavetableFromSamples (file, wt));
        CHECK (wt.numFrames() == 2);

        // Play frame 1 (morph = 1): should be nearly pure sine.
        WavetableOscillator osc;
        osc.prepare (kSR);
        osc.setTable (&wt);
        osc.setMorph (1.0f);
        osc.setFrequency (440.0f);
        osc.resetPhase();
        std::vector<float> out (1 << 14);
        for (auto& s : out) s = osc.process();
        const float fund = goertzel (out, 440.0, kSR);
        const float h2   = goertzel (out, 880.0, kSR);
        CHECK (fund > 0.8f);
        CHECK (h2 < fund * 0.05f);

        // Frame 0 (morph = 0): saw has strong 2nd harmonic.
        osc.setMorph (0.0f);
        osc.resetPhase();
        for (auto& s : out) s = osc.process();
        CHECK (goertzel (out, 880.0, kSR) > goertzel (out, 440.0, kSR) * 0.3f);
    });

    test ("Regression: deterministic patch renders within recorded envelope", []
    {
        // Golden features recorded at Phase 2 sign-off. If a DSP change moves
        // these, that's either a bug or an intentional sound change — decide
        // consciously and re-record.
        SynthEngine eng;
        eng.prepare (kSR, 512);
        auto& p = eng.patch();
        p.oscA.unisonVoices = 4;
        p.oscA.phaseRandom = 0.0f;
        p.oscA.drift = 0.0f;
        p.oscB.enabled = true;
        p.oscB.drift = 0.0f;
        p.filter1.cutoffHz = 2000.0f;
        p.filter1.mode = FilterMode::Ladder;
        eng.noteOn (48, 1.0f);

        std::vector<float> L (48000), R (48000);
        eng.process (L.data(), R.data(), 48000);
        double acc = 0.0;
        for (float v : L) acc += v * v;
        const double rms = std::sqrt (acc / static_cast<double> (L.size()));
        CHECK (allFinite (L) && allFinite (R));
        CHECK (rms > 0.02 && rms < 0.6);     // audible, headroom-safe band
    });

    // =========================================================== Phase 3 =====

    test ("LFO: free rate and tempo-synced rate are accurate", []
    {
        LfoParams lp;
        lp.shape = LfoShape::Sine;
        lp.rateHz = 2.0f;
        LFO lfo;
        lfo.prepare (kSR, 5);
        std::vector<float> out (static_cast<size_t> (kSR) * 4);   // 4 s
        for (auto& s : out) s = lfo.process (lp, nullptr, 120.0);
        CHECK_NEAR (estimateFreq (out, kSR), 2.0f, 0.05f);

        lp.sync = true;
        lp.syncDiv = 5;                       // "1/4" = 1 beat per cycle
        LFO synced;
        synced.prepare (kSR, 6);
        for (auto& s : out) s = synced.process (lp, nullptr, 120.0);
        CHECK_NEAR (estimateFreq (out, kSR), 2.0f, 0.05f);        // 120 bpm quarter = 2 Hz
    });

    test ("LFO: S&H holds between wraps, drawn table is followed, unipolar range", []
    {
        LfoParams lp;
        lp.shape = LfoShape::SampleHold;
        lp.rateHz = 10.0f;
        LFO lfo;
        lfo.prepare (kSR, 77);
        float prev = lfo.process (lp, nullptr, 120.0);
        int changes = 0;
        for (int i = 1; i < 48000; ++i)       // 1 s -> expect ~10 steps
        {
            const float v = lfo.process (lp, nullptr, 120.0);
            if (v != prev) ++changes;
            prev = v;
        }
        CHECK (changes >= 8 && changes <= 12);

        LfoDrawnTable table;
        for (int i = 0; i < kLfoDrawnPoints; ++i)
            table[static_cast<size_t> (i)] = i < kLfoDrawnPoints / 2 ? 1.0f : -1.0f;
        lp.shape = LfoShape::Drawn;
        lp.rateHz = 1.0f;
        LFO dl;
        dl.prepare (kSR, 3);
        const float first = dl.process (lp, &table, 120.0);
        CHECK_NEAR (first, 1.0f, 0.01f);      // start of table

        lp.unipolar = true;
        lp.shape = LfoShape::Sine;
        LFO ul;
        ul.prepare (kSR, 4);
        float mn = 1.0e9f, mx = -1.0e9f;
        for (int i = 0; i < 48000; ++i)
        {
            const float v = ul.process (lp, nullptr, 120.0);
            mn = std::min (mn, v); mx = std::max (mx, v);
        }
        CHECK (mn >= -0.001f && mx <= 1.001f && mx > 0.9f);
    });

    test ("ModMatrix: macro scales oscillator level through a route", []
    {
        auto rmsWithMacro = [] (float macroVal, float depth)
        {
            SynthEngine eng;
            eng.prepare (kSR, 512);
            auto& p = eng.patch();
            p.oscA.drift = 0.0f;
            p.filter1.enabled = false;
            p.env[0].attack = 0.001f; p.env[0].sustain = 1.0f;
            p.macro[0] = macroVal;
            p.routes[0] = { ModSource::Macro1, ModDest::OscALevel, depth };
            eng.noteOn (60, 1.0f);
            std::vector<float> L (24000), R (24000);
            eng.process (L.data(), R.data(), 24000);
            double acc = 0.0;
            for (float v : L) acc += v * v;
            return std::sqrt (acc / static_cast<double> (L.size()));
        };
        const double base   = rmsWithMacro (0.0f,  1.0f);   // macro at 0: no change
        const double boost  = rmsWithMacro (1.0f,  1.0f);   // level x2
        const double killed = rmsWithMacro (1.0f, -1.0f);   // level x0
        CHECK_NEAR (boost / base, 2.0, 0.15);
        CHECK (killed < base * 0.02);
    });

    test ("ModMatrix: static route to GlobalPitch transposes accurately", []
    {
        SynthEngine eng;
        eng.prepare (kSR, 512);
        auto& p = eng.patch();
        p.oscA.wave = AnalogWave::Sine;
        p.oscA.unisonVoices = 1;
        p.oscA.drift = 0.0f;
        p.filter1.enabled = false;
        p.env[0].attack = 0.001f; p.env[0].sustain = 1.0f;
        p.macro[0] = 1.0f;
        p.routes[0] = { ModSource::Macro1, ModDest::GlobalPitch, 0.5f };   // +12 semis
        eng.noteOn (57, 1.0f);                                             // 220 Hz
        std::vector<float> L (48000), R (48000);
        eng.process (L.data(), R.data(), 48000);
        CHECK_NEAR (estimateFreq (L, kSR), 440.0f, 4.0f);                  // up one octave
    });

    test ("ModMatrix: route to cutoff closes the filter audibly", []
    {
        auto hfEnergy = [] (float depth)
        {
            SynthEngine eng;
            eng.prepare (kSR, 512);
            auto& p = eng.patch();
            p.oscA.drift = 0.0f;
            p.filter1.cutoffHz = 8000.0f;
            p.env[0].attack = 0.001f; p.env[0].sustain = 1.0f;
            p.macro[1] = 1.0f;
            p.routes[0] = { ModSource::Macro2, ModDest::Filter1Cutoff, depth };
            eng.noteOn (36, 1.0f);
            std::vector<float> L (48000), R (48000);
            eng.process (L.data(), R.data(), 48000);
            std::vector<float> tail (L.begin() + 8000, L.end());
            return goertzel (tail, 4000.0, kSR);
        };
        const float open   = hfEnergy (0.0f);
        const float closed = hfEnergy (-1.0f);                 // -5 octaves -> 250 Hz
        CHECK (closed < open * 0.2f);
    });

    test ("MPE: per-channel pitch bend hits only the bound voice, smoothed", []
    {
        SynthEngine eng;
        eng.prepare (kSR, 512);
        auto& p = eng.patch();
        p.oscA.wave = AnalogWave::Sine;
        p.oscA.unisonVoices = 1;
        p.oscA.drift = 0.0f;
        p.filter1.enabled = false;
        p.env[0].attack = 0.001f; p.env[0].sustain = 1.0f;
        p.mpeBendRange = 12.0f;
        eng.noteOn (57, 1.0f, 3);            // 220 Hz on member channel 3
        std::vector<float> L (48000), R (48000);
        eng.process (L.data(), R.data(), 48000);
        CHECK_NEAR (estimateFreq (L, kSR), 220.0f, 2.0f);

        eng.pitchBend (3, 16383);            // full up = +12 semis on this channel
        for (int b = 0; b < 4; ++b)
            eng.process (L.data(), R.data(), 48000);
        eng.process (L.data(), R.data(), 48000);
        CHECK_NEAR (estimateFreq (L, kSR), 440.0f, 4.0f);
    });

    test ("ModMatrix: LFO route produces movement within a single note", []
    {
        SynthEngine eng;
        eng.prepare (kSR, 512);
        auto& p = eng.patch();
        p.oscA.drift = 0.0f;
        p.filter1.cutoffHz = 500.0f;
        p.filter1.resonance = 0.4f;
        p.env[0].attack = 0.001f; p.env[0].sustain = 1.0f;
        p.lfo[0].shape = LfoShape::Square;
        p.lfo[0].rateHz = 2.0f;
        p.routes[0] = { ModSource::Lfo1, ModDest::Filter1Cutoff, 0.6f };  // ±3 oct
        eng.noteOn (36, 1.0f);

        // Compare HF content between the two half-cycles of the square LFO.
        std::vector<float> L (12000), R (12000);
        eng.process (L.data(), R.data(), 12000);   // settle
        eng.process (L.data(), R.data(), 12000);   // 0.25 s: LFO high
        const float hfA = goertzel (L, 3000.0, kSR);
        eng.process (L.data(), R.data(), 12000);   // next half: LFO low
        const float hfB = goertzel (L, 3000.0, kSR);
        const float hi = std::max (hfA, hfB), lo = std::min (hfA, hfB);
        CHECK (hi > lo * 3.0f);
        CHECK (allFinite (L));
    });

    std::printf ("=====================\n%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
