//
// C++ Implementation: parserm3u
//
// Description: module to parse m3u(plaintext) formatted playlists
//
// Author: Ingo Kossyk <kossyki@cs.tu-berlin.de>, (C) 2004
// Author: Tobias Rafreider trafreider@mixxx.org, (C) 2011
//
// Copyright: See COPYING file that comes with this distribution
//

#include "library/parserm3u.h"

#include <QDir>
#include <QMessageBox>
#include <QRegularExpression>
#include <QUrl>
#include <QtDebug>

#include <limits>

#include <unicode/ucnv.h>
#include <unicode/ucnv_err.h>
#include <unicode/utypes.h>

#include "errordialoghandler.h"

namespace {

const char kStandardM3uTextEncoding[] = "windows-1250";
const char kM3uHeader[] = "#EXTM3U";
const char kM3uCommentPrefix[] = "#";

const auto kUniversalEndOfLineRegEx =
        QRegularExpression(QStringLiteral("\r\n|\r|\n"));

bool decodeWithIcu(const QByteArray& bytes, QString* result) {
    if (bytes.size() > std::numeric_limits<int32_t>::max()) {
        return false;
    }

    UErrorCode status = U_ZERO_ERROR;
    UConverter* converter =
            ucnv_open(kStandardM3uTextEncoding, &status);

    if (U_FAILURE(status) || converter == nullptr) {
        qWarning() << "Failed to open ICU decoder";
        return false;
    }

    const int32_t inputLength = static_cast<int32_t>(bytes.size());

    status = U_ZERO_ERROR;
    const int32_t requiredLength = ucnv_toUChars(
            converter,
            nullptr,
            0,
            bytes.constData(),
            inputLength,
            &status);

    if (status != U_BUFFER_OVERFLOW_ERROR && U_FAILURE(status)) {
        ucnv_close(converter);
        return false;
    }

    status = U_ZERO_ERROR;
    ucnv_resetToUnicode(converter);

    result->resize(requiredLength);

    const int32_t actualLength = ucnv_toUChars(
            converter,
            reinterpret_cast<UChar*>(result->data()),
            requiredLength,
            bytes.constData(),
            inputLength,
            &status);

    ucnv_close(converter);

    if (U_FAILURE(status)) {
        return false;
    }

    result->resize(actualLength);
    return true;
}

bool encodeWithIcu(const QString& text, QByteArray* result) {
    if (text.size() > std::numeric_limits<int32_t>::max()) {
        return false;
    }

    UErrorCode status = U_ZERO_ERROR;
    UConverter* converter =
            ucnv_open(kStandardM3uTextEncoding, &status);

    if (U_FAILURE(status) || converter == nullptr) {
        qWarning() << "Failed to open ICU encoder";
        return false;
    }

    status = U_ZERO_ERROR;
    ucnv_setFromUCallBack(
            converter,
            UCNV_FROM_U_CALLBACK_STOP,
            nullptr,
            nullptr,
            nullptr,
            &status);

    if (U_FAILURE(status)) {
        ucnv_close(converter);
        return false;
    }

    const auto* source =
            reinterpret_cast<const UChar*>(text.utf16());

    const int32_t sourceLength = static_cast<int32_t>(text.size());

    status = U_ZERO_ERROR;
    const int32_t requiredLength = ucnv_fromUChars(
            converter,
            nullptr,
            0,
            source,
            sourceLength,
            &status);

    if (status != U_BUFFER_OVERFLOW_ERROR && U_FAILURE(status)) {
        ucnv_close(converter);
        return false;
    }

    status = U_ZERO_ERROR;
    ucnv_resetFromUnicode(converter);

    result->resize(requiredLength);

    const int32_t actualLength = ucnv_fromUChars(
            converter,
            result->data(),
            requiredLength,
            source,
            sourceLength,
            &status);

    ucnv_close(converter);

    if (U_FAILURE(status)) {
        return false;
    }

    result->resize(actualLength);
    return true;
}

} // anonymous namespace

