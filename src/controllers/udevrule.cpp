#include "controllers/udevrule.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <QTimer>

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
#include <unistd.h>
#endif

#include <memory>

namespace {

constexpr char kRuleFileName[] = "69-mixxx-usb-uaccess.rules";

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
constexpr char kRuleAliasName[] = "mixxx-usb-uaccess.rules";
constexpr char kScriptFileName[] = "install_udev_rule.sh";
#endif

QString installDir() {
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    const QString appDir = qEnvironmentVariable("APPDIR");
    if (!appDir.isEmpty()) {
        const QString path = QDir(appDir).filePath(QStringLiteral("share/mixxx/udev"));
        if (QFileInfo::exists(path)) {
            return QDir::cleanPath(path);
        }
    }
    const QString applicationDir = QCoreApplication::applicationDirPath();
    if (!applicationDir.isEmpty()) {
        const QString path = QDir(applicationDir).filePath(QStringLiteral("../share/mixxx/udev"));
        const QString clean = QDir::cleanPath(path);
        if (QFileInfo::exists(clean)) {
            return clean;
        }
    }
#endif
    return {};
}

QString rulePath() {
    const QString dir = installDir();
    if (dir.isEmpty()) {
        return {};
    }
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    const QDir directory(dir);
    const QDir rulesDir(directory.filePath(QStringLiteral("rules.d")));
    const QStringList candidates = {
            directory.filePath(QString::fromLatin1(kRuleFileName)),
            directory.filePath(QString::fromLatin1(kRuleAliasName)),
            rulesDir.filePath(QString::fromLatin1(kRuleFileName)),
            rulesDir.filePath(QString::fromLatin1(kRuleAliasName)),
    };
    for (const QString& candidate : candidates) {
        if (QFileInfo::exists(candidate)) {
            return candidate;
        }
    }
#endif
    return {};
}

QString scriptPath() {
    const QString dir = installDir();
    if (dir.isEmpty()) {
        return {};
    }
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    const QString path = QDir(dir).filePath(QString::fromLatin1(kScriptFileName));
    if (QFileInfo::exists(path)) {
        return path;
    }
#endif
    return {};
}

QString shellQuote(const QString& value) {
    QString quoted = value;
    quoted.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QStringLiteral("'%1'").arg(quoted);
}

QString translate(const char* text) {
    return QCoreApplication::translate("UdevRule", text);
}

} // namespace

