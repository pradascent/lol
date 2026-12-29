LOL — Binary Electric Violet / Cyber Cyan UI update

This update modifies the real JUCE editor source. It is not a replacement
screenshot or a static skin.

Changed files
-------------
PluginEditor.cpp
    - Vector-rendered binary 0/1 knob scales and 8-bit binary value readouts.
    - Binary digits drawn along the live Timbre waveform, Filter curve and ADSR.
    - Animated 0/1 streams in the UI background and preset browser.
    - Violet/magenta/cyan/blue styling for knobs, controls and graphs.
    - Uses the supplied 1672x941 Sound background as the actual editor backdrop.

CMakeLists.txt
    - Adds sound_bg.png to juce_add_binary_data so the editor can load it from
      the compiled plugin resources.

sound_bg.png, presets_bg.png
    - Re-coloured for the Electric Violet + Cyber Cyan palette.

The audio engine files (PluginProcessor.cpp/.h), parameter definitions,
preset data, and editor header are unchanged in this update.

Install into an existing checkout
---------------------------------
1. Close FL Studio and make a backup of the current project folder.
2. Copy the files in this update ZIP into the project root, replacing files
   with the same names. Keep the two PNG files beside CMakeLists.txt.
3. Configure and build the VST3 from the project root:

      cmake -S . -B build -A x64
      cmake --build build --config Release

4. In GitHub Actions, use the existing Windows build workflow and download its
   LOL-VST3 artifact after the build succeeds.

Validation status
-----------------
The source edits and asset references were checked in this session. A complete
VST3 compile was not possible here because CMake could not resolve/download the
JUCE 8.0.6 Git repository in the build environment. Run the Windows build above
before replacing the installed plugin. No audio-engine source was changed.
