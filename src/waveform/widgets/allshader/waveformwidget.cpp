
#include "waveform/widgets/allshader/waveformwidget.h"

#include <QApplication>
#include <QOpenGLWindow>
#include <QWheelEvent>

#include "rendergraph/engine.h"
#include "rendergraph/opacitynode.h"
#include "waveform/renderers/allshader/waveformrenderbackground.h"
#include "waveform/renderers/allshader/waveformrenderbarcounter.h"
#include "waveform/renderers/allshader/waveformrenderbeat.h"
#include "waveform/renderers/allshader/waveformrendererendoftrack.h"
#include "waveform/renderers/allshader/waveformrendererfiltered.h"
#include "waveform/renderers/allshader/waveformrendererhsv.h"
#include "waveform/renderers/allshader/waveformrendererpreroll.h"
#include "waveform/renderers/allshader/waveformrendererrgb.h"
#include "waveform/renderers/allshader/waveformrenderersimple.h"
#include "waveform/renderers/allshader/waveformrendererslipmode.h"
#include "waveform/renderers/allshader/waveformrendererstem.h"
#include "waveform/renderers/allshader/waveformrenderertextured.h"
#include "waveform/renderers/allshader/waveformrendermark.h"
#include "waveform/renderers/allshader/waveformrendermarkrange.h"
#include "waveform/renderers/allshader/waveformrenderphrase.h"
#include "waveform/waveformwidgetfactory.h"
#include "waveform/widgets/allshader/moc_waveformwidget.cpp"

