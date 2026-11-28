#include "MixerView.h"

using namespace ldaw;

namespace
{
    constexpr int stripWidth  = 96;
    constexpr int masterWidth = 140;
    constexpr int sideWidth   = 62;
    constexpr int labelBarH   = 15;

    const juce::Colour stripBg    { 0xff222327 };
    const juce::Colour sectionBg  { 0xff292a2f };
    const juce::Colour labelBar   { 0xff161719 };
    const juce::Colour edgeCol    { 0xff101113 };
    const juce::Colour wellCol    { 0xff0d0e10 };

    const char* sectionNames[]       = { "DYNAMICS", "EQ", "INSERTS", "SENDS" };
    const juce::uint32 sectionInk[]  = { 0xffe8a23a, 0xff7fd16b, 0xffe8c84a, 0xff4fd1c5 };

    juce::String shortName (const juce::String& s, int maxChars)
    {
        auto t = s.replace ("Reverb ", "Rev ").replace ("Delay ", "Dly ").replace (" dotted", ".");
        return t.length() > maxChars ? t.substring (0, maxChars) : t;
    }

    double sendNormToDb (double n)  { const double g = n * n * 2.0; return g <= 0.001 ? -60.0 : 20.0 * std::log10 (g); }
    double sendDbToNorm (double db) { return db <= -59.9 ? 0.0 : std::sqrt (juce::Decibels::decibelsToGain (db) / 2.0); }

    void styleSmall (juce::TextButton& b, juce::Colour on)
    {
        b.setColour (juce::TextButton::buttonColourId, colours::panelLight);
        b.setColour (juce::TextButton::buttonOnColourId, on);
        b.setWantsKeyboardFocus (false);
    }
}

//==============================================================================
// LevelMeter
//==============================================================================
void LevelMeter::attach (te::LevelMeterPlugin* p)
{
    if (p == meterPlugin.get()) return;
    detach();
    if (p == nullptr) return;

    meterPlugin = te::Plugin::Ptr (p);
    measurer = &p->measurer;
    measurer->addClient (client);
}

void LevelMeter::detach()
{
    if (measurer != nullptr)
        measurer->removeClient (client);
    measurer = nullptr;
    meterPlugin = nullptr;
}

void LevelMeter::tick()
{
    for (int ch = 0; ch < 2; ++ch)
    {
        float db = -100.0f;
        if (measurer != nullptr)
            db = client.getAndClearAudioLevel (ch).dB;

        levels[ch] = db > levels[ch] ? db : juce::jmax (-100.0f, levels[ch] - 2.5f);

        if (levels[ch] >= peaks[ch]) { peaks[ch] = levels[ch]; peakHold[ch] = 30; }
        else if (--peakHold[ch] <= 0) peaks[ch] = juce::jmax (-100.0f, peaks[ch] - 1.5f);
    }
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const float scaleW = showScale ? 15.0f : 0.0f;
    auto bars = r.withTrimmedLeft (scaleW);

    g.setColour (wellCol);
    g.fillRoundedRectangle (bars, 2.0f);

    auto toNorm = [] (float db) { return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f); };

    if (showScale)
    {
        g.setFont (juce::Font (juce::FontOptions (8.5f)));
        for (float db : { 6.0f, 0.0f, -6.0f, -12.0f, -20.0f, -30.0f, -40.0f, -60.0f })
        {
            const float y = bars.getBottom() - 3.0f - toNorm (db) * (bars.getHeight() - 6.0f);
            g.setColour (colours::dimText);
            g.drawText (juce::String ((int) std::abs (db)), juce::Rectangle<float> (r.getX(), y - 5.0f, scaleW - 2.0f, 10.0f),
                        juce::Justification::centredRight);
        }
    }

    constexpr int numLeds = 30;
    const float inner = bars.getHeight() - 6.0f;
    const float ledH = inner / (float) numLeds;
    const float colW = (bars.getWidth() - 6.0f) / 2.0f;

    for (int ch = 0; ch < 2; ++ch)
    {
        const float x = bars.getX() + 2.0f + (float) ch * (colW + 2.0f);
        const float level = toNorm (levels[ch]);
        const float peak  = toNorm (peaks[ch]);

        for (int i = 0; i < numLeds; ++i)
        {
            const float segNorm = ((float) i + 0.5f) / (float) numLeds;
            const float dbAt = segNorm * 66.0f - 60.0f;
            auto col = dbAt > 0.0f ? juce::Colour (0xffe33a2e) : dbAt > -12.0f ? juce::Colour (0xfff2c43a)
                                                                               : juce::Colour (0xff46d15a);
            const bool lit = segNorm <= level || std::abs (segNorm - peak) < 0.5f / (float) numLeds;
            g.setColour (lit ? col : col.withAlpha (0.10f));
            const float y = bars.getBottom() - 3.0f - (float) (i + 1) * ledH;
            g.fillRect (x, y + 0.6f, colW, ledH - 1.2f);
        }
    }
}

