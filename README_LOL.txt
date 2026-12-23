LOL VST3 - source update

Replace these four files in the ROOT of the GitHub repository:
PluginProcessor.h
PluginProcessor.cpp
PluginEditor.h
PluginEditor.cpp

Keep the existing CMakeLists.txt and GitHub Actions workflow unchanged for this update.
The project uses JUCE 8.0.6 and C++17 as in the existing repository.

New in this build:
- third oscillator layer with level and detune controls
- ADSR sample-rate setup and smoother release range/drag behavior
- additional reverb mix control
- expanded 14-control interface with separated panels and no overlapping slider rows
- randomize includes the new parameters

Build validation is still required in GitHub Actions. This source package has not been compiled in the user's GitHub runner yet.
