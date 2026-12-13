#include "engine/bufferscalers/enginebufferscalelinear.h"

#include <QtDebug>
#include <cmath>

#include "engine/readaheadmanager.h"
#include "moc_enginebufferscalelinear.cpp"
#include "util/assert.h"
#include "util/math.h"
#include "util/sample.h"

namespace {

// The playback rate is ramped linearly over one output buffer. Output frame i
// advances the track position by firstAdvance + i * advanceSlope track frames.
// The advance is a distance, so it is never negative, and the direction comes
// from the read rate. A ramp that changes direction is split at its zero
// crossing into one ramp per direction, see scaleBuffer().
struct RateRamp {
    double firstAdvance;
    double advanceSlope;
};

bool directionChanged(const double rate1, const double rate2) {
    return (rate1 * rate2 < 0);
}

void interpolateFrame(CSAMPLE* pOutput,
        const CSAMPLE* pFloorSample,
        const CSAMPLE* pCeilSample,
        const CSAMPLE_GAIN frac,
        const int chCount) {
    for (int chIdx = 0; chIdx < chCount; chIdx++) {
        pOutput[chIdx] = pFloorSample[chIdx] +
                frac * (pCeilSample[chIdx] - pFloorSample[chIdx]);
    }
}

// Returns the number of track frames that are consumed to fill outputFrames
// output frames with the given ramp.
// Output frame i advances the track position by (firstAdvance + i * advanceSlope),
// so the sum over all N = outputFrames output frames is the arithmetic series
//   N * firstAdvance + advanceSlope * (N - 1) * N / 2
double estimateFramesNeeded(const RateRamp& ramp, const SINT outputFrames) {
    double frames = (outputFrames - 1) / 2.0 * outputFrames;
    frames *= ramp.advanceSlope;
    frames += ramp.firstAdvance * outputFrames;
    return frames;
}

// Returns the ramp from oldRate to newRate over outputFrames output frames.
// The rates must not have opposite signs, since a ramp that changes direction
// is split into two ramps by scaleBuffer().
RateRamp makeRateRamp(const double oldRate,
        const double newRate,
        const SINT outputFrames) {
    const double firstAdvance = fabs(oldRate);
    const double advanceSlope =
            (fabs(newRate) - firstAdvance) / outputFrames;
    return {firstAdvance, advanceSlope};
}

} // namespace

EngineBufferScaleLinear::EngineBufferScaleLinear(ReadAheadManager *pReadAheadManager)
    : m_pReadAheadManager(pReadAheadManager),
      m_bufferInt(SampleUtil::alloc(kiLinearScaleReadAheadLength)),
      m_bufferIntSize(0),
      m_bClear(false),
      m_dRate(1.0),
      m_dOldRate(1.0),
      m_dCurrentFrame(0.0),
      m_dNextFrame(0.0) {
    onSignalChanged();
    SampleUtil::clear(m_bufferInt, kiLinearScaleReadAheadLength);
}

EngineBufferScaleLinear::~EngineBufferScaleLinear() {
    SampleUtil::free(m_bufferInt);
}

void EngineBufferScaleLinear::onSignalChanged() {
    // We only upscale the memory allocation to reduce the likelihood of
    // impacting the real-time thread. This way, on first load of a STEM (8
    // channels), we reallocate the right size and keep it allocated till the
    // scaler is destroyed.
    const auto channelCount = getOutputSignal().getChannelCount();

    if (m_floorSampleOld.size() < channelCount) {
        m_floorSampleOld = mixxx::SampleBuffer(channelCount);
    }

    if (m_floorSample.size() < channelCount) {
        m_floorSample = mixxx::SampleBuffer(channelCount);
    }

    if (m_ceilSample.size() < channelCount) {
        m_ceilSample = mixxx::SampleBuffer(channelCount);
    }
}

void EngineBufferScaleLinear::setScaleParameters(double baseRate,
        double* pTempoRatio,
        double*) {
    m_dOldRate = m_dRate;
    m_dRate = baseRate * *pTempoRatio;
}

void EngineBufferScaleLinear::clear() {
    m_bClear = true;
    // Clear out buffer and saved sample data
    m_bufferIntSize = 0;
    m_dNextFrame = 0;
    onSignalChanged();
}

