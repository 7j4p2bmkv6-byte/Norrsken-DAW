
#pragma once
// Norrsken main window
#include <JuceHeader.h>
#include "EngineUI.h"
#include "DawLook.h"
#include "Theme.h"
#include "Effects.h"
#include "Tools.h"
#include "ToolBar.h"
#include "AudioTracks.h"
#include "ArrangeView.h"
#include "MidiEditors.h"
#include "AudioEditor.h"
#include "MixerView.h"
#include "RackPanel.h"
#include "Browser.h"
using namespace ldaw;
//==============================================================================
class IconButton : public juce::Button
{
public:
    IconButton (icons::Transport t, juce::Colour on, const juce::String& tip)
        : juce::Button (tip), icon (t), onColour (on) { setTooltip (tip); setWantsKeyboardFocus (false); }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const bool on = getToggleState();
        g.setColour (on ? onColour.withAlpha (0.9f) : (over ? colours::panelLight.brighter (0.1f) : colours::panelLight));
        if (down) g.setColour (colours::panelLight.darker (0.2f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (on ? juce::Colours::white : (icon == icons::Transport::record ? colours::record : colours::text));
        icons::draw (g, icon, r.withSizeKeepingCentre (r.getHeight() * 0.46f, r.getHeight() * 0.46f));
    }
private:
    icons::Transport icon;
    juce::Colour onColour;
};
//==============================================================================
class TrackHeader : public juce::Component
{
public:
    TrackHeader (te::AudioTrack& t, int index, juce::Colour);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void refresh();
    void setSelected (bool);
    void setArmed (bool);
    te::AudioTrack& track;
    const int index;
    const bool isAudio, isMidi;
    std::function<void (TrackHeader&)>       onSelect, onSourceClicked, onAutomation, onMenu;
    std::function<void (TrackHeader&, bool)> onArm;
private:
    bool selected = false;
    juce::Colour colour;
    juce::Label      nameLabel;
    juce::TextButton sourceButton, autoButton { "A" }, armButton { "R" }, muteButton { "M" }, soloButton { "S" };
    juce::Slider     volumeSlider;
    juce::String     outputText;
};
//==============================================================================
class AutoLaneHeader : public juce::Component
{
public:
    AutoLaneHeader (te::AudioTrack&, te::AutomatableParameter::Ptr, const juce::String& key,
                    const juce::String& title, juce::Colour);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();
    te::AudioTrack& track;
    te::AutomatableParameter::Ptr param;
    const juce::String key;
    std::function<void (AutoLaneHeader&)> onRemove, onClear;
private:
    juce::String title, valueText;
    juce::Colour colour;
    juce::TextButton clearButton { "Clear" }, removeButton { "x" };
};
//==============================================================================
class DividerBar : public juce::Component
{
public:
    explicit DividerBar (bool vertical = false) : isVertical (vertical)
    {
        setMouseCursor (vertical ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::UpDownResizeCursor);
    }
    std::function<void (int delta)> onDrag;
    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::edge);
        g.setColour (juce::Colour (0xff3a3c42));
        const float cx = (float) getWidth() * 0.5f, cy = (float) getHeight() * 0.5f;
        for (int i = -1; i <= 1; ++i)
        {
            const float x = isVertical ? cx : cx + (float) (i * 7);
            const float y = isVertical ? cy + (float) (i * 7) : cy;
            g.fillEllipse (x - 1.2f, y - 1.2f, 2.4f, 2.4f);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override { last = isVertical ? e.getScreenX() : e.getScreenY(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const int now = isVertical ? e.getScreenX() : e.getScreenY();
        const int d = now - last;
        last = now;
        if (d != 0 && onDrag) onDrag (d);
    }
private:
    bool isVertical;
    int last = 0;
};
//==============================================================================
class TracksArea : public juce::Component
{
public:
    TracksArea();
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::OwnedArray<TrackHeader> rows;
    juce::OwnedArray<AutoLaneHeader> autoHeaders;
    std::vector<ldaw::Lane> lanes;
    ArrangeView arrange;
};
//==============================================================================
class MainComponent : public juce::Component,
                      public juce::MenuBarModel,
                      public juce::DragAndDropContainer,
                      private juce::Timer,
                      private juce::ScrollBar::Listener
{
public:
    MainComponent();
    ~MainComponent() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex (int, const juce::String&) override;
    void menuItemSelected (int, int) override;
    bool confirmQuit();
private:
    te::Engine engine { NORRSKEN_APP_NAME, std::make_unique<AppUIBehaviour>(), nullptr };
    std::unique_ptr<te::Edit> edit;
    juce::File currentFile;
    bool hasBeenSaved = false;
    juce::ApplicationProperties appProps;
    int  selectedTrack = 0;
    bool armed = false;
    bool browserShown = true, rackShown = true, bottomShown = true;
    bool bottomMixer = false, editorIsAudio = false;
    int  browserWidth = 230, rackWidth = 320, bottomHeight = 330;
    int  tickCount = 0;
    double loopStartBeat = 0.0, loopEndBeat = 16.0;
    te::EditItemID lastMidiTarget;
    juce::String laneSignature;
    std::map<juce::String, int> knownPointCounts;
    juce::TooltipWindow tooltips { this, 700 };
    juce::MenuBarComponent menuBar { this };
    // transport bar
    IconButton toStartButton { icons::Transport::toStart, colours::accent, "Back to start (Enter)" },
               stopButton    { icons::Transport::stop, colours::accent, "Stop (Enter)" },
               playButton    { icons::Transport::play, colours::play, "Play / stop (Space)" },
               recordButton  { icons::Transport::record, colours::record, "Record (R)" },
               loopButton    { icons::Transport::loop, colours::accent, "Loop" },
               clickButton   { icons::Transport::metronome, colours::accent, "Metronome (click)" };
    juce::TextButton countInButton { "Count-in" }, readButton { "Read" }, writeButton { "Write" };
    juce::Slider     tempoSlider;
    juce::Label      positionLabel, projectLabel, signatureLabel { {}, "4/4" };
    juce::ComboBox   loopLengthBox;
    // arrange tool row
    ToolBar          arrangeToolBar { arrangeTools() };
    juce::TextButton fitButton { "Fit" };
    juce::Label      toolHintLabel;
    juce::Viewport   viewport;
    TracksArea       tracksArea;
    juce::ScrollBar  hScroll { false };
    BrowserPanel     browser { engine };
    RackPanel        rack;
    juce::TextButton editorTab { "Editor" }, mixerTab { "Mixer" }, collapseButton { "v" };
    MidiEditorPanel  midiEditor;
    AudioEditorPanel audioEditor;
    MixerView        mixerView;
    DividerBar       browserDivider { true }, rackDivider { true }, bottomDivider;
    juce::Label      statusLabel, deviceLabel;
    float            cpu = 0.0f;
    std::unique_ptr<juce::FileChooser> chooser;
    enum TrackKind { instrumentKind = 0, audioKind, midiKind };
    // project
    void newProject (const juce::File& templateFile);
    void newFromDefault();
    void setEdit (std::unique_ptr<te::Edit>);
    void saveProject (bool saveAs);
    void openProject();
    void saveAsTemplate();
    void loadSettings();
    void saveSettings();
    // tracks
    void rebuildTracks();
    juce::String makeLaneSignature();
    void selectTrack (int index);
    void showInRack (te::AudioTrack*, bool master);
    void routeInputs();
    te::AudioTrack* addTrack (int kind, const juce::String& name = {});
    void deleteTrack (te::AudioTrack&);
    void showTrackMenu (TrackHeader&);
    void chooseInput (te::AudioTrack&, juce::Component* target);
    void chooseMidiOut (te::AudioTrack&, juce::Component* target);
    te::AudioTrack* getTrack (int index) const;
    te::AudioTrack* findTrack (te::EditItemID) const;
    int indexOf (te::AudioTrack*) const;
    // sidechain + bounce (vocoder support)
    void chooseSidechain (te::AudioTrack&);
    te::AudioTrack* getSilentBus();
    void bounceTrack (te::AudioTrack&);
    void doBounce (te::EditItemID trackID, bool loopOnly, bool addTail, bool muteOriginal);
    // browser items
    void applyBrowserItem (const juce::String& description, int trackIndex, double beat);
    void applyToChain (const juce::String& description, te::AudioTrack*, bool master);
    // automation
    void showAutomationMenu (TrackHeader&);
    void showRecordedAutomation (bool all);
    // audio
    void importAudio (int trackIndex, double beat);
    void importFiles (juce::Array<juce::File>, int trackIndex, double beat);
    void showClipTempoDialog (te::EditItemID);
    void makeRecordedAudioFollowTempo();
    // transport + view
    void updateLoopRange();
    void setLoopBeats (double startBeat, double endBeat);
    void togglePlay();
    void stopOrReturnToZero();
    void toggleRecord();
    void setArrangeTool (EditTool);
    void zoomArrange (double factor, double anchorBeat);
    void fitArrange();
    void updateScrollRange();
    void scrollBarMoved (juce::ScrollBar*, double) override;
    void showAudioSettings();
    void showPluginScanner();
    void showShortcuts();
    void setStatus (const juce::String&);
    void openEditor (te::EditItemID, int mode);
    void showBottom (bool mixer);
    void setUiScale (float);
    void timerCallback() override;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
