# VoxTune — real-time monophonic pitch correction (auto-tune style)

VoxTune is a JUCE-based audio plugin (VST3 / AU) that corrects the pitch of a
monophonic source (voice, solo instrument) in real time:

* **YIN pitch detector** on a 2× decimated stream (65 Hz … 1.2 kHz, ~5 ms hop)
* **Quantizer** to key + scale (13 scales: chromatic, major, minor, harmonic/melodic
  minor, modes, pentatonic, blues) with optional **transpose** (±12 st)
* **Two-tap granular pitch shifter** with equal-power Hann crossfade
* **Retune speed** (0 ms hard snap … 400 ms glide), **amount**, **tolerance** (leave
  small deviations alone), **mix**, **output gain**, **bypass**
* 1586 samples latency at 48 kHz (~33 ms), reported to the host
* Custom dark GUI: tuner arc (detected vs corrected), note name, frequency, live
  piano strip showing scale + detected/target note, level meter, 6 rotary knobs

## Layout

```
Source/
  dsp/PitchEngine.h / .cpp   – DSP core (no JUCE dependency, unit-testable)
  PluginProcessor.h / .cpp   – AudioProcessor, parameters (APVTS), state
  PluginEditor.h / .cpp      – custom-painted editor (arc, keyboard, knobs)
Tests/
  engine_test.cpp            – standalone DSP smoke tests
CMakeLists.txt               – JUCE plugin project (VST3 + AU + test target)
```

## Build

Requirements: CMake ≥ 3.22, a C++17 compiler, JUCE (either a local `JUCE/`
checkout next to `CMakeLists.txt` or fetched automatically via FetchContent),
and on Linux the usual JUCE dev packages: `libasound2-dev libxrandr-dev
libxcursor-dev libxinerama-dev libxcomposite-dev libxext-dev libxrender-dev
libxi-dev libxfixes-dev libfreetype6-dev libfontconfig1-dev`.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target VoxTune_VST3 -j
# result: build/VoxTune_artefacts/Release/VST3/VoxTune.vst3
```

Standalone DSP tests (no JUCE needed):

```bash
g++ -O2 -std=c++17 Tests/engine_test.cpp Source/dsp/PitchEngine.cpp -o engine_test
./engine_test
```

## Parameters

| ID | Range | Default | Notes |
|----|-------|---------|-------|
| `retune` | 0 … 400 ms | 25 ms | 0 = instant snap |
| `amount` | 0 … 100 % | 100 % | how far to pull to the target note |
| `tolerance` | 0 … 50 ct | 0 ct | deviations below this stay untouched |
| `mix` | 0 … 100 % | 100 % | dry/wet |
| `gain` | -12 … +12 dB | 0 dB | output gain |
| `transpose` | -12 … +12 st | 0 | added to the quantized target |
| `key` | C … B | C | scale root |
| `scale` | 13 entries | Major | index into scale table |
| `bypass` | bool | off | passes audio through unchanged |
