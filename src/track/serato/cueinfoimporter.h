#pragma once

#include "track/cueinfoimporter.h"

namespace muxxx {

class SeratoCueInfoImporter : public CueInfoImporter {
  public:
    using CueInfoImporter::CueInfoImporter;

    ~SeratoCueInfoImporter() override = default;

    bool hasCueOfType(CueType cueType) const override;

    double guessTimingOffsetMillis(
            const QString& filePath,
            const QString& fileType,
            const audio::SignalInfo& signalInfo) const override;
};

} // namespace muxxx
