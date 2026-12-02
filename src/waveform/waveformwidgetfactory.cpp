#include "waveform/waveformwidgetfactory.h"

#include "waveform/renderers/waveformrendererabstract.h"
#include "waveform/waveform.h"

#ifdef MIXXX_USE_QOPENGL
#include <QOpenGLShaderProgram>
#include <QOpenGLWindow>
#else
#include <QGLFormat>
#include <QGLShaderProgram>
#endif
#ifdef Q_OS_ANDROID
#include <GLES3/gl3.h>
#endif

#include <QGuiApplication>
#include <QOpenGLFunctions>
#include <QRegularExpression>
#include <QStringList>
#include <QWidget>
#include <QWindow>

#include "control/controlobject.h"
#include "moc_waveformwidgetfactory.cpp"
#include "util/cmdlineargs.h"
#include "util/math.h"
#include "util/performancetimer.h"
#include "util/timer.h"
#include "waveform/guitick.h"
#include "waveform/renderers/waveformmark.h"
#include "waveform/sharedglcontext.h"
#include "waveform/visualsmanager.h"
#include "waveform/vsyncthread.h"
#ifdef MIXXX_USE_QOPENGL
#include "waveform/renderers/allshader/waveformrenderersignalbase.h"
#include "waveform/widgets/allshader/waveformwidget.h"
#include "waveform/widgets/glvsynctestwidget.h"
#endif
#include "waveform/widgets/emptywaveformwidget.h"
#include "waveform/widgets/hsvwaveformwidget.h"
#include "waveform/widgets/rgbwaveformwidget.h"
#include "waveform/widgets/simplesignalwaveformwidget.h"
#include "waveform/widgets/softwarewaveformwidget.h"
#include "waveform/widgets/waveformwidgetabstract.h"
#include "widget/wvumeterbase.h"
#include "widget/wvumeterlegacy.h"
#include "widget/wwaveformviewer.h"

namespace {

// We use an AllBand gain default of 2, because default ReplayGain is "enabled" at -18 LUFS
// which gives at least 6 dB headroom with modern pop tracks.
constexpr double kVisualGainDefault[] = {2, 1, 1, 1};
constexpr bool kOverviewNormalizedDefault = false;

// Returns true if the given waveform should be rendered.
bool shouldRenderWaveform(WaveformWidgetAbstract* pWaveformWidget) {
    if (pWaveformWidget == nullptr ||
            pWaveformWidget->getWidth() == 0 ||
            pWaveformWidget->getHeight() == 0) {
        return false;
    }

    auto* glw = pWaveformWidget->getGLWidget();
    if (glw == nullptr) {
        // Not a WGLWidget. We can simply use QWidget::isVisible.
        auto* qwidget = qobject_cast<QWidget*>(pWaveformWidget->getWidget());
        return qwidget != nullptr && qwidget->isVisible();
    }

    return glw->shouldRender();
}

const QRegularExpression openGLVersionRegex(QStringLiteral("^(\\d+)\\.(\\d+).*$"));

const QString kWaveformGroup(QStringLiteral("[Waveform]"));
const ConfigKey kWaveformTypeKey =
        ConfigKey(kWaveformGroup, QStringLiteral("WaveformType"));
const ConfigKey kHardwareAccelerationKey =
        ConfigKey(kWaveformGroup, QStringLiteral("use_hardware_acceleration"));
const ConfigKey kWaveformOptionsKey(kWaveformGroup,
        QStringLiteral("waveform_options"));
const ConfigKey kZoomSyncKey = ConfigKey(
        kWaveformGroup, QStringLiteral("ZoomSynchronization"));
const ConfigKey kEndOfTrackWarningKey = ConfigKey(
        kWaveformGroup, QStringLiteral("EndOfTrackWarningTime"));
const ConfigKey kDefaultZoomKey =
        ConfigKey(kWaveformGroup, QStringLiteral("DefaultZoom"));
const ConfigKey kFrameRateKey =
        ConfigKey(kWaveformGroup, QStringLiteral("FrameRate"));
const ConfigKey kVSyncKey = ConfigKey(kWaveformGroup, QStringLiteral("VSync"));
const ConfigKey kBeatGridAlpha = ConfigKey(kWaveformGroup, QStringLiteral("beatGridAlpha"));

ConfigKey visualGainKey(int index) {
    return ConfigKey(kWaveformGroup, QStringLiteral("VisualGain_") + QString::number(index));
}

} // anonymous namespace

///////////////////////////////////////////

WaveformWidgetAbstractHandle::WaveformWidgetAbstractHandle()
        : m_type(WaveformWidgetType::Invalid) {
}

///////////////////////////////////////////

WaveformWidgetHolder::WaveformWidgetHolder()
        : m_pWaveformWidget(nullptr),
          m_pWaveformViewer(nullptr),
          m_skinContextCache(UserSettingsPointer(), QString()) {
}

WaveformWidgetHolder::WaveformWidgetHolder(WaveformWidgetAbstract* pWaveformWidget,
        WWaveformViewer* pWaveformViewer,
        const QDomNode& node,
        const SkinContext& parentContext)
        : m_pWaveformWidget(pWaveformWidget),
          m_pWaveformViewer(pWaveformViewer),
          m_skinNodeCache(node.cloneNode()),
          m_skinContextCache(&parentContext) {
}

///////////////////////////////////////////

WaveformWidgetFactory::WaveformWidgetFactory()
        // Set an empty waveform initially. We will set the correct one when skin load finishes.
        // Concretely, we want to set a non-GL waveform when loading the skin so that the window
        // loads correctly.
        : m_type(WaveformWidgetType::Empty),
          m_configType(WaveformWidgetType::Empty),
          m_config(nullptr),
          m_skipRender(false),
          m_frameRate(60),
          m_endOfTrackWarningTime(30),
          m_defaultZoom(WaveformWidgetRenderer::s_waveformDefaultZoom),
          m_zoomSync(true),
          m_overviewNormalized(kOverviewNormalizedDefault),
          m_untilMarkShowBeats(kUntilMarkShowBeatsDefault),
          m_untilMarkShowTime(kUntilMarkShowTimeDefault),
          m_untilMarkAlign(toUntilMarkAlign(kUntilMarkAlignDefaultIndex)),
          m_untilMarkTextPointSize(kUntilMarkTextPointSizeDefault),
          m_untilMarkTextHeightLimit(toUntilMarkTextHeightLimit(
                  kUntilMarkTextHeightLimitDefaultIndex)),
#ifdef __STEM__
          m_stemSplitTracks(false),
