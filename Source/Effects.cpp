#include "Effects.h"

namespace ldaw::fx
{
    static const juce::Identifier fxNameProp { "ldawFxName" };

    juce::String typeName (int type)
    {
        switch (type)
        {
            case reverb:     return "Reverb";
            case delay:      return "Delay";
            case chorus:     return "Chorus";
            case phaser:     return "Phaser";
            case compressor: return "Compressor";
            case maximizer:  return "Maximizer";
            case equaliser:  return "EQ";
            case filter:     return "Filter";
            default:         return {};
        }
    }

    static const char* xmlTypeFor (int type)
    {
        switch (type)
        {
            case reverb:     return te::ReverbPlugin::xmlTypeName;
            case delay:      return te::DelayPlugin::xmlTypeName;
            case chorus:     return te::ChorusPlugin::xmlTypeName;
            case phaser:     return te::PhaserPlugin::xmlTypeName;
            case compressor: return te::CompressorPlugin::xmlTypeName;
            case maximizer:  return te::CompressorPlugin::xmlTypeName;
            case equaliser:  return te::EqualiserPlugin::xmlTypeName;
            case filter:     return te::LowPassPlugin::xmlTypeName;
            default:         return nullptr;
        }
    }

    void setParamNorm (te::Plugin& p, const juce::String& nameContains, float normalised)
    {
        for (int i = 0; i < p.getNumAutomatableParameters(); ++i)
        {
            te::AutomatableParameter::Ptr param (p.getAutomatableParameter (i));
            if (param != nullptr && param->getParameterName().containsIgnoreCase (nameContains))
            {
                param->setNormalisedParameter (juce::jlimit (0.0f, 1.0f, normalised), juce::sendNotification);
                return;
            }
        }
    }

    te::AutomatableParameter* paramByName (te::Plugin* p, const juce::StringArray& keys)
    {
        if (p == nullptr) return nullptr;
        for (auto& k : keys)
            for (int i = 0; i < p->getNumAutomatableParameters(); ++i)
                if (auto a = p->getAutomatableParameter (i))
                    if (a->getParameterName().containsIgnoreCase (k))
                        return a.get();
        return nullptr;
    }

    te::Plugin::Ptr create (te::Edit& edit, int type)
    {
        auto* xml = xmlTypeFor (type);
        if (xml == nullptr) return {};

        auto p = edit.getPluginCache().createNewPlugin (xml, {});
        if (p == nullptr) return {};

        p->state.setProperty (fxNameProp, typeName (type), nullptr);

        if (type == delay)
        {
            if (auto* d = dynamic_cast<te::DelayPlugin*> (p.get()))
                d->lengthMs = (int) std::round (30000.0 / projectBpm (edit));   // 1/8 note
            setParamNorm (*p, "feedback", 0.55f);
            setParamNorm (*p, "mix", 0.3f);
        }
        else if (type == maximizer)
        {
            setParamNorm (*p, "thresh",  0.70f);
            setParamNorm (*p, "ratio",   1.00f);
            setParamNorm (*p, "attack",  0.00f);
            setParamNorm (*p, "release", 0.12f);
            setParamNorm (*p, "output",  0.62f);
        }
        return p;
    }

    juce::String displayName (te::Plugin& p)
    {
        auto n = p.state.getProperty (fxNameProp).toString();
        return n.isNotEmpty() ? n : p.getName();
    }

    //--------------------------------------------------------------------------
    // Device kinds
    //--------------------------------------------------------------------------
    bool isMidiFx (te::Plugin& p)
    {
        return (bool) p.state.getProperty (midiFxProp, false);
    }

    bool isInstrument (te::Plugin& p)
    {
        return dynamic_cast<te::ExternalPlugin*> (&p) != nullptr && p.isSynth() && ! isMidiFx (p);
    }

    bool isInsert (te::Plugin& p)
    {
        return dynamic_cast<te::VolumeAndPanPlugin*> (&p) == nullptr
            && dynamic_cast<te::LevelMeterPlugin*>   (&p) == nullptr
            && dynamic_cast<te::AuxSendPlugin*>      (&p) == nullptr
            && dynamic_cast<te::AuxReturnPlugin*>    (&p) == nullptr
            && ! p.state.hasProperty (channelProp)
            && ! isMidiFx (p)
            && ! isInstrument (p);
    }

