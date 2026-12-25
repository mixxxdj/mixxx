#include "waveform/renderers/allshader/waveformrendermark.h"

#include <QPainterPath>
#include <algorithm>
#include <cmath>
#include <limits>

#include "engine/engine.h"
#include "moc_waveformrendermark.cpp"
#include "qglobal.h"
#include "rendergraph/context.h"
#include "rendergraph/geometry.h"
#include "rendergraph/geometrynode.h"
#include "rendergraph/material/rgbamaterial.h"
#include "rendergraph/material/texturematerial.h"
#include "rendergraph/texture.h"
#include "rendergraph/vertexupdaters/rgbavertexupdater.h"
#include "rendergraph/vertexupdaters/texturedvertexupdater.h"
#include "track/track.h"
#include "util/assert.h"
#include "util/roundtopixel.h"
#include "waveform/renderers/allshader/digitsrenderer.h"
#include "waveform/renderers/waveformwidgetrenderer.h"
#include "waveform/waveform.h"
#include "waveform/waveformwidgetfactory.h"

using namespace rendergraph;

// On the use of QPainter:
//
// The renderers in this folder are optimized to use GLSL shaders and refrain
// from using QPainter on the QOpenGLWindow, which causes degredated performance.
//
// This renderer does use QPainter (indirectly, in WaveformMark::generateImage), but
// only to draw on a QImage. This is only done once when needed and the images are
// then used as textures to be drawn with a GLSL shader.

namespace {

const double kDefaultNextMarkPosition = std::numeric_limits<double>::max();

class WaveformMarkNode : public rendergraph::GeometryNode {
  public:
    WaveformMark* m_pOwner{};
    bool m_isEndMark{false};

    WaveformMarkNode(WaveformMark* pOwner,
            bool isEndMark,
            rendergraph::Context* pContext,
            const QImage& image)
            : m_pOwner(pOwner),
              m_isEndMark(isEndMark) {
        initForRectangles<TextureMaterial>(1);
        updateTexture(pContext, image);
    }
    void updateTexture(rendergraph::Context* pContext, const QImage& image) {
        dynamic_cast<TextureMaterial&>(material())
                .setTexture(std::make_unique<Texture>(pContext, image));
        m_textureWidth = image.width();
        m_textureHeight = image.height();
        markDirtyMaterial();
    }
    void update(float x,
            int numBoxes,
            float boxBreadth,
            float yOffset,
            int labelBoxIdx,
            qreal devicePixelRatio) {
#ifdef MIXXX_DEBUG_ASSERTIONS_ENABLED
        // x and yOffset were already rounded to a pixel by the caller, so
        // rounding them again must not change them, apart from float rounding
        // noise (especially with /fp:fast). The noise grows with the value.
        const float epsilon = 2.f * std::numeric_limits<float>::epsilon();
        auto roundToPixel = createFunctionRoundToPixel(static_cast<float>(devicePixelRatio));
        DEBUG_ASSERT(std::abs(x - roundToPixel(x)) <= epsilon * std::abs(x));
        DEBUG_ASSERT(std::abs(yOffset - roundToPixel(yOffset)) <= epsilon * std::abs(yOffset));
#endif
        const float logicalTextureWidth = m_textureWidth / static_cast<float>(devicePixelRatio);
        const float logicalTextureHeight = m_textureHeight / static_cast<float>(devicePixelRatio);
        const int numVerticesPerRectangle = 6;
        geometry().allocate(numVerticesPerRectangle * numBoxes);
        TexturedVertexUpdater vertexUpdater{
                geometry().vertexDataAs<Geometry::TexturedPoint2D>()};
        // End mark images have the line centered, see WaveformMark::performImageGeneration
        const float linePosition = m_isEndMark
                ? m_textureWidth / static_cast<float>(devicePixelRatio) / 2.f
                : m_pOwner->m_linePosition;
        const float u1 = (linePosition - 1.5f) / logicalTextureWidth;
        const float u2 = (linePosition + 1.5f) / logicalTextureWidth;
        const float vLine = (labelBoxIdx == 0) ? 0.9f : 0.1f;
        for (int boxIdx = 0; boxIdx < numBoxes; ++boxIdx) {
            const float y = boxIdx * boxBreadth + yOffset;
            if (boxIdx == labelBoxIdx) {
                vertexUpdater.addRectangle(
                        {x, y},
                        {x + logicalTextureWidth, y + logicalTextureHeight},
                        {0.f, 0.f},
                        {1.f, 1.f});
            } else {
                const float lineX = x + linePosition;
                vertexUpdater.addRectangle({lineX - 1.5f, y},
                        {lineX + 1.5f, y + logicalTextureHeight},
                        {u1, vLine},
                        {u2, vLine});
            }
        }
        markDirtyGeometry();
    }
    float textureWidth() const {
        return m_textureWidth;
    }
    float textureHeight() const {
        return m_textureHeight;
    }

