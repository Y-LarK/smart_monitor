#ifndef PLAYBACKCONTROLLER_H
#define PLAYBACKCONTROLLER_H

#include "../model/playbackengine.h"
#include "../model/videorecord.h"
#include <QDateTime>
#include <QImage>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <opencv2/core/mat.hpp>
#include <qtmetamacros.h>
#include <qtypes.h>

class PlaybackEngine;
class SettingsController;

/**
 * @class PlaybackController
 * @brief 普通视频回看的用例编排: 检索+播放+截取
 * @note
 * 检索沿用同步返回值（失败原因直接显示在页面上）；
 * 播放走信号，因为画面与进度是持续输出，返回值表达不了。
 * 播放时钟与倍速都收在这里，View 只把用户操作转成槽调用。
 * 截取需要「当前画面 + 当前录像所属通道 + 存储根目录」，三者只有这里同时持有。
 */
class PlaybackController : public QObject
{
    Q_OBJECT
public:
    explicit PlaybackController(const SettingsController* settings = nullptr,
                                QObject* parent                    = nullptr);

    /// 列表每页条数
    static constexpr int kPageSize = 10;

    bool query(const VideoQuery& filter, int page, int pageSize, QList<VideoRecord>* records,
               int* total, QString* error = nullptr) const;

    /**
     * @brief 当前是否有可截取的画面
     */
    bool hasFrame() const;

    /**
     * @brief 默认截图目录 <存储根>/pictures/手动
     * @return 未配置存储根目录时返回空串
     */
    QString defaultCaptureDir() const;

    /**
     * @brief 默认文件名 手动_通道X_YYYYMMDDHHMMSS.jpg
     * @return 无当前录像时返回空串
     * @note 时间取「画面对应时间」= 录像开始时间 + 当前播放位置，
     *       这样图片能和录像、日志按时间对齐，也满足 3.5「跳转回看定位到拍摄时间点」
     */
    QString defaultCaptureName() const;

    /**
     * @brief 把当前缓存帧存成图片并写 feature_image
     * @param filePath 完整目标路径，缺扩展名时补 .jpg
     * @param error 失败原因
     * @return 成功返回 true
     * @note 文件已存但入库失败时返回 false，文件保留不删
     */
    bool captureCurrentFrame(const QString& filePath, QString* error = nullptr);

public slots:
    /**
     * @brief 打开列表中的一条录像，成功即定位到首帧进入播放状态
     * @param record
     * @param autoPlay true 双击进入，直接播放
     */
    void openRecord(const VideoRecord& record, bool autoPlay = false);

    /// 从当前位置起播；已在播放时无操作，可安全重复调用
    void startPlayback();

    /// 当前打开的录像 id，0 表示没有（供 View 判断是否同一条）
    qint64 currentVideoId() const;

    void closeVideo();

    /**
     * @brief 播放/暂停 播放到末尾后再次点击从头开始
     */
    void togglePlay();

    /**
     * @brief  1/2/4 非法值忽略；只对当前打开的视频生效
     * @param speed
     */
    void setSpeed(int speed);

    /**
     * @brief  进度条按下：记录拖动前是否在播，并停表避免 seek 与读帧抢位置
     */
    void beginSeek();
    /**
     * @brief  拖动中：按节流间隔预览目标位置
     * @param posMs
     */
    void previewSeek(int posMs);
    /**
     * @brief  定位到最终位置，只有拖动之间在播才恢复
     * @param posMs
     */
    void endSeek(int posMs);

signals:
    void frameReady(const QImage& image);
    void positionChanged(int posMs, int totalMs);
    void playingChanged(bool isPlaying);
    // 打开新视频时回到 1x
    void speedReset();
    void videoOpened(const QString& tittle, int totalMs);
    void playbackError(const QString& message);

private slots:
    void onClockTick();
    void onPreviewTimeout();

private:
    void startClock();
    void stopClock();
    void seekAndShow(int posMs);
    void emitPosition();
    void finishPlayback();

    /// 画面统一从这里出去，顺带更新 m_lastFrame 供截取使用
    void showFrame(const cv::Mat& frame);

    static QImage matToQImage(const cv::Mat& frame);

    PlaybackEngine m_engine;
    QTimer* m_clock        = nullptr; ///< 播放节拍，间隔随倍速重算
    QTimer* m_previewTimer = nullptr; ///< 拖动预览节流

    const SettingsController* m_settings = nullptr;

    VideoRecord m_currentRecord; ///< 当前录像，截取要用它的通道号与开始时间
    QImage m_lastFrame;          ///< 最近一帧，截取的画面来源
    bool m_hasFrame = false;     ///< 与 m_lastFrame.isNull() 区分：无录像时也算无帧

    int m_speed                 = 1;
    int m_totalMs               = 0;
    int m_posMs                 = 0;
    int m_pendingPreviewMs      = -1;
    bool m_isPlaying            = false;
    bool m_wasPlayingBeforeSeek = false;
    bool m_hasVideo             = false;
    bool m_atEnd                = false;
};

#endif // PLAYBACKCONTROLLER_H
