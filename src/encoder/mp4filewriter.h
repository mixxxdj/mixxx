#pragma once

#include <QString>
#include <cstdint>
#include <memory>

extern "C" {
#include <libavcodec/avcodec.h>
}

#include "audio/types.h"
#include "util/types.h"

class QImage;

namespace mixxx {

/// Writes interleaved stereo float samples into audio streams in an MP4
/// container using FFmpeg.
class Mp4FileWriter {
  public:
    class Encoding {
      public:
        const AVCodec* pCodec = nullptr;
        int64_t bitRate = 0;
        int bitsPerRawSample = 0;
        AVSampleFormat sampleFormat = AV_SAMPLE_FMT_NONE;
    };

    ~Mp4FileWriter();

    /// Uses the same codec for all streams.
    /// Returns a nullptr on failure.
    static std::unique_ptr<Mp4FileWriter> create(const QString& filePath,
            audio::SampleRate sampleRate,
            int streamCount,
            const Encoding& encoding);

    static bool writeCoverArt(const QString& filePath, const QImage& image);

    /// Appends frames of interleaved stereo samples. Returns false on failure.
    bool write(int streamIdx, const CSAMPLE* pSamples, SINT frameCount);

    /// Flushes the encoder and finalizes the file. Must be called before
    /// destruction to get a valid file. Returns false on failure.
    bool finish();

  private:
    class Impl;
    explicit Mp4FileWriter(std::unique_ptr<Impl> pImpl);

    std::unique_ptr<Impl> m_pImpl;
};

} // namespace mixxx
