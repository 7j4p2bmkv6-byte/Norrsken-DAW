#include "AudioEditor.h"

using namespace ldaw;

//==============================================================================
// AudioWaveView
//==============================================================================
AudioWaveView::AudioWaveView()
{
    formatManager.registerBasicFormats();
}

te::AudioTrack* AudioWaveView::track() const
{
    if (edit == nullptr || ! trackID.isValid()) return nullptr;
    for (auto* t : te::getAudioTracks (*edit))
        if (t->itemID == trackID)
            return t;
    return nullptr;
}

juce::AudioThumbnail* AudioWaveView::getThumb (const juce::File& f)
{
    const auto key = f.getFullPathName();
    auto it = thumbs.find (key);
    if (it != thumbs.end()) return it->second.get();

    auto t = std::make_unique<juce::AudioThumbnail> (1024, formatManager, thumbCache);
    t->setSource (new juce::FileInputSource (f));
    auto* raw = t.get();
    thumbs[key] = std::move (t);
    return raw;
}

double AudioWaveView::snap (double beat, const juce::ModifierKeys& mods) const
{
    if (mods.isAltDown()) return juce::jmax (0.0, beat);
    const double grid = viewBeats > 32.0 ? 1.0 : viewBeats > 8.0 ? 0.25 : 0.0625;
    return juce::jmax (0.0, std::round (beat / grid) * grid);
}

void AudioWaveView::paint (juce::Graphics& g)
{
    g.fillAll (colours::panelDark);
    auto* t = track();
    if (edit == nullptr || t == nullptr)
    {
        g.setColour (colours::dimText);
        g.drawText ("Double-click an audio clip to edit it here.", getLocalBounds(), juce::Justification::centred);
        return;
    }

    const float w = (float) getWidth(), h = (float) getHeight();
    const int rulerH = 18;

    // beat grid + ruler
    const double step = viewBeats > 64.0 ? 4.0 : viewBeats > 16.0 ? 1.0 : 0.25;
    for (double b = std::floor (viewStart / step) * step; b <= viewStart + viewBeats; b += step)
    {
        const bool bar = std::fmod (b, 4.0) < 1.0e-6;
        g.setColour (juce::Colours::white.withAlpha (bar ? 0.14f : 0.05f));
        g.drawVerticalLine ((int) beatToX (b), (float) rulerH, h);
        if (bar)
        {
            g.setColour (colours::dimText);
            g.setFont (juce::Font (juce::FontOptions (10.0f)));
            g.drawText (juce::String ((int) (b / 4.0) + 1), (int) beatToX (b) + 3, 2, 40, 14, juce::Justification::left);
        }
    }

    const auto col = trackColourFor (*t, 0);
    auto lane = getLocalBounds().toFloat().withTrimmedTop ((float) rulerH).reduced (0.0f, 4.0f);

    for (auto* c : t->getClips())
    {
        auto* wave = dynamic_cast<te::WaveAudioClip*> (c);
        if (wave == nullptr) continue;

        const auto pos = wave->getPosition();
        const double sb = beatOf (*edit, pos.getStart()), eb = beatOf (*edit, pos.getEnd());
        if (beatToX (eb) < 0.0f || beatToX (sb) > w) continue;

        juce::Rectangle<float> r (beatToX (sb), lane.getY(), beatToX (eb) - beatToX (sb), lane.getHeight());
        g.setColour (col.withAlpha (0.22f));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (col.withAlpha (0.8f));
        g.drawRoundedRectangle (r, 3.0f, 1.0f);

        if (auto* thumb = getThumb (wave->getOriginalFile()); thumb != nullptr && thumb->getTotalLength() > 0.0)
        {
            const double clipSeconds = pos.time.getLength().inSeconds();
            const double srcBpm = audio::getSourceBpm (*wave);
            double ratio = wave->getSpeedRatio();
            if (wave->getAutoTempo() && srcBpm > 0.0) ratio = projectBpm (*edit) / srcBpm;

            const double srcStart = juce::jmax (0.0, pos.offset.inSeconds());
            const double srcEnd   = juce::jmin (thumb->getTotalLength(), srcStart + clipSeconds * ratio);
            if (srcEnd > srcStart)
            {
                auto area = r.reduced (1.0f, 12.0f).toNearestInt();
                g.setColour (col.brighter (0.4f));
                thumb->drawChannels (g, area, srcStart, srcEnd, juce::Decibels::decibelsToGain ((float) wave->getGainDB()));
            }
        }

        // fades
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        const double fadeIn  = wave->getFadeIn().inSeconds();
        const double fadeOut = wave->getFadeOut().inSeconds();
        if (fadeIn > 0.0)
        {
            const float fx = beatToX (beatOf (*edit, pos.getStart() + te::TimeDuration::fromSeconds (fadeIn)));
            g.drawLine (r.getX(), r.getBottom(), fx, r.getY(), 1.5f);
        }
        if (fadeOut > 0.0)
        {
            const float fx = beatToX (beatOf (*edit, pos.getEnd() - te::TimeDuration::fromSeconds (fadeOut)));
            g.drawLine (fx, r.getY(), r.getRight(), r.getBottom(), 1.5f);
        }

        g.setColour (juce::Colours::white);
        g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
        juce::String title = wave->getName();
        if (wave->getIsReversed()) title << "  [reversed]";
        if (std::abs (wave->getGainDB()) > 0.05) title << "  [" << juce::String (wave->getGainDB(), 1) << " dB]";
        g.drawText (title, r.reduced (6.0f, 2.0f).removeFromTop (12.0f), juce::Justification::left, true);
    }

    if (hasSelection())
    {
        const float x1 = beatToX (selStart), x2 = beatToX (selEnd);
        g.setColour (colours::selection.withAlpha (0.18f));
        g.fillRect (x1, (float) rulerH, x2 - x1, h - rulerH);
        g.setColour (colours::selection);
        g.drawVerticalLine ((int) x1, (float) rulerH, h);
        g.drawVerticalLine ((int) x2, (float) rulerH, h);
    }

    if (tool == EditTool::slice && sliceX >= 0.0f)
    {
        g.setColour (juce::Colours::white);
        g.fillRect (sliceX - 1.0f, (float) rulerH, 2.0f, h - rulerH);
    }

    const float px = beatToX (beatOf (*edit, edit->getTransport().getPosition()));
    g.setColour (juce::Colours::white);
    g.drawVerticalLine ((int) px, 0.0f, h);
}

