#include "MasteringAdvicePanel.h"
#include "Analysis/BandConfig.h"
#include <algorithm>
#include <cstdio>
#include <string>

MasteringAdvicePanel::MasteringAdvicePanel(DGL_NAMESPACE::NanoTopLevelWidget* const parent)
    : DGL_NAMESPACE::NanoSubWidget(parent)
{
}

void MasteringAdvicePanel::update(const audioplugins::common::analysis::AdviceSet& advice,
                                   const std::vector<audioplugins::common::analysis::ResonancePeak>& resonances,
                                   const float lraLu)
{
    advice_ = advice;
    resonances_ = resonances;
    lraLu_ = lraLu;
    hasAdvice_ = true;
    repaint();
}

void MasteringAdvicePanel::updateMeasurements(const std::vector<audioplugins::common::analysis::ResonancePeak>& resonances,
                                               const float lraLu)
{
    resonances_ = resonances;
    lraLu_ = lraLu;
    hasAdvice_ = false;
    repaint();
}

void MasteringAdvicePanel::setProximity(const AdvicePanelModel& model, const AdviceLabels& labels)
{
    proximity_ = model;
    labels_ = &labels;
    repaint();
}

void MasteringAdvicePanel::onNanoDisplay()
{
    const float w = static_cast<float>(getWidth());
    const float h = static_cast<float>(getHeight());
    if (w <= 0.f || h <= 0.f) return;

    beginPath();
    rect(0.f, 0.f, w, h);
    fillColor(DGL_NAMESPACE::Color(0x13, 0x13, 0x1f, 1.0f));
    fill();
    closePath();

    fontSize(9.0f);
    textAlign(ALIGN_LEFT | ALIGN_TOP);

    const float slotW = w / static_cast<float>(BandConfig::numBands);
    char line[64];

    for (size_t i = 0; hasAdvice_ && i < static_cast<size_t>(BandConfig::numBands); ++i)
    {
        const auto& eq = advice_.eq[i];
        const float x = static_cast<float>(i) * slotW + 4.f;

        std::snprintf(line, sizeof(line), "%.0fHz", BandConfig::bandCenterHz[i]);
        beginPath();
        fillColor(DGL_NAMESPACE::Color(0xcc, 0xcc, 0xcc, 1.0f));
        text(x, 4.f, line, nullptr);
        closePath();

        std::snprintf(line, sizeof(line), eq.gainDb == 0.f ? "flat" : "%+.1fdB", eq.gainDb);
        beginPath();
        fillColor(eq.gainDb == 0.f ? DGL_NAMESPACE::Color(0xaa, 0xaa, 0xaa, 1.0f)
                                    : eq.gainDb > 0.f ? DGL_NAMESPACE::Color(0x55, 0xdd, 0x77, 1.0f)
                                                       : DGL_NAMESPACE::Color(0xff, 0xaa, 0x44, 1.0f));
        text(x, 18.f, line, nullptr);
        closePath();
    }

    const auto& mb = advice_.mixbusComp;
    std::snprintf(line, sizeof(line), "Mixbus: T:%.0f  %.1f:1  A:%.0fms R:%.0fms  Mkp:+%.1fdB",
                  mb.thresholdDb, mb.ratio, mb.attackMs, mb.releaseMs, mb.makeupDb);
    if (hasAdvice_)
    {
        beginPath();
        fillColor(DGL_NAMESPACE::Color(0xcc, 0xcc, 0xcc, 1.0f));
        text(4.f, 36.f, line, nullptr);
        closePath();
    }

    if (! hasAdvice_)
    {
        if (lraLu_ > 0.f)
            std::snprintf(line, sizeof(line), "LRA: %.1f LU", lraLu_);
        else
            std::snprintf(line, sizeof(line), "LRA: --");
    }
    else if (lraLu_ > 0.f)
        std::snprintf(line, sizeof(line), "LRA: %.1f LU   Limiter target: %.1f LUFS   Ceiling: -1.0 dBTP",
                      lraLu_, advice_.limiter.targetLufsApprox);
    else
        std::snprintf(line, sizeof(line), "LRA: --   Limiter target: %.1f LUFS   Ceiling: -1.0 dBTP",
                      advice_.limiter.targetLufsApprox);
    beginPath();
    fillColor(DGL_NAMESPACE::Color(0xcc, 0xcc, 0xcc, 1.0f));
    text(4.f, 50.f, line, nullptr);
    closePath();

    // Belt-and-braces bound (mirrors the C1 clamp in AnalyserEngine::process()):
    // never draw more resonance rows than actually fit inside this panel's own
    // height, regardless of how many peaks are passed to update() -- DGL does
    // not clip a NanoSubWidget to its bounds, so an unbounded stepping loop
    // would paint straight past the window edge (I1, final whole-branch review).
    constexpr float rowStart = 68.f;
    constexpr float rowStep  = 12.f;
    const float rowsBottom = std::min(h, kProximityTop);
    const int maxRows = rowsBottom > rowStart ? static_cast<int>((rowsBottom - rowStart) / rowStep) : 0;

    float ry = rowStart;
    int rowsDrawn = 0;
    for (const auto& peak : resonances_)
    {
        if (rowsDrawn >= maxRows) break;

        std::snprintf(line, sizeof(line), "Cut: %.0fHz  Q:%.1f  %.1fdB", peak.freqHz, peak.q, peak.gainDb);
        beginPath();
        fillColor(DGL_NAMESPACE::Color(0xcc, 0xcc, 0xcc, 1.0f));
        text(4.f, ry, line, nullptr);
        closePath();
        ry += rowStep;
        ++rowsDrawn;
    }

    if (h >= kFullHeight)
        drawProximity(w);
}

