# Presets de référence enrichis — Plan 3/3 : TrueSight

> **For agentic workers:** REQUIRED SUB-SKILL: Use subagent-driven-development (recommended) or executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Faire lire à TrueSight les presets de l'utilisateur dans les dossiers XDG, mesurer loudness / true peak / PLR / largeur stéréo en temps réel, exposer des paramètres de sortie DPF, et afficher un score de proximité et des conseils chiffrés FR/EN.

**Architecture:** `AnalyserEngine` (audio thread, sans allocation) ajoute les nouvelles mesures aux atomiques de `AnalysisResult`. `PresetManager` charge la bibliothèque hors du thread audio via Common. L'UI (`uiIdle`) construit un `AnalysisSnapshot` complet, appelle `computeProximity` et `deriveTextAdvice` de Common, puis les affiche.

**Tech Stack:** C++20, DPF, DGL/NanoVG, CMake/Ninja, `AudioPluginsCommon` `v0.20.0`, tests `Tests/*.cpp` sans framework (CTest).

**Spec:** `Common/docs/superpowers/specs/2026-12-15-reference-presets-design.md`. Prérequis : plans Common et Codex terminés ; `v0.20.0` poussé (`Common/docs/superpowers/plans/2026-12-15-reference-presets-common.md`).

## Global Constraints

- Presets lus au chargement (hors thread audio) dans l'ordre : utilisateur `~/.local/share/spellbound/presets`, puis système `/usr/share/spellbound/presets`, puis repli lecture seule `~/.config/MixAdvice/Presets`. Nom présent deux fois : la version utilisateur gagne. Équivalents Windows/macOS : via `SpellboundDirs` de Common.
- Aucun preset embarqué ni installé par les paquets. `/usr/share/truesight/presets/` n'existe plus.
- `run()` : aucune allocation, aucun verrou, aucune E/S. Intégré = histogramme de pas 0,1 LU ; remise à zéro au démarrage du transport et par bouton.
- Le paramètre `kParameterPresetIndex` reste automatisable ; la sélection est **mémorisée par nom** dans l'état DPF (clé `"preset"`) pour survivre à un changement de bibliothèque.
- Paramètres de sortie (`kParameterIsOutput`) : LUFS M, S, I, true peak (dBTP), corrélation globale, score global (0–100, −1 si indisponible).
- Langue des conseils : état DPF `"lang"` (`fr`/`en`), défaut `languageFromLocale(getenv("LANG"))`.
- Score en direct : tonal/stéréo/dynamique sur le short-term (3 s) ; loudness sur l'intégré ; score « stable » intégré affiché une fois `secondsSinceReset` ≥ 30 s.
- Sans preset valide : état vide explicite dans l'UI, pas de crash, mesures toujours affichées.
- Linux gating CI ; pas de nouvelle dépendance. TDD, hexagonal, un ticket GitHub par tâche, PR (pas de merge local).

## Review Focus

- Bibliothèque vide ou dossiers absents : le plugin s'ouvre, le sélecteur est vide, aucun conseil n'est inventé.
- Preset sélectionné supprimé entre deux sessions : retour à « aucun preset » sans changer silencieusement de preset.
- Ancien preset (schéma 1.0) : conseils et score sur les axes disponibles seulement, indiqués dans l'UI.
- Silence en entrée : paramètres de sortie finis (LUFS −70, true peak −100, score −1), jamais NaN.
- Rescan pendant la lecture : aucun glitch audio (chargement hors thread audio, échange atomique de la liste).
- Hôte qui lit le paramètre de preset avant la fin du chargement : valeur bornée à la taille courante de la liste.

---

### Task 1: Bump Common et presets chargés depuis XDG