void AudioWaveView::mouseMove (const juce::MouseEvent& e)
{
    const float old = sliceX;
    sliceX = tool == EditTool::slice ? beatToX (snap (xToBeat ((float) e.x), e.mods)) : -1.0f;
    setMouseCursor (tool == EditTool::slice ? juce::MouseCursor::IBeamCursor
                    : tool == EditTool::zoom ? juce::MouseCursor::PointingHandCursor
                    : tool == EditTool::erase ? juce::MouseCursor::CrosshairCursor
                    : juce::MouseCursor::IBeamCursor);
    if (old != sliceX) repaint();
}

void AudioWaveView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isCtrlDown() || e.mods.isCommandDown())
    {
        if (onZoom) onZoom (w.deltaY > 0, xToBeat ((float) e.x));
        return;
    }
    const float d = std::abs (w.deltaX) > 0.0f ? w.deltaX : w.deltaY;
    if (onScroll) onScroll (-d * viewBeats * 0.5);
}

void AudioWaveView::mouseDown (const juce::MouseEvent& e)
{
    auto* t = track();
    if (edit == nullptr || t == nullptr) return;

    const double beat = snap (xToBeat ((float) e.x), e.mods);
    erasingRange = false;

    if (tool == EditTool::zoom)
    {
        if (onZoom) onZoom (! (e.mods.isAltDown() || e.mods.isPopupMenu()), xToBeat ((float) e.x));
        return;
    }

    if (tool == EditTool::slice)
    {
        edit->getUndoManager().beginNewTransaction();
        for (auto* c : t->getClips())
            if (beat > beatOf (*edit, c->getPosition().getStart()) && beat < beatOf (*edit, c->getPosition().getEnd()))
            {
                tools::splitClip (*c, timeOf (*edit, beat));
                break;
            }
        if (onChanged) onChanged();
        repaint();
        return;
    }

    if (tool == EditTool::erase && e.getNumberOfClicks() == 1)
    {
        // click on a clip without dragging deletes it (handled in mouseUp); dragging clears a range
        erasingRange = true;
    }

    dragAnchor = beat;
    selStart = selEnd = -1.0;
    edit->getTransport().setPosition (timeOf (*edit, beat));
    repaint();
}

