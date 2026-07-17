#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace aura;

AuraXProcessor::AuraXProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "AURAX_PARAMS", params::createLayout())
{
    eventScratch_.reserve (256);
}

void AuraXProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine_.prepare (sampleRate, samplesPerBlock);
    loader_.setEngineSampleRate (sampleRate);
}

bool AuraXProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void AuraXProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    updatePatchFromParameters();

    if (auto* ph = getPlayHead())
        if (const auto pos = ph->getPosition())
            if (const auto bpm = pos->getBpm())
                engine_.setTempo (*bpm);

    eventScratch_.clear();
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        const int ch = msg.getChannel();
        if (msg.isNoteOn())
            eventScratch_.push_back ({ meta.samplePosition, true, msg.getNoteNumber(),
                                       msg.getFloatVelocity(), ch });
        else if (msg.isNoteOff())
            eventScratch_.push_back ({ meta.samplePosition, false, msg.getNoteNumber(), 0.0f, ch });
        else if (msg.isPitchWheel())
            engine_.pitchBend (ch, msg.getPitchWheelValue());
        else if (msg.isChannelPressure())
            engine_.channelPressure (ch, msg.getChannelPressureValue() / 127.0f);
        else if (msg.isAftertouch())      // poly AT: route like pressure
            engine_.channelPressure (ch, msg.getAfterTouchValue() / 127.0f);
        else if (msg.isController() && msg.getControllerNumber() == 74)
            engine_.slide (ch, msg.getControllerValue() / 127.0f);
        else if (msg.isController() && msg.getControllerNumber() == 1)
            engine_.modWheel (msg.getControllerValue() / 127.0f);
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
            engine_.allNotesOff();
    }

    engine_.process (buffer.getWritePointer (0), buffer.getWritePointer (1),
                     buffer.getNumSamples(),
                     eventScratch_.data(), static_cast<int> (eventScratch_.size()));
}

// ------------------------------------------------------------- mod routes
std::array<aura::dsp::ModRoute, aura::dsp::kMaxModRoutes> AuraXProcessor::getModRoutes() const
{
    const juce::SpinLock::ScopedLockType sl (routeLock_);
    return routeStaging_;
}

void AuraXProcessor::setModRoute (int slot, aura::dsp::ModSource src,
                                  aura::dsp::ModDest dest, float depth)
{
    if (slot < 0 || slot >= aura::dsp::kMaxModRoutes)
        return;
    {
        const juce::SpinLock::ScopedLockType sl (routeLock_);
        routeStaging_[static_cast<size_t> (slot)] = { src, dest, depth };
    }
    routesDirty_ = true;
    ++routesVersion_;
}

void AuraXProcessor::clearModRoute (int slot)
{
    setModRoute (slot, aura::dsp::ModSource::None, aura::dsp::ModDest::None, 0.0f);
}

int AuraXProcessor::addModRoute (aura::dsp::ModSource src, aura::dsp::ModDest dest, float depth)
{
    const juce::SpinLock::ScopedLockType sl (routeLock_);
    for (int i = 0; i < aura::dsp::kMaxModRoutes; ++i)
        if (! routeStaging_[static_cast<size_t> (i)].isActive())
        {
            routeStaging_[static_cast<size_t> (i)] = { src, dest, depth };
            routesDirty_ = true;
            ++routesVersion_;
            return i;
        }
    return -1;
}

