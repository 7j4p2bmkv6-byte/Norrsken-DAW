#pragma once
// Norrsken: buses, export (mix + stems), count-in, clip split, quantize, templates, MIDI hardware
#include "Theme.h"

namespace ldaw::routing
{
    te::AudioTrack* outputBus (te::AudioTrack&);
    void setOutput (te::AudioTrack&, te::AudioTrack* busOrNull);
    juce::String outputName (te::AudioTrack&);

    te::AudioTrack* createBus (te::Edit&, const juce::String& name);
    void deleteBus (te::Edit&, te::AudioTrack& bus);

    void showOutputMenu (te::Edit&, te::AudioTrack&, juce::Component* target, std::function<void()> onDone);
}

namespace ldaw::tools
{
    void showExportDialog (te::Edit&, std::function<void (const juce::String&)> status);

    void setCountIn (te::Edit&, bool oneBar);
    bool getCountIn (te::Edit&);

    // Cuts a MIDI or audio clip in two at 'at'. Returns the new right-hand clip (or nullptr).
    te::Clip* splitClip (te::Clip&, te::TimePosition at);

    // Quantize: grid in beats (0.25 = 1/16), strength 0..1, swing 0..1 (0.5 = straight)
    void quantizeMidiClip (te::MidiClip&, double grid, double strength, double swing, bool selectedOnly = false,
                           const juce::Array<juce::ValueTree>* selection = nullptr);
    void showQuantizeMenu (te::MidiClip&, juce::Component* target, std::function<void()> onDone);

    // Templates (stored as projects in Documents/Norrsken/Templates)
    juce::Array<juce::File> listTemplates();
    bool saveTemplate (te::Edit&, const juce::String& name);
}

namespace ldaw::midiout
{
    juce::StringArray deviceNames (te::Engine&);
    void apply (te::AudioTrack&);
    void applyChannelToClips (te::AudioTrack&);
    juce::String describe (te::AudioTrack&);
    void showMenu (te::Edit&, te::AudioTrack&, juce::Component* target, std::function<void()> onDone);
}
