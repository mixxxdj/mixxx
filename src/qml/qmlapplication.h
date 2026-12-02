#pragma once

#include <QApplication>
#include <QQmlApplicationEngine>
#include <QString>
#include <QTimer>
#include <memory>

#include "coreservices.h"
#include "qmlautoreload.h"
#include "util/parented_ptr.h"

class ControlProxy;
class ControlPushButton;
class GuiTick;
class VisualsManager;
class QQuickWindow;

namespace muxxx {
namespace qml {

class QmlApplication : public QObject {
    Q_OBJECT
  public:
    QmlApplication(
            QApplication* app,
            std::shared_ptr<CoreServices> pCoreServices,
            const QString& mainQmlFilePath = QString());
    ~QmlApplication() override;

    bool isReady() const {
        return m_loadSucceeded;
    }

  public slots:
    bool loadQml(const QString& path);

  private slots:
    void slotFrameSwapped();
    void slotWindowChanged(QQuickWindow* window);

  private:
    void registerImageProvider();
    void setupSpinnyCoverControls();
    void updateSpinnyCoverControls();

    std::shared_ptr<CoreServices> m_pCoreServices;
    std::unique_ptr<::VisualsManager> m_visualsManager;
    std::unique_ptr<GuiTick> m_pGuiTick;
    QTimer m_guiTickTimer;

    parented_ptr<ControlProxy> m_pShowSpinny;
    parented_ptr<ControlProxy> m_pShowCover;
    std::unique_ptr<ControlPushButton> m_pShowSpinnyAndOrCover;
    std::unique_ptr<ControlPushButton> m_pSelectBigSpinnyCover;
    std::unique_ptr<ControlPushButton> m_pShowSmallSpinnyCover;
    std::unique_ptr<ControlPushButton> m_pShowBigSpinnyCover;
    std::unique_ptr<ControlPushButton> m_pWaveformOverviewType;

    QString m_mainFilePath;

    std::unique_ptr<QQmlApplicationEngine> m_pAppEngine;
    bool m_ownsWaveformWidgetFactory{false};
    bool m_loadSucceeded;
    QmlAutoReload m_autoReload;

};

} // namespace qml
} // namespace muxxx
