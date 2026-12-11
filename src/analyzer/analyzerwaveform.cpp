#include "analyzer/analyzerwaveform.h"

#include <fidlib.h>

#include <algorithm>
#include <array>
#include <memory>
#include <vector>

#include "analyzer/analyzertrack.h"
#include "analyzer/constants.h"
#include "track/track.h"
#include "util/logger.h"
#include "waveform/waveform.h"
#include "waveform/waveformfactory.h"

namespace {

mixxx::Logger kLogger("AnalyzerWaveform");

constexpr double kLowMidFreqHz = 600.0;

constexpr double kMidHighFreqHz = 4000.0;

// Updates the maxima of the absolute values of an interleaved stereo signal
// with frames that are frameStride samples apart.
void storeMaxAbs(float* pMaxLeft,
        float* pMaxRight,
        const CSAMPLE* pIn,
        SINT frameCount,
        int frameStride) {
    float maxLeft = *pMaxLeft;
    float maxRight = *pMaxRight;

    for (SINT frame = 0; frame < frameCount; ++frame) {
        maxLeft = std::max(maxLeft, std::fabs(pIn[frame * frameStride]));
        maxRight = std::max(maxRight, std::fabs(pIn[frame * frameStride + 1]));
    }

    *pMaxLeft = maxLeft;
    *pMaxRight = maxRight;
}

#if defined(__GNUC__) && defined(FP_FAST_FMA)
// A value of both channels in one SIMD register. With FMA on Apple Silicon,
// this makes the analysis 2.4 times faster than the plain struct.
using StereoValue = double __attribute__((vector_size(2 * sizeof(double))));
#else
struct StereoValue {
    std::array<double, ChannelCount> value;

    double& operator[](int channel) {
        return value[channel];
    }
    double operator[](int channel) const {
        return value[channel];
    }
};
#endif

// Returns a * b + c, fused if the CPU supports it. The fused operation shortens
// the loop carried dependency of the filter state, which limits the filter
// speed. It also keeps the compiler from reordering the additions.
double mulAdd(double a, double b, double c) {
#ifdef FP_FAST_FMA
    return std::fma(a, b, c);
#else
    return a * b + c;
#endif
}

// Returns a - b * c for both channels.
StereoValue mulSub(StereoValue a, double b, StereoValue c) {
    StereoValue result{};

    for (int ch = 0; ch < ChannelCount; ++ch) {
        result[ch] = mulAdd(-b, c[ch], a[ch]);
    }

    return result;
}

// Returns a * b for both channels.
StereoValue mul(StereoValue a, double b) {
    return StereoValue{a[Left] * b, a[Right] * b};
}

// Returns the maximum of max and the absolute value of value for both channels.
StereoValue maxAbs(StereoValue max, StereoValue value) {
    StereoValue result{};

    for (int ch = 0; ch < ChannelCount; ++ch) {
        result[ch] = std::max(max[ch], std::fabs(value[ch]));
    }

    return result;
}

} // namespace

// The Bessel low pass, band pass and high pass filters of EngineFilterBessel4Low,
// EngineFilterBessel4Band and EngineFilterBessel4High, settled for silence.
// The samples are processed like EngineFilterIIR::processSample() does, but all
// bands and both channels in a single pass, which allows the CPU to compute the
// independent second order sections in parallel.
class AnalyzerWaveform::BandFilters {
  public:
    explicit BandFilters(mixxx::audio::SampleRate sampleRate) {
        m_lowGain = designSections(&m_low, "LpBe4", sampleRate, kLowMidFreqHz);
        m_midGain = designSections(&m_mid, "BpBe4", sampleRate, kLowMidFreqHz, kMidHighFreqHz);
        m_highGain = designSections(&m_high, "HpBe4", sampleRate, kMidHighFreqHz);
    }

