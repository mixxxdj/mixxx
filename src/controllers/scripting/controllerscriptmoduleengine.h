#pragma once

#include <QFileInfo>
#include <QFileSystemWatcher>

#include "controllers/scripting/controllerscriptenginebase.h"

/// ControllerScriptModuleEngine runs controller mappings written as ES modules.
///
/// The entry module must default-export a class. Mixxx constructs one instance
/// of it, which represents the controller, passing an options object with
/// `name`, `debug` and `settings`. The instance may implement `init()`, called
/// once it is constructed, `shutdown()` and `incomingData(data)`.
///
/// Mixxx's API is imported from the "mixxx" module:
/// `import { engine, controller, ColorMapper } from "mixxx";`
/// MIDI XML script bindings are not supported; bind handlers with
/// `controller.makeInputHandler()`.
class ControllerScriptModuleEngine : public ControllerScriptEngineBase {
    Q_OBJECT
  public:
    explicit ControllerScriptModuleEngine(
            Controller* controller, const RuntimeLoggingCategory& logger);
    ~ControllerScriptModuleEngine() override;

    bool initialize() override;

    bool handleIncomingData(const QByteArray& data) override;

    void setModuleFileInfo(const QFileInfo& moduleFileInfo) {
        m_moduleFileInfo = moduleFileInfo;
    }

  private:
    void shutdown() override;

    /// Returns the mapping instance's method bound to the instance, or an
    /// undefined value if there is no such method.
    QJSValue bindMethod(const QString& name);

    QJSValue m_mappingInstance;
    QJSValue m_incomingDataFunction;

    QFileInfo m_moduleFileInfo;
    QFileSystemWatcher m_fileWatcher;

    friend class ControllerScriptModuleEngineTest;
};
