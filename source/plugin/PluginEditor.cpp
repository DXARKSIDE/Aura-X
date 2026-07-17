#include "PluginEditor.h"

using aura::ui::Palette;
using aura::dsp::ModDest;
using aura::dsp::ModSource;

AuraXEditor::AuraXEditor (AuraXProcessor& p)
    : AudioProcessorEditor (p), processor_ (p)
{
    setLookAndFeel (&lnf_);

    title_.setText ("AURA X", juce::dontSendNotification);
    title_.setFont (aura::ui::AuraLookAndFeel::getUIFont (26.0f).boldened());
    title_.setColour (juce::Label::textColourId, juce::Colour (Palette::text));
    addAndMakeVisible (title_);

    tagline_.setText ("Shape Emotion Into Sound.", juce::dontSendNotification);
    tagline_.setColour (juce::Label::textColourId, juce::Colour (Palette::textDim));
    addAndMakeVisible (tagline_);

    voiceCount_.setJustificationType (juce::Justification::centredRight);
    voiceCount_.setColour (juce::Label::textColourId, juce::Colour (Palette::accent));
    addAndMakeVisible (voiceCount_);

    dropHint_.setText ("Drop WAV: Osc panel = wavetable | elsewhere = noise sample",
                       juce::dontSendNotification);
    dropHint_.setJustificationType (juce::Justification::centred);
    dropHint_.setColour (juce::Label::textColourId, juce::Colour (Palette::accent));
    dropHint_.setVisible (false);
    addAndMakeVisible (dropHint_);

    // --- Knobs (dest = drag-and-drop modulation target) ------------------------
    makeKnob (levelA_,  "oscLevelA",  "Level",  ModDest::OscALevel);
    makeKnob (detuneA_, "oscDetuneA", "Detune");
    makeKnob (unisonA_, "oscUnisonA", "Unison");
    makeKnob (bendA_,   "oscBendA",   "Bend");
    makeKnob (morphA_,  "oscMorphA",  "Morph",  ModDest::OscAMorph);
    makeKnob (levelB_,  "oscLevelB",  "Level",  ModDest::OscBLevel);
    makeKnob (detuneB_, "oscDetuneB", "Detune");
    makeKnob (unisonB_, "oscUnisonB", "Unison");
    makeKnob (bendB_,   "oscBendB",   "Bend");
    makeKnob (morphB_,  "oscMorphB",  "Morph",  ModDest::OscBMorph);
    makeKnob (fm_,      "fmAmount",   "FM",     ModDest::FmAmount);
    makeKnob (ring_,    "ringAmount", "Ring",   ModDest::RingAmount);
    makeKnob (cutoff1_, "filterCutoff",  "Cutoff", ModDest::Filter1Cutoff);
    makeKnob (res1_,    "filterRes",     "Res",    ModDest::Filter1Res);
    makeKnob (drive1_,  "filterDrive",   "Drive",  ModDest::Filter1Drive);
    makeKnob (envAmt1_, "filterEnvAmt",  "Env 2");
    makeKnob (cutoff2_, "filter2Cutoff", "Cutoff", ModDest::Filter2Cutoff);
    makeKnob (res2_,    "filter2Res",    "Res",    ModDest::Filter2Res);
    makeKnob (drive2_,  "filter2Drive",  "Drive",  ModDest::Filter2Drive);
    makeKnob (envAmt2_, "filter2EnvAmt", "Env 3");
    makeKnob (blend_,   "filterBlend",   "Blend",  ModDest::FilterBlend);
    makeKnob (attack_,  "env1A", "A");
    makeKnob (decay_,   "env1D", "D");
    makeKnob (sustain_, "env1S", "S");
    makeKnob (release_, "env1R", "R");
    makeKnob (glide_,   "glideTime",  "Glide");
    makeKnob (master_,  "masterGain", "Master", ModDest::AmpGain);
    for (int m = 0; m < 4; ++m)
        makeKnob (macro_[m], aura::params::id::macro (m), "Macro " + juce::String (m + 1));

    // --- Combos ------------------------------------------------------------------
    auto setupCombo = [this] (juce::ComboBox& box, const juce::StringArray& items,
                              const juce::String& pid, auto& attach)
    {
        box.addItemList (items, 1);
        addAndMakeVisible (box);
        attach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
            processor_.apvts, pid, box);
    };
    setupCombo (waveA_, { "Sine", "Triangle", "Saw", "Square" }, "oscWaveA", waveAAttach_);
    setupCombo (waveB_, { "Sine", "Triangle", "Saw", "Square" }, "oscWaveB", waveBAttach_);
    setupCombo (filter1Mode_, aura::params::filterModes(), "filterMode",  f1ModeAttach_);
    setupCombo (filter2Mode_, aura::params::filterModes(), "filter2Mode", f2ModeAttach_);
    setupCombo (routing_, { "Serial", "Parallel" }, "filterRouting", routingAttach_);

    // --- LFO panel ------------------------------------------------------------------
    for (int i = 1; i <= 8; ++i)
        lfoSelect_.addItem ("LFO " + juce::String (i), i);
    lfoSelect_.setSelectedId (1, juce::dontSendNotification);
    lfoSelect_.onChange = [this] { rebindLfoPanel (lfoSelect_.getSelectedId() - 1); };
    addAndMakeVisible (lfoSelect_);
    addAndMakeVisible (lfoShape_);
    addAndMakeVisible (lfoDiv_);
    addAndMakeVisible (lfoSync_);
    addAndMakeVisible (lfoUni_);
    addAndMakeVisible (lfoRetrig_);
    makeKnob (lfoRate_,  "lfo1Rate",  "Rate");
    makeKnob (lfoPhase_, "lfo1Phase", "Phase");
    rebindLfoPanel (0);

    // --- Source badges -----------------------------------------------------------------
    auto addBadge = [this] (ModSource s, const juce::String& text)
    {
        auto b = std::make_unique<aura::ui::ModSourceBadge> (s, text);
        addAndMakeVisible (*b);
        badges_.push_back (std::move (b));
    };
    for (int i = 2; i < 6; ++i)   // Env 3..6 (1=amp, 2=F1 have built-in jobs)
        addBadge (static_cast<ModSource> (static_cast<int> (ModSource::Env1) + i),
                  "ENV " + juce::String (i + 1));
    for (int i = 0; i < 8; ++i)
        addBadge (static_cast<ModSource> (static_cast<int> (ModSource::Lfo1) + i),
                  "LFO " + juce::String (i + 1));
    for (int i = 0; i < 4; ++i)
        addBadge (static_cast<ModSource> (static_cast<int> (ModSource::Macro1) + i),
                  "MAC " + juce::String (i + 1));
    addBadge (ModSource::Velocity,   "VEL");
    addBadge (ModSource::KeyFollow,  "KEY");
    addBadge (ModSource::NoteRandom, "RND");
    addBadge (ModSource::ModWheel,   "WHL");
    addBadge (ModSource::Aftertouch, "AT");
    addBadge (ModSource::MpePressure,"PRES");
    addBadge (ModSource::MpeSlide,   "SLIDE");
    addBadge (ModSource::Chaos,      "CHAOS");

    // --- Matrix ---------------------------------------------------------------------------
    matrix_.getRoutes  = [this] { return processor_.getModRoutes(); };
    matrix_.setRoute   = [this] (int s, ModSource src, ModDest d, float dep)
                         { processor_.setModRoute (s, src, d, dep); };
    matrix_.clearRoute = [this] (int s) { processor_.clearModRoute (s); };
    matrix_.addRoute   = [this] (ModSource src, ModDest d, float dep)
                         { processor_.addModRoute (src, d, dep); };
    addAndMakeVisible (matrix_);

    setResizable (true, true);
    setResizeLimits (900, 700, 2200, 1500);
    setSize (1100, 920);
    startTimerHz (15);
}

