# ZandersPlotTwist

[![Quality Gate Status](https://sonarcloud.io/api/project_badges/measure?project=tape-stop_plot-twist&metric=alert_status)](https://sonarcloud.io/summary/new_code?id=tape-stop_plot-twist)

A MIDI plug-in for DAWs (VST3 / AU / AAX / Standalone), built with
[JUCE](https://juce.com). Plot Twist listens to the notes you play, works out how
**unexpected** each one is, and turns that surprise into a modulation signal: a MIDI
CC you can map to any parameter, and a plug-in parameter hosts can read. A repeated
riff fades to nothing; a leap out of the key lights it up.

The user manual is [`docs/manual/index.html`](docs/manual/index.html): open it in a
browser. It covers installing, setting it up in each DAW, every control with its range
and default, and troubleshooting. When you change a control or a default, update the
manual in the same pull request.

```
notes in   C4 E4 G4 E4 | C4 E4 G4 E4 | C4 E4 G4 E4 | C4 E4 F#5 E4
surprise   ▆  ▅  ▄  ▃  | ▂  ▁  ▁  ▁  | ▁  ▁  ▁  ▁  | ▁  ▁  █   ▃
```

Your MIDI passes through untouched. Plot Twist only adds the CC.

## How it hears surprise

Plot Twist predicts each note before it arrives, the way a listener does, and scores
the note by how unlikely the prediction made it: its *information content*, in bits.
The model follows Marcus Pearce's
[IDyOM](https://github.com/mtpearce/idyom): variable-order Markov models (PPM with
interpolated smoothing) over several **viewpoints** of the melody:

- **Pitch interval** from the previous note.
- **Scale degree** in the key Plot Twist hears (a running Krumhansl–Kessler key
  finder). It counts for more as the key becomes clearer.
- **Onset**: the ratio between this gap between notes and the last one, so a sudden
  syncopation or a long pause is surprising too.

Interval and degree are combined into one pitch prediction (an entropy-weighted
geometric mean); the onset prediction adds its own bits. The total, divided by
12 bits and clamped, is the 0–1 surprise.

Each viewpoint has two models, blended with **Blend**:

- a **short-term** model that learns from what you play in this session and slowly
  forgets it (**Memory**), and
- a **long-term** model trained on 1,150 song melodies (see Corpus below), so the
  first notes you play already have sensible expectations.

v1 is **monophonic**: at each onset it takes the highest note (notes within 30 ms
count as one chord). Other notes still pass through and show on the piano roll,
greyed out. A gap of four seconds starts a new phrase.

The engine (`Source/SurpriseEngine.h` and the headers it includes) is header-only
C++17 with no JUCE, allocates nothing after construction, and takes no locks.

## Outputs

- **MIDI through**: every incoming message comes out unchanged, at the same position.
- **CC**: the surprise signal as a 7-bit controller (CC 20 by default, any of 1–119),
  on the channel of the note that triggered it. It is sent only when its value
  changes, checked every 32 samples.
- **Surprise parameter**: a read-only plug-in parameter that follows the signal, for
  hosts that can modulate one plug-in's parameter from another's (Reaper, Bitwig, FL
  Studio's Patcher). It updates at 60 Hz from the message thread. Don't automate it.

## Controls

| Control | Range (default) | What it does |
|---|---|---|
| **Depth** | 0–100% (100%) | How far the signal moves. 100% uses the full CC range. |
| **Curve** | 0–100% (0%) | 0% is linear; higher makes the response exponential, so only the biggest surprises get through. |
| **Attack** | 0 ms–1.00 s (5 ms) | How fast the signal rises to a new note's surprise. |
| **Hold** | 0 ms–2.00 s (100 ms) | How long a note's surprise is held from its onset before it falls. |
| **Release** | 10 ms–5.00 s (400 ms) | How slowly it falls back to zero after the hold. |
| **Memory** | 8–1024 notes (128) | The short-term model's half-life: what it learned counts half as much after this many notes. |
| **Blend** | 0–100% (50%) | 0% predicts only from this session, 100% only from the song corpus. |
| **CC** | CC 1–119 (CC 20) | The controller number the signal is sent on. |
| **Invert** | on / off (off) | Flips each note's surprise, so predictable notes move the signal instead. |
| **Reset** | momentary | Forgets what the short-term model has learned (also automatable). |

The piano roll at the top scrolls with time: each note is coloured by its surprise
(green, amber past 60%, red past 85%) and the output signal is drawn over it.
**LAST** reads the last note's surprise, **OUT** the signal as it leaves.

## Formats, and where it can't be a MIDI effect

| Format | Loads as | Notes |
|---|---|---|
| **AU** (macOS) | MIDI FX (`aumi`) | A true MIDI effect: Logic's MIDI FX slots. No audio buses. |
| **VST3** | Instrument with MIDI out | VST3 has no MIDI-effect type, so Plot Twist is an instrument with a silent stereo output, the way Live and FL Studio host MIDI plug-ins. |
| **AAX** | Instrument with MIDI out | AAX has no MIDI-effect type either. It loads on an Instrument track and publishes a MIDI output node, *ZandersPlotTwist Out*. |
| **Standalone** | App | Takes MIDI from a device and sends it, with the CC, to a MIDI output (e.g. the IAC bus into your DAW). |

## Getting the signal onto another plug-in's parameter

Plot Twist sends **CC 20** unless you change it. In every DAW the idea is the same: route
Plot Twist's MIDI output to something that turns that CC into a parameter move.

### Ableton Live

Live doesn't let a plug-in's MIDI output be MIDI-mapped directly, so pick one:

1. **The CC drives an instrument that listens to it.** Put Plot Twist (VST3) on a MIDI
   track with your clip. On a second MIDI track with the target instrument, set
   *MIDI From* to the first track and *Plot Twist* as the tap point, and arm it or set
   Monitor to *In*. Use the instrument's own MIDI learn on CC 20. Live passes plug-in
   MIDI output on channel 1.
2. **Any parameter, through a loopback port.** On a second MIDI track, *MIDI From* the
   Plot Twist track and *MIDI To* a loopback port (macOS: the IAC Driver bus, enabled
   in Audio MIDI Setup; Windows: [loopMIDI](https://www.tobias-erichsen.de/software/loopmidi.html)).
   In Live's Settings → Link, Tempo & MIDI, turn on **Remote** for that port's input.
   Then MIDI Map any Live or plug-in parameter to CC 20 as you would a hardware knob.
   The standalone app can feed the same port directly.
3. **Live Suite with Max for Live**: Expression Control (or any MIDI-to-parameter
   device) after Plot Twist can map CC 20 to a parameter on the track.

### FL Studio

Plot Twist (VST3) loads as a generator in the Channel Rack.

- In its wrapper's **MIDI** settings set an **output port** (say 1). Any plug-in whose
  input port is 1 now gets Plot Twist's notes and CC 20: use that plug-in's MIDI learn.
- To move a mixer or plug-in parameter: in **Patcher**, load Plot Twist and the target,
  and connect Plot Twist's *Surprise* parameter to the target parameter.

### Logic Pro

Plot Twist (AU) goes in a **MIDI FX** slot on a software instrument track. Its CC goes
into the instrument after it. To move a parameter, add Logic's **Modifier** MIDI FX
after Plot Twist, set its input to CC 20, and use **Learn Plug-in Parameter** to pick the
target. Or use the instrument's own MIDI learn.

### Pro Tools

Plot Twist (AAX) goes as an instrument plug-in on an **Instrument track** (or a MIDI
track routed to it) that carries your notes. Create a second Instrument track with the
target instrument and set its MIDI input to **ZandersPlotTwist Out**. The target gets
the notes and CC 20; use its MIDI learn. Unsigned builds only load in Pro Tools
Developer (see AAX below).

### Reaper and Bitwig

- **Reaper**: Plot Twist's *Surprise* parameter works as a modulation source.
  On the target's parameter, open **Parameter modulation** → *Link from MIDI or FX
  parameter* and pick Plot Twist → Surprise, or *MIDI* → CC 20.
- **Bitwig**: put Plot Twist before the target instrument and add a **MIDI** modulator
  to the target, set to CC 20.

These routes follow each host's documentation. Not all of them have been tried by
hand with Plot Twist yet.

## Corpus

The long-term model is trained on the melodies of the
[OpenScore Lieder Corpus](https://github.com/OpenScore/Lieder), released under
**CC0 1.0** (public domain dedication; its `LICENSE.txt` was checked at commit
`38c5db510224d9facdc4b08d741fc788cfb58ea8`). From every MuseScore 3 score, the first
staff with lyrics (the voice) is taken: 1,150 songs, 173,339 notes. The works used are
listed in [`docs/corpus/works.txt`](docs/corpus/works.txt).

The melodies are baked into `Source/LiederCorpus.h` (pitch and onset only). To
regenerate it from a checkout of the corpus:

```sh
python3 -I tools/make_corpus.py /path/to/Lieder/scores Source/LiederCorpus.h docs/corpus/works.txt
```

The long-term model is built from it once, the first time Plot Twist is loaded, on the
message thread, and shared by every instance.

## Building

JUCE is pulled automatically via CMake `FetchContent` (pinned to `8.0.4`):

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

In locked-down / offline environments, point at a local JUCE checkout instead:

```sh
cmake -B build -DJUCE_PATH=/path/to/JUCE
```

Built plugins land under `build/PlotTwist_artefacts/`.

### AAX (Pro Tools)

On macOS and Windows the build also makes an AAX plug-in,
`build/PlotTwist_artefacts/Release/AAX/ZandersPlotTwist.aaxplugin`. Linux has no AAX,
so it builds VST3 and Standalone only. JUCE 8 ships the AAX SDK in its
`juce_audio_plugin_client` module, so there is nothing extra to download.

Multi-mono and AudioSuite are switched off.

Pro Tools only loads AAX plug-ins signed with PACE's wraptool. An unsigned build
(every local build, and every CI build without the signing secrets) loads only in
**Pro Tools Developer**, which Avid gives to members of its AAX developer programme.
To try it, copy the `.aaxplugin` to `/Library/Application Support/Avid/Audio/Plug-Ins`
(macOS) or `C:\Program Files\Common Files\Avid\Audio\Plug-Ins` (Windows) and open
Pro Tools Developer.

#### Signing

The release workflow signs the AAX with PACE's `wraptool` when these repository
secrets are set, and leaves it unsigned (with a notice in the run) when none are:

| Secret | Used for |
|---|---|
| `PACE_ACCOUNT`, `PACE_PASSWORD` | Your PACE / iLok developer account |
| `PACE_WCGUID` | The wrap configuration GUID PACE gives you for Plot Twist |
| `APPLE_CERTIFICATE_P12`, `APPLE_CERTIFICATE_PASSWORD` | Base64 of your Developer ID Application certificate (`.p12`) and its password (macOS) |
| `APPLE_SIGN_ID` | That certificate's identity, e.g. `Developer ID Application: Name (TEAMID)` (macOS) |
| `WINDOWS_CERTIFICATE_PFX`, `WINDOWS_CERTIFICATE_PASSWORD` | Base64 of your code-signing certificate (`.pfx`) and its password (Windows) |

If only some of a platform's secrets are set the release fails, rather than quietly
shipping an unsigned AAX. `wraptool` comes with PACE's Eden tools and needs iLok
License Manager, neither of which GitHub's hosted runners have, so signed releases
need a runner where they are installed. The workflow looks for `wraptool` on the
`PATH`, at PACE's default macOS location, or at the path in the `PACE_WRAPTOOL`
repository variable. Signing works the same by hand:

```sh
wraptool sign --verbose --account <account> --password <password> --wcguid <wcguid> \
  --signid "Developer ID Application: Name (TEAMID)" \
  --in ZandersPlotTwist.aaxplugin --out signed/ZandersPlotTwist.aaxplugin
```

On Windows, use `--keyfile <cert.pfx> --keypassword <password>` in place of `--signid`.

## Tests

The surprise engine has a headless, framework-free test harness, including the two
checks that define it: a repeated pattern scores low, and an out-of-key leap scores
high. The piano roll's model is tested the same way, and the processor and editor are
tested headlessly too: MIDI through, the CC output, every control, state, and the real
UI rendered offscreen in light and dark and at 2x (on Linux under `xvfb-run`):

```sh
ctest --test-dir build --output-on-failure
```

Set `PLOTTWIST_RENDER_DIR` to a folder to keep the renders as PNGs.

Two more targets, as in CI:

- `-DPLOTTWIST_RT_SANITIZE=ON` builds `rt_check`, which plays four seconds of notes,
  chords, CC changes and resets through `processBlock` under Clang's
  RealtimeSanitizer (Clang 20 or later; Apple's Clang doesn't have it yet).
- `-DPLOTTWIST_BUILD_BENCH=ON` builds `perf_bench`, which times `processBlock` at
  48 kHz / 512 with eight chords per block and writes the result as JSON.

## Layout

```
Source/
  PluginProcessor.{h,cpp}  host wrapper: parameters (APVTS), MIDI through, the CC, the output parameter
  PluginEditor.{h,cpp}     the panel: header, piano roll, Depth dial, knobs, CC window, keys
  ParameterSpecs.h         every parameter's id, range, default, tooltip and readout format
  SurpriseEngine.h         the surprise: viewpoints, short- and long-term models, combination
  PpmModel.h               variable-order PPM models: adaptive (short-term) and frozen (long-term)
  Viewpoints.h             pitch interval, scale degree and onset ratio symbols
  KeyFinder.h              running Krumhansl–Kessler key estimate
  LongTermModel.h          builds the long-term model from the corpus, once per process
  LiederCorpus.h           the corpus melodies (generated by tools/make_corpus.py)
  MelodyTracker.h          picks the highest note of each onset (30 ms chord window)
  SurpriseShaper.h         invert, curve, attack / hold / release, depth
  PianoRollModel.h         the piano roll's notes, curve and geometry (no JUCE)
  PianoRoll.h              draws the piano roll
  SmallKnob.h              a knob with its legend and readout
  CcWindow.h               the CC number window
  RtSafety.h               marks the audio path for RealtimeSanitizer
  Zanders/                 the shared Zanders look (copied unchanged from PreDrop)
Tests/
  SurpriseEngineTests.cpp  framework-free engine, shaper and spec tests
  PianoRollModelTests.cpp  framework-free tests for the piano roll's model
  PluginTests.cpp          processor + editor: params, MIDI, CC, state, offscreen renders
  rt_check.cpp             RealtimeSanitizer run of processBlock
  perf_bench.cpp           processBlock benchmark
tools/
  make_corpus.py           builds LiederCorpus.h from the OpenScore Lieder scores
```

## UI

The editor uses the **Zanders Plugins Designs** system through `Source/Zanders`, as
PreDrop does: a brushed plate, engraved legends, LED-meter colours, push keys and
windows, and a theme switch (Light, Dark or Auto, shared by every Zanders plug-in).
The panel is authored at 620 × 440 and scales up to 2x (resizable, fixed aspect).

Legends and readouts use Barlow Condensed and IBM Plex Mono when they're installed,
and fall back to the platform's narrow sans and monospaced faces otherwise. The
fonts aren't embedded yet (PreDrop doesn't embed them either).

## Notes

- The short-term model isn't saved with the set: it starts fresh each time the
  plug-in loads. Every control is saved.
- There are no presets.

## CI

GitHub Actions builds on Linux/macOS/Windows, runs the unit tests, and validates the
VST3 with [`pluginval`](https://github.com/Tracktion/pluginval) at strictness level 5.
The macOS and Windows jobs also upload the unsigned AAX as its own artifact
(`PlotTwist-AAX-macOS` / `PlotTwist-AAX-Windows`). Separate workflows run `rt_check`
under RealtimeSanitizer, track `perf_bench`, and send coverage to SonarCloud.

When a pull request from `dev` is merged into `main`, the release workflow builds and
tests all three platforms and publishes a GitHub Release containing:

- a Windows x64 ZIP (VST3, AAX and standalone app),
- a Linux x64 tarball (VST3 and standalone app), and
- a universal macOS installer package (Apple Silicon and Intel).

The macOS installer puts the VST3 in `/Library/Audio/Plug-Ins/VST3`, the AU in
`/Library/Audio/Plug-Ins/Components`, the AAX in
`/Library/Application Support/Avid/Audio/Plug-Ins`, and the standalone app in
`/Applications`. On Windows, copy the ZIP's `AAX/ZandersPlotTwist.aaxplugin` to
`C:\Program Files\Common Files\Avid\Audio\Plug-Ins`. After installation, restart
your DAW so it scans the newly installed plug-in. The AAX is only PACE-signed when
the signing secrets are set (see [Signing](#signing)).
