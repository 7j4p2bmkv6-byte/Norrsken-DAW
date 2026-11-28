#include "ArrangeView.h"
#include "Effects.h"

using namespace ldaw;

ArrangeView::ArrangeView()
{
    setWantsKeyboardFocus (false);
    formatManager.registerBasicFormats();
}

double ArrangeView::pixelsPerBeat() const     { return juce::jmax (1, getWidth()) / (double) juce::jmax (1, barsVisible * 4); }
double ArrangeView::xToBeats (float x) const  { return juce::jmax (0.0, x / pixelsPerBeat() + viewStart); }
float  ArrangeView::beatsToX (double b) const { return (float) ((b - viewStart) * pixelsPerBeat()); }

double ArrangeView::snapBeat (double beat, const juce::ModifierKeys& mods) const
{
    if (mods.isAltDown()) return beat;
    const double grid = mods.isShiftDown() ? 0.25 : 1.0;
    return std::round (beat / grid) * grid;
}

int ArrangeView::numTracks() const
{
    int n = 0;
    for (auto& l : lanes) if (! l.isAuto()) ++n;
    return n;
}

int ArrangeView::laneIndexAt (int y) const
{
    for (int i = 0; i < (int) lanes.size(); ++i)
        if (y >= lanes[(size_t) i].y && y < lanes[(size_t) i].y + lanes[(size_t) i].h)
            return i;
    return -1;
}

int ArrangeView::trackIndexAt (int y) const
{
    const int li = laneIndexAt (y);
    if (li >= 0) return lanes[(size_t) li].trackIndex;
    return y < rulerHeight ? 0 : juce::jmax (0, numTracks() - 1);
}

int ArrangeView::laneYForTrack (int trackIndex) const
{
    for (auto& l : lanes)
        if (! l.isAuto() && l.trackIndex == trackIndex)
            return l.y;
    return rulerHeight;
}

te::AudioTrack* ArrangeView::trackForIndex (int trackIndex) const
{
    for (auto& l : lanes)
        if (! l.isAuto() && l.trackIndex == trackIndex)
            return l.track;
    return nullptr;
}

void ArrangeView::select (te::EditItemID id)
{
    selectedClip = id;
    if (onClipSelected) onClipSelected (id);
    repaint();
}

bool ArrangeView::canPlaceOn (te::Clip& c, te::AudioTrack& t) const
{
    const bool audioClip = dynamic_cast<te::WaveAudioClip*> (&c) != nullptr;
    return audioClip == isAudioTrack (t);
}

juce::AudioThumbnail* ArrangeView::getThumb (const juce::File& f)
{
    const auto key = f.getFullPathName();
    auto it = thumbs.find (key);
    if (it != thumbs.end()) return it->second.get();

    auto t = std::make_unique<juce::AudioThumbnail> (512, formatManager, thumbCache);
    t->setSource (new juce::FileInputSource (f));
    auto* raw = t.get();
    thumbs[key] = std::move (t);
    return raw;
}

//==============================================================================
// Markers
//==============================================================================
int ArrangeView::markerNear (float x) const
{
    if (edit == nullptr) return -1;
    auto markers = getMarkers (*edit);
    for (int i = 0; i < (int) markers.size(); ++i)
    {
        const float mx = beatsToX (markers[(size_t) i].beat);
        if (x >= mx - 4.0f && x <= mx + 70.0f)
            return i;
    }
    return -1;
}

void ArrangeView::addMarkerAt (double beat)
{
    if (edit == nullptr) return;
    auto markers = getMarkers (*edit);
    beat = std::round (beat);
    for (auto& m : markers)
        if (std::abs (m.beat - beat) < 0.01) return;

    edit->getUndoManager().beginNewTransaction();
    markers.push_back ({ beat, "Marker " + juce::String ((int) markers.size() + 1) });
    setMarkers (*edit, markers);
    repaint();
}

void ArrangeView::renameMarker (int index)
{
    auto markers = getMarkers (*edit);
    if (! juce::isPositiveAndBelow (index, (int) markers.size())) return;

    auto* aw = new juce::AlertWindow ("Rename marker", {}, juce::MessageBoxIconType::NoIcon);
    aw->addTextEditor ("name", markers[(size_t) index].name, "Name:");
    aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<ArrangeView> safe (this);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe, aw, index] (int r)
    {
        if (safe == nullptr || r != 1 || safe->edit == nullptr) return;
        auto ms = getMarkers (*safe->edit);
        if (! juce::isPositiveAndBelow (index, (int) ms.size())) return;
        safe->edit->getUndoManager().beginNewTransaction();
        ms[(size_t) index].name = aw->getTextEditorContents ("name").trim();
        setMarkers (*safe->edit, ms);
        safe->repaint();
    }), true);
}

