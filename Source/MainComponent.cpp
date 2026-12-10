
#include "MainComponent.h"
//==============================================================================
namespace
{
    void styleToggle (juce::TextButton& b, juce::Colour onColour)
    {
        b.setClickingTogglesState (true);
        b.setColour (juce::TextButton::buttonOnColourId, onColour);
        b.setColour (juce::TextButton::buttonColourId, colours::panelLight);
        b.setWantsKeyboardFocus (false);
    }
    juce::File projectsFolder()
    {
        auto dir = appFolder().getChildFile ("Projects");
        dir.createDirectory();
        return dir;
    }
    juce::String pluginTitle (te::Plugin& p)
    {
        if (dynamic_cast<te::VolumeAndPanPlugin*> (&p) != nullptr) return "Mixer";
        return fx::displayName (p);
    }
    bool isAutomatablePlugin (te::Plugin& p)
    {
        return dynamic_cast<te::LevelMeterPlugin*> (&p) == nullptr
            && dynamic_cast<te::AuxReturnPlugin*> (&p) == nullptr
            && p.getNumAutomatableParameters() > 0;
    }
    const juce::StringArray tempoSources { "The BPM typed above",
                                           "File is exactly 1 bar long", "File is exactly 2 bars long",
                                           "File is exactly 4 bars long", "File is exactly 8 bars long",
                                           "File is exactly 16 bars long" };
    const int tempoSourceBars[] = { 0, 1, 2, 4, 8, 16 };
    juce::String toolHint (EditTool t)
    {
        switch (t)
        {
            case EditTool::select: return "Select: move clips, drag the right edge to resize, Ctrl-drag = copy.";
            case EditTool::draw:   return "Draw: click an empty spot to create a clip, drag to set its length.";
            case EditTool::paint:  return "Copy brush: click a clip to pick it up, then click/drag to paint copies.";
            case EditTool::erase:  return "Eraser: click or drag over clips to delete them.";
            case EditTool::slice:  return "Scissors: click a clip to cut it (Shift = 1/16, Alt = free).";
            case EditTool::zoom:   return "Zoom: click = in, Alt-click = out. Ctrl + wheel zooms, Shift + wheel scrolls.";
        }
        return {};
    }
    juce::String instrumentNameFor (te::AudioTrack& t)
    {
        if (auto* p = fx::getInstrument (t.pluginList)) return p->getName();
        return "+ Instrument";
    }
    const juce::Identifier silentBusProp ("ldawSilentBus");
}
//==============================================================================
// TrackHeader
//==============================================================================
TrackHeader::TrackHeader (te::AudioTrack& t, int i, juce::Colour c)
    : track (t), index (i), isAudio (isAudioTrack (t)), isMidi (isMidiTrack (t)), colour (c)
{
    nameLabel.setEditable (false, true, false);
    nameLabel.setColour (juce::Label::textColourId, colours::text);
    nameLabel.setFont (juce::Font (juce::FontOptions (13.5f, juce::Font::bold)));
    nameLabel.onTextChange = [this] { track.setName (nameLabel.getText()); };
    nameLabel.addMouseListener (this, false);
    addAndMakeVisible (nameLabel);
    sourceButton.setColour (juce::TextButton::buttonColourId, colours::panelDark);
    sourceButton.setColour (juce::TextButton::textColourOffId, colours::dimText);
    sourceButton.setWantsKeyboardFocus (false);
    sourceButton.setTooltip (isAudio ? "Audio input to record from" : isMidi ? "MIDI output (hardware) and channel" : "Instrument");
    sourceButton.onClick = [this] { if (onSourceClicked) onSourceClicked (*this); };
    addAndMakeVisible (sourceButton);
    for (auto* b : { &autoButton, &armButton, &muteButton, &soloButton })
    {
        b->setColour (juce::TextButton::buttonColourId, colours::panelLight);
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }
    autoButton.setColour (juce::TextButton::textColourOffId, colours::automation);
    autoButton.setTooltip ("Automation lanes");
    autoButton.onClick = [this] { if (onAutomation) onAutomation (*this); };
    styleToggle (armButton,  colours::record);
    styleToggle (muteButton, juce::Colour (0xffd9a400));
    styleToggle (soloButton, juce::Colour (0xff2f9be0));
    armButton.setTooltip ("Record arm");
    armButton.onClick  = [this] { if (onArm) onArm (*this, armButton.getToggleState()); };
    muteButton.onClick = [this] { track.setMute (muteButton.getToggleState()); };
    soloButton.onClick = [this] { track.setSolo (soloButton.getToggleState()); };
    volumeSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    volumeSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    volumeSlider.setRange (-60.0, 6.0, 0.1);
    volumeSlider.setSkewFactorFromMidPoint (-12.0);
    volumeSlider.setDoubleClickReturnValue (true, 0.0);
    volumeSlider.setColour (juce::Slider::thumbColourId, colour);
    volumeSlider.setPopupDisplayEnabled (true, true, nullptr);
    volumeSlider.setTextValueSuffix (" dB");
    volumeSlider.onDragStart = [this] { if (auto* p = fx::paramByName (track.getVolumePlugin(), { "vol" })) p->parameterChangeGestureBegin(); };
    volumeSlider.onDragEnd   = [this] { if (auto* p = fx::paramByName (track.getVolumePlugin(), { "vol" })) p->parameterChangeGestureEnd(); };
    volumeSlider.onValueChange = [this] { if (auto vp = track.getVolumePlugin()) vp->setVolumeDb ((float) volumeSlider.getValue()); };
    if (! isMidi) addAndMakeVisible (volumeSlider);
    refresh();
}
void TrackHeader::refresh()
{
    if (! nameLabel.isBeingEdited())
        nameLabel.setText (track.getName(), juce::dontSendNotification);
    if (isAudio)
    {
        auto in = track.state.getProperty (inputProp).toString();
        sourceButton.setButtonText ("In: " + (in.isEmpty() ? juce::String ("default") : in));
    }
    else if (isMidi) sourceButton.setButtonText (midiout::describe (track));
    else             sourceButton.setButtonText (instrumentNameFor (track) + (fx::getMidiFx (track.pluginList).isEmpty() ? "" : "  + MIDI FX"));
    muteButton.setToggleState (track.isMuted (false), juce::dontSendNotification);
    soloButton.setToggleState (track.isSolo (false),  juce::dontSendNotification);
    if (auto vp = track.getVolumePlugin())
        if (! volumeSlider.isMouseButtonDown())
            volumeSlider.setValue (vp->getVolumeDb(), juce::dontSendNotification);
    auto out = (! isMidi && routing::outputBus (track) != nullptr) ? "> " + routing::outputName (track) : juce::String();
    if (out != outputText) { outputText = out; repaint(); }
}
void TrackHeader::setSelected (bool s) { selected = s; repaint(); }
void TrackHeader::setArmed (bool a)    { armButton.setToggleState (a, juce::dontSendNotification); }
void TrackHeader::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    g.setColour (selected ? colours::panelLight : colours::panel);
    g.fillRect (r);
    g.setColour (colour);
    g.fillRect (r.removeFromLeft (5));
    g.setColour (colours::edge);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
    g.setColour (colours::dimText);
    g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
    g.drawText (juce::String (index + 1), 9, 4, 20, 14, juce::Justification::left);
    if (outputText.isNotEmpty())
    {
        g.setColour (colours::bus);
        g.setFont (juce::Font (juce::FontOptions (9.5f, juce::Font::bold)));
        g.drawText (outputText, getWidth() - 86, getHeight() - 16, 80, 12, juce::Justification::right, true);
    }
}
void TrackHeader::resized()
{
    auto r = getLocalBounds().reduced (4, 4).withTrimmedLeft (22);
    auto top = r.removeFromTop (22);
    auto btns = top.removeFromRight (4 * 23);
    autoButton.setBounds (btns.removeFromLeft (23).reduced (1, 1));
    armButton.setBounds  (btns.removeFromLeft (23).reduced (1, 1));
    muteButton.setBounds (btns.removeFromLeft (23).reduced (1, 1));
    soloButton.setBounds (btns.removeFromLeft (23).reduced (1, 1));
    nameLabel.setBounds (top.withTrimmedLeft (-4));
    r.removeFromTop (3);
    auto bottom = r.removeFromTop (20);
    sourceButton.setBounds (bottom.removeFromLeft (isMidi ? bottom.getWidth() : bottom.getWidth() * 3 / 5).reduced (0, 1));
    bottom.removeFromLeft (6);
    volumeSlider.setBounds (bottom);
}
void TrackHeader::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { if (onMenu) onMenu (*this); return; }
    if (onSelect) onSelect (*this);
}
//==============================================================================
// AutoLaneHeader
//==============================================================================
AutoLaneHeader::AutoLaneHeader (te::AudioTrack& t, te::AutomatableParameter::Ptr p, const juce::String& k,
                                const juce::String& ttl, juce::Colour c)
    : track (t), param (p), key (k), title (ttl), colour (c)
{
    for (auto* b : { &clearButton, &removeButton })
    {
        b->setColour (juce::TextButton::buttonColourId, colours::panelLight);
        addAndMakeVisible (b);
    }
    clearButton.setTooltip ("Delete all automation points in this lane");
    removeButton.setTooltip ("Hide this lane (the automation stays)");
    clearButton.onClick  = [this] { if (onClear) onClear (*this); };
    removeButton.onClick = [this] { if (onRemove) onRemove (*this); };
    tick();
}
void AutoLaneHeader::tick()
{
    auto v = param != nullptr ? param->getCurrentValueAsString() : juce::String();
    if (v != valueText) { valueText = v; repaint(); }
}
void AutoLaneHeader::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    g.setColour (colours::panelDark);
    g.fillRect (r);
    g.setColour (colour.withAlpha (0.5f));
    g.fillRect (r.removeFromLeft (5));
    g.setColour (colours::automation);
    g.fillRect (12, 8, 2, getHeight() - 16);
    g.setColour (colours::text);
    g.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
    g.drawText (title, 20, 4, getWidth() - 100, 16, juce::Justification::centredLeft, true);
    g.setColour (colours::automation);
    g.setFont (juce::Font (juce::FontOptions (10.5f)));
    g.drawText (valueText, 20, 21, getWidth() - 100, 14, juce::Justification::centredLeft, true);
    g.setColour (colours::edge);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
}
void AutoLaneHeader::resized()
{
    auto r = getLocalBounds().reduced (6, 10);
    removeButton.setBounds (r.removeFromRight (22));
    r.removeFromRight (3);
    clearButton.setBounds (r.removeFromRight (46));
}
//==============================================================================
// TracksArea
//==============================================================================
TracksArea::TracksArea()
{
    addAndMakeVisible (arrange);
}
void TracksArea::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    g.setColour (colours::panelDark);
    g.fillRect (0, 0, headerWidth, rulerHeight);
    g.setColour (colours::dimText);
    g.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)));
    g.drawText ("TRACKS", 10, 0, 100, rulerHeight, juce::Justification::centredLeft);
}
void TracksArea::resized()
{
    int autoIndex = 0;
    for (auto& l : lanes)
    {
        if (l.isAuto())
        {
            if (auto* h = autoHeaders[autoIndex++])
                h->setBounds (0, l.y, headerWidth, l.h);
        }
        else if (auto* row = rows[l.trackIndex])
        {
            row->setBounds (0, l.y, headerWidth, l.h);
        }
    }
    arrange.setBounds (headerWidth + 1, 0, juce::jmax (100, getWidth() - headerWidth - 1), getHeight());
}
//==============================================================================
// MainComponent
//==============================================================================
MainComponent::MainComponent()
{
    setWantsKeyboardFocus (true);
    juce::PropertiesFile::Options opts;
    opts.applicationName = NORRSKEN_APP_NAME;
    opts.filenameSuffix = "settings";
    opts.folderName = NORRSKEN_APP_NAME;
    opts.osxLibrarySubFolder = "Application Support";
    appProps.setStorageParameters (opts);
    addAndMakeVisible (menuBar);
    // ---- transport ------------------------------------------------------------
    for (auto* b : std::initializer_list<juce::Button*> { &toStartButton, &stopButton, &playButton, &recordButton, &loopButton, &clickButton })
        addAndMakeVisible (b);
    loopButton.setClickingTogglesState (true);
    clickButton.setClickingTogglesState (true);
    styleToggle (countInButton, colours::accent);
    styleToggle (readButton, colours::play);
    styleToggle (writeButton, colours::record);
    countInButton.setTooltip ("One bar count-in before recording");
    readButton.setTooltip ("Automation read (play back automation)");
    writeButton.setTooltip ("Automation write: press Play and move knobs/faders to record them");
    for (auto* b : { &countInButton, &readButton, &writeButton }) addAndMakeVisible (b);
    toStartButton.onClick = [this] { if (edit) { edit->getTransport().setPosition (te::TimePosition()); } };
    stopButton.onClick    = [this] { stopOrReturnToZero(); };
    playButton.onClick    = [this] { togglePlay(); };
    recordButton.onClick  = [this] { toggleRecord(); };
    loopButton.onClick    = [this] { if (edit) { edit->getTransport().looping = loopButton.getToggleState(); updateLoopRange(); } };
    clickButton.onClick   = [this] { if (edit) edit->clickTrackEnabled = clickButton.getToggleState(); };
    countInButton.onClick = [this] { if (edit) tools::setCountIn (*edit, countInButton.getToggleState()); };
    readButton.onClick    = [this] { if (edit) edit->getAutomationRecordManager().setReadingAutomation (readButton.getToggleState()); };
    writeButton.onClick   = [this]
    {
        if (edit == nullptr) return;
        edit->getAutomationRecordManager().setWritingAutomation (writeButton.getToggleState());
        if (writeButton.getToggleState())
            setStatus ("Automation write ON: press Play and move knobs/faders. Recorded lanes appear under the tracks.");
    };
    tempoSlider.setSliderStyle (juce::Slider::IncDecButtons);
    tempoSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 54, 24);
    tempoSlider.setRange (40.0, 240.0, 1.0);
    tempoSlider.setValue (120.0, juce::dontSendNotification);
    tempoSlider.setTextValueSuffix (" BPM");
    tempoSlider.setTooltip ("Tempo");
    tempoSlider.onValueChange = [this]
    {
        if (edit == nullptr) return;
        if (auto tempo = edit->tempoSequence.getTempo (0))
            tempo->setBpm (tempoSlider.getValue());
        updateLoopRange();
    };
    addAndMakeVisible (tempoSlider);
    signatureLabel.setColour (juce::Label::textColourId, colours::text);
    signatureLabel.setJustificationType (juce::Justification::centred);
    signatureLabel.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
    addAndMakeVisible (signatureLabel);
    positionLabel.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 22.0f, juce::Font::bold)));
    positionLabel.setColour (juce::Label::textColourId, colours::accent);
    positionLabel.setColour (juce::Label::backgroundColourId, juce::Colour (0xff0c0d0f));
    positionLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (positionLabel);
    projectLabel.setFont (juce::Font (juce::FontOptions (13.0f)));
    projectLabel.setColour (juce::Label::textColourId, colours::dimText);
    addAndMakeVisible (projectLabel);
    for (int bars : { 1, 2, 4, 8, 16, 32 })
        loopLengthBox.addItem ("Loop " + juce::String (bars) + (bars == 1 ? " bar" : " bars"), bars);
    loopLengthBox.setSelectedId (4, juce::dontSendNotification);
    loopLengthBox.setTooltip ("Loop length from bar 1 (or right-click a marker / clip to loop it)");
    loopLengthBox.onChange = [this] { setLoopBeats (0.0, juce::jmax (1, loopLengthBox.getSelectedId()) * 4.0); };
    addAndMakeVisible (loopLengthBox);
    // ---- arrange tools ------------------------------------------------------------
    arrangeToolBar.onChange = [this] (EditTool t) { setArrangeTool (t); };
    addAndMakeVisible (arrangeToolBar);
    fitButton.setColour (juce::TextButton::buttonColourId, colours::panelLight);
    fitButton.setTooltip ("Zoom to fit the whole song");
    fitButton.onClick = [this] { fitArrange(); };
    addAndMakeVisible (fitButton);
    toolHintLabel.setColour (juce::Label::textColourId, colours::dimText);
    toolHintLabel.setFont (juce::Font (juce::FontOptions (11.5f)));
    addAndMakeVisible (toolHintLabel);
    auto& arr = tracksArea.arrange;
    arr.onLaneClicked  = [this] (int i) { midiEditor.wantsKeys = false; audioEditor.wantsKeys = false; selectTrack (i); };
    arr.onClipsChanged = [this] { tracksArea.arrange.repaint(); };
    arr.onOpenEditor   = [this] (te::EditItemID id, int mode) { openEditor (id, mode); };
    arr.onClipSelected = [this] (te::EditItemID id)
    {
        if (bottomShown && ! bottomMixer && id.isValid() && edit != nullptr)
            if (auto* c = te::findClipForID (*edit, id))
                openEditor (id, dynamic_cast<te::WaveAudioClip*> (c) != nullptr ? 3 : -1);
    };
    arr.onImportAt     = [this] (int trackIndex, double beat) { importAudio (trackIndex, beat); };
    arr.onFilesDropped = [this] (juce::Array<juce::File> files, int trackIndex, double beat) { importFiles (files, trackIndex, beat); };
    arr.onClipTempo    = [this] (te::EditItemID id) { showClipTempoDialog (id); };
    arr.onSetLoop      = [this] (double s, double e) { setLoopBeats (s, e); };
    arr.onBrowserDrop  = [this] (const juce::String& d, int trackIndex, double beat) { applyBrowserItem (d, trackIndex, beat); };
    arr.onZoom         = [this] (double f, double at) { zoomArrange (f, at); };
    arr.onScroll       = [this] (double d)
    {
        tracksArea.arrange.viewStart = juce::jmax (0.0, tracksArea.arrange.viewStart + d);
        updateScrollRange();
        tracksArea.arrange.repaint();
    };
    viewport.setViewedComponent (&tracksArea, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);
    hScroll.setAutoHide (false);
    hScroll.addListener (this);
    addAndMakeVisible (hScroll);
    // ---- browser + rack ------------------------------------------------------------
    browser.onActivate = [this] (const juce::String& d)
    {
        const double beat = edit != nullptr ? std::floor (beatOf (*edit, edit->getTransport().getPosition())) : 0.0;
        applyBrowserItem (d, getTrack (selectedTrack) != nullptr ? selectedTrack : -1, beat);
    };
    browser.onOverridesChanged = [this] { saveSettings(); };
    browser.onSaveTemplate     = [this] { saveAsTemplate(); };
    browser.onScanPlugins      = [this] { showPluginScanner(); };
    browser.onSampleFolderChanged = [this] (const juce::File&) { saveSettings(); };
    addAndMakeVisible (browser);
    rack.onBrowserDrop = [this] (const juce::String& d, te::AudioTrack* t, bool master) { applyToChain (d, t, master); };
    rack.onMidiOutMenu = [this] (te::AudioTrack& t) { chooseMidiOut (t, &rack); };
    rack.onInputMenu   = [this] (te::AudioTrack& t) { chooseInput (t, &rack); };
    addAndMakeVisible (rack);
    // ---- bottom panel ------------------------------------------------------------
    for (auto* b : { &editorTab, &mixerTab, &collapseButton })
    {
        b->setColour (juce::TextButton::buttonColourId, colours::panelLight);
        b->setColour (juce::TextButton::buttonOnColourId, colours::accent);
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }
    editorTab.setTooltip ("Piano roll / step editor / audio editor (F2)");
    mixerTab.setTooltip ("Mixer (F3)");
    collapseButton.setTooltip ("Hide / show the bottom panel");
    editorTab.onClick      = [this] { showBottom (false); };
    mixerTab.onClick       = [this] { showBottom (true); };
    collapseButton.onClick = [this] { bottomShown = ! bottomShown; resized(); };
    audioEditor.onStatus    = [this] (const juce::String& s) { setStatus (s); };
    audioEditor.onClipTempo = [this] (te::EditItemID id) { showClipTempoDialog (id); };
    mixerView.onChannelSelected = [this] (te::AudioTrack* t, bool master)
    {
        if (t != nullptr && ! master)
            if (int i = indexOf (t); i >= 0) { selectTrack (i); return; }
        showInRack (t, master);
    };
    addChildComponent (midiEditor);
    addChildComponent (audioEditor);
    addChildComponent (mixerView);
    browserDivider.onDrag = [this] (int dx) { browserWidth += dx; resized(); };
    rackDivider.onDrag    = [this] (int dx) { rackWidth -= dx; resized(); };
    bottomDivider.onDrag  = [this] (int dy) { bottomHeight -= dy; resized(); };
    addAndMakeVisible (browserDivider);
    addAndMakeVisible (rackDivider);
    addAndMakeVisible (bottomDivider);
    statusLabel.setColour (juce::Label::textColourId, colours::dimText);
    statusLabel.setFont (juce::Font (juce::FontOptions (11.5f)));
    deviceLabel.setColour (juce::Label::textColourId, colours::dimText);
    deviceLabel.setFont (juce::Font (juce::FontOptions (11.5f)));
    deviceLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (statusLabel);
    addAndMakeVisible (deviceLabel);
    loadSettings();
    newFromDefault();
    setArrangeTool (EditTool::select);
    showBottom (false);
    setSize (1500, 920);
    startTimerHz (30);
}
MainComponent::~MainComponent()
{
    stopTimer();
    saveSettings();
    hScroll.removeListener (this);
    rack.setTarget (nullptr, nullptr, false, 0);
    mixerView.setEdit (nullptr);
    tracksArea.rows.clear();
    tracksArea.autoHeaders.clear();
    tracksArea.lanes.clear();
    tracksArea.arrange.lanes.clear();
    tracksArea.arrange.edit = nullptr;
    midiEditor.setClip (nullptr, {}, false);
    audioEditor.setTrack (nullptr, nullptr, nullptr);
    if (edit != nullptr)
        edit->getTransport().stop (false, true);
    edit = nullptr;
}
//==============================================================================
// Settings
//==============================================================================
void MainComponent::loadSettings()
{
    if (auto* p = appProps.getUserSettings())
    {
        fx::midiFxOverrides()     = juce::StringArray::fromLines (p->getValue ("midiFxOverrides"));
        fx::instrumentOverrides() = juce::StringArray::fromLines (p->getValue ("instrumentOverrides"));
        fx::midiFxOverrides().removeEmptyStrings();
        fx::instrumentOverrides().removeEmptyStrings();
        const juce::File samples (p->getValue ("sampleFolder"));
        if (samples.isDirectory()) browser.setSampleFolder (samples);
        setUiScale ((float) p->getDoubleValue ("uiScale", 1.0));
    }
}
void MainComponent::saveSettings()
{
    if (auto* p = appProps.getUserSettings())
    {
        p->setValue ("midiFxOverrides", fx::midiFxOverrides().joinIntoString ("\n"));
        p->setValue ("instrumentOverrides", fx::instrumentOverrides().joinIntoString ("\n"));
        p->setValue ("sampleFolder", browser.getSampleFolder().getFullPathName());
        p->saveIfNeeded();
    }
}
void MainComponent::setUiScale (float s)
{
    s = juce::jlimit (0.75f, 2.0f, s);
    juce::Desktop::getInstance().setGlobalScaleFactor (s);
    if (auto* p = appProps.getUserSettings()) { p->setValue ("uiScale", s); p->saveIfNeeded(); }
}
//==============================================================================
// Project
//==============================================================================
void MainComponent::newFromDefault()
{
    juce::File tmpl;
    if (auto* p = appProps.getUserSettings())
        tmpl = juce::File (p->getValue ("defaultTemplate"));
    newProject (tmpl);
}
void MainComponent::newProject (const juce::File& templateFile)
{
    auto file = projectsFolder().getNonexistentChildFile ("Untitled", ".tracktionedit");
    std::unique_ptr<te::Edit> newEdit;
    if (templateFile.existsAsFile())
        newEdit = te::loadEditFromFile (engine, templateFile);
    if (newEdit == nullptr)
    {
        newEdit = te::createEmptyEdit (engine, file);
        if (auto tempo = newEdit->tempoSequence.getTempo (0))
            tempo->setBpm (120.0);
        newEdit->getTransport().looping = true;
    }
    newEdit->editFileRetriever = [file] { return file; };
    newEdit->playInStopEnabled = true;
    currentFile = file;
    hasBeenSaved = false;
    setEdit (std::move (newEdit));
    setStatus (templateFile.existsAsFile() ? "New project from template \"" + templateFile.getFileNameWithoutExtension() + "\"."
                                           : "New empty project. Drag an instrument or a sample from the browser to start.");
}
void MainComponent::setEdit (std::unique_ptr<te::Edit> newEdit)
{
    rack.setTarget (nullptr, nullptr, false, 0);
    mixerView.setEdit (nullptr);
    tracksArea.rows.clear();
    tracksArea.autoHeaders.clear();
    tracksArea.lanes.clear();
    tracksArea.arrange.lanes.clear();
    tracksArea.arrange.edit = nullptr;
    tracksArea.arrange.selectedClip = {};
    tracksArea.arrange.viewStart = 0.0;
    midiEditor.setClip (nullptr, {}, false);
    audioEditor.setTrack (nullptr, nullptr, nullptr);
    knownPointCounts.clear();
    lastMidiTarget = {};
    if (edit != nullptr)
        edit->getTransport().stop (false, true);
    edit = std::move (newEdit);
    selectedTrack = 0;
    armed = false;
    if (edit == nullptr)
        return;
    fx::ensureMasterMeter (*edit);
    for (auto* t : getMusicTracks (*edit))
        if (isMidiTrack (*t))
            midiout::apply (*t);
    edit->playInStopEnabled = true;
    edit->getTransport().ensureContextAllocated();
    if (auto tempo = edit->tempoSequence.getTempo (0))
        tempoSlider.setValue (tempo->getBpm(), juce::dontSendNotification);
    {
        auto lr = edit->getTransport().getLoopRange();
        loopStartBeat = beatOf (*edit, lr.getStart());
        loopEndBeat   = beatOf (*edit, lr.getEnd());
        if (loopEndBeat <= loopStartBeat + 0.5) { loopStartBeat = 0.0; loopEndBeat = 16.0; }
    }
    loopButton.setToggleState (edit->getTransport().looping.get(), juce::dontSendNotification);
    clickButton.setToggleState (edit->clickTrackEnabled.get(), juce::dontSendNotification);
    countInButton.setToggleState (tools::getCountIn (*edit), juce::dontSendNotification);
    tools::setCountIn (*edit, tools::getCountIn (*edit));
    readButton.setToggleState (edit->getAutomationRecordManager().isReadingAutomation(), juce::dontSendNotification);
    writeButton.setToggleState (edit->getAutomationRecordManager().isWritingAutomation(), juce::dontSendNotification);
    projectLabel.setText (currentFile.getFileNameWithoutExtension(), juce::dontSendNotification);
    tracksArea.arrange.edit = edit.get();
    updateLoopRange();
    showRecordedAutomation (true);
    rebuildTracks();
    routeInputs();
    mixerView.setEdit (edit.get());
    showInRack (getTrack (0), getTrack (0) == nullptr);
    fitArrange();
}
void MainComponent::saveProject (bool saveAs)
{
    if (edit == nullptr) return;
    auto doSave = [this] (juce::File f)
    {
        f = f.withFileExtension ("tracktionedit");
        edit->editFileRetriever = [f] { return f; };
        if (te::EditFileOperations (*edit).save (true, true, false))
        {
            currentFile = f;
            hasBeenSaved = true;
            projectLabel.setText (f.getFileNameWithoutExtension(), juce::dontSendNotification);
            setStatus ("Saved " + f.getFullPathName());
        }
        else
        {
            setStatus ("Could not save " + f.getFullPathName());
        }
    };
    if (! saveAs && hasBeenSaved)
    {
        doSave (currentFile);
        return;
    }
    chooser = std::make_unique<juce::FileChooser> ("Save project", currentFile, "*.tracktionedit");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode
                            | juce::FileBrowserComponent::canSelectFiles
                            | juce::FileBrowserComponent::warnAboutOverwriting,
                          [doSave] (const juce::FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f != juce::File()) doSave (f);
    });
}
void MainComponent::openProject()
{
    chooser = std::make_unique<juce::FileChooser> ("Open project", projectsFolder(), "*.tracktionedit");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
    {
        auto f = fc.getResult();
        if (! f.existsAsFile()) return;
        setEdit (nullptr);
        auto loaded = te::loadEditFromFile (engine, f);
        if (loaded == nullptr)
        {
            setStatus ("Could not open " + f.getFileName());
            newProject ({});
            return;
        }
        currentFile = f;
        hasBeenSaved = true;
        setEdit (std::move (loaded));
        setStatus ("Opened " + f.getFileName());
    });
}
void MainComponent::saveAsTemplate()
{
    if (edit == nullptr) return;
    auto* aw = new juce::AlertWindow ("Save as template",
                                      "Saves the current tracks, instruments, effects, sends, buses and routing as a starting point "
                                      "for new projects. Tip: delete the clips first if you only want the setup.",
                                      juce::MessageBoxIconType::NoIcon);
    aw->addTextEditor ("name", "My template", "Template name:");
    aw->addComboBox ("default", { "Use for every new project", "Just save it" }, "Default:");
    aw->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<MainComponent> safe (this);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe, aw] (int r)
    {
        if (safe == nullptr || r != 1 || safe->edit == nullptr) return;
        const auto name = aw->getTextEditorContents ("name").trim();
        if (name.isEmpty()) return;
        if (tools::saveTemplate (*safe->edit, name))
        {
            if (aw->getComboBoxComponent ("default")->getSelectedItemIndex() == 0)
                if (auto* p = safe->appProps.getUserSettings())
                {
                    p->setValue ("defaultTemplate", templatesFolder().getChildFile (juce::File::createLegalFileName (name))
                                                                    .withFileExtension ("tracktionedit").getFullPathName());
                    p->saveIfNeeded();
                }
            safe->browser.refresh();
            safe->setStatus ("Template \"" + name + "\" saved.");
        }
        else
        {
            safe->setStatus ("Could not save the template.");
        }
    }), true);
}
bool MainComponent::confirmQuit()
{
    return true;
}
//==============================================================================
// Tracks + lanes
//==============================================================================
te::AudioTrack* MainComponent::getTrack (int index) const
{
    if (edit == nullptr) return nullptr;
    auto tracks = getMusicTracks (*edit);
    return juce::isPositiveAndBelow (index, tracks.size()) ? tracks[index] : nullptr;
}
te::AudioTrack* MainComponent::findTrack (te::EditItemID id) const
{
    if (edit == nullptr || ! id.isValid()) return nullptr;
    for (auto* t : te::getAudioTracks (*edit))
        if (t->itemID == id)
            return t;
    return nullptr;
}
int MainComponent::indexOf (te::AudioTrack* t) const
{
    if (edit == nullptr || t == nullptr) return -1;
    return getMusicTracks (*edit).indexOf (t);
}
juce::String MainComponent::makeLaneSignature()
{
    juce::String s;
    if (edit != nullptr)
        for (auto* t : getMusicTracks (*edit))
            s << t->itemID.toString() << ":" << t->state.getProperty (autoLanesProp).toString()
              << ":" << t->pluginList.getPlugins().size() << ":" << t->state.getProperty (kindProp).toString()
              << ":" << t->state.getProperty (colourProp).toString() << ";";
    return s;
}
void MainComponent::rebuildTracks()
{
    tracksArea.rows.clear();
    tracksArea.autoHeaders.clear();
    tracksArea.lanes.clear();
    tracksArea.arrange.lanes.clear();
    if (edit == nullptr) return;
    auto tracks = getMusicTracks (*edit);
    selectedTrack = juce::jlimit (0, juce::jmax (0, tracks.size() - 1), selectedTrack);
    int y = rulerHeight;
    for (int i = 0; i < tracks.size(); ++i)
    {
        auto* t = tracks[i];
        const auto colour = trackColourFor (*t, i);
        Lane lane;
        lane.track = t; lane.trackIndex = i; lane.y = y; lane.h = rowHeight;
        tracksArea.lanes.push_back (lane);
        y += rowHeight;
        auto* row = tracksArea.rows.add (new TrackHeader (*t, i, colour));
        row->onSelect        = [this] (TrackHeader& r) { midiEditor.wantsKeys = false; audioEditor.wantsKeys = false; selectTrack (r.index); };
        row->onAutomation    = [this] (TrackHeader& r) { selectTrack (r.index); showAutomationMenu (r); };
        row->onMenu          = [this] (TrackHeader& r) { selectTrack (r.index); showTrackMenu (r); };
        row->onArm           = [this] (TrackHeader& r, bool on) { armed = on; selectTrack (r.index); };
        row->onSourceClicked = [this] (TrackHeader& r)
        {
            selectTrack (r.index);
            if (r.isAudio)     chooseInput (r.track, &r);
            else if (r.isMidi) chooseMidiOut (r.track, &r);
            else               fx::showInstrumentMenu (*edit, r.track.pluginList, &r, [] {});
        };
        row->setSelected (i == selectedTrack);
        row->setArmed (armed && i == selectedTrack);
        tracksArea.addAndMakeVisible (row);
        for (auto& key : getAutoLanes (*t))
        {
            auto* p = findParam (*t, key);
            if (p == nullptr) continue;
            Lane al;
            al.track = t; al.trackIndex = i; al.param = p; al.key = key; al.y = y; al.h = autoLaneHeight;
            tracksArea.lanes.push_back (al);
            y += autoLaneHeight;
            juce::String title = p->getParameterName();
            if (auto* plugin = findPluginByID (*t, key.upToFirstOccurrenceOf ("|", false, false)))
                title = pluginTitle (*plugin) + ":  " + title;
            auto* h = tracksArea.autoHeaders.add (new AutoLaneHeader (*t, p, key, title, colour));
            h->onRemove = [] (AutoLaneHeader& hd)
            {
                auto keys = getAutoLanes (hd.track);
                keys.removeString (hd.key);
                setAutoLanes (hd.track, keys);
            };
            h->onClear = [this] (AutoLaneHeader& hd)
            {
                if (edit == nullptr || hd.param == nullptr) return;
                edit->getUndoManager().beginNewTransaction();
                ldaw::curve::clear (hd.param->getCurve(), &edit->getUndoManager());
            };
            tracksArea.addAndMakeVisible (h);
        }
    }
    tracksArea.arrange.lanes = tracksArea.lanes;
    tracksArea.arrange.selectedTrack = selectedTrack;
    laneSignature = makeLaneSignature();
    resized();
    tracksArea.resized();
}
void MainComponent::showInRack (te::AudioTrack* t, bool master)
{
    rack.setTarget (edit.get(), t, master, indexOf (t));
    mixerView.setSelectedChannel (t != nullptr ? t->itemID : te::EditItemID(), master);
}
void MainComponent::selectTrack (int index)
{
    auto* t = getTrack (index);
    if (t == nullptr) return;
    selectedTrack = index;
    for (auto* r : tracksArea.rows)
    {
        r->setSelected (r->index == selectedTrack);
        r->setArmed (armed && r->index == selectedTrack);
    }
    tracksArea.arrange.selectedTrack = selectedTrack;
    tracksArea.arrange.repaint();
    showInRack (t, false);
    routeInputs();
}
void MainComponent::routeInputs()
{
    if (edit == nullptr) return;
    auto* sel = getTrack (selectedTrack);
    auto& dm = engine.getDeviceManager();
    for (int i = 0; i < dm.getNumMidiInDevices(); ++i)
        if (auto mip = dm.getMidiInDevice (i))
        {
            mip->setMonitorMode (te::InputDevice::MonitorMode::on);
            mip->setEnabled (true);
        }
    for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
        if (auto w = dm.getWaveInDevice (i))
            w->setEnabled (true);
    if (sel != nullptr && ! isAudioTrack (*sel))
        lastMidiTarget = sel->itemID;
    auto* midiTarget = findTrack (lastMidiTarget);
    const bool armAudio = sel != nullptr && isAudioTrack (*sel) && armed;
    juce::String wantedInput;
    if (sel != nullptr && isAudioTrack (*sel))
    {
        wantedInput = sel->state.getProperty (inputProp).toString();
        if (wantedInput.isEmpty())
        {
            auto names = audio::getWaveInputNames (engine);
            if (! names.isEmpty()) wantedInput = names[0];
        }
    }
    edit->getTransport().ensureContextAllocated();
    bool waveAssigned = false;
    for (auto* inst : edit->getAllInputDevices())
    {
        const auto type = inst->getInputDevice().getDeviceType();
        if (type == te::InputDevice::physicalMidiDevice)
        {
            if (midiTarget == nullptr) continue;
            (void) inst->setTarget (midiTarget->itemID, true, nullptr, 0);
            inst->setRecordingEnabled (midiTarget->itemID, armed && sel == midiTarget);
        }
        else if (type == te::InputDevice::waveDevice)
        {
            for (auto id : inst->getTargets())
                (void) inst->removeTarget (id, nullptr);
            if (armAudio && ! waveAssigned
                && (wantedInput.isEmpty() || inst->getInputDevice().getName() == wantedInput))
            {
                (void) inst->setTarget (sel->itemID, true, nullptr, 0);
                inst->setRecordingEnabled (sel->itemID, true);
                waveAssigned = true;
            }
        }
    }
    edit->restartPlayback();
    if (armAudio)
        setStatus (waveAssigned ? "Audio track armed (input: " + wantedInput + "). Press Record. Use headphones to avoid feedback."
                                : "No audio input found - pick an ASIO driver with inputs under File > Audio settings.");
}
te::AudioTrack* MainComponent::addTrack (int kind, const juce::String& name)
{
    if (edit == nullptr) return nullptr;
    auto music = getMusicTracks (*edit);
    te::Track* preceding = music.isEmpty() ? nullptr : static_cast<te::Track*> (music.getLast());
    edit->getUndoManager().beginNewTransaction();
    auto t = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, preceding), nullptr);
    if (t == nullptr) return nullptr;
    if (kind == audioKind)
    {
        t->state.setProperty (kindProp, "audio", nullptr);
        t->setName (name.isNotEmpty() ? name : "Audio " + juce::String (music.size() + 1));
    }
    else if (kind == midiKind)
    {
        t->state.setProperty (kindProp, "midi", nullptr);
        t->state.setProperty (midiChanProp, 1, nullptr);
        t->setName (name.isNotEmpty() ? name : "MIDI " + juce::String (music.size() + 1));
    }
    else
    {
        t->setName (name.isNotEmpty() ? name : "Instrument " + juce::String (music.size() + 1));
    }
    selectedTrack = music.size();
    rebuildTracks();
    selectTrack (selectedTrack);
    return t.get();
}
void MainComponent::deleteTrack (te::AudioTrack& t)
{
    if (edit == nullptr) return;
    edit->getUndoManager().beginNewTransaction();
    tracksArea.arrange.selectedClip = {};
    midiEditor.setClip (nullptr, {}, false);
    audioEditor.setTrack (nullptr, nullptr, nullptr);
    rack.setTarget (nullptr, nullptr, false, 0);
    edit->deleteTrack (&t);
    selectedTrack = juce::jmax (0, selectedTrack - 1);
    rebuildTracks();
    if (getTrack (selectedTrack) != nullptr) selectTrack (selectedTrack);
}
void MainComponent::showTrackMenu (TrackHeader& row)
{
    auto& t = row.track;
    juce::PopupMenu colourMenu;
    const juce::uint32 palette[] = { 0xffe8752a, 0xff3f8fd2, 0xff58b85c, 0xffd84a6b, 0xffb36ad6, 0xffe0c341, 0xff36b3a8, 0xff8d9bb0,
                                     0xffef5350, 0xff26c6da, 0xff9ccc65, 0xffffca28 };
    const char* names[] = { "Orange", "Blue", "Green", "Pink", "Purple", "Yellow", "Teal", "Grey", "Red", "Cyan", "Lime", "Amber" };
    for (int i = 0; i < 12; ++i)
        colourMenu.addColouredItem (100 + i, names[i], juce::Colour (palette[i]));
    colourMenu.addItem (99, "Automatic");
    const bool isInstrument = ! row.isAudio && ! row.isMidi;
    juce::PopupMenu m;
    m.addSectionHeader (t.getName());
    m.addItem (1, "Rename...");
    m.addSubMenu ("Colour", colourMenu);
    if (! row.isMidi) m.addItem (2, "Output (Master / bus)...");
    if (row.isAudio)  m.addItem (3, "Audio input...");
    if (row.isMidi)   m.addItem (4, "MIDI output and channel...");
    if (isInstrument) m.addItem (5, "Instrument...");
    if (isInstrument) m.addItem (9, "Sidechain input (e.g. voice for a vocoder)...");
    if (! row.isAudio) m.addItem (6, "Add MIDI FX...");
    m.addItem (7, "Automation lanes...");
    if (! row.isMidi)
    {
        m.addSeparator();
        m.addItem (10, "Bounce to audio track...");
    }
    m.addSeparator();
    m.addItem (8, "Delete track");
    const auto id = t.itemID;
    juce::Component::SafePointer<TrackHeader> rowSafe (&row);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&row),
                     [this, id, rowSafe, palette] (int r)
    {
        auto* tr = findTrack (id);
        if (tr == nullptr || r == 0) return;
        if (r == 1)
        {
            auto* aw = new juce::AlertWindow ("Rename track", {}, juce::MessageBoxIconType::NoIcon);
            aw->addTextEditor ("name", tr->getName(), "Name:");
            aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, id, aw] (int res)
            {
                if (res == 1) if (auto* t2 = findTrack (id)) t2->setName (aw->getTextEditorContents ("name").trim());
            }), true);
        }
        else if (r == 2) routing::showOutputMenu (*edit, *tr, nullptr, {});
        else if (r == 3) chooseInput (*tr, nullptr);
        else if (r == 4) chooseMidiOut (*tr, nullptr);
        else if (r == 5) fx::showInstrumentMenu (*edit, tr->pluginList, nullptr, [] {});
        else if (r == 6) fx::showAddMidiFxMenu (*edit, tr->pluginList, nullptr, [] {});
        else if (r == 7) { if (rowSafe != nullptr) showAutomationMenu (*rowSafe); }
        else if (r == 8) deleteTrack (*tr);
        else if (r == 9) chooseSidechain (*tr);
        else if (r == 10) bounceTrack (*tr);
        else if (r == 99) tr->state.removeProperty (colourProp, nullptr);
        else if (r >= 100 && r < 112) tr->state.setProperty (colourProp, juce::Colour (palette[r - 100]).toString(), nullptr);
    });
}
void MainComponent::chooseMidiOut (te::AudioTrack& t, juce::Component* target)
{
    if (edit == nullptr) return;
    midiout::showMenu (*edit, t, target, [safe = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safe == nullptr) return;
        for (auto* rw : safe->tracksArea.rows) rw->refresh();
        safe->setStatus ("MIDI track: notes (after its MIDI FX) go to the hardware. Record the hardware's audio on an audio track.");
    });
}
void MainComponent::chooseInput (te::AudioTrack& t, juce::Component* target)
{
    auto names = audio::getWaveInputNames (engine);
    const auto current = t.state.getProperty (inputProp).toString();
    juce::PopupMenu m;
    m.addSectionHeader ("Record from");
    for (int i = 0; i < names.size(); ++i)
        m.addItem (i + 1, names[i], true, names[i] == current || (current.isEmpty() && i == 0));
    if (names.isEmpty())
        m.addItem (-1, "No inputs - enable inputs under File > Audio settings", false);
    m.addSeparator();
    m.addItem (1000, "Audio settings...");
    const auto trackID = t.itemID;
    auto opts = target != nullptr ? juce::PopupMenu::Options().withTargetComponent (target) : juce::PopupMenu::Options();
    m.showMenuAsync (opts, [this, names, trackID, safe = juce::Component::SafePointer<MainComponent> (this)] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (r == 1000) { showAudioSettings(); return; }
        if (auto* tr = findTrack (trackID))
            if (r >= 1 && r <= names.size())
            {
                tr->state.setProperty (inputProp, names[r - 1], nullptr);
                routeInputs();
            }
        for (auto* rw : tracksArea.rows)
            rw->refresh();
    });
}
//==============================================================================
// Sidechain (e.g. the voice for a vocoder) + bounce to audio
//==============================================================================
te::AudioTrack* MainComponent::getSilentBus()
{
    if (edit == nullptr) return nullptr;
    for (auto* t : te::getAudioTracks (*edit))
        if ((bool) t->state.getProperty (silentBusProp, false))
            return t;
    auto* bus = routing::createBus (*edit, "Sidechain only (silent)");
    if (bus == nullptr) return nullptr;
    bus->state.setProperty (silentBusProp, true, nullptr);
    if (auto vp = bus->getVolumePlugin())
        vp->setVolumeDb (-100.0f);
    return bus;
}
void MainComponent::chooseSidechain (te::AudioTrack& t)
{
    if (edit == nullptr) return;
    auto* inst = fx::getInstrument (t.pluginList);
    if (inst == nullptr) { setStatus ("Load an instrument on this track first (e.g. VX-1010 Vocoder)."); return; }
    const auto current = inst->getSidechainSourceID();
    auto tracks = getMusicTracks (*edit);
    juce::PopupMenu m;
    m.addSectionHeader ("Sidechain into " + inst->getName());
    m.addItem (1, "None", true, ! current.isValid());
    m.addSeparator();
    m.addSectionHeader ("Mute the dry sound (only the plug-in hears it)");
    for (int i = 0; i < tracks.size(); ++i)
        if (tracks[i] != &t && ! isMidiTrack (*tracks[i]))
            m.addItem (100 + i, tracks[i]->getName(), true, tracks[i]->itemID == current);
    m.addSeparator();
    m.addSectionHeader ("Also hear the dry sound");
    for (int i = 0; i < tracks.size(); ++i)
        if (tracks[i] != &t && ! isMidiTrack (*tracks[i]))
            m.addItem (300 + i, tracks[i]->getName());
    const auto id = t.itemID;
    m.showMenuAsync (juce::PopupMenu::Options(), [this, id] (int r)
    {
        auto* tr = findTrack (id);
        if (tr == nullptr || r == 0 || edit == nullptr) return;
        auto* p = fx::getInstrument (tr->pluginList);
        if (p == nullptr) return;
        edit->getUndoManager().beginNewTransaction();
        if (r == 1)
        {
            p->setSidechainSourceID ({});
            setStatus ("Sidechain off for " + p->getName() + ".");
        }
        else
        {
            const bool silent = r < 300;
            auto all = getMusicTracks (*edit);
            auto* src = all[r - (silent ? 100 : 300)];
            if (src == nullptr) return;
            p->setSidechainSourceID (src->itemID);
            p->guessSidechainRouting();
            if (silent)
            {
                if (auto* bus = getSilentBus())
                    routing::setOutput (*src, bus);
            }
            else if (auto* b = routing::outputBus (*src); b != nullptr && (bool) b->state.getProperty (silentBusProp, false))
            {
                routing::setOutput (*src, nullptr);
            }
            setStatus ("\"" + src->getName() + "\" feeds the sidechain of " + p->getName()
                       + (silent ? " (dry sound muted)." : " (dry sound audible).")
                       + " In VX-1010 set Voice Input = Sidechain In. Arm \"" + src->getName() + "\" to use the mic live.");
        }
        for (auto* rw : tracksArea.rows) rw->refresh();
        edit->restartPlayback();
        mixerView.rebuild();
    });
}
void MainComponent::bounceTrack (te::AudioTrack& t)
{
    if (edit == nullptr) return;
    if (t.getClips().isEmpty())
    {
        setStatus ("Nothing to bounce on \"" + t.getName() + "\" - record or draw a clip first.");
        return;
    }
    auto* aw = new juce::AlertWindow ("Bounce to audio track",
                                      "Renders \"" + t.getName() + "\" (instrument, effects, sends and its sidechain input) "
                                      "to a WAV file and puts it on a new audio track.",
                                      juce::MessageBoxIconType::NoIcon);
    aw->addComboBox ("range", { "Whole song", "Loop range only" }, "What:");
    aw->addComboBox ("tail",  { "Add 2 s tail (reverb / delay ring-out)", "No tail" }, "Ending:");
    aw->addComboBox ("after", { "Mute the original track", "Keep the original playing" }, "Afterwards:");
    aw->addButton ("Bounce", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    const auto id = t.itemID;
    juce::Component::SafePointer<MainComponent> safe (this);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe, aw, id] (int r)
    {
        if (safe == nullptr || r != 1) return;
        const bool loopOnly = aw->getComboBoxComponent ("range")->getSelectedItemIndex() == 1;
        const bool tail     = aw->getComboBoxComponent ("tail")->getSelectedItemIndex() == 0;
        const bool muteOrig = aw->getComboBoxComponent ("after")->getSelectedItemIndex() == 0;
        safe->setStatus ("Bouncing ...");
        // let the dialog close and the status repaint before the (blocking) render
        juce::Timer::callAfterDelay (50, [safe, id, loopOnly, tail, muteOrig]
        {
            if (safe != nullptr) safe->doBounce (id, loopOnly, tail, muteOrig);
        });
    }), true);
}
void MainComponent::doBounce (te::EditItemID trackID, bool loopOnly, bool addTail, bool muteOriginal)
{
    if (edit == nullptr) return;
    auto* t = findTrack (trackID);
    if (t == nullptr) return;
    auto& e = *edit;
    // ---- range
    double endBeat = 0.0;
    for (auto* at : te::getAudioTracks (e))
        for (auto* c : at->getClips())
            endBeat = juce::jmax (endBeat, beatOf (e, c->getPosition().getEnd()));
    te::TimeRange range = loopOnly ? e.getTransport().getLoopRange()
                                   : te::TimeRange (te::TimePosition(), timeOf (e, juce::jmax (4.0, endBeat)));
    if (addTail)
        range = te::TimeRange (range.getStart(), range.getEnd() + te::TimeDuration::fromSeconds (2.0));
    // ---- which tracks take part: the track, its bus, the send returns,
    //      the sidechain source (and that source's bus, normally the silent one)
    juce::Array<te::Track*> which;
    which.add (t);
    if (auto* bus = routing::outputBus (*t)) which.addIfNotAlreadyThere (bus);
    for (auto* ret : getReturnTracks (e)) which.addIfNotAlreadyThere (ret);
    juce::String sidechainName;
    for (auto p : t->pluginList.getPlugins())
        if (auto scID = p->getSidechainSourceID(); scID.isValid())
            if (auto* src = findTrack (scID))
            {
                which.addIfNotAlreadyThere (src);
                if (auto* srcBus = routing::outputBus (*src)) which.addIfNotAlreadyThere (srcBus);
                sidechainName = src->getName();
            }
    auto all = te::getAllTracks (e);
    juce::BigInteger mask;
    for (auto* w : which)
        if (const int i = all.indexOf (w); i >= 0)
            mask.setBit (i);
    // ---- file next to the project
    auto folder = currentFile.getSiblingFile (currentFile.getFileNameWithoutExtension() + " Bounces");
    folder.createDirectory();
    auto file = folder.getNonexistentChildFile (juce::File::createLegalFileName (t->getName() + " bounce"), ".wav");
    // ---- render
    e.getTransport().stop (false, true);
    const bool ok = te::Renderer::renderToFile ("Bounce", file, e, range, mask, true, false, {}, false)
                    && file.existsAsFile();
    e.getTransport().ensureContextAllocated();
    if (! ok)
    {
        setStatus ("Bounce failed - check that " + folder.getFullPathName() + " is writable.");
        routeInputs();
        return;
    }
    // ---- new audio track right below, clip at the same position
    const auto originalName = t->getName();
    const auto originalOutput = routing::outputBus (*t);
    e.getUndoManager().beginNewTransaction();
    auto newTrack = e.insertNewAudioTrack (te::TrackInsertPoint (nullptr, t), nullptr);
    if (newTrack == nullptr) { setStatus ("Could not create the audio track."); return; }
    newTrack->state.setProperty (kindProp, "audio", nullptr);
    newTrack->setName (originalName + " (audio)");
    if (originalOutput != nullptr)
        routing::setOutput (*newTrack, originalOutput);
    audio::importFile (*newTrack, file, range.getStart(), projectBpm (e), false);
    if (muteOriginal)
        if (auto* orig = findTrack (trackID))
            orig->setMute (true);
    rebuildTracks();
    if (const int idx = indexOf (newTrack.get()); idx >= 0) selectTrack (idx);
    else routeInputs();
    mixerView.rebuild();
    setStatus ("Bounced \"" + originalName + "\"" + (sidechainName.isNotEmpty() ? " (with sidechain from \"" + sidechainName + "\")" : juce::String())
               + " to " + file.getFileName() + (muteOriginal ? ". Original muted." : "."));
}
//==============================================================================
// Browser items
//==============================================================================
void MainComponent::applyToChain (const juce::String& d, te::AudioTrack* t, bool master)
{
    if (edit == nullptr || (! master && t == nullptr)) return;
    auto& list = master ? edit->getMasterPluginList() : t->pluginList;
    const auto kind = BrowserPanel::kindOf (d);
    const auto payload = BrowserPanel::payloadOf (d);
    if (kind == "fxb")
    {
        fx::addInsert (*edit, list, payload.getIntValue());
    }
    else if (kind == "inst" || kind == "mfx" || kind == "fx")
    {
        auto desc = engine.getPluginManager().knownPluginList.getTypeForIdentifierString (payload);
        if (desc == nullptr) { setStatus ("Plug-in not found - scan for plug-ins again."); return; }
        te::Plugin::Ptr p;
        if (kind == "inst")
        {
            if (master || t == nullptr || isAudioTrack (*t) || isMidiTrack (*t) || isReturnTrack (*t) || isLdawBus (*t))
            { setStatus ("Instruments go on instrument tracks."); return; }
            p = fx::setInstrument (*edit, list, *desc);
        }
        else if (kind == "mfx")
        {
            if (master || t == nullptr || isAudioTrack (*t) || isReturnTrack (*t) || isLdawBus (*t))
            { setStatus ("MIDI effects go on instrument or MIDI tracks."); return; }
            p = fx::addMidiFx (*edit, list, *desc);
        }
        else
        {
            p = fx::addInsert (*edit, list, *desc);
        }
        if (p != nullptr) fx::openWindow (*p);
    }
    else if (kind == "sample" && t != nullptr && ! master)
    {
        importFiles ({ juce::File (payload) }, indexOf (t), std::floor (beatOf (*edit, edit->getTransport().getPosition())));
    }
    rack.tick();
}
void MainComponent::applyBrowserItem (const juce::String& d, int trackIndex, double beat)
{
    if (edit == nullptr) return;
    const auto kind = BrowserPanel::kindOf (d);
    const auto payload = BrowserPanel::payloadOf (d);
    if (kind == "tmpl")
    {
        const juce::File f (payload);
        auto* aw = new juce::AlertWindow ("New project",
                                          "Start a new project from \"" + (f.existsAsFile() ? f.getFileNameWithoutExtension() : juce::String ("Empty project"))
                                          + "\"? Unsaved changes in the current project are lost.",
                                          juce::MessageBoxIconType::QuestionIcon);
        aw->addButton ("New project", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<MainComponent> (this), f] (int r)
        {
            if (safe != nullptr && r == 1) safe->newProject (f);
        }), true);
        return;
    }
    if (kind == "sample")
    {
        importFiles ({ juce::File (payload) }, trackIndex, beat);
        return;
    }
    auto* t = getTrack (trackIndex);
    if (kind == "inst" || kind == "mfx")
    {
        const bool fits = t != nullptr && ! isAudioTrack (*t) && (kind == "mfx" || ! isMidiTrack (*t));
        if (! fits)
        {
            juce::String name;
            if (kind == "inst")
                if (auto desc = engine.getPluginManager().knownPluginList.getTypeForIdentifierString (payload))
                    name = desc->name;
            t = addTrack (instrumentKind, name);
        }
        if (t != nullptr) { applyToChain (d, t, false); selectTrack (indexOf (t)); }
        return;
    }
    if (kind == "fx" || kind == "fxb")
    {
        if (t == nullptr) t = getTrack (selectedTrack);
        if (t != nullptr) { applyToChain (d, t, false); selectTrack (indexOf (t)); }
        else              applyToChain (d, nullptr, true);
    }
}
//==============================================================================
// Automation
//==============================================================================
void MainComponent::showAutomationMenu (TrackHeader& row)
{
    auto& t = row.track;
    auto shown = getAutoLanes (t);
    juce::PopupMenu m;
    juce::StringArray keys;
    for (auto p : t.pluginList.getPlugins())
    {
        if (! isAutomatablePlugin (*p)) continue;
        juce::PopupMenu sub;
        for (int i = 0; i < p->getNumAutomatableParameters(); ++i)
            if (auto a = p->getAutomatableParameter (i))
            {
                const auto key = paramKey (*p, *a);
                keys.add (key);
                const bool hasData = a->getCurve().getNumPoints() > 0;
                sub.addItem (keys.size(), a->getParameterName() + (hasData ? "   *" : ""), true, shown.contains (key));
            }
        m.addSubMenu (pluginTitle (*p), sub);
    }
    m.addSeparator();
    m.addItem (-2, "Show all lanes with recorded automation");
    m.addItem (-3, "Hide all automation lanes");
    const auto trackID = t.itemID;
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&row),
                     [this, keys, trackID, safe = juce::Component::SafePointer<MainComponent> (this)] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto* track = findTrack (trackID);
        if (track == nullptr) return;
        auto lanes = getAutoLanes (*track);
        if (r == -2)
        {
            for (auto p : track->pluginList.getPlugins())
                for (int i = 0; i < p->getNumAutomatableParameters(); ++i)
                    if (auto a = p->getAutomatableParameter (i))
                        if (a->getCurve().getNumPoints() > 0)
                            lanes.addIfNotAlreadyThere (paramKey (*p, *a));
        }
        else if (r == -3)
        {
            lanes.clear();
        }
        else if (r >= 1 && r <= keys.size())
        {
            const auto key = keys[r - 1];
            if (lanes.contains (key)) lanes.removeString (key);
            else                      lanes.add (key);
        }
        setAutoLanes (*track, lanes);
        rebuildTracks();
    });
}
void MainComponent::showRecordedAutomation (bool all)
{
    if (edit == nullptr) return;
    for (auto* t : getMusicTracks (*edit))
    {
        auto lanes = getAutoLanes (*t);
        bool changed = false;
        for (auto p : t->pluginList.getPlugins())
            for (int i = 0; i < p->getNumAutomatableParameters(); ++i)
                if (auto a = p->getAutomatableParameter (i))
                {
                    const auto key = paramKey (*p, *a);
                    const int count = a->getCurve().getNumPoints();
                    auto it = knownPointCounts.find (key);
                    const int before = it != knownPointCounts.end() ? it->second : 0;
                    if (count > 0 && (all || count > before) && ! lanes.contains (key))
                    {
                        lanes.add (key);
                        changed = true;
                    }
                    knownPointCounts[key] = count;
                }
        if (changed)
            setAutoLanes (*t, lanes);
    }
}
//==============================================================================
// Audio import / tempo
//==============================================================================
void MainComponent::importAudio (int trackIndex, double beat)
{
    chooser = std::make_unique<juce::FileChooser> ("Import audio", browser.getSampleFolder(), audio::fileWildcard());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                            | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this, trackIndex, beat] (const juce::FileChooser& fc)
    {
        auto files = fc.getResults();
        if (! files.isEmpty())
            importFiles (files, trackIndex, beat);
    });
}
void MainComponent::importFiles (juce::Array<juce::File> files, int trackIndex, double beat)
{
    if (edit == nullptr || files.isEmpty()) return;
    const double bpmNow = projectBpm (*edit);
    const double guess = audio::guessBpm (files.getFirst(), bpmNow);
    auto* target = getTrack (trackIndex);
    const auto targetID = (target != nullptr && isAudioTrack (*target)) ? target->itemID : te::EditItemID();
    auto* aw = new juce::AlertWindow ("Import audio",
                                      juce::String (files.size()) + " file(s). Time-stretch makes the audio follow the project tempo ("
                                      + juce::String (bpmNow, 1) + " BPM), also if you change the tempo later.",
                                      juce::MessageBoxIconType::QuestionIcon);
    aw->addComboBox ("mode", { "Follow project tempo (time-stretch)", "Keep original speed (no stretch)" }, "Timing:");
    aw->addTextEditor ("bpm", juce::String (guess, 1), "Original tempo of the file (BPM):");
    aw->addComboBox ("source", tempoSources, "Get the original tempo from:");
    aw->addButton ("Import", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<MainComponent> safe (this);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe, aw, files, targetID, beat] (int result)
    {
        if (safe == nullptr || result != 1 || safe->edit == nullptr) return;
        const bool follow = aw->getComboBoxComponent ("mode")->getSelectedItemIndex() == 0;
        const int bars = tempoSourceBars[juce::jlimit (0, 5, aw->getComboBoxComponent ("source")->getSelectedItemIndex())];
        const double typedBpm = juce::jlimit (20.0, 300.0, aw->getTextEditorContents ("bpm").getDoubleValue());
        auto* track = safe->findTrack (targetID);
        if (track == nullptr)
            track = safe->addTrack (audioKind, files.size() == 1 ? files.getFirst().getFileNameWithoutExtension() : juce::String());
        if (track == nullptr) return;
        auto& e = *safe->edit;
        e.getUndoManager().beginNewTransaction();
        double at = beat;
        int imported = 0;
        for (auto& f : files)
        {
            double srcBpm = typedBpm;
            if (bars > 0)
                if (auto len = audio::fileLengthSeconds (safe->engine, f); len > 0.0)
                    srcBpm = juce::jlimit (20.0, 300.0, bars * 4.0 * 60.0 / len);
            if (auto* clip = audio::importFile (*track, f, timeOf (e, at), srcBpm, follow))
            {
                at = std::ceil (beatOf (e, clip->getPosition().getEnd()) - 1e-6);
                ++imported;
            }
        }
        safe->setStatus ("Imported " + juce::String (imported) + " file(s) on " + track->getName()
                         + (follow ? " - following the project tempo." : "."));
        safe->tracksArea.arrange.repaint();
    }), true);
}
void MainComponent::showClipTempoDialog (te::EditItemID id)
{
    if (edit == nullptr) return;
    auto* clip = dynamic_cast<te::WaveAudioClip*> (te::findClipForID (*edit, id));
    if (clip == nullptr) return;
    double bpm = audio::getSourceBpm (*clip);
    if (bpm <= 0.0) bpm = audio::guessBpm (clip->getOriginalFile(), projectBpm (*edit));
    auto* aw = new juce::AlertWindow ("Tempo / time-stretch",
                                      clip->getName() + "\nWith time-stretch on, the clip follows the project tempo.",
                                      juce::MessageBoxIconType::QuestionIcon);
    aw->addComboBox ("mode", { "Follow project tempo (time-stretch)", "Keep original speed (no stretch)" }, "Timing:");
    aw->getComboBoxComponent ("mode")->setSelectedItemIndex (clip->getAutoTempo() ? 0 : 1);
    aw->addTextEditor ("bpm", juce::String (bpm, 1), "Original tempo of the audio (BPM):");
    aw->addComboBox ("source", tempoSources, "Get the original tempo from:");
    aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<MainComponent> safe (this);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe, aw, id] (int result)
    {
        if (safe == nullptr || result != 1 || safe->edit == nullptr) return;
        auto* c = dynamic_cast<te::WaveAudioClip*> (te::findClipForID (*safe->edit, id));
        if (c == nullptr) return;
        const bool follow = aw->getComboBoxComponent ("mode")->getSelectedItemIndex() == 0;
        const int bars = tempoSourceBars[juce::jlimit (0, 5, aw->getComboBoxComponent ("source")->getSelectedItemIndex())];
        double srcBpm = juce::jlimit (20.0, 300.0, aw->getTextEditorContents ("bpm").getDoubleValue());
        if (bars > 0)
            if (auto len = audio::fileLengthSeconds (safe->engine, c->getOriginalFile()); len > 0.0)
                srcBpm = juce::jlimit (20.0, 300.0, bars * 4.0 * 60.0 / len);
        safe->edit->getUndoManager().beginNewTransaction();
        audio::setTempoFollow (*c, srcBpm, follow);
        safe->tracksArea.arrange.repaint();
        safe->setStatus (c->getName() + (follow ? ": follows the tempo (source " + juce::String (srcBpm, 1) + " BPM)"
                                                : ": original speed"));
    }), true);
}
void MainComponent::makeRecordedAudioFollowTempo()
{
    if (edit == nullptr) return;
    const double bpm = projectBpm (*edit);
    int count = 0;
    for (auto* t : getMusicTracks (*edit))
        if (isAudioTrack (*t))
            for (auto* c : t->getClips())
                if (auto* w = dynamic_cast<te::WaveAudioClip*> (c))
                    if (! w->state.hasProperty (sourceBpmProp))
                    {
                        audio::setTempoFollow (*w, bpm, true);
                        ++count;
                    }
    if (count > 0)
        setStatus ("Recorded audio follows the tempo (" + juce::String (bpm, 1) + " BPM). Double-click a clip to edit it.");
}
//==============================================================================
// Transport + view
//==============================================================================
void MainComponent::updateLoopRange()
{
    if (edit == nullptr) return;
    edit->getTransport().setLoopRange (te::TimeRange (timeOf (*edit, loopStartBeat), timeOf (*edit, loopEndBeat)));
    tracksArea.arrange.repaint();
}
void MainComponent::setLoopBeats (double startBeat, double endBeat)
{
    if (edit == nullptr) return;
    loopStartBeat = juce::jmax (0.0, startBeat);
    loopEndBeat   = juce::jmax (loopStartBeat + 1.0, endBeat);
    edit->getTransport().looping = true;
    loopButton.setToggleState (true, juce::dontSendNotification);
    updateLoopRange();
    setStatus ("Loop: bar " + beatToBarText (loopStartBeat) + " to " + beatToBarText (loopEndBeat));
}
void MainComponent::togglePlay()
{
    if (edit == nullptr) return;
    auto& tc = edit->getTransport();
    if (tc.isPlaying()) stopOrReturnToZero();
    else                tc.play (false);
}
void MainComponent::stopOrReturnToZero()
{
    if (edit == nullptr) return;
    auto& tc = edit->getTransport();
    if (tc.isPlaying() || tc.isRecording())
    {
        const bool wasRecording = tc.isRecording();
        tc.stop (false, false);
        if (wasRecording)
            juce::Timer::callAfterDelay (1000, [safe = juce::Component::SafePointer<MainComponent> (this)]
            {
                if (safe != nullptr) { safe->makeRecordedAudioFollowTempo(); safe->tracksArea.arrange.repaint(); }
            });
    }
    else
    {
        tc.setPosition (te::TimePosition());
    }
    tracksArea.arrange.repaint();
}
void MainComponent::toggleRecord()
{
    if (edit == nullptr) return;
    auto& tc = edit->getTransport();
    if (tc.isRecording())
    {
        stopOrReturnToZero();
        return;
    }
    if (getTrack (selectedTrack) == nullptr)
    {
        setStatus ("Add a track first (Track > Add track), then press Record.");
        return;
    }
    if (! armed)
    {
        armed = true;
        selectTrack (selectedTrack);
    }
    tc.record (false);
}
void MainComponent::setArrangeTool (EditTool t)
{
    arrangeToolBar.setTool (t);
    tracksArea.arrange.tool = t;
    tracksArea.arrange.repaint();
    toolHintLabel.setText (toolHint (t), juce::dontSendNotification);
}
void MainComponent::zoomArrange (double factor, double anchor)
{
    auto& a = tracksArea.arrange;
    const int oldBars = a.barsVisible;
    const int newBars = juce::jlimit (2, 256, (int) std::round (oldBars * factor));
    if (newBars == oldBars) return;
    a.viewStart = juce::jmax (0.0, anchor - (anchor - a.viewStart) * (double) newBars / (double) oldBars);
    a.barsVisible = newBars;
    updateScrollRange();
    a.repaint();
}
void MainComponent::fitArrange()
{
    if (edit == nullptr) return;
    double end = 0.0;
    for (auto* t : te::getAudioTracks (*edit))
        for (auto* c : t->getClips())
            end = juce::jmax (end, beatOf (*edit, c->getPosition().getEnd()));
    tracksArea.arrange.barsVisible = juce::jlimit (8, 256, (int) std::ceil (end / 4.0) + 4);
    tracksArea.arrange.viewStart = 0.0;
    updateScrollRange();
    tracksArea.arrange.repaint();
}
void MainComponent::updateScrollRange()
{
    if (edit == nullptr) return;
    auto& a = tracksArea.arrange;
    double end = 0.0;
    for (auto* t : te::getAudioTracks (*edit))
        for (auto* c : t->getClips())
            end = juce::jmax (end, beatOf (*edit, c->getPosition().getEnd()));
    const double visible = a.barsVisible * 4.0;
    const double total = juce::jmax (end + visible * 0.5, a.viewStart + visible, 64.0 * 4.0);
    hScroll.setRangeLimits (0.0, total, juce::dontSendNotification);
    hScroll.setCurrentRange (a.viewStart, visible, juce::dontSendNotification);
}
void MainComponent::scrollBarMoved (juce::ScrollBar*, double start)
{
    tracksArea.arrange.viewStart = juce::jmax (0.0, start);
    tracksArea.arrange.repaint();
}
void MainComponent::showAudioSettings()
{
    auto* selector = new juce::AudioDeviceSelectorComponent (engine.getDeviceManager().deviceManager,
                                                             0, 8, 0, 8, true, true, true, false);
    selector->setSize (600, 600);
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (selector);
    o.dialogTitle = "Audio and MIDI settings";
    o.dialogBackgroundColour = colours::panel;
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.launchAsync();
}
void MainComponent::showPluginScanner()
{
    auto& pm = engine.getPluginManager();
    auto deadMans = appFolder().getChildFile ("RecentlyCrashedPluginsList");
    auto* list = new juce::PluginListComponent (pm.pluginFormatManager, pm.knownPluginList, deadMans, nullptr);
    list->setSize (760, 520);
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (list);
    o.dialogTitle = "Plug-ins  -  Options > Scan for new or updated VST3 plug-ins";
    o.dialogBackgroundColour = colours::panel;
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.launchAsync();
    juce::Timer::callAfterDelay (1500, [safe = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safe != nullptr) safe->browser.refresh();
    });
}
void MainComponent::showShortcuts()
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::NoIcon, "Norrsken shortcuts",
        "Space  play / stop        Enter  stop / back to start        R  record\n"
        "1-6  tools: select, draw, copy brush, eraser, scissors, zoom\n"
        "Ctrl+Z / Ctrl+Y  undo / redo        Del  delete        Ctrl+D  duplicate\n"
        "Ctrl+C / X / V  copy / cut / paste (in the editors)        Q  quantize\n"
        "M  marker at the playhead        Ctrl + wheel  zoom        Shift + wheel  scroll\n"
        "F2  editor        F3  mixer        F4  rack        F5  browser        Ctrl+S  save\n"
        "Ctrl+B  bounce the selected track to audio");
}
void MainComponent::setStatus (const juce::String& s)
{
    statusLabel.setText (s, juce::dontSendNotification);
}
void MainComponent::showBottom (bool mixer)
{
    bottomMixer = mixer;
    bottomShown = true;
    editorTab.setToggleState (! mixer, juce::dontSendNotification);
    mixerTab.setToggleState (mixer, juce::dontSendNotification);
    if (mixer) mixerView.rebuild();
    resized();
}
void MainComponent::openEditor (te::EditItemID id, int mode)
{
    if (edit == nullptr) return;
    auto* clip = te::findClipForID (*edit, id);
    if (clip == nullptr) return;
    if (mode == 3 || dynamic_cast<te::WaveAudioClip*> (clip) != nullptr)
    {
        editorIsAudio = true;
        audioEditor.setTrack (edit.get(), dynamic_cast<te::AudioTrack*> (clip->getTrack()), clip);
        audioEditor.wantsKeys = true;
    }
    else
    {
        auto* mc = dynamic_cast<te::MidiClip*> (clip);
        if (mc == nullptr) return;
        bool step = false;
        if (mode == 2)       step = true;
        else if (mode == 1)  step = false;
        else if (mode == -1) step = midiEditor.isStepMode();
        else
        {
            juce::String names = mc->getName() + " " + mc->getTrack()->getName();
            if (auto* at = dynamic_cast<te::AudioTrack*> (mc->getTrack()))
                for (auto p : at->pluginList.getPlugins())
                    names << " " << p->getName();
            step = names.containsIgnoreCase ("DR-") || names.containsIgnoreCase ("DR1") || names.containsIgnoreCase ("drum");
        }
        editorIsAudio = false;
        midiEditor.setClip (edit.get(), id, step);
        midiEditor.wantsKeys = true;
    }
    tracksArea.arrange.selectedClip = id;
    showBottom (false);
}
//==============================================================================
// Menus
//==============================================================================
juce::StringArray MainComponent::getMenuBarNames()
{
    return { "File", "Edit", "Track", "View", "Help" };
}
juce::PopupMenu MainComponent::getMenuForIndex (int index, const juce::String&)
{
    juce::PopupMenu m;
    auto templates = tools::listTemplates();
    juce::String defaultTmpl;
    if (auto* p = appProps.getUserSettings()) defaultTmpl = p->getValue ("defaultTemplate");
    if (index == 0)
    {
        m.addItem (1, "New project");
        juce::PopupMenu fromTmpl;
        fromTmpl.addItem (1000, "Empty project");
        for (int i = 0; i < templates.size(); ++i)
            fromTmpl.addItem (1001 + i, templates[i].getFileNameWithoutExtension());
        m.addSubMenu ("New from template", fromTmpl);
        m.addItem (2, "Open...");
        m.addSeparator();
        m.addItem (3, "Save   (Ctrl+S)");
        m.addItem (4, "Save as...");
        m.addItem (5, "Save as template...");
        juce::PopupMenu def;
        def.addItem (1100, "Empty project", true, defaultTmpl.isEmpty());
        for (int i = 0; i < templates.size(); ++i)
            def.addItem (1101 + i, templates[i].getFileNameWithoutExtension(), true, templates[i].getFullPathName() == defaultTmpl);
        m.addSubMenu ("Start new projects with", def);
        m.addSeparator();
        m.addItem (6, "Export audio (mix / loop / stems)...");
        m.addSeparator();
        m.addItem (7, "Audio and MIDI settings...");
        m.addItem (8, "Plug-ins (scan)...");
        m.addSeparator();
        m.addItem (9, "Quit");
    }
    else if (index == 1)
    {
        m.addItem (20, "Undo   (Ctrl+Z)");
        m.addItem (21, "Redo   (Ctrl+Y)");
        m.addSeparator();
        m.addItem (22, "Delete selected clip   (Del)");
        m.addItem (23, "Duplicate selected clip   (Ctrl+D)");
        m.addItem (24, "Quantize selected clip...");
        m.addSeparator();
        m.addItem (25, "Tool: Select   (1)");
        m.addItem (26, "Tool: Draw   (2)");
        m.addItem (27, "Tool: Copy brush   (3)");
        m.addItem (28, "Tool: Eraser   (4)");
        m.addItem (29, "Tool: Scissors   (5)");
        m.addItem (30, "Tool: Zoom   (6)");
    }
    else if (index == 2)
    {
        auto* sel = getTrack (selectedTrack);
        m.addItem (40, "Add instrument track");
        m.addItem (41, "Add audio track");
        m.addItem (42, "Add MIDI track (external hardware)");
        m.addItem (43, "Add bus (group channel)");
        m.addItem (44, "Add send effect...");
        m.addSeparator();
        m.addItem (45, "Delete selected track", sel != nullptr);
        m.addItem (46, "Import audio...");
        m.addSeparator();
        m.addItem (47, "Sidechain input of selected track...",
                   sel != nullptr && ! isAudioTrack (*sel) && ! isMidiTrack (*sel));
        m.addItem (48, "Bounce selected track to audio...   (Ctrl+B)",
                   sel != nullptr && ! isMidiTrack (*sel));
    }
    else if (index == 3)
    {
        m.addItem (60, "Browser   (F5)", true, browserShown);
        m.addItem (61, "Rack   (F4)", true, rackShown);
        m.addItem (62, "Editor   (F2)", true, bottomShown && ! bottomMixer);
        m.addItem (63, "Mixer   (F3)", true, bottomShown && bottomMixer);
        m.addSeparator();
        m.addItem (67, "Zoom in   (Ctrl + wheel)");
        m.addItem (68, "Zoom out");
        m.addItem (69, "Zoom to fit");
        m.addSeparator();
        const float scale = juce::Desktop::getInstance().getGlobalScaleFactor();
        m.addItem (64, "Interface size 100 %", true, std::abs (scale - 1.0f) < 0.01f);
        m.addItem (65, "Interface size 125 %", true, std::abs (scale - 1.25f) < 0.01f);
        m.addItem (66, "Interface size 150 %", true, std::abs (scale - 1.5f) < 0.01f);
    }
    else if (index == 4)
    {
        m.addItem (80, "Keyboard shortcuts");
        m.addItem (81, "About Norrsken");
    }
    return m;
}
void MainComponent::menuItemSelected (int id, int)
{
    auto templates = tools::listTemplates();
    switch (id)
    {
        case 1:  newFromDefault(); break;
        case 2:  openProject(); break;
        case 3:  saveProject (false); break;
        case 4:  saveProject (true); break;
        case 5:  saveAsTemplate(); break;
        case 6:  if (edit) tools::showExportDialog (*edit, [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::String& s)
                                                     { if (safe != nullptr) { safe->setStatus (s); safe->routeInputs(); } }); break;
        case 7:  showAudioSettings(); break;
        case 8:  showPluginScanner(); break;
        case 9:  juce::JUCEApplication::getInstance()->systemRequestedQuit(); break;
        case 20: if (edit) { edit->getUndoManager().undo(); rebuildTracks(); } break;
        case 21: if (edit) { edit->getUndoManager().redo(); rebuildTracks(); } break;
        case 22: tracksArea.arrange.deleteSelectedClip(); break;
        case 23: tracksArea.arrange.duplicateSelectedClip(); break;
        case 24: if (auto* mc = findMidiClip (edit.get(), tracksArea.arrange.selectedClip))
                     tools::showQuantizeMenu (*mc, nullptr, [this] { tracksArea.arrange.repaint(); });
                 else setStatus ("Select a MIDI clip to quantize.");
                 break;
        case 25: setArrangeTool (EditTool::select); break;
        case 26: setArrangeTool (EditTool::draw); break;
        case 27: setArrangeTool (EditTool::paint); break;
        case 28: setArrangeTool (EditTool::erase); break;
        case 29: setArrangeTool (EditTool::slice); break;
        case 30: setArrangeTool (EditTool::zoom); break;
        case 40: addTrack (instrumentKind); break;
        case 41: addTrack (audioKind); break;
        case 42:
            if (auto* t = addTrack (midiKind))
                if (! midiout::deviceNames (engine).isEmpty()) chooseMidiOut (*t, nullptr);
            break;
        case 43: if (edit) { edit->getUndoManager().beginNewTransaction();
                             routing::createBus (*edit, "Bus " + juce::String (getLdawBuses (*edit).size() + 1)); showBottom (true); } break;
        case 44: if (edit) fx::showAddSendMenu (*edit, nullptr, [this] { showBottom (true); }); break;
        case 45: if (auto* t = getTrack (selectedTrack)) deleteTrack (*t); break;
        case 46: importAudio (selectedTrack, 0.0); break;
        case 47: if (auto* t = getTrack (selectedTrack)) chooseSidechain (*t); break;
        case 48: if (auto* t = getTrack (selectedTrack)) bounceTrack (*t); break;
        case 60: browserShown = ! browserShown; resized(); break;
        case 61: rackShown = ! rackShown; resized(); break;
        case 62: showBottom (false); break;
        case 63: showBottom (true); break;
        case 64: setUiScale (1.0f); break;
        case 65: setUiScale (1.25f); break;
        case 66: setUiScale (1.5f); break;
        case 67: zoomArrange (0.66, tracksArea.arrange.viewStart + tracksArea.arrange.barsVisible * 2.0); break;
        case 68: zoomArrange (1.5,  tracksArea.arrange.viewStart + tracksArea.arrange.barsVisible * 2.0); break;
        case 69: fitArrange(); break;
        case 80: showShortcuts(); break;
        case 81: juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::NoIcon, "Norrsken",
                     "Norrsken " NORRSKEN_VERSION_STRING "\nLandgren Audio\n\nBuilt on Tracktion Engine and JUCE."); break;
        case 1000: newProject ({}); break;
        case 1100: if (auto* p = appProps.getUserSettings()) { p->setValue ("defaultTemplate", juce::String()); p->saveIfNeeded(); } break;
        default:
            if (id > 1000 && id <= 1000 + templates.size())
                newProject (templates[id - 1001]);
            else if (id > 1100 && id <= 1100 + templates.size())
                if (auto* p = appProps.getUserSettings())
                {
                    p->setValue ("defaultTemplate", templates[id - 1101].getFullPathName());
                    p->saveIfNeeded();
                    setStatus ("New projects now start from \"" + templates[id - 1101].getFileNameWithoutExtension() + "\".");
                }
            break;
    }
}
//==============================================================================
bool MainComponent::keyPressed (const juce::KeyPress& k)
{
    if (bottomShown && ! bottomMixer)
    {
        if (editorIsAudio && audioEditor.wantsKeys && audioEditor.handleKey (k)) return true;
        if (! editorIsAudio && midiEditor.wantsKeys && midiEditor.handleKey (k)) return true;
    }
    const auto cmd = juce::ModifierKeys::commandModifier;
    const auto ch = juce::CharacterFunctions::toLowerCase (k.getTextCharacter());
    const bool plain = ! k.getModifiers().isCommandDown() && ! k.getModifiers().isAltDown();
    if (k == juce::KeyPress::spaceKey)  { togglePlay(); return true; }
    if (k == juce::KeyPress::returnKey) { stopOrReturnToZero(); return true; }
    if (k == juce::KeyPress::F2Key)     { showBottom (false); return true; }
    if (k == juce::KeyPress::F3Key)     { showBottom (true); return true; }
    if (k == juce::KeyPress::F4Key)     { rackShown = ! rackShown; resized(); return true; }
    if (k == juce::KeyPress::F5Key)     { browserShown = ! browserShown; resized(); return true; }
    if (plain)
    {
        if (ch == '1') { setArrangeTool (EditTool::select); return true; }
        if (ch == '2') { setArrangeTool (EditTool::draw);   return true; }
        if (ch == '3') { setArrangeTool (EditTool::paint);  return true; }
        if (ch == '4') { setArrangeTool (EditTool::erase);  return true; }
        if (ch == '5') { setArrangeTool (EditTool::slice);  return true; }
        if (ch == '6') { setArrangeTool (EditTool::zoom);   return true; }
        if (ch == 'r') { toggleRecord(); return true; }
        if (ch == 'q') { menuItemSelected (24, 0); return true; }
        if (ch == 'm' && edit != nullptr)
        {
            tracksArea.arrange.addMarkerAt (beatOf (*edit, edit->getTransport().getPosition()));
            return true;
        }
    }
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { tracksArea.arrange.deleteSelectedClip(); return true; }
    if (k == juce::KeyPress ('d', cmd, 0)) { tracksArea.arrange.duplicateSelectedClip(); return true; }
    if (k == juce::KeyPress ('z', cmd, 0)) { menuItemSelected (20, 0); return true; }
    if (k == juce::KeyPress ('y', cmd, 0)) { menuItemSelected (21, 0); return true; }
    if (k == juce::KeyPress ('s', cmd, 0)) { saveProject (false); return true; }
    if (k == juce::KeyPress ('o', cmd, 0)) { openProject(); return true; }
    if (k == juce::KeyPress ('n', cmd, 0)) { newFromDefault(); return true; }
    if (k == juce::KeyPress ('b', cmd, 0)) { menuItemSelected (48, 0); return true; }
    return false;
}
void MainComponent::timerCallback()
{
    if (edit == nullptr) return;
    auto& tc = edit->getTransport();
    const double beats = beatOf (*edit, tc.getPosition());
    const int bar  = (int) std::floor (beats / 4.0) + 1;
    const int beat = (int) std::floor (std::fmod (juce::jmax (0.0, beats), 4.0)) + 1;
    const int tick = (int) std::floor (std::fmod (juce::jmax (0.0, beats), 1.0) * 1000.0);
    positionLabel.setText (juce::String (bar).paddedLeft ('0', 3) + " : " + juce::String (beat).paddedLeft ('0', 2)
                             + " : " + juce::String (tick).paddedLeft ('0', 3),
                           juce::dontSendNotification);
    playButton.setToggleState (tc.isPlaying(), juce::dontSendNotification);
    recordButton.setToggleState (tc.isRecording(), juce::dontSendNotification);
    // follow the playhead while playing
    if (tc.isPlaying())
    {
        auto& a = tracksArea.arrange;
        const double visible = a.barsVisible * 4.0;
        if (beats > a.viewStart + visible * 0.92 || beats < a.viewStart)
        {
            a.viewStart = juce::jmax (0.0, beats - visible * 0.1);
            updateScrollRange();
        }
    }
    ++tickCount;
    tracksArea.arrange.repaint();
    for (auto* h : tracksArea.autoHeaders) h->tick();
    if (bottomShown)
    {
        if (bottomMixer)
        {
            if (tickCount % 2 == 0) mixerView.tick();
        }
        else if (editorIsAudio) audioEditor.tick();
        else                    midiEditor.tick();
    }
    if (tickCount % 10 == 0)
    {
        for (auto* r : tracksArea.rows) r->refresh();
        if (rackShown) rack.tick();
    }
    if (tickCount % 15 == 0)
    {
        showRecordedAutomation (false);
        if (makeLaneSignature() != laneSignature)
            rebuildTracks();
        if (! tc.isRecording())
            for (auto* t : getMusicTracks (*edit))
                if (isMidiTrack (*t))
                    midiout::applyChannelToClips (*t);
        auto& dm = engine.getDeviceManager().deviceManager;
        cpu = (float) dm.getCpuUsage();
        juce::String dev = "No audio device";
        if (auto* d = dm.getCurrentAudioDevice())
            dev = d->getTypeName() + "  " + juce::String (d->getCurrentSampleRate() / 1000.0, 1) + " kHz  buffer "
                + juce::String (d->getCurrentBufferSizeSamples());
        deviceLabel.setText (dev + "   CPU " + juce::String (juce::roundToInt (cpu * 100.0f)) + " %", juce::dontSendNotification);
        updateScrollRange();
    }
}
//==============================================================================
void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    // transport bar
    auto bar = getLocalBounds().withTrimmedTop (24).removeFromTop (52);
    g.setColour (colours::panelDark);
    g.fillRect (bar);
    g.setColour (colours::edge);
    g.drawHorizontalLine (bar.getBottom() - 1, 0.0f, (float) getWidth());
    brand::drawIcon (g, juce::Rectangle<float> (10.0f, (float) bar.getY() + 9.0f, 34.0f, 34.0f));
    brand::drawWordmark (g, juce::Rectangle<float> (52.0f, (float) bar.getY() + 10.0f, 150.0f, 32.0f));
    // status bar
    g.setColour (colours::panelDark);
    g.fillRect (getLocalBounds().removeFromBottom (22));
}
void MainComponent::resized()
{
    auto r = getLocalBounds();
    menuBar.setBounds (r.removeFromTop (24));
    // ---- transport bar
    auto bar = r.removeFromTop (52).reduced (8, 9);
    bar.removeFromLeft (190);
    projectLabel.setBounds (bar.removeFromLeft (150));
    bar.removeFromLeft (10);
    for (juce::Button* b : std::initializer_list<juce::Button*> { &toStartButton, &stopButton, &playButton, &recordButton })
        b->setBounds (bar.removeFromLeft (40).reduced (2, 0));
    bar.removeFromLeft (8);
    loopButton.setBounds (bar.removeFromLeft (38).reduced (2, 0));
    clickButton.setBounds (bar.removeFromLeft (38).reduced (2, 0));
    countInButton.setBounds (bar.removeFromLeft (72).reduced (2, 2));
    bar.removeFromLeft (10);
    tempoSlider.setBounds (bar.removeFromLeft (150).reduced (0, 2));
    signatureLabel.setBounds (bar.removeFromLeft (44));
    bar.removeFromLeft (6);
    positionLabel.setBounds (bar.removeFromLeft (190));
    bar.removeFromLeft (10);
    loopLengthBox.setBounds (bar.removeFromLeft (120).reduced (0, 3));
    bar.removeFromLeft (10);
    readButton.setBounds (bar.removeFromLeft (54).reduced (2, 2));
    writeButton.setBounds (bar.removeFromLeft (56).reduced (2, 2));
    // ---- status bar
    auto status = r.removeFromBottom (22).reduced (8, 2);
    deviceLabel.setBounds (status.removeFromRight (360));
    statusLabel.setBounds (status);
    // ---- side panels
    browser.setVisible (browserShown);
    browserDivider.setVisible (browserShown);
    if (browserShown)
    {
        browserWidth = juce::jlimit (170, 420, browserWidth);
        browser.setBounds (r.removeFromLeft (browserWidth));
        browserDivider.setBounds (r.removeFromLeft (5));
    }
    rack.setVisible (rackShown);
    rackDivider.setVisible (rackShown);
    if (rackShown)
    {
        rackWidth = juce::jlimit (240, 560, rackWidth);
        rack.setBounds (r.removeFromRight (rackWidth));
        rackDivider.setBounds (r.removeFromRight (5));
    }
    // ---- bottom panel (editor / mixer)
    auto tabs = juce::Rectangle<int>();
    bottomDivider.setVisible (bottomShown);
    midiEditor.setVisible (bottomShown && ! bottomMixer && ! editorIsAudio);
    audioEditor.setVisible (bottomShown && ! bottomMixer && editorIsAudio);
    mixerView.setVisible (bottomShown && bottomMixer);
    if (bottomShown)
    {
        bottomHeight = juce::jlimit (180, juce::jmax (180, r.getHeight() - 160), bottomHeight);
        auto bottom = r.removeFromBottom (bottomHeight);
        bottomDivider.setBounds (r.removeFromBottom (5));
        tabs = bottom.removeFromTop (26);
        midiEditor.setBounds (bottom);
        audioEditor.setBounds (bottom);
        mixerView.setBounds (bottom);
    }
    else
    {
        tabs = r.removeFromBottom (26);
    }
    auto t = tabs.reduced (6, 3);
    editorTab.setBounds (t.removeFromLeft (80));
    t.removeFromLeft (2);
    mixerTab.setBounds (t.removeFromLeft (80));
    collapseButton.setBounds (t.removeFromRight (26));
    collapseButton.setButtonText (bottomShown ? "v" : "^");
    // ---- arrange tools + tracks
    auto toolRow = r.removeFromTop (30).reduced (6, 3);
    arrangeToolBar.setBounds (toolRow.removeFromLeft (arrangeToolBar.idealWidth (toolRow.getHeight())));
    toolRow.removeFromLeft (6);
    fitButton.setBounds (toolRow.removeFromLeft (40));
    toolRow.removeFromLeft (10);
    toolHintLabel.setBounds (toolRow);
    hScroll.setBounds (r.removeFromBottom (12).withTrimmedLeft (headerWidth + 1));
    viewport.setBounds (r);
    int contentHeight = rulerHeight + 40;
    for (auto& l : tracksArea.lanes) contentHeight = juce::jmax (contentHeight, l.y + l.h + 40);
    tracksArea.setBounds (0, 0, viewport.getMaximumVisibleWidth(), juce::jmax (contentHeight, r.getHeight()));
    updateScrollRange();
}