    // Filters the frames and updates the stride maxima of the absolute values
    // of the input and of the filtered bands.
    void processAndStoreMaxima(const CSAMPLE* pIn, SINT frameCount, WaveformStride* pStride) {
        // Copy the sections for keeping their state in registers
        auto low = m_low;
        auto mid = m_mid;
        auto high = m_high;

        // The maxima are tracked before rounding to float. That gives the same
        // result, because the rounding is monotonic and symmetric.
        StereoValue maxAll{};
        StereoValue maxLow{};
        StereoValue maxMid{};
        StereoValue maxHigh{};

        for (int ch = 0; ch < ChannelCount; ++ch) {
            maxAll[ch] = pStride->m_overallData[ch];
            maxLow[ch] = pStride->m_filteredData[ch][Low];
            maxMid[ch] = pStride->m_filteredData[ch][Mid];
            maxHigh[ch] = pStride->m_filteredData[ch][High];
        }

        for (SINT frame = 0; frame < frameCount; ++frame) {
            const StereoValue in = {pIn[frame * ChannelCount + Left],
                    pIn[frame * ChannelCount + Right]};

            StereoValue lowOut = mul(in, m_lowGain);
            lowOut = low[0].process<true>(lowOut);
            lowOut = low[1].process<true>(lowOut);

            StereoValue midOut = mul(in, m_midGain);
            midOut = mid[0].process<false>(midOut);
            midOut = mid[1].process<false>(midOut);
            midOut = mid[2].process<true>(midOut);
            midOut = mid[3].process<true>(midOut);

            StereoValue highOut = mul(in, m_highGain);
            highOut = high[0].process<false>(highOut);
            highOut = high[1].process<false>(highOut);

            maxAll = maxAbs(maxAll, in);
            maxLow = maxAbs(maxLow, lowOut);
            maxMid = maxAbs(maxMid, midOut);
            maxHigh = maxAbs(maxHigh, highOut);
        }

        m_low = low;
        m_mid = mid;
        m_high = high;

        for (int ch = 0; ch < ChannelCount; ++ch) {
            pStride->m_overallData[ch] = static_cast<float>(maxAll[ch]);
            pStride->m_filteredData[ch][Low] = static_cast<float>(maxLow[ch]);
            pStride->m_filteredData[ch][Mid] = static_cast<float>(maxMid[ch]);
            pStride->m_filteredData[ch][High] = static_cast<float>(maxHigh[ch]);
        }
    }

  private:
    // A second order section of EngineFilterIIR::processSample()
    struct Section {
        std::array<double, 2> coef{};
        // The two previous outputs of the recursive part
        StereoValue z2{};
        StereoValue z1{};

        template<bool lowPass>
        StereoValue process(StereoValue in) {
            constexpr double kZ1Factor = lowPass ? 2.0 : -2.0;
            const StereoValue iir = mulSub(mulSub(in, coef[0], z2), coef[1], z1);

            StereoValue fir{};

            for (int ch = 0; ch < ChannelCount; ++ch) {
                // iir is computed last, so it is added last
                fir[ch] = mulAdd(kZ1Factor, z1[ch], z2[ch]) + iir[ch];
            }

            z2 = z1;
            z1 = iir;

            return fir;
        }
    };

    // Designs the coefficients of the sections and returns the gain
    template<std::size_t sectionCount>
    static double designSections(std::array<Section, sectionCount>* pSections,
            const char* spec,
            mixxx::audio::SampleRate sampleRate,
            double freq0,
            double freq1 = 0) {
        std::array<double, 2 * sectionCount> coefs{};
        const double gain = fid_design_coef(coefs.data(),
                static_cast<int>(coefs.size()),
                spec,
                sampleRate,
                freq0,
                freq1,
                0);

        for (std::size_t i = 0; i < sectionCount; ++i) {
            (*pSections)[i].coef = {coefs[2 * i], coefs[2 * i + 1]};
        }

        return gain;
    }

    std::array<Section, 2> m_low;
    std::array<Section, 4> m_mid;
    std::array<Section, 2> m_high;
    double m_lowGain = 0;
    double m_midGain = 0;
    double m_highGain = 0;
};

WaveformStrideEnds::WaveformStrideEnds(double length) {
    // Not length <= 0, which would miss NaN
    if (!(length > 0)) {
        // Not a valid length (zero, negative or NaN), no stride ends
        m_next = std::numeric_limits<int>::max();
        return;
    }

    // For a length < 1, every position ends a stride, like for length 1
    int exponent = 0;
    const double mantissa = std::frexp(std::max(length, 1.0), &exponent);
    // length = mantissa * 2^exponent with an integer mantissa of 53 bits
    constexpr int kMantissaBits = std::numeric_limits<double>::digits;
    m_lengthFraction = static_cast<int64_t>(std::ldexp(mantissa, kMantissaBits));
    m_shift = kMantissaBits - exponent;

    VERIFY_OR_DEBUG_ASSERT(m_shift >= 0) {
        m_next = std::numeric_limits<int>::max();
        return;
    }

    advance();
}