// Determine if we're changing directions (scratching) and then perform
// a stretch
double EngineBufferScaleLinear::scaleBuffer(
        CSAMPLE* pOutputBuffer,
        SINT iOutputBufferSize) {
    if (iOutputBufferSize == 0) {
        return 0.0;
    }

    if (m_bClear) {
        m_dOldRate = m_dRate;  // If cleared, don't interpolate rate.
        m_bClear = false;
    }

    double rateOld = m_dOldRate; // Smoothly interpolate to new playback rate
    double rateNew = m_dRate;
    double framesRead = 0;

    if (directionChanged(rateNew, rateOld)) {
        // The rate ramps linearly from rateOld to rateNew over the buffer, so
        // output frame i advances by rateOld + i * rateStep. Play the frames
        // before the zero crossing in the old direction and the rest in the
        // new one, each with the advance it has on that ramp. This travels
        // exactly the distance of the ramp, which is what all other buffers
        // travel. Ramping each part to and from exactly zero instead would
        // round the zero crossing to a whole frame and make vinyl control
        // drift by a fraction of a frame with every direction change.
        const SINT bufferFrames = getOutputSignal().samples2frames(iOutputBufferSize);
        const double rateStep = (rateNew - rateOld) / bufferFrames;

        // The number of frames before the first one that has a zero advance
        // or one in the new direction. The rates have opposite signs, so the
        // crossing is
        // within (0, bufferFrames) and the old direction gets at least one
        // frame. The new direction may get none if rateNew is tiny.
        const SINT firstFramesOldDirection = math_clamp<SINT>(
                static_cast<SINT>(std::ceil(bufferFrames * rateOld / (rateOld - rateNew))),
                1,
                bufferFrames);
        const SINT firstSamples = getOutputSignal().frames2samples(firstFramesOldDirection);

        // Both parts together apply the whole ramp, so the next buffer
        // starts at rateNew
        m_dOldRate = rateNew;
        m_dRate = rateNew;

        framesRead += doScaleRamp(pOutputBuffer,
                firstSamples,
                rateOld,
                fabs(rateOld),
                -fabs(rateStep));

        // Always change the direction, even if the new direction gets no
        // frames in this buffer
        framesRead += doDirectionChange(rateNew);

        if (firstSamples < iOutputBufferSize) {
            const double secondStartRate = rateOld + firstFramesOldDirection * rateStep;
            framesRead += doScaleRamp(pOutputBuffer + firstSamples,
                    iOutputBufferSize - firstSamples,
                    rateNew,
                    fabs(secondStartRate),
                    fabs(rateStep));
        }
    } else {
        framesRead += doScale(pOutputBuffer, iOutputBufferSize);
    }

    return framesRead;
}

double EngineBufferScaleLinear::doDirectionChange(double rateNew) {
    double framesRead = 0;

    // reset m_floorSampleOld in a way as we were coming from
    // the other direction
    SINT iNextSample = getOutputSignal().frames2samples(static_cast<SINT>(ceil(m_dNextFrame)));
    int chCount = getOutputSignal().getChannelCount();

    if (iNextSample >= 0 && iNextSample + chCount <= m_bufferIntSize) {
        SampleUtil::copy(m_floorSampleOld.data(), &m_bufferInt[iNextSample], chCount);
    } else {
        // The next frame is not in the internal buffer. This happens when the
        // buffer has been consumed up to its last frame, or when it is empty
        // because the RAMAN had nothing to deliver. There is no sample to
        // continue from, so fall back to silence.
        SampleUtil::clear(m_floorSampleOld.data(), chCount);
    }

    framesRead += doRereadUnplayedFrames(rateNew);

    // force a buffer read, because the internal buffer holds samples that have
    // been read in the old direction. They cannot be reused for the new one.
    m_bufferIntSize = 0;

    // make sure the indexes stay correct for interpolation
    m_dCurrentFrame = 0.0 - (m_dCurrentFrame - floor(m_dCurrentFrame));
    m_dNextFrame = 1.0 - (m_dNextFrame - floor(m_dNextFrame));

    return framesRead;
}

// Called at a direction change, before the internal buffer is discarded.
// Reads the frames that were read ahead but not played again in the new
// direction, so RAMAN ends up back at the playback position. Returns how many
// frames to report as consumed, so the play position derived from the RAMAN
// read log stays on the audio instead of lagging behind with every reversal.
double EngineBufferScaleLinear::doRereadUnplayedFrames(double rate) {
    // Frames between the playback position and the end of the internal buffer
    const double unplayedFrames = math_max(
            static_cast<double>(getOutputSignal().samples2frames(m_bufferIntSize)) -
                    m_dNextFrame,
            0.0);

    const auto extraFrames = static_cast<SINT>(std::floor(unplayedFrames));
    if (extraFrames > 0) {
        m_pReadAheadManager->getNextSamples(rate,
                m_bufferInt,
                getOutputSignal().frames2samples(extraFrames),
                getOutputSignal().getChannelCount());
    }

    // Counted twice: once for reading them ahead, and once for playback
    // continuing the same distance back in the new direction
    return 2 * unplayedFrames;
}

