# Feedback Bloom: guitar-style amp feedback (JUCE 8, VST3 + AU + Standalone)

Feedback Bloom puts any instrument (built for a Rhodes) inside the loop that makes a guitar feed back. The amp plays into the room, the room shakes the strings, and the strings play back into the amp. Notes swell, hold, and jump up to the octave or the 12th, the way a guitar does in front of a loud amp.

```
input ─► strings (56 tuned waveguides, A1–E6) ─► amp (drive, ADAA tanh clip, tone, cab) ─┬─► overtone compressor ─► mix/volume ─► limiter ─► out
              ▲                                                               │
              └── room: delay (distance + angle + sway), air loss, harmonic tilt ◄─┘
```

## Layout
- `Source/FeedbackLoop.h`: the whole DSP in plain C++17 (no JUCE). It runs sample by sample in fixed 64-sample chunks, so it behaves the same at any host block size. The clipper uses first-order antiderivative anti-aliasing. Block oversampling isn't used because its latency would sit inside the loop and change which harmonics bloom. The overtone compressor and the limiter sit after the point where the speaker feeds the room, so they shape what you hear without changing how the loop blooms. The limiter looks ahead 1.5 ms (72 samples at 48 kHz), and the plugin reports that latency to the host.
- `Source/PluginProcessor.*`: parameters, six presets (host programs), state. Stereo or mono in, summed to one loop, the same signal on every output.
- `Source/PluginEditor.*`: the UI. The strings display (orange = being fed back), a big DAMP button (hold it), Hold, a preset menu, Comp and Limiter GR meters, and 19 knobs.
- `Tests/RenderTest.cpp`: offline render test, UI snapshot and VST3 load check.
- `prototype/index.html`: the browser prototype, with a test sound bank (tones, synthesized Rhodes, guitar pluck) and live input. Serve it with `python3 -m http.server` in `prototype/` and open http://localhost:8000.

## Controls
| Group | Control | What it does |
|---|---|---|
| Player | Distance, Angle, Sway | How far and at what angle you stand from the amp. Angle shifts the loop's phase and picks which harmonic blooms. Sway moves it slowly, so harmonics jump. |
| Loop | Feedback, Harmonic, Focus, Release, Hold | Loop gain; pull toward upper harmonics; which strings join in (low = all, high = only the played notes); how long a note keeps feeding after it fades; keep feeding forever. |
| Strings | Sustain, Sympathy | String ring time (slower, smoother bloom); how much the input itself rings the strings. |
| Amp | Drive, Tone, Squeal | Grit and compression; tone; the microphonic pickup whistle. |
| Dynamics | Threshold, Focus, Split, Speed, Limiter | Overtone compressor (6:1, soft knee). Lower Threshold tames more; watch Comp GR. Focus 0% compresses the whole sound, 100% only the band above Split, so the fundamental stays put while loud overtones get held down. Speed runs from slow and smooth to fast. Limiter is a look-ahead peak limiter: nothing gets past its ceiling. Threshold +6 dB turns the compressor off. |
| Output | Mix, Volume | Volume 50% = −6 dB, 100% = 0 dB. |
| | DAMP | The hand on the strings. Hold it to choke the loop. It's also an automatable parameter. |

## Build (macOS, Apple Silicon)
Requires CMake ≥ 3.22 and Ninja. JUCE 8.0.10 is a git submodule.

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build build
```

The build copies `Feedback Bloom.vst3` and `Feedback Bloom.component` into `~/Library/Audio/Plug-Ins/`. The standalone app is in `build/FeedbackBloom_artefacts/Release/Standalone/`. Use it to play a real Rhodes through your audio interface, with headphones.

## Checks
```bash
auval -v aufx Fbl1 Fdbk
./build/RenderTest_artefacts/Release/RenderTest --snapshot ui.png --vst3 ~/Library/Audio/Plug-Ins/VST3/"Feedback Bloom.vst3"
```
