// Looks for a newer release on GitHub, fetches new sounds by itself and installs a new version when asked.
// One copy is shared by every open instance of the plugin.
#pragma once
#include "Library.h"

class Updater : public juce::ChangeBroadcaster, juce::Thread
{
public:
    enum State { Idle, Checking, UpToDate, Available, Installing, NeedsRestart, Failed };
    struct Status { State state = Idle; juce::String version, notes, message; double progress = 0; };

    Updater(); ~Updater() override;
    void checkIfDue();                 // once the window opens, at most every few hours, unless switched off
    void check(); void install();
    Status status() const; std::shared_ptr<const Library> library() const;
    bool autoCheck() const; void setAutoCheck (bool);
    static juce::String releasePage();
    static juce::File dataDir();

private:
    void run() override; void doCheck(); void doInstall();
    bool fetch (const juce::String& name, juce::MemoryBlock&, size_t limit, double expected);
    void set (State, const juce::String& message = {});
    juce::CriticalSection lock; Status st; std::shared_ptr<const Library> lib; juce::var manifest;
    std::unique_ptr<juce::WebInputStream> web; juce::PropertiesFile settings; bool wantInstall = false;
};
