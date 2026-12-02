#pragma once

#include <QByteArray>
#include <QColor>
#include <QImage>

namespace muxxx {

typedef QByteArray ImageDigest;

ImageDigest digestImage(const QImage& image);

QColor extractImageBackgroundColor(const QImage& image);

} // namespace muxxx
