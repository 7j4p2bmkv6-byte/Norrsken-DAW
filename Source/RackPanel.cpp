#include "RackPanel.h"

using namespace ldaw;

namespace
{
    void styleSmall (juce::TextButton& b, juce::Colour on = colours::accent)
    {
        b.setColour (juce::TextButton::buttonColourId, colours::panelLight);
        b.setColour (juce::TextButton::buttonOnColourId, on);
        b.setWantsKeyboardFocus (false);
    }

    juce::Colour roleColour (DeviceSlot::Role r)
    {
        switch (r)
        {
            case DeviceSlot::Role::midiFx:     return colours::midiFx;
            case DeviceSlot::Role::instrument: return colours::accent;
            case DeviceSlot::Role::effect:     return colours::send;
        }
        return colours::accent;
    }

    constexpr int slotHeaderH = 28;
    constexpr int sectionH    = 24;
}

//==============================================================================
// DeviceSlot
//==============================================================================
DeviceSlot::DeviceSlot (te::Plugin& p, te::PluginList& l, Role r, int n, bool canUp, bool canDown)
    : plugin (&p), role (r), list (l), number (n)
{
    name = fx::displayName (p);
    accent = roleColour (r);

    subtitle = dynamic_cast<te::ExternalPlugin*> (&p) != nullptr ? juce::String ("VST3") : juce::String ("Norrsken");

    if (r == Role::midiFx)     subtitle = "MIDI FX  -  " + subtitle;
    if (r == Role::instrument) subtitle = "Instrument  -  " + subtitle;

    styleSmall (foldButton);
    foldButton.setButtonText (folded() ? ">" : "v");
    foldButton.setTooltip ("Fold / unfold this device");
    foldButton.onClick = [this]
    {
        plugin->state.setProperty (foldedProp, ! folded(), nullptr);
        if (onChanged) onChanged();
    };

    styleSmall (powerButton, colours::play);
    powerButton.setClickingTogglesState (true);
    powerButton.setToggleState (p.isEnabled(), juce::dontSendNotification);
    powerButton.setButtonText ("");
    powerButton.setTooltip ("On / bypass");
    powerButton.onClick = [this] { plugin->setEnabled (powerButton.getToggleState()); repaint(); };

    for (auto* b : { &upButton, &downButton, &removeButton, &panelButton })
        styleSmall (*b);
    upButton.setEnabled (canUp);
    downButton.setEnabled (canDown);
    upButton.setTooltip ("Move earlier in the chain");
    downButton.setTooltip ("Move later in the chain");
    removeButton.setTooltip ("Remove this device");
    panelButton.setTooltip ("Open the device's own panel");

    upButton.onClick     = [this] { fx::movePlugin (list, *plugin, -1); if (onChanged) onChanged(); };
    downButton.onClick   = [this] { fx::movePlugin (list, *plugin,  1); if (onChanged) onChanged(); };
    removeButton.onClick = [this]
    {
        plugin->edit.getUndoManager().beginNewTransaction();
        plugin->deleteFromParent();
        if (onChanged) onChanged();
    };
    panelButton.onClick = [this] { fx::openWindow (*plugin); };

    for (auto* b : { &foldButton, &powerButton, &upButton, &downButton, &removeButton, &panelButton })
        addAndMakeVisible (b);

    if (r == Role::instrument) { upButton.setVisible (false); downButton.setVisible (false); }

    if (dynamic_cast<te::ExternalPlugin*> (&p) == nullptr && ! folded())
    {
        body = std::make_unique<GenericPluginEditor> (p);
        addAndMakeVisible (*body);
    }
}

DeviceSlot::~DeviceSlot() = default;

int DeviceSlot::heightFor (int width) const
{
    int h = slotHeaderH + 4;
    if (body != nullptr) h += body->preferredHeightFor (width) + 2;
    return h;
}

