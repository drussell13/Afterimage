# Afterimage

Afterimage is a shoegaze and indie ambience pedal for Windows. It runs as a VST3 in Ableton Live and as a standalone app for playing through an audio interface.

![Afterimage's cherry-blossom faceplate and eight controls with the Wide Guitar preset selected](Afterimage/Assets/afterimage-render.png)

## Controls

| Control | What it does |
| --- | --- |
| Delay | Sets the time between echoes from 1 to 2,000 ms. The header also shows the equivalent echo rate in BPM. |
| Feedback | Sets how much of each repeat feeds back into the delay. |
| Mix | Blends the direct and ambience signals. |
| Tone | Darkens successive repeats. |
| Drift | Adds slow pitch movement to the echoes. |
| Space | Blends a dark reverb into the wet signal. |
| Bloom | Softens the attack of the echoes for a swell. |
| Doubler | Blends in two short copies before the delay, pitched 5 cents down on the left and 5 cents up on the right. The effect uses a stereo output. |

The preset dropdown has 20 factory presets in **Guitar**, **Vocal**, and **Bass** folders. Try **Wide Guitar** for stereo doubling, **Shoegaze Wash** for long chord trails, **Close Slap** for vocals, or **Dub Pocket** for bass.

## Build and test on Windows

1. Install Visual Studio 2026 or its Build Tools with the **Desktop development with C++** workload. Set Projucer's global JUCE modules path to your JUCE installation, such as `C:\JUCE\modules`.
2. Open [Afterimage.jucer](Afterimage/Afterimage.jucer) in Projucer and save it to generate the Visual Studio solution.
3. From the repository root, run the following in **PowerShell as Administrator** to build x64 Release and export the VST3 to `C:\Program Files\Common Files\VST3\Test`.

   ```powershell
   .\Build-And-Export.ps1
   ```

   Pass `-Destination "C:\path\to\your\VST3-folder"` to export elsewhere.
4. Rescan plug-ins in Ableton Live. For standalone use, open `Afterimage\Builds\VisualStudio2026\x64\Release\Standalone Plugin\Afterimage.exe` and select your audio interface in the app's audio settings.

## Read the code

| File or folder | What to look for |
| --- | --- |
| [PluginProcessor.cpp](Afterimage/Source/PluginProcessor.cpp) | Start with `processBlock` to follow the signal through Doubler, the feedback delay, Bloom, Space, and the final mix. The factory presets and parameter ranges are near the top. |
| [PluginProcessor.h](Afterimage/Source/PluginProcessor.h) | Processor state, stable parameter IDs, and buffer declarations. |
| [PluginEditor.cpp](Afterimage/Source/PluginEditor.cpp) | Preset folders, knob bindings, faceplate drawing, and layout. |
| [PluginEditor.h](Afterimage/Source/PluginEditor.h) | Editor controls and the custom rotary knob renderer declaration. |
| [Assets](Afterimage/Assets) | The cherry-blossom faceplate and the editor render shown above. |
| `Afterimage/JuceLibraryCode/` | Projucer-generated code and embedded faceplate data. |
| `Afterimage/Builds/` | Generated Visual Studio projects and local build outputs. |
