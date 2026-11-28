#include "Tools.h"
#include "AudioTracks.h"

//==============================================================================
// Routing (buses)
//==============================================================================
namespace ldaw::routing
{
    te::AudioTrack* outputBus (te::AudioTrack& t)
    {
        return t.getOutput().getDestinationTrack();
    }

    void setOutput (te::AudioTrack& t, te::AudioTrack* bus)
    {
        if (bus == &t) return;
        if (bus != nullptr) t.getOutput().setOutputToTrack (bus);
        else                t.getOutput().setOutputToDefaultDevice (false);
    }

    juce::String outputName (te::AudioTrack& t)
    {
        if (auto* b = outputBus (t))
            return b->getName();
        return "Master";
    }

    te::AudioTrack* createBus (te::Edit& edit, const juce::String& name)
    {
        te::Track* preceding = nullptr;
        for (auto* t : te::getAudioTracks (edit))
            if (! isReturnTrack (*t))
                preceding = t;

        auto t = edit.insertNewAudioTrack (te::TrackInsertPoint (nullptr, preceding), nullptr);
        if (t == nullptr) return nullptr;

        t->state.setProperty (busProp, true, nullptr);
        t->setName (name);
        return t.get();
    }

    void deleteBus (te::Edit& edit, te::AudioTrack& bus)
    {
        edit.getUndoManager().beginNewTransaction();

        for (auto* t : te::getAudioTracks (edit))
            if (t != &bus && outputBus (*t) == &bus)
                setOutput (*t, nullptr);

        edit.deleteTrack (&bus);
    }

    void showOutputMenu (te::Edit& edit, te::AudioTrack& track, juce::Component* target, std::function<void()> onDone)
    {
        auto buses = getLdawBuses (edit);
        auto* current = outputBus (track);

        juce::PopupMenu m;
        m.addSectionHeader ("Output of " + track.getName());
        m.addItem (1, "Master", true, current == nullptr);
        for (int i = 0; i < buses.size(); ++i)
            if (buses[i] != &track)
                m.addItem (100 + i, buses[i]->getName(), true, buses[i] == current);
        m.addSeparator();
        m.addItem (2, "New bus...");

        te::Edit* e = &edit;
        const auto trackID = track.itemID;
        auto opts = target != nullptr ? juce::PopupMenu::Options().withTargetComponent (target) : juce::PopupMenu::Options();

        m.showMenuAsync (opts, [e, trackID, buses, onDone] (int r)
        {
            if (r == 0) return;

            te::AudioTrack* t = nullptr;
            for (auto* a : te::getAudioTracks (*e))
                if (a->itemID == trackID) t = a;
            if (t == nullptr) return;

            e->getUndoManager().beginNewTransaction();

            if (r == 1)
                setOutput (*t, nullptr);
            else if (r >= 100 && r - 100 < buses.size())
                setOutput (*t, buses[r - 100]);
            else if (r == 2)
                if (auto* b = createBus (*e, "Bus " + juce::String (getLdawBuses (*e).size() + 1)))
                    setOutput (*t, b);

            if (onDone) onDone();
        });
    }
}

//==============================================================================
// Tools
//==============================================================================
namespace ldaw::tools
{
    template <typename E>
    static void applyCountIn (E& e, bool on)
    {
        if constexpr (requires { e.setCountInMode (E::CountIn::oneBar); })
            e.setCountInMode (on ? E::CountIn::oneBar : E::CountIn::none);
    }

    void setCountIn (te::Edit& edit, bool on)
    {
        edit.state.setProperty (countInProp, on, nullptr);
        applyCountIn (edit, on);
    }

    bool getCountIn (te::Edit& edit)
    {
        return (bool) edit.state.getProperty (countInProp, false);
    }

    static double songEndBeats (te::Edit& edit)
    {
        double end = 0.0;
        for (auto* t : te::getAudioTracks (edit))
            for (auto* c : t->getClips())
                end = juce::jmax (end, beatOf (edit, c->getPosition().getEnd()));
        return end;
    }