void DeviceSlot::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (colours::panelLight);
    g.fillRoundedRectangle (r.withHeight ((float) slotHeaderH), 3.0f);
    g.setColour (accent);
    g.fillRect (r.getX(), r.getY() + 3.0f, 3.0f, (float) slotHeaderH - 6.0f);

    const bool on = plugin->isEnabled();
    g.setColour (on ? colours::text : colours::dimText);
    g.setFont (juce::Font (juce::FontOptions (12.5f, juce::Font::bold)));
    auto textArea = juce::Rectangle<int> (powerButton.getRight() + 6, 1, upButton.isVisible() ? upButton.getX() - powerButton.getRight() - 10
                                                                                               : panelButton.getX() - powerButton.getRight() - 10, 15);
    g.drawText (juce::String (number) + "  " + name, textArea, juce::Justification::centredLeft, true);
    g.setColour (colours::dimText);
    g.setFont (juce::Font (juce::FontOptions (9.5f)));
    g.drawText (subtitle, textArea.translated (0, 13).withHeight (12), juce::Justification::centredLeft, true);

    // power LED
    g.setColour (on ? juce::Colour (0xff4cff6a) : juce::Colour (0xff2a3a2c));
    g.fillEllipse (powerButton.getBounds().toFloat().withSizeKeepingCentre (7.0f, 7.0f));
}

void DeviceSlot::resized()
{
    auto r = getLocalBounds().reduced (2, 2);
    auto head = r.removeFromTop (slotHeaderH - 4);
    head.removeFromLeft (4);
    foldButton.setBounds (head.removeFromLeft (20).reduced (0, 2));
    head.removeFromLeft (3);
    powerButton.setBounds (head.removeFromLeft (20).reduced (0, 2));
    removeButton.setBounds (head.removeFromRight (22).reduced (0, 2));
    panelButton.setBounds (head.removeFromRight (46).reduced (1, 2));
    if (downButton.isVisible()) downButton.setBounds (head.removeFromRight (22).reduced (0, 2));
    if (upButton.isVisible())   upButton.setBounds (head.removeFromRight (22).reduced (0, 2));

    if (body != nullptr)
    {
        r.removeFromTop (4);
        body->setBounds (r.withHeight (body->preferredHeightFor (r.getWidth())));
    }
}

//==============================================================================
// RackPanel
//==============================================================================
RackPanel::RackPanel()
{
    nameLabel.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
    nameLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    nameLabel.setEditable (false, true, false);
    nameLabel.onTextChange = [this] { if (auto* t = track()) t->setName (nameLabel.getText()); };
    addAndMakeVisible (nameLabel);

    styleSmall (outputButton, colours::bus);
    outputButton.setTooltip ("Output: Master or a bus");
    outputButton.onClick = [this] { if (auto* t = track()) routing::showOutputMenu (*edit, *t, &outputButton, {}); };
    addAndMakeVisible (outputButton);

    styleSmall (ioButton, colours::midiOut);
    ioButton.onClick = [this]
    {
        if (auto* t = track())
        {
            if (isMidiTrack (*t))       { if (onMidiOutMenu) onMidiOutMenu (*t); }
            else if (isAudioTrack (*t)) { if (onInputMenu) onInputMenu (*t); }
        }
    };
    addAndMakeVisible (ioButton);

    volume.setSliderStyle (juce::Slider::LinearHorizontal);
    volume.setTextBoxStyle (juce::Slider::TextBoxRight, false, 58, 18);
    volume.setRange (-60.0, 6.0, 0.1);
    volume.setSkewFactorFromMidPoint (-12.0);
    volume.setTextValueSuffix (" dB");
    volume.setDoubleClickReturnValue (true, 0.0);
    volume.onValueChange = [this]
    {
        if (master) { if (edit) edit->getMasterVolumePlugin()->setVolumeDb ((float) volume.getValue()); }
        else if (auto* t = track()) if (auto* v = t->getVolumePlugin()) v->setVolumeDb ((float) volume.getValue());
    };
    addAndMakeVisible (volume);

    pan.setSliderStyle (juce::Slider::LinearHorizontal);
    pan.setTextBoxStyle (juce::Slider::TextBoxRight, false, 58, 18);
    pan.setRange (-1.0, 1.0, 0.01);
    pan.setDoubleClickReturnValue (true, 0.0);
    pan.textFromValueFunction = [] (double v)
    {
        if (std::abs (v) < 0.005) return juce::String ("C");
        return juce::String (std::abs (v) * 100.0, 0) + (v < 0 ? " L" : " R");
    };
    pan.onValueChange = [this]
    {
        if (master) { if (edit) edit->getMasterVolumePlugin()->setPan ((float) pan.getValue()); }
        else if (auto* t = track()) if (auto* v = t->getVolumePlugin()) v->setPan ((float) pan.getValue());
    };
    addAndMakeVisible (pan);

    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);
}