void MasteringAdvicePanel::drawProximity(const float w)
{
    if (labels_ == nullptr) return;
    const AdvicePanelModel& m = proximity_;
    const DGL_NAMESPACE::Color body(0xcc, 0xcc, 0xcc, 1.0f);
    const DGL_NAMESPACE::Color dim(0x88, 0x88, 0x99, 1.0f);
    const DGL_NAMESPACE::Color amber(0xff, 0xaa, 0x44, 1.0f);
    const DGL_NAMESPACE::Color accent(0x55, 0xdd, 0x77, 1.0f);
    char buf[96];

    const auto put = [this](float x, float y, const char* str, const DGL_NAMESPACE::Color& colour)
    {
        beginPath();
        fillColor(colour);
        text(x, y, str, nullptr);
        closePath();
    };
    const auto scoreText = [&buf](const std::optional<float>& v, const char* fmt)
    {
        if (v) std::snprintf(buf, sizeof(buf), fmt, *v);
        else   std::snprintf(buf, sizeof(buf), "--");
        return std::string(buf);
    };

    float y = kProximityTop;
    beginPath();
    moveTo(4.f, y - 3.f);
    lineTo(w - 4.f, y - 3.f);
    strokeColor(DGL_NAMESPACE::Color(0x33, 0x33, 0x48, 1.0f));
    strokeWidth(1.f);
    stroke();
    closePath();

    fontSize(14.0f);
    std::string head = std::string(labels_->score) + " " + scoreText(m.score, "%.0f");
    put(4.f, y + 2.f, head.c_str(), m.score ? accent : dim);
    if (m.stableScore)
    {
        fontSize(10.0f);
        const std::string stable = "(" + std::string(labels_->stable) + " " + scoreText(m.stableScore, "%.0f") + ")";
        put(100.f, y + 5.f, stable.c_str(), body);
    }

    fontSize(10.0f);
    float x = 200.f;
    for (size_t i = 0; i < m.axisScores.size(); ++i)
    {
        const std::string axisText = std::string(labels_->axes[i]) + " " + scoreText(m.axisScores[i], "%.0f");
        put(x, y + 5.f, axisText.c_str(), m.axisScores[i] ? body : dim);
        x += 120.f;
    }
    y += 22.f;

    if (! m.status.empty())
    {
        put(4.f, y, m.status.c_str(), amber);
        y += 14.f;
    }

    if (m.score && m.lines.empty())
        put(4.f, y, labels_->noAdvice, dim);
    for (const auto& line : m.lines)
    {
        put(4.f, y, ("- " + line).c_str(), body);
        y += 14.f;
    }
}
