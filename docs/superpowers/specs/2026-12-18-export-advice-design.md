# TrueSight: restore the advice export (design)

Approved 2026-12-18. Small change.

## Intent
The pre-DPF JUCE editor had an Export button that saved the mastering advice as a printable Markdown file. It was lost in the DPF migration (JUCE reference sources removed in `e28a5df`). Recover it. Last JUCE implementation: `git show 065a917:Source/PluginEditor.cpp` (`exportAdvice()`).

## Goals
- Export button in the preset bar (after Rescan/Reset), FR/EN labels via `AdviceLabels`.
- Click opens a save dialog (`openFileBrowser`, as Bulwark/Breath/Bard do), default name `MixAdvice_<Preset>.md`.
- File content as before: `deriveAdvice()` on the snapshot and preset, plus live-detected resonances (`buildResonancePeaks`), rendered by Common `formatAdviceMarkdown` (`Report.h`).
- Button disabled until a signal has been measured.

## Non-goals / anti-goals
- No PDF or HTML (separate request). No new dependency. No change to the advice maths or the Common API.

## Approaches
1. Markdown via Common `formatAdviceMarkdown` — chosen: same output as before, no new code path. 2. HTML for printing — extra renderer, deferred. 3. PDF — needs a library or hand-rolled writer, rejected.

## Decisions
- Dropped the old "transport stopped" condition: the DPF UI cannot read transport state. Exporting during playback captures current values. (Builder's call: revisit only if the owner wants it.)
- Report building lives in a framework-free function in `Source/Analysis/` with a unit test written first (preset name, band rows, resonance lines, default filename sanitising). Button and dialog are thin glue in `TrueSightUI`.
- One TrueSight PR from `main`, branch `feat/export-advice-markdown`.

## Left to the builder
Exact button width/position in the preset bar (check it fits at all zoom levels), label wording, whether the file name sanitiser reuses an existing helper.
