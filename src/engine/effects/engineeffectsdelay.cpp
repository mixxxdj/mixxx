#include "engine/effects/engineeffectsdelay.h"

#include <utility>

#include "moc_engineeffectsdelay.cpp"
#include "util/sample.h"
#include "util/span.h"

EngineEffectsDelay::EngineEffectsDelay()
        : m_currentDelaySamples(0),
          m_prevDelaySamples(0),
          m_crossfadeBuffer(kMaxEngineSamples),
          m_delayBuffer(kDelayBufferSize) {
}

void EngineEffectsDelay::process(CSAMPLE* pInOut,
        const std::size_t bufferSize) {
    VERIFY_OR_DEBUG_ASSERT(bufferSize <= kMaxEngineSamples) {
        return;
    }

    const auto buffer = mixxx::spanutil::spanFromPtrLen(pInOut, bufferSize);

    m_delayBuffer.write(buffer);

    const SINT prevDelaySamples = std::exchange(m_prevDelaySamples, m_currentDelaySamples);

    // Without a delay, the buffer already contains the wanted signal. Don't read
    // it back, because RingDelayBuffer fades in the first chunk.
    if (prevDelaySamples != 0) {
        m_delayBuffer.read(buffer, prevDelaySamples);
    }

    if (prevDelaySamples == m_currentDelaySamples) {
        return;
    }

    const auto crossfadeIn = m_crossfadeBuffer.span().first(bufferSize);
    m_delayBuffer.read(crossfadeIn, m_currentDelaySamples);
    SampleUtil::linearCrossfadeBuffersOut(
            pInOut,
            crossfadeIn.data(),
            static_cast<SINT>(bufferSize),
            mixxx::kEngineChannelOutputCount);
}