    static bool renderTracks (te::Edit& e, const juce::File& file, te::TimeRange range, const juce::Array<te::Track*>& which)
    {
        auto all = te::getAllTracks (e);
        juce::BigInteger tracks;

        if (which.isEmpty())
        {
            tracks.setRange (0, all.size(), true);
        }
        else
        {
            for (auto* t : which)
            {
                const int i = all.indexOf (t);
                if (i >= 0) tracks.setBit (i);
            }
        }

        file.deleteFile();
        return te::Renderer::renderToFile ("Export", file, e, range, tracks, true, false, {}, false)
               && file.existsAsFile();
    }

    static void exportStems (te::Edit* e, te::TimeRange range, const juce::File& folder,
                             std::function<void (const juce::String&)> status)
    {
        int ok = 0, total = 0;
        auto returns = getReturnTracks (*e);

        for (auto* t : getMusicTracks (*e))
        {
            if (isMidiTrack (*t) || t->getClips().isEmpty()) continue;
            ++total;

            juce::Array<te::Track*> which;
            which.add (t);
            if (auto* bus = routing::outputBus (*t)) which.add (bus);
            for (auto* r : returns) which.add (r);

            auto name = juce::File::createLegalFileName (juce::String (total).paddedLeft ('0', 2) + " " + t->getName());
            if (renderTracks (*e, folder.getChildFile (name + ".wav"), range, which))
                ++ok;
        }

        if (status)
            status ("Exported " + juce::String (ok) + " of " + juce::String (total) + " stems to " + folder.getFullPathName());
    }

