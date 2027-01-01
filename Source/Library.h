// The sounds of every artist, read from presets.json. A newer downloaded copy replaces the built-in one.
#pragma once
#include "Artist.h"

struct Preset { juce::String name, note, reference; std::map<juce::String, float> values; };
struct Library
{
    int revision = 0;
    std::vector<std::vector<Preset>> sounds;     // one list per artist, in the order of artists()

    const Preset* find (size_t artist, const juce::String& name) const;
    static std::shared_ptr<const Library> parse (const juce::String& json);      // null when the file is damaged or made for a newer format
    static std::shared_ptr<const Library> newest (const juce::File& downloaded); // never null
};
bool isNewer (const juce::String& version, const juce::String& than);
