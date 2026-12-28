#include "controllers/controller.h"

#include <QJSEngine>
#include <algorithm>

#include "controllers/scripting/controllerscriptmoduleengine.h"
#include "controllers/scripting/legacy/controllerscriptenginelegacy.h"
#include "moc_controller.cpp"
#include "util/cmdlineargs.h"
#include "util/screensaver.h"

namespace {
QString loggingCategoryPrefix(const QString& deviceName) {
    return QStringLiteral("controller.") +
            RuntimeLoggingCategory::removeInvalidCharsFromCategory(deviceName.toLower());
}

/// A mapping whose script files include an ES module (.mjs) runs on the
/// ControllerScriptModuleEngine, with that module as its entry point.
std::optional<QFileInfo> findModuleEntryFile(
        const QList<LegacyControllerMapping::ScriptFileInfo>& scriptFiles) {
    for (const auto& script : scriptFiles) {
        if (script.file.suffix() == QStringLiteral("mjs")) {
            return script.file;
        }
    }
    return std::nullopt;
}
} // namespace

Controller::Controller(const QString& deviceName)
        : m_sDeviceName(deviceName),
          m_logBase(loggingCategoryPrefix(deviceName)),
          m_logInput(loggingCategoryPrefix(deviceName) + QStringLiteral(".input")),
          m_logOutput(loggingCategoryPrefix(deviceName) + QStringLiteral(".output")),
          m_pScriptEngine(nullptr),
          m_bIsOutputDevice(false),
          m_bIsInputDevice(false),
          m_bIsOpen(false),
          m_bLearning(false) {
    m_userActivityInhibitTimer.start();
}

Controller::~Controller() {
    // Don't close the device here. Sub-classes should close the device in their
    // destructors.
}

ControllerJSProxy* Controller::jsProxy() {
    return new ControllerJSProxy(this);
}

QString Controller::physicalTransport2String(PhysicalTransportProtocol protocol) {
    switch (protocol) {
    case PhysicalTransportProtocol::USB:
        return QStringLiteral("USB");
    case PhysicalTransportProtocol::BlueTooth:
        return QStringLiteral("Bluetooth");
    case PhysicalTransportProtocol::I2C:
        return QStringLiteral("I2C");
    case PhysicalTransportProtocol::SPI:
        return QStringLiteral("SPI");
    case PhysicalTransportProtocol::FireWire:
        return QStringLiteral("Firewire - IEEE 1394");
    case PhysicalTransportProtocol::UNKNOWN:
        break; // Effectively fallthrough
    }
    return tr("Unknown");
}

void Controller::startEngine() {
    qCInfo(m_logBase) << "Starting engine";
    if (m_pScriptEngine) {
        qCWarning(m_logBase) << "startEngine(): Engine already exists! Restarting:";
        stopEngine();
    }
    if (findModuleEntryFile(getMappingScriptFiles()).has_value()) {
        m_pScriptEngine = std::make_shared<ControllerScriptModuleEngine>(this, m_logBase);
    } else {
        m_pScriptEngine = std::make_shared<ControllerScriptEngineLegacy>(this, m_logBase);
    }
    QObject::connect(m_pScriptEngine.get(),
            &ControllerScriptEngineBase::beforeShutdown,
            this,
            &Controller::slotBeforeEngineShutdown);
    emit engineStarted(m_pScriptEngine.get());
}

void Controller::stopEngine() {
    qCInfo(m_logBase) << "Shutting down engine";
    if (!m_pScriptEngine) {
        qCWarning(m_logBase) << "No engine exists!";
        return;
    }
    m_pScriptEngine.reset();
    emit engineStopped();
}

