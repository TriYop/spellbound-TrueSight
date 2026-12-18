# Restore the Advice Export Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use subagent-driven-development (recommended) or executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Bring back the JUCE-era "Export" button: save the current mastering advice as a Markdown file through a save dialog.

**Architecture:** A framework-free module `Source/Analysis/AdviceExport` builds the report text, the default file name and the start directory, and writes the file (all unit-tested). `TrueSightUI` only adds the button, calls `openFileBrowser`, and hands the chosen path to the module.

**Tech Stack:** C++20, DPF (`UI::openFileBrowser`, `uiFileBrowserSelected`), Common `AudioPluginsCommon::analysis` (`deriveAdvice`, `formatAdviceMarkdown`), plain `Tests/` executables with `test_runner.h`.

**Spec:** `docs/superpowers/specs/2026-12-18-export-advice-design.md`. Last JUCE implementation for reference: `git show 065a917:Source/PluginEditor.cpp` (`exportAdvice()`, ~line 736).

## Global Constraints

- Markdown only (`.md`); no PDF/HTML, no new dependency, no change to advice maths or the Common API.
- Default file name `MixAdvice_<Preset>.md`, spaces become `_`, `(` and `)` removed (as the JUCE version did).
- Export is unavailable without a preset or without a measured signal (`(peakOverallDbL + peakOverallDbR) / 2 > -99.f`, the same test `uiIdle()` uses).
- No "transport stopped" condition (DPF UI cannot read transport state).
- Warm-up for the snapshot is `kPercentileWarmupSec` (2.0f, `TrueSightUI.cpp`).
- Button label in both languages through `AdviceLabels`: "Export" (En), "Exporter" (Fr).
- TDD; Source/Analysis stays framework-free (no DPF/DGL includes). Branch `feat/export-advice-markdown`, one PR from `main`.

## Review Focus