AuraXEditor::~AuraXEditor()
{
    setLookAndFeel (nullptr);
}

void AuraXEditor::makeKnob (Knob& k, const juce::String& paramID, const juce::String& name,
                            ModDest dest)
{
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 16);
    k.slider.setModDest (dest);
    k.slider.onModDrop = [this] (ModSource src, ModDest d)
    {
        processor_.addModRoute (src, d, 0.5f);
        refreshModulationUI();
    };
    addAndMakeVisible (k.slider);
    k.label.setText (name, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (k.label);
    k.attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processor_.apvts, paramID, k.slider);
}

void AuraXEditor::rebindLfoPanel (int lfoIndex)
{
    currentLfo_ = juce::jlimit (0, 7, lfoIndex);
    namespace id = aura::params::id;
    auto& ap = processor_.apvts;

    lfoShapeAttach_.reset();
    lfoDivAttach_.reset();
    lfoSyncAttach_.reset();
    lfoUniAttach_.reset();
    lfoRetrigAttach_.reset();
    lfoRate_.attach.reset();
    lfoPhase_.attach.reset();

    lfoShape_.clear (juce::dontSendNotification);
    lfoShape_.addItemList ({ "Sine", "Triangle", "Saw", "Square", "S&H", "Draw" }, 1);
    lfoDiv_.clear (juce::dontSendNotification);
    lfoDiv_.addItemList (juce::StringArray (aura::dsp::kLfoSyncNames,
                                            aura::dsp::kNumLfoSyncDivs), 1);

    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    lfoShapeAttach_  = std::make_unique<CA> (ap, id::lfo (currentLfo_, "Shape"), lfoShape_);
    lfoDivAttach_    = std::make_unique<CA> (ap, id::lfo (currentLfo_, "Div"), lfoDiv_);
    lfoSyncAttach_   = std::make_unique<BA> (ap, id::lfo (currentLfo_, "Sync"), lfoSync_);
    lfoUniAttach_    = std::make_unique<BA> (ap, id::lfo (currentLfo_, "Uni"), lfoUni_);
    lfoRetrigAttach_ = std::make_unique<BA> (ap, id::lfo (currentLfo_, "Retrig"), lfoRetrig_);
    lfoRate_.attach  = std::make_unique<SA> (ap, id::lfo (currentLfo_, "Rate"), lfoRate_.slider);
    lfoPhase_.attach = std::make_unique<SA> (ap, id::lfo (currentLfo_, "Phase"), lfoPhase_.slider);
}

