// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "video/live_video.h"

#include "video/ffmpeg.h"
#include "video/stream_recorder.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QMutex>
#include <QStorageInfo>
#include <QThread>
#include <QUrl>
#include <QWaitCondition>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <deque>
#include <limits>
#include <optional>
#include <utility>

using namespace video;

namespace {

using Clock = std::chrono::steady_clock;

constexpr auto kLongestSilence = std::chrono::seconds(8);
constexpr std::int64_t kLongestQueueUs = 1'000'000;
constexpr auto kFrozenAfter = std::chrono::seconds(2);
constexpr auto kPauseBeforeRetry = std::chrono::seconds(2);
constexpr auto kReportEvery = std::chrono::seconds(1);
constexpr auto kCheckDiskEvery = std::chrono::seconds(10);
constexpr qint64 kLeastFreeBytes = 2'000'000'000;

std::int64_t unixTimeUs()
{
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}

QString newFileIn(const QString &folder)
{
    const QString name = folder + QLatin1Char('/') + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss"));
    QString path = name + QStringLiteral(".ts");
    for (int number = 2; QFileInfo::exists(path); ++number)
        path = QStringLiteral("%1_%2.ts").arg(name).arg(number);
    return path;
}

} // namespace

// Lives in its thread from the start to the stop.
class LiveVideo::Receiver : public std::enable_shared_from_this<Receiver>
{
public:
    Receiver(LiveVideo *owner, const QString &address, const QString &folder)
        : m_owner(owner), m_address(address), m_folder(folder)
    {
    }

    std::atomic_bool stopped = false;

    void run()
    {
        while (!stopped) {
            report(Connecting, m_problem);
            m_problem = receive();
            finishRecording();
            if (stopped)
                break;
            report(Waiting, m_problem);
            for (const auto until = Clock::now() + kPauseBeforeRetry; !stopped && Clock::now() < until;)
                QThread::msleep(50);
        }
    }

private:
    // Until the stream ends. Returns the reason.
    QString receive();
    void queue(PacketPtr packet, const AVStream &stream);
    void decode(AVCodecContext &codec, const AVStream &stream);
    void record(const AVPacket &packet, const AVFormatContext &format, const AVStream &stream);
    void beginRecording(const AVFormatContext &format, const AVStream &stream);
    void finishRecording();
    void reportRecording(bool finished);
    void show(const AVFrame &frame, const AVStream &stream);
    void report(State state, const QString &problem);
    void reportPlaying();
    void setRecordingProblem(const QString &problem);

    static int isOver(void *receiver)
    {
        const auto *self = static_cast<const Receiver *>(receiver);
        return self->stopped || Clock::now() > self->m_deadline;
    }

    template<typename Function>
    void tell(Function function)
    {
        QMetaObject::invokeMethod(m_owner, std::move(function));
    }

    LiveVideo *const m_owner; // waits for this thread before it goes
    const QString m_address;
    const QString m_folder;
    QString m_problem; // of the connection
    Clock::time_point m_deadline;

    std::unique_ptr<StreamRecorder> m_recorder;
    bool m_recordingAllowed = true;
    std::int64_t m_startUs = 0;
    std::atomic_int64_t m_firstUs = AV_NOPTS_VALUE;
    Clock::time_point m_nextReport;
    Clock::time_point m_nextDiskCheck;

    // The decoder has a thread of its own: when it is too slow, the recording must not lose anything.
    QMutex m_queueMutex;
    QWaitCondition m_queueChanged;
    std::deque<PacketPtr> m_queue;
    bool m_queueEnded = false;
    bool m_waitsForKey = false;
    std::atomic_bool m_cannotShow = false;

    QMutex m_mutex;
    QString m_recordingProblem;
    std::optional<std::pair<QVideoFrame, double>> m_picture; // the newest one that was not shown yet
};