void AudioWaveView::mouseDrag (const juce::MouseEvent& e)
{
    if (tool != EditTool::select && tool != EditTool::erase) return;
    const double beat = snap (xToBeat ((float) e.x), e.mods);
    selStart = juce::jmin (dragAnchor, beat);
    selEnd   = juce::jmax (dragAnchor, beat);
    repaint();
}

void AudioWaveView::mouseUp (const juce::MouseEvent& e)
{
    if (tool == EditTool::erase && erasingRange)
    {
        auto* t = track();
        if (t == nullptr) return;

        if (! hasSelection())
        {
            const double beat = xToBeat ((float) e.x);
            edit->getUndoManager().beginNewTransaction();
            for (auto* c : t->getClips())
                if (beat >= beatOf (*edit, c->getPosition().getStart()) && beat < beatOf (*edit, c->getPosition().getEnd()))
                {
                    c->removeFromParent();
                    break;
                }
        }
        if (onChanged) onChanged();   // the panel deletes a dragged range
        repaint();
    }
}

//==============================================================================
// AudioEditorPanel
//==============================================================================
AudioEditorPanel::AudioEditorPanel()
{
    for (auto* b : { &cutButton, &copyButton, &pasteButton, &dupButton, &deleteButton, &fadeInButton, &fadeOutButton,
                     &reverseButton, &normaliseButton, &tempoButton, &zoomInButton, &zoomOutButton, &fitButton })
    {
        b->setColour (juce::TextButton::buttonColourId, colours::panelLight);
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }

    cutButton.setTooltip ("Cut the selected range (Ctrl+X)");
    copyButton.setTooltip ("Copy the selected range (Ctrl+C)");
    pasteButton.setTooltip ("Paste at the playhead (Ctrl+V)");
    dupButton.setTooltip ("Duplicate the selected range right after itself (Ctrl+D)");
    deleteButton.setTooltip ("Delete the selected range (Del)");
    fadeInButton.setTooltip ("Fade in: from the clip start to the end of the selection");
    fadeOutButton.setTooltip ("Fade out: from the start of the selection to the clip end");
    reverseButton.setTooltip ("Reverse the clips in the selection (or all clips)");
    normaliseButton.setTooltip ("Normalise: raise the clip gain so the loudest peak reaches 0 dB");
    tempoButton.setTooltip ("Time-stretch / follow the project tempo");

    cutButton.onClick       = [this] { copySelection(); deleteSelection(); };
    copyButton.onClick      = [this] { copySelection(); };
    pasteButton.onClick     = [this] { if (edit) pasteAt (beatOf (*edit, edit->getTransport().getPosition())); };
    dupButton.onClick       = [this] { if (view.hasSelection()) { copySelection(); pasteAt (view.selEnd); } };
    deleteButton.onClick    = [this] { deleteSelection(); };
    fadeInButton.onClick    = [this] { applyFade (true); };
    fadeOutButton.onClick   = [this] { applyFade (false); };
    reverseButton.onClick   = [this] { forClipsInSelectionOrAll ([] (te::WaveAudioClip& c) { audio::reverse (c); }); };
    normaliseButton.onClick = [this] { forClipsInSelectionOrAll ([] (te::WaveAudioClip& c) { audio::normalise (c); }); };
    tempoButton.onClick     = [this]
    {
        if (auto* t = view.track())
            for (auto* c : t->getClips())
                if (dynamic_cast<te::WaveAudioClip*> (c) != nullptr)
                {
                    const double b = view.hasSelection() ? view.selStart : view.viewStart;
                    if (beatOf (*edit, c->getPosition().getEnd()) > b) { if (onClipTempo) onClipTempo (c->itemID); return; }
                }
    };
    zoomInButton.onClick  = [this] { zoomBy (true,  view.viewStart + view.viewBeats * 0.5); };
    zoomOutButton.onClick = [this] { zoomBy (false, view.viewStart + view.viewBeats * 0.5); };
    fitButton.onClick     = [this] { fitToTrack(); };

    toolBar.onChange = [this] (EditTool t) { setTool (t); };
    addAndMakeVisible (toolBar);

    titleLabel.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    titleLabel.setColour (juce::Label::textColourId, colours::accent);
    hintLabel.setFont (juce::Font (juce::FontOptions (11.5f)));
    hintLabel.setColour (juce::Label::textColourId, colours::dimText);
    addAndMakeVisible (titleLabel);
    addAndMakeVisible (hintLabel);

    view.onZoom   = [this] (bool in, double at) { zoomBy (in, at); };
    view.onScroll = [this] (double d) { view.viewStart = juce::jmax (0.0, view.viewStart + d); updateScroll(); view.repaint(); };
    view.onChanged = [this]
    {
        if (view.tool == EditTool::erase && view.hasSelection()) deleteSelection();
        view.repaint();
    };
    addAndMakeVisible (view);

    hScroll.setAutoHide (false);
    hScroll.addListener (this);
    addAndMakeVisible (hScroll);

    addMouseListener (this, true);
    setTool (EditTool::select);
}

