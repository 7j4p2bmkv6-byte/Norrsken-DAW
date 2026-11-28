#pragma once
// Norrsken: tool selector with drawn icons (pointer, pencil, copy, eraser, scissors, magnifier)
#include "Theme.h"

namespace icons
{
    inline void draw (juce::Graphics& g, EditTool tool, juce::Rectangle<float> b)
    {
        const float x = b.getX(), y = b.getY(), w = b.getWidth(), h = b.getHeight();

        switch (tool)
        {
            case EditTool::select:
            {
                juce::Path p;
                p.startNewSubPath (x + w * 0.22f, y);
                p.lineTo (x + w * 0.22f, y + h * 0.82f);
                p.lineTo (x + w * 0.42f, y + h * 0.64f);
                p.lineTo (x + w * 0.58f, y + h);
                p.lineTo (x + w * 0.72f, y + h * 0.93f);
                p.lineTo (x + w * 0.57f, y + h * 0.58f);
                p.lineTo (x + w * 0.84f, y + h * 0.58f);
                p.closeSubPath();
                g.fillPath (p);
                break;
            }
            case EditTool::draw:
            {
                juce::Path p;
                p.addRectangle (-w * 0.12f, -h * 0.5f, w * 0.24f, h * 0.74f);
                p.startNewSubPath (-w * 0.12f, h * 0.27f);
                p.lineTo (w * 0.12f, h * 0.27f);
                p.lineTo (0.0f, h * 0.5f);
                p.closeSubPath();
                p.applyTransform (juce::AffineTransform::rotation (0.75f).translated (b.getCentreX(), b.getCentreY()));
                g.fillPath (p);
                break;
            }
            case EditTool::paint:
            {
                g.drawRect (juce::Rectangle<float> (x, y, w * 0.62f, h * 0.62f), 1.6f);
                g.fillRect (juce::Rectangle<float> (x + w * 0.38f, y + h * 0.38f, w * 0.62f, h * 0.62f));
                break;
            }
            case EditTool::erase:
            {
                const auto tr = juce::AffineTransform::rotation (-0.6f).translated (b.getCentreX(), b.getCentreY());
                juce::Path outline;
                outline.addRoundedRectangle (-w * 0.48f, -h * 0.22f, w * 0.96f, h * 0.44f, 2.0f);
                outline.applyTransform (tr);
                g.strokePath (outline, juce::PathStrokeType (1.6f));
                juce::Path tip;
                tip.addRoundedRectangle (-w * 0.48f, -h * 0.22f, w * 0.42f, h * 0.44f, 2.0f);
                tip.applyTransform (tr);
                g.fillPath (tip);
                break;
            }
            case EditTool::slice:
            {
                g.drawEllipse (x, y + h * 0.62f, w * 0.36f, h * 0.36f, 1.6f);
                g.drawEllipse (x + w * 0.64f, y + h * 0.62f, w * 0.36f, h * 0.36f, 1.6f);
                g.drawLine (x + w * 0.30f, y + h * 0.64f, x + w * 0.86f, y, 1.8f);
                g.drawLine (x + w * 0.70f, y + h * 0.64f, x + w * 0.14f, y, 1.8f);
                break;
            }
            case EditTool::zoom:
            {
                g.drawEllipse (x, y, w * 0.68f, h * 0.68f, 1.8f);
                g.drawLine (x + w * 0.58f, y + h * 0.58f, x + w, y + h, 2.4f);
                g.drawLine (x + w * 0.20f, y + h * 0.34f, x + w * 0.48f, y + h * 0.34f, 1.4f);
                g.drawLine (x + w * 0.34f, y + h * 0.20f, x + w * 0.34f, y + h * 0.48f, 1.4f);
                break;
            }
        }
    }

    // transport symbols
    enum class Transport { play, stop, record, loop, metronome, toStart };

    inline void draw (juce::Graphics& g, Transport t, juce::Rectangle<float> b)
    {
        const float x = b.getX(), y = b.getY(), w = b.getWidth(), h = b.getHeight();
        switch (t)
        {
            case Transport::play:
            {
                juce::Path p;
                p.addTriangle (x + w * 0.2f, y, x + w * 0.2f, y + h, x + w * 0.95f, y + h * 0.5f);
                g.fillPath (p);
                break;
            }
            case Transport::stop:    g.fillRoundedRectangle (b.reduced (w * 0.08f), 2.0f); break;
            case Transport::record:  g.fillEllipse (b.reduced (w * 0.04f)); break;
            case Transport::toStart:
            {
                g.fillRect (x + w * 0.08f, y, w * 0.14f, h);
                juce::Path p;
                p.addTriangle (x + w * 0.95f, y, x + w * 0.95f, y + h, x + w * 0.25f, y + h * 0.5f);
                g.fillPath (p);
                break;
            }
            case Transport::loop:
            {
                juce::Path p;
                p.addRoundedRectangle (x, y + h * 0.18f, w, h * 0.64f, h * 0.3f);
                g.strokePath (p, juce::PathStrokeType (1.8f));
                juce::Path a;
                a.addTriangle (x + w * 0.62f, y, x + w * 0.62f, y + h * 0.36f, x + w * 0.82f, y + h * 0.18f);
                g.fillPath (a);
                break;
            }
            case Transport::metronome:
            {
                juce::Path p;
                p.startNewSubPath (x + w * 0.3f, y);
                p.lineTo (x + w * 0.7f, y);
                p.lineTo (x + w, y + h);
                p.lineTo (x, y + h);
                p.closeSubPath();
                g.strokePath (p, juce::PathStrokeType (1.6f));
                g.drawLine (x + w * 0.5f, y + h * 0.85f, x + w * 0.85f, y + h * 0.15f, 1.8f);
                break;
            }
        }
    }
}

