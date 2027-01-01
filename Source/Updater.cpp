#include "Updater.h"
#include <juce_cryptography/juce_cryptography.h>
#include <filesystem>
using namespace juce;

static File pluginBundle() { return File::getSpecialLocation (File::userHomeDirectory).getChildFile (".vst3/Tone Shelf.vst3"); }
static File appBinary()    { return File::getSpecialLocation (File::userHomeDirectory).getChildFile (".local/bin/tone-shelf"); }
// The version on disk can be newer than the one running, when an update is waiting for a restart.
static String versionOnDisk() { return pluginBundle().getChildFile ("Contents/Resources/version.txt").loadFileAsString().trim(); }

File Updater::dataDir() { return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Tone Shelf"); }
String Updater::releasePage() { return "https://github.com/" TS_REPO "/releases/latest"; }
static File soundsFile() { return Updater::dataDir().getChildFile ("presets.json"); }

Updater::Updater() : Thread ("Tone Shelf updater"), lib (Library::newest (soundsFile())),
    settings (dataDir().getChildFile ("settings.xml"), [] { PropertiesFile::Options o; o.millisecondsBeforeSaving = 0; return o; }())
{
    if (isNewer (versionOnDisk(), TS_VERSION)) { st.state = NeedsRestart; st.version = versionOnDisk(); }
}
Updater::~Updater()
{
    signalThreadShouldExit();
    { const ScopedLock l (lock); if (web) web->cancel(); }
    stopThread (15000);
}

Updater::Status Updater::status() const { const ScopedLock l (lock); return st; }
std::shared_ptr<const Library> Updater::library() const { const ScopedLock l (lock); return lib; }
bool Updater::autoCheck() const { return settings.getBoolValue ("autoCheck", true); }
void Updater::setAutoCheck (bool b) { settings.setValue ("autoCheck", b); settings.saveIfNeeded(); }
void Updater::set (State s, const String& m) { { const ScopedLock l (lock); st.state = s; st.message = m; } sendChangeMessage(); }

void Updater::checkIfDue()
{
    const auto now = Time::currentTimeMillis();
    if (! autoCheck() || std::abs ((double) now - settings.getDoubleValue ("lastCheck")) < 6 * 3600 * 1000.0) return;
    check();
}
void Updater::check()
{
    if (isThreadRunning()) return;
    settings.setValue ("lastCheck", (double) Time::currentTimeMillis()); settings.saveIfNeeded();
    wantInstall = false; set (Checking); startThread();
}
void Updater::install()
{
    if (isThreadRunning() || status().state != Available) return;
    wantInstall = true; set (Installing); startThread();
}
void Updater::run() { if (wantInstall) doInstall(); else doCheck(); }

bool Updater::fetch (const String& name, MemoryBlock& out, size_t limit, double expected)
{
    { const ScopedLock l (lock); web = std::make_unique<WebInputStream> (URL (String (TS_UPDATE_URL) + name), false); }
    web->withConnectionTimeout (10000).withNumRedirectsToFollow (5);
    bool ok = ! threadShouldExit() && web->connect (nullptr) && web->getStatusCode() == 200;
    out.reset(); HeapBlock<char> buf (65536); double shown = 0;
    while (ok && ! threadShouldExit())
    {
        const int n = web->read (buf, 65536);
        if (n <= 0) break;
        out.append (buf, (size_t) n); ok = out.getSize() <= limit;
        if (expected > 0) { const double p = jmin (1.0, (double) out.getSize() / expected); { const ScopedLock l (lock); st.progress = p; } if (p - shown > 0.02) { shown = p; sendChangeMessage(); } }
    }
    { const ScopedLock l (lock); web.reset(); }
    return ok && ! threadShouldExit();
}
static bool matches (const MemoryBlock& m, const var& hash) { return SHA256 (m).toHexString() == hash.toString().toLowerCase() && hash.toString().length() == 64; }

void Updater::doCheck()
{
    MemoryBlock m;
    if (! fetch ("update.json", m, 100'000, 0)) return set (Failed, "Could not reach GitHub to look for updates.");
    const var v = JSON::parse (m.toString()); const String version = v["version"].toString();
    if (version.isEmpty()) return set (Failed, "The update information could not be read.");
    bool newSounds = false;
    if ((int) v["sounds"]["revision"] > library()->revision && fetch ("presets.json", m, 4'000'000, 0) && matches (m, v["sounds"]["sha256"]))
        if (auto fresh = Library::parse (m.toString()); fresh != nullptr && fresh->revision > library()->revision)
        {
            dataDir().createDirectory(); soundsFile().replaceWithData (m.getData(), m.getSize());
            const ScopedLock l (lock); lib = fresh; newSounds = true;
        }
    if (threadShouldExit()) return;
    { const ScopedLock l (lock); manifest = v; st.version = version; st.notes = v["notes"].toString(); st.progress = 0; }
    if (! isNewer (version, TS_VERSION)) return set (UpToDate, newSounds ? "New sounds were added." : "You have the latest version.");
    if (! isNewer (version, versionOnDisk()) && versionOnDisk().isNotEmpty()) return set (NeedsRestart);
    set (Available);
}

void Updater::doInstall()
{
    const var pkg = manifest["linux"]; MemoryBlock m;
    // Only replaces what install.sh put there. A copy somewhere else is left for its owner to update.
    const auto real = [] (const File& f) { std::error_code e; const auto q = std::filesystem::weakly_canonical (f.getFullPathName().toStdString(), e); return e ? f : File (String (q.string())); };   // the home folder can be a link
    const auto self = real (File::getSpecialLocation (File::currentExecutableFile));
    if (! (SystemStats::getOperatingSystemType() == SystemStats::Linux && (self.isAChildOf (real (pluginBundle())) || self == real (appBinary()))))
        return set (Failed, "This copy was not installed with install.sh, so it can't update itself. Download the new version instead.");
    InterProcessLock only ("tone-shelf-update"); if (! only.enter (0)) return set (Failed, "Another window is already updating.");
    if (! fetch ("Tone-Shelf-Linux.zip", m, 200'000'000, pkg["size"])) return set (Failed, "The download did not finish. Nothing was changed.");
    if (! matches (m, pkg["sha256"])) return set (Failed, "The download was damaged. Nothing was changed.");

    const auto dir = dataDir().getChildFile ("update"); dir.deleteRecursively(); dir.createDirectory();
    MemoryInputStream in (m, false); ZipFile zip (in);
    const auto script = dir.getChildFile ("Tone Shelf/install.sh");
    if (zip.uncompressTo (dir).failed() || ! script.existsAsFile()) { dir.deleteRecursively(); return set (Failed, "The update could not be unpacked. Nothing was changed."); }
    ChildProcess p; const bool ran = p.start (StringArray { "/bin/sh", script.getFullPathName() }); const String log = ran ? p.readAllProcessOutput() : String();
    if (ran) p.waitForProcessToFinish (30000);
    dir.deleteRecursively();
    if (versionOnDisk() != status().version) return set (Failed, "The installer stopped: " + log.trim().fromLastOccurrenceOf ("\n", false, false));
    set (NeedsRestart);
}
