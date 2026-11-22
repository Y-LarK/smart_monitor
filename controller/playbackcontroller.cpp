#include "playbackcontroller.h"
#include "../model/applogger.h"
#include "../model/imagerepository.h"
#include "../model/queryconditions.h"
#include "../model/storagepaths.h"
#include "../model/videorepository.h"
#include "settingscontroller.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QtMinMax>
#include <opencv2/core/mat.hpp>
#include <opencv2/imgproc.hpp>
#include <qnamespace.h>
#include <qtmetamacros.h>

PlaybackController::PlaybackController(const SettingsController* settings, QObject* parent)
    : QObject(parent), m_settings(settings)
{
    m_clock = new QTimer(this);
    m_clock->setTimerType(Qt::PreciseTimer);
    connect(m_clock, &QTimer::timeout, this, &PlaybackController::onClockTick);

    m_previewTimer = new QTimer(this);
    m_previewTimer->setSingleShot(true);
    m_previewTimer->setInterval(80);
    connect(m_previewTimer, &QTimer::timeout, this, &PlaybackController::onPreviewTimeout);
}

bool PlaybackController::query(const VideoQuery& filter, int page, int pageSize,
                               QList<VideoRecord>* records, int* total, QString* error) const
{
    if (records == nullptr || total == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("查询参数为空");
        }
        return false;
    }

    records->clear();
    *total = 0;

    // 条件校验与 SQL 构建同属 QueryConditions，可脱离 Qt Widget 与数据库单测
    if (QString validationError; !QueryConditions::validate(filter, &validationError)) {
        if (error != nullptr) {
            *error = validationError;
        }
        return false;
    }

    const int normalizedPage     = page < 1 ? 1 : page;
    const int normalizedPageSize = pageSize > 0 ? pageSize : kPageSize;
    return VideoRepository::queryPage(filter, normalizedPage, normalizedPageSize, records, total,
                                      error);
}

void PlaybackController::closeVideo()
{
    stopClock();
    m_previewTimer->stop();
    m_pendingPreviewMs = -1;
    m_engine.close();

    m_hasVideo             = false;
    m_isPlaying            = false;
    m_wasPlayingBeforeSeek = false;
    m_totalMs              = 0;
    m_posMs                = 0;
    m_speed                = 1;
    // 缓存帧必须一起清掉，否则换视频后立刻点截取会存下上一个视频的画面
    m_currentRecord = VideoRecord();
    m_lastFrame     = QImage();
    m_hasFrame      = false;
}

void PlaybackController::togglePlay()
{
    if (!m_hasVideo) {
        emit playbackError(QStringLiteral("请先在左侧选择一条录像"));
        return;
    }

    if (m_isPlaying) {
        stopClock();
        m_isPlaying = false;
        emit playingChanged(false);
        return;
    }

    startPlayback();
}

void PlaybackController::setSpeed(int speed)
{
    if (speed != 1 && speed != 2 && speed != 4) {
        return;
    }

    if (speed == m_speed) {
        return;
    }

    m_speed = speed;
    if (m_isPlaying) {
        // 重启节拍即刻生效，不重开文件、不改变当前位置
        startClock();
    }
}

void PlaybackController::beginSeek()
{
    if (!m_hasVideo) {
        return;
    }
    m_wasPlayingBeforeSeek = m_isPlaying;
    stopClock();
}

void PlaybackController::previewSeek(int posMs)
{
    if (!m_hasVideo) {
        return;
    }

    m_pendingPreviewMs = posMs;
    if (!m_previewTimer->isActive()) {
        m_previewTimer->start();
    }
}

void PlaybackController::endSeek(int posMs)
{
    if (!m_hasVideo) {
        return;
    }

    m_previewTimer->stop();
    m_pendingPreviewMs = -1;

    const bool resume      = m_wasPlayingBeforeSeek && m_isPlaying;
    m_wasPlayingBeforeSeek = false;

    seekAndShow(posMs);

    // 暂停中拖动保持暂停；只有拖动前在播才继续
    if (resume) {
        startClock();
    }
}