void ArrangeView::showRulerMenu (double beat)
{
    const int near = markerNear (beatsToX (beat));
    auto markers = getMarkers (*edit);

    juce::PopupMenu m;
    m.addItem (1, "Add marker at bar " + beatToBarText (std::round (beat)));
    if (near >= 0)
    {
        m.addSeparator();
        m.addSectionHeader (markers[(size_t) near].name);
        m.addItem (2, "Rename marker...");
        m.addItem (3, "Delete marker");
        m.addItem (4, "Loop from this marker to the next");
    }

    juce::Component::SafePointer<ArrangeView> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [safe, beat, near] (int r)
    {
        if (safe == nullptr || safe->edit == nullptr || r == 0) return;
        auto ms = getMarkers (*safe->edit);

        if (r == 1) safe->addMarkerAt (beat);
        else if (r == 2) safe->renameMarker (near);
        else if (r == 3 && juce::isPositiveAndBelow (near, (int) ms.size()))
        {
            safe->edit->getUndoManager().beginNewTransaction();
            ms.erase (ms.begin() + near);
            setMarkers (*safe->edit, ms);
        }
        else if (r == 4 && juce::isPositiveAndBelow (near, (int) ms.size()))
        {
            const double start = ms[(size_t) near].beat;
            const double end = near + 1 < (int) ms.size() ? ms[(size_t) near + 1].beat : start + 16.0;
            if (safe->onSetLoop) safe->onSetLoop (start, juce::jmax (start + 1.0, end));
        }
        safe->repaint();
    });
}

//==============================================================================
float ArrangeView::valueToY (const Lane& l, float v) const
{
    auto range = l.param->getValueRange();
    const float norm = range.getLength() > 0.0f ? (v - range.getStart()) / range.getLength() : 0.5f;
    return (float) l.y + 4.0f + (1.0f - juce::jlimit (0.0f, 1.0f, norm)) * (float) (l.h - 8);
}

float ArrangeView::yToValue (const Lane& l, float y) const
{
    auto range = l.param->getValueRange();
    const float norm = 1.0f - juce::jlimit (0.0f, 1.0f, (y - (float) l.y - 4.0f) / (float) juce::jmax (1, l.h - 8));
    return range.getStart() + norm * range.getLength();
}

int ArrangeView::pointNear (const Lane& l, juce::Point<float> p) const
{
    auto& c = l.param->getCurve();
    for (int i = 0; i < c.getNumPoints(); ++i)
    {
        juce::Point<float> pt (beatsToX (beatOf (*edit, c.getPointTime (i))), valueToY (l, c.getPointValue (i)));
        if (pt.getDistanceFrom (p) < 7.0f)
            return i;
    }
    return -1;
}

void ArrangeView::drawAutomationLane (juce::Graphics& g, const Lane& l)
{
    const float w = (float) getWidth();
    g.setColour (colours::panelDark);
    g.fillRect (0.0f, (float) l.y, w, (float) l.h);
    g.setColour (colours::automation.withAlpha (0.15f));
    g.drawHorizontalLine (l.y + l.h - 1, 0.0f, w);

    auto& c = l.param->getCurve();
    const float current = l.param->getCurrentValue();

    juce::Path path;
    if (c.getNumPoints() == 0)
    {
        const float y = valueToY (l, current);
        path.startNewSubPath (0.0f, y);
        path.lineTo (w, y);
        g.setColour (colours::automation.withAlpha (0.35f));
        g.strokePath (path, juce::PathStrokeType (1.5f));
        g.setColour (colours::dimText);
        g.setFont (juce::Font (juce::FontOptions (11.0f)));
        g.drawText ("Click to add points, or turn on Write and move the control while playing",
                    juce::Rectangle<int> (8, l.y, getWidth() - 16, l.h), juce::Justification::centredLeft);
        return;
    }

    bool first = true;
    for (float x = 0.0f; x <= w; x += 2.0f)
    {
        const float v = ldaw::curve::valueAt (c, timeOf (*edit, xToBeats (x)), current);
        const float y = valueToY (l, v);
        if (first) { path.startNewSubPath (x, y); first = false; }
        else         path.lineTo (x, y);
    }

    juce::Path fill (path);
    fill.lineTo (w, (float) (l.y + l.h));
    fill.lineTo (0.0f, (float) (l.y + l.h));
    fill.closeSubPath();
    g.setColour (colours::automation.withAlpha (0.12f));
    g.fillPath (fill);

    g.setColour (colours::automation);
    g.strokePath (path, juce::PathStrokeType (1.8f));

    for (int i = 0; i < c.getNumPoints(); ++i)
    {
        const float x = beatsToX (beatOf (*edit, c.getPointTime (i)));
        if (x < -6.0f || x > w + 6.0f) continue;
        const float y = valueToY (l, c.getPointValue (i));
        g.setColour (colours::background);
        g.fillEllipse (x - 4.0f, y - 4.0f, 8.0f, 8.0f);
        g.setColour (colours::automation);
        g.drawEllipse (x - 4.0f, y - 4.0f, 8.0f, 8.0f, 1.5f);
    }
}

void ArrangeView::drawAudioClip (juce::Graphics& g, te::WaveAudioClip& clip, juce::Rectangle<float> r)
{
    auto file = clip.getOriginalFile();
    auto* thumb = getThumb (file);
    if (thumb == nullptr || thumb->getTotalLength() <= 0.0) return;

    auto pos = clip.getPosition();
    const double clipSeconds = pos.time.getLength().inSeconds();
    const double srcBpm = audio::getSourceBpm (clip);

    double ratio = clip.getSpeedRatio();
    if (clip.getAutoTempo() && srcBpm > 0.0)
        ratio = projectBpm (*edit) / srcBpm;

    const double srcStart = juce::jmax (0.0, pos.offset.inSeconds());
    const double srcEnd   = juce::jmin (thumb->getTotalLength(), srcStart + clipSeconds * ratio);

    auto area = r.reduced (2.0f).withTrimmedTop (13.0f).toNearestInt();
    if (srcEnd <= srcStart || area.getWidth() < 2) return;

    const double usedSeconds = (srcEnd - srcStart) / juce::jmax (0.0001, ratio);
    area.setWidth ((int) juce::jmin ((double) area.getWidth(), usedSeconds / clipSeconds * area.getWidth()));

    g.setColour (juce::Colours::white.withAlpha (0.8f));
    thumb->drawChannels (g, area, srcStart, srcEnd, juce::Decibels::decibelsToGain ((float) clip.getGainDB()));
}