namespace allshader {

WaveformWidget::WaveformWidget(QWidget* parent,
        WaveformWidgetType::Type type,
        const QString& group,
        ::WaveformRendererSignalBase::Options options)
        : WGLWidget(parent),
          WaveformWidgetAbstract(group),
          m_type(type),
          m_pWaveformRenderMarkSlip(nullptr),
          m_pWaveformRendererSignal(nullptr) {
    auto pTopNode = std::make_unique<rendergraph::Node>();
    auto pOpacityNode = std::make_unique<rendergraph::OpacityNode>();

    pTopNode->appendChildNode(addRendererNode<WaveformRenderBackground>());
    auto pEndOfTrackRenderer = addRendererNode<WaveformRendererEndOfTrack>();
    pEndOfTrackRenderer->setEndOfTrackWarningTime(
            WaveformWidgetFactory::instance()->getEndOfTrackWarningTime());
    pOpacityNode->appendChildNode(std::move(pEndOfTrackRenderer));
    pOpacityNode->appendChildNode(addRendererNode<WaveformRendererPreroll>());
    m_pWaveformRenderMarkRange = pOpacityNode->appendChildNode(
            addRendererNode<WaveformRenderMarkRange>());

#ifdef __STEM__
    // The following two renderers work in tandem: if the rendered waveform is
    // for a stem track, WaveformRendererSignalBase will skip rendering and let
    // WaveformRendererStem do the rendering, and vice-versa.
    pOpacityNode->appendChildNode(addRendererNode<WaveformRendererStem>());
#endif
    std::unique_ptr<WaveformRendererSignalBase> pWaveformRendererSignal = addWaveformSignalRenderer(
            type, options, ::WaveformRendererAbstract::Play);
    m_pWaveformRendererSignal = pWaveformRendererSignal.get();
    if (pWaveformRendererSignal) {
        auto* pNode = dynamic_cast<rendergraph::BaseNode*>(pWaveformRendererSignal.release());
        DEBUG_ASSERT(pNode);
        pOpacityNode->appendChildNode(std::unique_ptr<rendergraph::BaseNode>(pNode));
    }
    pOpacityNode->appendChildNode(addRendererNode<WaveformRenderPhrase>());
    pOpacityNode->appendChildNode(addRendererNode<WaveformRenderBeat>());
    pOpacityNode->appendChildNode(addRendererNode<WaveformRenderBarCounter>());
    m_pWaveformRenderMark = pOpacityNode->appendChildNode(addRendererNode<WaveformRenderMark>());

    // if the added signal renderer supports slip, we add it again, now for
    // slip, together with the other slip renderers
    if (m_pWaveformRendererSignal && m_pWaveformRendererSignal->supportsSlip()) {
        // The following renderer will add an overlay waveform if a slip is in progress
        pOpacityNode->appendChildNode(addRendererNode<WaveformRendererSlipMode>());
        pOpacityNode->appendChildNode(
                addRendererNode<WaveformRendererPreroll>(
                        ::WaveformRendererAbstract::Slip));
#ifdef __STEM__
        pOpacityNode->appendChildNode(
                addRendererNode<WaveformRendererStem>(
                        ::WaveformRendererAbstract::Slip));
#endif
        std::unique_ptr<WaveformRendererSignalBase> pSlipNode = addWaveformSignalRenderer(
                type, options, ::WaveformRendererAbstract::Slip);
        auto* pNode = dynamic_cast<rendergraph::BaseNode*>(pSlipNode.release());
        DEBUG_ASSERT(pNode);
        pOpacityNode->appendChildNode(std::unique_ptr<rendergraph::BaseNode>(pNode));
        pOpacityNode->appendChildNode(
                addRendererNode<WaveformRenderPhrase>(
                        ::WaveformRendererAbstract::Slip));
        pOpacityNode->appendChildNode(
                addRendererNode<WaveformRenderBeat>(
                        ::WaveformRendererAbstract::Slip));
        pOpacityNode->appendChildNode(
                addRendererNode<WaveformRenderBarCounter>(
                        ::WaveformRendererAbstract::Slip));
        m_pWaveformRenderMarkSlip = pOpacityNode->appendChildNode(
                addRendererNode<WaveformRenderMark>(
                        ::WaveformRendererAbstract::Slip));
    }

    m_initSuccess = init();

    m_pOpacityNode = pTopNode->appendChildNode(std::move(pOpacityNode));

    m_pEngine = std::make_unique<rendergraph::Engine>(std::move(pTopNode));
}

WaveformWidget::~WaveformWidget() {
    makeCurrentIfNeeded();
    m_rendererStack.clear();
    // destruction of nodes needs to happen within the opengl context
    m_pEngine.reset();
    doneCurrent();
}

std::unique_ptr<WaveformRendererSignalBase>
WaveformWidget::addWaveformSignalRenderer(WaveformWidgetType::Type type,
        ::WaveformRendererSignalBase::Options options,
        ::WaveformRendererAbstract::PositionSource positionSource) {
#ifndef QT_OPENGL_ES_2
    if (options & ::WaveformRendererSignalBase::Option::HighDetail) {
        switch (type) {
        case ::WaveformWidgetType::RGB:
        case ::WaveformWidgetType::Filtered:
        case ::WaveformWidgetType::Stacked:
            return addWaveformSignalRenderer<WaveformRendererTextured>(
                    type, positionSource, options);
        default:
            break;
        }
    }
#endif

    switch (type) {
    case ::WaveformWidgetType::Simple:
        return addWaveformSignalRenderer<WaveformRendererSimple>(options);
    case ::WaveformWidgetType::RGB:
        return addWaveformSignalRenderer<WaveformRendererRGB>(positionSource, options);
    case ::WaveformWidgetType::HSV:
        return addWaveformSignalRenderer<WaveformRendererHSV>(options);
    case ::WaveformWidgetType::Filtered:
        return addWaveformSignalRenderer<WaveformRendererFiltered>(false, options);
    case ::WaveformWidgetType::Stacked:
        return addWaveformSignalRenderer<WaveformRendererFiltered>(
                true, options); // true for RGB Stacked
    default:
        break;
    }
    return nullptr;
}

mixxx::Duration WaveformWidget::render() {
    makeCurrentIfNeeded();
    paintGL();
    doneCurrent();
    // In the legacy widgets, this is used to "return timer for painter setup"
    // which is not relevant here. Also note that the return value is not used
    // at all, so it might be better to remove it everywhere. In the meantime.
    // we need to return something for API compatibility.
    return mixxx::Duration();
}

void WaveformWidget::paintGL() {
    // opacity of 0.f effectively skips the subtree rendering
    m_pOpacityNode->setOpacity(shouldOnlyDrawBackground() ? 0.f : 1.f);

    m_pWaveformRenderMark->update();
    m_pWaveformRenderMarkRange->update();
    if (m_pWaveformRenderMarkSlip) {
        m_pWaveformRenderMarkSlip->update();
    }

    m_pEngine->preprocess();
    m_pEngine->render();
}

void WaveformWidget::castToQWidget() {
    m_pWidget = this;
}

void WaveformWidget::initializeGL() {
}

void WaveformWidget::resizeRenderer(int width, int height, qreal devicePixelRatio) {
    // This is called before the widget is resized.
    // We need to make sure that the texture fits to the resized image to not see a
    // visual glitch of the old no longer fitting image

    // NOTE: this is needed since we allocation buffer on resize
    // and the Gl Context should be properly set
    makeCurrentIfNeeded();
    WaveformWidgetRenderer::resizeRenderer(width, height, devicePixelRatio);
    onPreRender();

    if (isContextValid()) { // During startup the context is not yet valid
        // clear old no longer fitting texture (ignores glVieport)
        glClearColor(0, 0, 0, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        // Paint immediately the new waveform
        // Disabled, because this shows a shifted version for unknown reasons
        // m_pEngine->resize(width, height);
        // paintGL();

        swapBuffers();
        glFlush();
    }
    doneCurrent();
}

void WaveformWidget::resizeGL(int w, int h) {
    // w and h are in pixels of the OpenGL window's framebuffer, so they must be
    // converted with the device pixel ratio of that window. It can differ from
    // the one of this widget, e.g. with fractional scaling on Wayland.
    const qreal framebufferDevicePixelRatio = getOpenGLWindow()
            ? getOpenGLWindow()->devicePixelRatio()
            : devicePixelRatioF();
    w = static_cast<int>(std::lround(static_cast<qreal>(w) / framebufferDevicePixelRatio));
    h = static_cast<int>(std::lround(static_cast<qreal>(h) / framebufferDevicePixelRatio));

    // Many allshader components relies on WaveformWidgetRenderer::getWidth and
    // WaveformWidgetRenderer::getHeight to update their rendering stack, so we
    // must resize the renderer first, before updating the rendergraph
    WaveformWidgetRenderer::resizeRenderer(
            w, h, static_cast<float>(framebufferDevicePixelRatio));
    m_pEngine->resize(w, h);
}

void WaveformWidget::paintEvent(QPaintEvent*) {
}

void WaveformWidget::wheelEvent(QWheelEvent* pEvent) {
    QApplication::sendEvent(parentWidget(), pEvent);
    pEvent->accept();
}

void WaveformWidget::leaveEvent(QEvent* pEvent) {
    QApplication::sendEvent(parentWidget(), pEvent);
    pEvent->accept();
}

/* static */
WaveformWidgetVars WaveformWidget::vars() {
    WaveformWidgetVars result;
    result.m_useGL = true;
    result.m_useGLES = true;
    result.m_useGLSL = true;
    result.m_category = WaveformWidgetCategory::AllShader;
    return result;
}

} // namespace allshader
