#pragma once

// required for Qt-Macros
#include <qobjectdefs.h>

namespace muxxx {
Q_NAMESPACE

enum class OverviewType {
    Filtered,
    HSV,
    RGB,
};
Q_ENUM_NS(OverviewType);

} // namespace muxxx