bool Controller::applyMapping([[maybe_unused]] const QString& resourcePath) {
    qCInfo(m_logBase) << "Applying controller mapping...";

    // Load the script code into the engine
    if (!m_pScriptEngine) {
        qCWarning(m_logBase) << "No engine exists!";
        return false;
    }

    QList<LegacyControllerMapping::ScriptFileInfo> scriptFiles = getMappingScriptFiles();
    if (scriptFiles.isEmpty()) {
        qCWarning(m_logBase)
                << "No script functions available! Did the XML file(s) load "
                   "successfully? See above for any errors.";
        return true;
    }

    const std::optional<QFileInfo> moduleEntryFile = findModuleEntryFile(scriptFiles);
    auto pModuleEngine =
            std::dynamic_pointer_cast<ControllerScriptModuleEngine>(m_pScriptEngine);
    // startEngine() picks the kind of engine from the mapping, so the mapping
    // must be set before the engine is started.
    VERIFY_OR_DEBUG_ASSERT(moduleEntryFile.has_value() == (pModuleEngine != nullptr)) {
        qCWarning(m_logBase) << "Script engine does not match the mapping. Was "
                                "the engine started before the mapping was set?";
        return false;
    }

    m_pScriptEngine->setSettings(getMappingSettings());

    if (pModuleEngine) {
        pModuleEngine->setModuleFileInfo(*moduleEntryFile);
        return pModuleEngine->initialize();
    }

    auto pLegacyEngine = std::dynamic_pointer_cast<ControllerScriptEngineLegacy>(m_pScriptEngine);
    VERIFY_OR_DEBUG_ASSERT(pLegacyEngine) {
        return false;
    }
    pLegacyEngine->setScriptFiles(scriptFiles);
#ifdef MIXXX_USE_QML
    pLegacyEngine->setModulePaths(getMappingModules());
    pLegacyEngine->setInfoScreens(getMappingInfoScreens());
    pLegacyEngine->setResourcePath(resourcePath);
#endif
    return pLegacyEngine->initialize();
}

void Controller::startLearning() {
    qCDebug(m_logBase) << m_sDeviceName << "started learning";
    m_bLearning = true;
}

void Controller::stopLearning() {
    //qDebug() << m_sDeviceName << "stopped learning.";
    m_bLearning = false;

}

void Controller::send(const QList<int>& data, unsigned int) {
    // If you change this implementation, also change it in HidController (That
    // function is required due to HID devices having report IDs)

    // The length parameter is here for backwards compatibility for when scripts
    // were required to specify it.

    QByteArray msg;
    msg.resize(data.size());
    std::copy(data.cbegin(), data.cend(), msg.begin());
    sendBytes(msg);
}

void Controller::triggerActivity() {
    // Inhibit Updates for 1000 milliseconds
    if (m_userActivityInhibitTimer.elapsed() > 1000) {
        mixxx::ScreenSaverHelper::triggerUserActivity();
        m_userActivityInhibitTimer.start();
    }
}

void Controller::receive(const QByteArray& data, mixxx::Duration timestamp) {
    if (!m_pScriptEngine) {
        //qWarning() << "Controller::receive called with no active engine!";
        // Don't complain, since this will always show after closing a device as
        //  queued signals flush out
        return;
    }
    triggerActivity();

    int length = data.size();
    if (CmdlineArgs::Instance()
                    .getControllerDebug() &&
            m_logInput().isDebugEnabled()) {
        // Formatted packet display
        QString message = QString("t:%2, %3 bytes:\n")
                                  .arg(timestamp.formatMillisWithUnit(),
                                          QString::number(length));
        for (int i = 0; i < length; i++) {
            QString spacer;
            if ((i + 1) % 16 == 0) {
                spacer = QStringLiteral("\n");
            } else if ((i + 1) % 4 == 0) {
                spacer = QStringLiteral("  ");
            } else {
                spacer = QStringLiteral(" ");
            }
            // cast to quint8 to avoid that negative chars are for instance displayed as ffffffff instead of the desired ff
            message += QString::number(static_cast<quint8>(data.at(i)), 16)
                               .toUpper()
                               .rightJustified(2, QChar('0')) +
                    spacer;
        }
        qCDebug(m_logInput).noquote() << message;
    }

    m_pScriptEngine->handleIncomingData(data);
}
void Controller::slotBeforeEngineShutdown() {
    /* Override this to get called before the JS engine shuts down */
    qCDebug(m_logInput) << "Engine shutdown";
}
