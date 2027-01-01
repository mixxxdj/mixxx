#include "encoder/mp4filewriter.h"

#include <mp4coverart.h>
#include <mp4tag.h>

#include <QBuffer>
#include <QByteArray>
#include <QImage>
#include <algorithm>
#include <cstdint>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/frame.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

#include "track/taglib/trackmetadata_file.h"
#include "util/assert.h"
#include "util/logger.h"
#include "util/safelywritablefile.h"
#include "util/sample.h"

namespace {

const mixxx::Logger kLogger("Mp4FileWriter");

constexpr int kStereoChCount = mixxx::audio::ChannelCount::stereo().value();
constexpr int kDefaultEncoderFrameCount = 4096;

AVSampleFormat selectSampleFormat(const AVCodec* pCodec, AVSampleFormat requested) {
    const void* pConfig = nullptr;
    if (avcodec_get_supported_config(nullptr,
                pCodec,
                AV_CODEC_CONFIG_SAMPLE_FORMAT,
                0,
                &pConfig,
                nullptr) < 0) {
        kLogger.warning() << "Cannot query encoder sample formats" << pCodec->name;
        return AV_SAMPLE_FMT_NONE;
    }
    const auto* pFormats = static_cast<const AVSampleFormat*>(pConfig);
    if (!pFormats) {
        return requested == AV_SAMPLE_FMT_NONE ? AV_SAMPLE_FMT_FLT : requested;
    }
    const AVSampleFormat preferred =
            requested == AV_SAMPLE_FMT_NONE ? AV_SAMPLE_FMT_FLTP : requested;
    for (const AVSampleFormat* pFormat = pFormats; *pFormat != AV_SAMPLE_FMT_NONE; ++pFormat) {
        if (*pFormat == preferred) {
            return preferred;
        }
    }
    return requested == AV_SAMPLE_FMT_NONE ? pFormats[0] : AV_SAMPLE_FMT_NONE;
}

} // anonymous namespace

namespace mixxx {

class Mp4FileWriter::Impl {
  public:
    class Stream {
      public:
        ~Stream() {
            av_frame_free(&pFrame);
            avcodec_free_context(&pCodecContext);
            swr_free(&pConverter);
        }

        AVCodecContext* pCodecContext = nullptr;
        AVStream* pStream = nullptr;
        AVFrame* pFrame = nullptr;
        SwrContext* pConverter = nullptr;
        int64_t nextPts = 0;
        int pendingFrameCount = 0;
        int encoderFrameCount = 0;
    };

    ~Impl() {
        av_packet_free(&pPacket);
        if (pFormatContext) {
            if (pFormatContext->pb) {
                avio_closep(&pFormatContext->pb);
            }
            avformat_free_context(pFormatContext);
        }
    }

    bool encode(Stream& stream, AVFrame* pInFrame) {
        AVCodecContext* pCodecContext = stream.pCodecContext;
        int ret = avcodec_send_frame(pCodecContext, pInFrame);
        if (ret < 0) {
            kLogger.warning() << "avcodec_send_frame failed" << ret;
            return false;
        }
        while (true) {
            ret = avcodec_receive_packet(pCodecContext, pPacket);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
                return true;
            }
            if (ret < 0) {
                kLogger.warning() << "avcodec_receive_packet failed" << ret;
                return false;
            }
            av_packet_rescale_ts(pPacket, pCodecContext->time_base, stream.pStream->time_base);
            pPacket->stream_index = stream.pStream->index;
            ret = av_interleaved_write_frame(pFormatContext, pPacket);
            if (ret < 0) {
                kLogger.warning() << "av_interleaved_write_frame failed" << ret;
                return false;
            }
        }
    }

    // Hands the pending audio frame to the encoder
    bool flushFrame(Stream& stream, int frameCount) {
        stream.pFrame->nb_samples = frameCount;
        stream.pFrame->pts = stream.nextPts;
        stream.nextPts += frameCount;
        const bool ok = encode(stream, stream.pFrame);
        stream.pendingFrameCount = 0;
        return ok;
    }