void AuraXEditor::timerCallback()
{
    voiceCount_.setText (juce::String (processor_.engine().activeVoiceCount()) + " voices",
                         juce::dontSendNotification);
    if (processor_.routesVersion() != lastRoutesVersion_)
        refreshModulationUI();
}

void AuraXEditor::refreshModulationUI()
{
    lastRoutesVersion_ = processor_.routesVersion();
    matrix_.refresh();

    // Push Σ|depth| per destination into every mod-capable knob's ring.
    float sums[aura::dsp::kNumModDests] = {};
    const auto routes = processor_.getModRoutes();
    for (const auto& r : routes)
        if (r.isActive())
            sums[static_cast<int> (r.dest)] += std::abs (r.depth);

    Knob* modKnobs[] = { &levelA_, &morphA_, &levelB_, &morphB_, &fm_, &ring_,
                         &cutoff1_, &res1_, &drive1_, &cutoff2_, &res2_, &drive2_,
                         &blend_, &master_ };
    for (auto* k : modKnobs)
        k->slider.setModAmount (sums[static_cast<int> (k->slider.modDest())]);
}

// ------------------------------------------------------------- file drag & drop
bool AuraXEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (f.endsWithIgnoreCase (".wav"))
            return true;
    return false;
}

void AuraXEditor::fileDragEnter (const juce::StringArray&, int, int)
{
    dragActive_ = true;
    dropHint_.setVisible (true);
    repaint();
}