RackPanel::~RackPanel()
{
    slots.clear();
}

te::AudioTrack* RackPanel::track() const
{
    if (edit == nullptr || ! trackID.isValid()) return nullptr;
    for (auto* t : te::getAudioTracks (*edit))
        if (t->itemID == trackID)
            return t;
    return nullptr;
}

te::PluginList* RackPanel::chain()
{
    if (edit == nullptr) return nullptr;
    if (master) return &edit->getMasterPluginList();
    if (auto* t = track()) return &t->pluginList;
    return nullptr;
}

juce::Colour RackPanel::colour() const
{
    if (master) return colours::accent;
    if (auto* t = track())
    {
        if (isReturnTrack (*t)) return fx::sendColour (returnBusOf (*t));
        if (isLdawBus (*t))     return colours::bus;
        return trackColourFor (*t, colourIndex);
    }
    return colours::panelLight;
}

void RackPanel::setTarget (te::Edit* e, te::AudioTrack* t, bool isMasterChannel, int index)
{
    edit = e;
    trackID = t != nullptr ? t->itemID : te::EditItemID();
    master = isMasterChannel && e != nullptr;
    colourIndex = index;
    signature = "-";
    rebuild();
}

juce::String RackPanel::makeSignature()
{
    juce::String s;
    if (auto* c = chain())
        for (auto p : c->getPlugins())
            s << p->itemID.toString() << (p->isEnabled() ? "1" : "0") << (p->state.getProperty (foldedProp, false) ? "f" : "") << ";";
    if (auto* t = track()) s << t->getName() << t->state.getProperty (midiOutProp).toString();
    return s;
}