//==============================================================================
// ParamKnob
//==============================================================================
ParamKnob::ParamKnob (juce::Colour c, const juce::String& l, double def)
    : label (l), labelColour (colours::dimText), defaultNorm (def)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRange (0.0, 1.0, 0.0);
    slider.setColour (juce::Slider::rotarySliderFillColourId, c);
    slider.setDoubleClickReturnValue (true, def);
    slider.setPopupDisplayEnabled (true, true, nullptr);
    slider.setValue (def, juce::dontSendNotification);
    slider.addMouseListener (this, false);

    slider.textFromValueFunction = [this] (double v) -> juce::String
    {
        if (resolve)
            if (auto* p = resolve (false))
                return p->getCurrentValueAsString();
        if (textFn) return textFn (v);
        return juce::String (v, 2);
    };

    slider.onDragStart = [this] { if (resolve) if (auto* p = resolve (true)) p->parameterChangeGestureBegin(); };
    slider.onDragEnd   = [this] { if (resolve) if (auto* p = resolve (false)) p->parameterChangeGestureEnd(); };
    slider.onValueChange = [this]
    {
        if (resolve)
        {
            if (auto* p = resolve (true))
            {
                p->setNormalisedParameter ((float) slider.getValue(), juce::sendNotification);
                return;
            }
        }
        if (setter) setter (slider.getValue());
    };
    addAndMakeVisible (slider);
}

ParamKnob::~ParamKnob()
{
    slider.removeMouseListener (this);
}

void ParamKnob::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() && onRightClick)
        onRightClick();
}

void ParamKnob::setLabel (const juce::String& l, juce::Colour c)
{
    if (l != label || c != labelColour) { label = l; labelColour = c; repaint(); }
}

void ParamKnob::tick()
{
    if (slider.isMouseButtonDown()) return;

    double v = defaultNorm;
    bool live = false;

    if (resolve)
        if (auto* p = resolve (false))
        {
            v = p->getCurrentNormalisedValue();
            live = true;
        }

    if (! live && getter)
    {
        v = getter();
        live = true;
    }

    slider.setValue (v, juce::dontSendNotification);
    slider.setAlpha (live ? 1.0f : 0.55f);
}

void ParamKnob::paint (juce::Graphics& g)
{
    g.setColour (labelColour);
    g.setFont (juce::Font (juce::FontOptions (9.0f, juce::Font::bold)));
    g.drawText (label, getLocalBounds().removeFromBottom (11), juce::Justification::centred, true);
}

void ParamKnob::resized()
{
    slider.setBounds (getLocalBounds().withTrimmedBottom (11));
}

//==============================================================================
// MixerStrip
//==============================================================================
int MixerStrip::sectionHeight (int s, int numSends)
{
    switch (s)
    {
        case secDyn:     return labelBarH + 52;
        case secEq:      return labelBarH + 4 * 42;
        case secInserts: return labelBarH + 4 * 19 + 24;
        case secSends:   return labelBarH + juce::jmax (1, (numSends + 1) / 2) * 50;
        default:         return 0;
    }
}

bool MixerStrip::hasSection (int s) const
{
    switch (s)
    {
        case secDyn:     return kind != Kind::fxReturn;
        case secEq:      return kind == Kind::music || kind == Kind::bus;
        case secInserts: return true;
        case secSends:   return kind == Kind::music || kind == Kind::bus;
        default:         return false;
    }
}

