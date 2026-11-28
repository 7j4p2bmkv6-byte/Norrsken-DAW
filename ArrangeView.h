#pragma once
// Norrsken 1.1 arrange view
#include "Theme.h"
#include "AudioTracks.h"
#include "Tools.h"

//==============================================================================
// Timeline: ruler + markers, loop, MIDI + audio clips, automation lanes, playhead.
// Tools: select, draw, copy brush, eraser, scissors, zoom. Accepts drops from the browser.
//==============================================================================
class ArrangeView : public juce::Component,
                    public juce::FileDragAndDropTarget,
                    public juce::DragAndDropTarget
{
public:
    ArrangeView();

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;

    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;

    void deleteSelectedClip();
    void duplicateSelectedClip();
    void addMarkerAt (double beat);

    double pixelsPerBeat() const;
    double xToBeats (float x) const;
    float  beatsToX (double beats) const;

    te::Edit* edit = nullptr;
    int selectedTrack = 0;
    int barsVisible = 16;
    double viewStart = 0.0;
    te::EditItemID selectedClip;
    std::vector<ldaw::Lane> lanes;
    EditTool tool = EditTool::select;

    std::function<void (int)>                 onLaneClicked;
    std::function<void (te::EditItemID)>      onClipSelected;
    std::function<void (te::EditItemID, int)> onOpenEditor;     // 0 auto, 1 piano roll, 2 step, 3 audio
    std::function<void()>                     onClipsChanged;
    std::function<void (int, double)>         onImportAt;
    std::function<void (juce::Array<juce::File>, int, double)> onFilesDropped;
    std::function<void (te::EditItemID)>      onClipTempo;
    std::function<void (double startBeat, double endBeat)> onSetLoop;
    std::function<void (const juce::String&, int trackIndex, double beat)> onBrowserDrop;
    std::function<void (double factor, double anchorBeat)> onZoom;
    std::function<void (double deltaBeats)>   onScroll;

private:
    struct DragState
    {
        bool active = false, moved = false, resize = false, copy = false;
        te::EditItemID clipID;
        int track0 = 0, newTrack = 0;
        double start0 = 0, end0 = 0, downBeat = 0, newStart = 0, newEnd = 0;
    } drag;

    struct ToolState
    {
        bool erasing = false, drawing = false, painting = false;
        te::EditItemID drawClip;
        double drawStart = 0.0;
        int paintTrack = -1;
        double paintStart = 0.0, paintLen = 4.0;
        std::set<int> painted;
    } ts;

    te::EditItemID brushClip;
    int sliceLane = -1;
    double sliceBeat = -1.0;
    int dropHighlightY = -1;
    int dropTrack = -1;          // track a browser drop will go to (-1 = a new track)
    juce::String dropLabel;

    int autoLane = -1, autoPoint = -1;

    juce::AudioFormatManager formatManager;
    juce::AudioThumbnailCache thumbCache { 64 };
    std::map<juce::String, std::unique_ptr<juce::AudioThumbnail>> thumbs;

    double snapBeat (double beat, const juce::ModifierKeys&) const;
    int    laneIndexAt (int y) const;
    int    trackIndexAt (int y) const;
    int    numTracks() const;
    int    laneYForTrack (int trackIndex) const;
    te::AudioTrack* trackForIndex (int trackIndex) const;
    te::Clip* clipAt (juce::Point<int>, int& trackIndex) const;
    void   applyDrag();
    void   showClipMenu (te::EditItemID);
    void   select (te::EditItemID);
    void   eraseAt (juce::Point<int>);
    void   paintTo (double beat);
    bool   canPlaceOn (te::Clip&, te::AudioTrack&) const;
    int    dropTargetFor (const juce::String& description, int y, juce::String& label) const;

    int  markerNear (float x) const;
    void showRulerMenu (double beat);
    void renameMarker (int index);

    juce::AudioThumbnail* getThumb (const juce::File&);
    void drawAudioClip (juce::Graphics&, te::WaveAudioClip&, juce::Rectangle<float>);
    void drawAutomationLane (juce::Graphics&, const ldaw::Lane&);
    float valueToY (const ldaw::Lane&, float value) const;
    float yToValue (const ldaw::Lane&, float y) const;
    int   pointNear (const ldaw::Lane&, juce::Point<float>) const;
};
