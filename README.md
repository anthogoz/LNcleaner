# LNcleaner

Removes background noise from a vocal, live. One slider, zero latency.

LNcleaner is free and open source, with no paid version and no locked features. It works entirely offline: no account, no activation, no telemetry, no update check.

<img src="docs/screenshots/ui-2-main.png" width="320" alt="LNcleaner main screen">

## This is version 0.5

LNcleaner works, but it has not been tested on enough machines yet to be called 1.0. That will only happen once people have used it on many different computers, in many DAWs and with many voices and microphones.

| | Format | Tested so far |
|---|---|---|
| Windows 10 and 11 | VST3 | By hand in Fender Studio Pro on Windows 11, plus automatic validation |
| | CLAP | Automatic validation only |
| | Standalone app | Automatic tests only |
| macOS 11 and later | VST3, AU, CLAP, app | Automatic validation on Apple Silicon only. Not tried on Intel or in a DAW yet |
| Linux x86_64, Ubuntu 22.04 or later | VST3, LV2, CLAP, app | Automatic validation only. Not tried in a DAW yet |

## How it works

LNcleaner is a **multiband expander**. An expander is the opposite of a compressor: instead of turning loud sounds down, it turns quiet sounds down even more. Here, the quiet sound is the noise left between and around your words.

1. **Listen in bands.** The sound is analysed in 16 frequency bands, from rumble to hiss.
2. **Learn the noise.** In each band, LNcleaner measures how loud the background is when you are not singing, and keeps that up to date by itself. There is no Learn button.
3. **Decide band by band.** A band where your voice rises clearly above the noise is left alone. The others are turned down. This is how an "s" can pass in the highs while the rumble stays low.
4. **Turn down with filters.** The level of each band is changed with simple equaliser-style filters that work sample by sample. That is why there is no latency.

It is not an AI model and not a spectral denoiser. Those can also remove noise that sits right under the voice, but they usually add latency. LNcleaner lowers a band or leaves it alone, so noise in the same band as your voice stays there while you sing.

## Mostly vibe coded

LNcleaner is mostly vibe coded: an AI wrote most of the code, while a human decided what it should do and tried it in a DAW, version after version. Automatic tests check the sound processing, the plugin and its interface, but they do not replace experienced eyes and ears. If you know audio code, your review is very welcome.

## Help make it better

LNcleaner is a collaborative project, and every Lnkhey plugin will be. You do not need to write code to take part: telling us how it behaves on your setup is the most useful thing you can do right now.

- **It works?** [Say so](../../issues/new/choose), with your system, your DAW and your microphone. That is how we get to 1.0.
- **Something is wrong?** [Report it](../../issues/new/choose), even if you are not sure it is a bug.
- **Something could be simpler or sound better?** [Suggest it](../../issues/new/choose).
- **You write code?** Read [CONTRIBUTING.md](CONTRIBUTING.md).

## Install

Download the file for your system from the [Releases page](../../releases).

- **Windows**: run the installer. It is not signed yet, so Windows may show a warning: choose *More info*, then *Run anyway*.
- **macOS**: open the package. It is not signed by Apple yet, so macOS will block it the first time: go to *System Settings > Privacy & Security* and choose *Open Anyway*.
- **Linux**: extract the archive and run `./install.sh`. It installs for your user only.

Then rescan plugins in your DAW and put LNcleaner first on your vocal track, before any compressor. A compressor brings the noise back up, which makes it harder to remove afterwards.

## Use

1. Leave about a second of silence before you sing, so LNcleaner hears the noise on its own.
2. Raise **Amount** until the noise stops bothering you. Around 40 to 50% is a good start.
3. If the ends of words start to disappear, lower it.

The number shows how much is being removed right now: about 17 dB in a pause at 50%, and up to 26 dB at 100%.

Drag the block to change its value, double-click to type one, Alt+click to reset it.

In the standalone app, choose your microphone in **Audio settings**, put headphones on, then click **Turn input on**.

## Share projects

You can exchange projects with someone who has another version of LNcleaner, older or newer, on another system. Every setting that both versions know is kept.

- Use the same plugin format on both sides: a DAW treats VST3, AU, CLAP and LV2 as different plugins.
- A setting added in a newer version has no effect in an older one, but it is not lost when the project is saved again.

## Known limits

- Made for steady noise: hiss, hum, fans, computers. It will not remove a door, a dog or another voice.
- When the noise is almost as loud as the voice, some of it can come back during pauses, and quiet word endings suffer first.
- If the noise suddenly gets louder, LNcleaner needs a pause of about a second to learn it again.
- Made for a single voice, not for full mixes.

## Build

You need CMake 3.22 or later and a C++20 compiler: Visual Studio 2019, Xcode 16 or GCC 11, or later. JUCE and the CLAP libraries are downloaded on the first run.

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

The plugins end up in `build/LNcleaner_artefacts/Release`. On Linux, install the packages listed in [the build workflow](.github/workflows/build.yml) first.

The signal processing in `dsp/` does not depend on JUCE or on any plugin format.

## Licence

[GNU AGPL v3](LICENSE). You can use LNcleaner for any music, commercial or not. If you share a modified version, share its source code under the same licence.

LNcleaner is built with [JUCE](https://juce.com) and uses the [Inter](https://rsms.me/inter/) typeface. See [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt). VST and ASIO are trademarks of Steinberg Media Technologies GmbH.

The voices used to measure and tune the sound come from [vocadito](https://zenodo.org/records/5578807), licensed under CC BY 4.0. They are not included in this repository.