MixerStrip::MixerStrip (te::Edit& e, te::AudioTrack* t, Kind k, int i, juce::Colour c, const juce::Array<int>& sendBuses)
    : track (t), kind (k), edit (e), index (i), colour (c), buses (sendBuses)
{
    nameLabel.setJustificationType (juce::Justification::centred);
    nameLabel.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
    nameLabel.setColour (juce::Label::textColourId, colour.getPerceivedBrightness() > 0.62f ? juce::Colour (0xff111214) : juce::Colours::white);
    nameLabel.setTooltip ("Click = show this channel in the rack. Double-click = rename. Right-click = options.");
    if (kind == Kind::music || kind == Kind::bus)
    {
        nameLabel.setEditable (false, true, false);
        nameLabel.onTextChange = [this] { if (track) track->setName (nameLabel.getText()); };
    }
    nameLabel.addMouseListener (this, false);
    addAndMakeVisible (nameLabel);

    if (kind == Kind::music)
    {
        styleSmall (instrumentButton, colours::accent);
        instrumentButton.setTooltip ("Open the instrument panel");
        instrumentButton.onClick = [this]
        {
            if (track == nullptr) return;
            if (auto* p = fx::getInstrument (track->pluginList)) fx::openWindow (*p);
            else if (onSelect) onSelect (*this);
        };
        addAndMakeVisible (instrumentButton);
    }

    if (hasOutput())
    {
        styleSmall (outButton, colours::bus);
        outButton.setTooltip ("Output: Master or a bus (group channel)");
        outButton.onClick = [this] { if (track != nullptr) routing::showOutputMenu (edit, *track, &outButton, {}); };
        addAndMakeVisible (outButton);
    }

    if (hasSection (secDyn))
    {
        styleSmall (dynOn, juce::Colour (0xfff0a53a));
        dynOn.setTooltip ("Channel compressor on/off");
        dynOn.onClick = [this] { toggleChannelPlugin ("dyn"); };
        addAndMakeVisible (dynOn);

        auto addDyn = [this] (const juce::String& label, juce::StringArray keys, double def)
        {
            auto* knob = dynKnobs.add (new ParamKnob (juce::Colour (0xff46b04f), label, def));
            knob->resolve = [this, keys] (bool create) -> te::AutomatableParameter*
            {
                auto* p = create ? fx::ensureChannelPlugin (edit, chain(), "dyn") : fx::findChannelPlugin (chain(), "dyn");
                return fx::paramByName (p, keys);
            };
            addAndMakeVisible (knob);
        };

        addDyn ("THRES", { "thresh" }, 1.0);
        addDyn ("RATIO", { "ratio" }, 0.2);
        if (kind == Kind::master)
        {
            addDyn ("ATTACK",  { "attack" }, 0.2);
            addDyn ("RELEASE", { "release" }, 0.3);
        }
    }

    if (hasSection (secEq))
    {
        styleSmall (eqOn, juce::Colour (0xff7fd16b));
        eqOn.setTooltip ("Channel EQ on/off");
        eqOn.onClick = [this] { toggleChannelPlugin ("eq"); };
        addAndMakeVisible (eqOn);

        struct Band { const char* name; juce::uint32 col; int band; };
        const Band bands[] = { { "HF", 0xffd8473c, 3 }, { "HMF", 0xff46b04f, 2 }, { "LMF", 0xff4a78d8, 1 }, { "LF", 0xff8c9099, 0 } };

        for (auto& b : bands)
            for (int f = 0; f < 2; ++f)
            {
                const bool isFreq = f == 1;
                auto* knob = eqKnobs.add (new ParamKnob (juce::Colour (b.col), isFreq ? juce::String ("FREQ") : juce::String (b.name), 0.5));
                const int band = b.band;
                knob->resolve = [this, band, isFreq] (bool create) -> te::AutomatableParameter*
                {
                    auto* p = create ? fx::ensureChannelPlugin (edit, chain(), "eq") : fx::findChannelPlugin (chain(), "eq");
                    return fx::eqParam (p, band, isFreq);
                };
                addAndMakeVisible (knob);
            }
    }

    styleSmall (addFxButton, colours::accent);
    addFxButton.setTooltip ("Add an effect to this channel");
    addFxButton.onClick = [this]
    {
        fx::showAddEffectMenu (edit, chain(), &addFxButton, [safe = juce::Component::SafePointer<MixerStrip> (this)]
        {
            if (safe != nullptr) { safe->rebuildInserts(); if (safe->onSelect) safe->onSelect (*safe); }
        });
    };
    addAndMakeVisible (addFxButton);

    if (hasSection (secSends))
    {
        for (int bus : buses)
        {
            auto* knob = sendKnobs.add (new ParamKnob (fx::sendColour (bus), juce::String (bus + 1), 0.0));
            knob->getter = [this, bus] { return track != nullptr ? sendDbToNorm (fx::getSendDb (*track, bus)) : 0.0; };
            knob->setter = [this, bus] (double v) { if (track != nullptr) fx::setSendDb (edit, *track, bus, (float) sendNormToDb (v)); };
            knob->textFn = [] (double v) { const double db = sendNormToDb (v); return db <= -59.9 ? juce::String ("-inf") : juce::String (db, 1) + " dB"; };
            knob->onRightClick = [this, bus] { showSendMenu (bus); };
            knob->slider.setTooltip ("Send " + juce::String (bus + 1) + ". Right-click to change the send effect.");
            addAndMakeVisible (knob);
        }

        styleSmall (addSendButton, colours::send);
        addSendButton.setTooltip ("Create a send effect (reverb, delay ...) that every channel can send to");
        addSendButton.onClick = [this] { fx::showAddSendMenu (edit, &addSendButton, {}); };
        addAndMakeVisible (addSendButton);
    }

    pan.resolve = [this] (bool) -> te::AutomatableParameter* { return fx::paramByName (volume(), { "pan" }); };
    pan.getter  = [this] { auto* v = volume(); return v != nullptr ? (v->getPan() + 1.0) * 0.5 : 0.5; };
    pan.setter  = [this] (double n) { if (auto* v = volume()) v->setPan ((float) (n * 2.0 - 1.0)); };
    addAndMakeVisible (pan);

    fader.setSliderStyle (juce::Slider::LinearVertical);
    fader.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 16);
    fader.setRange (-60.0, 6.0, 0.1);
    fader.setSkewFactorFromMidPoint (-12.0);
    fader.setDoubleClickReturnValue (true, 0.0);
    fader.setTextValueSuffix (" dB");
    fader.setColour (juce::Slider::thumbColourId, colour);
    fader.onDragStart = [this] { if (auto* p = fx::paramByName (volume(), { "vol" })) p->parameterChangeGestureBegin(); };
    fader.onDragEnd   = [this] { if (auto* p = fx::paramByName (volume(), { "vol" })) p->parameterChangeGestureEnd(); };
    fader.onValueChange = [this] { if (auto* v = volume()) v->setVolumeDb ((float) fader.getValue()); };
    addAndMakeVisible (fader);

    if (kind != Kind::master)
    {
        styleSmall (muteButton, juce::Colour (0xffd9a400));
        styleSmall (soloButton, juce::Colour (0xff2f9be0));
        muteButton.setClickingTogglesState (true);
        soloButton.setClickingTogglesState (true);
        muteButton.onClick = [this] { if (track) track->setMute (muteButton.getToggleState()); };
        soloButton.onClick = [this] { if (track) track->setSolo (soloButton.getToggleState()); };
        addAndMakeVisible (muteButton);
        addAndMakeVisible (soloButton);
    }

    addAndMakeVisible (meter);
    if (kind == Kind::master)      meter.attach (fx::ensureMasterMeter (edit));
    else if (track != nullptr)     meter.attach (track->getLevelMeterPlugin());

    rebuildInserts();
    tick();
}