void AuraXEditor::fileDragExit (const juce::StringArray&)
{
    dragActive_ = false;
    dropHint_.setVisible (false);
    repaint();
}

void AuraXEditor::filesDropped (const juce::StringArray& files, int x, int y)
{
    dragActive_ = false;
    dropHint_.setVisible (false);
    repaint();

    for (const auto& f : files)
    {
        if (! f.endsWithIgnoreCase (".wav"))
            continue;
        const juce::Point<int> pos (x, y);
        auto slot = AsyncLoader::Slot::Noise;
        if      (oscAPanel_.contains (pos)) slot = AsyncLoader::Slot::OscA;
        else if (oscBPanel_.contains (pos)) slot = AsyncLoader::Slot::OscB;
        processor_.loader().load (slot, juce::File (f));
        break;
    }
}

// ---------------------------------------------------------------------- paint
void AuraXEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (Palette::bg));

    auto panel = [&g, this] (juce::Rectangle<int> r, const juce::String& caption,
                             bool highlight = false)
    {
        g.setColour (juce::Colour (Palette::panel));
        g.fillRoundedRectangle (r.toFloat(), 12.0f);
        g.setColour (juce::Colour (highlight && dragActive_ ? Palette::accent : Palette::stroke));
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 12.0f,
                                highlight && dragActive_ ? 1.5f : 1.0f);
        g.setColour (juce::Colour (Palette::textDim));
        g.setFont (aura::ui::AuraLookAndFeel::getUIFont (12.0f));
        g.drawText (caption, r.removeFromTop (26).reduced (14, 0),
                    juce::Justification::centredLeft);
    };

    panel (oscAPanel_,    "OSCILLATOR A", true);
    panel (oscBPanel_,    "OSCILLATOR B", true);
    panel (interactPanel_,"INTERACT");
    panel (filter1Panel_, "FILTER 1");
    panel (filter2Panel_, "FILTER 2 — ROUTING");
    panel (envPanel_,     "AMP ENVELOPE");
    panel (outputPanel_,  "OUTPUT");
    panel (lfoPanel_,     "LFO");
    panel (modPanel_,     "MOD SOURCES — drag onto any ringed knob");
    panel (matrixPanel_,  "MOD MATRIX");
}

void AuraXEditor::layoutKnobRow (juce::Rectangle<int> area, std::initializer_list<Knob*> knobs)
{
    const int w = area.getWidth() / static_cast<int> (knobs.size());
    for (auto* k : knobs)
    {
        auto cell = area.removeFromLeft (w).reduced (4);
        k->label.setBounds (cell.removeFromBottom (14));
        k->slider.setBounds (cell);
    }
}

