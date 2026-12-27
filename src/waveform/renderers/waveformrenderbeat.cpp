#include "waveform/renderers/waveformrenderbeat.h"

#include <QPainter>

#include "track/track.h"
#include "util/painterscope.h"
#include "waveform/renderers/waveformbars.h"
#include "waveform/renderers/waveformwidgetrenderer.h"
#include "widget/wskincolor.h"

class QPaintEvent;

WaveformRenderBeat::WaveformRenderBeat(WaveformWidgetRenderer* waveformWidgetRenderer)
        : WaveformRendererAbstract(waveformWidgetRenderer) {
    m_beats.resize(128);
}

WaveformRenderBeat::~WaveformRenderBeat() {
}

void WaveformRenderBeat::setup(const QDomNode& node, const SkinContext& context) {
    m_beatColor = QColor(context.selectString(node, "BeatColor"));
    m_beatColor = WSkinColor::getCorrectColor(m_beatColor).toRgb();
}

void WaveformRenderBeat::draw(QPainter* painter, QPaintEvent* /*event*/) {
    TrackPointer pTrackInfo = m_pWaveformRenderer->getTrackInfo();

    if (!pTrackInfo) {
        return;
    }

    mixxx::BeatsPointer trackBeats = pTrackInfo->getBeats();
    if (!trackBeats) {
        return;
    }

    int alpha = m_pWaveformRenderer->getBeatGridAlpha();
    if (alpha == 0) {
        return;
    }
#ifdef MIXXX_USE_QOPENGL
    // Using alpha transparency with drawLines causes a graphical issue when
    // drawing with QPainter on the QOpenGLWindow: instead of individual lines
    // a large rectangle encompassing all beatlines is drawn.
    m_beatColor.setAlphaF(1.f);
#else
    m_beatColor.setAlphaF(alpha/100.0);
#endif

    const double trackSamples = m_pWaveformRenderer->getTrackSamples();
    if (trackSamples <= 0) {
        return;
    }

    const qreal devicePixelRatio = m_pWaveformRenderer->getDevicePixelRatio();

    const double firstDisplayedPosition =
            m_pWaveformRenderer->getFirstDisplayedPosition();
    const double lastDisplayedPosition =
            m_pWaveformRenderer->getLastDisplayedPosition();

    // qDebug() << "trackSamples" << trackSamples
    //          << "firstDisplayedPosition" << firstDisplayedPosition
    //          << "lastDisplayedPosition" << lastDisplayedPosition;

    const auto startPosition = mixxx::audio::FramePos::fromEngineSamplePos(
            firstDisplayedPosition * trackSamples);
    const auto endPosition = mixxx::audio::FramePos::fromEngineSamplePos(
            lastDisplayedPosition * trackSamples);
    auto it = trackBeats->iteratorFrom(startPosition);

    // if no beat do not waste time saving/restoring painter
    if (it == trackBeats->cend() || *it > endPosition) {
        return;
    }

    PainterScope PainterScope(painter);

    painter->setRenderHint(QPainter::Antialiasing);

    const std::optional<int> firstBeatInBar =
            waveformbars::beatInBar(*pTrackInfo, *trackBeats, it);
    const bool showBars = firstBeatInBar.has_value();
    int beatInBar = firstBeatInBar.value_or(0);

    QColor beatColor = m_beatColor;
    if (showBars) {
#ifdef MIXXX_USE_QOPENGL
        // No alpha transparency, see above
        beatColor = beatColor.darker(static_cast<int>(100 / waveformbars::kOtherBeatsOpacity));
#else
        beatColor.setAlphaF(beatColor.alphaF() * waveformbars::kOtherBeatsOpacity);
#endif
    }

    QPen beatPen(beatColor);
    beatPen.setWidthF(std::max(1.0, scaleFactor()));
    painter->setPen(beatPen);

    const Qt::Orientation orientation = m_pWaveformRenderer->getOrientation();
    const float rendererWidth = m_pWaveformRenderer->getWidth();
    const float rendererHeight = m_pWaveformRenderer->getHeight();

    int beatCount = 0;

    m_downbeats.clear();

    for (; it != trackBeats->cend() && *it <= endPosition;
            ++it, beatInBar = (beatInBar + 1) % mixxx::Beats::kBeatsPerBar) {
        double beatPosition = it->toEngineSamplePos();
        double xBeatPoint =
                m_pWaveformRenderer->transformSamplePositionInRendererWorld(beatPosition);

        xBeatPoint = qRound(xBeatPoint * devicePixelRatio) / devicePixelRatio;

        if (showBars && beatInBar == 0) {
            m_downbeats.append(orientation == Qt::Horizontal
                            ? QLineF(xBeatPoint, 0.0, xBeatPoint, rendererHeight)
                            : QLineF(0.0, xBeatPoint, rendererWidth, xBeatPoint));
            continue;
        }

        // If we don't have enough space, double the size.
        if (beatCount >= m_beats.size()) {
            m_beats.resize(m_beats.size() * 2);
        }

        if (orientation == Qt::Horizontal) {
            m_beats[beatCount++].setLine(xBeatPoint, 0.0f, xBeatPoint, rendererHeight);
        } else {
            m_beats[beatCount++].setLine(0.0f, xBeatPoint, rendererWidth, xBeatPoint);
        }
    }

    // Make sure to use constData to prevent detaches!
    painter->drawLines(m_beats.constData(), beatCount);

    if (!m_downbeats.isEmpty()) {
        QColor downbeatColor = waveformbars::kDownbeatColor;
        downbeatColor.setAlphaF(m_beatColor.alphaF());
        painter->setPen(QPen(downbeatColor, 2 * beatPen.widthF()));
        painter->drawLines(m_downbeats.constData(), static_cast<int>(m_downbeats.size()));
    }
}