void ArrangeView::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    if (edit == nullptr) return;

    auto& tc = edit->getTransport();
    const auto w = (float) getWidth();
    const auto h = (float) getHeight();
    const int firstBeat = (int) std::floor (viewStart);
    const int lastBeat  = (int) std::ceil (viewStart + barsVisible * 4.0);

    for (auto& l : lanes)
    {
        if (l.isAuto()) continue;
        g.setColour (l.trackIndex == selectedTrack ? colours::panel.brighter (0.05f)
                                                   : (l.trackIndex % 2 == 0 ? colours::background : colours::background.brighter (0.025f)));
        g.fillRect (0.0f, (float) l.y, w, (float) l.h);
        g.setColour (colours::edge);
        g.drawHorizontalLine (l.y + l.h - 1, 0.0f, w);
    }

    for (auto& l : lanes)
        if (l.isAuto())
            drawAutomationLane (g, l);

    if (tc.looping.get())
    {
        auto lr = tc.getLoopRange();
        const float x1 = beatsToX (beatOf (*edit, lr.getStart()));
        const float x2 = beatsToX (beatOf (*edit, lr.getEnd()));
        g.setColour (colours::accent.withAlpha (0.06f));
        g.fillRect (x1, (float) rulerHeight, x2 - x1, h - rulerHeight);
        g.setColour (colours::accent.withAlpha (0.85f));
        g.fillRect (x1, (float) rulerHeight - 5.0f, x2 - x1, 5.0f);
    }

    for (int beat = firstBeat; beat <= lastBeat; ++beat)
    {
        g.setColour (juce::Colours::white.withAlpha ((beat % 4) == 0 ? 0.12f : 0.04f));
        g.drawVerticalLine ((int) beatsToX (beat), (float) rulerHeight, h);
    }

    g.setColour (colours::panelDark);
    g.fillRect (0.0f, 0.0f, w, (float) rulerHeight - 5.0f);
    g.setFont (juce::Font (juce::FontOptions (11.0f)));
    const int barStep = barsVisible > 48 ? 4 : barsVisible > 24 ? 2 : 1;
    for (int bar = firstBeat / 4; bar * 4 <= lastBeat; ++bar)
    {
        if (bar % barStep != 0) continue;
        const float x = beatsToX (bar * 4);
        g.setColour (colours::dimText);
        g.drawVerticalLine ((int) x, 8.0f, (float) rulerHeight - 5.0f);
        g.drawText (juce::String (bar + 1), (int) x + 4, 2, 40, 16, juce::Justification::left);
    }

    for (auto& m : getMarkers (*edit))
    {
        const float x = beatsToX (m.beat);
        if (x > w || x < -120.0f) continue;
        g.setColour (colours::marker.withAlpha (0.22f));
        g.drawVerticalLine ((int) x, (float) rulerHeight, h);

        g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
        const float tw = juce::jlimit (40.0f, 120.0f, 7.0f * (float) m.name.length() + 10.0f);
        juce::Rectangle<float> flag (x, 1.0f, tw, (float) rulerHeight - 7.0f);
        g.setColour (colours::marker);
        g.fillRoundedRectangle (flag, 2.0f);
        g.setColour (juce::Colour (0xff10202a));
        g.drawText (m.name, flag.reduced (4.0f, 0.0f), juce::Justification::centredLeft, true);
    }

    for (int li = 0; li < (int) lanes.size(); ++li)
    {
        auto& l = lanes[(size_t) li];
        if (l.isAuto()) continue;
        const float laneY = (float) l.y;
        const auto trackCol = trackColourFor (*l.track, l.trackIndex);

        for (auto* clip : l.track->getClips())
        {
            auto pos = clip->getPosition();
            const double sb = beatOf (*edit, pos.getStart());
            const double eb = beatOf (*edit, pos.getEnd());
            if (beatsToX (eb) < 0.0f || beatsToX (sb) > w) continue;

            juce::Rectangle<float> r (beatsToX (sb), laneY + 3.0f,
                                      juce::jmax (3.0f, beatsToX (eb) - beatsToX (sb)), (float) l.h - 7.0f);

            const bool isSel = clip->itemID == selectedClip;
            const bool isBrush = tool == EditTool::paint && clip->itemID == brushClip;
            const bool isDragged = drag.active && drag.moved && ! drag.copy && clip->itemID == drag.clipID;
            auto* wave = dynamic_cast<te::WaveAudioClip*> (clip);
            const auto base = trackCol.withMultipliedSaturation (0.85f).withMultipliedBrightness (0.80f);

            g.setColour (base.withAlpha (isDragged ? 0.35f : 0.75f));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (base.darker (0.3f));
            g.fillRect (r.withHeight (14.0f).reduced (1.0f, 1.0f));
            g.setColour (isSel || isBrush ? juce::Colours::white : base.brighter (0.4f));
            g.drawRoundedRectangle (r, 3.0f, isSel || isBrush ? 2.0f : 1.0f);

            juce::String title = clip->getName();
            if (isBrush) title = "[brush]  " + title;
            if (wave != nullptr && wave->getAutoTempo())
                title << "   [" << juce::String (audio::getSourceBpm (*wave), 1) << " bpm > tempo]";
            if (wave != nullptr && wave->getIsReversed())
                title << "  [rev]";

            g.setColour (juce::Colours::white);
            g.setFont (juce::Font (juce::FontOptions (11.0f)));
            g.drawText (title, r.reduced (4.0f, 1.0f).removeFromTop (13.0f), juce::Justification::left, true);

            if (wave != nullptr)
            {
                drawAudioClip (g, *wave, r);
            }
            else if (auto* mc = dynamic_cast<te::MidiClip*> (clip))
            {
                auto& notes = mc->getSequence().getNotes();
                if (notes.size() > 0)
                {
                    int lo = 127, hi = 0;
                    for (auto* n : notes) { lo = juce::jmin (lo, n->getNoteNumber()); hi = juce::jmax (hi, n->getNoteNumber()); }
                    const int span = juce::jmax (12, hi - lo + 1);
                    auto noteArea = r.reduced (2.0f).withTrimmedTop (13.0f);
                    const float nh = juce::jmax (1.5f, noteArea.getHeight() / (float) span);

                    g.setColour (juce::Colours::white.withAlpha (0.85f));
                    for (auto* n : notes)
                    {
                        const double ns = sb + n->getStartBeat().inBeats();
                        if (ns >= eb) continue;
                        const double nl = juce::jmin (n->getLengthBeats().inBeats(), eb - ns);
                        const float ny = noteArea.getBottom() - (float) (n->getNoteNumber() - lo + 1) * nh;
                        g.fillRect (beatsToX (ns), ny, juce::jmax (1.5f, (float) (nl * pixelsPerBeat()) - 1.0f), nh);
                    }
                }
            }

            if (isSel && tool == EditTool::select)
            {
                g.setColour (juce::Colours::white);
                g.fillRect (r.getRight() - 4.0f, r.getY() + 4.0f, 3.0f, r.getHeight() - 8.0f);
            }

            if (tool == EditTool::slice && li == sliceLane && sliceBeat > sb && sliceBeat < eb)
            {
                const float x = beatsToX (sliceBeat);
                g.setColour (juce::Colours::white);
                g.fillRect (x - 1.0f, r.getY() - 2.0f, 2.0f, r.getHeight() + 4.0f);
            }
        }
    }

    if (drag.active && drag.moved)
    {
        const double s = drag.resize ? drag.start0 : drag.newStart;
        const double e = drag.resize ? drag.newEnd : drag.newStart + (drag.end0 - drag.start0);
        const int    t = drag.resize ? drag.track0 : drag.newTrack;
        juce::Rectangle<float> ghost (beatsToX (s), (float) laneYForTrack (t) + 3.0f,
                                      beatsToX (e) - beatsToX (s), (float) rowHeight - 7.0f);
        g.setColour (colours::accent.withAlpha (0.25f));
        g.fillRoundedRectangle (ghost, 3.0f);
        g.setColour (colours::accent);
        g.drawRoundedRectangle (ghost, 3.0f, 2.0f);
        if (drag.copy)
            g.drawText ("+ copy", ghost.reduced (4.0f), juce::Justification::bottomRight, false);
    }

    // browser drop preview: highlight the target track, or a "new track" bar below the last track
    if (dropHighlightY >= 0)
    {
        juce::Rectangle<int> target;
        if (dropTrack >= 0)
        {
            const int y = laneYForTrack (dropTrack);
            target = { 0, y, getWidth(), rowHeight };
        }
        else
        {
            int bottom = rulerHeight;
            for (auto& l : lanes) bottom = juce::jmax (bottom, l.y + l.h);
            target = { 0, bottom, getWidth(), rowHeight };
        }
        g.setColour (colours::accent.withAlpha (0.18f));
        g.fillRect (target);
        g.setColour (colours::accent);
        g.drawRect (target, 2);
        g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
        g.drawText (dropLabel, target.reduced (10, 0), juce::Justification::centredLeft, true);
    }

    if (lanes.empty() && dropHighlightY < 0)
    {
        g.setColour (colours::dimText);
        g.setFont (juce::Font (juce::FontOptions (15.0f)));
        g.drawFittedText ("Empty project.\nDrag an instrument, a sample or a template from the browser here,\n"
                          "or use Track > Add track.",
                          getLocalBounds().withTrimmedTop (rulerHeight + 40).withHeight (90), juce::Justification::centred, 3);
    }

    const float px = beatsToX (beatOf (*edit, tc.getPosition()));
    g.setColour (tc.isRecording() ? colours::record : juce::Colours::white);
    g.drawVerticalLine ((int) px, 0.0f, h);
}