void WaveformStrideEnds::advance() {
    // A stride ends at p = ceil(n * length) for each n. The distance to the next
    // end is ceil(length - fmod(p, length)).
    // Because length >= 1, m_shift <= 52, so the sums below fit into int64_t.
    const int64_t distanceToNextMultiple = m_lengthFraction - m_remainder;
    const int64_t one = int64_t{1} << m_shift;
    const int64_t distance = (distanceToNextMultiple + one - 1) >> m_shift;
    m_remainder = (distance << m_shift) - distanceToNextMultiple;
    DEBUG_ASSERT(distance <= std::numeric_limits<int>::max() - m_next);
    m_next += static_cast<int>(distance);
}

AnalyzerWaveform::AnalyzerWaveform(
        UserSettingsPointer pConfig,
        const QSqlDatabase& dbConnection)
        : m_analysisDao(pConfig),
          m_waveformData(nullptr),
          m_waveformSummaryData(nullptr),
          m_stride(0, 0, 0),
          m_currentStride(0),
          m_currentSummaryStride(0) {
    m_analysisDao.initialize(dbConnection);
}

AnalyzerWaveform::~AnalyzerWaveform() {
    kLogger.debug() << "~AnalyzerWaveform():";
    destroyFilters();
}

bool AnalyzerWaveform::initialize(const AnalyzerTrack& track,
        mixxx::audio::SampleRate sampleRate,
        mixxx::audio::ChannelCount channelCount,
        SINT frameLength) {
    if (frameLength <= 0) {
        qWarning() << "AnalyzerWaveform::initialize - no waveform/waveform summary";
        return false;
    }

    // If we don't need to calculate the waveform/wavesummary, skip.
    if (!shouldAnalyze(track.getTrack())) {
        return false;
    }

    m_timer.start();

    // Now actually initialize the AnalyzerWaveform:
    destroyFilters();
    createFilters(sampleRate);

    int stemCount = channelCount == mixxx::kAnalysisChannels
            ? 0
            : channelCount / mixxx::kAnalysisChannels;
    m_waveform = WaveformPointer(new Waveform(
            sampleRate, frameLength, kMainWaveformSampleRate, -1, stemCount));
    m_waveformSummary = WaveformPointer(new Waveform(sampleRate,
            frameLength,
            kMainWaveformSampleRate,
            kSummaryWaveformSamples,
            stemCount));

    // Now, that the Waveform memory is initialized, we can set set them to
    // the track. Be aware that other threads of Mixxx can touch them from
    // now.
    track.getTrack()->setWaveform(m_waveform);
    track.getTrack()->setWaveformSummary(m_waveformSummary);

    m_waveformData = m_waveform->data();
    m_waveformSummaryData = m_waveformSummary->data();

    m_stride = WaveformStride(m_waveform->getAudioVisualRatio(),
            m_waveformSummary->getAudioVisualRatio(),
            stemCount);

    m_currentStride = 0;
    m_currentSummaryStride = 0;
    m_storeEnds = WaveformStrideEnds(m_stride.m_length);
    m_summaryEnds = WaveformStrideEnds(m_stride.m_averageLength);
    m_channelCount = channelCount;

    //debug
    //m_waveform->dump();
    //m_waveformSummary->dump();

#ifdef TEST_HEAT_MAP
    test_heatMap = new QImage(256, 256, QImage::Format_RGB32);
    test_heatMap->fill(0xFFFFFFFF);
#endif
    return true;
}