#endif
          m_openGlAvailable(false),
          m_openGlesAvailable(false),
          m_openGLShaderAvailable(false),
          m_beatGridAlpha(90),
          m_pVsyncThread(nullptr),
          m_pGuiTick(nullptr),
          m_pVisualsManager(nullptr),
          m_frameCnt(0),
          m_actualFrameRate(0),
          m_playMarkerPosition(WaveformWidgetRenderer::s_defaultPlayMarkerPosition) {
#ifdef __STEM__
    m_pStemSplitTracksControl = std::make_unique<ControlObject>(
            ConfigKey(kWaveformGroup, QStringLiteral("stem_split_tracks")));
    connect(m_pStemSplitTracksControl.get(),
            &ControlObject::valueChanged,
            this,
            [this](double value) {
                const bool splitStemTracks = value > 0.0;
                if (splitStemTracks != m_stemSplitTracks) {
                    setStemSplitTracks(splitStemTracks);
                }
            });
#endif
    m_visualGain[AllBand] = kVisualGainDefault[AllBand];
    m_visualGain[Low] = kVisualGainDefault[Low];
    m_visualGain[Mid] = kVisualGainDefault[Mid];
    m_visualGain[High] = kVisualGainDefault[High];

#ifdef MIXXX_USE_QOPENGL
    WGLWidget* widget = SharedGLContext::getWidget();
    if (widget) {
        widget->makeCurrentIfNeeded();
        auto* pContext = QOpenGLContext::currentContext();
        if (pContext) {
            auto* glFunctions = pContext->functions();
            glFunctions->initializeOpenGLFunctions();
            QString versionString(QLatin1String(
                    reinterpret_cast<const char*>(glFunctions->glGetString(GL_VERSION))));
            QString vendorString(QLatin1String(
                    reinterpret_cast<const char*>(glFunctions->glGetString(GL_VENDOR))));
            QString rendererString = QString(QLatin1String(
                    reinterpret_cast<const char*>(glFunctions->glGetString(GL_RENDERER))));
            qDebug().noquote() << QStringLiteral(
                    "OpenGL driver version string \"%1\", vendor \"%2\", "
                    "renderer \"%3\"")
                                          .arg(versionString, vendorString, rendererString);

            GLint majorVersion, minorVersion = GL_INVALID_ENUM;
            glFunctions->glGetIntegerv(GL_MAJOR_VERSION, &majorVersion);
            glFunctions->glGetIntegerv(GL_MINOR_VERSION, &minorVersion);
            if (majorVersion == GL_INVALID_ENUM || minorVersion == GL_INVALID_ENUM) {
                // GL_MAJOR/MINOR_VERSION are not supported below OpenGL 3.0, so
                // parse GL_VERSION string as a fallback.
                // https://www.khronos.org/opengl/wiki/OpenGL_Context#OpenGL_version_number
                auto match = openGLVersionRegex.match(versionString);
                DEBUG_ASSERT(match.hasMatch());
                majorVersion = match.captured(1).toInt();
                minorVersion = match.captured(2).toInt();
            }

            qDebug().noquote()
                    << QStringLiteral("Supported OpenGL version: %1.%2")
                               .arg(QString::number(majorVersion), QString::number(minorVersion));

            m_openGLShaderAvailable = QOpenGLShaderProgram::hasOpenGLShaderPrograms(pContext);

            // With EGLFS there is always exactly one native window and one EGL window surface
            // OpenGL windows cannot be embedded into our QWidgets main window we already have.
            // That's why m_openGlesAvailable is not set to true. TODO: use GL Widgets for all
            // https://doc.qt.io/qt-6/embedded-linux.html
            // See https://doc.qt.io/qt-6/qguiapplication.html#platformName-prop for possible values
            bool isEglfs = QGuiApplication::platformName() == QStringLiteral("eglfs");
            bool isOpenGles = pContext->isOpenGLES();

            if (isEglfs) {
                m_openGLVersion = QStringLiteral("EGLFS ");
            } else if (isOpenGles) {
                m_openGLVersion = QStringLiteral("ES ");
            }
            // else m_openGLVersion is still empty

            //: This refers to a missing openGL version
            m_openGLVersion += majorVersion == 0 ? tr("None") : versionString;

            if (!isEglfs) {
                // Qt >= 5 requires at least OpenGL 2.1 or OpenGL ES 2.0
                int combinedVersion = majorVersion * 100 + minorVersion;
                m_openGlesAvailable = isOpenGles && combinedVersion >= 200;
                m_openGlAvailable = !isOpenGles && combinedVersion >= 201;
            }

            if (!rendererString.isEmpty()) {
                m_openGLVersion += QStringLiteral(" (") + rendererString + QChar(')');
            }
        } else {
            qDebug() << "QOpenGLContext::currentContext() returns nullptr";
        }
        widget->doneCurrent();
        widget->hide();
    }
#else
    QGLWidget* pGlWidget = SharedGLContext::getWidget();
    if (pGlWidget && pGlWidget->isValid()) {
        // will be false if SafeMode is enabled

        pGlWidget->show();
        // Without a makeCurrent, hasOpenGLShaderPrograms returns false on Qt 5.
        // and QGLFormat::openGLVersionFlags() returns the maximum known version
        pGlWidget->makeCurrent();

        QGLFormat::OpenGLVersionFlags version = QGLFormat::openGLVersionFlags();

        auto rendererString = QString();
        if (QOpenGLContext::currentContext()) {
            auto glFunctions = QOpenGLFunctions();

            glFunctions.initializeOpenGLFunctions();
            QString versionString(QLatin1String(
                    reinterpret_cast<const char*>(glFunctions.glGetString(GL_VERSION))));
            QString vendorString(QLatin1String(
                    reinterpret_cast<const char*>(glFunctions.glGetString(GL_VENDOR))));
            rendererString = QString(QLatin1String(
                    reinterpret_cast<const char*>(glFunctions.glGetString(GL_RENDERER))));

            // Either GL or GL ES Version is set, not both.
            qDebug() << QString("openGLVersionFlags 0x%1").arg(version, 0, 16) << versionString << vendorString << rendererString;
        } else {
            qDebug() << "QOpenGLContext::currentContext() returns nullptr";
            qDebug() << "pGlWidget->->windowHandle() =" << pGlWidget->windowHandle();
        }

        int majorGlVersion = 0;
        int minorGlVersion = 0;
        int majorGlesVersion = 0;
        int minorGlesVersion = 0;
        if (version == QGLFormat::OpenGL_Version_None) {
            m_openGLVersion = "None";
        } else if (version & QGLFormat::OpenGL_Version_4_3) {
            majorGlVersion = 4;
            minorGlVersion = 3;
        } else if (version & QGLFormat::OpenGL_Version_4_2) {
            majorGlVersion = 4;
            minorGlVersion = 2;
        } else if (version & QGLFormat::OpenGL_Version_4_1) {
            majorGlVersion = 4;
            minorGlVersion = 1;
        } else if (version & QGLFormat::OpenGL_Version_4_0) {
            majorGlVersion = 4;
            minorGlVersion = 0;
        } else if (version & QGLFormat::OpenGL_Version_3_3) {
            majorGlVersion = 3;
            minorGlVersion = 3;
        } else if (version & QGLFormat::OpenGL_Version_3_2) {
            majorGlVersion = 3;
            minorGlVersion = 2;
        } else if (version & QGLFormat::OpenGL_Version_3_1) {
            majorGlVersion = 3;
            minorGlVersion = 1;
        } else if (version & QGLFormat::OpenGL_Version_3_0) {
            majorGlVersion = 3;
        } else if (version & QGLFormat::OpenGL_Version_2_1) {
            majorGlVersion = 2;
            minorGlVersion = 1;
        } else if (version & QGLFormat::OpenGL_Version_2_0) {
            majorGlVersion = 2;
            minorGlVersion = 0;
        } else if (version & QGLFormat::OpenGL_Version_1_5) {
            majorGlVersion = 1;
            minorGlVersion = 5;
        } else if (version & QGLFormat::OpenGL_Version_1_4) {
            majorGlVersion = 1;
            minorGlVersion = 4;
        } else if (version & QGLFormat::OpenGL_Version_1_3) {
            majorGlVersion = 1;
            minorGlVersion = 3;
        } else if (version & QGLFormat::OpenGL_Version_1_2) {
            majorGlVersion = 1;
            minorGlVersion = 2;
        } else if (version & QGLFormat::OpenGL_Version_1_1) {
            majorGlVersion = 1;
            minorGlVersion = 1;
        } else if (version & QGLFormat::OpenGL_ES_Version_2_0) {
            m_openGLVersion = "ES 2.0";
            majorGlesVersion = 2;
            minorGlesVersion = 0;
        } else if (version & QGLFormat::OpenGL_ES_CommonLite_Version_1_1) {
            if (version & QGLFormat::OpenGL_ES_Common_Version_1_1) {
                m_openGLVersion = "ES 1.1";
            } else {
                m_openGLVersion = "ES Common Lite 1.1";
            }
            majorGlesVersion = 1;
            minorGlesVersion = 1;
        } else if (version & QGLFormat::OpenGL_ES_Common_Version_1_1) {
            m_openGLVersion = "ES Common Lite 1.1";
            majorGlesVersion = 1;
            minorGlesVersion = 1;
        } else if (version & QGLFormat::OpenGL_ES_CommonLite_Version_1_0) {
            if (version & QGLFormat::OpenGL_ES_Common_Version_1_0) {
                m_openGLVersion = "ES 1.0";
            } else {
                m_openGLVersion = "ES Common Lite 1.0";
            }
            majorGlesVersion = 1;
            minorGlesVersion = 0;
        } else if (version & QGLFormat::OpenGL_ES_Common_Version_1_0) {
            m_openGLVersion = "ES Common Lite 1.0";
            majorGlesVersion = 1;
            minorGlesVersion = 0;
        } else {
            m_openGLVersion = QString("Unknown 0x%1")
                                      .arg(version, 0, 16);
        }

        if (majorGlVersion != 0) {
            m_openGLVersion = QString::number(majorGlVersion) + "." +
                    QString::number(minorGlVersion);

#if !defined(QT_NO_OPENGL) && !defined(QT_OPENGL_ES_2)
            if (majorGlVersion * 100 + minorGlVersion >= 201) {
                // Qt5 requires at least OpenGL 2.1 or OpenGL ES 2.0
                m_openGlAvailable = true;
            }
#endif
        } else {
            if (majorGlesVersion * 100 + minorGlesVersion >= 200) {
                // Qt5 requires at least OpenGL 2.1 or OpenGL ES 2.0
                m_openGlesAvailable = true;
            }
        }

        m_openGLShaderAvailable =
                QGLShaderProgram::hasOpenGLShaderPrograms(
                        pGlWidget->context());

        if (!rendererString.isEmpty()) {
            m_openGLVersion += " (" + rendererString + ")";
        }

        pGlWidget->hide();
    }
#endif
    evaluateWidgets();
    m_time.start();
}

WaveformWidgetFactory::~WaveformWidgetFactory() {
    if (m_pVsyncThread) {
        delete m_pVsyncThread;
    }
}

