# Distortion At Home

A free distortion with a lot of modes and one big knob, built with JUCE. VST3 and Standalone on Windows, macOS and Linux, plus AU on macOS. From **At Home Audio**.

Free and open source under the GNU AGPLv3 (see [License](#license)). Made by At Home Audio, with the code written by Claude, an AI. See [Credits](#credits).

## Download and install

Get the latest version from the [Releases page](https://github.com/AtHomeAudio/Distortion-At-Home/releases). Pick the file for your system; **INSTALL.txt** inside has the details.

- **Windows:** copy `VST3\Distortion At Home.vst3` into `C:\Program Files\Common Files\VST3`, then rescan in your DAW. `Standalone\Distortion At Home.exe` runs without installing.
- **macOS** (Apple Silicon + Intel, macOS 11+): copy the VST3 to `~/Library/Audio/Plug-Ins/VST3` and the AU to `~/Library/Audio/Plug-Ins/Components`. The builds aren't notarized by Apple, so you need to run the one-time `xattr` command from INSTALL.txt, or macOS will call the plugin "damaged".
- **Linux:** copy the VST3 to `~/.vst3`.

## What's in it

Two ways to use it, switched in the header:

- **CRANK:** pick a mode, turn the big DRIVE knob. AUTO GAIN keeps the level roughly where it was, so louder doesn't fool you into thinking it's better.
- **SHAPE:** every control, plus the curve itself: input level along the bottom, output up the side, with the live signal riding along it as dots.

### Modes

| Mode | What it does | SHAPE knob |
|---|---|---|
| Overdrive | diode-style soft clipping | asymmetry (negative half clips earlier: even harmonics) |
| Saturation | smooth, tape-ish | warmth |
| Soft Clip | classic soft clipper | knee, from hard to very soft |
| Hard Clip | brick wall | rectify: squashes the negative half, all the way to half-wave |
| Foldback | the signal folds back on itself instead of clipping | smooths the corners of the folds |
| Sine | runs the signal through a sine | extra harmonics |
| Quantize | bit crushing | bit depth (12 down to 1) |
| Draw | your own curve | smoothing |

Draw mode: click and drag in the curve box. SYMMETRIC mirrors what you draw onto the other half; LINEAR, S-CURVE and FLIP reset or flip it. The curve is saved in presets and in your project.

### The rest

- **BIAS** shifts the signal before the curve for lopsided distortion.
- **CRUSH** is sample-rate reduction after the curve.
- **LOW CUT** before the distortion, **HIGH CUT** after it.
- **MIX** blends with the dry signal. The dry side is delayed to match the oversampling, so there's no phasing at 50%.
- 8x oversampling (linear phase), so the folds and clips alias a lot less than they could. Latency is 65 samples at any sample rate; your DAW compensates for it.
- Presets (17 factory, save your own), undo/redo, themes shared with the other At Home Audio plugins, window sizes from 75% to 200%.

There may or may not be a horse.

## Build from source

You need CMake 3.22+ and a C++20 compiler: Visual Studio 2022+ on Windows, Xcode on macOS, GCC or Clang on Linux. If JUCE isn't at `C:\JUCE`, CMake downloads JUCE 9.0.1 for you (or pass `-DJUCE_DIR=/path/to/JUCE`).

```powershell
cmake -S . -B build
cmake --build build --config Release
```

- **macOS:** add `-G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` to the first line for a build that runs on both Apple Silicon and Intel.
- **Linux:** add `-DCMAKE_BUILD_TYPE=Release`, and install the packages listed in `.github/workflows/build.yml` first.

Built files land in `build/DistortionAtHome_artefacts/Release/` (VST3, AU, Standalone). `python tools/package.py` turns them into the same zip that goes on the Releases page, in `dist/`.

`build\Release\DistortionTest.exe <dir>` is the offline test tool. It runs every mode and factory preset over a test loop (levels, auto gain, latency, state, undo) and screenshots the UI. Turn it off with `-DAHA_BUILD_TESTS=OFF`.

## Making a release

1. Bump `VERSION` in `CMakeLists.txt` and add a section for it to `CHANGELOG.md`.
2. Commit, then tag and push: `git tag v1.2.3` and `git push origin main v1.2.3`.
3. GitHub Actions builds Windows, macOS and Linux and creates a **draft** release with the three downloads, using the CHANGELOG section as release notes. Check it on the Releases page, then publish.

## Credits

- **At Home Audio**: the idea, feature design and direction, and testing in a real DAW.
- **Code**: written by Claude (Anthropic's AI assistant), directed and tested by At Home Audio. The full source is here, along with the test tool (`tools/RenderTest.cpp`).
- The horse is the chess knight from your system's symbol font.
- Built with [JUCE](https://juce.com). VST is a registered trademark of Steinberg Media Technologies GmbH.

## License

Copyright (C) 2026 At Home Audio

Distortion At Home is free software: you can redistribute it and/or modify it under the terms of the GNU Affero General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version.

It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU Affero General Public License for more details.

The full licence text is in [LICENSE](LICENSE). In short: you can use, change and share it, but anything you release that's built on it has to be open source under the same licence.

Third-party code: [JUCE](https://github.com/juce-framework/JUCE) (AGPLv3) and the Steinberg VST3 SDK (MIT, included with JUCE).