namespace mixxx::udevrule {

bool isSupported() {
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    if (geteuid() == 0) {
        return false;
    }
    if (qEnvironmentVariableIsSet("SNAP")) {
        return false;
    }
    const QString platform = QGuiApplication::platformName();
    return !platform.isEmpty() && platform != QStringLiteral("offscreen") &&
            platform != QStringLiteral("minimal");
#else
    return false;
#endif
}

bool isFlatpak() {
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    return qEnvironmentVariableIsSet("FLATPAK_ID");
#else
    return false;
#endif
}

bool isRuleInstalled() {
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    const QStringList directories = {
            QStringLiteral("/etc/udev/rules.d"),
            QStringLiteral("/usr/lib/udev/rules.d"),
            QStringLiteral("/lib/udev/rules.d"),
            QStringLiteral("/usr/local/lib/udev/rules.d"),
    };
    for (const QString& directory : directories) {
        const QDir dir(directory);
        if (QFileInfo::exists(dir.filePath(QString::fromLatin1(kRuleFileName))) ||
                QFileInfo::exists(dir.filePath(QString::fromLatin1(kRuleAliasName)))) {
            return true;
        }
    }
#endif
    return false;
}

QString manualInstructions() {
    const QString ruleName = QString::fromLatin1(kRuleFileName);
    if (isFlatpak()) {
        const QString appId = qEnvironmentVariable(
                "FLATPAK_ID", QStringLiteral("org.mixxx.Mixxx"));
        QString instructions = translate(
                "sudo install -m 0644 "
                "\"$(flatpak info --show-location %1)/files/share/mixxx/udev/%2\" "
                "/etc/udev/rules.d/\n"
                "sudo udevadm control --reload-rules\n"
                "sudo udevadm trigger --action=change --subsystem-match=usb "
                "--subsystem-match=hidraw");
        instructions.replace(QStringLiteral("%1"), appId);
        instructions.replace(QStringLiteral("%2"), ruleName);
        return instructions;
    }

    const QString path = rulePath();
    if (path.isEmpty()) {
        return translate("The udev rule file is missing from this installation.");
    }
    QString instructions = translate(
            "tmp=$(mktemp /tmp/mixxx-udev.XXXXXX)\n"
            "cp %1 \"$tmp\"\n"
            "sudo install -m 0644 \"$tmp\" /etc/udev/rules.d/%2\n"
            "rm -f \"$tmp\"\n"
            "sudo udevadm control --reload-rules\n"
            "sudo udevadm trigger --action=change --subsystem-match=usb "
            "--subsystem-match=hidraw");
    instructions.replace(QStringLiteral("%1"), shellQuote(path));
    instructions.replace(QStringLiteral("%2"), ruleName);
    return instructions;
}

void installRuleAsync(
        QObject* pContext,
        const std::function<void(InstallResult)>& callback) {
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    QObject* context = pContext ? pContext : QCoreApplication::instance();
    const QString rulePath = ::rulePath();
    const QString scriptPath = ::scriptPath();
    if (isFlatpak() || rulePath.isEmpty() || scriptPath.isEmpty()) {
        QTimer::singleShot(0, context, [callback]() {
            callback(InstallResult::Unavailable);
        });
        return;
    }

    QFile ruleFile(rulePath);
    QFile scriptFile(scriptPath);
    if (!ruleFile.open(QIODevice::ReadOnly | QIODevice::Text) ||
            !scriptFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTimer::singleShot(0, context, [callback]() {
            callback(InstallResult::Failed);
        });
        return;
    }
    const QString rule = QString::fromUtf8(ruleFile.readAll());
    const QString script = QString::fromUtf8(scriptFile.readAll());
    if (rule.isEmpty() || script.isEmpty()) {
        QTimer::singleShot(0, context, [callback]() {
            callback(InstallResult::Failed);
        });
        return;
    }

    const QString pkexec = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
    if (pkexec.isEmpty()) {
        QTimer::singleShot(0, context, [callback]() {
            callback(InstallResult::Unavailable);
        });
        return;
    }

    const QStringList arguments = {
            QStringLiteral("/bin/sh"),
            QStringLiteral("-c"),
            script,
            QStringLiteral("mixxx-install-udev-rule"),
            rule,
            QString::fromLatin1(kRuleFileName),
    };
    QProcess* pProcess = new QProcess(context);
    auto completed = std::make_shared<bool>(false);
    auto complete = [pProcess, callback, completed](InstallResult result) {
        if (*completed) {
            return;
        }
        *completed = true;
        pProcess->deleteLater();
        callback(result);
    };
    QObject::connect(pProcess,
            qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            context,
            [complete](int exitCode, QProcess::ExitStatus exitStatus) {
                if (exitStatus == QProcess::CrashExit) {
                    complete(InstallResult::Failed);
                } else if (exitCode == 0) {
                    complete(InstallResult::Success);
                } else if (exitCode == 126) {
                    complete(InstallResult::Cancelled);
                } else {
                    complete(InstallResult::Failed);
                }
            });
    QObject::connect(pProcess,
            &QProcess::errorOccurred,
            context,
            [complete](QProcess::ProcessError error) {
                if (error == QProcess::FailedToStart) {
                    complete(InstallResult::Unavailable);
                }
            });
    pProcess->start(pkexec, arguments);
#else
    Q_UNUSED(pContext);
    QTimer::singleShot(0, QCoreApplication::instance(), [callback]() {
        callback(InstallResult::Unavailable);
    });
#endif
}

} // namespace mixxx::udevrule