bool WaveformWidgetFactory::setConfig(UserSettingsPointer config) {
    m_config = config;
    if (!m_config) {
        return false;
    }

    bool ok = false;

    int frameRate = m_config->getValue(kFrameRateKey, m_frameRate);
    m_frameRate = math_clamp(frameRate, 1, 240);

    int endTime = m_config->getValueString(kEndOfTrackWarningKey).toInt(&ok);
    if (ok) {
        setEndOfTrackWarningTime(endTime);
    } else {
        m_config->setValue(kEndOfTrackWarningKey, m_endOfTrackWarningTime);
    }

    double defaultZoom = m_config->getValueString(kDefaultZoomKey).toDouble(&ok);
    if (ok) {
        setDefaultZoom(defaultZoom);
    } else {
        m_config->setValue(kDefaultZoomKey, m_defaultZoom);
    }

    bool zoomSync = m_config->getValue(kZoomSyncKey, m_zoomSync);
    setZoomSync(zoomSync);

    int beatGridAlpha = m_config->getValue(kBeatGridAlpha, m_beatGridAlpha);
    setDisplayBeatGridAlpha(beatGridAlpha);

    WaveformWidgetType::Type type = static_cast<WaveformWidgetType::Type>(
            m_config->getValueString(kWaveformTypeKey).toInt(&ok));
    // Store the widget type on m_configType for later initialization.
    // We will initialize the objects later because of a problem with GL on QT 5.14.2 on Windows
    if (!ok || !setWidgetType(type, &m_configType)) {
        setWidgetType(WaveformWidgetType::RGB, &m_configType);
    }

    for (int i = 0; i < BandCount; i++) {
        m_visualGain[i] = m_config->getValue(visualGainKey(i), kVisualGainDefault[i]);
    }
    m_overviewNormalized = m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("OverviewNormalized")),
            kOverviewNormalizedDefault);

    emit visualGainChanged(
            m_visualGain[BandIndex::AllBand],
            m_visualGain[BandIndex::Low],
            m_visualGain[BandIndex::Mid],
            m_visualGain[BandIndex::High]);
    emit overviewScalingChanged();

    m_playMarkerPosition =
            m_config->getValue(ConfigKey(kWaveformGroup, QStringLiteral("PlayMarkerPosition")),
                    WaveformWidgetRenderer::s_defaultPlayMarkerPosition);
    setPlayMarkerPosition(m_playMarkerPosition);

    int untilMarkShowBeats =
            m_config->getValueString(
                            ConfigKey(kWaveformGroup, QStringLiteral("UntilMarkShowBeats")))
                    .toInt(&ok);
    if (ok) {
        setUntilMarkShowBeats(static_cast<bool>(untilMarkShowBeats));
    } else {
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("UntilMarkShowBeats")),
                m_untilMarkShowBeats);
    }
    int untilMarkShowTime =
            m_config->getValueString(
                            ConfigKey(kWaveformGroup, QStringLiteral("UntilMarkShowTime")))
                    .toInt(&ok);
    if (ok) {
        setUntilMarkShowTime(static_cast<bool>(untilMarkShowTime));
    } else {
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("UntilMarkShowTime")),
                m_untilMarkShowTime);
    }

    setShowMemoryCueMarkers(m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("ShowMemoryCueMarkers")), true));
    // 0 = both, 1 = scrolling waveforms only, 2 = overview only
    switch (m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerShowIn")), 0)) {
    case 1:
        setMemoryCueMarkerView(WaveformMark::MemoryCueMarkerView::ScrollingWaveformsOnly);
        break;
    case 2:
        setMemoryCueMarkerView(WaveformMark::MemoryCueMarkerView::OverviewOnly);
        break;
    default:
        setMemoryCueMarkerView(WaveformMark::MemoryCueMarkerView::Both);
        break;
    }
    // 0 = top, 1 = bottom, 2 = top and bottom
    switch (m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerAlign")), 1)) {
    case 0:
        setMemoryCueMarkerAlign(Qt::AlignTop);
        break;
    case 2:
        setMemoryCueMarkerAlign(Qt::AlignTop | Qt::AlignBottom);
        break;
    default:
        setMemoryCueMarkerAlign(Qt::AlignBottom);
        break;
    }
    setMemoryCueMarkerLineWidth(m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerLineWidth")),
            WaveformMark::kDefaultMemoryCueLineWidth));
    setMemoryCueMarkerOpacity(m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerOpacity")),
            WaveformMark::kMaxMemoryCueMarkerOpacity));
    setMemoryCueMarkerSize(m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerSize")),
            WaveformMark::kDefaultMemoryCueMarkerSize));
    setMemoryCueMarkerCustomOutline(m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerCustomOutline")),
            false));
    setMemoryCueMarkerOutlineColor(QColor(m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerOutlineColor")),
            QStringLiteral("#ffffff"))));
    setMemoryCueMarkerSingleColor(m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerSingleColor")),
            false));
    setMemoryCueMarkerColor(QColor(m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerColor")),
            QStringLiteral("#e62828"))));
    setMemoryCueMarkerShowNames(m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerShowNames")),
            false));
    // 0 = top, 1 = bottom
    setMemoryCueNameAlign(m_config->getValue(
                                  ConfigKey(kWaveformGroup,
                                          QStringLiteral("MemoryCueNameAlign")),
                                  0) == 1
                    ? Qt::AlignBottom
                    : Qt::AlignTop);
    // 0 = off, 1 = cue color, 2 = custom color (older configs stored 0/1 as a bool)
    switch (m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueNameBackground")), 1)) {
    case 0:
        setMemoryCueNameBackground(WaveformMark::MemoryCueNameBackground::Off);
        break;
    case 2:
        setMemoryCueNameBackground(WaveformMark::MemoryCueNameBackground::CustomColor);
        break;
    default:
        setMemoryCueNameBackground(WaveformMark::MemoryCueNameBackground::CueColor);
        break;
    }
    setMemoryCueNameBackgroundCustomColor(QColor(m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueNameBackgroundColor")),
            QStringLiteral("#99000000"))));
    setMemoryCueNameCustomTextColor(m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueNameCustomTextColor")),
            false));
    setMemoryCueNameTextColor(QColor(m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueNameTextColor")),
            QStringLiteral("#ffffff"))));

    setUntilMarkAlign(toUntilMarkAlign(
            m_config->getValue(ConfigKey(kWaveformGroup, QStringLiteral("UntilMarkAlign")),
                    toUntilMarkAlignIndex(m_untilMarkAlign))));
    setUntilMarkTextPointSize(m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("UntilMarkTextPointSize")),
            m_untilMarkTextPointSize));
    setUntilMarkTextHeightLimit(toUntilMarkTextHeightLimit(m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("UntilMarkTextHeightLimit")),
            toUntilMarkTextHeightLimitIndex(m_untilMarkTextHeightLimit))));
#ifdef __STEM__
    setStemReorderOnChange(m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("stem_reorder_on_change")),
            kStemReorderOnChangeDefault));
    setStemOpacity(static_cast<float>(
            m_config->getValue(ConfigKey(kWaveformGroup, QStringLiteral("stem_opacity")),
                    kStemOpacityDefault)));
    setStemOutlineOpacity(static_cast<float>(
            m_config->getValue(ConfigKey(kWaveformGroup, QStringLiteral("stem_outline_opacity")),
                    kStemOutlineOpacityDefault)));
    setStemSplitTracks(m_config->getValue(
            ConfigKey(kWaveformGroup, QStringLiteral("stem_split_tracks")),
            false));
#endif

    return true;
}

void WaveformWidgetFactory::destroyWidgets() {
    for (auto& holder : m_waveformWidgetHolders) {
        WaveformWidgetAbstract* pWidget = holder.m_pWaveformWidget;
        holder.m_pWaveformWidget = nullptr;
        delete pWidget;
    }
    m_waveformWidgetHolders.clear();
}

void WaveformWidgetFactory::addVuMeter(WVuMeterLegacy* pVuMeter) {
    // Do not hold the pointer to of timer listeners since they may be deleted.
    // We don't activate update() or repaint() directly so listener widgets
    // can decide whether to paint or not.
    connect(this,
            &WaveformWidgetFactory::waveformUpdateTick,
            pVuMeter,
            &WVuMeterLegacy::maybeUpdate,
            Qt::DirectConnection);
}

void WaveformWidgetFactory::addVuMeter(WVuMeterBase* pVuMeter) {
    // WVuMeterGLs to be rendered and swapped from the vsync thread
    connect(this,
            &WaveformWidgetFactory::renderVuMeters,
            pVuMeter,
            &WVuMeterBase::render);
    connect(this,
            &WaveformWidgetFactory::swapVuMeters,
            pVuMeter,
            &WVuMeterBase::swap);
}

void WaveformWidgetFactory::slotSkinLoaded() {
    setWidgetTypeFromConfig();
#if defined __WINDOWS__
    // This regenerates the waveforms twice because of a bug found on Windows
    // where the first one fails.
    // The problem is that the window of the widget thinks that it is not exposed.
    // (https://doc.qt.io/qt-5/qwindow.html#exposeEvent )
    setWidgetTypeFromConfig();
#endif
}

bool WaveformWidgetFactory::setWaveformWidget(WWaveformViewer* pViewer,
        const QDomElement& node,
        const SkinContext& parentContext) {
    int index = findIndexOf(pViewer);
    if (index != -1) {
        qDebug() << "WaveformWidgetFactory::setWaveformWidget - "
                    "viewer already have a waveform widget but it's not found by the factory !";
        delete pViewer->getWaveformWidget();
    }

    // Cast to widget done just after creation because it can't be perform in
    // constructor (pure virtual)
    WaveformWidgetAbstract* waveformWidget = createWaveformWidget(m_type, pViewer);
    pViewer->setWaveformWidget(waveformWidget);
    pViewer->setup(node, parentContext);

    // create new holder
    WaveformWidgetHolder holder(waveformWidget, pViewer, node, &parentContext);
    if (index == -1) {
        // add holder
        m_waveformWidgetHolders.push_back(std::move(holder));
        index = static_cast<int>(m_waveformWidgetHolders.size()) - 1;
    } else {
        // update holder
        DEBUG_ASSERT(index >= 0);
        m_waveformWidgetHolders[index] = std::move(holder);
    }

    pViewer->setZoom(m_defaultZoom);
    pViewer->setDisplayBeatGridAlpha(m_beatGridAlpha);
    pViewer->setPlayMarkerPosition(m_playMarkerPosition);
    waveformWidget->resize(pViewer->width(), pViewer->height());
    waveformWidget->getWidget()->show();
    pViewer->update();

    qDebug() << "WaveformWidgetFactory::setWaveformWidget - waveform widget added in factory, index" << index;

    return true;
}

void WaveformWidgetFactory::setFrameRate(int frameRate) {
    m_frameRate = math_clamp(frameRate, 1, 240);
    if (m_config) {
        m_config->setValue(kFrameRateKey, m_frameRate);
    }
    if (m_pVsyncThread) {
        m_pVsyncThread->setSyncIntervalTimeMicros(static_cast<int>(1e6 / m_frameRate));
    }
}

void WaveformWidgetFactory::setEndOfTrackWarningTime(int endTime) {
    m_endOfTrackWarningTime = endTime;
    if (m_config) {
        m_config->setValue(kEndOfTrackWarningKey, m_endOfTrackWarningTime);
    }
}

bool WaveformWidgetFactory::setWidgetType(WaveformWidgetType::Type type) {
    return setWidgetType(type, &m_type);
}

bool WaveformWidgetFactory::setWidgetType(
        WaveformWidgetType::Type type,
        WaveformWidgetType::Type* pCurrentType) {
    if (type == *pCurrentType) {
        return true;
    }

    // check if type is acceptable
    int index = findHandleIndexFromType(type);
    bool isAcceptable = index > -1;
    *pCurrentType = isAcceptable ? type : WaveformWidgetType::Empty;
    if (m_config) {
        m_configType = *pCurrentType;
        // TODO do not set "Empty"?
        m_config->setValue(kWaveformTypeKey, *pCurrentType);
    }
    return isAcceptable;
}

bool WaveformWidgetFactory::widgetTypeSupportsUntilMark() const {
    switch (m_configType) {
    case WaveformWidgetType::RGB:
    case WaveformWidgetType::Filtered:
    case WaveformWidgetType::Simple:
    case WaveformWidgetType::HSV:
    case WaveformWidgetType::Stacked:
        return true;
    default:
        break;
    }
    return false;
}

bool WaveformWidgetFactory::widgetTypeSupportsStems() const {
    switch (m_configType) {
    case WaveformWidgetType::RGB:
    case WaveformWidgetType::Filtered:
    case WaveformWidgetType::Simple:
    case WaveformWidgetType::HSV:
    case WaveformWidgetType::Stacked:
        return true;
    default:
        break;
    }
    return false;
}

