#pragma once
#include "Updater.h"
#include "Tuner.h"
#include "Eq.h"
#include "Thicken.h"

class Processor : public juce::AudioProcessor
{
public:
    Processor();
    const juce::String getName() const override { return "Tone Shelf"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }
    // Sounds are chosen in the window: the list can grow while the host is running, which host programs can't.
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void prepareToPlay (double, int) override;
    void reset() override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    size_t artist() const;                                     // the one selected now
    void selectArtist (size_t);
    juce::String soundName (size_t artist) const;
    void applySound (size_t artist, const Preset&);
    EqSettings eq (size_t artist) const;
    void setEq (size_t artist, const EqSettings&);
    static juce::String paramId (size_t artist, const char* id); // "*input" names a shared control

    juce::AudioProcessorValueTreeState state;
    std::array<std::atomic<float>, 2> level {}; std::atomic<float> scale { 1 };
    juce::SharedResourcePointer<Updater> updater;
    TunerFeed tuner; std::atomic<bool> tuning { false }, tunerMutes { true };   // not saved: tuning ends when the window closes
    std::array<AudioFeed<1 << 16>, 2> heard; std::atomic<bool> listening { false };                          // the sound before the EQ, while the EQ page is open
private:
    struct Slot { std::unique_ptr<ArtistEngine> engine, second; std::vector<std::atomic<float>*> raw; std::vector<float> values; juce::String sound; Eq eq; std::array<std::atomic<float>*, 3 + 2 * eqBands> rawEq; std::map<juce::String, EqSettings> eqOf; };   // eqOf: the EQ of the other sounds
    std::vector<Slot> slots; juce::CriticalSection names;
    std::atomic<float>*rawArtist, *rawInput, *rawGate, *rawHumbucker, *rawTempo, *rawThick, *rawDouble, *rawBass;
    thick::Thicken thicken; bool thickWas = false, doubleWas = false;
    std::array<float, 2> run (Slot&, const float* inL, const float* inR, float* l, float* r, int n, const Shared&, Tempo);
    size_t playing = 0; float fade = 1, fadeStep = 0.01f; float mute = 1; bool prepared = false;
};
