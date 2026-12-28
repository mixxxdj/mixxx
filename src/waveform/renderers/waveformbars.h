#pragma once

#include <QColor>
#include <optional>

#include "track/beats.h"
#include "track/cue.h"
#include "track/track.h"
#include "waveform/waveformwidgetfactory.h"

/// Shared by the beat grid renderers
namespace waveformbars {

inline const QColor kDownbeatColor(255, 48, 48);
constexpr float kOtherBeatsOpacity = 0.5f;

/// Returns the position of the beat within its bar, 0 is the downbeat, or
/// `nullopt` if bars are disabled or it is unknown where they start.
inline std::optional<int> beatInBar(const Track& track,
        const mixxx::Beats& beats,
        const mixxx::Beats::ConstIterator& it) {
    if (!WaveformWidgetFactory::isCreated() ||
            !WaveformWidgetFactory::instance()->getShowBars()) {
        return std::nullopt;
    }
    mixxx::audio::FramePos introStart;
    if (!beats.hasDownbeat()) {
        const CuePointer pIntroCue = track.findCueByType(mixxx::CueType::Intro);
        if (pIntroCue) {
            introStart = pIntroCue->getPosition();
        }
    }
    return beats.beatInBar(it, introStart);
}

} // namespace waveformbars