void AuraXProcessor::updatePatchFromParameters()
{
    using namespace params;
    auto& p = engine_.patch();
    auto f  = [this] (const juce::String& pid) { return apvts.getRawParameterValue (pid)->load(); };

    auto readOsc = [&] (dsp::OscParams& o, const juce::String& sfx)
    {
        o.enabled      = f (id::oscEnabled + sfx) > 0.5f;
        o.source       = f (id::oscSource + sfx) > 0.5f ? dsp::OscSource::Wavetable
                                                        : dsp::OscSource::Analog;
        o.wave         = static_cast<dsp::AnalogWave> (static_cast<int> (f (id::oscWave + sfx)));
        o.wtMorph      = f (id::oscMorph + sfx);
        o.level        = f (id::oscLevel + sfx);
        o.pan          = f (id::oscPan + sfx);
        o.octave       = static_cast<int> (f (id::oscOctave + sfx));
        o.semitones    = static_cast<int> (f (id::oscSemi + sfx));
        o.fineCents    = f (id::oscFine + sfx);
        o.bend         = f (id::oscBend + sfx);
        o.pulseWidth   = f (id::oscPW + sfx);
        o.unisonVoices = static_cast<int> (f (id::oscUnison + sfx));
        o.unisonDetune = f (id::oscDetune + sfx);
        o.stereoSpread = f (id::oscSpread + sfx);
        o.phaseRandom  = f (id::oscPhaseRnd + sfx);
        o.drift        = f (id::oscDrift + sfx);
    };
    readOsc (p.oscA, "A");
    readOsc (p.oscB, "B");

    p.fmAmount   = f (id::fmAmount);
    p.ringAmount = f (id::ringAmount);
    p.hardSync   = f (id::hardSync) > 0.5f;

    p.subEnabled = f (id::subEnabled) > 0.5f;
    p.subShape   = static_cast<dsp::SubOscillator::Shape> (static_cast<int> (f (id::subShape)));
    p.subOctave  = static_cast<int> (f (id::subOctave));
    p.subLevel   = f (id::subLevel);

    p.noiseEnabled = f (id::noiseEnabled) > 0.5f;
    p.noiseMode    = static_cast<dsp::NoiseOscillator::Mode> (static_cast<int> (f (id::noiseMode)));
    p.noiseLevel   = f (id::noiseLevel);

    p.filter1.enabled   = f (id::filterEnabled) > 0.5f;
    p.filter1.mode      = static_cast<dsp::FilterMode> (static_cast<int> (f (id::filterMode)));
    p.filter1.cutoffHz  = f (id::filterCutoff);
    p.filter1.resonance = f (id::filterRes);
    p.filter1.drive     = f (id::filterDrive);
    p.filter1.keyTrack  = f (id::filterKeyTrk);
    p.filter1.envAmount = f (id::filterEnvAmt);

    p.filter2.enabled   = f (id::filter2Enabled) > 0.5f;
    p.filter2.mode      = static_cast<dsp::FilterMode> (static_cast<int> (f (id::filter2Mode)));
    p.filter2.cutoffHz  = f (id::filter2Cutoff);
    p.filter2.resonance = f (id::filter2Res);
    p.filter2.drive     = f (id::filter2Drive);
    p.filter2.keyTrack  = f (id::filter2KeyTrk);
    p.filter2.envAmount = f (id::filter2EnvAmt);

    p.filterRouting = f (id::filterRouting) > 0.5f ? dsp::FilterRouting::Parallel
                                                   : dsp::FilterRouting::Serial;
    p.filterBlend   = f (id::filterBlend);
    p.glideSeconds  = f (id::glideTime);

    for (int e = 0; e < dsp::PatchState::kNumEnvelopes; ++e)
    {
        p.env[e].attack  = f (id::env (e, "A"));
        p.env[e].decay   = f (id::env (e, "D"));
        p.env[e].sustain = f (id::env (e, "S"));
        p.env[e].release = f (id::env (e, "R"));
    }

    for (int l = 0; l < dsp::PatchState::kNumLfos; ++l)
    {
        p.lfo[l].shape    = static_cast<dsp::LfoShape> (static_cast<int> (f (id::lfo (l, "Shape"))));
        p.lfo[l].rateHz   = f (id::lfo (l, "Rate"));
        p.lfo[l].sync     = f (id::lfo (l, "Sync")) > 0.5f;
        p.lfo[l].syncDiv  = static_cast<int> (f (id::lfo (l, "Div")));
        p.lfo[l].phase01  = f (id::lfo (l, "Phase"));
        p.lfo[l].unipolar = f (id::lfo (l, "Uni")) > 0.5f;
        p.lfo[l].retrig   = f (id::lfo (l, "Retrig")) > 0.5f;
    }
    for (int m = 0; m < 4; ++m)
        p.macro[m] = f (id::macro (m));

    // Mod routes: copy staging when the UI changed it. Try-lock only — if the
    // UI holds the lock this instant, we keep last block's routes (inaudible).
    if (routesDirty_.load (std::memory_order_acquire))
    {
        const juce::SpinLock::ScopedTryLockType tl (routeLock_);
        if (tl.isLocked())
        {
            std::copy (routeStaging_.begin(), routeStaging_.end(), p.routes.begin());
            routesDirty_.store (false, std::memory_order_release);
        }
    }

    p.masterGain = f (id::masterGain);
    p.maxVoices  = static_cast<int> (f (id::polyphony));
}

void AuraXProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();

    juce::ValueTree routesTree ("MODROUTES");
    const auto routes = getModRoutes();
    for (int i = 0; i < aura::dsp::kMaxModRoutes; ++i)
    {
        const auto& r = routes[static_cast<size_t> (i)];
        if (! r.isActive())
            continue;
        juce::ValueTree rt ("R");
        rt.setProperty ("slot", i, nullptr);
        rt.setProperty ("src",  static_cast<int> (r.source), nullptr);
        rt.setProperty ("dst",  static_cast<int> (r.dest), nullptr);
        rt.setProperty ("dep",  r.depth, nullptr);
        routesTree.appendChild (rt, nullptr);
    }
    state.appendChild (routesTree, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void AuraXProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);

    {
        const juce::SpinLock::ScopedLockType sl (routeLock_);
        routeStaging_.fill ({});
        const auto routesTree = state.getChildWithName ("MODROUTES");
        for (const auto& rt : routesTree)
        {
            const int slot = rt.getProperty ("slot", -1);
            if (slot < 0 || slot >= aura::dsp::kMaxModRoutes)
                continue;
            routeStaging_[static_cast<size_t> (slot)] = {
                static_cast<aura::dsp::ModSource> (static_cast<int> (rt.getProperty ("src"))),
                static_cast<aura::dsp::ModDest>   (static_cast<int> (rt.getProperty ("dst"))),
                static_cast<float> (rt.getProperty ("dep")) };
        }
    }
    routesDirty_ = true;
    ++routesVersion_;

    state.removeChild (state.getChildWithName ("MODROUTES"), nullptr);
    apvts.replaceState (state);
}

juce::AudioProcessorEditor* AuraXProcessor::createEditor()
{
    return new AuraXEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AuraXProcessor();
}