void AudioEditorPanel::mouseDown (const juce::MouseEvent&) { wantsKeys = true; }

void AudioEditorPanel::scrollBarMoved (juce::ScrollBar*, double start)
{
    view.viewStart = start;
    view.repaint();
}

void AudioEditorPanel::status (const juce::String& s) { if (onStatus) onStatus (s); }

void AudioEditorPanel::setTool (EditTool t)
{
    view.tool = t;
    toolBar.setTool (t);
    juce::String hint;
    switch (t)
    {
        case EditTool::select: hint = "Drag to select a range. Click = move the playhead. Ctrl + wheel = zoom, wheel = scroll."; break;
        case EditTool::erase:  hint = "Click a clip to delete it, or drag over a range to clear it."; break;
        case EditTool::slice:  hint = "Click to cut the audio (snaps to the grid, Alt = free)."; break;
        case EditTool::zoom:   hint = "Click = zoom in, Alt-click = zoom out."; break;
        default: break;
    }
    hintLabel.setText (hint, juce::dontSendNotification);
    view.repaint();
}

void AudioEditorPanel::setTrack (te::Edit* e, te::AudioTrack* t, te::Clip* focus)
{
    const bool changed = e != edit || t == nullptr || ! (t->itemID == view.trackID);
    edit = e;
    view.edit = e;
    view.trackID = t != nullptr ? t->itemID : te::EditItemID();
    titleLabel.setText (t != nullptr ? "Audio editor  -  " + t->getName() : juce::String ("Audio editor"), juce::dontSendNotification);

    if (changed)
    {
        view.selStart = view.selEnd = -1.0;
        fitToTrack();
    }

    if (focus != nullptr && e != nullptr)
    {
        const double s = beatOf (*e, focus->getPosition().getStart());
        const double en = beatOf (*e, focus->getPosition().getEnd());
        view.viewStart = juce::jmax (0.0, s - (en - s) * 0.1);
        view.viewBeats = juce::jmax (1.0, (en - s) * 1.2);
        updateScroll();
    }
    view.repaint();
}

void AudioEditorPanel::fitToTrack()
{
    double end = 16.0;
    if (auto* t = view.track())
        for (auto* c : t->getClips())
            end = juce::jmax (end, beatOf (*edit, c->getPosition().getEnd()) + 4.0);
    view.viewStart = 0.0;
    view.viewBeats = end;
    updateScroll();
    view.repaint();
}

void AudioEditorPanel::zoomBy (bool in, double at)
{
    const double factor = in ? 0.66 : 1.5;
    const double newBeats = juce::jlimit (0.5, 1024.0, view.viewBeats * factor);
    view.viewStart = juce::jmax (0.0, at - (at - view.viewStart) * (newBeats / view.viewBeats));
    view.viewBeats = newBeats;
    updateScroll();
    view.repaint();
}

void AudioEditorPanel::updateScroll()
{
    double end = view.viewStart + view.viewBeats;
    if (auto* t = view.track())
        for (auto* c : t->getClips())
            end = juce::jmax (end, beatOf (*edit, c->getPosition().getEnd()) + 8.0);
    hScroll.setRangeLimits (0.0, end, juce::dontSendNotification);
    hScroll.setCurrentRange (view.viewStart, view.viewBeats, juce::dontSendNotification);
}