    AVFormatContext* pFormatContext = nullptr;
    AVPacket* pPacket = nullptr;
    std::vector<std::unique_ptr<Stream>> streams;
    bool finished = false;
};

Mp4FileWriter::Mp4FileWriter(std::unique_ptr<Impl> pImpl)
        : m_pImpl(std::move(pImpl)) {
}

Mp4FileWriter::~Mp4FileWriter() = default;

bool Mp4FileWriter::writeCoverArt(const QString& filePath, const QImage& image) {
    QByteArray imageData;
    QBuffer buffer(&imageData);
    if (image.isNull() || !buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG")) {
        kLogger.warning() << "Cannot encode MP4 cover art for" << filePath;
        return false;
    }
    SafelyWritableFile writableFile(filePath, SafelyWritableFile::SafetyMode::Edit);
    if (!writableFile.isReady()) {
        kLogger.warning() << "Cannot open MP4 file for cover art" << filePath;
        return false;
    }
    {
        const QString writablePath = writableFile.fileName();
        TagLib::MP4::File file(TAGLIB_FILENAME_FROM_QSTRING(writablePath));
        if (!file.isOpen() || !file.tag()) {
            kLogger.warning() << "Cannot read MP4 tags for cover art" << filePath;
            return false;
        }
        TagLib::MP4::CoverArtList covers;
        covers.append(TagLib::MP4::CoverArt(TagLib::MP4::CoverArt::PNG,
                TagLib::ByteVector(imageData.constData(),
                        static_cast<unsigned int>(imageData.size()))));
        file.tag()->setItem("covr", TagLib::MP4::Item(covers));
        if (!file.save()) {
            kLogger.warning() << "Cannot save MP4 cover art" << filePath;
            return false;
        }
    }
    if (!writableFile.commit()) {
        kLogger.warning() << "Cannot publish MP4 cover art" << filePath;
        return false;
    }
    return true;
}

