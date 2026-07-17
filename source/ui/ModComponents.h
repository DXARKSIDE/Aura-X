// =============================================================================
//  Aura X — ui/ModComponents.h
//
//  Drag-and-drop modulation UI:
//    ModSourceBadge — draggable chip representing a mod source.
//    ModSlider      — rotary knob that accepts source drops and paints a
//                     modulation ring (arc thickness = Σ|depth| on its dest).
//    ModMatrixPanel — scrollable route list: edit depth, delete, add manually.
//
//  Drag payload convention: juce::var String "modsrc:<int ModSource>".
// =============================================================================
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../dsp/modulation/ModDefs.h"
#include "AuraLookAndFeel.h"

namespace aura::ui {

// ------------------------------------------------------------- source badge
class ModSourceBadge final : public juce::Component
{
public:
    ModSourceBadge (dsp::ModSource s, const juce::String& text)
        : source_ (s), text_ (text)
    {
        setSize (54, 22);
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (juce::Colour (Palette::panelHi));
        g.fillRoundedRectangle (r, 11.0f);
        g.setColour (juce::Colour (Palette::accent).withAlpha (dragging_ ? 1.0f : 0.55f));
        g.drawRoundedRectangle (r, 11.0f, 1.0f);
        g.setColour (juce::Colour (Palette::text));
        g.setFont (AuraLookAndFeel::getUIFont (11.0f));
        g.drawText (text_, getLocalBounds(), juce::Justification::centred);
    }

    void mouseDrag (const juce::MouseEvent&) override
    {
        if (auto* dnd = juce::DragAndDropContainer::findParentDragContainerFor (this))
        {
            dragging_ = true;
            repaint();
            dnd->startDragging ("modsrc:" + juce::String (static_cast<int> (source_)), this);
        }
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        dragging_ = false;
        repaint();
    }

private:
    dsp::ModSource source_;
    juce::String text_;
    bool dragging_ = false;
};

// ------------------------------------------------------------------ mod knob
class ModSlider final : public juce::Slider,
                        public juce::DragAndDropTarget
{
public:
    ModSlider() = default;

    /// ModDest::None = plain knob (no drops accepted, no ring).
    void setModDest (dsp::ModDest d) noexcept { dest_ = d; }
    [[nodiscard]] dsp::ModDest modDest() const noexcept { return dest_; }

    /// Editor pushes Σ|depth| for this dest whenever routes change.
    void setModAmount (float sumAbsDepth)
    {
        if (std::abs (sumAbsDepth - modAmount_) > 1.0e-4f)
        {
            modAmount_ = sumAbsDepth;
            repaint();
        }
    }

    std::function<void (dsp::ModSource, dsp::ModDest)> onModDrop;

    // DragAndDropTarget
    bool isInterestedInDragSource (const SourceDetails& s) override
    {
        return dest_ != dsp::ModDest::None
            && s.description.toString().startsWith ("modsrc:");
    }

    void itemDragEnter (const SourceDetails&) override { dragOver_ = true;  repaint(); }
    void itemDragExit  (const SourceDetails&) override { dragOver_ = false; repaint(); }

    void itemDropped (const SourceDetails& s) override
    {
        dragOver_ = false;
        repaint();
        const int srcId = s.description.toString().fromFirstOccurrenceOf ("modsrc:", false, false)
                            .getIntValue();
        if (onModDrop && srcId > 0 && srcId < dsp::kNumModSources)
            onModDrop (static_cast<dsp::ModSource> (srcId), dest_);
    }

    void paint (juce::Graphics& g) override
    {
        juce::Slider::paint (g);

        const auto b = getLocalBounds().toFloat().reduced (2.0f);
        const float radius = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f - 1.0f;

        if (dragOver_)
        {
            g.setColour (juce::Colour (Palette::accent).withAlpha (0.9f));
            g.drawEllipse (b.getCentreX() - radius, b.getCentreY() - radius,
                           radius * 2.0f, radius * 2.0f, 2.0f);
        }
        else if (modAmount_ > 0.0f)
        {
            // Modulation ring: sweep grows with total depth.
            juce::Path ring;
            const float sweep = juce::jmin (1.0f, modAmount_) * juce::MathConstants<float>::twoPi;
            ring.addCentredArc (b.getCentreX(), b.getCentreY(), radius, radius,
                                0.0f, 0.0f, sweep, true);
            g.setColour (juce::Colour (Palette::accent).withAlpha (0.65f));
            g.strokePath (ring, { 1.8f, juce::PathStrokeType::curved,
                                  juce::PathStrokeType::rounded });
        }
    }

private:
    dsp::ModDest dest_ = dsp::ModDest::None;
    float modAmount_ = 0.0f;
    bool dragOver_ = false;
};

// ------------------------------------------------------------- matrix panel
/// Scrollable list of active routes + manual add row.
/// Owner supplies read/write callbacks so this stays processor-agnostic.
class ModMatrixPanel final : public juce::Component
{
public:
    using Routes = std::array<dsp::ModRoute, dsp::kMaxModRoutes>;