void AuraXEditor::resized()
{
    auto b = getLocalBounds().reduced (16);
    auto header = b.removeFromTop (52);
    title_.setBounds (header.removeFromLeft (140));
    voiceCount_.setBounds (header.removeFromRight (120));
    dropHint_.setBounds (header);
    tagline_.setBounds (header);

    // Bottom modulation strip.
    auto modStrip = b.removeFromBottom (250);
    b.removeFromBottom (12);

    const int colW = (b.getWidth() - 16) / 2;
    auto left  = b.removeFromLeft (colW);
    b.removeFromLeft (16);
    auto right = b;

    // --- Left column ----------------------------------------------------------
    oscAPanel_ = left.removeFromTop (172);
    {
        auto r = oscAPanel_;
        r.removeFromTop (26);
        waveA_.setBounds (r.removeFromTop (26).reduced (14, 0).removeFromLeft (140));
        layoutKnobRow (r.reduced (6), { &levelA_, &detuneA_, &unisonA_, &bendA_, &morphA_ });
    }
    left.removeFromTop (10);
    oscBPanel_ = left.removeFromTop (172);
    {
        auto r = oscBPanel_;
        r.removeFromTop (26);
        waveB_.setBounds (r.removeFromTop (26).reduced (14, 0).removeFromLeft (140));
        layoutKnobRow (r.reduced (6), { &levelB_, &detuneB_, &unisonB_, &bendB_, &morphB_ });
    }
    left.removeFromTop (10);
    interactPanel_ = left;
    {
        auto r = interactPanel_;
        r.removeFromTop (26);
        layoutKnobRow (r.reduced (6), { &fm_, &ring_, &glide_ });
    }

    // --- Right column ----------------------------------------------------------
    filter1Panel_ = right.removeFromTop (150);
    {
        auto r = filter1Panel_;
        r.removeFromTop (26);
        filter1Mode_.setBounds (r.removeFromTop (26).reduced (14, 0).removeFromLeft (140));
        layoutKnobRow (r.reduced (6), { &cutoff1_, &res1_, &drive1_, &envAmt1_ });
    }
    right.removeFromTop (10);
    filter2Panel_ = right.removeFromTop (150);
    {
        auto r = filter2Panel_;
        r.removeFromTop (26);
        auto combos = r.removeFromTop (26).reduced (14, 0);
        filter2Mode_.setBounds (combos.removeFromLeft (140));
        combos.removeFromLeft (8);
        routing_.setBounds (combos.removeFromLeft (110));
        layoutKnobRow (r.reduced (6), { &cutoff2_, &res2_, &drive2_, &envAmt2_, &blend_ });
    }
    right.removeFromTop (10);
    envPanel_ = right.removeFromTop (130);
    {
        auto r = envPanel_;
        r.removeFromTop (26);
        layoutKnobRow (r.reduced (6), { &attack_, &decay_, &sustain_, &release_ });
    }
    right.removeFromTop (10);
    outputPanel_ = right;
    {
        auto r = outputPanel_;
        r.removeFromTop (26);
        layoutKnobRow (r.reduced (6), { &master_ });
    }

    // --- Modulation strip --------------------------------------------------------
    lfoPanel_ = modStrip.removeFromLeft (330);
    {
        auto r = lfoPanel_;
        r.removeFromTop (26);
        auto row1 = r.removeFromTop (26).reduced (12, 0);
        lfoSelect_.setBounds (row1.removeFromLeft (86));
        row1.removeFromLeft (6);
        lfoShape_.setBounds (row1.removeFromLeft (96));
        row1.removeFromLeft (6);
        lfoDiv_.setBounds (row1);
        auto row2 = r.removeFromTop (24).reduced (12, 0);
        lfoSync_.setBounds (row2.removeFromLeft (70));
        lfoUni_.setBounds (row2.removeFromLeft (60));
        lfoRetrig_.setBounds (row2.removeFromLeft (80));
        layoutKnobRow (r.reduced (6), { &lfoRate_, &lfoPhase_ });
    }
    modStrip.removeFromLeft (12);
    modPanel_ = modStrip.removeFromLeft (330);
    {
        auto r = modPanel_;
        r.removeFromTop (26);
        auto badgeArea = r.removeFromTop (86).reduced (10, 4);
        int x = 0, y = 0;
        for (auto& badge : badges_)
        {
            if (x + 56 > badgeArea.getWidth()) { x = 0; y += 26; }
            badge->setTopLeftPosition (badgeArea.getX() + x, badgeArea.getY() + y);
            x += 58;
        }
        layoutKnobRow (r.reduced (6), { &macro_[0], &macro_[1], &macro_[2], &macro_[3] });
    }
    modStrip.removeFromLeft (12);
    matrixPanel_ = modStrip;
    {
        auto r = matrixPanel_;
        r.removeFromTop (26);
        matrix_.setBounds (r.reduced (8));
    }
}