    void showExportDialog (te::Edit& edit, std::function<void (const juce::String&)> status)
    {
        const double endBeat = songEndBeats (edit);
        const auto loop = edit.getTransport().getLoopRange();

        auto* aw = new juce::AlertWindow ("Export audio",
                                          "Renders the mix (tracks, effects and sends) to WAV.\n"
                                          "Song length: " + juce::String (endBeat / 4.0, 1) + " bars.",
                                          juce::MessageBoxIconType::NoIcon);
        aw->addComboBox ("what",  { "Mix - whole song", "Mix - loop range only", "Stems - one WAV per track (whole song)" }, "What to export:");
        aw->addComboBox ("tail",  { "Add 2 s tail (reverb / delay ring-out)", "No tail" }, "Ending:");
        aw->addButton ("Export...", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

        te::Edit* e = &edit;
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([e, aw, endBeat, loop, status] (int result)
        {
            if (result != 1) return;

            const int what     = aw->getComboBoxComponent ("what")->getSelectedItemIndex();
            const bool addTail = aw->getComboBoxComponent ("tail")->getSelectedItemIndex() == 0;

            te::TimeRange range = what == 1 ? loop
                                            : te::TimeRange (te::TimePosition(), timeOf (*e, juce::jmax (4.0, endBeat)));
            if (addTail)
                range = te::TimeRange (range.getStart(), range.getEnd() + te::TimeDuration::fromSeconds (2.0));

            const auto music = juce::File::getSpecialLocation (juce::File::userMusicDirectory);

            if (what == 2)
            {
                auto chooser = std::make_shared<juce::FileChooser> ("Choose a folder for the stems", music);
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                      [e, range, status, chooser] (const juce::FileChooser& fc)
                {
                    auto folder = fc.getResult();
                    if (! folder.isDirectory()) return;
                    e->getTransport().stop (false, true);
                    if (status) status ("Exporting stems ...");
                    exportStems (e, range, folder, status);
                    e->getTransport().ensureContextAllocated();
                });
                return;
            }

            auto chooser = std::make_shared<juce::FileChooser> ("Export WAV", music.getNonexistentChildFile ("Norrsken mix", ".wav"), "*.wav");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                    | juce::FileBrowserComponent::warnAboutOverwriting,
                                  [e, range, status, chooser] (const juce::FileChooser& fc)
            {
                auto file = fc.getResult();
                if (file == juce::File()) return;
                file = file.withFileExtension ("wav");

                e->getTransport().stop (false, true);
                if (status) status ("Exporting " + file.getFileName() + " ...");

                const bool ok = renderTracks (*e, file, range, {});

                if (status)
                    status (ok ? "Exported " + file.getFullPathName()
                               : "Export failed - check that the folder is writable.");

                e->getTransport().ensureContextAllocated();
            });
        }), true);
    }

    //--------------------------------------------------------------------------
    te::Clip* splitClip (te::Clip& clip, te::TimePosition at)
    {
        auto& e = clip.edit;
        auto* track = dynamic_cast<te::AudioTrack*> (clip.getTrack());
        if (track == nullptr) return nullptr;

        const auto pos = clip.getPosition();
        if (at <= pos.getStart() || at >= pos.getEnd()) return nullptr;

        auto* um = &e.getUndoManager();

        if (auto* mc = dynamic_cast<te::MidiClip*> (&clip))
        {
            const double startBeat = beatOf (e, pos.getStart());
            const double rel = beatOf (e, at) - startBeat;

            auto nc = track->insertMIDIClip (te::TimeRange (at, pos.getEnd()), nullptr);
            if (nc == nullptr) return nullptr;
            nc->setName (mc->getName());

            juce::Array<te::MidiNote*> toRemove;
            for (auto* n : mc->getSequence().getNotes())
            {
                const double ns = n->getStartBeat().inBeats();
                const double ne = n->getEndBeat().inBeats();

                if (ns >= rel - 1e-6)
                {
                    nc->getSequence().addNote (n->getNoteNumber(), te::BeatPosition::fromBeats (ns - rel),
                                               n->getLengthBeats(), n->getVelocity(), n->getColour(), um);
                    toRemove.add (n);
                }
                else if (ne > rel)
                {
                    n->setStartAndLength (n->getStartBeat(), te::BeatDuration::fromBeats (rel - ns), um);
                }
            }

            for (auto* n : toRemove)
                mc->getSequence().removeNote (*n, um);

            mc->setEnd (at, true);
            return nc.get();
        }

        if (auto* ac = dynamic_cast<te::WaveAudioClip*> (&clip))
        {
            te::ClipPosition np;
            np.time   = te::TimeRange (at, pos.getEnd());
            np.offset = pos.offset + (at - pos.getStart());

            auto nc = track->insertWaveClip (ac->getName(), ac->getOriginalFile(), np, false);
            if (nc == nullptr) return nullptr;

            audio::setTempoFollow (*nc, audio::getSourceBpm (*ac), ac->getAutoTempo());
            nc->setGainDB (ac->getGainDB());
            ac->setEnd (at, true);
            return nc.get();
        }

        return nullptr;
    }

    //--------------------------------------------------------------------------
    void quantizeMidiClip (te::MidiClip& clip, double grid, double strength, double swing, bool selectedOnly,
                           const juce::Array<juce::ValueTree>* selection)
    {
        auto* um = &clip.edit.getUndoManager();
        grid = juce::jmax (1.0 / 64.0, grid);
        strength = juce::jlimit (0.0, 1.0, strength);
        swing = juce::jlimit (0.5, 0.75, swing);

        const auto pos = clip.getPosition();
        const double len = beatOf (clip.edit, pos.getEnd()) - beatOf (clip.edit, pos.getStart());

        for (auto* n : clip.getSequence().getNotes())
        {
            if (selectedOnly && (selection == nullptr || ! selection->contains (n->state))) continue;

            const double s = n->getStartBeat().inBeats();
            const double index = std::round (s / grid);
            double target = index * grid;

            // swing: delay every second grid step
            if (std::fmod (index, 2.0) != 0.0)
                target += (swing - 0.5) * 2.0 * grid;

            target = juce::jlimit (0.0, juce::jmax (0.0, len - 1.0e-3), s + (target - s) * strength);
            n->setStartAndLength (te::BeatPosition::fromBeats (target), n->getLengthBeats(), um);
        }
    }

    void showQuantizeMenu (te::MidiClip& clip, juce::Component* target, std::function<void()> onDone)
    {
        juce::PopupMenu grid, strength, swing;
        const char* gridNames[] = { "1/4", "1/8", "1/16", "1/32", "1/8 triplet", "1/16 triplet" };
        const double grids[] = { 1.0, 0.5, 0.25, 0.125, 1.0 / 3.0, 1.0 / 6.0 };

        juce::PopupMenu m;
        m.addSectionHeader ("Quantize " + clip.getName());
        for (int i = 0; i < 6; ++i)
            m.addItem (10 + i, juce::String ("100 %  grid ") + gridNames[i]);
        m.addSeparator();
        m.addItem (21, "75 %  grid 1/16  (tighter, still human)");
        m.addItem (22, "50 %  grid 1/16  (gentle)");
        m.addItem (31, "Swing 1/16  55 %");
        m.addItem (32, "Swing 1/16  60 %");
        m.addItem (33, "Swing 1/8  60 %");

        auto* e = &clip.edit;
        const auto id = clip.itemID;
        auto opts = target != nullptr ? juce::PopupMenu::Options().withTargetComponent (target) : juce::PopupMenu::Options();

        m.showMenuAsync (opts, [e, id, onDone] (int r)
        {
            if (r == 0) return;
            auto* c = findMidiClip (e, id);
            if (c == nullptr) return;

            e->getUndoManager().beginNewTransaction();
            const double gridsL[] = { 1.0, 0.5, 0.25, 0.125, 1.0 / 3.0, 1.0 / 6.0 };

            if (r >= 10 && r < 16)  quantizeMidiClip (*c, gridsL[r - 10], 1.0, 0.5);
            else if (r == 21)       quantizeMidiClip (*c, 0.25, 0.75, 0.5);
            else if (r == 22)       quantizeMidiClip (*c, 0.25, 0.5, 0.5);
            else if (r == 31)       quantizeMidiClip (*c, 0.25, 1.0, 0.55);
            else if (r == 32)       quantizeMidiClip (*c, 0.25, 1.0, 0.60);
            else if (r == 33)       quantizeMidiClip (*c, 0.5,  1.0, 0.60);

            if (onDone) onDone();
        });
        juce::ignoreUnused (grid, strength, swing, gridNames, grids);
    }

    //--------------------------------------------------------------------------
    juce::Array<juce::File> listTemplates()
    {
        auto files = templatesFolder().findChildFiles (juce::File::findFiles, false, "*.tracktionedit");
        std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
                   { return a.getFileName().compareIgnoreCase (b.getFileName()) < 0; });
        return files;
    }

    bool saveTemplate (te::Edit& edit, const juce::String& name)
    {
        auto file = templatesFolder().getChildFile (juce::File::createLegalFileName (name)).withFileExtension ("tracktionedit");
        auto previous = edit.editFileRetriever;

        edit.editFileRetriever = [file] { return file; };
        const bool ok = te::EditFileOperations (edit).save (true, true, false);
        edit.editFileRetriever = previous;
        return ok && file.existsAsFile();
    }
}

