#pragma once
// Norrsken 1.1 mixer: channel strips, buses, send returns, master. Can be detached to its own window.
#include "Effects.h"
#include "Tools.h"

//==============================================================================
class LevelMeter : public juce::Component
{
public:
    ~LevelMeter() override { detach(); }

    void attach (te::LevelMeterPlugin*);
    void detach();
    void tick();
    void paint (juce::Graphics&) override;
    bool showScale = true;

private:
    te::Plugin::Ptr meterPlugin;
    te::LevelMeasurer* measurer = nullptr;
    te::LevelMeasurer::Client client;
    float levels[2] { -100.0f, -100.0f }, peaks[2] { -100.0f, -100.0f };
    int peakHold[2] { 0, 0 };
};

//==============================================================================
class ParamKnob : public juce::Component
{
public:
    ParamKnob (juce::Colour, const juce::String& label, double defaultNorm);
    ~ParamKnob() override;

    std::function<te::AutomatableParameter* (bool create)> resolve;
    std::function<double()>              getter;
    std::function<void (double)>         setter;
    std::function<juce::String (double)> textFn;
    std::function<void()>                onRightClick;

    void tick();
    void setLabel (const juce::String&, juce::Colour);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    juce::Slider slider;

private:
    juce::String label;
    juce::Colour labelColour;
    double defaultNorm;
};

//==============================================================================
struct SlotButton : public juce::TextButton
{
    using juce::TextButton::TextButton;
    std::function<void()> onRightClick;

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick(); return; }
        juce::TextButton::mouseDown (e);
    }
};

//==============================================================================
class MixerStrip : public juce::Component
{
public:
    enum class Kind { music, bus, fxReturn, master };
    enum Section { secDyn = 0, secEq, secInserts, secSends, numSections };

    MixerStrip (te::Edit&, te::AudioTrack*, Kind, int index, juce::Colour, const juce::Array<int>& sendBuses);

    static int sectionHeight (int section, int numSends);
    static constexpr int headerHeight = 24;
    static constexpr int bottomMinHeight = 236;

    void setSections (const bool visible[numSections]);
    void setSelected (bool);
    void tick();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    te::PluginList& chain();
    juce::Colour getColour() const { return colour; }

    te::AudioTrack* track;
    const Kind kind;

    std::function<void (MixerStrip&)> onSelect;

private:
    te::Edit& edit;
    const int index;
    const juce::Colour colour;
    const juce::Array<int> buses;
    bool selected = false;
    bool show[numSections] { true, true, true, true };
    juce::Rectangle<int> sectionArea[numSections], headerArea, bottomArea;

    juce::Label nameLabel;
    juce::TextButton instrumentButton, outButton, dynOn { "ON" }, eqOn { "ON" }, addFxButton { "+ FX" },
                     addSendButton { "+ Send" }, muteButton { "M" }, soloButton { "S" };
    juce::OwnedArray<ParamKnob> dynKnobs, eqKnobs, sendKnobs;
    juce::OwnedArray<SlotButton> insertButtons;
    ParamKnob pan { juce::Colour (0xff6b6f78), "PAN", 0.5 };
    juce::Slider fader;
    LevelMeter meter;
    juce::String insertSignature;

    bool hasSection (int s) const;
    bool hasOutput() const { return kind == Kind::music || kind == Kind::bus; }
    te::VolumeAndPanPlugin* volume();
    void rebuildInserts();
    void showInsertMenu (te::Plugin*, juce::Component*);
    void showSendMenu (int bus);
    void showChannelMenu();
    juce::String makeSignature();
    void toggleChannelPlugin (const juce::String& which);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerStrip)
};

//==============================================================================
// The mixer itself (strips + side column). Lives either docked or in its own window.
//==============================================================================
class MixerPanel : public juce::Component
{
public:
    MixerPanel();
    ~MixerPanel() override;

    void setEdit (te::Edit*);
    void rebuild();
    void tick();
    void setSelectedChannel (te::EditItemID trackOrInvalidForMaster, bool master);
    void setDetached (bool);

    std::function<void (te::AudioTrack*, bool master)> onChannelSelected;
    std::function<void()> onDetachToggle;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    te::Edit* edit = nullptr;
    juce::Viewport viewport;
    juce::Component content;
    juce::OwnedArray<MixerStrip> strips;
    juce::String trackSignature;
    juce::TextButton addBusButton { "+ BUS" }, addSendButton { "+ SEND" }, detachButton { "WINDOW" };
    int numSends = 0;

    te::EditItemID selectedID;
    bool masterSelected = false;
    bool userShow[MixerStrip::numSections] { true, true, true, true };
    juce::TextButton sectionButtons[MixerStrip::numSections];

    juce::String makeTrackSignature();
};

//==============================================================================
// What the main window uses: the docked mixer, or a placeholder while it is in its own window
//==============================================================================
class MixerView : public juce::Component,
                  private juce::Timer
{
public:
    MixerView();
    ~MixerView() override;

    void setEdit (te::Edit* e)                                { panel.setEdit (e); }
    void rebuild()                                            { panel.rebuild(); }
    void tick()                                               { if (window == nullptr) panel.tick(); }
    void setSelectedChannel (te::EditItemID id, bool master)  { panel.setSelectedChannel (id, master); }
    bool isDetached() const                                   { return window != nullptr; }
    void setDetached (bool);

    std::function<void (te::AudioTrack*, bool master)> onChannelSelected;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class MixerWindow;
    MixerPanel panel;
    std::unique_ptr<MixerWindow> window;
    juce::TextButton dockButton { "Bring the mixer back here" };
    juce::Rectangle<int> lastWindowBounds;

    void timerCallback() override;
};