void PlaybackController::onClockTick()
{
    if (!m_isPlaying) {
        return;
    }

    cv::Mat frame;
    if (!m_engine.readNext(&frame)) {
        finishPlayback();
        return;
    }

    // 倍速只改变节拍频率，视频时间每帧固定前进 1/fps
    if (m_totalMs > 0) {
        m_posMs = qMin(m_totalMs, m_posMs + static_cast<int>(1000.0 / m_engine.fps()));
    }

    showFrame(frame);
    emitPosition();
}

void PlaybackController::onPreviewTimeout()
{
    if (m_pendingPreviewMs < 0) {
        return;
    }

    const int pos      = m_pendingPreviewMs;
    m_pendingPreviewMs = -1;
    seekAndShow(pos);
}

void PlaybackController::startClock()
{
    const double intervalMs = 1000.0 / (m_engine.fps() * m_speed);
    m_clock->start(qMax(1, static_cast<int>(intervalMs)));
}

void PlaybackController::stopClock()
{
    m_clock->stop();
}

void PlaybackController::seekAndShow(int posMs)
{
    if (!m_hasVideo) {
        return;
    }

    const int target = m_totalMs > 0 ? qBound(0, posMs, m_totalMs) : qMax(0, posMs);
    cv::Mat frame;
    if (m_engine.seekToMs(target, &frame)) {
        showFrame(frame);
    }

    m_posMs = target;
    emitPosition();
}

void PlaybackController::showFrame(const cv::Mat& frame)
{
    const QImage image = matToQImage(frame);
    if (image.isNull()) {
        return;
    }

    // 缓存与发送用同一张图，保证「看到的」与「截到的」永远是同一帧
    m_lastFrame = image;
    m_hasFrame  = true;
    emit frameReady(image);
}

void PlaybackController::emitPosition()
{
    emit positionChanged(m_posMs, m_totalMs);
}

void PlaybackController::finishPlayback()
{
    stopClock();
    m_isPlaying = false;
    m_posMs     = 0;
    m_atEnd     = true;

    // 需求要求播完进度条回起点、按钮恢复播放态；画面保留最后一帧
    emit positionChanged(0, m_totalMs);
    emit playingChanged(false);
}

bool PlaybackController::hasFrame() const
{
    return m_hasFrame;
}

QString PlaybackController::defaultCaptureDir() const
{
    if (m_settings == nullptr) {
        return {};
    }

    return StoragePaths::manualPictureDir(m_settings->draft().filePath);
}

QString PlaybackController::defaultCaptureName() const
{
    if (!m_hasVideo || m_currentRecord.channelId <= 0) {
        return {};
    }

    // 画面对应时间 = 录像开始时间 + 播放位置；
    // 录像时间不可用时退回系统时间，保证文件名一定合法
    QDateTime shotTime = m_currentRecord.createTime.isValid()
                             ? m_currentRecord.createTime.addMSecs(m_posMs)
                             : QDateTime::currentDateTime();

    return QStringLiteral("手动_通道%1_%2.jpg")
        .arg(m_currentRecord.channelId)
        .arg(shotTime.toString(QStringLiteral("yyyyMMddHHmmss")));
}