void AudioEditorPanel::tick()
{
    if (isShowing()) view.repaint();
}

//------------------------------------------------------------------------------
juce::Array<te::WaveAudioClip*> AudioEditorPanel::clipsInSelection (bool splitAtEdges)
{
    juce::Array<te::WaveAudioClip*> out;
    auto* t = view.track();
    if (t == nullptr || edit == nullptr || ! view.hasSelection()) return out;

    if (splitAtEdges)
    {
        for (double cut : { view.selStart, view.selEnd })
        {
            juce::Array<te::Clip*> clips;
            for (auto* c : t->getClips()) clips.add (c);
            for (auto* c : clips)
                if (cut > beatOf (*edit, c->getPosition().getStart()) + 1.0e-4
                    && cut < beatOf (*edit, c->getPosition().getEnd()) - 1.0e-4)
                    tools::splitClip (*c, timeOf (*edit, cut));
        }
    }

    for (auto* c : t->getClips())
        if (auto* w = dynamic_cast<te::WaveAudioClip*> (c))
        {
            const double s = beatOf (*edit, c->getPosition().getStart()), e = beatOf (*edit, c->getPosition().getEnd());
            if (e > view.selStart + 1.0e-4 && s < view.selEnd - 1.0e-4)
                out.add (w);
        }
    return out;
}

void AudioEditorPanel::copySelection()
{
    if (! view.hasSelection()) { status ("Select a range first (drag with the range tool)."); return; }

    clipboard.clear();
    for (auto* w : clipsInSelection (false))
    {
        const auto pos = w->getPosition();
        CopiedPart p;
        p.file = w->getOriginalFile();
        p.clipStart = beatOf (*edit, pos.getStart());
        p.clipEnd   = beatOf (*edit, pos.getEnd());
        p.offsetSeconds = pos.offset.inSeconds();
        p.partStart = juce::jmax (p.clipStart, view.selStart);
        p.partEnd   = juce::jmin (p.clipEnd, view.selEnd);
        p.srcBpm    = audio::getSourceBpm (*w);
        p.gainDb    = w->getGainDB();
        p.autoTempo = w->getAutoTempo();
        p.reversed  = w->getIsReversed();
        clipboard.push_back (p);
    }
    clipboardStart  = view.selStart;
    clipboardLength = view.selEnd - view.selStart;
    status ("Copied " + juce::String ((int) clipboard.size()) + " audio part(s), "
            + juce::String (clipboardLength / 4.0, 2) + " bars.");
}

void AudioEditorPanel::deleteSelection()
{
    if (! view.hasSelection() || edit == nullptr) return;
    edit->getUndoManager().beginNewTransaction();

    auto clips = clipsInSelection (true);
    for (auto* w : clips)
    {
        const double s = beatOf (*edit, w->getPosition().getStart()), e = beatOf (*edit, w->getPosition().getEnd());
        if (s >= view.selStart - 1.0e-4 && e <= view.selEnd + 1.0e-4)
            w->removeFromParent();
    }
    view.repaint();
}

void AudioEditorPanel::pasteAt (double beat)
{
    auto* t = view.track();
    if (t == nullptr || edit == nullptr || clipboard.empty()) { status ("Nothing to paste - copy a range first."); return; }

    edit->getUndoManager().beginNewTransaction();
    const double shift = beat - clipboardStart;

    for (auto& p : clipboard)
    {
        te::ClipPosition pos;
        pos.time   = te::TimeRange (timeOf (*edit, p.clipStart + shift), timeOf (*edit, p.clipEnd + shift));
        pos.offset = te::TimeDuration::fromSeconds (p.offsetSeconds);

        auto nc = t->insertWaveClip (p.file.getFileNameWithoutExtension(), p.file, pos, false);
        if (nc == nullptr) continue;

        audio::setTempoFollow (*nc, p.srcBpm, p.autoTempo);
        nc->setGainDB ((float) p.gainDb);
        nc->setIsReversed (p.reversed);

        if (p.partStart > p.clipStart + 1.0e-4)
            nc->setStart (timeOf (*edit, p.partStart + shift), true, false);
        if (p.partEnd < p.clipEnd - 1.0e-4)
            nc->setEnd (timeOf (*edit, p.partEnd + shift), true);
    }

    view.selStart = beat;
    view.selEnd = beat + clipboardLength;
    view.repaint();
}

