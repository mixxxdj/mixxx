#include <dsp/keydetection/GetKeyMode.h>

#include <cmath>
#include <numeric>

// Class header comes after library includes here since our preprocessor
// definitions interfere with qm-dsp's headers.
#include "analyzer/plugins/analyzerqueenmarykey.h"

#include "analyzer/constants.h"
#include "util/assert.h"

using mixxx::track::io::key::ChromaticKey;
using mixxx::track::io::key::ChromaticKey_IsValid;

namespace mixxx {
namespace {

// Tuning frequency of concert A in Hertz. Default value from VAMP plugin.
constexpr int kTuningFrequencyHertz = 440;

double centsToTuningFrequencyHz(double cents) {
    return kTuningFrequencyHertz * std::pow(2.0, cents / 12);
}

} // namespace

AnalyzerQueenMaryKey::AnalyzerQueenMaryKey()
        : m_currentFrame(0),
          m_prevKey(mixxx::track::io::key::INVALID),
          m_tuningFrequencySumHz(0.0),
          m_tuningFrequencyCount(0) {
}

AnalyzerQueenMaryKey::~AnalyzerQueenMaryKey() {
}

bool AnalyzerQueenMaryKey::initialize(mixxx::audio::SampleRate sampleRate) {
    m_prevKey = mixxx::track::io::key::INVALID;
    m_resultKeys.clear();
    m_currentFrame = 0;
    m_tuningFrequencySumHz = 0.0;
    m_tuningFrequencyCount = 0;

    struct Config {
        double sampleRate;
        float tuningFrequency;
        double hpcpAverage;
        double medianAverage;
        int frameOverlapFactor; // 1 = none (default, fast, but means
                                // we skip a fair bit of input data);
                                // 8 = normal chroma overlap
        int decimationFactor;

        Config(mixxx::audio::SampleRate _sampleRate, float _tuningFrequency)
                : sampleRate(_sampleRate.toDouble()),
                  tuningFrequency(_tuningFrequency),
                  hpcpAverage(10),
                  medianAverage(10),
                  frameOverlapFactor(1),
                  decimationFactor(8) {
        }
    };

    GetKeyMode::Config config(sampleRate, kTuningFrequencyHertz);
    m_pKeyMode = std::make_unique<GetKeyMode>(config);
    size_t windowSize = m_pKeyMode->getBlockSize();
    size_t stepSize = m_pKeyMode->getHopSize();

    return m_helper.initialize(
            windowSize, stepSize, [this](double* pWindow, size_t) {
                double dKey = m_pKeyMode->process(pWindow);
                // dKey is [-0.5...12.5[ / [12.5...24.5[
                int iKey = static_cast<int>(dKey + 0.5);

                double tuningFrequencyHz = centsToTuningFrequencyHz(dKey - iKey);
                // qWarning() << "tuningFrequencyHz:" << tuningFrequencyHz << dKey << iKey;

                if (!ChromaticKey_IsValid(iKey)) {
                    qWarning() << "No valid key detected in analyzed window:" << iKey;
                    DEBUG_ASSERT(!"iKey is invalid");
                    return false;
                }
                const auto key = static_cast<ChromaticKey>(iKey);
                if (key != m_prevKey || m_resultKeys.isEmpty()) {
                    // TODO(rryan) reserve?
                    m_resultKeys.push_back({key,
                            tuningFrequencyHz,
                            mixxx::audio::FramePos(m_currentFrame)});
                    m_tuningFrequencySumHz = tuningFrequencyHz;
                    m_tuningFrequencyCount = 1;
                    m_prevKey = key;
                } else {
                    m_tuningFrequencySumHz += tuningFrequencyHz;
                    ++m_tuningFrequencyCount;
                    m_resultKeys.back().tuningFrequencyHz =
                            m_tuningFrequencySumHz / m_tuningFrequencyCount;
                }
                return true;
            });
}

bool AnalyzerQueenMaryKey::processSamples(const CSAMPLE* pIn, SINT iLen) {
    DEBUG_ASSERT(iLen % kAnalysisChannels == 0);
    if (!m_pKeyMode) {
        return false;
    }

    const size_t numInputFrames = iLen / kAnalysisChannels;
    m_currentFrame += numInputFrames;
    return m_helper.processStereoSamples(pIn, iLen);
}

bool AnalyzerQueenMaryKey::finalize() {
    m_helper.finalize();
    m_pKeyMode.reset();
    return true;
}

} // namespace mixxx