//==============================================================================
te::Clip* ArrangeView::clipAt (juce::Point<int> p, int& trackIndex) const
{
    trackIndex = -1;
    const int li = laneIndexAt (p.y);
    if (edit == nullptr || li < 0) return nullptr;

    auto& l = lanes[(size_t) li];
    trackIndex = l.trackIndex;
    if (l.isAuto()) return nullptr;

    const double beat = xToBeats ((float) p.x);
    for (auto* clip : l.track->getClips())
    {
        auto pos = clip->getPosition();
        if (beat >= beatOf (*edit, pos.getStart()) && beat < beatOf (*edit, pos.getEnd()))
            return clip;
    }
    return nullptr;
}

void ArrangeView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isCtrlDown() || e.mods.isCommandDown())
    {
        if (onZoom) onZoom (w.deltaY > 0 ? 0.8 : 1.25, xToBeats ((float) e.x));
        return;
    }
    if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
    {
        const float d = std::abs (w.deltaX) > 0.0f ? w.deltaX : w.deltaY;
        if (onScroll) onScroll (-d * barsVisible * 2.0);
        return;
    }
    juce::Component::mouseWheelMove (e, w);
}

void ArrangeView::mouseMove (const juce::MouseEvent& e)
{
    const int oldLane = sliceLane;
    const double oldBeat = sliceBeat;
    sliceLane = -1; sliceBeat = -1.0;

    if (e.y < rulerHeight)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    else
    {
        const int li = laneIndexAt (e.y);
        if (li >= 0 && lanes[(size_t) li].isAuto())
        {
            setMouseCursor (pointNear (lanes[(size_t) li], e.position) >= 0 ? juce::MouseCursor::DraggingHandCursor
                                                                             : juce::MouseCursor::CrosshairCursor);
        }
        else
        {
            int ti = 0;
            auto* c = clipAt (e.getPosition(), ti);

            switch (tool)
            {
                case EditTool::erase: setMouseCursor (juce::MouseCursor::CrosshairCursor); break;
                case EditTool::paint: setMouseCursor (juce::MouseCursor::CopyingCursor); break;
                case EditTool::zoom:  setMouseCursor (juce::MouseCursor::PointingHandCursor); break;
                case EditTool::slice:
                    setMouseCursor (c != nullptr ? juce::MouseCursor::IBeamCursor : juce::MouseCursor::NormalCursor);
                    if (c != nullptr) { sliceLane = li; sliceBeat = snapBeat (xToBeats ((float) e.x), e.mods); }
                    break;
                case EditTool::draw:
                    if (c == nullptr) { setMouseCursor (juce::MouseCursor::CrosshairCursor); break; }
                    [[fallthrough]];
                case EditTool::select:
                    if (c != nullptr)
                    {
                        const float right = beatsToX (beatOf (*edit, c->getPosition().getEnd()));
                        setMouseCursor (e.x > right - 7 ? juce::MouseCursor::LeftRightResizeCursor
                                                        : juce::MouseCursor::DraggingHandCursor);
                    }
                    else
                    {
                        setMouseCursor (juce::MouseCursor::NormalCursor);
                    }
                    break;
            }
        }
    }

    if (oldLane != sliceLane || oldBeat != sliceBeat)
        repaint();
}

