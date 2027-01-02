#pragma once

#include <QString>
#include <functional>

class QObject;

namespace mixxx::udevrule {

enum class InstallResult {
    Success,
    Cancelled,
    Unavailable,
    Failed,
};

bool isSupported();
bool isFlatpak();
bool isRuleInstalled();
QString manualInstructions();
void installRuleAsync(
        QObject* pContext,
        const std::function<void(InstallResult)>& callback);

} // namespace mixxx::udevrule
