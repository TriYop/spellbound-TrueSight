# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

TrueSight is a realtime audio analyzer DAW plugin (pre-mastering indicator) that detects mix issues and emits actionable advice. It is not a mastering tool — it is a diagnostic tool used before mastering.

## Domain: What the Plugin Analyzes

- **Mono compatibility**: Per-band phase cancellation issues (sub, lows, low-mids, mids, hi-mids, highs, air)
- **EQ issues**: Per-band level problems mapped to psychoacoustic perceptions (muddiness, crispiness, etc.)
- **Spectrum fullness**: Coverage gaps across the frequency spectrum
- **Energy levels**: Dynamic range and energy distribution issues

## Reference preset library (XDG)

No preset is embedded in the plugin or installed by its packages. The user
builds reference presets with Codex/MasterTweak (or exports them from
MixAdvice) into `~/.local/share/spellbound/presets`. Each one is a MixAdvice
XML file (Common's `PresetIO`) with per-band levels, mono compatibility
tolerances and energy ranges. With an empty library the plugin shows its
measurements and no advice.

Folders are resolved by Common's `SpellboundDirs`; on a duplicate name the
first one listed wins:

1. user: `$XDG_DATA_HOME/spellbound/presets` (default `~/.local/share/...`)
2. system: `/usr/share/spellbound/presets`
3. legacy, read-only: `~/.config/MixAdvice/Presets`

(Windows/macOS equivalents also come from `SpellboundDirs`.) The library is
read when the plugin is instantiated and again on Rescan.

## Parameters and states

Parameters are append only (hosts store automation by index, LV2 numbers its
ports from it):

| Index | Parameter | Symbol | Range | "Nothing measured" |
|---|---|---|---|---|
| 0 | Preset (input, automatable) | `preset` | 0..1023, clamped to the library | - |
| 1 | Momentary Loudness (output) | `lufs_m` | -70..10 LUFS | -70 |
| 2 | Short-term Loudness (output) | `lufs_s` | -70..10 LUFS | -70 |
| 3 | Integrated Loudness (output) | `lufs_i` | -70..10 LUFS | -70 |
| 4 | True Peak (output) | `true_peak` | -100..6 dBTP | -100 |
| 5 | Correlation (output) | `correlation` | -1..1 | 1 |
| 6 | Score (output) | `score` | -1..100 | -1 |

The score is -1 until the UI publishes one through `setScoreOverall()` (so also
with the UI closed), and whenever no preset is selected. It is the live score
(3 s window for tonal balance, width and PLR; integrated loudness and LRA), not
the stable one; the 3 s band meters only run while there is signal, so during
silence the live score holds its last value rather than falling. The stable
score (integrated values) shows in the panel once both `integratedSeconds` and
`secondsSinceReset` reach 30 s.

| State | Content |
|---|---|
| `preset` | name of the selected preset; wins over the restored index |
| `lang` | `fr`/`en`; empty = follow the locale (LC_ALL, LC_MESSAGES, then LANG) |
| `zoom` | zoom pill index, `0`..`3` (1x/1.2x/1.5x/2x) |

Known limits:

- Projects saved by earlier builds store only a preset index, which now points
  into the user's own library: re-select the preset after loading them.
- Host automation on the preset parameter overrides the restored name (only the
  single index write that accompanies a state restore is ignored).
- A saved name missing from the library means "no preset"; the name is kept.
- The preset parameter reads back the host's last write as written (CLAP hosts
  and clap-validator expect that), even when the library clamps the selection
  to its last preset; a UI pick, restore or Rescan makes it follow the
  selection again.
- Integrated loudness, true peak and width reset on host transport start or
  the Reset button (and when the plugin is re-prepared). Silence or a stopped
  transport alone does not reset them; a host without transport information
  only offers the button.
- The window is 760x760, so the 1.5x and 2x zoom steps exceed a 1080p screen.

## Build Commands