void ArrangeView::mouseExit (const juce::MouseEvent&)
{
    if (sliceLane >= 0) { sliceLane = -1; repaint(); }
}

void ArrangeView::eraseAt (juce::Point<int> p)
{
    int ti = 0;
    if (auto* c = clipAt (p, ti))
    {
        if (c->itemID == selectedClip) select ({});
        if (c->itemID == brushClip) brushClip = {};
        c->removeFromParent();
        if (onClipsChanged) onClipsChanged();
    }
}

void ArrangeView::paintTo (double beat)
{
    auto* brush = te::findClipForID (*edit, brushClip);
    auto* track = trackForIndex (ts.paintTrack);
    if (brush == nullptr || track == nullptr || ! canPlaceOn (*brush, *track)) return;

    const int last = (int) std::floor ((beat - ts.paintStart) / ts.paintLen);
    for (int k = 0; k <= last; ++k)
    {
        if (! ts.painted.insert (k).second) continue;

        const double at = ts.paintStart + k * ts.paintLen;
        bool occupied = false;
        for (auto* c : track->getClips())
        {
            const double cs = beatOf (*edit, c->getPosition().getStart());
            const double ce = beatOf (*edit, c->getPosition().getEnd());
            if (at < ce - 1e-3 && at + ts.paintLen > cs + 1e-3) { occupied = true; break; }
        }
        if (! occupied)
            audio::copyClipTo (*brush, *track, timeOf (*edit, at));
    }
    if (onClipsChanged) onClipsChanged();
}

