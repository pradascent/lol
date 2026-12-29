LOL — Binary Electric Violet / Cyber Cyan theme

This update changes only PluginEditor.cpp. PluginEditor.h is included unchanged as the matching header from the supplied LOL-windows-design.zip source. The audio processor, DSP, parameters, presets and CMake project are unchanged.

Install:
1. Back up your current PluginEditor.cpp.
2. Copy PluginEditor.cpp and PluginEditor.h from this package into the LOL project root.
3. Keep the existing PluginProcessor.cpp, PluginProcessor.h, CMakeLists.txt, WaveEditor.h and assets.
4. Build with: cmake --build build --config Release

Visual changes: binary 0/1 logo, digit-ring controls, binary graph texture, matrix details on all pages, dark navy glass panels, Electric Violet + Cyber Cyan palette.

Note: this source update was checked for the intended replacement points and file consistency, but a JUCE build was not run in this environment. Run the GitHub Actions Windows build before using the VST3 in FL Studio.