bool AnalyzerWaveform::shouldAnalyze(TrackPointer pTrack) const {
    ConstWaveformPointer pTrackWaveform = pTrack->getWaveform();
    ConstWaveformPointer pTrackWaveformSummary = pTrack->getWaveformSummary();
    ConstWaveformPointer pLoadedTrackWaveform;
    ConstWaveformPointer pLoadedTrackWaveformSummary;
#ifdef __STEM__
    bool isStemTrack = !pTrack->getStemInfo().isEmpty();
#endif

    TrackId trackId = pTrack->getId();
    bool missingWaveform = pTrackWaveform.isNull();
    bool missingWavesummary = pTrackWaveformSummary.isNull();

    if (trackId.isValid() && (missingWaveform || missingWavesummary)) {
        QList<AnalysisDao::AnalysisInfo> analyses =
                m_analysisDao.getAnalysesForTrack(trackId);

        QListIterator<AnalysisDao::AnalysisInfo> it(analyses);
        while (it.hasNext()) {
            const AnalysisDao::AnalysisInfo& analysis = it.next();
            WaveformFactory::VersionClass vc;

            if (analysis.type == AnalysisDao::TYPE_WAVEFORM) {
                vc = WaveformFactory::waveformVersionToVersionClass(analysis.version);
                if (missingWaveform && vc == WaveformFactory::VC_USE) {
                    pLoadedTrackWaveform = ConstWaveformPointer(
                            WaveformFactory::loadWaveformFromAnalysis(analysis));
                    missingWaveform = false;
                } else if (vc != WaveformFactory::VC_KEEP) {
                    // remove all other Analysis except that one we should keep
                    m_analysisDao.deleteAnalysis(analysis.analysisId);
                }
            }
            if (analysis.type == AnalysisDao::TYPE_WAVESUMMARY) {
                vc = WaveformFactory::waveformSummaryVersionToVersionClass(analysis.version);
                if (missingWavesummary && vc == WaveformFactory::VC_USE) {
                    pLoadedTrackWaveformSummary = ConstWaveformPointer(
                            WaveformFactory::loadWaveformFromAnalysis(analysis));
                    missingWavesummary = false;
                } else if (vc != WaveformFactory::VC_KEEP) {
                    // remove all other Analysis except that one we should keep
                    m_analysisDao.deleteAnalysis(analysis.analysisId);
                }
            }
        }
    }

#ifdef __STEM__
    // If the waveform was generated without stem information but the track has
    // some, we need to regenerate the waveform.
    const bool waveformHasStemData = (!pTrackWaveform.isNull() &&
                                             pTrackWaveform->hasStem()) ||
            (!pLoadedTrackWaveform.isNull() &&
                    pLoadedTrackWaveform->hasStem());
    if (!missingWaveform && !waveformHasStemData && isStemTrack) {
        missingWaveform = true;
    }
#endif

    // If we don't need to calculate the waveform/wavesummary, skip.
    if (!missingWaveform && !missingWavesummary) {
        kLogger.debug() << "loadStored - Stored waveform loaded";
        if (pLoadedTrackWaveform) {
            pTrack->setWaveform(pLoadedTrackWaveform);
        }
        if (pLoadedTrackWaveformSummary) {
            pTrack->setWaveformSummary(pLoadedTrackWaveformSummary);
        }
        return false;
    }
    return true;
}

void AnalyzerWaveform::createFilters(mixxx::audio::SampleRate sampleRate) {
    // settle filters for silence in preroll to avoids ramping (Issue #7776)
    m_filters = std::make_unique<BandFilters>(sampleRate);
}

void AnalyzerWaveform::destroyFilters() {
    m_filters.reset();
}

bool AnalyzerWaveform::processSamples(const CSAMPLE* pIn, SINT count) {
    VERIFY_OR_DEBUG_ASSERT(m_waveform) {
        return false;
    }
    VERIFY_OR_DEBUG_ASSERT(m_waveformSummary) {
        return false;
    }

    SINT numFrames = count / m_channelCount;
    count = numFrames * mixxx::audio::ChannelCount::stereo();
    int stemCount = 0;

    const CSAMPLE* pWaveformInput = pIn;
    CSAMPLE* pMixedChannel = nullptr;

    if (m_channelCount > mixxx::audio::ChannelCount::stereo()) {
        DEBUG_ASSERT(0 == m_channelCount % mixxx::audio::ChannelCount::stereo());

        pMixedChannel = SampleUtil::alloc(count);
        VERIFY_OR_DEBUG_ASSERT(pMixedChannel) {
            return false;
        }
        SampleUtil::mixMultichannelToStereo(pMixedChannel, pIn, numFrames, m_channelCount);
        stemCount = m_channelCount / mixxx::audio::ChannelCount::stereo();
        pWaveformInput = pMixedChannel;
    }

    m_waveform->setSaveState(Waveform::SaveState::NotSaved);
    m_waveformSummary->setSaveState(Waveform::SaveState::NotSaved);

    SINT frame = 0;
    bool result = true;
    while (frame < numFrames) {
        // Process all frames up to the next position, where a stride ends
        const int nextPosition = std::min(m_storeEnds.next(), m_summaryEnds.next());
        const int framesToNextPosition = nextPosition - m_stride.m_position;
        const SINT frameCount = std::min<SINT>(numFrames - frame, framesToNextPosition);

        // Filter and record the max across this stride.
        // Take max value, not average of data.
        m_filters->processAndStoreMaxima(
                pWaveformInput + frame * mixxx::kAnalysisChannels, frameCount, &m_stride);

        for (int s = 0; s < stemCount; s++) {
            storeMaxAbs(&m_stride.m_stemData[Left][s],
                    &m_stride.m_stemData[Right][s],
                    pIn + frame * m_channelCount + s * mixxx::kAnalysisChannels,
                    frameCount,
                    m_channelCount);
        }

        frame += frameCount;
        // Not more than framesToNextPosition, so it fits into int
        m_stride.m_position += static_cast<int>(frameCount);

        if (!storeStrideIfEnded() || !storeSummaryIfEnded()) {
            result = false;
            break;
        }
    }

    //kLogger.debug() << "process - m_waveform->getCompletion()" << m_waveform->getCompletion() << "off" << m_waveform->getDataSize();
    //kLogger.debug() << "process - m_waveformSummary->getCompletion()" << m_waveformSummary->getCompletion() << "off" << m_waveformSummary->getDataSize();
    if (pMixedChannel) {
        SampleUtil::free(pMixedChannel);
    }
    return result;
}