void ArrangeView::mouseDown (const juce::MouseEvent& e)
{
    drag = {};
    ts.erasing = ts.drawing = ts.painting = false;
    ts.painted.clear();
    autoLane = autoPoint = -1;
    if (edit == nullptr) return;

    if (e.y < rulerHeight)
    {
        double beat = xToBeats ((float) e.x);

        if (e.mods.isPopupMenu())
        {
            showRulerMenu (beat);
            return;
        }

        const int m = markerNear ((float) e.x);
        if (m >= 0 && e.y < rulerHeight - 5)
            beat = getMarkers (*edit)[(size_t) m].beat;
        else if (! e.mods.isShiftDown())
            beat = std::floor (beat + 0.5);

        edit->getTransport().setPosition (timeOf (*edit, beat));
        repaint();
        return;
    }

    if (tool == EditTool::zoom)
    {
        if (onZoom) onZoom (e.mods.isAltDown() || e.mods.isPopupMenu() ? 2.0 : 0.5, xToBeats ((float) e.x));
        return;
    }

    const int li = laneIndexAt (e.y);

    if (li >= 0 && lanes[(size_t) li].isAuto())
    {
        auto& l = lanes[(size_t) li];
        if (onLaneClicked) onLaneClicked (l.trackIndex);

        auto& c = l.param->getCurve();
        auto* um = &edit->getUndoManager();
        edit->getUndoManager().beginNewTransaction();

        const int near = pointNear (l, e.position);
        if (e.mods.isPopupMenu() || tool == EditTool::erase)
        {
            if (near >= 0) ldaw::curve::removePoint (c, near, um);
            repaint();
            return;
        }

        autoLane = li;
        if (near >= 0)
        {
            autoPoint = near;
        }
        else
        {
            double beat = xToBeats ((float) e.x);
            if (! e.mods.isAltDown()) beat = std::round (beat * 4.0) / 4.0;
            autoPoint = ldaw::curve::addPoint (c, timeOf (*edit, beat), yToValue (l, (float) e.y), um);
        }
        repaint();
        return;
    }

    int trackIndex = 0;
    auto* clip = clipAt (e.getPosition(), trackIndex);

    if (onLaneClicked && trackIndex >= 0)
        onLaneClicked (trackIndex);

    if (e.mods.isPopupMenu())
    {
        if (clip != nullptr)
        {
            select (clip->itemID);
            showClipMenu (clip->itemID);
        }
        return;
    }

    const double beat = xToBeats ((float) e.x);
    edit->getUndoManager().beginNewTransaction();

    switch (tool)
    {
        case EditTool::erase:
            ts.erasing = true;
            eraseAt (e.getPosition());
            return;

        case EditTool::slice:
            if (clip != nullptr)
            {
                const double at = snapBeat (beat, e.mods);
                if (auto* right = tools::splitClip (*clip, timeOf (*edit, at)))
                    select (right->itemID);
                if (onClipsChanged) onClipsChanged();
            }
            return;

        case EditTool::paint:
            if (clip != nullptr)
            {
                brushClip = clip->itemID;
                select (clip->itemID);
                return;
            }
            if (auto* brush = te::findClipForID (*edit, brushClip))
            {
                auto pos = brush->getPosition();
                ts.paintLen = juce::jmax (0.25, beatOf (*edit, pos.getEnd()) - beatOf (*edit, pos.getStart()));
                ts.paintStart = std::floor (beat);
                ts.paintTrack = trackIndex;
                ts.painting = true;
                paintTo (beat);
            }
            return;

        case EditTool::draw:
            if (clip == nullptr && trackIndex >= 0)
            {
                auto* track = trackForIndex (trackIndex);
                if (track == nullptr) return;

                const double start = std::floor (beat);
                if (isAudioTrack (*track))
                {
                    if (onImportAt) onImportAt (trackIndex, start);
                    return;
                }

                if (auto nc = track->insertMIDIClip (te::TimeRange (timeOf (*edit, start), timeOf (*edit, start + 4.0)), nullptr))
                {
                    nc->setName ("Clip");
                    ts.drawing = true;
                    ts.drawClip = nc->itemID;
                    ts.drawStart = start;
                    select (nc->itemID);
                    if (onClipsChanged) onClipsChanged();
                }
                return;
            }
            break;

        case EditTool::select:
        case EditTool::zoom:
            break;
    }

    if (clip == nullptr)
    {
        select ({});
        return;
    }

    select (clip->itemID);

    drag.active   = true;
    drag.clipID   = clip->itemID;
    drag.track0   = drag.newTrack = trackIndex;
    drag.start0   = drag.newStart = beatOf (*edit, clip->getPosition().getStart());
    drag.end0     = drag.newEnd   = beatOf (*edit, clip->getPosition().getEnd());
    drag.downBeat = beat;
    drag.resize   = e.x > beatsToX (drag.end0) - 7;
}

void ArrangeView::mouseDrag (const juce::MouseEvent& e)
{
    if (autoLane >= 0 && autoPoint >= 0 && autoLane < (int) lanes.size())
    {
        auto& l = lanes[(size_t) autoLane];
        auto& c = l.param->getCurve();
        double beat = xToBeats ((float) e.x);
        if (! e.mods.isAltDown()) beat = std::round (beat * 4.0) / 4.0;
        const float y = juce::jlimit ((float) l.y, (float) (l.y + l.h), (float) e.y);
        autoPoint = ldaw::curve::movePoint (c, autoPoint, timeOf (*edit, beat), yToValue (l, y), &edit->getUndoManager());
        repaint();
        return;
    }

    if (ts.erasing)  { eraseAt (e.getPosition()); return; }
    if (ts.painting) { paintTo (xToBeats ((float) e.x)); repaint(); return; }

    if (ts.drawing)
    {
        if (auto* c = te::findClipForID (*edit, ts.drawClip))
        {
            const double grid = e.mods.isShiftDown() ? 0.25 : 1.0;
            const double end = juce::jmax (ts.drawStart + grid, std::ceil (xToBeats ((float) e.x) / grid) * grid);
            c->setEnd (timeOf (*edit, end), true);
            repaint();
        }
        return;
    }

    if (! drag.active) return;

    drag.moved = drag.moved || e.getDistanceFromDragStart() > 3;
    if (! drag.moved) return;

    const double snap  = e.mods.isShiftDown() ? 0.25 : 1.0;
    const double delta = std::round ((xToBeats ((float) e.x) - drag.downBeat) / snap) * snap;

    if (drag.resize)
    {
        drag.newEnd = juce::jmax (drag.start0 + 0.25, drag.end0 + delta);
    }
    else
    {
        drag.newStart = juce::jmax (0.0, drag.start0 + delta);
        drag.newTrack = trackIndexAt (e.y);
        drag.copy     = e.mods.isCtrlDown() || e.mods.isAltDown();
    }
    repaint();
}

