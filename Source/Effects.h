#pragma once
// Norrsken: devices (MIDI FX, instruments, effects), sends and the plug-in catalogue
#include "Theme.h"

namespace ldaw::fx
{
    enum Type
    {
        reverb = 1, delay, chorus, phaser, compressor, maximizer, equaliser, filter, numTypes
    };

    constexpr int maxInserts = 8;
    constexpr int maxMidiFx  = 4;

    juce::String typeName (int type);
    te::Plugin::Ptr create (te::Edit&, int type);
    juce::String displayName (te::Plugin&);

    // ---- device kinds in a track's chain:  [MIDI FX] [instrument] [channel dyn/eq] [inserts] [vol/meter/sends]
    bool isMidiFx (te::Plugin&);
    bool isInstrument (te::Plugin&);
    bool isInsert (te::Plugin&);

    juce::Array<te::Plugin*> getMidiFx (te::PluginList&);
    te::Plugin* getInstrument (te::PluginList&);
    juce::Array<te::Plugin*> getInserts (te::PluginList&);
    int insertIndex (te::PluginList&);

    te::Plugin::Ptr addInsert (te::Edit&, te::PluginList&, int type);
    te::Plugin::Ptr addInsert (te::Edit&, te::PluginList&, const juce::PluginDescription&);
    te::Plugin::Ptr addMidiFx (te::Edit&, te::PluginList&, const juce::PluginDescription&);
    te::Plugin::Ptr setInstrument (te::Edit&, te::PluginList&, const juce::PluginDescription&);
    void removeInstrument (te::PluginList&);
    void movePlugin (te::PluginList&, te::Plugin&, int delta);   // within its own group (MIDI FX or inserts)

    void setParamNorm (te::Plugin&, const juce::String& nameContains, float normalised);
    te::AutomatableParameter* paramByName (te::Plugin*, const juce::StringArray& nameContains);
    void makeFullyWet (te::Plugin&);

    // Channel-strip dynamics ("dyn") and EQ ("eq")
    te::Plugin* findChannelPlugin (te::PluginList&, const juce::String& which);
    te::Plugin* ensureChannelPlugin (te::Edit&, te::PluginList&, const juce::String& which);
    te::AutomatableParameter* eqParam (te::Plugin*, int band, bool freq);

    // Sends (created on demand, up to numSendBuses)
    te::AuxSendPlugin* findSend (te::AudioTrack&, int bus);
    float getSendDb (te::AudioTrack&, int bus);
    void  setSendDb (te::Edit&, te::AudioTrack&, int bus, float db);

    int  numSendPresets();
    juce::String sendPresetName (int index);
    te::Plugin::Ptr createSendPreset (te::Edit&, int index);
    te::AudioTrack* returnTrack (te::Edit&, int bus);
    juce::String returnEffectName (te::Edit&, int bus);
    void setReturnEffect (te::Edit&, int bus, int presetIndex);
    te::AudioTrack* addSend (te::Edit&, int presetIndex);          // nullptr if all buses are used
    void removeSend (te::Edit&, int bus);
    void showAddSendMenu (te::Edit&, juce::Component* target, std::function<void()> onDone);

    inline juce::Colour sendColour (int bus)
    {
        static const juce::uint32 c[] = { 0xff36b3a8, 0xff5b8def, 0xffb36ad6, 0xffe0c341,
                                          0xffd84a6b, 0xff58b85c, 0xffe8892a, 0xff8d9bb0 };
        return juce::Colour (c[(size_t) (((bus % 8) + 8) % 8)]);
    }

    te::LevelMeterPlugin* ensureMasterMeter (te::Edit&);
    void openWindow (te::Plugin&);

    //--------------------------------------------------------------------------
    // Plug-in catalogue: sorts scanned plug-ins into instruments / MIDI FX / effects.
    // MIDI effects are detected by type or name (arp, chord, CA-2020 ...);
    // the user can override per plug-in (stored in the app settings).
    //--------------------------------------------------------------------------
    struct Catalog
    {
        juce::Array<juce::PluginDescription> instruments, midiFx, effects;
    };

    juce::StringArray& midiFxOverrides();      // identifier strings the user marked as MIDI FX
    juce::StringArray& instrumentOverrides();  // identifier strings the user marked as instrument
    bool looksLikeMidiFx (const juce::PluginDescription&);
    Catalog buildCatalog (te::Engine&);

    void showAddEffectMenu (te::Edit&, te::PluginList&, juce::Component* target, std::function<void()> onDone);
    void showAddMidiFxMenu (te::Edit&, te::PluginList&, juce::Component* target, std::function<void()> onDone);
    void showInstrumentMenu (te::Edit&, te::PluginList&, juce::Component* target, std::function<void()> onDone);
}