    std::function<Routes()> getRoutes;
    std::function<void (int slot, dsp::ModSource, dsp::ModDest, float)> setRoute;
    std::function<void (int slot)> clearRoute;
    std::function<void (dsp::ModSource, dsp::ModDest, float)> addRoute;

    ModMatrixPanel()
    {
        viewport_.setViewedComponent (&content_, false);
        viewport_.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport_);

        for (int i = 1; i < dsp::kNumModSources; ++i)
            addSrc_.addItem (dsp::kModSourceNames[i], i);
        for (int i = 1; i < dsp::kNumModDests; ++i)
            addDest_.addItem (dsp::kModDestNames[i], i);
        addSrc_.setTextWhenNothingSelected ("Source");
        addDest_.setTextWhenNothingSelected ("Target");
        addButton_.setButtonText ("+");
        addButton_.onClick = [this]
        {
            if (addRoute && addSrc_.getSelectedId() > 0 && addDest_.getSelectedId() > 0)
            {
                addRoute (static_cast<dsp::ModSource> (addSrc_.getSelectedId()),
                          static_cast<dsp::ModDest> (addDest_.getSelectedId()), 0.5f);
                refresh();
            }
        };
        addAndMakeVisible (addSrc_);
        addAndMakeVisible (addDest_);
        addAndMakeVisible (addButton_);
    }

    /// Rebuild rows from current routes (call when routesVersion changes).
    void refresh()
    {
        if (! getRoutes)
            return;
        rows_.clear();
        const auto routes = getRoutes();
        int y = 0;
        for (int slot = 0; slot < dsp::kMaxModRoutes; ++slot)
        {
            const auto& r = routes[static_cast<size_t> (slot)];
            if (! r.isActive())
                continue;
            auto row = std::make_unique<Row> (*this, slot, r);
            row->setBounds (0, y, juce::jmax (100, getWidth() - 14), kRowH);
            content_.addAndMakeVisible (*row);
            y += kRowH;
            rows_.push_back (std::move (row));
        }
        content_.setSize (juce::jmax (100, getWidth() - 14), y);
    }

    void resized() override
    {
        auto b = getLocalBounds();
        auto addRow = b.removeFromBottom (26);
        addButton_.setBounds (addRow.removeFromRight (28).reduced (2));
        addDest_.setBounds (addRow.removeFromRight (juce::jmin (130, addRow.getWidth() / 2)).reduced (2));
        addSrc_.setBounds (addRow.reduced (2));
        viewport_.setBounds (b);
        refresh();
    }

private:
    static constexpr int kRowH = 26;

    struct Row final : juce::Component
    {
        Row (ModMatrixPanel& owner, int slot, const dsp::ModRoute& r)
            : owner_ (owner), slot_ (slot), route_ (r)
        {
            depth_.setSliderStyle (juce::Slider::LinearHorizontal);
            depth_.setRange (-1.0, 1.0, 0.0);
            depth_.setValue (r.depth, juce::dontSendNotification);
            depth_.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            depth_.onValueChange = [this]
            {
                if (owner_.setRoute)
                    owner_.setRoute (slot_, route_.source, route_.dest,
                                     static_cast<float> (depth_.getValue()));
            };
            addAndMakeVisible (depth_);

            remove_.setButtonText (juce::String::fromUTF8 ("\xc3\x97")); // ×
            remove_.onClick = [this]
            {
                if (owner_.clearRoute)
                    owner_.clearRoute (slot_);
                owner_.refresh();
            };
            addAndMakeVisible (remove_);
        }

        void paint (juce::Graphics& g) override
        {
            g.setColour (juce::Colour (Palette::textDim));
            g.setFont (AuraLookAndFeel::getUIFont (11.0f));
            auto b = getLocalBounds();
            g.drawText (dsp::kModSourceNames[static_cast<int> (route_.source)],
                        b.removeFromLeft (70), juce::Justification::centredLeft);
            g.setColour (juce::Colour (Palette::accent));
            g.drawText (juce::String::fromUTF8 ("\xe2\x86\x92"),               // →
                        b.removeFromLeft (14), juce::Justification::centred);
            g.setColour (juce::Colour (Palette::text));
            g.drawText (dsp::kModDestNames[static_cast<int> (route_.dest)],
                        b.removeFromLeft (86), juce::Justification::centredLeft);
        }

        void resized() override
        {
            auto b = getLocalBounds();
            b.removeFromLeft (170);
            remove_.setBounds (b.removeFromRight (24).reduced (2));
            depth_.setBounds (b.reduced (2));
        }

        ModMatrixPanel& owner_;
        int slot_;
        dsp::ModRoute route_;
        juce::Slider depth_;
        juce::TextButton remove_;
    };

    juce::Viewport viewport_;
    juce::Component content_;
    std::vector<std::unique_ptr<Row>> rows_;
    juce::ComboBox addSrc_, addDest_;
    juce::TextButton addButton_;
};

} // namespace aura::ui