    void setAlpha(float alpha) {
        material().setUniform(1, alpha);
    }

  public:
    float m_textureWidth{};
    float m_textureHeight{};
};

class WaveformMarkNodeGraphics : public WaveformMark::Graphics {
  public:
    WaveformMarkNodeGraphics(WaveformMark* pOwner,
            bool isEndMark,
            rendergraph::Context* pContext,
            const QImage& image)
            : m_pNode(std::make_unique<WaveformMarkNode>(
                      pOwner, isEndMark, pContext, image)) {
    }
    void updateTexture(rendergraph::Context* pContext, const QImage& image) {
        waveformMarkNode()->updateTexture(pContext, image);
    }
    void update(float x,
            int numBoxes,
            float boxBreadth,
            float yOffset,
            int labelBoxIdx,
            qreal devicePixelRatio) {
        waveformMarkNode()->update(x, numBoxes, boxBreadth, yOffset, labelBoxIdx, devicePixelRatio);
    }
    float textureWidth() const {
        return waveformMarkNode()->textureWidth();
    }
    float textureHeight() const {
        return waveformMarkNode()->textureHeight();
    }
    void setAlpha(float alpha) {
        waveformMarkNode()->setAlpha(alpha);
    }
    void attachNode(std::unique_ptr<rendergraph::BaseNode> pNode) {
        DEBUG_ASSERT(!m_pNode);
        m_pNode = std::move(pNode);
    }
    std::unique_ptr<rendergraph::BaseNode> detachNode() {
        return std::move(m_pNode);
    }

  private:
    WaveformMarkNode* waveformMarkNode() const {
        DEBUG_ASSERT(m_pNode);
        return static_cast<WaveformMarkNode*>(m_pNode.get());
    }

    std::unique_ptr<rendergraph::BaseNode> m_pNode;
};

constexpr float kPlayPosWidth{11.f};
constexpr float kPlayPosOffset{-(kPlayPosWidth - 1.f) / 2.f};

QString timeSecToString(double timeSec) {
    int hundredths = std::lround(timeSec * 100.0);
    int seconds = hundredths / 100;
    hundredths -= seconds * 100;
    int minutes = seconds / 60;
    seconds -= minutes * 60;

    return QString::asprintf("%d:%02d.%02d", minutes, seconds, hundredths);
}

} // namespace

// Both allshader::WaveformRenderMark and the non-GL ::WaveformRenderMark derive
// from WaveformRenderMarkBase. The base-class takes care of updating the marks
// when needed and flagging them when their image needs to be updated (resizing,
// cue changes, position changes)
//
// While in the case of ::WaveformRenderMark those images can be updated immediately,
// in the case of allshader::WaveformRenderMark we need to do that when we have an
// openGL context, as we create new textures.
//
// The boolean argument for the WaveformRenderMarkBase constructor indicates
// that updateMarkImages should not be called immediately.

