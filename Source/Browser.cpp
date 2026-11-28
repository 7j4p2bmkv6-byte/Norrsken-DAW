#include "Browser.h"
#include "AudioTracks.h"

using namespace ldaw;

BrowserPanel::BrowserPanel (te::Engine& e) : engine (e)
{
    const char* names[] = { "Instruments", "MIDI FX", "Effects", "Samples", "Templates" };
    for (int i = 0; i < numTabs; ++i)
    {
        auto& b = tabButtons[i];
        b.setButtonText (names[i]);
        b.setColour (juce::TextButton::buttonColourId, colours::panelLight);
        b.setColour (juce::TextButton::buttonOnColourId, colours::accent);
        b.setWantsKeyboardFocus (false);
        b.onClick = [this, i] { setTab (i); };
        addAndMakeVisible (b);
    }

    search.setTextToShowWhenEmpty ("Search", colours::dimText);
    search.onTextChange = [this] { refresh(); };
    addAndMakeVisible (search);

    list.setModel (this);
    list.setRowHeight (24);
    list.setColour (juce::ListBox::backgroundColourId, colours::panel);
    list.setMultipleSelectionEnabled (false);
    addAndMakeVisible (list);

    actionButton.setColour (juce::TextButton::buttonColourId, colours::panelLight);
    actionButton.setWantsKeyboardFocus (false);
    actionButton.onClick = [this]
    {
        if (tab == samples)
        {
            auto chooser = std::make_shared<juce::FileChooser> ("Choose a sample folder", sampleFolder);
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                  [safe = juce::Component::SafePointer<BrowserPanel> (this), chooser] (const juce::FileChooser& fc)
            {
                if (safe == nullptr) return;
                auto f = fc.getResult();
                if (f.isDirectory())
                {
                    safe->setSampleFolder (f);
                    if (safe->onSampleFolderChanged) safe->onSampleFolderChanged (f);
                }
            });
        }
        else if (tab == templates) { if (onSaveTemplate) onSaveTemplate(); }
        else                       { if (onScanPlugins) onScanPlugins(); }
    };
    addAndMakeVisible (actionButton);

    sampleFolder = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    setTab (instruments);
}

void BrowserPanel::setSampleFolder (const juce::File& f)
{
    if (f.isDirectory()) sampleFolder = f;
    if (tab == samples) refresh();
}

void BrowserPanel::setTab (int t)
{
    tab = juce::jlimit (0, numTabs - 1, t);
    for (int i = 0; i < numTabs; ++i)
        tabButtons[i].setToggleState (i == tab, juce::dontSendNotification);

    actionButton.setButtonText (tab == samples ? "Choose folder..." : tab == templates ? "Save current as template..." : "Scan for plug-ins...");
    refresh();
}

void BrowserPanel::addHeader (const juce::String& s)
{
    Item it;
    it.label = s;
    it.header = true;
    items.push_back (it);
}

void BrowserPanel::refresh()
{
    items.clear();
    const auto filter = search.getText().trim().toLowerCase();
    auto matches = [&filter] (const juce::String& s) { return filter.isEmpty() || s.toLowerCase().contains (filter); };

    auto addPlugins = [&] (const juce::Array<juce::PluginDescription>& descs, const juce::String& kind, juce::Colour col)
    {
        for (auto& d : descs)
            if (matches (d.name) || matches (d.manufacturerName))
            {
                Item it;
                it.label = d.name;
                it.sub = d.manufacturerName.isNotEmpty() ? d.manufacturerName : d.pluginFormatName;
                it.description = "nsk|" + kind + "|" + d.createIdentifierString();
                it.colour = col;
                items.push_back (it);
            }
    };

    auto cat = fx::buildCatalog (engine);

    switch (tab)
    {
        case instruments:
            addPlugins (cat.instruments, "inst", colours::accent);
            if (cat.instruments.isEmpty()) addHeader ("No instruments found - click Scan below");
            break;

        case midiFx:
            addPlugins (cat.midiFx, "mfx", colours::midiFx);
            addHeader ("Tip: right-click any plug-in > Use as MIDI FX");
            break;

        case effects:
            addHeader ("Norrsken");
            for (int t = fx::reverb; t < fx::numTypes; ++t)
                if (matches (fx::typeName (t)))
                {
                    Item it;
                    it.label = fx::typeName (t);
                    it.sub = "Norrsken device";
                    it.description = "nsk|fxb|" + juce::String (t);
                    it.colour = colours::send;
                    items.push_back (it);
                }
            if (! cat.effects.isEmpty())
            {
                addHeader ("VST3");
                addPlugins (cat.effects, "fx", colours::send);
            }
            break;

        case samples:
        {
            addHeader (sampleFolder.getFileName());
            int count = 0;
            for (const auto& entry : juce::RangedDirectoryIterator (sampleFolder, true, "*", juce::File::findFiles))
            {
                const auto f = entry.getFile();
                if (! audio::isAudioFile (f) || ! matches (f.getFileName())) continue;
                Item it;
                it.label = f.getFileNameWithoutExtension();
                it.sub = f.getParentDirectory().getFileName();
                it.description = "nsk|sample|" + f.getFullPathName();
                it.colour = colours::audioClip;
                items.push_back (it);
                if (++count >= 1500) break;
            }
            if (count == 0) addHeader ("No audio files here - choose another folder");
            break;
        }

        case templates:
        {
            Item empty;
            empty.label = "Empty project";
            empty.sub = "Just the master channel";
            empty.description = "nsk|tmpl|";
            empty.colour = colours::dimText;
            items.push_back (empty);

            for (auto& f : tools::listTemplates())
                if (matches (f.getFileNameWithoutExtension()))
                {
                    Item it;
                    it.label = f.getFileNameWithoutExtension();
                    it.sub = "Template";
                    it.description = "nsk|tmpl|" + f.getFullPathName();
                    it.colour = colours::marker;
                    items.push_back (it);
                }
            addHeader ("Double-click a template to start a new project");
            break;
        }

        default: break;
    }

    list.updateContent();
    list.repaint();
}

void BrowserPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, (int) items.size())) return;
    auto& it = items[(size_t) row];

    if (it.header)
    {
        g.setColour (colours::dimText);
        g.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)));
        g.drawText (it.label, 8, 0, w - 10, h, juce::Justification::centredLeft, true);
        return;
    }

    if (selected)
    {
        g.setColour (colours::accent.withAlpha (0.25f));
        g.fillRect (0, 0, w, h);
    }

    g.setColour (it.colour);
    g.fillRoundedRectangle (8.0f, (float) h * 0.5f - 4.0f, 8.0f, 8.0f, 2.0f);

    g.setColour (colours::text);
    g.setFont (juce::Font (juce::FontOptions (12.5f)));
    g.drawText (it.label, 24, 0, w - 30, h, juce::Justification::centredLeft, true);

    if (it.sub.isNotEmpty() && w > 200)
    {
        g.setColour (colours::dimText);
        g.setFont (juce::Font (juce::FontOptions (10.5f)));
        g.drawText (it.sub, w / 2 + 20, 0, w / 2 - 26, h, juce::Justification::centredRight, true);
    }
}

juce::var BrowserPanel::getDragSourceDescription (const juce::SparseSet<int>& rows)
{
    if (rows.size() > 0)
    {
        const int r = rows[0];
        if (juce::isPositiveAndBelow (r, (int) items.size()) && ! items[(size_t) r].header)
            return items[(size_t) r].description;
    }
    return {};
}

void BrowserPanel::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (juce::isPositiveAndBelow (row, (int) items.size()) && ! items[(size_t) row].header && onActivate)
        onActivate (items[(size_t) row].description);
}

void BrowserPanel::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (! juce::isPositiveAndBelow (row, (int) items.size())) return;
    auto& it = items[(size_t) row];
    if (it.header) return;

    if (e.mods.isPopupMenu())
    {
        const auto kind = kindOf (it.description);
        if (kind == "inst" || kind == "mfx" || kind == "fx")
            showPluginMenu (it);
        return;
    }

    if (kindOf (it.description) == "sample" && onPreviewSample)
        onPreviewSample (juce::File (payloadOf (it.description)));
}

void BrowserPanel::showPluginMenu (const Item& it)
{
    const auto id = payloadOf (it.description);
    const auto kind = kindOf (it.description);

    juce::PopupMenu m;
    m.addSectionHeader (it.label);
    m.addItem (1, "Use as MIDI FX (before the instrument)", true, kind == "mfx");
    m.addItem (2, "Use as instrument / effect", true, kind != "mfx");
    m.addSeparator();
    m.addItem (3, "Add to the selected track (double-click)");

    const auto desc = it.description;
    m.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<BrowserPanel> (this), id, desc] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (r == 1)
        {
            fx::instrumentOverrides().removeString (id);
            fx::midiFxOverrides().addIfNotAlreadyThere (id);
        }
        else if (r == 2)
        {
            fx::midiFxOverrides().removeString (id);
            fx::instrumentOverrides().addIfNotAlreadyThere (id);
        }
        else if (r == 3)
        {
            if (safe->onActivate) safe->onActivate (desc);
            return;
        }
        if (safe->onOverridesChanged) safe->onOverridesChanged();
        safe->refresh();
    });
}

void BrowserPanel::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    g.setColour (colours::edge);
    g.fillRect (getWidth() - 1, 0, 1, getHeight());
}

void BrowserPanel::resized()
{
    auto r = getLocalBounds().withTrimmedRight (1).reduced (6, 6);
    auto row1 = r.removeFromTop (24);
    const int w3 = row1.getWidth() / 3;
    tabButtons[instruments].setBounds (row1.removeFromLeft (w3 + 8).reduced (1, 0));
    tabButtons[midiFx].setBounds (row1.removeFromLeft (w3 - 8).reduced (1, 0));
    tabButtons[effects].setBounds (row1.reduced (1, 0));
    r.removeFromTop (3);
    auto row2 = r.removeFromTop (24);
    tabButtons[samples].setBounds (row2.removeFromLeft (row2.getWidth() / 2).reduced (1, 0));
    tabButtons[templates].setBounds (row2.reduced (1, 0));
    r.removeFromTop (6);
    search.setBounds (r.removeFromTop (24));
    r.removeFromTop (6);
    actionButton.setBounds (r.removeFromBottom (26));
    r.removeFromBottom (6);
    list.setBounds (r);
}
