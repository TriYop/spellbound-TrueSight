#pragma once
#include "AnalysisResult.h"
#include "audioplugins/common/analysis/PresetIO.h"
#include <string>

// Framework-free "export advice as Markdown" helpers (no DPF/JUCE), so the
// whole flow except the native file dialog is unit-tested.

// True when there is a preset and a measured signal: mean of the L/R overall
// peaks is above -99 dBFS (-100 is the "nothing measured" floor).
bool canExportAdvice (const AnalysisResult::Snapshot& snap,
                      const audioplugins::common::analysis::PresetData* preset);

// Markdown report (deriveAdvice + live resonances + formatAdviceMarkdown).
// Empty when canExportAdvice() is false.
std::string buildAdviceMarkdown (const AnalysisResult::Snapshot& snap,
                                 const audioplugins::common::analysis::PresetData& preset,
                                 float warmupSec);

// "MixAdvice_<preset>.md": spaces become '_', ( ) / \ : are removed.
std::string adviceExportFileName (const std::string& presetName);

// "<home>/Documents", else "<userProfile>/Documents", else "". Null-safe.
std::string adviceExportStartDir (const char* home, const char* userProfile);

// Writes the text, appending ".md" when the path has no extension.
// False on any I/O failure.
bool writeAdviceExport (const std::string& path, const std::string& markdown);