te::PluginList& MixerStrip::chain()
{
    return track != nullptr ? track->pluginList : edit.getMasterPluginList();
}

te::VolumeAndPanPlugin* MixerStrip::volume()
{
    if (kind == Kind::master)
        return edit.getMasterVolumePlugin().get();
    return track != nullptr ? track->getVolumePlugin() : nullptr;
}

void MixerStrip::toggleChannelPlugin (const juce::String& which)
{
    edit.getUndoManager().beginNewTransaction();
    if (auto* p = fx::findChannelPlugin (chain(), which))
        p->setEnabled (! p->isEnabled());
    else if (auto* np = fx::ensureChannelPlugin (edit, chain(), which))
        np->setEnabled (true);
}

juce::String MixerStrip::makeSignature()
{
    juce::String s;
    for (auto* p : fx::getInserts (chain()))
        s << p->itemID.toString() << fx::displayName (*p) << (p->isEnabled() ? "1" : "0") << "|";
    return s;
}

void MixerStrip::rebuildInserts()
{
    insertButtons.clear();
    auto inserts = fx::getInserts (chain());
    const int shown = juce::jmin (4, inserts.size());

    for (int i = 0; i < shown; ++i)
    {
        auto* p = inserts[i];
        const bool more = (i == 3 && inserts.size() > 4);
        auto* b = insertButtons.add (new SlotButton (more ? "+" + juce::String (inserts.size() - 3) + " more"
                                                          : juce::String (i + 1) + "  " + fx::displayName (*p)));
        styleSmall (*b, juce::Colour (0xff6b5a1e));
        b->setToggleState (p->isEnabled() && ! more, juce::dontSendNotification);
        b->setTooltip ("Click = show in the rack, right-click = open / bypass / remove");

        te::Plugin::Ptr ptr (p);
        b->onClick      = [this] { if (onSelect) onSelect (*this); };
        b->onRightClick = [this, ptr, b] { showInsertMenu (ptr.get(), b); };
        addChildComponent (b);
    }

    addFxButton.setEnabled (inserts.size() < fx::maxInserts);
    insertSignature = makeSignature();
    resized();
}

void MixerStrip::showInsertMenu (te::Plugin* p, juce::Component* target)
{
    if (p == nullptr) return;

    juce::PopupMenu m;
    m.addItem (4, "Open in window");
    m.addItem (2, p->isEnabled() ? "Bypass" : "Enable");
    m.addSeparator();
    m.addItem (3, "Remove");

    te::Plugin::Ptr ptr (p);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target),
                     [safe = juce::Component::SafePointer<MixerStrip> (this), ptr] (int r)
    {
        if (safe == nullptr || ptr == nullptr) return;
        if (r == 4) fx::openWindow (*ptr);
        if (r == 2) ptr->setEnabled (! ptr->isEnabled());
        if (r == 3)
        {
            safe->edit.getUndoManager().beginNewTransaction();
            ptr->deleteFromParent();
        }
        safe->rebuildInserts();
    });
}

void MixerStrip::showSendMenu (int bus)
{
    juce::PopupMenu m;
    const auto current = fx::returnEffectName (edit, bus);
    m.addSectionHeader ("Send " + juce::String (bus + 1) + ":  " + current);
    for (int i = 0; i < fx::numSendPresets(); ++i)
        m.addItem (100 + i, fx::sendPresetName (i), true, fx::sendPresetName (i) == current);
    m.addSeparator();
    m.addItem (1, "Send level to 0 dB");
    m.addItem (2, "Turn this send off");
    m.addItem (3, "Remove send " + juce::String (bus + 1) + " from the project");

    m.showMenuAsync (juce::PopupMenu::Options(),
                     [safe = juce::Component::SafePointer<MixerStrip> (this), bus] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (r >= 100)                        fx::setReturnEffect (safe->edit, bus, r - 100);
        else if (r == 1 && safe->track)      fx::setSendDb (safe->edit, *safe->track, bus, 0.0f);
        else if (r == 2 && safe->track)      fx::setSendDb (safe->edit, *safe->track, bus, -60.0f);
        else if (r == 3)                     fx::removeSend (safe->edit, bus);
    });
}

