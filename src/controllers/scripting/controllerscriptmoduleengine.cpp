#include "controllers/scripting/controllerscriptmoduleengine.h"

#include <QJSEngine>

#include "controllers/controller.h"
#include "controllers/scripting/colormapperjsproxy.h"
#include "controllers/scripting/legacy/controllerscriptinterfacelegacy.h"
#include "moc_controllerscriptmoduleengine.cpp"

ControllerScriptModuleEngine::ControllerScriptModuleEngine(
        Controller* controller, const RuntimeLoggingCategory& logger)
        : ControllerScriptEngineBase(controller, logger) {
    connect(&m_fileWatcher,
            &QFileSystemWatcher::fileChanged,
            this,
            &ControllerScriptModuleEngine::reload);
}

ControllerScriptModuleEngine::~ControllerScriptModuleEngine() {
    shutdown();
}

bool ControllerScriptModuleEngine::initialize() {
#if QT_VERSION < QT_VERSION_CHECK(6, 5, 0)
    // QJSEngine::registerModule(), which provides the "mixxx" module, was
    // added in Qt 6.5.
    const QString error = QStringLiteral(
            "Controller mappings written as ES modules require Qt 6.5 or later.");
    qCWarning(m_logger) << error;
    scriptErrorDialog(error, error, true);
    return false;
#else
    if (!ControllerScriptEngineBase::initialize()) {
        return false;
    }

    // Watch the file before importing it, so a broken module can be fixed
    // without restarting Mixxx.
    const QString modulePath = m_moduleFileInfo.absoluteFilePath();
    if (!m_fileWatcher.files().contains(modulePath) && !m_fileWatcher.addPath(modulePath)) {
        qCWarning(m_logger) << "Failed to watch script file" << modulePath;
    }

    // For now, the "mixxx" module provides the legacy `engine` API.
    QJSValue mixxxModule = m_pJSEngine->newObject();
    mixxxModule.setProperty(QStringLiteral("engine"),
            m_pJSEngine->newQObject(new ControllerScriptInterfaceLegacy(this, m_logger)));
    mixxxModule.setProperty(QStringLiteral("ColorMapper"),
            m_pJSEngine->newQMetaObject(&ColorMapperJSProxy::staticMetaObject));
    // m_pController is nullptr in tests.
    if (m_pController) {
        mixxxModule.setProperty(QStringLiteral("controller"),
                m_pJSEngine->newQObject(m_pController->jsProxy()));
    }
    m_pJSEngine->registerModule(QStringLiteral("mixxx"), mixxxModule);

    QJSValue mod = m_pJSEngine->importModule(modulePath);
    if (mod.isError()) {
        showScriptExceptionDialog(mod, true);
        shutdown();
        return false;
    }

    QJSValue mappingClass = mod.property(QStringLiteral("default"));
    if (!mappingClass.isCallable()) {
        const QString error = QStringLiteral(
                "Controller mapping module %1 does not default-export a class.")
                                      .arg(modulePath);
        qCWarning(m_logger) << error;
        scriptErrorDialog(error, error, true);
        shutdown();
        return false;
    }

    // For testing, only check that the module loads, like the legacy engine.
    if (m_bTesting) {
        return true;
    }

    QJSValue settings = m_pJSEngine->newObject();
    for (auto it = m_settings.constBegin(); it != m_settings.constEnd(); ++it) {
        settings.setProperty(it.key(), it.value());
    }
    QJSValue options = m_pJSEngine->newObject();
    // m_pController is nullptr in tests.
    options.setProperty(QStringLiteral("name"),
            m_pController ? m_pController->getName() : QString{});
    options.setProperty(QStringLiteral("debug"), m_logger().isDebugEnabled());
    options.setProperty(QStringLiteral("settings"), settings);

    m_mappingInstance = mappingClass.callAsConstructor(QJSValueList{options});
    if (m_mappingInstance.isError()) {
        showScriptExceptionDialog(m_mappingInstance, true);
        shutdown();
        return false;
    }

    QJSValue initFunction = bindMethod(QStringLiteral("init"));
    if (initFunction.isCallable() && !executeFunction(&initFunction)) {
        shutdown();
        return false;
    }

    m_incomingDataFunction = bindMethod(QStringLiteral("incomingData"));
    return true;
#endif
}

bool ControllerScriptModuleEngine::handleIncomingData(const QByteArray& data) {
    // This function is called from outside the controller engine, so we can't
    // use VERIFY_OR_DEBUG_ASSERT here
    if (!m_pJSEngine || !m_incomingDataFunction.isCallable()) {
        return false;
    }
    // QByteArray converts to an ArrayBuffer, which can't be indexed directly.
    const QJSValue bytes = m_pJSEngine->globalObject()
                                   .property(QStringLiteral("Uint8Array"))
                                   .callAsConstructor(QJSValueList{
                                           m_pJSEngine->toScriptValue(data)});
    return executeFunction(&m_incomingDataFunction, QJSValueList{bytes});
}

QJSValue ControllerScriptModuleEngine::bindMethod(const QString& name) {
    QJSValue method = m_mappingInstance.property(name);
    if (!method.isCallable()) {
        return QJSValue();
    }
    // Bind the method so `this` is the mapping instance when called from C++.
    return method.property(QStringLiteral("bind"))
            .callWithInstance(method, QJSValueList{m_mappingInstance});
}

void ControllerScriptModuleEngine::shutdown() {
    if (!m_pJSEngine) {
        return;
    }
    QJSValue shutdownFunction = bindMethod(QStringLiteral("shutdown"));
    if (shutdownFunction.isCallable()) {
        executeFunction(&shutdownFunction);
    }
    // These must not outlive the JS engine.
    // Otherwise, the JS engine may crash (use-after-free)!
    m_incomingDataFunction = QJSValue();
    m_mappingInstance = QJSValue();
    ControllerScriptEngineBase::shutdown();
}