bool AnalyzerWaveform::storeStrideIfEnded() {
    if (m_stride.m_position != m_storeEnds.next()) {
        return true;
    }

    VERIFY_OR_DEBUG_ASSERT(m_currentStride + ChannelCount <= m_waveform->getDataSize()) {
        qWarning() << "AnalyzerWaveform::process - currentStride > waveform size";
        return false;
    }

    m_stride.store(m_waveformData + m_currentStride);
    m_currentStride += ChannelCount;
    m_waveform->setCompletion(m_currentStride);
    m_storeEnds.advance();
    return true;
}

bool AnalyzerWaveform::storeSummaryIfEnded() {
    if (m_stride.m_position != m_summaryEnds.next()) {
        return true;
    }

    VERIFY_OR_DEBUG_ASSERT(m_currentSummaryStride + ChannelCount <=
            m_waveformSummary->getDataSize()) {
        qWarning() << "AnalyzerWaveform::process - current summary "
                      "stride > waveform summary size";
        return false;
    }

    m_stride.averageStore(m_waveformSummaryData + m_currentSummaryStride);
    m_currentSummaryStride += ChannelCount;
    m_waveformSummary->setCompletion(m_currentSummaryStride);

#ifdef TEST_HEAT_MAP
    QPointF point(m_stride.m_filteredData[Right][High],
            m_stride.m_filteredData[Right][Mid]);

    float norm = sqrt(point.x() * point.x() + point.y() * point.y());
    point /= norm;

    point *= m_stride.m_filteredData[Right][Low];
    test_heatMap->setPixel(point.toPoint(), 0xFF0000FF);
#endif
    m_summaryEnds.advance();
    return true;
}

void AnalyzerWaveform::cleanup() {
    m_waveform.clear();
    m_waveformData = nullptr;
    m_waveformSummary.clear();
    m_waveformSummaryData = nullptr;
}

void AnalyzerWaveform::storeResults(TrackPointer pTrack) {
    // Force completion to waveform size
    if (m_waveform) {
        m_waveform->setSaveState(Waveform::SaveState::SavePending);
        m_waveform->setCompletion(m_waveform->getDataSize());
        m_waveform->setVersion(WaveformFactory::currentWaveformVersion());
        m_waveform->setDescription(WaveformFactory::currentWaveformDescription());
    }

    // Force completion to waveform size
    if (m_waveformSummary) {
        m_waveformSummary->setSaveState(Waveform::SaveState::SavePending);
        m_waveformSummary->setCompletion(m_waveformSummary->getDataSize());
        m_waveformSummary->setVersion(WaveformFactory::currentWaveformSummaryVersion());
        m_waveformSummary->setDescription(WaveformFactory::currentWaveformSummaryDescription());
    }

#ifdef TEST_HEAT_MAP
    test_heatMap->save("heatMap.png");
#endif
    // Ensure that the analyses get saved. This is also called from
    // TrackDAO.updateTrack(), but it can happen that we analyze only the
    // waveforms (i.e. if the config setting was disabled in a previous scan)
    // and then it is not called. The other analyzers have signals which control
    // the update of their data.
    m_analysisDao.saveTrackAnalyses(
            pTrack->getId(),
            m_waveform,
            m_waveformSummary);

    // Set waveforms on track AFTER they'been written to disk in order to have
    // a consistency when OverviewCache asks AnalysisDAO for a waveform summary.
    pTrack->setWaveform(m_waveform);
    pTrack->setWaveformSummary(m_waveformSummary);

    kLogger.debug() << "Waveform generation for track" << pTrack->getId() << "done"
                    << m_timer.elapsed().debugSecondsWithUnit();
}
