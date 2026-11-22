#include "videopanel.h"

#include <QBoxLayout>
#include <QComboBox>
#include <QHashFunctions>
#include <QImage>
#include <QLabel>
#include <QObject>
#include <QPixmap>
#include <QPushButton>
#include <QSlider>
#include <QWidget>
#include <QtMinMax>
#include <qevent.h>
#include <qnamespace.h>
#include <qtmetamacros.h>

namespace {
// 下拉项固定为 1x / 2x / 4x，按序号映射，避免字符串解析出错
constexpr int kSpeedValues[] = {1, 2, 4};
constexpr int kSpeedCount    = 3;
} // namespace

VideoPanel::VideoPanel(QWidget* parent) : QWidget{parent}
{
    // 布局必须安装到 this，否则内部控件没有可见父控件
    QVBoxLayout* layout = new QVBoxLayout(this);

    // 视频画面
    m_videoLab = new QLabel("视频播放", this);
    m_videoLab->setAlignment(Qt::AlignCenter);
    m_videoLab->setMinimumHeight(360);
    layout->addWidget(m_videoLab, 1);

    // 进度条
    QHBoxLayout* progressLayout = new QHBoxLayout;
    m_progressSlider            = new QSlider(Qt::Horizontal, this);
    m_timeLab                   = new QLabel(this);
    progressLayout->addWidget(m_progressSlider, 1);
    progressLayout->addWidget(m_timeLab);
    layout->addLayout(progressLayout);

    // 右下操作栏
    QHBoxLayout* btnLayout = new QHBoxLayout;
    m_playPauseBtn         = new QPushButton("播放", this);
    m_captureBtn           = new QPushButton("截取", this);
    m_speedBox             = new QComboBox(this);
    m_speedBox->addItems({"1x", "2x", "4x"});
    m_speedBox->setCurrentIndex(0);
    btnLayout->addStretch();
    btnLayout->addWidget(m_playPauseBtn);
    btnLayout->addWidget(m_captureBtn);
    btnLayout->addWidget(m_speedBox);
    layout->addLayout(btnLayout);

    // 未选录像前所有播放相关控件都不可用
    m_progressSlider->setRange(0, 0);
    m_progressSlider->setEnabled(false);
    m_playPauseBtn->setEnabled(false);
    m_speedBox->setEnabled(false);
    m_captureBtn->setEnabled(false);
    m_timeLab->setText(QStringLiteral("%1 / %2").arg(formatDuration(0), formatDuration(0)));

    initConnect();
}

void VideoPanel::setVideoText(const QString& text)
{
    m_frame = QImage();
    m_videoLab->setText(text);
}

void VideoPanel::setFrame(const QImage& image)
{
    if (image.isNull()) {
        return;
    }

    m_frame = image;
    applyFrame();
}

void VideoPanel::setPlaying(bool isPlaying)
{
    m_playPauseBtn->setText(isPlaying ? "暂停" : "播放");
}

void VideoPanel::setPosition(int posMs, int totalMs)
{
    // 时间文字无条件刷新：拖动过程中 controller 会按 80ms 节流预览当前位置，
    // 需求要求「画面、当前时间显示同步刷新」，不能只在松手后更新
    m_timeLab->setText(
        QStringLiteral("%1 / %2").arg(formatDuration(posMs)).arg(formatDuration(totalMs)));

    // 拖动中由用户控制滑块，程序不要抢位置
    if (m_progressSlider->isSliderDown()) {
        return;
    }

    [[maybe_unused]] QSignalBlocker blocker(m_progressSlider);
    m_progressSlider->setValue(qBound(0, posMs, m_progressSlider->maximum()));
}

void VideoPanel::setProgressRange(int totalMs)
{
    const int range = qMax(0, totalMs);

    [[maybe_unused]] QSignalBlocker blocker(m_progressSlider);
    m_progressSlider->setRange(0, range);
    m_progressSlider->setValue(0);
    m_progressSlider->setEnabled(range > 0);
}

int VideoPanel::progress() const
{
    return m_progressSlider->value();
}

void VideoPanel::setPlaybackEnabled(bool enabled)
{
    m_playPauseBtn->setEnabled(enabled);
    m_speedBox->setEnabled(enabled);

    if (!enabled) {
        [[maybe_unused]] QSignalBlocker blocker(m_progressSlider);
        m_progressSlider->setRange(0, 0);
        m_progressSlider->setValue(0);
        m_progressSlider->setEnabled(false);
        // 无录像时截取也无意义；截取与播放/倍速同属「有录像才可用」的一组控件
        m_captureBtn->setEnabled(false);
    }
}

void VideoPanel::setCaptureEnabled(bool enabled)
{
    m_captureBtn->setEnabled(enabled);
}

void VideoPanel::setSpeedIndex(int index)
{
    // 必须阻塞倍速下拉框本身：否则 setCurrentIndex 会发 currentIndexChanged，
    // 把「换视频回 1x」变成一次 speedChanged(1) 再打回 controller（原实现阻塞错了对象）
    [[maybe_unused]] QSignalBlocker blocker(m_speedBox);
    m_speedBox->setCurrentIndex(qBound(0, index, kSpeedCount - 1));
}

int VideoPanel::playSpeed() const
{
    return kSpeedValues[qBound(0, m_speedBox->currentIndex(), kSpeedCount - 1)];
}

void VideoPanel::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    applyFrame();
}

void VideoPanel::applyFrame()
{
    if (m_frame.isNull() || m_videoLab == nullptr) {
        return;
    }

    // 首次显示前 label 尺寸可能还没算出来，留到 resizeEvent 再画
    if (m_videoLab->size().isEmpty()) {
        return;
    }

    m_videoLab->setPixmap(QPixmap::fromImage(m_frame).scaled(
        m_videoLab->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

QString VideoPanel::formatDuration(int ms)
{
    const int totalSec = qMax(0, ms) / 1000;
    const int hours    = totalSec / 3600;
    const int minutes  = (totalSec % 3600) / 60;
    const int seconds  = totalSec % 60;

    if (hours > 0) {
        return QStringLiteral("%1:%2:%3")
            .arg(hours, 2, 10, QChar('0'))
            .arg(minutes, 2, 10, QChar('0'))
            .arg(seconds, 2, 10, QChar('0'));
    }

    return QStringLiteral("%1:%2").arg(minutes, 2, 10, QChar('0')).arg(seconds, 2, 10, QChar('0'));
}

void VideoPanel::initConnect()
{
    connect(m_playPauseBtn, &QPushButton::clicked, this, &VideoPanel::playPauseClicked);
    connect(m_captureBtn, &QPushButton::clicked, this, &VideoPanel::captureClicked);
    connect(m_speedBox, &QComboBox::currentIndexChanged, this,
            [this](int) { emit speedChanged(playSpeed()); });
    connect(m_progressSlider, &QSlider::sliderPressed, this, &VideoPanel::sliderPressed);
    connect(m_progressSlider, &QSlider::sliderMoved, this, &VideoPanel::sliderMoved);
    connect(m_progressSlider, &QSlider::sliderReleased, this, &VideoPanel::sliderReleased);
}
