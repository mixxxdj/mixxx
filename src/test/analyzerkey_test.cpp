#include "analyzer/analyzerkey.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "analyzer/analyzertrack.h"
#include "analyzer/constants.h"
#include "analyzer/plugins/analyzerqueenmarykey.h"
#include "proto/keys.pb.h"
#include "test/mixxxtest.h"
#include "track/track.h"

using mixxx::track::io::key::ChromaticKey;

namespace {

constexpr int kSampleRate = 44100;

// C3 C4 E4 G4 and F#3 F#4 A#4 C#5 in Hz
const std::vector<double> kCMajorChord = {130.81, 261.63, 329.63, 392.00};
const std::vector<double> kFSharpMajorChord = {185.00, 369.99, 466.16, 554.37};

// Appends a chord of sine waves to a stereo buffer
void addChord(std::vector<CSAMPLE>* pBuffer, const std::vector<double>& chord, int seconds) {
    const SINT start = pBuffer->size() / 2;
    const SINT end = start + seconds * kSampleRate;
    for (SINT i = start; i < end; ++i) {
        double value = 0;
        for (double freq : chord) {
            value += std::sin(2 * M_PI * freq * i / kSampleRate);
        }
        pBuffer->push_back(static_cast<CSAMPLE>(0.2 * value));
        pBuffer->push_back(static_cast<CSAMPLE>(0.2 * value));
    }
}

// 30 s of C major, then 70 s of F# major. The QM detector reports the change
// about 10 s late, so this still leaves C major longer in the first 60 s and
// F# major longer over the whole track.
std::vector<CSAMPLE> makeKeyChangeAfter30Seconds() {
    std::vector<CSAMPLE> buffer;
    addChord(&buffer, kCMajorChord, 30);
    addChord(&buffer, kFSharpMajorChord, 70);
    return buffer;
}

class AnalyzerKeyTest : public MixxxTest {
  protected:
    ChromaticKey analyzeKey(const std::vector<CSAMPLE>& buffer, bool fastAnalysis) {
        KeyDetectionSettings settings(config());
        settings.setFastAnalysis(fastAnalysis);
        settings.setKeyPluginId(mixxx::AnalyzerQueenMaryKey::pluginInfo().id());

        const SINT frames = buffer.size() / 2;
        TrackPointer pTrack = Track::newTemporary();
        pTrack->setAudioProperties(mixxx::audio::ChannelCount::stereo(),
                mixxx::audio::SampleRate(kSampleRate),
                mixxx::audio::Bitrate(),
                mixxx::Duration::fromSeconds(static_cast<double>(frames) / kSampleRate));

        AnalyzerKey analyzer(settings);
        EXPECT_TRUE(analyzer.initialize(AnalyzerTrack(pTrack),
                mixxx::audio::SampleRate(kSampleRate),
                mixxx::audio::ChannelCount::stereo(),
                frames));

        // feed the audio in chunks like AnalyzerThread does
        for (SINT i = 0; i < frames; i += mixxx::kAnalysisFramesPerChunk) {
            const SINT chunk = std::min(mixxx::kAnalysisFramesPerChunk, frames - i);
            analyzer.processSamples(&buffer[i * 2], chunk * 2);
        }
        analyzer.storeResults(pTrack);
        analyzer.cleanup();
        return pTrack->getKeys().getGlobalKey();
    }
};

TEST_F(AnalyzerKeyTest, FastAnalysisOnlyCountsAnalyzedPart) {
    // Fast analysis only looks at the first 60 s where C major is longer.
    const std::vector<CSAMPLE> buffer = makeKeyChangeAfter30Seconds();
    EXPECT_EQ(mixxx::track::io::key::C_MAJOR, analyzeKey(buffer, true));
}

TEST_F(AnalyzerKeyTest, FullAnalysisCountsWholeTrack) {
    // Without fast analysis the whole track counts so F# major wins.
    const std::vector<CSAMPLE> buffer = makeKeyChangeAfter30Seconds();
    EXPECT_EQ(mixxx::track::io::key::F_SHARP_MAJOR, analyzeKey(buffer, false));
}

TEST_F(AnalyzerKeyTest, FastAnalysisOfShortTrackCountsWholeTrack) {
    // The track is shorter than the fast analysis limit so the whole track
    // is analyzed and fast analysis must give the same result as a full one.
    std::vector<CSAMPLE> buffer;
    addChord(&buffer, kCMajorChord, 10);
    addChord(&buffer, kFSharpMajorChord, 45);

    EXPECT_EQ(mixxx::track::io::key::F_SHARP_MAJOR, analyzeKey(buffer, true));
    EXPECT_EQ(mixxx::track::io::key::F_SHARP_MAJOR, analyzeKey(buffer, false));
}

} // namespace
