#pragma once
// Norrsken 1.1: piano roll + drum step editor (rows follow the loaded drum instrument)
#include "Theme.h"
#include "ToolBar.h"

//==============================================================================
class NoteGrid : public juce::Component
{
public:
    static constexpr int   keyWidth = 48;
    static constexpr float noteHeight = 12.0f;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    float noteToY (int note) const { return (127 - note) * noteHeight; }
    float beatToX (double b) const   { return keyWidth + (float) (b * pixelsPerBeat()); }

    void selectAll();
    void deselectAll();
    void deleteSelection();
    void copySelection();
    void cutSelection();
    void paste();
    void duplicateSelection();
    void quantize();
    void transpose (int semitones);
    void nudge (int steps);
    bool hasSelection() const;
    void clipChanged();

    te::Edit* edit = nullptr;
    te::EditItemID clipID;
    double snap = 0.25;
    EditTool tool = EditTool::draw;
    std::function<void()> onSelectionChanged;
    std::function<void (bool zoomIn, float atX)> onZoom;

private:
    enum class Mode { none, newNote, move, resize, velocity, marquee, erase, paint };
    struct Orig { juce::ValueTree vt; double start, len; int pitch, vel; };

    Mode mode = Mode::none;
    std::vector<Orig> orig;
    juce::Array<juce::ValueTree> selection;
    juce::Point<float> downPos;
    juce::Rectangle<float> marquee;
    double downBeat = 0.0, lastLength = 0.25, pasteBeat = 0.0;
    std::set<std::pair<int, int>> painted;
    float sliceHoverX = -1.0f;
    int   sliceHoverPitch = -1;

    te::MidiClip* clip() const { return ldaw::findMidiClip (edit, clipID); }
    double clipLengthBeats() const;
    double pixelsPerBeat() const;
    double xToBeat (float x) const    { return juce::jmax (0.0, (x - keyWidth) / pixelsPerBeat()); }
    int    yToNote (float y) const    { return juce::jlimit (0, 127, 127 - (int) (y / noteHeight)); }
    te::MidiNote* noteAt (juce::Point<float>, bool& onRightEdge) const;
    te::MidiNote* noteFor (const juce::ValueTree&) const;
    bool isSelected (te::MidiNote*) const;
    void pruneSelection();
    void captureOrig();
    void setSelection (juce::Array<juce::ValueTree>);
    void paintAt (juce::Point<float>);
    void sliceAt (te::MidiNote&, double beat);
    std::vector<ldaw::ClipNote> collect (bool selectedOnly, double& base, double& span) const;
    void pasteNotes (const std::vector<ldaw::ClipNote>&, double at, double span);
    juce::UndoManager* um() const     { return edit != nullptr ? &edit->getUndoManager() : nullptr; }
};

//==============================================================================
// Drum step sequencer: 16 steps per bar, one row per drum sound.
// Rows come from the instrument's own note names when it provides them,
// otherwise from the General MIDI drum map, always including notes used in the clip.
//==============================================================================
class StepGrid : public juce::Component
{
public:
    enum RowView { viewKit = 0, viewUsed, viewAllGm };

    StepGrid() = default;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    int numBars() const;
    bool refreshLanes (bool force = false);     // true if the rows changed
    int  numLanes() const { return (int) lanes.size(); }
    juce::String sourceDescription() const;

    void selectAll();
    void deselectAll();
    void deleteSelection();
    void copySelection();
    void cutSelection();
    void paste();
    void duplicateSelection();
    bool hasSelection() const { return hasSel; }

    te::Edit* edit = nullptr;
    te::EditItemID clipID;
    int page = 0;
    int rowView = viewKit;
    float rowHeight = 24.0f;
    EditTool tool = EditTool::draw;
    std::function<void()> onPageChanged;
    std::function<void()> onLanesChanged;

    struct Lane { juce::String name; int note; bool used; };

private:
    static constexpr int labelWidth = 150;
    std::vector<Lane> lanes;
    std::set<int> extraNotes, hiddenNotes;
    std::map<int, juce::String> pluginNames;
    juce::String namesSource;            // instrument the names came from
    void* namesFor = nullptr;            // plug-in the names were read from
    juce::String laneSignature;

    int lastRow = -1, lastStep = -1;
    bool paintAdds = true;

    bool hasSel = false, selecting = false;
    int selRow0 = 0, selRow1 = 0, selStep0 = 0, selStep1 = 0, anchorRow = 0, anchorStep = 0;
    int cursorStep = 0;

    te::MidiClip* clip() const { return ldaw::findMidiClip (edit, clipID); }
    te::MidiNote* findStep (int row, int step) const;
    void setStep (int row, int step, bool on, bool accent);
    bool cellAt (juce::Point<int>, int& row, int& step) const;
    juce::Rectangle<float> cellBounds (int row, int step) const;
    float rowH() const { return rowHeight; }
    void showLaneMenu (int row);
    void fillRow (int row, int every);
    void clearRow (int row);
    void readPluginNames();
    double stepBeat (int step) const { return page * 4.0 + step * 0.25; }
};

//==============================================================================
class MidiEditorPanel : public juce::Component
{
public:
    MidiEditorPanel();
    ~MidiEditorPanel() override;

    void setClip (te::Edit*, te::EditItemID, bool stepMode);
    void tick();
    te::EditItemID getClipID() const   { return clipID; }
    bool isStepMode() const            { return stepMode; }

    bool handleKey (const juce::KeyPress&);
    bool wantsKeys = false;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    te::Edit* edit = nullptr;
    te::EditItemID clipID;
    bool stepMode = false;
    float hZoom = 1.0f;

    juce::TextButton pianoTab { "Piano roll" }, stepTab { "Drums" },
                     prevBar { "<" }, nextBar { ">" };

    ToolBar toolBar { noteTools() };

    juce::TextButton cutButton { "Cut" }, copyButton { "Copy" }, pasteButton { "Paste" },
                     deleteButton { "Delete" }, dupButton { "Duplicate" }, quantizeButton { "Quantize" },
                     selectAllButton { "All" };

    juce::ComboBox   snapBox, rowViewBox;
    juce::Label      clipLabel, barLabel, hintLabel;
    juce::Viewport   pianoView, stepView;
    NoteGrid         noteGrid;
    StepGrid         stepGrid;

    void setMode (bool step);
    void setTool (EditTool);
    void updateLabels();
    void zoom (bool in, float atX);
    void layoutStepGrid();
};