void ArrangeView::mouseUp (const juce::MouseEvent&)
{
    if (drag.active && drag.moved)
        applyDrag();

    drag = {};
    ts.erasing = ts.drawing = ts.painting = false;
    ts.painted.clear();
    autoLane = autoPoint = -1;
    repaint();
}

void ArrangeView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (edit == nullptr) return;

    if (e.y < rulerHeight)
    {
        const int m = markerNear ((float) e.x);
        if (m >= 0) renameMarker (m);
        else        addMarkerAt (xToBeats ((float) e.x));
        return;
    }

    if (tool != EditTool::select && tool != EditTool::draw) return;

    const int li = laneIndexAt (e.y);
    if (li < 0 || lanes[(size_t) li].isAuto()) return;

    int trackIndex = 0;
    if (auto* clip = clipAt (e.getPosition(), trackIndex))
    {
        if (onOpenEditor)
            onOpenEditor (clip->itemID, dynamic_cast<te::WaveAudioClip*> (clip) != nullptr ? 3 : 0);
        return;
    }

    if (tool == EditTool::draw) return;

    auto& l = lanes[(size_t) li];
    const double startBeat = std::floor (xToBeats ((float) e.x) / 4.0) * 4.0;

    if (isAudioTrack (*l.track))
    {
        if (onImportAt) onImportAt (l.trackIndex, startBeat);
        return;
    }

    edit->getUndoManager().beginNewTransaction();
    if (auto nc = l.track->insertMIDIClip (te::TimeRange (timeOf (*edit, startBeat), timeOf (*edit, startBeat + 4.0)), nullptr))
    {
        nc->setName ("Clip");
        select (nc->itemID);
        if (onClipsChanged) onClipsChanged();
        if (onOpenEditor) onOpenEditor (nc->itemID, 0);
    }
}

//==============================================================================
// Drag and drop
//==============================================================================
bool ArrangeView::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (audio::isAudioFile (juce::File (f)))
            return true;
    return false;
}

void ArrangeView::filesDropped (const juce::StringArray& files, int x, int y)
{
    juce::Array<juce::File> list;
    for (auto& f : files)
        if (audio::isAudioFile (juce::File (f)))
            list.add (juce::File (f));

    const int li = laneIndexAt (y);
    const int trackIndex = li >= 0 ? lanes[(size_t) li].trackIndex : -1;
    const double beat = std::floor (xToBeats ((float) x));

    if (onFilesDropped && ! list.isEmpty())
        onFilesDropped (list, trackIndex, beat);
}

bool ArrangeView::isInterestedInDragSource (const SourceDetails& d)
{
    return d.description.toString().startsWith ("nsk|");
}

// Where a browser item will go. Instruments always create a new track -
// except on an empty instrument track, or with Ctrl held (= replace the instrument).
int ArrangeView::dropTargetFor (const juce::String& description, int y, juce::String& label) const
{
    const auto kind = description.fromFirstOccurrenceOf ("|", false, false).upToFirstOccurrenceOf ("|", false, false);
    const int li = laneIndexAt (y);
    const int trackIndex = li >= 0 ? lanes[(size_t) li].trackIndex : -1;
    auto* track = trackForIndex (trackIndex);
    const bool ctrl = juce::ModifierKeys::currentModifiers.isCtrlDown() || juce::ModifierKeys::currentModifiers.isCommandDown();

    if (kind == "inst")
    {
        const bool instTrack = track != nullptr && ! isAudioTrack (*track) && ! isMidiTrack (*track);
        if (instTrack && (ctrl || fx::getInstrument (track->pluginList) == nullptr))
        {
            label = "Load instrument on " + track->getName();
            return trackIndex;
        }
        label = "+ New instrument track   (hold Ctrl to replace the instrument on a track)";
        return -1;
    }

    if (kind == "tmpl") { label = "New project from this template"; return -1; }

    if (kind == "sample")
    {
        if (track != nullptr && isAudioTrack (*track)) { label = "Import to " + track->getName(); return trackIndex; }
        label = "+ New audio track";
        return -1;
    }

    if (kind == "mfx")
    {
        if (track != nullptr && ! isAudioTrack (*track)) { label = "Add MIDI FX to " + track->getName(); return trackIndex; }
        label = "+ New instrument track with this MIDI FX";
        return -1;
    }

    // audio effects
    if (track != nullptr) { label = "Add effect to " + track->getName(); return trackIndex; }
    label = "Add effect to the selected track";
    return -2;
}