bool PlaybackController::captureCurrentFrame(const QString& filePath, QString* error)
{
    if (!m_hasFrame || m_lastFrame.isNull()) {
        if (error != nullptr) {
            *error = QStringLiteral("当前没有可截取的画面");
        }
        return false;
    }

    if (!m_hasVideo) {
        if (error != nullptr) {
            *error = QStringLiteral("请先选择一条录像");
        }
        return false;
    }

    if (filePath.trimmed().isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("文件名为空");
        }
        return false;
    }

    // 用户可能只输入了名称没写扩展名；QImage::save 靠扩展名选编码器，
    // 空扩展名会直接失败，所以统一补成 .jpg
    QString targetPath = filePath;
    if (QFileInfo(targetPath).suffix().isEmpty()) {
        targetPath += QStringLiteral(".jpg");
    }

    const QFileInfo target(targetPath);
    const QString dir = target.absolutePath();
    if (!QDir().mkpath(dir)) {
        if (error != nullptr) {
            *error = QStringLiteral("目标文件夹不可用：%1").arg(dir);
        }
        return false;
    }

    // 重名直接拒绝而不是覆盖：需求 3.5.3 要求提示「文件已存在，请修改名称」
    if (target.exists()) {
        if (error != nullptr) {
            *error = QStringLiteral("文件已存在，请修改名称");
        }
        return false;
    }

    if (!m_lastFrame.save(targetPath, nullptr, 95)) {
        if (error != nullptr) {
            *error = QStringLiteral("图片保存失败，请检查目标文件夹写入权限与文件格式");
        }
        return false;
    }

    // 图片已落盘。入库失败只报告、不删文件：用户要的是那张图，
    // 数据库记录缺失留待日志模块统一补偿
    ManualImageRecord record;
    record.imageName  = target.fileName();
    record.imagePath  = target.absoluteFilePath();
    record.createTime = m_currentRecord.createTime.isValid()
                            ? m_currentRecord.createTime.addMSecs(m_posMs)
                            : QDateTime::currentDateTime();
    record.channelId  = m_currentRecord.channelId;

    QString dbError;
    if (!ImageRepository::insertManual(record, &dbError)) {
        if (error != nullptr) {
            *error = QStringLiteral("图片已保存，但写入数据库失败：%1").arg(dbError);
        }
        return false;
    }

    // 落盘且入库都成功，才算一次有效截取
    AppLogger::instance().logOperation(QStringLiteral("截取图片：%1").arg(record.imageName));
    return true;
}

QImage PlaybackController::matToQImage(const cv::Mat& frame)
{
    if (frame.empty()) {
        return {};
    }

    switch (frame.type()) {
    case CV_8UC1: {
        return QImage(frame.data, frame.cols, frame.rows, static_cast<int>(frame.step),
                      QImage::Format_Grayscale8)
            .copy();
    }
    case CV_8UC3: {
        cv::Mat rgb;
        cv::cvtColor(frame, rgb, cv::COLOR_BGR2RGB);
        return QImage(rgb.data, rgb.cols, rgb.rows, static_cast<int>(rgb.step),
                      QImage::Format_RGB888)
            .copy();
    }
    default:
        return {};
    }
}

void PlaybackController::openRecord(const VideoRecord& record, bool autoPlay)
{
    closeVideo();

    QString error;
    if (!m_engine.open(record.path, &error)) {
        emit playbackError(error);
        return;
    }

    m_hasVideo      = true;
    m_currentRecord = record;

    // 优先用入库时长
    m_totalMs = record.durationSec > 0 ? record.durationSec * 1000
                                       : static_cast<int>(m_engine.durationMs());

    if (m_totalMs < 0) {
        m_totalMs = 0;
    }

    m_posMs = 0;
    m_speed = 1;
    m_atEnd = false; ///< 与 m_posMs 一起复位，换了新文件必须清掉，否则会误判已播完

    emit speedReset();
    emit videoOpened(record.name, m_totalMs);
    emit positionChanged(0, m_totalMs);

    // 待播放态直接显示首帧；读不到保留 view 的提示文本
    cv::Mat first;
    if (m_engine.seekToMs(0, &first)) {
        showFrame(first);
    }

    // 打开成功才算一次回看；文件名进日志便于事后对账
    AppLogger::instance().logOperation(QStringLiteral("查看回放：%1").arg(record.name));

    // 起播必须放在 videoOpened / positionChanged 之后：
    // View 收到 videoOpened 会把按钮摆成「播放」态（playbackwidget.cpp:318），
    // 早发 playingChanged(true) 会被它覆盖回未播状态
    if (autoPlay) {
        m_isPlaying = true;
        startClock();
        emit playingChanged(true);
    } else {
        emit playingChanged(false);
    }
}

void PlaybackController::startPlayback()
{
    if (!m_hasVideo) {
        emit playbackError(QStringLiteral("请先在左侧选择一条录像"));
        return;
    }

    // 与 togglePlay 的区别就在这里：播放中再起播是无操作，不是暂停。
    // 双击一条正在播的录像应继续播，而不是把它停掉。
    if (m_isPlaying) {
        return;
    }

    if (m_atEnd) {
        seekAndShow(0);
        m_atEnd = false;
    }

    m_isPlaying = true;
    startClock();
    emit playingChanged(true);
}

qint64 PlaybackController::currentVideoId() const
{
    return m_currentRecord.videoId;
}