//==============================================================================
class ToolIconButton : public juce::Button
{
public:
    ToolIconButton (EditTool t, const juce::String& tip) : juce::Button (tip), tool (t)
    {
        setTooltip (tip);
        setWantsKeyboardFocus (false);
    }

    const EditTool tool;

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const bool on = getToggleState();

        g.setColour (on ? ldaw::colours::accent
                        : (over ? ldaw::colours::panelLight.brighter (0.12f) : ldaw::colours::panelLight));
        g.fillRoundedRectangle (r, 3.0f);

        g.setColour (on ? juce::Colours::white : ldaw::colours::text.withAlpha (isEnabled() ? 0.85f : 0.25f));
        icons::draw (g, tool, r.reduced (r.getHeight() * 0.24f));
    }
};

//==============================================================================
class ToolBar : public juce::Component
{
public:
    struct Item { EditTool tool; juce::String tip; };

    explicit ToolBar (std::vector<Item> items)
    {
        for (auto& it : items)
        {
            const auto t = it.tool;
            auto* b = buttons.add (new ToolIconButton (t, it.tip));
            b->onClick = [this, t] { setTool (t); if (onChange) onChange (t); };
            addAndMakeVisible (b);
        }
        if (! items.empty()) setTool (items.front().tool);
    }

    std::function<void (EditTool)> onChange;

    void setTool (EditTool t)
    {
        current = t;
        for (auto* b : buttons)
            b->setToggleState (b->tool == t, juce::dontSendNotification);
    }

    EditTool getTool() const { return current; }
    bool hasTool (EditTool t) const
    {
        for (auto* b : buttons) if (b->tool == t && b->isEnabled()) return true;
        return false;
    }

    void setToolAvailable (EditTool t, bool ok)
    {
        for (auto* b : buttons)
            if (b->tool == t) b->setEnabled (ok);
    }

    int idealWidth (int height) const { return buttons.size() * (height + 4); }

    void resized() override
    {
        auto r = getLocalBounds();
        const int w = juce::jmin (r.getHeight() + 4, r.getWidth() / juce::jmax (1, buttons.size()));
        for (auto* b : buttons)
            b->setBounds (r.removeFromLeft (w).reduced (1, 0));
    }

private:
    juce::OwnedArray<ToolIconButton> buttons;
    EditTool current = EditTool::select;
};

// Standard tool sets
inline std::vector<ToolBar::Item> arrangeTools()
{
    return { { EditTool::select, "Select (1): move clips, drag the right edge to resize, Ctrl-drag = copy" },
             { EditTool::draw,   "Draw (2): click an empty spot to create a clip, drag to set its length" },
             { EditTool::paint,  "Copy brush (3): click a clip to pick it up, then click/drag in a track to paint copies" },
             { EditTool::erase,  "Eraser (4): click or drag over clips (or automation points) to delete them" },
             { EditTool::slice,  "Scissors (5): click a clip to cut it (snaps to beats, Shift = 1/16, Alt = free)" },
             { EditTool::zoom,   "Zoom (6): click to zoom in, Alt-click to zoom out (or Ctrl + mouse wheel)" } };
}

inline std::vector<ToolBar::Item> noteTools()
{
    return { { EditTool::select, "Select (1): drag a box to select, drag notes to move, Shift = add to selection" },
             { EditTool::draw,   "Draw (2): click to add a note, drag to set its length" },
             { EditTool::paint,  "Copy brush (3): click a note to pick it up, then click/drag to paint copies" },
             { EditTool::erase,  "Eraser (4): click or drag over notes to delete them" },
             { EditTool::slice,  "Scissors (5): click a note to cut it in two at the grid" },
             { EditTool::zoom,   "Zoom (6): click to zoom in, Alt-click to zoom out (or Ctrl + mouse wheel)" } };
}

inline std::vector<ToolBar::Item> audioTools()
{
    return { { EditTool::select, "Range (1): drag to select a time range, then cut / copy / paste / duplicate" },
             { EditTool::erase,  "Eraser (4): click a clip to delete it, or drag to clear a range" },
             { EditTool::slice,  "Scissors (5): click to cut the audio at that point" },
             { EditTool::zoom,   "Zoom (6): click to zoom in, Alt-click to zoom out (or Ctrl + mouse wheel)" } };
}