/// Called by MixxxMainWindow after skin loaded via slotSkinLoaded
bool WaveformWidgetFactory::setWidgetTypeFromConfig() {
    int empty = findHandleIndexFromType(WaveformWidgetType::Empty);
    int desired = findHandleIndexFromType(m_configType);
    if (desired == -1) {
        qDebug() << "WaveformWidgetFactory::setWidgetTypeFromConfig"
                 << " - configured type" << static_cast<int>(m_configType)
                 << "not found -- using 'EmptyWaveform'";
        desired = empty;
    }

    // Because of a previous bug, "use_hardware_acceleration" may be 0
    // which prevents loading the desired type.
    // Fix: enable acceleration if available and if type requires it.
    auto backend = getBackendFromConfig();
    // True if type and available backends support acceleration
    bool typeSupportsAcceleration = widgetTypeSupportsAcceleration(m_configType);
    bool typeSupportsSoftware = widgetTypeSupportsSoftware(m_configType);
    if (backend == WaveformWidgetBackend::None &&
            typeSupportsAcceleration && !typeSupportsSoftware) {
        qDebug() << "WaveformWidgetFactory::setWidgetTypeFromConfig"
                 << " - select accelerated backend because configured type"
                 << WaveformWidgetAbstractHandle::getDisplayName(m_configType)
                 << "requires it.";
        setDefaultBackend();
    }

    return setWidgetTypeFromHandle(desired, true);
}

bool WaveformWidgetFactory::setWidgetTypeFromHandle(int handleIndex, bool force) {
    if (handleIndex < 0 || handleIndex >= m_waveformWidgetHandles.size()) {
        qDebug() << "WaveformWidgetFactory::setWidgetTypeFromHandle"
                    " - invalid handle --> using 'EmptyWaveform'";
        // fallback empty type
        setWidgetType(WaveformWidgetType::Empty);
        return false;
    }

    WaveformWidgetAbstractHandle& handle = m_waveformWidgetHandles[handleIndex];
    if (handle.m_type == m_type && !force) {
        qDebug() << "WaveformWidgetFactory::setWidgetTypeFromHandle - type"
                 << handle.getDisplayName() << "already in use";
        return true;
    }

    // change the type
    setWidgetType(handle.m_type);

    m_skipRender = true;

    // re-create/setup all waveform widgets
    for (auto& holder : m_waveformWidgetHolders) {
        WaveformWidgetAbstract* pPreviousWidget = holder.m_pWaveformWidget;
        TrackPointer pTrack = pPreviousWidget->getTrackInfo();
        // previousWidget->hold();
        double previousZoom = pPreviousWidget->getZoom();
        double previousPlayMarkerPosition = pPreviousWidget->getPlayMarkerPosition();
        int previousbeatgridAlpha = pPreviousWidget->getBeatGridAlpha();
        delete pPreviousWidget;
        WWaveformViewer* pViewer = holder.m_pWaveformViewer;
        WaveformWidgetAbstract* pWidget = createWaveformWidget(m_type, holder.m_pWaveformViewer);
        holder.m_pWaveformWidget = pWidget;
        pViewer->setWaveformWidget(pWidget);
        pViewer->setup(holder.m_skinNodeCache, holder.m_skinContextCache);
        pViewer->setZoom(previousZoom);
        pViewer->setPlayMarkerPosition(previousPlayMarkerPosition);
        pViewer->setDisplayBeatGridAlpha(previousbeatgridAlpha);
        // resize() doesn't seem to get called on the widget. I think Qt skips
        // it since the size didn't change.
        // viewer->resize(viewer->size());
        pWidget->resize(pViewer->width(), pViewer->height());
        pWidget->setTrack(pTrack);
        pWidget->getWidget()->show();
        pViewer->update();
    }

    m_skipRender = false;
    return true;
}

WaveformWidgetBackend WaveformWidgetFactory::setAcceleration(bool enabled) {
    WaveformWidgetBackend backend = WaveformWidgetBackend::None;
    if (enabled && (isOpenGlAvailable() || isOpenGlesAvailable())) {
#ifdef MIXXX_USE_QOPENGL
        backend = WaveformWidgetBackend::AllShader;
#else
        backend = WaveformWidgetBackend::GL;
#endif
    }
    m_config->setValue(kHardwareAccelerationKey, backend);
    return backend;
}

void WaveformWidgetFactory::setDefaultZoom(double zoom) {
    m_defaultZoom = math_clamp(zoom,
            WaveformWidgetRenderer::s_waveformMinZoom,
            WaveformWidgetRenderer::s_waveformMaxZoom);
    if (m_config) {
        m_config->setValue(kDefaultZoomKey, m_defaultZoom);
    }

    for (const auto& holder : std::as_const(m_waveformWidgetHolders)) {
        holder.m_pWaveformViewer->setZoom(m_defaultZoom);
    }
}

void WaveformWidgetFactory::setZoomSync(bool sync) {
    m_zoomSync = sync;
    if (m_config) {
        m_config->setValue(kZoomSyncKey, m_zoomSync);
    }

    if (m_waveformWidgetHolders.size() == 0) {
        return;
    }

    double refZoom = m_waveformWidgetHolders[0].m_pWaveformWidget->getZoom();
    for (const auto& holder : std::as_const(m_waveformWidgetHolders)) {
        holder.m_pWaveformViewer->setZoom(refZoom);
    }
}

void WaveformWidgetFactory::setDisplayBeatGridAlpha(int alpha) {
    m_beatGridAlpha = alpha;
    if (m_config) {
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("beatGridAlpha")),
                m_beatGridAlpha);
    }
    if (m_waveformWidgetHolders.size() == 0) {
        return;
    }

    for (const auto& holder : std::as_const(m_waveformWidgetHolders)) {
        holder.m_pWaveformWidget->setDisplayBeatGridAlpha(m_beatGridAlpha);
    }
}

void WaveformWidgetFactory::setVisualGain(BandIndex index, double gain) {
    m_visualGain[index] = gain;
    if (m_config) {
        m_config->setValue(visualGainKey(index), m_visualGain[index]);
    }
    emit visualGainChanged(
            m_visualGain[BandIndex::AllBand],
            m_visualGain[BandIndex::Low],
            m_visualGain[BandIndex::Mid],
            m_visualGain[BandIndex::High]);
    if (index == BandIndex::AllBand && !m_overviewNormalized) {
        emit overviewScalingChanged();
    }
}

double WaveformWidgetFactory::getVisualGain(BandIndex index) const {
    return m_visualGain[index];
}

// static
double WaveformWidgetFactory::getVisualGainDefault(BandIndex index) {
    return kVisualGainDefault[index];
}

void WaveformWidgetFactory::setOverviewNormalized(bool normalize) {
    m_overviewNormalized = normalize;
    if (m_config) {
        m_config->set(ConfigKey(kWaveformGroup, QStringLiteral("OverviewNormalized")),
                ConfigValue(m_overviewNormalized));
    }
    emit overviewScalingChanged();
}

// static
bool WaveformWidgetFactory::isOverviewNormalizedDefault() {
    return kOverviewNormalizedDefault;
}

void WaveformWidgetFactory::setPlayMarkerPosition(double position) {
    m_playMarkerPosition = position;
    if (m_config) {
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("PlayMarkerPosition")),
                m_playMarkerPosition);
    }

    for (const auto& holder : std::as_const(m_waveformWidgetHolders)) {
        holder.m_pWaveformWidget->setPlayMarkerPosition(m_playMarkerPosition);
    }
}

void WaveformWidgetFactory::notifyZoomChange(WWaveformViewer* pViewer) {
    WaveformWidgetAbstract* pWaveformWidget = pViewer->getWaveformWidget();
    if (pWaveformWidget == nullptr || !isZoomSync()) {
        return;
    }
    double refZoom = pWaveformWidget->getZoom();

    for (const auto& holder : std::as_const(m_waveformWidgetHolders)) {
        if (holder.m_pWaveformViewer != pViewer) {
            holder.m_pWaveformViewer->setZoom(refZoom);
        }
    }
}

void WaveformWidgetFactory::renderSelf() {
    ScopedTimer t(QStringLiteral("WaveformWidgetFactory::render() %1waveforms"),
            static_cast<int>(m_waveformWidgetHolders.size()));

    if (!m_skipRender) {
        if (m_type) { // no regular updates for an empty waveform
            // next rendered frame is displayed after next buffer swap and than after VSync
            QVarLengthArray<bool, 10> shouldRenderWaveforms(
                    static_cast<int>(m_waveformWidgetHolders.size()));
            for (decltype(m_waveformWidgetHolders)::size_type i = 0;
                    i < m_waveformWidgetHolders.size();
                    i++) {
                WaveformWidgetAbstract* pWaveformWidget =
                        m_waveformWidgetHolders[i].m_pWaveformWidget;
                // Don't bother doing the pre-render work if we aren't going to
                // render this widget.
                bool shouldRender = shouldRenderWaveform(pWaveformWidget);
                shouldRenderWaveforms[static_cast<int>(i)] = shouldRender;
                if (!shouldRender) {
                    continue;
                }
                // Calculate play position for the new Frame in following run
                // We do this first for all Waveforms, to render all Waveforms at the same position
                pWaveformWidget->fetchVSyncPositions(m_pVsyncThread);
            }
            // qDebug() << "prerender" << m_pVsyncThread->elapsed();

            // It may happen that there is an artificially delayed due to
            // anti tearing driver settings
            // all render commands are delayed until the swap from the previous run is executed
            for (decltype(m_waveformWidgetHolders)::size_type i = 0;
                    i < m_waveformWidgetHolders.size();
                    i++) {
                WaveformWidgetAbstract* pWaveformWidget =
                        m_waveformWidgetHolders[i].m_pWaveformWidget;
                if (!shouldRenderWaveforms[static_cast<int>(i)]) {
                    continue;
                }
                pWaveformWidget->onPreRender();
                pWaveformWidget->render();
                // qDebug() << "render" << i << m_pVsyncThread->elapsed();
            }
        }

        // WSpinnys are also double-buffered WGLWidgets, like all the waveform
        // renderers. Render all the WSpinny widgets now.
        emit renderSpinnies(m_pVsyncThread);
        // Same for WVuMeterGL. Note that we are either using WVuMeter or WVuMeterGL.
        // If we are using WVuMeter, this does nothing
        emit renderVuMeters(m_pVsyncThread);

        // Notify all other waveform-like widgets (e.g. WSpinny's) that they should
        // update.
        // int t1 = m_pVsyncThread->elapsed();
        emit waveformUpdateTick();
        // qDebug() << "emit" << m_pVsyncThread->elapsed() - t1;

        m_frameCnt += 1.0f;
        mixxx::Duration timeCnt = m_time.elapsed();
        if (timeCnt > mixxx::Duration::fromSeconds(1)) {
            m_time.start();
            m_frameCnt = m_frameCnt * 1000 / timeCnt.toIntegerMillis(); // latency correction
            emit waveformMeasured(m_frameCnt, m_pVsyncThread->droppedFrames());
            m_frameCnt = 0.0;
        }
    }

    m_pVisualsManager->process(m_endOfTrackWarningTime);
    m_pGuiTick->process();

    // qDebug() << "refresh end" << m_pVsyncThread->elapsed();
}