// static
std::unique_ptr<Mp4FileWriter> Mp4FileWriter::create(const QString& filePath,
        audio::SampleRate sampleRate,
        int streamCount,
        const Encoding& encoding) {
    if (!sampleRate.isValid() || streamCount <= 0 || encoding.bitRate < 0 ||
            encoding.bitsPerRawSample < 0) {
        kLogger.warning() << "Invalid MP4 output configuration";
        return nullptr;
    }
    const AVCodec* pCodec = encoding.pCodec;
    if (!pCodec) {
        kLogger.warning() << "Audio encoder unavailable";
        return nullptr;
    }
    auto pImpl = std::make_unique<Impl>();
    const QByteArray path = filePath.toUtf8();
    const int sampleRateValue = static_cast<int>(sampleRate.value());

    if (avformat_alloc_output_context2(
                &pImpl->pFormatContext, nullptr, "mp4", path.constData()) < 0 ||
            !pImpl->pFormatContext) {
        kLogger.warning() << "Cannot create the output context";
        return nullptr;
    }
    if (!av_codec_is_encoder(pCodec) || pCodec->type != AVMEDIA_TYPE_AUDIO ||
            avformat_query_codec(pImpl->pFormatContext->oformat,
                    pCodec->id,
                    FF_COMPLIANCE_NORMAL) == 0) {
        kLogger.warning() << "Audio encoder unavailable or incompatible with MP4:"
                          << pCodec->name;
        return nullptr;
    }
    const bool hasMovieTimescale = av_opt_find(pImpl->pFormatContext->priv_data,
                                           "movie_timescale",
                                           nullptr,
                                           0,
                                           0) != nullptr;
    if (!hasMovieTimescale && (pCodec->capabilities & AV_CODEC_CAP_DELAY)) {
        kLogger.warning() << "MP4 muxer cannot preserve the duration of delayed audio encoders"
                          << pCodec->name;
        DEBUG_ASSERT(hasMovieTimescale);
        return nullptr;
    }
    const AVSampleFormat sampleFormat = selectSampleFormat(pCodec, encoding.sampleFormat);
    if (sampleFormat == AV_SAMPLE_FMT_NONE) {
        kLogger.warning() << "No supported sample format for" << pCodec->name;
        return nullptr;
    }
    pImpl->pPacket = av_packet_alloc();
    if (!pImpl->pPacket) {
        kLogger.warning() << "Cannot allocate audio packet";
        return nullptr;
    }
    for (int streamIdx = 0; streamIdx < streamCount; ++streamIdx) {
        auto pStream = std::make_unique<Impl::Stream>();
        pStream->pStream = avformat_new_stream(pImpl->pFormatContext, nullptr);
        pStream->pCodecContext = avcodec_alloc_context3(pCodec);
        if (!pStream->pStream || !pStream->pCodecContext) {
            kLogger.warning() << "Cannot allocate audio stream" << streamIdx;
            return nullptr;
        }
        AVCodecContext* pCtx = pStream->pCodecContext;
        pCtx->sample_fmt = sampleFormat;
        pCtx->bits_per_raw_sample = encoding.bitsPerRawSample;
        pCtx->bit_rate = encoding.bitRate;
        pCtx->sample_rate = sampleRateValue;
        pCtx->time_base = AVRational{1, sampleRateValue};
        av_channel_layout_default(&pCtx->ch_layout, kStereoChCount);
        if (pImpl->pFormatContext->oformat->flags & AVFMT_GLOBALHEADER) {
            pCtx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        }
        if (avcodec_open2(pCtx, pCodec, nullptr) < 0) {
            kLogger.warning() << "Cannot open audio encoder" << pCodec->name;
            return nullptr;
        }
        if ((encoding.bitRate > 0 && pCtx->bit_rate != encoding.bitRate) ||
                (encoding.bitsPerRawSample > 0 &&
                        pCtx->bits_per_raw_sample != encoding.bitsPerRawSample) ||
                pCtx->sample_fmt != sampleFormat) {
            kLogger.warning() << "Audio encoder did not accept the requested encoding"
                              << pCodec->name;
            return nullptr;
        }
        if (avcodec_parameters_from_context(pStream->pStream->codecpar, pCtx) < 0) {
            kLogger.warning() << "Cannot set audio stream parameters";
            return nullptr;
        }
        pStream->pStream->time_base = pCtx->time_base;
        pStream->encoderFrameCount =
                pCtx->frame_size > 0 ? pCtx->frame_size : kDefaultEncoderFrameCount;

        pStream->pFrame = av_frame_alloc();
        if (!pStream->pFrame) {
            kLogger.warning() << "Cannot allocate audio frame";
            return nullptr;
        }
        pStream->pFrame->format = pCtx->sample_fmt;
        pStream->pFrame->sample_rate = sampleRateValue;
        pStream->pFrame->nb_samples = pStream->encoderFrameCount;
        if (av_channel_layout_copy(&pStream->pFrame->ch_layout, &pCtx->ch_layout) < 0) {
            kLogger.warning() << "Cannot copy audio channel layout";
            return nullptr;
        }
        if (av_frame_get_buffer(pStream->pFrame, 0) < 0) {
            kLogger.warning() << "Cannot allocate audio frame buffer";
            return nullptr;
        }
        if (sampleFormat != AV_SAMPLE_FMT_S32P) {
            if (swr_alloc_set_opts2(&pStream->pConverter,
                        &pCtx->ch_layout,
                        sampleFormat,
                        sampleRateValue,
                        &pCtx->ch_layout,
                        AV_SAMPLE_FMT_FLT,
                        sampleRateValue,
                        0,
                        nullptr) < 0) {
                kLogger.warning() << "Cannot allocate audio sample converter";
                return nullptr;
            }
            if (!pStream->pConverter || swr_init(pStream->pConverter) < 0) {
                kLogger.warning() << "Cannot initialize audio sample converter";
                return nullptr;
            }
        }
        pImpl->streams.push_back(std::move(pStream));
    }
    if (avio_open(&pImpl->pFormatContext->pb, path.constData(), AVIO_FLAG_WRITE) < 0) {
        kLogger.warning() << "Cannot open" << filePath << "for writing";
        return nullptr;
    }
    AVDictionary* pMuxerOptions = nullptr;
    if (hasMovieTimescale &&
            av_dict_set_int(&pMuxerOptions, "movie_timescale", sampleRateValue, 0) < 0) {
        kLogger.warning() << "Cannot set MP4 movie timescale";
        av_dict_free(&pMuxerOptions);
        return nullptr;
    }
    const int headerResult = avformat_write_header(pImpl->pFormatContext, &pMuxerOptions);
    av_dict_free(&pMuxerOptions);
    if (headerResult < 0) {
        kLogger.warning() << "Cannot write the header";
        return nullptr;
    }
    return std::unique_ptr<Mp4FileWriter>(new Mp4FileWriter(std::move(pImpl)));
}