void MixerStrip::showChannelMenu()
{
    juce::PopupMenu m;
    if (kind == Kind::bus && track != nullptr)
    {
        m.addSectionHeader (track->getName());
        m.addItem (1, "Delete bus (channels go back to Master)");
    }
    else if (kind == Kind::fxReturn && track != nullptr)
    {
        const int bus = returnBusOf (*track);
        m.addSectionHeader ("Send " + juce::String (bus + 1));
        for (int i = 0; i < fx::numSendPresets(); ++i)
            m.addItem (100 + i, "Effect: " + fx::sendPresetName (i));
        m.addSeparator();
        m.addItem (2, "Remove this send");
    }
    else return;

    te::Edit* e = &edit;
    const auto id = track->itemID;
    const int bus = returnBusOf (*track);
    m.showMenuAsync (juce::PopupMenu::Options(), [e, id, bus] (int r)
    {
        if (r == 0) return;
        if (r == 1)
        {
            for (auto* t : getLdawBuses (*e))
                if (t->itemID == id) { routing::deleteBus (*e, *t); return; }
        }
        else if (r == 2) fx::removeSend (*e, bus);
        else if (r >= 100) fx::setReturnEffect (*e, bus, r - 100);
    });
}

void MixerStrip::setSections (const bool visible[numSections])
{
    for (int s = 0; s < numSections; ++s)
        show[s] = visible[s];
    resized();
    repaint();
}

void MixerStrip::setSelected (bool s)
{
    if (s != selected) { selected = s; repaint(); }
}

void MixerStrip::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { showChannelMenu(); return; }
    if (onSelect) onSelect (*this);
}

void MixerStrip::tick()
{
    if (kind == Kind::master)
        nameLabel.setText ("MASTER", juce::dontSendNotification);
    else if (track != nullptr && ! nameLabel.isBeingEdited())
        nameLabel.setText (track->getName(), juce::dontSendNotification);

    if (kind == Kind::music && track != nullptr)
    {
        juce::String inst = isAudioTrack (*track) ? "AUDIO" : isMidiTrack (*track) ? "MIDI OUT" : "- no instrument -";
        if (auto* p = fx::getInstrument (track->pluginList)) inst = p->getName();
        instrumentButton.setButtonText (inst);
    }

    if (hasOutput() && track != nullptr)
    {
        auto* dest = routing::outputBus (*track);
        outButton.setButtonText ("> " + (dest != nullptr ? dest->getName() : juce::String ("Master")));
        outButton.setToggleState (dest != nullptr, juce::dontSendNotification);
    }

    if (auto* dyn = fx::findChannelPlugin (chain(), "dyn")) dynOn.setToggleState (dyn->isEnabled(), juce::dontSendNotification);
    else                                                     dynOn.setToggleState (false, juce::dontSendNotification);
    if (auto* eq = fx::findChannelPlugin (chain(), "eq"))    eqOn.setToggleState (eq->isEnabled(), juce::dontSendNotification);
    else                                                     eqOn.setToggleState (false, juce::dontSendNotification);

    for (auto* k : dynKnobs) k->tick();
    for (auto* k : eqKnobs)  k->tick();
    for (int i = 0; i < sendKnobs.size(); ++i)
    {
        const int bus = buses[i];
        sendKnobs[i]->tick();
        sendKnobs[i]->setLabel (juce::String (bus + 1) + " " + shortName (fx::returnEffectName (edit, bus), 7), fx::sendColour (bus));
    }
    pan.tick();

    if (auto* v = volume())
        if (! fader.isMouseButtonDown())
            fader.setValue (v->getVolumeDb(), juce::dontSendNotification);

    if (track != nullptr && kind != Kind::master)
    {
        muteButton.setToggleState (track->isMuted (false), juce::dontSendNotification);
        soloButton.setToggleState (track->isSolo (false), juce::dontSendNotification);
    }

    if (makeSignature() != insertSignature)
        rebuildInserts();

    meter.tick();
}

void MixerStrip::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f, 0.0f);

    g.setColour (stripBg);
    g.fillRect (r);
    g.setColour (edgeCol);
    g.drawRect (r, 1.0f);

    g.setColour (colour);
    g.fillRect (headerArea.toFloat().reduced (2.0f, 2.0f));

    for (int s = 0; s < numSections; ++s)
    {
        if (! show[s]) continue;
        auto area = sectionArea[s];
        auto bar = area.removeFromTop (labelBarH);

        g.setColour (labelBar);
        g.fillRect (bar.reduced (1, 1));
        g.setColour (colour.withAlpha (0.8f));
        g.fillRect (bar.reduced (1, 1).removeFromLeft (3));

        if (! hasSection (s))
        {
            g.setColour (stripBg.darker (0.15f));
            g.fillRect (area.reduced (2, 1));
            continue;
        }

        g.setColour (juce::Colour (sectionInk[s]));
        g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
        auto text = (kind == Kind::master && s == secDyn) ? juce::String ("MASTER COMP") : juce::String (sectionNames[s]);
        g.drawText (text, bar.withTrimmedLeft (8), juce::Justification::centredLeft, false);

        g.setColour (sectionBg);
        g.fillRect (area.reduced (2, 1));
    }

    g.setColour (sectionBg.darker (0.08f));
    g.fillRect (bottomArea.reduced (2, 1));

    g.setColour (colours::dimText);
    g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
    if (kind == Kind::music)
        g.drawText (juce::String (index + 1), bottomArea.getX() + 4, bottomArea.getBottom() - 16, 20, 14, juce::Justification::left);
    else if (kind == Kind::bus)
        g.drawText ("BUS", bottomArea.getX() + 4, bottomArea.getBottom() - 16, 30, 14, juce::Justification::left);
    else if (kind == Kind::fxReturn)
        g.drawText ("SEND", bottomArea.getX() + 4, bottomArea.getBottom() - 16, 36, 14, juce::Justification::left);

    if (selected)
    {
        g.setColour (colours::accent);
        g.drawRect (getLocalBounds().toFloat().reduced (1.0f, 0.5f), 2.0f);
    }
}

