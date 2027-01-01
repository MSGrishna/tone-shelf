#include "artists/JackGarratt.h"
#include "artists/Polyphia.h"
#include "artists/Avralize.h"
#include "artists/Plini.h"
#include "artists/Ac30.h"
#include "artists/Architects.h"
#include "artists/BillyTalent.h"

const std::vector<Artist>& artists()
{
    static const std::vector<Artist> all { jackGarratt(), polyphia(), avralize(), plini(), ac30(), architects(), billyTalent() };   // append only
    return all;
}

juce::String helpFor (size_t artist, const juce::String& id)
{
    static const Help shared {
        { "INPUT", "Matches the plugin to your guitar. These stay as you set them when you change artist or sound." },
        { "*input", "Turn it until your hardest strums reach the shaded band on the IN meter. All distortion depends on this level." },
        { "*gate", "Silences hiss and hum between notes. Raise it if you hear noise in the rests, lower it if notes get cut off. Fully left is off." },
        { "*humbucker", "Turn on for clean sounds with a full humbucker: thins it toward a single coil. Leave off for heavy sounds." },
        { "*tempo", "Speed for the effects that follow the beat. Only in the app; in a DAW they follow the project." },
        { "eqOn", "Turns certain ranges of the finished sound up or down, after the amp and effects. Each sound remembers its own EQ. Switching it off and on compares before and after at the same volume." },
        { "eqListen", "Hears you play for 8 seconds, then evens out what sticks out or is missing. Dark sounds stay dark and bright ones bright. With the BASS of Thicken on, it leaves the lows alone. It is a starting point: trust your ears." },
        { "eqWords", "Name what you hear, such as Boomy or Harsh, and the right ranges move one small step." },
        { "eqDots", "Drag up for more and down for less, or sideways to aim at another pitch. Double-click puts a dot back." },
        { "eqLowCut", "Removes everything below this point. It clears rumble and leaves room for a bass. Fully left is off." },
        { "eqBody", "Weight and thump. Too much is boomy, too little is thin." },
        { "eqWarmth", "Fullness of chords. Too much is muddy, too little is cold." },
        { "eqMids", "The voice of the guitar. Too much is nasal, too little is hollow." },
        { "eqBite", "Pick attack and clarity. Too much is harsh, too little is blunt." },
        { "eqAir", "Shine at the top. Too much is fizzy, too little is dark." },
        { "eqHighCut", "Removes everything above this point, such as fizz and hiss. Fully right is off." },
        { "*thick", "For playing alone: fills out the sound the way a full recording does. Made for heavy riffs, works with any sound, and stays as you set it when you change artist or sound. Turn it off when you record your own second guitar or bass." },
        { "*thickDouble", "A second take of what you play, with slightly different timing and its own copy of the amp. You hear yourself on the left and the second take on the right, so it needs headphones or two speakers. Roughly doubles the processor load." },
        { "*thickBass", "A bass guitar following your lowest notes an octave down. High notes and solos stay without it. Turn it down if the low strings get muddy." } };
    for (auto* list : { &artists()[artist].help, &shared }) for (auto& h : *list) if (id == h.first) return h.second;
    return {};
}