//==============================================================================
// MIDI hardware output
//==============================================================================
namespace ldaw::midiout
{
    template <typename D>
    static void enableDevice (D& d)
    {
        if constexpr (requires { d.setEnabled (true); })
            d.setEnabled (true);
    }

    template <typename O, typename D>
    static void routeTo (O& out, D& dev)
    {
        if constexpr (requires { out.setOutputToDeviceID (dev.getDeviceID()); })
            out.setOutputToDeviceID (dev.getDeviceID());
        else if constexpr (requires { out.setOutputByName (dev.getName()); })
            out.setOutputByName (dev.getName());
    }

    template <typename D>
    static bool getClock (D& d)
    {
        if constexpr (requires { d.isSendingClock(); }) return d.isSendingClock();
        else                                             return false;
    }

    template <typename D>
    static bool setClock (D& d, bool on)
    {
        if constexpr (requires { d.setSendingClock (on); }) { d.setSendingClock (on); return true; }
        else                                                 return false;
    }

    template <typename L>
    static void setListChannel (L& list, int ch)
    {
        if constexpr (requires { list.setMidiChannel (te::MidiChannel (ch)); })
            list.setMidiChannel (te::MidiChannel (ch));
    }

    juce::StringArray deviceNames (te::Engine& engine)
    {
        juce::StringArray names;
        auto& dm = engine.getDeviceManager();
        for (int i = 0; i < dm.getNumMidiOutDevices(); ++i)
            if (auto d = dm.getMidiOutDevice (i))
                names.add (d->getName());
        return names;
    }

