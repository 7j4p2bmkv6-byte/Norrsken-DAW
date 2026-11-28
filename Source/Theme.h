#pragma once
// Norrsken 1.0 (Landgren Audio)
#include <JuceHeader.h>
#include <optional>
#include <type_traits>
#include <set>
#include <map>

#define NORRSKEN_VERSION_STRING "1.0.0"
#define NORRSKEN_APP_NAME       "Norrsken"

namespace te = tracktion;

// Editing tools shared by the arrange view, piano roll, step editor and audio editor
enum class EditTool { select, draw, paint, erase, slice, zoom };

namespace ldaw
{
    constexpr int rowHeight      = 56;
    constexpr int autoLaneHeight = 44;
    constexpr int rulerHeight    = 26;
    constexpr int headerWidth    = 236;

    namespace colours
    {
        const juce::Colour background  { 0xff1a1b1e };
        const juce::Colour panel       { 0xff24262a };
        const juce::Colour panelLight  { 0xff2e3035 };
        const juce::Colour panelDark   { 0xff141517 };
        const juce::Colour edge        { 0xff0f1012 };
        const juce::Colour accent      { 0xffe8752a };   // Norrsken orange
        const juce::Colour clip        { 0xff3f8fd2 };
        const juce::Colour audioClip   { 0xff4fae5c };
        const juce::Colour automation  { 0xfff2a33a };
        const juce::Colour text        { 0xffe6e6e6 };
        const juce::Colour dimText     { 0xff8f9299 };
        const juce::Colour record      { 0xffd8383a };
        const juce::Colour play        { 0xff3fbf6a };
        const juce::Colour send        { 0xff36b3a8 };
        const juce::Colour selection   { 0xfff2d16b };
        const juce::Colour bus         { 0xff8a7fd6 };
        const juce::Colour marker      { 0xff5fc8ff };
        const juce::Colour midiOut     { 0xff5fd0a0 };
        const juce::Colour midiFx      { 0xffb36ad6 };
    }

    inline juce::Colour trackColour (int index)
    {
        static const juce::uint32 palette[] = { 0xffe8752a, 0xff3f8fd2, 0xff58b85c, 0xffd84a6b,
                                                0xffb36ad6, 0xffe0c341, 0xff36b3a8, 0xff8d9bb0 };
        return juce::Colour (palette[(size_t) (((index % 8) + 8) % 8)]);
    }

    //--------------------------------------------------------------------------
    // Properties stored in the project
    //--------------------------------------------------------------------------
    inline const juce::Identifier returnBusProp { "ldawReturnBus" };
    inline const juce::Identifier busProp       { "ldawBus" };
    inline const juce::Identifier kindProp      { "ldawKind" };      // "audio" / "midi" / (empty = instrument)
    inline const juce::Identifier inputProp     { "ldawInput" };
    inline const juce::Identifier autoLanesProp { "ldawAutoLanes" };
    inline const juce::Identifier sourceBpmProp { "ldawSourceBpm" };
    inline const juce::Identifier channelProp   { "ldawChannel" };
    inline const juce::Identifier markersProp   { "ldawMarkers" };
    inline const juce::Identifier countInProp   { "ldawCountIn" };
    inline const juce::Identifier midiOutProp   { "ldawMidiOut" };
    inline const juce::Identifier midiChanProp  { "ldawMidiCh" };
    inline const juce::Identifier midiFxProp    { "ldawMidiFx" };    // on a plug-in: it is a MIDI effect
    inline const juce::Identifier colourProp    { "ldawColour" };    // custom track colour
    inline const juce::Identifier foldedProp    { "ldawFolded" };    // rack device folded
    constexpr int numSendBuses = 8;

    inline bool isReturnTrack (const te::Track& t)  { return t.state.hasProperty (returnBusProp); }
    inline int  returnBusOf (const te::Track& t)     { return (int) t.state.getProperty (returnBusProp, -1); }
    inline bool isLdawBus (const te::Track& t)      { return t.state.hasProperty (busProp); }

    inline bool isAudioTrack (const te::Track& t)      { return t.state.getProperty (kindProp).toString() == "audio"; }
    inline bool isAudioTrack (const te::AudioTrack& t) { return t.state.getProperty (kindProp).toString() == "audio"; }
    inline bool isMidiTrack (const te::Track& t)       { return t.state.getProperty (kindProp).toString() == "midi"; }

