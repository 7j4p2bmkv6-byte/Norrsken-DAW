#pragma once
// Norrsken: browser (left panel) - instruments, MIDI FX, effects, samples, templates. Drag items to tracks / the rack.
#include "Effects.h"
#include "Tools.h"

class BrowserPanel : public juce::Component,
                     private juce::ListBoxModel
{
public:
    enum Tab { instruments = 0, midiFx, effects, samples, templates, numTabs };

    explicit BrowserPanel (te::Engine&);

    void refresh();
    void setTab (int);
    void setSampleFolder (const juce::File&);
    juce::File getSampleFolder() const { return sampleFolder; }

    std::function<void (const juce::String& description)> onActivate;     // double-click
    std::function<void()> onOverridesChanged;                             // MIDI FX / instrument overrides changed
    std::function<void()> onSaveTemplate;
    std::function<void()> onScanPlugins;
    std::function<void (const juce::File&)> onSampleFolderChanged;
    std::function<void (const juce::File&)> onPreviewSample;

    void paint (juce::Graphics&) override;
    void resized() override;

    // drag descriptions are "nsk|<kind>|<payload>"
    static juce::String kindOf (const juce::String& d)    { return d.fromFirstOccurrenceOf ("|", false, false).upToFirstOccurrenceOf ("|", false, false); }
    static juce::String payloadOf (const juce::String& d) { return d.fromFirstOccurrenceOf ("|", false, false).fromFirstOccurrenceOf ("|", false, false); }

private:
    struct Item
    {
        juce::String label, sub, description;
        juce::Colour colour;
        bool header = false;
    };

    te::Engine& engine;
    int tab = instruments;
    juce::File sampleFolder;
    std::vector<Item> items;

    juce::TextButton tabButtons[numTabs];
    juce::TextEditor search;
    juce::ListBox list;
    juce::TextButton actionButton;

    int getNumRows() override { return (int) items.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;

    void showPluginMenu (const Item&);
    void addHeader (const juce::String&);
};