allshader::WaveformRenderMark::WaveformRenderMark(
        WaveformWidgetRenderer* waveformWidget,
        ::WaveformRendererAbstract::PositionSource type)
        : ::WaveformRenderMarkBase(waveformWidget, false),
          m_beatsUntilMark(0),
          m_timeUntilMark(0.0),
          m_currentBeatPosition(0.0),
          m_nextBeatPosition(0.0),
          m_isSlipRenderer(type == ::WaveformRendererAbstract::Slip),
          m_playPosHeight(0.f),
          m_playPosDevicePixelRatio(0.0),
          m_untilMarkShowBeats{false},
          m_untilMarkShowTime(false),
          m_untilMarkAlign(Qt::AlignVCenter),
          m_untilMarkTextSize(0),
          m_untilMarkTextHeightLimit(0.0),
          m_defaultNextMarkPosition(kDefaultNextMarkPosition) {
    {
        auto pNode = std::make_unique<Node>();
        m_pRangeNodesParent = pNode.get();
        appendChildNode(std::move(pNode));
    }

    {
        auto pNode = std::make_unique<Node>();
        m_pMarkNodesParent = pNode.get();
        appendChildNode(std::move(pNode));
    }

    {
        auto pNode = std::make_unique<DigitsRenderNode>();
        m_pDigitsRenderNode = pNode.get();
        appendChildNode(std::move(pNode));
    }

    {
        auto pNode = std::make_unique<GeometryNode>();
        m_pPlayPosNode = pNode.get();
        m_pPlayPosNode->initForRectangles<TextureMaterial>(1);
        appendChildNode(std::move(pNode));
    }
#ifndef __SCENEGRAPH__
    auto* pWaveformWidgetFactory = WaveformWidgetFactory::instance();
    connect(pWaveformWidgetFactory,
            &WaveformWidgetFactory::untilMarkShowBeatsChanged,
            this,
            &WaveformRenderMark::setUntilMarkShowBeats);
    connect(pWaveformWidgetFactory,
            &WaveformWidgetFactory::untilMarkShowTimeChanged,
            this,
            &WaveformRenderMark::setUntilMarkShowTime);
    connect(pWaveformWidgetFactory,
            &WaveformWidgetFactory::untilMarkAlignChanged,
            this,
            &WaveformRenderMark::setUntilMarkAlign);
    connect(pWaveformWidgetFactory,
            &WaveformWidgetFactory::untilMarkTextPointSizeChanged,
            this,
            &WaveformRenderMark::setUntilMarkTextSize);
    connect(pWaveformWidgetFactory,
            &WaveformWidgetFactory::untilMarkTextHeightLimitChanged,
            this,
            &WaveformRenderMark::setUntilMarkTextHeightLimit);
#endif
}

void allshader::WaveformRenderMark::draw(QPainter*, QPaintEvent*) {
    DEBUG_ASSERT(false);
}

void allshader::WaveformRenderMark::setup(const QDomNode& node, const SkinContext& context) {
    ::WaveformRenderMarkBase::setup(node, context);
    auto* pWaveformWidgetFactory = WaveformWidgetFactory::instance();

    m_untilMarkShowBeats = pWaveformWidgetFactory->getUntilMarkShowBeats();
    m_untilMarkShowTime = pWaveformWidgetFactory->getUntilMarkShowTime();
    m_untilMarkAlign = pWaveformWidgetFactory->getUntilMarkAlign();

    m_untilMarkTextSize =
            pWaveformWidgetFactory->getUntilMarkTextPointSize();
    m_untilMarkTextHeightLimit =
            pWaveformWidgetFactory
                    ->getUntilMarkTextHeightLimit(); // proportion of waveform
                                                     // height

    m_playMarkerForegroundColor = m_pWaveformRenderer->getWaveformSignalColors()->getPlayPosColor();
    m_playMarkerBackgroundColor = m_pWaveformRenderer->getWaveformSignalColors()->getBgColor();
}

bool allshader::WaveformRenderMark::init() {
    if (!m_pWaveformRenderer->getGroup().isEmpty()) {
        m_pTimeRemainingControl = std::make_unique<ControlProxy>(
                m_pWaveformRenderer->getGroup(), "time_remaining");
    } else {
        m_pTimeRemainingControl.reset();
    }
    ::WaveformRenderMarkBase::init();
    return true;
}