    inline juce::Colour trackColourFor (const te::Track& t, int index)
    {
        if (t.state.hasProperty (colourProp))
            return juce::Colour::fromString (t.state.getProperty (colourProp).toString());
        if (isMidiTrack (t)) return colours::midiOut;
        return trackColour (index);
    }

    inline juce::Array<te::AudioTrack*> getMusicTracks (te::Edit& e)
    {
        juce::Array<te::AudioTrack*> out;
        for (auto* t : te::getAudioTracks (e))
            if (! isReturnTrack (*t) && ! isLdawBus (*t))
                out.add (t);
        return out;
    }

    inline juce::Array<te::AudioTrack*> getLdawBuses (te::Edit& e)
    {
        juce::Array<te::AudioTrack*> out;
        for (auto* t : te::getAudioTracks (e))
            if (isLdawBus (*t))
                out.add (t);
        return out;
    }

    inline juce::Array<te::AudioTrack*> getReturnTracks (te::Edit& e)
    {
        juce::Array<te::AudioTrack*> out;
        for (int bus = 0; bus < numSendBuses; ++bus)
            for (auto* t : te::getAudioTracks (e))
                if (isReturnTrack (*t) && returnBusOf (*t) == bus)
                    out.add (t);
        return out;
    }

    inline juce::File appFolder()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (NORRSKEN_APP_NAME);
        dir.createDirectory();
        return dir;
    }

    inline juce::File templatesFolder()
    {
        auto dir = appFolder().getChildFile ("Templates");
        dir.createDirectory();
        return dir;
    }

    //--------------------------------------------------------------------------
    // AutomationCurve helpers (work with old and new Tracktion signatures)
    //--------------------------------------------------------------------------
    namespace curve
    {
        template <typename C>
        float valueAt (C& c, te::TimePosition t, float def)
        {
            if constexpr (requires { c.getValueAt (t, def); }) return c.getValueAt (t, def);
            else                                                return c.getNumPoints() > 0 ? c.getValueAt (t) : def;
        }

        template <typename C>
        int addPoint (C& c, te::TimePosition t, float v, juce::UndoManager* um)
        {
            if constexpr (requires { c.addPoint (t, v, 0.0f, um); }) return (int) c.addPoint (t, v, 0.0f, um);
            else                                                      return (int) c.addPoint (t, v, 0.0f);
        }

        template <typename C>
        void removePoint (C& c, int i, juce::UndoManager* um)
        {
            if constexpr (requires { c.removePoint (i, um); }) c.removePoint (i, um);
            else                                                c.removePoint (i);
        }

        template <typename C>
        void clear (C& c, juce::UndoManager* um)
        {
            if constexpr (requires { c.clear (um); }) c.clear (um);
            else                                       c.clear();
        }

        template <typename F>
        int asIndex (int fallback, F&& call)
        {
            using R = decltype (call());
            if constexpr (std::is_void_v<R>) { call(); return fallback; }
            else                             return (int) call();
        }

        template <typename C>
        int movePoint (C& c, int i, te::TimePosition t, float v, juce::UndoManager* um)
        {
            if constexpr (requires { c.movePoint (i, t, v, std::nullopt, false, um); })
                return asIndex (i, [&] { return c.movePoint (i, t, v, std::nullopt, false, um); });
            else if constexpr (requires { c.movePoint (i, t, v, false, um); })
                return asIndex (i, [&] { return c.movePoint (i, t, v, false, um); });
            else
                return asIndex (i, [&] { return c.movePoint (i, t, v, false); });
        }
    }

    //--------------------------------------------------------------------------
    inline double beatOf (te::Edit& e, te::TimePosition t)  { return e.tempoSequence.toBeats (t).inBeats(); }
    inline te::TimePosition timeOf (te::Edit& e, double b)  { return e.tempoSequence.toTime (te::BeatPosition::fromBeats (b)); }

    inline double projectBpm (te::Edit& e)
    {
        if (auto t = e.tempoSequence.getTempo (0))
            return t->getBpm();
        return 120.0;
    }

    inline juce::String beatToBarText (double beat)
    {
        const int bar = (int) std::floor (beat / 4.0) + 1;
        const int b   = (int) std::floor (std::fmod (juce::jmax (0.0, beat), 4.0)) + 1;
        return juce::String (bar) + "." + juce::String (b);
    }

    inline te::MidiClip* findMidiClip (te::Edit* e, te::EditItemID id)
    {
        if (e == nullptr || ! id.isValid()) return nullptr;
        return dynamic_cast<te::MidiClip*> (te::findClipForID (*e, id));
    }

    inline te::MidiClip* copyMidiClip (te::MidiClip& src, te::AudioTrack& dest, te::TimePosition start)
    {
        auto& e = src.edit;
        const double startBeat = beatOf (e, start);
        const double lenBeats  = beatOf (e, src.getPosition().getEnd()) - beatOf (e, src.getPosition().getStart());

        auto nc = dest.insertMIDIClip (te::TimeRange (start, timeOf (e, startBeat + lenBeats)), nullptr);
        if (nc == nullptr) return nullptr;

        nc->setName (src.getName());
        nc->getSequence().copyFrom (src.getSequence(), &e.getUndoManager());
        return nc.get();
    }

    //--------------------------------------------------------------------------
    struct ClipNote { int pitch; double start, length; int velocity; };

    inline std::vector<ClipNote>& noteClipboard()  { static std::vector<ClipNote> v; return v; }
    inline double& noteClipboardSpan()            { static double s = 0.0; return s; }

    //--------------------------------------------------------------------------
    // Markers: stored in the edit as "beat|name;beat|name"
    //--------------------------------------------------------------------------
    struct Marker { double beat; juce::String name; };

    inline std::vector<Marker> getMarkers (te::Edit& e)
    {
        std::vector<Marker> out;
        for (auto& item : juce::StringArray::fromTokens (e.state.getProperty (markersProp).toString(), ";", ""))
            if (item.contains ("|"))
                out.push_back ({ item.upToFirstOccurrenceOf ("|", false, false).getDoubleValue(),
                                 item.fromFirstOccurrenceOf ("|", false, false) });
        std::sort (out.begin(), out.end(), [] (const Marker& a, const Marker& b) { return a.beat < b.beat; });
        return out;
    }

    inline void setMarkers (te::Edit& e, const std::vector<Marker>& markers)
    {
        juce::StringArray items;
        for (auto& m : markers)
            items.add (juce::String (m.beat, 3) + "|" + m.name.removeCharacters (";|"));
        e.state.setProperty (markersProp, items.joinIntoString (";"), &e.getUndoManager());
    }

    //--------------------------------------------------------------------------
    // Automation lanes: stored per track as "pluginID|paramID;pluginID|paramID"
    //--------------------------------------------------------------------------
    inline juce::String paramKey (te::Plugin& p, te::AutomatableParameter& a)
    {
        return p.itemID.toString() + "|" + a.paramID;
    }

    inline te::Plugin* findPluginByID (te::AudioTrack& t, const juce::String& pluginID)
    {
        for (auto p : t.pluginList.getPlugins())
            if (p->itemID.toString() == pluginID)
                return &*p;
        return nullptr;
    }

    inline te::AutomatableParameter* findParam (te::AudioTrack& t, const juce::String& key)
    {
        if (auto* p = findPluginByID (t, key.upToFirstOccurrenceOf ("|", false, false)))
        {
            const auto id = key.fromFirstOccurrenceOf ("|", false, false);
            for (int i = 0; i < p->getNumAutomatableParameters(); ++i)
                if (auto a = p->getAutomatableParameter (i))
                    if (a->paramID == id)
                        return a.get();
        }
        return nullptr;
    }

    inline juce::StringArray getAutoLanes (const te::Track& t)
    {
        auto s = juce::StringArray::fromTokens (t.state.getProperty (autoLanesProp).toString(), ";", "");
        s.removeEmptyStrings();
        return s;
    }

    inline void setAutoLanes (te::Track& t, const juce::StringArray& keys)
    {
        t.state.setProperty (autoLanesProp, keys.joinIntoString (";"), nullptr);
    }

    struct Lane
    {
        te::AudioTrack* track = nullptr;
        int trackIndex = 0;
        te::AutomatableParameter::Ptr param;
        juce::String key;
        int y = 0, h = 0;

        bool isAuto() const { return param != nullptr; }
    };
}