void AudioEditorPanel::applyFade (bool fadeIn)
{
    if (! view.hasSelection() || edit == nullptr) { status ("Select the fade range first."); return; }
    edit->getUndoManager().beginNewTransaction();

    for (auto* w : clipsInSelection (false))
    {
        const auto pos = w->getPosition();
        if (fadeIn)
        {
            const auto end = juce::jmin (pos.getEnd(), timeOf (*edit, view.selEnd));
            w->setFadeIn (end - pos.getStart());
        }
        else
        {
            const auto start = juce::jmax (pos.getStart(), timeOf (*edit, view.selStart));
            w->setFadeOut (pos.getEnd() - start);
        }
    }
    view.repaint();
}

void AudioEditorPanel::forClipsInSelectionOrAll (std::function<void (te::WaveAudioClip&)> fn)
{
    auto* t = view.track();
    if (t == nullptr || edit == nullptr) return;
    edit->getUndoManager().beginNewTransaction();

    auto clips = view.hasSelection() ? clipsInSelection (true) : juce::Array<te::WaveAudioClip*>();
    if (! view.hasSelection())
        for (auto* c : t->getClips())
            if (auto* w = dynamic_cast<te::WaveAudioClip*> (c))
                clips.add (w);

    for (auto* w : clips) fn (*w);
    view.repaint();
}

bool AudioEditorPanel::handleKey (const juce::KeyPress& k)
{
    if (! isShowing() || view.track() == nullptr) return false;
    const auto cmd = juce::ModifierKeys::commandModifier;
    const auto ch = juce::CharacterFunctions::toLowerCase (k.getTextCharacter());

    if (k == juce::KeyPress ('c', cmd, 0)) { copyButton.triggerClick();  return true; }
    if (k == juce::KeyPress ('x', cmd, 0)) { cutButton.triggerClick();   return true; }
    if (k == juce::KeyPress ('v', cmd, 0)) { pasteButton.triggerClick(); return true; }
    if (k == juce::KeyPress ('d', cmd, 0)) { dupButton.triggerClick();   return true; }
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { deleteButton.triggerClick(); return true; }
    if (k == juce::KeyPress::escapeKey) { view.selStart = view.selEnd = -1.0; view.repaint(); return true; }

    if (k.getModifiers().isCommandDown() || k.getModifiers().isAltDown()) return false;
    if (ch == '1') { setTool (EditTool::select); return true; }
    if (ch == '4') { setTool (EditTool::erase);  return true; }
    if (ch == '5') { setTool (EditTool::slice);  return true; }
    if (ch == '6') { setTool (EditTool::zoom);   return true; }
    return false;
}

void AudioEditorPanel::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
}

void AudioEditorPanel::resized()
{
    auto r = getLocalBounds();
    auto row = r.removeFromTop (32).reduced (6, 4);
    titleLabel.setBounds (row.removeFromLeft (210));
    toolBar.setBounds (row.removeFromLeft (toolBar.idealWidth (row.getHeight())));
    row.removeFromLeft (10);
    for (auto* b : { &cutButton, &copyButton, &pasteButton, &deleteButton })
        b->setBounds (row.removeFromLeft (52).reduced (1, 0));
    dupButton.setBounds (row.removeFromLeft (74).reduced (1, 0));
    row.removeFromLeft (8);
    for (auto* b : { &fadeInButton, &fadeOutButton, &reverseButton, &normaliseButton, &tempoButton })
        b->setBounds (row.removeFromLeft (72).reduced (1, 0));
    row.removeFromLeft (8);
    fitButton.setBounds (row.removeFromRight (40).reduced (1, 0));
    zoomInButton.setBounds (row.removeFromRight (28).reduced (1, 0));
    zoomOutButton.setBounds (row.removeFromRight (28).reduced (1, 0));
    row.removeFromRight (6);
    hintLabel.setBounds (row);

    hScroll.setBounds (r.removeFromBottom (12));
    view.setBounds (r);
}
