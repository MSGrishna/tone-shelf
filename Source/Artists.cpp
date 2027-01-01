#include "artists/JackGarratt.h"
#include "artists/Polyphia.h"
#include "artists/Avralize.h"
#include "artists/Plini.h"
#include "artists/BillyTalent.h"

const std::vector<Artist>& artists()
{
    static const std::vector<Artist> all { jackGarratt(), polyphia(), avralize(), plini(), billyTalent() };   // append only
    return all;
}

juce::String helpFor (size_t artist, const juce::String& id)
{
    static const Help shared {
        { "INPUT", "Matches the plugin to your guitar. These stay as you set them when you change artist or sound." },
        { "*input", "Turn it until your hardest strums reach the shaded band on the IN meter. All distortion depends on this level." },
        { "*gate", "Silences hiss and hum between notes. Raise it if you hear noise in the rests, lower it if notes get cut off. Fully left is off." },
        { "*humbucker", "Turn on for clean sounds with a full humbucker: thins it toward a single coil. Leave off for heavy sounds." },
        { "*tempo", "Speed for the effects that follow the beat. Only in the app; in a DAW they follow the project." } };
    for (auto* list : { &artists()[artist].help, &shared }) for (auto& h : *list) if (id == h.first) return h.second;
    return {};
}