void allshader::WaveformRenderMark::updateRangeNode(GeometryNode* pNode,
        const QRectF& rect,
        int numBoxes,
        float boxBreadth,
        float yOffset,
        QColor color) {
    // draw a gradient towards transparency at the upper and lower 25% of the waveform view

    const float qh = static_cast<float>(std::floor(rect.height() * 0.25));
    const float posx1 = static_cast<float>(rect.x());
    const float posx2 = static_cast<float>(rect.x() + rect.width());

    float r, g, b, a;
    color.getRgbF(&r, &g, &b, &a);

    const int numVerticesPerRectangle = 6;
    pNode->geometry().allocate(numVerticesPerRectangle * 2 * numBoxes);
    RGBAVertexUpdater vertexUpdater{pNode->geometry().vertexDataAs<Geometry::RGBAColoredPoint2D>()};
    for (int boxIdx = 0; boxIdx < numBoxes; ++boxIdx) {
        const float posy1 = boxIdx * boxBreadth + yOffset;
        const float posy2 = posy1 + qh;
        const float posy3 = posy1 + static_cast<float>(rect.height()) - qh;
        const float posy4 = posy1 + static_cast<float>(rect.height());

        vertexUpdater.addRectangleVGradient(
                {posx1, posy1}, {posx2, posy2}, {r, g, b, a}, {r, g, b, 0.f});
        vertexUpdater.addRectangleVGradient(
                {posx1, posy4}, {posx2, posy3}, {r, g, b, a}, {r, g, b, 0.f});
    }
    pNode->markDirtyGeometry();
    pNode->markDirtyMaterial();
}

bool allshader::WaveformRenderMark::isSubtreeBlocked() const {
    return m_isSlipRenderer && !m_pWaveformRenderer->isSlipActive();
}

