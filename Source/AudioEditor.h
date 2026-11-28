#pragma once
// Norrsken: audio editor - large zoomable waveform of an audio track with range editing
#include "Theme.h"
#include "ToolBar.h"
#include "AudioTracks.h"
#include "Tools.h"

class AudioWaveView : public juce::Component
{
public:
    AudioWaveView();

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    te::Edit* edit = nullptr;
    te::EditItemID trackID;
    EditTool tool = EditTool::select;

    double viewStart = 0.0, viewBeats = 16.0;     // visible range in beats
    double selStart = -1.0, selEnd = -1.0;        // selection in beats (-1 = none)

    double xToBeat (float x) const   { return viewStart + (double) x / juce::jmax (1, getWidth()) * viewBeats; }
    float  beatToX (double b) const  { return (float) ((b - viewStart) / viewBeats * getWidth()); }
    bool   hasSelection() const      { return selStart >= 0.0 && selEnd > selStart + 1.0e-4; }
    te::AudioTrack* track() const;

    std::function<void (bool in, double atBeat)> onZoom;
    std::function<void (double deltaBeats)> onScroll;
    std::function<void()> onChanged;

private:
    juce::AudioFormatManager formatManager;
    juce::AudioThumbnailCache thumbCache { 32 };
    std::map<juce::String, std::unique_ptr<juce::AudioThumbnail>> thumbs;
    double dragAnchor = 0.0;
    float sliceX = -1.0f;
    bool erasingRange = false;

    juce::AudioThumbnail* getThumb (const juce::File&);
    double snap (double beat, const juce::ModifierKeys&) const;
};

//==============================================================================
class AudioEditorPanel : public juce::Component,
                         private juce::ScrollBar::Listener
{
public:
    AudioEditorPanel();

    void setTrack (te::Edit*, te::AudioTrack*, te::Clip* focus);
    void tick();
    bool handleKey (const juce::KeyPress&);
    bool wantsKeys = false;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void scrollBarMoved (juce::ScrollBar*, double) override;

    std::function<void (const juce::String&)> onStatus;

private:
    te::Edit* edit = nullptr;

    ToolBar toolBar { audioTools() };
    juce::TextButton cutButton { "Cut" }, copyButton { "Copy" }, pasteButton { "Paste" }, dupButton { "Duplicate" },
                     deleteButton { "Delete" }, fadeInButton { "Fade in" }, fadeOutButton { "Fade out" },
                     reverseButton { "Reverse" }, normaliseButton { "Normalise" }, tempoButton { "Tempo..." },
                     zoomInButton { "+" }, zoomOutButton { "-" }, fitButton { "Fit" };
    juce::Label titleLabel, hintLabel;
    juce::ScrollBar hScroll { false };
    AudioWaveView view;

    struct CopiedPart
    {
        juce::File file;
        double clipStart, clipEnd;      // original clip in beats
        double offsetSeconds;
        double partStart, partEnd;      // copied part in beats
        double srcBpm, gainDb;
        bool autoTempo, reversed;
    };
    std::vector<CopiedPart> clipboard;
    double clipboardStart = 0.0, clipboardLength = 0.0;

    void setTool (EditTool);
    void zoomBy (bool in, double atBeat);
    void fitToTrack();
    void updateScroll();

    juce::Array<te::WaveAudioClip*> clipsInSelection (bool splitAtEdges);
    void copySelection();
    void deleteSelection();
    void pasteAt (double beat);
    void applyFade (bool fadeIn);
    void forClipsInSelectionOrAll (std::function<void (te::WaveAudioClip&)>);
    void status (const juce::String&);

public:
    std::function<void (te::EditItemID)> onClipTempo;
};