**Files:**
- Modify: `CMakeLists.txt` (`GIT_TAG v0.14.0` → `v0.20.0` à la ligne 209 ; retirer le bloc d'embarquement lignes 79–120 et `EmbeddedPresets.cpp` des `FILES_COMMON`), `Source/Presets/PresetManager.h`, `Source/Presets/PresetManager.cpp`, `Source/TrueSightPluginAdapter.cpp/.h`, `Source/DistrhoPluginInfo.h` (`DISTRHO_PLUGIN_NUM_STATES 3`)
- Delete: `Presets/` (28 XML), `tools/preset-builder/`
- Test: `Tests/test_preset_manager.cpp`

**Interfaces:**
- Consumes: `audioplugins::common::analysis::{SpellboundDirs, currentDirs, loadPresetLibrary, PresetData}`.
- Produces:
  ```cpp
  class PresetManager {
  public:
      void reload(const SpellboundDirs& dirs);      // hors thread audio ; remplace la liste
      void reloadFromCurrentDirs();
      int  getNumPresets() const;
      const PresetData& getPreset(int i) const;
      int  indexOfName(const std::string& name) const;  // -1 si absent
  };
  ```
  Remplacer l'ancien `refresh()`/`getUserPresetsDir()` ; l'échange de liste est protégé pour la lecture UI (copie complète puis échange sous `std::shared_ptr`/atomique).
- État DPF `"preset"` = nom du preset ; `setState("preset", name)` résout via `indexOfName`, -1 = aucun preset.

- [ ] **Step 1: Write the failing tests** : `loads_from_user_dir` (dossier temporaire injecté), `user_overrides_system_by_name`, `empty_library_has_zero_presets`, `index_of_name_missing_is_minus1`, `reload_replaces_list_atomically` (un lecteur concurrent ne voit jamais une liste partielle), `legacy_dir_used_when_others_empty`. Retirer les tests qui comptaient les presets embarqués.
- [ ] **Step 2: Run to verify failure** — `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --parallel && ctest --test-dir build -R preset_manager --output-on-failure`. Supprimer d'abord `build/_deps/audiopluginscommon-src` (le tag change).
- [ ] **Step 3: Implement** le bump, la suppression des presets embarqués et de l'outil Python (mettre à jour `scripts/` et les règles `cpack`/`.deb` pour ne plus installer `Presets/`), puis le nouveau `PresetManager` ; état `"preset"` dans `initState`/`getState`/`setState`.
- [ ] **Step 4: Run to verify pass** — `ctest --test-dir build --output-on-failure` ; le plugin se compile en VST3/CLAP/LV2.
- [ ] **Step 5: Commit** — `feat: load presets from XDG library, drop embedded presets and python builder`.

### Task 2: Mesures temps réel enrichies

**Files:**
- Modify: `Source/Analysis/AnalyserEngine.h/.cpp`, `Source/Analysis/AnalysisResult.h`, `Source/Analysis/LoudnessAnalyser.h` (supprimer le commentaire « JUCE-facing »)
- Test: `Tests/test_analyser_engine.cpp`, `Tests/test_loudness_golden.cpp`

**Interfaces:**
- Consumes: `LoudnessAnalyser::{momentaryLufs, shortTermLufs, integratedLufs, truePeakDbtp}` et `StereoWidthAccumulator` de Common (Tasks 1–2 du plan Common).
- Produces dans `AnalysisResult` (atomiques `float`, −100/−70 par défaut) : `momentaryLufs`, `shortTermLufs`, `integratedLufs`, `truePeakDbtp`, `plrDb` (−1000 = absent), `std::array<std::atomic<float>, numBands> widthDb` (−1000 = absent). `AnalyserEngine::resetIntegrated()` remet à zéro les accumulateurs d'intégré, de true peak et de largeur ; appelé avec `resetPeaks()`.

- [ ] **Step 1: Write the failing tests** : `sine_minus23dbfs_stereo_integrates_to_minus23` (10 s, blocs de 256), `silence_gives_floor_values_and_absent_plr_and_width`, `dual_mono_width_is_minus60_in_populated_bands`, `independent_noise_width_above_minus10_in_mid_bands`, `reset_integrated_clears_true_peak`, `process_does_not_allocate` (compteur d'allocations global via `operator new` surchargé dans le test : zéro appel entre deux `process()` après `prepare()`).
- [ ] **Step 2: Run to verify failure** — `ctest --test-dir build -R "analyser_engine|loudness" --output-on-failure`.
- [ ] **Step 3: Implement** : un `StereoWidthAccumulator` par bande alimenté depuis `splitterBands_` ; l'intégré et le true peak alimentés par le signal pleine bande ; PLR calculé à chaque mise à jour des atomiques.
- [ ] **Step 4: Run to verify pass.**
- [ ] **Step 5: Commit** — `feat(analysis): real-time LUFS M/S/I, true peak, PLR and per-band stereo width`.

### Task 3: Paramètres de sortie DPF

**Files:**
- Modify: `Source/DistrhoPluginInfo.h` (enum `kParameterLufsM`, `kParameterLufsS`, `kParameterLufsI`, `kParameterTruePeak`, `kParameterCorrelation`, `kParameterScore` après `kParameterPresetIndex`), `Source/TrueSightPluginAdapter.cpp/.h`
- Test: `Tests/test_adapter_outputs.cpp` (nouveau, enregistré dans `Tests/CMakeLists.txt`)

**Interfaces:**
- Produces : six paramètres `kParameterIsOutput`, plages : LUFS −70..+10, true peak −100..+6, corrélation −1..1, score −1..100. `getParameterValue(index)` lit les atomiques de `AnalysisResult` ; le score est publié par l'adapter à partir d'un `std::atomic<float> scoreOverall_` écrit par l'UI/thread d'analyse (voir Task 4) — −1 quand l'UI est fermée ou sans preset.

- [ ] **Step 1: Write the failing tests** : `output_parameters_have_output_hint`, `ranges_match_spec`, `values_follow_analysis_result` (écrire dans `AnalysisResult`, lire via `getParameterValue`), `silence_values_are_finite`, `score_is_minus1_without_preset`.
- [ ] **Step 2: Run to verify failure.**
- [ ] **Step 3: Implement** `initParameter`/`getParameterValue` ; `setParameterValue` ignore les sorties.
- [ ] **Step 4: Run to verify pass** — `ctest` complet, puis `clap-validator` et `pluginval` en local si installés (les trois validateurs doivent passer comme avant).
- [ ] **Step 5: Commit** — `feat: DPF output parameters for loudness, true peak, correlation and score`.

### Task 4: Score et conseils chiffrés

**Files:**
- Modify: `Source/Analysis/AdviceAdapter.h/.cpp` (`buildAnalysisSnapshot` remplit `integratedLufs`, `shortTermLufs`, `plrDb`, `truePeakDbtp`, `bands[i].widthDb`), `Source/UI/MasteringAdvicePanel.h/.cpp`, `Source/TrueSightUI.cpp/.h`, `Source/TrueSightPluginAdapter.cpp/.h` (états `"lang"`)
- Test: `Tests/test_advice_adapter_golden.cpp`, `Tests/test_advice_panel_model.cpp` (nouveau)

**Interfaces:**
- Consumes : `computeProximity`, `deriveTextAdvice`, `languageFromLocale` (Common Tasks 4–5), `PresetManager` (Task 1), `AnalysisResult` (Task 2).
- Produces :
  ```cpp
  struct AdvicePanelModel {                    // framework-free, testable
      std::optional<float> score;              // overall, nullopt si indisponible
      std::array<std::optional<float>, 4> axisScores; // tonal, stéréo, dynamique, loudness
      std::vector<std::string> lines;          // conseils chiffrés, ≤ 6 lignes
      std::string status;                      // "Aucun preset" / "Preset ancien : axes limités" / ""
  };
  AdvicePanelModel buildAdvicePanelModel(const AnalysisSnapshot&, const PresetData*, Language);
  ```
- UI : bouton « Rescanner » (appelle `PresetManager::reloadFromCurrentDirs()` puis rafraîchit le sélecteur), sélecteur FR/EN, bouton « Remise à zéro » (appelle `resetPeaks()`/`resetIntegrated()` via l'adapter), affichage du score global et par axe, liste de conseils. L'UI écrit `scoreOverall_` de l'adapter.

- [ ] **Step 1: Write the failing tests** : `snapshot_contains_new_fields` (golden mis à jour), `model_without_preset_says_none_and_has_no_score`, `model_with_v1_preset_marks_limited_axes`, `model_with_v2_preset_has_all_axes_and_lines_in_chosen_language`, `lines_capped_at_six`, `identical_to_preset_gives_score_100` (snapshot construit à partir du preset), `nan_snapshot_gives_no_score`.
- [ ] **Step 2: Run to verify failure.**
- [ ] **Step 3: Implement** ; le sélecteur de langue persiste via l'état DPF `"lang"`. Aucun calcul de score ni de texte dans l'UI : tout passe par `buildAdvicePanelModel`.
- [ ] **Step 4: Run to verify pass** — puis charger le plugin (`jalv`/hôte CLAP), vérifier à l'oreille et à l'œil : score, conseils, rescan, remise à zéro.
- [ ] **Step 5: Commit** — `feat(ui): proximity score and numeric advice panel`.

### Task 5: Paquets, documentation et PR

**Files:**
- Modify: `CMakeLists.txt` (cpack : plus de `Presets`), `scripts/install.sh`, `scripts/uninstall.sh`, `CLAUDE.md`, `README.md`, `THIRD_PARTY_NOTICES.txt` si nécessaire

- [ ] **Step 1:** Mettre à jour `CLAUDE.md` : suppression des sections « Presets / Genre Targets » embarqués et « Built-in presets », nouvelle section sur la bibliothèque XDG, paramètres de sortie, états `preset` / `lang` / `zoom`.
- [ ] **Step 2:** Construire le tarball et le `.deb` (`cmake -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DPACKAGE_DEB=ON && cmake --build build-release --parallel && cd build-release && cpack`) ; vérifier avec `dpkg -c` qu'aucun preset n'est installé.
- [ ] **Step 3:** `ctest --test-dir build --output-on-failure` ; `gh pr create` ; CI Linux verte (`gh run list`).
- [ ] **Step 4:** Mettre à jour les pages de `AudioPlugins/Inventory` (via `catalogue.py`, jamais le HTML à la main) quand la version est publiée.