bool Mp4FileWriter::write(int streamIdx, const CSAMPLE* pSamples, SINT frameCount) {
    Impl& impl = *m_pImpl;
    if (impl.finished || streamIdx < 0 ||
            static_cast<size_t>(streamIdx) >= impl.streams.size() ||
            frameCount < 0 || (!pSamples && frameCount > 0)) {
        kLogger.warning() << "Invalid MP4 write request" << streamIdx << frameCount;
        return false;
    }
    auto& stream = *impl.streams[streamIdx];
    SINT copiedFrameCount = 0;
    while (copiedFrameCount < frameCount) {
        if (av_frame_make_writable(stream.pFrame) < 0) {
            kLogger.warning() << "Cannot make audio frame writable";
            return false;
        }
        const int copyFrameCount =
                static_cast<int>(std::min<SINT>(frameCount - copiedFrameCount,
                        stream.encoderFrameCount - stream.pendingFrameCount));
        if (!stream.pConverter) {
            auto* pLeft = reinterpret_cast<int32_t*>(stream.pFrame->data[0]) +
                    stream.pendingFrameCount;
            auto* pRight = reinterpret_cast<int32_t*>(stream.pFrame->data[1]) +
                    stream.pendingFrameCount;
            // 32-bit is needed for ALACs 24-bit encoding path
            SampleUtil::deinterleaveFloat32ToS32(
                    pLeft, pRight, pSamples + copiedFrameCount * kStereoChCount, copyFrameCount);
        } else {
            const AVSampleFormat format = stream.pCodecContext->sample_fmt;
            const int bytesPerSample = av_get_bytes_per_sample(format);
            const bool planar = av_sample_fmt_is_planar(format);
            uint8_t* output[kStereoChCount] = {nullptr, nullptr};
            output[0] = stream.pFrame->data[0] +
                    stream.pendingFrameCount * bytesPerSample * (planar ? 1 : kStereoChCount);
            if (planar) {
                output[1] = stream.pFrame->data[1] + stream.pendingFrameCount * bytesPerSample;
            }
            const uint8_t* input[] = {reinterpret_cast<const uint8_t*>(
                    pSamples + copiedFrameCount * kStereoChCount)};
            if (swr_convert(stream.pConverter, output, copyFrameCount, input, copyFrameCount) !=
                    copyFrameCount) {
                kLogger.warning() << "Cannot convert audio samples";
                return false;
            }
        }
        stream.pendingFrameCount += copyFrameCount;
        copiedFrameCount += copyFrameCount;
        if (stream.pendingFrameCount == stream.encoderFrameCount &&
                !impl.flushFrame(stream, stream.pendingFrameCount)) {
            return false;
        }
    }
    return true;
}

bool Mp4FileWriter::finish() {
    Impl& impl = *m_pImpl;
    if (impl.finished) {
        return false;
    }
    bool ok = true;
    for (auto& pStream : impl.streams) {
        if (pStream->pendingFrameCount > 0 &&
                !impl.flushFrame(*pStream, pStream->pendingFrameCount)) {
            ok = false;
        }
        if (!impl.encode(*pStream, nullptr)) {
            ok = false;
        }
    }
    if (ok && av_write_trailer(impl.pFormatContext) < 0) {
        kLogger.warning() << "Cannot write MP4 container trailer";
        ok = false;
    }
    if (avio_closep(&impl.pFormatContext->pb) < 0) {
        kLogger.warning() << "Cannot close MP4 output";
        ok = false;
    }
    impl.finished = true;
    return ok;
}

} // namespace mixxx
