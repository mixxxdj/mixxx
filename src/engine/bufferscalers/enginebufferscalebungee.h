#pragma once

#include <bungee/Bungee.h>

#include <memory>
#include <vector>

#include "engine/bufferscalers/enginebufferscale.h"
#include "util/samplebuffer.h"

class EngineBufferScaleBungeeBufferWindowTest;
class ReadAheadManager;

// Uses Bungee's low-level grain API to perform time-stretching and pitch-shifting.
//
// ## Rate / position semantics
//
//   m_dBaseRate     - sample-rate ratio (input SR / output SR).
//   m_dTempoRatio   - absolute (unsigned) tempo ratio; 1.0 = original speed.
//                     Values < kMinTempoRatio are clamped to 0.0 (stopped).
//   m_bBackwards    - true when the caller requested a negative tempo ratio.
//                     ReadAheadManager delivers reversed frames when given a
//                     negative rate, so Bungee always stretches forward along
//                     the delivered input stream with positive m_request.speed.
//   m_effectiveRate - latched unsigned source-frame advance per output frame
//                     for the current grain.
//   m_outputSourceRate - exact source-frame advance per output frame derived
//                     from the synthesised Bungee OutputChunk request bounds.
//
// ## Input window / InputChunk contract
//
//   Bungee's specifyGrain() returns an InputChunk {.begin, .end} representing
//   the range of input frames it needs for the current grain. Consecutive
//   grains overlap, so this class maintains a sliding planar input window:
//
//     [m_bufferedInputBeginFrame .. m_bufferedInputEndFrame)
//
//   Before each analyseGrain() call:
//     1. discardBufferedInputBefore() removes frames no longer needed.
//     2. appendInputFrames() extends the window forward until it covers
//        inputChunk.end (or ReadAheadManager runs dry).
//     3. muteHead / muteTail are computed from the difference between the
//        requested range and what the window actually covers. When muteHead > 0,
//        active frames are copied into m_analysisBuffer at offset muteHead so
//        analyseGrain() always receives a valid buffer aligned to
//        inputChunk.begin without out-of-bounds pointer arithmetic.
//
// ## Thread safety & stretcher lifetime
//
//   Not thread-safe; intended for single-threaded engine use only. A valid
//   output signal owns a configured stretcher. Real-time grain recovery paths
//   never destroy or reallocate the stretcher; only onSignalChanged() does.
class EngineBufferScaleBungee final : public EngineBufferScale {
    Q_OBJECT
  public:
    explicit EngineBufferScaleBungee(ReadAheadManager* pReadAheadManager);

    EngineBufferScaleBungee(const EngineBufferScaleBungee&) = delete;
    EngineBufferScaleBungee& operator=(const EngineBufferScaleBungee&) = delete;
    EngineBufferScaleBungee(EngineBufferScaleBungee&&) = delete;
    EngineBufferScaleBungee& operator=(EngineBufferScaleBungee&&) = delete;

    ~EngineBufferScaleBungee() override = default;

    void setScaleParameters(double base_rate,
            double* pTempoRatio,
            double* pPitchRatio) override;

    double scaleBuffer(CSAMPLE* pOutputBuffer,
            SINT iOutputBufferSize) override;

    void clear() override;

  private:
    void onSignalChanged() override;

    // Process a single grain and return the number of output frames produced.
    SINT processGrain(CSAMPLE* pOutputBuffer, SINT maxFrames);

    bool synthesiseMutedGrain(
            const Bungee::InputChunk& inputChunk,
            Bungee::OutputChunk* pOutputChunk);

    // Deinterleave input data into the buffered planar input window for Bungee.
    void deinterleaveInput(const CSAMPLE* pBuffer, SINT destOffsetFrames, SINT frames);

    // Discard buffered input that is no longer needed by future overlapping grains.
    void discardBufferedInputBefore(SINT framePosition, double signedEffectiveRate);

    // Consume skipped source frames from ReadAheadManager without storing them.
    SINT consumeReadAheadGap(double signedEffectiveRate, SINT framesToConsume);

    // Read more input from ReadAheadManager into the buffered planar window.
    SINT appendInputFrames(double signedEffectiveRate, SINT framesToRead);

    // Ensure the sliding input window covers m_currentInputChunk as far as available.
    SINT ensureInputForCurrentChunk(double signedEffectiveRate);

    // Copy nFrames from m_outputChunk into pDest starting at offsetInChunk.
    void copyOutputFrames(CSAMPLE* pDest, SINT offsetInChunk, SINT nFrames) const;
    bool hasValidOutputChunk() const;
    double copyFlushOutputFrames(CSAMPLE*& pOutput, SINT& remainingFrames);

    // The read-ahead manager that we use to fetch samples.
    ReadAheadManager* m_pReadAheadManager;

    // Bungee stretcher instance (using Basic edition).
    std::unique_ptr<Bungee::Stretcher<Bungee::Basic>> m_pStretcher;

    // Current Bungee request for grain processing.
    Bungee::Request m_request{};

    // Output chunk for synthesiseGrain.
    Bungee::OutputChunk m_outputChunk{};

    // Deinterleaved channel pointers into the contiguous buffered input window.
    std::vector<float*> m_channelBufferPtrs;

    // Single contiguous buffer for all channels (Bungee's planar format).
    mixxx::SampleBuffer m_contiguousChannelBuffer;

    // Preallocated planar staging buffer used when muteHead > 0.
    mixxx::SampleBuffer m_analysisBuffer;

    // Interleaved read buffer from ReadAheadManager.
    mixxx::SampleBuffer m_interleavedReadBuffer;

    // Playback direction.
    bool m_bBackwards;

    // Current output channel stride in frames.
    SINT m_channelStride;

    // Current grain's input chunk.
    Bungee::InputChunk m_currentInputChunk{};

    // Absolute frame range currently buffered in m_contiguousChannelBuffer.
    SINT m_bufferedInputBeginFrame;
    SINT m_bufferedInputEndFrame;

    // Whether we need to reset and preroll on the next processed grain.
    bool m_bResetNeeded;
    bool m_prerolling;

    // True between specifyGrain() and synthesiseGrain() when a transient
    // zero-length read defers analysis to a subsequent callback.
    bool m_grainPending;
    bool m_readUnavailable;

    // Per-callback read budgets to keep the audio callback bounded.
    int m_readAttempts;
    int m_zeroReadAttempts;

    // Output frames remaining from the current synthesised grain.
    SINT m_remainingOutputFrames;
    SINT m_outputChunkConsumed;
    double m_lastReadFramesProcessed;
    double m_outputSourceRate;

    // Capacity of the buffered planar input window in frames.
    SINT m_inputBufferFrames;

    // Maximum number of frames to request from ReadAheadManager in one call.
    static constexpr SINT kMaxGrainFrames = 4096;
    static constexpr int kReadAttemptBudget = 4096;
    static constexpr int kZeroReadAttemptBudget = 64;
    static constexpr double kMinPitchRatio = 0.25;
    static constexpr double kMaxPitchRatio = 4.0;

    friend class ::EngineBufferScaleBungeeBufferWindowTest;
};