void MixerStrip::resized()
{
    const int w = getWidth();
    int y = 0;

    headerArea = { 0, y, w, headerHeight };
    nameLabel.setBounds (headerArea.reduced (4, 3));
    y += headerHeight;

    for (int s = 0; s < numSections; ++s)
    {
        const int h = sectionHeight (s, buses.size());
        sectionArea[s] = show[s] ? juce::Rectangle<int> (0, y, w, h) : juce::Rectangle<int>();
        if (show[s]) y += h;
    }
    bottomArea = { 0, y, w, juce::jmax (0, getHeight() - y) };

    const bool dynVis = show[secDyn] && hasSection (secDyn);
    dynOn.setVisible (dynVis);
    for (auto* k : dynKnobs) k->setVisible (dynVis);
    if (dynVis)
    {
        auto a = sectionArea[secDyn];
        auto bar = a.removeFromTop (labelBarH);
        dynOn.setBounds (bar.removeFromRight (30).reduced (2, 2));
        a = a.reduced (4, 2);
        const int kw = a.getWidth() / juce::jmax (1, dynKnobs.size());
        for (auto* k : dynKnobs)
            k->setBounds (a.removeFromLeft (kw));
    }

    const bool eqVis = show[secEq] && hasSection (secEq);
    eqOn.setVisible (eqVis);
    for (auto* k : eqKnobs) k->setVisible (eqVis);
    if (eqVis)
    {
        auto a = sectionArea[secEq];
        auto bar = a.removeFromTop (labelBarH);
        eqOn.setBounds (bar.removeFromRight (30).reduced (2, 2));
        a = a.reduced (4, 1);
        for (int row = 0; row < 4; ++row)
        {
            auto line = a.removeFromTop (42);
            if (row * 2 + 1 < eqKnobs.size())
            {
                eqKnobs[row * 2]->setBounds (line.removeFromLeft (line.getWidth() / 2));
                eqKnobs[row * 2 + 1]->setBounds (line);
            }
        }
    }

    const bool insVis = show[secInserts];
    addFxButton.setVisible (insVis);
    for (auto* b : insertButtons) b->setVisible (insVis);
    if (insVis)
    {
        auto a = sectionArea[secInserts].withTrimmedTop (labelBarH).reduced (4, 3);
        for (int i = 0; i < 4; ++i)
        {
            auto slot = a.removeFromTop (19).reduced (0, 1);
            if (i < insertButtons.size()) insertButtons[i]->setBounds (slot);
        }
        addFxButton.setBounds (a.removeFromTop (22).reduced (6, 2));
    }

    const bool sendVis = show[secSends] && hasSection (secSends);
    for (auto* k : sendKnobs) k->setVisible (sendVis);
    addSendButton.setVisible (sendVis && sendKnobs.isEmpty());
    if (sendVis)
    {
        auto a = sectionArea[secSends].withTrimmedTop (labelBarH).reduced (2, 1);
        const int cw = a.getWidth() / 2;
        for (int i = 0; i < sendKnobs.size(); ++i)
            sendKnobs[i]->setBounds (a.getX() + (i % 2) * cw, a.getY() + (i / 2) * 50, cw, 50);
        if (sendKnobs.isEmpty())
            addSendButton.setBounds (a.withSizeKeepingCentre (a.getWidth() - 12, 24));
    }

    auto b = bottomArea.reduced (4, 4);
    if (kind == Kind::music)
        instrumentButton.setBounds (b.removeFromTop (20));
    if (hasOutput())
    {
        b.removeFromTop (2);
        outButton.setBounds (b.removeFromTop (20));
    }
    b.removeFromTop (2);
    pan.setBounds (b.removeFromTop (44).withSizeKeepingCentre (48, 44));

    if (kind != Kind::master)
    {
        auto ms = b.removeFromBottom (22);
        b.removeFromBottom (14);
        muteButton.setBounds (ms.removeFromLeft (ms.getWidth() / 2).reduced (1, 0));
        soloButton.setBounds (ms.reduced (1, 0));
    }

    b.removeFromBottom (2);
    const int meterW = kind == Kind::master ? 44 : 36;
    meter.setBounds (b.removeFromRight (meterW).withTrimmedBottom (18));
    fader.setBounds (b);
}