SINT EngineBufferScaleLinear::doCopy(CSAMPLE* buf, SINT bufSize) {
    SINT samplesNeeded = bufSize;
    CSAMPLE* writeBuf = buf;

    // Use up what's left of the internal buffer.
    auto iNextFrame = static_cast<SINT>(ceil(m_dNextFrame));
    SINT iNextSample = math_max<SINT>(getOutputSignal().frames2samples(iNextFrame), 0);
    SINT readSize = math_min<SINT>(m_bufferIntSize - iNextSample, samplesNeeded);

    if (readSize > 0) {
        SampleUtil::copy(writeBuf, &m_bufferInt[iNextSample], readSize);
        samplesNeeded -= readSize;
        writeBuf += readSize;
    }

    // Protection against infinite read loops when (for example) we are
    // reading from a broken file.
    int readFailedCount = 0;

    // We need to repeatedly call the RAMAN because the RAMAN does not bend
    // over backwards to satisfy our request. It assumes you will continue
    // to call getNextSamples until you receive the number of samples you
    // wanted.
    while (samplesNeeded > 0) {
        readSize = m_pReadAheadManager->getNextSamples(m_dRate,
                writeBuf,
                samplesNeeded,
                getOutputSignal().getChannelCount());

        if (readSize == 0) {
            if (++readFailedCount > 1) {
                break;
            } else {
                continue;
            }
        }

        samplesNeeded -= readSize;
        writeBuf += readSize;
    }

    // Instead of counting how many samples we got from the internal buffer
    // and the RAMAN calls, just measure the difference between what we
    // requested and what we still need.
    SINT readSamples = bufSize - samplesNeeded;

    // Zero the remaining samples if we didn't fill them.
    SampleUtil::clear(writeBuf, samplesNeeded);

    // update our class members so next time we need to scale it's ok. we do
    // blow away the fractional sample position here
    m_bufferIntSize = 0; // force buffer read
    m_dNextFrame = 0;
    int chCount = getOutputSignal().getChannelCount();

    if (readSamples > chCount - 1) {
        SampleUtil::copy(m_floorSampleOld.data(), &buf[readSamples - chCount], chCount);
    }

    return readSamples;
}

void EngineBufferScaleLinear::doRefillBuffer(double rate,
        SINT* pUnscaledFramesNeeded,
        double* pStartFrame,
        SINT* pCurrentFrameFloor) {
    const int chCount = getOutputSignal().getChannelCount();
    SINT sampleCount = 0;

    do {
        SINT oldBufferFrames = getOutputSignal().samples2frames(m_bufferIntSize);

        if (*pUnscaledFramesNeeded == 0) {
            // protection against infinite loop
            // This may happen due to double precision issues
            ++(*pUnscaledFramesNeeded);
        }

        SINT samplesToRead = math_min<SINT>(
                kiLinearScaleReadAheadLength,
                getOutputSignal().frames2samples(*pUnscaledFramesNeeded));

        m_bufferIntSize = m_pReadAheadManager->getNextSamples(
                rate,
                m_bufferInt,
                samplesToRead,
                getOutputSignal().getChannelCount());
        // Note we may get 0 samples once if we just hit a loop trigger,
        // e.g. when reloop_toggle jumps back to loop_in, or when
        // moving a loop causes the play position to be moved along.

        *pUnscaledFramesNeeded -= getOutputSignal().samples2frames(m_bufferIntSize);

        // adapt the frames values that are still relative to the old buffer for the new one
        m_dCurrentFrame -= static_cast<double>(oldBufferFrames);
        *pStartFrame -= static_cast<double>(oldBufferFrames);
        *pCurrentFrameFloor -= oldBufferFrames;

        sampleCount = getOutputSignal().frames2samples(*pCurrentFrameFloor);
    } while (sampleCount + 2 * chCount - 1 >= m_bufferIntSize);
}