void allshader::WaveformRenderMark::update() {
    if (isSubtreeBlocked()) {
        return;
    }

    m_marks.updateSafe();

    // For each WaveformMark we create a GeometryNode with Texture
    // (in updateMarkImage). Of these GeometryNodes, we append the
    // the ones that need to be shown on screen as children to
    // m_pMarkNodesParent (transferring ownership).
    //
    // At the beginning of a new frame, we remove all the child nodes
    // from m_pMarkNodesParent and store each with their mark
    // (transferring ownership). Later in this function we move the
    // visible nodes back to m_pMarkNodesParent children.
    while (auto* pChild = m_pMarkNodesParent->firstChild()) {
        auto pNode = m_pMarkNodesParent->detachChildNode(pChild);
        WaveformMarkNode* pWaveformMarkNode = static_cast<WaveformMarkNode*>(pNode.get());
        // Determine its WaveformMark
        auto* pMark = pWaveformMarkNode->m_pOwner;
        auto* pGraphics = static_cast<WaveformMarkNodeGraphics*>(
                pWaveformMarkNode->m_isEndMark ? pMark->m_pEndGraphics.get()
                                               : pMark->m_pGraphics.get());
        // Store the nodes with the WaveformMark
        pGraphics->attachNode(std::move(pNode));
    }

    auto positionType = m_isSlipRenderer ? ::WaveformRendererAbstract::Slip
                                         : ::WaveformRendererAbstract::Play;
    bool slipActive = m_pWaveformRenderer->isSlipActive();

#ifdef __STEM__
    const TrackPointer trackInfo = m_pWaveformRenderer->getTrackInfo();
    const bool isStemTrack = trackInfo && trackInfo->hasStem() &&
            trackInfo->getWaveform() && trackInfo->getWaveform()->hasStem();
    const bool splitStemTracks = isStemTrack &&
            WaveformWidgetFactory::instance()->isStemSplitTracks();
#else
    constexpr bool splitStemTracks = false;
#endif

    const float breadth = m_pWaveformRenderer->getBreadth();
    const int numBoxes = (splitStemTracks && slipActive) ? mixxx::kMaxSupportedStems : 1;
    const float boxBreadth = breadth / static_cast<float>(numBoxes);
    const float markBreadth = slipActive ? (boxBreadth / 2.f) : boxBreadth;
    const float yOffset = !m_isSlipRenderer && slipActive
            ? (boxBreadth / 2.f)
            : 0.f;
    const int labelBoxIdx = m_isSlipRenderer ? 0 : numBoxes - 1;

    const qreal devicePixelRatio = m_pWaveformRenderer->getDevicePixelRatio();
    QList<WaveformWidgetRenderer::WaveformMarkOnScreen> marksOnScreen;

    auto roundToPixel = createFunctionRoundToPixel(devicePixelRatio);
    auto roundToFloatPixel = createFunctionRoundToPixel(static_cast<float>(devicePixelRatio));

    for (const auto& pMark : std::as_const(m_marks)) {
        pMark->setBreadth(markBreadth);
    }

    updatePlayPosMarkTexture(m_pWaveformRenderer->getContext());

    // Generate initial node or update its texture if needed for each of
    // the WaveformMarks (in which case updateMarkImage is called)
    // (Will create textures so requires OpenGL context)
    updateMarkImages();

    const double playPosition = m_pWaveformRenderer->getTruePosSample(positionType);
    double nextMarkPosition = m_defaultNextMarkPosition;

    GeometryNode* pRangeChild = static_cast<GeometryNode*>(m_pRangeNodesParent->firstChild());

    for (const auto& pMark : std::as_const(m_marks)) {
        if (!pMark->isValid()) {
            continue;
        }

        const double samplePosition = pMark->getSamplePosition();

        if (samplePosition == Cue::kNoPosition) {
            continue;
        }

        auto* pMarkGraphics = pMark->m_pGraphics.get();
        auto* pMarkNodeGraphics = static_cast<WaveformMarkNodeGraphics*>(pMarkGraphics);
        if (!pMarkNodeGraphics) { // is this even possible?
            continue;
        }

        const float currentMarkPos = static_cast<float>(
                m_pWaveformRenderer->transformSamplePositionInRendererWorld(
                        samplePosition, positionType));
        auto* pMarkEndGraphics = pMark->m_pEndGraphics.get();
        auto* pMarkEndNodeGraphics = static_cast<WaveformMarkNodeGraphics*>(pMarkEndGraphics);
        VERIFY_OR_DEBUG_ASSERT(pMarkEndNodeGraphics) {
            continue;
        }

        if (pMark->isShowUntilNext() &&
                samplePosition >= playPosition + 1.0 &&
                samplePosition < nextMarkPosition) {
            nextMarkPosition = samplePosition;
        }
        const double sampleEndPosition = pMark->getSampleEndPosition();

        const float markWidth = pMarkNodeGraphics->textureWidth() /
                static_cast<float>(devicePixelRatio);
        const float drawOffset = currentMarkPos + pMark->getOffset();

        bool visible = false;
        // Check if the current point needs to be displayed.
        if (drawOffset > -markWidth &&
                drawOffset < m_pWaveformRenderer->getLength()) {
            pMarkNodeGraphics->update(
                    roundToFloatPixel(drawOffset),
                    numBoxes,
                    boxBreadth,
                    roundToFloatPixel(yOffset),
                    labelBoxIdx,
                    devicePixelRatio);

            // transfer back to m_pMarkNodesParent children, for rendering
            m_pMarkNodesParent->appendChildNode(pMarkNodeGraphics->detachNode());

            visible = true;
        }

        // Check if the range needs to be displayed.
        if (samplePosition != sampleEndPosition && sampleEndPosition != Cue::kNoPosition) {
            const float currentMarkEndPos = static_cast<float>(
                    m_pWaveformRenderer->transformSamplePositionInRendererWorld(
                            sampleEndPosition, positionType));

            if (visible || currentMarkEndPos > 0.f) {
                if (pMark->isLoop()) {
                    // Reuse, or create new when needed
                    if (!pRangeChild) {
                        auto pNode = std::make_unique<GeometryNode>();
                        pNode->initForRectangles<RGBAMaterial>(2 * numBoxes);
                        pRangeChild = pNode.get();
                        m_pRangeNodesParent->appendChildNode(std::move(pNode));
                    }

                    QColor color = pMark->fillColor();
                    color.setAlphaF(0.4f);
                    updateRangeNode(pRangeChild,
                            QRectF(QPointF(roundToPixel(currentMarkPos), 0.f),
                                    QPointF(roundToPixel(currentMarkEndPos),
                                            roundToPixel(markBreadth))),
                            numBoxes,
                            boxBreadth,
                            roundToFloatPixel(yOffset),
                            color);
                    pRangeChild = static_cast<GeometryNode*>(pRangeChild->nextSibling());
                } else {
                    pMarkEndNodeGraphics->update(
                            roundToFloatPixel(currentMarkEndPos - markWidth / 2.f),
                            numBoxes,
                            boxBreadth,
                            roundToFloatPixel(yOffset),
                            labelBoxIdx,
                            devicePixelRatio);
                    pMarkEndNodeGraphics->setAlpha(static_cast<float>(pMark->opacity()));
                    // transfer back to m_pMarkNodesParent children, for rendering
                    m_pMarkNodesParent->appendChildNode(pMarkEndNodeGraphics->detachNode());
                }
                visible = true;
            }
        }

        if (visible) {
            marksOnScreen.append(
                    WaveformWidgetRenderer::WaveformMarkOnScreen{
                            pMark, static_cast<int>(drawOffset)});
        }
    }

    const bool hasWaveform = !m_pWaveformRenderer->getWaveform().isNull();
    if (hasWaveform && nextMarkPosition == kDefaultNextMarkPosition) {
        const double trackSamples = m_pWaveformRenderer->getTrackSamples();
        if (trackSamples > playPosition) {
            nextMarkPosition = trackSamples;
        }
    }

    // Remove unused nodes
    while (pRangeChild) {
        auto* pNextChild = static_cast<GeometryNode*>(pRangeChild->nextSibling());
        auto pNode = m_pRangeNodesParent->detachChildNode(pRangeChild);
        pRangeChild = pNextChild;
    }

    m_pWaveformRenderer->setMarkPositions(marksOnScreen);

    const float playMarkerPos = static_cast<float>(m_pWaveformRenderer->getPlayMarkerPosition() *
            m_pWaveformRenderer->getLength());
    if (m_lastPlayMarkerPos != playMarkerPos) {
        const float drawOffset = roundToFloatPixel(playMarkerPos + kPlayPosOffset);
        TexturedVertexUpdater vertexUpdater{
                m_pPlayPosNode->geometry()
                        .vertexDataAs<Geometry::TexturedPoint2D>()};
        vertexUpdater.addRectangle({drawOffset, 0.f},
                {drawOffset + kPlayPosWidth, static_cast<float>(m_pWaveformRenderer->getBreadth())},
                {0.f, 0.f},
                {1.f, 1.f});
        m_pPlayPosNode->markDirtyGeometry();
        m_lastPlayMarkerPos = playMarkerPos;
    }

    if (hasWaveform && (m_untilMarkShowBeats || m_untilMarkShowTime)) {
        updateUntilMark(playPosition, nextMarkPosition);
        updateDigitsNodeForUntilMark(roundToFloatPixel(playMarkerPos + 20.f));
    } else {
        m_pDigitsRenderNode->clear();
    }
}