void RackPanel::rebuild()
{
    slots.clear();
    sectionLabels.clear();
    addButtons.clear();
    signature = makeSignature();

    auto* t = track();
    auto* c = chain();

    const bool hasTarget = c != nullptr;
    for (juce::Component* comp : { (juce::Component*) &nameLabel, (juce::Component*) &volume, (juce::Component*) &pan })
        comp->setVisible (hasTarget);

    const bool musicTrack = t != nullptr && ! isReturnTrack (*t) && ! isLdawBus (*t);
    const bool midiTrack  = t != nullptr && isMidiTrack (*t);
    const bool audioTrack = t != nullptr && isAudioTrack (*t);
    const bool instTrack  = musicTrack && ! midiTrack && ! audioTrack;

    outputButton.setVisible (t != nullptr && ! isReturnTrack (*t) && ! midiTrack);
    ioButton.setVisible (midiTrack || audioTrack);

    if (! hasTarget)
    {
        typeText = "Select a track";
        repaint();
        return;
    }

    if (master)            typeText = "MASTER";
    else if (isReturnTrack (*t)) typeText = "SEND EFFECT " + juce::String (returnBusOf (*t) + 1);
    else if (isLdawBus (*t))     typeText = "BUS";
    else if (midiTrack)    typeText = "MIDI TRACK (hardware)";
    else if (audioTrack)   typeText = "AUDIO TRACK";
    else                   typeText = "INSTRUMENT TRACK";

    if (! nameLabel.isBeingEdited())
        nameLabel.setText (master ? juce::String ("Master") : t->getName(), juce::dontSendNotification);
    nameLabel.setEditable (false, ! master, false);

    if (t != nullptr)
    {
        outputButton.setButtonText ("Output:  " + routing::outputName (*t));
        if (midiTrack)  ioButton.setButtonText (midiout::describe (*t));
        if (audioTrack)
        {
            auto in = t->state.getProperty (inputProp).toString();
            ioButton.setButtonText ("Input:  " + (in.isEmpty() ? juce::String ("default") : in));
        }
    }

    auto* vol = master ? edit->getMasterVolumePlugin().get() : (t != nullptr ? t->getVolumePlugin() : nullptr);
    volume.setVisible (vol != nullptr && ! midiTrack);
    pan.setVisible (vol != nullptr && ! midiTrack);
    if (vol != nullptr)
    {
        volume.setValue (vol->getVolumeDb(), juce::dontSendNotification);
        pan.setValue (vol->getPan(), juce::dontSendNotification);
    }

    auto addSection = [this] (const juce::String& title, juce::Colour col, std::function<void (juce::Component*)> onAdd, bool canAdd)
    {
        auto* l = sectionLabels.add (new juce::Label ({}, title));
        l->setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)));
        l->setColour (juce::Label::textColourId, col);
        content.addAndMakeVisible (l);

        auto* b = addButtons.add (new juce::TextButton ("+"));
        styleSmall (*b);
        b->setEnabled (canAdd);
        b->setTooltip ("Add a device here (or drag one from the browser)");
        b->onClick = [b, onAdd] { onAdd (b); };
        content.addAndMakeVisible (b);
    };

    juce::Component::SafePointer<RackPanel> safe (this);
    auto refresh = [safe] { if (safe != nullptr) { safe->signature = "-"; } };

    auto addSlot = [this] (te::Plugin& p, DeviceSlot::Role role, int n, bool up, bool down)
    {
        auto* s = slots.add (new DeviceSlot (p, *chain(), role, n, up, down));
        s->onChanged = [safe = juce::Component::SafePointer<RackPanel> (this)]
        {
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->rebuild(); });
        };
        content.addAndMakeVisible (s);
    };

    // ---- MIDI FX -------------------------------------------------------------
    if (instTrack || midiTrack)
    {
        auto mfx = fx::getMidiFx (*c);
        addSection ("MIDI FX", colours::midiFx, [this, refresh] (juce::Component* b)
        {
            if (auto* ch = chain()) fx::showAddMidiFxMenu (*edit, *ch, b, refresh);
        }, mfx.size() < fx::maxMidiFx);
        for (int i = 0; i < mfx.size(); ++i)
            addSlot (*mfx[i], DeviceSlot::Role::midiFx, i + 1, i > 0, i < mfx.size() - 1);
    }

    // ---- Instrument ----------------------------------------------------------
    if (instTrack)
    {
        addSection ("INSTRUMENT", colours::accent, [this, refresh] (juce::Component* b)
        {
            if (auto* ch = chain()) fx::showInstrumentMenu (*edit, *ch, b, refresh);
        }, true);
        if (auto* inst = fx::getInstrument (*c))
            addSlot (*inst, DeviceSlot::Role::instrument, 1, false, false);
    }

    // ---- Audio FX ------------------------------------------------------------
    if (! midiTrack)
    {
        auto ins = fx::getInserts (*c);
        addSection ("AUDIO FX", colours::send, [this, refresh] (juce::Component* b)
        {
            if (auto* ch = chain()) fx::showAddEffectMenu (*edit, *ch, b, refresh);
        }, ins.size() < fx::maxInserts);
        for (int i = 0; i < ins.size(); ++i)
            addSlot (*ins[i], DeviceSlot::Role::effect, i + 1, i > 0, i < ins.size() - 1);
    }

    layoutContent();
    repaint();
}

