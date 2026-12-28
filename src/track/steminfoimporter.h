#pragma once

#include <QByteArray>
#include <QMimeType>

#include "track/steminfo.h"

namespace mixxx {

/// Importer class for StemInfo objects that contains metadata about the stems of a track.
class StemInfoImporter {
  public:
    static std::optional<StemInfo> importStemInfos(
            const QByteArray& manifest);

    static QByteArray exportStemInfos(
            const StemInfo& manifest);

    // Optionally check the audio stream topology for files without a stem atom.
    static bool maybeStemFile(const QString& filePath,
            bool checkFileContent = false);

    static bool hasStemMimeType(const QString& filePath);
    static bool hasStemAtom(const QString& filePath);
    static bool hasStemFileChannelStructure(const QString& filePath);
    static bool hasStemFileExtension(const QString& filePath);
    static bool isStemMimeType(const QMimeType& mimeType);
};

} // namespace mixxx