void allshader::WaveformRenderMark::setDefaultNextMarkPosition(double nextMarkPosition) {
    m_defaultNextMarkPosition = nextMarkPosition >= 0 ? nextMarkPosition : kDefaultNextMarkPosition;
}

void allshader::WaveformRenderMark::updateDigitsNodeForUntilMark(float x) {
    const auto untilMarkMaxHeightForText = getMaxHeightForText(m_untilMarkTextHeightLimit);

    m_pDigitsRenderNode->updateTexture(m_pWaveformRenderer->getContext(),
            m_untilMarkTextSize,
            untilMarkMaxHeightForText,
            m_pWaveformRenderer->getDevicePixelRatio());

    const QString beatsUntilMark =
            m_untilMarkShowBeats && m_beatsUntilMark > 0
            ? QString::number(m_beatsUntilMark)
            : QString{};
    const QString timeUntilMark =
            m_untilMarkShowTime && m_timeUntilMark > 0.0
            ? timeSecToString(m_timeUntilMark)
            : QString{};
    if (beatsUntilMark.isEmpty() && timeUntilMark.isEmpty()) {
        m_pDigitsRenderNode->clear();
        return;
    }
    const float ch = m_pDigitsRenderNode->height();

    float y = m_untilMarkAlign == Qt::AlignTop ? 0.f
            : m_untilMarkAlign == Qt::AlignBottom
            ? m_pWaveformRenderer->getBreadth() - ch
            : m_pWaveformRenderer->getBreadth() / 2.f;

    bool multiLine = m_untilMarkShowBeats && m_untilMarkShowTime &&
            ch * 2.f < untilMarkMaxHeightForText;

    if (multiLine) {
        if (m_untilMarkAlign != Qt::AlignTop) {
            y -= ch;
        }
    } else {
        if (m_untilMarkAlign != Qt::AlignTop && m_untilMarkAlign != Qt::AlignBottom) {
            // center
            y -= ch / 2.f;
        }
    }

    m_pDigitsRenderNode->update(
            x,
            y,
            multiLine,
            beatsUntilMark,
            timeUntilMark);
}

