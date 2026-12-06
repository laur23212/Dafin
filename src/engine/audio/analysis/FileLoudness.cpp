#include "engine/audio/analysis/FileLoudness.h"

#include "engine/decode/probe/MediaProbe.h"

#include <QFileInfo>
#include <QVector>

#include <cstring>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libavutil/samplefmt.h>
#include <libswresample/swresample.h>
}

namespace drift {
namespace {

// Pulls packets on demand and hands analyzeLoudness interleaved stereo float in order.
class StreamDecoder
{
public:
    ~StreamDecoder()
    {
        av_frame_free(&m_frame);
        av_packet_free(&m_packet);
        swr_free(&m_swr);
        avcodec_free_context(&m_codec);
        avformat_close_input(&m_fmt);
    }

    bool open(const QString &path)
    {
        if (openMediaInput(&m_fmt, path) < 0 || avformat_find_stream_info(m_fmt, nullptr) < 0)
            return false;
        m_stream = av_find_best_stream(m_fmt, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
        if (m_stream < 0)
            return false;
        const AVCodecParameters *par = m_fmt->streams[m_stream]->codecpar;
        const AVCodec *codec = avcodec_find_decoder(par->codec_id);
        if (!codec)
            return false;
        m_codec = avcodec_alloc_context3(codec);
        if (!m_codec || avcodec_parameters_to_context(m_codec, par) < 0 || avcodec_open2(m_codec, codec, nullptr) < 0)
            return false;
        m_rate = m_codec->sample_rate > 0 ? m_codec->sample_rate : par->sample_rate;
        if (m_rate <= 0)
            return false;
        AVChannelLayout inLayout;
        if (m_codec->ch_layout.nb_channels > 0)
            av_channel_layout_copy(&inLayout, &m_codec->ch_layout);
        else
            av_channel_layout_default(&inLayout, 2);
        AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
        const int rc = swr_alloc_set_opts2(&m_swr, &stereo, AV_SAMPLE_FMT_FLT, m_rate, &inLayout,
                                           m_codec->sample_fmt, m_rate, 0, nullptr);
        av_channel_layout_uninit(&inLayout);
        if (rc < 0 || swr_init(m_swr) < 0)
            return false;
        m_packet = av_packet_alloc();
        m_frame = av_frame_alloc();
        const AVStream *s = m_fmt->streams[m_stream];
        double seconds = 0.0;
        if (s->duration > 0 && s->time_base.den > 0)
            seconds = s->duration * av_q2d(s->time_base);
        else if (m_fmt->duration > 0)
            seconds = static_cast<double>(m_fmt->duration) / AV_TIME_BASE;
        m_totalFrames = static_cast<qint64>(seconds * m_rate) + m_rate; // a second of slack
        return m_packet && m_frame;
    }

    int rate() const { return m_rate; }
    qint64 totalFrames() const { return m_totalFrames; }
    qint64 delivered() const { return m_delivered; }

    // Writes up to maxFrames stereo frames; 0 once the stream is over.
    int fill(float *out, int maxFrames)
    {
        while (m_buffer.size() - m_read < static_cast<qsizetype>(maxFrames) * 2 && !m_done)
            decodeMore();
        const int available = static_cast<int>((m_buffer.size() - m_read) / 2);
        const int n = qMin(available, maxFrames);
        if (n > 0) {
            std::memcpy(out, m_buffer.constData() + m_read, sizeof(float) * n * 2);
            m_read += static_cast<qsizetype>(n) * 2;
            m_delivered += n;
        }
        if (m_read > (1 << 20)) {
            m_buffer.remove(0, m_read);
            m_read = 0;
        }
        return n;
    }

private:
    void convert(const AVFrame *frame)
    {
        const int outMax = swr_get_out_samples(m_swr, frame ? frame->nb_samples : 0);
        if (outMax <= 0)
            return;
        const qsizetype at = m_buffer.size();
        m_buffer.resize(at + static_cast<qsizetype>(outMax) * 2);
        uint8_t *dst = reinterpret_cast<uint8_t *>(m_buffer.data() + at);
        const int got = swr_convert(m_swr, &dst, outMax,
                                    frame ? const_cast<const uint8_t **>(frame->extended_data) : nullptr,
                                    frame ? frame->nb_samples : 0);
        m_buffer.resize(at + static_cast<qsizetype>(qMax(0, got)) * 2);
    }

    void receiveAll()
    {
        while (avcodec_receive_frame(m_codec, m_frame) >= 0) {
            convert(m_frame);
            av_frame_unref(m_frame);
        }
    }

    void decodeMore()
    {
        while (true) {
            const int rc = av_read_frame(m_fmt, m_packet);
            if (rc < 0) {
                avcodec_send_packet(m_codec, nullptr);
                receiveAll();
                convert(nullptr); // flush the resampler
                m_done = true;
                return;
            }
            const bool ours = m_packet->stream_index == m_stream;
            if (ours)
                avcodec_send_packet(m_codec, m_packet);
            av_packet_unref(m_packet);
            if (ours) {
                receiveAll();
                return;
            }
        }
    }

    AVFormatContext *m_fmt = nullptr;
    AVCodecContext *m_codec = nullptr;
    SwrContext *m_swr = nullptr;
    AVPacket *m_packet = nullptr;
    AVFrame *m_frame = nullptr;
    int m_stream = -1;
    int m_rate = 0;
    qint64 m_totalFrames = 0;
    qint64 m_delivered = 0;
    QVector<float> m_buffer;
    qsizetype m_read = 0;
    bool m_done = false;
};

} // namespace

LoudnessReport analyzeFileLoudness(const QString &path, double maxSeconds)
{
    StreamDecoder decoder;
    if (!decoder.open(QFileInfo(path).absoluteFilePath()))
        return {};
    const qint64 cap = static_cast<qint64>(qMax(0.0, maxSeconds) * decoder.rate());
    const qint64 total = qMin(decoder.totalFrames(), cap);
    if (total <= 0)
        return {};
    LoudnessReport report = analyzeLoudness(total, decoder.rate(), [&decoder](float *out, qint64, int maxFrames) {
        return decoder.fill(out, maxFrames);
    });
    // The container's duration is an estimate with a second of slack; report what was decoded.
    if (report.ok)
        report.durationSeconds = double(decoder.delivered()) / double(decoder.rate());
    return report;
}

} // namespace drift