    juce::Array<te::Plugin*> getMidiFx (te::PluginList& list)
    {
        juce::Array<te::Plugin*> out;
        for (auto p : list.getPlugins())
            if (isMidiFx (*p))
                out.add (&*p);
        return out;
    }

    te::Plugin* getInstrument (te::PluginList& list)
    {
        for (auto p : list.getPlugins())
            if (isInstrument (*p))
                return &*p;
        return nullptr;
    }

    juce::Array<te::Plugin*> getInserts (te::PluginList& list)
    {
        juce::Array<te::Plugin*> out;
        for (auto p : list.getPlugins())
            if (isInsert (*p))
                out.add (&*p);
        return out;
    }

    int insertIndex (te::PluginList& list)
    {
        int i = 0;
        for (auto p : list.getPlugins())
        {
            if (dynamic_cast<te::VolumeAndPanPlugin*> (&*p) != nullptr
                || dynamic_cast<te::LevelMeterPlugin*> (&*p) != nullptr
                || dynamic_cast<te::AuxSendPlugin*> (&*p) != nullptr)
                return i;
            ++i;
        }
        return i;
    }

    static int absoluteIndex (te::PluginList& list, te::Plugin* target)
    {
        int i = 0;
        for (auto p : list.getPlugins())
        {
            if (&*p == target) return i;
            ++i;
        }
        return -1;
    }

    // MIDI FX always go first in the chain, in front of the instrument
    static int midiFxInsertIndex (te::PluginList& list)
    {
        int last = -1, i = 0;
        for (auto p : list.getPlugins())
        {
            if (isMidiFx (*p)) last = i;
            ++i;
        }
        return last + 1;
    }

    void movePlugin (te::PluginList& list, te::Plugin& p, int delta)
    {
        auto group = isMidiFx (p) ? getMidiFx (list) : getInserts (list);
        const int from = group.indexOf (&p);
        const int to = from + delta;
        if (from < 0 || ! juce::isPositiveAndBelow (to, group.size()) || delta == 0) return;

        te::Plugin::Ptr keep (&p);
        te::Plugin::Ptr other (group[to]);

        p.edit.getUndoManager().beginNewTransaction();
        keep->removeFromParent();

        const int otherIndex = absoluteIndex (list, other.get());
        if (otherIndex < 0) { list.insertPlugin (keep, insertIndex (list), nullptr); return; }

        list.insertPlugin (keep, delta > 0 ? otherIndex + 1 : otherIndex, nullptr);
    }

    te::Plugin::Ptr addInsert (te::Edit& edit, te::PluginList& list, int type)
    {
        if (getInserts (list).size() >= maxInserts) return {};
        auto p = create (edit, type);
        if (p != nullptr)
        {
            edit.getUndoManager().beginNewTransaction();
            list.insertPlugin (p, insertIndex (list), nullptr);
        }
        return p;
    }

