#ifndef VIDEOPANEL_H
#define VIDEOPANEL_H

#include <QImage>
#include <QObject>
#include <QWidget>
#include <qevent.h>

class QComboBox;
class QLabel;
class QPushButton;
class QSlider;

/**
 * @brief 回看视频区：画面 + 进度条 + 播放/截取/倍速
 *        只负责显示并发出用户操作信号，播放逻辑由使用方驱动
 */
class VideoPanel : public QWidget
{
    Q_OBJECT

public:
    explicit VideoPanel(QWidget* parent = nullptr);

    /**
     * @brief 设置画面区域的文本（接入播放器后替换为视频渲染控件）
     */
    void setVideoText(const QString& text);

    /**
     * @brief 保存渲染一帧：缩放控件自己做，窗口变化时重绘最后一帧
     * @param image
     */
    void setFrame(const QImage& image);

    /**
     * @brief 切换播放按钮文字：播放 / 暂停
     */
    void setPlaying(bool isPlaying);

    /**
     * @brief  同步更新进度条 “当前/总时长”
     * @param posMs
     * @param totalMs
     */
    void setPosition(int posMs, int totalMs);

    /**
     * @brief 重设进度范围
     * @param totalMs 为 0 时禁用拖动
     */
    void setProgressRange(int totalMs);

    /**
     * @brief  进度条当前的值, 松手时取最终位置
     */
    int progress() const;

    /**
     * @brief 无视频时禁用播放按钮、进度条、倍速
     * @param enabled
     */
    void setPlaybackEnabled(bool enabled);

    /**
     * @brief 截取按钮可用
     * @param enabled
     */
    void setCaptureEnabled(bool enabled);

    /**
     * @brief 把倍速下拉框重置到指定项
     * @param index
     */
    void setSpeedIndex(int index);

    /**
     * @brief 当前选中的倍速，1 / 2 / 4
     */
    int playSpeed() const;

signals:
    void playPauseClicked();
    void captureClicked();
    void speedChanged(int speed);
    void sliderPressed();
    void sliderMoved(int posMs);
    void sliderReleased();

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void initConnect();
    void applyFrame();
    static QString formatDuration(int ms);

    QLabel* m_videoLab          = nullptr;
    QSlider* m_progressSlider   = nullptr;
    QLabel* m_timeLab           = nullptr;
    QPushButton* m_playPauseBtn = nullptr;
    QPushButton* m_captureBtn   = nullptr;
    QComboBox* m_speedBox       = nullptr;
    QImage m_frame; ///< 最近一帧，窗口尺寸变化时重绘
};

#endif // VIDEOPANEL_H