//==============================================================================
// MixerPanel
//==============================================================================
MixerPanel::MixerPanel()
{
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (false, true);
    addAndMakeVisible (viewport);

    const char* names[] = { "DYN", "EQ", "INS", "SEND" };
    for (int s = 0; s < MixerStrip::numSections; ++s)
    {
        auto& b = sectionButtons[s];
        b.setButtonText (names[s]);
        b.setClickingTogglesState (true);
        b.setToggleState (true, juce::dontSendNotification);
        styleSmall (b, juce::Colour (0xff5a4a1e));
        b.setTooltip ("Show / hide this section (sections fold away automatically when the mixer is small)");
        b.onClick = [this, s] { userShow[s] = sectionButtons[s].getToggleState(); resized(); };
        addAndMakeVisible (b);
    }

    styleSmall (addBusButton, colours::bus);
    addBusButton.setTooltip ("Add a bus (group channel). Route channels to it with their '>' output button.");
    addBusButton.onClick = [this]
    {
        if (edit == nullptr) return;
        edit->getUndoManager().beginNewTransaction();
        routing::createBus (*edit, "Bus " + juce::String (getLdawBuses (*edit).size() + 1));
    };
    addAndMakeVisible (addBusButton);

    styleSmall (addSendButton, colours::send);
    addSendButton.setTooltip ("Add a send effect (reverb, delay ...) - every channel gets a send knob for it");
    addSendButton.onClick = [this] { if (edit != nullptr) fx::showAddSendMenu (*edit, &addSendButton, {}); };
    addAndMakeVisible (addSendButton);

    styleSmall (detachButton, colours::accent);
    detachButton.setTooltip ("Open the mixer in its own window (e.g. on a second screen) - or dock it back");
    detachButton.onClick = [this] { if (onDetachToggle) onDetachToggle(); };
    addAndMakeVisible (detachButton);
}

MixerPanel::~MixerPanel()
{
    strips.clear();
}

void MixerPanel::setDetached (bool d)
{
    detachButton.setButtonText (d ? "DOCK" : "WINDOW");
    detachButton.setTooltip (d ? "Put the mixer back into the main window" : "Open the mixer in its own window (e.g. on a second screen)");
}

void MixerPanel::setEdit (te::Edit* e)
{
    strips.clear();
    edit = e;
    rebuild();
}

juce::String MixerPanel::makeTrackSignature()
{
    juce::String s;
    if (edit != nullptr)
        for (auto* t : te::getAudioTracks (*edit))
            s << t->itemID.toString() << (isLdawBus (*t) ? "b" : "") << returnBusOf (*t)
              << t->state.getProperty (colourProp).toString() << ",";
    return s;
}

void MixerPanel::setSelectedChannel (te::EditItemID id, bool master)
{
    selectedID = id;
    masterSelected = master;
    for (auto* s : strips)
        s->setSelected (master ? s->kind == MixerStrip::Kind::master
                               : (s->track != nullptr && s->track->itemID == id));
}

void MixerPanel::rebuild()
{
    strips.clear();
    trackSignature = makeTrackSignature();
    if (edit == nullptr) return;

    juce::Array<int> buses;
    for (auto* r : getReturnTracks (*edit))
        buses.add (returnBusOf (*r));
    numSends = buses.size();

    auto addStrip = [this] (MixerStrip* s)
    {
        s->onSelect = [this] (MixerStrip& st)
        {
            const bool master = st.kind == MixerStrip::Kind::master;
            setSelectedChannel (st.track != nullptr ? st.track->itemID : te::EditItemID(), master);
            if (onChannelSelected) onChannelSelected (st.track, master);
        };
        content.addAndMakeVisible (strips.add (s));
    };

    int i = 0;
    for (auto* t : getMusicTracks (*edit))
    {
        addStrip (new MixerStrip (*edit, t, MixerStrip::Kind::music, i, trackColourFor (*t, i), buses));
        ++i;
    }

    for (auto* t : getLdawBuses (*edit))
        addStrip (new MixerStrip (*edit, t, MixerStrip::Kind::bus, i++, colours::bus, buses));

    for (auto* t : getReturnTracks (*edit))
        addStrip (new MixerStrip (*edit, t, MixerStrip::Kind::fxReturn, i++, fx::sendColour (returnBusOf (*t)), buses));

    addStrip (new MixerStrip (*edit, nullptr, MixerStrip::Kind::master, i++, colours::accent, buses));

    setSelectedChannel (selectedID, masterSelected);
    resized();
}

void MixerPanel::tick()
{
    if (! isShowing()) return;

    if (makeTrackSignature() != trackSignature)
        rebuild();

    for (auto* s : strips)
        s->tick();
}

void MixerPanel::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);

    auto side = getLocalBounds().removeFromLeft (sideWidth);
    g.setColour (colours::panel);
    g.fillRect (side.reduced (2));
    g.setColour (colours::dimText);
    g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
    g.drawText ("SHOW", side.removeFromTop (22), juce::Justification::centred);
}