    te::Plugin::Ptr addInsert (te::Edit& edit, te::PluginList& list, const juce::PluginDescription& desc)
    {
        if (getInserts (list).size() >= maxInserts) return {};
        auto p = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, desc);
        if (p != nullptr)
        {
            edit.getUndoManager().beginNewTransaction();
            list.insertPlugin (p, insertIndex (list), nullptr);
        }
        return p;
    }

    te::Plugin::Ptr addMidiFx (te::Edit& edit, te::PluginList& list, const juce::PluginDescription& desc)
    {
        if (getMidiFx (list).size() >= maxMidiFx) return {};
        auto p = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, desc);
        if (p != nullptr)
        {
            edit.getUndoManager().beginNewTransaction();
            p->state.setProperty (midiFxProp, true, nullptr);
            list.insertPlugin (p, midiFxInsertIndex (list), nullptr);
            edit.restartPlayback();
        }
        return p;
    }

    void removeInstrument (te::PluginList& list)
    {
        juce::Array<te::Plugin*> toRemove;
        for (auto p : list.getPlugins())
            if (isInstrument (*p))
                toRemove.add (&*p);
        for (auto* p : toRemove)
            p->deleteFromParent();
    }

    te::Plugin::Ptr setInstrument (te::Edit& edit, te::PluginList& list, const juce::PluginDescription& desc)
    {
        edit.getUndoManager().beginNewTransaction();
        removeInstrument (list);

        auto p = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, desc);
        if (p != nullptr)
        {
            list.insertPlugin (p, midiFxInsertIndex (list), nullptr);
            edit.restartPlayback();
        }
        return p;
    }

    void makeFullyWet (te::Plugin& p)
    {
        if (dynamic_cast<te::ReverbPlugin*> (&p) != nullptr)
        {
            setParamNorm (p, "dry", 0.0f);
            setParamNorm (p, "wet", 0.8f);
        }
        else
        {
            setParamNorm (p, "mix", 1.0f);
        }
    }

    //--------------------------------------------------------------------------
    te::Plugin* findChannelPlugin (te::PluginList& list, const juce::String& which)
    {
        for (auto p : list.getPlugins())
            if (p->state.getProperty (channelProp).toString() == which)
                return &*p;
        return nullptr;
    }

    te::Plugin* ensureChannelPlugin (te::Edit& edit, te::PluginList& list, const juce::String& which)
    {
        if (auto* existing = findChannelPlugin (list, which))
            return existing;

        auto p = edit.getPluginCache().createNewPlugin (which == "eq" ? te::EqualiserPlugin::xmlTypeName
                                                                      : te::CompressorPlugin::xmlTypeName, {});
        if (p == nullptr) return nullptr;

        p->state.setProperty (channelProp, which, nullptr);
        p->state.setProperty (fxNameProp, which == "eq" ? "Channel EQ" : "Channel Dynamics", nullptr);

        int index = 0, i = 0;
        for (auto existing : list.getPlugins())
        {
            ++i;
            const bool before = isInstrument (*existing) || isMidiFx (*existing)
                             || dynamic_cast<te::AuxReturnPlugin*> (&*existing) != nullptr
                             || (which == "eq" && existing->state.getProperty (channelProp).toString() == "dyn");
            if (before) index = i;
        }

        list.insertPlugin (p, index, nullptr);
        return p.get();
    }

    te::AutomatableParameter* eqParam (te::Plugin* p, int band, bool freq)
    {
        if (p == nullptr) return nullptr;

        juce::Array<te::AutomatableParameter*> matches;
        for (int i = 0; i < p->getNumAutomatableParameters(); ++i)
            if (auto a = p->getAutomatableParameter (i))
            {
                const auto n = a->getParameterName().toLowerCase();
                if (freq ? n.contains ("freq") : n.contains ("gain"))
                    matches.add (a.get());
            }

        for (auto* a : matches)
        {
            const auto n = a->getParameterName().toLowerCase();
            int b = -1;
            if (n.contains ("mid"))      b = n.contains ("2") ? 2 : 1;
            else if (n.contains ("lo"))  b = 0;
            else if (n.contains ("hi"))  b = 3;
            if (b == band) return a;
        }
        return juce::isPositiveAndBelow (band, matches.size()) ? matches[band] : nullptr;
    }

    //--------------------------------------------------------------------------
    // Sends
    //--------------------------------------------------------------------------
    te::AuxSendPlugin* findSend (te::AudioTrack& t, int bus)
    {
        for (auto p : t.pluginList.getPlugins())
            if (auto* s = dynamic_cast<te::AuxSendPlugin*> (&*p))
                if (s->busNumber.get() == bus)
                    return s;
        return nullptr;
    }

    float getSendDb (te::AudioTrack& t, int bus)
    {
        if (auto* s = findSend (t, bus))
            return s->getGainDb();
        return -60.0f;
    }

    void setSendDb (te::Edit& edit, te::AudioTrack& t, int bus, float db)
    {
        auto* s = findSend (t, bus);

        if (db <= -59.9f)
        {
            if (s != nullptr)
                s->deleteFromParent();
            return;
        }

        if (s == nullptr)
        {
            auto p = edit.getPluginCache().createNewPlugin (te::AuxSendPlugin::xmlTypeName, {});
            s = dynamic_cast<te::AuxSendPlugin*> (p.get());
            if (s == nullptr) return;
            s->busNumber = bus;
            t.pluginList.insertPlugin (p, t.pluginList.getPlugins().size(), nullptr);
        }

        s->setGainDb (db);
    }

    struct SendPreset { const char* name; int type; double amount; };

    static const SendPreset sendPresets[] =
    {
        { "Reverb Room",      reverb,     0.35 },
        { "Reverb Hall",      reverb,     0.80 },
        { "Reverb Plate",     reverb,     0.55 },
        { "Reverb Huge",      reverb,     1.00 },
        { "Delay 1/2",        delay,      2.00 },
        { "Delay 1/4",        delay,      1.00 },
        { "Delay 1/4 dotted", delay,      1.50 },
        { "Delay 1/8",        delay,      0.50 },
        { "Delay 1/8 dotted", delay,      0.75 },
        { "Delay 1/16",       delay,      0.25 },
        { "Chorus",           chorus,     0.0 },
        { "Phaser",           phaser,     0.0 },
        { "Filter",           filter,     0.0 },
        { "Compressor",       compressor, 0.0 },
        { "Maximizer",        maximizer,  0.0 },
        { "EQ",               equaliser,  0.0 },
        { "(empty)",          0,          0.0 },
    };

    int numSendPresets()                { return (int) (sizeof (sendPresets) / sizeof (sendPresets[0])); }
    juce::String sendPresetName (int i) { return juce::isPositiveAndBelow (i, numSendPresets()) ? juce::String (sendPresets[i].name) : juce::String(); }

    te::Plugin::Ptr createSendPreset (te::Edit& edit, int i)
    {
        if (! juce::isPositiveAndBelow (i, numSendPresets())) return {};
        const auto& pr = sendPresets[i];
        if (pr.type == 0) return {};

        auto p = create (edit, pr.type);
        if (p == nullptr) return {};

        p->state.setProperty (fxNameProp, juce::String (pr.name), nullptr);

        if (pr.type == reverb)
        {
            setParamNorm (*p, "room",  (float) pr.amount);
            setParamNorm (*p, "damp",  pr.amount < 0.6 && pr.amount > 0.5 ? 0.2f : 0.5f);
            setParamNorm (*p, "width", 1.0f);
        }
        else if (pr.type == delay)
        {
            if (auto* d = dynamic_cast<te::DelayPlugin*> (p.get()))
                d->lengthMs = (int) std::round (pr.amount * 60000.0 / projectBpm (edit));
            setParamNorm (*p, "feedback", 0.4f);
        }

        makeFullyWet (*p);
        return p;
    }

    te::AudioTrack* returnTrack (te::Edit& edit, int bus)
    {
        for (auto* t : te::getAudioTracks (edit))
            if (isReturnTrack (*t) && returnBusOf (*t) == bus)
                return t;
        return nullptr;
    }

    juce::String returnEffectName (te::Edit& edit, int bus)
    {
        if (auto* t = returnTrack (edit, bus))
        {
            auto inserts = getInserts (t->pluginList);
            if (inserts.size() == 1) return displayName (*inserts.getFirst());
            if (inserts.size() > 1)  return displayName (*inserts.getFirst()) + " +" + juce::String (inserts.size() - 1);
        }
        return "(empty)";
    }

    void setReturnEffect (te::Edit& edit, int bus, int presetIndex)
    {
        auto* t = returnTrack (edit, bus);
        if (t == nullptr) return;

        edit.getUndoManager().beginNewTransaction();

        for (auto* p : getInserts (t->pluginList))
            p->deleteFromParent();

        if (auto np = createSendPreset (edit, presetIndex))
            t->pluginList.insertPlugin (np, insertIndex (t->pluginList), nullptr);

        t->setName ("FX " + juce::String (bus + 1) + "  " + sendPresetName (presetIndex));
    }

    te::AudioTrack* addSend (te::Edit& edit, int presetIndex)
    {
        int bus = -1;
        for (int b = 0; b < numSendBuses && bus < 0; ++b)
            if (returnTrack (edit, b) == nullptr)
                bus = b;
        if (bus < 0) return nullptr;

        edit.getUndoManager().beginNewTransaction();

        auto tracks = te::getAudioTracks (edit);
        te::Track* preceding = tracks.isEmpty() ? nullptr : static_cast<te::Track*> (tracks.getLast());
        auto t = edit.insertNewAudioTrack (te::TrackInsertPoint (nullptr, preceding), nullptr);
        if (t == nullptr) return nullptr;

        t->state.setProperty (returnBusProp, bus, nullptr);
        t->setName ("FX " + juce::String (bus + 1) + "  " + sendPresetName (presetIndex));

        auto ret = edit.getPluginCache().createNewPlugin (te::AuxReturnPlugin::xmlTypeName, {});
        if (auto* r = dynamic_cast<te::AuxReturnPlugin*> (ret.get()))
        {
            r->busNumber = bus;
            t->pluginList.insertPlugin (ret, 0, nullptr);
        }

        if (auto effect = createSendPreset (edit, presetIndex))
            t->pluginList.insertPlugin (effect, insertIndex (t->pluginList), nullptr);

        return t.get();
    }

    void removeSend (te::Edit& edit, int bus)
    {
        edit.getUndoManager().beginNewTransaction();

        for (auto* t : te::getAudioTracks (edit))
            if (auto* s = findSend (*t, bus))
                s->deleteFromParent();

        if (auto* r = returnTrack (edit, bus))
            edit.deleteTrack (r);
    }

    void showAddSendMenu (te::Edit& edit, juce::Component* target, std::function<void()> onDone)
    {
        juce::PopupMenu m;
        m.addSectionHeader ("New send effect");
        for (int i = 0; i < numSendPresets(); ++i)
            m.addItem (i + 1, sendPresetName (i));

        te::Edit* e = &edit;
        auto opts = target != nullptr ? juce::PopupMenu::Options().withTargetComponent (target) : juce::PopupMenu::Options();
        m.showMenuAsync (opts, [e, onDone] (int r)
        {
            if (r <= 0) return;
            if (addSend (*e, r - 1) == nullptr)
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, NORRSKEN_APP_NAME,
                                                        "All " + juce::String (numSendBuses) + " sends are in use.");
            if (onDone) onDone();
        });
    }

    te::LevelMeterPlugin* ensureMasterMeter (te::Edit& edit)
    {
        auto& list = edit.getMasterPluginList();
        for (auto p : list.getPlugins())
            if (auto* m = dynamic_cast<te::LevelMeterPlugin*> (&*p))
                return m;

        auto p = edit.getPluginCache().createNewPlugin (te::LevelMeterPlugin::xmlTypeName, {});
        if (p == nullptr) return nullptr;
        list.insertPlugin (p, list.getPlugins().size(), nullptr);
        return dynamic_cast<te::LevelMeterPlugin*> (p.get());
    }

    void openWindow (te::Plugin& p)
    {
        if (p.windowState != nullptr)
            p.windowState->showWindowExplicitly();
    }

    //--------------------------------------------------------------------------
    // Plug-in catalogue
    //--------------------------------------------------------------------------
    juce::StringArray& midiFxOverrides()     { static juce::StringArray s; return s; }
    juce::StringArray& instrumentOverrides() { static juce::StringArray s; return s; }

    bool looksLikeMidiFx (const juce::PluginDescription& d)
    {
        const auto id = d.createIdentifierString();
        if (instrumentOverrides().contains (id)) return false;
        if (midiFxOverrides().contains (id))     return true;

        const auto text = (d.name + " " + d.descriptiveName + " " + d.category).toLowerCase();
        return text.contains ("arpegg") || text.contains (" arp") || text.startsWith ("arp")
            || text.contains ("chord")  || text.contains ("midi fx") || text.contains ("midi effect")
            || text.contains ("ca-2020") || text.contains ("ca2020");
    }

    Catalog buildCatalog (te::Engine& engine)
    {
        Catalog c;
        for (auto& d : engine.getPluginManager().knownPluginList.getTypes())
        {
            if (looksLikeMidiFx (d))   c.midiFx.add (d);
            else if (d.isInstrument)   c.instruments.add (d);
            else                       c.effects.add (d);
        }

        auto byName = [] (juce::Array<juce::PluginDescription>& a)
        {
            std::sort (a.begin(), a.end(), [] (const juce::PluginDescription& x, const juce::PluginDescription& y)
                       { return x.name.compareIgnoreCase (y.name) < 0; });
        };
        byName (c.instruments); byName (c.midiFx); byName (c.effects);
        return c;
    }

    static juce::PopupMenu::Options optionsFor (juce::Component* target)
    {
        return target != nullptr ? juce::PopupMenu::Options().withTargetComponent (target) : juce::PopupMenu::Options();
    }

    void showAddEffectMenu (te::Edit& edit, te::PluginList& list, juce::Component* target, std::function<void()> onDone)
    {
        juce::PopupMenu m;
        const bool full = getInserts (list).size() >= maxInserts;
        if (full) m.addItem (-1, "All " + juce::String (maxInserts) + " slots are used", false);

        m.addSectionHeader ("Norrsken effects");
        for (int t = reverb; t < numTypes; ++t)
            m.addItem (t, typeName (t), ! full);

        auto vsts = buildCatalog (edit.engine).effects;
        if (! vsts.isEmpty())
        {
            juce::PopupMenu sub;
            for (int i = 0; i < vsts.size(); ++i)
                sub.addItem (1000 + i, vsts[i].name + "  (" + vsts[i].manufacturerName + ")", ! full);
            m.addSeparator();
            m.addSubMenu ("VST3 effects", sub);
        }

        te::Edit* e = &edit;
        te::PluginList* l = &list;

        m.showMenuAsync (optionsFor (target), [e, l, vsts, onDone] (int r)
        {
            te::Plugin::Ptr p;
            if (r >= reverb && r < numTypes)               p = addInsert (*e, *l, r);
            else if (r >= 1000 && r - 1000 < vsts.size())  p = addInsert (*e, *l, vsts[r - 1000]);

            if (p != nullptr && dynamic_cast<te::ExternalPlugin*> (p.get()) != nullptr)
                openWindow (*p);
            if (onDone) onDone();
        });
    }

    void showAddMidiFxMenu (te::Edit& edit, te::PluginList& list, juce::Component* target, std::function<void()> onDone)
    {
        auto mfx = buildCatalog (edit.engine).midiFx;
        const bool full = getMidiFx (list).size() >= maxMidiFx;

        juce::PopupMenu m;
        m.addSectionHeader ("MIDI effects (before the instrument)");
        for (int i = 0; i < mfx.size(); ++i)
            m.addItem (1 + i, mfx[i].name + "  (" + mfx[i].manufacturerName + ")", ! full);
        if (mfx.isEmpty())
            m.addItem (-1, "No MIDI effects found. In the browser, right-click a plug-in > Use as MIDI FX", false);

        te::Edit* e = &edit;
        te::PluginList* l = &list;
        m.showMenuAsync (optionsFor (target), [e, l, mfx, onDone] (int r)
        {
            if (r >= 1 && r <= mfx.size())
                if (auto p = addMidiFx (*e, *l, mfx[r - 1]))
                    openWindow (*p);
            if (onDone) onDone();
        });
    }

    void showInstrumentMenu (te::Edit& edit, te::PluginList& list, juce::Component* target, std::function<void()> onDone)
    {
        auto inst = buildCatalog (edit.engine).instruments;

        juce::PopupMenu m;
        m.addSectionHeader ("Instrument");
        for (int i = 0; i < inst.size(); ++i)
            m.addItem (1 + i, inst[i].name + "  (" + inst[i].manufacturerName + ")");
        if (inst.isEmpty())
            m.addItem (-1, "No instruments found - scan for plug-ins (File > Plug-ins)", false);
        m.addSeparator();
        m.addItem (1000, "Remove instrument", getInstrument (list) != nullptr);

        te::Edit* e = &edit;
        te::PluginList* l = &list;
        m.showMenuAsync (optionsFor (target), [e, l, inst, onDone] (int r)
        {
            if (r == 1000) { e->getUndoManager().beginNewTransaction(); removeInstrument (*l); }
            else if (r >= 1 && r <= inst.size()) setInstrument (*e, *l, inst[r - 1]);
            if (onDone) onDone();
        });
    }
}