QString LiveVideo::Receiver::receive()
{
    m_deadline = Clock::now() + kLongestSilence;
    AVFormatContext *format = avformat_alloc_context();
    format->interrupt_callback = {.callback = &Receiver::isOver, .opaque = this};
    AVDictionary *options = nullptr;
    // UDP loses packets in a radio link, and a firewall often stops it.
    av_dict_set(&options, "rtsp_transport", "tcp", 0);
    // The usual five seconds of looking at the stream would be five seconds without a picture.
    av_dict_set(&options, "probesize", "500000", 0);
    av_dict_set(&options, "analyzeduration", "500000", 0);
    const int result = avformat_open_input(&format, m_address.toUtf8().constData(), nullptr, &options);
    av_dict_free(&options);
    const FormatPtr stream(format); // nullptr after a failure
    if (result < 0) {
        if (Clock::now() > m_deadline)
            return tr("The camera does not answer.");
        if (result == AVERROR_HTTP_UNAUTHORIZED)
            return tr("The camera wants a user name and a password: rtsp://name:password@address");
        char reason[AV_ERROR_MAX_STRING_SIZE] = {};
        av_strerror(result, reason, sizeof reason);
        return tr("No connection to the camera: %1").arg(QString::fromLocal8Bit(reason));
    }
    m_deadline = Clock::now() + kLongestSilence;
    const int number = avformat_find_stream_info(format, nullptr) < 0
        ? -1 : av_find_best_stream(format, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (number < 0)
        return tr("There is no video at this address.");
    const AVStream &video = *format->streams[number];
    QString error;
    const CodecPtr codec = openDecoder(video, DecoderUse::Live, error);
    if (!error.isEmpty())
        return error;

    m_firstUs = AV_NOPTS_VALUE;
    m_nextDiskCheck = {};
    m_queueEnded = m_waitsForKey = m_cannotShow = false;
    const std::unique_ptr<QThread> decoder(QThread::create([&] { decode(*codec, video); }));
    decoder->setObjectName(QStringLiteral("LiveVideoDecoder"));
    decoder->start();
    QString reason;
    while (!stopped && !m_cannotShow) {
        m_deadline = Clock::now() + kLongestSilence;
        PacketPtr packet(av_packet_alloc());
        if (av_read_frame(format, packet.get()) < 0) {
            reason = Clock::now() > m_deadline ? tr("The camera sends nothing any more.")
                                               : tr("The connection to the camera was lost.");
            break;
        }
        record(*packet, *format, video);
        if (packet->stream_index == number)
            queue(std::move(packet), video);
    }
    {
        const QMutexLocker lock(&m_queueMutex);
        m_queueEnded = true;
        m_queue.clear();
        m_queueChanged.wakeAll();
    }
    decoder->wait();
    return m_cannotShow ? tr("The colors of this video are stored in a way that is not supported.") : reason;
}

void LiveVideo::Receiver::queue(PacketPtr packet, const AVStream &stream)
{
    const bool isKey = packet->flags & AV_PKT_FLAG_KEY;
    const QMutexLocker lock(&m_queueMutex);
    if (!m_queue.empty() && packet->dts != AV_NOPTS_VALUE && m_queue.front()->dts != AV_NOPTS_VALUE
        && av_rescale_q(packet->dts - m_queue.front()->dts, stream.time_base, AV_TIME_BASE_Q) > kLongestQueueUs) {
        // What the camera sees now matters more than what it saw a second ago.
        m_queue.clear();
        m_waitsForKey = true;
    }
    if (m_waitsForKey && !isKey)
        return;
    m_waitsForKey = false;
    m_queue.push_back(std::move(packet));
    m_queueChanged.wakeAll();
}

void LiveVideo::Receiver::decode(AVCodecContext &codec, const AVStream &stream)
{
    const FramePtr frame(av_frame_alloc());
    bool playing = false;
    for (;;) {
        PacketPtr packet;
        {
            const QMutexLocker lock(&m_queueMutex);
            while (m_queue.empty() && !m_queueEnded)
                m_queueChanged.wait(&m_queueMutex);
            if (m_queueEnded)
                return;
            packet = std::move(m_queue.front());
            m_queue.pop_front();
        }
        avcodec_send_packet(&codec, packet.get());
        while (avcodec_receive_frame(&codec, frame.get()) == 0) {
            if (!isShowable(*frame)) {
                m_cannotShow = true;
                return;
            }
            if (!playing)
                reportPlaying();
            playing = true;
            show(*frame, stream);
        }
    }
}

void LiveVideo::Receiver::record(const AVPacket &packet, const AVFormatContext &format, const AVStream &stream)
{
    if (!m_recorder && m_recordingAllowed && packet.stream_index == stream.index && (packet.flags & AV_PKT_FLAG_KEY))
        beginRecording(format, stream);
    if (!m_recorder)
        return;
    StreamRecorder::Result result = m_recorder->write(packet);
    if (result == StreamRecorder::Result::TimeBroken) {
        finishRecording();
        return; // the next key frame begins another file
    }
    if (result == StreamRecorder::Result::Failed) {
        finishRecording();
        m_recordingAllowed = false;
        setRecordingProblem(tr("The video is not recorded any more: the file cannot be written."));
        reportPlaying();
        return;
    }
    if (result != StreamRecorder::Result::Written)
        return;
    if (packet.stream_index == stream.index && packet.pts != AV_NOPTS_VALUE) {
        // A packet may be late but never early, so the smallest difference is the right one.
        const std::int64_t inFileUs = av_rescale_q(packet.pts, stream.time_base, AV_TIME_BASE_Q) - m_recorder->firstUs();
        m_startUs = std::min(m_startUs, unixTimeUs() - inFileUs);
    }
    if (Clock::now() >= m_nextReport)
        reportRecording(false);
    if (Clock::now() >= m_nextDiskCheck) {
        m_nextDiskCheck = Clock::now() + kCheckDiskEvery;
        if (QStorageInfo(m_folder).bytesAvailable() < kLeastFreeBytes) {
            finishRecording();
            m_recordingAllowed = false;
            setRecordingProblem(tr("The video is not recorded any more: the disk is almost full."));
            reportPlaying();
        }
    }
}

void LiveVideo::Receiver::beginRecording(const AVFormatContext &format, const AVStream &stream)
{
    m_recordingAllowed = QDir().mkpath(m_folder);
    QString problem = m_recordingAllowed ? QString() : tr("The folder for the video cannot be created.");
    if (m_recordingAllowed && QStorageInfo(m_folder).bytesAvailable() < kLeastFreeBytes) {
        m_recordingAllowed = false;
        problem = tr("The video is not recorded: the disk is almost full.");
    }
    if (m_recordingAllowed) {
        m_recorder = std::make_unique<StreamRecorder>(newFileIn(m_folder), format, stream);
        problem = m_recorder->errorText();
        m_recordingAllowed = problem.isEmpty();
    }
    setRecordingProblem(problem);
    if (!m_recordingAllowed) {
        m_recorder.reset();
        return;
    }
    m_startUs = std::numeric_limits<std::int64_t>::max();
    m_nextReport = Clock::now();
}

void LiveVideo::Receiver::finishRecording()
{
    if (!m_recorder)
        return;
    if (m_recorder->index())
        reportRecording(true);
    m_recorder.reset();
}

void LiveVideo::Receiver::reportRecording(bool finished)
{
    m_nextReport = Clock::now() + kReportEvery;
    m_firstUs = m_recorder->firstUs();
    const Recording recording{
        .path = m_recorder->path(), .startUs = m_startUs, .index = m_recorder->index(), .finished = finished};
    tell([owner = m_owner, recording] { emit owner->recordingChanged(recording); });
}

void LiveVideo::Receiver::show(const AVFrame &frame, const AVStream &stream)
{
    const std::int64_t shownUs = frame.best_effort_timestamp != AV_NOPTS_VALUE
        ? av_rescale_q(frame.best_effort_timestamp, stream.time_base, AV_TIME_BASE_Q) : 0;
    if (m_firstUs == AV_NOPTS_VALUE)
        m_firstUs = shownUs;
    const QMutexLocker lock(&m_mutex);
    const bool isAsked = m_picture.has_value();
    m_picture.emplace(pictureOf(frame), double(std::max<std::int64_t>(shownUs - m_firstUs, 0)) / 1e6);
    if (isAsked)
        return;
    tell([this, self = shared_from_this(), owner = m_owner] {
        std::optional<std::pair<QVideoFrame, double>> picture;
        {
            const QMutexLocker lock(&m_mutex);
            picture = std::exchange(m_picture, std::nullopt);
        }
        if (picture && !stopped)
            emit owner->pictureReceived(picture->first, picture->second);
    });
}

void LiveVideo::Receiver::report(State state, const QString &problem)
{
    tell([this, self = shared_from_this(), owner = m_owner, state, problem] {
        if (!stopped)
            owner->setState(state, problem);
    });
}

void LiveVideo::Receiver::reportPlaying()
{
    const QMutexLocker lock(&m_mutex);
    report(Playing, m_recordingProblem);
}

void LiveVideo::Receiver::setRecordingProblem(const QString &problem)
{
    const QMutexLocker lock(&m_mutex);
    m_recordingProblem = problem;
}

LiveVideo::LiveVideo(QObject *parent) : QObject(parent)
{
    m_silence.setSingleShot(true);
    m_silence.setInterval(kFrozenAfter);
    connect(&m_silence, &QTimer::timeout, this, [this] { setFrozen(true); });
    connect(this, &LiveVideo::pictureReceived, this, [this] {
        m_silence.start();
        setFrozen(false);
    });
}

LiveVideo::~LiveVideo()
{
    for (const auto &[receiver, thread] : std::as_const(m_threads))
        receiver->stopped = true;
    for (const auto &[receiver, thread] : std::as_const(m_threads)) {
        thread->wait();
        delete thread;
    }
}

bool LiveVideo::isAddress(const QString &text)
{
    const QUrl address(text.trimmed(), QUrl::StrictMode);
    // The last two carry a transport stream without any other protocol.
    static const QStringList known{"rtsp", "rtsps", "rtmp", "udp", "tcp"};
    return address.isValid() && known.contains(address.scheme()) && (!address.host().isEmpty() || address.port() > 0);
}

void LiveVideo::start()
{
    stop();
    if (!isAddress(m_address)) {
        setState(Off, tr("The address of a camera looks like this: rtsp://192.168.0.10:554/stream"));
        return;
    }
    setState(Connecting, {});
    m_receiver = std::make_shared<Receiver>(this, m_address.trimmed(), m_folder);
    QThread *thread = QThread::create([receiver = m_receiver] { receiver->run(); });
    thread->setObjectName(QStringLiteral("LiveVideo"));
    m_threads.append({m_receiver, thread});
    connect(thread, &QThread::finished, this, [this, thread] {
        m_threads.removeIf([thread](const auto &known) { return known.second == thread; });
        thread->deleteLater();
    });
    thread->start();
}

void LiveVideo::stop()
{
    if (m_receiver)
        m_receiver->stopped = true;
    m_receiver.reset();
    m_silence.stop();
    setFrozen(false);
    setState(Off, {});
}

void LiveVideo::setFrozen(bool frozen)
{
    if (m_frozen == frozen)
        return;
    m_frozen = frozen;
    emit frozenChanged();
}

void LiveVideo::setState(State state, const QString &errorText)
{
    if (m_state == state && m_errorText == errorText)
        return;
    m_state = state;
    m_errorText = errorText;
    emit stateChanged();
}
