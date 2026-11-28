#pragma once
// Norrsken: the device rack (right panel) - MIDI FX > Instrument > Audio FX for the selected channel
#include "Effects.h"
#include "Tools.h"
#include "EngineUI.h"

class DeviceSlot : public juce::Component
{
public:
    enum class Role { midiFx, instrument, effect };

    DeviceSlot (te::Plugin&, te::PluginList&, Role, int number, bool canMoveUp, bool canMoveDown);
    ~DeviceSlot() override;

    int heightFor (int width) const;
    void paint (juce::Graphics&) override;
    void resized() override;

    te::Plugin::Ptr plugin;
    const Role role;
    std::function<void()> onChanged;

private:
    te::PluginList& list;
    int number;
    juce::TextButton foldButton, powerButton, upButton { "^" }, downButton { "v" }, removeButton { "x" }, panelButton { "Panel" };
    std::unique_ptr<GenericPluginEditor> body;
    juce::String name, subtitle;
    juce::Colour accent;

    bool folded() const { return (bool) plugin->state.getProperty (ldaw::foldedProp, false); }
};

//==============================================================================
class RackPanel : public juce::Component,
                  public juce::DragAndDropTarget
{
public:
    RackPanel();
    ~RackPanel() override;

    void setTarget (te::Edit*, te::AudioTrack* track, bool master, int colourIndex);
    void tick();

    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragEnter (const SourceDetails&) override { dropHover = true; repaint(); }
    void itemDragExit (const SourceDetails&) override  { dropHover = false; repaint(); }
    void itemDropped (const SourceDetails&) override;

    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void (const juce::String& dragDescription, te::AudioTrack*, bool master)> onBrowserDrop;
    std::function<void (te::AudioTrack&)> onMidiOutMenu;
    std::function<void (te::AudioTrack&)> onInputMenu;

    te::PluginList* chain();
    te::AudioTrack* track() const;
    bool isMaster() const { return master; }

private:
    te::Edit* edit = nullptr;
    te::EditItemID trackID;
    bool master = false;
    int colourIndex = 0;
    bool dropHover = false;
    juce::String signature, typeText;

    juce::Label nameLabel;
    juce::TextButton outputButton, ioButton;
    juce::Slider volume, pan;

    juce::Viewport viewport;
    juce::Component content;
    juce::OwnedArray<DeviceSlot> slots;
    juce::OwnedArray<juce::Label> sectionLabels;
    juce::OwnedArray<juce::TextButton> addButtons;

    void rebuild();
    juce::String makeSignature();
    void layoutContent();
    juce::Colour colour() const;
};
