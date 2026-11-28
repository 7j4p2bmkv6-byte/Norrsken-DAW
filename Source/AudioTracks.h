#pragma once
// Norrsken: audio clips - import, tempo-follow (time-stretch), copying, inputs, clip processing
#include "Theme.h"

namespace ldaw::audio
{
    juce::String fileWildcard();
    bool isAudioFile (const juce::File&);

    double guessBpm (const juce::File&, double fallback);

    te::WaveAudioClip* importFile (te::AudioTrack&, const juce::File&, te::TimePosition start,
                                   double sourceBpm, bool followTempo);

    void setTempoFollow (te::AudioClipBase&, double sourceBpm, bool follow);
    double getSourceBpm (te::Clip&);

    te::Clip* copyClipTo (te::Clip&, te::AudioTrack& dest, te::TimePosition start);

    juce::StringArray getWaveInputNames (te::Engine&);

    // clip processing (non-destructive)
    void reverse (te::AudioClipBase&);
    void normalise (te::WaveAudioClip&);            // sets clip gain so the peak reaches 0 dB
    double fileLengthSeconds (te::Engine&, const juce::File&);
}