void RackPanel::layoutContent()
{
    const int w = juce::jmax (160, viewport.getMaximumVisibleWidth());
    int y = 4;
    int slotIndex = 0;

    // sections are created in order: label, then its slots. Walk them in the same order.
    auto* c = chain();
    auto* t = track();
    const bool midiTrack  = t != nullptr && isMidiTrack (*t);
    const bool audioTrack = t != nullptr && isAudioTrack (*t);
    const bool musicTrack = t != nullptr && ! isReturnTrack (*t) && ! isLdawBus (*t);
    const bool instTrack  = musicTrack && ! midiTrack && ! audioTrack;

    int section = 0;
    auto placeSection = [&] (int numSlots)
    {
        if (section >= sectionLabels.size()) return;
        sectionLabels[section]->setBounds (6, y, w - 40, sectionH);
        addButtons[section]->setBounds (w - 32, y + 2, 26, sectionH - 4);
        y += sectionH + 2;
        for (int i = 0; i < numSlots && slotIndex < slots.size(); ++i)
        {
            auto* s = slots[slotIndex++];
            const int h = s->heightFor (w - 8);
            s->setBounds (4, y, w - 8, h);
            y += h + 4;
        }
        if (numSlots == 0)
            y += 18;   // room for the "empty" hint painted by the panel
        y += 6;
        ++section;
    };

    if (c != nullptr)
    {
        if (instTrack || midiTrack) placeSection (fx::getMidiFx (*c).size());
        if (instTrack)              placeSection (fx::getInstrument (*c) != nullptr ? 1 : 0);
        if (! midiTrack)            placeSection (fx::getInserts (*c).size());
    }

    content.setSize (w, juce::jmax (y + 10, viewport.getHeight()));
}

void RackPanel::tick()
{
    if (! isShowing()) return;

    if (makeSignature() != signature)
    {
        rebuild();
        return;
    }

    if (auto* t = track())
        if (auto* v = t->getVolumePlugin())
        {
            if (! volume.isMouseButtonDown()) volume.setValue (v->getVolumeDb(), juce::dontSendNotification);
            if (! pan.isMouseButtonDown())    pan.setValue (v->getPan(), juce::dontSendNotification);
        }
}

bool RackPanel::isInterestedInDragSource (const SourceDetails& d)
{
    return chain() != nullptr && d.description.toString().startsWith ("nsk|");
}

void RackPanel::itemDropped (const SourceDetails& d)
{
    dropHover = false;
    repaint();
    if (onBrowserDrop) onBrowserDrop (d.description.toString(), track(), master);
}

void RackPanel::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    g.setColour (colours::edge);
    g.fillRect (0, 0, 1, getHeight());

    auto header = getLocalBounds().removeFromTop (48);
    g.setColour (chain() != nullptr ? colour() : colours::panelLight);
    g.fillRect (header.withTrimmedLeft (1));
    const auto ink = colour().getPerceivedBrightness() > 0.6f ? juce::Colour (0xff111214) : juce::Colours::white.withAlpha (0.85f);
    g.setColour (ink);
    g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
    g.drawText (typeText, header.reduced (10, 4).removeFromTop (12), juce::Justification::centredLeft);

    if (chain() != nullptr)
    {
        g.setColour (colours::dimText);
        g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
        if (volume.isVisible()) g.drawText ("VOL", 8, volume.getY(), 30, volume.getHeight(), juce::Justification::centredLeft);
        if (pan.isVisible())    g.drawText ("PAN", 8, pan.getY(), 30, pan.getHeight(), juce::Justification::centredLeft);
    }
    else
    {
        g.setColour (colours::dimText);
        g.setFont (juce::Font (juce::FontOptions (12.0f)));
        g.drawFittedText ("Click a track or a mixer channel to see its devices here.",
                          getLocalBounds().reduced (16).withTrimmedTop (60), juce::Justification::centredTop, 3);
    }

    if (dropHover)
    {
        g.setColour (colours::accent);
        g.drawRect (getLocalBounds(), 2);
    }
}

void RackPanel::resized()
{
    auto r = getLocalBounds().withTrimmedLeft (1);
    auto header = r.removeFromTop (48);
    nameLabel.setBounds (header.reduced (6, 2).withTrimmedTop (14));

    auto body = r.reduced (8, 6);
    if (outputButton.isVisible()) { outputButton.setBounds (body.removeFromTop (24)); body.removeFromTop (4); }
    if (ioButton.isVisible())     { ioButton.setBounds (body.removeFromTop (24));     body.removeFromTop (4); }
    if (volume.isVisible())       { volume.setBounds (body.removeFromTop (22).withTrimmedLeft (34)); }
    if (pan.isVisible())          { pan.setBounds (body.removeFromTop (22).withTrimmedLeft (34)); body.removeFromTop (6); }

    viewport.setBounds (body.withTrimmedLeft (-6).withTrimmedRight (-6));
    layoutContent();
}