// Generate the texture used to draw the play position marker.
// Note that in the legacy waveform widgets this is drawn directly
// in the WaveformWidgetRenderer itself. Doing it here is cleaner.
void allshader::WaveformRenderMark::updatePlayPosMarkTexture(rendergraph::Context* pContext) {
    float imgWidth;
    float imgHeight;

    const float height = m_pWaveformRenderer->getBreadth();
    const qreal devicePixelRatio = m_pWaveformRenderer->getDevicePixelRatio();

    if (!m_playPosColorsDirty && height == m_playPosHeight &&
            devicePixelRatio == m_playPosDevicePixelRatio) {
        return;
    }
    m_playPosHeight = height;
    m_playPosDevicePixelRatio = devicePixelRatio;

    const float lineX = 5.5f;

    imgWidth = kPlayPosWidth;
    imgHeight = height;

    const QSize size{static_cast<int>(std::lround(imgWidth * devicePixelRatio)),
            static_cast<int>(std::lround(imgHeight * devicePixelRatio))};

    if (size.width() <= 0 || size.height() <= 0) {
        return;
    }

    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    VERIFY_OR_DEBUG_ASSERT(!image.isNull()) {
        return;
    }
    image.setDevicePixelRatio(devicePixelRatio);
    image.fill(QColor(0, 0, 0, 0).rgba());

    // See comment on use of QPainter at top of file
    QPainter painter;

    painter.begin(&image);
    painter.setRenderHint(QPainter::Antialiasing);

    painter.setWorldMatrixEnabled(false);

    // draw dim outlines to increase playpos/waveform contrast
    painter.setPen(m_playMarkerBackgroundColor);
    painter.setOpacity(0.5);
    // lines next to playpos
    // Note: don't draw lines where they would overlap the triangles,
    // otherwise both translucent strokes add up to a darker tone.
    painter.drawLine(QLineF(lineX + 1.f, 4.f, lineX + 1.f, imgHeight));
    painter.drawLine(QLineF(lineX - 1.f, 4.f, lineX - 1.f, imgHeight));

    // triangle at top edge
    // Increase line/waveform contrast
    painter.setOpacity(0.8);
    {
        QPointF baseL = QPointF(lineX - 5.f, 0.f);
        QPointF baseR = QPointF(lineX + 5.f, 0.f);
        QPointF tip = QPointF(lineX, 5.f);
        drawTriangle(&painter, m_playMarkerBackgroundColor, baseL, baseR, tip);
    }
    // draw colored play position indicators
    painter.setPen(m_playMarkerForegroundColor);
    painter.setOpacity(1.0);
    // play position line
    painter.drawLine(QLineF(lineX, 0.f, lineX, imgHeight));
    // triangle at top edge
    {
        QPointF baseL = QPointF(lineX - 4.f, 0.f);
        QPointF baseR = QPointF(lineX + 4.f, 0.f);
        QPointF tip = QPointF(lineX, 4.f);
        drawTriangle(&painter, m_playMarkerForegroundColor, baseL, baseR, tip);
    }
    painter.end();

    dynamic_cast<TextureMaterial&>(m_pPlayPosNode->material())
            .setTexture(std::make_unique<Texture>(pContext, image));
    m_pPlayPosNode->markDirtyMaterial();
    m_playPosColorsDirty = false;
}

void allshader::WaveformRenderMark::drawTriangle(QPainter* painter,
        const QBrush& fillColor,
        QPointF baseL,
        QPointF baseR,
        QPointF tip) {
    QPainterPath triangle;
    painter->setPen(Qt::NoPen);
    triangle.moveTo(baseL);
    triangle.lineTo(tip);
    triangle.lineTo(baseR);
    triangle.closeSubpath();
    painter->fillPath(triangle, fillColor);
}