bool WaveformWidgetFactory::reportQmlFrame() {
    // Legacy rendering already accounts for frames in renderSelf(). QML has
    // no VSyncThread, so its QQuickWindow::afterFrameEnd callback reports
    // frames here instead.
    if (m_pVsyncThread) {
        return false;
    }

    m_frameCnt += 1.0f;
    const mixxx::Duration timeCnt = m_time.elapsed();
    if (timeCnt > mixxx::Duration::fromSeconds(1)) {
        m_time.start();
        m_frameCnt = m_frameCnt * 1000 / timeCnt.toIntegerMillis();
        m_actualFrameRate = m_frameCnt;
        // Qt Quick does not expose the dropped-frame count through
        // afterFrameEnd. Use a negative value to distinguish unavailable data
        // from a measured count of zero in consumers of waveformMeasured.
        emit waveformMeasured(m_frameCnt, -1);
        m_frameCnt = 0.0;
        return true;
    }
    return false;
}

void WaveformWidgetFactory::render() {
    renderSelf();
    m_pVsyncThread->vsyncSlotFinished();
}

void WaveformWidgetFactory::swapSelf() {
    ScopedTimer t(QStringLiteral("WaveformWidgetFactory::swap() %1waveforms"),
            static_cast<int>(m_waveformWidgetHolders.size()));

    // Do this in an extra slot to be sure to hit the desired interval
    if (!m_skipRender) {
        if (m_type) { // no regular updates for an empty waveform
            // Show rendered buffer from last render() run
            // qDebug() << "swap() start" << m_pVsyncThread->elapsed();
            for (const auto& holder : std::as_const(m_waveformWidgetHolders)) {
                WaveformWidgetAbstract* pWaveformWidget = holder.m_pWaveformWidget;

                // Don't swap invalid / invisible widgets or widgets with an
                // unexposed window. Prevents continuous log spew of
                // "QOpenGLContext::swapBuffers() called with non-exposed
                // window, behavior is undefined" on Qt5. See issue #9360.
                if (!shouldRenderWaveform(pWaveformWidget)) {
                    continue;
                }
                WGLWidget* pGlw = pWaveformWidget->getGLWidget();
                if (pGlw != nullptr) {
                    pGlw->makeCurrentIfNeeded();
                    pGlw->swapBuffers();
                    pGlw->doneCurrent();
                }
                // qDebug() << "swap x" << m_pVsyncThread->elapsed();
            }
        }
        // WSpinnys are also double-buffered QGLWidgets, like all the waveform
        // renderers. Swap all the WSpinny widgets now.
        emit swapSpinnies();
        // Same for WVuMeterGL. Note that we are either using WVuMeter or WVuMeterGL
        // If we are using WVuMeter, this does nothing
        emit swapVuMeters();
    }
}

void WaveformWidgetFactory::swap() {
    swapSelf();
    m_pVsyncThread->vsyncSlotFinished();
}

void WaveformWidgetFactory::swapAndRender() {
    // used for PLL
    WGLWidget* widget = SharedGLContext::getWidget();
    widget->getOpenGLWindow()->update();

    swapSelf();
    renderSelf();

    m_pVsyncThread->vsyncSlotFinished();
}

void WaveformWidgetFactory::slotFrameSwapped() {
#ifdef MIXXX_USE_QOPENGL
    if (m_pVsyncThread->pllInitializing()) {
        // continuously trigger redraws during PLL init
        WGLWidget* widget = SharedGLContext::getWidget();
        widget->getOpenGLWindow()->update();
    }
    // update the phase-locked-loop
    m_pVsyncThread->updatePLL();
#endif
}

