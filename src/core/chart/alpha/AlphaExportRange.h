#pragma once

#include "core/chart/parser/SimaiParser.h"

namespace miacode::alpha {

struct ExportRange {
    double start = -1;
    double end = -1;

    bool valid() const { return start >= 0 && end > start; }
};

// The two markers use the main chart clock, even between overlay streams.
// Apply the document offset once when entering the audio/export time domain.
inline ExportRange exportRange(const SimaiParseResult& parsed, double firstSeconds)
{
    if (parsed.exportStart < 0 || parsed.exportEnd <= parsed.exportStart) return {};
    const double start = qMax(0.0, parsed.exportStart + firstSeconds);
    const double end = parsed.exportEnd + firstSeconds;
    return end > start ? ExportRange{start, end} : ExportRange{};
}

}  // namespace miacode::alpha