void allshader::WaveformRenderMark::updateMarkImage(WaveformMarkPointer pMark) {
    if (!pMark->m_pGraphics) {
        pMark->m_pGraphics =
                std::make_unique<WaveformMarkNodeGraphics>(pMark.get(),
                        false,
                        m_pWaveformRenderer->getContext(),
                        pMark->generateImage(
                                m_pWaveformRenderer->getDevicePixelRatio()));
    } else {
        auto* pGraphics = static_cast<WaveformMarkNodeGraphics*>(pMark->m_pGraphics.get());
        pGraphics->updateTexture(m_pWaveformRenderer->getContext(),
                pMark->generateImage(
                        m_pWaveformRenderer->getDevicePixelRatio()));
    }
}
void allshader::WaveformRenderMark::updateEndMarkImage(WaveformMarkPointer pMark) {
    if (!pMark->m_pEndGraphics) {
        pMark->m_pEndGraphics =
                std::make_unique<WaveformMarkNodeGraphics>(pMark.get(),
                        true,
                        m_pWaveformRenderer->getContext(),
                        pMark->generateEndImage(
                                m_pWaveformRenderer->getDevicePixelRatio()));
    } else {
        auto* pGraphics = static_cast<WaveformMarkNodeGraphics*>(pMark->m_pEndGraphics.get());
        pGraphics->updateTexture(m_pWaveformRenderer->getContext(),
                pMark->generateEndImage(
                        m_pWaveformRenderer->getDevicePixelRatio()));
    }
}

void allshader::WaveformRenderMark::updateUntilMark(
        double playPosition, double nextMarkPosition) {
    m_beatsUntilMark = 0;
    m_timeUntilMark = 0.0;
    if (nextMarkPosition == kDefaultNextMarkPosition) {
        return;
    }

    TrackPointer trackInfo = m_pWaveformRenderer->getTrackInfo();

    if (!trackInfo) {
        return;
    }

    const double endPosition = m_pWaveformRenderer->getTrackSamples();
    const double remainingSamples = nextMarkPosition - playPosition;
    const double remainingTrackSamples = endPosition - playPosition;
    const double remainingTime = m_pTimeRemainingControl
            ? m_pTimeRemainingControl->get()
            : 0.0;
    if (remainingTime > 0.0 && remainingTrackSamples > 0.0) {
        m_timeUntilMark = std::max(0.0,
                remainingTime * remainingSamples / remainingTrackSamples);
    } else if (trackInfo->getSampleRate() > 0) {
        const double remainingFrames =
                mixxx::audio::FramePos::fromEngineSamplePos(remainingSamples).value();
        m_timeUntilMark = std::max(
                0.0, remainingFrames / trackInfo->getSampleRate());
    }

    mixxx::BeatsPointer trackBeats = trackInfo->getBeats();
    if (!trackBeats) {
        return;
    }

    auto itA = trackBeats->iteratorFrom(
            mixxx::audio::FramePos::fromEngineSamplePos(playPosition));
    auto itB = trackBeats->iteratorFrom(
            mixxx::audio::FramePos::fromEngineSamplePos(nextMarkPosition));

    // itB is the beat at or after the nextMarkPosition.
    if (itB->toEngineSamplePos() > nextMarkPosition) {
        // if itB is after nextMarkPosition, the previous beat might be closer
        // and it the one we are interested in
        if (nextMarkPosition - (itB - 1)->toEngineSamplePos() <
                itB->toEngineSamplePos() - nextMarkPosition) {
            itB--;
        }
    }

    if (std::abs(itA->toEngineSamplePos() - playPosition) < 1) {
        m_currentBeatPosition = itA->toEngineSamplePos();
        m_beatsUntilMark = std::distance(itA, itB);
        itA++;
        m_nextBeatPosition = itA->toEngineSamplePos();
    } else {
        m_nextBeatPosition = itA->toEngineSamplePos();
        itA--;
        m_currentBeatPosition = itA->toEngineSamplePos();
        m_beatsUntilMark = std::distance(itA, itB);
    }
}

float allshader::WaveformRenderMark::getMaxHeightForText(float proportion) const {
    return std::roundf(m_pWaveformRenderer->getBreadth() * proportion);
}
