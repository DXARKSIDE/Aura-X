// =============================================================================
//  Aura X — plugin/PluginEditor.h
//  Phase 3 editor: drag-and-drop modulation (source badges onto knobs with
//  mod rings), LFO editor panel, macro knobs, and the mod matrix list — on
//  top of the Phase 2 dual-filter layout and file-drop import.
// =============================================================================
#pragma once

#include "PluginProcessor.h"
#include "../ui/AuraLookAndFeel.h"
#include "../ui/ModComponents.h"

class AuraXEditor final : public juce::AudioProcessorEditor,
                          public juce::FileDragAndDropTarget,
                          public juce::DragAndDropContainer,
                          private juce::Timer
{
public:
    explicit AuraXEditor (AuraXProcessor&);
    ~AuraXEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // File drag-and-drop import
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    void timerCallback() override;
    void refreshModulationUI();
    void rebindLfoPanel (int lfoIndex);

    struct Knob
    {
        aura::ui::ModSlider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
    };
    void makeKnob (Knob& k, const juce::String& paramID, const juce::String& name,
                   aura::dsp::ModDest dest = aura::dsp::ModDest::None);
    void layoutKnobRow (juce::Rectangle<int> area, std::initializer_list<Knob*> knobs);

    juce::Rectangle<int> oscAPanel_, oscBPanel_, interactPanel_,
                         filter1Panel_, filter2Panel_, envPanel_, outputPanel_,
                         lfoPanel_, modPanel_, matrixPanel_;

    AuraXProcessor& processor_;
    aura::ui::AuraLookAndFeel lnf_;

    Knob levelA_, detuneA_, unisonA_, bendA_, morphA_,
         levelB_, detuneB_, unisonB_, bendB_, morphB_,
         fm_, ring_,
         cutoff1_, res1_, drive1_, envAmt1_,
         cutoff2_, res2_, drive2_, envAmt2_,
         blend_,
         attack_, decay_, sustain_, release_,
         glide_, master_,
         lfoRate_, lfoPhase_,
         macro_[4];
    juce::ComboBox waveA_, waveB_, filter1Mode_, filter2Mode_, routing_,
                   lfoSelect_, lfoShape_, lfoDiv_;
    juce::ToggleButton lfoSync_ { "Sync" }, lfoUni_ { "Uni" }, lfoRetrig_ { "Retrig" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>
        waveAAttach_, waveBAttach_, f1ModeAttach_, f2ModeAttach_, routingAttach_,
        lfoShapeAttach_, lfoDivAttach_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        lfoSyncAttach_, lfoUniAttach_, lfoRetrigAttach_;

    std::vector<std::unique_ptr<aura::ui::ModSourceBadge>> badges_;
    aura::ui::ModMatrixPanel matrix_;

    juce::Label title_, tagline_, voiceCount_, dropHint_;
    bool dragActive_ = false;
    int lastRoutesVersion_ = -1;
    int currentLfo_ = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AuraXEditor)
};