bool ParserM3u::isPlaylistFilenameSupported(const QString& fileName) {
    return fileName.endsWith(".m3u", Qt::CaseInsensitive) ||
            fileName.endsWith(".m3u8", Qt::CaseInsensitive);
}

QList<QString> ParserM3u::parseAllLocations(
        const QString& playlistFile) {
    QList<QString> paths;

    QFile file(playlistFile);

    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "Failed to open playlist file"
                   << playlistFile
                   << file.errorString();
        return paths;
    }

    const QByteArray byteArray = file.readAll();
    QString fileContents;

    if (Parser::isUtf8(byteArray.constData())) {
        fileContents = QString::fromUtf8(byteArray);
    } else if (!decodeWithIcu(byteArray, &fileContents)) {
        qWarning() << "Failed to decode playlist using"
                   << kStandardM3uTextEncoding
                   << "Falling back to UTF-8";

        fileContents = QString::fromUtf8(byteArray);
    }

    if (!fileContents.startsWith(kM3uHeader)) {
        qWarning() << "M3U playlist file"
                   << playlistFile
                   << "does not start with"
                   << kM3uHeader;
    }

    const QStringList fileLines =
            fileContents.split(kUniversalEndOfLineRegEx);

    for (const QString& line : fileLines) {
        if (line.startsWith(kM3uCommentPrefix)) {
            continue;
        }

        paths.append(line);
    }

    return paths;
}

bool ParserM3u::writeM3UFile(
        const QString& file_str,
        const QList<QString>& items,
        bool useRelativePath) {
    return writeM3UFile(file_str, items, useRelativePath, false);
}

bool ParserM3u::writeM3U8File(
        const QString& file_str,
        const QList<QString>& items,
        bool useRelativePath) {
    return writeM3UFile(file_str, items, useRelativePath, true);
}

bool ParserM3u::writeM3UFile(
        const QString& file_str,
        const QList<QString>& items,
        bool useRelativePath,
        bool useUtf8) {

    bool urlEncodingUsed = false;

    QDir baseDirectory(QFileInfo(file_str).canonicalPath());

    QString fileContents(QStringLiteral("#EXTM3U\n"));

    for (const QString& item : items) {
        fileContents += QStringLiteral("#EXTINF\n");

        QString trackPath = useRelativePath
                ? baseDirectory.relativeFilePath(item)
                : item;

        if (!useUtf8) {
            QByteArray encodedTrack;
            QString decodedTrack;

            if (!encodeWithIcu(trackPath, &encodedTrack) ||
                    !decodeWithIcu(encodedTrack, &decodedTrack) ||
                    decodedTrack != trackPath) {

                trackPath = QUrl::fromLocalFile(item).toString(
                        QUrl::FullyEncoded);

                urlEncodingUsed = true;
            }
        }

        fileContents += trackPath + QStringLiteral("\n");
    }

    QByteArray outputByteArray;

    if (useUtf8) {
        outputByteArray = fileContents.toUtf8();
    } else if (!encodeWithIcu(fileContents, &outputByteArray)) {
        qWarning() << "Failed to encode M3U file using"
                   << kStandardM3uTextEncoding
                   << "Falling back to UTF-8";

        outputByteArray = fileContents.toUtf8();
    }

    QFile file(file_str);

    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        ErrorDialogHandler* pDialogHandler =
                ErrorDialogHandler::instance();

        ErrorDialogProperties* props =
                pDialogHandler->newDialogProperties();

        props->setType(DLG_WARNING);
        props->setTitle(QObject::tr("Playlist Export Failed"));
        props->setText(
                QObject::tr("Could not create file") + " " + file_str);
        props->setDetails(file.errorString());

        pDialogHandler->requestErrorDialog(props);
        return false;
    }

    if (urlEncodingUsed) {
        QMessageBox::information(
                nullptr,
                QObject::tr("Playlist Export Has Special Characters"),
                QObject::tr(
                        "Some file paths in the playlist have special characters. "
                        "These file paths will be encoded as absolute path URLs. "
                        "Please select the m3u8 format for better and lossless exporting."));
    }

    file.write(outputByteArray);
    file.close();

    return true;
}