SINT EngineBufferScaleLinear::doFetchSamples(double rate,
        SINT* pUnscaledFramesNeeded,
        double* pStartFrame) {
    const int chCount = getOutputSignal().getChannelCount();

    // Because our index is a float value, we're going to be interpolating
    // between two samples, a lower (prev) and upper (cur) sample.
    // If the lower sample is off the end of the buffer (values between
    // -.999 and 0), load it from the saved globals.

    // The first bounds check (< m_bufferIntSize) is probably not needed.

    auto currentFrameFloor = static_cast<SINT>(floor(m_dCurrentFrame));

    auto sampleCount = static_cast<int>(getOutputSignal().frames2samples(currentFrameFloor));
    if (currentFrameFloor < 0) {
        // we have advanced to a new buffer in the previous run,
        // but the floor still points to the old buffer
        // so take the cached sample, this happens on slow rates
        SampleUtil::copy(m_floorSample.data(), m_floorSampleOld.data(), chCount);
        SampleUtil::copy(m_ceilSample.data(), m_bufferInt, chCount);
    } else if (sampleCount + 2 * chCount - 1 < m_bufferIntSize) {
        // take floorSample form the buffer of the previous run
        SampleUtil::copy(m_floorSample.data(), &m_bufferInt[sampleCount], chCount);
        SampleUtil::copy(m_ceilSample.data(), &m_bufferInt[sampleCount + chCount], chCount);
    } else {
        // if we don't have the ceilSample in buffer, load some more

        if (sampleCount + chCount - 1 < m_bufferIntSize) {
            // take floorSample form the buffer of the previous run
            SampleUtil::copy(m_floorSample.data(), &m_bufferInt[sampleCount], chCount);
        }

        doRefillBuffer(rate,
                pUnscaledFramesNeeded,
                pStartFrame,
                &currentFrameFloor);

        sampleCount = static_cast<int>(getOutputSignal().frames2samples(currentFrameFloor));

        // Now that the buffer is up to date, we can get the value of the sample
        // at the floor of our position.
        if (currentFrameFloor >= 0) {
            // the previous position is in the new buffer
            SampleUtil::copy(m_floorSample.data(), &m_bufferInt[sampleCount], chCount);
        }

        SampleUtil::copy(m_ceilSample.data(), &m_bufferInt[sampleCount + chCount], chCount);
    }

    return currentFrameFloor;
}

// Stretch a specified buffer worth of audio using linear interpolation
double EngineBufferScaleLinear::doScale(CSAMPLE* buf, SINT bufSize) {
    double rateOld = m_dOldRate;
    const double rateNew = m_dRate;

    // Update the old base rate because we only need to
    // interpolate/ramp up the pitch changes once.
    m_dOldRate = m_dRate;

    // Determine position in read_buffer to start from. (This is always 0 with
    // the new EngineBuffer implementation)

    // We special case direction change in the calling function, so this
    // shouldn't happen
    VERIFY_OR_DEBUG_ASSERT(!directionChanged(rateNew, rateOld)) {
        // We cannot change direction here.
        qDebug() << "EBSL::doScale() can't change direction";
        rateOld = 0;
    }

    // Special case -- no scaling needed!
    if (rateNew == rateOld && fabs(rateNew) == 1.0) {
        return static_cast<double>(doCopy(buf, bufSize));
    }

    const SINT bufferSizeFrames = getOutputSignal().samples2frames(bufSize);
    const RateRamp ramp = makeRateRamp(rateOld, rateNew, bufferSizeFrames);
    const double readRate = rateNew == 0 ? rateOld : rateNew;

    return doScaleRamp(buf, bufSize, readRate, ramp.firstAdvance, ramp.advanceSlope);
}

// Stretch a buffer, where output frame i advances the track position by
// firstAdvance + i * advanceSlope frames in the direction of readRate
double EngineBufferScaleLinear::doScaleRamp(CSAMPLE* buf,
        SINT bufSize,
        double readRate,
        double firstAdvance,
        double advanceSlope) {
    const SINT bufferSizeFrames = getOutputSignal().samples2frames(bufSize);
    const RateRamp ramp{firstAdvance, advanceSlope};

    // Simulate the loop to estimate how many frames we need
    const double trackFrames = estimateFramesNeeded(ramp, bufferSizeFrames);

    // Intentional integer rounding: increases by one if the fractional part of
    // m_dNextFrame and frames are greater than one"
    auto unscaledFramesNeeded = static_cast<SINT>(trackFrames +
            m_dNextFrame - floor(m_dNextFrame));

    int chCount = getOutputSignal().getChannelCount();
    m_floorSample.clear();
    m_ceilSample.clear();

    double startFrame = m_dNextFrame;
    SINT i = 0;

    double advance = ramp.firstAdvance;

    // Hot frame loop
    while (i < bufSize) {
        // shift indices
        m_dCurrentFrame = m_dNextFrame;

        const SINT currentFrameFloor = doFetchSamples(
                readRate, &unscaledFramesNeeded, &startFrame);

        // For the current index, what percentage is it
        // between the previous and the next?
        CSAMPLE_GAIN frac = static_cast<CSAMPLE_GAIN>(m_dCurrentFrame) -
                static_cast<CSAMPLE_GAIN>(currentFrameFloor);

        // Perform linear interpolation
        interpolateFrame(&buf[i], m_floorSample.data(), m_ceilSample.data(), frac, chCount);

        m_floorSampleOld.swap(m_floorSample);

        // increment the index for the next loop
        m_dNextFrame = m_dCurrentFrame + advance;

        // Smooth any changes in the playback rate over one buf_size
        // samples. This prevents the change from being discontinuous and helps
        // improve sound quality.
        advance += ramp.advanceSlope;
        i += chCount;
    }

    SampleUtil::clear(&buf[i], bufSize - i);

    return m_dNextFrame - startFrame;
}