    static int channelOf (te::AudioTrack& t)
    {
        return juce::jlimit (1, 16, (int) t.state.getProperty (midiChanProp, 1));
    }

    void applyChannelToClips (te::AudioTrack& t)
    {
        const int ch = channelOf (t);
        for (auto* c : t.getClips())
            if (auto* mc = dynamic_cast<te::MidiClip*> (c))
                setListChannel (mc->getSequence(), ch);
    }

    void apply (te::AudioTrack& t)
    {
        const auto wanted = t.state.getProperty (midiOutProp).toString();
        if (wanted.isEmpty()) return;

        auto& dm = t.edit.engine.getDeviceManager();
        for (int i = 0; i < dm.getNumMidiOutDevices(); ++i)
            if (auto d = dm.getMidiOutDevice (i))
                if (d->getName() == wanted)
                {
                    enableDevice (*d);
                    routeTo (t.getOutput(), *d);
                    break;
                }

        applyChannelToClips (t);
    }

    juce::String describe (te::AudioTrack& t)
    {
        auto dev = t.state.getProperty (midiOutProp).toString();
        if (dev.isEmpty()) return "Out: choose MIDI device";
        return "Out: " + dev + "  ch " + juce::String (channelOf (t));
    }

    void showMenu (te::Edit& edit, te::AudioTrack& track, juce::Component* target, std::function<void()> onDone)
    {
        auto names = deviceNames (edit.engine);
        const auto current = track.state.getProperty (midiOutProp).toString();
        const int ch = channelOf (track);

        juce::PopupMenu m;
        m.addSectionHeader ("Send MIDI to");
        for (int i = 0; i < names.size(); ++i)
            m.addItem (1 + i, names[i], true, names[i] == current);
        if (names.isEmpty())
            m.addItem (-1, "No MIDI outputs found - connect a MIDI interface", false);

        juce::PopupMenu chans;
        for (int c = 1; c <= 16; ++c)
            chans.addItem (100 + c, "Channel " + juce::String (c), true, c == ch);
        m.addSeparator();
        m.addSubMenu ("MIDI channel (" + juce::String (ch) + ")", chans);

        auto& dm = edit.engine.getDeviceManager();
        bool clockOn = false, clockAvailable = false;
        for (int i = 0; i < dm.getNumMidiOutDevices(); ++i)
            if (auto d = dm.getMidiOutDevice (i))
                if (d->getName() == current)
                {
                    clockOn = getClock (*d);
                    clockAvailable = true;
                }
        m.addItem (200, "Send MIDI clock to this device", clockAvailable, clockOn);

        te::Edit* e = &edit;
        const auto id = track.itemID;
        auto opts = target != nullptr ? juce::PopupMenu::Options().withTargetComponent (target) : juce::PopupMenu::Options();

        m.showMenuAsync (opts, [e, id, names, clockOn, onDone] (int r)
        {
            if (r == 0) return;

            te::AudioTrack* t = nullptr;
            for (auto* a : te::getAudioTracks (*e))
                if (a->itemID == id) t = a;
            if (t == nullptr) return;

            if (r >= 1 && r <= names.size())
            {
                t->state.setProperty (midiOutProp, names[r - 1], nullptr);
                apply (*t);
            }
            else if (r > 100 && r <= 116)
            {
                t->state.setProperty (midiChanProp, r - 100, nullptr);
                applyChannelToClips (*t);
            }
            else if (r == 200)
            {
                const auto devName = t->state.getProperty (midiOutProp).toString();
                auto& dmgr = e->engine.getDeviceManager();
                for (int i = 0; i < dmgr.getNumMidiOutDevices(); ++i)
                    if (auto d = dmgr.getMidiOutDevice (i))
                        if (d->getName() == devName)
                            setClock (*d, ! clockOn);
            }

            e->restartPlayback();
            if (onDone) onDone();
        });
    }
}
