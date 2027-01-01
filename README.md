# Tone Shelf

One guitar plugin with a shelf of artist-inspired sounds and a classic amp. Pick an artist or the amp, pick a sound, play. It runs in REAPER and other DAWs as a VST3, or on its own as an app, and it updates itself.

| Artist | Sounds |
|---|---|
| Jack Garratt (*Phase*) | Weathered, Falling, Direct Clean, Washed Out, Amp Breakup, Wall of Drive, Octave Lead, Off-Grid Pump |
| Polyphia (*New Levels New Devils*) | Snap Clean, Wide Clean, Voice Lead, Breakup, Singing Lead, Heavy Riff |
| Avralize (*liminal*) | Snap Clean, Thump Clean, Groove Crunch, Tight Heavy, Wide Heavy, Pulse Heavy, Solo Lead, Tape Haze |
| Plini | Glass Clean, Dream Clean, Mellow Lead, Soaring Lead, Triple Octave Lead, Heavy Octave Fuzz, Clear Heavy |
| VOX AC30 (the amp) | Chime Clean, Warm Normal, Linked Breakup, Dotted Echo, Echo Twang, Tremolo Sway, Cranked Crunch, Boosted Lead |
| Architects | Grind Heavy, Crushing Heavy, Octave Heavy, Fuzz Heavy, Flutter Lead, Cold Clean, Ghost Pad |
| Billy Talent | Punch Crunch, Staccato Edge, Wall Heavy, Woolly Heavy, Squeezed Lead, Ringing Clean, Tremolo Clean |

These are general tones with a song or rig as a pointer, except "Weathered" and "Falling", which aim at the songs. Every knob position is an estimate; none was matched against a recording. Unofficial, and not connected with any artist or gear maker.

The AC30 follows the real circuit: the Top Boost tone network is solved from its component values, and distortion starts in the output valves, which have no negative feedback. Valve behaviour and the speakers are approximations, not measurements of a real amp. VOX is a trademark of its owner.

## Install on Fedora (64-bit Intel/AMD, Fedora 40 or newer)
1. Download `Tone-Shelf-Linux.zip` from the [latest release](https://github.com/MSGrishna/tone-shelf/releases/latest), unzip it, open a terminal in the `Tone Shelf` folder and run `./install.sh`. No root needed. It puts the plugin in `~/.vst3` and the app in your applications menu.
2. In REAPER, open Options > Preferences > Plug-ins > VST, check that `~/.vst3` is in the path list and click Re-scan. Add a track, click FX and add "Tone Shelf". Arm the track, pick your guitar's input and turn on record monitoring to hear it. REAPER records the dry guitar, so you can change the sound afterwards.
3. To play without REAPER, open the app, click Settings and set "Audio device type" to JACK (PipeWire provides it). Choose your interface as input and output, then untick "Mute audio input". Use headphones so the guitar does not feed back.

If the delay between playing and hearing is noticeable, run `pw-metadata -n settings 0 clock.force-quantum 128`; use `0` instead of `128` to undo it. If JACK is not listed, run `sudo dnf install pipewire-jack-audio-connection-kit`. `./install.sh remove` uninstalls everything.

## Using it
- Plug into the interface's instrument (Hi-Z) input. Turn INPUT until your hardest strums reach the shaded band on the IN meter.
- INPUT, GATE and HUMBUCKER belong to your guitar and stay put when you change artist or sound. Every artist keeps its own knob settings, so you can switch back and forth. The artist can also be automated in the DAW.
- For heavy sounds use the bridge humbucker with HUMBUCKER off, and raise GATE if you hear hiss in the rests. For clean sounds on full humbuckers, turn HUMBUCKER on.
- **Thicken**, at the bottom, is for playing alone. DOUBLE adds a second take of your playing through its own amp (you on the left, the take on the right), and BASS adds a bass guitar an octave under your lowest notes. It adds no delay to your own playing, works with every sound and is off by default. DOUBLE needs a stereo track, and roughly doubles the processor load.
- **Help** explains every control of the selected artist. Holding the pointer over a control shows the same text.
- **EQ** shapes the finished sound. Press Listen and play for 8 seconds, and it evens out what sticks out. Or press a word for what bothers you (Boomy, Muddy, Harsh and so on), or drag the dots. Switching EQ ON off and on compares at the same volume. Every sound remembers its own EQ. It starts switched off.
- **Tuner** sits next to EQ. It reads the dry guitar, shows any note down to the lowest seven-string tunings (A = 440 Hz) and mutes the output until you close it. In a DAW the track must be armed with monitoring on, so the plugin hears you.
- Tempo effects follow the DAW. The app has its own TEMPO knob.

## Updates
When its window opens, the plugin asks GitHub for a newer version at most every six hours. New sounds load right away and never change knobs in a saved project. A new plugin version waits for you to click "Update to ..."; it is checked against its published checksum, installed for your user only, and used after you restart the DAW. Turn checking off under Updates > Check automatically.

## Build it yourself
    sudo dnf install cmake gcc-c++ git libcurl-devel alsa-lib-devel jack-audio-connection-kit-devel freetype-devel fontconfig-devel libX11-devel libXext-devel libXrandr-devel libXinerama-devel libXcursor-devel
    cmake -B build && cmake --build build --parallel && linux/package.sh build

## Publishing a change
Pushing to `main` builds, tests and publishes a release by itself when one of these numbers went up:
- **Sounds only:** edit `presets/presets.json` and raise `revision`. Controls left out of a sound use their default. If a sound uses a control that older versions lack, add `"needs": "1.2.0"` to it.
- **Plugin:** raise `VERSION` in `CMakeLists.txt`. Say what is new in `NOTES.txt`.

To add an artist, write an engine and a controls file with its help texts in `Source/artists`, add it at the end of `Source/Artists.cpp`, and add its sounds to `presets.json`. `Source/Processor.cpp` runs the engines, `Thicken.h` adds the second take and the bass, `Eq.h` holds the EQ and the rules by which it sets itself, `Editor.cpp` draws the window and `Updater.cpp` handles updates. `tests/tests.cpp` checks all of it.

Built with JUCE 7. Licensed under GPLv3.