void WaveformWidgetFactory::addHandle(
        QHash<WaveformWidgetType::Type, QList<WaveformWidgetBackend>>&
                collectedHandles,
        WaveformWidgetType::Type type,
        const WaveformWidgetVars& vars) const {
    WaveformWidgetBackend backend = WaveformWidgetBackend::None;
    bool active = true;
    if (isOpenGlAvailable()) {
        if (vars.m_useGLES && !vars.m_useGL) {
            active = false;
        } else if (vars.m_useGLSL && !isOpenGlShaderAvailable()) {
            active = false;
        }
    } else if (isOpenGlesAvailable()) {
        if (vars.m_useGL && !vars.m_useGLES) {
            active = false;
        } else if (vars.m_useGLSL && !isOpenGlShaderAvailable()) {
            active = false;
        }
    } else {
        // No sufficient GL support
        // QML's scene-graph backend provides the accelerated renderer and does
        // not expose a SharedGLContext to this legacy factory. Keep the
        // all-shader waveform types available to DlgPrefWaveform so the shared
        // preferences page can still edit them in QML mode.
#ifdef MIXXX_USE_QML
        if (!WaveformWidgetFactory::isQmlMode() ||
                (vars.m_category != WaveformWidgetCategory::AllShader &&
                        (vars.m_useGLES || vars.m_useGL || vars.m_useGLSL))) {
#else
        if (vars.m_useGLES || vars.m_useGL || vars.m_useGLSL) {
#endif
            active = false;
        }
    }

    if (vars.m_category == WaveformWidgetCategory::DeveloperOnly &&
            !CmdlineArgs::Instance().getDeveloper()) {
        active = false;
    }
#ifdef MIXXX_USE_QOPENGL
    else if (vars.m_category == WaveformWidgetCategory::AllShader) {
        backend = WaveformWidgetBackend::AllShader;
    }
#endif
    else if (vars.m_category == WaveformWidgetCategory::Legacy && vars.m_useGLSL) {
        backend = WaveformWidgetBackend::GLSL;
    } else if (vars.m_category == WaveformWidgetCategory::Legacy) {
        backend = WaveformWidgetBackend::GL;
    }

    if (active) {
        if (collectedHandles.contains(type)) {
            collectedHandles[type].push_back(backend);
        } else {
            collectedHandles.insert(type,
                    QList<WaveformWidgetBackend>{backend});
        }
    }
}

namespace {
template<typename WaveformT>
WaveformWidgetVars waveformWidgetVars() {
    WaveformWidgetVars result;
    result.m_useGL = WaveformT::useOpenGl();
    result.m_useGLES = WaveformT::useOpenGles();
    result.m_useGLSL = WaveformT::useOpenGLShaders();
    result.m_category = WaveformT::category();

    return result;
}
} // namespace

void WaveformWidgetFactory::evaluateWidgets() {
    m_waveformWidgetHandles.clear();
    QHash<WaveformWidgetType::Type, QList<WaveformWidgetBackend>> collectedHandles;
    QHash<WaveformWidgetType::Type,
            WaveformRendererSignalBase::Options>
            supportedOptions;
    bool useGles = isOpenGlesAvailable(); // we can make use of GLES waveforms
    for (WaveformWidgetType::Type type : WaveformWidgetType::kValues) {
        switch (type) {
        case WaveformWidgetType::Empty:
            addHandle(collectedHandles, type, waveformWidgetVars<EmptyWaveformWidget>());
            break;
        case WaveformWidgetType::Simple:
#ifdef MIXXX_USE_QOPENGL
            addHandle(collectedHandles, type, allshader::WaveformWidget::vars());
            supportedOptions[type] =
                    allshader::WaveformWidget::supportedOptions(
                            type, useGles);
#endif
            addHandle(collectedHandles, type, waveformWidgetVars<SimpleSignalWaveformWidget>());
            break;
        case WaveformWidgetType::Filtered:
#ifdef MIXXX_USE_QOPENGL
            addHandle(collectedHandles, type, allshader::WaveformWidget::vars());
            supportedOptions[type] =
                    allshader::WaveformWidget::supportedOptions(
                            type, useGles);
#endif
            addHandle(collectedHandles, type, waveformWidgetVars<SoftwareWaveformWidget>());
            break;
        case WaveformWidgetType::VSyncTest:
#if defined(MIXXX_USE_QOPENGL) && !defined(QT_OPENGL_ES_2)
            addHandle(collectedHandles, type, waveformWidgetVars<GLVSyncTestWidget>());
#endif
            break;
        case WaveformWidgetType::RGB:
#ifdef MIXXX_USE_QOPENGL
            addHandle(collectedHandles, type, allshader::WaveformWidget::vars());
            supportedOptions[type] =
                    allshader::WaveformWidget::supportedOptions(
                            type, useGles);
#endif
            addHandle(collectedHandles, type, waveformWidgetVars<RGBWaveformWidget>());
            break;
        case WaveformWidgetType::HSV:
#ifdef MIXXX_USE_QOPENGL
            addHandle(collectedHandles, type, allshader::WaveformWidget::vars());
            supportedOptions[type] =
                    allshader::WaveformWidget::supportedOptions(
                            type, useGles);
#endif
            addHandle(collectedHandles, type, waveformWidgetVars<HSVWaveformWidget>());
            break;
        case WaveformWidgetType::Stacked:
#ifdef MIXXX_USE_QOPENGL
            addHandle(collectedHandles, type, allshader::WaveformWidget::vars());
            supportedOptions[type] =
                    allshader::WaveformWidget::supportedOptions(
                            type, useGles);
#endif
            break;
        default:
            DEBUG_ASSERT(!"Unexpected WaveformWidgetType");
            continue;
        }
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 4, 0)
    for (auto [type, backends] : collectedHandles.asKeyValueRange()) {
#else
    QHashIterator<WaveformWidgetType::Type,
            QList<WaveformWidgetBackend>>
            handleIter(collectedHandles);
    while (handleIter.hasNext()) {
        handleIter.next();
        const auto& type = handleIter.key();
        const auto& backends = handleIter.value();
#endif
        m_waveformWidgetHandles.push_back(WaveformWidgetAbstractHandle(type, backends
#ifdef MIXXX_USE_QOPENGL
                ,
                supportedOptions.value(type, WaveformRendererSignalBase::Option::None)
#endif
                        ));
    }
}

WaveformWidgetAbstract* WaveformWidgetFactory::createAllshaderWaveformWidget(
        WaveformWidgetType::Type type, WWaveformViewer* pViewer) {
    // The stored options may contain flags that are not supported by the
    // current GL context, e.g. HighDetail from a previous desktop OpenGL
    // session when running on OpenGL ES. Mask them out here, so an
    // unsupported renderer like WaveformRendererTextured is never created.
    allshader::WaveformRendererSignalBase::Options options = getWaveformOptions() &
            getWaveformOptionsSupportedByType(type, WaveformWidgetBackend::AllShader);
    return new allshader::WaveformWidget(pViewer, type, pViewer->getGroup(), options);
}

WaveformWidgetAbstract* WaveformWidgetFactory::createFilteredWaveformWidget(
        WWaveformViewer* pViewer, WaveformRendererSignalBase::Options options) {
    WaveformWidgetBackend backend = getBackendFromConfig();

    switch (backend) {
    case WaveformWidgetBackend::AllShader:
#ifdef MIXXX_USE_QOPENGL
        return createAllshaderWaveformWidget(WaveformWidgetType::Type::Filtered, pViewer);
#endif
    case WaveformWidgetBackend::None:
    case WaveformWidgetBackend::GL:
    case WaveformWidgetBackend::GLSL:
    default:
        return new SoftwareWaveformWidget(pViewer->getGroup(), pViewer, options);
    }
}

WaveformWidgetAbstract* WaveformWidgetFactory::createHSVWaveformWidget(
        WWaveformViewer* pViewer, WaveformRendererSignalBase::Options options) {
    WaveformWidgetBackend backend = getBackendFromConfig();

    switch (backend) {
    case WaveformWidgetBackend::AllShader:
#ifdef MIXXX_USE_QOPENGL
        return createAllshaderWaveformWidget(WaveformWidgetType::HSV, pViewer);
#endif
    case WaveformWidgetBackend::None:
    case WaveformWidgetBackend::GL:
    case WaveformWidgetBackend::GLSL:
    default:
        return new HSVWaveformWidget(pViewer->getGroup(), pViewer, options);
    }
}

WaveformWidgetAbstract* WaveformWidgetFactory::createRGBWaveformWidget(
        WWaveformViewer* pViewer, WaveformRendererSignalBase::Options options) {
    WaveformWidgetBackend backend = getBackendFromConfig();

    switch (backend) {
    case WaveformWidgetBackend::AllShader:
#ifdef MIXXX_USE_QOPENGL
        return createAllshaderWaveformWidget(WaveformWidgetType::Type::RGB, pViewer);
#endif
    case WaveformWidgetBackend::None:
    case WaveformWidgetBackend::GL:
    case WaveformWidgetBackend::GLSL:
    default:
        return new RGBWaveformWidget(pViewer->getGroup(), pViewer, options);
    }
}

WaveformWidgetAbstract* WaveformWidgetFactory::createStackedWaveformWidget(
        WWaveformViewer* pViewer) {
    WaveformWidgetBackend backend = getBackendFromConfig();

    switch (backend) {
    case WaveformWidgetBackend::AllShader:
#ifdef MIXXX_USE_QOPENGL
        return createAllshaderWaveformWidget(WaveformWidgetType::Type::Stacked, pViewer);
#endif
    case WaveformWidgetBackend::None:
    case WaveformWidgetBackend::GL:
    case WaveformWidgetBackend::GLSL:
    default:
        return new EmptyWaveformWidget(pViewer->getGroup(), pViewer);
    }
}

WaveformWidgetAbstract* WaveformWidgetFactory::createSimpleWaveformWidget(
        WWaveformViewer* pViewer) {
    WaveformWidgetBackend backend = getBackendFromConfig();

    switch (backend) {
    case WaveformWidgetBackend::AllShader:
#ifdef MIXXX_USE_QOPENGL
        return createAllshaderWaveformWidget(WaveformWidgetType::Type::Simple, pViewer);
#endif
    case WaveformWidgetBackend::None:
    case WaveformWidgetBackend::GL:
    case WaveformWidgetBackend::GLSL:
    default:
        return new SimpleSignalWaveformWidget(pViewer->getGroup(), pViewer);
    }
}

WaveformWidgetAbstract* WaveformWidgetFactory::createVSyncTestWaveformWidget(
        WWaveformViewer* pViewer) {
#ifdef MIXXX_USE_QOPENGL
    return new GLVSyncTestWidget(pViewer->getGroup(), pViewer);
#else
    return new EmptyWaveformWidget(pViewer->getGroup(), pViewer);
#endif
}

WaveformWidgetAbstract* WaveformWidgetFactory::createWaveformWidget(
        WaveformWidgetType::Type type, WWaveformViewer* pViewer) {
    WaveformWidgetAbstract* pWidget = nullptr;
    if (pViewer) {
        if (CmdlineArgs::Instance().getSafeMode()) {
            type = WaveformWidgetType::Empty;
        }

        WaveformRendererSignalBase::Options options =
                m_config->getValue(ConfigKey("[Waveform]", "waveform_options"),
                        WaveformRendererSignalBase::Option::None);

        switch (type) {
        case WaveformWidgetType::Simple:
            pWidget = createSimpleWaveformWidget(pViewer);
            break;
        case WaveformWidgetType::Filtered:
            pWidget = createFilteredWaveformWidget(pViewer, options);
            break;
        case WaveformWidgetType::HSV:
            pWidget = createHSVWaveformWidget(pViewer, options);
            break;
        case WaveformWidgetType::VSyncTest:
            pWidget = createVSyncTestWaveformWidget(pViewer);
            break;
        case WaveformWidgetType::RGB:
            pWidget = createRGBWaveformWidget(pViewer, options);
            break;
        case WaveformWidgetType::Stacked:
            pWidget = createStackedWaveformWidget(pViewer);
            break;
        default:
            pWidget = new EmptyWaveformWidget(pViewer->getGroup(), pViewer);
            break;
        }
        pWidget->castToQWidget();
        if (!pWidget->isValid()) {
            qWarning() << "failed to init WaveformWidget" << type << "fall back to \"Empty\"";
            delete pWidget;
            pWidget = new EmptyWaveformWidget(pViewer->getGroup(), pViewer);
            pWidget->castToQWidget();
            if (!pWidget->isValid()) {
                qWarning() << "failed to init EmptyWaveformWidget";
                delete pWidget;
                pWidget = nullptr;
            }
        }
    }
    return pWidget;
}

int WaveformWidgetFactory::findIndexOf(WWaveformViewer* pViewer) const {
    for (size_t i = 0; i < m_waveformWidgetHolders.size(); i++) {
        if (m_waveformWidgetHolders[i].m_pWaveformViewer == pViewer) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void WaveformWidgetFactory::startVSync(
        GuiTick* pGuiTick, VisualsManager* pVisualsManager, bool useQML) {
    const auto vSyncMode = useQML
            ? VSyncThread::ST_TIMER
            : static_cast<VSyncThread::VSyncMode>(m_config->getValue(kVSyncKey, 0));

    m_pGuiTick = pGuiTick;
    m_pVisualsManager = pVisualsManager;
    m_pVsyncThread = new VSyncThread(this, vSyncMode);
    m_pVsyncThread->setObjectName(QStringLiteral("VSync"));
    m_pVsyncThread->setSyncIntervalTimeMicros(static_cast<int>(1e6 / m_frameRate));

#ifdef MIXXX_USE_QOPENGL
    if (m_pVsyncThread->vsyncMode() == VSyncThread::ST_PLL) {
        WGLWidget* widget = SharedGLContext::getWidget();
        if (widget) {
            connect(widget->getOpenGLWindow(),
                    &QOpenGLWindow::frameSwapped,
                    this,
                    &WaveformWidgetFactory::slotFrameSwapped,
                    Qt::DirectConnection);
            widget->show();
        }
    }
#endif

    connect(m_pVsyncThread,
            &VSyncThread::vsyncRender,
            this,
            &WaveformWidgetFactory::render);
    connect(m_pVsyncThread,
            &VSyncThread::vsyncSwap,
            this,
            &WaveformWidgetFactory::swap);
    connect(m_pVsyncThread,
            &VSyncThread::vsyncSwapAndRender,
            this,
            &WaveformWidgetFactory::swapAndRender);

    m_pVsyncThread->start(QThread::NormalPriority);
}

void WaveformWidgetFactory::getAvailableVSyncTypes(QList<QPair<int, QString>>* pList) {
    m_pVsyncThread->getAvailableVSyncTypes(pList);
}

WaveformWidgetType::Type WaveformWidgetFactory::findTypeFromHandleIndex(int index) {
    WaveformWidgetType::Type type = WaveformWidgetType::Invalid;
    if (index >= 0 && index < m_waveformWidgetHandles.size()) {
        type = m_waveformWidgetHandles[index].m_type;
    }
    return type;
}

int WaveformWidgetFactory::findHandleIndexFromType(WaveformWidgetType::Type type) {
    for (int i = 0; i < m_waveformWidgetHandles.size(); i++) {
        const WaveformWidgetAbstractHandle& handle = m_waveformWidgetHandles[i];
        if (handle.m_type == type) {
            return i;
        }
    }
    return -1;
}

bool WaveformWidgetFactory::widgetTypeSupportsAcceleration(WaveformWidgetType::Type type) {
    for (const auto& handle : std::as_const(m_waveformWidgetHandles)) {
        if (handle.m_type == type) {
            return handle.supportAcceleration();
        }
    }
    return false;
}

bool WaveformWidgetFactory::widgetTypeSupportsSoftware(WaveformWidgetType::Type type) {
    for (const auto& handle : std::as_const(m_waveformWidgetHandles)) {
        if (handle.m_type == type) {
            return handle.supportSoftware();
        }
    }
    return false;
}

WaveformWidgetBackend WaveformWidgetFactory::getBackendFromConfig() const {
    WaveformWidgetBackend backend = preferredBackend();
#ifdef MIXXX_USE_QML
    if (WaveformWidgetFactory::isQmlMode()) {
        // QML waveform renderers use the scene graph's accelerated backend even
        // though the legacy factory has no SharedGLContext to inspect.
        // The kHardwareAccelerationKey value is retained for legacy skins and
        // must not gate QML renderer options.
        backend = WaveformWidgetBackend::AllShader;
        return backend;
    } else
#endif
    {
        // On the UI, hardware acceleration is a boolean (0 => software rendering, 1
        // => hardware acceleration), but in the setting, we keep the granularity so
        // in case of issue when we release, we can communicate workaround on
        // editing the INI file to target a specific rendering backend. If no
        // complains come back, we can convert this safely to a backend eventually.
        backend = m_config->getValue(kHardwareAccelerationKey, backend);
    }

    // Validate and reset an unsupported backend (from config)
    switch (backend) {
    case WaveformWidgetBackend::None:
        break;
    case WaveformWidgetBackend::GL:
        // GL is acceptable if either OpenGL or OpenGLES is available
        if (!m_openGlAvailable && !m_openGlesAvailable) {
            backend = WaveformWidgetBackend::None;
        }
        break;
    case WaveformWidgetBackend::GLSL:
        // GLSL requires both shader support and GL/GLES availability
        if (!m_openGLShaderAvailable || (!m_openGlAvailable && !m_openGlesAvailable)) {
            backend = WaveformWidgetBackend::None;
        }
        break;
    case WaveformWidgetBackend::AllShader:
#ifdef MIXXX_USE_QOPENGL
        if (!m_openGlAvailable && !m_openGlesAvailable) {
            backend = WaveformWidgetBackend::None;
        }
#else
        backend = WaveformWidgetBackend::None;
#endif
        break;
    }
    return backend;
}

WaveformWidgetBackend WaveformWidgetFactory::preferredBackend() const {
#ifdef MIXXX_USE_QOPENGL
    if (m_openGlAvailable || m_openGlesAvailable) {
        return WaveformWidgetBackend::AllShader;
    }
#endif
    if (m_openGlAvailable && m_openGLShaderAvailable) {
        return WaveformWidgetBackend::GLSL;
    } else if (m_openGlAvailable) {
        return WaveformWidgetBackend::GL;
    }
    return WaveformWidgetBackend::None;
}

void WaveformWidgetFactory::setDefaultBackend() {
    m_config->setValue(kHardwareAccelerationKey, preferredBackend());
}

allshader::WaveformRendererSignalBase::Options WaveformWidgetFactory::getWaveformOptions() {
    auto options = m_config->getValue(kWaveformOptionsKey,
            allshader::WaveformRendererSignalBase::Options(
                    allshader::WaveformRendererSignalBase::Option::None));
    return options;
}

allshader::WaveformRendererSignalBase::Options
WaveformWidgetFactory::getWaveformOptionsSupportedByType(
        WaveformWidgetType::Type type, WaveformWidgetBackend backend) {
    allshader::WaveformRendererSignalBase::Options supportedOptions =
            allshader::WaveformRendererSignalBase::Option::None;
    int handleIdx = findHandleIndexFromType(type);
    if (handleIdx != -1) {
        supportedOptions = getAvailableTypes()[handleIdx].supportedOptions(backend);
    }
    return supportedOptions;
}

void WaveformWidgetFactory::setWaveformOption(
        allshader::WaveformRendererSignalBase::Option option,
        bool enabled,
        WaveformWidgetType::Type type) {
    WaveformWidgetBackend backend = getBackendFromConfig();
    allshader::WaveformRendererSignalBase::Options currentOptions = getWaveformOptions();
    allshader::WaveformRendererSignalBase::Options supportedOptions =
            getWaveformOptionsSupportedByType(type, backend);

    currentOptions.setFlag(option, enabled);
    // clear unsupported options
    currentOptions &= supportedOptions;
    m_config->setValue(kWaveformOptionsKey, currentOptions);
}

void WaveformWidgetFactory::resetWaveformOptions() {
    m_config->setValue(kWaveformOptionsKey,
            allshader::WaveformRendererSignalBase::Option::None);
}

QString WaveformWidgetAbstractHandle::getDisplayName() const {
    return getDisplayName(m_type);
}

// Static
QString WaveformWidgetAbstractHandle::getDisplayName(WaveformWidgetType::Type type) {
    switch (type) {
    case WaveformWidgetType::Empty:
        return QObject::tr("Empty");
    case WaveformWidgetType::Simple:
        return QObject::tr("Simple");
    case WaveformWidgetType::Filtered:
        return QObject::tr("Filtered");
    case WaveformWidgetType::HSV:
        return QObject::tr("HSV");
    case WaveformWidgetType::VSyncTest:
        return QObject::tr("VSyncTest");
    case WaveformWidgetType::RGB:
        return QObject::tr("RGB");
    case WaveformWidgetType::Stacked:
        return QObject::tr("Stacked");
    default:
        return QObject::tr("Unknown");
    }
}

// static
QSurfaceFormat WaveformWidgetFactory::getSurfaceFormat(UserSettingsPointer pConfig) {
    // The first call should pass the config to set the vsync mode. Subsequent
    // calls will use the value as set on the first call.
    static const VSyncThread::VSyncMode vsyncMode = pConfig
            ? pConfig->getValue(kVSyncKey, VSyncThread::ST_DEFAULT)
            : VSyncThread::ST_DEFAULT;

    // QOpenGLWindow inside createWindowContainer causes synchronous Wayland
    // compositor buffer reallocation on every resize event, making splitter
    // drag and UI resizing extremely slow. This affects both waveforms and spinny
    // widgets. Running under XWayland (QT_QPA_PLATFORM=xcb) avoids this issue.
    // See https://github.com/mixxxdj/mixxx/issues/16013,
    // https://github.com/mixxxdj/mixxx/issues/14492 and
    // https://github.com/mixxxdj/mixxx/issues/13814
    // This function is called per OpenGLWindow, so warn only once.
    static bool waylandWarningShown = false;
    if (!waylandWarningShown &&
            QGuiApplication::platformName().startsWith(QLatin1String("wayland"))) {
        waylandWarningShown = true;
        qWarning() << "Wayland detected with OpenGL waveforms: waveforms and "
                      "spinnies may suffer from rendering issues (slow resize, "
                      "sticky mouse). Set QT_QPA_PLATFORM=xcb to use XWayland."
                      " See https://github.com/mixxxdj/mixxx/issues/16013 and"
                      " https://github.com/mixxxdj/mixxx/issues/14492 for"
                      " details.";
    }

    QSurfaceFormat format;
    // Qt5 requires at least OpenGL 2.1 or OpenGL ES 2.0, default is 2.0
    // format.setVersion(2, 1);
    // Core and Compatibility contexts have been introduced in openGL 3.2
    // From 3.0 to 3.1 we have implicit the Core profile and Before 3.0 we have the
    // Compatibility profile
    // format.setProfile(QSurfaceFormat::CoreProfile);

    // setSwapInterval sets the application preferred swap interval
    // in minimum number of video frames that are displayed before a buffer swap occurs
    // - 0 will turn the vertical refresh syncing off
    // - 1 (default) means swapping after drawig a video frame to the buffer
    // - n means swapping after drawing n video frames to the buffer
    //
    // The vertical sync setting requested by the OpenGL application, can be overwritten
    // if a user changes the "Wait for vertical refresh" setting in AMD graphic drivers
    // for Windows.

#if defined(__APPLE__)
    // On OS X, syncing to vsync has good performance FPS-wise and
    // eliminates tearing. (This is an comment from pre QOpenGLWindow times)
    format.setSwapInterval(1);
    (void)vsyncMode;
#else
    // It seems that on Windows (at least for some AMD drivers), the setting 1 is not
    // not properly handled. We saw frame rates divided by exact integers, like it should
    // be with values >1 (see https://github.com/mixxxdj/mixxx/issues/11617)
    // Reported as https://bugreports.qt.io/browse/QTBUG-114882
    // On Linux, horrible FPS were seen with "VSync off" before switching to QOpenGLWindow too
    format.setSwapInterval(vsyncMode == VSyncThread::ST_PLL ? 1 : 0);
#endif

#ifdef FORCE_GLES
    // Define FORCE_GLES to test GLES waveforms on a GLSL Hardware
    qDebug() << "QOpenGLContext::openGLModuleType()" << QOpenGLContext::openGLModuleType();

    format.setRenderableType(QSurfaceFormat::OpenGLES);
    format.setVersion(3, 0);
    QSurfaceFormat::setDefaultFormat(format);
#endif

    return format;
}

void WaveformWidgetFactory::setUntilMarkShowBeats(bool value) {
    m_untilMarkShowBeats = value;
    if (m_config) {
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("UntilMarkShowBeats")),
                m_untilMarkShowBeats);
    }
    emit untilMarkShowBeatsChanged(value);
}

void WaveformWidgetFactory::setShowMemoryCueMarkers(bool value) {
    WaveformMark::setShowMemoryCueMarkers(value);
    if (m_config) {
        m_config->setValue(ConfigKey(kWaveformGroup,
                                   QStringLiteral("ShowMemoryCueMarkers")),
                value);
    }
}

bool WaveformWidgetFactory::getShowMemoryCueMarkers() const {
    return WaveformMark::showMemoryCueMarkers();
}

void WaveformWidgetFactory::setMemoryCueMarkerView(WaveformMark::MemoryCueMarkerView view) {
    WaveformMark::setMemoryCueMarkerView(view);
    if (m_config) {
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerShowIn")),
                static_cast<int>(getMemoryCueMarkerView()));
    }
}

WaveformMark::MemoryCueMarkerView WaveformWidgetFactory::getMemoryCueMarkerView() const {
    return WaveformMark::memoryCueMarkerView();
}

void WaveformWidgetFactory::setMemoryCueMarkerAlign(Qt::Alignment align) {
    WaveformMark::setMemoryCueMarkerAlign(align);
    if (m_config) {
        const Qt::Alignment storedAlign = getMemoryCueMarkerAlign();
        const bool top = storedAlign.testFlag(Qt::AlignTop);
        const bool bottom = storedAlign.testFlag(Qt::AlignBottom);
        // 0 = top, 1 = bottom, 2 = top and bottom
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerAlign")),
                top && bottom ? 2 : (top ? 0 : 1));
    }
}

