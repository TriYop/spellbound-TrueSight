#include "audioplugins/common/analysis/PresetIO.h"
#include "test_runner.h"
#include <cmath>
#include <string>

// Golden test: a schema 1.0 preset (as written before schemaVersion existed,
// e.g. by users of the legacy ~/.config/MixAdvice/Presets folder) still parses
// unchanged through Common's PresetIO.
int main() {
    auto preset = audioplugins::common::analysis::PresetIO::load(
        std::string(TRUESIGHT_FIXTURES_DIR) + "/legacy_v1_preset.xml");
    CHECK(preset.has_value());

    CHECK(preset->name == "Lo-Fi");
    CHECK_MSG(std::abs(preset->bandRmsDb[0] - (-24.2917f)) < 1e-3f, "sub band mismatch");
    CHECK_MSG(std::abs(preset->overallRmsDb - (-17.1462f)) < 1e-3f, "overall RMS mismatch");
    CHECK_MSG(std::abs(preset->overallMinCorr - 0.3143f) < 1e-3f, "overall minCorr mismatch");

    TEST_SUMMARY();
}