- Preset name containing `/`, `\`, `:` or non-ASCII (e.g. "Rock/Pop (Loud)", "Électro"): default file name must be a safe single path component.
- User types a file name with no extension in the dialog: the file still ends in `.md`.
- Unwritable path / missing directory: export reports failure (returns false) and the UI does not crash.
- Silent or never-measured snapshot, or no preset: button disabled and the builder refuses (returns empty string) instead of exporting garbage.
- Report contains live-detected resonances (the JUCE version carried them over; `deriveAdvice` leaves them empty).

---

### Task 1: AdviceExport module

**Files:**
- Create: `Source/Analysis/AdviceExport.h`, `Source/Analysis/AdviceExport.cpp`
- Create: `Tests/test_advice_export.cpp`
- Modify: `Tests/CMakeLists.txt` (new `add_truesight_test`, linking `AdviceExport.cpp`, `AdviceAdapter.cpp`, `AudioPluginsCommon::analysis`, modelled on `test_advice_adapter_golden`)
- Modify: `CMakeLists.txt:~107` (add `Source/Analysis/AdviceExport.cpp` to `FILES_COMMON`, next to `AdviceAdapter.cpp`: the UI lib links `FILES_COMMON` but not `FILES_DSP`, so anywhere else gives an undefined reference from `TrueSightUI`)

**Interfaces:**
- Consumes: `buildAnalysisSnapshot(const AnalysisResult::Snapshot&, float)`, `buildResonancePeaks(const AnalysisResult::Snapshot&)` (`AdviceAdapter.h`); `analysis::deriveAdvice`, `analysis::formatAdviceMarkdown`, `analysis::PresetData` (Common).
- Produces (namespace-free, like `AdviceAdapter.h`):
  - `bool canExportAdvice(const AnalysisResult::Snapshot&, const audioplugins::common::analysis::PresetData*)`
  - `std::string buildAdviceMarkdown(const AnalysisResult::Snapshot&, const audioplugins::common::analysis::PresetData&, float warmupSec)` — empty string if `canExportAdvice` is false
  - `std::string adviceExportFileName(const std::string& presetName)`
  - `std::string adviceExportStartDir(const char* home, const char* userProfile)` — `<home>/Documents` if `home` non-empty, else `<userProfile>/Documents`, else `""`
  - `bool writeAdviceExport(const std::string& path, const std::string& markdown)` — appends `.md` if the path has no extension; returns false on any I/O failure

- [ ] **Step 1: Write failing tests** in `Tests/test_advice_export.cpp`. Reuse the `measuredSnapshot()` pattern from `Tests/test_advice_adapter_golden.cpp:18` and a `PresetData` from `Tests/preset_fixtures.h`. Tests (names): `canExport_requires_signal_and_preset`, `markdown_contains_preset_name_and_band_table`, `markdown_lists_live_resonances` (snapshot with one resonance; assert its frequency text appears), `markdown_empty_without_signal`, `filename_sanitises` (`"Rock/Pop (Loud)"` → `"MixAdvice_RockPop_Loud.md"`... decide the `/` rule: remove `/ \ :`; assert exactly `MixAdvice_RockPop_Loud.md`; `"Électro"` stays valid UTF-8 and has no separator), `startdir_prefers_home_then_userprofile_then_empty`, `write_appends_md_when_no_extension` (temp dir; `out` → `out.md` exists with the text), `write_keeps_existing_extension`, `write_fails_for_missing_directory` (returns false).
- [ ] **Step 2: Run to confirm failure.** `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target test_advice_export` fails to compile (header missing).
- [ ] **Step 3: Implement** the five functions in `AdviceExport.cpp`. `buildAdviceMarkdown` mirrors the JUCE flow: `buildAnalysisSnapshot` → `deriveAdvice(commonSnap, preset)` → `advice.resonances = buildResonancePeaks(snap)` → `formatAdviceMarkdown(commonSnap, advice, preset, preset.name)`.
- [ ] **Step 4: Run** `ctest --test-dir build -R test_advice_export --output-on-failure` → all pass; then full `ctest --test-dir build` → no new failures (three `state-reproducibility-*` failures with a non-empty user preset library are known, issue TrueSight #46).
- [ ] **Step 5: Commit** `feat(export): framework-free advice export module`.

### Task 2: Export button and save dialog

**Files:**
- Modify: `Source/Analysis/AdvicePanelModel.h/.cpp` (`AdviceLabels::exportAdvice`; En "Export", Fr "Exporter")
- Modify: `Tests/test_advice_panel_model.cpp` (label test)
- Modify: `Source/TrueSightUI.h/.cpp`

**Interfaces:**
- Consumes: Task 1 functions; `UI::openFileBrowser(FileBrowserOptions)` with `saving`, `defaultName`, `title`, `startDir` (pattern: `Bulwark/Source/BulwarkUI.cpp:161-168`, `uiFileBrowserSelected(const char*)` at `:222`, `nullptr` = cancelled).
- Produces: `fExportButton` (`hui::dgl::Button`) in the preset bar; `std::string fPendingExport` (markdown captured at click time); `void uiFileBrowserSelected(const char*) override`.

- [ ] **Step 1: Failing test** `adviceLabels_have_export_in_both_languages` in `test_advice_panel_model.cpp`: En `"Export"`, Fr `"Exporter"`. Run: fails to compile.
- [ ] **Step 2: Add `exportAdvice` to `AdviceLabels` and both language tables**; test passes.
- [ ] **Step 3: Layout.** Insert the button after Reset: `kExportX = kResetX + kResetW + kGap, kExportW = 84.0f`; shift `kLanguageX` to follow it. Window is 760 wide and the zoom pills are placed from `kBarContentEnd + kGap`; build and screenshot under Xvfb at all four zoom levels. If the pills no longer fit, shrink `kPresetSelectorW` (260) until they do; do not widen the window.
- [ ] **Step 4: Wire the button.** In `uiIdle()`, `fExportButton->setEnabled(canExportAdvice(snap, preset))` (check the Button API for the disabled state; if none, ignore clicks in `onClick` and draw nothing special). `onClick`: re-read `getAnalysisResult().read()` and the selected preset, `fPendingExport = buildAdviceMarkdown(snap, *preset, kPercentileWarmupSec)`, return if empty, else `openFileBrowser` with `defaultName = adviceExportFileName(preset->name)`, title from the language ("Save Mastering Advice" / "Enregistrer les conseils de mastering"), `startDir = adviceExportStartDir(getenv("HOME"), getenv("USERPROFILE"))`. `applyLanguage()` sets the button label. `uiFileBrowserSelected`: return if `nullptr`; `writeAdviceExport(filename, fPendingExport)`; clear `fPendingExport`.
- [ ] **Step 5: Verify.** Build the Release plugin; `ctest` passes; Xvfb screenshot shows the button at 1.0x and 2x zoom, enabled only with signal and a selected preset. DPF native file dialogs do not render under Xvfb, so confirm the dialog and a real saved file by hand in a host (Reaper or Carla) and report that result separately from the automated checks.
- [ ] **Step 6: Commit** `feat(export): Export button and save dialog in the preset bar`.

### Task 3: Docs

**Files:** Modify `CLAUDE.md` (add `Analysis/AdviceExport` and the Export button to the Architecture source layout; note no transport condition and English-only report; the old editor is also readable at `git show 7923e9d:Source/_juce_reference/PluginEditor.cpp`).

- [ ] **Step 1:** Add the notes; mention the old JUCE source commit `065a917`.
- [ ] **Step 2: Commit** `docs: note the restored advice export`. Inventory pages are updated at the next release, not in this PR.