void ArrangeView::itemDragMove (const SourceDetails& d)
{
    dropHighlightY = d.localPosition.y;
    dropTrack = dropTargetFor (d.description.toString(), d.localPosition.y, dropLabel);
    repaint();
}

void ArrangeView::itemDragExit (const SourceDetails&)
{
    dropHighlightY = -1;
    repaint();
}

void ArrangeView::itemDropped (const SourceDetails& d)
{
    dropHighlightY = -1;
    juce::String label;
    const auto description = d.description.toString();
    int trackIndex = dropTargetFor (description, d.localPosition.y, label);
    if (trackIndex == -2) trackIndex = selectedTrack;
    const double beat = std::floor (xToBeats ((float) d.localPosition.x));

    if (onBrowserDrop)
        onBrowserDrop (description, trackIndex, beat);
    repaint();
}

//==============================================================================
void ArrangeView::applyDrag()
{
    auto* clip = te::findClipForID (*edit, drag.clipID);
    if (clip == nullptr) return;

    edit->getUndoManager().beginNewTransaction();

    if (drag.resize)
    {
        clip->setEnd (timeOf (*edit, drag.newEnd), true);
    }
    else
    {
        auto tracks = getMusicTracks (*edit);
        auto newStart = timeOf (*edit, drag.newStart);

        if (drag.copy || drag.newTrack != drag.track0)
        {
            if (juce::isPositiveAndBelow (drag.newTrack, tracks.size()))
            {
                if (auto* nc = audio::copyClipTo (*clip, *tracks[drag.newTrack], newStart))
                {
                    if (! drag.copy)
                        clip->removeFromParent();
                    select (nc->itemID);
                }
            }
        }
        else
        {
            clip->setStart (newStart, false, true);
        }
    }

    if (onClipsChanged) onClipsChanged();
}

void ArrangeView::deleteSelectedClip()
{
    if (edit == nullptr) return;
    if (auto* clip = te::findClipForID (*edit, selectedClip))
    {
        edit->getUndoManager().beginNewTransaction();
        clip->removeFromParent();
        select ({});
        if (onClipsChanged) onClipsChanged();
    }
}

void ArrangeView::duplicateSelectedClip()
{
    if (edit == nullptr) return;
    auto* clip = te::findClipForID (*edit, selectedClip);
    if (clip == nullptr) return;

    if (auto* track = dynamic_cast<te::AudioTrack*> (clip->getTrack()))
    {
        edit->getUndoManager().beginNewTransaction();
        if (auto* nc = audio::copyClipTo (*clip, *track, clip->getPosition().getEnd()))
            select (nc->itemID);
        if (onClipsChanged) onClipsChanged();
    }
}

void ArrangeView::showClipMenu (te::EditItemID id)
{
    auto* clip = te::findClipForID (*edit, id);
    if (clip == nullptr) return;
    const bool isAudio = dynamic_cast<te::WaveAudioClip*> (clip) != nullptr;

    juce::PopupMenu m;
    if (isAudio)
    {
        m.addItem (8, "Open in audio editor");
        m.addItem (5, "Tempo / time-stretch...");
        m.addItem (9, "Reverse");
        m.addItem (10, "Normalise");
    }
    else
    {
        m.addItem (1, "Open in piano roll");
        m.addItem (2, "Open in drum editor");
        m.addItem (11, "Quantize...");
    }
    m.addSeparator();
    m.addItem (3, "Duplicate   (Ctrl+D)");
    m.addItem (7, "Use as copy brush");
    m.addItem (4, "Delete      (Del)");
    m.addItem (6, "Loop this clip");

    m.showMenuAsync (juce::PopupMenu::Options(),
                     [safe = juce::Component::SafePointer<ArrangeView> (this), id] (int r)
    {
        if (safe == nullptr || safe->edit == nullptr) return;
        auto* c = te::findClipForID (*safe->edit, id);
        if (c == nullptr) return;
        safe->selectedClip = id;

        if (r == 1 && safe->onOpenEditor) safe->onOpenEditor (id, 1);
        if (r == 2 && safe->onOpenEditor) safe->onOpenEditor (id, 2);
        if (r == 8 && safe->onOpenEditor) safe->onOpenEditor (id, 3);
        if (r == 3) safe->duplicateSelectedClip();
        if (r == 4) safe->deleteSelectedClip();
        if (r == 5 && safe->onClipTempo) safe->onClipTempo (id);
        if (r == 7) { safe->brushClip = id; safe->repaint(); }
        if (r == 6 && safe->onSetLoop)
            safe->onSetLoop (beatOf (*safe->edit, c->getPosition().getStart()), beatOf (*safe->edit, c->getPosition().getEnd()));
        if (r == 9)
            if (auto* w = dynamic_cast<te::WaveAudioClip*> (c)) { safe->edit->getUndoManager().beginNewTransaction(); audio::reverse (*w); }
        if (r == 10)
            if (auto* w = dynamic_cast<te::WaveAudioClip*> (c)) { safe->edit->getUndoManager().beginNewTransaction(); audio::normalise (*w); }
        if (r == 11)
            if (auto* mc = dynamic_cast<te::MidiClip*> (c))
                tools::showQuantizeMenu (*mc, nullptr, [safe] { if (safe != nullptr) safe->repaint(); });
        safe->repaint();
    });
}
