# TRUESIGHT_ATOMIC_LIB (libatomic, needed by ResonanceWorker's use of
# AsyncWorker<..., ResonanceResult> on Linux/GCC) is set by the top-level
# CMakeLists.txt before this subdirectory is added.

# Accepts any number of .cpp sources followed by any number of libraries to
# link — args are sorted by whether they end in ".cpp", so callers can list
# extra framework-free source files (e.g. a math file under test) inline
# alongside the usual link targets, in any trailing order.
function(add_truesight_test name)
  set(sources "")
  set(libs "")
  foreach(arg ${ARGN})
    if(arg MATCHES "\\.cpp$")
      list(APPEND sources ${arg})
    else()
      list(APPEND libs ${arg})
    endif()
  endforeach()
  add_executable(${name} ${sources})
  target_link_libraries(${name} PRIVATE ${libs})
  target_include_directories(${name} PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}
      ${CMAKE_SOURCE_DIR}/Source)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

add_truesight_test(test_band_config test_band_config.cpp AudioPluginsCommon::analysis)

add_truesight_test(test_preset_conversion test_preset_conversion.cpp AudioPluginsCommon::analysis)
target_compile_definitions(test_preset_conversion PRIVATE
    TRUESIGHT_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

add_truesight_test(test_loudness_golden test_loudness_golden.cpp AudioPluginsCommon::analysis)

add_truesight_test(test_resonance_golden
    test_resonance_golden.cpp
    ${CMAKE_SOURCE_DIR}/Source/Analysis/ResonancePeakMath.cpp
    AudioPluginsCommon::analysis)

add_truesight_test(test_resonance_worker
    test_resonance_worker.cpp
    ${CMAKE_SOURCE_DIR}/Source/Analysis/ResonanceWorker.cpp
    ${CMAKE_SOURCE_DIR}/Source/Analysis/ResonancePeakMath.cpp
    AudioPluginsCommon::dsp AudioPluginsCommon::analysis AudioPluginsCommon::io ${TRUESIGHT_ATOMIC_LIB})

add_truesight_test(test_crossover_golden test_crossover_golden.cpp AudioPluginsCommon::dsp)

add_truesight_test(test_advice_adapter_golden
    test_advice_adapter_golden.cpp
    ${CMAKE_SOURCE_DIR}/Source/Analysis/AdviceAdapter.cpp
    AudioPluginsCommon::analysis)

add_truesight_test(test_advice_panel_model
    test_advice_panel_model.cpp
    ${CMAKE_SOURCE_DIR}/Source/Analysis/AdvicePanelModel.cpp
    ${CMAKE_SOURCE_DIR}/Source/Analysis/AdviceAdapter.cpp
    AudioPluginsCommon::analysis)

add_truesight_test(test_analyser_engine
    test_analyser_engine.cpp
    ${CMAKE_SOURCE_DIR}/Source/Analysis/AnalyserEngine.cpp
    ${CMAKE_SOURCE_DIR}/Source/Analysis/ResonanceWorker.cpp
    ${CMAKE_SOURCE_DIR}/Source/Analysis/ResonancePeakMath.cpp
    AudioPluginsCommon::dsp AudioPluginsCommon::analysis AudioPluginsCommon::io ${TRUESIGHT_ATOMIC_LIB})

add_truesight_test(test_preset_manager
    test_preset_manager.cpp
    ${CMAKE_SOURCE_DIR}/Source/Presets/PresetManager.cpp
    AudioPluginsCommon::analysis)

add_truesight_test(test_preset_selection
    test_preset_selection.cpp
    ${CMAKE_SOURCE_DIR}/Source/Presets/PresetManager.cpp
    AudioPluginsCommon::analysis)

# Builds the adapter against DPF's plugin core so parameters are tested through
# the same PluginExporter the format wrappers use.
add_truesight_test(test_adapter_outputs
    test_adapter_outputs.cpp
    ${CMAKE_SOURCE_DIR}/Source/TrueSightPluginAdapter.cpp
    ${CMAKE_SOURCE_DIR}/Source/Analysis/AnalyserEngine.cpp
    ${CMAKE_SOURCE_DIR}/Source/Analysis/ResonanceWorker.cpp
    ${CMAKE_SOURCE_DIR}/Source/Analysis/ResonancePeakMath.cpp
    ${CMAKE_SOURCE_DIR}/Source/Presets/PresetManager.cpp
    ${dpf_SOURCE_DIR}/distrho/src/DistrhoPlugin.cpp
    AudioPluginsCommon::hui AudioPluginsCommon::dsp AudioPluginsCommon::analysis
    AudioPluginsCommon::io ${TRUESIGHT_ATOMIC_LIB})
target_include_directories(test_adapter_outputs PRIVATE ${dpf_SOURCE_DIR}/distrho)
target_compile_definitions(test_adapter_outputs PRIVATE DGL_USE_FILE_BROWSER)

add_truesight_test(test_advice_export
    test_advice_export.cpp
    ${CMAKE_SOURCE_DIR}/Source/Analysis/AdviceExport.cpp
    ${CMAKE_SOURCE_DIR}/Source/Analysis/AdviceAdapter.cpp
    AudioPluginsCommon::analysis)