void MixerPanel::resized()
{
    auto r = getLocalBounds();
    auto side = r.removeFromLeft (sideWidth).reduced (6, 4);
    side.removeFromTop (18);
    for (auto& b : sectionButtons)
        b.setBounds (side.removeFromTop (26).reduced (0, 2));
    side.removeFromTop (12);
    addBusButton.setBounds (side.removeFromTop (26).reduced (0, 2));
    addSendButton.setBounds (side.removeFromTop (26).reduced (0, 2));
    side.removeFromTop (12);
    detachButton.setBounds (side.removeFromTop (26).reduced (0, 2));

    viewport.setBounds (r);

    const int minH = MixerStrip::headerHeight + MixerStrip::bottomMinHeight;
    const int avail = juce::jmax (minH, viewport.getHeight() - viewport.getScrollBarThickness());

    bool vis[MixerStrip::numSections];
    int need = minH;
    for (int s = 0; s < MixerStrip::numSections; ++s)
    {
        vis[s] = userShow[s];
        if (vis[s]) need += MixerStrip::sectionHeight (s, numSends);
    }
    for (int s = 0; s < MixerStrip::numSections && need > avail; ++s)
        if (vis[s]) { vis[s] = false; need -= MixerStrip::sectionHeight (s, numSends); }

    for (int s = 0; s < MixerStrip::numSections; ++s)
        sectionButtons[s].setAlpha (userShow[s] && ! vis[s] ? 0.45f : 1.0f);

    int x = 2;
    MixerStrip::Kind lastKind = MixerStrip::Kind::music;
    for (auto* s : strips)
    {
        if (s->kind != lastKind) x += 10;
        lastKind = s->kind;
        const int w = s->kind == MixerStrip::Kind::master ? masterWidth : stripWidth;
        s->setSections (vis);
        s->setBounds (x, 0, w, avail);
        x += w;
    }

    content.setSize (juce::jmax (x + 2, viewport.getMaximumVisibleWidth()), avail);
}

//==============================================================================
// MixerView (docked) + its separate window
//==============================================================================
class MixerView::MixerWindow : public juce::DocumentWindow
{
public:
    MixerWindow (MixerPanel& p, std::function<void()> onClose)
        : juce::DocumentWindow ("Norrsken - Mixer", colours::background, juce::DocumentWindow::allButtons, true),
          closeCallback (std::move (onClose))
    {
        setUsingNativeTitleBar (true);
        setContentNonOwned (&p, false);
        setResizable (true, false);
        setResizeLimits (500, 320, 8000, 3000);
    }

    ~MixerWindow() override { clearContentComponent(); }

    void closeButtonPressed() override
    {
        // dock back asynchronously (we are deleted by the owner)
        juce::MessageManager::callAsync ([cb = closeCallback] { if (cb) cb(); });
    }

private:
    std::function<void()> closeCallback;
};

MixerView::MixerView()
{
    panel.onChannelSelected = [this] (te::AudioTrack* t, bool master) { if (onChannelSelected) onChannelSelected (t, master); };
    panel.onDetachToggle = [this]
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MixerView> (this)]
        {
            if (safe != nullptr) safe->setDetached (! safe->isDetached());
        });
    };
    addAndMakeVisible (panel);

    dockButton.setColour (juce::TextButton::buttonColourId, colours::panelLight);
    dockButton.onClick = [this] { setDetached (false); };
    addChildComponent (dockButton);
}

MixerView::~MixerView()
{
    stopTimer();
    window = nullptr;
}

void MixerView::setDetached (bool detach)
{
    if (detach == isDetached()) return;

    if (detach)
    {
        removeChildComponent (&panel);

        juce::Component::SafePointer<MixerView> safe (this);
        window = std::make_unique<MixerWindow> (panel, [safe] { if (safe != nullptr) safe->setDetached (false); });

        auto bounds = lastWindowBounds;
        if (bounds.isEmpty())
        {
            auto screen = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
            bounds = screen.withSizeKeepingCentre (juce::jmin (1400, screen.getWidth() - 80), juce::jmin (720, screen.getHeight() - 120));
        }
        window->setBounds (bounds);
        window->setVisible (true);
        window->toFront (true);

        panel.setDetached (true);
        dockButton.setVisible (true);
        startTimerHz (15);
    }
    else
    {
        stopTimer();
        if (window != nullptr)
        {
            lastWindowBounds = window->getBounds();
            window->clearContentComponent();
            window = nullptr;
        }
        addAndMakeVisible (panel);
        panel.setDetached (false);
        dockButton.setVisible (false);
        resized();
    }
    repaint();
}

void MixerView::timerCallback()
{
    panel.tick();
}

void MixerView::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    if (isDetached())
    {
        g.setColour (colours::dimText);
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.drawText ("The mixer is open in its own window.", getLocalBounds().withTrimmedBottom (60), juce::Justification::centred);
    }
}

void MixerView::resized()
{
    if (! isDetached())
        panel.setBounds (getLocalBounds());
    dockButton.setBounds (getLocalBounds().withSizeKeepingCentre (220, 28).translated (0, 20));
}