Qt::Alignment WaveformWidgetFactory::getMemoryCueMarkerAlign() const {
    return WaveformMark::memoryCueMarkerAlign();
}

void WaveformWidgetFactory::setMemoryCueMarkerLineWidth(int width) {
    WaveformMark::setMemoryCueMarkerLineWidth(width);
    if (m_config) {
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerLineWidth")),
                getMemoryCueMarkerLineWidth());
    }
}

int WaveformWidgetFactory::getMemoryCueMarkerLineWidth() const {
    return WaveformMark::memoryCueMarkerLineWidth();
}

void WaveformWidgetFactory::setMemoryCueMarkerOpacity(int percent) {
    WaveformMark::setMemoryCueMarkerOpacity(percent);
    if (m_config) {
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerOpacity")),
                getMemoryCueMarkerOpacity());
    }
}

int WaveformWidgetFactory::getMemoryCueMarkerOpacity() const {
    return WaveformMark::memoryCueMarkerOpacity();
}

void WaveformWidgetFactory::setMemoryCueMarkerSize(int size) {
    WaveformMark::setMemoryCueMarkerSize(size);
    if (m_config) {
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerSize")),
                getMemoryCueMarkerSize());
    }
}

int WaveformWidgetFactory::getMemoryCueMarkerSize() const {
    return WaveformMark::memoryCueMarkerSize();
}

