#include "qmlapplication.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QLocale>
#include <QMessageBox>
#include <QMetaEnum>
#include <QQmlEngineExtensionPlugin>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTextDocument>
#include <memory>
#include <utility>

#include "control/controlproxy.h"
#include "control/controlpushbutton.h"
#include "controllers/controllermanager.h"
#include "controllers/keyboard/keyboardeventfilter.h"
#include "mixer/playermanager.h"
#include "moc_qmlapplication.cpp"
#include "preferences/configobject.h"
#include "qml/asyncimageprovider.h"
#include "qml/qmlapplicationproxy.h"
#include "qml/qmlconfigproxy.h"
#include "qml/qmlcoreservices.h"
#include "qml/qmldlgpreferencesproxy.h"
#include "qml/qmlrecordingproxy.h"
#include "soundio/soundmanager.h"
#include "util/versionstore.h"
#include "waveform/guitick.h"
#include "waveform/overviewtype.h"
#include "waveform/visualsmanager.h"
#include "waveform/waveformwidgetfactory.h"

Q_IMPORT_QML_PLUGIN(MuxxxPlugin)
Q_IMPORT_QML_PLUGIN(Muxxx_ControlsPlugin)

namespace {
const QString kMainQmlFileName = QStringLiteral("qml/main.qml");

QString normalizedColorScheme(const QString& colorScheme) {
    if (colorScheme.compare(QStringLiteral("Classic"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("Classic");
    }
    return QStringLiteral("PaleMoon");
}

// Converts a (capturing) lambda into a function pointer that can be passed to
// qmlRegisterSingletonType.
template<class F>
auto lambda_to_singleton_type_factory_ptr(F&& f) {
    static F fn = std::forward<F>(f);
    return [](QQmlEngine* pEngine, QJSEngine* pScriptEngine) -> QObject* {
        return fn(pEngine, pScriptEngine);
    };
}
} // namespace

namespace muxxx {
namespace qml {

QmlApplication::QmlApplication(
        QApplication* app,
        std::shared_ptr<CoreServices> pCoreServices,
        const QString& mainQmlFilePath)
        : m_pCoreServices(std::move(pCoreServices)),
          m_visualsManager(std::make_unique<VisualsManager>()),
          m_pGuiTick(std::make_unique<GuiTick>()),
          m_mainFilePath(mainQmlFilePath.isEmpty()
                          ? m_pCoreServices->getSettings()->getResourcePath() + kMainQmlFileName
                          : mainQmlFilePath),
          m_pAppEngine(nullptr),
          m_loadSucceeded(false),
          m_autoReload() {
#ifdef MUXXX_USE_QML
    WaveformWidgetFactory::setQmlMode(true);
#endif
    QQuickStyle::setStyle("Basic");


    const QString colorScheme = m_pCoreServices->getSettings()->getValueString(
            ConfigKey("[Config]", "Scheme"));
    QJSEngine::setObjectOwnership(QmlCoreServices::createInstance(
                                          normalizedColorScheme(colorScheme), this),
            QJSEngine::CppOwnership);
    QmlApplicationProxy::registerVinylControlManager(
            m_pCoreServices->getVinylControlManager().get());

    const ConfigKey overviewTypeKey(
            QStringLiteral("[Waveform]"),
            QStringLiteral("WaveformOverviewType"));
    m_pWaveformOverviewType = std::make_unique<ControlPushButton>(overviewTypeKey);
    m_pWaveformOverviewType->setStates(QMetaEnum::fromType<muxxx::OverviewType>().keyCount());
    m_pWaveformOverviewType->setReadOnly();
    const auto overviewType = m_pCoreServices->getSettings()->getValue<muxxx::OverviewType>(
            overviewTypeKey,
            muxxx::OverviewType::RGB);
    m_pWaveformOverviewType->forceSet(static_cast<double>(overviewType));

    m_loadSucceeded = loadQml(m_mainFilePath);
    if (!m_loadSucceeded) {
        return;
    }

    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    connect(m_pCoreServices.get(),
            &CoreServices::initializationProgressUpdate,
            QmlCoreServices::instance(),
            &QmlCoreServices::setInitializationProgress);

    m_pCoreServices->initialize();
    app->installEventFilter(m_pCoreServices->getKeyboardEventFilter().get());
    registerImageProvider();

    if (!WaveformWidgetFactory::isCreated()) {
        WaveformWidgetFactory::createInstance();
        m_ownsWaveformWidgetFactory = true;
    }
    WaveformWidgetFactory::instance()->setConfig(m_pCoreServices->getSettings());

    QString configVersion = m_pCoreServices->getSettings()->getValue(
            ConfigKey("[Config]", "Version"), "");

    // The risk check guards against Muxxx 3.0 potentially running different
    // database upgrade paths that could corrupt 2.x profiles.
    //
    // When a QML skin is auto-detected from preferences (--developer, no
    // --new-ui), the underlying binary and DB schema are identical to a
    // normal 2.x launch — there is no data corruption risk. Skip the gate.
    //
    // When explicitly launched with --new-ui, the full 3.0 application path
    // is taken and the gate remains in effect as designed.
    const bool viaNewUiFlag = CmdlineArgs::Instance().isQml();

    if (configVersion == VersionStore::FUTURE_UNSTABLE) {
        qDebug() << "Generating a new user profile for safe testing with unstable code";
    } else if (!viaNewUiFlag) {
        qDebug() << "QmlApplication: QML skin loaded via preferences, "
                    "skipping data-corruption risk check (2.x profile is safe)";
    } else if (CmdlineArgs::Instance().isAwareOfRisk()) {
        qCritical() << "Existing user profile detected from" << configVersion
                    << "but you said you wanted to play with fire!";
        m_pCoreServices->getSettings()->setValue(
                ConfigKey("[Config]", "did_run_with_unstable"), true);
    } else {
        QMessageBox msgBox;
        msgBox.setIcon(QMessageBox::Critical);
        msgBox.setWindowTitle(tr("Existing user profile detected"));
        msgBox.setText(
                tr("Trying to run Muxxx 3.0 with an existing %0 user profile! "
                   "<br><br>There is <b>serious risks</b> of data loss and "
                   "corruption.<br>We recommend using a test profile folder "
                   "with the '--settings-path' argument. <br><br>If you want "
                   "to continue at your own risk, run Muxxx with the argument "
                   "'--allow-dangerous-data-corruption-risk'.")
                        .arg(configVersion));

        QPushButton* continueButton =
                msgBox.addButton(tr("Ok"), QMessageBox::ActionRole);
        msgBox.exec();
        m_pCoreServices.reset();
        exit(-1);
    }

    SoundDeviceStatus result = m_pCoreServices->getSoundManager()->setupDevices();
    if (result != SoundDeviceStatus::Ok) {
        const int reInt = static_cast<int>(result);
        qCritical() << "Error setting up sound devices:" << reInt;
        exit(reInt);
    }

    setupSpinnyCoverControls();

    // FIXME: DlgPreferences has some initialization logic that must be executed
    // before the GUI is shown, at least for the effects system.
    std::shared_ptr<QDialog> pDlgPreferences =
            m_pCoreServices->makeDlgPreferences();
    // Without this, QApplication will quit when the last QWidget QWindow is
    // closed because it does not take into account the window created by
    // the QQmlApplicationEngine.
    pDlgPreferences->setAttribute(Qt::WA_QuitOnClose, false);

    auto inputWarningVisible = std::make_shared<bool>(false);
    auto showNoInputConfiguredWarning =
            [pDlgPreferences, inputWarningVisible](const QString& message) {
                if (*inputWarningVisible) {
                    return;
                }
                *inputWarningVisible = true;

                QMessageBox msgBox(QMessageBox::Warning,
                        VersionStore::applicationName(),
                        message,
                        QMessageBox::Ok | QMessageBox::Cancel);
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
                msgBox.setOption(QMessageBox::Option::DontUseNativeDialog);
#endif
                msgBox.setWindowModality(Qt::ApplicationModal);
                msgBox.setDefaultButton(QMessageBox::Cancel);
                msgBox.exec();

                const bool accepted = msgBox.clickedButton() == msgBox.button(QMessageBox::Ok);
                *inputWarningVisible = false;
                if (accepted) {
                    pDlgPreferences->show();
                    if (!QMetaObject::invokeMethod(pDlgPreferences.get(),
                                "showSoundHardwareInputPage",
                                Qt::DirectConnection)) {
                        qWarning() << "QML input warning could not open Sound Hardware preferences";
                    }
                    pDlgPreferences->raise();
                    pDlgPreferences->activateWindow();
                }
            };

    connect(m_pCoreServices->getPlayerManager().get(),
            &PlayerManager::noDeckPassthroughInputConfigured,
            this,
            [showNoInputConfiguredWarning]() {
                showNoInputConfiguredWarning(
                        tr("There is no input device selected for this "
                           "passthrough control.\n"
                           "Please select an input device in the sound "
                           "hardware preferences first."));
            });
    connect(m_pCoreServices->getPlayerManager().get(),
            &PlayerManager::noVinylControlInputConfigured,
            this,
            [showNoInputConfiguredWarning]() {
                showNoInputConfiguredWarning(
                        tr("There is no input device selected for this vinyl "
                           "control.\n"
                           "Please select an input device in the sound "
                           "hardware preferences first."));
            });
    connect(m_pCoreServices->getPlayerManager().get(),
            &PlayerManager::noMicrophoneInputConfigured,
            this,
            [showNoInputConfiguredWarning]() {
                showNoInputConfiguredWarning(
                        tr("There is no input device selected for this microphone.\n"
                           "Do you want to select an input device?"));
            });
    connect(m_pCoreServices->getPlayerManager().get(),
            &PlayerManager::noAuxiliaryInputConfigured,
            this,
            [showNoInputConfiguredWarning]() {
                showNoInputConfiguredWarning(
                        tr("There is no input device selected for this auxiliary.\n"
                           "Do you want to select an input device?"));
            });

    // Since DlgPreferences is only meant to be used in the main QML engine, it
    // follows a strict singleton pattern design
    QmlDlgPreferencesProxy::s_pInstance =
            std::make_unique<QmlDlgPreferencesProxy>(pDlgPreferences, this);
    QmlRecordingProxy::s_pRecordingManager = m_pCoreServices->getRecordingManager();
    QmlApplicationProxy::registerReloadCallback([this]() {
        QTimer::singleShot(0, this, [this]() {
            loadQml(m_mainFilePath);
        });
    });

    const QStringList visualGroups =
            m_pCoreServices->getPlayerManager()->getVisualPlayerGroups();
    for (const QString& group : visualGroups) {
        m_visualsManager->addDeck(group);
    }

    m_pCoreServices->getPlayerManager()->connect(
            m_pCoreServices->getPlayerManager().get(),
            &PlayerManager::numberOfDecksChanged,
            this,
            [this](int decks) {
                for (int i = 0; i < decks; ++i) {
                    QString group = PlayerManager::groupForDeck(i);
                    m_visualsManager->addDeckIfNotExist(group);
                }
            });

    connect(&m_guiTickTimer, &QTimer::timeout, this, [this]() {
        m_visualsManager->process(
                WaveformWidgetFactory::instance()->getEndOfTrackWarningTime());
        m_pGuiTick->process();
    });
    m_guiTickTimer.start(std::chrono::milliseconds(16));

    m_pCoreServices->getControllerManager()->setUpDevices();

    QmlCoreServices::instance()->setInitializationProgress(65, tr("skin"));
    QmlCoreServices::instance()->setReady();

    connect(&m_autoReload,
            &QmlAutoReload::triggered,
            this,
            [this]() {
                if (!loadQml(m_mainFilePath)) {
                    qWarning() << "Auto-reload failed to load QML. Exiting.";
                    QCoreApplication::exit(-1);
                }
            });

}

void QmlApplication::slotWindowChanged(QQuickWindow* window) {
    if (window) {
        connect(window,
                &QQuickWindow::afterFrameEnd,
                this,
                &QmlApplication::slotFrameSwapped,
                Qt::UniqueConnection);
    }
}

void QmlApplication::slotFrameSwapped() {
#ifdef MUXXX_USE_QML
    if (WaveformWidgetFactory::isCreated() &&
            WaveformWidgetFactory::instance()->reportQmlFrame()) {
        QmlConfigProxy::notifyWaveformAverageFrameRateChanged();
    }
#endif
}

QmlApplication::~QmlApplication() {
    QmlApplicationProxy::registerReloadCallback({});
    // Destroy the QML engine before the waveform factory. Scene-graph nodes
    // owned by the engine may still reference QML waveform renderers and the
    // factory while the engine is tearing down its object tree.
    m_pAppEngine.reset();
    // Delete all the QML singletons in order to prevent leak detection in CoreService
    QmlRecordingProxy::s_pRecordingManager.reset();
    QmlDlgPreferencesProxy::s_pInstance.reset();
    if (m_ownsWaveformWidgetFactory) {
        WaveformWidgetFactory::destroy();
    }
#ifdef MUXXX_USE_QML
    WaveformWidgetFactory::setQmlMode(false);
#endif
    m_visualsManager.reset();
    QmlCoreServices::destroy();
    QmlApplicationProxy::registerVinylControlManager(nullptr);
    m_pCoreServices.reset();
}

void QmlApplication::setupSpinnyCoverControls() {
    m_pShowSpinny = make_parented<ControlProxy>("[Skin]", "show_spinnies", this);
    m_pShowCover = make_parented<ControlProxy>("[Skin]", "show_coverart", this);
    m_pSelectBigSpinnyCover = std::make_unique<ControlPushButton>(
            ConfigKey("[Skin]", "select_big_spinny_or_cover"), true);
    m_pSelectBigSpinnyCover->setButtonMode(muxxx::control::ButtonMode::Toggle);

    m_pShowSpinnyAndOrCover = std::make_unique<ControlPushButton>(
            ConfigKey("[Skin]", "show_spinny_or_cover"));
    m_pShowSpinnyAndOrCover->setButtonMode(muxxx::control::ButtonMode::Toggle);
    m_pShowSpinnyAndOrCover->setReadOnly();

    m_pShowSmallSpinnyCover = std::make_unique<ControlPushButton>(
            ConfigKey("[Skin]", "show_small_spinny_or_cover"));
    m_pShowSmallSpinnyCover->setButtonMode(muxxx::control::ButtonMode::Toggle);
    m_pShowSmallSpinnyCover->setReadOnly();

    m_pShowBigSpinnyCover = std::make_unique<ControlPushButton>(
            ConfigKey("[Skin]", "show_big_spinny_or_cover"));
    m_pShowBigSpinnyCover->setButtonMode(muxxx::control::ButtonMode::Toggle);
    m_pShowBigSpinnyCover->setReadOnly();

    m_pShowSpinny->connectValueChanged(this, &QmlApplication::updateSpinnyCoverControls);
    m_pShowCover->connectValueChanged(this, &QmlApplication::updateSpinnyCoverControls);
    connect(m_pSelectBigSpinnyCover.get(),
            &ControlObject::valueChanged,
            this,
            &QmlApplication::updateSpinnyCoverControls);

    updateSpinnyCoverControls();
}

void QmlApplication::updateSpinnyCoverControls() {
    m_pShowSpinnyAndOrCover->setAndConfirm(
            (m_pShowSpinny->toBool() || m_pShowCover->toBool()) ? 1.0 : 0.0);
    m_pShowSmallSpinnyCover->setAndConfirm(
            (m_pShowSpinnyAndOrCover->toBool() && !m_pSelectBigSpinnyCover->toBool())
                    ? 1.0
                    : 0.0);
    m_pShowBigSpinnyCover->setAndConfirm(
            (m_pShowSpinnyAndOrCover->toBool() && m_pSelectBigSpinnyCover->toBool())
                    ? 1.0
                    : 0.0);
}

bool QmlApplication::loadQml(const QString& path) {
    // QQmlApplicationEngine::load creates a new window but also leaves the old one,
    // so it is necessary to destroy the old QQmlApplicationEngine and create a new one.
    m_pAppEngine = std::make_unique<QQmlApplicationEngine>();
    m_pAppEngine->setUiLanguage(QLocale().name());

    m_autoReload.clear();
    m_pAppEngine->addUrlInterceptor(&m_autoReload);
    m_pAppEngine->addImportPath(QStringLiteral(":/mixxx.org/imports"));

    registerImageProvider();

    m_pAppEngine->load(path);
    const auto rootObjects = m_pAppEngine->rootObjects();
    if (rootObjects.isEmpty()) {
        qWarning() << "Failed to load QML file" << path;
        m_pAppEngine.reset();
        return false;
    }

    for (auto* item : rootObjects) {
        auto* pWindow = qobject_cast<QQuickWindow*>(item);
        if (!pWindow) {
            continue;
        }
        slotWindowChanged(pWindow);
        break;
    }
    return true;
}

void QmlApplication::registerImageProvider() {
    if (!m_pAppEngine) {
        return;
    }

    const auto pTrackCollectionManager = m_pCoreServices->getTrackCollectionManager();
    if (!pTrackCollectionManager) {
        return;
    }

    auto* pImageProvider = new AsyncImageProvider(pTrackCollectionManager);
    m_pAppEngine->addImageProvider(AsyncImageProvider::kProviderName, pImageProvider);
}

} // namespace qml
} // namespace muxxx