TrueSight was migrated off JUCE onto [DPF](https://github.com/DISTRHO/DPF) +
the first-party `AudioPluginsCommon` library (workspace-wide JUCE→DPF
migration, see `../../CLAUDE.md`). There is no JUCE anywhere in this repo any
more (see "JUCE-era sources" below).

### Linux prerequisites (one-time)

```bash
sudo apt install cmake ninja-build build-essential git \
    libasound2-dev libjack-jackd2-dev \
    libx11-dev libxcomposite-dev libxcursor-dev libxext-dev \
    libxinerama-dev libxrandr-dev libxrender-dev \
    libfreetype-dev libfontconfig1-dev \
    libglu1-mesa-dev libwebkit2gtk-4.1-dev
```

### Configure

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
```

First run `FetchContent`s two git dependencies into `build/_deps/` (no JUCE,
no clap-juce-extensions):

- **DPF**, pinned to a commit SHA on `main` (DPF has no tagged releases) —
  see `AUDIOPLUGINS_DPF_GIT_TAG` in `CMakeLists.txt` for the exact commit,
  shared with the sibling Hex/Pugilist repos that migrated first. Three small
  patches are applied at configure time (`cmake/patches/`: two
  CLAP-validator-caught bugs not yet reported upstream, and LV2 `ui:resize`).
- **`AudioPluginsCommon`** (`github.com/TriYop/spellbound-common`, private
  repo), pinned to tag `v0.20.0` — provides the shared DSP (`SevenBandSplitter`
  etc.), analysis (`AdviceSet`/`deriveAdvice`/`ResonancePeakPicker`), and HUI
  (`hui::dgl::SpectrumMeter`/`CorrelationGauge`/`PresetSelector`/`AdviceLabel`)
  libraries. No local patch is needed as of v0.9.2 — the two compile-error
  fixes this repo used to carry (`CorrelationGauge` `Winding`-enum mismatch,
  `AdviceLabel` name collision) landed upstream in Common `v0.9.1`. Local
  machines clone it over plain `https` with cached git/gh credentials; CI
  authenticates via the `COMMON_REPO_TOKEN` secret, which is provisioned —
  Windows and Linux CI both pass (`gh run view --json jobs` confirms
  `conclusion: success`), not just pipeline-green.

Both `FetchContent_Declare(...)` calls only re-run their `PATCH_COMMAND` on a
*fresh* population of `build/_deps/` — delete `build/_deps/dpf-src` or
`build/_deps/audiopluginscommon-src` (or the whole `build/` dir) if you need
to be sure a patch change actually took effect.

### Build

```bash
cmake --build build --parallel      # all targets: VST3 + CLAP + LV2 (dsp+ui)
```

DPF's `dpf_add_plugin(TrueSight ...)` in `CMakeLists.txt` generates one
target per format plus the shared static libs (`TrueSight`, `TrueSight-dsp`,
`TrueSight-ui`) — there is no per-format target name to build in isolation
the way the old JUCE build had `TrueSight_VST3`/`TrueSight_CLAP`, and
**there is no standalone target**: DPF only produces plugin formats here
(`TRUESIGHT_DPF_TARGETS` in `CMakeLists.txt` is `vst3 clap lv2`, plus `au` on
macOS).

Build output lands under `build/bin/`, not `build/TrueSight_artefacts/...`:

```
build/bin/
  TrueSight.vst3/Contents/x86_64-linux/TrueSight.so
  TrueSight.clap
  TrueSight.lv2/TrueSight_dsp.so
  TrueSight.lv2/TrueSight_ui.so
```

### Run

There is no standalone build to run directly — load the VST3, CLAP, or LV2
plugin in a host (e.g. `jalv`/Ardour for LV2, a CLAP host for `.clap`) after
installing it (below).

### Install plugins (Linux, dev build)

```bash
mkdir -p ~/.vst3 ~/.clap ~/.lv2
cp -r build/bin/TrueSight.vst3 ~/.vst3/
cp    build/bin/TrueSight.clap ~/.clap/
cp -r build/bin/TrueSight.lv2  ~/.lv2/
```

(This is what `scripts/install.sh` automates for a release tarball — see
below — it just points at `VST3/`/`CLAP/`/`LV2/` subdirectories instead of
`build/bin/` directly.)

### Create shippable tarball

```bash
cmake -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --parallel
cd build-release && cpack
```

Produces `build-release/TrueSight-<version>-linux-x86_64.tar.gz` (and a
`.sha256` checksum, `<version>` from `project(TrueSight VERSION ...)` in
`CMakeLists.txt`) containing:

```
TrueSight-<version>-linux-x86_64/
├── install.sh      ← run to install (user) or --system (root)
├── uninstall.sh    ← removes from all known locations
├── VST3/TrueSight.vst3/
├── CLAP/TrueSight.clap
└── LV2/TrueSight.lv2/
```

There is no `bin/TrueSight` standalone binary in the tarball — TrueSight is
plugin-only.

### Create a Debian package

```bash
sudo apt install dpkg-dev
cmake -B build-deb -G Ninja -DCMAKE_BUILD_TYPE=Release -DPACKAGE_DEB=ON
cmake --build build-deb --parallel
cd build-deb && cpack
```

Produces `spellbound-truesight_<version>_<arch>.deb`, installing to
`/usr/lib/{vst3,clap,lv2}` via `dpkg`. No presets are packaged. Requires `dpkg-dev` on
the build host (provides `dpkg-shlibdeps`, which auto-derives the
package's runtime `Depends:`). Uninstall with
`sudo apt remove spellbound-truesight`.

### End-user installation from tarball

```bash
tar -xzf TrueSight-<version>-linux-x86_64.tar.gz
cd TrueSight-<version>-linux-x86_64
./install.sh            # installs VST3/CLAP/LV2 to ~/.vst3, ~/.clap, ~/.lv2
./install.sh --system   # installs system-wide to /usr/lib (requires sudo)
```

`scripts/uninstall.sh` removes from all of the above locations (and their
`/usr/lib` system equivalents when run as root).

## Architecture

**Source layout** (DPF `Plugin`/`UI` split, no JUCE):

```
Source/
  DistrhoPluginInfo.h            — DPF plugin metadata (CLAP ID, unique ID, feature flags)
  TrueSightPluginAdapter.h/.cpp  — DPF Plugin subclass: parameter/state glue,
                                    activate()/deactivate()/run(), wraps
                                    AnalyserEngine + PresetManager
  TrueSightUI.h/.cpp             — DPF UI subclass: builds/lays out the
                                    AudioPluginsCommon::hui_dgl widgets
                                    (SpectrumMeter, CorrelationGauge,
                                    PresetSelector, AdviceLabel) and drives
                                    them from uiIdle()
  Analysis/                      — framework-free DSP, no DPF/JUCE dependency:
                                    AnalyserEngine (per-band RMS/correlation/
                                    crest via SevenBandSplitter),
                                    ResonanceWorker (background-thread FFT
                                    peak-pick), ResonancePeakMath,
                                    AdviceAdapter (bridges AnalysisResult to
                                    Common's AdviceSet/deriveAdvice),
                                    AdviceExport (Markdown report, default file
                                    name, writer: behind the Export button),
                                    LoudnessAnalyser (EBU R128 LRA), AnalysisResult
                                    (lock-free atomics read by the UI thread)
  Presets/PresetManager.h/.cpp   — framework-free preset library read from the
                                    folders listed above (Common's
                                    loadPresetLibrary), swapped in atomically
  Presets/PresetSelection.h      — selection remembered by name (DPF state
                                    "preset"); guards a restore against the
                                    stale index parameter saved next to it
  UI/MasteringAdvicePanel.h/.cpp — custom NanoVG panel (DGL NanoSubWidget):
                                    per-band EQ/mixbus/loudness numeric
                                    readout + resonance-cut list
```

**DSP/UI link boundary (`FILES_COMMON`/`FILES_DSP`/`FILES_UI` in
`CMakeLists.txt`):** DPF's `<name>-ui` static lib links against `<name>`
(`FILES_COMMON`) but *not* `<name>-dsp`, so anything the UI reaches
non-virtually and non-inline must live in `FILES_COMMON` even if it's
conceptually DSP — this bit both `AdviceAdapter.cpp` and, initially,
`PresetManager.cpp` (both now correctly in `FILES_COMMON`).

**Data flow:**

```
run()
  └─ TrueSightPluginAdapter::run() (audio thread, real-time-safe)
       ├─ getTimePosition().playing (DISTRHO_PLUGIN_WANT_TIMEPOS): a transport
       │  start, like the Reset button, calls resetIntegrated()
       ├─ AnalyserEngine::processLoudness() — every block, silence included, so
       │  momentary/short-term fall back: LUFS M/S/I, LRA, true peak
       └─ AnalyserEngine::process() — only above the signal gate: SevenBandSplitter → per-band RMS/peak/
          correlation/crest → AnalysisResult atomics; mono downmix pushed to
          ResonanceWorker's lock-free FIFO
            └─ ResonanceWorker background thread — FFT + peak-pick, publishes
               resonance peaks back into AnalysisResult
                 └─ TrueSightUI::uiIdle() (UI thread, ~30 Hz)
                      ├─ AnalysisResult::read() snapshot
                      ├─ SpectrumMeter / CorrelationGauge / PresetSelector — live meters
                      ├─ buildAnalysisSnapshot() → deriveAdvice() +
                      │  buildResonancePeaks() → MasteringAdvicePanel::update()
                      └─ buildAdvicePanelModel() (Analysis/AdvicePanelModel:
                         computeProximity + deriveTextAdvice, live 3 s score,
                         stable score after 30 s integrated, <= 6 lines, status;
                         3 s meters: AnalyserEngine + Analysis/ShortTermMeters.h)
                         → MasteringAdvicePanel::setProximity() and
                         setScoreOverall() (the score output; -1 on UI close)
```

**Preset system:** `PresetManager` holds the library and `PresetSelection` the
current choice (see "Reference preset library" and "Parameters and states"
above). `TrueSightUI` mirrors the plugin's actual selection in `uiIdle()`; after
a Rescan that moves the selected preset to another index, it reports the new
index to the host. Each preset defines the targets `deriveAdvice()` compares the
live analysis against.

## Advice export

The Export button (preset bar, after Reset) saves the advice as Markdown through
DPF's save dialog (`USE_FILE_BROWSER`, `DISTRHO_UI_FILE_BROWSER`). Report text
comes from Common's `formatAdviceMarkdown` and is English only. It needs a
selected preset and a measured signal; unlike the JUCE version it has no
"transport stopped" condition (a DPF UI cannot read the transport). Restored in
2026-12 from the JUCE editor (`git show 065a917:Source/PluginEditor.cpp`, or
`7923e9d:Source/_juce_reference/PluginEditor.cpp`). The preset selector was
narrowed to 188 px to make room.

## JUCE-era sources

The pre-DPF JUCE sources (formerly `Source/_juce_reference/`) were removed from the tree. Comments that say "pre-DPF `<file>`" refer to them. They were last present at commit `7923e9d`:
`git show 7923e9d:Source/_juce_reference/<file>`