void WaveformWidgetFactory::setMemoryCueMarkerCustomOutline(bool enabled) {
    WaveformMark::setMemoryCueMarkerCustomOutline(enabled);
    if (m_config) {
        m_config->setValue(
                ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerCustomOutline")),
                enabled);
    }
}

bool WaveformWidgetFactory::getMemoryCueMarkerCustomOutline() const {
    return WaveformMark::memoryCueMarkerCustomOutline();
}

void WaveformWidgetFactory::setMemoryCueMarkerOutlineColor(const QColor& color) {
    WaveformMark::setMemoryCueMarkerOutlineColor(color);
    if (m_config) {
        m_config->setValue(
                ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerOutlineColor")),
                getMemoryCueMarkerOutlineColor().name());
    }
}

QColor WaveformWidgetFactory::getMemoryCueMarkerOutlineColor() const {
    return WaveformMark::memoryCueMarkerOutlineColor();
}

void WaveformWidgetFactory::setMemoryCueMarkerSingleColor(bool enabled) {
    WaveformMark::setMemoryCueMarkerSingleColor(enabled);
    if (m_config) {
        m_config->setValue(
                ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerSingleColor")),
                enabled);
    }
}

bool WaveformWidgetFactory::getMemoryCueMarkerSingleColor() const {
    return WaveformMark::memoryCueMarkerSingleColor();
}

void WaveformWidgetFactory::setMemoryCueMarkerColor(const QColor& color) {
    WaveformMark::setMemoryCueMarkerColor(color);
    if (m_config) {
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerColor")),
                getMemoryCueMarkerColor().name());
    }
}

QColor WaveformWidgetFactory::getMemoryCueMarkerColor() const {
    return WaveformMark::memoryCueMarkerColor();
}

void WaveformWidgetFactory::setMemoryCueMarkerShowNames(bool show) {
    WaveformMark::setMemoryCueMarkerShowNames(show);
    if (m_config) {
        m_config->setValue(
                ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueMarkerShowNames")),
                show);
    }
}

bool WaveformWidgetFactory::getMemoryCueMarkerShowNames() const {
    return WaveformMark::memoryCueMarkerShowNames();
}

void WaveformWidgetFactory::setMemoryCueNameAlign(Qt::Alignment align) {
    WaveformMark::setMemoryCueNameAlign(align);
    if (m_config) {
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueNameAlign")),
                getMemoryCueNameAlign().testFlag(Qt::AlignBottom) ? 1 : 0);
    }
}

Qt::Alignment WaveformWidgetFactory::getMemoryCueNameAlign() const {
    return WaveformMark::memoryCueNameAlign();
}

void WaveformWidgetFactory::setMemoryCueNameBackground(
        WaveformMark::MemoryCueNameBackground background) {
    WaveformMark::setMemoryCueNameBackground(background);
    if (m_config) {
        m_config->setValue(
                ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueNameBackground")),
                static_cast<int>(getMemoryCueNameBackground()));
    }
}

WaveformMark::MemoryCueNameBackground WaveformWidgetFactory::getMemoryCueNameBackground() const {
    return WaveformMark::memoryCueNameBackground();
}

void WaveformWidgetFactory::setMemoryCueNameBackgroundCustomColor(const QColor& color) {
    WaveformMark::setMemoryCueNameBackgroundCustomColor(color);
    if (m_config) {
        // #AARRGGBB, keeps the transparency
        m_config->setValue(
                ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueNameBackgroundColor")),
                getMemoryCueNameBackgroundCustomColor().name(QColor::HexArgb));
    }
}

QColor WaveformWidgetFactory::getMemoryCueNameBackgroundCustomColor() const {
    return WaveformMark::memoryCueNameBackgroundCustomColor();
}

void WaveformWidgetFactory::setMemoryCueNameCustomTextColor(bool enabled) {
    WaveformMark::setMemoryCueNameCustomTextColor(enabled);
    if (m_config) {
        m_config->setValue(
                ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueNameCustomTextColor")),
                enabled);
    }
}

bool WaveformWidgetFactory::getMemoryCueNameCustomTextColor() const {
    return WaveformMark::memoryCueNameCustomTextColor();
}

void WaveformWidgetFactory::setMemoryCueNameTextColor(const QColor& color) {
    WaveformMark::setMemoryCueNameTextColor(color);
    if (m_config) {
        m_config->setValue(
                ConfigKey(kWaveformGroup, QStringLiteral("MemoryCueNameTextColor")),
                getMemoryCueNameTextColor().name());
    }
}

QColor WaveformWidgetFactory::getMemoryCueNameTextColor() const {
    return WaveformMark::memoryCueNameTextColor();
}

void WaveformWidgetFactory::setUntilMarkShowTime(bool value) {
    m_untilMarkShowTime = value;
    if (m_config) {
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("UntilMarkShowTime")),
                m_untilMarkShowTime);
    }
    emit untilMarkShowTimeChanged(value);
}

void WaveformWidgetFactory::setUntilMarkAlign(Qt::Alignment align) {
    m_untilMarkAlign = align;
    if (m_config) {
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("UntilMarkAlign")),
                toUntilMarkAlignIndex(m_untilMarkAlign));
    }
    emit untilMarkAlignChanged(align);
}

void WaveformWidgetFactory::setUntilMarkTextPointSize(int value) {
    m_untilMarkTextPointSize = value;
    if (m_config) {
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("UntilMarkTextPointSize")),
                m_untilMarkTextPointSize);
    }
    emit untilMarkTextPointSizeChanged(value);
}

void WaveformWidgetFactory::setUntilMarkTextHeightLimit(float value) {
    m_untilMarkTextHeightLimit = value;
    if (m_config) {
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("UntilMarkTextHeightLimit")),
                toUntilMarkTextHeightLimitIndex(m_untilMarkTextHeightLimit));
    }
    emit untilMarkTextHeightLimitChanged(value);
}

#ifdef __STEM__
void WaveformWidgetFactory::setStemReorderOnChange(bool value) {
    m_stemReorderOnChange = value;
    if (m_config) {
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("stem_reorder_on_change")),
                value);
    }
    emit stemReorderOnChangeChanged(value);
}

void WaveformWidgetFactory::setStemOutlineOpacity(float value) {
    m_stemOutlineOpacity = value;
    if (m_config) {
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("stem_outline_opacity")),
                static_cast<double>(value));
    }
    emit stemOutlineOpacityChanged(value);
}

void WaveformWidgetFactory::setStemOpacity(float value) {
    m_stemOpacity = value;
    if (m_config) {
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("stem_opacity")),
                static_cast<double>(value));
    }
    emit stemOpacityChanged(value);
}

void WaveformWidgetFactory::setStemSplitTracks(bool value) {
    m_stemSplitTracks = value;
    if (m_config) {
        m_config->setValue(ConfigKey(kWaveformGroup, QStringLiteral("stem_split_tracks")),
                value);
    }
    m_pStemSplitTracksControl->set(value ? 1.0 : 0.0);
    emit stemSplitTracksChanged(value);
}
#endif

// static
Qt::Alignment WaveformWidgetFactory::toUntilMarkAlign(int index) {
    switch (index) {
    case 0:
        return Qt::AlignTop;
    case 1:
        return Qt::AlignVCenter;
    case 2:
        return Qt::AlignBottom;
    }
    DEBUG_ASSERT(!"unsupported align");
    return Qt::AlignVCenter;
}
// static
int WaveformWidgetFactory::toUntilMarkAlignIndex(Qt::Alignment align) {
    switch (align) {
    case Qt::AlignTop:
        return 0;
    case Qt::AlignVCenter:
        return 1;
    case Qt::AlignBottom:
        return 2;
    default:
        break;
    }
    DEBUG_ASSERT(!"unsupported align index");
    return 1;
}
// static
float WaveformWidgetFactory::toUntilMarkTextHeightLimit(int index) {
    switch (index) {
    case 0:
        return 0.333f;
    case 1:
        return 1.f;
    }
    DEBUG_ASSERT(!"unsupported height limit");
    return 0.33f;
}
// static
int WaveformWidgetFactory::toUntilMarkTextHeightLimitIndex(float value) {
    if (value == 0.333f) {
        return 0;
    }
    if (value == 1.f) {
        return 1;
    }
    DEBUG_ASSERT(!"unsupported height limit");
    return 0;
}
