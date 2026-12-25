#pragma once

#include <QString>
#include <cmath>

// Prints the drift of every buffer to the console. Enable it to check how far
// the deck position drifts from the vinyl.
constexpr bool kDebugDrift = false;

// Colors a drift in seconds for the console: green < 10 ms, yellow < 50 ms,
// red otherwise.
inline QString colorDrift(double drift) {
    const double absDrift = std::fabs(drift);
    const char* color;

    if (absDrift < 0.01) {
        color = "\033[32m"; // green
    } else if (absDrift < 0.05) {
        color = "\033[33m"; // yellow
    } else {
        color = "\033[31m"; // red
    }

    return QString::fromLatin1(color) + QString::asprintf("%+9.6f", drift) +
            QStringLiteral("\033[0m");
}
